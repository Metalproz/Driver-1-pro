/* driver_personal C763 (Infrastructure #405, 23.12.): the start settings of a NEW player by how strong the PC is.
 * User 02.12. / 03.12.: full experience by PC profile, Max Quality on strong PCs, Vulkan on good PCs, weak PCs Vulkan at 1x.
 * CHI_C763=1 (default OFF). Used only by main.cpp c711_first_run_settings (installed copy that has no settings.toml yet),
 * so an existing player's settings are never read or changed. The profile name goes into driver1pro_profile.txt next to
 * settings.toml; install/backend.py (c763_mods) turns the profile's Mods options on at the game's first build.
 * Host-only (M8: PC settings; no guest code or data). */
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

struct C763Pc {
    int      vk = 0;            /* usable Vulkan device */
    int      discrete = 0;      /* ... which is a graphics card of its own (not built into the processor) */
    unsigned vram_mb = 0;       /* its largest device-local heap */
    int      cores = 0;         /* real cores (not threads) */
    int      avx2 = 0;          /* Intel since 2013, AMD since 2015: age mark of the processor, nothing uses AVX2 */
    unsigned ram_mb = 0;        /* installed memory */
    std::string gpu;
};
enum { C763_LIGHT = 0, C763_NORMAL = 1, C763_FULL = 2 };
static inline const char* c763_name(int p) { return p == C763_FULL ? "full" : p == C763_NORMAL ? "normal" : "light"; }

/* FULL   = own graphics card with 6 GB or more, 6 real cores, 16 GB memory
 * NORMAL = own graphics card with 4 GB or more + 4 cores, or graphics in the processor + 6 cores; 8 GB memory
 * LIGHT  = everything else, and every PC without usable Vulkan
 * The limits sit a little under the round numbers: cards and firmware keep some memory for themselves. */
static inline int c763_pick(const C763Pc& p) {
    if (!p.vk || !p.avx2 || p.cores < 4 || p.ram_mb < 7500) return C763_LIGHT;
    if (p.discrete && p.vram_mb >= 5500 && p.cores >= 6 && p.ram_mb >= 15000) return C763_FULL;
    if (p.discrete && p.vram_mb >= 3500) return C763_NORMAL;
    return p.cores >= 6 ? C763_NORMAL : C763_LIGHT;
}
static inline int c763_scale(int profile) { return profile == C763_FULL ? 4 : profile == C763_NORMAL ? 2 : 1; }

static inline bool c763_on() { const char* e = std::getenv("CHI_C763"); return e && e[0] == '1'; }

/* processor + memory of this PC (the Vulkan part comes from vk_renderer_probe_gpu) */
static inline void c763_host(C763Pc& p) {
#if defined(__x86_64__) || defined(__i386__)
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (__get_cpuid_count(7, 0, &a, &b, &c, &d)) p.avx2 = (b >> 5) & 1;
#endif
#if defined(_WIN32)
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    std::vector<unsigned char> buf(len);
    if (len && GetLogicalProcessorInformationEx(RelationProcessorCore,
                   reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len))
        for (DWORD o = 0; o < len;) {
            const auto* r = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + o);
            if (!r->Size) break;
            ++p.cores;
            o += r->Size;
        }
    ULONGLONG kb = 0;
    if (GetPhysicallyInstalledSystemMemory(&kb)) p.ram_mb = (unsigned)(kb / 1024);
    if (!p.ram_mb) {
        MEMORYSTATUSEX ms;
        ms.dwLength = sizeof ms;
        if (GlobalMemoryStatusEx(&ms)) p.ram_mb = (unsigned)(ms.ullTotalPhys / (1024 * 1024)) + 512;
    }
#endif
}
/* test aid: CHI_C763_TEST_PC="vk,discrete,vram_mb,cores,avx2,ram_mb" = pretend to be that PC (never shipped) */
static inline bool c763_test_pc(C763Pc& p) {
    const char* t = std::getenv("CHI_C763_TEST_PC");
    if (!t || !t[0]) return false;
    C763Pc q;
    if (std::sscanf(t, "%d,%d,%u,%d,%d,%u", &q.vk, &q.discrete, &q.vram_mb, &q.cores, &q.avx2, &q.ram_mb) != 6) return false;
    q.gpu = "test PC";
    p = q;
    return true;
}
