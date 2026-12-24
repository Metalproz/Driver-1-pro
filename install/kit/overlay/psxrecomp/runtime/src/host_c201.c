/* driver_personal C201 (Infrastructure #22 04.11.): host scheduling, GPU choice, per-thread time profile.
 * See include/host_c201.h. Host-only (M8 list). */
#include "host_c201.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

volatile int g_hprof_on;

/* C202 (Infrastructure #23): the pacer's idle time, always counted (main.cpp c201_pacer_wait: two counter reads per
 * vblank), so the plugin's Uncap ceiling can tell a host short of time (no idle) from a one-off hitch. Host-only. */
static uint64_t s_c202_pace_ticks;
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
uint64_t host_c202_ticks(void) { LARGE_INTEGER q; QueryPerformanceCounter(&q); return (uint64_t)q.QuadPart; }
static uint64_t c202_freq(void) { static uint64_t f; if (!f) { LARGE_INTEGER q; QueryPerformanceFrequency(&q); f = (uint64_t)q.QuadPart; } return f ? f : 1u; }
#else
#include <time.h>
uint64_t host_c202_ticks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec; }
static uint64_t c202_freq(void) { return 1000000000u; }
#endif
void host_c202_add_pace(uint64_t ticks) { s_c202_pace_ticks += ticks; }

/* C205 item 2 (see host_c201.h) */
#ifdef _WIN32
#include <direct.h>
#define C205_MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define C205_MKDIR(p) mkdir((p), 0755)
#endif
int host_c205_cache_dir(char *out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    const char *e = getenv("PSX_VK_CACHE");
    if (e && e[0] == '0') return 0;
    const char *d = getenv("PSX_VK_CACHE_DIR");
    if (d && *d) snprintf(out, cap, "%s", d);
    else {
        const char *base = getenv("LOCALAPPDATA");
        if (!base || !*base) base = getenv("HOME");
        if (!base || !*base) return 0;
        snprintf(out, cap, "%s/Driver_Recompiled/vk_cache", base);
    }
    char buf[1024]; snprintf(buf, sizeof buf, "%s", out);
    for (char *p = buf + 1; ; p++) {                       /* mkdir -p */
        if (*p == '/' || *p == '\\' || *p == 0) {
            char k = *p; *p = 0;
            if (!(p - buf == 2 && buf[1] == ':')) C205_MKDIR(buf);
            *p = k;
            if (!k) break;
        }
    }
    return 1;
}

/* C205 item 0 (see host_c201.h): would-be GPU worker sync points. */
uint32_t g_c205_queued;
uint64_t g_c205_records;
static uint64_t s_c205_n[C205_S_N], s_c205_wait[C205_S_N], s_c205_qsum[C205_S_N], s_c205_bytes[C205_S_N];
void c205_sync_slow(int r, uint32_t bytes) {
    if (r < 0 || r >= C205_S_N) return;
    s_c205_n[r]++; s_c205_bytes[r] += bytes;
    if (g_c205_queued) { s_c205_wait[r]++; s_c205_qsum[r] += g_c205_queued; g_c205_queued = 0; }
}
static void c205_reset(void) {
    memset(s_c205_n, 0, sizeof s_c205_n); memset(s_c205_wait, 0, sizeof s_c205_wait);
    memset(s_c205_qsum, 0, sizeof s_c205_qsum); memset(s_c205_bytes, 0, sizeof s_c205_bytes);
    g_c205_records = 0;
}
/* "c205":{"records":per vblank,"sync":{"read":[n/vb, waiting/vb, records queued per waiting sync, KB/vb],...}} */
static int c205_json(char *out, int cap, unsigned vb) {
    static const char *nm[C205_S_N] = { "read", "xfer_out", "xfer_in", "pixel", "display", "vram_ptr" };
    double v = vb ? (double)vb : 1.0;
    int n = snprintf(out, cap, "\"c205\":{\"records_vb\":%.1f,\"sync\":{", (double)g_c205_records / v);
    for (int i = 0; i < C205_S_N && n < cap; i++)
        n += snprintf(out + n, cap - n, "%s\"%s\":[%.2f,%.2f,%.1f,%.1f]", i ? "," : "", nm[i], (double)s_c205_n[i] / v,
                      (double)s_c205_wait[i] / v, s_c205_wait[i] ? (double)s_c205_qsum[i] / (double)s_c205_wait[i] : 0.0,
                      (double)s_c205_bytes[i] / 1024.0 / v);
    if (n < cap) n += snprintf(out + n, cap - n, "}}");
    return n < cap ? n : cap - 1;
}
static uint64_t c202_us(uint64_t t) { uint64_t f = c202_freq(); return t / f * 1000000u + (t % f) * 1000000u / f; }
void host_c202_pace(uint64_t *pace_us, uint64_t *wall_us) {
    if (pace_us) *pace_us = c202_us(s_c202_pace_ticks);
    if (wall_us) *wall_us = c202_us(host_c202_ticks());
}

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <intrin.h>

/* Hybrid-graphics laptops: run OpenGL (and anything else that asks the driver) on the discrete NVIDIA / AMD GPU
 * instead of the integrated one. The drivers read these exports from the exe at load time. Vulkan picks its device
 * itself (gpu_vk_renderer.c pick_device: discrete first; PSX_VK_GPU=<name part> overrides). */
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;

static DWORD s_tid;                      /* emulation (main) thread */
static HANDLE s_thread;                  /* real handle of it */
static char s_gpu_gl[128], s_gpu_vk[128], s_renderer[32];
static char s_eco[48] = "not tried", s_prio[32] = "not tried", s_pcore[64] = "not tried";
static int s_classes, s_top_class;       /* CPU efficiency classes on this machine, the most performant one */
static ULONG s_top_ids[256], s_top_n, s_low_ids[256], s_low_n;   /* C205: CPU set ids of the top / lowest class */
static unsigned char s_class_of[256];    /* group * 64 + logical index -> efficiency class */

static int env_off(const char *name) {
    const char *e = getenv(name);
    return e && e[0] == '0';
}

/* ---- CPU sets (hybrid CPUs) ------------------------------------------------------------------------------ */
typedef BOOL (WINAPI *PFN_GetSystemCpuSetInformation)(void *, ULONG, PULONG, HANDLE, ULONG);
typedef BOOL (WINAPI *PFN_SetThreadSelectedCpuSets)(HANDLE, const ULONG *, ULONG);
static void cpu_sets_init(ULONG *ids, ULONG *nids, ULONG cap) {
    *nids = 0;
    HMODULE k = GetModuleHandleA("kernel32.dll");
    PFN_GetSystemCpuSetInformation gi = k ? (PFN_GetSystemCpuSetInformation)(void *)GetProcAddress(k, "GetSystemCpuSetInformation") : NULL;
    if (!gi) return;
    ULONG len = 0;
    gi(NULL, 0, &len, GetCurrentProcess(), 0);
    if (!len || len > (1u << 20)) return;
    unsigned char *buf = (unsigned char *)malloc(len);
    if (!buf) return;
    if (!gi(buf, len, &len, GetCurrentProcess(), 0)) { free(buf); return; }
    unsigned seen = 0; int top = -1;
    /* SYSTEM_CPU_SET_INFORMATION: Size @0, Type @4 (0 = CpuSetInformation), Id @8, Group @12 (WORD),
     * LogicalProcessorIndex @14, CoreIndex @15, LastLevelCacheIndex @16, NumaNodeIndex @17, EfficiencyClass @18 */
    for (ULONG off = 0; off + 20 <= len;) {
        DWORD size = *(DWORD *)(buf + off);
        if (size < 20) break;
        if (*(DWORD *)(buf + off + 4) == 0) {
            int cls = buf[off + 18];
            unsigned slot = (unsigned)(*(WORD *)(buf + off + 12)) * 64u + buf[off + 14];
            if (slot < 256u) s_class_of[slot] = (unsigned char)cls;
            if (cls < 32) seen |= 1u << cls;
            if (cls > top) top = cls;
        }
        off += size;
    }
    s_top_class = top < 0 ? 0 : top;
    for (int c = 0; c < 32; c++) if (seen & (1u << c)) s_classes++;
    int low = 255;
    for (ULONG off = 0; off + 20 <= len;) {
        DWORD size = *(DWORD *)(buf + off);
        if (size < 20) break;
        if (*(DWORD *)(buf + off + 4) == 0 && buf[off + 18] < low) low = buf[off + 18];
        off += size;
    }
    s_top_n = s_low_n = 0;
    for (ULONG off = 0; off + 20 <= len;) {
        DWORD size = *(DWORD *)(buf + off);
        if (size < 20) break;
        if (*(DWORD *)(buf + off + 4) == 0 && buf[off + 18] == (unsigned char)s_top_class && *nids < cap)
            ids[(*nids)++] = *(DWORD *)(buf + off + 8);
        if (*(DWORD *)(buf + off + 4) == 0 && buf[off + 18] == (unsigned char)s_top_class && s_top_n < 256)
            s_top_ids[s_top_n++] = *(DWORD *)(buf + off + 8);
        if (*(DWORD *)(buf + off + 4) == 0 && buf[off + 18] == (unsigned char)low && s_low_n < 256)
            s_low_ids[s_low_n++] = *(DWORD *)(buf + off + 8);
        off += size;
    }
    free(buf);
}

/* ---- power ----------------------------------------------------------------------------------------------- */
typedef struct { ULONG Version, ControlMask, StateMask; } C201_POWER_THROTTLING_STATE;
typedef BOOL (WINAPI *PFN_SetProcessInformation)(HANDLE, int, LPVOID, DWORD);
typedef BOOL (WINAPI *PFN_SetThreadInformation)(HANDLE, int, LPVOID, DWORD);
typedef DWORD (WINAPI *PFN_PowerGetEffectiveOverlayScheme)(GUID *);
typedef DWORD (WINAPI *PFN_PowerGetActiveScheme)(HKEY, GUID **);
typedef LONG (WINAPI *PFN_CallNtPowerInformation)(int, PVOID, ULONG, PVOID, ULONG);
static HMODULE s_powrprof;
static PFN_CallNtPowerInformation s_cnpi;

static void guid_str(const GUID *g, char *out, size_t cap) {
    snprintf(out, cap, "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", (unsigned long)g->Data1, g->Data2, g->Data3,
             g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
}
static const char *power_mode_name(const char *guid) {
    if (!strcmp(guid, "961cc777-2547-4f9d-8174-7d86181b8a7a")) return "best power efficiency";
    if (!strcmp(guid, "00000000-0000-0000-0000-000000000000")) return "balanced";
    if (!strcmp(guid, "3af9b8d9-7c97-431d-ad78-34a8bfea439f")) return "better performance";
    if (!strcmp(guid, "ded574b5-45a0-4f42-8737-46345c09c238")) return "best performance";
    if (!strcmp(guid, "381b4222-f694-41f0-9685-ff5bb260df2e")) return "plan balanced";
    if (!strcmp(guid, "8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c")) return "plan high performance";
    if (!strcmp(guid, "a1841308-3541-4fab-bc81-f71556f20b4a")) return "plan power saver";
    if (!strcmp(guid, "e9a42b02-d5df-448d-aa00-03f14749eb61")) return "plan ultimate performance";
    return "other";
}
typedef struct { int ac, battery, saver; char mode[48], plan[48]; } C201Power;
static void power_read(C201Power *p) {
    memset(p, 0, sizeof *p);
    SYSTEM_POWER_STATUS st;
    p->ac = -1; p->battery = -1;
    if (GetSystemPowerStatus(&st)) {
        p->ac = st.ACLineStatus == 1 ? 1 : st.ACLineStatus == 0 ? 0 : -1;
        p->battery = st.BatteryLifePercent <= 100 ? st.BatteryLifePercent : -1;
        p->saver = st.SystemStatusFlag ? 1 : 0;
    }
    snprintf(p->mode, sizeof p->mode, "unknown");
    snprintf(p->plan, sizeof p->plan, "unknown");
    if (!s_powrprof) s_powrprof = LoadLibraryA("powrprof.dll");
    if (!s_powrprof) return;
    PFN_PowerGetEffectiveOverlayScheme ov = (PFN_PowerGetEffectiveOverlayScheme)(void *)GetProcAddress(s_powrprof, "PowerGetEffectiveOverlayScheme");
    PFN_PowerGetActiveScheme as = (PFN_PowerGetActiveScheme)(void *)GetProcAddress(s_powrprof, "PowerGetActiveScheme");
    char g[48];
    GUID gu;
    if (ov && ov(&gu) == 0) { guid_str(&gu, g, sizeof g); snprintf(p->mode, sizeof p->mode, "%s", power_mode_name(g)); }
    GUID *pg = NULL;
    if (as && as(NULL, &pg) == 0 && pg) { guid_str(pg, g, sizeof g); snprintf(p->plan, sizeof p->plan, "%s", power_mode_name(g)); LocalFree(pg); }
}
/* PROCESSOR_POWER_INFORMATION of one logical processor: MaxMhz, CurrentMhz, MhzLimit */
static int cpu_mhz(unsigned cpu, unsigned *cur, unsigned *max, unsigned *lim) {
    static ULONG n;
    static ULONG *buf;
    if (!s_powrprof) s_powrprof = LoadLibraryA("powrprof.dll");
    if (!s_cnpi && s_powrprof) s_cnpi = (PFN_CallNtPowerInformation)(void *)GetProcAddress(s_powrprof, "CallNtPowerInformation");
    if (!s_cnpi) return 0;
    if (!buf) {
        n = GetActiveProcessorCount(0xFFFF);
        if (!n || n > 1024) return 0;
        buf = (ULONG *)calloc(n, 6 * sizeof(ULONG));
        if (!buf) return 0;
    }
    if (s_cnpi(11 /* ProcessorInformation */, NULL, 0, buf, n * 6 * sizeof(ULONG)) != 0) return 0;
    if (cpu >= n) cpu = 0;
    *max = buf[cpu * 6 + 1]; *cur = buf[cpu * 6 + 2]; *lim = buf[cpu * 6 + 3];
    return 1;
}

void host_c201_startup(void) {
    s_tid = GetCurrentThreadId();
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &s_thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    if (env_off("PSX_C201")) {
        snprintf(s_eco, sizeof s_eco, "off (PSX_C201=0)");
        snprintf(s_prio, sizeof s_prio, "off (PSX_C201=0)");
        snprintf(s_pcore, sizeof s_pcore, "off (PSX_C201=0)");
        ULONG ids[1], nid; cpu_sets_init(ids, &nid, 0);
        fprintf(stdout, "psxrecomp: C201 host tuning off (PSX_C201=0)\n");
        return;
    }
    HMODULE k = GetModuleHandleA("kernel32.dll");
    /* (1) power throttling / EcoQoS: never for this process (execution speed + timer resolution), nor the thread */
    if (env_off("PSX_C201_ECO")) snprintf(s_eco, sizeof s_eco, "off (PSX_C201_ECO=0)");
    else {
        PFN_SetProcessInformation spi = k ? (PFN_SetProcessInformation)(void *)GetProcAddress(k, "SetProcessInformation") : NULL;
        PFN_SetThreadInformation sti = k ? (PFN_SetThreadInformation)(void *)GetProcAddress(k, "SetThreadInformation") : NULL;
        int okp = 0, okt = 0;
        if (spi) {
            C201_POWER_THROTTLING_STATE s = { 1, 0x1 | 0x4, 0 };     /* EXECUTION_SPEED | IGNORE_TIMER_RESOLUTION, state off */
            okp = spi(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &s, sizeof s) ? 1 : 0;
            if (!okp) { s.ControlMask = 0x1; okp = spi(GetCurrentProcess(), 4, &s, sizeof s) ? 1 : 0; }   /* older Windows */
        }
        if (sti) {
            C201_POWER_THROTTLING_STATE s = { 1, 0x1, 0 };
            okt = sti(GetCurrentThread(), 3 /* ThreadPowerThrottling */, &s, sizeof s) ? 1 : 0;
        }
        snprintf(s_eco, sizeof s_eco, "process %s, thread %s", okp ? "opted out" : "failed", okt ? "opted out" : "failed");
    }
    /* (2) emulation thread priority: ABOVE_NORMAL (never TIME_CRITICAL / realtime) */
    if (env_off("PSX_C201_PRIO")) snprintf(s_prio, sizeof s_prio, "off (PSX_C201_PRIO=0)");
    else snprintf(s_prio, sizeof s_prio, "%s", SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL) ? "above normal" : "failed");
    /* (3) hybrid CPU: keep the emulation thread on the most performant core class (soft: selected CPU sets) */
    ULONG ids[256], nid = 0;
    cpu_sets_init(ids, &nid, 256);
    if (s_classes < 2) snprintf(s_pcore, sizeof s_pcore, "no hybrid CPU (%d class)", s_classes);
    else if (env_off("PSX_C201_PCORE")) snprintf(s_pcore, sizeof s_pcore, "off (PSX_C201_PCORE=0)");
    else {
        PFN_SetThreadSelectedCpuSets ss = k ? (PFN_SetThreadSelectedCpuSets)(void *)GetProcAddress(k, "SetThreadSelectedCpuSets") : NULL;
        int ok = ss && nid >= 2 && ss(GetCurrentThread(), ids, nid);
        snprintf(s_pcore, sizeof s_pcore, ok ? "%lu logical CPUs of class %d" : "failed (%lu of class %d)", (unsigned long)nid, s_top_class);
    }
    fprintf(stdout, "psxrecomp: C201 host tuning: power throttling %s; emulation thread %s; P-cores %s\n", s_eco, s_prio, s_pcore);
    fflush(stdout);
}

/* C205 (Infrastructure #27): placement of a helper thread, called by the thread itself.
 * kind 0 (GPU worker: the emulation thread waits on it at fences) = like the emulation thread: EcoQoS opt-out, ABOVE_NORMAL,
 * the top core class (P-cores) on hybrid CPUs. kind 1 (dev-tool / rewind background workers) = EcoQoS ON (efficiency
 * mode), BELOW_NORMAL, the lowest core class (E-cores) where present. Writes a short description into out. */
void host_c205_thread_setup(int kind, const char *name, char *out, int cap) {
    HMODULE k = GetModuleHandleA("kernel32.dll");
    if (name && k) {
        typedef HRESULT (WINAPI *PFN_SetThreadDescription)(HANDLE, PCWSTR);
        PFN_SetThreadDescription sd = (PFN_SetThreadDescription)(void *)GetProcAddress(k, "SetThreadDescription");
        wchar_t w[64]; int i = 0;
        for (; name[i] && i < 63; i++) w[i] = (wchar_t)(unsigned char)name[i];
        w[i] = 0;
        if (sd) sd(GetCurrentThread(), w);
    }
    if (env_off("PSX_C201")) { if (out) snprintf(out, cap, "untuned (PSX_C201=0)"); return; }
    PFN_SetThreadInformation sti = k ? (PFN_SetThreadInformation)(void *)GetProcAddress(k, "SetThreadInformation") : NULL;
    int eco = 0;
    if (sti && !env_off("PSX_C201_ECO")) {
        C201_POWER_THROTTLING_STATE s = { 1, 0x1, kind == 1 ? 0x1u : 0u };   /* EXECUTION_SPEED: on (1) only for kind 1 */
        eco = sti(GetCurrentThread(), 3 /* ThreadPowerThrottling */, &s, sizeof s) ? 1 : 0;
    }
    int pr = SetThreadPriority(GetCurrentThread(), kind == 0 ? THREAD_PRIORITY_ABOVE_NORMAL : kind == 2 ? THREAD_PRIORITY_NORMAL
                                                                                           : THREAD_PRIORITY_BELOW_NORMAL);
    int cs = 0;
    PFN_SetThreadSelectedCpuSets ss = k ? (PFN_SetThreadSelectedCpuSets)(void *)GetProcAddress(k, "SetThreadSelectedCpuSets") : NULL;
    if (ss && s_classes >= 2 && !env_off("PSX_C201_PCORE")) {
        if (kind == 0 && s_top_n >= 2) cs = ss(GetCurrentThread(), s_top_ids, s_top_n) ? 1 : 0;
        if (kind >= 1 && s_low_n >= 1) cs = ss(GetCurrentThread(), s_low_ids, s_low_n) ? 2 : 0;
    }
    if (out) snprintf(out, cap, "%s, %s, %s", kind != 1 ? (eco ? "EcoQoS opted out" : "EcoQoS unchanged")
                                                        : (eco ? "EcoQoS on" : "EcoQoS unchanged"),
                      pr ? (kind == 0 ? "above normal" : kind == 2 ? "normal" : "below normal") : "priority unchanged",
                      cs == 1 ? "P-cores" : cs == 2 ? "E-cores" : s_classes >= 2 ? "any core (sets failed)" : "any core (no hybrid CPU)");
}

void host_c201_set_gpu(const char *api, const char *name) {
    if (!api || !name) return;
    if (!strcmp(api, "opengl")) snprintf(s_gpu_gl, sizeof s_gpu_gl, "%s", name);
    else snprintf(s_gpu_vk, sizeof s_gpu_vk, "%s", name);
}

static void json_clean(char *s) { for (; *s; s++) if (*s == '"' || *s == '\\' || (unsigned char)*s < 32) *s = ' '; }

void host_c201_after_renderer(const char *renderer) {
    snprintf(s_renderer, sizeof s_renderer, "%s", renderer ? renderer : "?");
    json_clean(s_gpu_gl); json_clean(s_gpu_vk);
    C201Power p; power_read(&p);
    const char *gpu = !strncmp(s_renderer, "vulkan", 6) ? s_gpu_vk : !strcmp(s_renderer, "opengl") ? s_gpu_gl : "cpu";
    fprintf(stdout, "psxrecomp: C201 renderer %s on GPU '%s'; power: %s, battery %d %%%s, power mode '%s' (plan '%s')\n",
            s_renderer, gpu[0] ? gpu : "?", p.ac == 1 ? "AC" : p.ac == 0 ? "battery" : "unknown", p.battery,
            p.saver ? ", battery saver ON" : "", p.mode, p.plan);
    /* signature for the plugin's per-machine speed memory (driver_gameplay.c C201): a changed GPU, renderer, power
     * source / mode or exe re-explores the Uncap CPU ceiling */
    char exe[MAX_PATH]; unsigned long long size = 0, mt = 0;
    if (GetModuleFileNameA(NULL, exe, sizeof exe)) {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExA(exe, GetFileExInfoStandard, &fa)) {
            size = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
            mt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
        }
    }
    static char env[400];
    snprintf(env, sizeof env, "PSX_HOST_SIG=r=%s;gpu=%s;ac=%d;pm=%s;exe=%llu:%llu", s_renderer, gpu, p.ac, p.mode, size, mt);
    _putenv(env);
    fflush(stdout);
}

/* ---- profiler -------------------------------------------------------------------------------------------- */
static int s_stack[16], s_depth, s_unbalanced;
static uint64_t s_last, s_acc[HPROF_N];
static uint64_t s_tsc0, s_qpc0;
static ULONGLONG s_thr0, s_proc0;
static uint32_t s_vb, s_vb_fg, s_vb_top, s_mhz_n;
static uint64_t s_mhz_cur, s_mhz_lim, s_mhz_max;

static int c225_cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
void c225_sort_f(float *v, unsigned n) { qsort(v, n, sizeof *v, c225_cmpf); }
static ULONGLONG ft64(FILETIME a, FILETIME b) {
    return (((ULONGLONG)a.dwHighDateTime << 32) | a.dwLowDateTime) + (((ULONGLONG)b.dwHighDateTime << 32) | b.dwLowDateTime);
}
static ULONGLONG thread_cpu100ns(void) {
    FILETIME c, e, kt, ut;
    return s_thread && GetThreadTimes(s_thread, &c, &e, &kt, &ut) ? ft64(kt, ut) : 0;
}
uint64_t gr_worker_wait_us(void);
uint64_t host_c202_busy(void) { return (uint64_t)(thread_cpu100ns() / 10u) + gr_worker_wait_us(); }   /* C202b; C205: + GPU worker waits */
static ULONGLONG process_cpu100ns(void) {
    FILETIME c, e, kt, ut;
    return GetProcessTimes(GetCurrentProcess(), &c, &e, &kt, &ut) ? ft64(kt, ut) : 0;
}
static inline void charge(uint64_t now) { s_acc[s_stack[s_depth]] += now - s_last; s_last = now; }

int hprof_enter_slow(int b) {
    if (!g_hprof_on || GetCurrentThreadId() != s_tid) return -1;
    uint64_t t = __rdtsc();
    charge(t);
    if (b == HPROF_HOST && s_depth != 0) { s_unbalanced++; s_depth = 0; }   /* a longjmp left a scope open */
    if (s_depth >= 15) return -1;
    s_stack[++s_depth] = b;
    return s_depth;
}
void hprof_leave_slow(int token) {
    if (!g_hprof_on || GetCurrentThreadId() != s_tid) return;
    uint64_t t = __rdtsc();
    charge(t);
    if (token == s_depth && s_depth > 0) s_depth--;
    else s_unbalanced++;
}
/* driver_personal C225 (Infrastructure #56): per-vblank wall interval ring for the renderer A/B bench (average + 1 %
 * lows); g_c225_nopace = 1 (debug command c225_bench) runs the emulation thread unpaced while it still presents. */
int g_c225_nopace = 0;
#define C225_VB_N 16384
static float s_c225_vb_ms[C225_VB_N];
static unsigned s_c225_vb_n;
static uint64_t s_c225_vb_last;
void hprof_vblank_sample(void) {
    if (!g_hprof_on || GetCurrentThreadId() != s_tid) return;
    {
        LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
        if (s_c225_vb_last && s_c225_vb_n < C225_VB_N)
            s_c225_vb_ms[s_c225_vb_n++] = (float)((double)((uint64_t)q.QuadPart - s_c225_vb_last) * 1000.0 / (double)f.QuadPart);
        s_c225_vb_last = (uint64_t)q.QuadPart;
    }
    s_vb++;
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    if (fg && GetWindowThreadProcessId(fg, &pid) && pid == GetCurrentProcessId()) s_vb_fg++;
    PROCESSOR_NUMBER pn;
    GetCurrentProcessorNumberEx(&pn);
    unsigned slot = (unsigned)pn.Group * 64u + pn.Number;
    if (s_classes < 2 || (slot < 256u && s_class_of[slot] == (unsigned char)s_top_class)) s_vb_top++;
    if ((s_vb & 31u) == 1u) {                              /* about twice a second: the current CPU's clock */
        unsigned cur, max, lim;
        if (cpu_mhz((unsigned)pn.Group * 64u + pn.Number, &cur, &max, &lim)) {
            s_mhz_cur += cur; s_mhz_lim += lim; s_mhz_max += max; s_mhz_n++;
        }
    }
}

int host_prof_json(char *out, int cap, int reset) {
    if (cap <= 0) return 0;
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
    if (reset || !g_hprof_on) {
        int was_on = g_hprof_on;
        g_hprof_on = 0;
        memset(s_acc, 0, sizeof s_acc);
        if (!was_on) { s_depth = 0; s_stack[0] = HPROF_GUEST; }   /* running: keep the open scopes (their leaves come) */
        s_unbalanced = 0;
        s_vb = s_vb_fg = s_vb_top = s_mhz_n = 0; s_mhz_cur = s_mhz_lim = s_mhz_max = 0;
        s_c225_vb_n = 0; s_c225_vb_last = 0;
        s_tsc0 = s_last = __rdtsc(); s_qpc0 = (uint64_t)q.QuadPart;
        s_thr0 = thread_cpu100ns(); s_proc0 = process_cpu100ns();
        c205_reset();
        { char t[8]; (void)gr_worker_json(t, (int)sizeof t, 0, 1); }   /* C205 #27: worker counters too */
        { extern int debug_server_trace_worker_json(char *, int, unsigned, int); char t[8];
          (void)debug_server_trace_worker_json(t, (int)sizeof t, 0, 1); }
        g_hprof_on = 1;
        return snprintf(out, cap, "{\"started\":1}");
    }
    if (GetCurrentThreadId() == s_tid) charge(__rdtsc());
    uint64_t tsc = __rdtsc() - s_tsc0;
    double wall = (double)((uint64_t)q.QuadPart - s_qpc0) * 1000.0 / (double)f.QuadPart;
    double sum = 0; for (int i = 0; i < HPROF_N; i++) sum += (double)s_acc[i];
    double scale = sum > 0 ? wall / (double)tsc : 0;       /* TSC ticks -> ms over this window */
    C201Power p; power_read(&p);
    const char *gpu = !strncmp(s_renderer, "vulkan", 6) ? s_gpu_vk : !strcmp(s_renderer, "opengl") ? s_gpu_gl : "cpu";
    int n = snprintf(out, cap,
        "{\"wall_ms\":%.1f,\"vblanks\":%u,\"guest_ms\":%.1f,\"gpu_cmd_ms\":%.1f,\"spu_ms\":%.1f,\"present_ms\":%.1f,"
        "\"pace_ms\":%.1f,\"host_ms\":%.1f,\"mods_ms\":%.1f,\"rewind_ms\":%.1f,\"debug_ms\":%.1f,\"events_ms\":%.1f,\"disp_ring_ms\":%.1f,\"gp0_rec_ms\":%.1f,\"thread_cpu_ms\":%.1f,\"process_cpu_ms\":%.1f,\"fg_pct\":%.1f,\"top_core_pct\":%.1f,"
        "\"core_classes\":%d,\"mhz_cur\":%u,\"mhz_max\":%u,\"mhz_limit\":%u,\"unbalanced\":%d,"
        "\"renderer\":\"%s\",\"gpu\":\"%s\",\"gpu_gl\":\"%s\",\"gpu_vk\":\"%s\",\"ac\":%d,\"battery\":%d,\"saver\":%d,"
        "\"power_mode\":\"%s\",\"power_plan\":\"%s\",\"eco\":\"%s\",\"prio\":\"%s\",\"pcore\":\"%s\"}",
        wall, s_vb, s_acc[HPROF_GUEST] * scale, s_acc[HPROF_GPU] * scale, s_acc[HPROF_SPU] * scale,
        s_acc[HPROF_PRESENT] * scale, s_acc[HPROF_PACE] * scale, s_acc[HPROF_HOST] * scale, s_acc[HPROF_MODS] * scale,
        s_acc[HPROF_REWIND] * scale, s_acc[HPROF_DEBUG] * scale, s_acc[HPROF_EVENTS] * scale,
        s_acc[HPROF_DISPRING] * scale, s_acc[HPROF_GP0REC] * scale,
        (double)(thread_cpu100ns() - s_thr0) / 10000.0, (double)(process_cpu100ns() - s_proc0) / 10000.0,
        s_vb ? 100.0 * s_vb_fg / s_vb : 0.0, s_vb ? 100.0 * s_vb_top / s_vb : 0.0, s_classes,
        s_mhz_n ? (unsigned)(s_mhz_cur / s_mhz_n) : 0u, s_mhz_n ? (unsigned)(s_mhz_max / s_mhz_n) : 0u,
        s_mhz_n ? (unsigned)(s_mhz_lim / s_mhz_n) : 0u, s_unbalanced,
        s_renderer, gpu, s_gpu_gl, s_gpu_vk, p.ac, p.battery, p.saver, p.mode, p.plan, s_eco, s_prio, s_pcore);
    if (n > 0 && n < cap - 2) {                            /* C205: append the sync counters before the closing brace */
        n--;
        n += snprintf(out + n, cap - n, ",");
        if (n < cap) n += c205_json(out + n, cap - n, s_vb);
        if (n < cap - 2) {                                 /* C205 #27: GPU / helper worker counters */
            int k = gr_worker_json(out + n + 1, cap - n - 1, s_vb, 0);
            if (k > 0) { out[n] = ','; n += 1 + k; }
            extern int debug_server_trace_worker_json(char *, int, unsigned, int);
            if (n < cap - 2) { k = debug_server_trace_worker_json(out + n + 1, cap - n - 1, s_vb, 0); if (k > 0) { out[n] = ','; n += 1 + k; } }
        }
        if (n < cap - 2) {                                 /* C225: vblank interval stats (sorted copy) */
            static float srt[C225_VB_N];
            unsigned m = s_c225_vb_n;
            double sum = 0, worst = 0, w01 = 0; float mx = 0;
            for (unsigned i = 0; i < m; i++) { srt[i] = s_c225_vb_ms[i]; sum += srt[i]; if (srt[i] > mx) mx = srt[i]; }
            /* insertion-free: simple counting by quickselect is overkill; qsort is fine at <= 16k */
            extern void c225_sort_f(float *, unsigned);
            c225_sort_f(srt, m);
            unsigned k1 = m / 100, k01 = m / 1000;
            for (unsigned i = 0; i < k1; i++) worst += srt[m - 1 - i];
            for (unsigned i = 0; i < k01; i++) w01 += srt[m - 1 - i];
            n += snprintf(out + n, cap - n, ",\"c225\":{\"n\":%u,\"vb_ms_avg\":%.4f,\"vb_ms_p50\":%.4f,\"vb_ms_p99\":%.4f,"
                          "\"vb_ms_worst1\":%.4f,\"vb_ms_worst01\":%.4f,\"vb_ms_max\":%.3f,\"nopace\":%d}",
                          m, m ? sum / m : 0.0, m ? srt[m / 2] : 0.0f, m ? srt[(unsigned)(m * 0.99)] : 0.0f,
                          k1 ? worst / k1 : 0.0, k01 ? w01 / k01 : 0.0, mx, g_c225_nopace);
        }
        if (n < cap) n += snprintf(out + n, cap - n, "}");
    }
    return n < cap ? n : cap - 1;
}

#else  /* !_WIN32 */
int g_c225_nopace = 0;
int  hprof_enter_slow(int b) { (void)b; return -1; }
void hprof_leave_slow(int t) { (void)t; }
void host_c201_startup(void) {}
void host_c201_set_gpu(const char *a, const char *n) { (void)a; (void)n; }
void host_c201_after_renderer(const char *r) { (void)r; }
void host_c205_thread_setup(int kind, const char *name, char *out, int cap) { (void)kind; (void)name; if (out && cap > 0) snprintf(out, cap, "untuned"); }
void hprof_vblank_sample(void) {}
uint64_t host_c202_busy(void) { return 0; }
int  host_prof_json(char *out, int cap, int reset) { (void)reset; return cap > 2 ? snprintf(out, cap, "{}") : 0; }
#endif

/* ---- C310 (Infrastructure #104, 10.11.): frame-pacing log + smooth catch-up --------------------------------------------
 * User (probe 46, laptop): "the FPS stays consistent, but the game sometimes speeds up or slows down (the frames look like
 * they try to catch up)". frame_pacer_wait keeps any debt up to 12 periods (200 ms) and repays it by running unpaced, i.e.
 * at whatever speed the host reaches on the next (light) vblanks: after each stall the game races (laptop uncap_log 'best
 * second' 102..108 %) and the 1-s FPS counter averages it away.
 * - PSX_C310_LOG=<file> (test aid, default off): one CSV row per pacer call (see host_c310_wait).
 * - PSX_C310_PACE=<min %> (101..150; "1" = 105; default off = the old pacer): debt is repaid smoothly instead of at host
 *   speed. Catch-up speed = max(min %, 100 % + debt / PSX_C310_REPAY_MS (default 250 ms)), i.e. a proportional controller
 *   like the audio DRC: a 25 ms stall is repaid at ~110 % over ~0.3 s, 100 ms at ~140 %; any two consecutive vblanks take
 *   at least 2 periods / speed (a sliding 2-vblank window, so Driver 1's uneven halves of one 30 FPS frame are never held).
 *   v1 (fixed 105 % cap) turned periodic host stalls into a sustained slowdown (laptop sim 78 % speed, 28 forgives).
 *   Debt beyond the pacer's 12-period window is still forgiven by frame_pacer_wait. Long-term rate unchanged.
 * - PSX_C310_HEADLESS_PACE=1 (test aid): headless copies are paced like a window (they run unpaced otherwise).
 * Host-only (M8 list: a PS1 has no host pacer). */
#include "frame_pacing.h"
#include "host_time.h"
extern uint32_t g_psx_oc_q16;                  /* psx_cycles.c (C92) */
extern uint64_t g_vblank_raise_count;          /* interrupts.c */
extern uint32_t psx_mod_read_word(uint32_t address);
static int s_c310_init, s_c310_pace_pct, s_c310_headless, s_c310_repay_ms = 250;
static FILE *s_c310_log;
static uint64_t s_c310_ret[2], s_c310_t0, s_c310_busy0, s_c310_rows;
static void c310_init(void) {
    if (s_c310_init) return;
    s_c310_init = 1;
    const char *e = getenv("PSX_C310_PACE");
    if (e && *e && *e != '0') {
        int v = atoi(e);
        if (v <= 1) v = 105;
        if (v < 101) v = 101;
        if (v > 150) v = 150;
        s_c310_pace_pct = v;
    }
    e = getenv("PSX_C310_REPAY_MS");
    if (e && atoi(e) >= 20 && atoi(e) <= 5000) s_c310_repay_ms = atoi(e);
    e = getenv("PSX_C310_HEADLESS_PACE");
    s_c310_headless = (e && *e == '1');
    e = getenv("PSX_C310_LOG");
    if (e && *e && *e != '0') {
        s_c310_log = fopen(e, "w");
        if (s_c310_log) {
            setvbuf(s_c310_log, NULL, _IOFBF, 1 << 16);
            fprintf(s_c310_log, "# C310 pace log v2 (t_us = pacer return); pace_pct %d; freq %llu\n", s_c310_pace_pct,
                    (unsigned long long)c202_freq());
            fprintf(s_c310_log, "t_us,vb,gf,debt_us,hold_us,wait_us,oc_pct,busy_us,flags,load,spool\n");
        }
    }
    if (s_c310_pace_pct || s_c310_log || s_c310_headless)
        fprintf(stdout, "psxrecomp: C310 pacer: smooth catch-up %s (min %d %%, repay %d ms)%s%s\n",
                s_c310_pace_pct ? "on" : "off", s_c310_pace_pct, s_c310_repay_ms,
                s_c310_log ? "; pace log on" : "", s_c310_headless ? "; headless paced" : "");
}
int host_c310_active(void) { c310_init(); return s_c310_pace_pct || s_c310_log; }
int host_c310_headless_pace(void) { c310_init(); return s_c310_headless; }

static void c310_sleep_until(uint64_t target, uint64_t freq) {
    for (;;) {
        uint64_t now = host_c202_ticks();
        if (now >= target) return;
        uint64_t us = (target - now) * 1000000u / freq;
        if (us > 1500u) psx_host_sleep_micros((unsigned)(us - (psx_host_sleep_is_precise() ? 500u : 1200u)));
        else break;
    }
    while (host_c202_ticks() < target) { /* sub-ms spin */ }
}

/* Wraps frame_pacer_wait (main.cpp c201_pacer_wait). Both clocks are the performance counter (SDL3 = QPC on Windows). */
void host_c310_wait(FramePacer *p, double period_ms) {
    c310_init();
    const uint64_t freq = c202_freq();
    const uint64_t period = (uint64_t)((double)freq * (period_ms / 1000.0));
    const uint64_t t0 = host_c202_ticks();
    const uint64_t dl0 = p->next_deadline;
    const int64_t debt = dl0 ? (int64_t)(t0 - dl0) : 0;
    uint64_t hold = 0;
    int flags = 0;
    if (dl0 && debt >= (int64_t)(period * 12u)) flags |= 1;                 /* frame_pacer_wait re-anchors (forgives) */
    if (s_c310_pace_pct && dl0 && debt > 0 && !(flags & 1) && s_c310_ret[0]) {
        /* in debt: hold until the last two vblanks took 2 periods / speed, speed = max(min, 1 + debt / repay time) */
        double sp = 1.0 + (double)debt / ((double)freq * (double)s_c310_repay_ms / 1000.0);
        if (sp < (double)s_c310_pace_pct / 100.0) sp = (double)s_c310_pace_pct / 100.0;
        const uint64_t floor_t = s_c310_ret[0] + (uint64_t)((double)period * 2.0 / sp);
        if (floor_t > t0) {
            c310_sleep_until(floor_t, freq);
            hold = host_c202_ticks() - t0;
            flags |= 2;
        }
    }
    frame_pacer_wait(p, period_ms);
    const uint64_t t1 = host_c202_ticks();
    s_c310_ret[0] = s_c310_ret[1];
    s_c310_ret[1] = t1;
    if (s_c310_log) {
        if (!s_c310_t0) { s_c310_t0 = t0; s_c310_busy0 = host_c202_busy(); }
        const uint64_t busy = host_c202_busy();
        const uint32_t q = g_psx_oc_q16 ? g_psx_oc_q16 : 65536u;
        const long long tus = (long long)((t1 - s_c310_t0) * 1000000u / freq);   /* the release time (cadence) */
        fprintf(s_c310_log, "%lld,%llu,%u,%lld,%llu,%llu,%u,%llu,%d,%u,%d\n", tus,
                (unsigned long long)g_vblank_raise_count, psx_mod_read_word(0x800970D8u),
                (long long)(debt * 1000000 / (int64_t)freq), (unsigned long long)(hold * 1000000u / freq),
                (unsigned long long)((t1 - t0) * 1000000u / freq), (unsigned)((6553600u + q / 2u) / q),
                (unsigned long long)(busy - s_c310_busy0), flags,
                psx_mod_read_word(0x800969E8u), (int)psx_mod_read_word(0x800971F8u));
        s_c310_busy0 = busy;
        if ((++s_c310_rows & 63u) == 0) fflush(s_c310_log);   /* ~1 s: a killed test copy loses <= 1 s */
    }
}
