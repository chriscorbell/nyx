// Internal declarations, libdbus-1 dlopen ABI, and a{sv} helpers for
// libs/hex_host/linux/portal_linux.c (and its unit tests).
// Zero compile-time dbus/dbus.h requirement and zero hard link dependency.
#ifndef HEX_LINUX_PORTAL_H
#define HEX_LINUX_PORTAL_H

#include <dlfcn.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#define HX_PORTAL_BUS_NAME      "org.freedesktop.portal.Desktop"
#define HX_PORTAL_OBJ_PATH      "/org/freedesktop/portal/desktop"
#define HX_PORTAL_RD_IFACE      "org.freedesktop.portal.RemoteDesktop"
#define HX_PORTAL_REQ_IFACE     "org.freedesktop.portal.Request"
#define HX_PORTAL_SESS_IFACE    "org.freedesktop.portal.Session"
#define HX_PORTAL_PROPS_IFACE   "org.freedesktop.DBus.Properties"
#define HX_PORTAL_KEYS_IFACE    "org.freedesktop.portal.GlobalShortcuts"
#define HX_PORTAL_HOST_IFACE    "org.freedesktop.host.portal.Registry"

// Orphic's desktop entry id: GNOME and KDE only offer global shortcuts to an app they can name.
#define HX_PORTAL_APP_ID        "com.chriscorbell.orphic"
#define HX_CANCEL_APP_ID        HX_PORTAL_APP_ID ".cancel"

#define HX_PORTAL_DEV_KEYBOARD          1u
#define HX_PORTAL_PERSIST_UNTIL_REVOKED 2u
#define HX_PORTAL_KEY_RELEASED          0u
#define HX_PORTAL_KEY_PRESSED           1u

#define HX_PORTAL_CHORD_NOT_SENT  0u
#define HX_PORTAL_CHORD_SENT      1u
#define HX_PORTAL_CHORD_AMBIGUOUS 2u

#define HX_PORTAL_EVDEV_LEFTCTRL  29
#define HX_PORTAL_EVDEV_LEFTSHIFT 42
#define HX_PORTAL_XK_CONTROL_L    0xffe3
#define HX_PORTAL_XK_SHIFT_L      0xffe1

#define HX_PORTAL_TOKEN_MAX      256u
#define HX_PORTAL_TOKEN_FILE_MAX 512u
#define HX_PORTAL_OBJPATH_CAP    512u
#define HX_PORTAL_SENDER_CAP     128u
#define HX_PORTAL_MAX_KEY_EVENTS 6u

#define HX_PORTAL_PROBE_TIMEOUT_MS  150
#define HX_PORTAL_CALL_TIMEOUT_MS   5000
#define HX_PORTAL_START_TIMEOUT_MS  60000
#define HX_PORTAL_KEY_TIMEOUT_MS    1000
#define HX_PORTAL_REL_TIMEOUT_MS    250
#define HX_PORTAL_CLOSE_TIMEOUT_MS  500

#define HX_PORTAL_PROBE_TTL_NS        (60uLL * 1000000000uLL)
#define HX_PORTAL_PROBE_RETRY_NS      (3uLL * 1000000000uLL)
#define HX_PORTAL_DENY_COOLDOWN_NS    (60uLL * 1000000000uLL)
#define HX_PORTAL_ERR_COOLDOWN_NS     (5uLL * 1000000000uLL)
#define HX_PORTAL_IDLE_NS             (15uLL * 1000000000uLL)
#define HX_PORTAL_CALLER_WAIT_NS      (600uLL * 1000000uLL)
#define HX_PORTAL_INFLIGHT_GRACE_NS   (50uLL * 1000000uLL)
#define HX_PORTAL_FOCUS_SETTLE_NS     (250uLL * 1000000uLL)
#define HX_PORTAL_DIALOG_THRESHOLD_NS (500uLL * 1000000uLL)

#define HX_DBUS_BUS_SESSION 0
#define HX_DBUS_TYPE_INVALID 0
#define HX_DBUS_TYPE_INT32   ((int)'i')
#define HX_DBUS_TYPE_UINT32  ((int)'u')
#define HX_DBUS_TYPE_UINT64  ((int)'t')
#define HX_DBUS_TYPE_STRING  ((int)'s')
#define HX_DBUS_TYPE_OBJPATH ((int)'o')
#define HX_DBUS_TYPE_ARRAY   ((int)'a')
#define HX_DBUS_TYPE_VARIANT ((int)'v')
#define HX_DBUS_TYPE_DICT    ((int)'e')
#define HX_DBUS_TYPE_STRUCT  ((int)'r')

// Oversized, pointer-aligned mirrors of libdbus-1's DBusError and DBusMessageIter
// (matching runtime_linux.c; DBusMessageIter is 72 bytes on LP64).
typedef struct {
    const char *name;
    const char *message;
    unsigned    flags;
    void       *pad[5];
} HxPortalDbusErr;

typedef struct {
    void    *d1;
    void    *d2;
    uint32_t d3;
    int      d4[9];
    void    *pad[4];
} HxPortalDbusIter;

typedef struct {
    void        (*err_init)(HxPortalDbusErr *);
    uint32_t    (*err_is_set)(const HxPortalDbusErr *);
    void        (*err_free)(HxPortalDbusErr *);
    void       *(*bus_get_private)(int, HxPortalDbusErr *);
    const char *(*bus_unique_name)(void *);
    void        (*bus_add_match)(void *, const char *, HxPortalDbusErr *);
    void        (*bus_remove_match)(void *, const char *, HxPortalDbusErr *);
    void        (*conn_set_exit)(void *, uint32_t);
    uint32_t    (*conn_is_connected)(void *);
    void       *(*conn_send_block)(void *, void *, int, HxPortalDbusErr *);
    uint32_t    (*conn_send)(void *, void *, uint32_t *);
    void        (*conn_flush)(void *);
    uint32_t    (*conn_rw)(void *, int);
    void       *(*conn_pop)(void *);
    void        (*conn_close)(void *);
    void        (*conn_unref)(void *);
    void       *(*msg_new_call)(const char *, const char *, const char *, const char *);
    uint32_t    (*msg_is_signal)(void *, const char *, const char *);
    const char *(*msg_get_path)(void *);
    uint32_t    (*msg_reply_serial)(void *);
    uint32_t    (*conn_get_fd)(void *, int *);
    void        (*msg_unref)(void *);
    uint32_t    (*iter_init)(void *, HxPortalDbusIter *);
    int         (*iter_arg_type)(HxPortalDbusIter *);
    uint32_t    (*iter_next)(HxPortalDbusIter *);
    void        (*iter_recurse)(HxPortalDbusIter *, HxPortalDbusIter *);
    void        (*iter_get_basic)(HxPortalDbusIter *, void *);
    void        (*iter_init_append)(void *, HxPortalDbusIter *);
    uint32_t    (*iter_append_basic)(HxPortalDbusIter *, int, const void *);
    uint32_t    (*iter_open)(HxPortalDbusIter *, int, const char *, HxPortalDbusIter *);
    uint32_t    (*iter_close)(HxPortalDbusIter *, HxPortalDbusIter *);
    void        (*iter_abandon)(HxPortalDbusIter *, HxPortalDbusIter *);
} HxPortalDbus;

// The shortcuts Orphic asks a desktop for, and the ids they go by.
enum { HX_KEY_DICTATE = 0, HX_KEY_PASTE_LAST, HX_KEY_CANCEL, HX_KEY_COUNT };
#define HX_KEY_TRIGGER_CAP 128u

static inline int hx_shortcut_index(const char *id) {
    if (!id) return -1;
    if (strcmp(id, "dictate") == 0) return HX_KEY_DICTATE;
    if (strcmp(id, "paste-last") == 0) return HX_KEY_PASTE_LAST;
    return strcmp(id, "cancel") == 0 ? HX_KEY_CANCEL : -1;
}

typedef struct {
    uint32_t code;
    bool     has_shortcuts;
    char     triggers[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP];
    bool     has_session_handle;
    char     session_handle[HX_PORTAL_OBJPATH_CAP];
    bool     has_devices;
    uint32_t devices;
    bool     has_restore_token;
    size_t   restore_token_len;
    char     restore_token[HX_PORTAL_TOKEN_MAX + 1u];
} HxPortalResponse;

typedef struct {
    int32_t  key;
    uint32_t state;
    bool     is_main;
} HxPortalKeyEvent;

typedef bool (*HxPortalNotifyFn)(void *ud, int32_t key, uint32_t state, bool is_recovery);

static inline bool hx_portal_load_sym(void *lib, const char *name, void *out, size_t sz) {
    _Static_assert(sizeof(void *) == sizeof(void (*)(void)), "POSIX dlsym pointer width");
    void *p = dlsym(lib, name);
    if (!p || sz != sizeof(p)) return false;
    memcpy(out, &p, sizeof(p));
    return true;
}

static inline bool hx_portal_dbus_bind(void *lib, HxPortalDbus *db) {
    memset(db, 0, sizeof(*db));
    uint32_t (*threads_init)(void) = NULL;
    if (hx_portal_load_sym(lib, "dbus_threads_init_default", &threads_init, sizeof(threads_init))) {
        (void)threads_init();
    }
#define HX_P_BIND(f, n) hx_portal_load_sym(lib, (n), &db->f, sizeof(db->f))
    bool ok =
        HX_P_BIND(err_init,          "dbus_error_init") &&
        HX_P_BIND(err_is_set,        "dbus_error_is_set") &&
        HX_P_BIND(err_free,          "dbus_error_free") &&
        HX_P_BIND(bus_get_private,   "dbus_bus_get_private") &&
        HX_P_BIND(bus_unique_name,   "dbus_bus_get_unique_name") &&
        HX_P_BIND(bus_add_match,     "dbus_bus_add_match") &&
        HX_P_BIND(bus_remove_match,  "dbus_bus_remove_match") &&
        HX_P_BIND(conn_set_exit,     "dbus_connection_set_exit_on_disconnect") &&
        HX_P_BIND(conn_is_connected, "dbus_connection_get_is_connected") &&
        HX_P_BIND(conn_send_block,   "dbus_connection_send_with_reply_and_block") &&
        HX_P_BIND(conn_send,         "dbus_connection_send") &&
        HX_P_BIND(conn_flush,        "dbus_connection_flush") &&
        HX_P_BIND(conn_rw,           "dbus_connection_read_write") &&
        HX_P_BIND(conn_pop,          "dbus_connection_pop_message") &&
        HX_P_BIND(conn_close,        "dbus_connection_close") &&
        HX_P_BIND(conn_unref,        "dbus_connection_unref") &&
        HX_P_BIND(msg_new_call,      "dbus_message_new_method_call") &&
        HX_P_BIND(msg_is_signal,     "dbus_message_is_signal") &&
        HX_P_BIND(msg_get_path,      "dbus_message_get_path") &&
        HX_P_BIND(msg_reply_serial,  "dbus_message_get_reply_serial") &&
        HX_P_BIND(conn_get_fd,       "dbus_connection_get_unix_fd") &&
        HX_P_BIND(msg_unref,         "dbus_message_unref") &&
        HX_P_BIND(iter_init,         "dbus_message_iter_init") &&
        HX_P_BIND(iter_arg_type,     "dbus_message_iter_get_arg_type") &&
        HX_P_BIND(iter_next,         "dbus_message_iter_next") &&
        HX_P_BIND(iter_recurse,      "dbus_message_iter_recurse") &&
        HX_P_BIND(iter_get_basic,    "dbus_message_iter_get_basic") &&
        HX_P_BIND(iter_init_append,  "dbus_message_iter_init_append") &&
        HX_P_BIND(iter_append_basic, "dbus_message_iter_append_basic") &&
        HX_P_BIND(iter_open,         "dbus_message_iter_open_container") &&
        HX_P_BIND(iter_close,        "dbus_message_iter_close_container") &&
        HX_P_BIND(iter_abandon,      "dbus_message_iter_abandon_container");
#undef HX_P_BIND
    return ok;
}

static inline bool hx_portal_dict_put_basic(const HxPortalDbus *db, HxPortalDbusIter *dict,
                                            const char *key, const char *sig, int type,
                                            const void *val) {
    HxPortalDbusIter entry, var;
    if (!db->iter_open(dict, HX_DBUS_TYPE_DICT, NULL, &entry)) return false;
    if (!db->iter_append_basic(&entry, HX_DBUS_TYPE_STRING, &key)) {
        db->iter_abandon(dict, &entry);
        return false;
    }
    if (!db->iter_open(&entry, HX_DBUS_TYPE_VARIANT, sig, &var)) {
        db->iter_abandon(dict, &entry);
        return false;
    }
    if (!db->iter_append_basic(&var, type, val)) {
        db->iter_abandon(&entry, &var);
        db->iter_abandon(dict, &entry);
        return false;
    }
    if (!db->iter_close(&entry, &var)) {
        db->iter_abandon(dict, &entry);
        return false;
    }
    return db->iter_close(dict, &entry) != 0;
}

static inline bool hx_portal_dict_put_str(const HxPortalDbus *db, HxPortalDbusIter *dict,
                                          const char *key, const char *val) {
    return hx_portal_dict_put_basic(db, dict, key, "s", HX_DBUS_TYPE_STRING, &val);
}

static inline bool hx_portal_dict_put_u32(const HxPortalDbus *db, HxPortalDbusIter *dict,
                                          const char *key, uint32_t val) {
    return hx_portal_dict_put_basic(db, dict, key, "u", HX_DBUS_TYPE_UINT32, &val);
}

static inline bool hx_portal_parse_variant_u32(const HxPortalDbus *db, void *msg, uint32_t *out) {
    HxPortalDbusIter it, var;
    if (!db || !msg || !out || !db->iter_init(msg, &it)) return false;
    if (db->iter_arg_type(&it) != HX_DBUS_TYPE_VARIANT) return false;
    db->iter_recurse(&it, &var);
    if (db->iter_arg_type(&var) != HX_DBUS_TYPE_UINT32) return false;
    db->iter_get_basic(&var, out);
    return true;
}

// Reads the keys a desktop gave each shortcut out of `a(sa{sv})`.
static inline void hx_portal_parse_shortcuts(const HxPortalDbus *db, HxPortalDbusIter *list,
                                             char out[HX_KEY_COUNT][HX_KEY_TRIGGER_CAP]) {
    HxPortalDbusIter arr;
    for (int i = 0; i < HX_KEY_COUNT; i++) out[i][0] = '\0';
    if (db->iter_arg_type(list) != HX_DBUS_TYPE_ARRAY) return;
    db->iter_recurse(list, &arr);
    for (; db->iter_arg_type(&arr) == HX_DBUS_TYPE_STRUCT; (void)db->iter_next(&arr)) {
        HxPortalDbusIter item, dict;
        const char *id = NULL;
        db->iter_recurse(&arr, &item);
        if (db->iter_arg_type(&item) != HX_DBUS_TYPE_STRING) continue;
        db->iter_get_basic(&item, &id);
        int which = hx_shortcut_index(id);
        if (which < 0 || !db->iter_next(&item) || db->iter_arg_type(&item) != HX_DBUS_TYPE_ARRAY) continue;
        db->iter_recurse(&item, &dict);
        for (; db->iter_arg_type(&dict) == HX_DBUS_TYPE_DICT; (void)db->iter_next(&dict)) {
            HxPortalDbusIter entry, var;
            const char *key = NULL, *val = NULL;
            db->iter_recurse(&dict, &entry);
            db->iter_get_basic(&entry, &key);
            if (!key || strcmp(key, "trigger_description") != 0 || !db->iter_next(&entry) ||
                db->iter_arg_type(&entry) != HX_DBUS_TYPE_VARIANT) continue;
            db->iter_recurse(&entry, &var);
            if (db->iter_arg_type(&var) != HX_DBUS_TYPE_STRING) continue;
            db->iter_get_basic(&var, &val);
            size_t n = val ? strlen(val) : 0;
            if (n > 0 && n < HX_KEY_TRIGGER_CAP) memcpy(out[which], val, n + 1u);
        }
    }
}

static inline bool hx_portal_parse_response(const HxPortalDbus *db, void *msg,
                                            HxPortalResponse *out) {
    if (!db || !msg || !out) return false;
    memset(out, 0, sizeof(*out));
    HxPortalDbusIter it, arr;
    if (!db->iter_init(msg, &it)) return false;
    if (db->iter_arg_type(&it) != HX_DBUS_TYPE_UINT32) return false;
    db->iter_get_basic(&it, &out->code);
    if (!db->iter_next(&it) || db->iter_arg_type(&it) != HX_DBUS_TYPE_ARRAY) return false;
    db->iter_recurse(&it, &arr);
    while (db->iter_arg_type(&arr) == HX_DBUS_TYPE_DICT) {
        HxPortalDbusIter entry, var;
        db->iter_recurse(&arr, &entry);
        if (db->iter_arg_type(&entry) == HX_DBUS_TYPE_STRING) {
            const char *k = NULL;
            db->iter_get_basic(&entry, &k);
            if (k && db->iter_next(&entry) && db->iter_arg_type(&entry) == HX_DBUS_TYPE_VARIANT) {
                db->iter_recurse(&entry, &var);
                int vt = db->iter_arg_type(&var);
                if (strcmp(k, "session_handle") == 0 &&
                    (vt == HX_DBUS_TYPE_STRING || vt == HX_DBUS_TYPE_OBJPATH)) {
                    const char *s = NULL;
                    db->iter_get_basic(&var, &s);
                    size_t n = s ? strlen(s) : 0;
                    if (s && n > 0 && n < sizeof(out->session_handle)) {
                        memcpy(out->session_handle, s, n + 1u);
                        out->has_session_handle = true;
                    }
                } else if (strcmp(k, "shortcuts") == 0 && vt == HX_DBUS_TYPE_ARRAY) {
                    hx_portal_parse_shortcuts(db, &var, out->triggers);
                    out->has_shortcuts = true;
                } else if (strcmp(k, "devices") == 0 && vt == HX_DBUS_TYPE_UINT32) {
                    db->iter_get_basic(&var, &out->devices);
                    out->has_devices = true;
                } else if (strcmp(k, "restore_token") == 0 && vt == HX_DBUS_TYPE_STRING) {
                    const char *s = NULL;
                    db->iter_get_basic(&var, &s);
                    size_t n = s ? strlen(s) : 0;
                    out->restore_token_len = n;
                    if (s && n > 0 && n <= HX_PORTAL_TOKEN_MAX) {
                        memcpy(out->restore_token, s, n + 1u);
                        out->has_restore_token = true;
                    }
                }
            }
        }
        (void)db->iter_next(&arr);
    }
    return db->iter_arg_type(&arr) == HX_DBUS_TYPE_INVALID;
}

static inline void *hx_portal_open_bus(const HxPortalDbus *db) {
    HxPortalDbusErr err;
    db->err_init(&err);
    void *conn = db->bus_get_private(HX_DBUS_BUS_SESSION, &err);
    db->err_free(&err);
    if (!conn) return NULL;
    db->conn_set_exit(conn, 0u);
    return conn;
}

static inline bool hx_portal_get_u32_prop_of(const HxPortalDbus *db, void *conn, const char *iface,
                                             const char *prop, int timeout_ms, uint32_t *out,
                                             char *err_out, size_t err_cap) {
    if (err_out && err_cap > 0) err_out[0] = '\0';
    void *msg = db->msg_new_call(HX_PORTAL_BUS_NAME, HX_PORTAL_OBJ_PATH,
                                 HX_PORTAL_PROPS_IFACE, "Get");
    if (!msg) return false;
    HxPortalDbusIter it;
    db->iter_init_append(msg, &it);
    if (!db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &iface) ||
        !db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &prop)) {
        db->msg_unref(msg);
        return false;
    }
    HxPortalDbusErr err;
    db->err_init(&err);
    void *reply = db->conn_send_block(conn, msg, timeout_ms, &err);
    db->msg_unref(msg);
    if (!reply && err_out && err_cap > 0 && db->err_is_set(&err) && err.name) {
        size_t n = strlen(err.name);
        if (n >= err_cap) n = err_cap - 1u;
        memcpy(err_out, err.name, n);
        err_out[n] = '\0';
    }
    db->err_free(&err);
    if (!reply) return false;
    bool ok = hx_portal_parse_variant_u32(db, reply, out);
    db->msg_unref(reply);
    return ok;
}

static inline bool hx_portal_get_u32_prop(const HxPortalDbus *db, void *conn,
                                          const char *prop, int timeout_ms, uint32_t *out,
                                          char *err_out, size_t err_cap) {
    return hx_portal_get_u32_prop_of(db, conn, HX_PORTAL_RD_IFACE, prop, timeout_ms, out, err_out, err_cap);
}

// Tells the portal which app this connection is, so its dialogs say Orphic and its answers are kept.
// False when the desktop has no entry by that id (or its portal is older than this call).
static inline bool hx_portal_register(const HxPortalDbus *db, void *conn, const char *app_id, int timeout_ms) {
    void *msg = db->msg_new_call(HX_PORTAL_BUS_NAME, HX_PORTAL_OBJ_PATH, HX_PORTAL_HOST_IFACE, "Register");
    if (!msg) return false;
    HxPortalDbusIter root, dict;
    db->iter_init_append(msg, &root);
    if (!db->iter_append_basic(&root, HX_DBUS_TYPE_STRING, &app_id) ||
        !db->iter_open(&root, HX_DBUS_TYPE_ARRAY, "{sv}", &dict) || !db->iter_close(&root, &dict)) {
        db->msg_unref(msg);
        return false;
    }
    HxPortalDbusErr err;
    db->err_init(&err);
    void *reply = db->conn_send_block(conn, msg, timeout_ms, &err);
    db->msg_unref(msg);
    db->err_free(&err);
    if (!reply) return false;
    db->msg_unref(reply);
    return true;
}

typedef struct {
    const char *key;
    const char *s;
    uint32_t    u;
    bool        is_u32;
} HxPortalOpt;

static inline bool hx_portal_put_opts(const HxPortalDbus *db, HxPortalDbusIter *root,
                                      const HxPortalOpt *opts, size_t nopts) {
    HxPortalDbusIter dict;
    if (!db->iter_open(root, HX_DBUS_TYPE_ARRAY, "{sv}", &dict)) return false;
    for (size_t i = 0; i < nopts; i++) {
        bool ok = opts[i].is_u32
                      ? hx_portal_dict_put_u32(db, &dict, opts[i].key, opts[i].u)
                      : hx_portal_dict_put_str(db, &dict, opts[i].key, opts[i].s);
        if (!ok) {
            db->iter_abandon(root, &dict);
            return false;
        }
    }
    return db->iter_close(root, &dict) != 0;
}

static inline void *hx_portal_build_call(const HxPortalDbus *db, const char *iface, const char *method,
                                         const char *sess, const char *parent_win,
                                         const HxPortalOpt *opts, size_t nopts) {
    void *msg = db->msg_new_call(HX_PORTAL_BUS_NAME, HX_PORTAL_OBJ_PATH, iface, method);
    if (!msg) return NULL;
    HxPortalDbusIter root;
    db->iter_init_append(msg, &root);
    if ((sess && !db->iter_append_basic(&root, HX_DBUS_TYPE_OBJPATH, &sess)) ||
        (parent_win && !db->iter_append_basic(&root, HX_DBUS_TYPE_STRING, &parent_win)) ||
        !hx_portal_put_opts(db, &root, opts, nopts)) {
        db->msg_unref(msg);
        return NULL;
    }
    return msg;
}

static inline void *hx_portal_build_rd_call(const HxPortalDbus *db, const char *method,
                                     const char *sess, const char *parent_win,
                                     const HxPortalOpt *opts, size_t nopts) {
    return hx_portal_build_call(db, HX_PORTAL_RD_IFACE, method, sess, parent_win, opts, nopts);
}

// A connection to the portal and the session open on it.
typedef struct {
    const HxPortalDbus *db;
    void               *conn;
    char                sender[HX_PORTAL_SENDER_CAP];
    char                handle[HX_PORTAL_OBJPATH_CAP];
    uint32_t            next_tok;
    bool                open;
    bool                keep_open;
    bool                prompted;
    uint64_t            last_used_ns;
    uint64_t            focus_ready_ns;
    const atomic_bool  *stop; // ends a wait early; NULL for the paste worker's own flag
} HxPortalSession;

const HxPortalDbus *hx_portal_dbus(void);
uint64_t hx_portal_mono_ns(void);
struct timespec hx_portal_ns_to_ts(uint64_t ns);
bool hx_portal_match_rule(const char *path, char *out, size_t cap);
void hx_portal_next_token(HxPortalSession *s, char *out, size_t cap);
void hx_portal_close_handle(const HxPortalDbus *db, void *conn, const char *handle);
// Sends `msg` (taking ownership) and waits for its Request::Response signal, or for `*stop`.
bool hx_portal_request(HxPortalSession *s, const char *method, void *msg,
                       const char *handle_tok, int timeout_ms, HxPortalResponse *resp);

// Pure and file-I/O helpers exposed for unit tests.
bool   hx_portal_has_session_bus(const char *addr, const char *xdg_runtime_dir);
bool   hx_portal_objpath_valid(const char *path);
bool   hx_portal_sanitize_sender(const char *unique_name, char *out, size_t out_cap);
bool   hx_portal_request_path(const char *sender, const char *token, char *out, size_t out_cap);
bool   hx_portal_token_valid(const char *token, size_t len);
bool   hx_portal_token_path_from_env(const char *bh_home, const char *xdg_state,
                                     const char *home, char *out, size_t out_cap);
bool   hx_portal_token_save(const char *path, const char *token);
bool   hx_portal_token_load(const char *path, char *out, size_t out_cap);
bool   hx_portal_token_clear(const char *path);
bool   hx_portal_keep_session_open(const char *xdg_desktop, const char *kde_full);
bool     hx_portal_use_keycode(bool is_kde, uint64_t evdev_code, uint64_t keysym);
uint64_t hx_portal_probe_ttl_ns(bool got_prop, const char *dbus_err_name);
size_t   hx_portal_build_chord(bool ctrl, bool shift, bool use_keycode,
                               uint32_t evdev_code, uint32_t keysym,
                               HxPortalKeyEvent out[HX_PORTAL_MAX_KEY_EVENTS]);
uint64_t hx_portal_run_keys(const HxPortalKeyEvent *events, size_t count,
                            HxPortalNotifyFn notify, void *ud);

// What the user said to Orphic pasting through the portal.
typedef enum { HX_PASTE_UNASKED = 0, HX_PASTE_ASKING, HX_PASTE_ALLOWED, HX_PASTE_REFUSED } HxPasteState;

// ---- Global shortcuts (shortcuts_linux.c) ----

typedef enum {
    HX_KEYS_OFF = 0,  // not asked yet
    HX_KEYS_ASKING,   // the desktop's dialog may be up
    HX_KEYS_BOUND,
    HX_KEYS_REFUSED,  // the user said no
    HX_KEYS_NO_ENTRY, // the desktop finds no entry for Orphic
    HX_KEYS_FAILED,
    HX_KEYS_NO_KEYS,  // allowed, but the desktop has no key for it
} HxKeysState;

// What comes with HX_KEY_AWAKE: no key, but the answer to hex_mac_linux_shortcuts_ping.
#define HX_KEY_AWAKE HX_KEY_COUNT

// `stamp_ms` is when the key moved by the desktop's own clock, or 0 when it didn't say.
typedef void (*HxKeysFn)(void *ud, uint64_t which, bool down, uint64_t stamp_ms);
typedef void (*HxKeysReadyFn)(void *ud, bool ready);

// Holds the session and reports its shortcuts until `stop` is set and `stop_fd` is readable, or
// until the desktop turns Orphic away. Returns at once unless hex_mac_linux_shortcuts_ask was called.
void hx_keys_run(int stop_fd, const atomic_bool *stop, HxKeysFn fn, HxKeysReadyFn ready, void *ud);
void hx_keys_test_reset(void);

// Shortcuts Orphic asks for together, and the app it is to the desktop while it does. GNOME keeps only
// the last list an app asked for, so shortcuts that come and go need an app of their own.
typedef struct {
    const char *app_id;
    int         first;
    int         count;
} HxKeysSet;

// Connects to the portal as `app_id`. HX_KEYS_OFF when that worked, or how it failed; `named` says
// whether the desktop has an entry for the app.
HxKeysState hx_keys_connect(HxPortalSession *s, const char *app_id, bool *named);
// Opens a session on `s` and asks for `set`, which may bring up the desktop's question.
HxKeysState hx_keys_bind(HxPortalSession *s, HxKeysSet set, bool named, int timeout_ms);
// Handles one message; false once the session or the portal behind it is gone.
bool hx_keys_signal(HxPortalSession *s, HxKeysSet set, void *msg, HxKeysFn fn, void *ud);
void hx_keys_close(HxPortalSession *s);
// The keys shortcut `which` has, in the desktop's words; "" for none.
void hx_keys_given(int which, char out[HX_KEY_TRIGGER_CAP]);
// Wakes the listener in hx_keys_run.
bool hx_keys_poke(void);

// ---- The key that cancels a dictation (cancel_linux.c) ----

// Its thread runs from the first yes to the shortcuts until the listener ends.
void hx_cancel_start(void);
void hx_cancel_stop(void);
// Holds the key while a dictation can be canceled, if the user allowed that.
void hx_cancel_hold(bool on);
// True once for a press.
bool hx_cancel_pressed(void);
void hx_cancel_test_reset(void);

// Stops the lazy worker thread (if started) and clears cached probe/cooldown state (for tests).
void   hx_portal_test_shutdown(void);

#endif
