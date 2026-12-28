// Which apps use the microphone, for finding calls. `pactl` takes several milliseconds, so a thread runs it and
// the caller, which draws the screen, gets the last answer at once.
#include "linux_util.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define HX_MIC_APPS_CAP 8192

static void quoted_prop(const char *line, char *out, size_t cap) {
    const char *q1 = strchr(line, '"');
    if (!q1) return;
    q1++;
    const char *q2 = strrchr(q1, '"');
    if (!q2 || q2 <= q1) return;
    size_t n = (size_t)(q2 - q1);
    if (n >= cap) n = cap - 1;
    memcpy(out, q1, n);
    out[n] = '\0';
    hx_sanitize_tsv(out);
}

typedef struct {
    char pid[32], bin[128], name[128];
    bool corked;  // The app keeps the stream but isn't listening.
} HxMicStream;

size_t hx_scan_mic_apps(char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    if (!hx_has_cmd("pactl")) return 0;
    char *raw = (char *)malloc(65536);
    if (!raw) return 0;
    char *argv[] = { "pactl", "list", "source-outputs", NULL };
    if (hx_spawn_capture(argv, raw, 65536, 800) <= 0) { free(raw); return 0; }
    size_t pos = 0;
    HxMicStream st = { 0 };
    pid_t self = getpid();
    char *save = NULL;
    for (char *line = strtok_r(raw, "\n", &save); ; line = strtok_r(NULL, "\n", &save)) {
        if (!line || strncmp(line, "Source Output #", 15) == 0) {
            long p = st.pid[0] ? strtol(st.pid, NULL, 10) : 0;
            if (p > 0 && (pid_t)p != self && !st.corked) {
                int w = snprintf(out + pos, cap - pos, "%ld\t%s\t%s\n",
                                 p, st.bin[0] ? st.bin : st.name, st.name[0] ? st.name : st.bin);
                if (w > 0 && pos + (size_t)w < cap) pos += (size_t)w;
            }
            st = (HxMicStream){ 0 };
        }
        if (!line) break;
        while (*line == ' ' || *line == '\t') line++;
        if (strncmp(line, "Corked: yes", 11) == 0) st.corked = true;
        else if (strncmp(line, "application.process.id = ", 25) == 0) quoted_prop(line, st.pid, sizeof(st.pid));
        else if (strncmp(line, "application.process.binary = ", 29) == 0) quoted_prop(line, st.bin, sizeof(st.bin));
        else if (strncmp(line, "application.name = ", 19) == 0) quoted_prop(line, st.name, sizeof(st.name));
    }
    free(raw);
    out[pos] = '\0';
    return pos;
}

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static char g_apps[HX_MIC_APPS_CAP];
static bool g_started = false, g_wanted = false;

static void *mic_apps_main(void *arg) {
    (void)arg;
    char now[HX_MIC_APPS_CAP];
    for (;;) {
        pthread_mutex_lock(&g_mu);
        while (!g_wanted) pthread_cond_wait(&g_cv, &g_mu);
        g_wanted = false;
        pthread_mutex_unlock(&g_mu);
        (void)hx_scan_mic_apps(now, sizeof(now));
        pthread_mutex_lock(&g_mu);
        memcpy(g_apps, now, sizeof(g_apps));
        pthread_mutex_unlock(&g_mu);
    }
    return NULL;
}

// Returns what the last look found and asks for another.
uint64_t hex_mac_active_mic_apps(uint8_t *out, uint64_t out_cap) {
    if (!out || out_cap == 0) return 0;
    pthread_mutex_lock(&g_mu);
    if (!g_started) {
        pthread_t th;
        if (pthread_create(&th, NULL, mic_apps_main, NULL) == 0) {
            (void)pthread_detach(th);
            g_started = true;
        }
    }
    g_wanted = true;
    pthread_cond_signal(&g_cv);
    uint64_t n = hx_write_utf8(g_apps, out, out_cap);
    pthread_mutex_unlock(&g_mu);
    return n;
}
