#ifndef PSXRECOMP_PSX_ICACHE_H
#define PSXRECOMP_PSX_ICACHE_H

#include "cpu_state.h"

#ifdef __cplusplus
extern "C" {
#endif

extern uint32_t g_psx_icache_tv[1024];
extern int g_psx_icache_active;
extern int g_ls_replay_active;
void psx_icache_reset(void);
void psx_icache_fetch(CPUState *cpu, uint32_t addr);
void psx_icache_fetch_miss(CPUState *cpu, uint32_t addr);

/* Keep the interpreter's steady-state tag hit inside its translation unit.
 * Misses use the shared slow path, preserving exact cache evolution/timing. */
static inline void psx_icache_fetch_interp(CPUState *cpu, uint32_t addr) {
#ifdef PSX_ENABLE_BLOCK_CYCLES
    if (g_ls_replay_active) return;
    if (g_psx_icache_active < 0) {
        psx_icache_fetch(cpu, addr);
        return;
    }
    if (!g_psx_icache_active) return;
    uint32_t idx = (addr & 0xFFCu) >> 2;
    if (g_psx_icache_tv[idx] == addr) return;
    psx_icache_fetch_miss(cpu, addr);
#else
    (void)cpu;
    (void)addr;
#endif
}

/* C202 (driver_personal, Infrastructure #23): compiled code tests the HIT inline (the out-of-line call per cache line
 * was ~3 % of the emulation thread). Same early returns as psx_icache_fetch_miss; anything else goes there, so the
 * cache evolution and timing are unchanged. PSX_ICACHE_IMPL (psx_icache.c) keeps the real definition. */
#if defined(PSX_ENABLE_BLOCK_CYCLES) && !defined(PSX_OVERLAY_DLL_BUILD) && !defined(PSX_ICACHE_IMPL) &&     (defined(__GNUC__) || defined(__clang__))
static inline __attribute__((always_inline)) void psx_icache_fetch_c202(CPUState *cpu, uint32_t addr) {
    if (__builtin_expect(!g_ls_replay_active && g_psx_icache_active > 0 &&
                         g_psx_icache_tv[(addr & 0xFFCu) >> 2] == addr, 1))
        return;
    psx_icache_fetch_miss(cpu, addr);
}
#define psx_icache_fetch(c, a) psx_icache_fetch_c202((c), (a))
#endif

#ifdef __cplusplus
}
#endif

#endif
