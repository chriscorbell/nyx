// Thin Windows WASAPI system-audio loopback & active-mic-apps host shim (7 hex_mac_* exports).
// Records the output the call plays on, synthesizes silence when WASAPI stalls on an idle one,
// and caches active mic apps asynchronously. Windows can also record everything but one process, on
// all outputs at once, but that leaves out sound marked as communications, which is how Teams plays a call.
#include "audio_win_common.h"
#include "meeting_mac_fmt.h"
#include <avrt.h>
#include <tlhelp32.h>
#include <wchar.h>

#define LW_RING_CAP         (1u << 19) // ~10.9 s @ 48 kHz mono (matches meeting_mac.m)
#define LW_SCRATCH_FRAMES   4096u
#define LW_OPEN_TIMEOUT_MS  6000u
#define LW_CLOSE_TIMEOUT_MS 5000u
#define LW_BUF_HNS          10000000LL // 1 s
#define LW_OUTPUT_CHECK_MS  1000u
#define LW_MAX_OUTPUTS      16u
#define LW_OUTPUT_ID_CAP    128u
#define LW_WAIT_MS          20u
#define LW_SILENCE_GATE_MS  50u
#define LW_SILENCE_KEEP_MS  30u
#define LW_SILENCE_MAX_MS   8000u // Longer means the computer was asleep.
#define LW_MIC_APPS_TTL_MS  800u
#define LW_MAX_ACTIVE_PIDS  64u
#define LW_MAX_PARENT_HOPS  8u

// ---- Which app a process belongs to (WebView2 parent attribution) ----

typedef struct LwProcEntry {
    DWORD   pid;
    DWORD   ppid;
    wchar_t exe[MAX_PATH];
} LwProcEntry;

static bool lw_is_parent_stop_exe(const wchar_t *exe) {
    static const wchar_t *const kStops[] = {
        L"explorer.exe", L"svchost.exe", L"services.exe", L"wininit.exe",
        L"winlogon.exe", L"csrss.exe", L"smss.exe", L"lsass.exe",
        L"sihost.exe", L"runtimebroker.exe", L"System",
    };
    for (size_t i = 0; i < sizeof(kStops) / sizeof(kStops[0]); i++) {
        if (_wcsicmp(exe, kStops[i]) == 0) return true;
    }
    return false;
}

static bool lw_is_own_recorder_stem(const char *stem) {
    return !strcmp(stem, "hex") || !strcmp(stem, "orphic") ||
           !strncmp(stem, "orphic-", strlen("orphic-")) || !strncmp(stem, "orphic_", strlen("orphic_"));
}

static const char *lw_map_stem_to_bundle(const char *stem, const char **out_label) {
    static const struct { const char *s; const char *b; const char *l; } kMap[] = {
        { "zoom",            "us.zoom.xos",                       "Zoom" },
        { "ms-teams",        "com.microsoft.teams2",              "Microsoft Teams" },
        { "teams",           "com.microsoft.teams2",              "Microsoft Teams" },
        { "slack",           "com.tinyspeck.slackmacgap",         "Slack" },
        { "discord",         "com.hnc.Discord",                   "Discord" },
        { "discordcanary",   "com.hnc.Discord",                   "Discord" },
        { "discordptb",      "com.hnc.Discord",                   "Discord" },
        { "vesktop",         "com.hnc.Discord",                   "Discord" },
        { "webex",           "com.webex.meetingmanager",          "Webex" },
        { "ciscocollabhost", "com.webex.meetingmanager",          "Webex" },
        { "webexhost",       "com.webex.meetingmanager",          "Webex" },
        { "tuple",           "app.tuple.app",                     "Tuple" },
        { "whatsapp",        "net.whatsapp.WhatsApp",             "WhatsApp" },
        { "gather",          "com.gather.GatherV2",               "Gather" },
        { "signal",          "org.whispersystems.signal-desktop", "Signal" },
        { "telegram",        "ru.keepcoder.Telegram",             "Telegram" },
        { "wemeetapp",       "com.tencent.meeting",               "Tencent Meeting" },
        { "voovmeeting",     "com.tencent.meeting",               "Tencent Meeting" },
        { "lark",            "com.larksuite.larkApp",             "Lark" },
        { "feishu",          "com.larksuite.larkApp",             "Lark" },
        { "roam",            "inc.wonder.roam",                   "Roam" },
        { "chrome",          "com.google.Chrome",                 "Chrome" },
        { "msedge",          "com.microsoft.edgemac",             "Edge" },
        { "brave",           "com.brave.Browser",                 "Brave" },
        { "firefox",         "org.mozilla.firefox",               "Firefox" },
        { "arc",             "company.thebrowser.Browser",        "Arc" },
    };
    for (size_t i = 0; i < sizeof(kMap) / sizeof(kMap[0]); i++) {
        if (strcmp(stem, kMap[i].s) == 0) {
            if (out_label) *out_label = kMap[i].l;
            return kMap[i].b;
        }
    }
    if (out_label) *out_label = NULL;
    return NULL;
}

static bool lw_proc_created_at(DWORD pid, uint64_t *out_ft) {
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) return false;
    FILETIME cr, ex, kr, us;
    BOOL ok = GetProcessTimes(hp, &cr, &ex, &kr, &us);
    CloseHandle(hp);
    if (!ok) return false;
    *out_ft = ((uint64_t)cr.dwHighDateTime << 32) | (uint64_t)cr.dwLowDateTime;
    return true;
}

static const LwProcEntry *lw_find_proc(const LwProcEntry *list, size_t n, DWORD pid) {
    for (size_t i = 0; i < n; i++) if (list[i].pid == pid) return &list[i];
    return NULL;
}

static const LwProcEntry *lw_attribute_proc(const LwProcEntry *list, size_t n, DWORD pid, bool check_times) {
    const LwProcEntry *cur = lw_find_proc(list, n, pid);
    if (!cur) return NULL;
    for (uint32_t hop = 0; hop < LW_MAX_PARENT_HOPS; hop++) {
        if (cur->ppid == 0 || cur->ppid == 4u || cur->ppid == cur->pid) break;
        const LwProcEntry *par = lw_find_proc(list, n, cur->ppid);
        if (!par || lw_is_parent_stop_exe(par->exe)) break;
        if (_wcsicmp(cur->exe, L"msedgewebview2.exe") != 0 && _wcsicmp(cur->exe, par->exe) != 0) break;
        if (check_times) {
            uint64_t c_ft = 0, p_ft = 0;
            if (lw_proc_created_at(cur->pid, &c_ft) && lw_proc_created_at(par->pid, &p_ft) && p_ft > c_ft) break;
        }
        cur = par;
    }
    return cur;
}

static void lw_exe_to_lower_stem(const char *exe, char *exe_low, char *stem_low, size_t cap) {
    size_t i = 0;
    for (; exe[i] && i + 1u < cap; i++) {
        unsigned char c = (unsigned char)exe[i];
        exe_low[i] = (char)((c >= 'A' && c <= 'Z') ? (c + ('a' - 'A')) : c);
    }
    exe_low[i] = '\0';
    memcpy(stem_low, exe_low, i + 1u);
    if (i > 4u && strcmp(stem_low + i - 4u, ".exe") == 0) stem_low[i - 4u] = '\0';
}

// Everything that runs. The caller frees it.
static LwProcEntry *lw_list_procs(size_t *out_len) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return NULL;
    size_t p_cap = 256u, p_len = 0u;
    LwProcEntry *procs = (LwProcEntry *)malloc(p_cap * sizeof(*procs));
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (procs && Process32FirstW(snap, &pe)) {
        do {
            if (p_len == p_cap) {
                if (p_cap >= 16384u) break;
                LwProcEntry *np = (LwProcEntry *)realloc(procs, p_cap * 2u * sizeof(*procs));
                if (!np) break;
                procs = np;
                p_cap *= 2u;
            }
            procs[p_len].pid = pe.th32ProcessID;
            procs[p_len].ppid = pe.th32ParentProcessID;
            wcsncpy(procs[p_len].exe, pe.szExeFile, MAX_PATH - 1u);
            procs[p_len].exe[MAX_PATH - 1u] = L'\0';
            p_len++;
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    *out_len = p_len;
    return procs;
}

// ---- The output to record ----

typedef enum LwUse { LW_USE_IDLE = 0, LW_USE_PLAYS, LW_USE_HAS_MIC, LW_USE_CALL_APP } LwUse;

typedef struct LwOutput {
    wchar_t id[LW_OUTPUT_ID_CAP];
    LwUse   use;
} LwOutput;

typedef struct LwOutputs {
    LwOutput           list[LW_MAX_OUTPUTS];
    size_t             count;
    const LwProcEntry *procs;
    size_t             proc_count;
    DWORD              mic_pids[LW_MAX_ACTIVE_PIDS]; // The apps that use a microphone.
    size_t             mic_count;
} LwOutputs;

static bool lw_copy_output_id(IMMDevice *dev, wchar_t *out) {
    wchar_t *id = NULL;
    out[0] = L'\0';
    if (FAILED(IMMDevice_GetId(dev, &id)) || !id) return false;
    bool fits = wcslen(id) < LW_OUTPUT_ID_CAP;
    if (fits) wcscpy(out, id);
    CoTaskMemFree(id);
    return fits;
}

static LwUse lw_app_use(const LwOutputs *o, const LwProcEntry *app) {
    if (!app || !hx_wa_has_pid(o->mic_pids, o->mic_count, app->pid)) return LW_USE_PLAYS;
    char *exe8 = hx_wide_to_utf8(app->exe);
    if (!exe8) return LW_USE_HAS_MIC;
    char exe_low[256], stem_low[256];
    lw_exe_to_lower_stem(exe8, exe_low, stem_low, sizeof(exe_low));
    free(exe8);
    return lw_map_stem_to_bundle(stem_low, NULL) ? LW_USE_CALL_APP : LW_USE_HAS_MIC;
}

static bool lw_add_output(void *ctx, IMMDevice *dev, DWORD pid, bool sys_sounds) {
    LwOutputs *o = (LwOutputs *)ctx;
    wchar_t id[LW_OUTPUT_ID_CAP];
    if (sys_sounds || pid == GetCurrentProcessId() || !lw_copy_output_id(dev, id)) return true;
    LwUse use = lw_app_use(o, lw_attribute_proc(o->procs, o->proc_count, pid, false));
    for (size_t i = 0; i < o->count; i++) {
        if (wcscmp(o->list[i].id, id) != 0) continue;
        if (use > o->list[i].use) o->list[i].use = use;
        return true;
    }
    if (o->count == LW_MAX_OUTPUTS) return false;
    wcscpy(o->list[o->count].id, id);
    o->list[o->count++].use = use;
    return true;
}

// A call can play on a headset while everything else uses the default output. In silence and among equal
// outputs the current one stays, so a pause or a second app starting to play doesn't pull the recording away.
static const wchar_t *lw_pick_output(const LwOutput *list, size_t n, const wchar_t *current, const wchar_t *standard) {
    LwUse best = LW_USE_IDLE;
    const wchar_t *pick = standard;
    for (size_t i = 0; i < n; i++) if (list[i].use > best) { best = list[i].use; pick = list[i].id; }
    if (best == LW_USE_IDLE) return current[0] ? current : standard;
    const wchar_t *const favored[2] = { current, standard };
    for (size_t f = 0; f < 2; f++) {
        for (size_t i = 0; i < n; i++) if (list[i].use == best && wcscmp(list[i].id, favored[f]) == 0) return favored[f];
    }
    return pick;
}

// Finds the output to record. `id` holds the current one, or nothing yet. False without any output.
static bool lw_find_output(wchar_t *id) {
    wchar_t standard[LW_OUTPUT_ID_CAP] = L"";
    IMMDeviceEnumerator *en = hx_wa_create_enumerator();
    IMMDevice *dev = NULL;
    if (en && SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev)) && dev) {
        (void)lw_copy_output_id(dev, standard);
        IMMDevice_Release(dev);
    }
    if (en) IMMDeviceEnumerator_Release(en);

    LwOutputs *o = (LwOutputs *)calloc(1, sizeof(*o));
    size_t proc_count = 0;
    LwProcEntry *procs = lw_list_procs(&proc_count);
    if (o && procs) {
        o->procs = procs;
        o->proc_count = proc_count;
        DWORD pids[LW_MAX_ACTIVE_PIDS];
        size_t n = hx_wa_collect_active_pids(eCapture, false, pids, LW_MAX_ACTIVE_PIDS, GetCurrentProcessId());
        for (size_t i = 0; i < n; i++) {
            const LwProcEntry *app = lw_attribute_proc(o->procs, o->proc_count, pids[i], false);
            if (app) o->mic_pids[o->mic_count++] = app->pid;
        }
        hx_wa_each_active_session(eRender, lw_add_output, o);
    }
    const wchar_t *pick = lw_pick_output(o ? o->list : NULL, o ? o->count : 0u, id, standard);
    if (pick != id) wcscpy(id, pick);
    free(procs);
    free(o);
    return id[0] != L'\0';
}

// ---- Recording an output ----

static bool lw_open_stream(const wchar_t *id, uint32_t fixed_rate, HxWaStream *out) {
    memset(out, 0, sizeof(*out));
    IMMDeviceEnumerator *en = hx_wa_create_enumerator();
    if (!en) return false;
    IMMDevice *dev = NULL;
    HRESULT hr = IMMDeviceEnumerator_GetDevice(en, id, &dev);
    IMMDeviceEnumerator_Release(en);
    if (FAILED(hr) || !dev) return false;

    bool ok = false;
    for (int mode = 0; mode < 2 && !ok; mode++) {
        bool ev_driven = (mode == 0);
        IAudioClient *client = NULL;
        if (FAILED(IMMDevice_Activate(dev, &kHxIidIAudioClient, CLSCTX_ALL, NULL, (void **)&client)) || !client) break;
        WAVEFORMATEX *mix = NULL;
        WAVEFORMATEX fixed;
        const WAVEFORMATEX *use_fmt = NULL;
        DWORD flags = AUDCLNT_STREAMFLAGS_LOOPBACK | (ev_driven ? AUDCLNT_STREAMFLAGS_EVENTCALLBACK : 0u);
        if (fixed_rate != 0u) {
            memset(&fixed, 0, sizeof(fixed));
            fixed.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
            fixed.nChannels = 2;
            fixed.nSamplesPerSec = fixed_rate;
            fixed.wBitsPerSample = 32;
            fixed.nBlockAlign = 8;
            fixed.nAvgBytesPerSec = fixed_rate * 8u;
            flags |= AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
            use_fmt = &fixed;
        } else if (SUCCEEDED(IAudioClient_GetMixFormat(client, &mix)) && mix) {
            use_fmt = mix;
        }
        HxWaFormat fmt;
        if (use_fmt && hx_wa_parse_format(use_fmt, &fmt) &&
            SUCCEEDED(IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, LW_BUF_HNS, 0, use_fmt, NULL)) &&
            hx_wa_start_capture(client, &fmt, ev_driven, out)) {
            ok = true;
        } else {
            IAudioClient_Release(client);
        }
        if (mix) CoTaskMemFree(mix);
    }
    IMMDevice_Release(dev);
    return ok;
}

// ---- Loopback handle & dedicated MTA thread ----

typedef struct LwTap {
    _Atomic LONG refs;
    _Atomic bool stop;
    _Atomic bool open_ok;
    uint32_t     sample_rate;
    HANDLE       ready_ev;
    HANDLE       stop_ev;
    HANDLE       thread;
    HxFloatRing  ring;
    float        mono_tmp[LW_SCRATCH_FRAMES];
} LwTap;

static void lw_tap_release(LwTap *t) {
    if (!t || atomic_fetch_sub_explicit(&t->refs, 1, memory_order_acq_rel) != 1) return;
    hx_ring_free(&t->ring);
    if (t->ready_ev) CloseHandle(t->ready_ev);
    if (t->stop_ev) CloseHandle(t->stop_ev);
    free(t);
}

static uint64_t lw_qpc_now(void) {
    LARGE_INTEGER v;
    QueryPerformanceCounter(&v);
    return (uint64_t)v.QuadPart;
}

// WASAPI sends nothing while an output is idle or gone. Silence takes its place, or the two sides of
// the call would drift apart.
static void lw_pad_silence(LwTap *t, uint64_t *last_qpc, uint64_t qpc_freq) {
    uint64_t now = lw_qpc_now();
    if (now <= *last_qpc) return;
    uint64_t elapsed_ms = ((now - *last_qpc) * 1000ULL) / qpc_freq;
    if (elapsed_ms < LW_SILENCE_GATE_MS) return;
    if (elapsed_ms > LW_SILENCE_MAX_MS) {
        *last_qpc = now;
        return;
    }
    uint32_t frames = (uint32_t)(((elapsed_ms - LW_SILENCE_KEEP_MS) * (uint64_t)t->sample_rate) / 1000ULL);
    hx_wa_push_zeros(&t->ring, t->mono_tmp, LW_SCRATCH_FRAMES, frames);
    *last_qpc += ((uint64_t)frames * qpc_freq) / (uint64_t)t->sample_rate;
}

static DWORD WINAPI lw_tap_proc(LPVOID arg) {
    LwTap *t = (LwTap *)arg;
    bool uninit = false;
    HxWaStream s;
    memset(&s, 0, sizeof(s));
    wchar_t output[LW_OUTPUT_ID_CAP] = L"";
    if (!hx_wa_com_enter(&uninit) || !lw_find_output(output) || !lw_open_stream(output, 0u, &s)) {
        atomic_store_explicit(&t->open_ok, false, memory_order_release);
        SetEvent(t->ready_ev);
        if (uninit) CoUninitialize();
        lw_tap_release(t);
        return 0;
    }

    DWORD task_idx = 0;
    HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task_idx);
    LARGE_INTEGER freq_li;
    QueryPerformanceFrequency(&freq_li);
    const uint64_t qpc_freq = freq_li.QuadPart > 0 ? (uint64_t)freq_li.QuadPart : 10000000ULL;

    t->sample_rate = s.fmt.sample_rate;
    atomic_store_explicit(&t->open_ok, true, memory_order_release);
    SetEvent(t->ready_ev);

    uint64_t last_qpc = lw_qpc_now(), checked_ms = GetTickCount64();
    DWORD backoff_ms = 250u;
    while (!atomic_load_explicit(&t->stop, memory_order_acquire)) {
        if (!s.client) {
            if (WaitForSingleObject(t->stop_ev, backoff_ms) == WAIT_OBJECT_0) break;
            output[0] = L'\0'; // It may have been unplugged.
            if (lw_find_output(output) && lw_open_stream(output, t->sample_rate, &s)) {
                backoff_ms = 250u;
                checked_ms = GetTickCount64();
            } else if (backoff_ms < 2000u) {
                backoff_ms *= 2u;
            }
            lw_pad_silence(t, &last_qpc, qpc_freq);
            continue;
        }
        HANDLE waits[2] = { t->stop_ev, s.audio_ev };
        DWORD wr = WaitForMultipleObjects(s.event_driven ? 2u : 1u, waits, FALSE, LW_WAIT_MS);
        if (wr == WAIT_OBJECT_0 || wr == WAIT_FAILED) break;

        bool got_any = false;
        if (!hx_wa_drain_capture(&s, &t->ring, t->mono_tmp, LW_SCRATCH_FRAMES, NULL, &got_any)) {
            hx_wa_close_stream(&s);
            continue;
        }
        if (got_any) last_qpc = lw_qpc_now();
        else lw_pad_silence(t, &last_qpc, qpc_freq);
        if (GetTickCount64() - checked_ms >= LW_OUTPUT_CHECK_MS) {
            wchar_t now_on[LW_OUTPUT_ID_CAP];
            wcscpy(now_on, output);
            checked_ms = GetTickCount64();
            HxWaStream next;
            if (lw_find_output(now_on) && wcscmp(now_on, output) != 0 && lw_open_stream(now_on, t->sample_rate, &next)) {
                hx_wa_close_stream(&s);
                s = next;
                wcscpy(output, now_on);
                lw_pad_silence(t, &last_qpc, qpc_freq);
            }
        }
    }

    hx_wa_close_stream(&s);
    if (mmcss) (void)AvRevertMmThreadCharacteristics(mmcss);
    if (uninit) CoUninitialize();
    lw_tap_release(t);
    return 0;
}

// ---- Active microphone apps (async 800 ms cache) ----

static uint64_t lw_scan_active_mic_apps(uint8_t *out, uint64_t cap) {
    DWORD self_pid = GetCurrentProcessId();
    DWORD pids[LW_MAX_ACTIVE_PIDS];
    size_t n_pids = hx_wa_collect_active_pids(eCapture, false, pids, LW_MAX_ACTIVE_PIDS, self_pid);
    if (n_pids == 0) return 0u;

    size_t p_len = 0u;
    LwProcEntry *procs = lw_list_procs(&p_len);
    if (!procs) return 0u;

    DWORD emitted[LW_MAX_ACTIVE_PIDS];
    size_t n_emitted = 0;
    uint64_t pos = 0;
    for (size_t i = 0; i < n_pids; i++) {
        const LwProcEntry *e = lw_attribute_proc(procs, p_len, pids[i], true);
        if (!e || e->pid == 0 || e->pid == 4u || e->pid == self_pid || e->pid > 0x7FFFFFFFu) continue;
        if (hx_wa_has_pid(emitted, n_emitted, e->pid)) continue;
        char *exe8 = hx_wide_to_utf8(e->exe);
        if (!exe8) continue;
        char exe_low[256], stem_low[256];
        lw_exe_to_lower_stem(exe8, exe_low, stem_low, sizeof(exe_low));
        free(exe8);
        if (!stem_low[0] || lw_is_own_recorder_stem(stem_low)) continue;
        const char *label = NULL;
        const char *bundle = lw_map_stem_to_bundle(stem_low, &label);
        if (!bundle) bundle = exe_low;
        if (!label) label = stem_low;
        pos = hex_format_mic_app_row(
            out, pos, cap, (int32_t)e->pid, bundle, (uint64_t)strlen(bundle), label, (uint64_t)strlen(label));
        emitted[n_emitted++] = e->pid;
    }
    free(procs);
    return pos;
}

static SRWLOCK  g_lw_apps_mu = SRWLOCK_INIT;
static uint8_t  g_lw_apps_buf[4096];
static uint64_t g_lw_apps_len = 0, g_lw_apps_req_ms = 0;
static bool     g_lw_apps_busy = false, g_lw_apps_quit = false;
static HANDLE   g_lw_apps_ev = NULL, g_lw_apps_thread = NULL;

static DWORD WINAPI lw_apps_worker(LPVOID arg) {
    HANDLE ev = (HANDLE)arg;
    bool uninit = false;
    bool com_ok = hx_wa_com_enter(&uninit);
    while (WaitForSingleObject(ev, INFINITE) == WAIT_OBJECT_0) {
        AcquireSRWLockExclusive(&g_lw_apps_mu);
        bool quit = g_lw_apps_quit, busy = g_lw_apps_busy;
        ReleaseSRWLockExclusive(&g_lw_apps_mu);
        if (quit) break;
        if (!busy) continue;
        uint8_t tmp[sizeof(g_lw_apps_buf)];
        uint64_t len = com_ok ? lw_scan_active_mic_apps(tmp, sizeof(tmp)) : 0u;
        AcquireSRWLockExclusive(&g_lw_apps_mu);
        if (len > sizeof(g_lw_apps_buf)) len = sizeof(g_lw_apps_buf);
        if (len > 0) memcpy(g_lw_apps_buf, tmp, (size_t)len);
        g_lw_apps_len = len;
        g_lw_apps_req_ms = GetTickCount64();
        g_lw_apps_busy = false;
        ReleaseSRWLockExclusive(&g_lw_apps_mu);
    }
    if (uninit) CoUninitialize();
    return 0;
}

static void lw_apps_atexit(void) {
    AcquireSRWLockExclusive(&g_lw_apps_mu);
    g_lw_apps_quit = true;
    HANDLE ev = g_lw_apps_ev, th = g_lw_apps_thread;
    g_lw_apps_ev = NULL;
    g_lw_apps_thread = NULL;
    ReleaseSRWLockExclusive(&g_lw_apps_mu);
    hx_wa_join_worker(ev, th, 500u);
}

// ---- Public hex_mac_* exports (7) ----

uint64_t hex_mac_sys_audio_auth(void) {
    return 2u; // Granted: Windows requires no OS permission for WASAPI loopback.
}

uint64_t hex_mac_sys_audio_open(void) {
    LwTap *t = (LwTap *)calloc(1, sizeof(*t));
    if (!t) return 0u;
    atomic_init(&t->refs, 2);
    t->ready_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    t->stop_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!t->ready_ev || !t->stop_ev || !hx_ring_init(&t->ring, LW_RING_CAP) ||
        !(t->thread = CreateThread(NULL, 0, lw_tap_proc, t, 0, NULL))) {
        atomic_store_explicit(&t->refs, 1, memory_order_relaxed);
        lw_tap_release(t);
        return 0u;
    }
    DWORD wr = WaitForSingleObject(t->ready_ev, LW_OPEN_TIMEOUT_MS);
    if (wr == WAIT_OBJECT_0 && atomic_load_explicit(&t->open_ok, memory_order_acquire)) {
        return (uint64_t)(uintptr_t)t;
    }
    atomic_store_explicit(&t->stop, true, memory_order_release);
    SetEvent(t->stop_ev);
    if (wr == WAIT_OBJECT_0) (void)WaitForSingleObject(t->thread, LW_CLOSE_TIMEOUT_MS);
    CloseHandle(t->thread);
    t->thread = NULL;
    lw_tap_release(t);
    return 0u;
}

uint64_t hex_mac_sys_audio_sample_rate(uint64_t handle) {
    LwTap *t = (LwTap *)(uintptr_t)handle;
    return t ? (uint64_t)t->sample_rate : 0u;
}

uint64_t hex_mac_sys_audio_drain(uint64_t handle, float *out, uint64_t out_cap) {
    LwTap *t = (LwTap *)(uintptr_t)handle;
    return (t && out && out_cap > 0) ? hx_ring_drain(&t->ring, out, out_cap) : 0u;
}

uint64_t hex_mac_sys_audio_dropped(uint64_t handle) {
    LwTap *t = (LwTap *)(uintptr_t)handle;
    return t ? atomic_load_explicit(&t->ring.dropped, memory_order_relaxed) : 0u;
}

uint64_t hex_mac_sys_audio_close(uint64_t handle) {
    LwTap *t = (LwTap *)(uintptr_t)handle;
    if (!t) return 0u;
    atomic_store_explicit(&t->stop, true, memory_order_release);
    if (t->stop_ev) SetEvent(t->stop_ev);
    if (t->thread) {
        (void)WaitForSingleObject(t->thread, LW_CLOSE_TIMEOUT_MS);
        CloseHandle(t->thread);
        t->thread = NULL;
    }
    lw_tap_release(t);
    return 1u;
}

uint64_t hex_mac_active_mic_apps(uint8_t *out, uint64_t out_cap) {
    if (!out || out_cap == 0) return 0u;
    uint64_t now = GetTickCount64();
    AcquireSRWLockExclusive(&g_lw_apps_mu);
    uint64_t n = g_lw_apps_len;
    if (n > out_cap) {
        n = out_cap;
        while (n > 0 && g_lw_apps_buf[n - 1u] != (uint8_t)'\n') n--;
    }
    if (n > 0) memcpy(out, g_lw_apps_buf, (size_t)n);
    if (!g_lw_apps_quit && !g_lw_apps_busy &&
        (g_lw_apps_req_ms == 0 || (now >= g_lw_apps_req_ms && now - g_lw_apps_req_ms >= LW_MIC_APPS_TTL_MS))) {
        if (!g_lw_apps_thread) {
            (void)hx_wa_spawn_worker(lw_apps_worker, false, lw_apps_atexit, &g_lw_apps_ev, &g_lw_apps_thread);
        }
        if (g_lw_apps_ev) {
            g_lw_apps_busy = true;
            g_lw_apps_req_ms = now;
            SetEvent(g_lw_apps_ev);
        }
    }
    ReleaseSRWLockExclusive(&g_lw_apps_mu);
    return n;
}
