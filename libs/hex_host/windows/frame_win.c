// Lets Orphic draw its own title bar on Windows.
//
// pkg/ui already moves and resizes the window, leaves the rects we name to the page, and acts on
// the window's buttons. It expects those 32 points high, though, and Orphic's title bar is taller. The
// subclass here makes the whole height of it a button, and remembers which one the mouse is on, so
// Orphic can draw them. Windows still opens its snap layouts over the maximize button.
#include "win_util.h"
#include <commctrl.h>
#include <math.h>
#include <string.h>
#include <windowsx.h>

#define HX_FRAME_SUBCLASS_ID 0x4E79u
#define HX_FRAME_BUTTON_W 46.0f
#define HX_FRAME_FIXED 5
#define HX_FRAME_HOLES 16
#define HX_FRAME_NUMBERS (HX_FRAME_FIXED + 4 * HX_FRAME_HOLES)

#define BLOOD_WIN_TITLEBAR_CUSTOM_BUTTONS 0x1u
#define BLOOD_WIN_TITLEBAR_NO_F11 0x4u
extern uint32_t blood_win_set_titlebar(void *hwnd, float height_pt, uint32_t flags,
                                       const float *client_rects_xywh, uint32_t rect_count);
uint32_t hx_blood_win_set_titlebar_fallback(void *h, float hp, uint32_t f, const float *r, uint32_t n) {
    (void)h; (void)hp; (void)f; (void)r; (void)n; return 0u;
}
#pragma comment(linker, "/alternatename:blood_win_set_titlebar=hx_blood_win_set_titlebar_fallback")

enum { FRAME_OFFERED = 1, FRAME_STATE = 2, FRAME_MINIMIZE = 3, FRAME_MAXIMIZE = 4 };
enum { FRAME_IS_MAXIMIZED = 1 };

// Used by the thread that owns the window, and only by that one.
static struct {
    HWND     hwnd;
    float    bar_pt;
    uint32_t hot, pressed; // 1 minimize, 2 maximize, 3 close
    float    numbers[HX_FRAME_NUMBERS];
    uint64_t number_count;
} g_frame;

uint32_t hx_frame_button(WPARAM ht) {
    return ht == HTMINBUTTON ? 1u : ht == HTMAXBUTTON ? 2u : ht == HTCLOSE ? 3u : 0u;
}

// What the part of the title bar at `x, y` is, in points of a window `w` wide. pkg/ui called it `ht`.
LRESULT hx_frame_hit(LRESULT ht, float x, float y, float w, float bar) {
    if (ht != HTCAPTION || y < 0.0f || y >= bar || x >= w) return ht;
    static const LRESULT from_right[3] = { HTCLOSE, HTMAXBUTTON, HTMINBUTTON };
    int i = (int)((w - x) / HX_FRAME_BUTTON_W);
    return i >= 0 && i < 3 ? from_right[i] : ht;
}

// The menu a right click on any other title bar opens. Windows only shows it over one it drew itself.
static void hx_frame_menu(HWND hwnd, POINT at) {
    HMENU menu = GetSystemMenu(hwnd, FALSE);
    if (!menu) return;
    UINT when_max = IsZoomed(hwnd) ? MF_ENABLED : MF_GRAYED, when_not = IsZoomed(hwnd) ? MF_GRAYED : MF_ENABLED;
    (void)EnableMenuItem(menu, SC_RESTORE, MF_BYCOMMAND | when_max);
    (void)EnableMenuItem(menu, SC_MOVE, MF_BYCOMMAND | when_not);
    (void)EnableMenuItem(menu, SC_SIZE, MF_BYCOMMAND | when_not);
    (void)EnableMenuItem(menu, SC_MAXIMIZE, MF_BYCOMMAND | when_not);
    int picked = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, hwnd, NULL);
    if (picked) (void)PostMessageW(hwnd, WM_SYSCOMMAND, (WPARAM)picked, 0);
}

static LRESULT CALLBACK hx_frame_subclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    (void)ref;
    switch (msg) {
    case WM_NCHITTEST: {
        LRESULT ht = DefSubclassProc(hwnd, msg, wp, lp);
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT cr;
        UINT dpi = GetDpiForWindow(hwnd);
        if (dpi < 48u || !GetClientRect(hwnd, &cr) || !ScreenToClient(hwnd, &pt)) return ht;
        float s = (float)dpi / 96.0f;
        return hx_frame_hit(ht, (float)pt.x / s, (float)pt.y / s, (float)cr.right / s, g_frame.bar_pt);
    }
    // Set before pkg/ui sees the message, because it's what wakes Orphic to draw.
    case WM_NCMOUSEMOVE:
        g_frame.hot = hx_frame_button(wp);
        if (g_frame.pressed != g_frame.hot) g_frame.pressed = 0;
        break;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        g_frame.hot = g_frame.pressed = hx_frame_button(wp);
        break;
    case WM_NCLBUTTONUP:
        // The window moves away from under the mouse after minimize and maximize.
        if (g_frame.pressed == hx_frame_button(wp) && g_frame.pressed != 3u) g_frame.hot = 0;
        g_frame.pressed = 0;
        break;
    case WM_NCRBUTTONDOWN:
        if (wp == HTCAPTION) return 0;
        break;
    case WM_NCRBUTTONUP:
        if (wp != HTCAPTION) break;
        hx_frame_menu(hwnd, (POINT){ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        return 0;
    case WM_NCMOUSELEAVE:
        g_frame.hot = g_frame.pressed = 0;
        break;
    case WM_NCDESTROY:
        (void)RemoveWindowSubclass(hwnd, hx_frame_subclass, id);
        if (g_frame.hwnd == hwnd) memset(&g_frame, 0, sizeof(g_frame));
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static bool hx_frame_set(HWND hwnd, float bar, const float *holes, uint32_t n) {
    return blood_win_set_titlebar((void *)hwnd, bar, BLOOD_WIN_TITLEBAR_NO_F11 | BLOOD_WIN_TITLEBAR_CUSTOM_BUTTONS, holes, n) == 1u;
}

uint64_t hex_mac_frame_take(const uint8_t *title, uint64_t len, float margin) {
    (void)margin; // Windows draws the shadow itself.
    wchar_t name[128];
    if (!hx_utf8_to_wide_buf(title, len, name, 128)) return 0;
    HWND hwnd = hx_win_find_own_hwnd(HX_BLOOD_UI_CLASS, name, NULL);
    if (!hwnd || GetWindowThreadProcessId(hwnd, NULL) != GetCurrentThreadId()) return 0;
    if (!hx_frame_set(hwnd, 32.0f, NULL, 0) || !SetWindowSubclass(hwnd, hx_frame_subclass, HX_FRAME_SUBCLASS_ID, 0)) return 0;
    memset(&g_frame, 0, sizeof(g_frame));
    g_frame.hwnd = hwnd;
    g_frame.bar_pt = 32.0f;
    return 1u;
}

uint64_t hex_mac_frame_zones(const float *z, uint64_t n) {
    if (!z || !g_frame.hwnd || n < HX_FRAME_FIXED || n > HX_FRAME_NUMBERS || (n - HX_FRAME_FIXED) % 4u != 0u) return 0;
    for (uint64_t i = 0; i < n; i++) if (!isfinite(z[i])) return 0;
    if (n == g_frame.number_count && memcmp(z, g_frame.numbers, (size_t)n * sizeof(float)) == 0) return 1u;
    if (!hx_frame_set(g_frame.hwnd, z[3], z + HX_FRAME_FIXED, (uint32_t)((n - HX_FRAME_FIXED) / 4u))) return 0;
    memcpy(g_frame.numbers, z, (size_t)n * sizeof(float));
    g_frame.number_count = n;
    g_frame.bar_pt = z[3];
    return 1u;
}

uint64_t hex_mac_frame_act(uint64_t what) {
    if (what == FRAME_OFFERED) return 1u;
    HWND hwnd = g_frame.hwnd;
    if (!hwnd) return 0;
    if (what == FRAME_STATE)
        return (IsZoomed(hwnd) ? FRAME_IS_MAXIMIZED : 0u) | ((uint64_t)g_frame.hot << 8) | ((uint64_t)g_frame.pressed << 10);
    if (what != FRAME_MINIMIZE && what != FRAME_MAXIMIZE) return 0;
    WPARAM sc = what == FRAME_MINIMIZE ? SC_MINIMIZE : IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE;
    return PostMessageW(hwnd, WM_SYSCOMMAND, sc, 0) ? 1u : 0u;
}

// Every Windows app has its buttons in the same order.
uint64_t hex_mac_frame_buttons(uint8_t *out, uint64_t cap) {
    return hx_write_utf8(":minimize,maximize,close", out, cap);
}
