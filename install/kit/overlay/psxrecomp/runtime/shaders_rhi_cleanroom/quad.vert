// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
//
// quad.vert: full-screen quad shared by every *quad_blitter program (spec 2.2, 3.10).
// Vertex input: location 0, R32G32_SFLOAT, corners (-128,-128) (+127,-128) (-128,+127) (+127,+127), triangle strip.
// Push (vertex stage reads bytes 0-15): offset vec2 @0, range vec2 @8, both normalized to 1024x512.
// Varying (every quad-family fragment shader consumes this): location 0 = v_uv (normalized VRAM position).

layout(location = 0) in vec2 a_corner;

layout(push_constant, std430) uniform QuadPush
{
    vec2 offset;
    vec2 range;
} pc;

layout(location = 0) out vec2 v_uv;

void main()
{
    // -128 -> -1 and +127 -> +1: divide by 127 and clamp. (-1,-1) is the viewport's top-left in Vulkan.
    vec2 n = clamp(a_corner * (1.0 / 127.0), vec2(-1.0), vec2(1.0));
    gl_Position = vec4(n, 0.0, 1.0);
    v_uv = pc.offset + pc.range * (n * 0.5 + 0.5);
}
