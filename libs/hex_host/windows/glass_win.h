// Shared Windows 11 floating-overlay helper (header-only C11, Direct2D + DirectWrite + DWM).
// Colors, sizes and fonts are Geist's, from mac/geist_host.h.
// COM vtable slots verified against Windows SDK 10.0.26100.0 (x86_64-pc-windows-msvc).
#ifndef HEX_GLASS_WIN_H
#define HEX_GLASS_WIN_H
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "win_util.h"
#include "geist_host.h"
#include <unknwn.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define HG_PI 3.14159265358979323846
enum { HG_DWMWA_NO_TRANS = 3, HG_DWMWA_DARK = 20, HG_DWMWA_CORNER = 33, HG_DWMWA_BORDER = 34 };

static inline double hg_unit(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
static inline float  hg_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float  hg_inner_r(float outer_r, float inset) { return outer_r > inset ? outer_r - inset : 0.0f; }

typedef struct { double dur, bounce; } HgCurve;
typedef struct { double x, v, to; } HgTrack;
#define HG_C_ENTER ((HgCurve){ 0.26, 0.16 })
#define HG_C_MOVE  ((HgCurve){ 0.34, 0.16 })
static inline HgTrack hg_at(double x) { return (HgTrack){ x, 0.0, x }; }
static inline HgTrack hg_from(double x, double to) { return (HgTrack){ x, 0.0, to }; }
static inline void hg_spring(HgTrack *t, HgCurve c, double dt) {
    double w = 2.0 * HG_PI / (c.dur > 1e-4 ? c.dur : 1e-4), z = 1.0 - c.bounce;
    double d = t->x - t->to, e = exp(-z * w * dt);
    if (z > 0.9999) {
        double k = t->v + w * d;
        t->x = t->to + (d + k * dt) * e; t->v = (t->v - w * k * dt) * e;
        return;
    }
    double wd = w * sqrt(1.0 - z * z), s = sin(wd * dt), o = cos(wd * dt), k = (t->v + z * w * d) / wd;
    t->x = t->to + (d * o + k * s) * e;
    t->v = ((k * wd - z * w * d) * o - (d * wd + z * w * k) * s) * e;
}
static inline bool hg_step(HgTrack *t, HgCurve c, double dt, double rest) {
    if (t->x == t->to && t->v == 0.0) return false;
    hg_spring(t, c, dt < 0.0 ? 0.0 : (dt > 0.1 ? 0.1 : dt));
    if (fabs(t->x - t->to) < rest && fabs(t->v) < rest * 24.0) { t->x = t->to; t->v = 0.0; }
    return true;
}
static inline double hg_now_sec(void) {
    LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return f.QuadPart > 0 ? (double)c.QuadPart / (double)f.QuadPart : 0.0;
}
static inline bool hg_reduce_motion(void) {
    BOOL on = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0) ? !on : false;
}

// ---- Minimal C11 Direct2D 1.0 + DirectWrite ABI types ----
typedef struct { void *const *vt; } HgCom;
typedef struct { float r, g, b, a; } HgColor;
typedef struct { float x, y; } HgPt;
typedef struct { float l, t, r, b; } HgRect;
typedef struct { HgRect rect; float rx, ry; } HgRRect;
typedef struct { float m11, m12, m21, m22, dx, dy; } HgMat;
typedef struct { UINT32 format, alphaMode; } HgPixFmt;
typedef struct { UINT32 type; HgPixFmt fmt; float dpiX, dpiY; UINT32 usage, minLevel; } HgRtProps;
typedef struct { UINT32 sc, ec, dc, lj; float ml; UINT32 ds; float off; } HgStrokeProps;
typedef struct { HgRect bounds; HgCom *mask; UINT32 maskAA; HgMat maskX; float opacity; HgCom *opBrush; UINT32 opts; } HgLayerParams;
typedef struct { UINT32 gran, delim, delimCount; } HgTrim;
typedef struct { float left, top, w, wws, h, lw, lh; UINT32 maxBidi, lines; } HgTextMetrics;

_Static_assert(sizeof(HgColor) == 16 && sizeof(HgRect) == 16 && sizeof(HgRRect) == 24, "D2D geom");
_Static_assert(sizeof(HgRtProps) == 28 && sizeof(HgStrokeProps) == 28, "D2D props");
_Static_assert(sizeof(HgLayerParams) == 72 && sizeof(HgTextMetrics) == 36, "D2D/DW");

static const GUID k_hg_iid_d2d1   = { 0x06152247, 0x6f50, 0x465a, { 0x92, 0x45, 0x11, 0x8b, 0xfd, 0x3b, 0x60, 0x07 } };
static const GUID k_hg_iid_dwrite = { 0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 } };
static const GUID k_hg_iid_dwrite3  = { 0x9a1b41c3, 0xd3bb, 0x466a, { 0x87, 0xfc, 0xfe, 0x67, 0x55, 0x6a, 0x3b, 0x65 } };
static const GUID k_hg_iid_fontset1 = { 0x3ff7715f, 0x3cdc, 0x4dc6, { 0x9b, 0x72, 0xec, 0x56, 0x21, 0xdc, 0xca, 0xfd } };
static const HgMat k_hg_ident = { 1, 0, 0, 1, 0, 0 };

HRESULT WINAPI D2D1CreateFactory(UINT32 type, REFIID riid, const void *opts, void **out);
HRESULT WINAPI DWriteCreateFactory(UINT32 type, REFIID iid, IUnknown **out);
#ifndef _DWMAPI_H_
typedef struct { int l, r, t, b; } HgMargins;
HRESULT WINAPI DwmSetWindowAttribute(HWND hwnd, DWORD attr, LPCVOID pv, DWORD cb);
HRESULT WINAPI DwmExtendFrameIntoClientArea(HWND hwnd, const HgMargins *m);
#else
typedef MARGINS HgMargins;
#endif

#define HG_CALL(obj, slot, ret, args) ((ret (STDMETHODCALLTYPE *) args)((obj)->vt[(slot)]))
#define HG_D2DERR_RECREATE ((HRESULT)0x8899000CL)
static inline void hg_rel(HgCom **p) { if (p && *p) { HG_CALL(*p, 2, ULONG, (HgCom *))(*p); *p = NULL; } }

static inline HgColor hg_rgba(uint32_t h, float a) { return (HgColor){ ((h >> 16) & 255u) / 255.0f, ((h >> 8) & 255u) / 255.0f, (h & 255u) / 255.0f, a }; }
static inline HgColor hg_rgb(int r, int g, int b, float a) { return (HgColor){ r / 255.0f, g / 255.0f, b / 255.0f, a }; }
static inline HgColor hg_gray(int v, float a) { return hg_rgb(v, v, v, a); }
static inline HgRect  hg_rc(float x, float y, float w, float h) { return (HgRect){ x, y, x + w, y + h }; }
static inline HgRect  hg_inset(HgRect r, float dx, float dy) { return (HgRect){ r.l + dx, r.t + dy, r.r - dx, r.b - dy }; }
static inline float   hg_rw(HgRect r) { return r.r - r.l; }
static inline float   hg_rh(HgRect r) { return r.b - r.t; }
static inline bool    hg_pt_in(HgRect r, float x, float y) { return x >= r.l && x < r.r && y >= r.t && y < r.b; }
static inline HgRRect hg_rr(HgRect r, float rad) {
    float mr = fminf(hg_rw(r), hg_rh(r)) * 0.5f;
    float cr = mr > 0.0f ? hg_clampf(rad, 0.0f, mr) : 0.0f;
    return (HgRRect){ r, cr, cr };
}

enum { HG_AL_LEFT = 0, HG_AL_RIGHT = 1, HG_AL_CENTER = 2 };
enum { HG_VA_TOP = 0, HG_VA_BOTTOM = 1, HG_VA_CENTER = 2 };
enum { HG_TF_WRAP = 1, HG_TF_ELLIPSIS = 2, HG_TF_ICON = 8, HG_TF_CLIP = 16 };

// ---- Shared D2D1/DWrite context & 32bpp premultiplied DIBSection surface ----
enum { HG_FMT_CAP = 16u };
typedef struct { const wchar_t *fam; HgCom *tf; float size, line_h; UINT32 weight; int align, valign, flags; } HgFmt;
typedef struct {
    HgCom *d2d, *dw, *rt, *brush, *round_stroke, *geist;
    const wchar_t *ui_font;
    bool in_draw;
    uint64_t bound;      // `HgSurface.id` the render target draws into, or 0 for none
    uint32_t binds;      // how many times it was pointed at a surface
    uint32_t fmt_next;   // the next `fmts` slot to replace
    HgFmt fmts[HG_FMT_CAP];
} HgGfx;
// `id` is new each time the bitmap is made, because Windows may hand out the same handles again.
typedef struct { HDC dc; HBITMAP bmp, old_bmp; uint8_t *bits; int w, h; uint64_t id; } HgSurface;

static inline bool hg_has_font(HgCom *fc, const wchar_t *name) {
    UINT32 idx = 0; BOOL ex = FALSE;
    return fc && SUCCEEDED(HG_CALL(fc, 5, HRESULT, (HgCom *, const WCHAR *, UINT32 *, BOOL *))(fc, name, &idx, &ex)) && ex;
}
static inline HgCom *hg_query(HgCom *o, const GUID *iid) {
    HgCom *out = NULL;
    return o && SUCCEEDED(HG_CALL(o, 0, HRESULT, (HgCom *, const GUID *, void **))(o, iid, (void **)&out)) ? out : NULL;
}
// Geist and the icons, from the files next to the app, or NULL when one is missing. DirectWrite makes one family of the
// Geist files.
static inline HgCom *hg_geist_fonts(HgCom *dw) {
    static const wchar_t *const files[] = { L"icons\\geist\\Geist-Regular.ttf", L"icons\\geist\\Geist-Medium.ttf", L"icons\\geist\\Geist-SemiBold.ttf",
                                            L"icons\\lucide\\Orphic-Icons.ttf" };
    HgCom *f3 = hg_query(dw, &k_hg_iid_dwrite3), *plain = NULL, *set = NULL, *all = NULL;
    if (f3) (void)HG_CALL(f3, 36, HRESULT, (HgCom *, HgCom **))(f3, &plain);
    HgCom *sb = hg_query(plain, &k_hg_iid_fontset1);
    bool ok = sb != NULL;
    for (int i = 0; ok && i < 4; i++) {
        wchar_t path[MAX_PATH]; HgCom *file = NULL;
        ok = hx_win_find_resource(files[i], path, MAX_PATH) &&
             SUCCEEDED(HG_CALL(f3, 7, HRESULT, (HgCom *, const WCHAR *, const void *, HgCom **))(f3, path, NULL, &file)) &&
             SUCCEEDED(HG_CALL(sb, 7, HRESULT, (HgCom *, HgCom *))(sb, file));
        hg_rel(&file);
    }
    if (ok && SUCCEEDED(HG_CALL(sb, 6, HRESULT, (HgCom *, HgCom **))(sb, &set)))
        (void)HG_CALL(f3, 37, HRESULT, (HgCom *, HgCom *, HgCom **))(f3, set, &all);
    hg_rel(&set); hg_rel(&sb); hg_rel(&plain); hg_rel(&f3);
    return all;
}
static inline void hg_gfx_drop_rt(HgGfx *g) { hg_rel(&g->brush); hg_rel(&g->rt); g->bound = 0u; }
static inline bool hg_gfx_ensure(HgGfx *g) {
    if (!g->d2d && FAILED(D2D1CreateFactory(0u, &k_hg_iid_d2d1, NULL, (void **)&g->d2d))) return false;
    if (!g->dw) {
        if (FAILED(DWriteCreateFactory(0u, &k_hg_iid_dwrite, (IUnknown **)&g->dw))) return false;
        HgCom *fc = NULL;
        (void)HG_CALL(g->dw, 3, HRESULT, (HgCom *, HgCom **, BOOL))(g->dw, &fc, FALSE);
        g->ui_font = hg_has_font(fc, L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
        hg_rel(&fc);
        g->geist = hg_geist_fonts(g->dw);
    }
    if (!g->round_stroke) {
        HgStrokeProps sp = { 2u, 2u, 2u, 2u, 10.0f, 0u, 0.0f };
        (void)HG_CALL(g->d2d, 11, HRESULT, (HgCom *, const HgStrokeProps *, const float *, UINT32, HgCom **))(g->d2d, &sp, NULL, 0u, &g->round_stroke);
    }
    if (!g->rt) {
        HgRtProps rp = { 0u, { 87u, 1u }, 96.0f, 96.0f, 0u, 0u }; // B8G8R8A8_UNORM, PREMULTIPLIED
        if (FAILED(HG_CALL(g->d2d, 16, HRESULT, (HgCom *, const HgRtProps *, HgCom **))(g->d2d, &rp, &g->rt))) {
            rp.type = 1u;
            if (FAILED(HG_CALL(g->d2d, 16, HRESULT, (HgCom *, const HgRtProps *, HgCom **))(g->d2d, &rp, &g->rt))) return false;
        }
        HgColor w = { 1, 1, 1, 1 };
        if (FAILED(HG_CALL(g->rt, 8, HRESULT, (HgCom *, const HgColor *, const void *, HgCom **))(g->rt, &w, NULL, &g->brush))) {
            hg_gfx_drop_rt(g); return false;
        }
    }
    return true;
}
static inline void hg_gfx_free(HgGfx *g) {
    hg_gfx_drop_rt(g);
    for (uint32_t i = 0; i < HG_FMT_CAP; i++) hg_rel(&g->fmts[i].tf);
    g->fmt_next = 0u;
    hg_rel(&g->round_stroke); hg_rel(&g->geist); hg_rel(&g->dw); hg_rel(&g->d2d);
    g->in_draw = false;
}
static inline void hg_surf_free(HgSurface *s) {
    if (s->dc) { if (s->old_bmp) SelectObject(s->dc, s->old_bmp); if (s->bmp) DeleteObject(s->bmp); DeleteDC(s->dc); }
    memset(s, 0, sizeof(*s));
}
static inline bool hg_surf_ensure(HgSurface *s, int w, int h) {
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) return false;
    if (s->dc && s->bmp && s->w == w && s->h == h) return true;
    hg_surf_free(s);
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) return false;
    BITMAPINFO bi = { .bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biWidth = w, .biHeight = -h,
                                     .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB } };
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp || !bits) { if (bmp) DeleteObject(bmp); DeleteDC(dc); return false; }
    static volatile LONG64 made = 0;
    *s = (HgSurface){ dc, bmp, (HBITMAP)SelectObject(dc, bmp), (uint8_t *)bits, w, h, (uint64_t)InterlockedIncrement64(&made) };
    return true;
}
static inline void hg_set_transform(HgGfx *g, const HgMat *m) { HG_CALL(g->rt, 30, void, (HgCom *, const HgMat *))(g->rt, m); }
static inline bool hg_gfx_begin(HgGfx *g, HgSurface *s, float dpi) {
    if (!s || !s->dc || !hg_gfx_ensure(g)) return false;
    if (g->bound != s->id) { // BindDC sets the target up again from scratch, so call it only for a surface it isn't on
        RECT rc = { 0, 0, s->w, s->h };
        if (FAILED(HG_CALL(g->rt, 57, HRESULT, (HgCom *, HDC, const RECT *))(g->rt, s->dc, &rc))) {
            hg_gfx_drop_rt(g);
            if (!hg_gfx_ensure(g) || FAILED(HG_CALL(g->rt, 57, HRESULT, (HgCom *, HDC, const RECT *))(g->rt, s->dc, &rc))) return false;
        }
        g->bound = s->id;
        g->binds++;
    }
    HG_CALL(g->rt, 51, void, (HgCom *, float, float))(g->rt, dpi, dpi);
    HG_CALL(g->rt, 48, void, (HgCom *))(g->rt);
    hg_set_transform(g, &k_hg_ident);
    HG_CALL(g->rt, 32, void, (HgCom *, UINT32))(g->rt, 0u); // PER_PRIMITIVE
    HG_CALL(g->rt, 34, void, (HgCom *, UINT32))(g->rt, 2u); // GRAYSCALE (clean alpha on premul)
    HgColor clr = { 0, 0, 0, 0 };
    HG_CALL(g->rt, 47, void, (HgCom *, const HgColor *))(g->rt, &clr);
    g->in_draw = true;
    return true;
}
static inline bool hg_gfx_end(HgGfx *g) {
    if (!g->in_draw || !g->rt) return false;
    g->in_draw = false;
    HRESULT hr = HG_CALL(g->rt, 49, HRESULT, (HgCom *, UINT64 *, UINT64 *))(g->rt, NULL, NULL);
    if (SUCCEEDED(hr)) return true;
    g->bound = 0u;
    if (hr == HG_D2DERR_RECREATE) hg_gfx_drop_rt(g);
    return false;
}

// ---- Drawing primitives ----
static inline HgCom *hg_col(HgGfx *g, HgColor c) { HG_CALL(g->brush, 8, void, (HgCom *, const HgColor *))(g->brush, &c); return g->brush; }
static inline void hg_fill_rect(HgGfx *g, HgRect r, HgColor c) {
    if (c.a > 0.0f && r.r > r.l && r.b > r.t) HG_CALL(g->rt, 17, void, (HgCom *, const HgRect *, HgCom *))(g->rt, &r, hg_col(g, c));
}
static inline void hg_fill_rrect(HgGfx *g, HgRect r, float rad, HgColor c) {
    if (c.a <= 0.0f || r.r <= r.l || r.b <= r.t) return;
    HgRRect rr = hg_rr(r, rad);
    HG_CALL(g->rt, 19, void, (HgCom *, const HgRRect *, HgCom *))(g->rt, &rr, hg_col(g, c));
}
static inline void hg_stroke_rrect(HgGfx *g, HgRect r, float rad, float lw, HgColor c) {
    if (c.a <= 0.0f || lw <= 0.0f || r.r <= r.l || r.b <= r.t) return;
    HgRRect rr = hg_rr(r, rad);
    HG_CALL(g->rt, 18, void, (HgCom *, const HgRRect *, HgCom *, float, HgCom *))(g->rt, &rr, hg_col(g, c), lw, NULL);
}
static inline void hg_draw_line(HgGfx *g, HgPt a, HgPt b, float lw, HgColor c, bool round_cap) {
    if (c.a > 0.0f && lw > 0.0f)
        HG_CALL(g->rt, 15, void, (HgCom *, HgPt, HgPt, HgCom *, float, HgCom *))(g->rt, a, b, hg_col(g, c), lw, round_cap ? g->round_stroke : NULL);
}
static inline void hg_push_clip(HgGfx *g, HgRect r) { HG_CALL(g->rt, 45, void, (HgCom *, const HgRect *, UINT32))(g->rt, &r, 0u); }
static inline void hg_pop_clip(HgGfx *g) { HG_CALL(g->rt, 46, void, (HgCom *))(g->rt); }
static inline bool hg_push_rrect_layer(HgGfx *g, HgRect r, float rad, float opacity) {
    HgCom *geom = NULL; HgRRect rr = hg_rr(r, rad);
    if (FAILED(HG_CALL(g->d2d, 6, HRESULT, (HgCom *, const HgRRect *, HgCom **))(g->d2d, &rr, &geom))) return false;
    HgLayerParams lp = { r, geom, 0u, k_hg_ident, hg_clampf(opacity, 0.0f, 1.0f), NULL, 0u };
    HG_CALL(g->rt, 40, void, (HgCom *, const HgLayerParams *, HgCom *))(g->rt, &lp, NULL);
    hg_rel(&geom);
    return true;
}
static inline void hg_pop_layer(HgGfx *g) { HG_CALL(g->rt, 41, void, (HgCom *))(g->rt); }
// ---- DirectWrite text and icons ----
// The text format for these settings, kept on `g` because the picker draws with the same few each frame. `g` owns it:
// use it before asking for another, and don't release or change it.
static inline HgCom *hg_text_format(HgGfx *g, float size, UINT32 weight, int align, int valign, int flags, float line_h) {
    if (!g->dw || !(size > 0.0f)) return NULL;
    const wchar_t *fam = !g->geist ? g->ui_font : (flags & HG_TF_ICON) ? L"Orphic Icons" : L"Geist";
    flags &= HG_TF_WRAP | HG_TF_ELLIPSIS;
    if (!(line_h > 0.0f)) line_h = 0.0f;
    for (uint32_t i = 0; i < HG_FMT_CAP; i++) {
        const HgFmt *f = &g->fmts[i];
        if (f->tf && wcscmp(f->fam, fam) == 0 && f->size == size && f->line_h == line_h && f->weight == weight &&
            f->align == align && f->valign == valign && f->flags == flags) return f->tf;
    }
    HgCom *tf = NULL, *sign = NULL;
    if (FAILED(HG_CALL(g->dw, 15, HRESULT, (HgCom *, const WCHAR *, HgCom *, UINT32, UINT32, UINT32, float, const WCHAR *, HgCom **))(
            g->dw, fam, g->geist, weight, 0u, 5u, size, L"en-us", &tf))) return NULL;
    (void)HG_CALL(tf, 3, HRESULT, (HgCom *, UINT32))(tf, (UINT32)align);
    (void)HG_CALL(tf, 4, HRESULT, (HgCom *, UINT32))(tf, (UINT32)valign);
    (void)HG_CALL(tf, 5, HRESULT, (HgCom *, UINT32))(tf, (flags & HG_TF_WRAP) ? 0u : 1u);
    if (line_h > 0.0f) (void)HG_CALL(tf, 10, HRESULT, (HgCom *, UINT32, float, float))(tf, 1u, line_h, line_h * 0.78f);
    if (flags & HG_TF_ELLIPSIS) {
        (void)HG_CALL(g->dw, 20, HRESULT, (HgCom *, HgCom *, HgCom **))(g->dw, tf, &sign);
        HgTrim tr = { 1u, 0u, 0u };
        (void)HG_CALL(tf, 9, HRESULT, (HgCom *, const HgTrim *, HgCom *))(tf, &tr, sign);
        hg_rel(&sign);
    }
    HgFmt *slot = &g->fmts[g->fmt_next];
    g->fmt_next = (g->fmt_next + 1u) % HG_FMT_CAP;
    hg_rel(&slot->tf);
    *slot = (HgFmt){ fam, tf, size, line_h, weight, align, valign, flags };
    return tf;
}
static inline HgCom *hg_make_layout(HgGfx *g, const wchar_t *s, float size, UINT32 weight,
                                    float mw, float mh, int align, int valign, int flags, float line_h) {
    HgCom *tf = s ? hg_text_format(g, size, weight, align, valign, flags, line_h) : NULL, *tl = NULL;
    if (!tf) return NULL;
    UINT32 len = (UINT32)wcslen(s);
    (void)HG_CALL(g->dw, 18, HRESULT, (HgCom *, const WCHAR *, UINT32, HgCom *, float, float, HgCom **))(
            g->dw, s, len, tf, fmaxf(1.0f, mw), fmaxf(1.0f, mh), &tl);
    return tl;
}
static inline void hg_measure_text(HgGfx *g, const wchar_t *s, float size, UINT32 weight,
                                   float max_w, int flags, float line_h, float *out_w, float *out_h) {
    if (out_w) *out_w = 0.0f;
    if (out_h) *out_h = 0.0f;
    if (!s || !s[0] || !hg_gfx_ensure(g)) return;
    HgCom *tl = hg_make_layout(g, s, size, weight, max_w > 0 ? max_w : 4096.0f, 16384.0f, 0, 0, flags, line_h);
    HgTextMetrics m;
    if (tl && SUCCEEDED(HG_CALL(tl, 60, HRESULT, (HgCom *, HgTextMetrics *))(tl, &m))) {
        if (out_w) *out_w = m.wws;
        if (out_h) *out_h = m.h;
    }
    hg_rel(&tl);
}
static inline void hg_draw_text(HgGfx *g, const wchar_t *s, HgRect r, float size, UINT32 weight,
                                HgColor c, int align, int valign, int flags, float line_h) {
    if (!s || !s[0] || c.a <= 0.0f || r.r <= r.l || r.b <= r.t) return;
    HgCom *tl = hg_make_layout(g, s, size, weight, hg_rw(r), hg_rh(r), align, valign, flags, line_h);
    if (!tl) return;
    HG_CALL(g->rt, 28, void, (HgCom *, HgPt, HgCom *, HgCom *, UINT32))(g->rt, (HgPt){ r.l, r.t }, tl, hg_col(g, c), (flags & HG_TF_CLIP) ? 2u : 0u);
    hg_rel(&tl);
}
// One of geist_host.h's icons with sides of `side` in the middle of `box`.
static inline void hg_draw_icon(HgGfx *g, wchar_t icon, HgRect box, float side, HgColor c) {
    wchar_t buf[2] = { icon, L'\0' };
    if (g->geist) hg_draw_text(g, buf, box, side, 400u, c, HG_AL_CENTER, HG_VA_CENTER, HG_TF_ICON, 0.0f);
}

static inline void hg_draw_shadow_rrect(HgGfx *g, HgRect r, float rad, float blur, float dy, float alpha) {
    if (alpha <= 0.001f || blur <= 0.2f) return;
    float total = 0.0f, wt[10];
    for (int i = 0; i < 10; i++) { float u = (float)(i + 1) * 0.1f; wt[i] = expf(-3.2f * u * u); total += wt[i]; }
    for (int i = 9; i >= 0; i--) {
        float u = (float)(i + 1) * 0.1f, pad = u * blur, oy = dy * (0.45f + 0.55f * u);
        hg_fill_rrect(g, (HgRect){ r.l - pad, r.t - pad + oy, r.r + pad, r.b + pad + oy }, rad + pad, hg_gray(0, alpha * (wt[i] / total) * 1.35f));
    }
}
// ---- Win32 / DWM overlay window helpers ----
static inline float hg_win_dpi(HWND hwnd) { UINT d = hwnd ? GetDpiForWindow(hwnd) : GetDpiForSystem(); return d >= 48u ? (float)d : 96.0f; }
static inline void hg_win_work_area(POINT pt, RECT *out_work) {
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { .cbSize = sizeof(mi) };
    if (mon && GetMonitorInfoW(mon, &mi)) *out_work = mi.rcWork;
    else *out_work = (RECT){ 0, 0, 1920, 1040 };
}
// Windows' own rounded corners and shadow for an overlay, with a `line` round it.
static inline void hg_win_dress(HWND hwnd, bool dark, uint32_t line) {
    if (!hwnd) return;
    BOOL dm = dark ? TRUE : FALSE, no_tr = TRUE;
    int wcp = 2; // DWMWCP_ROUND (8 DIP)
    COLORREF bc = RGB((line >> 16) & 255u, (line >> 8) & 255u, line & 255u);
    (void)DwmSetWindowAttribute(hwnd, HG_DWMWA_DARK, &dm, sizeof(dm));
    (void)DwmSetWindowAttribute(hwnd, HG_DWMWA_CORNER, &wcp, sizeof(wcp));
    (void)DwmSetWindowAttribute(hwnd, HG_DWMWA_BORDER, &bc, sizeof(bc));
    (void)DwmSetWindowAttribute(hwnd, HG_DWMWA_NO_TRANS, &no_tr, sizeof(no_tr));
    (void)SetPropW(hwnd, L"NonRudeHWND", (HANDLE)1);
}
static inline void hg_surf_blit(HDC dst, const HgSurface *s) {
    if (dst && s && s->dc) (void)BitBlt(dst, 0, 0, s->w, s->h, s->dc, 0, 0, SRCCOPY);
}
#endif
