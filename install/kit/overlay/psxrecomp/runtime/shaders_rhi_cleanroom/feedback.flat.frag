// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// feedback.flat.frag: program `flat_masked`: semi-transparent + mask-tested flat primitives, programmable blending. Spec 3.9.
#define CR_FEEDBACK 1
#include "cr_flat_frag.glsl"
