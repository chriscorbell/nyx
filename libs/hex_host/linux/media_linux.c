// Pauses the media players that are playing while you dictate, then resumes only those. Uses playerctl, and
// its separate pause and play commands: play-pause would start media you had already paused.
#include "linux_util.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define HX_MEDIA_PLAYERS_MAX 8u
#define HX_MEDIA_NAME_CAP 128u

static pthread_mutex_t g_media_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_media_paused[HX_MEDIA_PLAYERS_MAX][HX_MEDIA_NAME_CAP];
static size_t g_media_paused_n;

static bool media_send(char *player, char *command) {
    char *argv[] = { "playerctl", "-p", player, command, NULL };
    return hx_spawn_wait(argv, 500) == 0;
}

uint64_t hex_mac_media_pause(void) {
    if (!hx_has_cmd("playerctl")) return 0u;
    char buf[4096];
    char *argv[] = { "playerctl", "-a", "-f", "{{status}} {{playerInstance}}", "status", NULL };
    if (hx_spawn_capture(argv, buf, sizeof(buf), 800) <= 0) return 0u;

    pthread_mutex_lock(&g_media_mu);
    g_media_paused_n = 0;
    char *rest = NULL;
    for (char *line = strtok_r(buf, "\n", &rest); line; line = strtok_r(NULL, "\n", &rest)) {
        if (g_media_paused_n == HX_MEDIA_PLAYERS_MAX) break;
        if (strncmp(line, "Playing ", 8) != 0) continue;
        char *player = line + 8;
        if (!player[0] || strlen(player) >= HX_MEDIA_NAME_CAP || !media_send(player, "pause")) continue;
        strcpy(g_media_paused[g_media_paused_n++], player);
    }
    uint64_t paused = g_media_paused_n > 0 ? 1u : 0u;
    pthread_mutex_unlock(&g_media_mu);
    return paused;
}

// The pause above has already waited for playerctl, so its answer is final.
uint64_t hex_mac_media_pause_result(void) {
    pthread_mutex_lock(&g_media_mu);
    uint64_t result = g_media_paused_n > 0 ? HEX_MEDIA_PAUSE_PAUSED : HEX_MEDIA_PAUSE_NOTHING;
    pthread_mutex_unlock(&g_media_mu);
    return result;
}

uint64_t hex_mac_media_resume(void) {
    pthread_mutex_lock(&g_media_mu);
    uint64_t resumed = 0u;
    for (size_t i = 0; i < g_media_paused_n; i++) {
        char buf[64];
        char *argv[] = { "playerctl", "-p", g_media_paused[i], "status", NULL };
        if (hx_spawn_capture(argv, buf, sizeof(buf), 500) <= 0 || strncmp(buf, "Paused", 6) != 0) continue;
        if (media_send(g_media_paused[i], "play")) resumed = 1u;
    }
    g_media_paused_n = 0;
    pthread_mutex_unlock(&g_media_mu);
    return resumed;
}
