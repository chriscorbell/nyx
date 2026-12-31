// Lets the recording pill be clicked where Orphic's windows go through X11.
//
// The pill's window is much larger than the pill, so everything around it has to pass clicks on to
// the app below. An X11 window takes the mouse only inside its input shape; this keeps that shape
// on the pill while it can be used, and empty otherwise. The window code reports the clicks itself.
#include "linux_util.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>

#define HX_PILL_TITLE "Orphic HUD"
#define HX_SHAPE_RECTANGLES 1u
#define HX_SHAPE_INPUT 2u

// The rectangle the pill takes the mouse in, in pixels. Empty when `w` is 0.
typedef struct { int16_t x, y; uint16_t w, h; } HxPillRect;

// Used by the thread that draws the pill, and only by that one.
static struct {
    xcb_connection_t *xcb;
    xcb_window_t      root, win;
    xcb_atom_t        pid;
    float             scale;
    bool              tried, shaped;
    HxPillRect        shape;
} g_pill;

static xcb_extension_t g_shape_ext = { "SHAPE", 0 };

// The desktop's scale, from the same place the window code reads it.
float hx_x11_scale(const char *resources) {
    const char *at = NULL;
    for (const char *p = resources; p && (p = strstr(p, "Xft.dpi:")); p++) {
        if (p == resources || p[-1] == '\n') at = p;
    }
    if (!at) return 1.0f;
    float s = strtof(at + strlen("Xft.dpi:"), NULL) / 96.0f;
    return !isfinite(s) || s < 1.0f ? 1.0f : (s > 4.0f ? 4.0f : s);
}

// Reads a text property, always ending it with a NUL.
static bool hx_pill_text(xcb_window_t win, xcb_atom_t prop, char *out, uint32_t cap) {
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        g_pill.xcb, xcb_get_property(g_pill.xcb, 0, win, prop, XCB_ATOM_STRING, 0, cap / 4u), NULL);
    int n = r ? xcb_get_property_value_length(r) : 0;
    bool ok = n > 0 && (uint32_t)n < cap;
    if (ok) memcpy(out, xcb_get_property_value(r), (size_t)n);
    out[ok ? n : 0] = '\0';
    free(r);
    return ok;
}

static bool hx_pill_open(void) {
    if (g_pill.xcb) return xcb_connection_has_error(g_pill.xcb) == 0;
    if (g_pill.tried) return false;
    g_pill.tried = true;
    const char *wd = getenv("WAYLAND_DISPLAY");
    if ((wd && wd[0]) || !hx_is_x11()) return false;
    xcb_connection_t *c = xcb_connect(NULL, NULL);
    g_pill.xcb = c;
    if (xcb_connection_has_error(c)) return false;
    const xcb_query_extension_reply_t *ext = xcb_get_extension_data(c, &g_shape_ext);
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(c));
    if (!ext || !ext->present || !it.rem) { xcb_disconnect(c); g_pill.xcb = NULL; return false; }
    g_pill.root = it.data->root;
    xcb_intern_atom_reply_t *a = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, 11, "_NET_WM_PID"), NULL);
    g_pill.pid = a ? a->atom : XCB_ATOM_NONE;
    free(a);
    static char res[65536];
    (void)hx_pill_text(g_pill.root, XCB_ATOM_RESOURCE_MANAGER, res, sizeof(res));
    g_pill.scale = hx_x11_scale(res);
    return true;
}

static bool hx_pill_is_ours(xcb_window_t win) {
    char title[32];
    if (!hx_pill_text(win, XCB_ATOM_WM_NAME, title, sizeof(title)) || strcmp(title, HX_PILL_TITLE) != 0) return false;
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        g_pill.xcb, xcb_get_property(g_pill.xcb, 0, win, g_pill.pid, XCB_ATOM_CARDINAL, 0, 1), NULL);
    uint32_t pid = 0;
    if (r && xcb_get_property_value_length(r) == (int)sizeof(pid)) memcpy(&pid, xcb_get_property_value(r), sizeof(pid));
    free(r);
    return pid == (uint32_t)getpid();
}

// The pill has no frame, so its window sits right under the root. It lives as long as Orphic does.
static bool hx_pill_find(void) {
    if (g_pill.win) return true;
    xcb_query_tree_reply_t *t = xcb_query_tree_reply(g_pill.xcb, xcb_query_tree(g_pill.xcb, g_pill.root), NULL);
    if (!t) return false;
    const xcb_window_t *kids = xcb_query_tree_children(t);
    for (int i = xcb_query_tree_children_length(t) - 1; i >= 0 && !g_pill.win; i--) {
        if (hx_pill_is_ours(kids[i])) g_pill.win = kids[i];
    }
    free(t);
    return g_pill.win != 0;
}

// Sends the SHAPE request by hand, which saves a library that isn't installed everywhere.
static void hx_pill_set_shape(HxPillRect r) {
    if (g_pill.shaped && memcmp(&r, &g_pill.shape, sizeof(r)) == 0) return;
    struct {
        uint8_t major, minor;
        uint16_t length;
        uint8_t op, kind, order, pad;
        uint32_t window;
        int16_t dx, dy;
    } head = { .minor = HX_SHAPE_RECTANGLES, .kind = HX_SHAPE_INPUT, .window = g_pill.win };
    struct iovec parts[4] = { { 0 }, { 0 }, { .iov_base = &head, .iov_len = sizeof(head) },
                              { .iov_base = &r, .iov_len = r.w ? sizeof(r) : 0 } };
    const xcb_protocol_request_t req = { .count = 2, .ext = &g_shape_ext, .opcode = HX_SHAPE_RECTANGLES, .isvoid = 1 };
    xcb_send_request(g_pill.xcb, 0, parts + 2, &req);
    xcb_flush(g_pill.xcb);
    g_pill.shape = r;
    g_pill.shaped = true;
}

static int16_t hx_pill_px(float pt) { return (int16_t)lroundf(fminf(fmaxf(pt * g_pill.scale, 0.0f), 32767.0f)); }

// `hx..hh` is the pill in points. Returns 1 while the mouse is over one of its ends, which are the
// buttons, and always says where the mouse is when it's over the pill.
uint64_t hex_mac_linux_pill_hover(float hx, float hy, float hw, float hh, float end_w,
                                  uint64_t interactive, float *out_xy, uint64_t cap) {
    if (!out_xy || cap < 2u) return 0;
    out_xy[0] = out_xy[1] = -1.0f;
    if (cap >= 3u) out_xy[2] = 0.0f;
    if (!hx_pill_open() || !hx_pill_find()) return 0;
    for (xcb_generic_event_t *ev; (ev = xcb_poll_for_event(g_pill.xcb));) free(ev);
    HxPillRect shape = { 0 };
    if (interactive && hw > 0.0f && hh > 0.0f) {
        shape = (HxPillRect){ hx_pill_px(hx), hx_pill_px(hy), (uint16_t)hx_pill_px(hw), (uint16_t)hx_pill_px(hh) };
    }
    hx_pill_set_shape(shape);
    if (!interactive) return 0;
    xcb_query_pointer_reply_t *p = xcb_query_pointer_reply(g_pill.xcb, xcb_query_pointer(g_pill.xcb, g_pill.root), NULL);
    bool over = p && p->child == g_pill.win;
    bool held = over && (p->mask & XCB_KEY_BUT_MASK_BUTTON_1) != 0;
    int px = p ? p->root_x : 0, py = p ? p->root_y : 0;
    free(p);
    if (!over) return 0;
    xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(g_pill.xcb, xcb_get_geometry(g_pill.xcb, g_pill.win), NULL);
    if (!g) return 0;
    float x = (float)(px - g->x) / g_pill.scale, y = (float)(py - g->y) / g_pill.scale;
    free(g);
    out_xy[0] = x;
    out_xy[1] = y;
    if (cap >= 3u) out_xy[2] = held ? 1.0f : 0.0f;
    bool inside = x >= hx && x <= hx + hw && y >= hy && y <= hy + hh;
    return inside && end_w > 0.0f && (x <= hx + end_w || x >= hx + hw - end_w) ? 1u : 0u;
}
