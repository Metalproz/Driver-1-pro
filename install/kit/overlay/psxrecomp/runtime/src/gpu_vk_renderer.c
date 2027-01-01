/* gpu_vk_renderer.c — hardware Vulkan renderer backend.  See gpu_vk_renderer.h.
 *
 * GPU-authoritative VRAM (mirrors the GL backend's model): the canonical copy of
 * VRAM is a Vulkan image (s_vram_img, RGBA8, 1024*S x 512*S).  A CPU mirror is
 * kept only for readback (screenshots / debug server / 24-bit FMV present) and
 * is synced lazily.  Present blits the displayed region straight from the VRAM
 * image to the swapchain — no per-frame readback.
 *
 * Vulkan is loaded entirely at runtime (SDL_Vulkan_LoadLibrary +
 * vkGetInstanceProcAddr), so the exe never link-depends on vulkan-1 and falls
 * back to software when no ICD is present.
 *
 * BUILD STATUS: instance/device/swapchain + VRAM image + fills + CPU<->VRAM
 * transfers + present are implemented; geometry pipelines (triangles/rects/
 * lines), texturing/CLUT, mask-bit, semi-transparency, SSAA and the native-wide
 * compositor are added in later phases — those vtable entries currently abort
 * via psx_fatal_halt rather than silently no-op (no stubs).
 */

#include "gpu.h"
#include "gpu_render.h"
#include "gpu_vk_renderer.h"
#include "gpu_sw_renderer.h"
#include "host_osd.h"
#include "psx_savestate_menu.h"
#include "psx_rewind.h"
#include "crash_trace.h"
#include "gpu_vk_upload.h"
#include "host_c201.h"   /* C225: C205_S_N fence reason */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdatomic.h>

#if !defined(PSX_HAVE_VULKAN)
/* Vulkan SDK headers/glslc were not found at configure time: compile an inert
 * backend so the runtime still builds and simply falls back to software. */
int  vk_renderer_init_context(struct SDL_Window *win) { (void)win; return 0; }
void vk_renderer_shutdown(void) {}
int  vk_renderer_present_vram(int a,int b,int c,int d,int e,int f){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return 0;}
int  vk_renderer_present_wide(int a,int b,int c,int d){(void)a;(void)b;(void)c;(void)d;return 0;}
void vk_renderer_present_cpu(const uint32_t*p,int w,int h,int l,int f){(void)p;(void)w;(void)h;(void)l;(void)f;}
void vk_renderer_present_blank(void){}
void vk_renderer_sync_cpu(void){}
int  vk_renderer_async_ring_on(void){return 0;}   /* driver_personal C205 item 6 */
int  vk_renderer_async_vram_kick(uint32_t t){(void)t;return 0;}
int  vk_renderer_async_vram_poll(int w,uint32_t*t,uint16_t*o){(void)w;(void)t;(void)o;return 0;}
void vk_renderer_restage_vram_after_savestate(void){}
void vk_renderer_set_present_mode(int m){(void)m;}
int  vk_renderer_can_present_shot(void){return 0;}   /* driver_personal C198 */
int  vk_renderer_probe(void){return 0;}
int  vk_renderer_probe_gpu(int*d,unsigned*v,char*n,unsigned c){if(d)*d=0;if(v)*v=0;if(n&&c)n[0]=0;return 0;}   /* C763 */
void vkbeetle_request(int on,int s){(void)on;(void)s;}   /* driver_personal C198: no Beetle variant */
int  vkbeetle_requested(void){return 0;}
int  vkbeetle_active(void){return 0;}
int  vk_perf_json(char *out,int cap,int count){(void)count; return cap>2?snprintf(out,cap,"[]"):0;}
const GpuRenderBackend *vk_backend_get(void) { return 0; }
int  vk_renderer_async_present_on(void) { return 0; }   /* C225 */
int  c225_vk_worker_wanted(void) { return 0; }
void vk_renderer_c598_request(int m) { (void)m; }   /* driver_personal C598 (#200) */
int  vk_renderer_c598_mode(void) { return 0; }
int  vk_renderer_c647_shadow_auth(void) { return 0; }   /* driver_personal C647 (#211) */

#else  /* PSX_HAVE_VULKAN */

#include "psx_sdl.h"
#if defined(PSX_SDL3)
#include <SDL3/SDL_vulkan.h>
#else
#include <SDL_vulkan.h>
#endif
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "gpu_vk_beetle.h"   /* driver_personal C198: 'Vulkan (Beetle)' variant */
#if !defined(PSX_HAVE_VK_BEETLE)
void vkbeetle_request(int on, int s) { (void)on; (void)s; }
int  vkbeetle_requested(void) { return 0; }
int  vkbeetle_active(void) { return 0; }
#define BEETLE_ON 0
#else
static int s_beetle_on;      /* the library made our device and its renderer is up */
#define BEETLE_ON s_beetle_on
#endif
#include "gpu_hires.h"       /* C334 (driver_personal #106): full-size texture index image */
static void aa_free_all(void);   /* driver_personal C598 (#200): edge smoothing, see aa_ready */
#include "vk_shaders_spv.h"   /* generated: spv_geo_vert/frag, spv_geo_tex_vert/frag,
                               *            spv_pack_comp, spv_blit_vert/frag */

#define VRAM_W 1024
#define VRAM_H 512

/* ---- dynamic loader ---------------------------------------------------- */
/* vkGetInstanceProcAddr comes from SDL; everything else is loaded through it
 * (global/instance scope) or vkGetDeviceProcAddr (device scope). */
static PFN_vkGetInstanceProcAddr p_vkGetInstanceProcAddr;
static PFN_vkGetDeviceProcAddr   p_vkGetDeviceProcAddr;

#define VK_GLOBAL_FUNCS(X) \
    X(vkCreateInstance) \
    X(vkEnumerateInstanceExtensionProperties) \
    X(vkEnumerateInstanceLayerProperties)

#define VK_INSTANCE_FUNCS(X) \
    X(vkDestroyInstance) \
    X(vkEnumeratePhysicalDevices) \
    X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceFormatProperties) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR) \
    X(vkCreateDevice) \
    X(vkDestroySurfaceKHR)

#define VK_DEVICE_FUNCS(X) \
    X(vkDestroyDevice) \
    X(vkGetDeviceQueue) \
    X(vkDeviceWaitIdle) \
    X(vkQueueWaitIdle) \
    X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) \
    X(vkGetSwapchainImagesKHR) \
    X(vkAcquireNextImageKHR) \
    X(vkQueuePresentKHR) \
    X(vkCreateImageView) \
    X(vkDestroyImageView) \
    X(vkCreateImage) \
    X(vkDestroyImage) \
    X(vkGetImageMemoryRequirements) \
    X(vkBindImageMemory) \
    X(vkCreateBuffer) \
    X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) \
    X(vkAllocateMemory) \
    X(vkFreeMemory) \
    X(vkMapMemory) \
    X(vkUnmapMemory) \
    X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) \
    X(vkResetCommandPool) \
    X(vkAllocateCommandBuffers) \
    X(vkFreeCommandBuffers) \
    X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) \
    X(vkResetCommandBuffer) \
    X(vkQueueSubmit) \
    X(vkCreateSemaphore) \
    X(vkDestroySemaphore) \
    X(vkCreateFence) \
    X(vkDestroyFence) \
    X(vkWaitForFences) \
    X(vkGetFenceStatus) \
    X(vkResetFences) \
    X(vkCmdPipelineBarrier) \
    X(vkCmdClearColorImage) \
    X(vkCmdClearDepthStencilImage) \
    X(vkCmdCopyBufferToImage) \
    X(vkCmdCopyImageToBuffer) \
    X(vkCmdBlitImage) \
    X(vkCmdCopyImage) \
    X(vkCreateRenderPass) \
    X(vkDestroyRenderPass) \
    X(vkCreateFramebuffer) \
    X(vkDestroyFramebuffer) \
    X(vkCreateShaderModule) \
    X(vkDestroyShaderModule) \
    X(vkCreatePipelineLayout) \
    X(vkDestroyPipelineLayout) \
    X(vkCreateGraphicsPipelines) \
    X(vkCreateComputePipelines) \
    X(vkCreatePipelineCache) \
    X(vkDestroyPipelineCache) \
    X(vkGetPipelineCacheData) \
    X(vkDestroyPipeline) \
    X(vkCreateDescriptorSetLayout) \
    X(vkDestroyDescriptorSetLayout) \
    X(vkCreateDescriptorPool) \
    X(vkDestroyDescriptorPool) \
    X(vkAllocateDescriptorSets) \
    X(vkUpdateDescriptorSets) \
    X(vkCreateSampler) \
    X(vkDestroySampler) \
    X(vkCmdBeginRenderPass) \
    X(vkCmdEndRenderPass) \
    X(vkCmdBindPipeline) \
    X(vkCmdBindVertexBuffers) \
    X(vkCmdBindDescriptorSets) \
    X(vkCmdPushConstants) \
    X(vkCmdSetViewport) \
    X(vkCmdSetScissor) \
    X(vkCmdSetStencilReference) \
    X(vkCmdDispatch) \
    X(vkCmdDraw) \
    X(vkCmdClearAttachments)

#define DECL_FP(n) static PFN_##n p_##n;
VK_GLOBAL_FUNCS(DECL_FP)
VK_INSTANCE_FUNCS(DECL_FP)
VK_DEVICE_FUNCS(DECL_FP)
#undef DECL_FP

/* ---- state ------------------------------------------------------------- */
static SDL_Window      *s_win;
static VkInstance       s_instance;
static VkSurfaceKHR     s_surface;
static VkPhysicalDevice s_phys;
static VkDevice         s_dev;
static uint32_t         s_qfam = 0;       /* graphics+present queue family */
static VkQueue          s_queue;
static VkCommandPool    s_cmd_pool;       /* present command buffers */
static VkCommandPool    s_work_pool;      /* one-shot work CBs (reset at gpu_sync); = s_work_pools[s_wp] */
static int              s_work_pending;   /* submitted work not yet waited */
/* driver_personal C205 item 3 (Infrastructure #27): present never waits for the GPU. Work between two presents is one
 * "epoch" recorded into its own pool (2 pools, as VK_FRAMES); the present's fence covers it (a fence signal covers all
 * earlier submissions on the queue). Its resources (pool, deferred staging, vertex / blit-descriptor ring ranges) are
 * reclaimed when that fence is next waited, instead of a vkQueueWaitIdle per present. Readbacks still drain (gpu_sync).
 * PSX_C205_VK_NOWAIT=0: the old drain per present. Same commands, same order: exact output. */
static VkCommandPool    s_work_pools[2];
static int              s_wp;             /* pool of the open epoch */
static int              s_wp_used[2];     /* CBs allocated from the pool since its last reset */
static int              s_wp_busy[2];     /* epoch submitted, covered by present fence s_wp_fence/gen */
static uint32_t         s_wp_fence[2], s_wp_gen[2];
static uint32_t         s_fence_gen[2];   /* submits per present fence slot (VK_FRAMES) */
static int              s_prev_live;      /* the previous epoch may still run on the GPU */
static uint64_t         s_seq_now, s_seq_done;   /* C205 item 6: async readbacks issued / known finished */
static uint64_t         s_wp_seq_end[2];         /* last async readback recorded in the pool's epoch */
static int              s_c205_nowait = -1;
static int c205_nowait(void) {
    if (s_c205_nowait < 0) {
        const char *e = getenv("PSX_C205_VK_NOWAIT");
        s_c205_nowait = (e && e[0] == '0') ? 0 : 1;
        fprintf(stdout, "vulkan: C205 present without GPU wait %s\n", s_c205_nowait ? "on" : "off (PSX_C205_VK_NOWAIT=0)");
    }
    return s_c205_nowait;
}
/* A sub-allocated ring (vertex buffers, blit descriptor sets) in virtual positions: lap = virtual position of offset 0
 * of the current lap; ep_cur / ep_prev = virtual start of the open / previous epoch. Space ends at the oldest epoch
 * that may still be read by the GPU. */
typedef struct { uint64_t lap, ep_cur, ep_prev; uint32_t cap; } C205Ring;
static C205Ring s_ring_v = { 0, 0, 0, 65536 }, s_ring_t = { 0, 0, 0, 24576 }, s_ring_ds = { 0, 0, 0, 64 };
static uint32_t c205_limit(const C205Ring *r) {
    uint64_t tail = s_prev_live ? r->ep_prev : r->ep_cur;
    uint64_t lim = tail + r->cap - r->lap;
    return lim < r->cap ? (uint32_t)lim : r->cap;
}
static void c205_ring_reset(C205Ring *r) { r->lap += r->cap; r->ep_cur = r->ep_prev = r->lap; }
/* Try to continue at offset 0 of the next lap with room for `need`: 1 = done (caller sets its base to 0). */
static int c205_ring_wrap(C205Ring *r, uint32_t need) {
    uint64_t tail = s_prev_live ? r->ep_prev : r->ep_cur;
    if (tail + r->cap < r->lap + r->cap + need) return 0;     /* [0, need) of the next lap still in flight */
    r->lap += r->cap;
    return 1;
}
static VkPhysicalDeviceMemoryProperties s_memprops;

/* Staging buffers whose GPU consumption is still in flight; freed at gpu_sync
 * after the queue goes idle (work is submitted without per-op waits now). */
#define PENDING_STAGING_MAX 1024
static VkBuffer       s_pending_buf[PENDING_STAGING_MAX];
static VkDeviceMemory s_pending_mem[PENDING_STAGING_MAX];
static uint8_t        s_pending_wp[PENDING_STAGING_MAX];   /* C205 item 3: epoch pool that used it */
static int            s_pending_n;

#define STAGING_CACHE_MAX 16
/* C565 (driver_personal #190, 20.11., user probe 55: 'map menu scrolling in Las Vegas drops FPS a lot'): Driver 1's full map
 * uploads every visible map tile with its own LoadImage + DrawSync and draws it right away (D2's LoadMapTile does the same),
 * so a panning map frame is ~70-100 flush_cpu_upload calls = 2 staging buffers each; the 16-entry cache is all busy after 8
 * of them until the next gpu_sync, every further flush allocated + freed two VkDeviceMemory blocks (vk_perf 'alloc').
 * CHI_C565=1 (default OFF): up to STAGING_CACHE_CAP entries, the extra ones only for small uploads (<= 64 KB). */
#define STAGING_CACHE_CAP 256
static int c565_cache_max(VkDeviceSize bytes) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("CHI_C565"); on = (e && *e == '1') ? 1 : 0; }
    return on && bytes <= 65536u ? STAGING_CACHE_CAP : STAGING_CACHE_MAX;
}
typedef struct {
    VkBuffer buf;
    VkDeviceMemory mem;
    VkDeviceSize size;
    void *map;
    int busy;
} StagingCacheEntry;
static StagingCacheEntry s_staging_cache[STAGING_CACHE_CAP];

static void staging_release(VkBuffer buf, VkDeviceMemory mem) {
    for (int i = 0; i < STAGING_CACHE_CAP; ++i) {
        if (s_staging_cache[i].buf == buf && s_staging_cache[i].mem == mem) {
            s_staging_cache[i].busy = 0;
            return;
        }
    }
    p_vkUnmapMemory(s_dev, mem);
    p_vkDestroyBuffer(s_dev, buf, NULL);
    p_vkFreeMemory(s_dev, mem, NULL);
}

static void staging_destroy(VkBuffer buf, VkDeviceMemory mem) {
    for (int i = 0; i < STAGING_CACHE_CAP; ++i) {
        StagingCacheEntry *entry = &s_staging_cache[i];
        if (entry->buf == buf && entry->mem == mem) {
            if (entry->map) p_vkUnmapMemory(s_dev, mem);
            p_vkDestroyBuffer(s_dev, buf, NULL);
            p_vkFreeMemory(s_dev, mem, NULL);
            memset(entry, 0, sizeof *entry);
            return;
        }
    }
    p_vkUnmapMemory(s_dev, mem);
    p_vkDestroyBuffer(s_dev, buf, NULL);
    p_vkFreeMemory(s_dev, mem, NULL);
}

static VkSwapchainKHR   s_swapchain;
/* driver_personal C818 (Infrastructure #338, 06.12.; renderer fault fix, always on): a minimised window reports a 0 x 0
 * surface, where no swapchain can exist. Old: OUT_OF_DATE -> destroy -> one create with 0 x 0 fails -> s_swapchain NULL ->
 * the next vkAcquireNextImageKHR on a NULL handle (access violation on the GPU worker). Now: no swapchain while the window
 * has no size (acquire_present skips the present and retries once per frame), recreated when it has one again; a present
 * that says OUT_OF_DATE recreates before the next acquire; VK_ERROR_DEVICE_LOST (driver reset / TDR) stops the present path
 * and tells the player once (log + message box; never in hidden / headless test copies) instead of a frozen picture with
 * the game still running. Host-only (M8: the PS1 has no swapchain). PSX_C818_LOST_TEST=<file> (test aid): presents
 * report DEVICE_LOST once the file exists. */
static int              s_c818_paused;     /* 1 = no swapchain: the window has no size (minimised) */
static int              s_c818_recreate;   /* 1 = the last present said OUT_OF_DATE */
static int              s_c818_lost;       /* 1 = VK_ERROR_DEVICE_LOST seen: no more presents */
/* C818 test aid PSX_C818_ZERO_TEST=<file>: while the file exists the swapchain layer sees what a minimised window gives
 * (acquire answers OUT_OF_DATE once, the surface reports 0 x 0); PSX_C818_ZERO_RAW_TEST=1 also passes the first 0 x 0 to
 * vkCreateSwapchainKHR like the old code did and logs the driver's answer. A hidden test window cannot be minimised from
 * outside (SDL keeps its size and state), so this is how the minimise path is exercised invisibly. */
static int c818_zero_test(void) {
    static int on = -1; static const char *path;
    if (on < 0) { path = getenv("PSX_C818_ZERO_TEST"); on = path && *path; }
    if (!on) return 0;
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}
static VkFormat         s_sc_format;
static VkExtent2D       s_sc_extent;
static int              s_sc_readable;   /* driver_personal C198: swapchain has TRANSFER_SRC (present_shot) */
static uint32_t         s_sc_count;
static VkImage          s_sc_images[8];
static int              s_present_mode_req = 1;   /* 1 tear-free, 0 IMMEDIATE, -1 MAILBOX */

/* Per-frame sync (double-buffered command recording). */
#define VK_FRAMES 2
static VkCommandBuffer  s_cmd[VK_FRAMES];
static VkSemaphore      s_sem_acquire[VK_FRAMES];
static VkSemaphore      s_sem_render[VK_FRAMES];
static VkFence          s_fence[VK_FRAMES];
/* driver_personal C1010 (Infrastructure #412, 31.12.; a PC stopped with a graphics card hang and a blue screen while the
 * game ran on Vulkan; that this renderer caused it is NOT proven). PSX_C1010=1 (default off), three rules of Vulkan kept strictly:
 *  1. the semaphore a present waits for belongs to the swapchain picture, not to the frame slot (the slot's fence says nothing
 *     about the present, so the old one could be signalled again while the window system still waited for it);
 *  2. every submit / present / wait / acquire answer is looked at, no wait is endless: an error, or 20 s without an answer, is
 *     one line in the log, then this renderer stands still (C818's message; the game goes on, a restart brings the picture back);
 *  3. one submission paints at most PSX_C1010_MPX million rendered pixels (default 256): more is cut into several submissions in
 *     the same order, nothing is left out. PSX_C1010_LOG=1: the most per submission and per picture, once a second.
 * Test aid PSX_C1010_TEST=<call> with C818's PSX_C818_LOST_TEST=<file>: once the file exists that call answers 'device lost'
 * (work, submit, present, acquire, fence, idle), 'hang' = no wait ever ends, 'surface' = the
 * window's surface is lost once, 'slow' = one present takes 3 s (the game must go on with pictures after both); PSX_C1010_ABFILE=<file>: off while the file
 * exists (A/B in one session). Host-only (M8: the PS1 has none of this). */
static int s_c1010_off;
static int c1010_on(void) {
    static int on = -1;
    if (s_c1010_off) return 0;
    if (on < 0) { const char *e = getenv("PSX_C1010"); on = (e && *e == '1') ? 1 : 0; if (on) fprintf(stdout, "vulkan: C1010 sync checks on\n"); }
    return on;
}
static VkSemaphore      s_sem_img[8];      /* one per swapchain picture (s_sc_images) */
static VkFence          s_c1010_fence;     /* 'the queue is empty', waited in slices */
static VkCommandBuffer  s_c1010_sink;      /* what is still recorded after a stop goes here; never submitted */
static int              s_c1010_surf;      /* 1 = the window's surface is lost, 2 = a try to make it anew failed */
static int              s_c1010_dead;      /* 1 = nothing is submitted or waited for any more */
static struct { double sub, pic, max_sub, max_pic; uint32_t splits, all; uint64_t t; } s_c1010;   /* native pixels */
static double           s_c1010_batch;     /* of the open batch, not yet recorded */
static void c1010_idle(const char *where);
static void c1010_wait_fence(VkFence f, const char *where);
static int  c1010_check(VkResult res, const char *where);
static uint32_t         s_frame_idx;

/* GPU-authoritative VRAM image + CPU mirror. */
static int        s_scale = 1;
static VkImage    s_vram_img;
static VkDeviceMemory s_vram_mem;
static VkImageLayout s_vram_layout = VK_IMAGE_LAYOUT_UNDEFINED;  /* tracked */
static uint16_t  *s_vram;                 /* gpu.c's CPU VRAM array (1024x512) */
static int        s_cpu_dirty;            /* CPU mirror stale vs GPU image */

static int        s_ready;                /* full pipeline ready (Phase 2+) */
static int        s_ctx_ok;              /* instance/device/swapchain up */

static int        s_texfilter;

/* ---- geometry / render targets ----------------------------------------- */
static VkImageView     s_vram_view;       /* RGBA8 hr render target view */
static VkRenderPass    s_rpass;           /* color (hr) + depth/stencil */
static VkFramebuffer   s_fbo;

/* Native R16_UINT raw VRAM mirror: the canonical 1555 bits, sampled in the
 * textured fragment shader (CLUT decode needs the exact index bits, which the
 * lossy RGBA8 image cannot provide) and read back to the CPU mirror. Kept
 * coherent with the hr render target by the PACK compute pass. */
static VkImage         s_raw_img;
static VkDeviceMemory  s_raw_mem;
static VkImageView     s_raw_view;
static VkImageLayout   s_raw_layout = VK_IMAGE_LAYOUT_UNDEFINED;

/* Depth/stencil attachment: stencil bit0 mirrors VRAM bit15 (mask). */
static VkImage         s_ds_img;
static VkDeviceMemory  s_ds_mem;
static VkImageView     s_ds_view;
static VkFormat        s_ds_format;

/* Scratch hr image for VRAM->VRAM copies (resolves overlap). */
static VkImage         s_scratch_img;
static VkDeviceMemory  s_scratch_mem;
static VkImageView     s_scratch_view;
static VkImageLayout   s_scratch_layout = VK_IMAGE_LAYOUT_UNDEFINED;

/* Native-res RGBA8 upload staging image (CPU->VRAM blit source). */
static VkImage         s_up_img;
static VkDeviceMemory  s_up_mem;
static VkImageView     s_up_view;
static VkImageLayout   s_up_layout = VK_IMAGE_LAYOUT_UNDEFINED;

/* Samplers + descriptor sets. One nearest sampler serves every fetch. */
/* ---- native-wide compositor surfaces (mirrors the GL backend) -----------
 * Canonical VRAM (the hr image) stays 100% faithful; framebuffer-targeting
 * batches are ALSO drawn into a per-base_x wide surface, x-translated in the
 * vertex shader via the existing u_xoff/u_xhalf push constants. Each surface
 * carries its OWN depth-stencil image (PSX mask-bit mirror; Part-A lesson:
 * never render stencil-enabled passes into a stencil-less target) and its own
 * VkFramebuffer on the SHARED render pass, so every existing pipeline works
 * unchanged. The mirror is appended to the SAME one-shot command buffer as the
 * canonical pass — one extra render pass per flushed batch, no extra submits. */
#define VK_WIDE_MAX_SURF 4
static VkImage        s_wide_img[VK_WIDE_MAX_SURF];
static VkDeviceMemory s_wide_mem[VK_WIDE_MAX_SURF];
static VkImageView    s_wide_view[VK_WIDE_MAX_SURF];
static VkImage        s_wide_ds_img[VK_WIDE_MAX_SURF];
static VkDeviceMemory s_wide_ds_mem[VK_WIDE_MAX_SURF];
static VkImageView    s_wide_ds_view[VK_WIDE_MAX_SURF];
static VkFramebuffer  s_wide_fb[VK_WIDE_MAX_SURF];
static VkImageLayout  s_wide_layout[VK_WIDE_MAX_SURF];
static int            s_wide_base[VK_WIDE_MAX_SURF] = { -1, -1, -1, -1 };
static int            s_wide_w = 0;        /* wide width (native px); 0 = disabled */
static int            s_wide_offset = 0;   /* centering OFFSET (native px) */
static int            s_wide_cur = -1;     /* active mirror surface index, -1 = none */
static int            s_wide_cur_base = 0;
static void wide_free_all(void);           /* defined with the wide helpers below */

static VkSampler       s_samp;
static VkDescriptorPool s_dpool;
static VkDescriptorSet s_ds_up_c565;   /* C565: one fixed set sampling s_up_view (CHI_C565=1; never rewritten) */
static VkDescriptorSetLayout s_dsl_tex;   /* binding0: raw usampler2D (frag) */
static VkDescriptorSetLayout s_dsl_pack;  /* binding0: hr sampler, binding1: raw storage (compute) */
static VkDescriptorSetLayout s_dsl_blit;  /* binding0: src sampler (frag) */
static VkDescriptorSet s_ds_tex;
static VkDescriptorSet s_ds_pack;
/* C334 (driver_personal #106): binding 1 of s_ds_tex = R8_UINT index image of gpu_hires.c (8192 x 2048 while the
 * feature is on, else a 1x1 image holding 255 = 'none': the shader then takes the VRAM nibble exactly as before). */
static VkImage s_hr_img; static VkDeviceMemory s_hr_mem; static VkImageView s_hr_view;
static VkImageLayout s_hr_layout = VK_IMAGE_LAYOUT_UNDEFINED;
static int s_hr_w;                         /* 0 = not created, 1 = the 1x1 'off' image, -1 = failed, else width */
static void hr_put(int x4, int y, int w4, int h, const uint8_t *idx);
/* Blit src image is rebound per blit; a ring of sets avoids updating a set still
 * in flight (work is no longer waited per-op). Cycled within a frame; the index
 * resets at gpu_sync (which waits the queue idle). */
#define BLIT_DESC_RING 64
static VkDescriptorSet s_ds_blit_ring[BLIT_DESC_RING];
static int s_ds_blit_idx;

/* ---- always-on per-frame perf ring (transition-stall diagnosis) ----------
 * Per-op counters accumulate into s_perf_cur; each present() snapshots them into
 * the ring keyed by present index, then resets. Query via the debug-server
 * "vk_perf" command (vk_perf_json). Op COUNTS alone reveal the dominant
 * per-frame cost (e.g. make_staging vkAllocateMemory churn during transitions:
 * a frame that jumps from ~10 to ~2000 allocs is the smoking gun). Always on. */
typedef struct {
    uint32_t present_idx;
    uint64_t present_qpc;
    uint32_t wait_us, acquire_us, present_us;
    uint32_t allocs, alloc_kb, oneshots, submits, syncs, pack_flushes,
             blits, upload_blocks, copy_rects, geo_flushes, tex_flushes,
             wide_passes, wide_clears;
    uint32_t bt_frame_us;   /* driver_personal C198: Beetle variant's frame end (finalize + prepare) */
} VkPerf;
#define VK_PERF_RING 256
static VkPerf s_perf_ring[VK_PERF_RING];
static uint32_t s_perf_head;          /* number of frames recorded (monotonic) */
static VkPerf s_perf_cur;             /* current (in-progress) frame */
static uint32_t s_present_idx;

/* driver_personal C225 (Infrastructure #56): GPU worker thread for Vulkan (ours): PSX_C225_VK_WORKER, default on; =0 off. */
int c225_vk_worker_wanted(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C225_VK_WORKER"); on = !(e && e[0] == '0'); }   /* default ON since C225 tests; =0 off */
    return on && s_ctx_ok && !BEETLE_ON;
}
static uint32_t perf_elapsed_us(uint64_t start) {
    uint64_t frequency = SDL_GetPerformanceFrequency();
    uint64_t ticks = SDL_GetPerformanceCounter() - start;
    return frequency ? (uint32_t)(ticks * 1000000u / frequency) : 0;
}

/* driver_personal C647 (Infrastructure #220): the laptop's periodic ~390 ms host stalls (S0 25.11. rows 6-8) = the
 * emulation thread waiting in a C205 fence while the GPU worker sits inside a blocking Vulkan call of the present path.
 * PSX_C647_VKLOG=1 (diagnostic, default OFF): times every blocking call of that path (frame fence, acquire, present submit,
 * present, work submit, pool / queue-idle waits); once per second with a call >= 20 ms (or a skip) one stdout line
 * 'C647 vk: ...' names the call kind, count and max ms. PSX_C647_NOBLOCK=1 (mitigation, default OFF): the present never
 * blocks on the frame fence or the swapchain acquire: both get a short timeout (PSX_C647_NOBLOCK_MS, default 2 ms) and a
 * frame whose fence / image is not ready is skipped (the existing 'frame skipped' path: draws are already submitted, the
 * epoch stays open); once presents were skipped for 1 s in a row it waits as before (the screen never freezes for good;
 * a loading screen without presents does not count). Guest state is
 * untouched (presentation only). Host-only (M8 list: a PS1 has no swapchain). */
enum { C647_K_FENCE, C647_K_ACQ, C647_K_PSUB, C647_K_PRES, C647_K_WSUB, C647_K_WAIT, C647_K_N };
static const char *const s_c647_kname[C647_K_N] = { "fence", "acquire", "present-submit", "present", "work-submit", "wait" };
static int s_c647_flags = -1;           /* bit 0 log, bit 1 noblock */
static uint32_t s_c647_to_ms = 2;
static uint32_t s_c647_n[C647_K_N], s_c647_max[C647_K_N], s_c647_sum[C647_K_N], s_c647_skip_f, s_c647_skip_a, s_c647_forced;
static uint64_t s_c647_t_print, s_c647_t_skip0, s_c647_t0;   /* t_skip0: first skipped present since the last present */
static int c647_flags(void) {
    if (s_c647_flags < 0) {
        const char *e = getenv("PSX_C647_VKLOG"); int v = (e && *e == '1') ? 1 : 0;
        e = getenv("PSX_C647_NOBLOCK"); if (e && *e == '1') v |= 2;
        e = getenv("PSX_C647_NOBLOCK_MS"); if (e && atoi(e) >= 0 && atoi(e) <= 50) s_c647_to_ms = (uint32_t)atoi(e);
        s_c647_flags = v;
        if (v) fprintf(stdout, "psxrecomp: C647 vk:%s%s (timeout %u ms)\n", (v & 1) ? " slow-call log on" : "",
                       (v & 2) ? " non-blocking present on" : "", s_c647_to_ms);
    }
    return s_c647_flags;
}
static void c647_note(int k, uint32_t us) {
    if (!(s_c647_flags > 0 && (s_c647_flags & 1)) || us < 20000u) return;
    s_c647_n[k]++; s_c647_sum[k] += us / 1000u;
    if (us / 1000u > s_c647_max[k]) s_c647_max[k] = us / 1000u;
}
static void c647_tick(void) {          /* at every present (and skipped present): at most one line per second */
    if (!(c647_flags() & 1)) return;
    const uint64_t f = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    if (!s_c647_t0) s_c647_t0 = s_c647_t_print = now;
    if (now - s_c647_t_print < f) return;
    s_c647_t_print = now;
    int any = s_c647_skip_f || s_c647_skip_a || s_c647_forced;
    for (int k = 0; k < C647_K_N; k++) any |= s_c647_n[k] != 0;
    if (!any) return;
    char b[512]; int n = snprintf(b, sizeof b, "C647 vk: t=%.1f s", (double)(now - s_c647_t0) / (double)f);
    for (int k = 0; k < C647_K_N; k++)
        if (s_c647_n[k] && n < (int)sizeof b)
            n += snprintf(b + n, sizeof b - n, " %s %ux max %u ms (sum %u)", s_c647_kname[k], s_c647_n[k], s_c647_max[k], s_c647_sum[k]);
    if ((s_c647_skip_f || s_c647_skip_a || s_c647_forced) && n < (int)sizeof b)
        snprintf(b + n, sizeof b - n, "; skipped presents: fence %u, acquire %u; forced waits %u", s_c647_skip_f, s_c647_skip_a, s_c647_forced);
    fprintf(stdout, "%s\n", b);
    fflush(stdout);
    memset(s_c647_n, 0, sizeof s_c647_n); memset(s_c647_max, 0, sizeof s_c647_max); memset(s_c647_sum, 0, sizeof s_c647_sum);
    s_c647_skip_f = s_c647_skip_a = s_c647_forced = 0;
}
/* NOBLOCK timeout in ns for this present, or UINT64_MAX (old behaviour / 1 s without a present). */
static uint64_t c647_timeout_ns(void) {
    if (!(c647_flags() & 2)) return UINT64_MAX;
    const uint64_t f = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    if (s_c647_t_skip0 && now - s_c647_t_skip0 > f) { s_c647_forced++; return UINT64_MAX; }
    return (uint64_t)s_c647_to_ms * 1000000u;
}

static int c761_logging(void);      /* C761 (#289), defined below */
static void c761_log_tick(void);
static void perf_snapshot_present(void) {
    gpu_hires_verify(s_vram);   /* C334 test aid (PSX_HIRES_VERIFY=1) */
    s_perf_cur.present_idx = s_present_idx++;
    s_perf_cur.present_qpc = SDL_GetPerformanceCounter();
    s_perf_ring[s_perf_head % VK_PERF_RING] = s_perf_cur;
    s_perf_head++;
    memset(&s_perf_cur, 0, sizeof s_perf_cur);
    if (c761_logging()) c761_log_tick();   /* C761 (#289) */
}

/* Pipeline layouts (one per program family). */
static VkPipelineLayout s_pl_geo;
static VkPipelineLayout s_pl_tex;
static VkPipelineLayout s_pl_blit;
static VkPipelineLayout s_pl_pack;
static VkPipeline       s_pipe_pack;      /* compute */

/* Lazy graphics-pipeline cache keyed by (program, topology, blend, stencil,
 * cmask). program: 0 GEO, 1 TEX, 2 BLIT. blend: 0 off, 1..4 = PS1 modes 0..3
 * (+1). stencil: 0 SET (always+replace, dyn ref), 1 CHECK keep, 2 CHECK
 * invert. cmask: 0 writes colour, 1 disables ALL colour writes (stencil-only
 * fixup pass of an opaque textured batch — mirrors GL's glColorMask off). */
#define PIPE_PROGS 3
#define PIPE_TOPOS 2   /* 0 TRIANGLE_LIST, 1 LINE_LIST */
#define PIPE_BLENDS 5
#define PIPE_STENCILS 3
#define PIPE_CMASKS 2
#define PIPE_CACHE_N (PIPE_PROGS * PIPE_TOPOS * PIPE_BLENDS * PIPE_STENCILS * PIPE_CMASKS)
static VkPipeline s_pipe_cache[PIPE_CACHE_N];
static VkShaderModule s_mod_geo_v, s_mod_geo_f, s_mod_tex_v, s_mod_tex_f, s_mod_blit_v, s_mod_blit_f;

/* Untextured batch (flat/gouraud triangles, lines-as-quads, flat rects). */
typedef struct { float x, y, r, g, b, a; } Vert;   /* GEO vertex, stride 24 */
#define VK_VBUF_VERTS 65536
static VkBuffer       s_vbuf;
static VkDeviceMemory s_vbuf_mem;
static Vert          *s_vmap;             /* persistently mapped host-visible */
static uint32_t       s_vcount;           /* verts accumulated this batch */
/* Draws are SUBMITTED without waiting (deferred-submit model), so a flushed
 * batch's vertices may still be read by the GPU when the next batch begins.
 * Rewriting the buffer from offset 0 per batch raced that read and shredded
 * whole batches on screen (terrain/mesh chunks missing or drawn with another
 * batch's vertices). Batches therefore SUB-ALLOCATE: each flush draws
 * [base, base+count) and bumps base; gpu_sync (queue idle) recycles to 0. */
static uint32_t       s_vbase;            /* first vertex of the open batch */
static int            s_geo_semi = -2;    /* open untextured batch keys */
static int            s_geo_mask = 0, s_geo_check = 0;
static int            s_geo_mirror_suppress = 0;   /* open batch: skip the wide mirror
                                                    * (full-screen overlay rect draws its
                                                    * own full-width wide pass instead) */

/* Sub-pixel vertex override + perspective UV weights for the next triangle
 * ([video] geometry_correction / perspective_texturing; see gpu_render.h).
 * gpu.c sets these immediately before the matching gr_draw_*_triangle and they
 * are consumed by it. All-zero == the faithful integer/affine path. */
static int   s_pc_valid = 0;           /* sub-pixel positions present */
static float s_pc_x[3], s_pc_y[3];     /* native VRAM px, fractional  */
static int   s_pq_valid = 0;           /* perspective weights present */
static float s_pq[3];

/* Textured batch: 19 floats/vert (pos,uv,col,tpage,clut,depth,raw,limits,q).
 * q is the perspective weight ([video] perspective_texturing); 0 = affine,
 * which the vertex shader turns into w == 1.0 — the faithful default. */
#define TEXV 19
typedef struct { float v[TEXV]; } TexVert;
#define VK_TBUF_VERTS 24576               /* multiple of 3 */
_Static_assert(VK_VBUF_VERTS == 65536 && VK_TBUF_VERTS == 24576 && BLIT_DESC_RING == 64, "C205 ring caps");
static VkBuffer       s_tbuf;
static VkDeviceMemory s_tbuf_mem;
static TexVert       *s_tmap;
static uint32_t       s_tcount;
static uint32_t       s_tbase;            /* first vertex of the open batch */
static int            s_tb_semi = -2, s_tb_mask = 0, s_tb_check = 0, s_tb_filter = 0;
static int            s_tb_twin[4] = {0,0,0,0};

static void flush_geometry(void);         /* commit pending untextured batch */
static void flush_tex_batch(void);        /* commit pending textured batch */
static void flush_cpu_upload(void);       /* pending CPU writes -> GPU images */
static void pack_flush(void);             /* hr -> raw mirror (dirty rect) */
static void flush_pack_if_sampling(int tpx, int tpy, int depth, int clx, int cly);
static void vram_upload_block(int x, int y, int w, int h, const uint16_t *data);
static void gpu_copy_rect(int sx, int sy, int dx, int dy, int w, int h);
static void ensure_cpu(void);             /* GPU -> CPU mirror readback */
static int  make_staging(VkDeviceSize bytes, VkBuffer *buf, VkDeviceMemory *mem, void **map);
static void free_staging(VkBuffer buf, VkDeviceMemory mem);

/* draw area / offset / per-prim render state (set via the vtable setters) */
static int s_da_x1, s_da_y1, s_da_x2 = VRAM_W - 1, s_da_y2 = VRAM_H - 1;
static int s_off_x, s_off_y;
static int s_semi_en = 0, s_semi_mode = 0;
static int s_mask_set = 0, s_mask_check = 0;
static int s_tw_mask_x = 0, s_tw_mask_y = 0, s_tw_off_x = 0, s_tw_off_y = 0;
static int s_mod_r = 128, s_mod_g = 128, s_mod_b = 128, s_mod_raw = 0;

/* Coherency: regions rendered to the hr image but not yet packed to the raw
 * mirror, and whether the hr image diverges from the CPU mirror. */
typedef struct { int set, x0, y0, x1, y1; } DirtyRect;
static DirtyRect s_pack_dirty;
static int       s_gpu_dirty;
/* CPU-side VRAM writes (GP0 A0 transfers, DMA, fills, single pokes) land in
 * the CPU array immediately and accumulate here; ONE batched upload flushes
 * them before the next GPU op that could observe them (mirrors the GL
 * backend). Eager per-op uploads are the transition-stall:
 * each PIXEL cost 2 vkAllocateMemory + 2 vkQueueSubmit + a 2-draw blit pass,
 * so a single GP0 A0 texture upload wedged the main thread for minutes inside
 * the driver (freeze dump: 8/8 samples in D3DKMTCreateAllocation churn).
 *
 * EXACT rect list, NOT a single union (ported from the GL fix for the MMX6
 * black-frame flicker, ISSUES #7): a union of DISJOINT uploads covers the
 * framebuffers in between, and flushing paints that whole box from the CPU
 * VRAM array — STALE under VK once the hr image is authoritative (ensure_cpu
 * syncs on demand only) — stomping freshly rendered frames. Only pixels the
 * CPU actually wrote may ever be uploaded. See up_add()/up_add_transfer(). */
/* 64 (vs GL's 16): VK pays TWO queue submits per flush (copies + blit pass),
 * so overflow-triggered flushes must stay rare. MDEC/FMV macroblock streams
 * coalesce into one rect per block row via the row-band merge, so a whole
 * streamed frame fits comfortably. */
#define UP_RECTS_MAX 64
static DirtyRect s_up_rects[UP_RECTS_MAX];
static int       s_up_nrects = 0;

static void rect_clear(DirtyRect *r) { r->set = 0; }
static void rect_add(DirtyRect *r, int x0, int y0, int x1, int y1) {
    if (x0 > x1 || y0 > y1) return;
    if (!r->set) { r->x0=x0; r->y0=y0; r->x1=x1; r->y1=y1; r->set=1; return; }
    if (x0 < r->x0) r->x0 = x0; if (y0 < r->y0) r->y0 = y0;
    if (x1 > r->x1) r->x1 = x1; if (y1 > r->y1) r->y1 = y1;
}
static int rect_intersects(const DirtyRect *r, int x0, int y0, int x1, int y1) {
    if (!r->set) return 0;
    return !(x1 < r->x0 || x0 > r->x1 || y1 < r->y0 || y0 > r->y1);
}

/* Add an uploaded rect (see s_up_rects). Merges ONLY when the merge adds no
 * uncovered pixels: containment either way, or same row-band / column-band
 * extension. On overflow: flush the pending set (order-preserving) when the
 * device is up; pre-ready the CPU array is fully authoritative, so a union is
 * harmless there. Mirrors the GL backend's up_add (20k-randomized-rect
 * host-test-proven merge rule). */
static void up_add(int x0, int y0, int x1, int y1) {
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > VRAM_W - 1) x1 = VRAM_W - 1;
    if (y1 > VRAM_H - 1) y1 = VRAM_H - 1;
    if (x0 > x1 || y0 > y1) return;
    for (int i = 0; i < s_up_nrects; i++) {
        DirtyRect *r = &s_up_rects[i];
        if (x0 >= r->x0 && x1 <= r->x1 && y0 >= r->y0 && y1 <= r->y1)
            return;                                   /* contained */
        if (x0 <= r->x0 && x1 >= r->x1 && y0 <= r->y0 && y1 >= r->y1) {
            r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1;  /* contains */
            return;
        }
        if (y0 == r->y0 && y1 == r->y1 &&
            x0 <= r->x1 + 1 && x1 >= r->x0 - 1) {     /* same row-band extension */
            if (x0 < r->x0) r->x0 = x0;
            if (x1 > r->x1) r->x1 = x1;
            return;
        }
        if (x0 == r->x0 && x1 == r->x1 &&
            y0 <= r->y1 + 1 && y1 >= r->y0 - 1) {     /* same column-band extension */
            if (y0 < r->y0) r->y0 = y0;
            if (y1 > r->y1) r->y1 = y1;
            return;
        }
    }
    if (s_up_nrects >= UP_RECTS_MAX) {
        if (s_ready) {
            flush_cpu_upload();       /* order-preserving: land the old ones */
        } else {
            DirtyRect *r = &s_up_rects[0];
            for (int i = 1; i < s_up_nrects; i++) {
                if (s_up_rects[i].x0 < r->x0) r->x0 = s_up_rects[i].x0;
                if (s_up_rects[i].y0 < r->y0) r->y0 = s_up_rects[i].y0;
                if (s_up_rects[i].x1 > r->x1) r->x1 = s_up_rects[i].x1;
                if (s_up_rects[i].y1 > r->y1) r->y1 = s_up_rects[i].y1;
            }
            if (x0 < r->x0) r->x0 = x0;
            if (y0 < r->y0) r->y0 = y0;
            if (x1 > r->x1) r->x1 = x1;
            if (y1 > r->y1) r->y1 = y1;
            s_up_nrects = 1;
            return;
        }
    }
    DirtyRect *r = &s_up_rects[s_up_nrects++];
    r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1; r->set = 1;
}

/* GP0(A0) transfer: per-pixel wrap means a wrapping transfer touches up to
 * FOUR exact rects — never all of VRAM (the "wrapped: take all" union was the
 * same stale-stomp class). Mirrors the GL backend's up_add_transfer. */
static void up_add_transfer(int x, int y, int w, int h) {
    x &= VRAM_W - 1; y &= VRAM_H - 1;
    if (w > VRAM_W) w = VRAM_W;
    if (h > VRAM_H) h = VRAM_H;
    if (w <= 0 || h <= 0) return;
    int w1 = w, w2 = 0, h1 = h, h2 = 0;
    if (x + w > VRAM_W) { w1 = VRAM_W - x; w2 = w - w1; }
    if (y + h > VRAM_H) { h1 = VRAM_H - y; h2 = h - h1; }
    up_add(x, y, x + w1 - 1, y + h1 - 1);
    if (w2)       up_add(0, y, w2 - 1, y + h1 - 1);
    if (h2)       up_add(x, 0, x + w1 - 1, h2 - 1);
    if (w2 && h2) up_add(0, 0, w2 - 1, h2 - 1);
}

/* ---- helpers ----------------------------------------------------------- */
static void vk_log(const char *msg) { fprintf(stdout, "psxrecomp: vulkan: %s\n", msg); }

static int vk_die(const char *why) { fprintf(stdout, "psxrecomp: vulkan: %s\n", why); return 0; }

static uint32_t find_mem_type(uint32_t type_bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < s_memprops.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) &&
            (s_memprops.memoryTypes[i].propertyFlags & want) == want)
            return i;
    }
    return UINT32_MAX;
}

static void vk_gpu_sync_internal(void);   /* drain queue + reclaim work pool/staging */

/* driver_personal C761 (Infrastructure #289, 30.11.; host-only): reuse the work command buffers. vkResetCommandPool returns a
 * pool's buffers to the initial state but never frees the buffer objects (only vkFreeCommandBuffers / vkDestroyCommandPool
 * do), and begin_oneshot_raw allocated a new one for every work submit, so their number grew without a bound.
 * Always on since #338 (C816, 06.12.: a leak fix; was CHI_C761=1, on for everyone through the defaults file since probe 69):
 * each epoch pool keeps a list of the buffers it allocated; the cursor goes back to 0 only where
 * that pool is reset (= after its present fence was waited, or with the queue idle), so a buffer is never begun again while
 * pending. No locks needed: the pools are used by one thread at a time (the GPU worker, or the main thread after GR_FENCE),
 * exactly like the vkAllocateCommandBuffers / vkResetCommandPool calls this replaces. At most C761_MAX buffers per pool: if
 * neither a present nor a sync closes the epoch before they are used up, the queue is drained and this pool alone is reset
 * (no ring / staging cursor moves: callers in the middle of a batch keep their offsets). */
#define C761_MAX 64
static VkCommandBuffer s_c761_cb[2][C761_MAX];
static uint32_t s_c761_have[2], s_c761_cur[2];
static struct { uint32_t alloc, begin, reset, full, hi; uint64_t total, t; } s_c761;   /* CHI_C761_LOG=1: one line per second */
static int c761_on(void) {
    static int on = -1;
    if (on < 0) {   /* C816 (#338): unconditional (CHI_C761 no longer read) */
        on = 1;
        fprintf(stdout, "vulkan: C761 work command buffers reused\n");
    }
    return on;
}
static int c761_logging(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("CHI_C761_LOG"); on = (e && *e == '1') ? 1 : 0; }
    return on;
}
static void c761_reset_pool(int i) {   /* pool i's buffers are all finished (the caller waited) */
    p_vkResetCommandPool(s_dev, s_work_pools[i], VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT);
    if (s_c761_cur[i] > s_c761.hi) s_c761.hi = s_c761_cur[i];
    s_c761_cur[i] = 0;
    s_c761.reset++;
}
static void c761_forget(void) {        /* the pools are new / destroyed (their buffers went with them) */
    s_c761_have[0] = s_c761_have[1] = s_c761_cur[0] = s_c761_cur[1] = 0;
}
static VkCommandBuffer c761_take(void) {
    const int i = s_wp;
    VkCommandBufferAllocateInfo ai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    ai.commandPool = s_work_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cb;
    s_c761.begin++;
    if (s_c1010_dead) goto sink;
    if (c761_on()) {
        if (s_c761_cur[i] >= C761_MAX) {     /* every one of them is submitted (s_work_cb is empty here) */
            s_c761.full++;
            if (c1010_on()) c1010_idle("command buffers"); else
            p_vkQueueWaitIdle(s_queue);
            if (s_c1010_dead) goto sink;
            c761_reset_pool(i);
        }
        if (s_c761_cur[i] < s_c761_have[i]) return s_c761_cb[i][s_c761_cur[i]++];
    }
    {
        const VkResult ar = p_vkAllocateCommandBuffers(s_dev, &ai, &cb);
        if (ar != VK_SUCCESS) { if (!c1010_on() || c1010_check(ar, "command buffer")) return VK_NULL_HANDLE; goto sink; }
    }
    s_c761.alloc++; s_c761.total++;
    if (c761_on()) { s_c761_cb[i][s_c761_have[i]++] = cb; s_c761_cur[i] = s_c761_have[i]; }
    return cb;
sink:   /* C1010 */
    if (s_c1010_sink) p_vkResetCommandBuffer(s_c1010_sink, 0);
    return s_c1010_sink;
}
static void c761_log_tick(void) {
    const uint64_t now = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency();
    if (!s_c761.t) s_c761.t = now;
    if (now - s_c761.t < f) return;
    int cached = 0;
    for (int i = 0; i < STAGING_CACHE_CAP; ++i) cached += s_staging_cache[i].buf != VK_NULL_HANDLE;
    fprintf(stdout, "C761 vk: %u begins/s %u new cb/s (%llu allocated, lists %u + %u) %u pool resets, most in an epoch %u, "
            "drained %u, presents %u, staging cached %d pending %d\n",
            s_c761.begin, s_c761.alloc, (unsigned long long)s_c761.total, s_c761_have[0], s_c761_have[1], s_c761.reset, s_c761.hi,
            s_c761.full, s_present_idx, cached, s_pending_n);
    fflush(stdout);
    s_c761.begin = s_c761.alloc = s_c761.reset = 0; s_c761.t = now;
}

/* Coalesce work operations into one command buffer per sync interval. This
 * preserves recording order while removing a queue submission per small GPU
 * operation. */
static VkCommandBuffer s_work_cb;

/* driver_personal C225 (Infrastructure #56): render-pass merging (PSX_C225_VK_PASSMERGE, default on; =0 off). Consecutive draw batches
 * (flush_tex_batch / flush_geometry) stay inside ONE open render pass on the VRAM target instead of a begin / end + two
 * self-barriers each (~150-300 passes per frame -> a few): draws inside one subpass keep primitive order for blending
 * and stencil (Vulkan rasterization order), textured draws sample the separate raw mirror (never the attachment).
 * Every other operation (uploads, pack, copies, readbacks, present, submit) closes the pass when it takes the command
 * buffer (begin_oneshot), so its barriers and transfer commands run outside it exactly as before. */
static int s_c225_pass_open;
/* C225: software shadow raster (PSX_C225_VK_SHADOW, default on; =0 off): the 1x software rasterizer draws every primitive into the CPU
 * VRAM array too (the guest-read authority, as the Beetle variant's dual raster), so guest VRAM reads, StoreImage, F9 /
 * rewind / dev-ring copies never wait for the GPU (no ensure_cpu readback + queue drain on the emulation thread). */
static int c648_cover_on(void);   /* driver_personal C648 (#211), defined below */
static int c225_shadow(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C225_VK_SHADOW"); on = !(e && e[0] == '0'); }   /* default ON since C225 tests; =0 off */
    return on;
}
static int c225_passmerge(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C225_VK_PASSMERGE"); on = !(e && e[0] == '0'); }   /* default ON since C225 tests; =0 off */
    return on;
}
static void c225_pass_close(void) {
    if (s_c225_pass_open) { p_vkCmdEndRenderPass(s_work_cb); s_c225_pass_open = 0; }
}
static VkCommandBuffer begin_oneshot_raw(void);
static VkCommandBuffer begin_oneshot(void) {
    VkCommandBuffer cb = begin_oneshot_raw();
    c225_pass_close();
    return cb;
}
static VkCommandBuffer begin_oneshot_raw(void) {
    s_perf_cur.oneshots++;
    if (s_work_cb) return s_work_cb;
    VkCommandBuffer cb = c761_take();   /* C761 (#289): off = a new buffer, as before */
    if (!cb) return VK_NULL_HANDLE;
    s_wp_used[s_wp] = 1;
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    p_vkBeginCommandBuffer(cb, &bi);
    s_work_cb = cb;
    return cb;
}

/* Finish a logical operation but keep the shared command buffer open. */
static void end_oneshot(VkCommandBuffer cb) {
    (void)cb;
    s_work_pending = 1;
}

static void flush_work(void) {
    if (!s_work_cb) return;
    c225_pass_close();
    if (s_c1010_dead) { p_vkEndCommandBuffer(s_work_cb); s_work_cb = VK_NULL_HANDLE; return; }   /* C1010 */
    p_vkEndCommandBuffer(s_work_cb);
    VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1;
    si.pCommandBuffers = &s_work_cb;
    uint64_t wsub_start = SDL_GetPerformanceCounter();
    {
        const VkResult wr = p_vkQueueSubmit(s_queue, 1, &si, VK_NULL_HANDLE);
        if (c1010_on()) c1010_check(wr, "work");
        if (s_c1010.sub > s_c1010.max_sub) s_c1010.max_sub = s_c1010.sub;
        s_c1010.sub = 0.0;
    }
    c647_note(C647_K_WSUB, perf_elapsed_us(wsub_start));   /* C647 (#220) */
    s_perf_cur.submits++;
    s_work_cb = VK_NULL_HANDLE;
}

/* Defer a staging buffer's destruction until the queue is next idle (its
 * copy may still be in flight). */
static void defer_staging(VkBuffer buf, VkDeviceMemory mem) {
    if (s_pending_n >= PENDING_STAGING_MAX)
        vk_gpu_sync_internal();   /* ring full mid-frame: drain so we never leak */
    s_pending_buf[s_pending_n] = buf; s_pending_mem[s_pending_n] = mem; s_pending_wp[s_pending_n] = (uint8_t)s_wp;
    s_pending_n++;
}

/* Drain all submitted work, then reclaim the work-CB pool and deferred staging.
 * The single sync point for the deferred-submit model. */
static void vk_gpu_sync_internal(void) {
    s_perf_cur.syncs++;
    flush_work();
    if (s_work_pending) {
        uint64_t wait_start = SDL_GetPerformanceCounter();
        if (c1010_on()) c1010_idle("sync"); else
        p_vkQueueWaitIdle(s_queue);
        s_perf_cur.wait_us += perf_elapsed_us(wait_start);
        c647_note(C647_K_WAIT, perf_elapsed_us(wait_start));   /* C647 (#220) */
        /* RELEASE_RESOURCES returns the pool's memory; the buffer OBJECTS stay
         * allocated after any reset (C761: begin_oneshot reuses them). */
        for (int i = 0; i < 2; i++)   /* C205 item 3: both epoch pools (queue idle) */
            if (!s_c1010_dead && s_work_pools[i] && (s_wp_used[i] || i == s_wp))
                c761_reset_pool(i);
        s_wp_used[0] = s_wp_used[1] = 0;
        s_wp_busy[0] = s_wp_busy[1] = 0;
        s_work_pending = 0;
    }
    s_seq_done = s_seq_now;           /* C205 item 6: queue idle, every async readback finished */
    for (int i = 0; i < s_pending_n; i++) {
        staging_release(s_pending_buf[i], s_pending_mem[i]);
    }
    s_pending_n = 0;
    s_ds_blit_idx = 0;
    s_prev_live = 0;                  /* C205 item 3: queue idle, every ring range free */
    c205_ring_reset(&s_ring_v); c205_ring_reset(&s_ring_t); c205_ring_reset(&s_ring_ds);
    /* Queue idle: every submitted draw has consumed its vertex-buffer region,
     * so recycle the sub-allocation cursors. An OPEN (unflushed) batch's
     * vertices move to offset 0 so its eventual draw stays contiguous. */
    if (s_vmap) {
        if (s_vcount && s_vbase)
            memmove(s_vmap, s_vmap + s_vbase, (size_t)s_vcount * sizeof(Vert));
        s_vbase = 0;
    }
    if (s_tmap) {
        if (s_tcount && s_tbase)
            memmove(s_tmap, s_tmap + s_tbase, (size_t)s_tcount * sizeof(TexVert));
        s_tbase = 0;
    }
}
#define gpu_sync() vk_gpu_sync_internal()

/* C205 item 3: wait until epoch pool i's work is done (its present fence), then reset the pool and release its staging. */
static void c205_pool_wait(int i) {
    if (s_wp_busy[i]) {
        uint32_t f = s_wp_fence[i];
        if (s_fence_gen[f] == s_wp_gen[i]) {     /* else that fence was waited before its reuse: already done */
            uint64_t t0 = SDL_GetPerformanceCounter();
            if (c1010_on()) c1010_wait_fence(s_fence[f], "picture"); else
            p_vkWaitForFences(s_dev, 1, &s_fence[f], VK_TRUE, UINT64_MAX);
            s_perf_cur.wait_us += perf_elapsed_us(t0);
            c647_note(C647_K_WAIT, perf_elapsed_us(t0));   /* C647 (#220) */
        }
        s_wp_busy[i] = 0;
        if (s_wp_seq_end[i] > s_seq_done) s_seq_done = s_wp_seq_end[i];   /* C205 item 6 */
    }
    if (s_wp_used[i]) {
        if (!s_c1010_dead) c761_reset_pool(i);
        s_wp_used[i] = 0;
    }
    int n = 0;
    for (int k = 0; k < s_pending_n; k++) {
        if (s_pending_wp[k] == (uint8_t)i) { staging_release(s_pending_buf[k], s_pending_mem[k]); continue; }
        s_pending_buf[n] = s_pending_buf[k]; s_pending_mem[n] = s_pending_mem[k]; s_pending_wp[n] = s_pending_wp[k]; n++;
    }
    s_pending_n = n;
}
/* The previous epoch (other pool) is finished: its ring ranges become free. */
static void c205_wait_prev(void) {
    if (!s_prev_live) return;
    c205_pool_wait(s_wp ^ 1);
    s_prev_live = 0;
}
/* Ring full: free the previous epoch's range, then try the next lap; 0 = caller must gpu_sync. */
static int c205_ring_room(C205Ring *r, uint32_t need) {
    if (!c205_nowait()) return 0;
    if (c205_ring_wrap(r, need)) return 1;
    if (!s_prev_live) return 0;
    c205_wait_prev();
    return c205_ring_wrap(r, need);
}
/* Called right after the present submit `fr`: close the epoch (its work was flushed before that submit) and open the
 * next one on the other pool, once that pool's epoch (two presents ago) has finished. */
static void c205_epoch_end(uint32_t fr) {
    s_wp_busy[s_wp] = 1; s_wp_fence[s_wp] = fr; s_wp_gen[s_wp] = s_fence_gen[fr];
    s_wp_seq_end[s_wp] = s_seq_now;
    s_ring_v.ep_prev = s_ring_v.ep_cur;   s_ring_v.ep_cur = s_ring_v.lap + s_vbase + s_vcount;
    s_ring_t.ep_prev = s_ring_t.ep_cur;   s_ring_t.ep_cur = s_ring_t.lap + s_tbase + s_tcount;
    s_ring_ds.ep_prev = s_ring_ds.ep_cur; s_ring_ds.ep_cur = s_ring_ds.lap + (uint32_t)s_ds_blit_idx;
    int n = s_wp ^ 1;
    c205_pool_wait(n);           /* two epochs ago: normally long finished */
    s_wp = n; s_work_pool = s_work_pools[n];
    s_prev_live = 1;
}

/* Image layout transition (full subresource, color aspect). */
static void img_barrier(VkCommandBuffer cb, VkImage img,
                        VkImageLayout from, VkImageLayout to,
                        VkAccessFlags src_access, VkAccessFlags dst_access,
                        VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage) {
    VkImageMemoryBarrier b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;
    b.srcAccessMask = src_access; b.dstAccessMask = dst_access;
    p_vkCmdPipelineBarrier(cb, src_stage, dst_stage, 0, 0, NULL, 0, NULL, 1, &b);
}

/* Map a layout to its (access mask, pipeline stage) for barriers. */
static void layout_access(VkImageLayout l, VkAccessFlags *acc, VkPipelineStageFlags *stage) {
    switch (l) {
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            *acc = VK_ACCESS_TRANSFER_READ_BIT;  *stage = VK_PIPELINE_STAGE_TRANSFER_BIT; break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            *acc = VK_ACCESS_TRANSFER_WRITE_BIT; *stage = VK_PIPELINE_STAGE_TRANSFER_BIT; break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            *acc = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            *stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            /* sampled in both the fragment (textured draw) and compute (pack)
             * stages, so cover all commands rather than guess a single stage. */
            *acc = VK_ACCESS_SHADER_READ_BIT; *stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; break;
        case VK_IMAGE_LAYOUT_GENERAL:
            *acc = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            *stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; break;
        default:
            *acc = 0; *stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT; break;
    }
}

/* Transition an arbitrary color-aspect image to `want` on cb, tracking layout
 * through *cur. */
static void img_to(VkCommandBuffer cb, VkImage img, VkImageLayout *cur, VkImageLayout want) {
    if (*cur == want) return;
    VkAccessFlags sa, da; VkPipelineStageFlags ss, ds;
    layout_access(*cur, &sa, &ss);
    layout_access(want, &da, &ds);
    img_barrier(cb, img, *cur, want, sa, da, ss, ds);
    *cur = want;
}

/* Transition the VRAM image to `want` on cb, tracking its current layout. */
static void vram_to(VkCommandBuffer cb, VkImageLayout want) {
    img_to(cb, s_vram_img, &s_vram_layout, want);
}

/* ---- loader bring-up --------------------------------------------------- */
static int load_global_funcs(void) {
#define LOAD(n) p_##n = (PFN_##n)p_vkGetInstanceProcAddr(NULL, #n); if (!p_##n) return vk_die("missing " #n);
    VK_GLOBAL_FUNCS(LOAD)
#undef LOAD
    return 1;
}
static int load_instance_funcs(void) {
#define LOAD(n) p_##n = (PFN_##n)p_vkGetInstanceProcAddr(s_instance, #n); if (!p_##n) return vk_die("missing " #n);
    VK_INSTANCE_FUNCS(LOAD)
#undef LOAD
    p_vkGetDeviceProcAddr = (PFN_vkGetDeviceProcAddr)
        p_vkGetInstanceProcAddr(s_instance, "vkGetDeviceProcAddr");
    return p_vkGetDeviceProcAddr ? 1 : vk_die("missing vkGetDeviceProcAddr");
}
/* C205 item 2 (driver_personal, Infrastructure #24): a VkPipelineCache on disk for ours' lazily created pipelines (was
 * VK_NULL_HANDLE: every first use of a blend / topology / program combination compiled during play = a hitch). File
 * <host_c205_cache_dir>/ours_<vendor>_<device>_<pipelineCacheUUID>.bin = the driver's blob; its Vulkan header is checked
 * against this GPU before use. Saved 180 presents after the last new pipeline and at shutdown (temp file + rename).
 * PSX_VK_CACHE=0: in-memory cache only. Host-only. */
static VkPipelineCache s_pcache = VK_NULL_HANDLE;
static int s_pcache_tried, s_pcache_dirty;
static unsigned s_pcache_quiet;
static char s_pcache_path[1100];
static VkPipelineCache vk_pcache(void);
static void vk_pcache_save(void);

static int load_device_funcs(void) {
#define LOAD(n) p_##n = (PFN_##n)p_vkGetDeviceProcAddr(s_dev, #n); if (!p_##n) return vk_die("missing " #n);
    VK_DEVICE_FUNCS(LOAD)
#undef LOAD
    return 1;
}

/* ---- instance / device / swapchain ------------------------------------- */
static int create_instance(void) {
    unsigned ext_count = 0;
#if defined(PSX_SDL3)
    const char *const *sdl_exts = SDL_Vulkan_GetInstanceExtensions(&ext_count);
    if (!sdl_exts)
        return vk_die("SDL_Vulkan_GetInstanceExtensions failed");
    const char *exts[16];
    if (ext_count > 16) ext_count = 16;
    for (unsigned i = 0; i < ext_count; ++i) exts[i] = sdl_exts[i];
#else
    if (!SDL_Vulkan_GetInstanceExtensions(s_win, &ext_count, NULL))
        return vk_die("SDL_Vulkan_GetInstanceExtensions(count) failed");
    const char *exts[16];
    if (ext_count > 16) ext_count = 16;
    if (!SDL_Vulkan_GetInstanceExtensions(s_win, &ext_count, exts))
        return vk_die("SDL_Vulkan_GetInstanceExtensions(list) failed");
#endif

    VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = "psxrecomp";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ci = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = ext_count;
    ci.ppEnabledExtensionNames = exts;
    if (p_vkCreateInstance(&ci, NULL, &s_instance) != VK_SUCCESS)
        return vk_die("vkCreateInstance failed");
    return 1;
}

static int pick_device(void) {
    uint32_t n = 0;
    p_vkEnumeratePhysicalDevices(s_instance, &n, NULL);
    if (!n) return vk_die("no Vulkan physical devices");
    if (n > 8) n = 8;
    VkPhysicalDevice devs[8];
    p_vkEnumeratePhysicalDevices(s_instance, &n, devs);

    /* Prefer a discrete GPU with a graphics+present queue family. */
    VkPhysicalDevice best = VK_NULL_HANDLE; uint32_t best_fam = 0; int best_score = -1;
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties pr; p_vkGetPhysicalDeviceProperties(devs[i], &pr);
        uint32_t qn = 0; p_vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, NULL);
        if (qn > 16) qn = 16;
        VkQueueFamilyProperties qf[16];
        p_vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, qf);
        for (uint32_t f = 0; f < qn; f++) {
            VkBool32 present = VK_FALSE;
            p_vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], f, s_surface, &present);
            if ((qf[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
                int score = (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) ? 2 : 1;
                {   /* driver_personal C201: PSX_VK_GPU=<part of the name> picks that GPU (test aid; the default
                     * stays: discrete first). Our renderer and the Beetle variant share this device. */
                    const char *want = getenv("PSX_VK_GPU");
                    if (want && *want && strstr(pr.deviceName, want)) score = 3;
                }
                if (score > best_score) { best_score = score; best = devs[i]; best_fam = f; }
                break;
            }
        }
    }
    if (best == VK_NULL_HANDLE) return vk_die("no graphics+present queue family");
    s_phys = best; s_qfam = best_fam;
    p_vkGetPhysicalDeviceMemoryProperties(s_phys, &s_memprops);
    VkPhysicalDeviceProperties pr; p_vkGetPhysicalDeviceProperties(s_phys, &pr);
    fprintf(stdout, "psxrecomp: vulkan: device = %s\n", pr.deviceName);
    {   /* driver_personal C201: reported by host_prof + the start log (shared with the Beetle variant) */
        extern void host_c201_set_gpu(const char *api, const char *name);
        char g[320]; snprintf(g, sizeof g, "%s (%s; %u Vulkan devices)", pr.deviceName,
                              pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? "discrete" :
                              pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "integrated" : "other",
                              (unsigned)n);
        host_c201_set_gpu("vulkan", g);
    }
    return 1;
}

static int create_device(void) {
    float prio = 1.0f;
    VkDeviceQueueCreateInfo q = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    q.queueFamilyIndex = s_qfam; q.queueCount = 1; q.pQueuePriorities = &prio;
    const char *dev_exts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo ci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    ci.queueCreateInfoCount = 1; ci.pQueueCreateInfos = &q;
    ci.enabledExtensionCount = 1; ci.ppEnabledExtensionNames = dev_exts;
    if (p_vkCreateDevice(s_phys, &ci, NULL, &s_dev) != VK_SUCCESS)
        return vk_die("vkCreateDevice failed");
    if (!load_device_funcs()) return 0;
    p_vkGetDeviceQueue(s_dev, s_qfam, 0, &s_queue);
    return 1;
}

static VkPresentModeKHR choose_present_mode(void) {
    uint32_t n = 0;
    p_vkGetPhysicalDeviceSurfacePresentModesKHR(s_phys, s_surface, &n, NULL);
    if (n > 8) n = 8;
    VkPresentModeKHR modes[8];
    p_vkGetPhysicalDeviceSurfacePresentModesKHR(s_phys, s_surface, &n, modes);
    /* The frontend already owns frame cadence. Prefer MAILBOX for tear-free
     * delivery so FIFO does not introduce a second blocking pacer. */
    VkPresentModeKHR want = (s_present_mode_req == 0)
                          ? VK_PRESENT_MODE_IMMEDIATE_KHR
                          : VK_PRESENT_MODE_MAILBOX_KHR;
    for (uint32_t i = 0; i < n; i++) if (modes[i] == want) return want;
    return VK_PRESENT_MODE_FIFO_KHR;  /* always supported */
}

static int create_swapchain(void) {
    VkSurfaceCapabilitiesKHR caps;
    const VkResult c1010_cr = p_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(s_phys, s_surface, &caps);
    if (c1010_on() && c1010_cr != VK_SUCCESS) { if (s_c1010_surf != 2) s_c1010_surf = 1; return 0; }   /* C1010: caps holds nothing */

    uint32_t fn = 0;
    p_vkGetPhysicalDeviceSurfaceFormatsKHR(s_phys, s_surface, &fn, NULL);
    if (c1010_on() && !fn) { if (s_c1010_surf != 2) s_c1010_surf = 1; return 0; }
    if (fn > 16) fn = 16;
    VkSurfaceFormatKHR fmts[16];
    p_vkGetPhysicalDeviceSurfaceFormatsKHR(s_phys, s_surface, &fn, fmts);
    VkSurfaceFormatKHR chosen = fmts[0];
    for (uint32_t i = 0; i < fn; i++) {
        if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM &&
            fmts[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { chosen = fmts[i]; break; }
    }
    s_sc_format = chosen.format;

    VkExtent2D ext = caps.currentExtent;
    if (ext.width == 0xFFFFFFFFu) {
        int w = 0, h = 0;
#if defined(PSX_SDL3)
        SDL_GetWindowSizeInPixels(s_win, &w, &h);
#else
        SDL_Vulkan_GetDrawableSize(s_win, &w, &h);
#endif
        ext.width = (uint32_t)w; ext.height = (uint32_t)h;
    }
    /* C818: clamp to the surface limits (no-op where currentExtent is defined); 0 x 0 = minimised: no swapchain for now */
    if (caps.maxImageExtent.width && ext.width > caps.maxImageExtent.width) ext.width = caps.maxImageExtent.width;
    if (caps.maxImageExtent.height && ext.height > caps.maxImageExtent.height) ext.height = caps.maxImageExtent.height;
    if (ext.width < caps.minImageExtent.width) ext.width = caps.minImageExtent.width;
    if (ext.height < caps.minImageExtent.height) ext.height = caps.minImageExtent.height;
    if (c818_zero_test()) ext.width = ext.height = 0;   /* test aid: a minimised window's surface */
    static int c818_raw_told;
    const char *c818_rawe = getenv("PSX_C818_ZERO_RAW_TEST");
    const int c818_raw = c818_rawe && *c818_rawe == '1' && !c818_raw_told && (ext.width == 0 || ext.height == 0);
    if ((ext.width == 0 || ext.height == 0) && !c818_raw) {
        if (!s_c818_paused) fprintf(stdout, "psxrecomp: vulkan: window has no size (minimised): presents paused (C818)\n"), fflush(stdout);
        s_c818_paused = 1;
        return 0;
    }
    s_sc_extent = ext;

    uint32_t img_count = caps.minImageCount + 1;
    if (caps.maxImageCount && img_count > caps.maxImageCount) img_count = caps.maxImageCount;

    VkSwapchainCreateInfoKHR ci = { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = s_surface;
    ci.minImageCount = img_count;
    ci.imageFormat = chosen.format;
    ci.imageColorSpace = chosen.colorSpace;
    ci.imageExtent = ext;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    /* driver_personal C198: TRANSFER_SRC where offered, so present_shot can read the composed frame back. */
    s_sc_readable = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    if (s_sc_readable) ci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    ci.presentMode = choose_present_mode();
    ci.clipped = VK_TRUE;
    if (c818_raw) {   /* C818 test aid: what the old code asked the driver for (a 0 x 0 swapchain) */
        c818_raw_told = 1;
        VkSwapchainKHR t = VK_NULL_HANDLE;
        VkResult rr = p_vkCreateSwapchainKHR(s_dev, &ci, NULL, &t);
        fprintf(stdout, "psxrecomp: vulkan: C818 raw test: vkCreateSwapchainKHR(%ux%u) = %d, handle %s (old code: s_swapchain = this, next acquire on it)\n",
                ext.width, ext.height, (int)rr, t ? "set" : "NULL"); fflush(stdout);
        if (rr == VK_SUCCESS && t) p_vkDestroySwapchainKHR(s_dev, t, NULL);
        s_swapchain = VK_NULL_HANDLE; s_c818_paused = 1;
        return 0;
    }
    if (p_vkCreateSwapchainKHR(s_dev, &ci, NULL, &s_swapchain) != VK_SUCCESS) {
        s_swapchain = VK_NULL_HANDLE;   /* C818: never acquire on what a failed create left behind */
        if (c1010_on() && s_surface) { if (s_c1010_surf != 2) s_c1010_surf = 1; return 0; }
        return vk_die("vkCreateSwapchainKHR failed");
    }
    if (s_c818_paused) fprintf(stdout, "psxrecomp: vulkan: swapchain recreated %ux%u: presents resumed (C818)\n", ext.width, ext.height), fflush(stdout);
    s_c818_paused = 0;

    s_sc_count = 0;
    p_vkGetSwapchainImagesKHR(s_dev, s_swapchain, &s_sc_count, NULL);
    if (s_sc_count > 8) s_sc_count = 8;
    p_vkGetSwapchainImagesKHR(s_dev, s_swapchain, &s_sc_count, s_sc_images);
    if (c647_flags() & 1)   /* C647 (#220) diagnostic: what the present path is built on */
        fprintf(stdout, "psxrecomp: C647 vk swapchain: present mode %d (0 immediate, 1 mailbox, 2 fifo), %u images (min %u), %ux%u\n",
                (int)ci.presentMode, s_sc_count, caps.minImageCount, ext.width, ext.height);
    return 1;
}

static void destroy_swapchain(void) {
    if (s_swapchain) { p_vkDestroySwapchainKHR(s_dev, s_swapchain, NULL); s_swapchain = VK_NULL_HANDLE; }
}

static int create_sync(void) {
    VkCommandBufferAllocateInfo ai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    ai.commandPool = s_cmd_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = VK_FRAMES;
    if (p_vkAllocateCommandBuffers(s_dev, &ai, s_cmd) != VK_SUCCESS)
        return vk_die("vkAllocateCommandBuffers failed");
    VkSemaphoreCreateInfo si = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    VkFenceCreateInfo fi = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (int i = 0; i < VK_FRAMES; i++) {
        if (p_vkCreateSemaphore(s_dev, &si, NULL, &s_sem_acquire[i]) != VK_SUCCESS ||
            p_vkCreateSemaphore(s_dev, &si, NULL, &s_sem_render[i]) != VK_SUCCESS ||
            p_vkCreateFence(s_dev, &fi, NULL, &s_fence[i]) != VK_SUCCESS)
            return vk_die("sync object creation failed");
    }
    if (c1010_on()) {
        VkFenceCreateInfo nf = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        ai.commandBufferCount = 1;
        int bad = p_vkCreateFence(s_dev, &nf, NULL, &s_c1010_fence) != VK_SUCCESS || p_vkAllocateCommandBuffers(s_dev, &ai, &s_c1010_sink) != VK_SUCCESS;
        for (int i = 0; i < 8; i++) bad |= p_vkCreateSemaphore(s_dev, &si, NULL, &s_sem_img[i]) != VK_SUCCESS;
        if (bad) return vk_die("sync object creation failed (C1010)");
        s_c1010_dead = 0;
    }
    return 1;
}

/* The VRAM image: RGBA8, transfer src+dst (fills via clear, copies, present
 * blit) + color attachment (geometry, Phase 2). Created in UNDEFINED, cleared
 * to black, left in TRANSFER_SRC_OPTIMAL between frames. */
static int create_vram_image(void) {
    VkImageCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ci.extent.width = VRAM_W * s_scale;
    ci.extent.height = VRAM_H * s_scale;
    ci.extent.depth = 1;
    ci.mipLevels = 1; ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (p_vkCreateImage(s_dev, &ci, NULL, &s_vram_img) != VK_SUCCESS)
        return vk_die("vram image create failed");

    VkMemoryRequirements req; p_vkGetImageMemoryRequirements(s_dev, s_vram_img, &req);
    VkMemoryAllocateInfo mi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    mi.allocationSize = req.size;
    mi.memoryTypeIndex = find_mem_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mi.memoryTypeIndex == UINT32_MAX) return vk_die("no device-local memory");
    if (p_vkAllocateMemory(s_dev, &mi, NULL, &s_vram_mem) != VK_SUCCESS)
        return vk_die("vram memory alloc failed");
    p_vkBindImageMemory(s_dev, s_vram_img, s_vram_mem, 0);

    /* Clear to black and park in TRANSFER_SRC_OPTIMAL. */
    VkCommandBuffer cb = begin_oneshot();
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue black = {{0,0,0,0}};
    VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    p_vkCmdClearColorImage(cb, s_vram_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    end_oneshot(cb);
    return 1;
}

/* ---- geometry pipeline (Phase 2) --------------------------------------- */
static VkShaderModule make_module(const uint32_t *code, uint32_t size) {
    VkShaderModuleCreateInfo ci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    ci.codeSize = size; ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    p_vkCreateShaderModule(s_dev, &ci, NULL, &m);
    return m;
}

/* ---- push-constant blocks (must match the shaders' layouts) ------------- */
typedef struct { float shift, xoff, xhalf; } GeoPush;          /* 12 bytes */
typedef struct {
    float shift, xoff, xhalf;        /* 0,4,8 */
    int   semipass, maskset, filter; /* 12,16,20 */
    int   _pad[2];                   /* 24,28 -> ivec4 16-byte align */
    int   twin[4];                   /* 32..47 */
} TexPush;                           /* 48 bytes */
typedef struct {
    float shift;        /* 0 */
    int   stp_pass;     /* 4 */
    int   maskset;      /* 8 */
    int   src_div;      /* 12 */
    int   src_off[2];   /* 16,20 */
    int   _pad[2];      /* 24,28 -> ivec4 16-byte align */
    int   rect[4];      /* 32..47: x0,y0,x1,y1 native px */
} BlitPush;             /* 48 bytes */
typedef struct { int scale, off_x, off_y; } PackPush;          /* 12 bytes */

/* Create a device-local image + view (color aspect by default). */
static int make_image(VkFormat fmt, int w, int h, VkImageUsageFlags usage,
                      VkImageAspectFlags aspect,
                      VkImage *img, VkDeviceMemory *mem, VkImageView *view) {
    VkImageCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt;
    ci.extent.width = w; ci.extent.height = h; ci.extent.depth = 1;
    ci.mipLevels = 1; ci.arrayLayers = 1; ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (p_vkCreateImage(s_dev, &ci, NULL, img) != VK_SUCCESS) return vk_die("image create failed");
    VkMemoryRequirements req; p_vkGetImageMemoryRequirements(s_dev, *img, &req);
    VkMemoryAllocateInfo mi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    mi.allocationSize = req.size;
    mi.memoryTypeIndex = find_mem_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mi.memoryTypeIndex == UINT32_MAX || p_vkAllocateMemory(s_dev, &mi, NULL, mem) != VK_SUCCESS)
        return vk_die("image memory alloc failed");
    p_vkBindImageMemory(s_dev, *img, *mem, 0);
    if (view) {
        VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = *img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
        vi.subresourceRange.aspectMask = aspect;
        vi.subresourceRange.levelCount = 1; vi.subresourceRange.layerCount = 1;
        if (p_vkCreateImageView(s_dev, &vi, NULL, view) != VK_SUCCESS)
            return vk_die("image view failed");
    }
    return 1;
}

static VkFormat choose_ds_format(void) {
    VkFormat cand[2] = { VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT };
    for (int i = 0; i < 2; i++) {
        VkFormatProperties fp; p_vkGetPhysicalDeviceFormatProperties(s_phys, cand[i], &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
            return cand[i];
    }
    return VK_FORMAT_D24_UNORM_S8_UINT;
}

static int create_buffer_mapped(VkDeviceSize size, VkBuffer *buf, VkDeviceMemory *mem, void **map) {
    VkBufferCreateInfo bci = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = size; bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (p_vkCreateBuffer(s_dev, &bci, NULL, buf) != VK_SUCCESS) return vk_die("vertex buffer failed");
    VkMemoryRequirements req; p_vkGetBufferMemoryRequirements(s_dev, *buf, &req);
    VkMemoryAllocateInfo mi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    mi.allocationSize = req.size;
    mi.memoryTypeIndex = find_mem_type(req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mi.memoryTypeIndex == UINT32_MAX || p_vkAllocateMemory(s_dev, &mi, NULL, mem) != VK_SUCCESS)
        return vk_die("vertex buffer memory failed");
    p_vkBindBufferMemory(s_dev, *buf, *mem, 0);
    p_vkMapMemory(s_dev, *mem, 0, size, 0, map);
    return 1;
}

/* Build all render targets, samplers, descriptors, pipeline layouts and the
 * pack compute pipeline. Graphics pipelines are built lazily by get_pipeline. */
static int create_render_targets(void) {
    int S = s_scale;

    /* RGBA8 hr render-target view */
    VkImageViewCreateInfo vv = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vv.image = s_vram_img; vv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vv.format = VK_FORMAT_R8G8B8A8_UNORM;
    vv.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vv.subresourceRange.levelCount = 1; vv.subresourceRange.layerCount = 1;
    if (p_vkCreateImageView(s_dev, &vv, NULL, &s_vram_view) != VK_SUCCESS)
        return vk_die("vram image view failed");

    /* Native raw mirror (sampled + storage), depth/stencil, scratch, upload. */
    if (!make_image(VK_FORMAT_R16_UINT, VRAM_W, VRAM_H,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT, &s_raw_img, &s_raw_mem, &s_raw_view)) return 0;
    s_ds_format = choose_ds_format();
    if (!make_image(s_ds_format, VRAM_W * S, VRAM_H * S,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | (c1010_on() ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0u),   /* C1010: it is cleared with a transfer command below */
                    c648_cover_on() ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT) : VK_IMAGE_ASPECT_STENCIL_BIT,
                    &s_ds_img, &s_ds_mem, &s_ds_view)) return 0;
    if (!make_image(VK_FORMAT_R8G8B8A8_UNORM, VRAM_W * S, VRAM_H * S,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT, &s_scratch_img, &s_scratch_mem, &s_scratch_view)) return 0;
    if (!make_image(VK_FORMAT_R8G8B8A8_UNORM, VRAM_W, VRAM_H,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT, &s_up_img, &s_up_mem, &s_up_view)) return 0;

    /* Clear raw mirror to 0 (park sampled) and stencil to 0 (park attachment). */
    {
        VkCommandBuffer cb = begin_oneshot();
        img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue zero = {{0,0,0,0}};
        VkImageSubresourceRange crng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        p_vkCmdClearColorImage(cb, s_raw_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &crng);
        img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        VkImageMemoryBarrier db = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        db.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; db.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        db.srcQueueFamilyIndex = db.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        db.image = s_ds_img; db.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        db.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT | (c648_cover_on() ? VK_IMAGE_ASPECT_DEPTH_BIT : 0);
        db.subresourceRange.levelCount = 1; db.subresourceRange.layerCount = 1;
        p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               0, 0, NULL, 0, NULL, 1, &db);
        VkClearDepthStencilValue dsv = { c648_cover_on() ? 1.0f : 0.0f, 0 };   /* C648: coverage starts empty */
        VkImageSubresourceRange srng = { VK_IMAGE_ASPECT_STENCIL_BIT | (c648_cover_on() ? VK_IMAGE_ASPECT_DEPTH_BIT : 0), 0, 1, 0, 1 };
        p_vkCmdClearDepthStencilImage(cb, s_ds_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dsv, 1, &srng);
        db.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        db.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        db.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        db.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 0, NULL, 0, NULL, 1, &db);
        end_oneshot(cb);
    }

    /* Render pass: color (hr, load/store) + depth-stencil (stencil load/store). */
    VkAttachmentDescription att[2] = {0};
    att[0].format = VK_FORMAT_R8G8B8A8_UNORM; att[0].samples = VK_SAMPLE_COUNT_1_BIT;
    att[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; att[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; att[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att[1].format = s_ds_format; att[1].samples = VK_SAMPLE_COUNT_1_BIT;
    att[1].loadOp = c648_cover_on() ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE;     /* C648 coverage */
    att[1].storeOp = c648_cover_on() ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD; att[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
    att[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    att[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference cref = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference dref = { 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub = {0};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1; sub.pColorAttachments = &cref;
    sub.pDepthStencilAttachment = &dref;
    VkRenderPassCreateInfo rpi = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
    rpi.attachmentCount = 2; rpi.pAttachments = att;
    rpi.subpassCount = 1; rpi.pSubpasses = &sub;
    if (p_vkCreateRenderPass(s_dev, &rpi, NULL, &s_rpass) != VK_SUCCESS)
        return vk_die("render pass failed");

    VkImageView fbviews[2] = { s_vram_view, s_ds_view };
    VkFramebufferCreateInfo fi = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
    fi.renderPass = s_rpass; fi.attachmentCount = 2; fi.pAttachments = fbviews;
    fi.width = VRAM_W * S; fi.height = VRAM_H * S; fi.layers = 1;
    if (p_vkCreateFramebuffer(s_dev, &fi, NULL, &s_fbo) != VK_SUCCESS)
        return vk_die("framebuffer failed");

    /* Nearest sampler (texelFetch ignores filtering/addressing, but a combined
     * image sampler still needs one). */
    VkSamplerCreateInfo sci = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    if (p_vkCreateSampler(s_dev, &sci, NULL, &s_samp) != VK_SUCCESS) return vk_die("sampler failed");

    /* Descriptor set layouts. */
    {
        VkDescriptorSetLayoutBinding b = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                           VK_SHADER_STAGE_FRAGMENT_BIT, NULL };
        VkDescriptorSetLayoutCreateInfo ci = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        ci.bindingCount = 1; ci.pBindings = &b;
        VkDescriptorSetLayoutBinding tb[2] = { b, b };   /* C334: binding 1 = the full-size texture index image */
        tb[1].binding = 1;
        VkDescriptorSetLayoutCreateInfo tci = ci; tci.bindingCount = 2; tci.pBindings = tb;
        if (p_vkCreateDescriptorSetLayout(s_dev, &tci, NULL, &s_dsl_tex) != VK_SUCCESS) return vk_die("dsl tex");
        if (p_vkCreateDescriptorSetLayout(s_dev, &ci, NULL, &s_dsl_blit) != VK_SUCCESS) return vk_die("dsl blit");
        VkDescriptorSetLayoutBinding pb[2] = {
            { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL },
            { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          1, VK_SHADER_STAGE_COMPUTE_BIT, NULL } };
        ci.bindingCount = 2; ci.pBindings = pb;
        if (p_vkCreateDescriptorSetLayout(s_dev, &ci, NULL, &s_dsl_pack) != VK_SUCCESS) return vk_die("dsl pack");
    }

    /* Descriptor pool + sets: ds_tex (1) + ds_pack (1) + blit ring (BLIT_DESC_RING). */
    {
        const int c565x = c565_cache_max(0) > STAGING_CACHE_MAX ? 1 : 0;   /* C565: + the fixed upload-blit set */
        VkDescriptorPoolSize sizes[2] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, BLIT_DESC_RING + 3 + c565x },   /* + C334 binding */
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          1 } };
        VkDescriptorPoolCreateInfo pci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pci.maxSets = BLIT_DESC_RING + 2 + c565x; pci.poolSizeCount = 2; pci.pPoolSizes = sizes;
        if (p_vkCreateDescriptorPool(s_dev, &pci, NULL, &s_dpool) != VK_SUCCESS) return vk_die("desc pool");
        VkDescriptorSetLayout layouts[2] = { s_dsl_tex, s_dsl_pack };
        VkDescriptorSet *sets[2] = { &s_ds_tex, &s_ds_pack };
        for (int i = 0; i < 2; i++) {
            VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            ai.descriptorPool = s_dpool; ai.descriptorSetCount = 1; ai.pSetLayouts = &layouts[i];
            if (p_vkAllocateDescriptorSets(s_dev, &ai, sets[i]) != VK_SUCCESS) return vk_die("desc set alloc");
        }
        for (int i = 0; i < BLIT_DESC_RING; i++) {
            VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            ai.descriptorPool = s_dpool; ai.descriptorSetCount = 1; ai.pSetLayouts = &s_dsl_blit;
            if (p_vkAllocateDescriptorSets(s_dev, &ai, &s_ds_blit_ring[i]) != VK_SUCCESS) return vk_die("blit set alloc");
        }
        s_ds_up_c565 = VK_NULL_HANDLE;
        if (c565x) {   /* C565: the upload flush's blit always samples s_up_view - one set, written once, no ring slot per flush */
            VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            ai.descriptorPool = s_dpool; ai.descriptorSetCount = 1; ai.pSetLayouts = &s_dsl_blit;
            if (p_vkAllocateDescriptorSets(s_dev, &ai, &s_ds_up_c565) == VK_SUCCESS) {
                VkDescriptorImageInfo uii = { s_samp, s_up_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
                VkWriteDescriptorSet uw = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
                uw.dstSet = s_ds_up_c565; uw.dstBinding = 0; uw.descriptorCount = 1;
                uw.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; uw.pImageInfo = &uii;
                p_vkUpdateDescriptorSets(s_dev, 1, &uw, 0, NULL);
            } else s_ds_up_c565 = VK_NULL_HANDLE;
        }
        /* ds_tex: raw mirror sampled. ds_pack: hr sampled + raw storage. */
        VkDescriptorImageInfo raw_smp = { s_samp, s_raw_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo hr_smp  = { s_samp, s_vram_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo raw_st  = { VK_NULL_HANDLE, s_raw_view, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w[3] = {0};
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[0].dstSet = s_ds_tex; w[0].dstBinding = 0;
        w[0].descriptorCount = 1; w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[0].pImageInfo = &raw_smp;
        w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[1].dstSet = s_ds_pack; w[1].dstBinding = 0;
        w[1].descriptorCount = 1; w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[1].pImageInfo = &hr_smp;
        w[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[2].dstSet = s_ds_pack; w[2].dstBinding = 1;
        w[2].descriptorCount = 1; w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w[2].pImageInfo = &raw_st;
        p_vkUpdateDescriptorSets(s_dev, 3, w, 0, NULL);
    }

    /* Pipeline layouts. */
    {
        VkPushConstantRange pr;
        VkPipelineLayoutCreateInfo li = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT; pr.offset = 0; pr.size = sizeof(GeoPush);
        li.pushConstantRangeCount = 1; li.pPushConstantRanges = &pr;
        if (p_vkCreatePipelineLayout(s_dev, &li, NULL, &s_pl_geo) != VK_SUCCESS) return vk_die("pl geo");
        pr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT; pr.size = sizeof(TexPush);
        li.setLayoutCount = 1; li.pSetLayouts = &s_dsl_tex;
        if (p_vkCreatePipelineLayout(s_dev, &li, NULL, &s_pl_tex) != VK_SUCCESS) return vk_die("pl tex");
        pr.size = sizeof(BlitPush); li.pSetLayouts = &s_dsl_blit;
        if (p_vkCreatePipelineLayout(s_dev, &li, NULL, &s_pl_blit) != VK_SUCCESS) return vk_die("pl blit");
        pr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT; pr.size = sizeof(PackPush); li.pSetLayouts = &s_dsl_pack;
        if (p_vkCreatePipelineLayout(s_dev, &li, NULL, &s_pl_pack) != VK_SUCCESS) return vk_die("pl pack");
    }

    /* Shader modules (kept for lazy graphics-pipeline creation). */
    s_mod_geo_v  = make_module(spv_geo_vert, spv_geo_vert_size);
    s_mod_geo_f  = make_module(spv_geo_frag, spv_geo_frag_size);
    s_mod_tex_v  = make_module(spv_geo_tex_vert, spv_geo_tex_vert_size);
    s_mod_tex_f  = make_module(spv_geo_tex_frag, spv_geo_tex_frag_size);
    s_mod_blit_v = make_module(spv_blit_vert, spv_blit_vert_size);
    s_mod_blit_f = make_module(spv_blit_frag, spv_blit_frag_size);
    if (!s_mod_geo_v || !s_mod_geo_f || !s_mod_tex_v || !s_mod_tex_f || !s_mod_blit_v || !s_mod_blit_f)
        return vk_die("shader module failed");

    /* Pack compute pipeline. */
    {
        VkShaderModule cm = make_module(spv_pack_comp, spv_pack_comp_size);
        if (!cm) return vk_die("pack module failed");
        VkComputePipelineCreateInfo ci = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module = cm; ci.stage.pName = "main";
        ci.layout = s_pl_pack;
        VkResult r = p_vkCreateComputePipelines(s_dev, vk_pcache(), 1, &ci, NULL, &s_pipe_pack);   /* C205 item 2 */
        s_pcache_dirty = 1; s_pcache_quiet = 0;
        p_vkDestroyShaderModule(s_dev, cm, NULL);
        if (r != VK_SUCCESS) return vk_die("pack pipeline failed");
    }

    /* Vertex buffers (untextured + textured). */
    if (!create_buffer_mapped((VkDeviceSize)VK_VBUF_VERTS * sizeof(Vert),
                              &s_vbuf, &s_vbuf_mem, (void**)&s_vmap)) return 0;
    if (!create_buffer_mapped((VkDeviceSize)VK_TBUF_VERTS * sizeof(TexVert),
                              &s_tbuf, &s_tbuf_mem, (void**)&s_tmap)) return 0;
    gpu_sync();   /* complete the init clears (VRAM/raw/stencil) before any frame */
    s_ready = 1;
    /* CPU VRAM writes made before the context existed (facade routed to us
     * since gr_init, s_ready was 0) accumulated only in the CPU array — seed
     * a full-frame upload so the GPU images start coherent with it. */
    up_add(0, 0, VRAM_W - 1, VRAM_H - 1);
    flush_cpu_upload();
    return 1;
}

/* Lazily build + cache a graphics pipeline for (program, topology, blend,
 * stencil). prog 0 GEO / 1 TEX / 2 BLIT; topo 0 tri / 1 line; blend 0 off else
 * PS1 mode+1; stencil 0 SET / 1 CHECK-keep / 2 CHECK-invert. */
static VkPipeline get_pipeline(int prog, int topo, int blend, int stencil, int cmask) {
    int key = (((prog * PIPE_TOPOS + topo) * PIPE_BLENDS + blend) * PIPE_STENCILS + stencil)
              * PIPE_CMASKS + cmask;
    if (s_pipe_cache[key]) return s_pipe_cache[key];

    VkShaderModule vs, fs; VkPipelineLayout layout;
    VkVertexInputBindingDescription bind = {0};
    VkVertexInputAttributeDescription attrs[9]; uint32_t nattr;
    if (prog == 0) {            /* GEO */
        vs = s_mod_geo_v; fs = s_mod_geo_f; layout = s_pl_geo;
        bind = (VkVertexInputBindingDescription){ 0, sizeof(Vert), VK_VERTEX_INPUT_RATE_VERTEX };
        attrs[0] = (VkVertexInputAttributeDescription){ 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 };
        attrs[1] = (VkVertexInputAttributeDescription){ 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 8 };
        nattr = 2;
    } else if (prog == 1) {     /* TEX */
        vs = s_mod_tex_v; fs = s_mod_tex_f; layout = s_pl_tex;
        bind = (VkVertexInputBindingDescription){ 0, sizeof(TexVert), VK_VERTEX_INPUT_RATE_VERTEX };
        attrs[0] = (VkVertexInputAttributeDescription){ 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 };
        attrs[1] = (VkVertexInputAttributeDescription){ 1, 0, VK_FORMAT_R32G32_SFLOAT, 8 };
        attrs[2] = (VkVertexInputAttributeDescription){ 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16 };
        attrs[3] = (VkVertexInputAttributeDescription){ 3, 0, VK_FORMAT_R32G32_SFLOAT, 32 };
        attrs[4] = (VkVertexInputAttributeDescription){ 4, 0, VK_FORMAT_R32G32_SFLOAT, 40 };
        attrs[5] = (VkVertexInputAttributeDescription){ 5, 0, VK_FORMAT_R32_SFLOAT, 48 };
        attrs[6] = (VkVertexInputAttributeDescription){ 6, 0, VK_FORMAT_R32_SFLOAT, 52 };
        attrs[7] = (VkVertexInputAttributeDescription){ 7, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 56 };
        attrs[8] = (VkVertexInputAttributeDescription){ 8, 0, VK_FORMAT_R32_SFLOAT, 72 };  /* a_q */
        nattr = 9;
    } else {                    /* BLIT (vertex-less: rect from push constant) */
        vs = s_mod_blit_v; fs = s_mod_blit_f; layout = s_pl_blit;
        nattr = 0;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;   stages[0].module = vs; stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fs; stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vin = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    vin.vertexBindingDescriptionCount = nattr ? 1 : 0; vin.pVertexBindingDescriptions = nattr ? &bind : NULL;
    vin.vertexAttributeDescriptionCount = nattr; vin.pVertexAttributeDescriptions = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = topo == 1 ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vp.viewportCount = 1; vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    /* Blend (PS1 modes). Alpha always replaced so the colour-alpha mask mirror
     * is exact (src ONE / dst ZERO). */
    VkPipelineColorBlendAttachmentState cba = {0};
    cba.colorWriteMask = cmask ? 0 : 0xF;
    float bc[4] = {1,1,1,1};
    if (blend == 0) {
        cba.blendEnable = VK_FALSE;
    } else {
        cba.blendEnable = VK_TRUE;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
        switch (blend - 1) {
        case 0: /* B/2 + F/2 */
            cba.srcColorBlendFactor = VK_BLEND_FACTOR_CONSTANT_ALPHA;
            cba.dstColorBlendFactor = VK_BLEND_FACTOR_CONSTANT_ALPHA;
            cba.colorBlendOp = VK_BLEND_OP_ADD; bc[0]=bc[1]=bc[2]=bc[3]=0.5f; break;
        case 1: /* B + F */
            cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
            cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE; cba.colorBlendOp = VK_BLEND_OP_ADD; break;
        case 2: /* B - F */
            cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
            cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            cba.colorBlendOp = VK_BLEND_OP_REVERSE_SUBTRACT; break;
        case 3: /* B + F/4 */
            cba.srcColorBlendFactor = VK_BLEND_FACTOR_CONSTANT_ALPHA;
            cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            cba.colorBlendOp = VK_BLEND_OP_ADD; bc[0]=bc[1]=bc[2]=bc[3]=0.25f; break;
        }
    }
    VkPipelineColorBlendStateCreateInfo cb = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb.attachmentCount = 1; cb.pAttachments = &cba;
    cb.blendConstants[0]=bc[0]; cb.blendConstants[1]=bc[1]; cb.blendConstants[2]=bc[2]; cb.blendConstants[3]=bc[3];

    /* Stencil = bit15 mirror (bit0). SET: always+replace, dyn ref. CHECK: test
     * stored==0; write 1 via INVERT (stencil 2) or leave (stencil 1). */
    VkStencilOpState st = {0};
    st.compareMask = 0x01; st.writeMask = 0x01; st.reference = 0;
    if (stencil == 0)      { st.compareOp = VK_COMPARE_OP_ALWAYS; st.failOp = VK_STENCIL_OP_KEEP; st.passOp = VK_STENCIL_OP_REPLACE; st.depthFailOp = VK_STENCIL_OP_KEEP; }
    else if (stencil == 1) { st.compareOp = VK_COMPARE_OP_EQUAL;  st.failOp = VK_STENCIL_OP_KEEP; st.passOp = VK_STENCIL_OP_KEEP;    st.depthFailOp = VK_STENCIL_OP_KEEP; }
    else                   { st.compareOp = VK_COMPARE_OP_EQUAL;  st.failOp = VK_STENCIL_OP_KEEP; st.passOp = VK_STENCIL_OP_INVERT;  st.depthFailOp = VK_STENCIL_OP_KEEP; }
    VkPipelineDepthStencilStateCreateInfo dss = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    dss.depthTestEnable = VK_FALSE; dss.depthWriteEnable = VK_FALSE;
    if (c648_cover_on()) {                          /* C648: depth = this frame's coverage (see c648_cover_on) */
        dss.depthTestEnable = VK_TRUE; dss.depthWriteEnable = VK_TRUE; dss.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    }
    dss.stencilTestEnable = VK_TRUE; dss.front = st; dss.back = st;

    VkDynamicState dyn[3] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_STENCIL_REFERENCE };
    VkPipelineDynamicStateCreateInfo dy = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    dy.dynamicStateCount = 3; dy.pDynamicStates = dyn;

    VkGraphicsPipelineCreateInfo pi = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    pi.stageCount = 2; pi.pStages = stages;
    pi.pVertexInputState = &vin; pi.pInputAssemblyState = &ia;
    pi.pViewportState = &vp; pi.pRasterizationState = &rs;
    pi.pMultisampleState = &ms; pi.pDepthStencilState = &dss; pi.pColorBlendState = &cb;
    pi.pDynamicState = &dy; pi.layout = layout; pi.renderPass = s_rpass;
    VkPipeline p = VK_NULL_HANDLE;
    s_pcache_dirty = 1; s_pcache_quiet = 0;   /* C205 item 2 */
    if (p_vkCreateGraphicsPipelines(s_dev, vk_pcache(), 1, &pi, NULL, &p) != VK_SUCCESS) {
        vk_die("graphics pipeline create failed"); return VK_NULL_HANDLE;
    }
    s_pipe_cache[key] = p;
    return p;
}

/* C205 item 2: see s_pcache above. */
static VkPipelineCache vk_pcache(void) {
    if (s_pcache_tried) return s_pcache;
    s_pcache_tried = 1;
    extern int host_c205_cache_dir(char *out, int cap);
    char dir[1024];
    VkPhysicalDeviceProperties pr; p_vkGetPhysicalDeviceProperties(s_phys, &pr);
    s_pcache_path[0] = 0;
    if (host_c205_cache_dir(dir, (int)sizeof dir)) {
        char uuid[33];
        for (int i = 0; i < 16; i++) snprintf(uuid + 2 * i, 3, "%02x", pr.pipelineCacheUUID[i]);
        snprintf(s_pcache_path, sizeof s_pcache_path, "%s/ours_%08x_%08x_%s.bin", dir, (unsigned)pr.vendorID,
                 (unsigned)pr.deviceID, uuid);
    }
    void *data = NULL; size_t size = 0;
    if (s_pcache_path[0]) {
        FILE *f = fopen(s_pcache_path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            if (n >= 32 && n < 64L * 1024 * 1024 && (data = malloc((size_t)n)) != NULL && fread(data, 1, (size_t)n, f) == (size_t)n) {
                const uint32_t *h = (const uint32_t *)data;   /* VkPipelineCacheHeaderVersionOne */
                if (h[0] >= 32u && h[1] == (uint32_t)VK_PIPELINE_CACHE_HEADER_VERSION_ONE && h[2] == pr.vendorID &&
                    h[3] == pr.deviceID && !memcmp((const uint8_t *)data + 16, pr.pipelineCacheUUID, VK_UUID_SIZE))
                    size = (size_t)n;
            }
            fclose(f);
        }
    }
    VkPipelineCacheCreateInfo ci = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    ci.initialDataSize = size; ci.pInitialData = size ? data : NULL;
    if (p_vkCreatePipelineCache(s_dev, &ci, NULL, &s_pcache) != VK_SUCCESS) {
        ci.initialDataSize = 0; ci.pInitialData = NULL; size = 0;
        if (p_vkCreatePipelineCache(s_dev, &ci, NULL, &s_pcache) != VK_SUCCESS) s_pcache = VK_NULL_HANDLE;
    }
    free(data);
    fprintf(stdout, "psxrecomp: vulkan: pipeline cache %s (%zu bytes loaded)\n", s_pcache_path[0] ? s_pcache_path : "in memory only", size);
    return s_pcache;
}
static void vk_pcache_save(void) {
    s_pcache_quiet = 0;
    if (!s_pcache_dirty || !s_pcache || !s_pcache_path[0]) return;
    s_pcache_dirty = 0;
    size_t n = 0;
    if (p_vkGetPipelineCacheData(s_dev, s_pcache, &n, NULL) != VK_SUCCESS || !n || n > 64u * 1024u * 1024u) return;
    void *buf = malloc(n);
    if (!buf) return;
    if (p_vkGetPipelineCacheData(s_dev, s_pcache, &n, buf) == VK_SUCCESS) {
        char tmp[1110]; snprintf(tmp, sizeof tmp, "%s.tmp", s_pcache_path);
        FILE *f = fopen(tmp, "wb");
        if (f) {
            int ok = fwrite(buf, 1, n, f) == n;
            ok = (fclose(f) == 0) && ok;
            if (ok) { remove(s_pcache_path); ok = rename(tmp, s_pcache_path) == 0; }
            if (!ok) remove(tmp);
        }
    }
    free(buf);
}

/* PSX 1555 -> RGBA8 (bit15 mask -> alpha). */
static inline void rgb555_to_rgba8(uint16_t p, uint8_t out[4]) {
    out[0] = (uint8_t)(((p)        & 0x1F) << 3);
    out[1] = (uint8_t)(((p >> 5)   & 0x1F) << 3);
    out[2] = (uint8_t)(((p >> 10)  & 0x1F) << 3);
    out[3] = (uint8_t)((p & 0x8000) ? 0xFF : 0x00);
}
static inline uint16_t rgba8_to_rgb555(const uint8_t in[4]) {
    return (uint16_t)(((in[0] >> 3) & 0x1F) |
                      (((in[1] >> 3) & 0x1F) << 5) |
                      (((in[2] >> 3) & 0x1F) << 10) |
                      (in[3] >= 0x80 ? 0x8000 : 0));
}

/* driver_personal C198: scales above 4x (the 'GPU renderer (enhanced)' Mods option) are capped by
 * the device: the VRAM-sized render targets (RGBA8 VRAM + D24S8 + RGBA8 scratch = 12 bytes per
 * texel, 6 MB x S^2) must fit the largest 2D image and half of the largest device-local heap.
 * A lowered scale is logged and shown as a toast. Scales <= 4 (the launcher's range) were never
 * checked before and fit any device this backend runs on; they pass through unchanged. */
static void vk_clamp_scale_to_device(void) {
    VkPhysicalDeviceProperties pr; p_vkGetPhysicalDeviceProperties(s_phys, &pr);
    VkDeviceSize heap = 0;
    for (uint32_t i = 0; i < s_memprops.memoryHeapCount; i++)
        if ((s_memprops.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) &&
            s_memprops.memoryHeaps[i].size > heap)
            heap = s_memprops.memoryHeaps[i].size;
    const int want = s_scale;
    while (s_scale > 4) {
        const VkDeviceSize need = (VkDeviceSize)12 * VRAM_W * VRAM_H * (VkDeviceSize)s_scale * s_scale;
        if ((uint32_t)(VRAM_W * s_scale) <= pr.limits.maxImageDimension2D && (!heap || need <= heap / 2))
            break;
        s_scale--;
    }
    if (s_scale != want) {
        char msg[160];
        snprintf(msg, sizeof msg, "GPU renderer: %dx does not fit this graphics card (%u MB); using %dx",
                 want, (unsigned)(heap >> 20), s_scale);
        fprintf(stdout, "psxrecomp: vulkan: %s\n", msg);
        host_osd_push(msg, 8000);
    }
    fprintf(stdout, "psxrecomp: vulkan: internal scale %dx (render targets ~%u MB, device-local heap %u MB)\n",
            s_scale, (unsigned)((12ull * VRAM_W * VRAM_H * (unsigned)(s_scale * s_scale)) >> 20),
            (unsigned)(heap >> 20));
}

/* driver_personal C198: can this PC run the Vulkan backend at all? Loads the system loader
 * (vulkan-1.dll from the graphics driver), creates a bare instance and looks for a device with a
 * graphics queue. Used before the window exists, so the Mods option can fall back to OpenGL
 * cleanly instead of software. Leaves nothing loaded or created behind. */
int vk_renderer_probe(void) { return vk_renderer_probe_gpu(NULL, NULL, NULL, 0); }
/* driver_personal C763: as above, and describes the device pick_device would take (discrete first). */
int vk_renderer_probe_gpu(int *discrete, unsigned *vram_mb, char *name, unsigned name_cap) {
    if (discrete) *discrete = 0;
    if (vram_mb) *vram_mb = 0;
    if (name && name_cap) name[0] = 0;
#if defined(_WIN32)
    const char *lib = "vulkan-1.dll";
#elif defined(__APPLE__)
    const char *lib = "libvulkan.1.dylib";
#else
    const char *lib = "libvulkan.so.1";
#endif
#if defined(PSX_SDL3)
    SDL_SharedObject *so = SDL_LoadObject(lib);
#else
    void *so = SDL_LoadObject(lib);
#endif
    if (!so) return 0;
    int ok = 0;
    PFN_vkGetInstanceProcAddr gipa = (PFN_vkGetInstanceProcAddr)SDL_LoadFunction(so, "vkGetInstanceProcAddr");
    PFN_vkCreateInstance ci_fn = gipa ? (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance") : NULL;
    if (ci_fn) {
        VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
        app.pApplicationName = "psxrecomp-probe";
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
        ci.pApplicationInfo = &app;
        VkInstance inst = VK_NULL_HANDLE;
        if (ci_fn(&ci, NULL, &inst) == VK_SUCCESS && inst) {
            PFN_vkEnumeratePhysicalDevices en = (PFN_vkEnumeratePhysicalDevices)gipa(inst, "vkEnumeratePhysicalDevices");
            PFN_vkGetPhysicalDeviceQueueFamilyProperties qf_fn =
                (PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(inst, "vkGetPhysicalDeviceQueueFamilyProperties");
            PFN_vkDestroyInstance di = (PFN_vkDestroyInstance)gipa(inst, "vkDestroyInstance");
            uint32_t n = 0;
            VkPhysicalDevice devs[8];
            if (en && qf_fn && en(inst, &n, NULL) == VK_SUCCESS && n) {
                if (n > 8) n = 8;
                en(inst, &n, devs);
                const int want = discrete || vram_mb || name;   /* C763: look at every device, not only the first */
                PFN_vkGetPhysicalDeviceProperties pr_fn = want ?
                    (PFN_vkGetPhysicalDeviceProperties)gipa(inst, "vkGetPhysicalDeviceProperties") : NULL;
                PFN_vkGetPhysicalDeviceMemoryProperties mp_fn = want ?
                    (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(inst, "vkGetPhysicalDeviceMemoryProperties") : NULL;
                int best = 0;
                for (uint32_t i = 0; i < n && (want || !ok); i++) {
                    int gfx = 0;
                    uint32_t qn = 0; qf_fn(devs[i], &qn, NULL);
                    VkQueueFamilyProperties qf[16]; if (qn > 16) qn = 16;
                    qf_fn(devs[i], &qn, qf);
                    for (uint32_t f = 0; f < qn; f++)
                        if (qf[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) { ok = gfx = 1; break; }
                    if (!gfx || !pr_fn || !mp_fn) continue;
                    VkPhysicalDeviceProperties pr; pr_fn(devs[i], &pr);
                    const int dis = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
                    if (1 + dis <= best) continue;
                    best = 1 + dis;
                    VkPhysicalDeviceMemoryProperties mp; mp_fn(devs[i], &mp);
                    VkDeviceSize heap = 0;
                    for (uint32_t h = 0; h < mp.memoryHeapCount; h++)
                        if ((mp.memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mp.memoryHeaps[h].size > heap)
                            heap = mp.memoryHeaps[h].size;
                    if (discrete) *discrete = dis;
                    if (vram_mb) *vram_mb = (unsigned)(heap >> 20);
                    if (name && name_cap) snprintf(name, name_cap, "%s", pr.deviceName);
                }
            }
            if (di) di(inst, NULL);
        }
    }
    SDL_UnloadObject(so);
    return ok;
}

int vk_renderer_init_context(SDL_Window *win) {
    s_win = win;
#if defined(PSX_SDL3)
    if (!SDL_Vulkan_LoadLibrary(NULL))
#else
    if (SDL_Vulkan_LoadLibrary(NULL) != 0)
#endif
        return vk_die("SDL_Vulkan_LoadLibrary failed (no Vulkan ICD?)");
    p_vkGetInstanceProcAddr =
        (PFN_vkGetInstanceProcAddr)SDL_Vulkan_GetVkGetInstanceProcAddr();
    if (!p_vkGetInstanceProcAddr) return vk_die("no vkGetInstanceProcAddr from SDL");

    if (!load_global_funcs()) return 0;
    if (!create_instance()) return 0;
    if (!load_instance_funcs()) return 0;
#if defined(PSX_SDL3)
    if (!SDL_Vulkan_CreateSurface(s_win, s_instance, NULL, &s_surface))
#else
    if (!SDL_Vulkan_CreateSurface(s_win, s_instance, &s_surface))
#endif
        return vk_die("SDL_Vulkan_CreateSurface failed");
    if (!pick_device()) return 0;
#if defined(PSX_HAVE_VK_BEETLE)
    /* driver_personal C198: the Beetle variant's library creates the device on our instance /
     * GPU / surface (it enables the features its renderer wants); we adopt it. Our own render
     * targets then stay at 1x (only FMV / blank / OSD presents use them). */
    int beetle_dev = 0;
    if (vkbeetle_requested()) {
        VkDevice d = VK_NULL_HANDLE; VkQueue q = VK_NULL_HANDLE; uint32_t fam = 0;
        if (vkbeetle_create_device(s_instance, s_phys, s_surface, p_vkGetInstanceProcAddr, &d, &q, &fam)) {
            VkBool32 present = VK_FALSE;
            p_vkGetPhysicalDeviceSurfaceSupportKHR(s_phys, fam, s_surface, &present);
            s_dev = d; s_queue = q; s_qfam = fam;
            if (!present || !load_device_funcs()) return vk_die("Beetle device unusable for present");
            beetle_dev = 1;
            s_scale = 1;
        } else {
            vkbeetle_cancel();
            host_osd_push("GPU renderer: Vulkan (Beetle) failed to start, using Vulkan (ours)", 8000);
        }
    }
    if (!beetle_dev) {
        if (!create_device()) return 0;
        vk_clamp_scale_to_device();   /* driver_personal C198 */
    }
#else
    if (!create_device()) return 0;
    vk_clamp_scale_to_device();   /* driver_personal C198 */
#endif

    VkCommandPoolCreateInfo pi = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pi.queueFamilyIndex = s_qfam;
    if (p_vkCreateCommandPool(s_dev, &pi, NULL, &s_cmd_pool) != VK_SUCCESS)
        return vk_die("vkCreateCommandPool failed");
    /* Work pool for one-shot ops, bulk-reset at gpu_sync (TRANSIENT: short-lived
     * CBs). */
    pi.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    if (p_vkCreateCommandPool(s_dev, &pi, NULL, &s_work_pools[0]) != VK_SUCCESS ||
        p_vkCreateCommandPool(s_dev, &pi, NULL, &s_work_pools[1]) != VK_SUCCESS)
        return vk_die("vkCreateCommandPool(work) failed");
    s_wp = 0; s_work_pool = s_work_pools[0];   /* C205 item 3: one pool per epoch */
    c761_forget();   /* C761 (#289) */
    (void)c205_nowait();

    if (!create_swapchain()) return 0;
    if (getenv("PSX_VK_TEST_INIT_FAIL"))   /* driver_personal C198: test hook for the OpenGL fallback */
        return vk_die("init failure forced by PSX_VK_TEST_INIT_FAIL (test)");
    if (!create_sync()) return 0;
    if (!create_vram_image()) return 0;
    if (!create_render_targets()) return 0;

    s_ctx_ok = 1;
    vk_log("instance/device/swapchain/VRAM + raw mirror/pipelines ready");
#if defined(PSX_HAVE_VK_BEETLE)
    if (beetle_dev) {
        if (vkbeetle_context_reset()) {
            s_beetle_on = 1;
        } else {
            /* The device is a plain graphics device: our own backend runs on it. */
            vkbeetle_shutdown();
            vkbeetle_cancel();
            host_osd_push("GPU renderer: Vulkan (Beetle) failed to start, using Vulkan (ours)", 8000);
        }
    }
#endif
    return 1;
}

static void cpres_cache_free(void);   /* fwd: CPU-present resource cache */
static void osd_staging_free(void);
static void arb_free_all(void);   /* C205 item 6 */
void vk_renderer_shutdown(void) {
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    if (!s_dev) return;
    gr_worker_stop("renderer shutdown");   /* C205 item 1: no backend call in flight while the device goes */
    if (s_c1010_dead) { s_dev = VK_NULL_HANDLE; s_ctx_ok = 0; return; }   /* C1010: nothing may be waited for or freed; the end of the program does it */
    p_vkDeviceWaitIdle(s_dev);
#if defined(PSX_HAVE_VK_BEETLE)
    if (vkbeetle_requested()) { vkbeetle_shutdown(); s_beetle_on = 0; }
#endif
    vk_gpu_sync_internal();   /* reclaim deferred staging before tearing down */
    cpres_cache_free();       /* FMV CPU-present cached image + staging */
    arb_free_all();           /* C205 item 6: async ring readback slots */
    osd_staging_free();       /* host toast OSD staging */
    for (int i = 0; i < STAGING_CACHE_CAP; ++i) {
        if (s_staging_cache[i].buf)
            staging_destroy(s_staging_cache[i].buf, s_staging_cache[i].mem);
    }
    wide_free_all();          /* native-wide surfaces (color + DS + framebuffers) */
    for (int i = 0; i < PIPE_CACHE_N; i++)
        if (s_pipe_cache[i]) p_vkDestroyPipeline(s_dev, s_pipe_cache[i], NULL);
    if (s_pipe_pack)   p_vkDestroyPipeline(s_dev, s_pipe_pack, NULL);
    aa_free_all();     /* driver_personal C598 (#200) */
    if (s_mod_geo_v)   p_vkDestroyShaderModule(s_dev, s_mod_geo_v, NULL);
    if (s_mod_geo_f)   p_vkDestroyShaderModule(s_dev, s_mod_geo_f, NULL);
    if (s_mod_tex_v)   p_vkDestroyShaderModule(s_dev, s_mod_tex_v, NULL);
    if (s_mod_tex_f)   p_vkDestroyShaderModule(s_dev, s_mod_tex_f, NULL);
    if (s_mod_blit_v)  p_vkDestroyShaderModule(s_dev, s_mod_blit_v, NULL);
    if (s_mod_blit_f)  p_vkDestroyShaderModule(s_dev, s_mod_blit_f, NULL);
    if (s_pl_geo)  p_vkDestroyPipelineLayout(s_dev, s_pl_geo, NULL);
    if (s_pl_tex)  p_vkDestroyPipelineLayout(s_dev, s_pl_tex, NULL);
    if (s_pl_blit) p_vkDestroyPipelineLayout(s_dev, s_pl_blit, NULL);
    if (s_pl_pack) p_vkDestroyPipelineLayout(s_dev, s_pl_pack, NULL);
    if (s_dpool)    p_vkDestroyDescriptorPool(s_dev, s_dpool, NULL);
    if (s_hr_view) { p_vkDestroyImageView(s_dev, s_hr_view, NULL); s_hr_view = VK_NULL_HANDLE; }   /* C334 */
    if (s_hr_img)  { p_vkDestroyImage(s_dev, s_hr_img, NULL); s_hr_img = VK_NULL_HANDLE; }
    if (s_hr_mem)  { p_vkFreeMemory(s_dev, s_hr_mem, NULL); s_hr_mem = VK_NULL_HANDLE; }
    s_hr_w = 0; s_hr_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (s_dsl_tex)  p_vkDestroyDescriptorSetLayout(s_dev, s_dsl_tex, NULL);
    if (s_dsl_pack) p_vkDestroyDescriptorSetLayout(s_dev, s_dsl_pack, NULL);
    if (s_dsl_blit) p_vkDestroyDescriptorSetLayout(s_dev, s_dsl_blit, NULL);
    if (s_samp)     p_vkDestroySampler(s_dev, s_samp, NULL);
    if (s_fbo)         p_vkDestroyFramebuffer(s_dev, s_fbo, NULL);
    if (s_rpass)       p_vkDestroyRenderPass(s_dev, s_rpass, NULL);
    if (s_vram_view)   p_vkDestroyImageView(s_dev, s_vram_view, NULL);
    if (s_raw_view)    p_vkDestroyImageView(s_dev, s_raw_view, NULL);
    if (s_ds_view)     p_vkDestroyImageView(s_dev, s_ds_view, NULL);
    if (s_scratch_view)p_vkDestroyImageView(s_dev, s_scratch_view, NULL);
    if (s_up_view)     p_vkDestroyImageView(s_dev, s_up_view, NULL);
    if (s_vbuf)        p_vkDestroyBuffer(s_dev, s_vbuf, NULL);
    if (s_vbuf_mem)    p_vkFreeMemory(s_dev, s_vbuf_mem, NULL);
    if (s_tbuf)        p_vkDestroyBuffer(s_dev, s_tbuf, NULL);
    if (s_tbuf_mem)    p_vkFreeMemory(s_dev, s_tbuf_mem, NULL);
    if (s_vram_img) { p_vkDestroyImage(s_dev, s_vram_img, NULL); s_vram_img = VK_NULL_HANDLE; }
    if (s_vram_mem) { p_vkFreeMemory(s_dev, s_vram_mem, NULL); s_vram_mem = VK_NULL_HANDLE; }
    if (s_raw_img)     p_vkDestroyImage(s_dev, s_raw_img, NULL);
    if (s_raw_mem)     p_vkFreeMemory(s_dev, s_raw_mem, NULL);
    if (s_ds_img)      p_vkDestroyImage(s_dev, s_ds_img, NULL);
    if (s_ds_mem)      p_vkFreeMemory(s_dev, s_ds_mem, NULL);
    if (s_scratch_img) p_vkDestroyImage(s_dev, s_scratch_img, NULL);
    if (s_scratch_mem) p_vkFreeMemory(s_dev, s_scratch_mem, NULL);
    if (s_up_img)      p_vkDestroyImage(s_dev, s_up_img, NULL);
    if (s_up_mem)      p_vkFreeMemory(s_dev, s_up_mem, NULL);
    for (int i = 0; i < VK_FRAMES; i++) {
        if (s_sem_acquire[i]) p_vkDestroySemaphore(s_dev, s_sem_acquire[i], NULL);
        if (s_sem_render[i])  p_vkDestroySemaphore(s_dev, s_sem_render[i], NULL);
        if (s_fence[i])       p_vkDestroyFence(s_dev, s_fence[i], NULL);
    }
    destroy_swapchain();
    for (int i = 0; i < 2; i++)
        if (s_work_pools[i]) { p_vkDestroyCommandPool(s_dev, s_work_pools[i], NULL); s_work_pools[i] = VK_NULL_HANDLE; }
    s_work_pool = VK_NULL_HANDLE;
    c761_forget();   /* C761 (#289): freed with their pools */
    s_wp_used[0] = s_wp_used[1] = s_wp_busy[0] = s_wp_busy[1] = 0; s_prev_live = 0; s_pending_n = 0;
    for (int i = 0; i < 8; i++) if (s_sem_img[i]) { p_vkDestroySemaphore(s_dev, s_sem_img[i], NULL); s_sem_img[i] = VK_NULL_HANDLE; }   /* C1010 */
    if (s_c1010_fence) { p_vkDestroyFence(s_dev, s_c1010_fence, NULL); s_c1010_fence = VK_NULL_HANDLE; }
    s_c1010_sink = VK_NULL_HANDLE;
    if (s_cmd_pool) p_vkDestroyCommandPool(s_dev, s_cmd_pool, NULL);
    vk_pcache_save();   /* C205 item 2 */
    if (s_pcache) { p_vkDestroyPipelineCache(s_dev, s_pcache, NULL); s_pcache = VK_NULL_HANDLE; }
    s_pcache_tried = 0;
    p_vkDestroyDevice(s_dev, NULL); s_dev = VK_NULL_HANDLE;
    if (s_surface) p_vkDestroySurfaceKHR(s_instance, s_surface, NULL);
    if (s_instance) p_vkDestroyInstance(s_instance, NULL);
    s_ctx_ok = 0;
}

void vk_renderer_set_present_mode(int mode) { s_present_mode_req = mode; }

/* ---- present ----------------------------------------------------------- */
/* C818: VK_ERROR_DEVICE_LOST: stop presenting, log, tell the player once (a detached thread: the GPU worker never blocks on
 * the box; hidden / headless test copies log only). No device rebuild: every VRAM image, pipeline and cache would have to
 * be remade mid-game with the guest VRAM contents lost; a restart is the honest fix. */
static int c818_box_thread(void *u) {
    (void)u;
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Driver 1 Pro - graphics driver reset",
        "The graphics driver stopped responding (Vulkan device lost), so the picture can no longer be updated.\n\n"
        "Please close and restart the game. If this happens again, choose OpenGL as the renderer in the settings.", NULL);
    return 0;
}
static void c818_device_lost(const char *where) {
    if (s_c818_lost) return;
    s_c818_lost = 1;
    fprintf(stdout, "psxrecomp: vulkan: device lost (%s): presents stopped, restart needed (C818)\n", where);
    fflush(stdout);
    const char *h = getenv("PSX_HIDDEN_WINDOW"), *hl = getenv("PSX_HEADLESS");
    if ((h && *h == '1') || (hl && *hl && *hl != '0')) {
        fprintf(stdout, "psxrecomp: vulkan: C818 device-lost message not shown (hidden / headless copy)\n"); fflush(stdout);
        return;
    }
    SDL_Thread *t = SDL_CreateThread(c818_box_thread, "c818-box", NULL);
    if (t) SDL_DetachThread(t);
}
static VkResult c818_test_lost(VkResult r) {   /* PSX_C818_LOST_TEST=<file>: a present reports DEVICE_LOST once the file exists (test aid) */
    static int on = -1; static const char *path;
    if (on < 0) { path = getenv("PSX_C818_LOST_TEST"); on = path && *path; }
    if (!on) return r;
    FILE *f = fopen(path, "rb");
    if (!f) return r;
    fclose(f);
    return VK_ERROR_DEVICE_LOST;
}
/* C1010: this call's answer; 1 = fine. Anything else stops the renderer: a fence whose submission failed is never signalled, and
 * the old code would wait for it for ever */
static void c1010_stop(const char *where, int code) {
    if (s_c1010_dead) return;
    s_c1010_dead = 1; s_ready = 0;                             /* no more drawing: every drawing call asks s_ready */
    if (code != VK_ERROR_DEVICE_LOST) fprintf(stdout, "psxrecomp: vulkan: C1010 the graphics card %s (%s, answer %d)\n", code == VK_TIMEOUT ? "gave no answer for 20 s" : "refused a call", where, code);
    c818_device_lost(where);
}
static const char *c1010_test(void) {
    static int on = -1; static const char *what, *path;
    if (on < 0) { what = getenv("PSX_C1010_TEST"); path = getenv("PSX_C818_LOST_TEST"); on = what && *what && path && *path; }
    if (!on) return "";
    FILE *f = fopen(path, "rb"); if (!f) return "";
    fclose(f); return what;
}
static int c1010_once(const char *what) {                      /* test aid: once each time the file appears */
    static int was; const char *t = c1010_test(); const int on = !strcmp(t, what);
    if (!*t) was = 0;
    if (!on || was) return 0;
    return was = 1;
}
static int c1010_check(VkResult res, const char *where) {
    if (!strcmp(c1010_test(), where)) res = VK_ERROR_DEVICE_LOST;
    if (res >= VK_SUCCESS) return 1;
    c1010_stop(where, (int)res);
    return 0;
}
static void c1010_wait_fence(VkFence f, const char *where) {
    if (s_c1010_dead) return;
    const char *t = c1010_test(); const int hang = !strcmp(t, "hang");
    if (!strcmp(t, "fence")) { c1010_stop(where, VK_ERROR_DEVICE_LOST); return; }
    for (int i = 0; i < 20; i++) {                             /* slices: a PC that slept in between counts one of them */
        VkResult res = VK_TIMEOUT;
        if (hang) SDL_Delay(1000); else res = p_vkWaitForFences(s_dev, 1, &f, VK_TRUE, 1000000000ull);
        if (res == VK_SUCCESS) return;
        if (res != VK_TIMEOUT) { c1010_stop(where, (int)res); return; }
    }
    c1010_stop(where, VK_TIMEOUT);
}
static void c1010_idle(const char *where) {                    /* vkQueueWaitIdle with an end: a fence covers everything submitted before it */
    if (s_c1010_dead) return;
    if (!c1010_check(p_vkResetFences(s_dev, 1, &s_c1010_fence), where)) return;
    if (!c1010_check(p_vkQueueSubmit(s_queue, 0, NULL, s_c1010_fence), !strcmp(c1010_test(), "idle") ? "idle" : where)) return;
    c1010_wait_fence(s_c1010_fence, where);
}
static void c1010_device_idle(const char *where) {
    if (!c1010_on()) { p_vkDeviceWaitIdle(s_dev); return; }
    c1010_idle(where);
    if (!s_c1010_dead) c1010_check(p_vkDeviceWaitIdle(s_dev), where);
}
/* 3. painted area. px = native pixels painted; the internal scale comes in at the comparison */
static double c1010_limit(void) {
    static double mpx = -1.0;
    if (mpx < 0.0) { const char *e = getenv("PSX_C1010_MPX"); mpx = (e && *e) ? atof(e) : 256.0; if (!(mpx >= 1.0)) mpx = 256.0; }
    return mpx * 1e6 / ((double)s_scale * s_scale);
}
static double c1010_tri(float ax, float ay, float bx, float by, float cx, float cy) {
    double a = fabs((double)(bx - ax) * (cy - ay) - (double)(cx - ax) * (by - ay)) * 0.5, m = (double)(s_da_x2 - s_da_x1 + 1) * (s_da_y2 - s_da_y1 + 1);
    return a < m ? a : m > 0.0 ? m : 0.0;
}
/* after an operation was recorded: count it, and submit what there is once it is enough (no wait, the order stays) */
static void c1010_painted(double px) {
    if (!c1010_on() || s_c1010_dead) return;
    s_c1010.sub += px; s_c1010.pic += px;
    if (s_c1010.sub <= c1010_limit() || !s_work_cb) return;
    s_c1010.splits++;
    if (!s_c1010.all++) fprintf(stdout, "psxrecomp: vulkan: C1010 a picture paints more than one submission takes: cut (%.0f million pixels so far)\n", s_c1010.pic * s_scale * s_scale / 1e6), fflush(stdout);
    flush_work();
}
static void c1010_picture(void) {
    static int lg = -1, ab = -1; static const char *abf;
    if (ab < 0) { abf = getenv("PSX_C1010_ABFILE"); ab = c1010_on() && abf && *abf; }
    if (ab) { FILE *f = fopen(abf, "rb"); if (f) fclose(f); s_c1010_off = f != NULL; }
    if (!c1010_on()) return;
    if (s_c1010.pic > s_c1010.max_pic) s_c1010.max_pic = s_c1010.pic;
    s_c1010.pic = 0.0;
    if (lg < 0) { const char *e = getenv("PSX_C1010_LOG"); lg = e && *e == '1'; }
    const uint64_t now = SDL_GetPerformanceCounter();
    if (!s_c1010.t) s_c1010.t = now;
    if (now - s_c1010.t < SDL_GetPerformanceFrequency()) return;
    const double k = (double)s_scale * s_scale / 1e6;
    if (lg) fprintf(stdout, "vulkan: C1010 painted at most %.1f million pixels a submission, %.1f a picture (%.1f screens of 320 x 240 native), cuts %u, scale %d\n",
                    s_c1010.max_sub * k, s_c1010.max_pic * k, s_c1010.max_pic / 76800.0, s_c1010.splits, s_scale), fflush(stdout);
    s_c1010.max_sub = s_c1010.max_pic = 0.0; s_c1010.splits = 0; s_c1010.t = now;
}
/* C818: (re)create the swapchain if there is none (minimised before) or the last present said OUT_OF_DATE. 1 = usable. */
static int c1010_surface(void) {
    static uint64_t t0; const uint64_t t = SDL_GetPerformanceCounter();
    if (s_c1010_surf == 2 && t - t0 < SDL_GetPerformanceFrequency() / 2u) return 0;   /* the last try failed: twice a second */
    t0 = t;
    if (s_c1010_surf == 1) fprintf(stdout, "psxrecomp: vulkan: C1010 the window's surface is lost (monitor or driver changed): made anew\n"), fflush(stdout);
    s_c1010_surf = 2;
    if (s_swapchain) { c1010_device_idle("window"); if (s_c1010_dead) return 0; destroy_swapchain(); }
    if (s_surface) { p_vkDestroySurfaceKHR(s_instance, s_surface, NULL); s_surface = VK_NULL_HANDLE; }
#if defined(PSX_SDL3)
    if (!SDL_Vulkan_CreateSurface(s_win, s_instance, NULL, &s_surface))
#else
    if (!SDL_Vulkan_CreateSurface(s_win, s_instance, &s_surface))
#endif
        { s_surface = VK_NULL_HANDLE; return 0; }
    VkBool32 can = VK_FALSE;
    if (p_vkGetPhysicalDeviceSurfaceSupportKHR(s_phys, s_qfam, s_surface, &can) != VK_SUCCESS || !can) return 0;
    if (!create_swapchain() || !s_swapchain) { if (s_c818_paused) s_c1010_surf = 0; return 0; }   /* minimised: C818 takes over */
    s_c1010_surf = 0; s_c818_recreate = 0;
    fprintf(stdout, "psxrecomp: vulkan: C1010 pictures again\n"); fflush(stdout);
    return 1;
}
static int c818_swapchain_ready(void) {
    if (s_c818_lost || s_c1010_dead) return 0;
    if (s_c1010_surf && c1010_on()) return c1010_surface();
    if (s_c818_recreate && s_swapchain) {
        s_c818_recreate = 0;
        c1010_device_idle("window");
        if (s_c1010_dead) return 0;
        destroy_swapchain();
    }
    if (s_swapchain) return 1;
    return create_swapchain() && s_swapchain;
}
/* Acquire a swapchain image, run `record` (which leaves it in
 * PRESENT_SRC_KHR-ready state), submit, present. record may be NULL for a
 * blank (the image is cleared to black). Returns 1 on success. */
static int acquire_present(VkImage *out_sc, VkCommandBuffer *out_cb,
                           uint32_t *out_idx, uint32_t *out_frame) {
    uint32_t fr = s_frame_idx % VK_FRAMES;
    if (!c818_swapchain_ready()) return 0;          /* C818: minimised (no swapchain) / device lost: no present */
    const uint64_t c647_to = c647_timeout_ns();   /* C647 (#220): UINT64_MAX = the old blocking calls */
    c647_tick();
    uint64_t fence_start = SDL_GetPerformanceCounter();
    if (c1010_on() && c647_to == UINT64_MAX) { c1010_wait_fence(s_fence[fr], "picture"); if (s_c1010_dead) return 0; }
    const VkResult c818_fr = p_vkWaitForFences(s_dev, 1, &s_fence[fr], VK_TRUE, c647_to);
    if (c1010_on()) {
        static uint64_t t0; const uint64_t t = SDL_GetPerformanceCounter();       /* C647 skips the picture instead of waiting: 20 s of that is no answer either */
        if (c818_fr != VK_TIMEOUT && strcmp(c1010_test(), "hang")) t0 = 0;
        else if (!t0) t0 = t;
        else if (t - t0 > 20u * SDL_GetPerformanceFrequency()) { c1010_stop("picture", VK_TIMEOUT); return 0; }
        if (!c1010_check(c818_fr, "fence")) return 0;
        if (t0 && c818_fr != VK_TIMEOUT) return 0;
    }
    if (c818_fr == VK_ERROR_DEVICE_LOST) { c818_device_lost("fence"); return 0; }
    if (c818_fr == VK_TIMEOUT) {
        s_c647_skip_f++;
        if (!s_c647_t_skip0) s_c647_t_skip0 = SDL_GetPerformanceCounter();
        return 0;                                 /* C647: the GPU has not finished frame fr yet: skip this present */
    }
    c647_note(C647_K_FENCE, perf_elapsed_us(fence_start));
    {   /* C647 test aid PSX_C647_STALLTEST=period_ms:block_ms: a presentation engine that holds every swapchain image for
         * block_ms once per period_ms (the laptop's pattern 720:390). Old path: the acquire blocks; NOBLOCK: skipped. */
        static int st = -1; static uint64_t per, blk, t0;
        if (st < 0) {
            const char *e = getenv("PSX_C647_STALLTEST"); unsigned a = 0, b = 0;
            st = (e && sscanf(e, "%u:%u", &a, &b) == 2 && a > b && b > 0) ? 1 : 0;
            const uint64_t f = SDL_GetPerformanceFrequency(); per = f * a / 1000u; blk = f * b / 1000u;
            if (st) fprintf(stdout, "psxrecomp: C647 stall test: images held %u ms every %u ms\n", b, a);
        }
        if (st) {
            const uint64_t now = SDL_GetPerformanceCounter();
            if (!t0) t0 = now;
            const uint64_t ph = (now - t0) % per;
            if (ph < blk) {
                if (c647_to != UINT64_MAX) { s_c647_skip_a++; if (!s_c647_t_skip0) s_c647_t_skip0 = now; return 0; }
                SDL_Delay((uint32_t)((blk - ph) * 1000u / SDL_GetPerformanceFrequency()) + 1u);
            }
        }
    }
    uint32_t img_idx = 0;
    uint64_t acquire_start = SDL_GetPerformanceCounter();
    static int c818_zt_prev;   /* test aid: a minimise starts = the driver's OUT_OF_DATE (no real acquire) */
    const int c818_zt = c818_zero_test(), c818_edge = c818_zt && !c818_zt_prev;
    c818_zt_prev = c818_zt;
    VkResult r = c1010_on() && c1010_once("surface") ? VK_ERROR_SURFACE_LOST_KHR
               : c818_edge ? VK_ERROR_OUT_OF_DATE_KHR
                           : p_vkAcquireNextImageKHR(s_dev, s_swapchain, c1010_on() && c647_to == UINT64_MAX ? 1000000000ull : c647_to,
                                                     s_sem_acquire[fr], VK_NULL_HANDLE, &img_idx);
    s_perf_cur.acquire_us += perf_elapsed_us(acquire_start);
    c647_note(C647_K_ACQ, perf_elapsed_us(acquire_start));
    if (c1010_on()) {
        static uint64_t t0; const uint64_t t = SDL_GetPerformanceCounter(); static int told;
        if (r != VK_TIMEOUT && r != VK_NOT_READY) t0 = 0;
        else if (!t0) t0 = t;
        else if (t - t0 > 5u * SDL_GetPerformanceFrequency()) {       /* the window system gives no picture back for 5 s */
            t0 = 0; s_c818_recreate = 1;
            if (!told++) fprintf(stdout, "psxrecomp: vulkan: C1010 no free picture for 5 s: the window's pictures are made anew\n"), fflush(stdout);
        }
        if (r == VK_ERROR_SURFACE_LOST_KHR) { s_c1010_surf = 1; return 0; }
    }
    if (r == VK_TIMEOUT || r == VK_NOT_READY) { s_c647_skip_a++; if (!s_c647_t_skip0) s_c647_t_skip0 = SDL_GetPerformanceCounter(); return 0; }   /* C647: no free image yet: skip */
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        c1010_device_idle("window");
        if (s_c1010_dead) return 0;
        destroy_swapchain();
        if (!create_swapchain()) return 0;   /* C818: 0 x 0 = s_swapchain stays NULL; c818_swapchain_ready retries */
        return 0;  /* skip this frame; next one uses the new swapchain */
    }
    if (c1010_on() && !c1010_check(r, "acquire")) return 0;
    if (r == VK_ERROR_DEVICE_LOST) { c818_device_lost("acquire"); return 0; }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return 0;
    if (img_idx >= s_sc_count) {   /* C818: never index past s_sc_images (a driver fault; the spec forbids it) */
        static int told; if (!told++) fprintf(stdout, "psxrecomp: vulkan: acquire returned image %u of %u (C818)\n", img_idx, s_sc_count);
        s_c818_recreate = 1;
        return 0;
    }
    p_vkResetFences(s_dev, 1, &s_fence[fr]);
    p_vkResetCommandBuffer(s_cmd[fr], 0);
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    p_vkBeginCommandBuffer(s_cmd[fr], &bi);
    *out_sc = s_sc_images[img_idx];
    *out_cb = s_cmd[fr];
    *out_idx = img_idx;
    *out_frame = fr;
    return 1;
}

/* Copy host toast into the swapchain (must still be TRANSFER_DST). Opaque
 * overwrite — host_osd bakes an opaque panel so no blend pass is needed. */
static VkBuffer       s_osd_buf  = VK_NULL_HANDLE;
static VkDeviceMemory s_osd_mem  = VK_NULL_HANDLE;
static void          *s_osd_map  = NULL;
static VkDeviceSize   s_osd_cap  = 0;

static void osd_staging_free(void) {
    if (s_osd_buf) {
        staging_destroy(s_osd_buf, s_osd_mem);
        s_osd_buf = VK_NULL_HANDLE;
        s_osd_mem = VK_NULL_HANDLE;
    }
    s_osd_map = NULL;
    s_osd_cap = 0;
}

static void vk_osd_copy_rect(VkCommandBuffer cb, VkImage sc,
                             const uint32_t *px, int w, int h,
                             int x, int y, VkDeviceSize buf_off) {
    if (!px || w <= 0 || h <= 0) return;
    int dw = w, dh = h;
    if (x + dw > (int)s_sc_extent.width) dw = (int)s_sc_extent.width - x;
    if (y + dh > (int)s_sc_extent.height) dh = (int)s_sc_extent.height - y;
    if (dw < 1 || dh < 1) return;
    memcpy((uint8_t *)s_osd_map + (size_t)buf_off, px,
           (size_t)w * (size_t)h * 4u);
    VkBufferImageCopy bc = {0};
    bc.bufferOffset = buf_off;
    bc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    bc.imageSubresource.layerCount = 1;
    bc.imageOffset.x = x;
    bc.imageOffset.y = y;
    bc.imageExtent.width = (uint32_t)dw;
    bc.imageExtent.height = (uint32_t)dh;
    bc.imageExtent.depth = 1;
    bc.bufferRowLength = (uint32_t)w;
    bc.bufferImageHeight = (uint32_t)h;
    p_vkCmdCopyBufferToImage(cb, s_osd_buf, sc,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bc);
}

/* driver_personal C225: OSD overlay snapshot for the asynchronous present. The emulation thread copies the (small)
 * overlay images into a free slot when it queues the present; the worker blits from that copy and frees the slot. */
#define C225_OSD_SLOTS 4
typedef struct { uint32_t *buf; size_t cap; const uint32_t *px[5]; int w[5], h[5]; float slide; _Atomic int busy; } C225Osd;
static C225Osd s_c225_osd[C225_OSD_SLOTS];
static C225Osd *s_c225_osd_cur;          /* worker: the snapshot of the present being recorded */
static int c225_osd_host(int k, const uint32_t **px, int *w, int *h);
static int c225_osd_query(int k, const uint32_t **px, int *w, int *h) {
    if (s_c225_osd_cur) { *px = s_c225_osd_cur->px[k]; *w = s_c225_osd_cur->w[k]; *h = s_c225_osd_cur->h[k]; return *px != NULL; }
    return c225_osd_host(k, px, w, h);
}
static int c225_osd_host(int k, const uint32_t **px, int *w, int *h) {
    switch (k) {
    case 0: return host_osd_image(px, w, h);
    case 1: return host_osd_panel_image(px, w, h);
    case 2: return host_osd_volume_image(px, w, h);
    case 3: return psx_rewind_overlay_image(px, w, h);
    default: return psx_savestate_menu_overlay_image(px, w, h);
    }
}
/* Main thread: snapshot the overlays into a free slot. -1 = no overlay (no slot needed), -2 = no free slot / memory. */
static int c225_osd_snapshot(void) {
    const uint32_t *px[5] = {0}; int w[5] = {0}, h[5] = {0}, any = 0; size_t tot = 0;
    for (int k = 0; k < 5; k++) {
        if (!c225_osd_host(k, &px[k], &w[k], &h[k]) || !px[k] || w[k] <= 0 || h[k] <= 0) { px[k] = NULL; continue; }
        any = 1; tot += (size_t)w[k] * (size_t)h[k];
    }
    if (!any) return -1;
    for (int i = 0; i < C225_OSD_SLOTS; i++) {
        C225Osd *o = &s_c225_osd[i];
        if (atomic_load(&o->busy)) continue;
        if (o->cap < tot) {
            uint32_t *nb = (uint32_t *)realloc(o->buf, tot * 4u);
            if (!nb) return -2;
            o->buf = nb; o->cap = tot;
        }
        size_t off = 0;
        for (int k = 0; k < 5; k++) {
            o->w[k] = w[k]; o->h[k] = h[k]; o->px[k] = NULL;
            if (!px[k]) continue;
            memcpy(o->buf + off, px[k], (size_t)w[k] * h[k] * 4u);
            o->px[k] = o->buf + off; off += (size_t)w[k] * h[k];
        }
        o->slide = psx_rewind_slide();
        atomic_store(&o->busy, 1);
        return i;
    }
    return -2;
}
static void vk_osd_blit(VkCommandBuffer cb, VkImage sc) {
    const uint32_t *text_px = NULL, *vol_px = NULL, *rw_px = NULL, *ssm_px = NULL;
    const uint32_t *pan_px = NULL;
    int tw = 0, th = 0, vw = 0, vh = 0, rw = 0, rh = 0, sw = 0, sh = 0;
    int pw = 0, ph = 0;
    const int have_text = c225_osd_query(0, &text_px, &tw, &th) && text_px;
    const int have_pan = c225_osd_query(1, &pan_px, &pw, &ph) && pan_px;
    const int have_vol = c225_osd_query(2, &vol_px, &vw, &vh) && vol_px;
    const int have_rw = c225_osd_query(3, &rw_px, &rw, &rh) && rw_px;
    const int have_ssm = c225_osd_query(4, &ssm_px, &sw, &sh) && ssm_px;
    if (!have_text && !have_pan && !have_vol && !have_rw && !have_ssm) {
        if (!s_c225_osd_cur) host_osd_present_done();
        return;
    }
    /* Only BGRA swapchains match ARGB8888 LE packing used by host_osd. */
    if (s_sc_format != VK_FORMAT_B8G8R8A8_UNORM &&
        s_sc_format != VK_FORMAT_B8G8R8A8_SRGB) {
        host_osd_present_done();
        return;
    }
    VkDeviceSize text_bytes =
        have_text ? (VkDeviceSize)tw * (VkDeviceSize)th * 4u : 0;
    VkDeviceSize vol_bytes =
        have_vol ? (VkDeviceSize)vw * (VkDeviceSize)vh * 4u : 0;
    VkDeviceSize rw_bytes =
        have_rw ? (VkDeviceSize)rw * (VkDeviceSize)rh * 4u : 0;
    VkDeviceSize ssm_bytes =
        have_ssm ? (VkDeviceSize)sw * (VkDeviceSize)sh * 4u : 0;
    VkDeviceSize pan_bytes =
        have_pan ? (VkDeviceSize)pw * (VkDeviceSize)ph * 4u : 0;
    VkDeviceSize bytes = text_bytes + pan_bytes + vol_bytes + rw_bytes + ssm_bytes;
    if (bytes > s_osd_cap) {
        if (c1010_on()) c1010_idle("text"); else
        p_vkQueueWaitIdle(s_queue);
        osd_staging_free();
        if (!make_staging(bytes, &s_osd_buf, &s_osd_mem, &s_osd_map)) {
            host_osd_present_done();
            return;
        }
        s_osd_cap = bytes;
    } else if (bytes) {
        /* C205 item 3 (also Beetle, which never drained here): the previous present's OSD copy may still read
         * s_osd_buf; wait for that present (one frame back, normally done) before overwriting it. */
        uint32_t pf = (s_frame_idx + VK_FRAMES - 1u) % VK_FRAMES;
        if (c1010_on()) c1010_wait_fence(s_fence[pf], "text"); else
        p_vkWaitForFences(s_dev, 1, &s_fence[pf], VK_TRUE, UINT64_MAX);
    }
    const int margin = 8;
    VkDeviceSize off = 0;
    if (have_text) {
        vk_osd_copy_rect(cb, sc, text_px, tw, th, margin, margin, off);
        off += text_bytes;
    }
    if (have_pan) {
        int x = ((int)s_sc_extent.width > pw + margin)
                    ? ((int)s_sc_extent.width - pw - margin)
                    : margin;
        vk_osd_copy_rect(cb, sc, pan_px, pw, ph, x, margin, off);
        off += pan_bytes;
    }
    if (have_vol) {
        int x = ((int)s_sc_extent.width > vw + margin)
                    ? ((int)s_sc_extent.width - vw - margin)
                    : margin;
        int y = ((int)s_sc_extent.height > vh)
                    ? (((int)s_sc_extent.height - vh) / 2)
                    : margin;
        vk_osd_copy_rect(cb, sc, vol_px, vw, vh, x, y, off);
        off += vol_bytes;
    }
    if (have_rw) {
        float slide = s_c225_osd_cur ? s_c225_osd_cur->slide : psx_rewind_slide();
        int x = ((int)s_sc_extent.width > rw)
                    ? (((int)s_sc_extent.width - rw) / 2)
                    : 0;
        int y = (int)s_sc_extent.height - (int)((float)rh * slide + 0.5f);
        vk_osd_copy_rect(cb, sc, rw_px, rw, rh, x, y, off);
        off += rw_bytes;
    }
    if (have_ssm) {
        int x = ((int)s_sc_extent.width > sw)
                    ? (((int)s_sc_extent.width - sw) / 2)
                    : 0;
        int y = ((int)s_sc_extent.height > sh)
                    ? (((int)s_sc_extent.height - sh) / 2)
                    : 0;
        vk_osd_copy_rect(cb, sc, ssm_px, sw, sh, x, y, off);
    }
    if (!s_c225_osd_cur) host_osd_present_done();
}

static void submit_present(VkCommandBuffer cb, uint32_t img_idx, uint32_t fr);

#include "png_write.h"   /* driver_personal C198: present_shot */
static int make_staging(VkDeviceSize bytes, VkBuffer *buf, VkDeviceMemory *mem, void **map);

/* driver_personal C198: present_shot for Vulkan. The swapchain image holds the composed frame
 * (display fitted to the window + OSD) at this point; copy it into a host-visible buffer in
 * the same command buffer, wait for this frame's fence after the submit and write the PNG.
 * Only when a shot is staged (runner / debug tools), never on the normal present path. */
int vk_renderer_can_present_shot(void) { return s_ctx_ok && s_sc_readable; }

static void finish_present(VkCommandBuffer cb, VkImage sc,
                           uint32_t img_idx, uint32_t fr) {
    extern int  present_shot_take(char *out, int n);
    extern void present_shot_done(int ok);
    vk_osd_blit(cb, sc);
    char shot_path[512];
    VkBuffer shot_buf = VK_NULL_HANDLE; VkDeviceMemory shot_mem = VK_NULL_HANDLE; void *shot_map = NULL;
    const uint32_t sw = s_sc_extent.width, sh = s_sc_extent.height;
    int shot = s_sc_readable && sw && sh && present_shot_take(shot_path, (int)sizeof(shot_path));
    if (shot && !make_staging((VkDeviceSize)sw * sh * 4u, &shot_buf, &shot_mem, &shot_map)) {
        present_shot_done(0);
        shot = 0;
    }
    if (shot) {
        img_barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy rc = {0};
        rc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; rc.imageSubresource.layerCount = 1;
        rc.imageExtent.width = sw; rc.imageExtent.height = sh; rc.imageExtent.depth = 1;
        p_vkCmdCopyImageToBuffer(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shot_buf, 1, &rc);
        img_barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                    VK_ACCESS_TRANSFER_READ_BIT, 0,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    } else {
        img_barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                    VK_ACCESS_TRANSFER_WRITE_BIT, 0,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    }
    submit_present(cb, img_idx, fr);
    if (shot) {
        int wrote = 0;
        if (c1010_on()) c1010_wait_fence(s_fence[fr], "screenshot"); else
        p_vkWaitForFences(s_dev, 1, &s_fence[fr], VK_TRUE, UINT64_MAX);
        uint8_t *rgb = s_c1010_dead ? NULL : (uint8_t *)malloc((size_t)sw * sh * 3);
        if (rgb) {
            const uint8_t *src = (const uint8_t *)shot_map;
            const int bgra = (s_sc_format == VK_FORMAT_B8G8R8A8_UNORM ||
                              s_sc_format == VK_FORMAT_B8G8R8A8_SRGB);
            for (size_t i = 0, n = (size_t)sw * sh; i < n; i++) {
                rgb[i * 3 + 0] = src[i * 4 + (bgra ? 2 : 0)];
                rgb[i * 3 + 1] = src[i * 4 + 1];
                rgb[i * 3 + 2] = src[i * 4 + (bgra ? 0 : 2)];
            }
            FILE *pf = fopen(shot_path, "wb");
            if (pf) {
                wrote = png_write_rgb(pf, rgb, sw, sh);
                fclose(pf);
            }
            free(rgb);
        }
        free_staging(shot_buf, shot_mem);
        present_shot_done(wrote);
    }
}

static void submit_present(VkCommandBuffer cb, uint32_t img_idx, uint32_t fr) {
    p_vkEndCommandBuffer(cb);
    /* Present command buffers write the acquired swapchain image with
     * transfer barriers, clears, and blits. Waiting only at color attachment
     * output does not order those operations after presentation-engine
     * release on stricter drivers. */
    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT |
                                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.waitSemaphoreCount = 1; si.pWaitSemaphores = &s_sem_acquire[fr];
    si.pWaitDstStageMask = &wait_stage;
    si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    const VkSemaphore *c1010_sem = c1010_on() ? &s_sem_img[img_idx] : &s_sem_render[fr];      /* C1010: this picture is free again = its present has ended */
    if (s_c1010_dead) { s_frame_idx++; return; }
    si.signalSemaphoreCount = 1; si.pSignalSemaphores = c1010_sem;
    uint64_t psub_start = SDL_GetPerformanceCounter();
    const VkResult c1010_sr = p_vkQueueSubmit(s_queue, 1, &si, s_fence[fr]);
    if (c1010_on() && !c1010_check(c1010_sr, "submit")) { s_frame_idx++; return; }
    if (c1010_sr == VK_ERROR_DEVICE_LOST) c818_device_lost("submit");   /* C818 */
    c647_note(C647_K_PSUB, perf_elapsed_us(psub_start));   /* C647 (#220) */
    s_fence_gen[fr]++;   /* C205 item 3 */

    VkPresentInfoKHR pi = { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = c1010_sem;
    pi.swapchainCount = 1; pi.pSwapchains = &s_swapchain;
    pi.pImageIndices = &img_idx;
    uint64_t present_start = SDL_GetPerformanceCounter();
    VkResult c818_pr = p_vkQueuePresentKHR(s_queue, &pi);
    if (!*c1010_test()) c818_pr = c818_test_lost(c818_pr);
    if (c1010_on()) {
        if (c1010_once("slow")) SDL_Delay(3000);
        if (c818_pr == VK_ERROR_SURFACE_LOST_KHR) s_c1010_surf = 1;
        else if (c818_pr != VK_ERROR_OUT_OF_DATE_KHR) c1010_check(c818_pr, "present");
    }
    c1010_picture();
    if (c818_pr == VK_ERROR_OUT_OF_DATE_KHR) s_c818_recreate = 1;              /* C818: recreate before the next acquire */
    else if (c818_pr == VK_ERROR_DEVICE_LOST) c818_device_lost("present");     /* C818 */
    c647_note(C647_K_PRES, perf_elapsed_us(present_start));   /* C647 (#220) */
    s_c647_t_skip0 = 0;   /* C647: a present went out: the skip streak ends */
    if (s_pcache_dirty && ++s_pcache_quiet >= 180u) vk_pcache_save();   /* C205 item 2 */
    s_perf_cur.present_us += perf_elapsed_us(present_start);
    s_frame_idx++;
}

/* C205 item 3: a present that reads the VRAM image on the GPU. Old: drain the queue first. New: submit what is recorded
 * (no wait); the present CB starts with a global barrier against everything submitted before it (queue order), its fence
 * then closes the epoch (c205_epoch_end). */
static void c205_present_flush(void) {
    if (c205_nowait()) flush_work(); else gpu_sync();
}
static void c205_present_barrier(VkCommandBuffer cb) {
    if (!c205_nowait()) return;
    VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
    mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_MEMORY_READ_BIT;
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                           1, &mb, 0, NULL, 0, NULL);
}

/* Compute a letterbox rect for the swapchain given a source aspect. */
static void letterbox(int sw, int sh, int aw, int ah, VkOffset3D off[2]) {
    /* center-fit aw:ah inside sw x sh */
    int tw = sw, th = sw * ah / aw;
    if (th > sh) { th = sh; tw = sh * aw / ah; }
    int x = (sw - tw) / 2, y = (sh - th) / 2;
    off[0].x = x;       off[0].y = y;       off[0].z = 0;
    off[1].x = x + tw;  off[1].y = y + th;  off[1].z = 1;
}

/* driver_personal C598 (Infrastructure #200, user probe 56 F7: 'our renderer: diagonal edges show blocks'): two separate
 * edge-smoothing options for OUR Vulkan renderer (host-only, M8 list; Beetle and the PS1 path untouched), each its own
 * Mods option (default off) or runtime switch PSX_C598_AA (1 = anti-aliasing, 2 = supersampling, 3 = both: the
 * supersampling resolve wins):
 *   1 'Smooth edges (anti-aliasing)': an FXAA pass (shaders/aa.comp mode 1) on the displayed picture at present time.
 *   2 'Extra-smooth edges (supersampling)': the internal scale becomes max(2 x the chosen one, 8) (main.cpp, before
 *     gpu_init) and the present averages each window pixel's block of rendered pixels (aa.comp mode 2, box filter).
 * Both: one compute dispatch into a window-sized image, then the usual 1:1 blit + OSD + present_shot. Off = the old blit
 * path exactly (no resources made). */
static int s_c598_req = -1;                      /* -1 = not asked yet: env; else Mods request */
void vk_renderer_c598_request(int mode) { if (mode >= 0 && mode <= 3) s_c598_req = mode; }
static float s_c648_ratio = 1.0f;   /* C648 (#211): supersampling ratio seen at the present (see c648_ss_factor) */
/* driver_personal C647 (#211): 1 = ours with the C225 software shadow = the CPU VRAM array is the guest-read authority */
int vk_renderer_c647_shadow_auth(void) { return s_ctx_ok && !BEETLE_ON && c225_shadow(); }
int vk_renderer_c598_mode(void) {
    if (s_c598_req < 0) {
        const char *e = getenv("PSX_C598_AA");
        int v = (e && *e) ? atoi(e) : 0;
        s_c598_req = (v >= 0 && v <= 3) ? v : 0;
    }
    return s_c598_req;
}
typedef struct { float src_org[2], src_size[2], inv_img[2]; int dst_size[2]; int mode, linear; float span, thr; } AaPush;   /* 48 bytes */
/* driver_personal C806 (Infrastructure #326, user probe 74 06.12. 'the cars in the distance still show distorted'): two present
 * faults that smear / break small far detail (distant cars most), both in OUR Vulkan present (Beetle / the guest frame clean):
 *   (a) C598 'Smooth edges' (FXAA, mode 1) ran per WINDOW pixel on bilinear in-between samples of the rendered image, with an
 *       8-px search span: each window pixel chose its own edge direction from blurred neighbours, and tiny high-contrast detail
 *       (a far car: windows, chrome, wheels) was dragged up to 4 rendered px along it = melted / hairy far cars. Fix: FXAA on
 *       the rendered pixel grid, then scaled (aa.comp mode 3), search span PSX_C806_SPAN (default 2 rendered px),
 *       edge threshold PSX_C806_THR (default 0.25 of the local max luma; C598: 0.125) so texture detail is left as drawn.
 *   (b) an internal image LARGER than the window (4x = 2048 x 960 into a 1280..1480 px wide window) was shrunk by the plain
 *       2-tap linear / nearest blit: whole rendered columns were skipped = thin far detail broken up / shimmering. Fix: the
 *       box resolve (aa.comp mode 2, the supersampling path) whenever the shown rect is minified; FXAA is not needed then.
 * PSX_C806=1 (runtime, default OFF; test aid TCP pgxp {"c806":0|1}). Host-only (present path; guest VRAM unchanged). */
extern int c806_on(void);   /* gpu.c (always built; OpenGL uses it too) */
static float c806_span(void) {
    static float sp = -1.0f;
    if (sp < 0.0f) { const char *e = getenv("PSX_C806_SPAN"); sp = (e && *e) ? (float)atof(e) : 2.0f; if (sp < 0.0f || sp > 8.0f) sp = 2.0f; }
    int v = c806_on();                      /* test aid: pgxp {"c806":v}, v > 1 = (span << 4) | (thr*256 << 8) | fx */
    return v > 1 && ((v >> 4) & 15) ? (float)((v >> 4) & 15) : sp;
}
static float c806_thr(void) {
    static float t = -1.0f;
    if (t < 0.0f) { const char *e = getenv("PSX_C806_THR"); t = (e && *e) ? (float)atof(e) : 0.25f; if (t <= 0.0f || t > 1.0f) t = 0.25f; }
    int v = c806_on();
    return v > 1 && ((v >> 8) & 255) ? (float)((v >> 8) & 255) / 256.0f : t;
}
static int c806_fx(void) {                  /* FXAA path: 3 = rendered grid (default), 1 = per window pixel (C598's) */
    int v = c806_on();
    return v > 1 && (v & 15) ? (v & 15) : 3;
}
static VkImage s_aa_img; static VkDeviceMemory s_aa_mem; static VkImageView s_aa_view;
static int s_aa_w, s_aa_h, s_aa_bad;
static VkSampler s_aa_samp; static VkDescriptorSetLayout s_aa_dsl; static VkDescriptorPool s_aa_pool;
static VkDescriptorSet s_aa_ds; static VkPipelineLayout s_aa_pl; static VkPipeline s_aa_pipe;
static void aa_free(void) {
    if (s_aa_view) { p_vkDestroyImageView(s_dev, s_aa_view, NULL); s_aa_view = VK_NULL_HANDLE; }
    if (s_aa_img)  { p_vkDestroyImage(s_dev, s_aa_img, NULL); s_aa_img = VK_NULL_HANDLE; }
    if (s_aa_mem)  { p_vkFreeMemory(s_dev, s_aa_mem, NULL); s_aa_mem = VK_NULL_HANDLE; }
    s_aa_w = s_aa_h = 0;
}
static void aa_free_all(void) {
    aa_free();
    if (s_aa_pipe) { p_vkDestroyPipeline(s_dev, s_aa_pipe, NULL); s_aa_pipe = VK_NULL_HANDLE; }
    if (s_aa_pl)   { p_vkDestroyPipelineLayout(s_dev, s_aa_pl, NULL); s_aa_pl = VK_NULL_HANDLE; }
    if (s_aa_pool) { p_vkDestroyDescriptorPool(s_dev, s_aa_pool, NULL); s_aa_pool = VK_NULL_HANDLE; }
    if (s_aa_dsl)  { p_vkDestroyDescriptorSetLayout(s_dev, s_aa_dsl, NULL); s_aa_dsl = VK_NULL_HANDLE; }
    if (s_aa_samp) { p_vkDestroySampler(s_dev, s_aa_samp, NULL); s_aa_samp = VK_NULL_HANDLE; }
}
/* pipeline + window-sized output image (made on first use / resize); 0 = unavailable (plain blit) */
static int aa_ready(int w, int h) {
    if (s_aa_bad) return 0;
    if (!s_aa_pipe) {
        VkSamplerCreateInfo sci = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        VkDescriptorSetLayoutBinding b[2] = {
            { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL },
            { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          1, VK_SHADER_STAGE_COMPUTE_BIT, NULL } };
        VkDescriptorSetLayoutCreateInfo lci = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        lci.bindingCount = 2; lci.pBindings = b;
        VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 } };
        VkDescriptorPoolCreateInfo pci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pci.maxSets = 1; pci.poolSizeCount = 2; pci.pPoolSizes = ps;
        VkPushConstantRange pr = { VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(AaPush) };
        VkPipelineLayoutCreateInfo pli = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr; pli.setLayoutCount = 1; pli.pSetLayouts = &s_aa_dsl;
        VkShaderModule cm = VK_NULL_HANDLE;
        int ok = p_vkCreateSampler(s_dev, &sci, NULL, &s_aa_samp) == VK_SUCCESS
              && p_vkCreateDescriptorSetLayout(s_dev, &lci, NULL, &s_aa_dsl) == VK_SUCCESS
              && p_vkCreateDescriptorPool(s_dev, &pci, NULL, &s_aa_pool) == VK_SUCCESS
              && p_vkCreatePipelineLayout(s_dev, &pli, NULL, &s_aa_pl) == VK_SUCCESS
              && (cm = make_module(spv_aa_comp, spv_aa_comp_size)) != VK_NULL_HANDLE;
        if (ok) {
            VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            ai.descriptorPool = s_aa_pool; ai.descriptorSetCount = 1; ai.pSetLayouts = &s_aa_dsl;
            VkComputePipelineCreateInfo ci = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
            ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module = cm; ci.stage.pName = "main";
            ci.layout = s_aa_pl;
            ok = p_vkAllocateDescriptorSets(s_dev, &ai, &s_aa_ds) == VK_SUCCESS
              && p_vkCreateComputePipelines(s_dev, VK_NULL_HANDLE, 1, &ci, NULL, &s_aa_pipe) == VK_SUCCESS;
        }
        if (cm) p_vkDestroyShaderModule(s_dev, cm, NULL);
        if (!ok) { aa_free_all(); s_aa_bad = 1; fprintf(stdout, "psxrecomp: C598 edge smoothing unavailable (pipeline)\n"); return 0; }
        fprintf(stdout, "psxrecomp: C598 edge smoothing on (mode %d, internal scale %d, C806 %d)\n", vk_renderer_c598_mode(), s_scale, c806_on());
    }
    if (s_aa_img && (s_aa_w != w || s_aa_h != h)) { c1010_device_idle("edges"); if (s_c1010_dead) return 0; aa_free(); }
    if (!s_aa_img) {
        if (!make_image(VK_FORMAT_R8G8B8A8_UNORM, w, h, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, &s_aa_img, &s_aa_mem, &s_aa_view)) { s_aa_bad = 1; return 0; }
        s_aa_w = w; s_aa_h = h;
        VkDescriptorImageInfo si = { s_aa_samp, s_vram_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo di = { VK_NULL_HANDLE, s_aa_view, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet wd[2] = {0};
        wd[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wd[0].dstSet = s_aa_ds; wd[0].dstBinding = 0;
        wd[0].descriptorCount = 1; wd[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wd[0].pImageInfo = &si;
        wd[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wd[1].dstSet = s_aa_ds; wd[1].dstBinding = 1;
        wd[1].descriptorCount = 1; wd[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; wd[1].pImageInfo = &di;
        p_vkUpdateDescriptorSets(s_dev, 2, wd, 0, NULL);
    }
    return 1;
}
/* record: VRAM rect -> s_aa_img (window size), ready as TRANSFER_SRC for the 1:1 blit; VRAM back in TRANSFER_SRC */
static void aa_record(VkCommandBuffer cb, int sx, int sy, int sw, int sh, int dw, int dh, int linear, int mode) {
    if (mode <= 0) mode = vk_renderer_c598_mode() >= 2 ? 2 : 1;
    if (mode == 2 && vk_renderer_c598_mode() >= 2 && dw > 0) {   /* C648: rendered px per window px (seam margin under supersampling; not C806's box) */
        float r = (float)sw / (float)dw;
        s_c648_ratio = r < 1.0f ? 1.0f : (r > 4.0f ? 4.0f : r);
    }
    vram_to(cb, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    img_barrier(cb, s_aa_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, s_aa_pipe);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, s_aa_pl, 0, 1, &s_aa_ds, 0, NULL);
    AaPush pp = { { (float)sx, (float)sy }, { (float)sw, (float)sh },
                  { 1.0f / (float)(VRAM_W * s_scale), 1.0f / (float)(VRAM_H * s_scale) }, { dw, dh }, mode, linear ? 1 : 0,
                  (mode == 3 || (mode == 1 && c806_on())) ? c806_span() : 0.0f,
                  (mode == 3 || (mode == 1 && c806_on())) ? c806_thr() : 0.0f };
    p_vkCmdPushConstants(cb, s_aa_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pp, &pp);
    p_vkCmdDispatch(cb, (uint32_t)((dw + 7) / 8), (uint32_t)((dh + 7) / 8), 1);
    img_barrier(cb, s_aa_img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
}

#if defined(PSX_HAVE_VK_BEETLE)
/* driver_personal C198: end the Beetle frame and present its scanout (display rect * scale),
 * letterboxed like ours; OSD + present_shot via finish_present. */
static int beetle_present(int disp_x, int disp_y, int w, int h, int linear, int force_4_3) {
    VkImage bimg = VK_NULL_HANDLE; VkImageLayout blay = VK_IMAGE_LAYOUT_UNDEFINED; unsigned bw = 0, bh = 0;
    uint64_t t0 = SDL_GetPerformanceCounter();
    int have = vkbeetle_frame(disp_x, disp_y, w, h, &bimg, &blay, &bw, &bh);
    s_perf_cur.bt_frame_us += perf_elapsed_us(t0);
    VkImage sc; VkCommandBuffer cb; uint32_t idx, fr;
    if (!acquire_present(&sc, &cb, &idx, &fr)) return 1;
    (void)force_4_3;
    img_barrier(cb, sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearColorValue black = {{0,0,0,1}};
    VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    p_vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
    if (have && bw && bh) {
        VkOffset3D dst[2];
        letterbox((int)s_sc_extent.width, (int)s_sc_extent.height, 4, 3, dst);
        img_barrier(cb, bimg, blay, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit blit = {0};
        blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.srcSubresource.layerCount = 1;
        blit.srcOffsets[1].x = (int32_t)bw; blit.srcOffsets[1].y = (int32_t)bh; blit.srcOffsets[1].z = 1;
        blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.dstSubresource.layerCount = 1;
        blit.dstOffsets[0] = dst[0]; blit.dstOffsets[1] = dst[1];
        p_vkCmdBlitImage(cb, bimg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         1, &blit, linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
        img_barrier(cb, bimg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, blay,
                    VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    }
    finish_present(cb, sc, idx, fr);
    perf_snapshot_present();
    return 1;
}
#endif

/* driver_personal C225 (Infrastructure #56): asynchronous present (PSX_C225_VK_ASYNC_PRESENT, default on, =0 off; needs the ours GPU
 * worker): the emulation thread queues the present as one record and goes on with the next frame; the worker records
 * and submits it after the frame's draws (stream order), so neither the fence on the worker nor the acquire / submit /
 * present calls cost the emulation thread. Frames with an OSD overlay (toast, volume, rewind, savestate menu) present
 * synchronously as before (the overlay pixels belong to the main thread). */
static int c225_async_present(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C225_VK_ASYNC_PRESENT"); on = !(e && e[0] == '0'); }   /* default ON since C225 tests; =0 off */
    return on;
}
int vk_renderer_async_present_on(void) {
    extern int g_gr_worker_on;
    return c225_async_present() && g_gr_worker_on && s_ctx_ok && !BEETLE_ON;
}
static void c225_present_rec(const int32_t *a) {
    C225Osd *o = a[6] >= 0 ? &s_c225_osd[a[6]] : NULL;
    static C225Osd none;                       /* no overlay: an empty snapshot (blit nothing, no host_osd call) */
    s_c225_osd_cur = o ? o : &none;
    vk_renderer_present_vram(a[0], a[1], a[2], a[3], a[4], a[5]);
    s_c225_osd_cur = NULL;
    if (o) atomic_store(&o->busy, 0);
}
int vk_renderer_present_vram(int disp_x, int disp_y, int w, int h,
                             int linear, int force_4_3) {
    if (vk_renderer_async_present_on() && !gr_on_worker()) {
        int slot = c225_osd_snapshot();
        if (slot != -2) {
            const int32_t a[7] = { disp_x, disp_y, w, h, linear, force_4_3, slot };
            if (gr_call_args(c225_present_rec, a, 7)) { host_osd_present_done(); return 1; }
            if (slot >= 0) atomic_store(&s_c225_osd[slot].busy, 0);
        }
    }
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    if (!s_ctx_ok) return 0;
#if defined(PSX_HAVE_VK_BEETLE)
    if (s_beetle_on) return beetle_present(disp_x, disp_y, w, h, linear, force_4_3);
#endif
    flush_cpu_upload();   /* displayed VRAM may include pending CPU writes */
    flush_tex_batch(); flush_geometry();
    if (s_vram_layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {   /* C225: a merged pass left it as attachment */
        VkCommandBuffer pc = begin_oneshot();
        vram_to(pc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        end_oneshot(pc);
    }
    c205_present_flush();   /* all draws submitted; VRAM in TRANSFER_SRC */
    VkImage sc; VkCommandBuffer cb; uint32_t idx, fr;
    if (!acquire_present(&sc, &cb, &idx, &fr)) return 1; /* frame skipped/recreated */
    c205_present_barrier(cb);

    int S = s_scale;
    img_barrier(cb, sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    /* clear the swapchain (letterbox bars) to black */
    VkClearColorValue black = {{0,0,0,1}};
    VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    p_vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);

    VkOffset3D dst[2];
    letterbox((int)s_sc_extent.width, (int)s_sc_extent.height,
              force_4_3 ? 4 : 4, force_4_3 ? 3 : 3, dst);

    VkImageBlit blit = {0};
    blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.srcSubresource.layerCount = 1;
    blit.srcOffsets[0].x = disp_x * S;        blit.srcOffsets[0].y = disp_y * S;
    blit.srcOffsets[1].x = (disp_x + w) * S;  blit.srcOffsets[1].y = (disp_y + h) * S;
    blit.srcOffsets[1].z = 1;
    blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.dstSubresource.layerCount = 1;
    blit.dstOffsets[0] = dst[0]; blit.dstOffsets[1] = dst[1];

    int aw = dst[1].x - dst[0].x, ah = dst[1].y - dst[0].y;
    int aam = vk_renderer_c598_mode() >= 2 ? 2 : (vk_renderer_c598_mode() ? 1 : 0);
    if (c806_on() && aam != 2 && w > 0 && h > 0) {   /* C806 (#326): minified -> box resolve; FXAA on the rendered grid */
        int minified = w * S > aw || h * S > ah;
        aam = minified ? 2 : (aam == 1 ? c806_fx() : 0);
    }
    if (aam && w > 0 && h > 0 && aw > 0 && ah > 0 && aa_ready(aw, ah)) {   /* C598 (#200) */
        aa_record(cb, disp_x * S, disp_y * S, w * S, h * S, aw, ah, linear, aam);
        blit.srcOffsets[0].x = 0; blit.srcOffsets[0].y = 0;
        blit.srcOffsets[1].x = aw; blit.srcOffsets[1].y = ah;
        p_vkCmdBlitImage(cb, s_aa_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
    } else
    /* VRAM image is parked in TRANSFER_SRC_OPTIMAL. */
    p_vkCmdBlitImage(cb, s_vram_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     1, &blit, linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);

    finish_present(cb, sc, idx, fr);
    if (c205_nowait()) c205_epoch_end(fr);   /* C205 item 3 */
    perf_snapshot_present();
    return 1;
}

void vk_renderer_present_blank(void) {
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    if (!s_ctx_ok) return;
#if defined(PSX_HAVE_VK_BEETLE)
    if (s_beetle_on) { beetle_present(0, 0, 0, 0, 0, 0); return; }
#endif
    flush_tex_batch(); flush_geometry(); gpu_sync();
    VkImage sc; VkCommandBuffer cb; uint32_t idx, fr;
    if (!acquire_present(&sc, &cb, &idx, &fr)) return;
    img_barrier(cb, sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearColorValue black = {{0,0,0,1}};
    VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    p_vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
    finish_present(cb, sc, idx, fr);
    perf_snapshot_present();
}

/* Present an ARGB8888 image (24-bit FMV / display-disabled clear) letterboxed.
 * The pixels are 0xAARRGGBB; little-endian byte order [B,G,R,A] matches a
 * B8G8R8A8_UNORM staging image, blitted straight to the swapchain. */
/* CPU-present resource cache (FMV path): the depth24 compose presents a new
 * frame 15-24x/s for minutes; creating + destroying a VkImage and a staging
 * buffer per frame is the same driver-allocation churn class the batched
 * upload fix killed. Cache both keyed by (w,h) — zero allocations at steady
 * state; the staging stays persistently mapped. Freed on resize + shutdown.
 * The per-frame vkQueueWaitIdle below also makes reuse race-free (the copy
 * from the staging has fully completed before the next frame rewrites it). */
static VkImage        s_cpres_img  = VK_NULL_HANDLE;
static VkDeviceMemory s_cpres_imem = VK_NULL_HANDLE;
static VkImageLayout  s_cpres_layout = VK_IMAGE_LAYOUT_UNDEFINED;
static VkBuffer       s_cpres_buf  = VK_NULL_HANDLE;
static VkDeviceMemory s_cpres_mem  = VK_NULL_HANDLE;
static void          *s_cpres_map  = NULL;
static int            s_cpres_w = 0, s_cpres_h = 0;

static void cpres_cache_free(void) {
    if (s_cpres_img)  { p_vkDestroyImage(s_dev, s_cpres_img, NULL);  s_cpres_img = VK_NULL_HANDLE; }
    if (s_cpres_imem) { p_vkFreeMemory(s_dev, s_cpres_imem, NULL);   s_cpres_imem = VK_NULL_HANDLE; }
    if (s_cpres_buf)  {
        staging_destroy(s_cpres_buf, s_cpres_mem);
        s_cpres_buf = VK_NULL_HANDLE;
        s_cpres_mem = VK_NULL_HANDLE;
    }
    s_cpres_map = NULL; s_cpres_w = s_cpres_h = 0;
    s_cpres_layout = VK_IMAGE_LAYOUT_UNDEFINED;
}

void vk_renderer_present_cpu(const uint32_t *pixels, int src_w, int src_h,
                             int linear, int force_4_3) {
    GR_FENCE(C205_S_N);   /* C225 */
    (void)force_4_3;
    if (!s_ctx_ok || !pixels || src_w <= 0 || src_h <= 0) { vk_renderer_present_blank(); return; }
#if defined(PSX_HAVE_VK_BEETLE)
    if (s_beetle_on) { VkImage i; VkImageLayout l; unsigned a, b; vkbeetle_frame(0, 0, 0, 0, &i, &l, &a, &b); }
#endif
    flush_tex_batch(); flush_geometry(); gpu_sync();

    if (s_cpres_w != src_w || s_cpres_h != src_h) {
        if (c1010_on()) c1010_idle("film"); else
        p_vkQueueWaitIdle(s_queue);      /* old resources may be in flight */
        cpres_cache_free();
        if (!make_staging((VkDeviceSize)src_w * src_h * 4,
                          &s_cpres_buf, &s_cpres_mem, &s_cpres_map)) {
            vk_renderer_present_blank(); return;
        }
        if (!make_image(VK_FORMAT_B8G8R8A8_UNORM, src_w, src_h,
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, &s_cpres_img, &s_cpres_imem, NULL)) {
            cpres_cache_free(); vk_renderer_present_blank(); return;
        }
        s_cpres_w = src_w; s_cpres_h = src_h;
        s_cpres_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    }
    memcpy(s_cpres_map, pixels, (size_t)src_w * src_h * 4);
    VkBuffer buf = s_cpres_buf;
    VkImage img = s_cpres_img;

    VkImage sc; VkCommandBuffer cb; uint32_t idx, fr;
    if (!acquire_present(&sc, &cb, &idx, &fr)) return;
    img_to(cb, img, &s_cpres_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy bc = {0};
    bc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; bc.imageSubresource.layerCount = 1;
    bc.imageExtent.width = src_w; bc.imageExtent.height = src_h; bc.imageExtent.depth = 1;
    p_vkCmdCopyBufferToImage(cb, buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bc);
    img_to(cb, img, &s_cpres_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    img_barrier(cb, sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearColorValue black = {{0,0,0,1}};
    VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    p_vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);

    VkOffset3D dst[2];
    letterbox((int)s_sc_extent.width, (int)s_sc_extent.height, 4, 3, dst);
    /* Short GP1(07h) bands: letterbox inside the 4:3 rect (see GL present). */
    if (src_h > 0 && src_h < 240) {
        int box_h = dst[1].y - dst[0].y;
        int content_h = (box_h * src_h) / 240;
        if (content_h < 1) content_h = 1;
        int y0 = dst[0].y + (box_h - content_h) / 2;
        dst[0].y = y0;
        dst[1].y = y0 + content_h;
    }
    VkImageBlit blit = {0};
    blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; blit.srcSubresource.layerCount = 1;
    blit.srcOffsets[1].x = src_w; blit.srcOffsets[1].y = src_h; blit.srcOffsets[1].z = 1;
    blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; blit.dstSubresource.layerCount = 1;
    blit.dstOffsets[0] = dst[0]; blit.dstOffsets[1] = dst[1];
    p_vkCmdBlitImage(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     1, &blit, linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
    finish_present(cb, sc, idx, fr);

    /* Cached resources are rewritten next frame: wait for this frame's copy +
     * blit to complete first (FMV cadence is 15-24 fps; one idle-wait per
     * movie frame is cheap, and it is what makes the persistent staging safe). */
    if (c1010_on()) c1010_idle("film"); else
    p_vkQueueWaitIdle(s_queue);
    perf_snapshot_present();
}

/* GPU-direct native-wide present: blit the displayed buffer's wide surface
 * band straight to the swapchain (no readback), mirroring
 * gl_renderer_present_wide_fbo. Letterbox aspect generalises past 16:9:
 * the 4:3 native frame widened by EXTRA presents at (4*wide_w : 3*native_w).
 * Returns 0 when no wide surface exists for disp_x (caller falls back). */
int vk_renderer_present_wide(int disp_x, int disp_y, int disp_h, int linear) {
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    if (!s_ctx_ok || !s_ready || s_wide_w <= 0) return 0;
    int i = -1;
    for (int k = 0; k < VK_WIDE_MAX_SURF; k++)
        if (s_wide_img[k] && s_wide_base[k] == disp_x) { i = k; break; }
    if (i < 0) return 0;
    flush_cpu_upload();
    flush_tex_batch(); flush_geometry(); c205_present_flush();
    VkImage sc; VkCommandBuffer cb; uint32_t idx, fr;
    if (!acquire_present(&sc, &cb, &idx, &fr)) return 1;  /* frame skipped/recreated */
    c205_present_barrier(cb);

    int S = s_scale;
    img_barrier(cb, sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearColorValue black = {{0, 0, 0, 1}};
    VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    p_vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);

    img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    int native_w = s_wide_w - 2 * s_wide_offset;
    if (native_w <= 0) native_w = s_wide_w;
    VkOffset3D dst[2];
    letterbox((int)s_sc_extent.width, (int)s_sc_extent.height,
              4 * s_wide_w, 3 * native_w, dst);

    int sy0 = disp_y * S, sy1 = (disp_y + disp_h) * S;
    if (sy0 < 0) sy0 = 0;
    if (sy1 > VRAM_H * S) sy1 = VRAM_H * S;
    VkImageBlit blit = {0};
    blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.srcSubresource.layerCount = 1;
    blit.srcOffsets[0].x = 0;              blit.srcOffsets[0].y = sy0;
    blit.srcOffsets[1].x = s_wide_w * S;   blit.srcOffsets[1].y = sy1;
    blit.srcOffsets[1].z = 1;
    blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.dstSubresource.layerCount = 1;
    blit.dstOffsets[0] = dst[0]; blit.dstOffsets[1] = dst[1];
    p_vkCmdBlitImage(cb, s_wide_img[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     1, &blit, linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
    img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    finish_present(cb, sc, idx, fr);
    if (c205_nowait()) c205_epoch_end(fr);   /* C205 item 3 */
    perf_snapshot_present();
    return 1;
}

void vk_renderer_sync_cpu(void) {
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    if (!s_ctx_ok || BEETLE_ON || c225_shadow()) return;   /* Beetle variant / C225 shadow: the software VRAM is the authority */
    ensure_cpu();   /* drain batches, pack hr->raw, copy raw->CPU mirror */
}

/* Dump the last `count` per-frame perf records as a JSON array (oldest..newest).
 * Always-on; the debug-server "vk_perf" command reads this to find which op
 * explodes during a transition stall (e.g. allocs jumping 10 -> thousands). */
int vk_perf_json(char *out, int cap, int count) {
    uint32_t total = s_perf_head;
    uint32_t n = ((uint32_t)count < total) ? (uint32_t)count : total;
    if (n > VK_PERF_RING) n = VK_PERF_RING;
    int o = snprintf(out, cap, "[");
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = total - n + i;          /* frame index, oldest..newest */
        VkPerf *p = &s_perf_ring[k % VK_PERF_RING];
        o += snprintf(out + o, cap - o,
            "%s{\"f\":%u,\"qpc\":%llu,\"wait_us\":%u,\"acquire_us\":%u,\"present_us\":%u,"
            "\"alloc\":%u,\"alloc_kb\":%u,\"oneshot\":%u,\"submit\":%u,"
            "\"sync\":%u,\"pack\":%u,\"blit\":%u,\"upload\":%u,\"copy\":%u,"
            "\"geo\":%u,\"tex\":%u,\"wide\":%u,\"wclr\":%u,\"beetle\":%d,\"bt_us\":%u}",
            i ? "," : "",
            p->present_idx, (unsigned long long)p->present_qpc,
            p->wait_us, p->acquire_us, p->present_us,
            p->allocs, p->alloc_kb, p->oneshots, p->submits,
            p->syncs, p->pack_flushes, p->blits, p->upload_blocks, p->copy_rects,
            p->geo_flushes, p->tex_flushes, p->wide_passes, p->wide_clears,
            BEETLE_ON, p->bt_frame_us);
        if (o >= cap - 256) break;
    }
    o += snprintf(out + o, cap - o, "]");
    return o;
}

/* ---- render-pass + coherency helpers ----------------------------------- */
/* Half an HR pixel in native units, minus 1/64 to keep exact-edge samples off
 * texel centres (see geo.vert / the GL backend's u_shift). */
static float px_shift(void) { return 0.5f / (float)s_scale - 1.0f / 64.0f; }

static void set_vp_full(VkCommandBuffer cb) {
    VkViewport vp = { 0.f, 0.f, (float)(VRAM_W * s_scale), (float)(VRAM_H * s_scale), 0.f, 1.f };
    p_vkCmdSetViewport(cb, 0, 1, &vp);
}
static void set_scissor_px(VkCommandBuffer cb, int x, int y, int w, int h) {
    if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
    if (x + w > VRAM_W) w = VRAM_W - x; if (y + h > VRAM_H) h = VRAM_H - y;
    if (w < 0) w = 0; if (h < 0) h = 0;
    VkRect2D sc = { { x * s_scale, y * s_scale }, { (uint32_t)(w * s_scale), (uint32_t)(h * s_scale) } };
    p_vkCmdSetScissor(cb, 0, 1, &sc);
}

/* A same-layout transition is elided by img_to(), while the render pass has
 * no external dependency. Explicitly order a preceding pass's attachment
 * writes before a following LOAD/blend pass on the same color image. */
static void color_self_barrier(VkCommandBuffer cb, VkImage img) {
    VkImageMemoryBarrier barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = img;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    p_vkCmdPipelineBarrier(cb,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        0, 0, NULL, 0, NULL, 1, &barrier);
}

static void begin_geo_pass(VkCommandBuffer cb) {
    c225_pass_close();
    /* Explicit stencil ordering across one-shot submits: this pass both TESTS
     * and WRITES the stencil (PSX mask bits) that a PRIOR submit's pass wrote.
     * Cross-submit ordering previously rode on the COLOR image barriers'
     * execution dependencies alone — no memory dependency covered the DS
     * attachment, which is spec-fragile (worked on this NVIDIA driver, could
     * produce mask-bit flicker elsewhere). A self-barrier on the stencil
     * aspect (late-tests write -> early-tests read|write) makes prior stencil
     * writes visible before this pass's tests, per submission order. */
    VkImageMemoryBarrier db = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    db.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    db.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    db.srcQueueFamilyIndex = db.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    db.image = s_ds_img;
    db.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT | (c648_cover_on() ? VK_IMAGE_ASPECT_DEPTH_BIT : 0);
    db.subresourceRange.levelCount = 1;
    db.subresourceRange.layerCount = 1;
    db.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    db.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    p_vkCmdPipelineBarrier(cb,
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        0, 0, NULL, 0, NULL, 1, &db);
    color_self_barrier(cb, s_vram_img);
    VkRenderPassBeginInfo rp = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    rp.renderPass = s_rpass; rp.framebuffer = s_fbo;
    rp.renderArea.extent.width = VRAM_W * s_scale;
    rp.renderArea.extent.height = VRAM_H * s_scale;
    p_vkCmdBeginRenderPass(cb, &rp, VK_SUBPASS_CONTENTS_INLINE);
}
/* Bind a graphics pipeline implementing GL's mask_stencil: check==0 -> SET
 * (always+replace, ref=write_val); check!=0 -> test stored==0 and write 1 via
 * INVERT (write_val!=0) or leave (write_val==0), ref=0. */
static void bind_masked(VkCommandBuffer cb, int prog, int topo, int blend, int check, int write_val) {
    int stencil = !check ? 0 : (write_val ? 2 : 1);
    VkPipeline p = get_pipeline(prog, topo, blend, stencil, 0);
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    p_vkCmdSetStencilReference(cb, VK_STENCIL_FACE_FRONT_AND_BACK, check ? 0u : (uint32_t)write_val);
}
/* Like bind_masked but with ALL colour writes disabled (stencil-only pass). */
static void bind_masked_stencil_only(VkCommandBuffer cb, int prog, int topo, int check, int write_val) {
    int stencil = !check ? 0 : (write_val ? 2 : 1);
    VkPipeline p = get_pipeline(prog, topo, 0, stencil, 1);
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    p_vkCmdSetStencilReference(cb, VK_STENCIL_FACE_FRONT_AND_BACK, check ? 0u : (uint32_t)write_val);
}

/* Host-visible staging buffer (TRANSFER_SRC). */
static int make_staging(VkDeviceSize bytes, VkBuffer *buf, VkDeviceMemory *mem, void **map) {
    int best = -1;
    for (int i = 0; i < STAGING_CACHE_CAP; ++i) {
        StagingCacheEntry *entry = &s_staging_cache[i];
        if (!entry->busy && entry->buf && entry->size >= bytes &&
            (best < 0 || entry->size < s_staging_cache[best].size))
            best = i;
    }
    if (best >= 0) {
        StagingCacheEntry *entry = &s_staging_cache[best];
        entry->busy = 1;
        *buf = entry->buf;
        *mem = entry->mem;
        *map = entry->map;
        return 1;
    }

    VkBufferCreateInfo bci = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    /* driver_personal C198: the readbacks (ensure_cpu, wide band, present_shot) copy INTO these
     * buffers, so TRANSFER_DST is required too (TRANSFER_SRC only was a spec violation that
     * NVIDIA tolerates; stricter drivers may not). */
    bci.size = bytes; bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (p_vkCreateBuffer(s_dev, &bci, NULL, buf) != VK_SUCCESS) return 0;
    VkMemoryRequirements req; p_vkGetBufferMemoryRequirements(s_dev, *buf, &req);
    VkMemoryAllocateInfo mi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    mi.allocationSize = req.size;
    mi.memoryTypeIndex = find_mem_type(req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mi.memoryTypeIndex == UINT32_MAX || p_vkAllocateMemory(s_dev, &mi, NULL, mem) != VK_SUCCESS) {
        p_vkDestroyBuffer(s_dev, *buf, NULL); return 0;
    }
    p_vkBindBufferMemory(s_dev, *buf, *mem, 0);
    if (p_vkMapMemory(s_dev, *mem, 0, bytes, 0, map) != VK_SUCCESS) {
        p_vkDestroyBuffer(s_dev, *buf, NULL);
        p_vkFreeMemory(s_dev, *mem, NULL);
        return 0;
    }
    int cmax = c565_cache_max(bytes);   /* C565: small buffers fill the extra slots first (the 16 stay for the rest) */
    for (int k = 0; k < cmax; ++k) {
        int i = cmax > STAGING_CACHE_MAX ? (k + STAGING_CACHE_MAX) % cmax : k;
        if (!s_staging_cache[i].buf) {
            s_staging_cache[i].buf = *buf;
            s_staging_cache[i].mem = *mem;
            s_staging_cache[i].size = bytes;
            s_staging_cache[i].map = *map;
            s_staging_cache[i].busy = 1;
            break;
        }
    }
    s_perf_cur.allocs++;
    s_perf_cur.alloc_kb += (uint32_t)(bytes / 1024);
    return 1;
}
static void free_staging(VkBuffer buf, VkDeviceMemory mem) {
    staging_release(buf, mem);
}

/* hr -> raw mirror: pack the dirty rect via the compute pass (top-left sample of
 * each SxS block). Caller has already drained the batches that dirtied it. */
static void pack_flush(void) {
    if (!s_ready || !s_pack_dirty.set) return;
    s_perf_cur.pack_flushes++;
    int x = s_pack_dirty.x0, y = s_pack_dirty.y0;
    int w = s_pack_dirty.x1 - s_pack_dirty.x0 + 1;
    int h = s_pack_dirty.y1 - s_pack_dirty.y0 + 1;
    rect_clear(&s_pack_dirty);
    VkCommandBuffer cb = begin_oneshot();
    vram_to(cb, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);     /* hr sampled */
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_GENERAL); /* raw storage */
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, s_pipe_pack);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, s_pl_pack, 0, 1, &s_ds_pack, 0, NULL);
    PackPush pp = { s_scale, x, y };
    p_vkCmdPushConstants(cb, s_pl_pack, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pp, &pp);
    p_vkCmdDispatch(cb, (uint32_t)((w + 7) / 8), (uint32_t)((h + 7) / 8), 1);
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    end_oneshot(cb);
    c1010_painted((double)w * h);
}

/* Ensure the raw mirror is current for a textured draw sampling the given page
 * / CLUT (mirrors the GL backend). */
static void flush_pack_if_sampling(int tpx, int tpy, int depth, int clx, int cly) {
    if (!s_pack_dirty.set) return;
    int page_w = depth == 0 ? 64 : depth == 1 ? 128 : 256;
    if (rect_intersects(&s_pack_dirty, tpx, tpy, tpx + page_w - 1, tpy + 255)) {
        flush_tex_batch(); pack_flush(); return;
    }
    if (depth <= 1) {
        int n = depth == 0 ? 16 : 256;
        if (rect_intersects(&s_pack_dirty, clx, cly, clx + n - 1, cly)) {
            flush_tex_batch(); pack_flush();
        }
    }
}

/* Blit a native [x,y,w,h] rect from src_img into the hr image (two STP passes,
 * bit15 -> stencil mirror). plain=1 (CPU upload: SET stencil, src already final)
 * or plain=0 (VRAM copy: honour mask set/check). src_div: 1 hr-res src, S native.
 * Marks the dest pack-dirty when mark_pack (copies re-derive raw from hr). */
static void blit_region(int x, int y, int w, int h, VkImageView src_view,
                        VkImage src_img, VkImageLayout *src_layout,
                        int src_div, int sox, int soy, int plain, int mark_pack) {
    if (w <= 0 || h <= 0) return;
    s_perf_cur.blits++;
    if ((uint32_t)s_ds_blit_idx >= c205_limit(&s_ring_ds)) {    /* C205 item 3: ring end = oldest in-flight epoch */
        if (c205_ring_room(&s_ring_ds, 1)) s_ds_blit_idx = 0;
        else gpu_sync();   /* ring exhausted: drain, reset idx */
    }
    VkDescriptorSet ds = s_ds_blit_ring[s_ds_blit_idx++];
    VkDescriptorImageInfo ii = { s_samp, src_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet wr = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr.dstSet = ds; wr.dstBinding = 0; wr.descriptorCount = 1;
    wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr.pImageInfo = &ii;
    p_vkUpdateDescriptorSets(s_dev, 1, &wr, 0, NULL);

    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, src_img, src_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vram_to(cb, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    begin_geo_pass(cb);
    set_vp_full(cb); set_scissor_px(cb, x, y, w, h);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, s_pl_blit, 0, 1, &ds, 0, NULL);
    BlitPush bp = {0};
    bp.shift = px_shift(); bp.maskset = plain ? 0 : s_mask_set; bp.src_div = src_div;
    bp.src_off[0] = sox; bp.src_off[1] = soy;
    bp.rect[0] = x; bp.rect[1] = y; bp.rect[2] = x + w; bp.rect[3] = y + h;
    int chk = plain ? 0 : s_mask_check;
    /* pass 1: bit15=0 texels, write stencil 0 (or honour mask set) */
    bind_masked(cb, 2, 0, 0, chk, plain ? 0 : s_mask_set);
    bp.stp_pass = 1;
    p_vkCmdPushConstants(cb, s_pl_blit, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof bp, &bp);
    p_vkCmdDraw(cb, 6, 1, 0, 0);
    /* pass 2: bit15=1 texels, write stencil 1 */
    bind_masked(cb, 2, 0, 0, chk, 1);
    bp.stp_pass = 2;
    p_vkCmdPushConstants(cb, s_pl_blit, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof bp, &bp);
    p_vkCmdDraw(cb, 6, 1, 0, 0);
    p_vkCmdEndRenderPass(cb);
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    end_oneshot(cb);
    if (mark_pack) rect_add(&s_pack_dirty, x, y, x + w - 1, y + h - 1);
    s_gpu_dirty = 1;
    c1010_painted(2.0 * w * h);
}

/* ---- VRAM transfers (CPU <-> GPU image) -------------------------------- */
/* Upload a w x h block of 1555 pixels at (x,y). The raw mirror takes the exact
 * 1555 bits directly (CLUT indices must survive), and the hr render target is
 * updated via a blit so the stencil bit15 mirror stays exact. */
static void vram_upload_block(int x, int y, int w, int h, const uint16_t *data) {
    if (w <= 0 || h <= 0 || !s_ready) return;
    s_perf_cur.upload_blocks++;
    flush_tex_batch(); flush_geometry();

    /* 1) raw mirror: native 1555, exact. */
    VkBuffer rbuf; VkDeviceMemory rmem; void *rmap;
    if (make_staging((VkDeviceSize)w * h * 2, &rbuf, &rmem, &rmap)) {
        memcpy(rmap, data, (size_t)w * h * 2);
        VkCommandBuffer cb = begin_oneshot();
        img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy rc = {0};
        rc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; rc.imageSubresource.layerCount = 1;
        rc.imageOffset.x = x; rc.imageOffset.y = y;
        rc.imageExtent.width = w; rc.imageExtent.height = h; rc.imageExtent.depth = 1;
        p_vkCmdCopyBufferToImage(cb, rbuf, s_raw_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rc);
        img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        end_oneshot(cb);
        defer_staging(rbuf, rmem);   /* copy in flight; freed at next gpu_sync */
    }

    /* 2) native RGBA8 staging -> upload image. */
    VkBuffer ubuf; VkDeviceMemory umem; void *umap;
    if (make_staging((VkDeviceSize)w * h * 4, &ubuf, &umem, &umap)) {
        uint8_t *m = (uint8_t*)umap;
        for (int i = 0; i < w * h; i++) rgb555_to_rgba8(data[i], m + (size_t)i * 4);
        VkCommandBuffer cb = begin_oneshot();
        img_to(cb, s_up_img, &s_up_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy uc = {0};
        uc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; uc.imageSubresource.layerCount = 1;
        uc.imageOffset.x = x; uc.imageOffset.y = y;
        uc.imageExtent.width = w; uc.imageExtent.height = h; uc.imageExtent.depth = 1;
        p_vkCmdCopyBufferToImage(cb, ubuf, s_up_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &uc);
        end_oneshot(cb);
        defer_staging(ubuf, umem);   /* copy in flight; freed at next gpu_sync */
        /* 3) blit upload image -> hr (native src: src_div=S, off 0). */
        blit_region(x, y, w, h, s_up_view, s_up_img, &s_up_layout, s_scale, 0, 0, 1, 0);
    }
}

/* CPU -> GPU: flush accumulated CPU-side VRAM writes as ONE upload (see
 * s_up_rects). vram_upload_block drains the draw batches first, so PS1
 * submission order is preserved: every draw appended before these writes has
 * landed by the time the upload writes VRAM, and every GPU-op entry point
 * calls this before touching VRAM so the writes land before later ops. */
static void flush_cpu_upload(void) {
    if (s_up_nrects == 0 || !s_ready || !s_vram) return;
    /* Snapshot + clear first (re-entrancy safe: up_add overflow calls back). */
    DirtyRect rects[UP_RECTS_MAX];
    int nrects = s_up_nrects;
    memcpy(rects, s_up_rects, (size_t)nrects * sizeof(DirtyRect));
    s_up_nrects = 0;

    flush_tex_batch(); flush_geometry();   /* PS1 order: queued draws land first */
    s_perf_cur.upload_blocks++;

    /* COALESCED upload: exactly TWO queue submits per flush regardless of rect
     * count (one for the buffer->image copies, one render pass for the hr
     * blits). The naive per-rect vram_upload_block/blit_region loop paid
     * 2 staging allocs + 3 submits PER RECT — with the exact-rect list feeding
     * MDEC macroblock streams that re-created the boot-wedge submit churn the
     * batched-upload fix existed to kill (measured 0.7 fps at the Tomba2
     * Whoopee logo). Rect data is packed back-to-back in ONE 1555 staging +
     * ONE RGBA8 staging, addressed via VkBufferImageCopy bufferOffset. */
    size_t total = 0;
    for (int i = 0; i < nrects; i++)
        total += vk_upload_aligned_texels(
            (size_t)(rects[i].x1 - rects[i].x0 + 1) *
            (size_t)(rects[i].y1 - rects[i].y0 + 1));
    if (total == 0) return;

    VkBuffer rbuf; VkDeviceMemory rmem; void *rmap;
    if (!make_staging((VkDeviceSize)total * 2, &rbuf, &rmem, &rmap)) return;
    VkBuffer ubuf; VkDeviceMemory umem; void *umap;
    if (!make_staging((VkDeviceSize)total * 4, &ubuf, &umem, &umap)) {
        defer_staging(rbuf, rmem);
        return;
    }

    VkBufferImageCopy rcopies[UP_RECTS_MAX], ucopies[UP_RECTS_MAX];
    memset(rcopies, 0, sizeof rcopies); memset(ucopies, 0, sizeof ucopies);
    size_t texoff = 0;
    uint16_t *rdst = (uint16_t *)rmap;
    uint8_t  *udst = (uint8_t *)umap;
    for (int i = 0; i < nrects; i++) {
        int x = rects[i].x0, y = rects[i].y0;
        int w = rects[i].x1 - rects[i].x0 + 1;
        int h = rects[i].y1 - rects[i].y0 + 1;
        for (int row = 0; row < h; row++) {
            const uint16_t *src = s_vram + (size_t)(y + row) * VRAM_W + x;
            memcpy(rdst + texoff + (size_t)row * w, src, (size_t)w * 2);
            uint8_t *m = udst + (texoff + (size_t)row * w) * 4;
            for (int col = 0; col < w; col++)
                rgb555_to_rgba8(src[col], m + (size_t)col * 4);
        }
        rcopies[i].bufferOffset = (VkDeviceSize)texoff * 2;
        rcopies[i].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        rcopies[i].imageSubresource.layerCount = 1;
        rcopies[i].imageOffset.x = x; rcopies[i].imageOffset.y = y;
        rcopies[i].imageExtent.width = w; rcopies[i].imageExtent.height = h;
        rcopies[i].imageExtent.depth = 1;
        ucopies[i] = rcopies[i];
        ucopies[i].bufferOffset = (VkDeviceSize)texoff * 4;
        /* Padding prevents an odd-sized R16 rect from leaving all following
         * VkBufferImageCopy offsets at two modulo four bytes. */
        texoff += vk_upload_aligned_texels((size_t)w * h);
    }

    /* Submit 1: both image copy sets. */
    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    p_vkCmdCopyBufferToImage(cb, rbuf, s_raw_img,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             (uint32_t)nrects, rcopies);
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    img_to(cb, s_up_img, &s_up_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    p_vkCmdCopyBufferToImage(cb, ubuf, s_up_img,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             (uint32_t)nrects, ucopies);
    end_oneshot(cb);
    defer_staging(rbuf, rmem);
    defer_staging(ubuf, umem);

    /* Submit 2: one render pass, N scissored 2-draw blits upload-image -> hr
     * (plain blit semantics, matching vram_upload_block's blit_region call:
     * mask writes off, no pack mark — uploaded content IS the CPU data). */
    VkDescriptorSet ds = s_ds_up_c565;   /* C565: the fixed set (no ring slot, no ring-exhausted queue wait) */
    if (!ds) {
    if ((uint32_t)s_ds_blit_idx >= c205_limit(&s_ring_ds)) {
        if (c205_ring_room(&s_ring_ds, 1)) s_ds_blit_idx = 0;
        else gpu_sync();
    }
    ds = s_ds_blit_ring[s_ds_blit_idx++];
    VkDescriptorImageInfo ii = { s_samp, s_up_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet wr = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr.dstSet = ds; wr.dstBinding = 0; wr.descriptorCount = 1;
    wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr.pImageInfo = &ii;
    p_vkUpdateDescriptorSets(s_dev, 1, &wr, 0, NULL);
    }
    cb = begin_oneshot();
    img_to(cb, s_up_img, &s_up_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vram_to(cb, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    begin_geo_pass(cb);
    set_vp_full(cb);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, s_pl_blit, 0, 1, &ds, 0, NULL);
    for (int i = 0; i < nrects; i++) {
        int x = rects[i].x0, y = rects[i].y0;
        int w = rects[i].x1 - rects[i].x0 + 1;
        int h = rects[i].y1 - rects[i].y0 + 1;
        set_scissor_px(cb, x, y, w, h);
        s_perf_cur.blits++;
        BlitPush bp = {0};
        bp.shift = px_shift(); bp.maskset = 0; bp.src_div = s_scale;
        bp.src_off[0] = 0; bp.src_off[1] = 0;
        bp.rect[0] = x; bp.rect[1] = y; bp.rect[2] = x + w; bp.rect[3] = y + h;
        bind_masked(cb, 2, 0, 0, 0, 0);
        bp.stp_pass = 1;
        p_vkCmdPushConstants(cb, s_pl_blit, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof bp, &bp);
        p_vkCmdDraw(cb, 6, 1, 0, 0);
        bind_masked(cb, 2, 0, 0, 0, 1);
        bp.stp_pass = 2;
        p_vkCmdPushConstants(cb, s_pl_blit, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof bp, &bp);
        p_vkCmdDraw(cb, 6, 1, 0, 0);
    }
    p_vkCmdEndRenderPass(cb);
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    end_oneshot(cb);
    s_gpu_dirty = 1;
}

/* GPU -> CPU mirror: drain batches, pack, copy the whole raw mirror down. */
static void ensure_cpu(void) {
    extern int psx_netplay_active(void);
    if (!s_ready || !s_gpu_dirty || !s_vram) return;
    if (psx_netplay_active()) {
        s_gpu_dirty = 0;
        return;
    }
    flush_cpu_upload();   /* readback overwrites s_vram: pending writes land first */
    flush_tex_batch(); flush_geometry();
    /* Readback must reflect ALL current hr content, not just the incremental
     * s_pack_dirty rect. pack_flush() packs only that rect and early-returns if
     * it is unset — so draws that updated hr (and present) but never marked the
     * pack rect (e.g. the BIOS shell after the logo) left the raw mirror stale,
     * and screenshots/guest VRAM reads returned an old frame (the logo) while
     * the live window showed the shell. Force a full-frame pack here; this path
     * is readback-only (NOT the per-frame present path), so the cost is paid
     * only on screenshots / guest VRAM reads, never every frame. */
    rect_add(&s_pack_dirty, 0, 0, VRAM_W - 1, VRAM_H - 1);
    pack_flush();
    VkBuffer buf; VkDeviceMemory mem; void *map;
    if (!make_staging((VkDeviceSize)VRAM_W * VRAM_H * 2, &buf, &mem, &map)) return;
    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy rc = {0};
    rc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; rc.imageSubresource.layerCount = 1;
    rc.imageExtent.width = VRAM_W; rc.imageExtent.height = VRAM_H; rc.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(cb, s_raw_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &rc);
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    end_oneshot(cb);
    gpu_sync();   /* the readback result must be complete before we read it */
    memcpy(s_vram, map, (size_t)VRAM_W * VRAM_H * 2);
    free_staging(buf, mem);
    s_gpu_dirty = 0;
}

/* ---- C205 item 6 (Infrastructure #27): asynchronous VRAM readback for the dev display ring --------------------
 * The debug server's display ring (developer tools) wants each vblank's display rect + full VRAM. Through ensure_cpu
 * that is a full pack + copy + vkQueueWaitIdle per vblank (~1.9 ms of the emulation thread, C205a). Here the same pack
 * + copy is recorded into the frame's work (a staging slot), and the pixels are taken once the GPU finished it, a
 * present or two later (no wait); the data is still that vblank's. The CPU mirror / s_gpu_dirty are not touched: guest
 * VRAM reads keep syncing themselves exactly as with the ring off. PSX_C205_RING_ASYNC=0: the old synchronous path. */
#define ARB_N 6
static struct { VkBuffer buf; VkDeviceMemory mem; void *map; uint64_t seq; uint32_t tag; int busy; } s_arb[ARB_N];
int vk_renderer_async_ring_on(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C205_RING_ASYNC"); on = !(e && e[0] == '0'); }
    extern int psx_netplay_active(void);
    return on && s_ctx_ok && s_ready && !BEETLE_ON && !c225_shadow() && s_vram && !psx_netplay_active();
}
int vk_renderer_async_vram_kick(uint32_t tag) {
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    if (!vk_renderer_async_ring_on()) return 0;
    int k = -1;
    for (int i = 0; i < ARB_N; i++) if (!s_arb[i].busy) { k = i; break; }
    if (k < 0) return 0;
    if (!s_arb[k].buf) {
        VkBufferCreateInfo bci = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = (VkDeviceSize)VRAM_W * VRAM_H * 2; bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (p_vkCreateBuffer(s_dev, &bci, NULL, &s_arb[k].buf) != VK_SUCCESS) { s_arb[k].buf = VK_NULL_HANDLE; return 0; }
        VkMemoryRequirements req; p_vkGetBufferMemoryRequirements(s_dev, s_arb[k].buf, &req);
        VkMemoryAllocateInfo mi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        mi.allocationSize = req.size;
        mi.memoryTypeIndex = find_mem_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                           VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (mi.memoryTypeIndex == UINT32_MAX)
            mi.memoryTypeIndex = find_mem_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (mi.memoryTypeIndex == UINT32_MAX || p_vkAllocateMemory(s_dev, &mi, NULL, &s_arb[k].mem) != VK_SUCCESS) {
            p_vkDestroyBuffer(s_dev, s_arb[k].buf, NULL); s_arb[k].buf = VK_NULL_HANDLE; return 0;
        }
        p_vkBindBufferMemory(s_dev, s_arb[k].buf, s_arb[k].mem, 0);
        if (p_vkMapMemory(s_dev, s_arb[k].mem, 0, bci.size, 0, &s_arb[k].map) != VK_SUCCESS) {
            p_vkDestroyBuffer(s_dev, s_arb[k].buf, NULL); p_vkFreeMemory(s_dev, s_arb[k].mem, NULL);
            s_arb[k].buf = VK_NULL_HANDLE; s_arb[k].mem = VK_NULL_HANDLE; return 0;
        }
    }
    flush_cpu_upload();   /* as ensure_cpu: pending CPU writes, open batches, then a full pack */
    flush_tex_batch(); flush_geometry();
    rect_add(&s_pack_dirty, 0, 0, VRAM_W - 1, VRAM_H - 1);
    pack_flush();
    VkCommandBuffer cb = begin_oneshot();
    if (!cb) return 0;
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy rc = {0};
    rc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; rc.imageSubresource.layerCount = 1;
    rc.imageExtent.width = VRAM_W; rc.imageExtent.height = VRAM_H; rc.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(cb, s_raw_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s_arb[k].buf, 1, &rc);
    VkBufferMemoryBarrier bb = { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER };
    bb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; bb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    bb.srcQueueFamilyIndex = bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bb.buffer = s_arb[k].buf; bb.size = VK_WHOLE_SIZE;
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, NULL, 1, &bb, 0, NULL);
    img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    end_oneshot(cb);
    s_arb[k].seq = ++s_seq_now; s_arb[k].tag = tag; s_arb[k].busy = 1;
    return 1;
}
/* Deliver the oldest finished readback (copy 1024x512 halfwords to out, *tag = its kick tag): 1, else 0.
 * wait = 1: finish it now (fence wait, or a drain when its epoch is still open). */
int vk_renderer_async_vram_poll(int wait, uint32_t *tag, uint16_t *out) {
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    int k = -1;
    for (int i = 0; i < ARB_N; i++)
        if (s_arb[i].busy && (k < 0 || s_arb[i].seq < s_arb[k].seq)) k = i;
    if (k < 0) return 0;
    uint64_t q = s_arb[k].seq;
    if (q > s_seq_done) {
        for (int i = 0; i < 2 && q > s_seq_done; i++) {          /* ended epochs: done once their present fence is */
            if (!s_wp_busy[i] || s_wp_seq_end[i] < q || i == s_wp) continue;
            uint32_t f = s_wp_fence[i];
            int signaled = s_fence_gen[f] != s_wp_gen[i] || p_vkGetFenceStatus(s_dev, s_fence[f]) == VK_SUCCESS;
            if (signaled || wait) c205_pool_wait(i);
        }
        if (q > s_seq_done) {
            if (!wait) return 0;
            gpu_sync();                                          /* still in the open epoch */
        }
    }
    if (out) memcpy(out, s_arb[k].map, (size_t)VRAM_W * VRAM_H * 2);
    if (tag) *tag = s_arb[k].tag;
    s_arb[k].busy = 0;
    return 1;
}
static void arb_free_all(void) {
    for (int i = 0; i < ARB_N; i++) {
        if (s_arb[i].buf) { p_vkUnmapMemory(s_dev, s_arb[i].mem); p_vkDestroyBuffer(s_dev, s_arb[i].buf, NULL); p_vkFreeMemory(s_dev, s_arb[i].mem, NULL); }
        memset(&s_arb[i], 0, sizeof s_arb[i]);
    }
}

/* ---- backend vtable ---------------------------------------------------- */
/* Also initialize the software renderer on the SAME VRAM array so a failed
 * Vulkan context creation can fall back to software cleanly (mirrors how the GL
 * backend's init calls sw_renderer_init). When Vulkan is active the SW mirror
 * is just the CPU readback target. */
static void vkb_init(uint16_t *vram) { s_vram = vram; s_cpu_dirty = 0; sw_renderer_init(vram); }
/* driver_personal C198: up to 16x (main.cpp still caps the launcher's path at 4x; above 4x only the 'GPU renderer
 * (enhanced)' Mods option asks, and vk_clamp_scale_to_device lowers what the device cannot hold). */
static void vkb_set_scale(int scale) { if (scale >= 1 && scale <= 16) s_scale = scale; }
static int  vkb_scale(void) { return s_scale; }
static void vkb_set_texture_filter(int b) { s_texfilter = b ? 1 : 0; }
static int  vkb_texture_filter(void) { return s_texfilter; }

/* driver_personal C648 (Infrastructure #211) PSX_C648_COVER=1 (default OFF): seam fill that only FILLS HOLES. C547 drew each
 * opaque triangle grown by its margin, so the band painted over whatever an earlier primitive had drawn there: the car
 * body's additive shine (Driver 1: body A, shine A, body B, shine B..., the dark joint lines), silhouettes 0.75 px bolder,
 * the C597 map tile columns. With this switch the depth aspect of the depth/stencil image becomes a per-frame coverage
 * buffer: cleared to 1.0 at every guest frame flip, every draw writes 0, and the grown copy of a textured triangle
 * (appended after the original, a_q sign bit set -> depth 0.5 in geo_tex.vert) passes only where nothing was drawn this
 * frame (LESS_OR_EQUAL) = exactly the T-junction slivers C547 is for. Untextured triangles keep C547's plain growth.
 * Host-only (upscaled renderer only, 1x / guest VRAM untouched). */
static int c648_cover_on(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C648_COVER"); on = (e && e[0] == '1'); }
    return on;
}
/* C648 coverage: depth (the coverage aspect) back to 1.0 over the whole image at a guest frame flip */
static void c648_clear_cover(void) {
    flush_tex_batch(); flush_geometry();
    VkCommandBuffer cb = begin_oneshot();
    vram_to(cb, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    begin_geo_pass(cb);
    VkClearAttachment ca = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, { .depthStencil = { 1.0f, 0 } } };
    VkClearRect cr = { { { 0, 0 }, { (uint32_t)(VRAM_W * s_scale), (uint32_t)(VRAM_H * s_scale) } }, 0, 1 };
    p_vkCmdClearAttachments(cb, 1, &ca, 1, &cr);
    p_vkCmdEndRenderPass(cb);
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    end_oneshot(cb);
}
/* driver_personal C648 (#211): drawn-edge table (see c648_edge_on) */
typedef struct { uint64_t key; uint32_t gen; } C648Edge;
#define C648_EDGES 65536u
static C648Edge *s_c648_edges;
static uint32_t s_c648_gen = 1;                      /* bumped per guest frame (draw-area buffer flip, vkb_set_draw_area) */
static void vkb_set_draw_area(int x1, int y1, int x2, int y2) {
    /* Scissor is per-batch (one render pass uses one scissor), so drain both
     * independent geometry batches before the clip rect changes. Otherwise
     * earlier textured GP0 primitives render with the next draw area's scissor. */
    if (x1 != s_da_x1 || y1 != s_da_y1 || x2 != s_da_x2 || y2 != s_da_y2) {
        flush_tex_batch();
        flush_geometry();
    }
    s_da_x1 = x1; s_da_y1 = y1; s_da_x2 = x2; s_da_y2 = y2;
    if ((s_c648_edges || c648_cover_on()) && x2 - x1 >= 255 && y2 - y1 >= 199) {   /* C648: a new frame's buffer */
        static int fx = -1, fy = -1;
        if (x1 != fx || y1 != fy) {
            fx = x1; fy = y1; if (++s_c648_gen == 0) s_c648_gen = 1;
            if (c648_cover_on() && s_ready) c648_clear_cover();
        }
    }
    if (gpu_hires_on() && x2 >= GPU_HIRES_X0 && x2 >= x1 && y2 >= y1) {   /* C334: drawing into the texture area */
        static int c334_da_warn;
        if (!c334_da_warn++) fprintf(stdout, "psxrecomp: vulkan: full-size textures: draw area %d,%d-%d,%d covers texture pages\n", x1, y1, x2, y2);
        gpu_hires_dirty(x1, y1, x2 - x1 + 1, y2 - y1 + 1, NULL, 0, hr_put);
    }
}
static void vkb_get_draw_area(int *x1, int *y1, int *x2, int *y2) {
    if (x1) *x1 = s_da_x1; if (y1) *y1 = s_da_y1; if (x2) *x2 = s_da_x2; if (y2) *y2 = s_da_y2;
}
static void vkb_set_draw_offset(int x, int y) { s_off_x = x; s_off_y = y; }

/* GP0 02h fill: set a VRAM rect to a solid 1555 colour. The write lands in
 * the CPU array immediately (like every CPU-side VRAM write) and rides the
 * batched s_up_rects upload — the old per-fill staging upload was part of
 * the per-op alloc/submit churn. */
static void vkb_fill_rect(int x, int y, int w, int h, uint16_t color) {
    sw_fill_rect(x, y, w, h, color);
    if (!s_ctx_ok) return;
    if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
    if (x + w > VRAM_W) w = VRAM_W - x; if (y + h > VRAM_H) h = VRAM_H - y;
    if (w <= 0 || h <= 0) return;
    up_add(x, y, x + w - 1, y + h - 1);
    if (gpu_hires_on() && x + w > GPU_HIRES_X0 && s_vram)          /* C334: re-match the filled texels */
        gpu_hires_dirty(x, y, w, h, s_vram + (size_t)y * VRAM_W + x, VRAM_W, hr_put);
}

/* Same policy as GL: skip framebuffer-sized depth24 (RGB888) transfers only;
 * still stage smaller texture A0s. On leave clear skipped FB union — never
 * restage packed RGB888 as 1555. */
static int s_depth24_skip_up = 0;
static DirtyRect s_d24_skip_fb;

static int depth24_is_fb_transfer(int x, int y, int w, int h) {
    if (!gpu_display_is_depth24() || w <= 0 || h <= 0) return 0;
    GpuDisplayInfo di;
    gpu_get_display_info(&di);
    int fb_w = (int)((di.width * 3u + 1u) / 2u);
    int fb_h = (int)di.height;
    if (fb_w < 8) fb_w = 8;
    if (fb_h < 1) fb_h = 1;
    /* See GL: 256×256 pages must not match the half-FB area heuristic. */
    if (w <= 256 && h <= 256) return 0;
    {
        int dx = (int)(di.display_x & 1023u);
        int dy = (int)(di.display_y & 511u);
        int x0 = x & (VRAM_W - 1), y0 = y & (VRAM_H - 1);
        if (x0 + w <= dx || x0 >= dx + fb_w || y0 + h <= dy || y0 >= dy + fb_h)
            return 0;
    }
    if (h >= fb_h - 8 && h <= fb_h + 16 && w >= (fb_w * 3) / 4) return 1;
    if ((int64_t)w * (int64_t)h >= ((int64_t)fb_w * fb_h) / 2) return 1;
    return 0;
}

static void depth24_mark_scanout_band(void) {
    GpuDisplayInfo di;
    int fb_w, fb_h, x0, y0, x1, y1;
    if (!gpu_display_is_depth24()) return;
    gpu_get_display_info(&di);
    fb_w = (int)((di.width * 3u + 1u) / 2u);
    fb_h = (int)di.height;
    if (fb_w < 8) fb_w = 8;
    if (fb_h < 1) fb_h = 1;
    x0 = (int)(di.display_x & 1023u);
    y0 = (int)(di.display_y & 511u);
    x1 = x0 + fb_w - 1;
    y1 = y0 + fb_h - 1;
    if (x1 > VRAM_W - 1) x1 = VRAM_W - 1;
    if (y1 > VRAM_H - 1) y1 = VRAM_H - 1;
    rect_add(&s_d24_skip_fb, x0, y0, x1, y1);
}

static void depth24_clear_skipped_fb(void) {
    /* GL scissor-clears the skipped FB union. VK keeps texture uploads that
     * landed during depth24; the FB bands are overwritten by the next 15-bit
     * draws. (A full-image ClearColorImage would wipe those textures.) */
    rect_clear(&s_d24_skip_fb);
}

static void depth24_upload_policy(void) {
    int d24 = gpu_display_is_depth24();
    if (d24 && !s_depth24_skip_up) {
        s_up_nrects = 0;
        rect_clear(&s_d24_skip_fb);
    } else if (!d24 && s_depth24_skip_up) {
        s_up_nrects = 0;
        depth24_clear_skipped_fb();
        gpu_depth24_upload_span_reset();
    }
    s_depth24_skip_up = d24;
}

static void vkb_vram_transfer_in(int x, int y, int w, int h, const uint16_t *data) {
    sw_vram_transfer_in(x, y, w, h, data);
    if (!s_ctx_ok) return;
    depth24_upload_policy();
    if (s_depth24_skip_up && depth24_is_fb_transfer(x, y, w, h)) {
        /* Full-VRAM savestate restore: stage FBO; mark scanout band only. */
        if (w >= VRAM_W && h >= VRAM_H) {
            up_add_transfer(x, y, w, h);
            rect_clear(&s_d24_skip_fb);
            depth24_mark_scanout_band();
            return;
        }
        depth24_mark_scanout_band();
        return;
    }
    up_add_transfer(x, y, w, h);   /* exact touched rects, incl. per-pixel wrap */
    {   static int c334_dbg = -1;
        if (c334_dbg < 0) { const char *e = getenv("PSX_HIRES_LOG"); c334_dbg = e && *e == '1' ? 20 : 0; }
        if (c334_dbg > 0 && x + w > GPU_HIRES_X0) { c334_dbg--; fprintf(stdout, "psxrecomp: vulkan: C334 upload %d,%d %dx%d hires_on %d ready %d\n", x, y, w, h, gpu_hires_on(), s_ready); }
    }
    if (gpu_hires_on() && x + w > GPU_HIRES_X0) gpu_hires_upload(x, y, w, h, data, hr_put);   /* C334 */
}

void vk_renderer_restage_vram_after_savestate(void) {
    GR_FENCE(C205_S_N);   /* C225: the GPU worker (ours) finished every queued call */
    if (!s_ctx_ok || !s_vram) return;
#if defined(PSX_HAVE_VK_BEETLE)
    if (s_beetle_on) { vkbeetle_restage_vram(); return; }
#endif
    s_up_nrects = 0;
    rect_clear(&s_d24_skip_fb);
    s_depth24_skip_up = 0;
    up_add_transfer(0, 0, VRAM_W, VRAM_H);
    flush_cpu_upload();
    if (gpu_hires_on()) gpu_hires_upload(0, 0, VRAM_W, VRAM_H, s_vram, hr_put);   /* C334: rewind / state load */
    if (gpu_display_is_depth24()) {
        s_depth24_skip_up = 1;
        depth24_mark_scanout_band();
    }
}
static void vkb_vram_transfer_out(int x, int y, int w, int h, uint16_t *data) {
    ensure_cpu();   /* sync GPU-rendered content down to the CPU mirror first */
    for (int row = 0; row < h; row++)
        for (int col = 0; col < w; col++)
            data[row * w + col] = s_vram ? s_vram[(y + row) * VRAM_W + (x + col)] : 0;
}
static void vkb_vram_write(int x, int y, uint16_t pixel) {
    sw_vram_write(x, y, pixel);
    if (!s_ctx_ok) return;
    depth24_upload_policy();
    up_add(x & (VRAM_W - 1), y & (VRAM_H - 1),
           x & (VRAM_W - 1), y & (VRAM_H - 1));
}
static uint16_t vkb_vram_read(int x, int y) {
    ensure_cpu();   /* gated by s_gpu_dirty; cheap when nothing was drawn */
    return s_vram ? s_vram[y * VRAM_W + x] : 0;
}

/* render_display: CPU readout path (screenshots / debug server / the 24-bit
 * FMV present). Sync the GPU-authoritative VRAM down, then read out via the
 * software renderer on the shared array — mirrors the GL backend exactly. */
static int vkb_render_display(uint32_t *o, int p, int dx, int dy, int dw, int dh) {
    ensure_cpu();
    return sw_render_display(o, p, dx, dy, dw, dh);
}
static int vkb_render_display_hires(uint32_t *o, int p, int dx, int dy, int dw, int dh) {
    ensure_cpu();
    return sw_render_display_hires(o, p, dx, dy, dw, dh);
}

/* ---- geometry batch (Phase 2) ------------------------------------------ */
/* Set the full-image viewport and the draw-area scissor (in framebuffer px). */
static void set_vp_scissor(VkCommandBuffer cb) {
    int S = s_scale;
    VkViewport vp = { 0.f, 0.f, (float)(VRAM_W * S), (float)(VRAM_H * S), 0.f, 1.f };
    p_vkCmdSetViewport(cb, 0, 1, &vp);
    int x1 = s_da_x1 < 0 ? 0 : s_da_x1, y1 = s_da_y1 < 0 ? 0 : s_da_y1;
    int x2 = s_da_x2 >= VRAM_W ? VRAM_W - 1 : s_da_x2;
    int y2 = s_da_y2 >= VRAM_H ? VRAM_H - 1 : s_da_y2;
    int w = x2 - x1 + 1, h = y2 - y1 + 1;
    if (w < 0) w = 0; if (h < 0) h = 0;
    VkRect2D sc = { { x1 * S, y1 * S }, { (uint32_t)(w * S), (uint32_t)(h * S) } };
    p_vkCmdSetScissor(cb, 0, 1, &sc);
}

/* ---- native-wide compositor helpers ------------------------------------- */
/* X-translation (native px) from canonical VRAM space into the active wide
 * surface: local_x = vram_x - base_x + OFFSET. Same as GL/SW wide_dx(). */
static int wide_dx(void) { return s_wide_offset - s_wide_cur_base; }

static void wide_free_all(void) {
    int any = 0;
    for (int i = 0; i < VK_WIDE_MAX_SURF; i++) any |= (s_wide_img[i] != VK_NULL_HANDLE);
    if (any && c1010_on()) { flush_work(); c1010_idle("wide"); }   /* C1010: the open command buffer can name them too */
    else
    if (any) p_vkQueueWaitIdle(s_queue);   /* surfaces may be referenced in flight */
    for (int i = 0; i < VK_WIDE_MAX_SURF; i++) {
        if (s_wide_fb[i])      { p_vkDestroyFramebuffer(s_dev, s_wide_fb[i], NULL); s_wide_fb[i] = VK_NULL_HANDLE; }
        if (s_wide_view[i])    { p_vkDestroyImageView(s_dev, s_wide_view[i], NULL); s_wide_view[i] = VK_NULL_HANDLE; }
        if (s_wide_img[i])     { p_vkDestroyImage(s_dev, s_wide_img[i], NULL); s_wide_img[i] = VK_NULL_HANDLE; }
        if (s_wide_mem[i])     { p_vkFreeMemory(s_dev, s_wide_mem[i], NULL); s_wide_mem[i] = VK_NULL_HANDLE; }
        if (s_wide_ds_view[i]) { p_vkDestroyImageView(s_dev, s_wide_ds_view[i], NULL); s_wide_ds_view[i] = VK_NULL_HANDLE; }
        if (s_wide_ds_img[i])  { p_vkDestroyImage(s_dev, s_wide_ds_img[i], NULL); s_wide_ds_img[i] = VK_NULL_HANDLE; }
        if (s_wide_ds_mem[i])  { p_vkFreeMemory(s_dev, s_wide_ds_mem[i], NULL); s_wide_ds_mem[i] = VK_NULL_HANDLE; }
        s_wide_layout[i] = VK_IMAGE_LAYOUT_UNDEFINED;
        s_wide_base[i] = -1;
    }
    s_wide_cur = -1;
}

/* Find (or lazily create) the wide surface for base_x. Returns the surface
 * index or -1. A new surface = RGBA8 color image (attachment + blit src/dst)
 * + its own stencil image + a framebuffer on the SHARED render pass; color is
 * cleared black, stencil to 0, then both are parked in the layouts the render
 * pass expects (color/DS ATTACHMENT_OPTIMAL). */
static int wide_surf_for(int base_x) {
    if (s_wide_w <= 0 || !s_ready) return -1;
    for (int i = 0; i < VK_WIDE_MAX_SURF; i++)
        if (s_wide_img[i] && s_wide_base[i] == base_x) return i;
    for (int i = 0; i < VK_WIDE_MAX_SURF; i++) {
        if (s_wide_img[i]) continue;
        int S = s_scale, w = s_wide_w * S, h = VRAM_H * S;
        if (!make_image(VK_FORMAT_R8G8B8A8_UNORM, w, h,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, &s_wide_img[i], &s_wide_mem[i], &s_wide_view[i]))
            return -1;
        if (!make_image(s_ds_format, w, h,
                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                        VK_IMAGE_ASPECT_STENCIL_BIT, &s_wide_ds_img[i], &s_wide_ds_mem[i], &s_wide_ds_view[i]))
            return -1;
        VkImageView views[2] = { s_wide_view[i], s_wide_ds_view[i] };
        VkFramebufferCreateInfo fi = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        fi.renderPass = s_rpass; fi.attachmentCount = 2; fi.pAttachments = views;
        fi.width = (uint32_t)w; fi.height = (uint32_t)h; fi.layers = 1;
        if (p_vkCreateFramebuffer(s_dev, &fi, NULL, &s_wide_fb[i]) != VK_SUCCESS)
            return -1;
        /* Clear + park in attachment layouts (mirrors the s_ds init chain). */
        VkCommandBuffer cb = begin_oneshot();
        s_wide_layout[i] = VK_IMAGE_LAYOUT_UNDEFINED;
        img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue black = {{0, 0, 0, 0}};
        VkImageSubresourceRange crng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        p_vkCmdClearColorImage(cb, s_wide_img[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &crng);
        img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkImageMemoryBarrier db = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        db.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; db.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        db.srcQueueFamilyIndex = db.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        db.image = s_wide_ds_img[i]; db.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        db.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
        db.subresourceRange.levelCount = 1; db.subresourceRange.layerCount = 1;
        p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               0, 0, NULL, 0, NULL, 1, &db);
        VkClearDepthStencilValue dsv = { 0.0f, 0 };
        VkImageSubresourceRange srng = { VK_IMAGE_ASPECT_STENCIL_BIT, 0, 1, 0, 1 };
        p_vkCmdClearDepthStencilImage(cb, s_wide_ds_img[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dsv, 1, &srng);
        db.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        db.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        db.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        db.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 0, NULL, 0, NULL, 1, &db);
        end_oneshot(cb);
        s_wide_base[i] = base_x;
        return i;
    }
    return -1;  /* more distinct buffers than VK_WIDE_MAX_SURF — shouldn't happen */
}

/* Begin the mirror render pass on the active wide surface inside an already-
 * recording one-shot CB (canonical pass already ended). Sets the wide viewport
 * and the mirror scissor: FULL width X (the margins are the point) but the
 * DRAW-AREA Y band — native-wide only widens X; a full-height Y let draws bleed
 * across a vertical double-buffer band boundary (the GL band-flicker lesson). */
static void wide_pass_begin(VkCommandBuffer cb) {
    int i = s_wide_cur, S = s_scale;
    s_perf_cur.wide_passes++;
    img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    /* Stencil self-barrier for the WIDE DS image (same hazard class as
     * begin_geo_pass covers for the canonical DS across one-shot submits). */
    VkImageMemoryBarrier db = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    db.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    db.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    db.srcQueueFamilyIndex = db.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    db.image = s_wide_ds_img[i];
    db.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
    db.subresourceRange.levelCount = 1; db.subresourceRange.layerCount = 1;
    db.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    db.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    p_vkCmdPipelineBarrier(cb,
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        0, 0, NULL, 0, NULL, 1, &db);
    color_self_barrier(cb, s_wide_img[i]);
    VkRenderPassBeginInfo rp = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    rp.renderPass = s_rpass; rp.framebuffer = s_wide_fb[i];
    rp.renderArea.extent.width = (uint32_t)(s_wide_w * S);
    rp.renderArea.extent.height = (uint32_t)(VRAM_H * S);
    p_vkCmdBeginRenderPass(cb, &rp, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp = { 0.f, 0.f, (float)(s_wide_w * S), (float)(VRAM_H * S), 0.f, 1.f };
    p_vkCmdSetViewport(cb, 0, 1, &vp);
    int y1 = s_da_y1 < 0 ? 0 : s_da_y1;
    int y2 = s_da_y2 >= VRAM_H ? VRAM_H - 1 : s_da_y2;
    int hh = y2 - y1 + 1; if (hh < 0) hh = 0;
    VkRect2D sc = { { 0, y1 * S }, { (uint32_t)(s_wide_w * S), (uint32_t)(hh * S) } };
    p_vkCmdSetScissor(cb, 0, 1, &sc);
}

/* Tight bbox of the open untextured batch (added to s_pack_dirty at flush). */
static DirtyRect s_geo_bbox;

/* Flush accumulated untextured geometry: one render pass draws the whole batch
 * (blend/mask per the batch keys), then the image returns to TRANSFER_SRC. */
static void flush_geometry(void) {
    if (s_vcount == 0 || !s_ready) return;
    s_perf_cur.geo_flushes++;
    uint32_t base = s_vbase, n = s_vcount;
    s_vbase += n; s_vcount = 0;   /* consumed region stays untouched until gpu_sync */
    int semi = s_geo_semi, blend = (semi < 0) ? 0 : (semi + 1);
    int merge = c225_passmerge() && s_wide_cur < 0;
    VkCommandBuffer cb = merge ? begin_oneshot_raw() : begin_oneshot();
    if (!merge || !s_c225_pass_open) {
        if (merge) c225_pass_close();
        vram_to(cb, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        begin_geo_pass(cb);
        if (merge) s_c225_pass_open = 1;
    }
    set_vp_scissor(cb);
    bind_masked(cb, 0, 0, blend, s_geo_check, s_geo_mask);
    GeoPush gp = { px_shift(), 0.0f, 512.0f };
    p_vkCmdPushConstants(cb, s_pl_geo, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof gp, &gp);
    VkDeviceSize off = 0;
    p_vkCmdBindVertexBuffers(cb, 0, 1, &s_vbuf, &off);
    p_vkCmdDraw(cb, n, 1, base, 0);
    if (merge) {                                       /* C225: the pass stays open for the next batch */
        s_geo_mirror_suppress = 0;
        goto geo_done;
    }
    p_vkCmdEndRenderPass(cb);
    if (s_wide_cur >= 0 && !s_geo_mirror_suppress) {   /* native-wide mirror pass (same CB) */
        wide_pass_begin(cb);
        bind_masked(cb, 0, 0, blend, s_geo_check, s_geo_mask);
        GeoPush wgp = { px_shift(), (float)wide_dx(), (float)s_wide_w / 2.0f };
        p_vkCmdPushConstants(cb, s_pl_geo, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof wgp, &wgp);
        p_vkCmdDraw(cb, n, 1, base, 0);
        p_vkCmdEndRenderPass(cb);
    }
    s_geo_mirror_suppress = 0;
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
geo_done:
    end_oneshot(cb);
    if (s_geo_bbox.set) {
        int x0 = s_geo_bbox.x0 < s_da_x1 ? s_da_x1 : s_geo_bbox.x0;
        int y0 = s_geo_bbox.y0 < s_da_y1 ? s_da_y1 : s_geo_bbox.y0;
        int x1 = s_geo_bbox.x1 > s_da_x2 ? s_da_x2 : s_geo_bbox.x1;
        int y1 = s_geo_bbox.y1 > s_da_y2 ? s_da_y2 : s_geo_bbox.y1;
        rect_add(&s_pack_dirty, x0, y0, x1, y1);
        rect_clear(&s_geo_bbox);
    }
    s_gpu_dirty = 1;
    if (s_c1010_batch > 0.0) { const double px = s_c1010_batch; s_c1010_batch = 0.0; c1010_painted(px); }
}

static inline void col555(uint16_t c, float out[3]) {
    out[0] = ((c)       & 0x1F) / 31.0f;
    out[1] = ((c >> 5)  & 0x1F) / 31.0f;
    out[2] = ((c >> 10) & 0x1F) / 31.0f;
}
static inline void col888(uint32_t c, float out[3]) {
    out[0] = ( c        & 0xFF) / 255.0f;
    out[1] = ((c >> 8)  & 0xFF) / 255.0f;
    out[2] = ((c >> 16) & 0xFF) / 255.0f;
}
static inline void push_vert(float x, float y, const float rgb[3]) {
    Vert *v = &s_vmap[s_vbase + s_vcount++];
    v->x = x; v->y = y; v->r = rgb[0]; v->g = rgb[1]; v->b = rgb[2];
    v->a = (float)s_geo_mask;
    rect_add(&s_geo_bbox, (int)floorf(x), (int)floorf(y), (int)ceilf(x), (int)ceilf(y));
}
/* Ensure room for `need` verts (flush mid-batch only between primitives). */
static void ensure_room(uint32_t need) {
    if (s_vbase + s_vcount + need > c205_limit(&s_ring_v)) {     /* C205 item 3: ring end = oldest in-flight epoch */
        flush_geometry();
        if (s_vbase + need > c205_limit(&s_ring_v)) {
            if (c205_ring_room(&s_ring_v, need)) s_vbase = 0;   /* next lap, previous epochs finished */
            else gpu_sync();   /* buffer exhausted: wait idle, cursors recycle to 0 */
        }
    }
}
/* Open / continue an untextured batch with the current blend/mask state; drains
 * the textured batch and any differently-keyed untextured batch first (PS1
 * submission order). */
static void geo_prim_begin(void) {
    flush_cpu_upload();   /* pending CPU writes precede this prim (PS1 order) */
    flush_tex_batch();
    int semi = s_semi_en ? s_semi_mode : -1;
    if (s_vcount > 0 && (semi != s_geo_semi || s_mask_set != s_geo_mask || s_mask_check != s_geo_check))
        flush_geometry();
    if (s_vcount == 0) { s_geo_semi = semi; s_geo_mask = s_mask_set; s_geo_check = s_mask_check; }
}

/* driver_personal C547 (Infrastructure #186, 20.11.; user probe 55: 'Vulkan at 4x: distant streets show thin gaps /
 * lines you can see through'): seam closing for upscaled rendering. Driver 1 / Driver 2 draw the ground and big faces as
 * pieces of different subdivision (near 2 x 2 / 4 x 4 tiles beside 1-quad ones, Driver 2's mixed TileNxN levels, LQ's
 * split facades): a split edge's midpoint is projected and rounded on its own, so the neighbour's straight edge and the
 * two half edges meet only to within the rounding (a T-junction). At native 1x that sliver is under a pixel and the PS1
 * fill rules hide it; at an internal scale S it is up to S/2 pixels wide and shows what lies behind (Driver 1 never clears
 * the frame in play: the previous frame / sky) = the thin see-through lines. PSX_C547_SEAM=<px> (internal pixels, e.g.
 * 0.75; default 0 = off; only when S > 1, so 1x / software stay bit-exact) moves each edge of an OPAQUE polygon triangle
 * outward by that much (each corner by the sum of its two edges' outward normals, |offset| <= 2 px) and extrapolates the
 * affine UVs to the moved corners, so shared edges overlap by a fraction of a pixel instead of leaving a gap.
 * Semi-transparent prims (a double blend on the overlap), rectangles / sprites and lines are left alone. Host-only
 * (an upscaling enhancement; the PS1 draws at 1x). */
static float s_c547_px = -1.0f;
/* driver_personal C648 (Infrastructure #211): with 'Extra-smooth edges' (C598 supersampling) the renderer draws at r x the
 * window's resolution (8x for a 2x choice) and the box resolve averages r x r rendered pixels into one window pixel. A
 * T-junction sliver is up to S / 2 internal px wide, but C547's margin was a fixed 0.75 internal px = 0.19 window px at
 * r = 4: the slivers stayed open and the resolve turned them into faint lines across joined faces. PSX_C648_SS=1 (default
 * OFF): while supersampling, the margin is counted in WINDOW pixels (x r, measured at the present), i.e. the same seam
 * closing as without supersampling. Host-only. */
static float c648_ss_factor(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C648_SS"); on = (e && e[0] == '1'); }
    return (on && s_c648_ratio > 1.0f) ? s_c648_ratio : 1.0f;
}
static float c547_native(void) {
    if (s_c547_px < 0.0f) {
        const char *e = getenv("PSX_C547_SEAM");
        float v = (e && *e) ? (float)atof(e) : 0.0f;
        s_c547_px = (v > 0.0f && v <= 4.0f) ? v : 0.0f;
    }
    if (!(s_c547_px > 0.0f && s_scale > 1)) return 0.0f;
    return s_c547_px * c648_ss_factor() / (float)s_scale;
}
/* corner offsets (native px) moving every edge of triangle (x, y) outward by about e; 0 = degenerate (unchanged) */
/* driver_personal C597 (Infrastructure #200 r2, user probe 56 F6: 'the map screen on a Driver 1 map shows lines'): Driver 1's
 * full map draws per 32-px tile an OPAQUE gouraud 'paper' quad, then the tile itself as a SEMI-transparent quad on top. C547
 * grew the opaque paper quad of tile k+1 by its seam margin into the last hi-res column of tile k, which was already
 * blended: that column lost its tile and showed only the dark paper = a black line per tile column (San Francisco) / row
 * (Rio). Proof (#200 r2 isolation runs): paper alone / tile alone = no line, both = line, tile drawn opaque = no line,
 * OpenGL (no C547) = no line. PSX_C597=1 (default OFF): no seam growth for a triangle that is half of a screen-aligned
 * rectangle (one exactly horizontal + one exactly vertical edge, integer corners) = 2D screens / sprites built from
 * quads; projected 3D geometry (PGXP sub-pixel corners, slanted edges) keeps C547. Host-only. */
static int c597_on(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C597"); on = (e && e[0] == '1'); }
    return on;
}
static int c597_rect_half(const float *x, const float *y) {
    if (!c597_on()) return 0;
    for (int k = 0; k < 3; k++)
        if (fabsf(x[k] - floorf(x[k] + 0.5f)) > 1e-3f || fabsf(y[k] - floorf(y[k] + 0.5f)) > 1e-3f) return 0;
    int hz = 0, vt = 0;
    for (int k = 0; k < 3; k++) {
        int j = (k + 1) % 3;
        if (y[j] == y[k] && x[j] != x[k]) hz = 1;
        if (x[j] == x[k] && y[j] != y[k]) vt = 1;
    }
    return hz && vt;
}
/* driver_personal C648 (Infrastructure #211, user probe 58: 'lines between joined polygons, e.g. the Miami car's hood /
 * roof / back'): C547's grown band extrapolated the affine UVs to the moved corners. Where the neighbour is already
 * closed (PGXP-precise shared edges, e.g. the car body's two mirrored halves) the band of the LATER triangle paints over
 * its neighbour's edge pixels, and its extrapolated UVs reach the texel row / column just outside the face (the
 * inclusive limit of a 3D mapping; with perspective texturing the affine extrapolation also overshoots under the
 * hyperbolic interpolation) = a dark 1-2 px line along the joint (Miami car trunk / back panel centre, #211 sheet).
 * PSX_C648_UV=1 (default OFF): grown corners keep their own UVs, so the band repeats the face's own edge texels (the
 * interior mapping shifts by at most the grow margin, < 1 internal px). Host-only. */
static int c648_uv_on(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C648_UV"); on = (e && e[0] == '1'); }
    return on;
}
/* driver_personal C648 (Infrastructure #211, user probe 58: 'lines on the Miami car's hood / roof / back'): the real cause of
 * the car lines. Driver 1 draws each car body polygon and then, at the same OT depth, its additive env-shine FT3 (C273 /
 * C553: FUN_8003DF94), so the order is body A, shine A, body B, shine B... C547 grew EVERY edge of B, including the edge B
 * shares exactly with A, so B's opaque band painted over A's already-shined edge pixels = an unshined (darker) line along
 * every joint, quad diagonals included (Chicago / Miami cars 2x: gone with PSX_C547_SEAM=0, #211 sheet). An exactly shared
 * edge needs no growth (the rasterizer is watertight there); only T-junction / mismatched edges do. PSX_C648_EDGE=1
 * (default OFF): per guest frame (a frame-sized draw area at a new origin = the buffer flip) a table of drawn opaque-triangle edges (endpoints quantised to 1/64 px,
 * order-free); an edge an earlier triangle of this frame already drew is not grown again. Host-only. */
static int c648_edge_on(void) {
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("PSX_C648_EDGE"); on = (e && e[0] == '1');
        if (on && !(s_c648_edges = (C648Edge *)calloc(C648_EDGES, sizeof(C648Edge)))) on = 0;
    }
    return on;
}
static uint64_t c648_edge_key(float xa, float ya, float xb, float yb) {
    uint32_t a = ((uint32_t)(int32_t)lrintf(xa * 64.0f) & 0xFFFFu) | ((uint32_t)(int32_t)lrintf(ya * 64.0f) << 16);
    uint32_t b = ((uint32_t)(int32_t)lrintf(xb * 64.0f) & 0xFFFFu) | ((uint32_t)(int32_t)lrintf(yb * 64.0f) << 16);
    return a < b ? ((uint64_t)a << 32 | b) : ((uint64_t)b << 32 | a);
}
/* 1 = this edge was already drawn this frame (and it is recorded either way) */
static int c648_edge_seen(uint64_t key) {
    uint32_t gen = s_c648_gen;                       /* 0 = empty slot */
    uint32_t h = (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 48);
    for (uint32_t k = 0; k < 16u; k++) {
        C648Edge *e = &s_c648_edges[(h + k) & (C648_EDGES - 1u)];
        if (e->gen != gen) { e->gen = gen; e->key = key; return 0; }
        if (e->key == key) return 1;
    }
    return 0;
}
static int c547_offsets(const float *x, const float *y, float e, float o[3][2]) {
    float area2 = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (fabsf(area2) < 0.01f) return 0;
    float sgn = area2 > 0.0f ? 1.0f : -1.0f;
    float n[3][2];                                   /* edge k = corner k -> k+1, outward unit normal */
    const int edges = c648_edge_on();
    for (int k = 0; k < 3; k++) {
        int j = (k + 1) % 3;
        float dx = x[j] - x[k], dy = y[j] - y[k], len = sqrtf(dx * dx + dy * dy);
        if (len < 1e-4f) return 0;
        n[k][0] = sgn * dy / len; n[k][1] = -sgn * dx / len;
    }
    if (edges) {                                     /* C648: exactly shared edges stay where they are */
        float d[3], nn[3][2];
        for (int k = 0; k < 3; k++) {
            int j = (k + 1) % 3;
            d[k] = c648_edge_seen(c648_edge_key(x[k], y[k], x[j], y[j])) ? 0.0f : e;
            nn[k][0] = sgn * (y[j] - y[k]); nn[k][1] = -sgn * (x[j] - x[k]);
            float l = sqrtf(nn[k][0] * nn[k][0] + nn[k][1] * nn[k][1]); nn[k][0] /= l; nn[k][1] /= l;
        }
        /* each corner moves to the intersection of its two (offset or kept) edge lines: a corner on a kept edge slides
         * along it, so the kept edge does not move (a plain normal sum would tilt it = slivers at the vertices) */
        for (int k = 0; k < 3; k++) {
            int q = (k + 2) % 3;                     /* corner k touches edges k and q */
            float a = nn[k][0], b = nn[k][1], c = nn[q][0], dd = nn[q][1];
            float det = a * dd - b * c;
            float vx, vy;
            if (fabsf(det) < 0.05f) { vx = (d[k] * a + d[q] * c) * 0.5f; vy = (d[k] * b + d[q] * dd) * 0.5f; }
            else { vx = (d[k] * dd - d[q] * b) / det; vy = (a * d[q] - c * d[k]) / det; }
            float len = sqrtf(vx * vx + vy * vy);
            if (len > 3.0f * e && len > 0.0f) { vx *= 3.0f * e / len; vy *= 3.0f * e / len; }   /* sharp corner: cap the miter */
            o[k][0] = vx; o[k][1] = vy;
        }
        return 1;
    }
    for (int k = 0; k < 3; k++) {                    /* corner k touches edges k and k-1 */
        int p = (k + 2) % 3;
        o[k][0] = e * (n[k][0] + n[p][0]); o[k][1] = e * (n[k][1] + n[p][1]);
    }
    return 1;
}

static void tri3(float ax,float ay,const float ca[3],
                 float bx,float by,const float cb_[3],
                 float cx,float cy,const float cc[3]) {
    if (!s_ready) return;
    ensure_room(3);
    if (c1010_on()) { s_c1010_batch += c1010_tri(ax, ay, bx, by, cx, cy); if (s_c1010_batch > c1010_limit() && s_vcount) flush_geometry(); if (s_c1010_dead) return; }
    push_vert(ax, ay, ca); push_vert(bx, by, cb_); push_vert(cx, cy, cc);
}
/* driver_personal C781 (#298, user 03.12. probe 70 'wobbles on the ground', NY day): Driver 1 draws the road's lane / centre
 * lines as their own UNTEXTURED quads on top of the road (thin: about 1 native px wide in the distance). C547 grew every
 * opaque untextured triangle by its margin with no coverage test (C648_COVER covers textured triangles only): each thin
 * line triangle got 3x wider and its sharp corners mitred out up to 3x the margin -> the regular sawtooth / zigzag along
 * every road line in our Vulkan renderer (the guest 1x frame, OpenGL and C547 off all draw straight lines). PSX_C781=1:
 * no seam growth for a slender untextured triangle (smallest altitude < PSX_C781_THIN native px, default 2, or < 1/4 of its
 * longest edge = a line piece near the camera): a T-junction sliver beside such a piece is invisible anyway; =0 test aid: no
 * growth for any untextured triangle. Textured triangles (the ground itself) keep C547 / C648 unchanged. Host-only. */
extern int c781_on(void);
static int c781_thin(const float *x, const float *y) {
    if (!c781_on()) return 0;
    static float thr = -1.0f;
    if (thr < 0.0f) { const char *e = getenv("PSX_C781_THIN"); thr = (e && *e) ? (float)atof(e) : 2.0f; if (thr < 0.0f) thr = 0.0f; }
    if (thr == 0.0f) return 1;
    float area2 = fabsf((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]));
    float m = 0.0f;
    for (int k = 0; k < 3; k++) {
        int j = (k + 1) % 3;
        float dx = x[j] - x[k], dy = y[j] - y[k], l = dx * dx + dy * dy;
        if (l > m) m = l;
    }
    if (!(m > 0.0f)) return 0;
    float lm = sqrtf(m), alt = area2 / lm;          /* smallest altitude = 2 * area / longest edge */
    return alt < thr || alt < 0.25f * lm;           /* thin, or line-like (near lane segments are wider than thr) */
}
/* C547: a GP0 polygon triangle (flat / gouraud): seam-closed when opaque (rects and lines keep tri3) */
static void tri3p(float ax,float ay,const float ca[3],
                  float bx,float by,const float cb_[3],
                  float cx,float cy,const float cc[3]) {
    float e = s_semi_en ? 0.0f : c547_native();
    if (e > 0.0f) {
        float x[3] = { ax, bx, cx }, y[3] = { ay, by, cy }, o[3][2];
        if (!c597_rect_half(x, y) && !c781_thin(x, y) && c547_offsets(x, y, e, o)) {
            ax += o[0][0]; ay += o[0][1]; bx += o[1][0]; by += o[1][1]; cx += o[2][0]; cy += o[2][1];
        }
    }
    tri3(ax, ay, ca, bx, by, cb_, cx, cy, cc);
}
static void quad(float x0,float y0,float x1,float y1,float x2,float y2,float x3,float y3,
                 const float c[3]) {
    /* (x0,y0)-(x1,y1)-(x2,y2)-(x3,y3) as two tris */
    tri3(x0,y0,c, x1,y1,c, x2,y2,c);
    tri3(x0,y0,c, x2,y2,c, x3,y3,c);
}

/* Per-prim render state. Batch keys are compared at draw-append time (the draw
 * funcs flush when they change), so the setters only record state. */
static void vkb_set_semi_transparency(int e, int m) { s_semi_en = e ? 1 : 0; s_semi_mode = m & 3; }
static void vkb_set_mask_bits(int s, int c) { s_mask_set = s ? 1 : 0; s_mask_check = c ? 1 : 0; }
static void vkb_set_texture_window(uint32_t raw) {
    s_tw_mask_x = (int)(raw & 0x1F);        s_tw_mask_y = (int)((raw >> 5) & 0x1F);
    s_tw_off_x  = (int)((raw >> 10) & 0x1F); s_tw_off_y  = (int)((raw >> 15) & 0x1F);
}
static void vkb_set_color_modulation(int r, int g, int b, int raw) {
    s_mod_r = r; s_mod_g = g; s_mod_b = b; s_mod_raw = raw ? 1 : 0;
}

/* Sub-pixel / perspective overrides for the next triangle. */
static void vkb_set_precise_triangle(int enabled,
                                     int32_t x0,int32_t y0, int32_t x1,int32_t y1,
                                     int32_t x2,int32_t y2) {
    s_pc_valid = enabled ? 1 : 0;
    if (s_pc_valid) {
        /* 16.16 native VRAM px -> float; the VK pipeline is float end-to-end. */
        s_pc_x[0] = (float)x0 / 65536.0f;  s_pc_y[0] = (float)y0 / 65536.0f;
        s_pc_x[1] = (float)x1 / 65536.0f;  s_pc_y[1] = (float)y1 / 65536.0f;
        s_pc_x[2] = (float)x2 / 65536.0f;  s_pc_y[2] = (float)y2 / 65536.0f;
    }
}
static void vkb_set_perspective_triangle(int enabled, float q0, float q1, float q2) {
    s_pq_valid = (enabled && q0 > 0.0f && q1 > 0.0f && q2 > 0.0f) ? 1 : 0;
    s_pq[0] = q0; s_pq[1] = q1; s_pq[2] = q2;
    /* The corrected-triangle tally lives in the software rasterizer and backs
     * gpu_texture_correction_hits() — the "is this doing anything on this
     * title" counter. Forward so it reads the same on every backend. */
    sw_set_perspective_triangle(enabled, q0, q1, q2);
}
/* The override describes exactly one triangle; drop it once submitted so a
 * later prim can never inherit it. */
static inline void precise_consumed(void) { s_pc_valid = 0; s_pq_valid = 0; }

/* Position a vertex: the sub-pixel value when geometry_correction supplied one
 * for this triangle, else the integer GP0 position. */
#define PCX(i, v) (s_pc_valid ? s_pc_x[i] : (float)(v))
#define PCY(i, v) (s_pc_valid ? s_pc_y[i] : (float)(v))

static void vkb_draw_flat_triangle(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c){
    geo_prim_begin();
    float col[3]; col555(c, col);
    tri3p(PCX(0,x0),PCY(0,y0),col, PCX(1,x1),PCY(1,y1),col, PCX(2,x2),PCY(2,y2),col);
    precise_consumed();
}
static void vkb_draw_gouraud_triangle(int x0,int y0,uint16_t c0,int x1,int y1,uint16_t c1,int x2,int y2,uint16_t c2){
    geo_prim_begin();
    float a[3],b[3],cc[3]; col555(c0,a); col555(c1,b); col555(c2,cc);
    tri3p(PCX(0,x0),PCY(0,y0),a, PCX(1,x1),PCY(1,y1),b, PCX(2,x2),PCY(2,y2),cc);
    precise_consumed();
}
/* Full-screen-overlay wide pass (pause gray-filter / load fade): draw a flat
 * rect covering the FULL wide width [0, wide_w) x [y, y+h) directly into the
 * active wide surface (positions already wide-space, u_xoff = 0). Mirrors GL's
 * wide_flat_rect_direct: full-surface scissor (the overlay must dim the
 * revealed margins too). The 6 verts are consumed privately (s_vbase bumped)
 * so they never join a canonical batch. */
static void wide_overlay_rect(int y, int h, uint16_t c, int semi) {
    if (s_wide_cur < 0 || !s_ready) return;
    ensure_room(6);
    float col[3]; col555(c, col);
    uint32_t base = s_vbase + s_vcount;   /* == s_vbase (batches drained) */
    float x0 = 0.0f, x1 = (float)s_wide_w, fy0 = (float)y, fy1 = (float)(y + h);
    push_vert(x0, fy0, col); push_vert(x1, fy0, col); push_vert(x1, fy1, col);
    push_vert(x0, fy0, col); push_vert(x1, fy1, col); push_vert(x0, fy1, col);
    s_vbase += s_vcount; s_vcount = 0;    /* consume privately */
    int blend = (semi < 0) ? 0 : (semi + 1);
    int S = s_scale;
    VkCommandBuffer cb = begin_oneshot();
    wide_pass_begin(cb);
    /* Overlay covers the whole surface: override the band scissor. */
    VkRect2D sc = { { 0, 0 }, { (uint32_t)(s_wide_w * S), (uint32_t)(VRAM_H * S) } };
    p_vkCmdSetScissor(cb, 0, 1, &sc);
    bind_masked(cb, 0, 0, blend, s_mask_check, s_mask_set);
    GeoPush gp = { px_shift(), 0.0f, (float)s_wide_w / 2.0f };
    p_vkCmdPushConstants(cb, s_pl_geo, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof gp, &gp);
    VkDeviceSize off = 0;
    p_vkCmdBindVertexBuffers(cb, 0, 1, &s_vbuf, &off);
    p_vkCmdDraw(cb, 6, 1, base, 0);
    p_vkCmdEndRenderPass(cb);
    end_oneshot(cb);
}

static void vkb_draw_flat_rect(int x,int y,int w,int h,uint16_t c){
    /* Full-screen 2D overlay under native-wide: the canonical rect must NOT
     * mirror 1:1 (it would cover only the translated 4:3 span) — suppress the
     * batch mirror and emit one full-wide-width rect instead, so the revealed
     * margins are dimmed/faded too. Same detection as GL/SW. */
    int overlay = 0;
    if (s_wide_cur >= 0) {
        int native_w = s_wide_w - 2 * s_wide_offset;
        int lx = x - s_wide_cur_base, rx = x + w - s_wide_cur_base;
        overlay = (native_w > 0 && lx <= 0 && rx >= native_w);
    }
    if (overlay) { flush_tex_batch(); flush_geometry(); }
    geo_prim_begin();
    float col[3]; col555(c, col);
    if (overlay) s_geo_mirror_suppress = 1;
    quad((float)x,(float)y,(float)(x+w),(float)y,(float)(x+w),(float)(y+h),(float)x,(float)(y+h),col);
    if (overlay) {
        int semi = s_semi_en ? s_semi_mode : -1;
        flush_geometry();                  /* canonical only (mirror suppressed) */
        wide_overlay_rect(y, h, c, semi);
    }
}
/* 1px line as a thin quad along the segment. */
static void line_quad(int x0,int y0,int x1,int y1,const float ca[3],const float cb_[3]){
    float dx = (float)(x1 - x0), dy = (float)(y1 - y0);
    float len = dx*dx + dy*dy;
    float nx = 0.5f, ny = 0.5f;
    if (len > 0.0001f) { float il = 0.5f / (float)sqrt(len); nx = -dy * il; ny = dx * il; }
    ensure_room(6);
    float ax0 = x0 + nx, ay0 = y0 + ny, bx0 = x0 - nx, by0 = y0 - ny;
    float ax1 = x1 + nx, ay1 = y1 + ny, bx1 = x1 - nx, by1 = y1 - ny;
    tri3(ax0,ay0,ca, ax1,ay1,cb_, bx1,by1,cb_);
    tri3(ax0,ay0,ca, bx1,by1,cb_, bx0,by0,ca);
}
static void vkb_draw_line(int x0,int y0,int x1,int y1,uint16_t c){
    geo_prim_begin();
    float col[3]; col555(c, col); line_quad(x0,y0,x1,y1,col,col);
}
static void vkb_draw_shaded_line(int x0,int y0,uint16_t c0,int x1,int y1,uint16_t c1){
    geo_prim_begin();
    float a[3],b[3]; col555(c0,a); col555(c1,b); line_quad(x0,y0,x1,y1,a,b);
}

/* ---- textured primitives + VRAM->VRAM copy (Phase 3) ------------------- */
/* Flush the textured batch: two STP-split passes (pass 1 opaque texels, pass 2
 * semi-transparent texels with PS1 blending). Per-prim texture state rode in the
 * vertex; the batch keys (semi/mask/twin/filter) drive the push constants and
 * pipeline. The raw mirror was made coherent at append time (flush_pack_if_sampling). */
/* ---- C334 (driver_personal #106): full-size texture index image ------------------------------------------- */
static void hr_bind(void) {
    VkDescriptorImageInfo ii = { s_samp, s_hr_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w; memset(&w, 0, sizeof w);
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w.dstSet = s_ds_tex; w.dstBinding = 1; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii;
    p_vkUpdateDescriptorSets(s_dev, 1, &w, 0, NULL);
}
/* Create (or, with grow, replace the 1x1 by the full size once) the index image; cleared to 255 = no replacement.
 * grow = 0 from flush_tex_batch (never flushes: only the first creation); grow = 1 from the upload path. */
static void flush_tex_batch(void);
static void hr_ensure(int grow) {
    if (s_hr_w < 0 || s_hr_w > 1 || (s_hr_w == 1 && !grow)) return;
    int want = gpu_hires_on() ? GPU_HIRES_W4 * GPU_HIRES_S : 1, hh = want > 1 ? GPU_HIRES_H * GPU_HIRES_S : 1;
    if (s_hr_w == want) return;
    if (want > 1) {
        VkPhysicalDeviceProperties pr; p_vkGetPhysicalDeviceProperties(s_phys, &pr);
        if ((uint32_t)want > pr.limits.maxImageDimension2D) {
            fprintf(stdout, "psxrecomp: vulkan: full-size textures need a %d px wide image (device max %u): off\n",
                    want, pr.limits.maxImageDimension2D);
            if (s_hr_w == 1) { s_hr_w = -1; return; }
            want = hh = 1;
        }
    }
    if (s_hr_w == 1) {                     /* replacing the 1x1 image: nothing in flight may still read it */
        flush_tex_batch(); flush_geometry();
        vk_gpu_sync_internal();
        p_vkDestroyImageView(s_dev, s_hr_view, NULL); p_vkDestroyImage(s_dev, s_hr_img, NULL);
        p_vkFreeMemory(s_dev, s_hr_mem, NULL);
        s_hr_view = VK_NULL_HANDLE; s_hr_img = VK_NULL_HANDLE; s_hr_mem = VK_NULL_HANDLE;
    }
    if (!make_image(VK_FORMAT_R8_UINT, want, hh, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT, &s_hr_img, &s_hr_mem, &s_hr_view)) { s_hr_w = -1; return; }
    s_hr_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, s_hr_img, &s_hr_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue cv; memset(&cv, 0, sizeof cv); cv.uint32[0] = 255;
    VkImageSubresourceRange rr; memset(&rr, 0, sizeof rr);
    rr.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; rr.levelCount = 1; rr.layerCount = 1;
    p_vkCmdClearColorImage(cb, s_hr_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cv, 1, &rr);
    img_to(cb, s_hr_img, &s_hr_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    end_oneshot(cb);
    hr_bind();
    s_hr_w = want;
    if (want > 1) fprintf(stdout, "psxrecomp: vulkan: full-size textures on (%d x %d index image)\n", want, hh);
}
/* gpu_hires.c's put: copy w4*S x h*S indices into the image at texel (x4, y) of the covered region. */
static void hr_put(int x4, int y, int w4, int h, const uint8_t *idx) {
    if (!s_ready) { gpu_hires_put_lost(); return; }   /* C645 (#210): not delivered -> gpu_hires re-sends it later */
    hr_ensure(1);
    if (w4 <= 0 || h <= 0) return;
    if (s_hr_w <= 1) { if (s_hr_w == 1) gpu_hires_put_lost(); return; }   /* (-1 = no index image at all: nothing stale) */
    const int S = GPU_HIRES_S;
    size_t bytes = (size_t)w4 * S * (size_t)h * S;
    VkBuffer buf; VkDeviceMemory mem; void *map;
    {   /* C645 (#210) test aid PSX_C645_FAILPUT=N: every Nth put is dropped as if staging had failed (a laptop's lost puts) */
        static int fp = -1; static unsigned nput;
        if (fp < 0) { const char *e = getenv("PSX_C645_FAILPUT"); fp = e ? atoi(e) : 0; }
        if (fp > 0 && ++nput % (unsigned)fp == 0) { gpu_hires_put_lost(); return; }
    }
    if (!make_staging((VkDeviceSize)bytes, &buf, &mem, &map)) {   /* C645 (#210): a lost put = stale replacement texels */
        static unsigned lost;
        if (lost++ < 8) fprintf(stdout, "psxrecomp: vulkan: C645 full-size texture index put LOST (%d,%d %dx%d, %u bytes, #%u)\n", x4, y, w4, h, (unsigned)bytes, lost);
        gpu_hires_put_lost();
        return;
    }
    memcpy(map, idx, bytes);
    flush_tex_batch(); flush_geometry();   /* queued draws still see the old texels (PS1 order) */
    VkBufferImageCopy c; memset(&c, 0, sizeof c);
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageOffset.x = x4 * S; c.imageOffset.y = y * S;
    c.imageExtent.width = (uint32_t)(w4 * S); c.imageExtent.height = (uint32_t)(h * S); c.imageExtent.depth = 1;
    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, s_hr_img, &s_hr_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    p_vkCmdCopyBufferToImage(cb, buf, s_hr_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    img_to(cb, s_hr_img, &s_hr_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    end_oneshot(cb);
    defer_staging(buf, mem);
}

static void flush_tex_batch(void) {
    if (s_hr_w == 0 && s_ready) hr_ensure(0);   /* C334: binding 1 exists before the first textured draw */
    if (s_tcount == 0 || !s_ready) return;
    s_perf_cur.tex_flushes++;
    uint32_t base = s_tbase, n = s_tcount;
    s_tbase += n; s_tcount = 0;   /* consumed region stays untouched until gpu_sync */
    int semi = s_tb_semi, blend = (semi < 0) ? 0 : (semi + 1);
    int merge = c225_passmerge() && s_wide_cur < 0;
    VkCommandBuffer cb = merge ? begin_oneshot_raw() : begin_oneshot();
    if (!merge || !s_c225_pass_open || s_raw_layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        if (merge) c225_pass_close();
        img_to(cb, s_raw_img, &s_raw_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vram_to(cb, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        begin_geo_pass(cb);
        if (merge) s_c225_pass_open = 1;
    }
    set_vp_scissor(cb);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, s_pl_tex, 0, 1, &s_ds_tex, 0, NULL);
    VkDeviceSize off = 0;
    p_vkCmdBindVertexBuffers(cb, 0, 1, &s_tbuf, &off);
    TexPush tp = {0};
    tp.shift = px_shift(); tp.xoff = 0.0f; tp.xhalf = 512.0f;
    tp.maskset = s_tb_mask; tp.filter = s_tb_filter;
    tp.twin[0] = s_tb_twin[0]; tp.twin[1] = s_tb_twin[1]; tp.twin[2] = s_tb_twin[2]; tp.twin[3] = s_tb_twin[3];
    if (semi < 0) {
        /* OPAQUE batch: the STP bit does not gate COLOUR (every texel is
         * opaque), so colour draws in ONE ordered pass over all texels —
         * painter's order across the batch is exact — followed by a
         * COLOUR-MASKED pass that only fixes the STENCIL for STP=1 texels.
         * (The old whole-batch STP-split let a behind prim's STP=1 texels
         * paint OVER a front prim's STP=0 colour — the water-sparkle field
         * speckled every hill in the Tomba2 attract demo. Mirrors GL's
         * tex_batch_draw_passes.) */
        bind_masked(cb, 1, 0, 0, s_tb_check, s_tb_mask);
        tp.semipass = 0;
        p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
        p_vkCmdDraw(cb, n, 1, base, 0);
        bind_masked_stencil_only(cb, 1, 0, s_tb_check, 1);
        tp.semipass = 2;
        p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
        p_vkCmdDraw(cb, n, 1, base, 0);
    } else {
        /* SEMI batch: genuine two-pass — STP=0 texels opaque, STP=1 texels
         * blended per the PSX mode. Cross-prim order is kept by isolating
         * semi prims to one per batch (gpu_textured_triangle), so the two
         * passes never straddle overlapping prims. */
        bind_masked(cb, 1, 0, 0, s_tb_check, s_tb_mask);
        tp.semipass = 1;
        p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
        p_vkCmdDraw(cb, n, 1, base, 0);
        bind_masked(cb, 1, 0, blend, s_tb_check, 1);
        tp.semipass = 2;
        p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
        p_vkCmdDraw(cb, n, 1, base, 0);
    }
    const double c1010_px = s_c1010_batch; s_c1010_batch = 0.0;
    if (merge) {                           /* C225: the pass stays open for the next batch */
        end_oneshot(cb);
        s_gpu_dirty = 1;
        c1010_painted(c1010_px);
        return;
    }
    p_vkCmdEndRenderPass(cb);
    if (s_wide_cur >= 0) {                 /* native-wide mirror pass (same CB) */
        wide_pass_begin(cb);
        tp.xoff = (float)wide_dx(); tp.xhalf = (float)s_wide_w / 2.0f;
        if (semi < 0) {
            bind_masked(cb, 1, 0, 0, s_tb_check, s_tb_mask);
            tp.semipass = 0;
            p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
            p_vkCmdDraw(cb, n, 1, base, 0);
            bind_masked_stencil_only(cb, 1, 0, s_tb_check, 1);
            tp.semipass = 2;
            p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
            p_vkCmdDraw(cb, n, 1, base, 0);
        } else {
            bind_masked(cb, 1, 0, 0, s_tb_check, s_tb_mask);
            tp.semipass = 1;
            p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
            p_vkCmdDraw(cb, n, 1, base, 0);
            bind_masked(cb, 1, 0, blend, s_tb_check, 1);
            tp.semipass = 2;
            p_vkCmdPushConstants(cb, s_pl_tex, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof tp, &tp);
            p_vkCmdDraw(cb, n, 1, base, 0);
        }
        p_vkCmdEndRenderPass(cb);
    }
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    end_oneshot(cb);
    s_gpu_dirty = 1;
    c1010_painted(2.0 * c1010_px);
}

extern int gpu_ll_rank(void);   /* gpu.c: OT rank of the packet being fed (0xFFFF outside a linked list) */
static int c657_on(void) {         /* driver_personal C657 (#221): see gpu_textured_triangle */
    static int on = -1;
    if (on < 0) { const char *e = getenv("PSX_C657"); on = (e && e[0] == '1'); }
    return on;
}

/* Shared PS1 uv-sampling model (limits + mirrored-2D compensation) — one
 * implementation for GL/VK/SW, see gpu_uv.h. */
#include "gpu_uv.h"

/* Append a textured triangle to the batch (per-prim state in the vertex; flush
 * first if the batch keys differ or the raw mirror needs packing). col = 3x RGB
 * modulation per vertex; lim = uv bounds (NULL -> derive). */
static void gpu_textured_triangle(const int *xs, const int *ys, const int *us, const int *vs,
                                  const float *col, uint16_t texpage,
                                  uint16_t clut_x, uint16_t clut_y, int rawtex,
                                  int semi, const int *lim) {
    if (!s_ready) return;
    int lim_buf[4];
    int uv_buf[6];
    const int poly = (lim == NULL);       /* C547: GP0 polygons only (rect prims bring their own lim) */
    if (!lim) {
        /* Poly path: exact sampled bounds from the ORIGINAL uvs, then the
         * center-sampling mirror compensation (rect prims arrive with their
         * own precomputed lim and pre-bumped uvs). */
        int *mu = uv_buf, *mv = uv_buf + 3;
        for (int i = 0; i < 3; i++) { mu[i] = us[i]; mv[i] = vs[i]; }
        psx_uv_tri_limits(xs, ys, mu, mv, lim_buf);
        psx_uv_tri_mirror_offset(xs, ys, mu, mv);
        us = mu; vs = mv;
        lim = lim_buf;
    }
    int base_x = (texpage & 0xF) * 64;
    int base_y = ((texpage >> 4) & 1) * 256;
    int depth  = (texpage >> 7) & 3; if (depth > 2) depth = 2;

    flush_geometry();   /* drain untextured (PS1 order) */
    flush_cpu_upload(); /* uploaded texels/CLUTs must be sampleable + order */
    flush_pack_if_sampling(base_x, base_y, depth, clut_x, clut_y);

    int twx = s_tw_mask_x, twy = s_tw_mask_y, tox = s_tw_off_x, toy = s_tw_off_y;
    /* A semi-transparent prim must NOT coalesce with its neighbours (its two
     * STP passes would straddle overlapping prims — painter's-order violation;
     * see flush_tex_batch). It drains the open batch and draws alone; the next
     * append flushes it out again. Opaque prims keep batching. */
    int isolate = (semi >= 0);
    if (s_tcount > 0 &&
        (isolate || semi != s_tb_semi || s_mask_set != s_tb_mask || s_mask_check != s_tb_check ||
         s_texfilter != s_tb_filter ||
         twx != s_tb_twin[0] || twy != s_tb_twin[1] || tox != s_tb_twin[2] || toy != s_tb_twin[3]))
        flush_tex_batch();
    if (c1010_on()) {                      /* C1010: two passes each */
        const double px = 2.0 * c1010_tri((float)xs[0], (float)ys[0], (float)xs[1], (float)ys[1], (float)xs[2], (float)ys[2]);
        if (s_tcount && s_c1010_batch + px > c1010_limit()) flush_tex_batch();
        s_c1010_batch += px;
    }
    const uint32_t tneed = c648_cover_on() ? 6u : 3u;                 /* C648 cover: + the grown copy */
    if (s_tbase + s_tcount + tneed > c205_limit(&s_ring_t)) {        /* C205 item 3: see ensure_room */
        flush_tex_batch();
        if (s_tbase + tneed > c205_limit(&s_ring_t)) {
            if (c205_ring_room(&s_ring_t, tneed)) s_tbase = 0;
            else gpu_sync();   /* buffer exhausted: wait idle, cursors recycle to 0 */
        }
    }
    if (s_c1010_dead) return;
    if (s_tcount == 0) {
        s_tb_semi = semi; s_tb_mask = s_mask_set; s_tb_check = s_mask_check; s_tb_filter = s_texfilter;
        s_tb_twin[0] = twx; s_tb_twin[1] = twy; s_tb_twin[2] = tox; s_tb_twin[3] = toy;
    }
    /* driver_personal C657 (Infrastructure #221, 25.11.; user probe 60 'thin lines / gaps in the ground at mid distance'):
     * with PSX_C648_COVER the seam band only fills pixels nothing covered this frame, but the guest draws its sky dome first
     * (the OT chain's first entry, linked-list rank 0), so the sky counted as coverage and the band never closed the ground
     * cracks between tile bands (the dark lower dome showed through). PSX_C657=1 (default OFF, host-only, M8 note): opaque
     * textured polygons at rank 0 are drawn at depth 1.0 = they do not count as coverage (geo_tex.vert: raw flag + 2). */
    const int bg657 = (poly && semi < 0 && c648_cover_on() && c657_on() && gpu_ll_rank() == 0) ? 2 : 0;
    /* driver_personal C831 (#347): texel-footprint filter flag for GTE-projected polygons (gpu.c c831_mode; geo_tex.vert/.frag) */
    extern int c831_mode(int precise);
    const int foot831 = poly ? 4 * c831_mode(s_pc_valid) : 0;
    int bx0 = xs[0], bx1 = xs[0], by0 = ys[0], by1 = ys[0];
    for (int i = 0; i < 3; i++) {
        float *vp = s_tmap[s_tbase + s_tcount + i].v;
        vp[0] = s_pc_valid ? s_pc_x[i] : (float)xs[i];
        vp[1] = s_pc_valid ? s_pc_y[i] : (float)ys[i];
        vp[2] = (float)us[i];   vp[3] = (float)vs[i];
        vp[4] = col[i*3+0];     vp[5] = col[i*3+1];     vp[6] = col[i*3+2]; vp[7] = 1.0f;
        vp[8]  = (float)base_x;  vp[9]  = (float)base_y;
        vp[10] = (float)clut_x;  vp[11] = (float)clut_y;
        vp[12] = (float)(depth + foot831);   vp[13] = (float)(rawtex + bg657);
        vp[14] = (float)lim[0];  vp[15] = (float)lim[1];
        vp[16] = (float)lim[2];  vp[17] = (float)lim[3];
        vp[18] = s_pq_valid ? s_pq[i] : 0.0f;   /* a_q; 0 = affine */
        if (xs[i] < bx0) bx0 = xs[i]; if (xs[i] > bx1) bx1 = xs[i];
        if (ys[i] < by0) by0 = ys[i]; if (ys[i] > by1) by1 = ys[i];
    }
    /* C547: seam closing (see c547_native): opaque polygon triangles grow by a fraction of a pixel, UVs follow */
    float e547 = (poly && semi < 0) ? c547_native() : 0.0f;
    int grown = 0;
    if (e547 > 0.0f) {
        float *v0 = s_tmap[s_tbase + s_tcount].v, *v1 = s_tmap[s_tbase + s_tcount + 1].v, *v2 = s_tmap[s_tbase + s_tcount + 2].v;
        if (c648_cover_on()) {                       /* C648: the original stays; the grown copy follows as a band */
            memcpy(s_tmap[s_tbase + s_tcount + 3].v, v0, sizeof s_tmap[0].v);
            memcpy(s_tmap[s_tbase + s_tcount + 4].v, v1, sizeof s_tmap[0].v);
            memcpy(s_tmap[s_tbase + s_tcount + 5].v, v2, sizeof s_tmap[0].v);
            v0 = s_tmap[s_tbase + s_tcount + 3].v; v1 = s_tmap[s_tbase + s_tcount + 4].v; v2 = s_tmap[s_tbase + s_tcount + 5].v;
        }
        float x[3] = { v0[0], v1[0], v2[0] }, y[3] = { v0[1], v1[1], v2[1] }, o[3][2];
        if (!c597_rect_half(x, y) && c547_offsets(x, y, e547, o)) {
            float dx1 = x[1] - x[0], dy1 = y[1] - y[0], dx2 = x[2] - x[0], dy2 = y[2] - y[0];
            float det = dx1 * dy2 - dx2 * dy1;           /* affine UV gradients of the triangle */
            float du1 = v1[2] - v0[2], du2 = v2[2] - v0[2], dv1 = v1[3] - v0[3], dv2 = v2[3] - v0[3];
            float udx = (du1 * dy2 - du2 * dy1) / det, udy = (du2 * dx1 - du1 * dx2) / det;
            float vdx = (dv1 * dy2 - dv2 * dy1) / det, vdy = (dv2 * dx1 - dv1 * dx2) / det;
            float *vv[3] = { v0, v1, v2 };
            const int keep_uv = c648_uv_on();
            for (int i = 0; i < 3; i++) {
                vv[i][0] += o[i][0]; vv[i][1] += o[i][1];
                if (keep_uv) continue;                   /* C648: the band shows the face's own edge texels */
                vv[i][2] += udx * o[i][0] + udy * o[i][1];
                vv[i][3] += vdx * o[i][0] + vdy * o[i][1];
            }
            grown = 1;
            if (c648_cover_on()) {                   /* band flag = a_q sign bit (geo_tex.vert: depth 0.5) */
                for (int i = 0; i < 3; i++) vv[i][18] = copysignf(fabsf(vv[i][18]), -1.0f);
                s_tcount += 3;
            }
        }
    }
    s_tcount += 3;
    /* A sub-pixel-corrected vertex lies in [int, int+1) of the integer position
     * it was rounded from, so widen the readback rect by one pixel. */
    if (s_pc_valid) { bx1 += 1; by1 += 1; }
    if (grown) { bx0 -= 1; by0 -= 1; bx1 += 1; by1 += 1; }
    /* mark dirty for later readback/pack (clamped to draw area) */
    if (bx0 < s_da_x1) bx0 = s_da_x1; if (by0 < s_da_y1) by0 = s_da_y1;
    if (bx1 > s_da_x2) bx1 = s_da_x2; if (by1 > s_da_y2) by1 = s_da_y2;
    rect_add(&s_pack_dirty, bx0, by0, bx1, by1);
    s_gpu_dirty = 1;
}

static void gpu_textured_rect(int x,int y,int w,int h, int u0,int v0,int u1,int v1,
                              uint16_t clut_x,uint16_t clut_y,uint16_t tp,int semi) {
    if (w <= 0 || h <= 0) return;
    float mr = s_mod_r/255.0f, mg = s_mod_g/255.0f, mb = s_mod_b/255.0f;
    float col[9] = { mr,mg,mb, mr,mg,mb, mr,mg,mb };
    /* Mirrored quads arrive here as scaled rects with u0>u1 / v0>v1 (see
     * the GL backend): exact bounds from the original corners, then the
     * mirror bump (gpu_uv.h). */
    int lim[4];
    psx_uv_rect_limits(u0, v0, u1, v1, lim);
    psx_uv_rect_mirror_offset(&u0, &v0, &u1, &v1);
    int xs1[3]={x, x+w, x},    ys1[3]={y, y, y+h};
    int us1[3]={u0,u1,u0},     vs1[3]={v0,v0,v1};
    gpu_textured_triangle(xs1,ys1,us1,vs1,col,tp,clut_x,clut_y,s_mod_raw,semi,lim);
    int xs2[3]={x+w, x, x+w},  ys2[3]={y, y+h, y+h};
    int us2[3]={u1,u0,u1},     vs2[3]={v0,v1,v1};
    gpu_textured_triangle(xs2,ys2,us2,vs2,col,tp,clut_x,clut_y,s_mod_raw,semi,lim);
}

static void vkb_draw_textured_triangle(int x0,int y0,int u0,int v0,int x1,int y1,int u1,int v1,
                                       int x2,int y2,int u2,int v2,uint16_t cx,uint16_t cy,uint16_t tp){
    int xs[3]={x0,x1,x2}, ys[3]={y0,y1,y2}, us[3]={u0,u1,u2}, vs[3]={v0,v1,v2};
    float mr=s_mod_r/255.0f, mg=s_mod_g/255.0f, mb=s_mod_b/255.0f;
    float col[9]={mr,mg,mb, mr,mg,mb, mr,mg,mb};
    gpu_textured_triangle(xs,ys,us,vs,col,tp,cx,cy,s_mod_raw, s_semi_en?s_semi_mode:-1, NULL);
    precise_consumed();
}
static void vkb_draw_shaded_textured_triangle(int x0,int y0,int u0,int v0,uint32_t c0,
                                              int x1,int y1,int u1,int v1,uint32_t c1,
                                              int x2,int y2,int u2,int v2,uint32_t c2,
                                              uint16_t cx,uint16_t cy,uint16_t tp,int raw){
    int xs[3]={x0,x1,x2}, ys[3]={y0,y1,y2}, us[3]={u0,u1,u2}, vs[3]={v0,v1,v2};
    /* shaded-textured: per-vertex 24-bit colour modulates the texel (PS1 *2). */
    float col[9];
    col888(c0, &col[0]); col888(c1, &col[3]); col888(c2, &col[6]);
    gpu_textured_triangle(xs,ys,us,vs,col,tp,cx,cy,raw, s_semi_en?s_semi_mode:-1, NULL);
    precise_consumed();
}
static void vkb_draw_textured_rect(int x,int y,int w,int h,int u,int v,uint16_t cx,uint16_t cy,uint16_t tp){
    gpu_textured_rect(x,y,w,h, u,v, u+w,v+h, cx,cy,tp, s_semi_en?s_semi_mode:-1);
}
static void vkb_draw_textured_rect_scaled(int x,int y,int w,int h,int u0,int v0,int u1,int v1,uint16_t cx,uint16_t cy,uint16_t tp){
    gpu_textured_rect(x,y,w,h, u0,v0, u1,v1, cx,cy,tp, s_semi_en?s_semi_mode:-1);
}

/* VRAM->VRAM copy: blit the source hr region to scratch (resolves overlap),
 * then blit scratch -> dest with STP/mask split. Mirrors the GL backend. */
static void vkb_copy_rect(int sx,int sy,int dx,int dy,int w,int h){
    if (!s_ctx_ok || w <= 0 || h <= 0) return;
    flush_cpu_upload();   /* the copy source may include pending CPU writes */
    flush_tex_batch(); flush_geometry();
    if (sx + w > VRAM_W) w = VRAM_W - sx;
    if (dx + w > VRAM_W) w = VRAM_W - dx;
    if (sy + h > VRAM_H) h = VRAM_H - sy;
    if (dy + h > VRAM_H) h = VRAM_H - dy;
    if (w <= 0 || h <= 0) return;
    if (gpu_hires_on() && dx + w > GPU_HIRES_X0)                    /* C334: source texels from the CPU mirror */
        gpu_hires_dirty(dx, dy, w, h, (s_vram && !s_cpu_dirty) ? s_vram + (size_t)sy * VRAM_W + sx : NULL, VRAM_W, hr_put);
    s_perf_cur.copy_rects++;
    int S = s_scale;

    /* stage 1: copy source hr region into scratch at the same coords */
    VkCommandBuffer cb = begin_oneshot();
    vram_to(cb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    img_to(cb, s_scratch_img, &s_scratch_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy ic = {0};
    ic.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; ic.srcSubresource.layerCount = 1;
    ic.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; ic.dstSubresource.layerCount = 1;
    ic.srcOffset.x = sx * S; ic.srcOffset.y = sy * S;
    ic.dstOffset.x = sx * S; ic.dstOffset.y = sy * S;
    ic.extent.width = w * S; ic.extent.height = h * S; ic.extent.depth = 1;
    p_vkCmdCopyImage(cb, s_vram_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     s_scratch_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ic);
    end_oneshot(cb);

    /* stage 2: blit scratch -> dest (hr-res source: src_div=1, offset (sx-dx)*S). */
    blit_region(dx, dy, w, h, s_scratch_view, s_scratch_img, &s_scratch_layout,
                1, (sx - dx) * S, (sy - dy) * S, 0, 1);

    if (s_vram && !c225_shadow()) {   /* keep CPU mirror coherent for non-GPU readers (shadow: sw_copy_rect did) */
        for (int row = 0; row < h; row++)
            for (int col = 0; col < w; col++)
                s_vram[(dy + row) * VRAM_W + (dx + col)] = s_vram[(sy + row) * VRAM_W + (sx + col)];
    }
}

/* ---- native-wide vtable entry points ------------------------------------ */
/* Enable native-wide with a wide width + centering offset (native px), or
 * disable (wide_w <= 0). No-ops when nothing changed (gpu.c calls this on
 * every draw-area set via ws_nw_sync_target — Part-A lesson: the wide entry
 * points sit inside guest emulation, keep the common path free). */
static void vkb_wide_configure(int wide_w, int offset) {
    if (!s_ready) return;
    if (wide_w == s_wide_w && offset == s_wide_offset) return;
    flush_tex_batch(); flush_geometry();
    if (wide_w <= 0) { wide_free_all(); s_wide_w = 0; s_wide_offset = 0; return; }
    if (wide_w != s_wide_w) wide_free_all();
    s_wide_w = wide_w;
    s_wide_offset = offset;
}

/* Select the wide surface to mirror into for the back buffer at base_x. */
static void vkb_wide_set_target(int base_x) {
    if (!s_ready) { s_wide_cur = -1; return; }
    if (s_wide_cur >= 0 && s_wide_base[s_wide_cur] == base_x) { s_wide_cur_base = base_x; return; }
    flush_tex_batch(); flush_geometry();   /* drain into the OLD target first */
    s_wide_cur = wide_surf_for(base_x);
    s_wide_cur_base = base_x;
}

/* Stop mirroring (offscreen draws that don't target a framebuffer). */
static void vkb_wide_disable_target(void) {
    if (s_wide_cur < 0) return;
    flush_tex_batch(); flush_geometry();
    s_wide_cur = -1;
}

/* Mirror a framebuffer clear: fill the full wide width over [y, y+h) of the
 * surface for base_x (revealed margins stay clean). Stencil clears to bit15,
 * like the canonical fill path. */
static void vkb_wide_clear(int base_x, int y, int h, uint16_t color) {
    if (!s_ready || s_wide_w <= 0) return;
    flush_tex_batch(); flush_geometry();
    int i = wide_surf_for(base_x);
    if (i < 0) return;
    s_perf_cur.wide_clears++;
    int S = s_scale, H = VRAM_H * S;
    int y0 = y * S, y1 = (y + h) * S;
    if (y0 < 0) y0 = 0;
    if (y1 > H) y1 = H;
    if (y1 <= y0) return;
    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    color_self_barrier(cb, s_wide_img[i]);
    VkRenderPassBeginInfo rp = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    rp.renderPass = s_rpass; rp.framebuffer = s_wide_fb[i];
    rp.renderArea.extent.width = (uint32_t)(s_wide_w * S);
    rp.renderArea.extent.height = (uint32_t)H;
    p_vkCmdBeginRenderPass(cb, &rp, VK_SUBPASS_CONTENTS_INLINE);
    VkClearAttachment ca[2] = {0};
    ca[0].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ca[0].colorAttachment = 0;
    ca[0].clearValue.color.float32[0] = (float)((color)       & 0x1F) / 31.0f;
    ca[0].clearValue.color.float32[1] = (float)((color >> 5)  & 0x1F) / 31.0f;
    ca[0].clearValue.color.float32[2] = (float)((color >> 10) & 0x1F) / 31.0f;
    ca[0].clearValue.color.float32[3] = (color >> 15) & 1 ? 1.0f : 0.0f;
    ca[1].aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
    ca[1].clearValue.depthStencil.depth = 0.0f;
    ca[1].clearValue.depthStencil.stencil = (color >> 15) & 1;
    VkClearRect cr = { { { 0, y0 }, { (uint32_t)(s_wide_w * S), (uint32_t)(y1 - y0) } }, 0, 1 };
    p_vkCmdClearAttachments(cb, 2, ca, 1, &cr);
    p_vkCmdEndRenderPass(cb);
    end_oneshot(cb);
}

/* Clear only the two synthetic reveal strips, leaving the guest-owned centre
 * intact. Mirrors the software/OpenGL opt-in transition cleanup. */
static void vkb_wide_clear_margins(int base_x, int y, int h, uint16_t color, int sides) {
    if (!s_ready || s_wide_w <= 0 || s_wide_offset <= 0) return;
    flush_tex_batch(); flush_geometry();
    int i = wide_surf_for(base_x);
    if (i < 0) return;
    s_perf_cur.wide_clears++;
    int S = s_scale, H = VRAM_H * S;
    int W = s_wide_w * S, margin = s_wide_offset * S;
    int y0 = y * S, y1 = (y + h) * S;
    if (y0 < 0) y0 = 0;
    if (y1 > H) y1 = H;
    if (y1 <= y0 || margin * 2 >= W) return;
    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    color_self_barrier(cb, s_wide_img[i]);
    VkRenderPassBeginInfo rp = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    rp.renderPass = s_rpass; rp.framebuffer = s_wide_fb[i];
    rp.renderArea.extent.width = (uint32_t)W;
    rp.renderArea.extent.height = (uint32_t)H;
    p_vkCmdBeginRenderPass(cb, &rp, VK_SUBPASS_CONTENTS_INLINE);
    VkClearAttachment ca[2] = {0};
    ca[0].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ca[0].colorAttachment = 0;
    ca[0].clearValue.color.float32[0] = (float)((color)       & 0x1F) / 31.0f;
    ca[0].clearValue.color.float32[1] = (float)((color >> 5)  & 0x1F) / 31.0f;
    ca[0].clearValue.color.float32[2] = (float)((color >> 10) & 0x1F) / 31.0f;
    ca[0].clearValue.color.float32[3] = (color >> 15) & 1 ? 1.0f : 0.0f;
    ca[1].aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
    ca[1].clearValue.depthStencil.depth = 0.0f;
    ca[1].clearValue.depthStencil.stencil = (color >> 15) & 1;
    VkClearRect cr[2];
    uint32_t ncr = 0;
    if (sides & 1)
        cr[ncr++] = (VkClearRect){ { { 0, y0 }, { (uint32_t)margin, (uint32_t)(y1 - y0) } }, 0, 1 };
    if (sides & 2)
        cr[ncr++] = (VkClearRect){ { { W - margin, y0 }, { (uint32_t)margin, (uint32_t)(y1 - y0) } }, 0, 1 };
    if (ncr) p_vkCmdClearAttachments(cb, 2, ca, ncr, cr);
    p_vkCmdEndRenderPass(cb);
    end_oneshot(cb);
}

/* Present source (CPU): read the wide surface band for the displayed buffer
 * into an ARGB8888 buffer, byte-compatible with sw_render_wide_display — used
 * by the shared CPU present fallback and the ws debug dump. The GPU-direct
 * vk_renderer_present_wide is the per-frame path; this readback is cold. */
static int vkb_render_wide_display(uint32_t *out, int pitch, int base_x,
                                   int disp_y, int disp_h) {
    if (!s_ready || s_wide_w <= 0) return 0;
    int i = -1;
    for (int k = 0; k < VK_WIDE_MAX_SURF; k++)
        if (s_wide_img[k] && s_wide_base[k] == base_x) { i = k; break; }
    if (i < 0) return 0;
    flush_cpu_upload(); flush_tex_batch(); flush_geometry();
    int S = s_scale, W = s_wide_w * S, H = VRAM_H * S;
    int out_h = disp_h * S, ry0 = disp_y * S;
    if (ry0 < 0) ry0 = 0;
    if (ry0 + out_h > H) out_h = H - ry0;
    if (out_h <= 0) return 0;
    VkBuffer buf; VkDeviceMemory mem; void *map;
    if (!make_staging((VkDeviceSize)W * out_h * 4, &buf, &mem, &map)) return 0;
    VkCommandBuffer cb = begin_oneshot();
    img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy rc = {0};
    rc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    rc.imageSubresource.layerCount = 1;
    rc.imageOffset.y = ry0;
    rc.imageExtent.width = (uint32_t)W; rc.imageExtent.height = (uint32_t)out_h;
    rc.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(cb, s_wide_img[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &rc);
    img_to(cb, s_wide_img[i], &s_wide_layout[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    end_oneshot(cb);
    gpu_sync();   /* readback must be complete before the CPU reads it */
    const uint8_t *src = (const uint8_t *)map;
    int count = 0;
    for (int row = 0; row < out_h; row++) {
        uint32_t *dst = (uint32_t *)((uint8_t *)out + (size_t)row * pitch);
        const uint8_t *s8 = src + (size_t)row * W * 4;
        for (int col = 0; col < W; col++) {   /* RGBA8 -> 0xAARRGGBB, alpha forced */
            dst[col] = 0xFF000000u | ((uint32_t)s8[col * 4 + 0] << 16)
                     | ((uint32_t)s8[col * 4 + 1] << 8) | s8[col * 4 + 2];
            count++;
        }
    }
    free_staging(buf, mem);
    return count;
}

static const GpuRenderBackend VK_BACKEND = {
    .name                          = "vulkan",
    .init                          = vkb_init,
    .set_scale                     = vkb_set_scale,
    .scale                         = vkb_scale,
    .set_texture_filter            = vkb_set_texture_filter,
    .texture_filter                = vkb_texture_filter,
    .set_semi_transparency         = vkb_set_semi_transparency,
    .set_mask_bits                 = vkb_set_mask_bits,
    .set_texture_window            = vkb_set_texture_window,
    .set_color_modulation          = vkb_set_color_modulation,
    .set_precise_triangle          = vkb_set_precise_triangle,
    .set_perspective_triangle      = vkb_set_perspective_triangle,
    .fill_rect                     = vkb_fill_rect,
    .copy_rect                     = vkb_copy_rect,
    .draw_flat_triangle            = vkb_draw_flat_triangle,
    .draw_gouraud_triangle         = vkb_draw_gouraud_triangle,
    .draw_textured_triangle        = vkb_draw_textured_triangle,
    .draw_shaded_textured_triangle = vkb_draw_shaded_textured_triangle,
    .draw_flat_rect                = vkb_draw_flat_rect,
    .draw_textured_rect            = vkb_draw_textured_rect,
    .draw_textured_rect_scaled     = vkb_draw_textured_rect_scaled,
    .draw_line                     = vkb_draw_line,
    .draw_shaded_line              = vkb_draw_shaded_line,
    .render_display                = vkb_render_display,
    .render_display_hires          = vkb_render_display_hires,
    .vram_write                    = vkb_vram_write,
    .vram_read                     = vkb_vram_read,
    .vram_transfer_in              = vkb_vram_transfer_in,
    .vram_transfer_out             = vkb_vram_transfer_out,
    .set_draw_area                 = vkb_set_draw_area,
    .get_draw_area                 = vkb_get_draw_area,
    .set_draw_offset               = vkb_set_draw_offset,
    .wide_configure                = vkb_wide_configure,
    .wide_set_target               = vkb_wide_set_target,
    .wide_disable_target           = vkb_wide_disable_target,
    .wide_clear                    = vkb_wide_clear,
    .wide_clear_margins            = vkb_wide_clear_margins,
    .render_wide_display           = vkb_render_wide_display,
};

/* ---- C225 shadow backend: software 1x raster alongside (the guest-read authority) ---- */
static void sh_set_texture_filter(int b) { sw_set_texture_filter(b); vkb_set_texture_filter(b); }
static void sh_set_semi_transparency(int e, int m) { sw_set_semi_transparency(e, m); vkb_set_semi_transparency(e, m); }
static void sh_set_mask_bits(int a, int c) { sw_set_mask_bits(a, c); vkb_set_mask_bits(a, c); }
static void sh_set_texture_window(uint32_t raw) { sw_set_texture_window(raw); vkb_set_texture_window(raw); }
static void sh_set_color_modulation(int r, int g, int b, int raw) { sw_set_color_modulation(r, g, b, raw); vkb_set_color_modulation(r, g, b, raw); }
static void sh_set_precise_triangle(int en, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{ sw_set_precise_triangle(en, x0, y0, x1, y1, x2, y2); vkb_set_precise_triangle(en, x0, y0, x1, y1, x2, y2); }
static void sh_set_perspective_triangle(int en, float q0, float q1, float q2)
{ sw_set_perspective_triangle(en, q0, q1, q2); vkb_set_perspective_triangle(en, q0, q1, q2); }
static void sh_copy_rect(int sx, int sy, int dx, int dy, int w, int h) { sw_copy_rect(sx, sy, dx, dy, w, h); vkb_copy_rect(sx, sy, dx, dy, w, h); }
static void sh_draw_flat_triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
{ sw_draw_flat_triangle(x0, y0, x1, y1, x2, y2, c); vkb_draw_flat_triangle(x0, y0, x1, y1, x2, y2, c); }
static void sh_draw_gouraud_triangle(int x0, int y0, uint16_t c0, int x1, int y1, uint16_t c1, int x2, int y2, uint16_t c2)
{ sw_draw_gouraud_triangle(x0, y0, c0, x1, y1, c1, x2, y2, c2); vkb_draw_gouraud_triangle(x0, y0, c0, x1, y1, c1, x2, y2, c2); }
static void sh_draw_textured_triangle(int x0, int y0, int u0, int v0, int x1, int y1, int u1, int v1,
                                      int x2, int y2, int u2, int v2, uint16_t cx, uint16_t cy, uint16_t tp)
{ sw_draw_textured_triangle(x0, y0, u0, v0, x1, y1, u1, v1, x2, y2, u2, v2, cx, cy, tp);
  vkb_draw_textured_triangle(x0, y0, u0, v0, x1, y1, u1, v1, x2, y2, u2, v2, cx, cy, tp); }
static void sh_draw_shaded_textured_triangle(int x0, int y0, int u0, int v0, uint32_t c0, int x1, int y1, int u1, int v1,
                                             uint32_t c1, int x2, int y2, int u2, int v2, uint32_t c2,
                                             uint16_t cx, uint16_t cy, uint16_t tp, int raw)
{ sw_draw_shaded_textured_triangle(x0, y0, u0, v0, c0, x1, y1, u1, v1, c1, x2, y2, u2, v2, c2, cx, cy, tp, raw);
  vkb_draw_shaded_textured_triangle(x0, y0, u0, v0, c0, x1, y1, u1, v1, c1, x2, y2, u2, v2, c2, cx, cy, tp, raw); }
static void sh_draw_flat_rect(int x, int y, int w, int h, uint16_t c) { sw_draw_flat_rect(x, y, w, h, c); vkb_draw_flat_rect(x, y, w, h, c); }
static void sh_draw_textured_rect(int x, int y, int w, int h, int u, int v, uint16_t cx, uint16_t cy, uint16_t tp)
{ sw_draw_textured_rect(x, y, w, h, u, v, cx, cy, tp); vkb_draw_textured_rect(x, y, w, h, u, v, cx, cy, tp); }
static void sh_draw_textured_rect_scaled(int x, int y, int w, int h, int u0, int v0, int u1, int v1, uint16_t cx, uint16_t cy, uint16_t tp)
{ sw_draw_textured_rect_scaled(x, y, w, h, u0, v0, u1, v1, cx, cy, tp); vkb_draw_textured_rect_scaled(x, y, w, h, u0, v0, u1, v1, cx, cy, tp); }
static void sh_draw_line(int x0, int y0, int x1, int y1, uint16_t c) { sw_draw_line(x0, y0, x1, y1, c); vkb_draw_line(x0, y0, x1, y1, c); }
static void sh_draw_shaded_line(int x0, int y0, uint16_t c0, int x1, int y1, uint16_t c1)
{ sw_draw_shaded_line(x0, y0, c0, x1, y1, c1); vkb_draw_shaded_line(x0, y0, c0, x1, y1, c1); }
static int sh_render_display(uint32_t *o, int p, int dx, int dy, int dw, int dh) { return sw_render_display(o, p, dx, dy, dw, dh); }
static int sh_render_display_hires(uint32_t *o, int p, int dx, int dy, int dw, int dh) { return sw_render_display_hires(o, p, dx, dy, dw, dh); }
static uint16_t sh_vram_read(int x, int y) { return sw_vram_read(x, y); }
static void sh_vram_transfer_out(int x, int y, int w, int h, uint16_t *d) { sw_vram_transfer_out(x, y, w, h, d); }
static void sh_set_draw_area(int x1, int y1, int x2, int y2) { sw_set_draw_area(x1, y1, x2, y2); vkb_set_draw_area(x1, y1, x2, y2); }
static void sh_set_draw_offset(int x, int y) { sw_set_draw_offset(x, y); vkb_set_draw_offset(x, y); }
static const GpuRenderBackend VK_SHADOW_BACKEND = {
    .name                          = "vulkan",
    .init                          = vkb_init,
    .set_scale                     = vkb_set_scale,
    .scale                         = vkb_scale,
    .set_texture_filter            = sh_set_texture_filter,
    .texture_filter                = vkb_texture_filter,
    .set_semi_transparency         = sh_set_semi_transparency,
    .set_mask_bits                 = sh_set_mask_bits,
    .set_texture_window            = sh_set_texture_window,
    .set_color_modulation          = sh_set_color_modulation,
    .set_precise_triangle          = sh_set_precise_triangle,
    .set_perspective_triangle      = sh_set_perspective_triangle,
    .fill_rect                     = vkb_fill_rect,
    .copy_rect                     = sh_copy_rect,
    .draw_flat_triangle            = sh_draw_flat_triangle,
    .draw_gouraud_triangle         = sh_draw_gouraud_triangle,
    .draw_textured_triangle        = sh_draw_textured_triangle,
    .draw_shaded_textured_triangle = sh_draw_shaded_textured_triangle,
    .draw_flat_rect                = sh_draw_flat_rect,
    .draw_textured_rect            = sh_draw_textured_rect,
    .draw_textured_rect_scaled     = sh_draw_textured_rect_scaled,
    .draw_line                     = sh_draw_line,
    .draw_shaded_line              = sh_draw_shaded_line,
    .render_display                = sh_render_display,
    .render_display_hires          = sh_render_display_hires,
    .vram_write                    = vkb_vram_write,
    .vram_read                     = sh_vram_read,
    .vram_transfer_in              = vkb_vram_transfer_in,
    .vram_transfer_out             = sh_vram_transfer_out,
    .set_draw_area                 = sh_set_draw_area,
    .get_draw_area                 = vkb_get_draw_area,
    .set_draw_offset               = sh_set_draw_offset,
    .wide_configure                = vkb_wide_configure,
    .wide_set_target               = vkb_wide_set_target,
    .wide_disable_target           = vkb_wide_disable_target,
    .wide_clear                    = vkb_wide_clear,
    .wide_clear_margins            = vkb_wide_clear_margins,
    .render_wide_display           = vkb_render_wide_display,
};

/* Returned unconditionally (like gl_backend_get): the table is selected before
 * the context exists; vk_renderer_init_context creates the device, and on
 * failure main.cpp switches the facade back to software. */
const GpuRenderBackend *vk_backend_get(void) {
#if defined(PSX_HAVE_VK_BEETLE)
    /* driver_personal C198: the Beetle variant's dual-raster adapter (software authority +
     * Beetle presents); its init arms this backend's VRAM pointer too. */
    if (vkbeetle_requested()) return (const GpuRenderBackend *)vkbeetle_backend_get();
#endif
    if (c225_shadow()) return &VK_SHADOW_BACKEND;   /* driver_personal C225 */
    return &VK_BACKEND;
}
const GpuRenderBackend *vk_backend_get_own(void) { return &VK_BACKEND; }

#endif /* PSX_HAVE_VULKAN */
