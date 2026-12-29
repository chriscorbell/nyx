// Reads call windows through UI Automation: the people in a Teams or Slack call, for speaker names.
// It only lists what's there. libs/hex_host/call_watch.blood makes sense of it, and hex_host.h
// describes the list.
#include "win_util.h"
#include <objbase.h>
#include <oleauto.h>
// Suppress <uiautomation*.h> C external-linkage const tables (avoids duplicate symbols across TUs).
#define __UIA_PatternIds_MODULE_DEFINED__
#define __UIA_EventIds_MODULE_DEFINED__
#define __UIA_PropertyIds_MODULE_DEFINED__
#define __UIA_TextAttributeIds_MODULE_DEFINED__
#define __UIA_ControlTypeIds_MODULE_DEFINED__
#define __UIA_AnnotationTypes_MODULE_DEFINED__
#define __UIA_StyleIds_MODULE_DEFINED__
#define __UIA_LandmarkTypeIds_MODULE_DEFINED__
#define __UIA_HeadingLevelIds_MODULE_DEFINED__
#define __UIA_ChangeIds_MODULE_DEFINED__
#define __UIA_MetadataIds_MODULE_DEFINED__
#define __UIA_OtherConstants_MODULE_DEFINED__
#include <uiautomationclient.h>
#include <dwmapi.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum {
    HX_CALL_TIMEOUT_MS = 400, HX_CALL_MAX_WINDOWS = 8, HX_CALL_MAX_PAGES = 4, HX_CALL_MAX_DEPTH = 16,
    HX_CALL_QUIET_MS = 2000, HX_CALL_QUIET_MAX_MS = 15000, HX_CALL_QUIET_AFTER = 4,
    UIA_ControlTypePropertyId = 30003, UIA_NamePropertyId = 30005,
    UIA_AutomationIdPropertyId = 30011, UIA_ClassNamePropertyId = 30012,
    UIA_MenuItemControlTypeId = 50011, UIA_TextControlTypeId = 50020, UIA_ToolBarControlTypeId = 50021,
    UIA_DataItemControlTypeId = 50029,
};
#define call_rel(p) do { if (p) (p)->lpVtbl->Release(p); } while (0)

typedef struct { uint8_t *out; uint64_t cap, pos; bool incomplete; } HxCallList;

// A window without a call in it, such as Teams' chat window, is left alone for a while. Not at once, because
// a browser only starts describing its page after the first question.
typedef struct { HWND hwnd; uint64_t until_ms; unsigned empty; } HxQuietWindow;

// Used by one thread at a time, which is the one that watches calls.
static struct {
    bool                      com;
    IUIAutomation            *client;
    IUIAutomationCacheRequest *wanted;
    IUIAutomationCondition   *people[2]; // Slack's tiles, and Teams' tiles with the toolbars, where its clock is.
    HxQuietWindow             quiet[HX_CALL_MAX_WINDOWS];
} g_call;

// ---- Writing the list ----

__attribute__((format(printf, 2, 3)))
static void call_print(HxCallList *l, const char *fmt, ...) {
    if (l->pos >= l->cap) return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf((char *)l->out + l->pos, (size_t)(l->cap - l->pos), fmt, args);
    va_end(args);
    if (n < 0 || (uint64_t)n >= l->cap - l->pos) { l->incomplete = true; l->pos = l->cap; }
    else l->pos += (uint64_t)n;
}

// Tabs and line breaks separate the fields and lines of the list.
static void call_text(BSTR s, char *out, size_t cap) {
    uint64_t n = s ? hx_wide_to_utf8_out(s, (uint8_t *)out, (uint64_t)(cap - 1u)) : 0;
    out[n] = '\0';
    for (char *c = out; *c; c++) if ((uint8_t)*c < 0x20u) *c = ' ';
}

static void call_put(HxCallList *l, IUIAutomationElement *el, unsigned win, unsigned depth) {
    if (l->incomplete || depth > HX_CALL_MAX_DEPTH) return;
    CONTROLTYPEID type = 0; BSTR cls = NULL, id = NULL, name = NULL;
    (void)IUIAutomationElement_get_CachedControlType(el, &type);
    (void)IUIAutomationElement_get_CachedClassName(el, &cls);
    (void)IUIAutomationElement_get_CachedAutomationId(el, &id);
    (void)IUIAutomationElement_get_CachedName(el, &name);
    char kind = type == UIA_TextControlTypeId ? 't' : 'g';
    if (depth == 0) kind = type == UIA_MenuItemControlTypeId ? 'm' : type == UIA_DataItemControlTypeId ? 'c' : 'k';
    char c8[1536], i8[256], n8[512];
    call_text(cls, c8, sizeof(c8)); call_text(id, i8, sizeof(i8)); call_text(name, n8, sizeof(n8));
    SysFreeString(cls); SysFreeString(id); SysFreeString(name);
    call_print(l, "E\t%u\t%u\t%c\t%s\t%s\t%s\n", win, depth, kind, c8, i8, n8);
    IUIAutomationElementArray *kids = NULL; int n = 0;
    if (FAILED(IUIAutomationElement_GetCachedChildren(el, &kids)) || !kids) return;
    (void)IUIAutomationElementArray_get_Length(kids, &n);
    for (int i = 0; i < n; i++) {
        IUIAutomationElement *kid = NULL;
        if (SUCCEEDED(IUIAutomationElementArray_GetElement(kids, i, &kid)) && kid) call_put(l, kid, win, depth + 1u);
        call_rel(kid);
    }
    call_rel(kids);
}

// ---- UI Automation ----

static IUIAutomationCondition *call_is(IUIAutomation *u, CONTROLTYPEID type) {
    IUIAutomationCondition *c = NULL;
    VARIANT v; VariantInit(&v);
    v.vt = VT_I4; v.lVal = type;
    return SUCCEEDED(IUIAutomation_CreatePropertyCondition(u, UIA_ControlTypePropertyId, v, &c)) ? c : NULL;
}

void hex_mac_call_look_end(void) {
    call_rel(g_call.people[0]); call_rel(g_call.people[1]); call_rel(g_call.wanted); call_rel(g_call.client);
    if (g_call.com) CoUninitialize();
    memset(&g_call, 0, sizeof(g_call));
}

static bool call_open(void) {
    if (g_call.wanted) return true;
    if (!g_call.com) {
        if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) return false;
        g_call.com = true;
    }
    IUIAutomation *u = g_call.client = hx_win_uia_new(HX_CALL_TIMEOUT_MS);
    IUIAutomationCondition *tile = NULL, *bar = NULL, *everything = NULL;
    bool ok = false;
    if (u) {
        g_call.people[0] = call_is(u, UIA_DataItemControlTypeId);
        tile = call_is(u, UIA_MenuItemControlTypeId);
        bar = call_is(u, UIA_ToolBarControlTypeId);
        ok = g_call.people[0] && tile && bar && SUCCEEDED(IUIAutomation_CreateOrCondition(u, tile, bar, &g_call.people[1])) &&
             SUCCEEDED(IUIAutomation_get_RawViewCondition(u, &everything)) &&
             SUCCEEDED(IUIAutomation_CreateCacheRequest(u, &g_call.wanted)) && g_call.wanted;
    }
    if (ok) {
        static const PROPERTYID kProps[] = { UIA_ControlTypePropertyId, UIA_NamePropertyId, UIA_AutomationIdPropertyId, UIA_ClassNamePropertyId };
        for (size_t i = 0; i < sizeof(kProps) / sizeof(kProps[0]); i++) (void)IUIAutomationCacheRequest_AddProperty(g_call.wanted, kProps[i]);
        // The outline around who's speaking is an empty box, which only the raw view has.
        ok = SUCCEEDED(IUIAutomationCacheRequest_put_TreeFilter(g_call.wanted, everything)) &&
             SUCCEEDED(IUIAutomationCacheRequest_put_TreeScope(g_call.wanted, TreeScope_Subtree)) &&
             SUCCEEDED(IUIAutomationCacheRequest_put_AutomationElementMode(g_call.wanted, AutomationElementMode_None));
    }
    call_rel(tile); call_rel(bar); call_rel(everything);
    if (!ok) hex_mac_call_look_end();
    return ok;
}

// ---- Windows ----

typedef struct { bool teams; HWND found[HX_CALL_MAX_WINDOWS]; size_t count; } HxCallWindows;

static BOOL CALLBACK call_window_cb(HWND hwnd, LPARAM lp) {
    HxCallWindows *w = (HxCallWindows *)lp; char stem[64]; wchar_t title[512];
    if (!IsWindowVisible(hwnd) || !hx_win_exe_stem(hwnd, stem, sizeof(stem))) return TRUE;
    bool own = w->teams ? (!strcmp(stem, "ms-teams") || !strcmp(stem, "teams")) : !strcmp(stem, "slack");
    // A browser shows its page's name in the title.
    if (!own && (!hx_win_browser_stem(stem) || !hx_win_window_title(hwnd, title, 512) || !wcsstr(title, w->teams ? L"Teams" : L"Slack"))) return TRUE;
    w->found[w->count++] = hwnd;
    return w->count < HX_CALL_MAX_WINDOWS;
}

typedef struct { HWND found[HX_CALL_MAX_PAGES]; size_t count; } HxCallPages;

static BOOL CALLBACK call_page_cb(HWND hwnd, LPARAM lp) {
    HxCallPages *p = (HxCallPages *)lp; wchar_t cls[64];
    if (IsWindowVisible(hwnd) && GetClassNameW(hwnd, cls, 64) && !wcscmp(cls, L"Chrome_RenderWidgetHostHWND")) p->found[p->count++] = hwnd;
    return p->count < HX_CALL_MAX_PAGES;
}

static bool call_out_of_sight(HWND hwnd) {
    DWORD cloaked = 0; // Set on another virtual desktop.
    return IsIconic(hwnd) || (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked);
}

// What a window takes up on the screen, without its invisible borders.
static HRGN call_area(HWND hwnd) {
    RECT r;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) && !GetWindowRect(hwnd, &r)) return NULL;
    return CreateRectRgnIndirect(&r);
}

// Whether nothing shows through a window. Browsers leave out the same ones when they look for what covers them.
static bool call_opaque(HWND hwnd) {
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    COLORREF key; BYTE alpha = 0; DWORD how = 0; RECT shape;
    if (!IsWindowVisible(hwnd) || call_out_of_sight(hwnd) || (style & (WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW))) return false;
    if ((style & WS_EX_LAYERED) && (!GetLayeredWindowAttributes(hwnd, &key, &alpha, &how) || (how & LWA_COLORKEY) || ((how & LWA_ALPHA) && alpha < 255u))) return false;
    return GetWindowRgnBox(hwnd, &shape) == ERROR;
}

typedef struct { HWND hwnd; HRGN left; bool gone; } HxCallCover;

// Windows come from the top down.
static BOOL CALLBACK call_cover_cb(HWND hwnd, LPARAM lp) {
    HxCallCover *c = (HxCallCover *)lp;
    if (hwnd == c->hwnd) return FALSE;
    HRGN area = call_opaque(hwnd) ? call_area(hwnd) : NULL;
    if (!area) return TRUE;
    c->gone = CombineRgn(c->left, c->left, area, RGN_DIFF) == NULLREGION;
    (void)DeleteObject(area);
    return !c->gone;
}

// Whether other windows hide all of this one. Its page stops changing then, as if it were minimized.
static bool call_covered(HWND hwnd) {
    HxCallCover c = { .hwnd = hwnd, .left = call_area(hwnd) };
    if (!c.left) return false;
    (void)EnumWindows(call_cover_cb, (LPARAM)&c);
    (void)DeleteObject(c.left);
    return c.gone;
}

static HxQuietWindow *call_quiet(HWND hwnd, uint64_t now) {
    HxQuietWindow *slot = &g_call.quiet[0];
    for (size_t i = 0; i < HX_CALL_MAX_WINDOWS; i++) {
        if (g_call.quiet[i].hwnd == hwnd) return &g_call.quiet[i];
        if (g_call.quiet[i].until_ms < slot->until_ms) slot = &g_call.quiet[i];
    }
    if (slot->until_ms <= now) *slot = (HxQuietWindow){ 0 };
    return slot;
}

// Whether a search for people found any. Browsers have toolbars without a call too.
static bool call_has_people(IUIAutomationElementArray *found, int n) {
    CONTROLTYPEID type = UIA_ToolBarControlTypeId;
    for (int i = 0; i < n && type == UIA_ToolBarControlTypeId; i++) {
        IUIAutomationElement *el = NULL;
        if (SUCCEEDED(IUIAutomationElementArray_GetElement(found, i, &el)) && el) (void)IUIAutomationElement_get_CachedControlType(el, &type);
        call_rel(el);
    }
    return type != UIA_ToolBarControlTypeId;
}

static IUIAutomationElementArray *call_find(HWND hwnd, IUIAutomationCondition *wanted, int *n, bool *failed) {
    IUIAutomationElement *root = NULL; IUIAutomationElementArray *found = NULL;
    *n = 0;
    // A window that closes in between just isn't there anymore.
    if (FAILED(IUIAutomation_ElementFromHandle(g_call.client, hwnd, &root)) || !root) return NULL;
    HRESULT hr = IUIAutomationElement_FindAllBuildCache(root, TreeScope_Descendants, wanted, g_call.wanted, &found);
    if (SUCCEEDED(hr) && found) (void)IUIAutomationElementArray_get_Length(found, n);
    else if (IsWindow(hwnd)) *failed = true;
    call_rel(root);
    return found;
}

// The people in a window, or NULL. A browser leaves its page out of the window's tree while it shows a
// dialog, such as the one for choosing what to share, so the page is asked directly when there is one.
static IUIAutomationElementArray *call_people(HWND hwnd, IUIAutomationCondition *wanted, int *n, bool *failed) {
    HxCallPages p = { 0 };
    (void)EnumChildWindows(hwnd, call_page_cb, (LPARAM)&p);
    // Once a page has answered, the whole window would only repeat it.
    bool answered = false;
    for (size_t i = 0; i < p.count || (i == p.count && !answered); i++) {
        IUIAutomationElementArray *found = call_find(i < p.count ? p.found[i] : hwnd, wanted, n, failed);
        if (call_has_people(found, *n)) return found;
        answered = answered || *n > 0;
        call_rel(found);
    }
    *n = 0;
    return NULL;
}

uint64_t hex_mac_call_look(uint64_t teams, uint8_t *out, uint64_t cap) {
    if (!out || cap < 256u || !call_open()) return 0;
    HxCallWindows w = { .teams = teams != 0 };
    (void)EnumWindows(call_window_cb, (LPARAM)&w);
    HxCallList l = { .out = out, .cap = cap };
    uint64_t start = GetTickCount64();
    for (size_t i = 0; i < w.count && !l.incomplete; i++) {
        uint64_t now = GetTickCount64();
        HxQuietWindow *quiet = call_quiet(w.found[i], now);
        if (quiet->hwnd == w.found[i] && now < quiet->until_ms) continue;
        if (now - start > HX_CALL_TIMEOUT_MS) { l.incomplete = true; break; }
        int n = 0; bool failed = false;
        IUIAutomationElementArray *tiles = call_people(w.found[i], g_call.people[w.teams], &n, &failed);
        if (!tiles && failed) l.incomplete = true;
        // The order of the windows changes when one comes to the front, so each keeps its own number.
        unsigned win = (unsigned)(uintptr_t)w.found[i];
        if (n > 0) {
            if (quiet->hwnd == w.found[i]) *quiet = (HxQuietWindow){ 0 };
            // Teams keeps its small call window above the others.
            bool compact = w.teams && (GetWindowLongPtrW(w.found[i], GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
            // In Teams a clock tells it better when a window is covered.
            bool away = call_out_of_sight(w.found[i]) || (!w.teams && call_covered(w.found[i]));
            call_print(&l, "W\t%u\t%u\t%u\n", win, away ? 1u : 0u, compact ? 1u : 0u);
        } else if (!l.incomplete) {
            uint64_t took = GetTickCount64() - now, rest = took * 50u;
            if (rest < HX_CALL_QUIET_MS) rest = HX_CALL_QUIET_MS;
            if (rest > HX_CALL_QUIET_MAX_MS) rest = HX_CALL_QUIET_MAX_MS;
            unsigned empty = quiet->hwnd == w.found[i] ? quiet->empty + 1u : 1u;
            *quiet = (HxQuietWindow){ w.found[i], empty < HX_CALL_QUIET_AFTER ? now : now + rest, empty };
        }
        for (int k = 0; k < n; k++) {
            IUIAutomationElement *tile = NULL;
            if (SUCCEEDED(IUIAutomationElementArray_GetElement(tiles, k, &tile)) && tile) call_put(&l, tile, win, 0);
            call_rel(tile);
        }
        call_rel(tiles);
    }
    if (l.incomplete) { l.pos = 0; call_print(&l, "X\n"); }
    return l.pos;
}
