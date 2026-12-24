/*
 * driver_personal C198 S1: framework-owned "GPU renderer (enhanced)" Mods option.
 *
 * Package psx.enhancement.gpu-renderer (mods/builtin/packages), default OFF. When enabled, its
 * activation plugin records the chosen settings here; main.cpp applies them AFTER settings.toml and
 * the launcher (so they win over the launcher's video settings) and BEFORE the backend / window are
 * created:
 *   - renderer: our Vulkan backend (gpu_vk_renderer.c); when no Vulkan device is usable the
 *     launcher's OpenGL path is used instead (scale capped at OpenGL's 4x);
 *   - internal scale 1x..16x, capped by the device's largest image and by its GPU memory
 *     (about 6 MB x scale^2 of render targets; a too-large choice is lowered and announced);
 *   - PGXP (sub-pixel vertices + perspective-correct textures) on/off;
 *   - variant (C198 Beetle): "ours" (gpu_vk_renderer.c, default) or "beetle" (the vendored MIT
 *     rhi_lib_vulkan.c with clean-room shaders, gpu_vk_beetle.c); falls back to ours if it
 *     cannot start.
 * With the option off nothing here runs and every video setting behaves exactly as before.
 * Host-only (M8): the PS1 path is untouched.
 */
#include "mod_plugins.h"

#include <stdlib.h>
#include <string.h>

#define PKG_GPU "psx.enhancement.gpu-renderer"
#define FEAT_GPU "gpu-renderer"

int g_mod_gpu_active = 0;   /* 1 = the Mods option is enabled */
int g_mod_gpu_scale = 2;    /* requested internal scale (1..16) */
int g_mod_gpu_pgxp = 0;     /* 1 = PGXP geometry + perspective texturing */
int g_mod_gpu_variant = 0;  /* 0 = Vulkan (ours), 1 = Vulkan (Beetle) */

static void builtin_gpu_activate(void) {
    char text[32] = "";
    g_mod_gpu_active = 1;
    if (psx_mod_option_value(PKG_GPU, FEAT_GPU, "scale", text, sizeof text)) {
        int s = atoi(text);
        if (s >= 1 && s <= 16) g_mod_gpu_scale = s;
    }
    text[0] = 0;
    g_mod_gpu_pgxp = psx_mod_option_value(PKG_GPU, FEAT_GPU, "pgxp", text, sizeof text) &&
                     strcmp(text, "true") == 0;
    text[0] = 0;
    g_mod_gpu_variant = psx_mod_option_value(PKG_GPU, FEAT_GPU, "variant", text, sizeof text) &&
                        strcmp(text, "beetle") == 0;
}

PSX_MOD_CONSTRUCTOR(psx_register_builtin_gpu_plugin) {
    (void)psx_mod_register_activation_plugin("psx.gpu-renderer", builtin_gpu_activate);
}
