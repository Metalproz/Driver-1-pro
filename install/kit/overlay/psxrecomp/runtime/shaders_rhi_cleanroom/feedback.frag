// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// feedback.frag: program `textured_masked_scaled`: semi-transparent + mask-tested, scaled texture read, programmable blending. Spec 3.9.
#define CR_TEX_NATIVE 0
#define CR_FEEDBACK 1
#include "cr_textured_frag.glsl"
