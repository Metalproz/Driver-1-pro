// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
//
// cr_common.glsl: constants and helpers shared by every clean-room module.
// Spec refs: 3.2 (params bits), 3.1 (spec-constant enums), 3.7 step 5 (e()), 6.1 (native word), 6.2 (enums).
#ifndef CR_COMMON_GLSL
#define CR_COMMON_GLSL

#define FB_WIDTH  1024
#define FB_HEIGHT 512

// ---- params lane bits (spec 3.2) -------------------------------------------------------------------------------
#define P_SHIFT_MASK    0x0003u
#define P_NATIVE_COLOR  0x0004u  // colour planes (native colour only, not reachable at 32bpp)
#define P_NATIVE_UV     0x0008u  // packed XY + UV plane words
#define P_NATIVE_LINE   0x0010u  // exact DDA line coverage
#define P_FIXED_MOD     0x0800u  // modulate in RGB5 fixed point
#define P_PALETTE_CACHE 0x1000u  // CLUT from binding 5
#define P_RAW           0x2000u  // raw texture, no modulation
#define P_DITHER        0x8000u  // GP0 DTD bit for this primitive
#define P_NATIVE_ANY    (P_NATIVE_COLOR | P_NATIVE_UV | P_NATIVE_LINE)

// ---- spec-constant enums (spec 3.1, 6.2) ------------------------------------------------------------------------
#define TRANS_OPAQUE      0
#define TRANS_SEMI        1
#define TRANS_SEMI_OPAQUE 2

#define BLEND_ADD         0
#define BLEND_AVG         1
#define BLEND_SUB         2
#define BLEND_ADD_QUARTER 3

#define DITHER_NATIVE   0
#define DITHER_UPSCALED 1
#define DITHER_OFF      2

#define PSX_INTERNAL_COLOR_16BPP 0
#define PSX_INTERNAL_COLOR_32BPP 1
#define DISPLAY_COLOR_16BPP_CANONICAL 3

// ---- native VRAM word, our convention (spec 6.1) ---------------------------------------------------------------
//  bits 0-15  PS1 halfword (R5 0-4, G5 5-9, B5 10-14, mask 15)
//  bits 16-24 low 3 bits of the 8-bit R (16-18), G (19-21), B (22-24) that produced the word
//  bit  25    cached-colour valid
#define W_HALFWORD     0xFFFFu
#define W_MASK_BIT     0x8000u
#define W_CACHED_VALID (1u << 25)

// PS1 5-bit -> 8-bit expansion e(c) = (c*255 + 15) / 31 (spec 3.7 step 5). e(c) >> 3 == c for all c in 0..31.
uint cr_expand5(uint c)
{
    return (c * 255u + 15u) / 31u;
}

uvec3 cr_expand5v(uvec3 c)
{
    return (c * 255u + 15u) / 31u;
}

uvec3 cr_word_rgb5(uint w)
{
    return uvec3(w & 31u, (w >> 5) & 31u, (w >> 10) & 31u);
}

// 8-bit colour of a native word: cached bytes when valid, else e(c5) (expanded) or c5 << 3.
uvec3 cr_word_rgb8(uint w, bool expanded)
{
    uvec3 c5 = cr_word_rgb5(w);
    if ((w & W_CACHED_VALID) != 0u)
    {
        uvec3 lo = uvec3((w >> 16) & 7u, (w >> 19) & 7u, (w >> 22) & 7u);
        return (c5 << 3) | lo;
    }
    return expanded ? cr_expand5v(c5) : (c5 << 3);
}

// 8-bit colour + mask -> native word. keep_cache stores the low 3 bits and the valid flag.
uint cr_rgb8_to_word(uvec3 c8, bool mask, bool keep_cache)
{
    uvec3 c5 = c8 >> 3;
    uint w = c5.r | (c5.g << 5) | (c5.b << 10) | (mask ? W_MASK_BIT : 0u);
    if (keep_cache)
    {
        uvec3 lo = c8 & 7u;
        w |= (lo.r << 16) | (lo.g << 19) | (lo.b << 22) | W_CACHED_VALID;
    }
    return w;
}

uvec3 cr_unorm_to_u8(vec3 c)
{
    return uvec3(clamp(round(c * 255.0), 0.0, 255.0));
}

vec3 cr_u8_to_unorm(uvec3 c)
{
    return vec3(c) * (1.0 / 255.0);
}

// Scaled-domain RGBA (A = mask bit) -> reconstructed PS1 halfword (spec 3.7 "Scaled-domain reading").
uint cr_scaled_to_halfword(vec4 s)
{
    return cr_rgb8_to_word(cr_unorm_to_u8(s.rgb), s.a >= 0.5, false);
}

// Packed int16 pair (low = x, high = y), sign-extended.
ivec2 cr_unpack_xy(uint w)
{
    return ivec2(int(w << 16) >> 16, int(w) >> 16);
}

// ---- PS1 dithering (spec 5.1, psx-spx 4x4 matrix) -------------------------------------------------------------
const int CR_DITHER[16] = int[16](
    -4,  0, -3,  1,
     2, -2,  3, -1,
    -3,  1, -4,  0,
     3, -1,  2, -2);

// Adds the matrix value to each 8-bit channel, clamps, truncates to RGB5 and re-expands with e().
vec3 cr_dither(vec3 c, ivec2 p)
{
    int d = CR_DITHER[(p.y & 3) * 4 + (p.x & 3)];
    ivec3 c8 = clamp(ivec3(round(clamp(c, 0.0, 1.0) * 255.0)) + d, ivec3(0), ivec3(255));
    return cr_u8_to_unorm(cr_expand5v(uvec3(c8) >> 3));
}

// ---- PS1 semi-transparency on 0..1 values (spec 3.9 step 3) ---------------------------------------------------
vec3 cr_blend(vec3 d, vec3 s, int mode)
{
    if (mode == BLEND_AVG)
        return d * 0.5 + s * 0.5;
    if (mode == BLEND_SUB)
        return max(d - s, vec3(0.0));
    if (mode == BLEND_ADD_QUARTER)
        return min(d + s * 0.25, vec3(1.0));
    return min(d + s, vec3(1.0)); // BLEND_ADD
}

#endif // CR_COMMON_GLSL
