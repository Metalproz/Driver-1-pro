#ifndef PSX_GPU_VK_BEETLE_H
#define PSX_GPU_VK_BEETLE_H

/* gpu_vk_beetle.c - 'Vulkan (Beetle)' variant of the 'GPU renderer (enhanced)' Mods option
 * (driver_personal C198). Only built with PSX_HAVE_VK_BEETLE (the Vulkan SDK + the clean-room
 * shaders); gpu_vk_renderer.c owns the device / swapchain and calls in here. */

#ifdef __cplusplus
extern "C" {
#endif

/* main.cpp, before gr_set_backend: ask for the Beetle variant at this internal scale. */
void vkbeetle_request(int on, int scale);
int  vkbeetle_requested(void);
/* 1 once the library made the device and its renderer came up. */
int  vkbeetle_active(void);
/* gpu.c, GP0(01) 'clear cache' (C203): the library's retained CLUT selection is let go, so the next 4/8bpp draw
 * reads its palette from VRAM again (the boot screens upload a new CLUT to the same row after GP0(01)). */
void vkbeetle_gp0_clear_cache(void);

#if defined(PSX_HAVE_VULKAN) && defined(VK_VERSION_1_0)
struct GpuRenderBackend;
void vkbeetle_cancel(void);
int  vkbeetle_create_device(VkInstance inst, VkPhysicalDevice gpu, VkSurfaceKHR surface,
                            PFN_vkGetInstanceProcAddr gipa,
                            VkDevice *out_dev, VkQueue *out_queue, uint32_t *out_family);
int  vkbeetle_context_reset(void);
void vkbeetle_shutdown(void);
int  vkbeetle_frame(int disp_x, int disp_y, int w, int h,
                    VkImage *img, VkImageLayout *layout, unsigned *iw, unsigned *ih);
void vkbeetle_restage_vram(void);
int  vkbeetle_scale(void);
const struct GpuRenderBackend *vkbeetle_backend_get(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* PSX_GPU_VK_BEETLE_H */
