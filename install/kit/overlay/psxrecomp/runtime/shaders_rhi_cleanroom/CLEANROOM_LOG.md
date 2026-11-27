# Clean-room log: shaders_rhi_cleanroom (C198, Q89 = A)

Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
Author: clean-room shader subagent of Strategy (Opus 5.5), 2026-11-04.

## Inputs used (complete list)
- `driver_personal/design/C198_BEETLE_SHADER_SPEC.md` (main input; the 2026-11-04 version).
- `psxrecomp/third_party/beetle_rhi/rhi_lib_vulkan.c` (MIT; C code only, read to confirm call-site details). Ranges
  read: 5560-5665 (enums, BufferVertex, BlitInfo), 6330-6362 (primitive spec constants), 7146-7160 (quad data),
  7600-7640 (readback push), 7812-7900 (SSAA resolve, display rect), 9236-9390 + 9490-9520 (scanout programs,
  SdrQuadPush), 9630-9722 (resolves), 9795-9830 (read snapshot), 9940-10200 (texture read selection, params bits),
  10290-10480 (native lines / interpolants), 10538-10610 (half-pixel comment), 11312-11345 (feedback selection),
  11505-11665 (blits), 12023-12116 (uploads), 12215-12300 (semi-transparent state), 16396-16410 + 16515-16527 (push
  constant flush), 23605-23655 (reduce_cached_color), plus a grep of the 92 `#include` lines for module names. The
  C file contains no embedded shader words (it `#include`s the `.inc` files, which are not on disk).
- `psxrecomp/third_party/beetle_rhi/SOURCE.md`, `psxrecomp/LICENSE` (licence), the header of our own
  `psxrecomp/runtime/shaders/geo_tex.frag` (style only), `D:/recomps/CLAUDE.md`.
- Public PS1 GPU behaviour (psx-spx-level knowledge: texture page / CLUT / window, semi-transparency formulas, mask
  bit, 24-bit display byte order). No web pages were fetched.
- Not used: any Beetle PSX / parallel-psx / mednafen / DuckStation / other emulator shader source, on disk or online.
- Tools: glslc + spirv-val + spirv-cross (reflection report only) from `C:/VulkanSDK/1.4.363.0/Bin`.

## Result
27 real modules (the spec's 26 P1 modules + `bpp24.quad.frag`, which the spec says to implement next for FMV) and
65 stubs (spec stub rule; stub fragment shaders output magenta so a gated-off program is visible if ever drawn).
All 92 compile with `glslc --target-env=vulkan1.0 -O -Werror` and pass `spirv-val --target-env vulkan1.0`.
Interfaces checked against the spec with `build_shaders.py --reflect` (vertex locations, varyings, descriptor
set/binding/type/format, push offsets, spec ids, local sizes).

## Open questions (spec section 8)
1. **UV plane exactness at 1x** — implemented the recommended encoding: base = provoking vertex (Vulkan: first
   vertex of each triangle) `u0 << 12`, plus du/dx, du/dy times the pixel delta, 32-bit wrapping, `>> 12`. Still
   open: the PS1 anchors at its core vertex; exact parity needs either index order that puts the core vertex first
   (C side builds the indices) or a different shim encoding. Without 0x0008 the shader interpolates location 4.
2. **Line DDA tie rule** — implemented "round half away from zero" in exact integer arithmetic; psx-spx does not
   define it, needs a hardware reference. Major axis = x when |dx| >= |dy| (exact diagonals round identically).
3. **Dithering at 32bpp** — implemented (spec 5.1 matrix, re-expanded with e()), controlled only by spec id 11 and
   params 0x8000; default/recommended DITHER_OFF until the user decides. Decision: the source colour is dithered
   before blending in both the fixed-function and the feedback path, so the two paths agree.
4. **SDR colour management** — passthrough; `sdr_eotf` / `src_primaries` ignored (the optimiser drops the unused push
   block from scaled.quad.frag; the merged range is then quad.vert's 16 B). Added: ColorMode 16BPP (0) or 3 reduces
   the scanout to RGB5 and re-expands with e(); 32BPP (1) is a straight copy.
5. **OffsetUV / FilterMode** — not implemented; ids 1, 5 not declared in primitive shaders (nearest only), UV limits
   (location 5) not consumed. Filters must be designed clean-room later.
6. **Adaptive smoothing** — stubs (mipmap.*), needs its own design.
7. **resolve.unscaled sub-sample** — centre `(x*s + s/2, y*s + s/2)` as recommended.
8. **24-bit display** — bpp24.quad.frag implemented (display rect x/y in halfwords, width in 24-bit pixels, bytes
   R, G, B low byte first, wrap at 1024). Whether Driver's FMV uses 24-bit scanout still needs a runtime check.

## Other author's choices (not fixed by the spec)
- Varying interfaces: flat family = colour, flags (params, force mask), line words; textured family = colour, UV,
  window, (pal, base), flags, UV planes, anchor (X0, Y0, u0, v0). Scaled vertex variants clear the native flags
  (0x0004/0x0008/0x0010) and write zero planes; both variants still decode packed positions defensively.
- `floor(uv + 1/1024)` for interpolated UVs (float interpolation can land just below an integer texel).
- Vertex colour byte for modulation = `round(colour * 255)`; out = `min(255, t8 * v8 >> 7)`; with 0x0800
  `e(min(31, (t8 >> 3) * v8 >> 7))`.
- 0x0004 (native colour planes, 16bpp internal colour, P2): fallback interpolates the original packed colour from
  fog[2] instead of the planes.
- Scale source: textured.frag uses spec id 3, resolve.scaled the push `scale`, resolve.unscaled `textureSize()/1024`.
- Feedback shaders also declare TransMode (id 0): STP=1 texels blend only for SemiTrans; flat blends unless Opaque.
- Cached (overlapping) blits: local size 128x1x1, coherent storage image, `memoryBarrierImage(); barrier();` between
  the read and write half of each 128-pixel chunk.
- SSAA box filter (resolve.unscaled, FilterMode 1) averages in stored (gamma) space; ResolveEotf (id 7) not used.

## Left for the remaining 65 modules (all stubs now)
- P2, next: `bpp24.yuv.quad.frag` (mdec_yuv), `unscaled.quad.frag` (SSAA scanout), MSAA family
  (`textured.msaa*`, `feedback.msaa*`, `resolve.msaa.*`, `blit_vram.msaa.*`, `msaa_resolve_weighted.sdr`), adaptive
  smoothing (`mipmap.vert`, `mipmap.shifted.vert`, `mipmap.energy*`, `mipmap.resolve`).
- P3: hdr16 twins, floor/ceiling, hdr quads / mipmap / bloom / post, analog chain, upscaler_motion.
- Needed before turning any of these on: the push / binding layouts of the mipmap and HDR paths (spec only implies
  them), open questions 5 and 6.
