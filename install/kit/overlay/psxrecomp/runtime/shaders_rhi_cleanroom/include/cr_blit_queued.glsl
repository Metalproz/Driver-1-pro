// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
//
// cr_blit_queued.glsl: shared body of blit_vram.{scaled, masked.scaled, unscaled, masked.unscaled}.comp
// (non-overlapping VRAM -> VRAM copies, queued as 8x8-block BlitInfo entries). Spec refs: 2.3, 4.
// No specialization constants and no push block (the call site sets neither).
// Define: CR_SCALED 1 = scaled image (rgba8, A = mask, offsets already * s), 0 = native words (r32ui)
//         CR_MASKED 1 = skip destination pixels whose mask bit is set
#include "cr_common.glsl"

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

struct BlitInfo
{
    uvec2 src;
    uvec2 dst;
    uvec2 extent;
    uint  mask;    // 0x8000 when the set-mask bit is on
    uint  sample_index; // MSAA sample (unused here)
};

layout(set = 1, binding = 0, std140) uniform BlitInfos
{
    BlitInfo infos[512];
};

#if CR_SCALED
layout(set = 0, binding = 0, rgba8) uniform image2D u_dst;
layout(set = 0, binding = 1) uniform sampler2D u_src;
#else
layout(set = 0, binding = 0, r32ui) uniform uimage2D u_dst;
layout(set = 0, binding = 1) uniform usampler2D u_src;
#endif

void main()
{
    BlitInfo info = infos[gl_WorkGroupID.z];
    uvec2 p = gl_WorkGroupID.xy * 8u + gl_LocalInvocationID.xy;
    if (p.x >= info.extent.x || p.y >= info.extent.y)
        return;

    uvec2 size = uvec2(textureSize(u_src, 0));
    ivec2 src = ivec2((info.src + p) % size);
    ivec2 dst = ivec2((info.dst + p) % size);

#if CR_SCALED
#if CR_MASKED
    if (imageLoad(u_dst, dst).a >= 0.5)
        return;
#endif
    vec4 c = texelFetch(u_src, src, 0);
    if (info.mask != 0u)
        c.a = 1.0;
    imageStore(u_dst, dst, c);
#else
#if CR_MASKED
    if ((imageLoad(u_dst, dst).r & W_MASK_BIT) != 0u)
        return;
#endif
    // Whole 32-bit word, cached colour included.
    uint w = texelFetch(u_src, src, 0).r;
    if (info.mask != 0u)
        w |= W_MASK_BIT;
    imageStore(u_dst, dst, uvec4(w, 0u, 0u, 0u));
#endif
}
