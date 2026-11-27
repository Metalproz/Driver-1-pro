# shaders_rhi_cleanroom: clean-room shaders for the vendored `rhi_lib_vulkan.c` (C198, Q89)

Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.

- **Origin.** Written from `driver_personal/design/C198_BEETLE_SHADER_SPEC.md` (spec dated 2026-11-04, the only
  version), the MIT file `psxrecomp/third_party/beetle_rhi/rhi_lib_vulkan.c` (commit 71ee81e) and public PS1 GPU
  behaviour. No Beetle PSX / parallel-psx / mednafen / DuckStation shader source (GLSL, SPIR-V arrays, disassembly) was
  opened, searched for or fetched. Inputs and decisions: `CLEANROOM_LOG.md`.
- **Licence.** Same as our runtime: PolyForm Noncommercial 1.0.0 (`psxrecomp/LICENSE`).
- **Build.** `python build_shaders.py [--out DIR] [--reflect]` compiles all 92 modules the C file includes (real
  source if present, else the stage stub from `stubs/`), with `glslc --target-env=vulkan1.0 -O -Werror`, validates
  each with `spirv-val --target-env vulkan1.0`, and writes `DIR/shaders_vulkan/prebuilt/<module>.inc` (braced
  uint32 list, the `glslc -mfmt=c` form) + `DIR/spv/`, `DIR/MANIFEST.txt`, optional `DIR/reflect_summary.txt`.
  Default `DIR` = `./build` (git-ignored). Put `DIR` on the shim's include path.
- **Layout.** One file per module, named exactly like the module (stage = extension). Variants share bodies in
  `include/` via `#define` + `#include` (`GL_GOOGLE_include_directive`).

## Module -> spec section

| Module | Kind | Program(s) | Spec |
|---|---|---|---|
| quad.vert | real | all *quad_blitter | 2.2, 3.10 |
| scaled.quad.frag | real | scaled_quad_blitter (scanout, show_vram) | 2.2, 3.10 |
| bpp24.quad.frag | real (P2, written early) | bpp24_quad_blitter (24-bit display / FMV) | 2.2, 8 q8 |
| flat.vert / flat.unscaled.vert | real | flat, flat_masked (+ floor/ceiling programs) | 2.1, 3.2, 3.3, 3.8 |
| flat.frag | real | flat | 3.5, 3.6, 5.1 |
| feedback.flat.frag | real | flat_masked | 3.9 |
| textured.vert / textured.unscaled.vert | real | textured_*, textured_masked_* | 2.1, 3.2, 3.3, 3.8 |
| textured.frag | real | textured_scaled | 3.4, 3.5, 3.7 |
| textured.unscaled.frag | real | textured_unscaled | 3.4, 3.5, 3.7 |
| feedback.frag | real | textured_masked_scaled | 3.9 |
| feedback.unscaled.frag | real | textured_masked_unscaled | 3.9 |
| copy_vram.comp / copy_vram.masked.comp | real | copy_to_vram(_masked) | 4, 6.1 |
| readback_pack.comp | real | readback_pack | 4 |
| resolve.scaled.comp | real | resolve_to_scaled | 4, 6.1 |
| resolve.unscaled.comp | real | resolve_to_unscaled (+ SSAA box) | 4, 6.1 |
| reduce_cached_color.comp | real | reduce_cached_color | 4, 6.1 |
| blit_vram.{scaled, masked.scaled, unscaled, masked.unscaled}.comp | real | queued blits | 4 |
| blit_vram.cached.{scaled, masked.scaled, unscaled, masked.unscaled}.comp | real | overlapping blits | 4 |
| the other 65 modules | stub (`stubs/`) | P2/P3, gated off | 2 "Stub rule", 5 |

Shared bodies: `include/cr_common.glsl` (enums, 6.1 word, e(), dither, blend), `cr_prim_vert.glsl`,
`cr_flat_frag.glsl`, `cr_textured_frag.glsl`, `cr_copy_vram.glsl`, `cr_blit_queued.glsl`, `cr_blit_cached.glsl`.

## Contracts the shim must match (spec 6, 7)
- Enums (spec-constant values): `PSX_INTERNAL_COLOR_16BPP = 0`, `PSX_INTERNAL_COLOR_32BPP = 1`, display ColorMode
  3 = 16bpp canonical; `DITHER_NATIVE = 0`, `DITHER_UPSCALED = 1`, `DITHER_OFF = 2`.
- Native word (6.1): bits 0-15 PS1 halfword, 16-24 low 3 bits of R/G/B, 25 = cached colour valid.
- UV planes (3.8, 7): per channel two int32 words d/dx, d/dy in 12-bit fixed point; planes[6] = du/dx,
  [7] = du/dy, [8] = dv/dx, [9] = dv/dy; base = provoking vertex (first vertex of each triangle) `u << 12`.
- Line coverage (7): coverage[0] = packed int16 (x0, y0), coverage[1] = packed int16 (x1-x0, y1-y0).
- Reflection: spec id 8 is a **bool** spec constant (OpSpecConstantTrue/False); `usamplerBuffer` = uniform texel
  buffer; `subpassInput` = input attachment; float images (sampler2D, rgba8 image2D, subpassInput) set fp_mask.

## Shim status (C198, Infrastructure #21, 04.11.)
The shim exists: `psxrecomp/runtime/beetle_shim/` (clean headers + `rhi_shim.c`: own SPIR-V reflection, native plane /
line encoding, enums). Reflection checked against `build/reflect_summary.txt` for the 27 real modules (input / output
locations, push sizes, spec ids, set/binding types, fp images). The runtime build (runtime.cmake) runs
`build_shaders.py --out <build>/psx-runtime_beetle_shaders` and compiles the C file against that output.
