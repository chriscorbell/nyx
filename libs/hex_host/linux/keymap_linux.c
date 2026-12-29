// What the shortcut listener (hotkey_linux.c) knows about keys and buttons: the middle button's press and
// drag, evdev codes as canonical ANSI keycodes, and the spare key that stops a lone Alt from opening menus.
#include "linux_util.h"
#include <dlfcn.h>
#include <linux/input.h>
#include <string.h>

// Matches src/hotkey.blood MOD_* bits.
#define HX_MOD_L_CMD   (1uLL << 0)
#define HX_MOD_R_CMD   (1uLL << 1)
#define HX_MOD_L_OPT   (1uLL << 2)
#define HX_MOD_R_OPT   (1uLL << 3)
#define HX_MOD_L_CTRL  (1uLL << 4)
#define HX_MOD_R_CTRL  (1uLL << 5)
#define HX_MOD_L_SHIFT (1uLL << 6)
#define HX_MOD_R_SHIFT (1uLL << 7)
#define HX_MOD_FN      (1uLL << 8)

// Maps evdev BTN_MIDDLE value (1=down, 0=up, 2=repeat) to HK_EV_MIDDLE_MOUSE phase
// (0=MiddleDown, 1=MiddleDrag, 2=MiddleUp); returns -1 for ignored values such as repeat.
int hx_evdev_middle_mouse_phase(int value) { return value == 1 ? 0 : (value == 0 ? 2 : -1); }

static int hx_middle_check_drag(HxMiddlePress *st) { // |dx|/|dy| >= 4 first, so squaring can't overflow
    if (st->dx >= 4 || st->dx <= -4 || st->dy >= 4 || st->dy <= -4 ||
        st->dx * st->dx + st->dy * st->dy >= HX_MIDDLE_DRAG_DIST_SQ) {
        st->dragged = true;
        return 1;
    }
    return -1;
}

// Tracks BTN_MIDDLE down/drag/up across evdev EV_KEY and EV_REL (REL_X/REL_Y) events, matching
// mac/hotkey_mac.m: emits 0 on down (when enabled), 1 once when dx^2 + dy^2 >= 16 while held,
// and 2 on release (resetting state, even if disabled mid-hold). Returns -1 when nothing emits.
int hx_evdev_middle_mouse_event(HxMiddlePress *st, bool enabled, uint16_t type, uint16_t code, int32_t value) {
    if (!st) return -1;
    if (type == EV_KEY && code == BTN_MIDDLE) {
        int phase = hx_evdev_middle_mouse_phase(value);
        if (phase == 0) {
            if (!enabled) return -1;
            *st = (HxMiddlePress){ .dx = 0, .dy = 0, .down = true, .dragged = false };
            return 0;
        }
        if (phase == 2) {
            if (!st->down) return -1;
            *st = (HxMiddlePress){ 0 };
            return 2;
        }
        return -1;
    }
    if (type == EV_REL && (code == REL_X || code == REL_Y)) {
        if (!st->down || st->dragged) return -1;
        if (code == REL_X) st->dx += (int64_t)value;
        else st->dy += (int64_t)value;
        return hx_middle_check_drag(st);
    }
    return -1;
}

// Tracks X11 wire xEvent middle-button (button 2) ButtonPress (4), ButtonRelease (5), and
// MotionNotify (6) using rootX/rootY (INT16 at bytes 20..23). Reuses hx_evdev_middle_mouse_event
// for press/release state and hx_middle_check_drag for the shared HX_MIDDLE_DRAG_DIST_SQ threshold.
// data_bytes is in bytes (XRecordInterceptData.data_len is in 4-byte units).
int hx_x11_middle_mouse_event(HxMiddlePress *st, bool enabled, const uint8_t *data, size_t data_bytes) {
    if (!st || !data || data_bytes < 2u) return -1;
    uint8_t type = data[0] & 0x7Fu;
    if (type == 6u) {
        if (!st->down || st->dragged || !st->x11_has_pos || data_bytes < 24u) return -1;
        int16_t rx = 0, ry = 0;
        memcpy(&rx, data + 20, sizeof(rx));
        memcpy(&ry, data + 22, sizeof(ry));
        st->dx = (int64_t)rx - (int64_t)st->x11_x;
        st->dy = (int64_t)ry - (int64_t)st->x11_y;
        return hx_middle_check_drag(st);
    }
    if (data[1] != 2u) return -1;
    if (type == 4u) {
        if (data_bytes < 24u) return -1;
        int phase = hx_evdev_middle_mouse_event(st, enabled, EV_KEY, BTN_MIDDLE, 1);
        if (phase == 0) {
            memcpy(&st->x11_x, data + 20, sizeof(st->x11_x));
            memcpy(&st->x11_y, data + 22, sizeof(st->x11_y));
            st->x11_has_pos = true;
        }
        return phase;
    }
    if (type == 5u) return hx_evdev_middle_mouse_event(st, enabled, EV_KEY, BTN_MIDDLE, 0);
    return -1;
}

uint64_t hx_evdev_mod_bit(uint32_t code) {
    switch (code) {
        case KEY_LEFTMETA:   return HX_MOD_L_CMD;
        case KEY_RIGHTMETA:  return HX_MOD_R_CMD;
        case KEY_LEFTALT:    return HX_MOD_L_OPT;
        case KEY_RIGHTALT:   return HX_MOD_R_OPT;
        case KEY_LEFTCTRL:   return HX_MOD_L_CTRL;
        case KEY_RIGHTCTRL:  return HX_MOD_R_CTRL;
        case KEY_LEFTSHIFT:  return HX_MOD_L_SHIFT;
        case KEY_RIGHTSHIFT: return HX_MOD_R_SHIFT;
        case KEY_FN:         return HX_MOD_FN;
        default:             return 0;
    }
}

// Maps Linux evdev KEY_* (and X11 evdev keycode - 8) to canonical ANSI keycode in src/hotkey.blood.
int hx_evdev_to_ansi_keycode(uint32_t code) {
    switch (code) {
        case KEY_A: return 0;   case KEY_S: return 1;   case KEY_D: return 2;   case KEY_F: return 3;
        case KEY_H: return 4;   case KEY_G: return 5;   case KEY_Z: return 6;   case KEY_X: return 7;
        case KEY_C: return 8;   case KEY_V: return 9;   case KEY_B: return 11;  case KEY_Q: return 12;
        case KEY_W: return 13;  case KEY_E: return 14;  case KEY_R: return 15;  case KEY_Y: return 16;
        case KEY_T: return 17;  case KEY_1: return 18;  case KEY_2: return 19;  case KEY_3: return 20;
        case KEY_4: return 21;  case KEY_6: return 22;  case KEY_5: return 23;  case KEY_EQUAL: return 24;
        case KEY_9: return 25;  case KEY_7: return 26;  case KEY_MINUS: return 27; case KEY_8: return 28;
        case KEY_0: return 29;  case KEY_RIGHTBRACE: return 30; case KEY_O: return 31;
        case KEY_U: return 32;  case KEY_LEFTBRACE: return 33;  case KEY_I: return 34;
        case KEY_P: return 35;  case KEY_ENTER: return 36;      case KEY_L: return 37;
        case KEY_J: return 38;  case KEY_APOSTROPHE: return 39; case KEY_K: return 40;
        case KEY_SEMICOLON: return 41; case KEY_BACKSLASH: return 42; case KEY_COMMA: return 43;
        case KEY_SLASH: return 44;     case KEY_N: return 45;   case KEY_M: return 46;
        case KEY_DOT: return 47;       case KEY_TAB: return 48; case KEY_SPACE: return 49;
        case KEY_GRAVE: return 50;     case KEY_BACKSPACE: return 51; case KEY_ESC: return 53;
        case KEY_CAPSLOCK: return 57;
        case KEY_F5: return 96;  case KEY_F6: return 97;  case KEY_F7: return 98;  case KEY_F3: return 99;
        case KEY_F8: return 100; case KEY_F9: return 101; case KEY_F11: return 103; case KEY_F13: return 105;
        case KEY_F14: return 107; case KEY_F10: return 109; case KEY_F12: return 111; case KEY_F15: return 113;
        case KEY_INSERT: return 114; case KEY_HOME: return 115; case KEY_PAGEUP: return 116;
        case KEY_DELETE: return 117; case KEY_END: return 119;  case KEY_PAGEDOWN: return 121;
        case KEY_F4: return 118; case KEY_F2: return 120; case KEY_F1: return 122;
        case KEY_LEFT: return 123; case KEY_RIGHT: return 124; case KEY_DOWN: return 125; case KEY_UP: return 126;
        default: return -1;
    }
}

// ---- Right Alt ----

bool hx_right_alt_is_plain(const unsigned long *syms, int count) {
    for (int i = 0; syms && i < count; i++) {
        if (syms[i] != 0 && syms[i] != 0xFFEAuL && syms[i] != 0xFFE8uL) return false; // Alt_R, Meta_R
    }
    return true;
}

// 1 when Right Alt is AltGr or Compose on a layout in use. Wayland doesn't say, so it counts as one there.
uint64_t hex_mac_right_alt_types(void) {
    if (hx_is_wayland()) return 1u;
    void *x11 = hx_is_x11() ? dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL) : NULL;
    if (!x11) return 0u;
    void *(*xopen)(const char *) = dlsym(x11, "XOpenDisplay");
    int (*xclose)(void *) = dlsym(x11, "XCloseDisplay");
    unsigned long *(*mapping)(void *, uint8_t, int, int *) = dlsym(x11, "XGetKeyboardMapping");
    int (*xfree)(void *) = dlsym(x11, "XFree");
    void *dpy = xopen && xclose && mapping && xfree ? xopen(NULL) : NULL;
    bool plain = true;
    if (dpy) {
        int per = 0;
        unsigned long *syms = mapping(dpy, KEY_RIGHTALT + 8, 1, &per);
        plain = hx_right_alt_is_plain(syms, per);
        if (syms) xfree(syms);
        xclose(dpy);
    }
    dlclose(x11);
    return plain ? 0u : 1u;
}

// ---- A lone Alt or Super on X11 ----
//
// Letting go of an Alt that no other key interrupted puts the focus in an app's menu bar, and a lone Super opens
// the desktop's menu. When such a key is the dictation shortcut, the text would land there. So a key that means
// nothing is tapped while it's held, as hotkey_win.c does.

bool hx_mask_wanted(uint64_t mods) { return (mods & (HX_MOD_L_CMD | HX_MOD_R_CMD | HX_MOD_L_OPT | HX_MOD_R_OPT)) != 0; }

uint8_t hx_spare_keycode(const unsigned long *syms, int first, int count, int per) {
    if (!syms || first < 8 || count <= 0 || per <= 0) return 0;
    for (int i = count - 1; i >= 0; i--) {
        int code = first + i;
        if (code > 255 || hx_evdev_mod_bit((uint32_t)(code - 8)) != 0 || hx_evdev_to_ansi_keycode((uint32_t)(code - 8)) >= 0) continue;
        int s = 0;
        while (s < per && syms[(size_t)i * (size_t)per + (size_t)s] == 0) s++;
        if (s == per) return (uint8_t)code;
    }
    return 0;
}

HxMaskTap hx_mask_open(void *x11, void *xtst, void *dpy) {
    HxMaskTap m = { 0 };
    int (*keycodes)(void *, int *, int *) = dlsym(x11, "XDisplayKeycodes");
    unsigned long *(*mapping)(void *, uint8_t, int, int *) = dlsym(x11, "XGetKeyboardMapping");
    int (*xfree)(void *) = dlsym(x11, "XFree");
    m.flush = dlsym(x11, "XFlush");
    m.key = dlsym(xtst, "XTestFakeKeyEvent");
    if (!keycodes || !mapping || !xfree || !m.flush || !m.key) return m;
    int first = 0, last = 0, per = 0;
    keycodes(dpy, &first, &last);
    unsigned long *syms = first >= 8 && last >= first ? mapping(dpy, (uint8_t)first, last - first + 1, &per) : NULL;
    if (!syms) return m;
    m.code = hx_spare_keycode(syms, first, last - first + 1, per);
    m.dpy = dpy;
    xfree(syms);
    return m;
}

void hx_mask_tap(const HxMaskTap *m) {
    if (!m || m->code == 0) return;
    m->key(m->dpy, m->code, 1, 0);
    m->key(m->dpy, m->code, 0, 0);
    m->flush(m->dpy);
}
