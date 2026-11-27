// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
//
// stub.vert: stub for gated-off P2/P3 vertex modules (spec 2.1 "Stub rule"): constant position, no resources.
void main()
{
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
}
