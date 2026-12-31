// Lets Orphic draw its own title bar, rounded corners and shadow on an X11 desktop.
//
// The desktop is asked to leave its title bar off, and told how wide the see-through margin with
// the shadow is. Input-only windows lie over the title bar and along the edges. They take a press
// there and hand it to the desktop, which then moves or resizes the window as it does any other.
// X11 lets only the client that got the press do that, so the window itself can't.
#include "linux_util.h"
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>

#define HX_EDGES 8
#define HX_FRAME_HOLES 16
#define HX_FRAME_FIXED 5
#define HX_FRAME_NUMBERS (HX_FRAME_FIXED + 4 * HX_FRAME_HOLES)
#define HX_CORNER_PT 16.0f
#define HX_DRAG_PT 4.0f
#define HX_DOUBLE_CLICK_MS 400u

enum { MOVERESIZE_MOVE = 8 };
enum { STATE_TOGGLE = 2, SOURCE_APP = 1, ICONIC = 3 };
enum { SHAPE_SET = 0, SHAPE_SUBTRACT = 3, SHAPE_INPUT = 2 };
// Bits of what the desktop did with the window, as `hex_mac_frame_act(3)` reports them.
enum { FRAME_MAXIMIZED = 1u, FRAME_FILLS = 2u };

enum {
    A_PID, A_SUPPORTED, A_STATE, A_MAX_V, A_MAX_H, A_FULL, A_MOVERESIZE, A_EXTENTS, A_EDGES, A_MENU,
    A_CHANGE_STATE, A_MOTIF, A_OPAQUE, A_XSETTINGS, A_XSETTINGS_OWNER, A_COMPOSITOR, A_COUNT
};
static const char *const k_atoms[A_COUNT] = {
    "_NET_WM_PID", "_NET_SUPPORTED", "_NET_WM_STATE", "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ",
    "_NET_WM_STATE_FULLSCREEN", "_NET_WM_MOVERESIZE", "_GTK_FRAME_EXTENTS", "_GTK_EDGE_CONSTRAINTS",
    "_GTK_SHOW_WINDOW_MENU", "WM_CHANGE_STATE", "_MOTIF_WM_HINTS", "_NET_WM_OPAQUE_REGION", "_XSETTINGS_SETTINGS",
    "_XSETTINGS_S0", "_NET_WM_CM_S0",
};
// In the order `_NET_WM_MOVERESIZE` numbers them, starting at the top left.
static const char *const k_cursors[HX_EDGES] = {
    "top_left_corner", "top_side", "top_right_corner", "right_side",
    "bottom_right_corner", "bottom_side", "bottom_left_corner", "left_side",
};
static const uint16_t k_cursor_glyphs[HX_EDGES] = { 134, 138, 136, 96, 14, 16, 12, 70 };

typedef struct { int16_t x, y; uint16_t w, h; } HxBox;

// `mu` guards everything below it. The connection itself can be used from both threads.
static struct {
    pthread_mutex_t   mu;
    xcb_connection_t *xcb;
    xcb_window_t      root;
    xcb_atom_t        atom[A_COUNT];
    xcb_cursor_t      cursor[HX_EDGES];
    bool              tried;
    xcb_window_t      win, title, edge[HX_EDGES];
    float             scale;
    uint32_t          state;
    float             numbers[HX_FRAME_NUMBERS];
    uint64_t          number_count;
    // The press that may become a drag, and the one before it.
    bool              held;
    int16_t           press_x, press_y;
    xcb_timestamp_t   press_at;
} g_frame = { .mu = PTHREAD_MUTEX_INITIALIZER };

static xcb_extension_t g_shape = { "SHAPE", 0 };

static uint32_t frame_property(xcb_window_t win, xcb_atom_t prop, xcb_atom_t type, void *out, uint32_t bytes) {
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        g_frame.xcb, xcb_get_property(g_frame.xcb, 0, win, prop, type, 0, bytes / 4u), NULL);
    uint32_t n = r ? (uint32_t)xcb_get_property_value_length(r) : 0u;
    if (n > bytes) n = bytes;
    if (n) memcpy(out, xcb_get_property_value(r), n);
    free(r);
    return n;
}

static xcb_window_t frame_owner(xcb_atom_t selection) {
    xcb_get_selection_owner_reply_t *r = xcb_get_selection_owner_reply(
        g_frame.xcb, xcb_get_selection_owner(g_frame.xcb, selection), NULL);
    xcb_window_t w = r ? r->owner : XCB_WINDOW_NONE;
    free(r);
    return w;
}

static float frame_read_scale(void) {
    static char res[65536];
    uint32_t n = frame_property(g_frame.root, XCB_ATOM_RESOURCE_MANAGER, XCB_ATOM_STRING, res, sizeof(res) - 4u);
    res[n] = '\0';
    return hx_x11_scale(res);
}

// What this desktop allows: bit 0 a title bar of our own, bit 1 a margin with a shadow as well.
static uint32_t frame_desktop_grants(void) {
    static xcb_atom_t supported[1024];
    uint32_t n = frame_property(g_frame.root, g_frame.atom[A_SUPPORTED], XCB_ATOM_ATOM, supported, sizeof(supported)) / 4u;
    bool moves = false, margin = false;
    for (uint32_t i = 0; i < n; i++) {
        moves = moves || supported[i] == g_frame.atom[A_MOVERESIZE];
        margin = margin || supported[i] == g_frame.atom[A_EXTENTS];
    }
    // A Wayland desktop always blends its windows. On X11 that takes a compositor.
    bool blends = hx_wayland_display() != NULL || frame_owner(g_frame.atom[A_COMPOSITOR]) != XCB_WINDOW_NONE;
    return (moves ? 1u : 0u) | (margin && blends ? 2u : 0u);
}

static uint32_t frame_read_state(void) {
    xcb_atom_t states[32];
    uint32_t n = frame_property(g_frame.win, g_frame.atom[A_STATE], XCB_ATOM_ATOM, states, sizeof(states)) / 4u;
    bool v = false, h = false, full = false;
    for (uint32_t i = 0; i < n; i++) {
        v = v || states[i] == g_frame.atom[A_MAX_V];
        h = h || states[i] == g_frame.atom[A_MAX_H];
        full = full || states[i] == g_frame.atom[A_FULL];
    }
    // Two bits for each side: whether something is there, and whether it can still be resized.
    uint32_t edges = 0;
    (void)frame_property(g_frame.win, g_frame.atom[A_EDGES], XCB_ATOM_CARDINAL, &edges, sizeof(edges));
    bool tiled = (edges & 0x55u) != 0u;
    return ((v && h) || full ? FRAME_MAXIMIZED : 0u) | (v || h || full || tiled ? FRAME_FILLS : 0u);
}

// Tells the desktop's window manager something about the window.
static void frame_tell(xcb_atom_t type, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e) {
    xcb_client_message_event_t ev = {
        .response_type = XCB_CLIENT_MESSAGE, .format = 32, .window = g_frame.win, .type = type,
        .data.data32 = { a, b, c, d, e },
    };
    xcb_send_event(g_frame.xcb, 0, g_frame.root,
                   XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY, (const char *)&ev);
    xcb_flush(g_frame.xcb);
}

static void frame_toggle_maximized(void) {
    frame_tell(g_frame.atom[A_STATE], STATE_TOGGLE, g_frame.atom[A_MAX_V], g_frame.atom[A_MAX_H], SOURCE_APP, 0);
}

// The press went to one of our windows, which holds the mouse until it's let go.
static void frame_let_go(void) {
    g_frame.held = false;
    xcb_ungrab_pointer(g_frame.xcb, XCB_CURRENT_TIME);
}

static void frame_press(const xcb_button_press_event_t *ev) {
    if (ev->detail == 3 && ev->event == g_frame.title) {
        frame_let_go();
        frame_tell(g_frame.atom[A_MENU], 0, (uint32_t)ev->root_x, (uint32_t)ev->root_y, 0, 0);
        return;
    }
    if (ev->detail != 1) return;
    for (uint32_t i = 0; i < HX_EDGES; i++) {
        if (ev->event != g_frame.edge[i]) continue;
        frame_let_go();
        frame_tell(g_frame.atom[A_MOVERESIZE], (uint32_t)ev->root_x, (uint32_t)ev->root_y, i, 1, SOURCE_APP);
        return;
    }
    int near = (int)lroundf(HX_DRAG_PT * g_frame.scale);
    bool again = g_frame.press_at != 0 && ev->time - g_frame.press_at < HX_DOUBLE_CLICK_MS
        && abs(ev->root_x - g_frame.press_x) <= near && abs(ev->root_y - g_frame.press_y) <= near;
    g_frame.press_x = ev->root_x;
    g_frame.press_y = ev->root_y;
    g_frame.press_at = again ? 0 : ev->time;
    g_frame.held = !again;
    if (!again) return;
    frame_let_go();
    frame_toggle_maximized();
}

static void frame_drag(const xcb_motion_notify_event_t *ev) {
    int far = (int)lroundf(HX_DRAG_PT * g_frame.scale);
    if (!g_frame.held || (abs(ev->root_x - g_frame.press_x) < far && abs(ev->root_y - g_frame.press_y) < far)) return;
    g_frame.press_at = 0;
    frame_let_go();
    frame_tell(g_frame.atom[A_MOVERESIZE], (uint32_t)g_frame.press_x, (uint32_t)g_frame.press_y, MOVERESIZE_MOVE, 1, SOURCE_APP);
}

static void frame_property_changed(const xcb_property_notify_event_t *ev) {
    if (ev->window == g_frame.root) {
        if (ev->atom != XCB_ATOM_RESOURCE_MANAGER) return;
        float scale = frame_read_scale();
        if (scale == g_frame.scale) return;
        g_frame.scale = scale;
        g_frame.number_count = 0;
        hex_mac_wake_ui();
        return;
    }
    if (!g_frame.win || (ev->atom != g_frame.atom[A_STATE] && ev->atom != g_frame.atom[A_EDGES])) return;
    uint32_t now = frame_read_state();
    if (now == g_frame.state) return;
    g_frame.state = now;
    hex_mac_wake_ui();
}

static void *frame_listen(void *unused) {
    (void)unused;
    for (xcb_generic_event_t *ev; (ev = xcb_wait_for_event(g_frame.xcb)); free(ev)) {
        pthread_mutex_lock(&g_frame.mu);
        switch (ev->response_type & 0x7Fu) {
        case XCB_BUTTON_PRESS: frame_press((const xcb_button_press_event_t *)ev); break;
        case XCB_MOTION_NOTIFY: frame_drag((const xcb_motion_notify_event_t *)ev); break;
        case XCB_BUTTON_RELEASE: g_frame.held = false; break;
        case XCB_PROPERTY_NOTIFY: frame_property_changed((const xcb_property_notify_event_t *)ev); break;
        case XCB_DESTROY_NOTIFY:
            // Its input windows went with it.
            if (((const xcb_destroy_notify_event_t *)ev)->window == g_frame.win) g_frame.win = XCB_WINDOW_NONE;
            break;
        default: break;
        }
        pthread_mutex_unlock(&g_frame.mu);
    }
    return NULL;
}

// The user's own cursors where libXcursor is installed, the plain X11 ones otherwise. The cursors
// live as long as the connection that made them, so it stays open.
static void frame_load_cursors(void) {
    void *x11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL | RTLD_NODELETE);
    void *lib = dlopen("libXcursor.so.1", RTLD_LAZY | RTLD_LOCAL | RTLD_NODELETE);
    void *(*open_display)(const char *) = x11 ? (void *(*)(const char *))dlsym(x11, "XOpenDisplay") : NULL;
    int (*sync)(void *, int) = x11 ? (int (*)(void *, int))dlsym(x11, "XSync") : NULL;
    unsigned long (*load)(void *, const char *) = lib ? (unsigned long (*)(void *, const char *))dlsym(lib, "XcursorLibraryLoadCursor") : NULL;
    void *dpy = open_display && sync && load ? open_display(NULL) : NULL;
    for (int i = 0; dpy && i < HX_EDGES; i++) g_frame.cursor[i] = (xcb_cursor_t)load(dpy, k_cursors[i]);
    if (dpy) (void)sync(dpy, 0);
    xcb_font_t font = XCB_NONE;
    for (int i = 0; i < HX_EDGES; i++) {
        if (g_frame.cursor[i]) continue;
        if (!font) {
            font = xcb_generate_id(g_frame.xcb);
            xcb_open_font(g_frame.xcb, font, 6, "cursor");
        }
        g_frame.cursor[i] = xcb_generate_id(g_frame.xcb);
        xcb_create_glyph_cursor(g_frame.xcb, g_frame.cursor[i], font, font, k_cursor_glyphs[i], (uint16_t)(k_cursor_glyphs[i] + 1u),
                                0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF);
    }
}

static bool frame_connect(void) {
    if (g_frame.xcb) return xcb_connection_has_error(g_frame.xcb) == 0;
    if (g_frame.tried) return false;
    g_frame.tried = true;
    // On X11 or where windows_linux.c sent Orphic's windows there, and an X server answered.
    const char *wd = getenv("WAYLAND_DISPLAY");
    if ((wd && wd[0]) || !hx_is_x11()) return false;
    xcb_connection_t *c = xcb_connect(NULL, NULL);
    if (xcb_connection_has_error(c)) { xcb_disconnect(c); return false; }
    const xcb_query_extension_reply_t *ext = xcb_get_extension_data(c, &g_shape);
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(c));
    if (!ext || !ext->present || !it.rem) { xcb_disconnect(c); return false; }
    g_frame.xcb = c;
    g_frame.root = it.data->root;
    xcb_intern_atom_cookie_t asked[A_COUNT];
    for (int i = 0; i < A_COUNT; i++) asked[i] = xcb_intern_atom(c, 0, (uint16_t)strlen(k_atoms[i]), k_atoms[i]);
    for (int i = 0; i < A_COUNT; i++) {
        xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, asked[i], NULL);
        g_frame.atom[i] = r ? r->atom : XCB_ATOM_NONE;
        free(r);
    }
    g_frame.scale = frame_read_scale();
    frame_load_cursors();
    const uint32_t watch = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(c, g_frame.root, XCB_CW_EVENT_MASK, &watch);
    xcb_flush(c);
    pthread_t t;
    if (pthread_create(&t, NULL, frame_listen, NULL) != 0) { xcb_disconnect(c); g_frame.xcb = NULL; return false; }
    pthread_detach(t);
    return true;
}

static bool frame_is_ours(xcb_window_t win, const char *title) {
    char name[128];
    uint32_t n = frame_property(win, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, name, sizeof(name) - 4u);
    name[n] = '\0';
    uint32_t pid = 0;
    return strcmp(name, title) == 0
        && frame_property(win, g_frame.atom[A_PID], XCB_ATOM_CARDINAL, &pid, sizeof(pid)) == sizeof(pid)
        && pid == (uint32_t)getpid();
}

// A window that hasn't been shown yet sits right under the root, the newest on top.
static xcb_window_t frame_find(const char *title) {
    xcb_query_tree_reply_t *t = xcb_query_tree_reply(g_frame.xcb, xcb_query_tree(g_frame.xcb, g_frame.root), NULL);
    if (!t) return XCB_WINDOW_NONE;
    const xcb_window_t *kids = xcb_query_tree_children(t);
    xcb_window_t found = XCB_WINDOW_NONE;
    for (int i = xcb_query_tree_children_length(t) - 1; i >= 0 && !found; i--) {
        if (frame_is_ours(kids[i], title)) found = kids[i];
    }
    free(t);
    return found;
}

static xcb_window_t frame_input_window(xcb_cursor_t cursor, uint32_t events) {
    xcb_window_t w = xcb_generate_id(g_frame.xcb);
    const uint32_t values[2] = { events, cursor };
    xcb_create_window(g_frame.xcb, 0, w, g_frame.win, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT,
                      XCB_CW_EVENT_MASK | (cursor ? XCB_CW_CURSOR : 0u), values);
    return w;
}

static int frame_px(float pt) { return (int)lroundf(fminf(fmaxf(pt * g_frame.scale, 0.0f), 16000.0f)); }

static void frame_set_margin(int px) {
    const uint32_t all[4] = { (uint32_t)px, (uint32_t)px, (uint32_t)px, (uint32_t)px };
    xcb_change_property(g_frame.xcb, XCB_PROP_MODE_REPLACE, g_frame.win, g_frame.atom[A_EXTENTS], XCB_ATOM_CARDINAL, 32, 4, all);
}

uint64_t hex_mac_linux_frame_offered(void) {
    pthread_mutex_lock(&g_frame.mu);
    uint32_t grants = frame_connect() ? frame_desktop_grants() : 0u;
    pthread_mutex_unlock(&g_frame.mu);
    return (grants & 1u) != 0u ? grants : 0u;
}

uint64_t hex_mac_linux_frame_take(const uint8_t *title, uint64_t len, float margin) {
    char name[128];
    if (!hx_copy_cstr(title, len, name, sizeof(name)) || !isfinite(margin)) return 0;
    pthread_mutex_lock(&g_frame.mu);
    xcb_connection_t *c = g_frame.xcb;
    xcb_window_t win = c ? frame_find(name) : XCB_WINDOW_NONE;
    if (win) {
        g_frame.win = win;
        g_frame.number_count = 0;
        g_frame.held = false;
        const uint32_t watch = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
        xcb_change_window_attributes(c, win, XCB_CW_EVENT_MASK, &watch);
        // It was opened as a panel to be see-through, and those stay on top on every workspace.
        xcb_delete_property(c, win, g_frame.atom[A_STATE]);
        const uint32_t bare[5] = { 2, 0, 0, 0, 0 };
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, win, g_frame.atom[A_MOTIF], g_frame.atom[A_MOTIF], 32, 5, bare);
        // Has to be known when the window is first shown, or it would be placed off by the margin.
        frame_set_margin(frame_px(margin));
        g_frame.title = frame_input_window(XCB_NONE, XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_BUTTON_1_MOTION);
        for (int i = 0; i < HX_EDGES; i++) g_frame.edge[i] = frame_input_window(g_frame.cursor[i], XCB_EVENT_MASK_BUTTON_PRESS);
        xcb_map_subwindows(c, win);
        g_frame.state = frame_read_state();
    }
    pthread_mutex_unlock(&g_frame.mu);
    return win ? 1u : 0u;
}

// Sends the SHAPE request by hand, which saves a library that isn't installed everywhere.
static void frame_shape(xcb_window_t win, uint8_t op, const HxBox *boxes, uint32_t n) {
    struct {
        uint8_t major, minor;
        uint16_t length;
        uint8_t op, kind, order, pad;
        uint32_t window;
        int16_t dx, dy;
    } head = { .minor = 1, .op = op, .kind = SHAPE_INPUT, .window = win };
    struct iovec parts[4] = { { 0 }, { 0 }, { .iov_base = &head, .iov_len = sizeof(head) },
                              { .iov_base = (void *)(uintptr_t)boxes, .iov_len = n * sizeof(HxBox) } };
    const xcb_protocol_request_t req = { .count = 2, .ext = &g_shape, .opcode = 1, .isvoid = 1 };
    xcb_send_request(g_frame.xcb, 0, parts + 2, &req);
}

static void frame_place(xcb_window_t w, int x, int y, int width, int height) {
    const uint32_t at[4] = { (uint32_t)x, (uint32_t)y, (uint32_t)(width > 0 ? width : 1), (uint32_t)(height > 0 ? height : 1) };
    xcb_configure_window(g_frame.xcb, w, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, at);
}

// Where the eight edges go around a window at `m, m` that is `w` by `h`. They reach `out` pixels out
// of it and `in` pixels into it.
static void frame_place_edges(int m, int w, int h, int out, int in) {
    int t = out + in, c = frame_px(HX_CORNER_PT);
    int x0 = m - out, y0 = m - out, x1 = m + w - in, y1 = m + h - in;
    const int at[HX_EDGES][4] = {
        { x0, y0, c, c },                 { x0 + c, y0, x1 + t - x0 - 2 * c, t }, { x1 + t - c, y0, c, c },
        { x1, y0 + c, t, y1 + t - y0 - 2 * c }, { x1 + t - c, y1 + t - c, c, c },
        { x0 + c, y1, x1 + t - x0 - 2 * c, t }, { x0, y1 + t - c, c, c },         { x0, y0 + c, t, y1 + t - y0 - 2 * c },
    };
    for (int i = 0; i < HX_EDGES; i++) {
        frame_place(g_frame.edge[i], at[i][0], at[i][1], at[i][2], at[i][3]);
        // A corner is an L along the two edges, so it never covers a button in the title bar.
        if (i % 2 != 0) continue;
        bool right = i == 2 || i == 4, bottom = i >= 4;
        const HxBox legs[2] = {
            { 0, (int16_t)(bottom ? c - t : 0), (uint16_t)c, (uint16_t)t },
            { (int16_t)(right ? c - t : 0), 0, (uint16_t)t, (uint16_t)c },
        };
        frame_shape(g_frame.edge[i], SHAPE_SET, legs, 2);
    }
}

static void frame_apply(const float *z, uint64_t n) {
    xcb_connection_t *c = g_frame.xcb;
    int m = frame_px(z[0]), w = frame_px(z[1]), h = frame_px(z[2]), bar = frame_px(z[3]);
    int out = frame_px(z[4]), in = frame_px(-z[4]);
    frame_set_margin(m);
    // Everything but the round corners can be drawn without looking at what's below.
    int r = m > 0 ? frame_px(HX_CORNER_PT) : 0;
    const uint32_t opaque[8] = {
        (uint32_t)m, (uint32_t)(m + r), (uint32_t)w, (uint32_t)(h > 2 * r ? h - 2 * r : 0),
        (uint32_t)(m + r), (uint32_t)m, (uint32_t)(w > 2 * r ? w - 2 * r : 0), (uint32_t)h,
    };
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, g_frame.win, g_frame.atom[A_OPAQUE], XCB_ATOM_CARDINAL, 32, 8, opaque);
    const HxBox reach = { (int16_t)(m - out), (int16_t)(m - out), (uint16_t)(w + 2 * out), (uint16_t)(h + 2 * out) };
    frame_shape(g_frame.win, SHAPE_SET, &reach, 1);
    frame_place(g_frame.title, m, m, w, bar);
    const HxBox whole = { 0, 0, (uint16_t)w, (uint16_t)bar };
    frame_shape(g_frame.title, SHAPE_SET, &whole, 1);
    HxBox holes[HX_FRAME_HOLES];
    uint32_t count = (uint32_t)((n - HX_FRAME_FIXED) / 4u);
    for (uint32_t i = 0; i < count; i++) {
        const float *q = z + HX_FRAME_FIXED + 4u * i;
        holes[i] = (HxBox){ (int16_t)frame_px(q[0]), (int16_t)frame_px(q[1]), (uint16_t)frame_px(q[2]), (uint16_t)frame_px(q[3]) };
    }
    if (count) frame_shape(g_frame.title, SHAPE_SUBTRACT, holes, count);
    frame_place_edges(m, w, h, out, in);
    for (int i = 0; i < HX_EDGES; i++) {
        if (out + in > 0) xcb_map_window(c, g_frame.edge[i]);
        else xcb_unmap_window(c, g_frame.edge[i]);
    }
    xcb_flush(c);
}

// The margin, the window's width and height inside it, the title bar's height, how far out its edges
// can be grabbed (below zero is into the window, zero not at all), then the rectangles in the title
// bar that take clicks themselves. All in points.
uint64_t hex_mac_linux_frame_zones(const float *z, uint64_t n) {
    if (!z || n < HX_FRAME_FIXED || n > HX_FRAME_NUMBERS || (n - HX_FRAME_FIXED) % 4u != 0u) return 0;
    for (uint64_t i = 0; i < n; i++) if (!isfinite(z[i])) return 0;
    pthread_mutex_lock(&g_frame.mu);
    bool ok = g_frame.win != XCB_WINDOW_NONE;
    if (ok && (n != g_frame.number_count || memcmp(z, g_frame.numbers, n * sizeof(float)) != 0)) {
        memcpy(g_frame.numbers, z, n * sizeof(float));
        g_frame.number_count = n;
        frame_apply(z, n);
    }
    pthread_mutex_unlock(&g_frame.mu);
    return ok ? 1u : 0u;
}

uint64_t hex_mac_linux_frame_state(void) {
    pthread_mutex_lock(&g_frame.mu);
    uint32_t s = g_frame.win ? g_frame.state : 0u;
    pthread_mutex_unlock(&g_frame.mu);
    return s;
}

uint64_t hex_mac_linux_frame_button(uint64_t maximize) {
    pthread_mutex_lock(&g_frame.mu);
    bool ok = g_frame.win != XCB_WINDOW_NONE;
    if (ok && maximize) frame_toggle_maximized();
    else if (ok) frame_tell(g_frame.atom[A_CHANGE_STATE], ICONIC, 0, 0, 0, 0);
    pthread_mutex_unlock(&g_frame.mu);
    return ok ? 1u : 0u;
}

// The settings the desktop shares with X11 apps, as they come (`linux_frame.blood` reads them).
uint64_t hex_mac_linux_frame_settings(uint8_t *out, uint64_t cap) {
    if (!out || cap < 16u) return 0;
    pthread_mutex_lock(&g_frame.mu);
    xcb_window_t from = g_frame.xcb ? frame_owner(g_frame.atom[A_XSETTINGS_OWNER]) : XCB_WINDOW_NONE;
    uint32_t n = from ? frame_property(from, g_frame.atom[A_XSETTINGS], g_frame.atom[A_XSETTINGS], out, (uint32_t)(cap & ~3ull)) : 0u;
    pthread_mutex_unlock(&g_frame.mu);
    return n;
}
