# C198 — Shader interface spec for the vendored Beetle `rhi_lib_vulkan.c` (clean-room input, Q89)

Status: spec only (2026-11-04). Source of truth for every statement: the MIT file
`psxrecomp/third_party/beetle_rhi/rhi_lib_vulkan.c` (commit 71ee81e, "C" below, `C:NNNN` = line) plus public PS1 GPU
behaviour (psx-spx / nocash). No Beetle / parallel-psx / mednafen shader source was consulted; none exists on disk.

**Rules for the shader author.** Write brand-new GLSL from this document only. Do not look for, fetch or reconstruct
any existing shader. Where the C side leaves a choice open, this spec marks it "author's choice" or "our convention";
those conventions are shared with the clean shim (section 7) and must be implemented identically on both sides.

---------------------------------------------------------------------------------------------------------------------

## 1. Overview

### 1.1 What the C side does with PS1 primitives
| Concept | Detail (C refs) |
|---|---|
| Native VRAM ("framebuffer", "FB", unscaled domain) | 1024x512 `VK_FORMAT_R32_UINT`, layout GENERAL, usage storage+sampled+transfer (C:7002-7027). One 32-bit word per PS1 halfword. Twin `framebuffer_ssaa` (same format) only for SSAA scanout. Cleared to 0 at init (C:7143-7146). |
| Scaled VRAM ("scaled framebuffer", "SFB") | (1024*s)x(512*s), `R8G8B8A8_UNORM` (or `R16G16B16A16_SFLOAT` when `psx_hdr_active` at init, C:7046-7060), mip levels log2(s)+1, one view per level `scaled_views[i]` (C:7061-7076). RGB = colour, **A = PS1 mask bit (0.0 / 1.0)**. This is the colour attachment of every primitive render pass. MSAA twin `scaled_framebuffer_msaa` when msaa>1 (C:7121-7130). |
| Scaled read snapshot | Copy of SFB regions taken before a render pass when a primitive textures from rendered content at s>1, msaa==1 (C:9803-9827, C:10881-10948). Sampled only. |
| Palette cache | 256x1 R32_UINT copy of the latched CLUT row, bound to set 0 binding 5 for every primitive render pass (C:6126-6129, C:7030-7036, C:11068). Same word format as native VRAM. |
| `bias_framebuffer` | 1024x512 R8_UNORM, adaptive smoothing only (C:7038-7042). |
| FBAtlas | Hazard tracker over 8x8-texel blocks of VRAM (BLOCK_WIDTH x BLOCK_HEIGHT). Each block is owned by the scaled or the unscaled domain (C:5169-5201). Before a domain is read, stale blocks are copied across by the **resolve** compute programs: `resolve_to_scaled` (native word -> scaled colour, upsample) and `resolve_to_unscaled` (scaled colour -> native word, downsample), queued one 8x8 block per entry (C:9706-9721, C:9632-9704). CPU uploads and readbacks act on the native domain; primitives render into the scaled domain. |
| Render pass | One per atlas flush (C:10993-11096): colour = `scaled_views[0]` (or MSAA image), depth = transient default depth format, cleared to 1.0 (or a clear candidate's z), render area = touched rect * s, viewport = whole SFB starting at (0,0) (C:11062-11064, C:15898). Subpass 0 draws opaque queues; if any semi-transparent/masked primitive was queued, subpass 1 has the colour attachment as input attachment 0 (programmable blending, "feedback", C:11015-11028). |
| Draw order | Subpass 0: opaque flat (C:11250-11264), opaque textured (C:6382-6399), textured semi-transparent "opaque part" (C:6363-6380). Subpass 1: semi-transparent and mask-tested primitives in submission order (C:11411-11498). Each primitive gets a depth z = 1 - n*4/0xFFFFFF, n increasing, compare LESS (C:9723-9731), so later primitives win and the same primitive drawn twice fails the second depth test. |
| Blits / fills / uploads | VRAM->VRAM copies: compute blit programs in whichever domain owns the source (C:11541-11663). Fills: a flat quad in the primitive pass (C:10774-10821). CPU->VRAM: `copy_vram` compute into native (C:12023-12116). VRAM->CPU: `readback_pack` compute (C:7515-7681). |
| Scanout | A full-screen quad pass into a fresh RGBA8 image sized display_rect*s (C:9162-9554). |

### 1.2 Build mechanics
- Every module is a SPIR-V word array: `static const uint32_t <ident>[] =` followed by `#include "shaders_vulkan/prebuilt/<file>.inc"` and `;` (C:6589-6873). The `.inc` file therefore contains only a **braced initializer list of uint32 words**, starting with the SPIR-V magic. `glslc -mfmt=c` produces exactly that form.
- Size passed to Vulkan = `sizeof(<ident>)` in bytes (e.g. C:7226). Entry point is always `main` (C:16186).
- Target: Vulkan 1.0 instance (C:22567, C:22867) -> compile with `glslc --target-env=vulkan1.0` (SPIR-V 1.0). Optional device features the C side may enable: sampleRateShading, shaderStorageImageMultisample, fragmentStoresAndAtomics, shaderStorageImageExtendedFormats, independentBlend (C:17551-17560). P1 shaders must need none of them.
- **All 92 modules are compiled into VkShaderModules and reflected at renderer init, whatever the options** (`renderer_init_pipelines` C:7301-7436, `renderer_init_primitive*_pipelines` C:7222-7299). Every `.inc` must therefore be valid SPIR-V of the right stage. P3 modules may be trivial stubs (section 2) as long as their gate stays off; VkPipelines are only built lazily at first draw/dispatch (C:16327-16381).

### 1.3 Resource layout = what the shaders declare (reflection is the contract)
`shader_init` calls `rhi_spirv_reflect(words, count, &reflected)` and memcpy's the result into `ResourceLayout` (C:14102-14143); `device_bake_program` merges vertex+fragment layouts (C:19218-19309). `rhi_spirv_reflect` is GPL upstream and is re-written in our shim (section 7). Consequences:

| Reflected field (C:3239-3252, C:3373-3394) | Drives | Shader rule |
|---|---|---|
| `input_mask` (vertex input locations) | which vertex attributes go into the pipeline (C:16120-16131) | Declare only locations the C call site sets for that program (tables in 3.x). Numeric type must match the format: `*_UINT` -> unsigned int vectors, `*_SINT` -> signed, `*_SFLOAT` -> float. |
| `output_mask` (fragment output locations) | colorWriteMask of attachment i is 0xF only if location i is written (C:16090-16094) | Every fragment shader that should draw must write location 0. |
| `push_constant_size` | one range at offset 0, size = max over stages, pushed whole on each flush (C:19284-19291, C:16399-16408) | Block may be shorter than what C pushes (C keeps a 128-byte shadow, C:16517-16525); never longer than 128 B. Members must sit at the byte offsets listed here. |
| `spec_constant_mask` (constant_id bits, ids 0..12, `VULKAN_NUM_SPEC_CONSTANTS`=13, C:1632-1638) | only declared ids are specialized and hashed into the pipeline key (C:16189-16206, C:16029-16046). Each id is fed 4 bytes (`uint32`) | Declare only the ids listed per program; ids >= 13 are dropped silently. bool/int/uint all fine (4 bytes). Undeclared ids cost nothing. |
| per-set masks: `sampled_image_mask`, `storage_image_mask`, `uniform_buffer_mask`, `storage_buffer_mask`, `sampled_buffer_mask`, `input_attachment_mask` | descriptor types (C:16920-17003) | sampled image -> COMBINED_IMAGE_SAMPLER (use combined samplers; the C side never binds separate samplers/images); uniform block -> UNIFORM_BUFFER_DYNAMIC; uniform texel buffer -> UNIFORM_TEXEL_BUFFER; storage buffer -> STORAGE_BUFFER; storage image -> STORAGE_IMAGE; subpass input -> INPUT_ATTACHMENT. Sets 0..3, bindings 0..15. |
| `fp_mask`, immutable samplers | float vs integer view (identical for colour images, C:2765) / none used | Do not use immutable samplers. |

Storage-image format qualifiers must equal the bound view: native = `r32ui`, SFB = `rgba8` (`rgba16f` in the hdr16 twins). Sampled native images are unsigned-integer samplers (R32_UINT), read with texel fetches.

---------------------------------------------------------------------------------------------------------------------

## 2. All programs (92 modules)

Priority: **P1** minimal renderer (scale 1-16x, msaa 1, no HDR, no analog, no HD textures, 32bpp internal colour);
**P2** MSAA / adaptive smoothing / MDEC-YUV / 24-bit / SSAA; **P3** HDR / analog / upscaler / HD-adjacent — stub
allowed while the named gate is off. Line = the `#include` line in C.

### 2.1 Primitive programs (graphics)
| Module (C ident, line) | Stage | Program(s) / call sites | Selected when | Pri |
|---|---|---|---|---|
| flat.vert (`flat_vert`, 6657) | vert | flat, flat_floor, flat_ceiling (C:7226-7228); flat_masked (7275, 7282) | s>1 or msaa>1 | P1 |
| flat.unscaled.vert (6660) | vert | same programs (C:7232-7234, 7291) | s==1 and msaa==1 | P1 |
| flat.frag (6663) | frag | `flat`: untextured opaque/semi/fills (C:11125, 12256) | always | P1 |
| floor.frag (6666) | frag | `flat_floor` (C:11372-11384) | SFB is RGBA16F and !psx_hdr_multipass and Sub batch | P3 (gate: psx_hdr_active=false) |
| flat.ceiling.frag (6687) | frag | `flat_ceiling` (C:11394-11409) | same as floor | P3 |
| textured.vert (6669) | vert | textured_* and textured_masked_* (C:7239-7253, 7270-7287) | s>1 or msaa>1 | P1 |
| textured.unscaled.vert (6672) | vert | same (C:7257-7260, 7293-7296) | s==1 and msaa==1 | P1 |
| textured.frag (6675) | frag | `textured_scaled` (texture read from the scaled domain) (C:7250, 7257; msaa>1&&s>1: 7240) | msaa==1, or msaa>1 with s>1 | P1 |
| textured.unscaled.frag (6678) | frag | `textured_unscaled` (texture read from native VRAM) (C:7251, 7258) | msaa==1 | P1 |
| textured.msaa.frag (6681) | frag | `textured_scaled` (C:7240) | msaa>1 and s==1 | P2 |
| textured.msaa.unscaled.frag (6684) | frag | `textured_unscaled` (C:7242) | msaa>1 | P2 |
| textured.ceiling.frag (6690) / .unscaled (6693) | frag | `textured_ceiling_*` (C:7252-7253, 7259-7260) | HDR sub ceiling (C:11394) | P3 |
| textured.ceiling.msaa.frag (6696) / .msaa.unscaled (6699) | frag | (C:7243-7244) | msaa>1 + HDR sub ceiling | P3 |
| feedback.frag (6770) | frag | `textured_masked_scaled` (C:7285, 7294) | msaa==1 | P1 |
| feedback.unscaled.frag (6773) | frag | `textured_masked_unscaled` (C:7287, 7296) | msaa==1 | P1 |
| feedback.flat.frag (6776) | frag | `flat_masked` (C:7283, 7292) | msaa==1 | P1 |
| feedback.msaa.frag (6780) | frag | `textured_masked_scaled` (C:7271) | msaa>1, s==1 | P2 |
| feedback.msaa.resolved.frag (6783) | frag | `textured_masked_scaled` (C:7271) | msaa>1, s>1 | P2 |
| feedback.msaa.unscaled.frag (6786) | frag | `textured_masked_unscaled` (C:7274) | msaa>1 | P2 |
| feedback.msaa.flat.frag (6789) | frag | `flat_masked` (C:7276) | msaa>1 | P2 |

### 2.2 Display / scanout programs (graphics, fullscreen quad)
| Module | Stage | Used by | Selected when | Pri |
|---|---|---|---|---|
| quad.vert (6590) | vert | all *quad_blitter programs (C:7311-7330) | always | P1 |
| scaled.quad.frag (6599) | frag | `scaled_quad_blitter`: normal scanout (C:9344-9355), show_vram (C:8180-8184) | 15-bit display, no SSAA, no adaptive smoothing (or s==1) | P1 |
| unscaled.quad.frag (6608) | frag | `unscaled_quad_blitter` (C:9338-9343, 8185-8189) | SSAA (`super_sampling` and s!=1) | P2 |
| bpp24.quad.frag (6602) | frag | `bpp24_quad_blitter` (C:9330-9336) | game sets 24-bit display (GP1(08h) bit 4) | P2 (needed for MDEC FMV; implement early) |
| bpp24.yuv.quad.frag (6605) | frag | `bpp24_yuv_quad_blitter` (C:9332-9333) | 24-bit and `mdec_yuv` option | P2 |
| hdr.scaled.quad / hdr.unscaled.quad / hdr.bpp24.quad / hdr.bpp24.yuv.quad (6611-6620) | frag | hdr_* blitters (C:7323-7330) | `psx_hdr_active` | P3 |
| mipmap.vert (6793) | vert | `mipmap_resolve`, `hdr_mipmap_resolve` (C:7383-7386) | adaptive smoothing | P2 |
| mipmap.shifted.vert (6796) | vert | `mipmap_energy*` (C:7427-7432) | adaptive smoothing | P2 |
| mipmap.energy.first.frag (6799), mipmap.energy.frag (6870), mipmap.energy.blur.frag (6873) | frag | `renderer_mipmap_framebuffer` (C:7690-7784) | `adaptive_smoothing` and s!=1 and !bpp24 and !SSAA (C:9273) | P2 |
| mipmap.resolve.frag (6802) | frag | `mipmap_resolve` (C:9356-9366) | same | P2 |
| hdr.mipmap.resolve.frag (6805) | frag | `hdr_mipmap_resolve` | same + HDR | P3 |
| upscaler_motion.vert / .frag (6593, 6596) | vert/frag | `renderer_upscaler_pass` (C:10535-10633) | `upscaler_on` (C:23696) | P3 |
| analog.vert (6809) + analog.{downsample, encode, encode.pal, comb, comb.pal, demod, demod.pal, rgb, rgb.pal, resolve, resolve.hdr}.frag (6812-6848) | vert/frag | `renderer_analog_apply` (C:8585+) | `psx_video_cable != 0` (C:8539-8559) | P3 |
| analog.notch.comp, analog.notch.pal.comp (6833, 6836) | comp | same | same | P3 |
| hdr.bloom.{bright, blur, down, down.karis, up}.frag, hdr.post.frag (6851-6866) (vertex = analog.vert) | frag | `renderer_hdr_post_apply` (C:8380+) | `psx_hdr_active && hdr_post_enabled()` (C:8534-8537) | P3 |

### 2.3 Compute programs
| Module | Program / call site | Selected when | Pri |
|---|---|---|---|
| copy_vram.comp (6623) | `copy_to_vram` (C:7334, 12045) | CPU->VRAM upload, no mask test | P1 |
| copy_vram.masked.comp (6629) | `copy_to_vram_masked` (C:7335, 12045) | upload with mask test | P1 |
| readback_pack.comp (6626) | `readback_pack` (C:7336, 7612-7636) | VRAM->CPU | P1 |
| resolve.scaled.comp (6632) | `resolve_to_scaled` (C:7361, 9640-9667) | msaa==1, SDR | P1 |
| resolve.unscaled.comp (6644) | `resolve_to_unscaled` (C:7306, 9669-9700; SSAA C:7825) | msaa==1 | P1 |
| resolve.msaa.scaled.comp (6638) | `resolve_to_scaled` (C:7347-7348) | msaa>1 | P2 |
| resolve.msaa.unscaled.comp (6647) | `resolve_to_unscaled` (C:7304) | msaa>1 | P2 |
| resolve.hdr16.scaled.comp (6635), resolve.hdr16.msaa.scaled.comp (6641) | hdr16 twins via `SSP()` (C:7338-7373) | SFB is RGBA16F | P3 |
| msaa_resolve_weighted.sdr.comp (6653) | `msaa_resolve_weighted_sdr` (C:7309, 7990-8018) | msaa>1, SDR scanout | P2 |
| msaa_resolve_weighted.comp (6650) | `msaa_resolve_weighted` | msaa>1, RGBA16F SFB | P3 |
| reduce_cached_color.comp (6703) | `reduce_cached_color` (C:7332, 23614-23651) | colour-mode change (C:23726-23728) | P1 (trivial) |
| blit_vram.scaled.comp (6706), blit_vram.masked.scaled.comp (6712) | queued scaled blits (C:7363-7365, 6319-6330) | msaa==1 | P1 |
| blit_vram.cached.scaled.comp (6718), blit_vram.cached.masked.scaled.comp (6724) | overlapping scaled blit (C:7368-7371, 11612-11615) | msaa==1 | P1 |
| blit_vram.unscaled.comp (6756), .masked.unscaled (6759), .cached.unscaled (6763), .cached.masked.unscaled (6766) | native blits (C:7375-7381, 11620-11623, 6324-6325) | always | P1 |
| blit_vram.msaa.{scaled, masked.scaled, cached.scaled, cached.masked.scaled}.comp (6731, 6737, 6743, 6749) | msaa twins (C:7350-7357, 11602-11608) | msaa>1 | P2 |
| blit_vram.hdr16.* (8 modules: 6709, 6715, 6721, 6727, 6734, 6740, 6746, 6752) | hdr16 twins (C:7342-7343) | SFB is RGBA16F | P3 |

Counts: 92 modules; **P1 = 26** (12 graphics + 14 compute), P2 = 22, P3 = 44. Note `blit_vram.cached.*.scaled` (non-msaa) are
built in every configuration (C:7368-7371).

**Stub rule (P2/P3 while gated off):** vertex = writes a constant position; fragment = writes a constant to location 0;
compute = local size 8x8x1, empty body. Stubs need no resources. Byte-identical stubs may be de-duplicated into one
Program by the device cache — harmless.

---------------------------------------------------------------------------------------------------------------------

## 3. P1 graphics programs — interface contracts

### 3.1 Spec-constant ids (C:5914-5957)
| id | Name(s) | Programs that may declare it | Value source |
|---|---|---|---|
| 0 | TransMode (primitives); Samples (resolve/msaa); ColorMode (display) | see per program | TransMode: Opaque=0, SemiTrans=1, SemiTransOpaque=2 (C:5581-5585) |
| 1 | FilterMode (primitives, resolve.unscaled); HdrLinearOut (display) | | 0 nearest, 1 XBR, 2 SABR, 3 bilinear, 4 3-point, 5 JINC2 (C:5571-5578); resolve.unscaled: 0 nearest, 1 box (SSAA, C:7819) |
| 2 | BlendMode | primitives, feedback | Add=0, Avg=1, Sub=2, AddQuarter=3 (C:5588-5593) |
| 3 | Scaling | primitives, resolve.unscaled | `self->scaling` |
| 4 | Shift | textured | 0 = 15bpp direct, 1 = 8bpp CLUT, 2 = 4bpp CLUT (C:9849-9860) |
| 5 | OffsetUV | textured | `scaled_uv_offset` option && polygon (C:10018) |
| 6 | HotSource | primitives | 0 on RGBA8 (C:6355-6356) |
| 7 | MaskTest (feedback); ResolveEotf (msaa resolves/SSAA) | | MaskTest 1 = check dst mask (C:12249) |
| 8 | PreciseColor (primitives); ExpandedColor (resolves) | | PreciseColor 0 on RGBA8; ExpandedColor = !hdr && color_mode==32BPP (C:9645-9647) |
| 9 | PrimitiveColorMode | primitives | 3 if HDR, else native_color ? color_mode : 32BPP (C:6335-6338) |
| 10 | FramebufferFloat16 | primitives | SFB is RGBA16F (C:6341-6342) |
| 11 | DitherMode | primitives | DITHER_OFF if HDR, else `psx_gpu_dither_mode` latched per frame (C:6339-6340, 23661) |
| 12 | HighResTexture | textured | handle != none (C:11285-11286); 0 with HD textures off |

The primitive call sites set ids 0-11 before every batch (C:6345-6361 opaque, C:12221-12249 semi) and 12 for textured
batches; `set_specialization_constant_mask(-1)` then specializes whatever the program declares (C:11213, 11246, 11488).
P1 minimum to declare: textured family **0, 3, 4** (+2 and 7 in feedback); flat family **0** (+2, 7 in feedback). Declare
11 (and 9) only if implementing dithering / colour modes. 1, 5, 6, 8, 10, 12 may be omitted (enhancements off).

### 3.2 Vertex buffer (binding 0, stride 80, per-vertex) — `BufferVertex` C:5600-5631
Byte layout (static-asserted at C:5626-5631): x 0, y 4, z 8, w 12, color[4] 16-31 (float, 1.0 == 0xFF; color[3] =
force-mask bit 0.0/1.0), window 32-35 (u8 mask_x, mask_y, or_x, or_y), pal_x 36, pal_y 38, params 40, u 42, v 44,
base_uv_x 46, base_uv_y 48 (all int16), min_u 50, min_v 52, max_u 54, max_v 56 (uint16), pad 58, fog[4] 60-75,
uv_plane 76.

| Location | Format | Offset | Interpret as | Set for flat? | Set for textured? |
|---|---|---|---|---|---|
| 0 | R32G32B32A32_UINT | 0 | raw bits of x, y, z, w (reinterpret as float unless a native flag says otherwise) | yes (C:5638) | yes |
| 1 | R32G32B32A32_UINT | 16 | raw bits of color[0..3] (float) or packed colour planes | yes (C:5639) | yes |
| 2 | R8G8B8A8_UINT | 32 | texture window (mask_x, mask_y, or_x, or_y) | **no** | yes (C:6393, 6374, 11426) |
| 3 | R16G16B16A16_SINT | 36 | (pal_x, pal_y, params, u) | yes (C:11259) | yes |
| 4 | R16G16B16A16_SINT | 42 | (u, v, base_uv_x, base_uv_y) | **no** | yes |
| 5 | R16G16B16A16_UINT | 50 | (min_u, min_v, max_u, max_v) | **no** | yes |
| 6 | R32G32B32A32_UINT | 60 | raw bits of fog[0..3] (aux lanes) | yes (C:5640) | yes |
| 7 | R32_UINT | 76 | uv_plane (aux) | yes (C:5641) | yes |

**flat.vert / flat.unscaled.vert may declare only locations 0, 1, 3, 6, 7** (the opaque flat path sets nothing else,
C:11255-11262). textured.* may use 0-7. Topology: triangle list, indexed (C:11180-11187, 11437-11445), cull none,
front face CCW (C:16163). Fills use the same flat program with params = 0 (C:10795-10805).

**params bits** (int16 lane, read as 16-bit unsigned):
| Bit | Meaning | Set at |
|---|---|---|
| 0x0003 | Shift value (same as spec id 4) | C:10037 |
| 0x0004 | native colour planes in color[]/fog[0..2] (only native_color, i.e. not 32bpp) | C:10374 |
| 0x0008 | native UV planes: lane x = packed int16 (X, Y) VRAM position, lanes y/w + uv_plane + fog[3] = plane words | C:10465-10472 |
| 0x0010 | native line: lane w = coverage "delta", fog[3] = coverage "anchor" | C:10724-10726 |
| 0x0100 | HD fast path (always cleared in this commit, C:10053) | C:10060 |
| 0x0200 | no HD texture for this primitive | C:10065 |
| 0x0800 | sampled texture/CLUT was GPU-written: modulate in PS1 RGB5 fixed point | C:10073-10095 |
| 0x1000 | CLUT row was overwritten after latch: read CLUT from palette cache (binding 5) | C:10047-10048 |
| 0x2000 | raw texture (no colour modulation) | C:10041-10043 |
| 0x8000 | GP0 dither (DTD) bit for this primitive | C:10107-10108 |

0x0004/0x0008/0x0010 are produced **only when s==1, msaa==1 and `psx_pgxp_mode`==0** (C:10308, 10428-10430), i.e.
exactly when the `.unscaled.vert` variants are selected. Scaled vertex shaders never see them, but the fragment shaders
are shared between both vertex variants (2.1), so the varying interface must be identical across a family.

### 3.3 Vertex shader behaviour (flat.* and textured.*)
- Position: X, Y are VRAM pixel coordinates (draw offset and upscaler jitter already added, C:9948-9955, may be
  fractional under PGXP); z = depth value from C; w = PGXP w (1.0 without PGXP). Viewport is the whole SFB from (0,0)
  (C:11062-11064), so NDC = (X/1024, Y/512)*2-1 (Vulkan: y=-1 is the top row = VRAM y 0).
- **Unscaled variants add +0.5 native pixel to X and Y**: "the PSX rasterizes a pixel as its top left corner"
  (C:10545-10547, the same offset C:10605 uses for the upscaler at 1x). Scaled variants add nothing.
- Output clip position = (ndc.x*w, ndc.y*w, z*w, w) so varyings are perspective-correct when PGXP supplies w; with w==1
  this is affine like the PS1. Treat w <= 0 or non-finite as 1. Ignore lane w when 0x0008 or 0x0010 is set (it then
  holds plane/coverage bits; native geometry always has w==1, C:10314, 10433).
- 0x0008 set: X = signed low 16 bits of lane x, Y = signed high 16 bits; z unchanged (C:10465-10468).
- Varyings (author's choice, but one interface per family): colour (smooth), mask bit, params, and for textured: UV
  (smooth), window, CLUT x/y, texpage base, UV limits (flat-qualified), plus whatever the native-plane / line path needs
  (flat-qualified plane words and the provoking vertex's packed XY and original values). Scaled variants write zeros for
  native-only varyings.

### 3.4 Descriptor bindings of primitive programs (set 0 unless noted)
| Binding | Type | What C binds | Programs |
|---|---|---|---|
| 0 | combined image sampler, NearestClamp | **unscaled programs**: native VRAM R32_UINT (C:11115, 12227). **scaled programs**: scaled read view RGBA8 = snapshot (s>1, msaa==1), else `scaled_views[0]` (C:11098-11113, 12223-12225) | textured.frag (float), textured.unscaled.frag (uint), feedback.frag (float), feedback.unscaled.frag (uint) |
| 3 | input attachment (subpass 1, attachment 0 = SFB colour, GENERAL) | `commandbuffer_set_input_attachments(cmd, 0, 3)` (C:12289, 12324, 12366, 12396) | feedback.* only |
| 4 | combined image sampler, TrilinearClamp, RGBA8 | HD replacement image (C:11287) | HD only (P3) — P1 shaders do not declare it |
| 5 | combined image sampler, NearestClamp, R32_UINT 256x1 | palette cache (C:11068) | textured.* and feedback (scaled+unscaled) when honouring 0x1000 |
| push 0..31 | ivec4 vram_rect, ivec4 texel_rect | `renderer_hd_texture_uniforms` (C:11266-11292) | HD only (P3) — P1 omits the push block |

flat.frag needs no descriptors (feedback.flat.frag: binding 3 only). At s==1, msaa==1 the scaled read view is the
live colour attachment itself (C:11102-11103); reads of it are ordinary sampled fetches of earlier primitives.

### 3.5 Output and fixed-function state
Single colour output at location 0 to the SFB (RGBA8_UNORM): RGB = colour 0..1, **A = mask bit to store** (1.0 or 0.0).
Depth: written by the opaque queues (state `set_opaque_state`: test on, write on, C:17057-17069, compare LESS set at
C:11257, 6370, 6389); semi pass test LESS, write off (C:11420-11423). No stencil.
Blend factor call order is (srcColor, srcAlpha, dstColor, dstAlpha) (C:4467-4477).

| Situation (C) | Program | TransMode/BlendMode | Fixed-function blend | Shader must output |
|---|---|---|---|---|
| Opaque flat / textured (C:11250-11264, 6382-6399) | flat / textured_* | Opaque / Add | off | full colour, A = mask |
| Textured semi-transparent, opaque part (C:6363-6380) | textured_* | SemiTransOpaque | off | only texels with STP (bit 15) = 0; discard STP = 1 |
| Opaque but mask-tested (C:12263-12276) | flat / textured_* | Opaque | ADD, src = 1-dstA, dst = dstA (both colour and alpha) => keeps dst where dst mask = 1 | as opaque |
| Semi Add, no feedback (C:12300-12315) | flat / textured_* | SemiTrans / Add | ADD; colour 1,1; alpha src 1, dst 0 | unscaled src colour |
| Semi Average, no feedback (C:12336-12352) | | SemiTrans / Avg | ADD; colour src (1-constA), dst constA with constants 0.5; alpha src 1, dst 0 | unscaled src colour |
| Semi Sub, no feedback (C:12378-12387) | | SemiTrans / Sub | colour REVERSE_SUBTRACT (dst - src), alpha ADD src 1 dst 0 | unscaled src colour |
| Semi AddQuarter, no feedback (C:12408-12419) | | SemiTrans / AddQuarter | ADD; colour src constColor 0.25, dst 1; alpha src 1 dst 0 | unscaled src colour |
| Any feedback case (C:12284-12299 etc.) | flat_masked / textured_masked_* | SemiTrans / mode, MaskTest | **blend off**; per-primitive barrier | the final blended colour (3.7) |

Feedback is chosen by `renderer_semi_trans_needs_feedback` (C:11312-11342). In the P1 configuration (32bpp, not
canonical, SDR) it reduces to: **feedback <=> the primitive is semi-transparent and mask-tested**; mask-tested
primitives skip the opaque queues entirely (C:10165-10167), so the feedback shader must also draw the STP = 0 texels.

### 3.6 Required behaviour — flat.frag
- Colour = interpolated vertex colour (1.0 == 255), clamped to [0,1]. A = force-mask bit (color[3] lane).
- TransMode is irrelevant for colour (blending is fixed-function); never discard except native-line coverage.
- 0x0010 native line: discard every pixel that is not on the PS1 line (3.8). 0x0004 colour planes: P2 (not reachable
  at 32bpp).
- Dithering (optional in P1, see 5): only if DitherMode != OFF and params & 0x8000.

### 3.7 Required behaviour — textured.unscaled.frag / textured.frag
Texel addressing (PS1, psx-spx "Texture page / Texture window"):
1. UV: interpolated (u, v) from location 4 (or the native UV plane, 3.8). Integer texel coordinate = floor of the
   interpolated value (the +0.5 position shift of the unscaled vertex shader makes the pixel-centre value equal the PS1
   corner value). Wrap to 8 bits (PS1 texcoords are 0..255 within the page).
2. Texture window: u' = (u AND mask_x) OR or_x, v' likewise (C:23927-23942 converts GP0(E2h) to this AND/OR form;
   mask 0xFF = no window).
3. Texpage base (base_uv_x, base_uv_y) is in VRAM halfwords. Shift s4 = spec id 4:
   - s4 = 0 (15bpp): word at VRAM (base_x + u', base_y + v').
   - s4 = 1 (8bpp): word at (base_x + u'/2, base_y + v'); index = byte (u' AND 1) of the word (low byte first); CLUT
     entry at (pal_x + index, pal_y).
   - s4 = 2 (4bpp): word at (base_x + u'/4, ...); index = nibble (u' AND 3), lowest nibble first; CLUT at (pal_x + index, pal_y).
   - All VRAM coordinates wrap modulo 1024 x 512.
   - params & 0x1000: CLUT entry from binding 5 at (index, 0) instead of VRAM.
4. Transparency: final 16-bit texel word (low 16 bits) == 0x0000 -> **discard** (fully transparent, always). Bit 15 of the
   texel = STP (semi-transparency flag).
5. Texel colour (5-bit channels R = bits 0-4, G = 5-9, B = 10-14). Native word with "cached colour" (6.1) -> exact 8-bit
   bytes; otherwise expand each 5-bit channel with **e(c) = (c*255 + 15) / 31** (integer division; identical to the
   C fill expansion `fbcolor_to_rgba8`, C:6876-6889) under PrimitiveColorMode = 32BPP.
6. Modulation: raw (params & 0x2000) -> texel colour as is. Otherwise PS1: out = texel * vertex / 128 per channel
   (vertex colour byte 128 = neutral, `vertices_have_neutral_modulation` C:9829-9842), clamped to 255. With params & 0x0800
   do it in RGB5 fixed point: out5 = min(31, (texel5 * vertex8) >> 7), then expand with e() — keeps feedback loops
   (fades rendered from the framebuffer) stable as on hardware (C:10068-10105 comment).
7. Mask bit output A = STP OR force-mask (color[3]).
8. TransMode: Opaque -> draw every non-transparent texel; SemiTransOpaque -> draw only STP = 0; SemiTrans (fixed path)
   -> draw only STP = 1 (STP = 0 texels were drawn by the opaque part; they would also fail the LESS depth test).

Scaled-domain reading (textured.frag, binding 0 = RGBA8 scaled image, s = spec id 3 or textureSize/1024):
- s4 = 0 and texture rendered (`scaled_read`, C:9978-9991): sample the scaled image at the high-resolution texel:
  scaled coordinate = (VRAM texel) * s + floor(fract(UV) * s) (sub-texel detail of render-to-texture). Texel word for
  the transparency/STP test is reconstructed as (r8>>3, g8>>3, b8>>3, A >= 0.5 -> bit 15); colour = the RGB8 sample.
- s4 = 1/2 with `scaled_read` (only the CLUT was rendered, C:10005-10012): fetch the index word from the scaled image at
  the native texel (any sub-sample; reconstruct the 16-bit word as above — exact because uploads are expanded with e(),
  and e(c)>>3 == c), then fetch the CLUT colour from the scaled image at the centre sub-sample of (pal_x+index, pal_y)
  at full 8-bit precision. 0x1000 still redirects the CLUT to binding 5 (native word format).
- Modulation, discard and mask rules as above.

OffsetUV (id 5) and FilterMode (id 1) are enhancements; P1 treats them as 0 (UV limits at location 5 are only needed by
filters / offsets, to clamp into [min, max]).

### 3.8 Native interpolants (unscaled vertex shaders + all shared fragment shaders, s==1)
Encoding is defined by our shim (section 7). Minimum P1 requirement: decode the packed position for 0x0008 and honour
0x0010 coverage. With the recommended encoding the fragment evaluates, at VRAM pixel P = floor(gl_FragCoord.xy):
- UV plane (0x0008): channel value = (V0 << 12) + du/dx * (Px - X0) + du/dy * (Py - Y0) with 32-bit wrapping integer
  arithmetic, texel = that >> 12 (arithmetic), where (X0, Y0, V0) = provoking vertex's packed position and original u
  (resp. v) from location 4. Plane words: u: lane y = du/dx, lane w = du/dy; v: uv_plane = dv/dx, fog[3] = dv/dy
  (C:10457, 10468-10472; channel order r,g,b,u,v = planes[0..9], two words each). Acceptable fallback: ignore the planes
  and use the interpolated location-4 UV (open question 1).
- Line (0x0010): anchor = fog[3] = packed int16 (x0, y0), delta = lane w = packed int16 (dx, dy) (endpoints after draw
  offset). Major axis = |dx| >= |dy| ? x : y. Pixel is on the line iff its major coordinate lies between the endpoints
  (inclusive) and its minor coordinate equals minor0 + round(k * dminor / dmajor), k = major - major0, computed in exact
  integer arithmetic, ties rounded away from zero (exact PS1 tie rule: open question 2). Degenerate (dx = dy = 0): only
  the anchor pixel. The C side already widened the quad by one pixel on each side of the minor axis (C:10347-10359),
  "the fragment shader selects the exact DDA pixel".

### 3.9 Feedback programs (feedback.frag, feedback.unscaled.frag, feedback.flat.frag) — P1
Same vertex inputs/varyings as their family, plus input attachment set 0 binding 3 (subpass input, float). Blending
off. Spec ids: 0 (=SemiTrans), 2 BlendMode, 3, 4 (textured), 7 MaskTest.
1. D = current SFB value at this pixel (subpass load). If MaskTest == 1 and D.a >= 0.5 -> discard (PS1 "check mask").
2. S = source exactly as in 3.6 / 3.7 (discard transparent texels; A_s = STP-or-force-mask).
3. Textured and STP = 0 -> output S (opaque texel). Otherwise blend per BlendMode, per channel on 0..1 values
   (psx-spx semi-transparency): Avg = D/2 + S/2; Add = min(D + S, 1); Sub = max(D - S, 0); AddQuarter = min(D + S/4, 1).
4. Output alpha = A_s (the new pixel's mask bit).
The C side issues a by-region barrier between primitives (C:11462-11471), so each draw sees the previous one.

### 3.10 quad.vert + scaled.quad.frag — scanout (C:9295-9518)
- Vertex input location 0, R32G32_SFLOAT, stride 8, 4 vertices, triangle strip, quad state (no depth/blend, C:17071-17081):
  corners (-128,-128), (+127,-128), (-128,+127), (+127,+127) (C:7150-7158). Map -128 -> -1 and +127 -> +1 (clamp after
  dividing by 127); (-1,-1) is the top-left of the viewport.
- Push (shared by every quad.vert program; vertex stage reads bytes 0-15): offset vec2 @0, range vec2 @8 (normalized to
  1024x512, i.e. display rect / FB size, C:9377-9380). Varying uv = offset + range * (corner*0.5 + 0.5). All quad-family
  fragment shaders must consume the same varying interface.
- scaled.quad.frag push (`SdrQuadPush`, 24 bytes, C:9495-9508): offset @0, range @8, int sdr_eotf @16, int
  src_primaries @20. Binding 0 = `scaled_views[0]` with NearestWrap (C:9352-9354; wrap = PS1 display wrap-around).
  Spec ids: 0 ColorMode (C:8023-8026: 32BPP enum in P1; 3 = 16bpp canonical; 4 = HDR), 1 HdrLinearOut (0 in SDR).
  Output location 0 = sampled RGB, A = 1. In P1 (ColorMode = 32BPP, sdr_eotf/src_primaries at their defaults) the
  shader is a straight copy; colour management for other values is open question 4.
- Viewport = display rect * s inside a display-sized target (C:9318-9325); the target is cleared to black first.

---------------------------------------------------------------------------------------------------------------------

## 4. Compute programs (all P1 unless noted)

Global facts: **local size (8, 8, 1)** for every dispatch below except the cached blits — the dispatch grids assume
8x8 tiles (BLOCK_WIDTH = BLOCK_HEIGHT = 8). Bounds-check every invocation. **Blit, copy, readback and reduce programs
must declare no specialization constants** (their call sites never set the mask, so they would receive stale values;
C:11510, 12045, 7612, 23626) and must not depend on push data they were not given (queued blits: none).
UBO arrays: set 1 binding 0, UNIFORM_BUFFER_DYNAMIC, std140; `VkRect2D` = {ivec2 offset; uvec2 extent} = 16 B,
`BlitInfo` = {uvec2 src; uvec2 dst; uvec2 extent; uint mask; uint sample} = 32 B (C:5656-5663). Declare 1024 rects /
512 blit infos (16 KiB, the Vulkan minimum UBO range).

| Program | Bindings (set 0) | Push (bytes) | Dispatch (C) | Per-invocation operation |
|---|---|---|---|---|
| copy_vram / copy_vram.masked | 0 storage r32ui native; 1 uniform texel buffer R16_UINT (unsigned buffer sampler) | {uvec4 rect (x,y,w,h); uint offset @16; uint mask_or @20} = 24 (C:12030-12035) | ((w+7)/8, (h+7)/8, 1) (C:12057, 12090, 12108) | i = (x,y) < (w,h): word = buffer[offset + y*w + x] OR mask_or; dst = ((rect.x+x) mod 1024, (rect.y+y) mod 512) (uploads may wrap, C:24272-24316). Store the word with the cached-colour bits cleared (6.1). Masked: skip if the existing dst word has bit 15 set. |
| readback_pack | 0 storage r32ui native (read); 1 storage buffer uint[] | {uvec2 offset; uvec2 extent; uint word_offset @16; uint row_words @20} = 24 (C:7620-7631) | ((row_words+7)/8, (h+7)/8, 1) (C:7632-7633) | i < row_words, y < extent.y: lo = low16(native[offset.x+2i, offset.y+y]); hi = low16(native[offset.x+2i+1, ...]) if 2i+1 < extent.x else 0; buffer[word_offset + y*row_words + i] = lo OR hi<<16. Tiles never wrap (split on the CPU, C:7525-7582). |
| resolve.scaled (native -> scaled) | 0 storage rgba8 = `scaled_views[0]`; 1 combined sampler NearestClamp native R32_UINT (C:9650-9654); set 1 b0 rects | {vec2 inv_size; uint scale @8} = 12 (C:9634-9638, 9661) | (s, s, n) (C:9665) | Rect r (native, 8x8): scaled pixel P = r.offset*s + gid.xy*8 + lid.xy; native word W at P/s; colour = cached bytes if present else e() (ExpandedColor = 1) or c<<3 (ExpandedColor = 0); A = bit 15. Spec ids: **8 only** (ExpandedColor); do not use id 0/3 here (stale). |
| resolve.unscaled (scaled -> native) | 0 storage r32ui native (or framebuffer_ssaa); 1 combined sampler scaled RGBA8 level 0 (NearestClamp; LinearClamp for SSAA) (C:9684-9688, 7826-7830); set 1 b0 rects | none ("clamp bounds from textureSize", C:7832-7834) | (1, 1, n) (C:9698, 7851) | One invocation per native pixel of rect n. FilterMode (id 1) = 0: take the centre sub-sample (x*s + s/2, y*s + s/2) ("always nearest", C:9673-9675); = 1: box average of the s x s block (SSAA). Encode: R5 = r8>>3 etc., bit 15 = A >= 0.5; with ExpandedColor = 1 also store the cached low bits (6.1). Spec ids 0 (Samples), 1, 3, 8. |
| reduce_cached_color | 0 storage r32ui (native 1024x512, then palette 256x1) | none | (128, 64, 1) and (32, 1, 1) (C:23628, 23640) | Clear the cached-colour bits of every word, keep the low 16 bits ("rebuild colour caches from their unchanged PS1 words", C:23611-23613). Guard against the 8 rows of the 256x1 palette dispatch. No spec ids (mask 0). |
| blit_vram.scaled / .masked.scaled | 0 storage rgba8 `scaled_views[0]`; 1 combined sampler same image NearestClamp (C:11519-11523); set 1 b0 BlitInfo[] | none | (s, s, n) (C:11537) | Info n (offsets already *s, extent <= 8s): local position p = gid.xy*8 + lid.xy < extent; read src+p, write dst+p, both mod (1024s, 512s); A = A_src OR (mask != 0). Masked: skip if dst A >= 0.5. |
| blit_vram.unscaled / .masked.unscaled | 0 storage r32ui native; 1 combined sampler native NearestClamp (C:11527-11528); set 1 b0 BlitInfo[] | none | (1, 1, n) | Same in native units, copying the whole 32-bit word (cached colour included), OR-ing `mask` into bit 15. Masked: skip if dst bit 15 set. |
| blit_vram.cached.scaled / .cached.masked.scaled / .cached.unscaled / .cached.masked.unscaled (overlapping copy) | 0 storage image (scaled rgba8 or native r32ui) only (C:11612, 11620) | {uvec2 src; uvec2 dst; uvec2 extent; int scaling @24; uint mask_or @28} = 32, all in **native** units (C:11586-11598) | (f, f, 1) where f = s (scaled) or 1 (C:11615, 11623) | One workgroup per sub-pixel phase (gid.x, gid.y): the whole rect is copied inside that workgroup "line by line, like the software version, 128 pixels at a time" (C:11579-11585): for each row top to bottom, for each chunk of up to 128 pixels left to right, all invocations first read the chunk's source texels (phase-offset scaled coordinates (src+p)*f + gid.xy, wrapped), barrier, then write them to dst, barrier. Local size is the author's choice. Mask/masked rules as in the queued blits. |
| P2: resolve.msaa.scaled / .msaa.unscaled, blit_vram.msaa.* | as above but the scaled image is multisampled (storage image MS / sampler MS); BlitInfo.sample (queued) or gid.z (cached, dispatch (f, f, msaa), C:11608) selects the sample; resolve.msaa.scaled writes every sample — get the sample count from the image, not from id 0 (stale TransMode there) | | | |
| P2: msaa_resolve_weighted.sdr | 0 storage rgba8 `scaled_views[0]`; 1 combined sampler MS image NearestClamp | {ivec2 offset; ivec2 extent} = 16 (C:7992-7997) | (ceil(w/8), ceil(h/8), 1) (C:8014) | Average all samples per pixel "in the light domain, plain box": decode with ResolveEotf (id 7: 0 = gamma 2.4, 1 = 2.2, 2 = sRGB, C:59), average, re-encode. Spec ids 0 (Samples), 7. |

---------------------------------------------------------------------------------------------------------------------

## 5. Minimal P1 set and the switches that keep the renderer on it

Implement for real: quad.vert, scaled.quad.frag, flat.vert, flat.unscaled.vert, flat.frag, textured.vert,
textured.unscaled.vert, textured.frag, textured.unscaled.frag, feedback.frag, feedback.unscaled.frag,
feedback.flat.frag, copy_vram, copy_vram.masked, readback_pack, resolve.scaled, resolve.unscaled,
reduce_cached_color, blit_vram.{scaled, masked.scaled, cached.scaled, cached.masked.scaled, unscaled, masked.unscaled,
cached.unscaled, cached.masked.unscaled}. Stub the other 66 (implement bpp24.quad.frag next: 24-bit display for FMV).

| Global / option (where it is read) | P1 value | Keeps off |
|---|---|---|
| `msaa` (C:22506, 23040-23044) | 1 | all *.msaa.* modules, msaa_resolve_weighted* |
| `psx_hdr_active` (C:51; read at init C:7053) | false | SFB stays RGBA8 -> no hdr16 twins, floor/ceiling, hdr quads, hdr mipmap, post |
| `psx_hdr_multipass` (C:99) | 0 (irrelevant while SDR) | |
| `psx_internal_color_mode` (C:6954, 23663) | PSX_INTERNAL_COLOR_32BPP | native_color = false -> no colour planes (0x0004), no native-colour feedback; ExpandedColor = 1 |
| `psx_gpu_dither_mode` (C:22395, 23661) | DITHER_OFF recommended (5.1) | dithering |
| `psx_video_cable` (C:61, 8558) | 0 | analog chain |
| `upscaler_on` (C:22421, 23696) | false | upscaler_motion |
| `adaptive_smoothing` (C:22504, 23808) | false | mipmap_* (note render_state default is true until the first finalize_frame, C:5797) |
| `super_sampling` (C:22505, 23814) | false | unscaled.quad, SSAA resolve |
| `mdec_yuv` (C:22507, 23816) | false | bpp24.yuv |
| `track_textures`, `replace_textures` (C:22521-22522, 23775) | false | HD path (binding 4, push, id 12) |
| `filter_mode` (C:23703) | 0 (nearest) | FilterMode != 0 in primitives |
| `scaled_uv_offset` (C:22991-22998, 23702) | false | OffsetUV |
| `psx_pgxp_color` (C:93) | 0 | PreciseColor |
| `show_vram` (C:22554) | false | (uses scaled.quad anyway) |
| `scaling` (C:22394) | 1..16 (clamped by device limits, C:6962-6995) | — |

5.1 Dithering (if the author implements it, P2): psx-spx 4x4 matrix indexed [y AND 3][x AND 3]:
row0 = -4, +0, -3, +1; row1 = +2, -2, +3, -1; row2 = -3, +1, -4, +0; row3 = +3, -1, +2, -2. Add to each 8-bit channel,
clamp 0..255, then truncate to 5 bits (and re-expand with e() for an RGBA8 target). Index by native VRAM pixel
(floor(gl_FragCoord / s)) for the "native" dither mode, by scaled pixel for "upscaled". Only when params & 0x8000.

---------------------------------------------------------------------------------------------------------------------

## 6. Our conventions (C treats these as opaque)

### 6.1 Native VRAM word (R32_UINT) — our convention
The C file never interprets the upper 16 bits: it clears to 0 (C:7143-7146), copies whole words (savestates
C:7171-7220, palette preserve C:10842+, native blits) and expects `readback_pack` to return the low 16 bits.
Recommended layout:
| Bits | Content |
|---|---|
| 0-15 | the PS1 halfword: R5 0-4, G5 5-9, B5 10-14, mask 15 (authoritative; readback, texel/CLUT fetch, 24-bit scanout) |
| 16-24 | low 3 bits of the 8-bit R, G, B that produced this word (R 16-18, G 19-21, B 22-24) |
| 25 | cached-colour valid (set only by resolve.unscaled with ExpandedColor = 1) |
| 26-31 | zero |
Readers: valid -> byte = (c5 << 3) OR low3 (exact round trip of rendered colour); not valid -> e(c5) (ExpandedColor = 1)
or c5 << 3. Writers that start from CPU data (copy_vram) and reduce_cached_color clear bits 16-31.

### 6.2 Enum values passed through spec constants
`PSX_INTERNAL_COLOR_*` and `DITHER_*` live in GPL headers that were not taken; our shim defines them. The C side
reserves 3 (16bpp canonical) and 4 (HDR) in the same constant (C:6335, 8023-8026), so recommended:
PSX_INTERNAL_COLOR_16BPP = 0, PSX_INTERNAL_COLOR_32BPP = 1; DITHER_NATIVE = 0, DITHER_UPSCALED = 1, DITHER_OFF = 2.
Shaders compare against these exact numbers.

---------------------------------------------------------------------------------------------------------------------

## 7. Shim-side contracts (C:10-22 headers not taken; must agree with the shaders)
| Shim item | Required by | Contract |
|---|---|---|
| `rhi_spirv_reflect` + `RhiSpirvResourceLayout` | C:14108-14141 | POD with exactly the `ResourceLayout` layout (static-asserted same size, C:14109): input_mask, output_mask, push_constant_size, spec_constant_mask, 4 x DescriptorSetLayout {sampled_image, storage_image, uniform_buffer, storage_buffer, sampled_buffer, input_attachment, sampler, separate_image, fp, immutable_sampler masks, uint64 immutable_samplers}. Combined image sampler -> sampled_image_mask; uniform texel buffer -> sampled_buffer_mask; set fp_mask for float-typed images. Spec ids >= 13 ignored. |
| FB_WIDTH, FB_HEIGHT, BLOCK_WIDTH, BLOCK_HEIGHT | everywhere | 1024, 512, 8, 8 (the 8x8 local size depends on BLOCK = 8). |
| `TTRect` | copy_vram push (C:12032) | four uint32 x, y, width, height (16 bytes). |
| `rhi_triangle_anchor`, `rhi_triangle_interpolant` | C:10448-10457 | Recommended: two int32 words per channel = d/dx, d/dy in 12-bit fixed point (planes are identical for the three vertices; only the packed XY lane differs). Must match 3.8. |
| `rhi_pack_line_coverage` | C:10332 | coverage[0] = packed int16 (x0, y0) anchor, coverage[1] = packed int16 (x1-x0, y1-y0) delta. |
| `rhi_line_color_planes` | C:10397 | P2 (native colour only). |
| `texture_tracker_get_hd_texture` | C:11280-11287 | must return a valid (dummy) image for the "none" handle: binding 4 is set for every textured batch even when no shader declares it. |

---------------------------------------------------------------------------------------------------------------------

## 8. Open questions (the C file alone does not decide these)
1. **UV / colour plane exactness at 1x.** The C side passes the PS1 core-vertex index only to the shim
   (C:10448), and the plane words are shared by all three vertices; the recommended encoding anchors at the provoking
   vertex, which can differ from the PS1 core vertex by sub-texel rounding. Accept, or extend the encoding (no free
   lanes for UV)? Fallback for P1: plain interpolation of location 4.
2. **PS1 line DDA tie rule** for the 0x0010 coverage test (rounding at exact .5 minor positions) — needs a hardware
   reference (psx-spx is silent); currently "round half away from zero".
3. **Dithering at 32bpp**: should DTD primitives be dithered and truncated to RGB5 when the internal colour mode is
   32bpp (PS1-faithful look) or left undithered? Recommend DITHER_OFF until decided.
4. **SDR colour management in the display quad**: what `sdr_eotf` / `src_primaries` (C:59-60, pushed at C:9506-9507)
   should do in SDR. P1 = passthrough; set both globals to 0.
5. **OffsetUV and FilterMode semantics** (C:10018, 11200): enhancement behaviour (UV bias amount, xBR/SABR/JINC2
   kernels) is not specified by the C side; filters must be clean-room or MIT (see C198_GPU_RENDERER.md licence notes).
6. **Adaptive smoothing (P2)**: the energy/blur/resolve algorithm and the bias texture's meaning are only implied
   (`max_bias` = mip count - 1, bias R8 sampled linear, C:9365, 9381); needs its own design.
7. **resolve.unscaled sub-sample choice** (centre vs top-left) when s is even: affects readbacks of rendered pixels
   by one scaled pixel; centre recommended.
8. **24-bit display**: confirm Driver's FMV path displays through 24-bit scanout here (then bpp24.quad.frag moves to P1):
   out pixel x reads bytes 3x..3x+2 starting at halfword rect.x (low byte first), R, G, B order, wrapping at 1024.
