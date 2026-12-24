#ifndef PSX_HOST_C201_H
#define PSX_HOST_C201_H
/* driver_personal C201 (Infrastructure #22): host scheduling + GPU choice + a per-thread time profile.
 * - host_c201_startup(): Windows power-throttling / EcoQoS opt-out for the process and the emulation thread,
 *   emulation thread ABOVE_NORMAL (never realtime), on hybrid CPUs the emulation thread's selected CPU sets =
 *   the most performant core class. Switches: PSX_C201=0 (all off), PSX_C201_ECO=0, PSX_C201_PRIO=0, PSX_C201_PCORE=0.
 * - host_c201_after_renderer(): logs the GPU each backend picked, AC / battery, Windows power mode; publishes
 *   PSX_HOST_SIG (renderer, GPU, AC, power mode, exe) for the plugin's Uncap ceiling memory (C189 / C201).
 * - host profiler (debug command host_prof): exclusive main-thread time per bucket (guest emulation, GPU command
 *   handling incl. the backend's draw / batch work, SPU mixing, present incl. GPU sync / swap / events, pacer
 *   wait), thread / process CPU time, foreground share, P-core share, CPU MHz. Off until host_prof starts it.
 * Host-only (M8 list: nothing of this exists on a PS1). */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* GUEST = guest code + everything not below; GPU = GP0 command handling (incl. the backend's draw / batch work and the
 * software rasterizer); SPU = SPU mixing; HOST = vblank-body host work (debug server, SDL events, input, menus);
 * MODS = per-vblank mod / plugin hooks; REWIND = rewind capture; PRESENT = scanout + backend present (GPU sync, swap);
 * PACE = the wall-clock pacer wait (idle); DEBUG = debug server per-vblank work; EVENTS = SDL event pump. */
/* C205 (Infrastructure #24): DISPRING = the debug server's display ring capture (a VRAM readback per vblank, dev tools),
 * GP0REC = the GP0 history append per command (dev tools); both were inside DEBUG / GPU before. */
enum { HPROF_GUEST = 0, HPROF_GPU = 1, HPROF_SPU = 2, HPROF_PRESENT = 3, HPROF_PACE = 4, HPROF_HOST = 5, HPROF_MODS = 6,
       HPROF_REWIND = 7, HPROF_DEBUG = 8, HPROF_EVENTS = 9, HPROF_DISPRING = 10, HPROF_GP0REC = 11, HPROF_N = 12 };
extern volatile int g_hprof_on;
int  hprof_enter_slow(int bucket);     /* returns a token (>= 0) or -1 when not counted */
void hprof_leave_slow(int token);
#define HPROF_BEGIN(var, b) int var = g_hprof_on ? hprof_enter_slow(b) : -1
#define HPROF_END(var) do { if ((var) >= 0) hprof_leave_slow(var); } while (0)

void host_c201_startup(void);
void host_c201_set_gpu(const char *api, const char *name);
void host_c201_after_renderer(const char *renderer);
/* C202 (Infrastructure #23): cumulative pacer idle time + the wall clock in microseconds (main.cpp). */
void host_c202_pace(uint64_t *pace_us, uint64_t *wall_us);
uint64_t host_c202_ticks(void);          /* C202: performance counter ticks */
void host_c202_add_pace(uint64_t ticks); /* C202: add pacer wait ticks */
/* C202b (Infrastructure #24): CPU time of the emulation thread in microseconds (0 where unknown). The plugin's Uncap
 * ceiling tells a thread that was blocked (window drag / modal loop, focus change, a long wait) from one that was
 * short of CPU: both leave the pacer without idle time. */
uint64_t host_c202_busy(void);
void hprof_vblank_sample(void);
/* C205 item 0 (Infrastructure #24): would-be sync points of a GPU worker thread, always counted (an increment per backend
 * call). A draw / fill / copy / state call = a record the worker would replay; a sync = a main-thread access that would
 * have to wait until the worker drained everything queued before it (counted as 'waiting' only when records were queued
 * since the previous sync). Reported by host_prof as "c205". No behaviour change. */
enum { C205_S_READ = 0,      /* gr_vram_read: GPUREAD / VRAM->CPU pixel, mask check */
       C205_S_XFER_OUT = 1,  /* gr_vram_transfer_out: VRAM->CPU block */
       C205_S_XFER_IN = 2,   /* gr_vram_transfer_in: CPU->VRAM block (a record if staged, a sync otherwise) */
       C205_S_PIXEL = 3,     /* gr_vram_write: single pixel write from the main thread */
       C205_S_DISPLAY = 4,   /* gr_render_display[_hires]: scanout from the software VRAM */
       C205_S_VRAMPTR = 5,   /* gpu_get_vram / _ptr: savestate, rewind, FMV rows, debug, plugin */
       C205_S_N = 6 };
/* C205 item 2: folder for the Vulkan pipeline caches (Beetle library + ours), per machine (not the OneDrive game folder:
 * the blobs are GPU / driver specific). %LOCALAPPDATA%\Driver_Recompiled\vk_cache, PSX_VK_CACHE_DIR overrides,
 * PSX_VK_CACHE=0 = no disk cache (returns 0, out = ""). Creates the folder. */
int host_c205_cache_dir(char *out, int cap);
extern uint32_t g_c205_queued;
extern uint64_t g_c205_records;
void c205_sync_slow(int reason, uint32_t bytes);
#define C205_RECORD() do { g_c205_queued++; g_c205_records++; } while (0)
#define C205_SYNC(r, bytes) c205_sync_slow((r), (bytes))
int  host_prof_json(char *out, int cap, int reset);
/* C205 (Infrastructure #27): helper thread placement (see host_c201.c); kind 0 = GPU worker (P-core, EcoQoS off),
 * kind 1 = low-priority background worker (E-core where present, EcoQoS on). Call from the thread itself. */
void host_c205_thread_setup(int kind, const char *name, char *out, int cap);
/* C205: GPU worker statistics for host_prof (gpu_render.c); 0 when the worker is off. */
int  gr_worker_json(char *out, int cap, unsigned vblanks, int reset);
/* C310 (Infrastructure #104): pacing log (PSX_C310_LOG) + smooth catch-up (PSX_C310_PACE), see host_c201.c.
 * host_c310_wait wraps frame_pacer_wait; host_c310_active() = 1 when either switch is set. */
struct FramePacer;
int  host_c310_active(void);
int  host_c310_headless_pace(void);
void host_c310_wait(struct FramePacer *p, double period_ms);

#ifdef __cplusplus
}
/* scope guard for C++ functions with several returns */
struct C201Scope {
    int t;
    explicit C201Scope(int b) : t(g_hprof_on ? hprof_enter_slow(b) : -1) {}
    ~C201Scope() { if (t >= 0) hprof_leave_slow(t); }
};
#endif
#endif
