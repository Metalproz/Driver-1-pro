// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// textured.unscaled.vert: textured family vertex shader, s==1 && msaa==1 (+0.5 px, native UV planes). Spec 2.1, 3.3, 3.8.
#define CR_TEXTURED 1
#define CR_UNSCALED 1
#include "cr_prim_vert.glsl"
