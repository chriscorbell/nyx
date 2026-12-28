#import <AppKit/AppKit.h>
#import "hex_host.h"
#import "meeting_capsule_wave.h"
#import "meeting_capsule_anim.h"
#define HEX_PASTE_RDP_HELPER_ONLY 1
#import "paste_mac.m"
#undef HEX_PASTE_RDP_HELPER_ONLY
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// Headless ASan+UBSan regression suite for parity macOS host bridges
// (runtime_mac.m file helpers, remote desktop names, the meeting pill's motion).
// Opens no audio/video devices, displays no windows, uses mkdtemp under TMPDIR.

static void make_tmp_dir(char *buf, size_t cap) {
    const char *base = getenv("TMPDIR");
    if (!base || !base[0]) base = "/tmp";
    size_t bl = strlen(base);
    while (bl > 1 && base[bl - 1] == '/') bl--;
    int n = snprintf(buf, cap, "%.*s/hx-parity-XXXXXX", (int)bl, base);
    assert(n > 0 && (size_t)n < cap);
    assert(mkdtemp(buf) != NULL);
}

static void rm_rf_dir(const char *dir) {
    @autoreleasepool {
        NSString *p = [NSString stringWithUTF8String:dir];
        if (p) [[NSFileManager defaultManager] removeItemAtPath:p error:nil];
    }
}

static uint64_t write_private(const char *path, const char *text) {
    return hex_mac_write_file_atomic((const uint8_t *)path, strlen(path), (const uint8_t *)text, strlen(text), 1024, 0);
}

static void test_file_helpers(const char *dir) {
    char reg[512], sym[512], sub[512], subsym[512], through[512];
    snprintf(reg, sizeof reg, "%s/r.txt", dir);
    snprintf(sym, sizeof sym, "%s/s.txt", dir);
    snprintf(sub, sizeof sub, "%s/sub", dir);
    snprintf(subsym, sizeof subsym, "%s/subsym", dir);
    snprintf(through, sizeof through, "%s/x.txt", subsym);

    assert(mkdir(sub, 0700) == 0);
    assert(symlink(sub, subsym) == 0);
    char real_x[512]; snprintf(real_x, sizeof real_x, "%s/x.txt", sub);
    assert(write_private(real_x, "ok") == 1);
    assert(write_private(reg, "hello") == 1);
    struct stat st;
    assert(lstat(reg, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0777) == 0600);
    assert(write_private(reg, "world!") == 1);
    assert(symlink(reg, sym) == 0);
    assert(write_private(sym, "no") == 0);
    assert(write_private(through, "no") == 0);
    assert(hex_mac_write_file_atomic((const uint8_t *)through, strlen(through), (const uint8_t *)"ok", 2, 1024, 1) == 1);
    assert(hex_mac_write_file_atomic((const uint8_t *)sym, strlen(sym), (const uint8_t *)"no", 2, 1024, 1) == 0);
    assert(hex_mac_write_file_atomic((const uint8_t *)dir, strlen(dir), (const uint8_t *)"no", 2, 1024, 1) == 0);
    assert(write_private("a/", "x") == 0);
    assert(hex_mac_write_file_atomic((const uint8_t *)"a\0b", 3, (const uint8_t *)"x", 1, 1024, 0) == 0);

    assert(hex_mac_random_u64() != hex_mac_random_u64());
}

static void test_rdp_bundle_matching(void) {
    assert(hex_is_remote_desktop_bundle_cstr("com.microsoft.rdc.macos"));
    assert(hex_is_remote_desktop_bundle_cstr("COM.MICROSOFT.RDC.MACOS"));
    assert(hex_is_remote_desktop_bundle_cstr("com.microsoft.windowsapp"));
    assert(hex_is_remote_desktop_bundle_cstr("COM.MICROSOFT.WINDOWSAPP"));
    assert(hex_is_remote_desktop_bundle_cstr("com.apple.ScreenSharing"));
    assert(hex_is_remote_desktop_bundle_cstr("com.apple.screensharing"));
    assert(hex_is_remote_desktop_bundle_cstr("COM.APPLE.SCREENSHARING"));
    assert(!hex_is_remote_desktop_bundle_cstr(NULL));
    assert(!hex_is_remote_desktop_bundle_cstr(""));
    assert(!hex_is_remote_desktop_bundle_cstr("com.apple.Terminal"));
    assert(!hex_is_remote_desktop_bundle_cstr("com.apple.Safari"));
    assert(!hex_is_remote_desktop_bundle_cstr("com.apple.ScreenSharing.beta"));
    assert(!hex_is_remote_desktop_bundle_cstr("com.microsoft.rdc.macos.beta"));
    assert(!hex_is_remote_desktop_bundle_cstr("com.microsoft.Word"));
    assert(!hex_is_remote_desktop_bundle_cstr(" com.apple.ScreenSharing"));
}

static void test_meeting_capsule_anim_and_wave(void) {
    // 1. Track width-lead + smooth momentum-preserving retarget + settle.
    CapStage st;
    cap_stage_begin_enter(&st, 150.0f, 36.0f, 14.0f, 78.0f, 0, false, false);
    assert(st.initialized && st.presence.x == 0.0f && st.w.x == 150.0f && st.h.x == 36.0f);
    assert(fabsf(cap_stage_scale(&st) - CAP_PRESENCE_SCALE) < 1e-4f);
    bool moving = false;
    for (int i = 0; i < 120; i++) {
        moving = cap_stage_step(&st, 1.0f / 120.0f, 150.0f, 36.0f, 14.0f, 78.0f, 1.0f, 0, false, false);
    }
    assert(!moving && fabsf(st.presence.x - 1.0f) < 1e-3f && fabsf(cap_stage_scale(&st) - 1.0f) < 1e-4f);

    // 2. Open: width leads height (WIDTH_LEAD = 0.82), rows stagger in, veil appears while travelling.
    for (int i = 0; i < 10; i++) {
        moving = cap_stage_step(&st, 1.0f / 120.0f, 252.0f, 244.0f, 14.0f, 180.0f, 1.0f, 6, false, false);
    }
    assert(moving);
    float wp = (st.w.x - 150.0f) / (252.0f - 150.0f);
    float hp = (st.h.x - 36.0f) / (244.0f - 36.0f);
    assert(wp > hp + 0.05f);
    assert(st.rows[0].x > st.rows[4].x);
    assert(st.veil_x > 0.5f && st.veil_y > 0.5f);

    // Mid-flight reversal bends velocity instead of snapping direction in one step.
    float vh_before = st.h.v;
    assert(vh_before > 100.0f);
    (void)cap_stage_step(&st, 1.0f / 120.0f, 150.0f, 36.0f, 14.0f, 78.0f, 1.0f, 0, false, false);
    assert(st.h.v > 0.0f && st.h.ease > 0.0f);
    for (int i = 0; i < 240; i++) {
        moving = cap_stage_step(&st, 1.0f / 120.0f, 150.0f, 36.0f, 14.0f, 78.0f, 1.0f, 0, false, false);
    }
    assert(!moving && fabsf(st.w.x - 150.0f) < 0.1f && fabsf(st.h.x - 36.0f) < 0.1f && st.veil_x == 0.0f && st.veil_y == 0.0f);

    // 3. Offer page split crosses at 0.69 (0.5 under Reduce Motion).
    bool rules = false;
    st.offer_t = cap_track_at(0.5f);
    float a_ask = cap_stage_offer_page(&st, &rules);
    assert(!rules && a_ask > 0.3f && a_ask <= 1.0f);
    st.offer_t = cap_track_at(0.85f);
    float a_rules = cap_stage_offer_page(&st, &rules);
    assert(rules && a_rules > 0.5f && a_rules <= 1.0f);

    // 4. Reduce Motion snaps outline, keeps scale 1.0, zeroes veil, splits offer at 0.5.
    (void)cap_stage_step(&st, 1.0f / 60.0f, 252.0f, 244.0f, 14.0f, 180.0f, 0.5f, 6, true, true);
    assert(st.w.x == 252.0f && st.h.x == 244.0f && cap_stage_scale(&st) == 1.0f && st.veil_x == 0.0f);
    st.offer_t = cap_track_at(0.6f);
    (void)cap_stage_offer_page(&st, &rules);
    assert(rules);

    // 5. Throw/glide physics: velocity window, coast prediction, mid-glide catch, settle.
    CapThrow th;
    cap_throw_reset(&th);
    cap_throw_press(&th, 1.00, 100.0f, 200.0f);
    cap_throw_sample(&th, 1.02, 140.0f, 210.0f);
    cap_throw_sample(&th, 1.04, 180.0f, 220.0f);
    float vx = 0.0f, vy = 0.0f, cdx = 0.0f, cdy = 0.0f;
    cap_throw_velocity(&th, &vx, &vy);
    assert(fabsf(vx - 2000.0f) < 5.0f && fabsf(vy - 500.0f) < 5.0f);
    cap_throw_coast(vx, vy, &cdx, &cdy);
    assert(cdx > 900.0f && cdy > 200.0f);
    cap_throw_start_glide(&th, 180.0f, 220.0f, vx, vy, 2000.0f, 900.0f, 1);
    assert(cap_throw_step_glide(&th, 1.0f / 120.0f));
    assert(th.x > 180.0f && th.y > 220.0f);
    // Press catches mid-glide and clears velocity.
    cap_throw_press(&th, 1.06, th.x, th.y);
    assert(!th.gliding && th.vx == 0.0f && th.vy == 0.0f);
    cap_throw_start_glide(&th, 500.0f, 400.0f, 800.0f, -200.0f, 12.0f, 12.0f, 2);
    for (int i = 0; i < 300; i++) {
        if (!cap_throw_step_glide(&th, 1.0f / 120.0f)) break;
    }
    assert(!th.gliding && fabsf(th.x - 12.0f) < 0.01f && fabsf(th.y - 12.0f) < 0.01f);

    // 6. Waveform span resize preserves dot phosphor anchored to held edge.
    HexDotScope *ws = (HexDotScope *)calloc(1, sizeof(HexDotScope));
    assert(ws != NULL);
    hex_wave_reset(ws, 78.0f, true);
    int old_cols = ws->columns;
    assert(old_cols > 10);
    ws->dots_power[4 * old_cols + (old_cols - 1)] = 0.77f;
    ws->head[0][2 * old_cols + (old_cols - 2)] = 0.42f;
    hex_wave_update_span(ws, 180.0f, true);
    int new_cols = ws->columns;
    assert(new_cols > old_cols);
    assert(fabsf(ws->dots_power[4 * new_cols + (new_cols - 1)] - 0.77f) < 1e-5f);
    assert(fabsf(ws->head[0][2 * new_cols + (new_cols - 2)] - 0.42f) < 1e-5f);
    // Shrink anchored left preserves leftmost column.
    ws->dots_power[3 * new_cols + 0] = 0.91f;
    hex_wave_update_span(ws, 78.0f, false);
    assert(fabsf(ws->dots_power[3 * ws->columns + 0] - 0.91f) < 1e-5f);
    free(ws);
}

int main(void) {
    char dir[256];
    make_tmp_dir(dir, sizeof dir);
    test_file_helpers(dir);
    test_rdp_bundle_matching();
    test_meeting_capsule_anim_and_wave();
    uint64_t dark = hex_mac_system_is_dark();
    assert(dark == 0 || dark == 1);
    rm_rf_dir(dir);
    printf("ok: 3 parity native host suites (ASan + UBSan)\n");
    return 0;
}
