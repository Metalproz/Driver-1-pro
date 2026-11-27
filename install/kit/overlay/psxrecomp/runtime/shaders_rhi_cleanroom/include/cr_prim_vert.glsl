// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
//
// cr_prim_vert.glsl: shared body of flat.vert, flat.unscaled.vert, textured.vert, textured.unscaled.vert.
// Spec refs: 3.2 (vertex buffer, locations), 3.3 (behaviour), 3.8 (native interpolants), 7 (shim encodings).
//
// Define before including:
//   CR_TEXTURED  0 = flat family (locations 0, 1, 3, 6 only), 1 = textured family (locations 0-4, 6, 7)
//   CR_UNSCALED  1 = s==1 && msaa==1 variant: +0.5 native pixel offset, native-plane varyings filled in
//
// Varying interface (one per family; the fragment bodies declare the same):
//   flat family:     0 v_color (smooth vec4), 1 v_flags (flat uvec2: params16, force mask), 2 v_line (flat uvec2:
//                    anchor word, delta word)
//   textured family: 0 v_color, 1 v_uv (smooth vec2), 2 v_window (flat uvec4: mask_x, mask_y, or_x, or_y),
//                    3 v_tex (flat ivec4: pal_x, pal_y, base_x, base_y), 4 v_flags (flat uvec2),
//                    5 v_plane (flat ivec4: du/dx, du/dy, dv/dx, dv/dy, 20.12 fixed),
//                    6 v_anchor (flat ivec4: X0, Y0, u0, v0 of the provoking vertex)
#include "cr_common.glsl"

layout(location = 0) in uvec4 a_pos;        // raw bits of x, y, z, w
layout(location = 1) in uvec4 a_color;      // raw bits of color[0..3] (float, 1.0 == 0xFF; [3] = force mask)
#if CR_TEXTURED
layout(location = 2) in uvec4 a_window;     // mask_x, mask_y, or_x, or_y
#endif
layout(location = 3) in ivec4 a_pal_params; // pal_x, pal_y, params, u
#if CR_TEXTURED
layout(location = 4) in ivec4 a_uv_base;    // u, v, base_uv_x, base_uv_y
#endif
layout(location = 6) in uvec4 a_fog;        // aux lanes (fog[0..3] raw bits)
#if CR_TEXTURED
layout(location = 7) in uint a_uv_plane;    // dv/dx word for the native UV plane
#endif

layout(location = 0) out vec4 v_color;
#if CR_TEXTURED
layout(location = 1) out vec2 v_uv;
layout(location = 2) flat out uvec4 v_window;
layout(location = 3) flat out ivec4 v_tex;
layout(location = 4) flat out uvec2 v_flags;
layout(location = 5) flat out ivec4 v_plane;
layout(location = 6) flat out ivec4 v_anchor;
#else
layout(location = 1) flat out uvec2 v_flags;
layout(location = 2) flat out uvec2 v_line;
#endif

void main()
{
    uint params = uint(a_pal_params.z) & W_HALFWORD;
    bool packed_xy = (params & P_NATIVE_UV) != 0u;
    bool aux_w = (params & (P_NATIVE_UV | P_NATIVE_LINE)) != 0u; // lane w holds plane / coverage bits

    // Position (spec 3.3). 0x0008: X/Y are the signed halves of lane x; z is unchanged.
    vec2 xy = packed_xy ? vec2(cr_unpack_xy(a_pos.x)) : uintBitsToFloat(a_pos.xy);
    float z = uintBitsToFloat(a_pos.z);
    float w = aux_w ? 1.0 : uintBitsToFloat(a_pos.w);
    if (!(w > 0.0) || isinf(w))
        w = 1.0;
#if CR_UNSCALED
    // The PS1 samples a pixel at its top-left corner: shift geometry by half a native pixel (spec 3.3).
    xy += vec2(0.5);
#endif
    vec2 ndc = xy * vec2(2.0 / float(FB_WIDTH), 2.0 / float(FB_HEIGHT)) - vec2(1.0);
    gl_Position = vec4(ndc * w, z * w, w);

    // Colour + force-mask bit. 0x0004 (native colour planes, 16bpp internal colour only) is a P2 path: fall back to
    // the original packed byte colour the C side keeps in fog[2] (bytes R, G, B, mask in bit 31) and interpolate it.
    vec3 rgb;
    uint force_mask;
    if ((params & P_NATIVE_COLOR) != 0u)
    {
        rgb = unpackUnorm4x8(a_fog.z).rgb;
        force_mask = (a_fog.z >> 31) & 1u;
    }
    else
    {
        rgb = uintBitsToFloat(a_color.rgb);
        force_mask = uintBitsToFloat(a_color.a) >= 0.5 ? 1u : 0u;
    }
    v_color = vec4(rgb, 0.0);

#if !CR_UNSCALED
    // Scaled variants never receive native-plane data (spec 3.2); hide the flags from the shared fragment shaders.
    params &= ~P_NATIVE_ANY;
#endif
    v_flags = uvec2(params, force_mask);

#if CR_TEXTURED
    v_uv = vec2(a_uv_base.xy);
    v_window = a_window;
    v_tex = ivec4(a_pal_params.xy, a_uv_base.zw);
#if CR_UNSCALED
    if (packed_xy)
    {
        // Plane words (spec 3.8 / 7): u: lane y = du/dx, lane w = du/dy; v: uv_plane = dv/dx, fog[3] = dv/dy.
        v_plane = ivec4(int(a_pos.y), int(a_pos.w), int(a_uv_plane), int(a_fog.w));
        v_anchor = ivec4(cr_unpack_xy(a_pos.x), a_uv_base.xy);
    }
    else
    {
        v_plane = ivec4(0);
        v_anchor = ivec4(0);
    }
#else
    v_plane = ivec4(0);
    v_anchor = ivec4(0);
#endif
#else
#if CR_UNSCALED
    // Native line (spec 3.8 / 7): anchor = fog[3], delta = lane w, both packed int16 pairs.
    v_line = uvec2(a_fog.w, a_pos.w);
#else
    v_line = uvec2(0u);
#endif
#endif
}
