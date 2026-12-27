// Unit tests for macOS explicit media pause/resume (no audio, no media keys, no osascript).
#import <assert.h>
#import <stdio.h>

#import "playback_mac.m"

static pthread_mutex_t g_fake_mu = PTHREAD_MUTEX_INITIALIZER;
static uint32_t g_fake_running = 0u;
static NSString *g_fake_next_output = nil;
static NSMutableArray<NSString *> *g_fake_scripts = nil;
static NSString *g_fake_now_playing = nil;
static NSMutableArray<NSString *> *g_fake_jxa = nil;
static dispatch_semaphore_t g_fake_entered = nil;
static dispatch_semaphore_t g_fake_release = nil;

static uint32_t fake_running_mask(void) {
    pthread_mutex_lock(&g_fake_mu);
    uint32_t m = g_fake_running;
    pthread_mutex_unlock(&g_fake_mu);
    return m;
}

static NSString *fake_run_script(NSString *script) {
    pthread_mutex_lock(&g_fake_mu);
    [g_fake_scripts addObject:[script copy]];
    NSString *out = g_fake_next_output;
    dispatch_semaphore_t entered = g_fake_entered;
    dispatch_semaphore_t release = g_fake_release;
    g_fake_entered = nil;
    g_fake_release = nil;
    pthread_mutex_unlock(&g_fake_mu);
    if (entered) dispatch_semaphore_signal(entered);
    if (release) {
        long rc = dispatch_semaphore_wait(release, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        assert(rc == 0);
    }
    return out;
}

static NSString *fake_run_jxa(NSString *script) {
    pthread_mutex_lock(&g_fake_mu);
    [g_fake_jxa addObject:[script copy]];
    NSString *out = g_fake_now_playing;
    pthread_mutex_unlock(&g_fake_mu);
    return out;
}

static void drain_media_queue(void) {
    dispatch_sync(media_queue(), ^{});
}

static void reset_fake(uint32_t running, NSString *next_output) {
    drain_media_queue();
    pthread_mutex_lock(&g_media.mu);
    g_media.gen = 0u;
    g_media.want_paused = false;
    pthread_mutex_unlock(&g_media.mu);
    dispatch_sync(media_queue(), ^{
        g_media.paused_mask = 0u;
        g_media.paused_pid = 0;
    });
    pthread_mutex_lock(&g_fake_mu);
    g_fake_running = running;
    g_fake_next_output = next_output;
    g_fake_scripts = [NSMutableArray array];
    g_fake_now_playing = @"unknown\n"; // Sends a test down the per-player fallback unless it says otherwise.
    g_fake_jxa = [NSMutableArray array];
    g_fake_entered = nil;
    g_fake_release = nil;
    pthread_mutex_unlock(&g_fake_mu);
    g_media_ops.running_mask = fake_running_mask;
    g_media_ops.run_script = fake_run_script;
    g_media_ops.run_jxa = fake_run_jxa;
}

static void set_fake_running(uint32_t running) {
    pthread_mutex_lock(&g_fake_mu);
    g_fake_running = running;
    pthread_mutex_unlock(&g_fake_mu);
}

static void set_fake_output(NSString *out) {
    pthread_mutex_lock(&g_fake_mu);
    g_fake_next_output = out;
    pthread_mutex_unlock(&g_fake_mu);
}

static NSArray<NSString *> *copy_fake_scripts(void) {
    pthread_mutex_lock(&g_fake_mu);
    NSArray<NSString *> *snap = [g_fake_scripts copy];
    pthread_mutex_unlock(&g_fake_mu);
    return snap;
}

static void test_pause_script_only_names_running_players(void) {
    assert(hex_media_pause_script(0u) == nil);
    assert(hex_media_pause_script(1u << 12) == nil);

    NSString *ms = hex_media_pause_script(HEX_MEDIA_PLAYER_MUSIC | HEX_MEDIA_PLAYER_SPOTIFY);
    assert(ms != nil);
    assert([ms containsString:@"application \"Music\""]);
    assert([ms containsString:@"application \"Spotify\""]);
    assert(![ms containsString:@"application \"VLC\""]);
    assert([ms containsString:@"if player state is playing then"]);
    assert(![ms containsString:@"playpause"]);

    NSString *vlc = hex_media_pause_script(HEX_MEDIA_PLAYER_VLC);
    NSString *expected_vlc =
        @"set pausedPlayers to {}\n"
        @"\n"
        @"try\n"
        @"  if application \"VLC\" is running then\n"
        @"    tell application \"VLC\"\n"
        @"      if playing then\n"
        @"        pause\n"
        @"        set end of pausedPlayers to \"VLC\"\n"
        @"      end if\n"
        @"    end tell\n"
        @"  end if\n"
        @"end try\n"
        @"return pausedPlayers\n";
    assert([vlc isEqualToString:expected_vlc]);
    assert(![vlc containsString:@"player state is playing"]);
}

static void test_resume_script_is_explicit_and_guarded(void) {
    assert(hex_media_resume_script(0u) == nil);
    assert(hex_media_resume_script(1u << 9) == nil);

    NSString *m = hex_media_resume_script(HEX_MEDIA_PLAYER_MUSIC);
    assert([m containsString:@"application \"Music\""]);
    assert([m containsString:@"if player state is paused then play"]);
    assert(![m containsString:@"Spotify"]);
    assert(![m containsString:@"VLC"]);
    assert(![m containsString:@"playpause"]);

    NSString *v = hex_media_resume_script(HEX_MEDIA_PLAYER_VLC);
    assert([v containsString:@"application \"VLC\""]);
    assert([v containsString:@"if not playing then play"]);
    assert(![v containsString:@"Music"]);
}

static void test_parse_paused_mask(void) {
    assert(hex_media_parse_paused_mask(nil) == 0u);
    assert(hex_media_parse_paused_mask(@"") == 0u);
    assert(hex_media_parse_paused_mask(@"   \n\t ") == 0u);
    assert(hex_media_parse_paused_mask(@"Music\n") == HEX_MEDIA_PLAYER_MUSIC);
    assert(hex_media_parse_paused_mask(@"Music, VLC\n") == (HEX_MEDIA_PLAYER_MUSIC | HEX_MEDIA_PLAYER_VLC));
    assert(hex_media_parse_paused_mask(@" Spotify , Unknown , , Music ") ==
           (HEX_MEDIA_PLAYER_SPOTIFY | HEX_MEDIA_PLAYER_MUSIC));
    assert(hex_media_parse_paused_mask(@"Chrome") == 0u);
}

static void test_nothing_running_does_nothing(void) {
    reset_fake(0u, @"");
    assert(hex_mac_media_send_play_pause() == 0u);
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(copy_fake_scripts().count == 0u);

    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    assert(copy_fake_scripts().count == 0u);
}

static void test_already_paused_player_is_not_resumed(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(copy_fake_scripts().count == 1u);
    assert(g_media.paused_mask == 0u);

    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    assert(copy_fake_scripts().count == 1u);
}

static void test_only_paused_player_is_resumed_once(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC | HEX_MEDIA_PLAYER_SPOTIFY, @"Music\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(g_media.paused_mask == HEX_MEDIA_PLAYER_MUSIC);

    set_fake_output(@"");
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    NSArray<NSString *> *scripts = copy_fake_scripts();
    assert(scripts.count == 2u);
    assert([scripts[1] containsString:@"application \"Music\""]);
    assert(![scripts[1] containsString:@"Spotify"]);
    assert(![scripts[1] containsString:@"VLC"]);
    assert(g_media.paused_mask == 0u);

    // A second resume (e.g. duplicate stop/cancel) must be a no-op.
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    assert(copy_fake_scripts().count == 2u);
}

static void test_player_quit_during_dictation_is_not_relaunched(void) {
    reset_fake(HEX_MEDIA_PLAYER_SPOTIFY, @"Spotify\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(g_media.paused_mask == HEX_MEDIA_PLAYER_SPOTIFY);

    set_fake_running(0u);
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    assert(copy_fake_scripts().count == 1u);
    assert(g_media.paused_mask == 0u);
}

static void test_script_failure_and_unrequested_output_are_safe(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, nil);
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(g_media.paused_mask == 0u);
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    assert(copy_fake_scripts().count == 1u);

    // Output naming a player outside running_mask is ignored.
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"Music, VLC\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(g_media.paused_mask == HEX_MEDIA_PLAYER_MUSIC);
}

static void test_cancel_before_pause_runs_skips_script(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"Music\n");
    dispatch_semaphore_t gate = dispatch_semaphore_create(0);
    dispatch_async(media_queue(), ^{
        long rc = dispatch_semaphore_wait(gate, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        assert(rc == 0);
    });
    assert(hex_mac_media_pause() == 1u);
    assert(hex_mac_media_resume() == 1u);
    dispatch_semaphore_signal(gate);
    drain_media_queue();
    assert(copy_fake_scripts().count == 0u);
    assert(g_media.paused_mask == 0u);
}

static void test_resume_while_pause_in_flight_resumes_after_pause(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"Music\n");
    dispatch_semaphore_t entered = dispatch_semaphore_create(0);
    dispatch_semaphore_t release = dispatch_semaphore_create(0);
    pthread_mutex_lock(&g_fake_mu);
    g_fake_entered = entered;
    g_fake_release = release;
    pthread_mutex_unlock(&g_fake_mu);

    assert(hex_mac_media_pause() == 1u);
    assert(dispatch_semaphore_wait(entered, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)) == 0);
    set_fake_output(@"");
    assert(hex_mac_media_resume() == 1u);
    dispatch_semaphore_signal(release);
    drain_media_queue();

    NSArray<NSString *> *scripts = copy_fake_scripts();
    assert(scripts.count == 2u);
    assert([scripts[0] containsString:@"pause"]);
    assert([scripts[1] containsString:@"if player state is paused then play"]);
    assert(g_media.paused_mask == 0u);
}

static void test_back_to_back_dictation_keeps_paused_mask(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"Music\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(g_media.paused_mask == HEX_MEDIA_PLAYER_MUSIC);

    // Hold the queue so resume + next pause are both queued before resume runs.
    dispatch_semaphore_t gate = dispatch_semaphore_create(0);
    dispatch_async(media_queue(), ^{
        long rc = dispatch_semaphore_wait(gate, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        assert(rc == 0);
    });
    set_fake_output(@"");
    assert(hex_mac_media_resume() == 1u);
    assert(hex_mac_media_pause() == 1u);
    dispatch_semaphore_signal(gate);
    drain_media_queue();

    // Only the two pause scripts ran; no intermediate resume blip.
    NSArray<NSString *> *mid = copy_fake_scripts();
    assert(mid.count == 2u);
    assert(![mid[1] containsString:@"then play"]);
    assert(g_media.paused_mask == HEX_MEDIA_PLAYER_MUSIC);

    // Ending the second dictation resumes Music.
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    NSArray<NSString *> *end = copy_fake_scripts();
    assert(end.count == 3u);
    assert([end[2] containsString:@"if player state is paused then play"]);
    assert(g_media.paused_mask == 0u);
}

static void set_fake_now_playing(NSString *said) {
    pthread_mutex_lock(&g_fake_mu);
    g_fake_now_playing = said;
    pthread_mutex_unlock(&g_fake_mu);
}

static NSArray<NSString *> *copy_fake_jxa(void) {
    pthread_mutex_lock(&g_fake_mu);
    NSArray<NSString *> *snap = [g_fake_jxa copy];
    pthread_mutex_unlock(&g_fake_mu);
    return snap;
}

static void test_now_playing_parse(void) {
    pid_t pid = 9;
    assert(hex_now_playing_parse(nil, &pid) == HEX_NOW_PLAYING_UNKNOWN && pid == 0);
    assert(hex_now_playing_parse(@"", &pid) == HEX_NOW_PLAYING_UNKNOWN);
    assert(hex_now_playing_parse(@"unknown\n", &pid) == HEX_NOW_PLAYING_UNKNOWN);
    assert(hex_now_playing_parse(@"idle\n", &pid) == HEX_NOW_PLAYING_IDLE && pid == 0);
    assert(hex_now_playing_parse(@"paused 4263\n", &pid) == HEX_NOW_PLAYING_PAUSED && pid == 4263);
}

// Music was open but paused, and holding the shortcut started it.
static void test_media_already_paused_stays_paused(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"Music\n");
    set_fake_now_playing(@"idle\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    assert(copy_fake_jxa().count == 1u);
    assert(copy_fake_scripts().count == 0u);
}

static void test_playing_app_is_paused_and_only_it_is_resumed_once(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"Music\n");
    set_fake_now_playing(@"paused 4263\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(hex_mac_media_resume() == 1u);
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    NSArray<NSString *> *jxa = copy_fake_jxa();
    assert(jxa.count == 2u);
    assert([jxa[1] isEqualToString:hex_now_playing_resume_script(4263)]);
    assert([jxa[1] containsString:@"player() !== 4263"]);
    assert(copy_fake_scripts().count == 0u);
}

static void test_second_dictation_still_resumes_what_the_first_paused(void) {
    reset_fake(0u, @"");
    set_fake_now_playing(@"paused 4263\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    dispatch_semaphore_t gate = dispatch_semaphore_create(0);
    dispatch_async(media_queue(), ^{
        assert(dispatch_semaphore_wait(gate, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)) == 0);
    });
    set_fake_now_playing(@"idle\n");
    assert(hex_mac_media_resume() == 1u);
    assert(hex_mac_media_pause() == 1u);
    dispatch_semaphore_signal(gate);
    drain_media_queue();
    assert(copy_fake_jxa().count == 2u);
    assert(hex_mac_media_resume() == 1u);
    drain_media_queue();
    assert([copy_fake_jxa().lastObject isEqualToString:hex_now_playing_resume_script(4263)]);
}

// Dictation blanks what it heard of the media, so it has to know whether and when the media stopped.
static void test_pause_result_waits_for_the_answer(void) {
    reset_fake(HEX_MEDIA_PLAYER_MUSIC, @"Music\n");
    set_fake_now_playing(@"paused 4263\n");
    dispatch_semaphore_t gate = dispatch_semaphore_create(0);
    dispatch_async(media_queue(), ^{
        assert(dispatch_semaphore_wait(gate, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)) == 0);
    });
    assert(hex_mac_media_pause() == 1u);
    assert(hex_mac_media_pause_result() == HEX_MEDIA_PAUSE_PENDING);
    dispatch_semaphore_signal(gate);
    drain_media_queue();
    assert(hex_mac_media_pause_result() == HEX_MEDIA_PAUSE_PAUSED);

    set_fake_now_playing(@"idle\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(hex_mac_media_pause_result() == HEX_MEDIA_PAUSE_NOTHING);

    // The per-player fallback answers too, and so does a script that failed.
    set_fake_now_playing(@"unknown\n");
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(hex_mac_media_pause_result() == HEX_MEDIA_PAUSE_PAUSED);
    set_fake_output(nil);
    assert(hex_mac_media_pause() == 1u);
    drain_media_queue();
    assert(hex_mac_media_pause_result() == HEX_MEDIA_PAUSE_NOTHING);
}

int main(void) {
    @autoreleasepool {
        test_pause_script_only_names_running_players();
        test_resume_script_is_explicit_and_guarded();
        test_parse_paused_mask();
        test_nothing_running_does_nothing();
        test_already_paused_player_is_not_resumed();
        test_only_paused_player_is_resumed_once();
        test_player_quit_during_dictation_is_not_relaunched();
        test_script_failure_and_unrequested_output_are_safe();
        test_cancel_before_pause_runs_skips_script();
        test_resume_while_pause_in_flight_resumes_after_pause();
        test_back_to_back_dictation_keeps_paused_mask();
        test_now_playing_parse();
        test_media_already_paused_stays_paused();
        test_playing_app_is_paused_and_only_it_is_resumed_once();
        test_second_dictation_still_resumes_what_the_first_paused();
        test_pause_result_waits_for_the_answer();
        printf("playback_media_tests: 16/16 passed\n");
    }
    return 0;
}
