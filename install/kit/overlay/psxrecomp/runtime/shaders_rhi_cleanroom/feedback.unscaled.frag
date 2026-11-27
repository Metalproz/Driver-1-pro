// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// feedback.unscaled.frag: program `textured_masked_unscaled`: as feedback.frag with a native VRAM texture read. Spec 3.9.
#define CR_TEX_NATIVE 1
#define CR_FEEDBACK 1
#include "cr_textured_frag.glsl"
