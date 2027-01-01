#import "hex_host.h"
#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <malloc/malloc.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

// Zero-initialized process-lifetime [dispatch_once_t, void *] anchors for the pure-Blood
// `pkg/objc` bridges (Blood has no mutable module-level statics).
uint64_t hex_mac_login_slot[2] = { 0, 0 };
uint64_t hex_mac_calendar_slot[2] = { 0, 0 };

// Shared by the microphone, hotkey, menu, ASR, AX and control-socket bridges.
static atomic_bool g_wake_pending = false;
static pthread_once_t g_tb_once = PTHREAD_ONCE_INIT;
static mach_timebase_info_data_t g_tb = { 1, 1 };

static void init_timebase(void) {
    mach_timebase_info(&g_tb);
    if (g_tb.denom == 0) {
        g_tb.numer = 1;
        g_tb.denom = 1;
    }
}

uint64_t hex_mac_now_ns(void) {
    pthread_once(&g_tb_once, init_timebase);
    return (uint64_t)((__uint128_t)mach_absolute_time() * g_tb.numer / g_tb.denom);
}

void hex_mac_wake_ui(void) {
    if (atomic_exchange_explicit(&g_wake_pending, true, memory_order_acq_rel)) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        atomic_store_explicit(&g_wake_pending, false, memory_order_release);
        if (!NSApp) return;
        @autoreleasepool {
            NSEvent *wake = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                               location:NSZeroPoint
                                          modifierFlags:0
                                              timestamp:0
                                           windowNumber:0
                                                context:nil
                                                subtype:0
                                                  data1:0
                                                  data2:0];
            if (wake) [NSApp postEvent:wake atStart:YES];
        }
    });
}

uint64_t hex_mac_epoch_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000uLL + (uint64_t)(ts.tv_nsec / 1000000L);
}

int64_t hex_mac_local_tz_offset_secs(int64_t epoch_secs) {
    time_t t = (time_t)epoch_secs;
    struct tm local_tm;
    if (!localtime_r(&t, &local_tm)) return 0;
    return (int64_t)local_tm.tm_gmtoff;
}

void hex_mac_sleep_ms(uint64_t ms) {
    struct timespec ts = { .tv_sec = (time_t)(ms / 1000uLL), .tv_nsec = (long)((ms % 1000uLL) * 1000000uLL) };
    nanosleep(&ts, NULL);
}

static bool valid_abs_app_path(const uint8_t *path, uint64_t len, char out[PATH_MAX]) {
    if (!path || len < 6 || len >= PATH_MAX) return false;
    if (memchr(path, 0, (size_t)len) != NULL) return false;
    if (path[0] != '/') return false;
    if (memcmp(path + len - 4, ".app", 4) != 0) return false;
    memcpy(out, path, (size_t)len);
    out[len] = '\0';
    return true;
}

uint64_t hex_mac_bundle_replaceable(const uint8_t *path, uint64_t len) {
    char buf[PATH_MAX];
    if (!valid_abs_app_path(path, len, buf)) return 0u;
    struct stat st;
    if (lstat(buf, &st) != 0 || !S_ISDIR(st.st_mode)) return 0u;
    char parent[PATH_MAX];
    memcpy(parent, buf, (size_t)len + 1);
    char *slash = strrchr(parent, '/');
    if (!slash) return 0u;
    if (slash == parent) {
        parent[1] = '\0';
    } else {
        *slash = '\0';
    }
    if (access(buf, W_OK) != 0 || access(parent, W_OK) != 0) return 0u;
    struct statfs sfs;
    if (statfs(parent, &sfs) != 0 || (sfs.f_flags & MNT_RDONLY) != 0) return 0u;
    return 1u;
}

uint64_t hex_mac_relaunch_bundle(const uint8_t *path, uint64_t len) {
    char buf[PATH_MAX];
    if (!valid_abs_app_path(path, len, buf)) return 0u;
    char pid_env[48];
    int pn = snprintf(pid_env, sizeof(pid_env), "HEX_PID=%ld", (long)getpid());
    if (pn <= 0 || (size_t)pn >= sizeof(pid_env)) return 0u;
    char bundle_env[PATH_MAX + 16];
    int bn = snprintf(bundle_env, sizeof(bundle_env), "HEX_BUNDLE=%s", buf);
    if (bn <= 0 || (size_t)bn >= sizeof(bundle_env)) return 0u;

    char sh[] = "/bin/sh";
    char flag[] = "-c";
    char script[] = "n=0; while [ \"$n\" -lt 150 ] && kill -0 \"$HEX_PID\" 2>/dev/null; do sleep 0.2; n=$((n+1)); done; exec /usr/bin/open \"$HEX_BUNDLE\"";
    char *argv[] = { sh, flag, script, NULL };
    char path_env[] = "PATH=/usr/bin:/bin:/usr/sbin:/sbin";
    char *envp[] = { path_env, pid_env, bundle_env, NULL };

    posix_spawnattr_t attr;
    if (posix_spawnattr_init(&attr) != 0) return 0u;
    short flags = POSIX_SPAWN_SETSID;
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif
    (void)posix_spawnattr_setflags(&attr, flags);

    posix_spawn_file_actions_t fa;
    if (posix_spawn_file_actions_init(&fa) != 0) {
        posix_spawnattr_destroy(&attr);
        return 0u;
    }
    (void)posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    (void)posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    (void)posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);

    pid_t child = 0;
    int rc = posix_spawn(&child, sh, &fa, &attr, argv, envp);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&attr);
    return rc == 0 ? 1u : 0u;
}

// ---- POSIX file & randomness helpers ----

static char *c_path(const uint8_t *path, uint64_t len) {
    if (!path || !len || len > 4096 || memchr(path, 0, (size_t)len)) return NULL;
    char *p = malloc((size_t)len + 1); if (!p) return NULL; memcpy(p, path, (size_t)len); p[len] = '\0'; return p;
}

uint64_t hex_mac_random_u64(void) { return ((uint64_t)arc4random() << 32) | (uint64_t)arc4random(); }
uint64_t hex_mac_write_file_atomic(const uint8_t *path, uint64_t path_len, const uint8_t *data, uint64_t data_len, uint64_t max_bytes, uint64_t follow_parent) {
    if ((data_len > 0 && !data) || data_len > max_bytes) return 0;
    char *p = c_path(path, path_len); if (!p) return 0;
    size_t plen = strlen(p);
    if (plen == 0 || p[plen - 1] == '/') { free(p); return 0; }
    char *sl = strrchr(p, '/');
    const char *dir = sl ? (sl == p ? "/" : p) : ".";
    const char *base = sl ? sl + 1 : p;
    if (!base[0] || !strcmp(base, ".") || !strcmp(base, "..")) { free(p); return 0; }
    if (sl && sl != p) *sl = '\0';
    int pflags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | (follow_parent ? 0 : O_NOFOLLOW);
    int pfd = open(dir, pflags);
    if (pfd < 0) { free(p); return 0; }
    char tmp[64];
    int fd = -1;
    for (int attempt = 0; attempt < 8 && fd < 0; attempt++) {
        snprintf(tmp, sizeof(tmp), ".hx-%u-%016llx.tmp", (unsigned)getpid(), (unsigned long long)hex_mac_random_u64());
        fd = openat(pfd, tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0 && errno != EEXIST) break;
    }
    if (fd < 0) { close(pfd); free(p); return 0; }
    int ok = 1;
    for (size_t off = 0; off < (size_t)data_len; ) {
        ssize_t n = write(fd, data + off, (size_t)data_len - off);
        if (n > 0) { off += (size_t)n; continue; }
        if (n < 0 && errno == EINTR) continue;
        ok = 0; break;
    }
    if (ok && fchmod(fd, 0600) != 0) ok = 0;
    if (ok) { while (fsync(fd) != 0) { if (errno == EINTR) continue; ok = 0; break; } }
    if (close(fd) != 0) ok = 0;
    struct stat dst;
    if (ok && fstatat(pfd, base, &dst, AT_SYMLINK_NOFOLLOW) == 0 && (S_ISLNK(dst.st_mode) || S_ISDIR(dst.st_mode))) ok = 0;
    if (ok && renameat(pfd, tmp, pfd, base) != 0) ok = 0;
    if (!ok) (void)unlinkat(pfd, tmp, 0);
    close(pfd); free(p);
    return ok ? 1 : 0;
}

// ---- The computer ----

uint64_t hex_mac_memory_bytes(void) {
    uint64_t bytes = 0;
    size_t len = sizeof(bytes);
    return sysctlbyname("hw.memsize", &bytes, &len, NULL, 0) == 0 && len == sizeof(bytes) ? bytes : 0;
}

void hex_mac_memory_trim(void) {
    (void)malloc_zone_pressure_relief(NULL, 0);
}

// ---- An error before there's a window to show it in ----

static CFStringRef copy_dialog_text(const uint8_t *text, uint64_t len) {
    if (!text || len == 0 || len > 4096u || memchr(text, 0, (size_t)len)) return NULL;
    return CFStringCreateWithBytes(kCFAllocatorDefault, text, (CFIndex)len, kCFStringEncodingUTF8, false);
}

uint64_t hex_mac_show_error(const uint8_t *title, uint64_t title_len, const uint8_t *body, uint64_t body_len) {
    CFStringRef t = copy_dialog_text(title, title_len), b = copy_dialog_text(body, body_len);
    uint64_t shown = 0;
    if (t && b) {
        CFOptionFlags answer = 0;
        shown = CFUserNotificationDisplayAlert(0, kCFUserNotificationStopAlertLevel, NULL, NULL, NULL,
                                               t, b, CFSTR("OK"), NULL, NULL, &answer) == 0 ? 1u : 0u;
    }
    if (t) CFRelease(t);
    if (b) CFRelease(b);
    return shown;
}

// ---- System appearance ----

uint64_t hex_mac_system_is_dark(void) {
    @autoreleasepool {
        NSString *style = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleInterfaceStyle"];
        return style && [style caseInsensitiveCompare:@"Dark"] == NSOrderedSame ? 1u : 0u;
    }
}
// Only Windows 11 paints a system backdrop behind the window.
uint64_t hex_mac_system_has_backdrop(void) { return 0; }
