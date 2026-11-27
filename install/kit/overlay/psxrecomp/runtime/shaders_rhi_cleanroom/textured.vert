// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// textured.vert: textured family vertex shader, scaled variant. Spec 2.1, 3.2, 3.3.
#define CR_TEXTURED 1
#define CR_UNSCALED 0
#include "cr_prim_vert.glsl"
