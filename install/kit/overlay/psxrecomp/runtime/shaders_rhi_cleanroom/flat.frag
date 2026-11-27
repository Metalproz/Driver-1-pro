// Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
#version 450
#extension GL_GOOGLE_include_directive : require
//
// flat.frag: program `flat`: untextured opaque / semi-transparent (fixed-function blend) / fills. Spec 3.5, 3.6.
#define CR_FEEDBACK 0
#include "cr_flat_frag.glsl"
