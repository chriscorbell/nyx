// Reads call windows through AT-SPI, the accessibility service Linux desktops share: the people in
// a call, for speaker names, and the page a browser shows, to tell which service a call is on.
// It only lists what's there. libs/hex_host/call_watch.blood makes sense of it.
//
// A browser takes part only if the service was on when it started, and it fills in its pages once
// something asks for an element's attributes.
#include "linux_util.h"
#include "portal_linux.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HX_AT_BUS        "org.a11y.Bus"
#define HX_AT_BUS_PATH   "/org/a11y/bus"
#define HX_AT_STATUS     "org.a11y.Status"
#define HX_AT_REGISTRY   "org.a11y.atspi.Registry"
#define HX_AT_ROOT       "/org/a11y/atspi/accessible/root"
#define HX_AT_ELEMENT    "org.a11y.atspi.Accessible"
#define HX_AT_COLLECTION "org.a11y.atspi.Collection"
#define HX_AT_DOCUMENT   "org.a11y.atspi.Document"

#define HX_AT_ROLE_MENU_ITEM  35u
#define HX_AT_ROLE_TABLE_CELL 56u
#define HX_AT_ROLE_TOOL_BAR   63u
#define HX_AT_ROLE_DOCUMENT   95u
#define HX_AT_ROLE_STATIC     116u

#define HX_AT_TYPE_BOOL       ((int)'b')
#define HX_AT_CALL_MS         250
#define HX_AT_LOOK_MS         400u
#define HX_AT_FIND_MS         1000u
#define HX_AT_FIND_AGAIN_MS   2000u
#define HX_AT_MAX_WINDOWS     4u
#define HX_AT_MAX_APPS        96u
#define HX_AT_MAX_TILES       128u
#define HX_AT_MAX_BARS        16u
#define HX_AT_MAX_BAR_TEXTS   8u
#define HX_AT_MAX_CHILDREN    64u
#define HX_AT_MAX_DEPTH       16u

typedef struct {
    char bus[64];
    char path[160];
} HxAtRef;

typedef struct {
    const HxPortalDbus *db;
    void               *conn;
    uint64_t            deadline_ns;
    bool                incomplete; // Time ran out, or something went away while it was read.
    HxAtRef             windows[HX_AT_MAX_WINDOWS];
    size_t              window_count;
    uint64_t            find_again_ns;
    uint8_t            *out;
    uint64_t            cap, pos;
} HxAt;

typedef struct {
    void    *(*open_private)(const char *, HxPortalDbusErr *);
    uint32_t (*bus_register)(void *, HxPortalDbusErr *);
} HxAtBus;

// ---- Messages ----

static uint64_t at_ms_from_now(uint64_t ms) { return hx_portal_mono_ns() + ms * 1000000uLL; }

// Sends `msg`, which it takes, and returns the answer or NULL.
static void *at_send(HxAt *a, void *msg) {
    uint64_t now = hx_portal_mono_ns();
    if (!msg || now >= a->deadline_ns) {
        if (msg) a->db->msg_unref(msg);
        a->incomplete = true;
        return NULL;
    }
    uint64_t left_ms = (a->deadline_ns - now) / 1000000uLL + 1u;
    HxPortalDbusErr err;
    a->db->err_init(&err);
    void *reply = a->db->conn_send_block(a->conn, msg, left_ms < HX_AT_CALL_MS ? (int)left_ms : HX_AT_CALL_MS, &err);
    a->db->msg_unref(msg);
    a->db->err_free(&err);
    if (!reply) a->incomplete = true;
    return reply;
}

// Calls a method that takes up to two strings.
static void *at_call(HxAt *a, const HxAtRef *r, const char *iface, const char *method, const char *s1, const char *s2) {
    void *msg = a->db->msg_new_call(r->bus, r->path, iface, method);
    HxPortalDbusIter it;
    if (msg) a->db->iter_init_append(msg, &it);
    const char *args[2] = { s1, s2 };
    for (int i = 0; msg && i < 2 && args[i]; i++) {
        if (!a->db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &args[i])) {
            a->db->msg_unref(msg);
            msg = NULL;
        }
    }
    return at_send(a, msg);
}

static void at_free(const HxAt *a, void *reply) { if (reply) a->db->msg_unref(reply); }

// Copies one line of text: tabs and line breaks separate the fields and lines of the list.
static void at_copy(char *out, size_t cap, const char *s) {
    hx_strlcpy(out, s ? s : "", cap);
    size_t n = strlen(out);
    while (n > 0 && ((uint8_t)out[n - 1] & 0xC0u) == 0x80u) n--;
    // Drops a character the end cut in two.
    if (n > 0 && strlen(out) == cap - 1 && (uint8_t)out[n - 1] >= 0xC0u) out[n - 1] = '\0';
    hx_sanitize_tsv(out);
}

// Reads a string, or one inside a variant.
static bool at_text(const HxAt *a, void *reply, char *out, size_t cap) {
    out[0] = '\0';
    HxPortalDbusIter it, var;
    if (!reply || !a->db->iter_init(reply, &it)) return false;
    if (a->db->iter_arg_type(&it) == HX_DBUS_TYPE_VARIANT) {
        a->db->iter_recurse(&it, &var);
        it = var;
    }
    if (a->db->iter_arg_type(&it) != HX_DBUS_TYPE_STRING) return false;
    const char *s = NULL;
    a->db->iter_get_basic(&it, &s);
    at_copy(out, cap, s);
    return true;
}

static uint32_t at_number(const HxAt *a, void *reply) {
    HxPortalDbusIter it;
    uint32_t n = 0;
    if (!reply || !a->db->iter_init(reply, &it) || a->db->iter_arg_type(&it) != HX_DBUS_TYPE_UINT32) return 0;
    a->db->iter_get_basic(&it, &n);
    return n;
}

// Reads a list of elements, each a bus name and a path.
static size_t at_refs(const HxAt *a, void *reply, HxAtRef *out, size_t cap) {
    HxPortalDbusIter it, arr;
    size_t n = 0;
    if (!reply || !a->db->iter_init(reply, &it) || a->db->iter_arg_type(&it) != HX_DBUS_TYPE_ARRAY) return 0;
    a->db->iter_recurse(&it, &arr);
    for (; n < cap && a->db->iter_arg_type(&arr) == HX_DBUS_TYPE_STRUCT; (void)a->db->iter_next(&arr)) {
        HxPortalDbusIter ref;
        const char *bus = NULL, *path = NULL;
        a->db->iter_recurse(&arr, &ref);
        if (a->db->iter_arg_type(&ref) != HX_DBUS_TYPE_STRING) continue;
        a->db->iter_get_basic(&ref, &bus);
        if (!a->db->iter_next(&ref) || a->db->iter_arg_type(&ref) != HX_DBUS_TYPE_OBJPATH) continue;
        a->db->iter_get_basic(&ref, &path);
        if (!bus || !path || strlen(bus) >= sizeof(out[n].bus) || strlen(path) >= sizeof(out[n].path)) continue;
        hx_strlcpy(out[n].bus, bus, sizeof(out[n].bus));
        hx_strlcpy(out[n++].path, path, sizeof(out[0].path));
    }
    return n;
}

// Reads the values of two keys out of a list of attributes.
static void at_attributes(const HxAt *a, void *reply, const char *k1, char *v1, size_t c1, const char *k2, char *v2, size_t c2) {
    HxPortalDbusIter it, dict;
    v1[0] = v2[0] = '\0';
    if (!reply || !a->db->iter_init(reply, &it) || a->db->iter_arg_type(&it) != HX_DBUS_TYPE_ARRAY) return;
    a->db->iter_recurse(&it, &dict);
    for (; a->db->iter_arg_type(&dict) == HX_DBUS_TYPE_DICT; (void)a->db->iter_next(&dict)) {
        HxPortalDbusIter entry;
        const char *key = NULL, *val = NULL;
        a->db->iter_recurse(&dict, &entry);
        if (a->db->iter_arg_type(&entry) != HX_DBUS_TYPE_STRING) continue;
        a->db->iter_get_basic(&entry, &key);
        if (!a->db->iter_next(&entry) || a->db->iter_arg_type(&entry) != HX_DBUS_TYPE_STRING) continue;
        a->db->iter_get_basic(&entry, &val);
        if (key && strcmp(key, k1) == 0) at_copy(v1, c1, val);
        else if (key && strcmp(key, k2) == 0) at_copy(v2, c2, val);
    }
}

// ---- Asking for elements ----

static size_t at_children(HxAt *a, const HxAtRef *r, HxAtRef *out, size_t cap) {
    void *reply = at_call(a, r, HX_AT_ELEMENT, "GetChildren", NULL, NULL);
    size_t n = at_refs(a, reply, out, cap);
    at_free(a, reply);
    return n;
}

static bool at_name(HxAt *a, const HxAtRef *r, char *out, size_t cap) {
    void *reply = at_call(a, r, HX_PORTAL_PROPS_IFACE, "Get", HX_AT_ELEMENT, "Name");
    bool ok = at_text(a, reply, out, cap);
    at_free(a, reply);
    return ok;
}

static bool at_put_ints(const HxPortalDbus *db, HxPortalDbusIter *it, const int32_t *vals, size_t n) {
    HxPortalDbusIter arr;
    if (!db->iter_open(it, HX_DBUS_TYPE_ARRAY, "i", &arr)) return false;
    bool ok = true;
    for (size_t i = 0; i < n; i++) ok = db->iter_append_basic(&arr, HX_DBUS_TYPE_INT32, &vals[i]) && ok;
    return db->iter_close(it, &arr) && ok;
}

// Asks for the elements under `r` with a role.
static size_t at_find(HxAt *a, const HxAtRef *r, uint32_t role, HxAtRef *out, size_t cap) {
    const HxPortalDbus *db = a->db;
    void *msg = db->msg_new_call(r->bus, r->path, HX_AT_COLLECTION, "GetMatches");
    if (!msg) return 0;
    // How a list of wanted things matches: all of them, or any.
    const int32_t all = 1, any = 2, none_wanted[4] = { 0 }, limit = (int32_t)cap;
    const uint32_t no = 0, yes = 1, in_order = 1;
    int32_t roles[4] = { 0 };
    roles[role / 32u] = (int32_t)(1u << (role % 32u));
    HxPortalDbusIter it, rule, list;
    db->iter_init_append(msg, &it);
    bool ok = db->iter_open(&it, HX_DBUS_TYPE_STRUCT, NULL, &rule) != 0;
    ok = ok && at_put_ints(db, &rule, none_wanted, 2) && db->iter_append_basic(&rule, HX_DBUS_TYPE_INT32, &all);
    ok = ok && db->iter_open(&rule, HX_DBUS_TYPE_ARRAY, "{ss}", &list);
    ok = ok && db->iter_close(&rule, &list) && db->iter_append_basic(&rule, HX_DBUS_TYPE_INT32, &all);
    ok = ok && at_put_ints(db, &rule, roles, 4) && db->iter_append_basic(&rule, HX_DBUS_TYPE_INT32, &any);
    ok = ok && db->iter_open(&rule, HX_DBUS_TYPE_ARRAY, "s", &list) && db->iter_close(&rule, &list);
    ok = ok && db->iter_append_basic(&rule, HX_DBUS_TYPE_INT32, &all) && db->iter_append_basic(&rule, HX_AT_TYPE_BOOL, &no);
    ok = ok && db->iter_close(&it, &rule) && db->iter_append_basic(&it, HX_DBUS_TYPE_UINT32, &in_order);
    ok = ok && db->iter_append_basic(&it, HX_DBUS_TYPE_INT32, &limit) && db->iter_append_basic(&it, HX_AT_TYPE_BOOL, &yes);
    if (!ok) {
        db->msg_unref(msg);
        return 0;
    }
    void *reply = at_send(a, msg);
    size_t n = at_refs(a, reply, out, cap);
    at_free(a, reply);
    return n;
}

// ---- Writing the list ----

__attribute__((format(printf, 2, 3)))
static void at_print(HxAt *a, const char *fmt, ...) {
    if (a->pos >= a->cap) return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf((char *)a->out + a->pos, (size_t)(a->cap - a->pos), fmt, args);
    va_end(args);
    if (n < 0 || (uint64_t)n >= a->cap - a->pos) {
        a->incomplete = true;
        a->pos = a->cap;
    } else {
        a->pos += (uint64_t)n;
    }
}

// Writes an element and everything in it. `kind` is what the search found it as, or 0.
static void at_put(HxAt *a, const HxAtRef *r, size_t win, unsigned depth, char kind) {
    if (a->incomplete || depth > HX_AT_MAX_DEPTH) return;
    HxAtRef *kids = malloc(HX_AT_MAX_CHILDREN * sizeof(*kids));
    if (!kids) { a->incomplete = true; return; }
    size_t n = at_children(a, r, kids, HX_AT_MAX_CHILDREN);
    char cls[1536] = "", id[256] = "", name[512] = "";
    if (!kind && n == 0) {
        void *reply = at_call(a, r, HX_AT_ELEMENT, "GetRole", NULL, NULL);
        if (at_number(a, reply) == HX_AT_ROLE_STATIC) kind = 't';
        at_free(a, reply);
    }
    if (kind != 't') {
        void *reply = at_call(a, r, HX_AT_ELEMENT, "GetAttributes", NULL, NULL);
        at_attributes(a, reply, "class", cls, sizeof(cls), "id", id, sizeof(id));
        at_free(a, reply);
    }
    if (kind) (void)at_name(a, r, name, sizeof(name));
    at_print(a, "E\t%zu\t%u\t%c\t%s\t%s\t%s\n", win, depth, kind ? kind : 'g', cls, id, name);
    for (size_t i = 0; i < n; i++) at_put(a, &kids[i], win, depth + 1u, 0);
    free(kids);
}

// Writes the texts in each toolbar of a window. One of them is Teams' clock.
static void at_put_bars(HxAt *a, const HxAtRef *window, size_t win) {
    HxAtRef bars[HX_AT_MAX_BARS], texts[HX_AT_MAX_BAR_TEXTS];
    size_t n = at_find(a, window, HX_AT_ROLE_TOOL_BAR, bars, HX_AT_MAX_BARS);
    for (size_t i = 0; i < n; i++) {
        at_print(a, "E\t%zu\t0\tk\t\t\t\n", win);
        size_t count = at_find(a, &bars[i], HX_AT_ROLE_STATIC, texts, HX_AT_MAX_BAR_TEXTS);
        for (size_t k = 0; k < count; k++) {
            char name[512] = "";
            if (at_name(a, &texts[k], name, sizeof(name))) at_print(a, "E\t%zu\t1\tt\t\t\t%s\n", win, name);
        }
    }
}

// ---- Connection ----

static bool at_bus_functions(HxAtBus *out) {
    void *lib = dlopen("libdbus-1.so.3", RTLD_LAZY | RTLD_LOCAL | RTLD_NODELETE);
    if (!lib) return false;
    bool ok = hx_portal_load_sym(lib, "dbus_connection_open_private", &out->open_private, sizeof(out->open_private)) &&
              hx_portal_load_sym(lib, "dbus_bus_register", &out->bus_register, sizeof(out->bus_register));
    (void)dlclose(lib);
    return ok;
}

static void at_close(HxAt *a) {
    if (a->conn) {
        a->db->conn_close(a->conn);
        a->db->conn_unref(a->conn);
    }
    a->conn = NULL;
    a->window_count = 0;
    a->find_again_ns = 0;
}

// The service has a bus of its own, and the desktop's bus knows where it is.
static bool at_open(HxAt *a) {
    if (a->conn && a->db->conn_is_connected(a->conn)) return true;
    at_close(a);
    HxAtBus bus;
    a->db = hx_portal_dbus();
    if (!a->db || !at_bus_functions(&bus)) return false;
    a->conn = hx_portal_open_bus(a->db);
    if (!a->conn) return false;
    static const HxAtRef service = { HX_AT_BUS, HX_AT_BUS_PATH };
    char address[512];
    void *reply = at_call(a, &service, HX_AT_BUS, "GetAddress", NULL, NULL);
    bool ok = at_text(a, reply, address, sizeof(address));
    at_free(a, reply);
    at_close(a);
    if (!ok) return false;
    HxPortalDbusErr err;
    a->db->err_init(&err);
    a->conn = bus.open_private(address, &err);
    if (a->conn) a->db->conn_set_exit(a->conn, 0u);
    ok = a->conn && bus.bus_register(a->conn, &err);
    a->db->err_free(&err);
    if (!ok) at_close(a);
    return ok;
}

// ---- Windows ----

// Lists the windows of apps with `word` in their name, and with `titles` also those with it in the title.
static size_t at_windows(HxAt *a, const char *word, bool titles, HxAtRef *out, size_t cap) {
    static const HxAtRef root = { HX_AT_REGISTRY, HX_AT_ROOT };
    HxAtRef *apps = malloc(HX_AT_MAX_APPS * sizeof(*apps));
    if (!apps) return 0;
    size_t found = 0, n = at_children(a, &root, apps, HX_AT_MAX_APPS);
    for (size_t i = 0; i < n && found < cap; i++) {
        char name[512];
        bool own = at_name(a, &apps[i], name, sizeof(name)) && strcasestr(name, word);
        if (!own && !titles) continue;
        HxAtRef frames[16];
        size_t count = at_children(a, &apps[i], frames, 16);
        for (size_t k = 0; k < count && found < cap; k++) {
            if (!own && (!at_name(a, &frames[k], name, sizeof(name)) || !strstr(name, word))) continue;
            out[found++] = frames[k];
        }
    }
    free(apps);
    return found;
}

// Asking for a window's attributes makes a browser fill in its page.
static void at_wake(HxAt *a, const HxAtRef *window) { at_free(a, at_call(a, window, HX_AT_ELEMENT, "GetAttributes", NULL, NULL)); }

// Used by one thread at a time, which is the one that watches calls.
static HxAt g_watch;

uint64_t hex_mac_call_look(uint64_t teams, uint8_t *out, uint64_t cap) {
    HxAt *a = &g_watch;
    if (!out || cap < 256u) return 0;
    a->out = out;
    a->cap = cap;
    a->pos = 0;
    a->deadline_ns = at_ms_from_now(HX_AT_FIND_MS);
    if (!at_open(a)) return 0;
    if (a->window_count == 0 && hx_portal_mono_ns() >= a->find_again_ns) {
        a->window_count = at_windows(a, teams ? "Teams" : "Slack", true, a->windows, HX_AT_MAX_WINDOWS);
        a->find_again_ns = at_ms_from_now(HX_AT_FIND_AGAIN_MS);
        for (size_t i = 0; i < a->window_count; i++) at_wake(a, &a->windows[i]);
    }
    a->incomplete = false;
    a->deadline_ns = at_ms_from_now(HX_AT_LOOK_MS);
    HxAtRef *tiles = malloc(HX_AT_MAX_TILES * sizeof(*tiles));
    if (!tiles) return 0;
    size_t seen = 0;
    for (size_t w = 0; w < a->window_count; w++) {
        uint32_t role = teams ? HX_AT_ROLE_MENU_ITEM : HX_AT_ROLE_TABLE_CELL;
        size_t n = at_find(a, &a->windows[w], role, tiles, HX_AT_MAX_TILES);
        if (n == 0) continue;
        seen += n;
        // A Linux app doesn't tell whether its window is in sight, so Teams' clock has to.
        at_print(a, "W\t%zu\t0\t0\n", w);
        for (size_t i = 0; i < n; i++) at_put(a, &tiles[i], w, 0, teams ? 'm' : 'c');
        if (teams) at_put_bars(a, &a->windows[w], w);
    }
    free(tiles);
    if (seen == 0 || a->incomplete) a->window_count = 0;
    if (a->incomplete) {
        a->pos = 0;
        at_print(a, "X\n");
    }
    return a->pos;
}

void hex_mac_call_look_end(void) {
    if (g_watch.db) at_close(&g_watch);
}

// ---- Browser pages ----

uint64_t hex_mac_linux_call_pages(const uint8_t *browser, uint64_t browser_len, uint8_t *out, uint64_t cap) {
    char word[64];
    if (!out || cap < 256u || !hx_copy_cstr(browser, browser_len, word, sizeof(word)) || !word[0]) return 0;
    HxAt a = { .out = out, .cap = cap, .deadline_ns = at_ms_from_now(HX_AT_FIND_MS) };
    if (!at_open(&a)) return 0;
    size_t n = at_windows(&a, word, false, a.windows, HX_AT_MAX_WINDOWS);
    for (size_t i = 0; i < n; i++) {
        char title[512], url[1024], other[1024];
        at_wake(&a, &a.windows[i]);
        HxAtRef page;
        if (at_find(&a, &a.windows[i], HX_AT_ROLE_DOCUMENT, &page, 1) == 1) {
            void *reply = at_call(&a, &page, HX_AT_DOCUMENT, "GetAttributes", NULL, NULL);
            at_attributes(&a, reply, "URI", url, sizeof(url), "DocURL", other, sizeof(other));
            at_free(&a, reply);
            if (url[0] || other[0]) at_print(&a, "U\t%s\n", url[0] ? url : other);
        }
        if (at_name(&a, &a.windows[i], title, sizeof(title)) && title[0]) at_print(&a, "T\t%s\n", title);
    }
    at_close(&a);
    return a.pos < a.cap ? a.pos : 0;
}

// ---- The desktop's switch ----

// What the desktop says about its accessibility service: 0 without one, 1 when it's off, 2 when on.
// `what` 1 and 2 switch it on and off first. The desktop remembers the answer.
uint64_t hex_mac_linux_screen_reading(uint64_t what) {
    static const HxAtRef service = { HX_AT_BUS, HX_AT_BUS_PATH };
    HxAt a = { .db = hx_portal_dbus(), .deadline_ns = at_ms_from_now(HX_AT_FIND_MS) };
    if (!a.db) return 0;
    a.conn = hx_portal_open_bus(a.db);
    if (!a.conn) return 0;
    if (what == 1u || what == 2u) {
        void *msg = a.db->msg_new_call(HX_AT_BUS, HX_AT_BUS_PATH, HX_PORTAL_PROPS_IFACE, "Set");
        const char *iface = HX_AT_STATUS, *prop = "IsEnabled";
        const uint32_t on = what == 1u;
        HxPortalDbusIter it, var;
        if (msg) a.db->iter_init_append(msg, &it);
        if (msg && a.db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &iface) && a.db->iter_append_basic(&it, HX_DBUS_TYPE_STRING, &prop) &&
            a.db->iter_open(&it, HX_DBUS_TYPE_VARIANT, "b", &var) && a.db->iter_append_basic(&var, HX_AT_TYPE_BOOL, &on) &&
            a.db->iter_close(&it, &var)) {
            at_free(&a, at_send(&a, msg));
        } else if (msg) {
            a.db->msg_unref(msg);
        }
    }
    uint64_t state = 0;
    HxPortalDbusIter it, var;
    void *reply = at_call(&a, &service, HX_PORTAL_PROPS_IFACE, "Get", HX_AT_STATUS, "IsEnabled");
    if (reply && a.db->iter_init(reply, &it) && a.db->iter_arg_type(&it) == HX_DBUS_TYPE_VARIANT) {
        a.db->iter_recurse(&it, &var);
        uint32_t on = 0;
        if (a.db->iter_arg_type(&var) == HX_AT_TYPE_BOOL) {
            a.db->iter_get_basic(&var, &on);
            state = on ? 2u : 1u;
        }
    }
    at_free(&a, reply);
    at_close(&a);
    return state;
}
