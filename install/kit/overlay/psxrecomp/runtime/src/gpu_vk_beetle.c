/* gpu_vk_beetle.c - 'Vulkan (Beetle)' variant of the GPU renderer Mods option (driver_personal C198).
 *
 * Feeds our GPU command stream (the gr_* facade) into the vendored MIT rhi_lib_vulkan.c
 * (psxrecomp/third_party/beetle_rhi) and plays the libretro frontend for it: the HW-render /
 * context-negotiation handshake, the Vulkan render interface (set_image, sync index, queue) and
 * the core options. The Vulkan device, queue and swapchain belong to gpu_vk_renderer.c; this file
 * only asks the library to create the device on our instance / GPU / surface (so it enables the
 * features it wants) and hands it to gpu_vk_renderer.c.
 *
 * Dual raster: the software rasterizer at 1x stays the CPU / guest-read authority (vram_read,
 * transfer_out, StoreImage, savestates, screenshots of native VRAM), exactly as on the software
 * backend; Beetle renders the same stream at the internal scale and presents. Uploads are taken
 * from the software VRAM after it applied them, so both copies hold the same PS1 words.
 *
 * Shaders: the clean-room set (runtime/shaders_rhi_cleanroom, Q89). Shim: runtime/beetle_shim.
 * Licence: as the runtime (PolyForm Noncommercial 1.0.0). Host-only (M8): with the option off this
 * file is never entered; a PS1 draws natively. */
#if defined(PSX_HAVE_VULKAN) && defined(PSX_HAVE_VK_BEETLE)

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <libretro.h>
#include <libretro_vulkan.h>
#include "rhi_lib_vulkan.h"      /* beetle_shim: the library's entry points */

#include "gpu_render.h"
#include "host_c201.h"          /* C205 item 1: fence reasons */
#include "gpu_sw_renderer.h"
#include "gpu_vk_beetle.h"
#include "host_osd.h"
#include "gpu_uv.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define BT_VRAM_W 1024
#define BT_VRAM_H 512
#define BT_SYNC_FRAMES 2

/* The library's own loader globals (volk-style, defined in rhi_lib_vulkan.c). */
extern PFN_vkQueueSubmit   vkQueueSubmit;
extern PFN_vkWaitForFences vkWaitForFences;
extern PFN_vkResetFences   vkResetFences;
extern PFN_vkCreateFence   vkCreateFence;
extern PFN_vkDestroyFence  vkDestroyFence;
extern PFN_vkDeviceWaitIdle vkDeviceWaitIdle;
extern PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr;

/* ------------------------------------------------------------------------------------------ */
/* state                                                                                      */
/* ------------------------------------------------------------------------------------------ */
static int s_requested;          /* main.cpp: the Mods option chose the Beetle variant */
static int s_active;             /* device made by the library + context_reset succeeded */
static int s_scale = 2;          /* Beetle internal scale */
static uint16_t *s_vram;         /* software VRAM (the authority) */

/* libretro handshake */
static struct retro_hw_render_callback s_hw;
static const struct retro_hw_render_context_negotiation_interface_vulkan *s_neg;
static struct retro_hw_render_interface_vulkan s_iface;
static VkInstance s_inst;
static VkPhysicalDevice s_gpu;
static VkDevice s_dev;
static VkQueue s_queue;
static uint32_t s_qfam;
static PFN_vkGetInstanceProcAddr s_gipa;

/* frame sync: one fence per sync index, signalled after the frame's work */
static VkFence s_fence[BT_SYNC_FRAMES];
static int s_fence_pending[BT_SYNC_FRAMES];
static uint32_t s_sync;

/* the scanout the library handed over (set_image) */
static VkImage s_img;
static VkImageLayout s_img_layout;
static unsigned s_img_w, s_img_h;
static int s_img_valid;
static int s_in_frame;

/* draw state mirrored from the facade */
static int s_semi_en, s_semi_mode, s_mask_set, s_mask_check;
static uint32_t s_tw_raw = 0xFFFFFFFFu;
static int s_mod_r = 128, s_mod_g = 128, s_mod_b = 128, s_mod_raw;
static int s_pc_valid; static float s_pc_x[3], s_pc_y[3];
static int s_pq_valid; static float s_pq[3];
static int s_da[4] = { -1, -1, -1, -1 };
static int s_texfilter;

/* pending single-pixel writes (gr_vram_write), uploaded as one rect before the next use */
static int s_dirty, s_dx0, s_dy0, s_dx1, s_dy1;

/* display programmed into the library */
static int s_disp_x = -1, s_disp_y = -1, s_disp_w = -1, s_disp_h = -1;

static uint64_t s_frames;

/* ------------------------------------------------------------------------------------------ */
/* libretro frontend side                                                                     */
/* ------------------------------------------------------------------------------------------ */
static const char *bt_option(const char *key)
{
    static char res[8];
    static const struct { const char *k, *v; } tab[] = {
        { BEETLE_OPT(renderer_software_fb), "enabled" },
        { BEETLE_OPT(scaled_uv_offset), "disabled" },
        { BEETLE_OPT(filter_exclude_sprite), "disabled" },
        { BEETLE_OPT(filter_exclude_2d_polygon), "disabled" },
        { BEETLE_OPT(adaptive_smoothing), "disabled" },
        { BEETLE_OPT(super_sampling), "disabled" },
        { BEETLE_OPT(msaa), "1" },
        { BEETLE_OPT(mdec_yuv), "disabled" },
        { BEETLE_OPT(crop_overscan), "smart" },
        { BEETLE_OPT(image_offset_cycles), "0" },
        { BEETLE_OPT(image_crop), "disabled" },
        { BEETLE_OPT(initial_scanline), "0" },
        { BEETLE_OPT(last_scanline), "239" },
        { BEETLE_OPT(initial_scanline_pal), "0" },
        { BEETLE_OPT(last_scanline_pal), "287" },
        { BEETLE_OPT(widescreen_hack), "disabled" },
        { BEETLE_OPT(widescreen_hack_aspect_ratio), "16:9" },
        { BEETLE_OPT(track_textures), "disabled" },
        { BEETLE_OPT(dump_textures), "disabled" },
        { BEETLE_OPT(replace_textures), "disabled" },
        { BEETLE_OPT(frame_duping), "disabled" },
        { BEETLE_OPT(display_vram), "disabled" },
    };
    if (!strcmp(key, BEETLE_OPT(internal_resolution))) {
        snprintf(res, sizeof res, "%dx", s_scale);
        return res;
    }
    for (size_t i = 0; i < sizeof tab / sizeof tab[0]; i++)
        if (!strcmp(key, tab[i].k)) return tab[i].v;
    return NULL;
}

static bool RETRO_CALLCONV bt_env(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_HW_RENDER: {
        const struct retro_hw_render_callback *cb = (const struct retro_hw_render_callback *)data;
        if (!cb || cb->context_type != RETRO_HW_CONTEXT_VULKAN) return false;
        s_hw = *cb;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT: {
        struct retro_hw_render_context_negotiation_interface *s =
            (struct retro_hw_render_context_negotiation_interface *)data;
        if (!s || s->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN) return false;
        s->interface_version = 1;   /* v1: the library calls create_device itself, no wrapper */
        return true;
    }
    case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE:
        s_neg = (const struct retro_hw_render_context_negotiation_interface_vulkan *)data;
        return s_neg != NULL;
    case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE:
        if (!data || !s_dev) return false;
        *(const struct retro_hw_render_interface **)data = (const struct retro_hw_render_interface *)&s_iface;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = (struct retro_variable *)data;
        if (!v || !v->key) return false;
        v->value = bt_option(v->key);
        return v->value != NULL;
    }
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        if (data) *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        return true;   /* geometry only; the library rebuilds itself on a scale change */
    default:
        return false;  /* incl. GET_HW_RENDER_UPSCALER_INTERFACE: no temporal upscaler */
    }
}

static void RETRO_CALLCONV bt_video_refresh(const void *data, unsigned width, unsigned height, size_t pitch)
{
    (void)pitch;
    s_img_valid = (data == RETRO_HW_FRAME_BUFFER_VALID);
    s_img_w = width;
    s_img_h = height;
}

static void bt_set_image(void *handle, const struct retro_vulkan_image *image, uint32_t num_semaphores,
                         const VkSemaphore *semaphores, uint32_t src_queue_family)
{
    (void)handle; (void)num_semaphores; (void)semaphores; (void)src_queue_family;
    /* Same queue, submitted before our present: queue order + the present's barrier suffice. */
    s_img = image ? image->create_info.image : VK_NULL_HANDLE;
    s_img_layout = image ? image->image_layout : VK_IMAGE_LAYOUT_UNDEFINED;
}
static uint32_t bt_get_sync_index(void *handle) { (void)handle; return s_sync; }
static uint32_t bt_get_sync_index_mask(void *handle) { (void)handle; return (1u << BT_SYNC_FRAMES) - 1u; }
static void bt_set_command_buffers(void *handle, uint32_t num, const VkCommandBuffer *cmd)
{
    (void)handle;
    if (!num || !cmd) return;
    VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = num;
    si.pCommandBuffers = cmd;
    vkQueueSubmit(s_queue, 1, &si, VK_NULL_HANDLE);
}
static void bt_wait_sync_index(void *handle)
{
    (void)handle;
    if (s_fence_pending[s_sync]) {
        vkWaitForFences(s_dev, 1, &s_fence[s_sync], VK_TRUE, UINT64_MAX);
        vkResetFences(s_dev, 1, &s_fence[s_sync]);
        s_fence_pending[s_sync] = 0;
    }
}
static void bt_lock_queue(void *handle) { (void)handle; }      /* one thread drives everything */
static void bt_unlock_queue(void *handle) { (void)handle; }
static void bt_set_signal_semaphore(void *handle, VkSemaphore sem) { (void)handle; (void)sem; }

/* ------------------------------------------------------------------------------------------ */
/* lifecycle (called by gpu_vk_renderer.c / main.cpp)                                          */
/* ------------------------------------------------------------------------------------------ */
void vkbeetle_request(int on, int scale)
{
    s_requested = on ? 1 : 0;
    if (scale >= 1 && scale <= 16) s_scale = scale;
}
int vkbeetle_requested(void) { return s_requested; }
int vkbeetle_active(void) { return s_active; }
void vkbeetle_cancel(void) { s_requested = 0; s_active = 0; }

static void bt_clamp_scale(VkPhysicalDevice gpu, PFN_vkGetInstanceProcAddr gipa, VkInstance inst)
{
    PFN_vkGetPhysicalDeviceProperties gp =
        (PFN_vkGetPhysicalDeviceProperties)gipa(inst, "vkGetPhysicalDeviceProperties");
    PFN_vkGetPhysicalDeviceMemoryProperties gm =
        (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(inst, "vkGetPhysicalDeviceMemoryProperties");
    if (!gp || !gm) return;
    VkPhysicalDeviceProperties pr; gp(gpu, &pr);
    VkPhysicalDeviceMemoryProperties mp; gm(gpu, &mp);
    VkDeviceSize heap = 0;
    for (uint32_t i = 0; i < mp.memoryHeapCount; i++)
        if ((mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mp.memoryHeaps[i].size > heap)
            heap = mp.memoryHeaps[i].size;
    const int want = s_scale;
    /* ~16 B per scaled texel: RGBA8 VRAM + its mip chain, the read snapshot, depth. */
    while (s_scale > 1) {
        const VkDeviceSize need = (VkDeviceSize)16 * BT_VRAM_W * BT_VRAM_H * (VkDeviceSize)s_scale * s_scale;
        if ((uint32_t)(BT_VRAM_W * s_scale) <= pr.limits.maxImageDimension2D && (!heap || need <= heap / 2))
            break;
        s_scale = s_scale > 8 ? 8 : s_scale > 4 ? 4 : s_scale - 1;
    }
    if (s_scale != want) {
        char msg[160];
        snprintf(msg, sizeof msg, "GPU renderer (Beetle): %dx does not fit this graphics card (%u MB); using %dx",
                 want, (unsigned)(heap >> 20), s_scale);
        fprintf(stdout, "psxrecomp: vulkan-beetle: %s\n", msg);
        host_osd_push(msg, 8000);
    }
}

/* Let the library create the device on our instance / GPU / surface (negotiation v1). */
int vkbeetle_create_device(VkInstance inst, VkPhysicalDevice gpu, VkSurfaceKHR surface,
                           PFN_vkGetInstanceProcAddr gipa,
                           VkDevice *out_dev, VkQueue *out_queue, uint32_t *out_family)
{
    if (!s_requested) return 0;
    s_inst = inst; s_gpu = gpu; s_gipa = gipa;
    bt_clamp_scale(gpu, gipa, inst);
    {   /* Test switch: 1x without the native UV planes / line coverage (plain interpolation), the
         * library's own gate for them is psx_pgxp_mode != 0. Parity evidence for spec q1 / q2. */
        extern unsigned int psx_pgxp_mode;
        if (getenv("PSX_BEETLE_NO_NATIVE_PLANES")) psx_pgxp_mode = 1;
    }
    rhi_vulkan_set_environment(bt_env);
    rhi_vulkan_set_video_refresh(bt_video_refresh);
    rhi_vulkan_refresh_variables();
    if (!rhi_vulkan_open(false) || !s_neg || !s_neg->create_device) {
        fprintf(stdout, "psxrecomp: vulkan-beetle: HW-render handshake failed\n");
        return 0;
    }
    struct retro_vulkan_context ctx;
    memset(&ctx, 0, sizeof ctx);
    static const char *exts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    if (!s_neg->create_device(&ctx, inst, gpu, surface, gipa, exts, 1, NULL, 0, NULL) || !ctx.device) {
        fprintf(stdout, "psxrecomp: vulkan-beetle: device creation failed\n");
        return 0;
    }
    s_dev = ctx.device;
    s_queue = ctx.queue;
    s_qfam = ctx.queue_family_index;
    *out_dev = ctx.device;
    *out_queue = ctx.queue;
    *out_family = ctx.queue_family_index;
    fprintf(stdout, "psxrecomp: vulkan-beetle: device created by the library (queue family %u)\n",
            (unsigned)s_qfam);
    return 1;
}

static void bt_upload_all(void)
{
    if (s_vram) rhi_vulkan_load_image(0, 0, BT_VRAM_W, BT_VRAM_H, s_vram, false, false);
    s_dirty = 0;
}

/* After gpu_vk_renderer.c finished its own setup on the shared device. */
int vkbeetle_context_reset(void)
{
    if (!s_requested || !s_dev || !s_hw.context_reset) return 0;
    memset(&s_iface, 0, sizeof s_iface);
    s_iface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
    s_iface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
    s_iface.handle = &s_iface;
    s_iface.instance = s_inst;
    s_iface.gpu = s_gpu;
    s_iface.device = s_dev;
    s_iface.get_instance_proc_addr = s_gipa;
    s_iface.get_device_proc_addr = (PFN_vkGetDeviceProcAddr)s_gipa(s_inst, "vkGetDeviceProcAddr");
    s_iface.queue = s_queue;
    s_iface.queue_index = s_qfam;
    s_iface.set_image = bt_set_image;
    s_iface.get_sync_index = bt_get_sync_index;
    s_iface.get_sync_index_mask = bt_get_sync_index_mask;
    s_iface.set_command_buffers = bt_set_command_buffers;
    s_iface.wait_sync_index = bt_wait_sync_index;
    s_iface.lock_queue = bt_lock_queue;
    s_iface.unlock_queue = bt_unlock_queue;
    s_iface.set_signal_semaphore = bt_set_signal_semaphore;

    {   /* C205 item 2: the library's own on-disk pipeline cache (<dir>/Beetle PSX HW/vulkan_pipeline_cache_*.bin;
         * validated against the GPU + driver on load, debounced saves): no first-use compile hitches after the first
         * session. PSX_VK_CACHE=0 = off (the library's cache stays in memory, as before). */
        extern char retro_save_directory[4096];
        extern int host_c205_cache_dir(char *out, int cap);
        char dir[1024];
        if (host_c205_cache_dir(dir, (int)sizeof dir)) snprintf(retro_save_directory, 4096, "%s", dir);
        else retro_save_directory[0] = 0;
        fprintf(stdout, "psxrecomp: vulkan-beetle: pipeline cache %s\n", retro_save_directory[0] ? retro_save_directory : "in memory only");
    }
    s_hw.context_reset();
    if (!rhi_vulkan_context_ready()) {
        fprintf(stdout, "psxrecomp: vulkan-beetle: renderer init failed\n");
        return 0;
    }
    VkFenceCreateInfo fi = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    for (int i = 0; i < BT_SYNC_FRAMES; i++) {
        if (vkCreateFence(s_dev, &fi, NULL, &s_fence[i]) != VK_SUCCESS) return 0;
        s_fence_pending[i] = 0;
    }
    s_active = 1;
    /* Everything the facade did before the context existed: full VRAM, draw state. */
    rhi_vulkan_set_draw_offset(0, 0);      /* the facade's coordinates already carry the offset */
    if (s_tw_raw != 0xFFFFFFFFu)
        rhi_vulkan_set_tex_window(s_tw_raw & 0x1F, (s_tw_raw >> 5) & 0x1F,
                                  (s_tw_raw >> 10) & 0x1F, (s_tw_raw >> 15) & 0x1F);
    if (s_da[0] >= 0)
        rhi_vulkan_set_draw_area((uint16_t)s_da[0], (uint16_t)s_da[1], (uint16_t)s_da[2], (uint16_t)s_da[3]);
    rhi_vulkan_prepare_frame();
    s_in_frame = 1;
    bt_upload_all();
    fprintf(stdout, "psxrecomp: vulkan-beetle: renderer ready (internal scale %dx, clean-room shaders)\n",
            s_scale);
    host_osd_push("GPU renderer: Vulkan (Beetle)", 4000);
    return 1;
}

void vkbeetle_shutdown(void)
{
    if (!s_dev) return;
    if (vkDeviceWaitIdle) vkDeviceWaitIdle(s_dev);
    if (s_hw.context_destroy && s_active) s_hw.context_destroy();
    for (int i = 0; i < BT_SYNC_FRAMES; i++)
        if (s_fence[i]) { vkDestroyFence(s_dev, s_fence[i], NULL); s_fence[i] = VK_NULL_HANDLE; }
    s_active = 0;
    s_dev = VK_NULL_HANDLE;   /* the device itself is gpu_vk_renderer.c's to destroy */
}

/* ------------------------------------------------------------------------------------------ */
/* frame boundary + scanout                                                                    */
/* ------------------------------------------------------------------------------------------ */
static void bt_flush_dirty(void)
{
    if (!s_dirty || !s_active) return;
    rhi_vulkan_load_image((uint16_t)s_dx0, (uint16_t)s_dy0, (uint16_t)(s_dx1 - s_dx0 + 1),
                          (uint16_t)(s_dy1 - s_dy0 + 1), s_vram, false, false);
    s_dirty = 0;
}

static void bt_program_display(int x, int y, int w, int h)
{
    if (x == s_disp_x && y == s_disp_y && w == s_disp_w && h == s_disp_h) return;
    s_disp_x = x; s_disp_y = y; s_disp_w = w; s_disp_h = h;
    /* Width mode 640 = 4 GPU clocks per pixel: the range is exactly w pixels, and our crop
     * window (rhi_common_crop_window) is the range itself, so the scanout = VRAM (x, y, w, h). */
    const int is_480i = h > 288;
    const int is_pal = !is_480i && h > 240;
    const uint16_t hs = 0x260;
    rhi_vulkan_set_display_mode(false, is_pal, is_480i, 3 /* WIDTH_MODE_640 */);
    rhi_vulkan_set_vram_framebuffer_coords((uint32_t)x, (uint32_t)y);
    rhi_vulkan_set_horizontal_display_range(hs, (uint16_t)(hs + 4 * w));
    const uint16_t vs = 16;
    rhi_vulkan_set_vertical_display_range(vs, (uint16_t)(vs + (is_480i ? h / 2 : h)));
}

/* End the current frame (scanout of VRAM (x, y, w, h) when w > 0), start the next one.
 * Returns 1 with the scanout image when there is one to present. */
int vkbeetle_frame(int disp_x, int disp_y, int w, int h,
                   VkImage *img, VkImageLayout *layout, unsigned *iw, unsigned *ih)
{
    if (!s_active) return 0;
    GR_FENCE(C205_S_N);        /* C205 item 1: the worker finished the frame's queued draws (library: one thread at a time) */
    bt_flush_dirty();
    s_img = VK_NULL_HANDLE;
    s_img_valid = 0;
    if (w > 0 && h > 0) {
        bt_program_display(disp_x, disp_y, w, h);
        rhi_vulkan_toggle_display(false);   /* status 0 = display enabled */
    } else {
        rhi_vulkan_toggle_display(true);
    }
    rhi_vulkan_finalize_frame(NULL, 0, 0, 0);
    /* Mark this sync index's work done once the queue reaches here. */
    if (!s_fence_pending[s_sync]) {
        vkQueueSubmit(s_queue, 0, NULL, s_fence[s_sync]);
        s_fence_pending[s_sync] = 1;
    }
    s_sync = (s_sync + 1) % BT_SYNC_FRAMES;
    rhi_vulkan_prepare_frame();
    s_frames++;
    if (!s_img_valid || s_img == VK_NULL_HANDLE || w <= 0 || h <= 0) return 0;
    *img = s_img;
    *layout = s_img_layout;
    *iw = s_img_w;
    *ih = s_img_h;
    return 1;
}

/* C203 (user 05.11.: the Beetle variant showed the boot screens in black and white): the library emulates the PS1
 * CLUT cache (a 4/8bpp draw latches its CLUT; a later write over that row keeps the latched entries) and lets the
 * selection go only on GP0(01), which nothing forwarded. Driver's GT / Reflections screens upload each picture's
 * CLUT to the same row (320, 511) right after GP0(01): every screen was drawn with the first (grey) palette. */
static void bt_clear_cache_impl(void)
{
    if (!s_active) return;
    bt_flush_dirty();                      /* pixel writes queued before the command land first */
    rhi_vulkan_invalidate_clut_cache();
}
void vkbeetle_gp0_clear_cache(void)
{
    if (!s_active) return;
    gr_call(bt_clear_cache_impl);          /* C205 item 1: in stream order on the GPU worker when it is on */
}

void vkbeetle_restage_vram(void)
{
    GR_FENCE(C205_S_N);                    /* C205 item 1 */
    if (s_active) bt_upload_all();
}

int vkbeetle_scale(void) { return s_scale; }

/* Debug server "beetle_vram" (parity diagnostic): read Beetle's VRAM back (its resolve to the
 * native domain, centre sub-sample) and compare it word for word with the software VRAM, the
 * authority. At 1x the two rasterize the same stream, so a difference is a raster-rule mismatch
 * (UV exactness, line rule, edges). Optional PNGs: <prefix>_beetle.png, _sw.png, _diff.png. */
#include "png_write.h"
static void bt_png(const char *path, const uint16_t *v, const uint16_t *o)
{
    uint8_t *rgb = (uint8_t *)malloc((size_t)BT_VRAM_W * BT_VRAM_H * 3);
    if (!rgb) return;
    for (int i = 0; i < BT_VRAM_W * BT_VRAM_H; i++) {
        if (o) {   /* diff map: red = differs, dimmed software picture elsewhere */
            int d = (v[i] & 0x7FFF) != (o[i] & 0x7FFF);
            uint16_t c = o[i];
            rgb[i * 3 + 0] = d ? 255 : (uint8_t)(((c & 31) << 3) / 3);
            rgb[i * 3 + 1] = d ? 0 : (uint8_t)((((c >> 5) & 31) << 3) / 3);
            rgb[i * 3 + 2] = d ? 0 : (uint8_t)((((c >> 10) & 31) << 3) / 3);
        } else {
            uint16_t c = v[i];
            rgb[i * 3 + 0] = (uint8_t)((c & 31) << 3);
            rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 31) << 3);
            rgb[i * 3 + 2] = (uint8_t)(((c >> 10) & 31) << 3);
        }
    }
    FILE *f = fopen(path, "wb");
    if (f) { png_write_rgb(f, rgb, BT_VRAM_W, BT_VRAM_H); fclose(f); }
    free(rgb);
}
int vkbeetle_vram_compare(char *out, int cap, const char *png_prefix, int rx, int ry, int rw, int rh)
{
    static uint16_t buf[BT_VRAM_W * BT_VRAM_H];
    if (!s_active || !s_vram) return snprintf(out, cap, "\"error\":\"Beetle variant not active\"");
    GR_FENCE(C205_S_N);                    /* C205 item 1 */
    bt_flush_dirty();
    if (!rhi_vulkan_read_vram(0, 0, BT_VRAM_W, BT_VRAM_H, buf))
        return snprintf(out, cap, "\"error\":\"read_vram failed\"");
    if (rw <= 0 || rh <= 0) { rx = 0; ry = 0; rw = BT_VRAM_W; rh = BT_VRAM_H; }
    long n = 0, nmask = 0, d1 = 0, d3 = 0, dbig = 0;
    int x0 = BT_VRAM_W, y0 = BT_VRAM_H, x1 = -1, y1 = -1;
    for (int y = ry; y < ry + rh && y < BT_VRAM_H; y++)
        for (int x = rx; x < rx + rw && x < BT_VRAM_W; x++) {
            uint16_t a = buf[y * BT_VRAM_W + x], b = s_vram[y * BT_VRAM_W + x];
            if (a == b) continue;
            if ((a & 0x7FFF) == (b & 0x7FFF)) { nmask++; continue; }
            n++;
            int dm = 0;
            for (int c = 0; c < 3; c++) {
                int da = (a >> (5 * c)) & 31, db = (b >> (5 * c)) & 31, d = da > db ? da - db : db - da;
                if (d > dm) dm = d;
            }
            if (dm <= 1) d1++; else if (dm <= 3) d3++; else dbig++;
            if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
        }
    if (png_prefix && *png_prefix) {
        char p[600];
        snprintf(p, sizeof p, "%s_beetle.png", png_prefix); bt_png(p, buf, NULL);
        snprintf(p, sizeof p, "%s_sw.png", png_prefix); bt_png(p, s_vram, NULL);
        snprintf(p, sizeof p, "%s_diff.png", png_prefix); bt_png(p, buf, s_vram);
    }
    return snprintf(out, cap,
                    "\"scale\":%d,\"rect\":[%d,%d,%d,%d],\"pixels\":%d,\"diff\":%ld,\"mask_only\":%ld,"
                    "\"d_le1\":%ld,\"d_le3\":%ld,\"d_gt3\":%ld,\"bbox\":[%d,%d,%d,%d]",
                    s_scale, rx, ry, rw, rh, rw * rh, n, nmask, d1, d3, dbig, x0, y0, x1, y1);
}

/* ------------------------------------------------------------------------------------------ */
/* gr_* adapter (dual raster)                                                                  */
/* ------------------------------------------------------------------------------------------ */
static inline uint32_t c555_to_888(uint16_t c)
{
    /* PS1 5-bit channel -> byte, the same expansion the shaders use: e(c) = (c*255 + 15) / 31 */
    uint32_t r = ((c & 31u) * 255u + 15u) / 31u;
    uint32_t g = (((c >> 5) & 31u) * 255u + 15u) / 31u;
    uint32_t b = (((c >> 10) & 31u) * 255u + 15u) / 31u;
    return r | (g << 8) | (b << 16);
}
static inline int bt_blend(void) { return s_semi_en ? s_semi_mode : -1; }
static inline float bt_w(int i) { return (s_pq_valid && s_pq[i] > 0.0f) ? 1.0f / s_pq[i] : 1.0f; }
static inline float bt_px(int i, int v) { return s_pc_valid ? s_pc_x[i] : (float)v; }
static inline float bt_py(int i, int v) { return s_pc_valid ? s_pc_y[i] : (float)v; }
static inline void bt_consumed(void) { s_pc_valid = 0; s_pq_valid = 0; }
static inline int bt_live(void) { return s_active && s_in_frame; }

static void bt_init(uint16_t *vram)
{
    s_vram = vram;
    /* Our own Vulkan backend's init also arms the software rasterizer on this array. */
    extern const GpuRenderBackend *vk_backend_get_own(void);
    const GpuRenderBackend *own = vk_backend_get_own();
    if (own && own->init) own->init(vram);
    else sw_renderer_init(vram);
}
static void bt_set_scale(int scale) { if (scale >= 1 && scale <= 16 && !s_active) s_scale = scale; }
static int  bt_get_scale(void) { return s_scale; }
static void bt_set_texture_filter(int b) { s_texfilter = b ? 1 : 0; sw_set_texture_filter(b); }
static int  bt_texture_filter(void) { return s_texfilter; }
static void bt_set_semi_transparency(int e, int m)
{
    sw_set_semi_transparency(e, m);
    s_semi_en = e ? 1 : 0; s_semi_mode = m & 3;
}
static void bt_set_mask_bits(int s, int c)
{
    sw_set_mask_bits(s, c);
    s_mask_set = s ? 1 : 0; s_mask_check = c ? 1 : 0;
}
static void bt_set_texture_window(uint32_t raw)
{
    sw_set_texture_window(raw);
    raw &= 0xFFFFFu;
    if (raw == s_tw_raw) return;
    s_tw_raw = raw;
    if (s_active)
        rhi_vulkan_set_tex_window(raw & 0x1F, (raw >> 5) & 0x1F, (raw >> 10) & 0x1F, (raw >> 15) & 0x1F);
}
static void bt_set_color_modulation(int r, int g, int b, int raw)
{
    sw_set_color_modulation(r, g, b, raw);
    s_mod_r = r; s_mod_g = g; s_mod_b = b; s_mod_raw = raw ? 1 : 0;
}
static void bt_set_precise_triangle(int enabled, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                                    int32_t x2, int32_t y2)
{
    sw_set_precise_triangle(enabled, x0, y0, x1, y1, x2, y2);
    s_pc_valid = enabled ? 1 : 0;
    if (s_pc_valid) {
        s_pc_x[0] = (float)x0 / 65536.0f; s_pc_y[0] = (float)y0 / 65536.0f;
        s_pc_x[1] = (float)x1 / 65536.0f; s_pc_y[1] = (float)y1 / 65536.0f;
        s_pc_x[2] = (float)x2 / 65536.0f; s_pc_y[2] = (float)y2 / 65536.0f;
    }
}
static void bt_set_perspective_triangle(int enabled, float q0, float q1, float q2)
{
    sw_set_perspective_triangle(enabled, q0, q1, q2);
    s_pq_valid = (enabled && q0 > 0.0f && q1 > 0.0f && q2 > 0.0f) ? 1 : 0;
    s_pq[0] = q0; s_pq[1] = q1; s_pq[2] = q2;
}

static void bt_set_draw_area(int x1, int y1, int x2, int y2)
{
    sw_set_draw_area(x1, y1, x2, y2);
    if (x1 < 0) x1 = 0; if (y1 < 0) y1 = 0;
    if (x2 > BT_VRAM_W - 1) x2 = BT_VRAM_W - 1; if (y2 > BT_VRAM_H - 1) y2 = BT_VRAM_H - 1;
    if (x1 == s_da[0] && y1 == s_da[1] && x2 == s_da[2] && y2 == s_da[3]) return;
    s_da[0] = x1; s_da[1] = y1; s_da[2] = x2; s_da[3] = y2;
    if (s_active) rhi_vulkan_set_draw_area((uint16_t)x1, (uint16_t)y1, (uint16_t)x2, (uint16_t)y2);
}
static void bt_get_draw_area(int *x1, int *y1, int *x2, int *y2) { sw_get_draw_area(x1, y1, x2, y2); }
static void bt_set_draw_offset(int x, int y) { sw_set_draw_offset(x, y); /* coordinates arrive offset */ }

/* -- untextured -- */
static void bt_tri_untex(int x0, int y0, uint32_t c0, int x1, int y1, uint32_t c1, int x2, int y2, uint32_t c2)
{
    bt_flush_dirty();
    rhi_vulkan_push_triangle(bt_px(0, x0), bt_py(0, y0), 1.0f,
                             bt_px(1, x1), bt_py(1, y1), 1.0f,
                             bt_px(2, x2), bt_py(2, y2), 1.0f,
                             c0, c1, c2, NULL,
                             0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                             0, 0, false, bt_blend(), s_mask_check != 0, s_mask_set != 0);
}
static void bt_draw_flat_triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
{
    sw_draw_flat_triangle(x0, y0, x1, y1, x2, y2, c);
    if (bt_live()) { uint32_t k = c555_to_888(c); bt_tri_untex(x0, y0, k, x1, y1, k, x2, y2, k); }
    bt_consumed();
}
static void bt_draw_gouraud_triangle(int x0, int y0, uint16_t c0, int x1, int y1, uint16_t c1,
                                     int x2, int y2, uint16_t c2)
{
    sw_draw_gouraud_triangle(x0, y0, c0, x1, y1, c1, x2, y2, c2);
    if (bt_live()) bt_tri_untex(x0, y0, c555_to_888(c0), x1, y1, c555_to_888(c1), x2, y2, c555_to_888(c2));
    bt_consumed();
}
static void bt_draw_flat_rect(int x, int y, int w, int h, uint16_t c)
{
    sw_draw_flat_rect(x, y, w, h, c);
    if (!bt_live() || w <= 0 || h <= 0) return;
    bt_flush_dirty();
    uint32_t k = c555_to_888(c);
    rhi_vulkan_push_quad((float)x, (float)y, 1.0f, (float)(x + w), (float)y, 1.0f,
                         (float)x, (float)(y + h), 1.0f, (float)(x + w), (float)(y + h), 1.0f,
                         k, k, k, k, NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                         0, 0, false, bt_blend(), s_mask_check != 0, s_mask_set != 0, true, false);
}
static void bt_draw_line(int x0, int y0, int x1, int y1, uint16_t c)
{
    sw_draw_line(x0, y0, x1, y1, c);
    if (!bt_live()) return;
    bt_flush_dirty();
    uint32_t k = c555_to_888(c);
    rhi_vulkan_push_line((int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1, k, k, false, bt_blend(),
                         s_mask_check != 0, s_mask_set != 0);
}
static void bt_draw_shaded_line(int x0, int y0, uint16_t c0, int x1, int y1, uint16_t c1)
{
    sw_draw_shaded_line(x0, y0, c0, x1, y1, c1);
    if (!bt_live()) return;
    bt_flush_dirty();
    rhi_vulkan_push_line((int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1, c555_to_888(c0), c555_to_888(c1),
                         false, bt_blend(), s_mask_check != 0, s_mask_set != 0);
}

/* -- textured -- */
static void bt_texpage(uint16_t tp, uint16_t *bx, uint16_t *by, uint8_t *shift)
{
    int depth = (tp >> 7) & 3;
    *bx = (uint16_t)((tp & 0xF) * 64);
    *by = (uint16_t)(((tp >> 4) & 1) * 256);
    *shift = depth == 0 ? 2 : depth == 1 ? 1 : 0;   /* library: 0 = 15bpp, 1 = 8bpp, 2 = 4bpp */
}
static inline uint32_t bt_mod_color(void)
{
    return (uint32_t)(s_mod_r & 0xFF) | ((uint32_t)(s_mod_g & 0xFF) << 8) | ((uint32_t)(s_mod_b & 0xFF) << 16);
}
static void bt_tri_tex(const int *xs, const int *ys, const int *us_in, const int *vs_in,
                       const uint32_t *col, uint16_t cx, uint16_t cy, uint16_t tp, int raw)
{
    int us[3] = { us_in[0], us_in[1], us_in[2] }, vs[3] = { vs_in[0], vs_in[1], vs_in[2] };
    int lim[4];
    uint16_t bx, by; uint8_t shift;
    psx_uv_tri_limits(xs, ys, us, vs, lim);
    /* Scaled programs sample at sub-pixel centres: the shared mirrored-2D compensation.
     * The 1x programs latch at the pixel corner like the PS1 and need none. */
    if (s_scale > 1) psx_uv_tri_mirror_offset(xs, ys, us, vs);
    bt_texpage(tp, &bx, &by, &shift);
    bt_flush_dirty();
    rhi_vulkan_push_triangle(bt_px(0, xs[0]), bt_py(0, ys[0]), bt_w(0),
                             bt_px(1, xs[1]), bt_py(1, ys[1]), bt_w(1),
                             bt_px(2, xs[2]), bt_py(2, ys[2]), bt_w(2),
                             col[0], col[1], col[2], NULL,
                             (uint16_t)us[0], (uint16_t)vs[0], (uint16_t)us[1], (uint16_t)vs[1],
                             (uint16_t)us[2], (uint16_t)vs[2],
                             (uint16_t)lim[0], (uint16_t)lim[1], (uint16_t)lim[2], (uint16_t)lim[3],
                             bx, by, cx, cy, raw ? 1 : 2, shift, false, bt_blend(),
                             s_mask_check != 0, s_mask_set != 0);
}
static void bt_draw_textured_triangle(int x0, int y0, int u0, int v0, int x1, int y1, int u1, int v1,
                                      int x2, int y2, int u2, int v2, uint16_t cx, uint16_t cy, uint16_t tp)
{
    sw_draw_textured_triangle(x0, y0, u0, v0, x1, y1, u1, v1, x2, y2, u2, v2, cx, cy, tp);
    if (bt_live()) {
        int xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 }, us[3] = { u0, u1, u2 }, vs[3] = { v0, v1, v2 };
        uint32_t m = bt_mod_color(), col[3] = { m, m, m };
        bt_tri_tex(xs, ys, us, vs, col, cx, cy, tp, s_mod_raw);
    }
    bt_consumed();
}
static void bt_draw_shaded_textured_triangle(int x0, int y0, int u0, int v0, uint32_t c0,
                                             int x1, int y1, int u1, int v1, uint32_t c1,
                                             int x2, int y2, int u2, int v2, uint32_t c2,
                                             uint16_t cx, uint16_t cy, uint16_t tp, int raw)
{
    sw_draw_shaded_textured_triangle(x0, y0, u0, v0, c0, x1, y1, u1, v1, c1, x2, y2, u2, v2, c2, cx, cy, tp, raw);
    if (bt_live()) {
        int xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 }, us[3] = { u0, u1, u2 }, vs[3] = { v0, v1, v2 };
        uint32_t col[3] = { c0 & 0xFFFFFFu, c1 & 0xFFFFFFu, c2 & 0xFFFFFFu };
        bt_tri_tex(xs, ys, us, vs, col, cx, cy, tp, raw);
    }
    bt_consumed();
}
static void bt_rect_tex(int x, int y, int w, int h, int u0, int v0, int u1, int v1,
                        uint16_t cx, uint16_t cy, uint16_t tp)
{
    int lim[4];
    uint16_t bx, by; uint8_t shift;
    if (w <= 0 || h <= 0) return;
    psx_uv_rect_limits(u0, v0, u1, v1, lim);
    if (s_scale > 1) psx_uv_rect_mirror_offset(&u0, &v0, &u1, &v1);
    bt_texpage(tp, &bx, &by, &shift);
    bt_flush_dirty();
    uint32_t m = bt_mod_color();
    rhi_vulkan_push_quad((float)x, (float)y, 1.0f, (float)(x + w), (float)y, 1.0f,
                         (float)x, (float)(y + h), 1.0f, (float)(x + w), (float)(y + h), 1.0f,
                         m, m, m, m, NULL,
                         (uint16_t)u0, (uint16_t)v0, (uint16_t)u1, (uint16_t)v0,
                         (uint16_t)u0, (uint16_t)v1, (uint16_t)u1, (uint16_t)v1,
                         (uint16_t)lim[0], (uint16_t)lim[1], (uint16_t)lim[2], (uint16_t)lim[3],
                         bx, by, cx, cy, s_mod_raw ? 1 : 2, shift, false, bt_blend(),
                         s_mask_check != 0, s_mask_set != 0, true, false);
}
static void bt_draw_textured_rect(int x, int y, int w, int h, int u, int v, uint16_t cx, uint16_t cy, uint16_t tp)
{
    sw_draw_textured_rect(x, y, w, h, u, v, cx, cy, tp);
    if (bt_live()) bt_rect_tex(x, y, w, h, u, v, u + w, v + h, cx, cy, tp);
}
static void bt_draw_textured_rect_scaled(int x, int y, int w, int h, int u0, int v0, int u1, int v1,
                                         uint16_t cx, uint16_t cy, uint16_t tp)
{
    sw_draw_textured_rect_scaled(x, y, w, h, u0, v0, u1, v1, cx, cy, tp);
    if (bt_live()) bt_rect_tex(x, y, w, h, u0, v0, u1, v1, cx, cy, tp);
}

/* -- VRAM ops -- */
static void bt_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    sw_fill_rect(x, y, w, h, color);
    if (!bt_live() || w <= 0 || h <= 0) return;
    bt_flush_dirty();
    /* 0x00BBGGRR, low three bits dropped (the library re-expands per its colour mode) */
    uint32_t k = ((uint32_t)(color & 31u) << 3) | ((uint32_t)((color >> 5) & 31u) << 11) |
                 ((uint32_t)((color >> 10) & 31u) << 19);
    if (w > BT_VRAM_W) w = BT_VRAM_W;
    if (h > BT_VRAM_H) h = BT_VRAM_H;
    x &= BT_VRAM_W - 1; y &= BT_VRAM_H - 1;
    /* split at the VRAM edges (the fill wraps, like the software path) */
    int wa = x + w > BT_VRAM_W ? BT_VRAM_W - x : w, ha = y + h > BT_VRAM_H ? BT_VRAM_H - y : h;
    rhi_vulkan_fill_rect(k, (uint16_t)x, (uint16_t)y, (uint16_t)wa, (uint16_t)ha);
    if (wa < w) rhi_vulkan_fill_rect(k, 0, (uint16_t)y, (uint16_t)(w - wa), (uint16_t)ha);
    if (ha < h) rhi_vulkan_fill_rect(k, (uint16_t)x, 0, (uint16_t)wa, (uint16_t)(h - ha));
    if (wa < w && ha < h) rhi_vulkan_fill_rect(k, 0, 0, (uint16_t)(w - wa), (uint16_t)(h - ha));
}
static void bt_copy_rect(int sx, int sy, int dx, int dy, int w, int h)
{
    sw_copy_rect(sx, sy, dx, dy, w, h);
    if (!bt_live() || w <= 0 || h <= 0) return;
    bt_flush_dirty();
    if (w > BT_VRAM_W) w = BT_VRAM_W;
    if (h > BT_VRAM_H) h = BT_VRAM_H;
    rhi_vulkan_copy_rect((uint16_t)(sx & (BT_VRAM_W - 1)), (uint16_t)(sy & (BT_VRAM_H - 1)),
                         (uint16_t)(dx & (BT_VRAM_W - 1)), (uint16_t)(dy & (BT_VRAM_H - 1)),
                         (uint16_t)w, (uint16_t)h, s_mask_check != 0, s_mask_set != 0);
}
static void bt_vram_write(int x, int y, uint16_t pixel)
{
    sw_vram_write(x, y, pixel);
    if (!s_active) return;
    x &= BT_VRAM_W - 1; y &= BT_VRAM_H - 1;
    if (!s_dirty) { s_dx0 = s_dx1 = x; s_dy0 = s_dy1 = y; s_dirty = 1; return; }
    if (x < s_dx0) s_dx0 = x; if (x > s_dx1) s_dx1 = x;
    if (y < s_dy0) s_dy0 = y; if (y > s_dy1) s_dy1 = y;
}
static uint16_t bt_vram_read(int x, int y) { return sw_vram_read(x, y); }
static void bt_vram_transfer_in(int x, int y, int w, int h, const uint16_t *data)
{
    sw_vram_transfer_in(x, y, w, h, data);
    if (!s_active || w <= 0 || h <= 0) return;
    bt_flush_dirty();
    if (w > BT_VRAM_W) w = BT_VRAM_W;
    if (h > BT_VRAM_H) h = BT_VRAM_H;
    /* The software path applied it (mask rules included): upload what VRAM now holds. */
    rhi_vulkan_load_image((uint16_t)(x & (BT_VRAM_W - 1)), (uint16_t)(y & (BT_VRAM_H - 1)),
                          (uint16_t)w, (uint16_t)h, s_vram, false, false);
}
static void bt_vram_transfer_out(int x, int y, int w, int h, uint16_t *data) { sw_vram_transfer_out(x, y, w, h, data); }
static int bt_render_display(uint32_t *o, int p, int dx, int dy, int dw, int dh)
{ return sw_render_display(o, p, dx, dy, dw, dh); }
static int bt_render_display_hires(uint32_t *o, int p, int dx, int dy, int dw, int dh)
{ return sw_render_display(o, p, dx, dy, dw, dh); }

static const GpuRenderBackend BT_BACKEND = {
    .name                          = "vulkan-beetle",
    .init                          = bt_init,
    .set_scale                     = bt_set_scale,
    .scale                         = bt_get_scale,
    .set_texture_filter            = bt_set_texture_filter,
    .texture_filter                = bt_texture_filter,
    .set_semi_transparency         = bt_set_semi_transparency,
    .set_mask_bits                 = bt_set_mask_bits,
    .set_texture_window            = bt_set_texture_window,
    .set_color_modulation          = bt_set_color_modulation,
    .set_precise_triangle          = bt_set_precise_triangle,
    .set_perspective_triangle      = bt_set_perspective_triangle,
    .fill_rect                     = bt_fill_rect,
    .copy_rect                     = bt_copy_rect,
    .draw_flat_triangle            = bt_draw_flat_triangle,
    .draw_gouraud_triangle         = bt_draw_gouraud_triangle,
    .draw_textured_triangle        = bt_draw_textured_triangle,
    .draw_shaded_textured_triangle = bt_draw_shaded_textured_triangle,
    .draw_flat_rect                = bt_draw_flat_rect,
    .draw_textured_rect            = bt_draw_textured_rect,
    .draw_textured_rect_scaled     = bt_draw_textured_rect_scaled,
    .draw_line                     = bt_draw_line,
    .draw_shaded_line              = bt_draw_shaded_line,
    .render_display                = bt_render_display,
    .render_display_hires          = bt_render_display_hires,
    .vram_write                    = bt_vram_write,
    .vram_read                     = bt_vram_read,
    .vram_transfer_in              = bt_vram_transfer_in,
    .vram_transfer_out             = bt_vram_transfer_out,
    .set_draw_area                 = bt_set_draw_area,
    .get_draw_area                 = bt_get_draw_area,
    .set_draw_offset               = bt_set_draw_offset,
    /* no native-wide compositor: the facade keeps the canonical present */
};

const GpuRenderBackend *vkbeetle_backend_get(void) { return &BT_BACKEND; }

#endif /* PSX_HAVE_VULKAN && PSX_HAVE_VK_BEETLE */
