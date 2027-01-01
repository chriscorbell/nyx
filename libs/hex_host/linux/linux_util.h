#ifndef HEX_LINUX_UTIL_H
#define HEX_LINUX_UTIL_H

#include "hex_host.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

// Bounded C-string helpers (reject embedded NULs).
bool     hx_copy_cstr(const uint8_t *src, uint64_t len, char *dst, size_t dst_cap);
char    *hx_dup_cstr(const uint8_t *src, uint64_t len, size_t max_len);
uint64_t hx_write_utf8(const char *s, uint8_t *out, uint64_t cap);
void     hx_strlcpy(char *dst, const char *src, size_t cap);

// Session & PATH helpers (used by audio_linux.c, hotkey_linux.c, and runtime_linux.c).
bool hx_is_wayland(void);
bool hx_is_x11(void);
// Holds the Wayland display's name while Orphic's windows go through X11 (windows_linux.c).
#define HX_WAYLAND_BEHIND_X11 "ORPHIC_WAYLAND_DISPLAY"
// The Wayland display's name, or NULL outside a Wayland session.
const char *hx_wayland_display(void);
enum { HX_LAYER_SHELL_UNKNOWN = 0, HX_LAYER_SHELL_MISSING = 1, HX_LAYER_SHELL_PRESENT = 2 };
int  hx_wl_layer_shell(void);
int  hx_x11_local_display(const char *display);
bool hx_has_cmd(const char *name);

// Safe subprocess helpers (posix_spawnp, never /bin/sh -c; used by audio_linux.c and media_linux.c).
int     hx_spawn_wait(char *const argv[], int timeout_ms);
// The command speaks English, whatever the desktop's language, because Orphic reads what it says.
ssize_t hx_spawn_capture(char *const argv[], char *out, size_t out_cap, int timeout_ms);
bool    hx_spawn_write_stdin(char *const argv[], const uint8_t *data, size_t len, int timeout_ms);
void    hx_sanitize_tsv(char *s);
// One `pid\tbinary\tname\n` for each app that is listening on a microphone (mic_apps_linux.c).
size_t  hx_scan_mic_apps(char *out, size_t cap);

// Process-lifetime state anchor & optional X11/XTest dlopen helpers called by linux_*.blood.
uint64_t hex_mac_linux_wake_fd(void);
uint64_t hex_mac_linux_wake_take(void);
void     hex_mac_linux_anchor_lock(void);
void     hex_mac_linux_anchor_unlock(void);
uint64_t hex_mac_linux_anchor_get(void);
void     hex_mac_linux_anchor_set(uint64_t id);
bool     hx_linux_is_kde_desktop(const char *xdg_desktop, const char *kde_full);
uint64_t hx_kde_next_mgr_state(uint64_t prev, bool definite, bool has_mgr);
uint64_t hex_mac_linux_kde_active_window(uint8_t *app_out, uint64_t app_cap,
                                         uint8_t *title_out, uint64_t title_cap,
                                         int64_t *meta_out, uint64_t meta_cap);
uint64_t hex_mac_linux_kde_active_window_fresh(uint8_t *app_out, uint64_t app_cap,
                                               uint8_t *title_out, uint64_t title_cap,
                                               int64_t *meta_out, uint64_t meta_cap);
uint64_t hex_mac_linux_kde_supported(void);
uint64_t hex_mac_linux_x11_active_window(uint8_t *app_out, uint64_t app_cap,
                                         uint8_t *title_out, uint64_t title_cap,
                                         int64_t *meta_out, uint64_t meta_cap);
uint64_t hex_mac_linux_x11_active_window_supported(void);
uint64_t hex_mac_linux_xtest_chord(uint64_t ctrl, uint64_t shift, uint64_t keysym);
uint64_t hex_mac_linux_portal_paste_available(void);
uint64_t hex_mac_linux_portal_paste_ask(void);
uint64_t hex_mac_linux_portal_paste_state(void);
// Returns 0 = not sent (safe to fall back), 1 = sent, 2 = ambiguous (may have been sent).
uint64_t hex_mac_linux_portal_chord(uint64_t ctrl, uint64_t shift, uint64_t evdev_code, uint64_t keysym,
                                    uint64_t settle_ms);
// Two-phase guarded paste: `prepare` opens the session and waits out settlement (returns 1 ready, 0 failed);
// `inject_ready` injects immediately ONLY on an already-open session (never reopens or sleeps).
uint64_t hex_mac_linux_portal_prepare(uint64_t settle_ms);
uint64_t hex_mac_linux_portal_inject_ready(uint64_t ctrl, uint64_t shift, uint64_t evdev_code, uint64_t keysym);
uint64_t hex_mac_linux_shortcuts_offered(void);
uint64_t hex_mac_linux_shortcuts_ask(const uint8_t *dictate, uint64_t dictate_len,
                                     const uint8_t *paste, uint64_t paste_len);
uint64_t hex_mac_linux_shortcuts_state(void);
uint64_t hex_mac_linux_shortcuts_changes(void);
uint64_t hex_mac_linux_shortcuts_ping(void);
uint64_t hex_mac_linux_shortcuts_keys(uint64_t which, uint8_t *out, uint64_t cap);
uint64_t hex_mac_linux_shortcuts_configure(void);
uint64_t hex_mac_linux_cancel_key(uint64_t what);
uint64_t hex_mac_linux_cancel_state(void);
uint64_t hex_mac_linux_wayland_output_index(const uint8_t *name, uint64_t name_len);
// Puts Orphic's windows on X11 where Wayland can't place them, and returns 1 when that's where they
// go. Call once, before any window or thread.
uint64_t hex_mac_linux_choose_windows(void);
// The pages an open browser shows (call_linux.c): `U<TAB>address` and `T<TAB>window title` lines.
uint64_t hex_mac_linux_call_pages(const uint8_t *browser, uint64_t browser_len, uint8_t *out, uint64_t cap);
uint64_t hex_mac_linux_screen_reading(uint64_t what);
uint64_t hex_mac_linux_pill_hover(float hx, float hy, float hw, float hh, float end_w,
                                  uint64_t interactive, float *out_xy, uint64_t cap);
float    hx_x11_scale(const char *resources);
// A title bar of Orphic's own (frame_linux.c). Offered: 0 no, 1 without a margin, 3 with one.
uint64_t hex_mac_linux_frame_offered(void);
uint64_t hex_mac_linux_frame_take(const uint8_t *title, uint64_t len, float margin);
uint64_t hex_mac_linux_frame_state(void);
uint64_t hex_mac_linux_frame_button(uint64_t maximize);
uint64_t hex_mac_linux_frame_zones(const float *z, uint64_t n);
uint64_t hex_mac_linux_frame_settings(uint8_t *out, uint64_t cap);

// Pure hotkey helpers exposed for unit tests.
// Matches mac/hotkey_mac.m: emit MiddleDrag (1) once when dx^2 + dy^2 >= 16 while held.
#define HX_MIDDLE_DRAG_DIST_SQ 16

typedef struct {
    int64_t dx;
    int64_t dy;
    int16_t x11_x;
    int16_t x11_y;
    bool    down;
    bool    dragged;
    bool    x11_has_pos;
} HxMiddlePress;

int      hx_evdev_to_ansi_keycode(uint32_t evdev_code);
uint64_t hx_evdev_mod_bit(uint32_t evdev_code);
int      hx_evdev_middle_mouse_phase(int evdev_value);
int      hx_evdev_middle_mouse_event(HxMiddlePress *st, bool enabled, uint16_t type, uint16_t code, int32_t value);
int      hx_x11_middle_mouse_event(HxMiddlePress *st, bool enabled, const uint8_t *data, size_t data_bytes);
bool     hx_evdev_should_warn_perm(size_t opened, size_t seen, size_t perm_denied);
uint64_t hx_hotkey_start_with_fd(int fd);

// keymap_linux.c: a key that means nothing, tapped while a lone Alt or Super is held to dictate, so letting go
// of it doesn't open a menu and take the focus from the text box (X11 only).
typedef struct {
    void   *dpy;
    int   (*key)(void *dpy, unsigned code, int down, unsigned long delay);
    int   (*flush)(void *dpy);
    uint8_t code; // 0 = no key without a meaning
} HxMaskTap;

bool      hx_mask_wanted(uint64_t mods);
// The highest key code with no symbol in an X keyboard map of `count` codes from `first`, `per` symbols each.
bool      hx_right_alt_is_plain(const unsigned long *syms, int count);
uint8_t   hx_spare_keycode(const unsigned long *syms, int first, int count, int per);
HxMaskTap hx_mask_open(void *x11, void *xtst, void *dpy);
void      hx_mask_tap(const HxMaskTap *m);

// Compile-time evdev directory override; pass -DHX_EVDEV_DIR='""' in headless
// unit tests so hotkey probes never open or watch /dev/input/event*.
#ifndef HX_EVDEV_DIR
#define HX_EVDEV_DIR "/dev/input"
#endif

// Lock-free SPSC float ring (used by audio_linux.c and exercised by unit tests).
#define HX_AUDIO_RING_CAP  (1u << 18)
#define HX_AUDIO_RING_MASK (HX_AUDIO_RING_CAP - 1u)

typedef struct {
    float   *buf;
    uint64_t cap;
    _Atomic uint64_t w;
    _Atomic uint64_t r;
    _Atomic uint64_t dropped;
} HxFloatRing;

bool     hx_ring_init(HxFloatRing *ring, uint64_t cap_pow2);
void     hx_ring_free(HxFloatRing *ring);
void     hx_ring_push(HxFloatRing *ring, const float *samples, uint64_t count);
uint64_t hx_ring_drain(HxFloatRing *ring, float *out, uint64_t out_cap);

#endif
