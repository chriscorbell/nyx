// Global shortcuts on Wayland through org.freedesktop.portal.GlobalShortcuts.
//
// A Wayland app can't see keys pressed in other apps, so the desktop watches Orphic's shortcuts for
// it: the user says yes once in the desktop's own dialog, and from then on the desktop says when
// they go down and up. This file only carries that across. What it means, down to a release the
// desktop never mentioned, is decided in src/hotkey/desktop.blood.
//
// Everything runs on the hotkey listener's thread (hotkey_linux.c), and only once
// hex_mac_linux_shortcuts_ask was called: the first bind may bring up the desktop's dialog.
#include "linux_util.h"
#include "portal_linux.h"
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <unistd.h>

#define HX_KEYS_ASK_TIMEOUT_MS   (30 * 60 * 1000)
#define HX_KEYS_PROBE_TIMEOUT_MS 400
#define HX_KEYS_RETRY_MS         3000
#define HX_KEYS_START_PROBE_MS   1000
#define HX_KEYS_START_TRIES      40 // two minutes

static const char *const k_ids[HX_KEY_COUNT]   = { "dictate", "paste-last", "cancel" };
static const char *const k_names[HX_KEY_COUNT] = { "Dictate", "Paste the last dictation", "Cancel while dictating" };
static const HxKeysSet   k_main                = { HX_PORTAL_APP_ID, HX_KEY_DICTATE, 2 };

static pthread_mutex_t g_keys_mu = PTHREAD_MUTEX_INITIALIZER;
static char            g_wanted[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP]; // what Orphic suggests
static char            g_given[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP];  // what the user settled on
static atomic_bool     g_asked = false;
static atomic_bool     g_configure = false;
static atomic_bool     g_ping = false;
static atomic_uint     g_state = HX_KEYS_OFF;
static atomic_uint     g_changes = 0; // counts every time the desktop names the keys
static atomic_int      g_poke_fd = -1;
static atomic_int      g_retry_ms = HX_KEYS_RETRY_MS; // tests don't wait that long

static void hx_keys_set_state(HxKeysState st) {
    if (atomic_exchange_explicit(&g_state, (unsigned)st, memory_order_acq_rel) != (unsigned)st) {
        hex_mac_wake_ui();
    }
}

static void hx_keys_take(HxKeysSet set, char given[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP]) {
    pthread_mutex_lock(&g_keys_mu);
    memcpy(g_given[set.first], given[set.first], (size_t)set.count * HX_KEY_TRIGGER_CAP);
    pthread_mutex_unlock(&g_keys_mu);
    if (set.first != k_main.first) return;
    atomic_fetch_add_explicit(&g_changes, 1u, memory_order_release);
    hex_mac_wake_ui();
}

void hx_keys_given(int which, char out[HX_KEY_TRIGGER_CAP]) {
    pthread_mutex_lock(&g_keys_mu);
    memcpy(out, g_given[which], HX_KEY_TRIGGER_CAP);
    pthread_mutex_unlock(&g_keys_mu);
}

static void hx_keys_add_match(HxPortalSession *s, const char *rule) {
    HxPortalDbusErr err;
    s->db->err_init(&err);
    s->db->bus_add_match(s->conn, rule, &err);
    s->db->err_free(&err);
}

// BindShortcuts(o session, a(sa{sv}) shortcuts, s parent_window, a{sv} options)
static void *hx_keys_build_bind(const HxPortalDbus *db, const char *sess, const char *htok, HxKeysSet set,
                                char wanted[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP]) {
    void *msg = db->msg_new_call(HX_PORTAL_BUS_NAME, HX_PORTAL_OBJ_PATH, HX_PORTAL_KEYS_IFACE, "BindShortcuts");
    if (!msg) return NULL;
    HxPortalDbusIter root, list;
    const char *parent = "";
    db->iter_init_append(msg, &root);
    bool ok = db->iter_append_basic(&root, HX_DBUS_TYPE_OBJPATH, &sess) &&
              db->iter_open(&root, HX_DBUS_TYPE_ARRAY, "(sa{sv})", &list);
    if (!ok) { db->msg_unref(msg); return NULL; }
    for (int i = set.first; ok && i < set.first + set.count; i++) {
        HxPortalOpt opts[2] = {
            { "description", k_names[i], 0, false },
            { "preferred_trigger", wanted[i], 0, false },
        };
        HxPortalDbusIter item;
        ok = db->iter_open(&list, HX_DBUS_TYPE_STRUCT, NULL, &item) != 0;
        if (!ok) break;
        ok = db->iter_append_basic(&item, HX_DBUS_TYPE_STRING, &k_ids[i]) &&
             hx_portal_put_opts(db, &item, opts, wanted[i][0] ? 2u : 1u);
        if (ok) ok = db->iter_close(&list, &item) != 0;
        else db->iter_abandon(&list, &item);
    }
    if (!ok) {
        db->iter_abandon(&root, &list);
        db->msg_unref(msg);
        return NULL;
    }
    HxPortalOpt opt = { "handle_token", htok, 0, false };
    if (!db->iter_close(&root, &list) || !db->iter_append_basic(&root, HX_DBUS_TYPE_STRING, &parent) ||
        !hx_portal_put_opts(db, &root, &opt, 1u)) {
        db->msg_unref(msg);
        return NULL;
    }
    return msg;
}

HxKeysState hx_keys_connect(HxPortalSession *s, const char *app_id, bool *named) {
    s->db = hx_portal_dbus();
    if (!s->db) return HX_KEYS_FAILED;
    s->conn = hx_portal_open_bus(s->db);
    if (!s->conn) return HX_KEYS_FAILED;
    if (!hx_portal_sanitize_sender(s->db->bus_unique_name(s->conn), s->sender, sizeof(s->sender))) return HX_KEYS_FAILED;
    *named = hx_portal_register(s->db, s->conn, app_id, HX_PORTAL_CALL_TIMEOUT_MS);
    hx_keys_add_match(s, "type='signal',sender='" HX_PORTAL_BUS_NAME "',interface='" HX_PORTAL_KEYS_IFACE "'");
    hx_keys_add_match(s, "type='signal',sender='" HX_PORTAL_BUS_NAME "',interface='" HX_PORTAL_SESS_IFACE "',member='Closed'");
    hx_keys_add_match(s, "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',"
                         "member='NameOwnerChanged',arg0='" HX_PORTAL_BUS_NAME "'");
    return HX_KEYS_OFF;
}

HxKeysState hx_keys_bind(HxPortalSession *s, HxKeysSet set, bool named, int timeout_ms) {
    char htok[64], stok[64];
    HxPortalResponse resp;
    hx_portal_next_token(s, htok, sizeof(htok));
    hx_portal_next_token(s, stok, sizeof(stok));
    HxPortalOpt create[2] = {
        { "handle_token", htok, 0, false },
        { "session_handle_token", stok, 0, false },
    };
    void *msg = hx_portal_build_call(s->db, HX_PORTAL_KEYS_IFACE, "CreateSession", NULL, NULL, create, 2u);
    bool got = hx_portal_request(s, "Shortcuts.CreateSession", msg, htok, HX_PORTAL_CALL_TIMEOUT_MS, &resp);
    if (!got || resp.code != 0 || !resp.has_session_handle || !hx_portal_objpath_valid(resp.session_handle)) {
        // GNOME turns away an app it has no desktop entry for.
        return named ? HX_KEYS_FAILED : HX_KEYS_NO_ENTRY;
    }
    hx_strlcpy(s->handle, resp.session_handle, sizeof(s->handle));

    char wanted[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP];
    pthread_mutex_lock(&g_keys_mu);
    memcpy(wanted, g_wanted, sizeof(wanted));
    pthread_mutex_unlock(&g_keys_mu);
    hx_portal_next_token(s, htok, sizeof(htok));
    msg = hx_keys_build_bind(s->db, s->handle, htok, set, wanted);
    if (!hx_portal_request(s, "BindShortcuts", msg, htok, timeout_ms, &resp)) return HX_KEYS_FAILED;
    if (resp.code != 0) return resp.code == 1u ? HX_KEYS_REFUSED : HX_KEYS_FAILED;
    hx_keys_take(set, resp.triggers);
    return HX_KEYS_BOUND;
}

static HxKeysState hx_keys_open(HxPortalSession *s) {
    bool named = false;
    HxKeysState st = hx_keys_connect(s, k_main.app_id, &named);
    return st == HX_KEYS_OFF ? hx_keys_bind(s, k_main, named, HX_KEYS_ASK_TIMEOUT_MS) : st;
}

bool hx_keys_signal(HxPortalSession *s, HxKeysSet set, void *msg, HxKeysFn fn, void *ud) {
    const HxPortalDbus *db = s->db;
    if (db->msg_is_signal(msg, "org.freedesktop.DBus", "NameOwnerChanged") ||
        db->msg_is_signal(msg, "org.freedesktop.DBus.Local", "Disconnected")) return false;
    if (db->msg_is_signal(msg, HX_PORTAL_SESS_IFACE, "Closed")) {
        const char *path = db->msg_get_path(msg);
        return !path || strcmp(path, s->handle) != 0;
    }
    bool down = db->msg_is_signal(msg, HX_PORTAL_KEYS_IFACE, "Activated") != 0;
    bool up = !down && db->msg_is_signal(msg, HX_PORTAL_KEYS_IFACE, "Deactivated") != 0;
    bool changed = !down && !up && db->msg_is_signal(msg, HX_PORTAL_KEYS_IFACE, "ShortcutsChanged") != 0;
    HxPortalDbusIter it;
    const char *sess = NULL;
    if ((!down && !up && !changed) || !db->iter_init(msg, &it) || db->iter_arg_type(&it) != HX_DBUS_TYPE_OBJPATH) return true;
    db->iter_get_basic(&it, &sess);
    if (!sess || strcmp(sess, s->handle) != 0 || !db->iter_next(&it)) return true;
    if (changed) {
        char given[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP];
        hx_portal_parse_shortcuts(db, &it, given);
        hx_keys_take(set, given);
        return true;
    }
    const char *id = NULL;
    uint64_t stamp_ms = 0;
    if (db->iter_arg_type(&it) == HX_DBUS_TYPE_STRING) db->iter_get_basic(&it, &id);
    if (db->iter_next(&it) && db->iter_arg_type(&it) == HX_DBUS_TYPE_UINT64) db->iter_get_basic(&it, &stamp_ms);
    int which = hx_shortcut_index(id);
    if (which >= 0) fn(ud, (uint64_t)which, down, stamp_ms);
    return true;
}

static void hx_keys_open_settings(HxPortalSession *s) {
    HxPortalDbusErr err;
    void *msg = hx_portal_build_call(s->db, HX_PORTAL_KEYS_IFACE, "ConfigureShortcuts", s->handle, "", NULL, 0);
    if (!msg) return;
    s->db->err_init(&err);
    void *reply = s->db->conn_send_block(s->conn, msg, HX_PORTAL_CALL_TIMEOUT_MS, &err);
    s->db->msg_unref(msg);
    if (!reply) fprintf(stderr, "orphic: shortcuts: ConfigureShortcuts err=%s\n", err.name ? err.name : "no_reply");
    s->db->err_free(&err);
    if (reply) s->db->msg_unref(reply);
}

// Asks GNOME Shell for a property, which it only answers between two frames, unlike a plain ping.
// Any answer will do, even that there's no such thing. 0 when it couldn't be sent.
static uint32_t hx_keys_ping(HxPortalSession *s) {
    const HxPortalDbus *db = s->db;
    const char *iface = "org.gnome.Shell", *prop = "ShellVersion";
    uint32_t serial = 0;
    HxPortalDbusIter it;
    void *msg = db->msg_new_call(iface, "/org/gnome/Shell", "org.freedesktop.DBus.Properties", "Get");
    if (!msg) return 0;
    db->iter_init_append(msg, &it);
    bool ok = db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &iface) &&
              db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &prop) && db->conn_send(s->conn, msg, &serial);
    db->msg_unref(msg);
    if (ok) db->conn_flush(s->conn);
    return ok ? serial : 0;
}

// Listens until `stop_fd` is readable (true) or the desktop lets go of the session (false).
static bool hx_keys_listen(HxPortalSession *s, int stop_fd, HxKeysFn fn, void *ud) {
    int fd = -1;
    uint32_t pinged = 0;
    if (!s->db->conn_get_fd(s->conn, &fd) || fd < 0) return false;
    atomic_store_explicit(&g_ping, false, memory_order_release);
    for (;;) {
        void *msg;
        if (!s->db->conn_rw(s->conn, 0)) return false;
        while ((msg = s->db->conn_pop(s->conn)) != NULL) {
            bool here = hx_keys_signal(s, k_main, msg, fn, ud);
            if (pinged && s->db->msg_reply_serial(msg) == pinged) {
                pinged = 0;
                fn(ud, HX_KEY_AWAKE, true, 0);
            }
            s->db->msg_unref(msg);
            if (!here) return false;
        }
        if (atomic_exchange_explicit(&g_configure, false, memory_order_acq_rel)) {
            hx_keys_open_settings(s);
            continue; // what arrived meanwhile is queued already, so don't wait for more first
        }
        if (!pinged && atomic_exchange_explicit(&g_ping, false, memory_order_acq_rel)) {
            pinged = hx_keys_ping(s);
            if (!pinged) fn(ud, HX_KEY_AWAKE, true, 0);
            continue;
        }
        // Passed on from here, because only one thread may add to the listener's events.
        if (hx_cancel_pressed()) fn(ud, HX_KEY_CANCEL, true, 0);
        int poke = atomic_load_explicit(&g_poke_fd, memory_order_acquire);
        struct pollfd pfds[3] = { { stop_fd, POLLIN, 0 }, { fd, POLLIN, 0 }, { poke, POLLIN, 0 } };
        if (poll(pfds, 3, -1) < 0 && errno != EINTR) return false;
        if (pfds[0].revents != 0) return true;
        if (pfds[2].revents & POLLIN) {
            uint64_t n;
            ssize_t rd = read(poke, &n, sizeof(n));
            (void)rd;
        }
    }
}

void hx_keys_close(HxPortalSession *s) {
    if (!s->conn) return;
    if (s->handle[0]) hx_portal_close_handle(s->db, s->conn, s->handle);
    s->db->conn_close(s->conn);
    s->db->conn_unref(s->conn);
    memset(s, 0, sizeof(*s));
}

static bool hx_keys_offered(int timeout_ms) {
    const HxPortalDbus *db = hx_portal_dbus();
    void *conn = db ? hx_portal_open_bus(db) : NULL;
    if (!conn) return false;
    uint32_t version = 0;
    bool ok = hx_portal_get_u32_prop_of(db, conn, HX_PORTAL_KEYS_IFACE, "version", timeout_ms, &version, NULL, 0);
    db->conn_close(conn);
    db->conn_unref(conn);
    return ok && version > 0;
}

// False when Orphic should stop listening instead.
static bool hx_keys_pause(int stop_fd) {
    struct pollfd pfd = { stop_fd, POLLIN, 0 };
    return poll(&pfd, 1, atomic_load_explicit(&g_retry_ms, memory_order_relaxed)) <= 0;
}

// When Orphic opens at login, the desktop's portal may still be starting. Giving up would leave the shortcuts dead
// until the next login.
static void hx_keys_await_portal(int stop_fd) {
    for (int i = 0; i < HX_KEYS_START_TRIES && !hx_keys_offered(HX_KEYS_START_PROBE_MS); i++) {
        if (!hx_keys_pause(stop_fd)) return;
    }
}

void hx_keys_run(int stop_fd, const atomic_bool *stop, HxKeysFn fn, HxKeysReadyFn ready, void *ud) {
    if (!atomic_load_explicit(&g_asked, memory_order_acquire) || !hx_is_wayland()) return;
    bool was_bound = false;
    hx_keys_set_state(HX_KEYS_ASKING);
    hx_keys_await_portal(stop_fd);
    while (!atomic_load_explicit(stop, memory_order_acquire)) {
        HxPortalSession s;
        memset(&s, 0, sizeof(s));
        s.stop = stop;
        if (!was_bound) hx_keys_set_state(HX_KEYS_ASKING);
        HxKeysState st = hx_keys_open(&s);
        bool stopped = false;
        if (st == HX_KEYS_BOUND) {
            if (!was_bound) hx_cancel_start();
            was_bound = true;
            ready(ud, true);
            hx_keys_set_state(HX_KEYS_BOUND);
            stopped = hx_keys_listen(&s, stop_fd, fn, ud);
            ready(ud, false);
        }
        hx_keys_close(&s);
        if (stopped || atomic_load_explicit(stop, memory_order_acquire)) break;
        if (!was_bound || st == HX_KEYS_REFUSED) {
            fprintf(stderr, "orphic: shortcuts: not bound state=%d\n", (int)st);
            atomic_store_explicit(&g_asked, false, memory_order_release); // never nag
            hx_cancel_stop();
            hx_keys_set_state(st);
            return;
        }
        // The portal restarted, after an update for example. It remembers the yes, so bind again.
        if (!hx_keys_pause(stop_fd)) break;
    }
    hx_cancel_stop();
    hx_keys_set_state(HX_KEYS_OFF);
}

// ---- Called from linux_desktop.blood ----

// Whether this desktop can watch shortcuts for Orphic.
uint64_t hex_mac_linux_shortcuts_offered(void) {
    return hx_is_wayland() && hx_keys_offered(HX_KEYS_PROBE_TIMEOUT_MS) ? 1u : 0u;
}

// Lets the next hotkey listener ask the desktop, suggesting these keys.
uint64_t hex_mac_linux_shortcuts_ask(const uint8_t *dictate, uint64_t dictate_len,
                                     const uint8_t *paste, uint64_t paste_len) {
    int none = -1;
    if (atomic_load_explicit(&g_poke_fd, memory_order_acquire) < 0) {
        int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (fd >= 0 && !atomic_compare_exchange_strong(&g_poke_fd, &none, fd)) close(fd);
    }
    pthread_mutex_lock(&g_keys_mu);
    if (!hx_copy_cstr(dictate, dictate_len, g_wanted[HX_KEY_DICTATE], HX_KEY_TRIGGER_CAP)) g_wanted[HX_KEY_DICTATE][0] = '\0';
    if (!hx_copy_cstr(paste, paste_len, g_wanted[HX_KEY_PASTE_LAST], HX_KEY_TRIGGER_CAP)) g_wanted[HX_KEY_PASTE_LAST][0] = '\0';
    hx_strlcpy(g_wanted[HX_KEY_CANCEL], "Escape", HX_KEY_TRIGGER_CAP);
    pthread_mutex_unlock(&g_keys_mu);
    atomic_store_explicit(&g_asked, true, memory_order_release);
    return 1u;
}

uint64_t hex_mac_linux_shortcuts_state(void) {
    return (uint64_t)atomic_load_explicit(&g_state, memory_order_acquire);
}

uint64_t hex_mac_linux_shortcuts_changes(void) {
    return (uint64_t)(atomic_load_explicit(&g_changes, memory_order_acquire) & 0xFFFFu);
}

// The keys the user gave shortcut `which`, in the desktop's words.
uint64_t hex_mac_linux_shortcuts_keys(uint64_t which, uint8_t *out, uint64_t cap) {
    if (which >= HX_KEY_COUNT || !out || cap == 0) return 0;
    char keys[HX_KEY_TRIGGER_CAP];
    hx_keys_given((int)which, keys);
    return hx_write_utf8(keys, out, cap);
}

bool hx_keys_poke(void) {
    int poke = atomic_load_explicit(&g_poke_fd, memory_order_acquire);
    uint64_t one = 1;
    return poke >= 0 && write(poke, &one, sizeof(one)) == (ssize_t)sizeof(one);
}

// Has the listener report HX_KEY_AWAKE once the desktop is done with whatever keeps it busy.
uint64_t hex_mac_linux_shortcuts_ping(void) {
    if (hex_mac_linux_shortcuts_state() != HX_KEYS_BOUND) return 0;
    atomic_store_explicit(&g_ping, true, memory_order_release);
    return hx_keys_poke() ? 1u : 0u;
}

// Opens the desktop's own page for changing Orphic's shortcuts.
uint64_t hex_mac_linux_shortcuts_configure(void) {
    if (hex_mac_linux_shortcuts_state() != HX_KEYS_BOUND) return 0;
    atomic_store_explicit(&g_configure, true, memory_order_release);
    return hx_keys_poke() ? 1u : 0u;
}

void hx_keys_test_reset(void) {
    pthread_mutex_lock(&g_keys_mu);
    memset(g_wanted, 0, sizeof(g_wanted));
    memset(g_given, 0, sizeof(g_given));
    pthread_mutex_unlock(&g_keys_mu);
    atomic_store(&g_asked, false);
    atomic_store(&g_configure, false);
    atomic_store(&g_ping, false);
    atomic_store(&g_state, HX_KEYS_OFF);
    atomic_store(&g_retry_ms, 20);
    hx_cancel_test_reset();
}
