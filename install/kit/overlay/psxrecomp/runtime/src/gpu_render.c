/* gpu_render.c — renderer facade / backend dispatch.
 *
 * gpu.c and main.cpp call the gr_* functions; this file forwards each to the
 * selected backend's vtable.  The software rasterizer is the default and the
 * fallback.  The OpenGL backend (gpu_gl_renderer.c) is selected via
 * gr_set_backend(GR_BACKEND_OPENGL) and supplies its table through
 * gl_backend_get(); if that returns NULL (GL unavailable / init failed) we
 * stay on software so a misconfigured [video] renderer never bricks boot.
 *
 * The software backend table points straight at the existing sw_* functions,
 * so the software path is byte-for-byte unchanged. */

#include "gpu_render.h"
#include "host_c201.h"   /* driver_personal C205 item 0: would-be GPU worker records / sync points */
#include "gpu_sw_renderer.h"
#include <stdio.h>
void gpu_c777_mark_all(void);   /* driver_personal C777 (below) */

static const GpuRenderBackend SW_BACKEND = {
    .name                          = "software",
    .init                          = sw_renderer_init,
    .set_scale                     = sw_renderer_set_scale,
    .scale                         = sw_renderer_scale,
    .set_texture_filter            = sw_set_texture_filter,
    .texture_filter                = sw_texture_filter,
    .set_semi_transparency         = sw_set_semi_transparency,
    .set_mask_bits                 = sw_set_mask_bits,
    .set_texture_window            = sw_set_texture_window,
    .set_color_modulation          = sw_set_color_modulation,
    .set_precise_triangle          = sw_set_precise_triangle,
    .set_perspective_triangle      = sw_set_perspective_triangle,
    .fill_rect                     = sw_fill_rect,
    .copy_rect                     = sw_copy_rect,
    .draw_flat_triangle            = sw_draw_flat_triangle,
    .draw_gouraud_triangle         = sw_draw_gouraud_triangle,
    .draw_textured_triangle        = sw_draw_textured_triangle,
    .draw_shaded_textured_triangle = sw_draw_shaded_textured_triangle,
    .draw_flat_rect                = sw_draw_flat_rect,
    .draw_textured_rect            = sw_draw_textured_rect,
    .draw_textured_rect_scaled     = sw_draw_textured_rect_scaled,
    .draw_line                     = sw_draw_line,
    .draw_shaded_line              = sw_draw_shaded_line,
    .render_display                = sw_render_display,
    .render_display_hires          = sw_render_display_hires,
    .vram_write                    = sw_vram_write,
    .vram_read                     = sw_vram_read,
    .vram_transfer_in              = sw_vram_transfer_in,
    .vram_transfer_out             = sw_vram_transfer_out,
    .set_draw_area                 = sw_set_draw_area,
    .get_draw_area                 = sw_get_draw_area,
    .set_draw_offset               = sw_set_draw_offset,
    .wide_configure                = sw_wide_configure,
    .wide_set_target               = sw_wide_set_target,
    .wide_disable_target           = sw_wide_disable_target,
    .wide_clear                    = sw_wide_clear,
    .wide_clear_margins            = sw_wide_clear_margins,
    .render_wide_display           = sw_render_wide_display,
    .wide_dump_full                = sw_wide_dump_full,
};

/* Supplied by gpu_gl_renderer.c; returns NULL until the GL backend is ready. */
extern const GpuRenderBackend *gl_backend_get(void);
/* Supplied by gpu_vk_renderer.c; returns NULL until the Vulkan backend is
 * ready (init succeeded). When Vulkan isn't compiled in it returns NULL. */
extern const GpuRenderBackend *vk_backend_get(void);

static const GpuRenderBackend *g_b         = &SW_BACKEND;
static GrBackend               g_effective = GR_BACKEND_SOFTWARE;

void gr_set_backend(GrBackend backend) {
    if (g_gr_worker_on) gr_worker_stop("backend change");   /* C205 item 1 */
    if (backend == GR_BACKEND_OPENGL) {
        const GpuRenderBackend *gl = gl_backend_get();
        if (gl) {
            g_b = gl;
            g_effective = GR_BACKEND_OPENGL;
            fprintf(stdout, "psxrecomp: renderer = opengl (%s)\n", gl->name);
            return;
        }
        fprintf(stdout, "psxrecomp: renderer = opengl requested but unavailable "
                        "— falling back to software\n");
    } else if (backend == GR_BACKEND_VULKAN) {
        const GpuRenderBackend *vk = vk_backend_get();
        if (vk) {
            g_b = vk;
            g_effective = GR_BACKEND_VULKAN;
            fprintf(stdout, "psxrecomp: renderer = vulkan (%s)\n", vk->name);
            return;
        }
        fprintf(stdout, "psxrecomp: renderer = vulkan requested but unavailable "
                        "— falling back to software\n");
    }
    g_b = &SW_BACKEND;
    g_effective = GR_BACKEND_SOFTWARE;
}

GrBackend gr_backend(void) { return g_effective; }

/* ---- driver_personal C205 item 1 (Infrastructure #27): GPU worker thread -------------------------------------
 * With the software or Vulkan (Beetle) backend (PSX_C205_GPU_WORKER=0: off), every backend call that only CHANGES renderer
 * state (state setters, draws, fills, copies, single-pixel / block writes) becomes a fixed-size record in a
 * single-producer / single-consumer ring; one worker thread replays the records on the real backend in the same
 * order (Beetle: the 1x software shadow raster + the Beetle library calls; software: the rasterizer). The GPU state
 * machine, GPUSTAT, timing, DMA and PGXP stay in gpu.c on the emulation thread. Every main-thread access that READS
 * renderer state (VRAM->CPU, transfer_out, render_display, gpu_get_vram / _ptr, display pixel reads, the start of a
 * CPU->VRAM transfer that writes the VRAM array directly, the Beetle frame end / present) first waits until the
 * worker has executed everything queued before it (a fence). Same calls, same order, same VRAM array: guest-visible
 * state is identical with the worker on or off (determinism rule of the C205 plan).
 * Fence waits spin on the emulation thread (thread CPU time = work, never pacer idle: C202 Uncap rule) and are
 * booked to HPROF_GPU. The worker runs on the P-cores with its own EcoQoS opt-out (host_c205_thread_setup kind 0).
 * Off when: the switch is off, the OpenGL / Vulkan (ours) backends, netplay (checked every vblank), native-wide
 * widescreen (its backdrop stretch reads main-thread state at raster time), a backend change. Off = the direct calls
 * below, unchanged. Host-only (M8 list). */
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#endif

int g_gr_worker_on;          /* records go to the worker */
int g_gr_fence_needed;       /* records published since the last completed fence (main thread only) */

enum { OP_SEMI = 1, OP_MASK, OP_TWIN, OP_COLMOD, OP_PRECISE, OP_PERSP, OP_FILL, OP_COPY, OP_FTRI, OP_GTRI, OP_TTRI,
       OP_STTRI, OP_FRECT, OP_TRECT, OP_TRECTS, OP_LINE, OP_SLINE, OP_VWRITE, OP_XFER_IN, OP_DAREA, OP_DOFF,
       OP_WTARGET, OP_WDISABLE, OP_WCLEAR, OP_WCLEARM, OP_CALL, OP_CALLA };
typedef struct { int32_t op; int32_t a[25]; void *p; } GrRec;

#define WK_CAP 16384u        /* records (~1.8 MB); a heavy Nightmare vblank queues ~1500 */
#if defined(_WIN32)
static GrRec *s_ring;
static _Atomic uint32_t s_head;          /* published by the emulation thread */
static _Atomic uint32_t s_tail;          /* completed by the worker */
static _Atomic int s_sleeping, s_quit;
static uint32_t s_head_local, s_tail_seen;
static HANDLE s_sem, s_thread;
static DWORD s_wk_tid;                   /* a fence on the worker itself would wait for itself: no-op there */
static char s_place[96];
static const char *s_off_why = "off";
/* statistics (host_prof "gpu_worker") */
static uint64_t s_st_records, s_st_fences, s_st_waits, s_st_wait_ticks, s_st_full_ticks, s_st_fulls;
static _Atomic uint64_t s_st_busy_ticks;
static uint64_t s_st_wait_r[C205_S_N + 2];
static uint64_t s_freq;
static uint64_t s_wait_total_ticks;      /* monotonic: all waits on the worker (host_c202_busy) */
/* C202 rule: time the emulation thread waits on the worker is work, not idle. The wait yields after a short spin (a
 * worker sharing the core must run), which thread CPU time would not count: host_c202_busy adds this. */
uint64_t gr_worker_wait_us(void) { return s_freq ? s_wait_total_ticks * 1000000u / s_freq : 0; }

static inline uint64_t wk_now(void) { LARGE_INTEGER q; QueryPerformanceCounter(&q); return (uint64_t)q.QuadPart; }

static void wk_exec(GrRec *r) {
    const int32_t *a = r->a;
    switch (r->op) {
    case OP_SEMI:    g_b->set_semi_transparency(a[0], a[1]); break;
    case OP_MASK:    g_b->set_mask_bits(a[0], a[1]); break;
    case OP_TWIN:    g_b->set_texture_window((uint32_t)a[0]); break;
    case OP_COLMOD:  g_b->set_color_modulation(a[0], a[1], a[2], a[3]); break;
    case OP_PRECISE: g_b->set_precise_triangle(a[0], a[1], a[2], a[3], a[4], a[5], a[6]); break;
    case OP_PERSP: { float q[3]; memcpy(q, &a[1], sizeof q); g_b->set_perspective_triangle(a[0], q[0], q[1], q[2]); break; }
    case OP_FILL:    g_b->fill_rect(a[0], a[1], a[2], a[3], (uint16_t)a[4]); break;
    case OP_COPY:    g_b->copy_rect(a[0], a[1], a[2], a[3], a[4], a[5]); break;
    case OP_FTRI:    g_b->draw_flat_triangle(a[0], a[1], a[2], a[3], a[4], a[5], (uint16_t)a[6]); break;
    case OP_GTRI:    g_b->draw_gouraud_triangle(a[0], a[1], (uint16_t)a[2], a[3], a[4], (uint16_t)a[5],
                                                a[6], a[7], (uint16_t)a[8]); break;
    case OP_TTRI:    g_b->draw_textured_triangle(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10],
                                                 a[11], (uint16_t)a[12], (uint16_t)a[13], (uint16_t)a[14]); break;
    case OP_STTRI:   g_b->draw_shaded_textured_triangle(a[0], a[1], a[2], a[3], (uint32_t)a[4], a[5], a[6], a[7], a[8],
                                                        (uint32_t)a[9], a[10], a[11], a[12], a[13], (uint32_t)a[14],
                                                        (uint16_t)a[15], (uint16_t)a[16], (uint16_t)a[17], a[18]); break;
    case OP_FRECT:   g_b->draw_flat_rect(a[0], a[1], a[2], a[3], (uint16_t)a[4]); break;
    case OP_TRECT:   g_b->draw_textured_rect(a[0], a[1], a[2], a[3], a[4], a[5], (uint16_t)a[6], (uint16_t)a[7],
                                             (uint16_t)a[8]); break;
    case OP_TRECTS:  g_b->draw_textured_rect_scaled(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], (uint16_t)a[8],
                                                    (uint16_t)a[9], (uint16_t)a[10]); break;
    case OP_LINE:    g_b->draw_line(a[0], a[1], a[2], a[3], (uint16_t)a[4]); break;
    case OP_SLINE:   g_b->draw_shaded_line(a[0], a[1], (uint16_t)a[2], a[3], a[4], (uint16_t)a[5]); break;
    case OP_VWRITE:  g_b->vram_write(a[0], a[1], (uint16_t)a[2]); break;
    case OP_XFER_IN: g_b->vram_transfer_in(a[0], a[1], a[2], a[3], (const uint16_t *)r->p); free(r->p); break;
    case OP_DAREA:   g_b->set_draw_area(a[0], a[1], a[2], a[3]); break;
    case OP_DOFF:    g_b->set_draw_offset(a[0], a[1]); break;
    case OP_WTARGET: if (g_b->wide_set_target) g_b->wide_set_target(a[0]); break;
    case OP_WDISABLE: if (g_b->wide_disable_target) g_b->wide_disable_target(); break;
    case OP_WCLEAR:  if (g_b->wide_clear) g_b->wide_clear(a[0], a[1], a[2], (uint16_t)a[3]); break;
    case OP_WCLEARM: if (g_b->wide_clear_margins) g_b->wide_clear_margins(a[0], a[1], a[2], (uint16_t)a[3], a[4]); break;
    case OP_CALL:    ((void (*)(void))r->p)(); break;
    case OP_CALLA:   ((void (*)(const int32_t *))r->p)(a); break;   /* C225 */
    default: break;
    }
}

static DWORD WINAPI wk_main(LPVOID arg) {
    (void)arg;
    s_wk_tid = GetCurrentThreadId();
    host_c205_thread_setup(0, "psx-gpu-worker", s_place, (int)sizeof s_place);
    uint32_t tail = atomic_load(&s_tail);
    for (;;) {
        uint32_t head = atomic_load_explicit(&s_head, memory_order_acquire);
        if (head == tail) {
            for (int spin = 0; spin < 500 && head == tail; spin++) {       /* ~10-25 us: the next record is usually close */
                _mm_pause();
                head = atomic_load_explicit(&s_head, memory_order_acquire);
            }
            if (head == tail) {
                if (atomic_load(&s_quit)) break;
                atomic_store(&s_sleeping, 1);
                head = atomic_load(&s_head);
                if (head != tail || atomic_load(&s_quit)) {
                    if (!atomic_exchange(&s_sleeping, 0))                   /* a producer took the flag: eat its post */
                        WaitForSingleObject(s_sem, INFINITE);
                    continue;
                }
                WaitForSingleObject(s_sem, INFINITE);
                continue;
            }
        }
        uint64_t t0 = wk_now();
        while (tail != head) {
            wk_exec(&s_ring[tail & (WK_CAP - 1u)]);
            tail++;
            atomic_store_explicit(&s_tail, tail, memory_order_release);
        }
        atomic_fetch_add_explicit(&s_st_busy_ticks, wk_now() - t0, memory_order_relaxed);
    }
    return 0;
}

static void wk_spin_until(uint32_t want_free_or_done, int full) {
    /* full = 0: wait until tail == head_local (fence); full = 1: until there is a free slot */
    uint64_t t0 = wk_now();
    unsigned spins = 0;
    for (;;) {
        uint32_t t = atomic_load_explicit(&s_tail, memory_order_acquire);
        s_tail_seen = t;
        if (full ? (s_head_local - t < WK_CAP) : (t == want_free_or_done)) break;
        /* short spin (the worker is usually microseconds away), then yield: on a host where the worker shares this
         * core (laptop, pinned process) a long spin would starve the very thread it waits for */
        if (++spins < 256u) _mm_pause();
        else {
            /* driver_personal C225: Vulkan (ours) presents on the worker. A WSI present / acquire can send a message to
             * the window's thread (layered DXGI presentation): handle sent messages while waiting, or both threads
             * wait on each other. PM_QS_SENDMESSAGE dispatches only cross-thread sent messages (queue untouched). */
            if ((spins & 63u) == 0u) { MSG m; PeekMessageW(&m, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE); }
            if (!SwitchToThread()) Sleep(0);
        }
    }
    uint64_t d = wk_now() - t0;
    if (full) { s_st_full_ticks += d; s_st_fulls++; } else { s_st_wait_ticks += d; s_st_waits++; }
    s_wait_total_ticks += d;
}

static inline GrRec *wk_alloc(int op) {
    if (s_head_local - s_tail_seen >= WK_CAP) {
        s_tail_seen = atomic_load_explicit(&s_tail, memory_order_acquire);
        if (s_head_local - s_tail_seen >= WK_CAP) {
            HPROF_BEGIN(hp, HPROF_GPU);
            wk_spin_until(0, 1);
            HPROF_END(hp);
        }
    }
    GrRec *r = &s_ring[s_head_local & (WK_CAP - 1u)];
    r->op = op;
    return r;
}
static inline void wk_publish(void) {
    s_head_local++;
    s_st_records++;
    g_gr_fence_needed = 1;
    atomic_store(&s_head, s_head_local);
    if (atomic_load(&s_sleeping) && atomic_exchange(&s_sleeping, 0))
        ReleaseSemaphore(s_sem, 1, NULL);
}

void gr_fence_slow(int reason) {
    if (!g_gr_worker_on) { g_gr_fence_needed = 0; return; }
    if (GetCurrentThreadId() == s_wk_tid) return;
    s_st_fences++;
    if (atomic_load_explicit(&s_tail, memory_order_acquire) != s_head_local) {
        HPROF_BEGIN(hp, HPROF_GPU);
        wk_spin_until(s_head_local, 0);
        HPROF_END(hp);
        if (reason >= 0 && reason < C205_S_N + 2) s_st_wait_r[reason]++;
    }
    g_gr_fence_needed = 0;
}

void gr_worker_stop(const char *why) {
    if (!g_gr_worker_on) return;
    gr_fence_slow(-1);
    g_gr_worker_on = 0;
    gpu_c777_mark_all();   /* C777 */
    atomic_store(&s_quit, 1);
    if (atomic_exchange(&s_sleeping, 0)) ReleaseSemaphore(s_sem, 1, NULL);
    ReleaseSemaphore(s_sem, 1, NULL);                     /* a worker about to sleep wakes up and sees quit */
    WaitForSingleObject(s_thread, 5000);
    CloseHandle(s_thread); s_thread = NULL;
    CloseHandle(s_sem); s_sem = NULL;
    s_off_why = why ? why : "stopped";
    fprintf(stdout, "psxrecomp: C205 gpu worker: off (%s)\n", s_off_why);
    fflush(stdout);
}
static void wk_atexit(void) { gr_worker_stop("exit"); }

extern int vkbeetle_active(void);
extern int psx_netplay_active(void);
static int s_force_on;      /* debug command c205_worker on=1 (parity runner) */
void gr_worker_start(void) {
    const char *e = getenv("PSX_C205_GPU_WORKER");
    if (g_gr_worker_on) return;
    if (!s_force_on && e && e[0] == '0') { s_off_why = "off (PSX_C205_GPU_WORKER=0)"; return; }
    int beetle = g_effective == GR_BACKEND_VULKAN && vkbeetle_active();
    /* driver_personal C225 (Infrastructure #56): Vulkan (ours) records its command buffers on the worker too
     * (PSX_C225_VK_WORKER; the renderer's main-thread entry points fence first). */
    extern int c225_vk_worker_wanted(void);
    int ours = g_effective == GR_BACKEND_VULKAN && !beetle && c225_vk_worker_wanted();
    if (g_effective != GR_BACKEND_SOFTWARE && !beetle && !ours) {
        s_off_why = "off (renderer is OpenGL / Vulkan ours)";
        fprintf(stdout, "psxrecomp: C205 gpu worker: %s\n", s_off_why);
        return;
    }
    if (psx_netplay_active()) { s_off_why = "off (netplay)"; fprintf(stdout, "psxrecomp: C205 gpu worker: %s\n", s_off_why); return; }
    {
        DWORD_PTR pm = 0, sm = 0; int n = 0;
        if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm)) for (; pm; pm &= pm - 1) n++;
        if (n == 1) { s_off_why = "off (one CPU core)"; fprintf(stdout, "psxrecomp: C205 gpu worker: %s\n", s_off_why); return; }
    }
    if (!s_ring) s_ring = (GrRec *)calloc(WK_CAP, sizeof(GrRec));
    s_sem = CreateSemaphoreA(NULL, 0, 0x7fffffff, NULL);
    if (!s_ring || !s_sem) { s_off_why = "off (no memory)"; return; }
    QueryPerformanceFrequency((LARGE_INTEGER *)&s_freq);
    atomic_store(&s_quit, 0); atomic_store(&s_sleeping, 0);
    s_head_local = s_tail_seen = 0;
    atomic_store(&s_head, 0); atomic_store(&s_tail, 0);
    s_thread = CreateThread(NULL, 0, wk_main, NULL, 0, NULL);
    if (!s_thread) { CloseHandle(s_sem); s_sem = NULL; s_off_why = "off (thread failed)"; return; }
    g_gr_worker_on = 1;
    gpu_c777_mark_all();   /* C777: VRAM copies taken while the worker was off are re-read */
    static int reg;
    if (!reg) { reg = 1; atexit(wk_atexit); }
    for (int i = 0; i < 200 && !s_place[0]; i++) Sleep(1);
    fprintf(stdout, "psxrecomp: C205 gpu worker: on (renderer %s; %s)\n", beetle ? "vulkan-beetle" : ours ? "vulkan-ours" : "software",
            s_place[0] ? s_place : "?");
    fflush(stdout);
}
int gr_worker_set(int on) {          /* debug server: switch at a vblank; returns the new state */
    if (on) { s_force_on = 1; gr_worker_start(); s_force_on = 0; }
    else gr_worker_stop("debug command");
    return g_gr_worker_on;
}
void gr_worker_vblank(void) {
    if (g_gr_worker_on && psx_netplay_active()) gr_worker_stop("netplay");
}
int gr_worker_json(char *out, int cap, unsigned vb, int reset) {
    if (reset) {
        s_st_records = s_st_fences = s_st_waits = s_st_wait_ticks = s_st_full_ticks = s_st_fulls = 0;
        atomic_store(&s_st_busy_ticks, 0);
        memset(s_st_wait_r, 0, sizeof s_st_wait_r);
        return 0;
    }
    if (cap <= 0) return 0;
    double v = vb ? (double)vb : 1.0, f = s_freq ? (double)s_freq / 1000.0 : 1.0;
    int n = snprintf(out, cap, "\"gpu_worker\":{\"on\":%d,\"state\":\"%s\",\"place\":\"%s\",\"records_vb\":%.1f,"
                     "\"fences_vb\":%.2f,\"waits_vb\":%.2f,\"wait_ms\":%.1f,\"full_ms\":%.1f,\"fulls\":%llu,\"busy_ms\":%.1f,"
                     "\"wait_by\":[%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu]}",
                     g_gr_worker_on, g_gr_worker_on ? "on" : s_off_why, s_place, (double)s_st_records / v,
                     (double)s_st_fences / v, (double)s_st_waits / v, (double)s_st_wait_ticks / f,
                     (double)s_st_full_ticks / f, (unsigned long long)s_st_fulls,
                     (double)atomic_load(&s_st_busy_ticks) / f,
                     (unsigned long long)s_st_wait_r[0], (unsigned long long)s_st_wait_r[1], (unsigned long long)s_st_wait_r[2],
                     (unsigned long long)s_st_wait_r[3], (unsigned long long)s_st_wait_r[4], (unsigned long long)s_st_wait_r[5],
                     (unsigned long long)s_st_wait_r[6], (unsigned long long)s_st_wait_r[7]);
    return n < cap ? n : cap - 1;
}
#define WK(op_, ...) do { GrRec *r_ = wk_alloc(op_); int32_t v_[] = { __VA_ARGS__ }; \
                          memcpy(r_->a, v_, sizeof v_); wk_publish(); } while (0)
#define WK0(op_) do { (void)wk_alloc(op_); wk_publish(); } while (0)
#else   /* !_WIN32: no worker */
void gr_fence_slow(int reason) { (void)reason; g_gr_fence_needed = 0; }
void gr_worker_stop(const char *why) { (void)why; }
void gr_worker_start(void) {}
void gr_worker_vblank(void) {}
int gr_worker_set(int on) { (void)on; return 0; }
uint64_t gr_worker_wait_us(void) { return 0; }
int gr_worker_json(char *out, int cap, unsigned vb, int reset) { (void)out; (void)cap; (void)vb; (void)reset; return 0; }
#define WK(op_, ...) do { } while (0)
#define WK0(op_) do { } while (0)
#endif
#define FENCE(r) do { if (g_gr_fence_needed) gr_fence_slow(r); } while (0)

/* driver_personal C225: run fn(args) on the GPU worker in stream order (no wait). 1 = queued; 0 = worker off or called
 * on the worker itself (the caller runs it inline). */
int gr_call_args(void (*fn)(const int32_t *a), const int32_t *a, int n) {
#ifdef _WIN32
    if (!g_gr_worker_on || GetCurrentThreadId() == s_wk_tid || n < 0 || n > 25) return 0;
    GrRec *r = wk_alloc(OP_CALLA);
    for (int i = 0; i < n; i++) r->a[i] = a[i];
    r->p = (void *)fn;
    wk_publish();
    return 1;
#else
    (void)fn; (void)a; (void)n; return 0;
#endif
}
int gr_on_worker(void) {
#ifdef _WIN32
    return g_gr_worker_on && GetCurrentThreadId() == s_wk_tid;
#else
    return 0;
#endif
}
/* Run fn on the thread that drives the backend, in stream order (gpu_vk_beetle.c: the GP0(01) CLUT cache clear). */
void gr_call(void (*fn)(void)) {
#ifdef _WIN32
    if (g_gr_worker_on) { GrRec *r = wk_alloc(OP_CALL); r->p = (void *)fn; wk_publish(); return; }
#endif
    fn();
}

/* driver_personal C777 (Infrastructure #297, optimisation; user 03.12. 'reduce the minimum requirements'): plugin VRAM reads
 * without a GPU-worker fence every frame. In the Driver 2 cities on Vulkan the emulation thread waited for the worker every
 * vblank (Chicago 2x: about 2.4 of 7.2 ms work per vblank, a simulated weak PC at 81-89 % speed) because plugins took the
 * VRAM pointer (gpu_get_vram_ptr = a C205 fence: everything queued must be drawn first) only to look at a few small rects:
 * C553's BIGSKY picture + CLUT (c273_vblank, every vblank), C373's font CLUT row (every in-game VSync), spc_slot_upload's
 * check. PSX_C777=1 (default OFF): gpu_c777_rect(x, y, w, h) returns a host copy of the rect that equals what a fenced read
 * would see now, and fences + re-reads only when a VRAM write that may touch it was ISSUED since the copy. Every write is
 * issued here on the emulation thread before the worker runs it: fills / copies / CPU->VRAM blocks / single pixels by their
 * rect, draws by the draw area they are clipped to (C777_DRAW: the slots meeting the current area), gr_init / worker start /
 * stop / gpu_get_vram_ptr (its callers may write through it) mark everything. A CPU->VRAM transfer still being written by
 * the guest keeps the rect dirty. Off, or the worker off (OpenGL, netplay, native-wide): NULL -> the caller's old fenced
 * read. Guest-visible state and pictures are unchanged (same bytes, same decisions); host-only (no PS1 path involved: on a
 * PS1 these are host-side plugin checks; see the host-only table). */
#define C777_N 64
#define C777_MAXPX (64 * 256)
uint64_t g_c777_dirty = ~0ull, g_c777_da_hit;   /* bit i: slot i may be stale; slots meeting the draw area */
#define C777_DRAW() (g_c777_dirty |= g_c777_da_hit)
typedef struct { int x, y, w, h; uint32_t age; uint16_t *buf; } C777Slot;
static C777Slot s_c777[C777_N];
static int s_c777_used, s_c777_da[4] = { 0, 0, 1023, 511 };
static uint32_t s_c777_tick;
uint64_t g_c777_st_hits, g_c777_st_reads;
static int c777_on(void) { static int v = -1; if (v < 0) { const char *e = getenv("PSX_C777"); v = e && e[0] == '1'; } return v; }
static int c777_meets(const C777Slot *s, int x1, int y1, int x2, int y2) {   /* inclusive rects */
    return s->buf && s->x <= x2 && x1 <= s->x + s->w - 1 && s->y <= y2 && y1 <= s->y + s->h - 1;
}
void gpu_c777_mark_all(void) { g_c777_dirty = ~0ull; }
int gpu_c777_active(void) { return c777_on() && g_gr_worker_on; }   /* 1 = gpu_c777_rect answers */
void gpu_c777_mark(int x, int y, int w, int h) {   /* a VRAM write to this rect was issued */
    if (!s_c777_used || w <= 0 || h <= 0) return;
    if (x < 0 || y < 0 || x + w > 1024 || y + h > 512) { g_c777_dirty = ~0ull; return; }   /* wraps: everything */
    for (int i = 0; i < C777_N; i++) if (c777_meets(&s_c777[i], x, y, x + w - 1, y + h - 1)) g_c777_dirty |= 1ull << i;
}
static void c777_da_update(void) {   /* one pixel of margin around the draw area (clip rounding) */
    uint64_t m = 0;
    for (int i = 0; i < C777_N; i++)
        if (c777_meets(&s_c777[i], s_c777_da[0] - 1, s_c777_da[1] - 1, s_c777_da[2] + 1, s_c777_da[3] + 1)) m |= 1ull << i;
    g_c777_da_hit = m;
}
const uint16_t *gpu_c777_rect(int x, int y, int w, int h) {
    extern const uint16_t *gpu_vram_raw_nosync(void);
    extern int gpu_c777_xfer_open(void);
    if (!c777_on()) return NULL;
    if (!g_gr_worker_on) { g_c777_dirty = ~0ull; return NULL; }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 1024 || y + h > 512 || w * h > C777_MAXPX) return NULL;
    int k = -1;
    for (int i = 0; i < C777_N && k < 0; i++)
        if (s_c777[i].buf && s_c777[i].x == x && s_c777[i].y == y && s_c777[i].w == w && s_c777[i].h == h) k = i;
    if (k < 0) {                                       /* a new rect: a free slot, else the least recently used */
        k = 0;
        for (int i = 0; i < C777_N; i++) {
            if (!s_c777[i].buf) { k = i; break; }
            if (s_c777[i].age < s_c777[k].age) k = i;
        }
        uint16_t *b = (uint16_t *)realloc(s_c777[k].buf, (size_t)w * (size_t)h * sizeof(uint16_t));
        if (!b) return NULL;
        s_c777[k].buf = b; s_c777[k].x = x; s_c777[k].y = y; s_c777[k].w = w; s_c777[k].h = h;
        g_c777_dirty |= 1ull << k;
        s_c777_used = 1;
        c777_da_update();
    }
    C777Slot *s = &s_c777[k];
    s->age = ++s_c777_tick;
    if (g_c777_dirty & (1ull << k)) {
        C205_SYNC(C205_S_VRAMPTR, 0u); FENCE(C205_S_VRAMPTR);   /* = gpu_get_vram_ptr's fence, only now */
        const uint16_t *v = gpu_vram_raw_nosync();
        for (int r = 0; r < h; r++) memcpy(s->buf + (size_t)r * (size_t)w, v + (size_t)(y + r) * 1024u + (size_t)x, (size_t)w * 2u);
        if (!gpu_c777_xfer_open()) g_c777_dirty &= ~(1ull << k);   /* a transfer still being written stays dirty */
        g_c777_st_reads++;
    } else g_c777_st_hits++;
    return s->buf;
}

/* ---- Dispatch wrappers (one line each; forward to the active backend; worker: a record) ---- */
void gr_init(uint16_t *vram)                         { FENCE(-1); gpu_c777_mark_all(); g_b->init(vram); }
void gr_set_scale(int scale)                         { FENCE(-1); g_b->set_scale(scale); }
int  gr_scale(void)                                  { return g_b->scale(); }   /* changes only in fenced calls */
void gr_set_texture_filter(int bilinear)             { FENCE(-1); g_b->set_texture_filter(bilinear); }
int  gr_texture_filter(void)                         { return g_b->texture_filter(); }
void gr_set_semi_transparency(int e, int m) {
    if (g_gr_worker_on) { WK(OP_SEMI, e, m); return; }
    g_b->set_semi_transparency(e, m);
}
void gr_set_mask_bits(int s, int c) {
    if (g_gr_worker_on) { WK(OP_MASK, s, c); return; }
    g_b->set_mask_bits(s, c);
}
void gr_set_texture_window(uint32_t raw) {
    if (g_gr_worker_on) { WK(OP_TWIN, (int32_t)raw); return; }
    g_b->set_texture_window(raw);
}
void gr_set_color_modulation(int r, int g, int b, int raw) {
    if (g_gr_worker_on) { WK(OP_COLMOD, r, g, b, raw); return; }
    g_b->set_color_modulation(r, g, b, raw);
}
void gr_set_precise_triangle(int enabled, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                             int32_t x2, int32_t y2) {
    if (!g_b->set_precise_triangle) return;
    if (g_gr_worker_on) { WK(OP_PRECISE, enabled, x0, y0, x1, y1, x2, y2); return; }
    g_b->set_precise_triangle(enabled, x0, y0, x1, y1, x2, y2);
}
void gr_set_perspective_triangle(int enabled, float q0, float q1, float q2) {
    if (!g_b->set_perspective_triangle) return;
#ifdef _WIN32
    if (g_gr_worker_on) {
        GrRec *r = wk_alloc(OP_PERSP); float q[3] = { q0, q1, q2 };
        r->a[0] = enabled; memcpy(&r->a[1], q, sizeof q); wk_publish(); return;
    }
#endif
    g_b->set_perspective_triangle(enabled, q0, q1, q2);
}
void gr_fill_rect(int x, int y, int w, int h, uint16_t c)  {
    C205_RECORD();
    gpu_c777_mark(x, y, w, h);   /* C777 */
    if (g_gr_worker_on) { WK(OP_FILL, x, y, w, h, c); return; }
    g_b->fill_rect(x, y, w, h, c);
}
void gr_copy_rect(int sx, int sy, int dx, int dy, int w, int h) {
    C205_RECORD();
    gpu_c777_mark(dx, dy, w, h);   /* C777 */
    if (g_gr_worker_on) { WK(OP_COPY, sx, sy, dx, dy, w, h); return; }
    g_b->copy_rect(sx, sy, dx, dy, w, h);
}
void gr_draw_flat_triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_FTRI, x0, y0, x1, y1, x2, y2, c); return; }
    g_b->draw_flat_triangle(x0, y0, x1, y1, x2, y2, c);
}
void gr_draw_gouraud_triangle(int x0, int y0, uint16_t c0, int x1, int y1, uint16_t c1,
                              int x2, int y2, uint16_t c2) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_GTRI, x0, y0, c0, x1, y1, c1, x2, y2, c2); return; }
    g_b->draw_gouraud_triangle(x0, y0, c0, x1, y1, c1, x2, y2, c2);
}
void gr_draw_textured_triangle(int x0, int y0, int u0, int v0, int x1, int y1, int u1, int v1,
                               int x2, int y2, int u2, int v2,
                               uint16_t clut_x, uint16_t clut_y, uint16_t texpage) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_TTRI, x0, y0, u0, v0, x1, y1, u1, v1, x2, y2, u2, v2, clut_x, clut_y, texpage); return; }
    g_b->draw_textured_triangle(x0, y0, u0, v0, x1, y1, u1, v1, x2, y2, u2, v2,
                                clut_x, clut_y, texpage);
}
void gr_draw_shaded_textured_triangle(int x0, int y0, int u0, int v0, uint32_t c0,
                                      int x1, int y1, int u1, int v1, uint32_t c1,
                                      int x2, int y2, int u2, int v2, uint32_t c2,
                                      uint16_t clut_x, uint16_t clut_y,
                                      uint16_t texpage, int raw) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) {
        WK(OP_STTRI, x0, y0, u0, v0, (int32_t)c0, x1, y1, u1, v1, (int32_t)c1, x2, y2, u2, v2, (int32_t)c2,
           clut_x, clut_y, texpage, raw);
        return;
    }
    g_b->draw_shaded_textured_triangle(x0, y0, u0, v0, c0, x1, y1, u1, v1, c1,
                                       x2, y2, u2, v2, c2, clut_x, clut_y, texpage, raw);
}
void gr_draw_flat_rect(int x, int y, int w, int h, uint16_t c) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_FRECT, x, y, w, h, c); return; }
    g_b->draw_flat_rect(x, y, w, h, c);
}
void gr_draw_textured_rect(int x, int y, int w, int h, int u, int v,
                           uint16_t clut_x, uint16_t clut_y, uint16_t texpage) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_TRECT, x, y, w, h, u, v, clut_x, clut_y, texpage); return; }
    g_b->draw_textured_rect(x, y, w, h, u, v, clut_x, clut_y, texpage);
}
void gr_draw_textured_rect_scaled(int x, int y, int w, int h, int u0, int v0, int u1, int v1,
                                  uint16_t clut_x, uint16_t clut_y, uint16_t texpage) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_TRECTS, x, y, w, h, u0, v0, u1, v1, clut_x, clut_y, texpage); return; }
    g_b->draw_textured_rect_scaled(x, y, w, h, u0, v0, u1, v1, clut_x, clut_y, texpage);
}
void gr_draw_line(int x0, int y0, int x1, int y1, uint16_t c) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_LINE, x0, y0, x1, y1, c); return; }
    g_b->draw_line(x0, y0, x1, y1, c);
}
void gr_draw_shaded_line(int x0, int y0, uint16_t c0, int x1, int y1, uint16_t c1) {
    C205_RECORD();
    C777_DRAW();
    if (g_gr_worker_on) { WK(OP_SLINE, x0, y0, c0, x1, y1, c1); return; }
    g_b->draw_shaded_line(x0, y0, c0, x1, y1, c1);
}
int gr_render_display(uint32_t *o, int p, int dx, int dy, int dw, int dh) {
    C205_SYNC(C205_S_DISPLAY, 0u); FENCE(C205_S_DISPLAY); return g_b->render_display(o, p, dx, dy, dw, dh);
}
int gr_render_display_hires(uint32_t *o, int p, int dx, int dy, int dw, int dh) {
    C205_SYNC(C205_S_DISPLAY, 0u); FENCE(C205_S_DISPLAY); return g_b->render_display_hires(o, p, dx, dy, dw, dh);
}
void gr_vram_write(int x, int y, uint16_t pixel) {
    C205_SYNC(C205_S_PIXEL, 2u);
    gpu_c777_mark(x, y, 1, 1);   /* C777 */
    if (g_gr_worker_on) { WK(OP_VWRITE, x, y, pixel); return; }
    g_b->vram_write(x, y, pixel);
}
uint16_t gr_vram_read(int x, int y)                  { C205_SYNC(C205_S_READ, 2u); FENCE(C205_S_READ); return g_b->vram_read(x, y); }
void gr_vram_transfer_in(int x, int y, int w, int h, const uint16_t *d)  {
    C205_SYNC(C205_S_XFER_IN, (uint32_t)(w > 0 && h > 0 ? w * h * 2 : 0));
    gpu_c777_mark(x, y, w, h);   /* C777 */
#ifdef _WIN32
    if (g_gr_worker_on && w > 0 && h > 0) {
        size_t bytes = (size_t)w * (size_t)h * sizeof(uint16_t);
        uint16_t *copy = (uint16_t *)malloc(bytes);
        if (copy) {
            memcpy(copy, d, bytes);
            GrRec *r = wk_alloc(OP_XFER_IN);
            r->a[0] = x; r->a[1] = y; r->a[2] = w; r->a[3] = h; r->p = copy;
            wk_publish();
            return;
        }
        FENCE(C205_S_XFER_IN);                      /* no memory: run it here after the queue */
    }
#endif
    g_b->vram_transfer_in(x, y, w, h, d);
}
void gr_vram_transfer_out(int x, int y, int w, int h, uint16_t *d)       {
    C205_SYNC(C205_S_XFER_OUT, (uint32_t)(w > 0 && h > 0 ? w * h * 2 : 0)); FENCE(C205_S_XFER_OUT);
    g_b->vram_transfer_out(x, y, w, h, d); }
void gr_set_draw_area(int x1, int y1, int x2, int y2) {
    s_c777_da[0] = x1; s_c777_da[1] = y1; s_c777_da[2] = x2; s_c777_da[3] = y2;   /* C777: draws are clipped to it */
    if (s_c777_used) c777_da_update();
    if (g_gr_worker_on) { WK(OP_DAREA, x1, y1, x2, y2); return; }
    g_b->set_draw_area(x1, y1, x2, y2);
}
void gr_get_draw_area(int *x1, int *y1, int *x2, int *y2) { FENCE(-1); g_b->get_draw_area(x1, y1, x2, y2); }
void gr_set_draw_offset(int x, int y) {
    if (g_gr_worker_on) { WK(OP_DOFF, x, y); return; }
    g_b->set_draw_offset(x, y);
}

/* Native-wide compositor — present only on backends that supply it. */
int  gr_wide_supported(void) { return g_b->render_wide_display != 0; }
void gr_wide_configure(int wide_w, int offset) {
    if (wide_w > 0 && g_gr_worker_on) gr_worker_stop("native-wide widescreen");
    if (g_b->wide_configure) g_b->wide_configure(wide_w, offset);
}
void gr_wide_set_target(int base_x) {
    if (!g_b->wide_set_target) return;
    if (g_gr_worker_on) { WK(OP_WTARGET, base_x); return; }
    g_b->wide_set_target(base_x);
}
void gr_wide_disable_target(void) {
    if (!g_b->wide_disable_target) return;
    if (g_gr_worker_on) { WK0(OP_WDISABLE); return; }
    g_b->wide_disable_target();
}
void gr_wide_clear(int base_x, int y, int h, uint16_t color) {
    if (!g_b->wide_clear) return;
    gpu_c777_mark_all();   /* C777 */
    if (g_gr_worker_on) { WK(OP_WCLEAR, base_x, y, h, color); return; }
    g_b->wide_clear(base_x, y, h, color);
}
void gr_wide_clear_margins(int base_x, int y, int h, uint16_t color, int sides) {
    if (!g_b->wide_clear_margins) return;
    gpu_c777_mark_all();   /* C777 */
    if (g_gr_worker_on) { WK(OP_WCLEARM, base_x, y, h, color, sides); return; }
    g_b->wide_clear_margins(base_x, y, h, color, sides);
}
int gr_render_wide_display(uint32_t *out, int pitch, int base_x,
                           int disp_y, int disp_h) {
    FENCE(C205_S_DISPLAY);
    if (g_b->render_wide_display)
        return g_b->render_wide_display(out, pitch, base_x, disp_y, disp_h);
    return 0;
}
int gr_wide_dump_full(uint32_t *out, int cap_pixels, int *ow, int *oh, int base_x) {
    FENCE(-1);
    if (g_b->wide_dump_full)
        return g_b->wide_dump_full(out, cap_pixels, ow, oh, base_x);
    return 0;
}
