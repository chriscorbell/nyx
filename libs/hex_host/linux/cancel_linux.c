// The key that cancels a dictation on Wayland, which is Escape unless the user picks another.
//
// The desktop takes a shortcut away from every other app, and they all need Escape. So Orphic holds
// this one only while there is a dictation to cancel. That takes an app entry of its own
// (HX_CANCEL_APP_ID): asked for with the other shortcuts, GNOME would bring its question up again
// each time. The user is asked once, and after that a bind takes a few milliseconds.
//
// It has a thread of its own as well, because the question can stay open for minutes, and
// dictating has to work meanwhile. A press goes to the listener's thread in shortcuts_linux.c.
#include "linux_util.h"
#include "portal_linux.h"
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <unistd.h>

#define HX_CANCEL_ASK_TIMEOUT_MS (30 * 60 * 1000)
// The answer is known by then, so a desktop that takes longer is asking again.
#define HX_CANCEL_HOLD_TIMEOUT_MS 5000
#define HX_CANCEL_ENTRY_TRIES     5
#define HX_CANCEL_ENTRY_WAIT_MS   700

static const HxKeysSet k_cancel = { HX_CANCEL_APP_ID, HX_KEY_CANCEL, 1 };

static atomic_uint g_state = HX_KEYS_OFF;
static atomic_uint g_changes = 0; // counts every time the desktop names another key
static atomic_bool g_ask = false;
static atomic_bool g_hold = false;
static atomic_bool g_pressed = false;
static atomic_bool g_quit = false;
static atomic_int  g_wake_fd = -1;
static atomic_int  g_entry_wait_ms = HX_CANCEL_ENTRY_WAIT_MS; // tests don't wait that long

static pthread_t g_thread; // only the listener's thread starts and ends it
static bool      g_running = false;

static void cancel_wake(void) {
    int fd = atomic_load_explicit(&g_wake_fd, memory_order_acquire);
    uint64_t one = 1;
    if (fd >= 0 && write(fd, &one, sizeof(one)) < 0) return;
}

static void cancel_set_state(HxKeysState st) {
    if (atomic_exchange_explicit(&g_state, (unsigned)st, memory_order_acq_rel) != (unsigned)st) hex_mac_wake_ui();
}

static bool cancel_quits(void) { return atomic_load_explicit(&g_quit, memory_order_acquire); }

static bool cancel_allowed(void) { return atomic_load_explicit(&g_state, memory_order_acquire) == (unsigned)HX_KEYS_BOUND; }

// Waits for something to do, or for the desktop. False when it was the time that ran out.
static bool cancel_wait(int bus_fd, int timeout_ms) {
    int wake = atomic_load_explicit(&g_wake_fd, memory_order_acquire);
    struct pollfd pfds[2] = { { wake, POLLIN, 0 }, { bus_fd, POLLIN, 0 } };
    if (poll(pfds, 2, timeout_ms) == 0) return false;
    uint64_t n;
    if ((pfds[0].revents & POLLIN) && read(wake, &n, sizeof(n)) < 0) return true;
    return true;
}

static void on_cancel(void *ud, uint64_t which, bool down, uint64_t stamp_ms) {
    (void)ud;
    (void)stamp_ms;
    if (which != HX_KEY_CANCEL || !down) return;
    atomic_store_explicit(&g_pressed, true, memory_order_release);
    (void)hx_keys_poke();
}

// Connects first if that's still to do, then asks for the key.
static HxKeysState cancel_bind(HxPortalSession *s, bool *named, int timeout_ms) {
    char before[HX_KEY_TRIGGER_CAP], after[HX_KEY_TRIGGER_CAP];
    s->stop = &g_quit;
    HxKeysState st = s->conn ? HX_KEYS_OFF : hx_keys_connect(s, k_cancel.app_id, named);
    if (st != HX_KEYS_OFF) return st;
    // Without an entry of its own, this list would take the place of the one with the shortcuts.
    if (!*named) return HX_KEYS_NO_ENTRY;
    hx_keys_given(HX_KEY_CANCEL, before);
    st = hx_keys_bind(s, k_cancel, *named, timeout_ms);
    if (st != HX_KEYS_BOUND) return st;
    hx_keys_given(HX_KEY_CANCEL, after);
    if (strcmp(before, after) != 0) {
        atomic_fetch_add_explicit(&g_changes, 1u, memory_order_release);
        hex_mac_wake_ui();
    }
    return after[0] ? HX_KEYS_BOUND : HX_KEYS_NO_KEYS;
}

static void cancel_ask(HxPortalSession *s, bool *named) {
    HxKeysState st = HX_KEYS_NO_ENTRY;
    // A desktop that was only just told about the entry may need a moment to notice.
    for (int i = 0; i < HX_CANCEL_ENTRY_TRIES && st == HX_KEYS_NO_ENTRY && !cancel_quits(); i++) {
        if (i > 0) (void)poll(NULL, 0, atomic_load_explicit(&g_entry_wait_ms, memory_order_relaxed));
        hx_keys_close(s);
        st = cancel_bind(s, named, HX_CANCEL_ASK_TIMEOUT_MS);
    }
    if (st != HX_KEYS_BOUND) hx_keys_close(s);
    if (cancel_quits()) st = HX_KEYS_OFF;
    else if (st != HX_KEYS_BOUND) fprintf(stderr, "orphic: shortcuts: cancel not bound state=%d\n", (int)st);
    // Switched off while the question was open, it stays off.
    unsigned asking = HX_KEYS_ASKING;
    if (atomic_compare_exchange_strong(&g_state, &asking, (unsigned)st)) hex_mac_wake_ui();
}

// Lets go of the key but stays connected, so that the next dictation gets it sooner.
static void cancel_release(HxPortalSession *s) {
    if (!s->handle[0]) return;
    hx_portal_close_handle(s->db, s->conn, s->handle);
    s->handle[0] = '\0';
}

// False once the desktop is gone.
static bool cancel_listen(HxPortalSession *s) {
    void *msg;
    if (!s->db->conn_rw(s->conn, 0)) return false;
    while ((msg = s->db->conn_pop(s->conn)) != NULL) {
        bool here = hx_keys_signal(s, k_cancel, msg, on_cancel, NULL);
        s->db->msg_unref(msg);
        if (!here) return false;
    }
    return true;
}

static void *cancel_main(void *arg) {
    HxPortalSession s;
    bool named = false;
    (void)arg;
    memset(&s, 0, sizeof(s));
    while (!cancel_quits()) {
        if (atomic_exchange_explicit(&g_ask, false, memory_order_acq_rel)) cancel_ask(&s, &named);
        bool hold = cancel_allowed() && atomic_load_explicit(&g_hold, memory_order_acquire);
        if (!hold) cancel_release(&s);
        if (hold && !s.handle[0]) {
            uint64_t from = hx_portal_mono_ns();
            HxKeysState st = cancel_bind(&s, &named, HX_CANCEL_HOLD_TIMEOUT_MS);
            if (st != HX_KEYS_BOUND) {
                hx_keys_close(&s);
                bool asks = hx_portal_mono_ns() - from >= HX_CANCEL_HOLD_TIMEOUT_MS * 1000000uLL;
                // Anything else can be a portal that restarts, so the next dictation tries again.
                if (st != HX_KEYS_FAILED || asks) cancel_set_state(st);
                atomic_store_explicit(&g_hold, false, memory_order_release);
            }
            continue;
        }
        if (s.conn && !cancel_listen(&s)) {
            hx_keys_close(&s);
            continue;
        }
        int fd = -1;
        if (s.conn && !s.db->conn_get_fd(s.conn, &fd)) fd = -1;
        (void)cancel_wait(fd, -1);
    }
    hx_keys_close(&s);
    return NULL;
}

void hx_cancel_start(void) {
    int none = -1;
    if (g_running) return;
    if (atomic_load_explicit(&g_wake_fd, memory_order_acquire) < 0) {
        int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (fd < 0) return;
        if (!atomic_compare_exchange_strong(&g_wake_fd, &none, fd)) close(fd);
    }
    atomic_store_explicit(&g_quit, false, memory_order_release);
    g_running = pthread_create(&g_thread, NULL, cancel_main, NULL) == 0;
}

void hx_cancel_stop(void) {
    if (!g_running) return;
    atomic_store_explicit(&g_quit, true, memory_order_release);
    cancel_wake();
    pthread_join(g_thread, NULL);
    g_running = false;
}

void hx_cancel_hold(bool on) {
    if (atomic_exchange_explicit(&g_hold, on, memory_order_acq_rel) != on) cancel_wake();
}

bool hx_cancel_pressed(void) { return atomic_exchange_explicit(&g_pressed, false, memory_order_acq_rel); }

// ---- Called from linux_desktop.blood ----

// 0 leaves the key alone, 1 holds it during dictations because the user said yes before, 2 asks.
uint64_t hex_mac_linux_cancel_key(uint64_t what) {
    if (what > 2u) return 0;
    atomic_store_explicit(&g_ask, what == 2u, memory_order_release);
    cancel_set_state(what == 0 ? HX_KEYS_OFF : what == 1u ? HX_KEYS_BOUND : HX_KEYS_ASKING);
    cancel_wake();
    return 1u;
}

// How far the answer has come in bits 0-3, and in bits 4-7 a count that goes up with another key.
uint64_t hex_mac_linux_cancel_state(void) {
    uint64_t changes = atomic_load_explicit(&g_changes, memory_order_acquire) & 0xFu;
    return (uint64_t)atomic_load_explicit(&g_state, memory_order_acquire) | (changes << 4);
}

void hx_cancel_test_reset(void) {
    hx_cancel_stop();
    atomic_store(&g_state, HX_KEYS_OFF);
    atomic_store(&g_ask, false);
    atomic_store(&g_hold, false);
    atomic_store(&g_pressed, false);
    atomic_store(&g_entry_wait_ms, 10);
}
