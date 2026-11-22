# C198: GPU hardware renderer as a Mods option (design study)

Renderer design study (Opus subagent of Strategy), 2026-11-03. Read-only study. No code, builds or exe patches were changed.
User request (03.11.): a separate new Mods option (it replaces no existing mod) that moves rendering and upscaling to
the GPU with little driver overhead, using DuckStation's HW renderer as the benchmark: Vulkan first plus a fallback;
PGXP float vertices and perspective-correct texturing; up to 16x internal resolution; DuckStation-style VRAM tracking;
true colour plus dithering; bilinear / xBRZ / SaBR filters.

## 0. Summary

- **Most of the requested machinery already exists in the psxrecomp runtime.** The upstream framework already ships a
  renderer facade (`gr_*`) with three backends: software, OpenGL and Vulkan. GL and Vulkan keep VRAM on the GPU
  ("GPU-authoritative") and batch draws. Both take PGXP sub-pixel float vertices and perspective-correct UVs, and both
  do internal resolution scaling up to 4x with bilinear sampling. A clean-room PGXP value-propagation engine is also in
  place, as the built-in Mods option "PGXP Precision" (default off). The user already plays on the GL backend at 2x.
- **The job is to finish and harden that path for Driver, not to write a renderer from scratch.** The gaps against
  DuckStation:
  1. All renderer work runs on the emulation thread. DuckStation runs it on a separate video thread.
  2. Every guest VRAM read forces a full 1 MB synchronous GPU readback. DuckStation reads back only the requested
     rectangle.
  3. Driver's day sun-flare check reads a VRAM rectangle every frame (NOTES C109). That is a likely per-frame stall
     on the laptop, but it has not been measured yet.
  4. The scale is capped at 4x.
  5. There are no dithering or colour-depth modes.
  6. There are no xBR / JINC2-class texture filters.
  7. Upstream rates the Vulkan backend YELLOW (perf) and it has no `present_shot` hook.
  8. The PGXP mod is weak without the PGXP build variant (which the user's build doesn't use). Its activation also
     appears to be overridden by `settings.toml` (suspected, see 1.6).
- **Recommendation: option B+.** Extend the existing GL and Vulkan backends toward DuckStation's architecture,
  borrowing only permissively licensed pieces (Beetle PSX HW's MIT Vulkan renderer as a reference, Hyllian's MIT xBR
  shaders). All of it goes behind one new Mods option, off by default. When the option is off, every current setting
  and code path stays exactly as it is today.
- **Some requested items are physically wrong or unnecessary, and the plan replaces them with equivalents (section 4):**
  - GTE "transformation on the GPU" is not possible: the game needs the GTE results on the CPU immediately.
  - VRAM as a "persistent host-visible coherent" render target would make rendering slower. Persistent mapping
    belongs on the staging and stream buffers.
  - D3D12 brings nothing beyond Vulkan + GL on the user's machines.
  - 16x is about 1 GB of render targets and is a desktop-only setting.

## 1. Current state (psxrecomp runtime, `psxrecomp/runtime/src`)

### 1.1 Pipeline
```
recompiled guest code ──GTE ops──> gte.cpp (RTPS/RTPT, + pgxp.cpp shadows when enabled)
        │ GP0 via DMA (OT linked list, dma_gpu_ll.c) / MMIO
        ▼
gpu.c  (GP0/GP1 parser, GPUSTAT, GPUREAD, display state, PGXP lookup per vertex:
        prepare_precise_triangle / prepare_texture_triangle -> gr_set_precise_triangle / gr_set_perspective_triangle)
        ▼
gpu_render.c  facade gr_* -> GpuRenderBackend vtable (gpu_render.h)
   ├─ gpu_sw_renderer.c  (default + fallback; SSAA mirror up to 4x, SW_MAX_INTERNAL_SCALE 4)
   ├─ gpu_gl_renderer.c  (4.4k lines, GLSL 330, GPU-authoritative, GL_MAX_INTERNAL_SCALE 4)
   └─ gpu_vk_renderer.c  (3.3k lines, Vulkan loaded at runtime via SDL, scale 1..4; built here: PSX_ENABLE_VULKAN=ON)
        ▼
main.cpp sdl_vblank_present_body (l. ~7054) -> gl_renderer_present_vram / vk_renderer_present_vram (blit display
        rect from the VRAM image to the window, letterboxed; 24-bit FMV via CPU present)
```
- **Threading:** everything above runs on the emulation thread (there is no GPU thread). SDL present / swap also runs
  there. C103 profile: "GL driver thread idle".
- **VRAM model (GL):**
  - The authoritative copy is an RGBA8 FBO at `1024*S x 512*S`, with a D24S8 stencil that carries the mask bit.
  - Textures are sampled from a native-resolution R16UI raw mirror. A "pack" pass re-encodes regions the GPU has drawn
    into that mirror before any textured draw that reads them, so render-to-texture works.
  - CPU→VRAM uploads are deferred and coalesced.
  - CPU reads (`ensure_cpu`) flush, pack and then `glReadPixels` the **whole** 1024x512 mirror synchronously. Vulkan
    is the same, plus a staging allocation per readback.
- **Vertex streaming:** GL uses `glBufferData` orphaning (STREAM_DRAW). Vulkan uses a persistently mapped vertex buffer
  with sub-allocation cursors.
- **Colour:** the FBO is RGBA8 and Gouraud shading runs at 8 bits, so presented colour is already more than 15 bits.
  Render-to-texture and readback re-quantize to 5 bits. **No dithering on any backend** (gpu.c tracks only the E1
  dither bit).
- **Filtering:**
  - Texture: nearest or bilinear (CLUT-decoded in the fragment shader).
  - Present: nearest / bilinear / sharp / Catmull-Rom bicubic.
  - `hd_texture_pack.cpp` (texture replacement) exists but no backend uses it.

### 1.2 PGXP (already implemented, clean-room)
- `gte.cpp` keeps the 16.16 projection fraction. `pgxp.cpp` (upstream ENHANCEMENTS.md G1.10) shadows RAM, scratchpad,
  GPRs and GTE registers. The safety rule is that a shadow is believed only after validating it against the actual
  packet word. Tolerance clamp is 0.5 px.
- **Coverage:**
  - Full dataflow coverage needs the codegen variant (`PSX_PGXP_VARIANT=ON`, `-DPSX_PGXP=1`, about 47 hook sites).
    Ape Escape census on that variant: 79–90 % dataflow hits.
  - build-dev has `PSX_PGXP_VARIANT=OFF`, so only SWC2 stores and interpreted code feed the engine.
- The Mods package `psx.enhancement.pgxp` exists (default off). Its description says supersampling ≥ 2 is required.
- GL and Vulkan take the float vertices directly and do perspective UVs via `a_q` / `w = 1/q`.

### 1.3 Measured costs (NOTES)
- **C103 (desktop, paced, Miami / Chicago):**
  - Emulation: 0.20–0.28 core; 0.33–0.40 with Extra draw.
  - Pacer: 0.13 core, later cut to about 0.03 by C110.
  - SSAA 2, antialiasing, rewind: each within noise.
  - GL driver thread: idle.
- **C119:** Extra draw costs about 18 % host time (324 → 274 % headless). On a short host (the laptop), per-vblank
  costs (GL, present, SPU) dominate. Whether GL / present is actually the laptop's cost was **never measured**.
- **C178 / C179:** windowed, per Mods option, CPU share of one core: all off 35 %, recording tools 44 %, all on 46 %.
- **GP0 load:** 1219 packets / frame in Miami (1637 with Extra draw), 1573 in NY (2444). That is a light GPU load. The
  cost is in CPU-side submission and synchronization, not in GPU raster.

### 1.4 Driver features that touch the renderer
| Feature | Touchpoint | HW-renderer risk |
|---|---|---|
| Day sun flare (FUN_80046E44) | StoreImage (GP0 C0 → GPUREAD) of a VRAM rect **every day frame** (NOTES C109) | Full readback + GPU drain per frame on GL/VK; the result is read by the guest (must equal native) |
| Sky (C46/C55/C76 domes, sun/moon sprites, glare tile) | Normal GP0 polys, additive semi-transparency | Semi-prim isolation cost (one draw per semi triangle, upstream R2 item 7); affine seams (C76) could improve with perspective UVs |
| Minimap (C12/C154, D2 overmap streaming) | Host `vram_put` → `gr_vram_transfer_in` (driver_chicago.c) + draw-area clip | Backend-agnostic API, fine; upload coalescing matters |
| Extra draw distance (C94/C101) | More prims (+35–55 % GP0 packets) | Batching / submission cost scales with it |
| Low Poly cheat (C170), damage textures (C177 pages), night lights / headlight squares (C18), car glows | Data / guest-side; additive semis | Semis + texture-page overlap tracking |
| Facade affine seams (C67), sky cut lines (C76) | PS1 affine UVs | **Fixed host-side by perspective texturing (PGXP)** |
| F9 snapshots / runner `screenshot` (native) | `gl/vk_renderer_sync_cpu` (driver_personal.c write_native_png) | Works on GL and VK |
| Runner `screenshot_hires` / `present_shot` | GL only; **`present_shot` refuses Vulkan** (debug_server.c) | Vulkan needs a present-shot hook before it can be verified |
| `gpu_frame_*` tools, `gl_coh_ring`, `gl_vram_diff`, `vk_perf`, `frame_perf` | GP0 history + backend diagnostics | Keep, and extend to new paths |
| Savestates / rewind (every 15 frames) / replays | `boot_state.c` reads VRAM via `gr_vram_transfer_out` (full sync); restore restages 1x CPU VRAM | 4 full readbacks / s with rewind; upscaled detail is rebuilt after restore (one frame) |
| Developer recording tools / heartbeat | Not on the render path | None |

### 1.5 Licences in play
- `psxrecomp` (runtime): **PolyForm Noncommercial 1.0.0**. `driver_personal`: **GPL-3** (public repo
  Metalproz/driver-8-cities). Runtime changes ship as `driver_personal/runtime_patches/*.diff`.
- Code that goes into the runtime must therefore be **clean-room or permissive** (MIT / ISC / BSD / zlib). GPL code in
  the runtime would conflict with PolyForm NC. Upstream made the same call for PGXP (G1.10: "NO code was ported";
  DuckStation and Beetle were used only as black-box behaviour references).

### 1.6 Suspected defect (verify before stage S4)
`main.cpp` runs `mod_runtime_activate_plugins()` (l. ~13764). The PGXP mod's activation calls
`gte_geometry_correction_set(1)`. Later, l. ~13996 calls `gte_geometry_correction_set(g_video_geometry_correction)`
from `settings.toml`, and build-dev's value is `false`. That probably switches the "PGXP Precision" Mods option back
off. One runner check settles it: Mods PGXP on, settings off, then `geom_correction` census.

## 2. Research

### 2.1 DuckStation (CC BY-NC-ND 4.0 since Sept 2024: study only, no code, no derivatives)
- **Device layer:**
  - `src/util/gpu_device.h` is a `GPUDevice` abstraction over D3D11, D3D12, Vulkan, OpenGL and Metal.
  - Pipelines are created from a `GPUPipeline::GraphicsConfig` value struct and kept in an on-disk pipeline cache
    (`OpenPipelineCache`).
  - The HW renderer **pre-creates its whole pipeline matrix** at init
    (`m_batch_pipelines[2][2][2][tex modes][5][5][2]`), so draw time never creates pipelines.
  - Streaming goes through persistent stream buffers: `MapVertexBuffer` / `MapUniformBuffer` hand out a pointer into a
    persistently mapped ring.
- **Threading:**
  - The CPU thread builds `VideoThreadCommand`s (`GPUBackend::NewDrawPolygonCommand`, `NewReadVRAMCommand`, …;
    `video_thread.cpp`) and pushes them into a FIFO.
  - The video thread owns the device and the GPU_HW backend. Its design note: "Only static methods should be called
    on the CPU thread."
- **VRAM:**
  - The VRAM texture is a GPU-local render target at scale. Alongside it: a depth texture (mask bit + PGXP depth) and a
    `m_vram_read_texture` copy used for sampling.
  - Two dirty rects, `m_vram_dirty_draw_rect` and `m_vram_dirty_write_rect`. When a textured draw's page or CLUT
    overlaps one of them, the backend refreshes the read texture (`UpdateVRAMReadTexture`) instead of using
    per-pixel barriers.
  - `ReadVRAM` → `DownloadVRAMFromGPU` flushes, **downsamples only the requested rect** (even-aligned) and copies it
    through a download texture.
  - Optional hash-based texture cache (`gpu_hw_texture_cache.cpp`), used for replacement and dumping.
- **Scale:** `clamp(scale, 1, max_texture_size / 1024)`, i.e. 16x on 16384-texel GPUs. Adaptive and box downsampling
  modes are available.
- **Colour:** `GPUDitheringMode` = Unscaled, Unscaled (shader blend), Scaled, Scaled (shader blend), True Color,
  True Color (Full).
- **Filters:** Nearest, Bilinear, JINC2, Monotonic Cubic, Adaptive Diagonal, DCCI, xBR, Sharp Bilinear. Each has a
  "No Edge Blending" variant (binary alpha), and there is a separate sprite filter. **No SaBR / xBRZ** as texture
  filters: those are post-process presets.
- **PGXP:** `cpu_pgxp.cpp`. Options: CPU mode, vertex cache, depth buffer (re-sorts by real depth), texture correction,
  colour correction, preserve projection precision.

### 2.2 Beetle PSX HW (libretro): the most reusable source
- **parallel-psx** (Themaister) is **ISC** (`parallel-psx/COPYING`). It is now **folded into
  `rhi/rhi_lib_vulkan.c`, SPDX MIT**, about 1 MB of C, last commits 2026-11-01. Features:
  - an FBAtlas tracking 8x8-block hazards in the 1024x512 VRAM, so blits and draws into different regions avoid
    full stalls;
  - upscaling, MSAA, adaptive smoothing, full mask-bit emulation;
  - PGXP float vertices with w;
  - the HD texture tracker (`rhi_tt.c`);
  - Internal Color Depth modes (Native / 16 bpp / 32 bpp) with dithering applied at draw time, independent of colour
    depth.
- Recent commits are exactly our concern: "measure a savestate without reading VRAM back", "vulkan: flush and
  invalidate only the bytes the host touched", "gl: resolve only the tiles a frame wrote".
- `rhi/rhi_upscaler.c` is MIT.
- `rhi_lib_gl.c` came from the Rustation GL port. No SPDX header was seen; treat it as GPL (study only).
- The Beetle core (mednafen) and its `pgxp/` folder (iCatButler) are **GPL-2+**: study only for the runtime.
- Coupling: the renderer is written against libretro (`libretro_vulkan.h` context negotiation, frontend-owned
  swapchain) and mednafen's `gpu.h`. A direct drop-in into our SDL frontend is not possible without a sizeable shim.

### 2.3 Filters: licences
| Filter | Source | Licence | Usable in the runtime |
|---|---|---|---|
| Bilinear, sharp bilinear, bicubic | own | — | yes (exists) |
| xBR-lv2, 2xBRZ/4xBRZ shader ports (Hyllian) | libretro slang-shaders | **MIT** | yes, with notice |
| xBRZ C++ original (Zenju) | — | GPL-3 | no (clean-room only) |
| SaBR v3.0 (Joshua Street, partly from Hyllian 5xBR) | libretro slang-shaders | **GPL-2+** | no; use a clean-room equivalent or MIT xBR |
| JINC2 (libretro, Hyllian) | slang-shaders | MIT (verify the file header at port time) | likely |

## 3. Request vs reality (items that need re-interpretation)
1. **"Offload transformation (GTE) to the GPU."** Not feasible. The recompiled code needs each GTE result on the
   CPU immediately (culling, OT depth, AI and collision use the projections). A GPU round trip per GTE op would cost
   far more than the operation itself; no emulator does this. The GPU-side piece of "transformation" is PGXP: float
   positions plus w carried into the vertex buffer. That exists and needs the coverage work in S4.
2. **"1 MB VRAM as a host-visible coherent, persistently mapped atlas."** A render target in host-visible memory is
   linear and uncached: rendering into it is slow on a discrete GPU, and on an Intel iGPU it loses tiling and
   compression. DuckStation and Beetle both keep VRAM GPU-local and put persistent mapping on the **upload, vertex and
   readback rings**. Stalls are avoided with dirty-rect or hazard tracking, not with coherent mapping. The plan does
   exactly that. The Vulkan backend already maps its vertex buffer persistently; GL can do the same via
   `ARB_buffer_storage` when available.
3. **"16x = 8K."**
   - Render target memory is about 4 MB × S² (RGBA8 + D24S8): 2x 16 MB, 4x 64 MB, 8x 256 MB, 16x about 1 GB, plus
     the read copy.
   - Driver displays 320x240, so 16x shows as 5120x3840. "8K" (4320 lines) would need 18x.
   - 16x is a desktop-GPU option. On the laptop's Intel iGPU, 2x–4x is realistic.
   - Cap the scale at `min(16, max_texture_size / 1024)` and the user's choice.
4. **"Vulkan + D3D12 or GL 4.3 fallback in the same wrapper."** The facade is that wrapper. Vulkan exists, and GL
   exists as GLSL 330 and is what the user plays. A D3D12 backend would be a third GPU backend to keep correct, with
   no device in the user's set that has D3D12 but lacks both Vulkan and GL. Recommendation: Vulkan primary, existing
   GL as the fallback, with GL 4.3/4.4 features (buffer storage, compute) used opportunistically.
5. **"Eliminate vertex snapping and affine warping."** Holds only for PGXP-covered geometry. HUD, 2D and sprites stay
   native by design (validation). Polygons whose vertices the guest rebuilds with integer math need `cpu_mode`.

## 4. Options

### A. Integrate Beetle's MIT Vulkan renderer (parallel-psx lineage) as a fourth backend
- **Pros:**
  - Mature and feature-complete: hazard atlas, upscaling, MSAA, colour modes, dithering, HD textures.
  - Permissive licence; the PGXP vertex path already exists in it.
- **Cons:**
  - About 1 MB of foreign C tied to libretro context negotiation and mednafen's GPU structs.
  - Needs a shim for the swapchain/present, our `gr_*` semantics, mask and stencil conventions, the wide compositor,
    savestate restage, the debug server and the runner hooks.
  - Vulkan-only, so GL stays separate anyway.
  - Two Vulkan backends in one exe, and every Beetle update becomes a merge job.
- **Effort:** many steps (vendor + shim, present glue, facade adapter, diagnostics, verification).
- **Risk:** high (two VRAM-coherency models to reconcile).

### B. Evolve the existing GL + Vulkan backends toward DuckStation's architecture (**recommended, as "B+"**)
- **Pros:**
  - Smallest diff on code the user already plays.
  - Keeps every tool: `screenshot_hires`, `gl_coh_ring`, `gl_vram_diff`, `vk_perf`, savestate restage,
    netplay dual-raster.
  - Each gap is a contained step behind a switch.
  - Clean-room, so no licence questions. Borrow from Beetle's MIT code where useful (with notice) and Hyllian's MIT
    shaders.
- **Cons:**
  - Runtime changes live in `runtime_patches` diffs against upstream psxrecomp (merge work on framework bumps). They
    could be offered upstream.
  - Vulkan needs parity and perf work first (upstream R2/R3 YELLOW).
- **Effort:** about 7 stages (section 5), each user-testable.

### C. New renderer from scratch modelled on DuckStation (GPUDevice + GPU_HW clone)
- **Pros:** cleanest architecture on paper.
- **Cons:** re-implements what the facade, GL and Vulkan already do (mask stencil, pack / render-to-texture, wide
  compositor, FMV present, diagnostics); highest effort; licence demands strict clean-room discipline against a
  CC BY-NC-ND reference. No advantage over B.

### Recommendation
**B+** = option B, borrowing permissive pieces from A where they save work. The A pieces worth borrowing:
- the FBAtlas idea (8x8 hazard blocks) if the dirty-rect union proves too coarse;
- the colour-mode and dither semantics as specified in Beetle's `rhi/README.md`;
- the MIT upscaler.

Deliver it as **one new Mods option**, for example package `driver.gpu` or a runtime-builtin
`psx.enhancement.hwrender`. Feature "GPU renderer (enhanced)", default off, with these options:
- backend: auto / vulkan / opengl;
- internal scale: 1–16, capped per device;
- PGXP: on/off, cpu_mode;
- colour: native / 16-bit dithered / true colour;
- texture filter;
- sprite filter.

Its activation plugin runs before `gpu_init` (activation order already allows that). It sets the video overrides
through a new `psx_mod_set_video_overrides(...)` hook, and those must win over `settings.toml` (this also fixes the 1.6
pattern). When the option is off, nothing changes: today's `settings.toml` drives the renderer exactly as now.

## 5. Staged plan (each stage user-testable; option OFF by default; Infrastructure implements)

| Stage | Content | Verification | Main risks |
|---|---|---|---|
| **S0 Measure** (no code; Infrastructure on devtest copies, never while the user plays) | Host-time split per frame: emulation / GP0+backend submit / `ensure_cpu` readbacks / present-swap / pacer. Run for SW / GL / VK at 1x and 2x on the desktop, plus the laptop if the user runs a provided script. Count full readbacks per frame (`gl_coh_ring` ENSURE events, `vk_perf`) in Miami day vs night and Chicago day. Check whether Driver boots and drives on `renderer = "vulkan"` at all. Settle the 1.6 PGXP override suspicion. | Numbers table into NOTES C198 | None (read-only) |
| **S1 Option shell + Vulkan parity at 1x/2x** | New Mods package and activation hook (`psx_mod_set_video_overrides`). Fix Vulkan gaps found in Driver (sky additive semis, glows, minimap clip, FMV, menus). Add a Vulkan `present_shot` hook so the runner can verify. Auto-fallback to GL, and to SW if GL also fails. | Frame-aligned VRAM diffs VK vs GL vs SW at 1x (`gl_vram_diff` / frameshot), runner screenshots in all 8 cities day + night + rain, menus and FMV; FPS / host CPU desktop + laptop | Upstream VK perf issues (per-submit cost); Intel Vulkan driver quirks → GL fallback must be seamless |
| **S2 Readback + VRAM tracking** | Rect-limited readback: flush, downsample only the requested rect at native, read it back (no full 1 MB `glReadPixels` / staging allocation per read). Persistent readback / staging rings (GL `ARB_buffer_storage` where available, VK mapped ring). Rewind / savestate capture uses the same path, or a dirty-row incremental path (`gpu_vram_dirty` exists). | Readbacks per frame → rect-sized; sun flare still identical (guest-read values equal SW at 1x); savestate / rewind / replay restore checks | Mid-frame read ordering (pack before read), mask-bit fidelity |
| **S3 Video thread** (only if S0 shows submit / present cost is significant on the laptop) | DuckStation-style split: gpu.c stays on the emulation thread and emits a command FIFO; the backend plus present run on a render thread. Guest-visible sync points (GPUREAD, GPUSTAT busy bits, savestate) wait on a fence. | Host time per frame on the laptop; no deadlocks in hang_hunt; rewind / savestate / F9 snapshots; netplay path untouched (stays single-threaded) | Largest change: ordering bugs, shutdown, the SDL / GL context must move to the render thread; GL contexts are thread-bound |
| **S4 PGXP for Driver** | Build Driver with `PSX_PGXP_VARIANT=ON` (codegen hooks); measure hook overhead (feature off vs base); coverage census per city (`geom_correction` → `pgxp` object); enable via the new option (ensures settings no longer override it). Optional later: PGXP depth buffer (risky with OT-sorted scenes). | Windowed `screenshot_hires` A/B at 2x (headless has no hi-res surface), spots c67 facades + C76 sky lines + bridges; HUD / minimap must be pixel-identical (native path) | Hook overhead on a short host; codegen regen of a patched exe (exe_patches interplay); seams near uncovered geometry (tolerance 0.5) |
| **S5 Scale up to 16x + colour modes** | Lift caps 4 → `min(16, max_tex/1024)` (GL / VK / SW clamp in main.cpp) with a memory estimate shown to the user; downsample filter for present. Colour modes: native (today), 16-bit + PS1 dither (faithful, unscaled or scaled), true colour (8-bit kept through render-to-texture: sample the RGBA8 surface instead of re-quantized R16UI when the source was GPU-drawn). | 1x dither on vs SW reference with dither (needs a SW dither path or a captured reference); night gradients / fog bands A/B; VRAM use and FPS at 4x / 8x on the desktop, 2x / 4x on the laptop | Memory on the iGPU; true colour vs guest readback (readback must still re-quantize to 15-bit) |
| **S6 Texture filters** | Shader filters at sample time for both backends: bilinear (exists), JINC2, xBR (MIT Hyllian ports), each with "no edge blending" (binary-alpha) variants for cutout textures (trees, fences, glows). Separate sprite / 2D filter (HUD stays nearest by default). SaBR only as a clean-room equivalent or skipped (GPL-2+). | Spot screenshots (trees, fences, signs, road markings, minimap, HUD), FPS at 2x / 4x on the laptop | CLUT-indexed sampling cost (4–9 CLUT decodes per pixel); halos on transparent texels |
| S7 (not recommended) | D3D12 backend | — | Third GPU backend with no user-visible gain |

### S3 design + decision (Infrastructure #22, 04.11., C201; numbers in NOTES 'C201')
- **Design (if built):** Vulkan only (GL contexts are thread-bound; GL users move to Vulkan). The gr_* facade
  (gpu_render.c) gets a deferred mode: an SPSC ring of fixed records {op, args} + copied payloads (VRAM uploads are
  copied at enqueue, the software VRAM is never read by the render thread); one render thread owns the VkDevice / queue
  and the swapchain and replays the records on the real backend. Calls that return data (gr_vram_read /
  transfer_out = StoreImage, render_display, vk_renderer_sync_cpu, savestate restage, present_shot, scale / settings
  changes, shutdown) flush and wait. Present = a record carrying the display rect + an OSD snapshot; at most 2 frames
  in flight (back-pressure), so latency grows by at most one frame. The Beetle variant keeps its software rasterizer
  (guest authority) on the emulation thread and defers only the library calls. Determinism: the guest never sees the
  render thread (GPUSTAT / GPUREAD timing is emulated in gpu.c; every guest-visible read is synchronous), so replays /
  rewind stay exact by construction; tests c190_replay + rewind_loop + hang_hunt.
- **Bound from the numbers (host_prof, desktop + laptop simulation):** a render thread can only take the renderer's
  share of the emulation thread (backend part of gpu_cmd + present). With the developer recorders off (normal play)
  that share is ~1 % of wall for OpenGL, ~7 % for ours, ~7 % for Beetle (mostly its software rasterizer, which stays
  the guest authority on the emulation thread anyway); guest code is 21-31 %. The large 'present' costs seen in every
  S0 row so far were the debug server's display ring (full VRAM readback per vblank on GL / ours, only with
  --debug-port / dev-mode) and, on the laptop, a background (throttled) game window.
- **Recommendation (Strategy / user decide): S3 no-go.** Re-open only if the laptop's C201 profile (recorders off,
  window in front, Uncap on) shows present + gpu_cmd >= 25 % of the emulation thread while EMU stays < 97 %. Ours'
  per-present drain (flush + vkQueueWaitIdle in vk_renderer_present_vram, ~5 % here) stays an S2 item.

Order rationale: S0 decides whether S3 is needed and where the laptop's time goes. S1 and S2 are the foundation that
every later stage is verified on. S4 delivers the biggest visible win and is mostly done upstream. S5 and S6 are
quality options.

### Cross-cutting rules
- **PS1 goal (M8):** host-only by nature. No guest code or data changes and no exe patches; the PS1 path is
  unaffected. Add one line to the NOTES host-only list.
- **Determinism:** guest-visible results (GPUREAD, GPUSTAT, savestate VRAM) stay at native 15-bit regardless of
  scale, colour mode or filter. Replays are input-driven, so they are unaffected. The sun-flare read must return the
  same values as software at 1x: S2 check. PGXP and upscaling can shift coverage by a pixel, but that changes only the
  hi-res surface, not the native readback.
- **Off means off:** with the option disabled, `settings.toml` `[video]` and all code paths behave as today (pixel
  identity vs the current build at the S1 gate).
- **Runtime patches:** all changes go to `driver_personal/runtime_patches` as a separate diff section (C198) so they
  can be re-applied or offered upstream.
- **Testing:** devtest copies only, one run per change at the touched spot. Probes to the user per stage. build-dev
  only after an approved probe (standing go).

## 6. Decisions for the user (with recommendation)
1. **Approach:** B+ (extend the existing GL / Vulkan renderer, clean-room plus MIT borrowings) vs A (integrate
   Beetle's MIT Vulkan renderer). **Recommend B+.**
2. **Fallback API:** keep the existing OpenGL as the fallback instead of building D3D12. **Recommend GL, no D3D12.**
3. **Option shape:** one new Mods option "GPU renderer (enhanced)", default off, holding backend / scale / PGXP /
   colour / filter sub-options. When it is on, it wins over the launcher's video settings. **Recommend yes.**
4. **Licence policy:** runtime code stays clean-room or permissive; SaBR (GPL-2+) and original xBRZ (GPL-3) are
   replaced by MIT xBR / JINC2 or a clean-room equivalent. **Recommend yes.**
5. **Start:** S0 measurement first (no code), including one laptop run by the user with a provided script; S3 (video
   thread) only if S0 shows the cost is in submit / present. **Recommend yes.**
6. **Scale ceiling:** offer up to 16x where the GPU allows, with a memory warning; laptop default 2x.
   **Recommend yes.**

## 7. First stage proposal: S0 (for Infrastructure; no code, devtest only, no user game running)
1. Desktop:
   - Runner on `devtest/<infra>` with build-dev's settings, Miami day, Miami night, Chicago day, Extra draw on.
     Renderers SW / GL / VK at 1x and 2x.
   - Record `frame_perf`, `gl_coh_ring` (ENSURE count per frame), `vk_perf`, and `hostprof.py` thread samples
     (emulation vs GL / VK calls vs swap vs pacer).
   - Run 60 s paced windowed plus 60 s headless unpaced.
2. VK smoke test: Driver boot → Take a Ride in all 8 cities on `renderer = "vulkan"`. Record crash / visual diffs
   versus GL (`gl_vram_diff`-style frame diff).
3. PGXP override check (1.6): Mods PGXP on, settings off → `geom_correction` census hits > 0?
4. Laptop: Strategy asks the user to run one provided script while not playing (C119 open point: "is GL / present
   the laptop's cost?").
5. Output: a numbers table in NOTES C198, plus a go / no-go for S3 and confirmation of the S1 / S2 scope.

## Sources
- Runtime: `psxrecomp/runtime/src/{gpu.c,gpu_render.c,gpu_gl_renderer.c,gpu_vk_renderer.c,gte.cpp,pgxp.cpp,
  mod_builtin_pgxp.c,main.cpp,debug_server.c,boot_state.c}`, `psxrecomp/ENHANCEMENTS.md` (R2/R3 Vulkan, G1.x PGXP),
  `psxrecomp/LICENSE`.
- Project: `chicago/NOTES.md` (C103, C109, C119, C154, C67, C178/C179), `ROADMAP.md` C198, `build-dev/settings.toml`
  `[video]`, `build-dev/CMakeCache.txt`.
- DuckStation (read for study, CC BY-NC-ND 4.0): https://github.com/stenzek/duckstation (`src/core/gpu_hw.h`,
  `gpu_hw.cpp` ReadVRAM / CalculateResolutionScale, `gpu_backend.h`, `video_thread.cpp`, `src/util/gpu_device.h`,
  `src/core/settings.cpp` filter / dither lists). Licence change:
  https://gamingonlinux.com/2024/09/playstation-1-emulator-duckstation-changes-license-for-no-commercial-use-and-no-derivatives
- Beetle PSX HW: https://github.com/libretro/beetle-psx-libretro (`rhi/README.md`, `rhi/rhi_lib_vulkan.c` SPDX MIT,
  `rhi/rhi_upscaler.c` MIT, `parallel-psx/COPYING` ISC); Debian licence review:
  https://dfsg-new-queue.debian.org/reviews/libretro-beetle-psx
- Shaders: https://github.com/libretro/slang-shaders (`edge-smoothing/sabr/shaders/sabr-v3.0.slang` GPL-2+,
  `edge-smoothing/xbrz/shaders/2xbrz.slang` MIT Hyllian).
