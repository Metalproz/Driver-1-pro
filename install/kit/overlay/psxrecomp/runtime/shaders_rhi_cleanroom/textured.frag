// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// textured.frag: program `textured_scaled`: texture read from the scaled domain (binding 0 RGBA8). Spec 3.4, 3.5, 3.7.
#define CR_TEX_NATIVE 0
#define CR_FEEDBACK 0
#include "cr_textured_frag.glsl"
