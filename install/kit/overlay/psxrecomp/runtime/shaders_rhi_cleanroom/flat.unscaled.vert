// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// flat.unscaled.vert: flat family vertex shader, s==1 && msaa==1 (+0.5 px, native line data). Spec 2.1, 3.3, 3.8.
#define CR_TEXTURED 0
#define CR_UNSCALED 1
#include "cr_prim_vert.glsl"
