// Standalone C11 test + offscreen PNG renderer for Windows 11 Tier-1 overlays:
// glass_win.h and paste_picker_win.c.
// Default run is strictly headless (never calls ShowWindow, never installs global hooks).
// Pass --out <dir> to render real production-draw PNGs (dark/light, 100%/150% DPI).
// Pass --live-show <ms> ONLY on a dedicated test machine (never on an active desktop).
#define HEX_WIN_OVERLAY_TEST 1
#include "../paste_picker_win.c"

#include <assert.h>
#include <limits.h>
#include <objbase.h>
#include <wincodec.h>

#ifndef HEX_TEST_WITH_RUNTIME_WIN
static int  g_stub_inits = 0, g_stub_wakes = 0;
static hex_mac_key_intercept_fn g_stub_intercept = NULL;

void hx_win_init_once(void) { g_stub_inits++; }
void hex_mac_wake_ui(void) { g_stub_wakes++; }
void hex_mac_hotkey_set_picker_intercept(hex_mac_key_intercept_fn fn) { g_stub_intercept = fn; }

// From the workspace root, where scripts/test.sh runs this.
bool hx_win_find_resource(const wchar_t *rel_path, wchar_t *dst, size_t dst_cap) {
    return _snwprintf(dst, dst_cap, L"resources\\%ls", rel_path) > 0 && GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES;
}

wchar_t *hx_utf8_to_wide(const uint8_t *src, uint64_t len) {
    if (len == 0) return (wchar_t *)calloc(1, sizeof(wchar_t));
    if (!src || len > (uint64_t)INT_MAX || memchr(src, 0, (size_t)len)) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)src, (int)len, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc(((size_t)n + 1u) * sizeof(wchar_t));
    if (!w) return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)src, (int)len, w, n) != n) { free(w); return NULL; }
    w[n] = L'\0';
    return w;
}
#endif

static int g_checks = 0;
#define CHECK(expr) do { \
    g_checks++; \
    if (!(expr)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); } \
} while (0)

// ---- WIC PNG writer & wallpaper compositor (premultiplied BGRA -> opaque BGRA) ----
static bool save_png_bgra(const wchar_t *path, const uint8_t *bgra, UINT w, UINT h) {
    IWICImagingFactory *fac = NULL; IWICStream *stm = NULL; IWICBitmapEncoder *enc = NULL;
    IWICBitmapFrameEncode *frm = NULL; IPropertyBag2 *bag = NULL;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&fac)) &&
        SUCCEEDED(IWICImagingFactory_CreateStream(fac, &stm)) &&
        SUCCEEDED(IWICStream_InitializeFromFilename(stm, path, GENERIC_WRITE)) &&
        SUCCEEDED(IWICImagingFactory_CreateEncoder(fac, &GUID_ContainerFormatPng, NULL, &enc)) &&
        SUCCEEDED(IWICBitmapEncoder_Initialize(enc, (IStream *)stm, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(enc, &frm, &bag)) &&
        SUCCEEDED(IWICBitmapFrameEncode_Initialize(frm, bag)) &&
        SUCCEEDED(IWICBitmapFrameEncode_SetSize(frm, w, h)) &&
        SUCCEEDED(IWICBitmapFrameEncode_SetPixelFormat(frm, &fmt)) &&
        IsEqualGUID(&fmt, &GUID_WICPixelFormat32bppBGRA) &&
        SUCCEEDED(IWICBitmapFrameEncode_WritePixels(frm, h, w * 4u, w * h * 4u, (BYTE *)bgra)) &&
        SUCCEEDED(IWICBitmapFrameEncode_Commit(frm)) &&
        SUCCEEDED(IWICBitmapEncoder_Commit(enc))) ok = true;
    if (bag) IPropertyBag2_Release(bag);
    if (frm) IWICBitmapFrameEncode_Release(frm);
    if (enc) IWICBitmapEncoder_Release(enc);
    if (stm) IWICStream_Release(stm);
    if (fac) IWICImagingFactory_Release(fac);
    return ok;
}

// Soft Windows 11 Bloom-inspired gradient backdrop so shadows and rims read honestly.
static void fill_backdrop(uint8_t *dst, int w, int h, bool dark) {
    for (int y = 0; y < h; y++) {
        float v = (float)y / (float)(h > 1 ? h - 1 : 1);
        for (int x = 0; x < w; x++) {
            float u = (float)x / (float)(w > 1 ? w - 1 : 1);
            float g1 = expf(-((u - 0.28f) * (u - 0.28f) * 6.0f + (v - 0.35f) * (v - 0.35f) * 5.0f));
            float g2 = expf(-((u - 0.78f) * (u - 0.78f) * 7.0f + (v - 0.72f) * (v - 0.72f) * 6.0f));
            float r, g, b;
            if (dark) {
                r = 18.0f + 16.0f * u + 28.0f * g1 + 42.0f * g2;
                g = 24.0f + 18.0f * v + 68.0f * g1 + 36.0f * g2;
                b = 42.0f + 26.0f * (1.0f - v) + 120.0f * g1 + 92.0f * g2;
            } else {
                r = 212.0f + 18.0f * u - 26.0f * g1 + 16.0f * g2;
                g = 222.0f + 12.0f * (1.0f - v) - 8.0f * g1 + 4.0f * g2;
                b = 238.0f + 10.0f * v + 14.0f * g1 - 12.0f * g2;
            }
            uint8_t *p = dst + ((size_t)y * w + x) * 4u;
            p[0] = (uint8_t)hg_clampf(b, 0, 255); p[1] = (uint8_t)hg_clampf(g, 0, 255);
            p[2] = (uint8_t)hg_clampf(r, 0, 255); p[3] = 255;
        }
    }
}
static void blit_pbgra(uint8_t *dst, int dw, int dh, const HgSurface *src, int ox, int oy) {
    for (int y = 0; y < src->h; y++) {
        int dy = oy + y; if (dy < 0 || dy >= dh) continue;
        for (int x = 0; x < src->w; x++) {
            int dx = ox + x; if (dx < 0 || dx >= dw) continue;
            const uint8_t *s = src->bits + ((size_t)y * src->w + x) * 4u;
            uint8_t *d = dst + ((size_t)dy * dw + dx) * 4u;
            uint32_t ia = 255u - s[3];
            uint32_t b = s[0] + (d[0] * ia + 127u) / 255u;
            uint32_t g = s[1] + (d[1] * ia + 127u) / 255u;
            uint32_t r = s[2] + (d[2] * ia + 127u) / 255u;
            d[0] = (uint8_t)(b > 255 ? 255 : b); d[1] = (uint8_t)(g > 255 ? 255 : g);
            d[2] = (uint8_t)(r > 255 ? 255 : r); d[3] = 255;
        }
    }
}

// ---- Unit tests ----
static void test_glass_helpers(void) {
    CHECK(fabs(hg_unit(-1.0)) < 1e-9 && fabs(hg_unit(2.0) - 1.0) < 1e-9);
    CHECK(hg_inner_r(22.0f, 6.0f) == 16.0f && hg_inner_r(4.0f, 8.0f) == 0.0f);
    HgTrack tr = hg_from(0.0, 1.0);
    for (int i = 0; i < 240; i++) (void)hg_step(&tr, HG_C_ENTER, 1.0 / 120.0, 0.001);
    CHECK(tr.x == 1.0 && tr.v == 0.0 && !hg_step(&tr, HG_C_ENTER, 0.008, 0.001));
    HgTrack crit = hg_from(10.0, 0.0);
    for (int i = 0; i < 240; i++) (void)hg_step(&crit, (HgCurve){ 0.20, 0.0 }, 1.0 / 120.0, 0.001);
    CHECK(crit.x == 0.0 && crit.v == 0.0);

    HgGfx g = { 0 }; HgSurface s = { 0 };
    CHECK(hg_gfx_ensure(&g));
    CHECK(g.ui_font);
    CHECK(hg_has_font(g.geist, L"Geist") && hg_has_font(g.geist, L"Orphic Icons"));
    CHECK(!hg_surf_ensure(&s, 0, 10) && !hg_surf_ensure(&s, 9000, 10));
    CHECK(hg_surf_ensure(&s, 120, 60));
    CHECK(hg_gfx_begin(&g, &s, 96.0f));
    hg_fill_rrect(&g, hg_rc(10, 10, 100, 40), 20, hg_gray(40, 1));
    CHECK(hg_gfx_end(&g));
    // Verify center pixel is non-transparent and corner pixel stays transparent.
    CHECK(s.bits[(30 * 120 + 60) * 4 + 3] > 200);
    CHECK(s.bits[3] == 0);
    hg_surf_free(&s);
    hg_gfx_free(&g);
}

static bool draw_sample(HgGfx *g, HgSurface *s, const wchar_t *text) {
    if (!hg_gfx_begin(g, s, 96.0f)) return false;
    hg_fill_rrect(g, hg_rc(4, 4, 56, 24), 6, hg_gray(40, 1));
    hg_draw_text(g, text, hg_rc(6, 6, 50, 20), 12, 500u, hg_gray(250, 1), HG_AL_LEFT, HG_VA_CENTER, HG_TF_ELLIPSIS | HG_TF_CLIP, 0);
    return hg_gfx_end(g);
}
// Drawing again into the same surface doesn't bind it again, and a new or lost one does.
static void test_glass_bind_once(void) {
    HgGfx g = { 0 }; HgSurface s = { 0 };
    CHECK(hg_surf_ensure(&s, 64, 32) && s.id != 0u);
    CHECK(draw_sample(&g, &s, L"One") && g.binds == 1u);
    size_t n = (size_t)s.w * (size_t)s.h * 4u;
    uint8_t *first = (uint8_t *)malloc(n);
    CHECK(first != NULL);
    memcpy(first, s.bits, n);
    CHECK(draw_sample(&g, &s, L"Other") && g.binds == 1u && memcmp(first, s.bits, n) != 0);
    CHECK(draw_sample(&g, &s, L"One") && g.binds == 1u && memcmp(first, s.bits, n) == 0);
    // Windows may reuse the handles of the one just freed.
    uint64_t id = s.id;
    hg_surf_free(&s);
    CHECK(hg_surf_ensure(&s, 64, 32) && s.id != id);
    CHECK(draw_sample(&g, &s, L"One") && g.binds == 2u && memcmp(first, s.bits, n) == 0);
    CHECK(hg_surf_ensure(&s, 80, 32) && draw_sample(&g, &s, L"One") && g.binds == 3u);
    hg_gfx_drop_rt(&g);
    CHECK(draw_sample(&g, &s, L"One") && g.binds == 4u && s.bits[(16 * 80 + 30) * 4 + 3] > 200);
    free(first); hg_surf_free(&s); hg_gfx_free(&g);
}

static void test_glass_text_formats(void) {
    HgGfx g = { 0 };
    CHECK(hg_text_format(&g, 12.0f, 400u, 0, 0, 0, 0.0f) == NULL);
    CHECK(hg_gfx_ensure(&g));
    CHECK(hg_text_format(&g, 0.0f, 400u, 0, 0, 0, 0.0f) == NULL && hg_text_format(&g, NAN, 400u, 0, 0, 0, 0.0f) == NULL);
    HgCom *a = hg_text_format(&g, 12.5f, 500u, HG_AL_RIGHT, HG_VA_CENTER, 0, 0.0f);
    CHECK(a && hg_text_format(&g, 12.5f, 500u, HG_AL_RIGHT, HG_VA_CENTER, HG_TF_CLIP, -1.0f) == a);
    CHECK(hg_text_format(&g, 12.5f, 500u, HG_AL_LEFT, HG_VA_CENTER, 0, 0.0f) != a);
    CHECK(hg_text_format(&g, 12.5f, 500u, HG_AL_RIGHT, HG_VA_CENTER, HG_TF_ELLIPSIS, 0.0f) != a);
    CHECK(hg_text_format(&g, 12.5f, 600u, HG_AL_RIGHT, HG_VA_CENTER, 0, 0.0f) != a);
    CHECK(hg_text_format(&g, 12.5f, 500u, HG_AL_RIGHT, HG_VA_CENTER, HG_TF_ICON, 0.0f) != a);
    CHECK(hg_text_format(&g, 12.5f, 500u, HG_AL_RIGHT, HG_VA_CENTER, 0, 0.0f) == a);
    // More than fit: the oldest go, and every slot stays in use.
    for (uint32_t i = 0; i < HG_FMT_CAP + 4u; i++) CHECK(hg_text_format(&g, 20.0f + (float)i, 400u, 0, 0, HG_TF_WRAP, 24.0f) != NULL);
    for (uint32_t i = 0; i < HG_FMT_CAP; i++) CHECK(g.fmts[i].tf != NULL);
    hg_gfx_free(&g);
    CHECK(g.fmt_next == 0u);
    for (uint32_t i = 0; i < HG_FMT_CAP; i++) CHECK(g.fmts[i].tf == NULL);
}

static void test_paste_picker_contract(void) {
    uint64_t out[2] = { 99, 99 };
    CHECK(hex_mac_paste_picker_open(NULL, 10, 0, 0) == 0);
    CHECK(hex_mac_paste_picker_open((const uint8_t *)"", 0, 0, 0) == 0);
    CHECK(hex_mac_paste_picker_open((const uint8_t *)"x", PP_MAX_TSV + 1u, 0, 0) == 0);
    CHECK(hex_mac_paste_picker_open((const uint8_t *)"0\t1\tbad\n", 8, 0, 0) == 0);
    CHECK(hex_mac_paste_picker_is_open() == 0);
    CHECK(hex_mac_paste_picker_poll(NULL, 2) == 0);
    CHECK(hex_mac_paste_picker_poll(out, 1) == 0);
    CHECK(hex_mac_paste_picker_poll(out, 2) == 0 && out[0] == 0 && out[1] == 0);

    // Escapes, four-column day inference, has_raw.
    const char esc_tsv[] =
        "1\tLine1\\nLine2\\tTab\\\\Slash\tjust now\tHello there\tToday\thello um there\tVS Code\t2.1 s\t1000\n"
        "2\tFix glass rim\t3m ago\tFix glass rim\tToday\t\tEdge\t4.0 s\t700\n"
        "3\tPlain four col\t1d ago\tPlain four col\n";
    PpState st; memset(&st, 0, sizeof(st));
    CHECK(pp_parse_tsv(&st, (const uint8_t *)esc_tsv, sizeof(esc_tsv) - 1u, true) == 3);
    CHECK(wcscmp(st.rows[0].title, L"Line1\nLine2\tTab\\Slash") == 0);
    CHECK(wcscmp(st.rows[0].disp_title, L"Line1 Line2 Tab\\Slash") == 0);
    CHECK(st.rows[0].has_raw == true);
    CHECK(wcscmp(st.rows[1].stats, L"4.0 s") == 0 && !st.rows[1].has_raw);
    CHECK(wcscmp(st.rows[2].day_label, L"Yesterday") == 0 && !st.rows[2].has_raw);
    pp_clear_rows(&st);

    // PP_MAX_ROWS cap (140 -> 128).
    char *big = (char *)calloc(1, 140 * 32);
    CHECK(big != NULL);
    for (int i = 0; i < 140; i++) strcat(big, "1\tHi\tjust now\tHi\n");
    CHECK(pp_parse_tsv(&st, (const uint8_t *)big, strlen(big), true) == PP_MAX_ROWS);
    free(big); pp_clear_rows(&st);

    // Open, filter preserving orig_idx, raw toggle, keyboard nav, empty guard, hotkey intercept.
    const char *tsv =
        "1\tFirst dictation\tjust now\tHello there\tToday\thello um there\tNotes\t\t0\n"
        "2\tSecond one\t1m ago\tSecond one\tToday\t\t\t\t0\n"
        "3\tRead the clip\t2m ago\tRead the clip\tToday\t\t\t\t0\n"
        "4\tFix glass rim\t3m ago\tFix glass rim\tToday\t\tEdge\t4.0 s\t0\n";
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    g_stub_wakes = 0;
#endif
    CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
    CHECK(hex_mac_paste_picker_is_open() == 1 && g_pp_hwnd != NULL && !IsWindowVisible(g_pp_hwnd));
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    CHECK(g_stub_intercept != NULL && g_stub_inits > 0);
#endif
    CHECK(SendMessageW(g_pp_hwnd, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE);

    // The theme is the one it was opened with; DPI messages.
    CHECK(g_pp.dark);
    (void)SendMessageW(g_pp_hwnd, WM_DPICHANGED, MAKEWPARAM(144, 144), 0);
    CHECK(fabsf(g_pp.dpi - 144.0f) < 0.1f);

    // Tab toggles Cleaned -> Raw; Ctrl+C emits 6 (copy raw) and stays open.
    CHECK(pp_handle_vk(&g_pp, VK_TAB, false, false) && g_pp.show_raw);
    CHECK(pp_handle_vk(&g_pp, 'C', true, false));
    CHECK(hex_mac_paste_picker_poll(out, 2) == 6u && out[0] == 6u && out[1] == 0u);
    CHECK(hex_mac_paste_picker_is_open() == 1 && g_pp.copied);

    // Enter while Raw emits 5 (paste raw) and closes.
    CHECK(pp_handle_vk(&g_pp, VK_RETURN, false, false));
    CHECK(hex_mac_paste_picker_poll(out, 2) == 5u && out[1] == 0u);
    CHECK(hex_mac_paste_picker_is_open() == 0);
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    CHECK(g_stub_intercept == NULL);
#endif

    // Filtering by app -> visual row 0 emits orig_idx 3. Arrows sideways stay in the list.
    CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
    CHECK(pp_handle_vk(&g_pp, VK_RIGHT, false, false) && g_pp.sel == 0);
    for (const wchar_t *p = L"edge"; *p; p++) CHECK(pp_handle_char(&g_pp, *p, false));
    CHECK(g_pp.filt_n == 1);
    CHECK(pp_handle_vk(&g_pp, VK_RETURN, false, false));
    CHECK(hex_mac_paste_picker_poll(out, 2) == 1u && out[1] == 3u);

    // Type-to-filter "clip" -> Ctrl+C emits (2, 2); then "zzzz" -> empty guard; Esc clears; Esc closes (4, UINT64_MAX).
    CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
    for (const wchar_t *p = L"clip"; *p; p++) CHECK(pp_handle_char(&g_pp, *p, false));
    CHECK(g_pp.filt_n == 1 && g_pp.search_focused);
    CHECK(pp_handle_vk(&g_pp, 'C', true, false));
    CHECK(hex_mac_paste_picker_poll(out, 2) == 2u && out[1] == 2u);
    // Space intercept works when search is focused.
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    CHECK(g_stub_intercept(1, 49, 0, 1) == 1u);
    CHECK(g_stub_intercept(1, 49, 1, 1) == 0u);
#endif
    for (const wchar_t *p = L"zzz"; *p; p++) CHECK(pp_handle_char(&g_pp, *p, false));
    CHECK(g_pp.filt_n == 0);
    pp_emit(&g_pp, 1u, true);
    CHECK(hex_mac_paste_picker_poll(out, 2) == 0u && hex_mac_paste_picker_is_open() == 1);
    pp_emit(&g_pp, 4u, true);
    CHECK(hex_mac_paste_picker_poll(out, 2) == 4u && out[1] == UINT64_MAX);

    // Quick-pick digit '2' pastes orig_idx 1; j/k move.
    CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
    CHECK(pp_handle_char(&g_pp, L'j', false) && g_pp.sel == 1);
    CHECK(pp_handle_char(&g_pp, L'k', false) && g_pp.sel == 0);
    CHECK(pp_handle_char(&g_pp, L'2', false));
    CHECK(hex_mac_paste_picker_poll(out, 2) == 1u && out[1] == 1u);
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    CHECK(g_stub_wakes >= 6);
#endif
    CHECK(hex_mac_paste_picker_close() == 1);
    CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 1) == 1 && !g_pp.dark);
    CHECK(hex_mac_paste_picker_close() == 1);

    // External WM_CLOSE emits dismiss (4) and cleans up without leaking intercept/state.
    CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
    CHECK(!IsWindowVisible(g_pp_hwnd));
    g_pp.press_hit = PP_HIT_PASTE;
    (void)SendMessageW(g_pp_hwnd, WM_CAPTURECHANGED, 0, 0);
    CHECK(g_pp.press_hit == 0);
    // Hook callback guards: NULL lp, vkCode >= 256, non-keydown wp, synthetic mouse event.
    KBDLLHOOKSTRUCT bad_kb = { .vkCode = 300u };
    MSLLHOOKSTRUCT syn_ms = { .pt = { -9999, -9999 }, .dwExtraInfo = (ULONG_PTR)HEX_SYNTHETIC_EVENT_TAG };
    CHECK(pp_kb_proc(HC_ACTION, WM_KEYDOWN, 0) == 0);
    CHECK(pp_kb_proc(HC_ACTION, WM_KEYDOWN, (LPARAM)&bad_kb) == 0);
    bad_kb.vkCode = VK_ESCAPE;
    CHECK(pp_kb_proc(HC_ACTION, WM_CHAR, (LPARAM)&bad_kb) == 0);
    CHECK(pp_ms_proc(HC_ACTION, WM_LBUTTONDOWN, 0) == 0);
    CHECK(pp_ms_proc(HC_ACTION, WM_LBUTTONDOWN, (LPARAM)&syn_ms) == 0);
    MSG pm; CHECK(!PeekMessageW(&pm, g_pp_hwnd, PP_WM_DISMISS, PP_WM_DISMISS, PM_REMOVE));
    (void)SendMessageW(g_pp_hwnd, WM_CLOSE, 0, 0);
    CHECK(hex_mac_paste_picker_poll(out, 2) == 4u && hex_mac_paste_picker_is_open() == 0 && g_pp_hwnd == NULL);
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    CHECK(g_stub_intercept == NULL);
#endif

    // Direct external DestroyWindow triggers WM_NCDESTROY cleanup and wakes UI.
    CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
    pp_set_foc(&g_pp, true);
    uint64_t gen_before = g_pp_gen;
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    int wakes_before = g_stub_wakes;
#endif
    CHECK(DestroyWindow(g_pp_hwnd));
    CHECK(g_pp_hwnd == NULL && g_pp_tid == 0 && hex_mac_paste_picker_is_open() == 0);
    CHECK(g_pp_gen == gen_before + 1u && !g_pp.ui_open && !atomic_load(&g_pp_search_foc) && g_pp.row_n == 0);
#ifndef HEX_TEST_WITH_RUNTIME_WIN
    CHECK(g_stub_intercept == NULL && g_stub_wakes == wakes_before + 1);
#endif
    // Stale close when !g_pp_hwnd returns 1 without freeing/touching UI; stale open is rejected.
    CHECK(hex_mac_paste_picker_close() == 1);
    CHECK(pp_open_on_ui((const uint8_t *)tsv, strlen(tsv), 0, false, g_pp_seq - 1u, g_pp_gen) == 0);
}

static void test_handle_leaks(void) {
    const char *tsv = "1\tHello world\tjust now\tHello world from Orphic\tToday\thello um world\tSlack\t1.8 s\t0\n";
    // Warm up once so one-time D2D/DWrite/WNDCLASS caches settle.
    for (int w = 0; w < 2; w++) {
        CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
        CHECK(hg_surf_ensure(&g_pp_surf, 700, 514) && hg_gfx_begin(&g_pp_gfx, &g_pp_surf, 96));
        pp_draw(&g_pp, &g_pp_gfx, 96, false); CHECK(hg_gfx_end(&g_pp_gfx));
        CHECK(hex_mac_paste_picker_close() == 1);
    }
    HANDLE proc = GetCurrentProcess();
    DWORD gdi0 = GetGuiResources(proc, GR_GDIOBJECTS), usr0 = GetGuiResources(proc, GR_USEROBJECTS);
    for (int i = 0; i < 20; i++) {
        CHECK(hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0) == 1);
        CHECK(hg_surf_ensure(&g_pp_surf, 700, 514) && hg_gfx_begin(&g_pp_gfx, &g_pp_surf, 96));
        pp_draw(&g_pp, &g_pp_gfx, 96, false); CHECK(hg_gfx_end(&g_pp_gfx));
        CHECK(hex_mac_paste_picker_close() == 1);
    }
    DWORD gdi1 = GetGuiResources(proc, GR_GDIOBJECTS), usr1 = GetGuiResources(proc, GR_USEROBJECTS);
    printf("handles: GDI %lu -> %lu (delta %ld), USER %lu -> %lu (delta %ld)\n",
           (unsigned long)gdi0, (unsigned long)gdi1, (long)gdi1 - (long)gdi0,
           (unsigned long)usr0, (unsigned long)usr1, (long)usr1 - (long)usr0);
    CHECK(gdi1 == gdi0 && usr1 == usr0);
}

// ---- Offscreen production-draw PNG rendering ----
static void render_picker_png(const wchar_t *out_path, const char *tsv, bool dark, float dpi,
                              uint32_t sel, int hov_row, const wchar_t *query, bool show_raw, bool copied) {
    PpState st; memset(&st, 0, sizeof(st));
    CHECK(pp_parse_tsv(&st, (const uint8_t *)tsv, strlen(tsv), true) > 0);
    st.dark = dark; st.dpi = dpi; st.enter = hg_at(1.0);
    pp_populate(&st, sel);
    if (query && query[0]) { wcsncpy(st.query, query, PP_MAX_QUERY - 1); st.search_focused = true; pp_refilter(&st, -1, true); }
    st.hov_row = hov_row; st.show_raw = show_raw; st.copied = copied;
    float sc = dpi / 96.0f, pad = 28.0f;
    int cw = (int)lroundf((PP_W + pad * 2) * sc), ch = (int)lroundf((PP_H + pad * 2) * sc);
    int pw = (int)lroundf(PP_W * sc), ph = (int)lroundf(PP_H * sc), po = (int)lroundf(pad * sc);
    HgGfx g = { 0 }; HgSurface sh = { 0 }, card = { 0 };
    CHECK(hg_surf_ensure(&sh, cw, ch) && hg_gfx_begin(&g, &sh, dpi));
    hg_draw_shadow_rrect(&g, hg_rc(pad, pad, PP_W, PP_H), PP_RAD, 22, 8, dark ? 0.52f : 0.24f);
    hg_draw_shadow_rrect(&g, hg_rc(pad, pad, PP_W, PP_H), PP_RAD, 4, 1.5f, dark ? 0.38f : 0.16f);
    CHECK(hg_gfx_end(&g));
    CHECK(hg_surf_ensure(&card, pw, ph) && hg_gfx_begin(&g, &card, dpi));
    pp_draw(&st, &g, dpi, true);
    CHECK(hg_gfx_end(&g));
    uint8_t *bg = (uint8_t *)malloc((size_t)cw * ch * 4u);
    CHECK(bg != NULL);
    // Clear shadow strictly inside the rounded card like DWM.
    float rpx = PP_RAD * sc;
    for (int y = po; y < po + ph; y++) for (int x = po; x < po + pw; x++) {
        float lx = (float)(x - po) + 0.5f, ly = (float)(y - po) + 0.5f;
        float dx = fmaxf(0, fmaxf(rpx - lx, lx - ((float)pw - rpx)));
        float dy = fmaxf(0, fmaxf(rpx - ly, ly - ((float)ph - rpx)));
        if (dx * dx + dy * dy < (rpx - 0.5f) * (rpx - 0.5f)) memset(sh.bits + ((size_t)y * cw + x) * 4u, 0, 4);
    }
    fill_backdrop(bg, cw, ch, dark);
    blit_pbgra(bg, cw, ch, &sh, 0, 0);
    blit_pbgra(bg, cw, ch, &card, po, po);
    CHECK(save_png_bgra(out_path, bg, (UINT)cw, (UINT)ch));
    free(bg); hg_surf_free(&sh); hg_surf_free(&card); hg_gfx_free(&g); pp_clear_rows(&st);
}

static void render_all(const char *dir_utf8) {
    wchar_t dir[MAX_PATH], p[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, dir_utf8, -1, dir, MAX_PATH);
    CreateDirectoryW(dir, NULL);
    static const char tsv[] =
        "1\tShip the Windows 11 Paste Picker with Geist and non-activating keyboard navigation.\tjust now\t"
        "Ship the Windows 11 Paste Picker with Geist and non-activating keyboard navigation.\\n\\n"
        "Keep focus in the target editor so pressing Enter or 1-9 pastes straight at the caret without flickering the titlebar. "
        "Also verify both dark and light themes at 100% and 150% DPI.\tToday\t"
        "uh ship the windows 11 paste picker with geist and like non activating keyboard navigation\tVS Code\t6.4 s\t0\n"
        "2\tSounds good, I will send the updated notes after the design sync wraps up.\t18m ago\t"
        "Sounds good, I will send the updated notes after the design sync wraps up.\tToday\t\tSlack\t3.1 s\t0\n"
        "3\tMatch the top-to-bottom inner highlight and keep shadow padding click-through.\t1h ago\t"
        "Match the top-to-bottom inner highlight and keep shadow padding click-through.\tToday\t\tEdge\t5.0 s\t0\n"
        "4\tRemember to check GDI and USER handle counts across repeated open and close cycles.\tYesterday\t"
        "Remember to check GDI and USER handle counts across repeated open and close cycles.\tYesterday\t\tTerminal\t4.2 s\t0\n";

    _snwprintf(p, MAX_PATH, L"%ls\\paste_picker_dark_100.png", dir);  render_picker_png(p, tsv, true,  96,  0, 2, NULL, false, false);
    _snwprintf(p, MAX_PATH, L"%ls\\paste_picker_dark_150.png", dir);  render_picker_png(p, tsv, true,  144, 0, 2, NULL, false, false);
    _snwprintf(p, MAX_PATH, L"%ls\\paste_picker_light_100.png", dir); render_picker_png(p, tsv, false, 96,  0, 2, NULL, false, false);
    _snwprintf(p, MAX_PATH, L"%ls\\paste_picker_light_150.png", dir); render_picker_png(p, tsv, false, 144, 0, 2, NULL, false, false);
    _snwprintf(p, MAX_PATH, L"%ls\\paste_picker_copied_dark_150.png", dir); render_picker_png(p, tsv, true, 144, 1, -1, NULL, false, true);
    _snwprintf(p, MAX_PATH, L"%ls\\paste_picker_empty_dark_100.png", dir); render_picker_png(p, tsv, true, 96, 0, -1, L"nonexistent", false, false);
    printf("rendered 6 PNGs into %s\n", dir_utf8);
}

static void run_live_show(int ms) {
    g_pp_test_headless = false;
    const char *tsv =
        "1\tLive Windows 11 Paste Picker verification.\tjust now\t"
        "Live Windows 11 Paste Picker verification.\\nFocus stays in the foreground app.\tToday\t"
        "um live windows 11 paste picker verification\tVS Code\t3.2 s\t0\n"
        "2\tSecond recent dictation entry for visual check.\t4m ago\tSecond recent dictation entry.\tToday\t\tSlack\t1.9 s\t0\n";
    (void)hex_mac_paste_picker_open((const uint8_t *)tsv, strlen(tsv), 0, 0);
    DWORD end = GetTickCount() + (DWORD)(ms > 0 ? ms : 2000);
    while ((LONG)(end - GetTickCount()) > 0) {
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(8);
    }
    (void)hex_mac_paste_picker_close();
}

int main(int argc, char **argv) {
    (void)SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT chr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    const char *out_dir = NULL; int live_ms = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) out_dir = argv[++i];
        else if (!strcmp(argv[i], "--live-show") && i + 1 < argc) live_ms = atoi(argv[++i]);
    }
    if (live_ms > 0) { run_live_show(live_ms); if (SUCCEEDED(chr)) CoUninitialize(); return 0; }
    test_glass_helpers();
    test_glass_bind_once();
    test_glass_text_formats();
    test_paste_picker_contract();
    test_handle_leaks();
    if (out_dir) render_all(out_dir);
    if (SUCCEEDED(chr)) CoUninitialize();
    printf("ok: test_overlays_t1_win (%d checks)\n", g_checks);
    return 0;
}
