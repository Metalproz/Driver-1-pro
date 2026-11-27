// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
//
// cr_blit_cached.glsl: shared body of blit_vram.cached.{scaled, masked.scaled, unscaled, masked.unscaled}.comp
// (overlapping VRAM -> VRAM copy). Spec refs: 2.3, 4 (cached rows).
// Dispatch (f, f, 1), f = scale factor: one workgroup per sub-pixel phase (gl_WorkGroupID.xy). The workgroup copies
// the whole rect in order, row by row top to bottom, each row in chunks of up to 128 pixels left to right:
// every invocation reads its chunk pixel, barrier, then writes it, barrier (the PS1 copies through a 128-pixel
// buffer, so an overlapping copy sees its own earlier writes chunk by chunk).
// Push (32 B, native units): src uvec2 @0, dst uvec2 @8, extent uvec2 @16, int scaling @24, uint mask_or @28.
// No specialization constants. Define CR_SCALED / CR_MASKED as in cr_blit_queued.glsl.
#include "cr_common.glsl"

#define CHUNK 128u
layout(local_size_x = 128, local_size_y = 1, local_size_z = 1) in;

layout(push_constant, std430) uniform CachedBlitPush
{
    uvec2 src;
    uvec2 dst;
    uvec2 extent;
    int   scaling;
    uint  mask_or;
} pc;

#if CR_SCALED
layout(set = 0, binding = 0, rgba8) uniform coherent image2D u_img;
#else
layout(set = 0, binding = 0, r32ui) uniform coherent uimage2D u_img;
#endif

ivec2 phys(uvec2 native_pos, uint f)
{
    uvec2 w = uvec2(native_pos.x & uint(FB_WIDTH - 1), native_pos.y & uint(FB_HEIGHT - 1));
    return ivec2(w * f + gl_WorkGroupID.xy);
}

void main()
{
    uint f = uint(max(pc.scaling, 1));
    uint lx = gl_LocalInvocationID.x;
    bool set_mask = pc.mask_or != 0u;

    for (uint y = 0u; y < pc.extent.y; y++)
    {
        for (uint x0 = 0u; x0 < pc.extent.x; x0 += CHUNK)
        {
            uint x = x0 + lx;
            bool in_range = x < pc.extent.x;
#if CR_SCALED
            vec4 v = vec4(0.0);
            if (in_range)
                v = imageLoad(u_img, phys(pc.src + uvec2(x, y), f));
#else
            uint v = 0u;
            if (in_range)
                v = imageLoad(u_img, phys(pc.src + uvec2(x, y), f)).r;
#endif
            memoryBarrierImage();
            barrier();
            if (in_range)
            {
                ivec2 d = phys(pc.dst + uvec2(x, y), f);
#if CR_SCALED
                bool blocked = false;
#if CR_MASKED
                blocked = imageLoad(u_img, d).a >= 0.5;
#endif
                if (!blocked)
                {
                    if (set_mask)
                        v.a = 1.0;
                    imageStore(u_img, d, v);
                }
#else
                bool blocked = false;
#if CR_MASKED
                blocked = (imageLoad(u_img, d).r & W_MASK_BIT) != 0u;
#endif
                if (!blocked)
                    imageStore(u_img, d, uvec4(set_mask ? (v | W_MASK_BIT) : v, 0u, 0u, 0u));
#endif
            }
            memoryBarrierImage();
            barrier();
        }
    }
}
