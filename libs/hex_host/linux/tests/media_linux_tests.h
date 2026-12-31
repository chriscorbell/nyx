#pragma once

/// Makes commands in `dir` win over installed ones. Returns the old PATH for path_restore.
static char *path_put_first(const char *dir) {
    const char *old_path = getenv("PATH");
    char *saved_path = old_path ? strdup(old_path) : NULL;
    char new_path[4096];
    snprintf(new_path, sizeof(new_path), "%s:%s", dir, saved_path ? saved_path : "/usr/bin:/bin");
    assert(setenv("PATH", new_path, 1) == 0);
    return saved_path;
}

static void path_restore(char *saved_path) {
    if (saved_path) { assert(setenv("PATH", saved_path, 1) == 0); free(saved_path); }
    else { assert(unsetenv("PATH") == 0); }
}

// A stand-in `playerctl` whose players are files holding their status, so no real player is touched.

static void media_set_status(const char *dir, const char *player, const char *status) {
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.player", dir, player);
    FILE *fp = fopen(path, "w");
    assert(fp != NULL);
    fputs(status, fp);
    fclose(fp);
}

static bool media_has_status(const char *dir, const char *player, const char *status) {
    char path[256], got[32] = { 0 };
    snprintf(path, sizeof(path), "%s/%s.player", dir, player);
    FILE *fp = fopen(path, "r");
    assert(fp != NULL);
    char *line = fgets(got, sizeof(got), fp);
    fclose(fp);
    return line && strcmp(got, status) == 0;
}

static void test_media_pauses_what_plays_and_resumes_only_that(void) {
    char tmpl[] = "/tmp/orphic-playerctl-XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);
    char script[256];
    snprintf(script, sizeof(script), "%s/playerctl", dir);
    FILE *fp = fopen(script, "w");
    assert(fp != NULL);
    fputs("#!/bin/sh\n"
          "cd \"$(dirname \"$0\")\" || exit 1\n"
          "if [ \"$1\" = -a ]; then for f in *.player; do echo \"$(cat \"$f\") ${f%.player}\"; done; exit; fi\n"
          "case \"$3\" in\n"
          "  status) cat \"$2.player\" ;;\n"
          "  pause) printf Paused > \"$2.player\" ;;\n"
          "  play) printf Playing > \"$2.player\" ;;\n"
          "  *) exit 1 ;;\n"
          "esac\n", fp);
    fclose(fp);
    assert(chmod(script, 0700) == 0);
    char *saved_path = path_put_first(dir);

    // Media that was already paused isn't touched, before or after.
    media_set_status(dir, "music", "Paused");
    media_set_status(dir, "firefox.instance_1_2", "Stopped");
    assert(hex_mac_media_pause() == 0u);
    assert(hex_mac_media_pause_result() == HEX_MEDIA_PAUSE_NOTHING);
    assert(hex_mac_media_resume() == 0u);
    assert(media_has_status(dir, "music", "Paused") && media_has_status(dir, "firefox.instance_1_2", "Stopped"));

    // Only the player that was playing is paused and resumed, once.
    media_set_status(dir, "firefox.instance_1_2", "Playing");
    assert(hex_mac_media_pause() == 1u);
    assert(hex_mac_media_pause_result() == HEX_MEDIA_PAUSE_PAUSED);
    assert(media_has_status(dir, "firefox.instance_1_2", "Paused"));
    assert(hex_mac_media_resume() == 1u);
    assert(media_has_status(dir, "firefox.instance_1_2", "Playing") && media_has_status(dir, "music", "Paused"));
    assert(hex_mac_media_resume() == 0u);

    // A player stopped by hand while dictating stays stopped.
    assert(hex_mac_media_pause() == 1u);
    media_set_status(dir, "firefox.instance_1_2", "Stopped");
    assert(hex_mac_media_resume() == 0u);
    assert(media_has_status(dir, "firefox.instance_1_2", "Stopped"));

    path_restore(saved_path);
    const char *files[] = { "playerctl", "music.player", "firefox.instance_1_2.player" };
    for (size_t i = 0; i < 3; i++) {
        char path[256];
        snprintf(path, sizeof(path), "%s/%s", dir, files[i]);
        assert(unlink(path) == 0);
    }
    assert(rmdir(dir) == 0);
}
