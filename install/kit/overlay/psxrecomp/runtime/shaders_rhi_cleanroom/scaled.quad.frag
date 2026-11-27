// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// scaled.quad.frag: program `scaled_quad_blitter` - normal 15-bit scanout and show_vram (spec 2.2, 3.10).
// Binding 0 = scaled_views[0] (RGBA8) with NearestWrap (wrap = PS1 display wrap-around).
// Push `SdrQuadPush` (24 B): offset @0, range @8, int sdr_eotf @16, int src_primaries @20.
// Spec ids: 0 ColorMode (32BPP in P1; 16BPP / 3 = 16bpp canonical -> RGB5 reduction), 1 HdrLinearOut (SDR: unused).
// SDR colour management (sdr_eotf / src_primaries) is open question 4: passthrough here.
#include "cr_common.glsl"

layout(constant_id = 0) const int COLOR_MODE = PSX_INTERNAL_COLOR_32BPP;

layout(set = 0, binding = 0) uniform sampler2D u_scaled;

layout(push_constant, std430) uniform SdrQuadPush
{
    vec2 offset;
    vec2 range;
    int  sdr_eotf;
    int  src_primaries;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

void main()
{
    vec3 c = textureLod(u_scaled, v_uv, 0.0).rgb;
    if (COLOR_MODE == PSX_INTERNAL_COLOR_16BPP || COLOR_MODE == DISPLAY_COLOR_16BPP_CANONICAL)
    {
        // 16-bit internal colour: display what a 15-bit framebuffer holds (truncate to RGB5, re-expand with e()).
        c = cr_u8_to_unorm(cr_expand5v(cr_unorm_to_u8(c) >> 3));
    }
    o_color = vec4(c, 1.0);
}
