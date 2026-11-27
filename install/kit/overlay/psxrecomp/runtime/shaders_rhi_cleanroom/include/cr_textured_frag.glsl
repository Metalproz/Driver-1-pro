// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
//
// cr_textured_frag.glsl: shared body of textured.frag, textured.unscaled.frag, feedback.frag, feedback.unscaled.frag.
// Spec refs: 3.4 (bindings), 3.5 (outputs), 3.7 (texel addressing, CLUT, modulation, TransMode), 3.8 (UV planes),
//            3.9 (feedback), 5.1 (dither), 6.1 (native word).
//
// Define before including:
//   CR_TEX_NATIVE  1 = binding 0 is native VRAM (R32_UINT, usampler2D) -> "unscaled" programs
//                  0 = binding 0 is the scaled image (RGBA8, sampler2D)   -> "scaled" programs
//   CR_FEEDBACK    1 = programmable blending through the input attachment (set 0 binding 3), blending off
#include "cr_common.glsl"

layout(constant_id = 0)  const int TRANS_MODE = TRANS_OPAQUE;
layout(constant_id = 3)  const int SCALING = 1;
layout(constant_id = 4)  const int SHIFT = 0;           // 0 = 15bpp direct, 1 = 8bpp CLUT, 2 = 4bpp CLUT
layout(constant_id = 11) const int DITHER_MODE = DITHER_OFF;
#if CR_FEEDBACK
layout(constant_id = 2)  const int BLEND_MODE = BLEND_ADD;
layout(constant_id = 7)  const int MASK_TEST = 0;
layout(input_attachment_index = 0, set = 0, binding = 3) uniform subpassInput u_fb;
#endif

#if CR_TEX_NATIVE
layout(set = 0, binding = 0) uniform usampler2D u_vram;   // native VRAM, NearestClamp
#else
layout(set = 0, binding = 0) uniform sampler2D u_vram;    // scaled read view (RGBA8, A = mask), NearestClamp
#endif
layout(set = 0, binding = 5) uniform usampler2D u_palette; // 256x1 palette cache, native word format

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 2) flat in uvec4 v_window;
layout(location = 3) flat in ivec4 v_tex;    // pal_x, pal_y, base_x, base_y
layout(location = 4) flat in uvec2 v_flags;  // params16, force mask
layout(location = 5) flat in ivec4 v_plane;  // du/dx, du/dy, dv/dx, dv/dy (20.12 fixed)
layout(location = 6) flat in ivec4 v_anchor; // X0, Y0, u0, v0

layout(location = 0) out vec4 o_color;

// Interpolated UVs that should land exactly on an integer can come out a hair below it; bias the floor slightly.
// 1/1024 texel is far below one sub-texel step at the maximum scale (1/16). Author's choice.
const float UV_EPS = 1.0 / 1024.0;

struct Texel
{
    uint  word;  // PS1 halfword of the final texel (direct texel or CLUT entry)
    uvec3 rgb8;  // its 8-bit colour
};

#if CR_TEX_NATIVE
uint vram_word(ivec2 c)
{
    return texelFetch(u_vram, ivec2(c.x & (FB_WIDTH - 1), c.y & (FB_HEIGHT - 1)), 0).r;
}

Texel native_texel(uint w)
{
    Texel t;
    t.word = w & W_HALFWORD;
    t.rgb8 = cr_word_rgb8(w, true);
    return t;
}
#else
vec4 vram_sample(ivec2 c, ivec2 sub)
{
    int s = max(SCALING, 1);
    ivec2 base = ivec2(c.x & (FB_WIDTH - 1), c.y & (FB_HEIGHT - 1)) * s;
    return texelFetch(u_vram, base + clamp(sub, ivec2(0), ivec2(s - 1)), 0);
}

Texel scaled_texel(vec4 smp)
{
    Texel t;
    t.word = cr_scaled_to_halfword(smp);
    t.rgb8 = cr_unorm_to_u8(smp.rgb);
    return t;
}
#endif

Texel palette_cache_texel(uint index)
{
    uint w = texelFetch(u_palette, ivec2(int(index), 0), 0).r;
    Texel t;
    t.word = w & W_HALFWORD;
    t.rgb8 = cr_word_rgb8(w, true);
    return t;
}

// Integer texel coordinate inside the 256x256 page, before the texture window (spec 3.7 step 1, 3.8).
ivec2 page_uv(uint params)
{
    ivec2 uv;
    if ((params & P_NATIVE_UV) != 0u)
    {
        // value = (V0 << 12) + d/dx * (Px - X0) + d/dy * (Py - Y0), 32-bit wrapping, texel = value >> 12 (arithmetic)
        ivec2 dp = ivec2(gl_FragCoord.xy) - v_anchor.xy;
        uint vu = (uint(v_anchor.z) << 12) + uint(v_plane.x) * uint(dp.x) + uint(v_plane.y) * uint(dp.y);
        uint vv = (uint(v_anchor.w) << 12) + uint(v_plane.z) * uint(dp.x) + uint(v_plane.w) * uint(dp.y);
        uv = ivec2(int(vu) >> 12, int(vv) >> 12);
    }
    else
    {
        uv = ivec2(floor(v_uv + vec2(UV_EPS)));
    }
    return uv & 0xFF;
}

Texel fetch_texel(uint params)
{
    ivec2 uv = page_uv(params);
    // Texture window in AND/OR form (spec 3.7 step 2).
    uv = (uv & ivec2(v_window.xy)) | ivec2(v_window.zw);
    ivec2 base = v_tex.zw;
    ivec2 pal = v_tex.xy;
    bool use_cache = (params & P_PALETTE_CACHE) != 0u;

#if CR_TEX_NATIVE
    if (SHIFT == 0)
        return native_texel(vram_word(base + uv));

    uint w = vram_word(base + ivec2(uv.x >> SHIFT, uv.y));
    uint index = SHIFT == 1 ? (w >> ((uv.x & 1) * 8)) & 0xFFu
                            : (w >> ((uv.x & 3) * 4)) & 0xFu;
    if (use_cache)
        return palette_cache_texel(index);
    return native_texel(vram_word(pal + ivec2(int(index), 0)));
#else
    int s = max(SCALING, 1);
    ivec2 centre = ivec2(s / 2);
    if (SHIFT == 0)
    {
        // Rendered 15bpp texture: read the high-resolution sub-texel (spec 3.7 "Scaled-domain reading").
        ivec2 sub = ivec2(floor(fract(v_uv + vec2(UV_EPS)) * float(s)));
        return scaled_texel(vram_sample(base + uv, sub));
    }

    // Only the CLUT was rendered: index word from the scaled image (exact, e(c) >> 3 == c), CLUT colour at full
    // 8-bit precision from its centre sub-sample.
    uint w = cr_scaled_to_halfword(vram_sample(base + ivec2(uv.x >> SHIFT, uv.y), centre));
    uint index = SHIFT == 1 ? (w >> ((uv.x & 1) * 8)) & 0xFFu
                            : (w >> ((uv.x & 3) * 4)) & 0xFu;
    if (use_cache)
        return palette_cache_texel(index);
    return scaled_texel(vram_sample(pal + ivec2(int(index), 0), centre));
#endif
}

void main()
{
    uint params = v_flags.x;
    ivec2 frag_px = ivec2(gl_FragCoord.xy);

#if CR_FEEDBACK
    vec4 dst = subpassLoad(u_fb);
    if (MASK_TEST != 0 && dst.a >= 0.5)
        discard; // PS1 "check mask"
#endif

    Texel t = fetch_texel(params);

    // Texel 0x0000 is always fully transparent (spec 3.7 step 4).
    if (t.word == 0u)
        discard;
    bool stp = (t.word & W_MASK_BIT) != 0u;

    // TransMode (spec 3.7 step 8). The feedback programs draw both halves: STP = 0 opaque, STP = 1 blended.
    if (TRANS_MODE == TRANS_SEMI_OPAQUE && stp)
        discard;
#if !CR_FEEDBACK
    if (TRANS_MODE == TRANS_SEMI && !stp)
        discard;
#endif

    // Modulation (spec 3.7 step 6). Vertex byte 128 is neutral.
    uvec3 c8;
    if ((params & P_RAW) != 0u)
    {
        c8 = t.rgb8;
    }
    else
    {
        uvec3 v8 = cr_unorm_to_u8(v_color.rgb);
        if ((params & P_FIXED_MOD) != 0u)
            c8 = cr_expand5v(min((t.rgb8 >> 3) * v8 >> 7, uvec3(31u))); // RGB5 fixed point, like the hardware
        else
            c8 = min(t.rgb8 * v8 >> 7, uvec3(255u));
    }
    vec3 c = cr_u8_to_unorm(c8);

    if (DITHER_MODE != DITHER_OFF && (params & P_DITHER) != 0u)
        c = cr_dither(c, DITHER_MODE == DITHER_NATIVE ? frag_px / max(SCALING, 1) : frag_px);

#if CR_FEEDBACK
    if (stp && TRANS_MODE == TRANS_SEMI)
        c = cr_blend(dst.rgb, c, BLEND_MODE);
#endif

    // Mask bit to store = STP OR force-mask (spec 3.7 step 7).
    o_color = vec4(c, (stp || v_flags.y != 0u) ? 1.0 : 0.0);
}
