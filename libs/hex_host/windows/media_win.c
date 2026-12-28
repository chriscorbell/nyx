// Windows Media Foundation audio decode (16 kHz mono PCM16 WAV). Mirrors meeting_mac.m.

#include "win_util.h"
#include <ole2.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mftransform.h>
#include <mferror.h>
#include <wmcodecdsp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

// Local GUIDs (never INITGUID) to avoid duplicate-symbol collisions.
static const GUID kMed_MT_Audio     = {0x73647561, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID kMed_Fmt_PCM      = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID kMed_Fmt_Float    = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID kMed_K_Major      = {0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}};
static const GUID kMed_K_Sub        = {0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}};
static const GUID kMed_K_Ch         = {0x37e48bf5, 0x645e, 0x4c5b, {0x89, 0xde, 0xad, 0xa9, 0xe2, 0x9b, 0x69, 0x6a}};
static const GUID kMed_K_Rate       = {0x5faeeae7, 0x0290, 0x4c31, {0x9e, 0x8a, 0xc5, 0x34, 0xf6, 0x8d, 0x9d, 0xba}};
static const GUID kMed_K_Bits       = {0xf2deb57f, 0x40fa, 0x4764, {0xaa, 0x33, 0xed, 0x4f, 0x2d, 0x1f, 0xf6, 0x69}};
static const GUID kMed_K_Align      = {0x322de230, 0x9eeb, 0x43bd, {0xab, 0x7a, 0xff, 0x41, 0x22, 0x51, 0x54, 0x1d}};
static const GUID kMed_K_AvgBps     = {0x1aab75c8, 0xcfef, 0x451c, {0xab, 0x95, 0xac, 0x03, 0x4b, 0x8e, 0x17, 0x31}};
static const GUID kMed_K_Duration   = {0x6c990d33, 0xbb8e, 0x477a, {0x85, 0x98, 0x0d, 0x5d, 0x96, 0xfc, 0xd8, 0x8a}};
static const GUID kMed_CLSID_Resamp = {0xf447b69e, 0x1884, 0x4a7e, {0x80, 0x55, 0x34, 0x6f, 0x74, 0xd6, 0xed, 0xb3}};
static const GUID kMed_IID_MFT      = {0xbf94c121, 0x5b05, 0x4e6f, {0x80, 0x00, 0xba, 0x59, 0x89, 0x61, 0x41, 0x4d}};
static const GUID kMed_IID_ResProps = {0xe7e9984f, 0xf09f, 0x4da4, {0x90, 0x3f, 0x6e, 0x2e, 0x0e, 0xfe, 0x56, 0xb5}};

enum { HX_MED_MAX_PATH = 4096, HX_MED_STAGE_CAP = 4160, HX_MED_WAV_HDR = 44 };
enum { HX_MED_OK = 2, HX_MED_ERR = 3, HX_MED_TOO_LARGE = 4 };
#define HX_MED_MAX_SEC      43200ULL
#define HX_MED_BAD_ATTRS    (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)

static SRWLOCK          g_med_mf_mu = SRWLOCK_INIT;
static bool             g_med_mf_ok = false;
static _Atomic uint64_t g_med_tmp_seq = 0;

// ---- COM, MF, and safe file-staging helpers ----
#define med_rel(p) do { if (p) (p)->lpVtbl->Release(p); } while (0)

static bool med_enter_mf(bool *uninit) {
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    *uninit = (hr == S_OK || hr == S_FALSE);
    if (!*uninit && hr != RPC_E_CHANGED_MODE) return false;
    AcquireSRWLockExclusive(&g_med_mf_mu);
    if (!g_med_mf_ok && SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET))) g_med_mf_ok = true;
    bool ok = g_med_mf_ok;
    ReleaseSRWLockExclusive(&g_med_mf_mu);
    if (!ok && *uninit) { CoUninitialize(); *uninit = false; } return ok;
}

static wchar_t *med_to_wide(const uint8_t *p, uint64_t n) {
    if (!p || !n || n > HX_MED_MAX_PATH || memchr(p, '\0', (size_t)n)) return NULL;
    wchar_t *w = hx_utf8_to_wide(p, n);
    if (w && !w[0]) { free(w); return NULL; }
    return w;
}

static bool med_bad_out(const wchar_t *w) {
    if (!w || !w[0]) return true;
    size_t len = wcslen(w);
    if (w[len - 1] == L'\\' || w[len - 1] == L'/') return true;
    const wchar_t *base = w;
    for (size_t i = 0; i < len; i++) if (w[i] == L'\\' || w[i] == L'/') base = w + i + 1;
    if (!base[0] || !wcscmp(base, L".") || !wcscmp(base, L"..")) return true;
    DWORD a = GetFileAttributesW(w);
    return a != INVALID_FILE_ATTRIBUTES && (a & HX_MED_BAD_ATTRS) != 0;
}

static bool med_valid_in(const wchar_t *w, bool must_exist) {
    if (!w || !w[0]) return false;
    DWORD a = GetFileAttributesW(w);
    return a == INVALID_FILE_ATTRIBUTES ? !must_exist : (a & HX_MED_BAD_ATTRS) == 0;
}

static HANDLE med_open_stage(const wchar_t *out_w, wchar_t *tmp_w, size_t cap) {
    const wchar_t *sep = NULL;
    for (const wchar_t *p = out_w; *p; p++) if (*p == L'\\' || *p == L'/') sep = p;
    const wchar_t *dir = sep ? out_w : L".";
    size_t dlen = (!sep || sep == out_w) ? 1 : ((sep == out_w + 2 && out_w[1] == L':') ? 3 : (size_t)(sep - out_w));
    const wchar_t *join = (dir[dlen - 1] == L'\\' || dir[dlen - 1] == L'/') ? L"" : L"\\";
    for (int i = 0; i < 8; i++) {
        uint64_t seq = atomic_fetch_add_explicit(&g_med_tmp_seq, 1u, memory_order_relaxed) + 1u;
        int n = _snwprintf(tmp_w, cap, L"%.*ls%ls.hx-med-%lu-%llu-%llu.tmp", (int)dlen, dir, join,
            (unsigned long)GetCurrentProcessId(), (unsigned long long)GetTickCount64(), (unsigned long long)seq);
        if (n <= 0 || (size_t)n >= cap) break;
        HANDLE h = CreateFileW(tmp_w, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) return h;
        if (GetLastError() != ERROR_FILE_EXISTS) break;
    }
    tmp_w[0] = L'\0';
    return INVALID_HANDLE_VALUE;
}

static bool med_write_all(HANDLE h, const uint8_t *data, size_t len) {
    for (size_t off = 0; off < len;) {
        DWORD chunk = (len - off) > (1u << 20) ? (1u << 20) : (DWORD)(len - off), wrote = 0;
        if (!WriteFile(h, data + off, chunk, &wrote, NULL) || !wrote) return false;
        off += wrote;
    }
    return true;
}

static bool med_publish(const wchar_t *tmp_w, const wchar_t *out_w) {
    DWORD a = GetFileAttributesW(out_w);
    if (a == INVALID_FILE_ATTRIBUTES ? (GetLastError() != ERROR_FILE_NOT_FOUND) : ((a & HX_MED_BAD_ATTRS) != 0))
        return false;
    for (int i = 0; i < 3; i++) {
        if (MoveFileExW(tmp_w, out_w, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DWORD e = GetLastError();
        if (e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED) break;
        Sleep(5);
    }
    return false;
}

static void med_wav_header(uint8_t h[HX_MED_WAV_HDR], uint32_t data_bytes) {
    static const uint8_t kT[HX_MED_WAV_HDR] = {
        'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0,
        1,0, 1,0, 0x80,0x3E,0,0, 0x00,0x7D,0,0, 2,0, 16,0, 'd','a','t','a', 0,0,0,0
    };
    memcpy(h, kT, HX_MED_WAV_HDR);
    uint32_t riff = 36u + data_bytes;
    for (int i = 0; i < 4; i++) { h[4 + i] = (uint8_t)(riff >> (i * 8)); h[40 + i] = (uint8_t)(data_bytes >> (i * 8)); }
}

// ---- Media Foundation audio decode to 16 kHz mono PCM16 WAV ----
static IMFMediaType *med_pcm16k_type(void) {
    IMFMediaType *mt = NULL;
    if (FAILED(MFCreateMediaType(&mt)) || !mt) return NULL;
    if (SUCCEEDED(IMFMediaType_SetGUID(mt, &kMed_K_Major, &kMed_MT_Audio)) &&
        SUCCEEDED(IMFMediaType_SetGUID(mt, &kMed_K_Sub, &kMed_Fmt_PCM)) &&
        SUCCEEDED(IMFMediaType_SetUINT32(mt, &kMed_K_Ch, 1u)) &&
        SUCCEEDED(IMFMediaType_SetUINT32(mt, &kMed_K_Rate, 16000u)) &&
        SUCCEEDED(IMFMediaType_SetUINT32(mt, &kMed_K_Bits, 16u)) &&
        SUCCEEDED(IMFMediaType_SetUINT32(mt, &kMed_K_Align, 2u)) &&
        SUCCEEDED(IMFMediaType_SetUINT32(mt, &kMed_K_AvgBps, 32000u))) return mt;
    med_rel(mt); return NULL;
}

static bool med_is_pcm16k(IMFMediaType *mt) {
    GUID sub; UINT32 ch = 0, sr = 0, bits = 0;
    return mt && SUCCEEDED(IMFMediaType_GetGUID(mt, &kMed_K_Sub, &sub)) && IsEqualGUID(&sub, &kMed_Fmt_PCM) &&
        SUCCEEDED(IMFMediaType_GetUINT32(mt, &kMed_K_Ch, &ch)) && ch == 1u &&
        SUCCEEDED(IMFMediaType_GetUINT32(mt, &kMed_K_Rate, &sr)) && sr == 16000u &&
        SUCCEEDED(IMFMediaType_GetUINT32(mt, &kMed_K_Bits, &bits)) && bits == 16u;
}

static IMFTransform *med_make_resampler(IMFMediaType *src, IMFMediaType *dst, bool *allocs,
                                        IMFSample **os, IMFMediaBuffer **ob) {
    IMFTransform *mft = NULL;
    if (FAILED(CoCreateInstance(&kMed_CLSID_Resamp, NULL, CLSCTX_INPROC_SERVER, &kMed_IID_MFT, (void **)&mft)) || !mft)
        return NULL;
    IWMResamplerProps *pr = NULL;
    if (SUCCEEDED(IMFTransform_QueryInterface(mft, &kMed_IID_ResProps, (void **)&pr)) && pr) {
        (void)IWMResamplerProps_SetHalfFilterLength(pr, 60);
        med_rel(pr);
    }
    if (FAILED(IMFTransform_SetInputType(mft, 0, src, 0)) || FAILED(IMFTransform_SetOutputType(mft, 0, dst, 0))) {
        med_rel(mft); return NULL;
    }
    MFT_OUTPUT_STREAM_INFO osi = {0};
    (void)IMFTransform_GetOutputStreamInfo(mft, 0, &osi);
    *allocs = (osi.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
    if (!*allocs && !*os) {
        DWORD sz = osi.cbSize > 65536u ? osi.cbSize : 65536u;
        if (FAILED(MFCreateSample(os)) || FAILED(MFCreateMemoryBuffer(sz, ob)) || FAILED(IMFSample_AddBuffer(*os, *ob))) {
            med_rel(mft); return NULL;
        }
    }
    (void)IMFTransform_ProcessMessage(mft, MFT_MESSAGE_COMMAND_FLUSH, 0);
    (void)IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    (void)IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    return mft;
}

static int med_write_sample(HANDLE h, IMFSample *s, uint64_t *total, uint64_t max_data) {
    IMFMediaBuffer *buf = NULL; BYTE *ptr = NULL; DWORD len = 0; int rc = HX_MED_ERR;
    if (FAILED(IMFSample_ConvertToContiguousBuffer(s, &buf)) || !buf) return HX_MED_ERR;
    if (SUCCEEDED(IMFMediaBuffer_Lock(buf, &ptr, NULL, &len))) {
        DWORD even = len & ~1u;
        if (!even) rc = HX_MED_OK;
        else if (*total + even > max_data) rc = HX_MED_TOO_LARGE;
        else if (med_write_all(h, ptr, even)) { *total += even; rc = HX_MED_OK; }
        (void)IMFMediaBuffer_Unlock(buf);
    }
    med_rel(buf); return rc;
}

static int med_drain_mft(IMFTransform *mft, IMFSample *os, IMFMediaBuffer *ob, bool allocs,
                         HANDLE h, uint64_t *total, uint64_t max_data) {
    for (;;) {
        if (!allocs) (void)IMFMediaBuffer_SetCurrentLength(ob, 0);
        MFT_OUTPUT_DATA_BUFFER odb = { 0, allocs ? NULL : os, 0, NULL };
        DWORD st = 0;
        HRESULT hr = IMFTransform_ProcessOutput(mft, 0, 1, &odb, &st);
        med_rel(odb.pEvents);
        if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return HX_MED_OK;
        int rc = FAILED(hr) ? HX_MED_ERR : (odb.pSample ? med_write_sample(h, odb.pSample, total, max_data) : HX_MED_OK);
        if (allocs) med_rel(odb.pSample);
        if (rc != HX_MED_OK) return rc;
    }
}

static int med_decode_stage(const wchar_t *in_w, const wchar_t *out_w, uint64_t max_sec,
                            uint64_t max_data, wchar_t *tmp_w, size_t tmp_cap) {
    tmp_w[0] = L'\0';
    bool uninit = false, allocs = false;
    if (!med_valid_in(in_w, true) || med_bad_out(out_w) || !med_enter_mf(&uninit)) return HX_MED_ERR;
    const DWORD stream = (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    IMFSourceReader *rd = NULL; IMFMediaType *dst = NULL, *cur = NULL;
    IMFTransform *rs = NULL; IMFSample *rs_s = NULL; IMFMediaBuffer *rs_b = NULL;
    HANDLE fh = INVALID_HANDLE_VALUE;
    int rc = HX_MED_ERR;

    if (FAILED(MFCreateSourceReaderFromURL(in_w, NULL, &rd)) || !rd) goto done;
    PROPVARIANT pv; PropVariantInit(&pv);
    HRESULT dhr = IMFSourceReader_GetPresentationAttribute(rd, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &kMed_K_Duration, &pv);
    uint64_t dur = SUCCEEDED(dhr) ? (pv.vt == VT_UI8 ? pv.uhVal.QuadPart :
                   (pv.vt == VT_I8 && pv.hVal.QuadPart > 0 ? (uint64_t)pv.hVal.QuadPart : 0)) : 0;
    PropVariantClear(&pv);
    if (dur > max_sec * 10000000ULL) { rc = HX_MED_TOO_LARGE; goto done; }
    if (FAILED(IMFSourceReader_SetStreamSelection(rd, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE)) ||
        FAILED(IMFSourceReader_SetStreamSelection(rd, stream, TRUE)) || !(dst = med_pcm16k_type())) goto done;

    bool direct = SUCCEEDED(IMFSourceReader_SetCurrentMediaType(rd, stream, NULL, dst)) &&
        SUCCEEDED(IMFSourceReader_GetCurrentMediaType(rd, stream, &cur)) && med_is_pcm16k(cur);
    if (!direct) {
        med_rel(cur); cur = NULL;
        const GUID *subs[2] = { &kMed_Fmt_PCM, &kMed_Fmt_Float };
        bool ok = false;
        for (int i = 0; i < 2 && !ok; i++) {
            IMFMediaType *p = NULL;
            if (SUCCEEDED(MFCreateMediaType(&p)) && p) {
                (void)IMFMediaType_SetGUID(p, &kMed_K_Major, &kMed_MT_Audio);
                (void)IMFMediaType_SetGUID(p, &kMed_K_Sub, subs[i]);
                ok = SUCCEEDED(IMFSourceReader_SetCurrentMediaType(rd, stream, NULL, p));
                med_rel(p);
            }
        }
        if (!ok || FAILED(IMFSourceReader_GetCurrentMediaType(rd, stream, &cur)) || !cur) goto done;
        if (!med_is_pcm16k(cur) && !(rs = med_make_resampler(cur, dst, &allocs, &rs_s, &rs_b))) goto done;
    }

    uint8_t hdr[HX_MED_WAV_HDR];
    med_wav_header(hdr, 0);
    if ((fh = med_open_stage(out_w, tmp_w, tmp_cap)) == INVALID_HANDLE_VALUE || !med_write_all(fh, hdr, sizeof(hdr)))
        goto done;
    uint64_t total = 0;
    rc = HX_MED_OK;
    while (rc == HX_MED_OK) {
        DWORD flags = 0; IMFSample *s = NULL;
        if (FAILED(IMFSourceReader_ReadSample(rd, stream, 0, NULL, &flags, NULL, &s)) || (flags & MF_SOURCE_READERF_ERROR)) {
            med_rel(s); rc = HX_MED_ERR; break;
        }
        if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && rs) {
            (void)IMFTransform_ProcessMessage(rs, MFT_MESSAGE_COMMAND_DRAIN, 0);
            rc = med_drain_mft(rs, rs_s, rs_b, allocs, fh, &total, max_data);
            med_rel(rs); rs = NULL; med_rel(cur); cur = NULL;
            if (rc == HX_MED_OK && SUCCEEDED(IMFSourceReader_GetCurrentMediaType(rd, stream, &cur)) &&
                !med_is_pcm16k(cur) && !(rs = med_make_resampler(cur, dst, &allocs, &rs_s, &rs_b))) rc = HX_MED_ERR;
        }
        if (s && rc == HX_MED_OK) {
            if (rs) {
                HRESULT ihr = IMFTransform_ProcessInput(rs, 0, s, 0);
                if (ihr == MF_E_NOTACCEPTING && (rc = med_drain_mft(rs, rs_s, rs_b, allocs, fh, &total, max_data)) == HX_MED_OK)
                    ihr = IMFTransform_ProcessInput(rs, 0, s, 0);
                if (rc == HX_MED_OK) rc = SUCCEEDED(ihr) ? med_drain_mft(rs, rs_s, rs_b, allocs, fh, &total, max_data) : HX_MED_ERR;
            } else {
                rc = med_write_sample(fh, s, &total, max_data);
            }
        }
        med_rel(s);
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    if (rc == HX_MED_OK && rs) {
        (void)IMFTransform_ProcessMessage(rs, MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
        (void)IMFTransform_ProcessMessage(rs, MFT_MESSAGE_COMMAND_DRAIN, 0);
        rc = med_drain_mft(rs, rs_s, rs_b, allocs, fh, &total, max_data);
    }
    if (rc == HX_MED_OK && (!total || total > (uint64_t)(UINT32_MAX - 36u))) rc = HX_MED_ERR;
    if (rc == HX_MED_OK) {
        LARGE_INTEGER z = { .QuadPart = 0 };
        med_wav_header(hdr, (uint32_t)total);
        if (!SetFilePointerEx(fh, z, NULL, FILE_BEGIN) || !med_write_all(fh, hdr, sizeof(hdr))) rc = HX_MED_ERR;
    }
done:
    if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh);
    if (rc != HX_MED_OK && tmp_w[0]) { DeleteFileW(tmp_w); tmp_w[0] = L'\0'; }
    med_rel(rs_b); med_rel(rs_s); med_rel(rs); med_rel(cur); med_rel(dst); med_rel(rd);
    if (uninit) CoUninitialize(); return rc;
}

uint64_t hex_mac_audio_decode_to_wav16k(const uint8_t *in_path, uint64_t in_len,
                                        const uint8_t *out_path, uint64_t out_len) {
    wchar_t *iw = med_to_wide(in_path, in_len), *ow = med_to_wide(out_path, out_len);
    wchar_t *tw = (iw && ow) ? (wchar_t *)calloc(HX_MED_STAGE_CAP, sizeof(wchar_t)) : NULL;
    uint64_t ok = 0;
    if (tw) {
        int rc = med_decode_stage(iw, ow, HX_MED_MAX_SEC, 32000ULL * HX_MED_MAX_SEC, tw, HX_MED_STAGE_CAP);
        if (rc == HX_MED_OK && med_publish(tw, ow)) ok = 1u;
        else if (tw[0]) DeleteFileW(tw);
    }
    free(tw); free(iw); free(ow);
    return ok;
}
