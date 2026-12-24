// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
//
// cr_flat_frag.glsl: shared body of flat.frag and feedback.flat.frag.
// Spec refs: 3.5 (outputs), 3.6 (flat behaviour), 3.8 (native line coverage), 3.9 (feedback), 5.1 (dither).
//
// Define before including:
//   CR_FEEDBACK  1 = programmable blending through the input attachment (set 0 binding 3), blending off
#include "cr_common.glsl"

layout(constant_id = 3)  const int SCALING = 1;
layout(constant_id = 11) const int DITHER_MODE = DITHER_OFF;
#if CR_FEEDBACK
layout(constant_id = 0)  const int TRANS_MODE = TRANS_SEMI;
layout(constant_id = 2)  const int BLEND_MODE = BLEND_ADD;
layout(constant_id = 7)  const int MASK_TEST = 0;
layout(input_attachment_index = 0, set = 0, binding = 3) uniform subpassInput u_fb;
#endif

layout(location = 0) in vec4 v_color;
layout(location = 1) flat in uvec2 v_flags;
layout(location = 2) flat in uvec2 v_line;

layout(location = 0) out vec4 o_color;

// Exact DDA pixel test for a native (1x) line (spec 3.8). Major axis = x when |dx| >= |dy|. Minor coordinate =
// minor0 + round(k * dminor / dmajor), ties rounded away from zero (open question 2), in exact integer arithmetic.
bool cr_on_native_line(ivec2 p, uint anchor_word, uint delta_word)
{
    ivec2 a = cr_unpack_xy(anchor_word);
    ivec2 d = cr_unpack_xy(delta_word);
    if (d.x == 0 && d.y == 0)
        return p == a;
    bool x_major = abs(d.x) >= abs(d.y);
    int maj  = x_major ? p.x : p.y;
    int mnr  = x_major ? p.y : p.x;
    int maj0 = x_major ? a.x : a.y;
    int mnr0 = x_major ? a.y : a.x;
    int dmaj = x_major ? d.x : d.y;
    int dmnr = x_major ? d.y : d.x;
    int k = maj - maj0;
    if (dmaj > 0 ? (k < 0 || k > dmaj) : (k > 0 || k < dmaj))
        return false;
    int num = k * dmnr;
    int den = dmaj;
    if (den < 0)
    {
        num = -num;
        den = -den;
    }
    int q = num >= 0 ? (2 * num + den) / (2 * den) : -((2 * -num + den) / (2 * den));
    return mnr == mnr0 + q;
}

void main()
{
    uint params = v_flags.x;
    ivec2 frag_px = ivec2(gl_FragCoord.xy);

    // 0x0010 only reaches the unscaled variant, where one framebuffer pixel == one VRAM pixel.
    if ((params & P_NATIVE_LINE) != 0u && !cr_on_native_line(frag_px, v_line.x, v_line.y))
        discard;

#if CR_FEEDBACK
    vec4 dst = subpassLoad(u_fb);
    if (MASK_TEST != 0 && dst.a >= 0.5)
        discard; // PS1 "check mask": never overwrite a pixel whose mask bit is set
#endif

    vec3 c = clamp(v_color.rgb, 0.0, 1.0);

    // Dithering is applied to the source colour before blending, the same in the fixed-function and feedback paths
    // (author's decision, see CLEANROOM_LOG.md). Off unless the shim sets DitherMode and the primitive has DTD.
    if (DITHER_MODE != DITHER_OFF && (params & P_DITHER) != 0u)
        c = cr_dither(c, DITHER_MODE == DITHER_NATIVE ? frag_px / max(SCALING, 1) : frag_px);

#if CR_FEEDBACK
    if (TRANS_MODE != TRANS_OPAQUE)
        c = cr_blend(dst.rgb, c, BLEND_MODE);
#endif

    o_color = vec4(c, v_flags.y != 0u ? 1.0 : 0.0);
}
