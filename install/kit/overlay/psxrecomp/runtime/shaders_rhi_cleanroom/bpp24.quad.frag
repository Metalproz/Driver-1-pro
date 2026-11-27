// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// bpp24.quad.frag: program `bpp24_quad_blitter` - 24-bit display (GP1(08h) bit 4), used by MDEC FMV (spec 2.2,
// open question 8). P2 in the spec; written early because FMV needs it.
// Binding 0 = native VRAM (R32_UINT) with NearestWrap. Push = SdrQuadPush (same 24 B block as scaled.quad.frag).
// Display rect: x/y in VRAM halfwords, width in 24-bit display pixels (the C side reads (w*3+1)/2 halfwords).
// Output pixel px reads bytes 3*px .. 3*px+2 starting at halfword rect.x (low byte first), order R, G, B
// (psx-spx "24bit display"), wrapping at 1024 halfwords. Only the low 16 bits of each word are used.
#include "cr_common.glsl"

layout(set = 0, binding = 0) uniform usampler2D u_vram;

layout(push_constant, std430) uniform SdrQuadPush
{
    vec2 offset;
    vec2 range;
    int  sdr_eotf;
    int  src_primaries;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

uint halfword_at(int x, int y)
{
    return texelFetch(u_vram, ivec2(x & (FB_WIDTH - 1), y & (FB_HEIGHT - 1)), 0).r & W_HALFWORD;
}

void main()
{
    vec2 pos = v_uv * vec2(float(FB_WIDTH), float(FB_HEIGHT));
    int x0 = int(round(pc.offset.x * float(FB_WIDTH)));
    int px = int(floor(pos.x - float(x0)));
    int y  = int(floor(pos.y));

    int byte_addr = 2 * x0 + 3 * px;
    int hw = byte_addr >> 1;
    uint h0 = halfword_at(hw, y);
    uint h1 = halfword_at(hw + 1, y);
    uvec3 rgb;
    if ((byte_addr & 1) == 0)
        rgb = uvec3(h0 & 0xFFu, h0 >> 8, h1 & 0xFFu);
    else
        rgb = uvec3(h0 >> 8, h1 & 0xFFu, h1 >> 8);
    o_color = vec4(cr_u8_to_unorm(rgb), 1.0);
}
