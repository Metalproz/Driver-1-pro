// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
//
// cr_copy_vram.glsl: shared body of copy_vram.comp and copy_vram.masked.comp (CPU -> native VRAM upload).
// Spec refs: 2.3, 4 (copy_vram row), 6.1. No specialization constants (the call site never sets the mask).
// Define CR_MASKED 1 for the mask-test variant (skip destination words with bit 15 set).
#include "cr_common.glsl"

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0, r32ui) uniform uimage2D u_vram;   // native VRAM
layout(set = 0, binding = 1) uniform usamplerBuffer u_upload;  // uniform texel buffer, R16_UINT

layout(push_constant, std430) uniform CopyPush
{
    uvec4 rect;      // x, y, width, height (TTRect)
    uint  offset;    // first element of this upload in the texel buffer
    uint  mask_or;   // 0x8000 when the GP0(E6h) set-mask bit is on
} pc;

void main()
{
    uvec2 i = gl_GlobalInvocationID.xy;
    if (i.x >= pc.rect.z || i.y >= pc.rect.w)
        return;
    ivec2 dst = ivec2((pc.rect.x + i.x) & uint(FB_WIDTH - 1), (pc.rect.y + i.y) & uint(FB_HEIGHT - 1));
#if CR_MASKED
    if ((imageLoad(u_vram, dst).r & W_MASK_BIT) != 0u)
        return;
#endif
    uint word = texelFetch(u_upload, int(pc.offset + i.y * pc.rect.z + i.x)).r & W_HALFWORD;
    // CPU data carries no cached colour: bits 16-31 stay clear (spec 6.1).
    imageStore(u_vram, dst, uvec4(word | (pc.mask_or & W_MASK_BIT), 0u, 0u, 0u));
}
