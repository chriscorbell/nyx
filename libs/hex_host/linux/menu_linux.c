// The tray icon's menu over D-Bus (com.canonical.dbusmenu), which KDE, Ubuntu and other trays
// draw themselves. What's in it comes from `build_status_menu_spec` in Blood, the same lines the
// Mac and Windows menus read:
//   I<TAB>tag<TAB>checked<TAB>enabled<TAB>key<TAB>modifiers<TAB>label<TAB>Mac icon   an item
//   H<TAB>label   a line of text      B<TAB>label ... E   a submenu      S   a separator
#include "tray_linux.h"
#include "hex_host.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define HX_MENU_DEPTH 8
// Ids of items without a tag start here, above every tag.
#define HX_MENU_PLAIN_ID 0x40000000

typedef struct {
    int32_t     id;
    int32_t     parent; // The parent's id; 0 is the menu itself.
    uint32_t    tag;    // 0 unless it can be chosen.
    char        kind;
    bool        checked;
    const char *label;
} HxMenuItem;

struct HxMenu {
    size_t     count;
    char      *text;
    HxMenuItem items[];
};

static uint32_t menu_tag(const char *s, size_t len) {
    uint64_t v = 0;
    for (size_t i = 0; i < len; i++) {
        if (s[i] < '0' || s[i] > '9') return 0;
        v = v * 10u + (uint64_t)(s[i] - '0');
        if (v >= HX_MENU_PLAIN_ID) return 0;
    }
    return (uint32_t)v;
}

static bool menu_has_id(const HxMenu *m, int32_t id) {
    for (size_t i = 0; i < m->count; i++) if (m->items[i].id == id) return true;
    return false;
}

HxMenu *hx_menu_parse(const uint8_t *spec, uint64_t len) {
    if (!spec || len > 1u << 20) len = 0;
    size_t lines = 1;
    for (uint64_t i = 0; i < len; i++) lines += spec[i] == '\n';
    HxMenu *m = calloc(1, sizeof(*m) + lines * sizeof(HxMenuItem));
    // An underscore marks the next letter as the one to press, so a real one is written twice.
    char *text = malloc(2u * (size_t)len + lines + 1u);
    if (!m || !text) { free(m); free(text); return NULL; }
    m->text = text;

    int32_t stack[HX_MENU_DEPTH] = { 0 };
    size_t depth = 0, skipped = 0, line = 0;
    const char *p = (const char *)spec, *end = p + len;
    for (; p < end; line++) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        const char *stop = nl ? nl : end;
        const char *col[7];
        size_t cl[7], nc = 0;
        for (const char *c = p; nc < 7; ) {
            const char *tab = memchr(c, '\t', (size_t)(stop - c));
            col[nc] = c;
            cl[nc++] = (size_t)((tab ? tab : stop) - c);
            if (!tab) break;
            c = tab + 1;
        }
        p = nl ? nl + 1 : end;
        if (cl[0] != 1) continue;
        char kind = col[0][0];
        if (kind == 'E') {
            if (skipped) skipped--;
            else if (depth) depth--;
            continue;
        }
        size_t need = kind == 'I' ? 7 : kind == 'S' ? 1 : 2;
        if (!strchr("IHBS", kind) || nc < need) continue;
        if (kind == 'B' && (skipped || depth + 1 >= HX_MENU_DEPTH)) { skipped++; continue; }
        if (skipped) continue;

        HxMenuItem *it = &m->items[m->count];
        *it = (HxMenuItem){ .id = HX_MENU_PLAIN_ID + (int32_t)line, .parent = stack[depth], .kind = kind, .label = text };
        if (kind == 'I') {
            it->checked = cl[2] == 1 && col[2][0] == '1';
            if (cl[3] == 1 && col[3][0] == '1') it->tag = menu_tag(col[1], cl[1]);
            // A tag stays the same when the menu changes while it's open; a line number doesn't.
            if (it->tag && !menu_has_id(m, (int32_t)it->tag)) it->id = (int32_t)it->tag;
        }
        if (kind != 'S') {
            const char *src = col[need - 1];
            size_t n = cl[need - 1];
            for (size_t i = 0; i < n; i++) {
                if (src[i] == '_') *text++ = '_';
                *text++ = src[i];
            }
        }
        *text++ = '\0';
        m->count++;
        if (kind == 'B') stack[++depth] = it->id;
    }
    return m;
}

void hx_menu_free(HxMenu *m) {
    if (!m) return;
    free(m->text);
    free(m);
}

static const HxMenuItem *menu_find(const HxMenu *m, int32_t id) {
    for (size_t i = 0; m && i < m->count; i++) if (m->items[i].id == id) return &m->items[i];
    return NULL;
}

// The "a{sv}" of one item; NULL is the menu itself.
static bool menu_props(const HxDbusApi *db, HxDbusIter *into, const HxMenuItem *it) {
    HxDbusIter arr = { 0 };
    if (!db->iter_open(into, 'a', "{sv}", &arr)) return false;
    const char *submenu = "submenu", *separator = "separator", *checkmark = "checkmark";
    uint32_t off = 0;
    int32_t on = 1;
    bool ok = true;
    if (!it || it->kind == 'B') ok = hx_dbus_entry(db, &arr, "children-display", 's', "s", &submenu);
    if (it && it->kind == 'S') ok = hx_dbus_entry(db, &arr, "type", 's', "s", &separator);
    if (it && it->kind != 'S') ok = ok && hx_dbus_entry(db, &arr, "label", 's', "s", &it->label);
    if (it && (it->kind == 'H' || (it->kind == 'I' && !it->tag))) {
        ok = ok && hx_dbus_entry(db, &arr, "enabled", 'b', "b", &off);
    }
    if (it && it->checked) {
        ok = ok && hx_dbus_entry(db, &arr, "toggle-type", 's', "s", &checkmark) &&
             hx_dbus_entry(db, &arr, "toggle-state", 'i', "i", &on);
    }
    return db->iter_close(into, &arr) && ok;
}

// "(ia{sv}av)": an item with everything under it, down to `levels` (-1 for all of it).
static bool menu_layout(const HxDbusApi *db, HxDbusIter *into, const HxMenu *m, int32_t id, int levels) {
    HxDbusIter item = { 0 }, kids = { 0 };
    if (!db->iter_open(into, 'r', NULL, &item)) return false;
    bool ok = db->iter_append(&item, 'i', &id) && menu_props(db, &item, menu_find(m, id)) &&
              db->iter_open(&item, 'a', "v", &kids);
    if (!ok) return false;
    for (size_t i = 0; m && levels != 0 && ok && i < m->count; i++) {
        if (m->items[i].parent != id) continue;
        HxDbusIter var = { 0 };
        ok = db->iter_open(&kids, 'v', "(ia{sv}av)", &var) &&
             menu_layout(db, &var, m, m->items[i].id, levels - 1) && db->iter_close(&kids, &var);
    }
    return ok && db->iter_close(&item, &kids) && db->iter_close(into, &item);
}

static bool menu_wanted(const int32_t *ids, int n, int32_t id) {
    if (n <= 0) return true;
    for (int i = 0; i < n; i++) if (ids[i] == id) return true;
    return false;
}

static bool menu_group_props(const HxDbusApi *db, HxDbusIter *into, const HxMenu *m, const int32_t *ids, int n) {
    HxDbusIter arr = { 0 };
    if (!db->iter_open(into, 'a', "(ia{sv})", &arr)) return false;
    bool ok = true;
    for (size_t i = 0; i <= (m ? m->count : 0) && ok; i++) {
        const HxMenuItem *it = i ? &m->items[i - 1] : NULL;
        int32_t id = it ? it->id : 0;
        if (!menu_wanted(ids, n, id)) continue;
        HxDbusIter st = { 0 };
        ok = db->iter_open(&arr, 'r', NULL, &st) && db->iter_append(&st, 'i', &id) &&
             menu_props(db, &st, it) && db->iter_close(&arr, &st);
    }
    return ok && db->iter_close(into, &arr);
}

static void menu_event(const HxMenu *m, int32_t id, const char *what, uint32_t *clicked) {
    const HxMenuItem *it = menu_find(m, id);
    if (it && it->tag && what && strcmp(what, "clicked") == 0) *clicked = it->tag;
}

// "a(isvu)": what a tray sends when it reports several events at once.
static void menu_event_group(const HxDbusApi *db, const HxMenu *m, void *msg, uint32_t *clicked) {
    HxDbusIter it = { 0 }, arr = { 0 };
    if (!db->iter_init(msg, &it) || db->iter_type(&it) != 'a') return;
    db->iter_recurse(&it, &arr);
    for (; db->iter_type(&arr) == 'r'; db->iter_next(&arr)) {
        HxDbusIter ev = { 0 };
        int32_t id = 0;
        const char *what = NULL;
        db->iter_recurse(&arr, &ev);
        if (db->iter_type(&ev) == 'i') db->iter_get(&ev, &id);
        if (db->iter_next(&ev) && db->iter_type(&ev) == 's') db->iter_get(&ev, &what);
        menu_event(m, id, what, clicked);
    }
}

static bool menu_empty_ids(const HxDbusApi *db, HxDbusIter *into) {
    HxDbusIter arr = { 0 };
    return db->iter_open(into, 'a', "i", &arr) && db->iter_close(into, &arr);
}

void *hx_menu_answer(const HxDbusApi *db, const HxMenu *m, uint32_t revision, void *msg, uint32_t *clicked) {
    if (!db->iter_init || !db->iter_next || !db->iter_type || !db->iter_get || !db->iter_recurse) return NULL;
    HxDbusErr err;
    db->err_init(&err);
    void *reply = NULL;
    HxDbusIter out = { 0 };
    bool ok = true;
#define MENU_CALL(name) (db->msg_is_call(msg, HX_MENU_IFACE, name) && (reply = db->msg_ret(msg)) != NULL && \
                         (db->iter_init_append(reply, &out), true))
    if (MENU_CALL("GetLayout")) {
        int32_t parent = 0, levels = -1;
        (void)db->msg_get_args(msg, &err, 'i', &parent, 'i', &levels, 0);
        if (parent && !menu_find(m, parent)) parent = 0;
        ok = db->iter_append(&out, 'u', &revision) && menu_layout(db, &out, m, parent, levels);
    } else if (MENU_CALL("GetGroupProperties")) {
        const int32_t *ids = NULL;
        int n = 0;
        (void)db->msg_get_args(msg, &err, 'a', 'i', &ids, &n, 0);
        ok = menu_group_props(db, &out, m, ids, n);
    } else if (MENU_CALL("Event")) {
        int32_t id = 0;
        const char *what = NULL;
        if (db->msg_get_args(msg, &err, 'i', &id, 's', &what, 0)) menu_event(m, id, what, clicked);
    } else if (MENU_CALL("EventGroup")) {
        menu_event_group(db, m, msg, clicked);
        ok = menu_empty_ids(db, &out);
    } else if (MENU_CALL("AboutToShow")) {
        uint32_t stale = 0;
        ok = db->iter_append(&out, 'b', &stale);
    } else if (MENU_CALL("AboutToShowGroup")) {
        ok = menu_empty_ids(db, &out) && menu_empty_ids(db, &out);
    }
#undef MENU_CALL
    if (db->err_free) db->err_free(&err);
    if (reply && !ok) { db->msg_unref(reply); reply = NULL; }
    return reply;
}
