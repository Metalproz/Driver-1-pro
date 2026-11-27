// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
//
// stub.frag: stub for gated-off P2/P3 fragment modules (spec 2.1 "Stub rule"): constant colour at location 0.
layout(location = 0) out vec4 o_color;

void main()
{
    o_color = vec4(1.0, 0.0, 1.0, 1.0); // magenta: visible if a gated-off program is ever drawn
}
