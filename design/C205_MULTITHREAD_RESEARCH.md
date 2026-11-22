# C205 – Multi-threading research: what can leave the emulation thread (for Infrastructure)

Author: C205 research agent (Opus, research only), 2026-11-05. No code, build or setting changed; no game run.
Extends design/C202_EMU_SPEED_RESEARCH.md (its §5 "multi-core options" and §8 item 6) and the C198 S3 decision in
design/C198_GPU_RENDERER.md; it does not repeat them. Profile numbers are from NOTES 'C202' (Infrastructure #23).
Licences: our runtime = PolyForm Noncommercial. DuckStation = CC BY-NC-ND 4.0; SwanStation, Mednafen/Beetle core,
pcsx_rearmed, Dolphin, PCSX2, N64ModernRuntime = GPL-family. All of them: **ideas only, never code** (§5).

---

## 1. For the user (plain language)

- **What other emulators do with many cores:** every PS1 emulator (DuckStation, Beetle/Mednafen, SwanStation,
  pcsx_rearmed, PCSX-Redux) still runs the emulated PS1 processor on **one** core. What they move to other cores is
  the **picture drawing**: the emulator writes "draw this triangle" notes into a queue, and a second thread (the
  "GPU thread" / "video thread") draws them and shows the frame. The main core only waits when the game asks to
  *read back* pixels it drew. DuckStation has this on by default; pcsx_rearmed has "Threaded Rendering = auto";
  PCSX2 and Dolphin do the same for their consoles' graphics chips.
- **Why one core still matters:** the PS1 has one processor and Driver's code is one long chain where each step needs
  the step before. The sound chip, timers and CD drive must stay in lock-step with it, or replays and saved games stop
  matching. Nobody splits that chain; not us, not DuckStation.
- **What we can realistically move off the main core:**
  1. The hidden 1x "shadow" picture the Beetle renderer keeps for the game's own pixel reads, plus the Beetle
     renderer's own work and the "show the frame" step: about **one fifth of the main core's work** in Beetle mode.
     That means up to ~20-30 % more emulated-CPU speed headroom with the same main core (the laptop benefits most).
  2. Building graphics effects ("pipelines") no longer needs to stutter the game the first time an effect appears
     (saved to disk after the first run).
  3. Later, the same for our own Vulkan renderer (~7 %).
  What we cannot move: the game logic, the sound chip's work (the game reads its results), the CD drive.
- **What stays the same:** game behaviour, replays, savestates and rewind stay bit-for-bit identical. Every step is
  behind a switch and can be turned off.

---

## 2. Findings per emulator / technique

Legend: **[code]** = read in source (downloaded to `D:/recomps/refs/c205_research/<name>/`, ideas only);
**[web]** = only online text.

### 2.1 DuckStation (CC BY-NC-ND) [code: duckstation/video_thread.h, video_thread_commands.h, gpu_backend.cpp/.h, gpu.cpp, gpu_hw.cpp, settings_now.h, cdrom_async_reader.h]
- One **video thread** owns the whole backend: rendering (hardware or software), presentation, settings changes,
  savestate VRAM load/save. The CPU thread keeps the GPU state machine (GP0 parsing, GPUSTAT, timing) and pushes
  typed commands into a ring: fill / update / copy / read VRAM, set drawing area, update CLUT, polygon, precise
  polygon (PGXP), rectangle, line, submit frame, load/save state, reconfigure, async calls
  ([video_thread_commands.h](https://github.com/stenzek/duckstation/blob/master/src/core/video_thread_commands.h),
  [video_thread.h](https://github.com/stenzek/duckstation/blob/master/src/core/video_thread.h)).
- Defaults: `gpu_use_thread = true`, `gpu_max_queued_frames = 2` (the CPU thread blocks on a semaphore only when more
  than 2 frames are queued) ([settings.h](https://github.com/stenzek/duckstation/blob/master/src/core/settings.h),
  [gpu_backend.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/gpu_backend.cpp)).
- **Readback = push a "read VRAM" command and sync** (spin-wait) ([gpu.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/gpu.cpp), `GPU::ReadVRAM`).
  With the software renderer, *or* with the option "use software renderer for readbacks", the read is only a
  **thread drain**: the CPU-side VRAM is already the authority once the queue is empty.
- **Closest analogue to our Beetle dual raster:** `gpu_use_software_renderer_for_readbacks` /
  `..._for_memory_states` make the hardware backend also run the software rasterizer **on the video thread**, so
  readbacks and rewind/runahead states come from the CPU VRAM without a GPU download
  ([gpu_hw.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/gpu_hw.cpp) `ShouldDrawWithSoftwareRenderer`).
  This is exactly item 1 below: our shadow raster belongs on the same thread as the HW backend.
- Threaded presentation (a separate present thread) was **removed in 2024**: worse frame pacing, superseded by the
  GPU thread presenting itself ([commit "Purge threaded presentation"](https://git.morozoff.pro/aiden/duckstation/commit/1c1b82ed66d72ce5c4e1501d3671cec853c1b958)).
  Lesson: present from the render thread, not from a third thread.
- CD: an async reader thread with configurable read-ahead sectors and optional precache to RAM
  ([cdrom_async_reader.h](https://github.com/stenzek/duckstation/blob/master/src/core/cdrom_async_reader.h)). SPU
  runs on the CPU thread; only host audio output is on the audio backend's thread.

### 2.2 SwanStation (GPL-3, DuckStation 2020-21 fork for libretro) [code: swanstation/gpu_backend.cpp/.h, gpu_sw.cpp]
- The software renderer runs on a GPU thread fed by a 4 MB SPSC ring; the thread is woken only after 256 bytes of new
  commands (fewer wake-ups), sync spins ~16k iterations before sleeping
  ([gpu_backend.h](https://github.com/libretro/swanstation/blob/main/src/core/gpu_backend.h)).
- Sync points: every `ReadVRAM` and **once per frame** at `UpdateDisplay` (it presents from CPU VRAM)
  ([gpu_sw.cpp](https://github.com/libretro/swanstation/blob/main/src/core/gpu_sw.cpp)). So its gain is the overlap of
  rasterising frame N with the game logic of frame N+1. In our Beetle mode we present from Beetle's GPU image, so even
  that per-frame drain is unnecessary.

### 2.3 pcsx_rearmed (GPL-2+/LGPL-2.1+) [code: pcsx_rearmed/gpu_async.c, gpu.c]
- New async GPU (notaz, 2025): core option "Threaded Rendering", default **auto** = on with ≥ 2 cores
  ([libretro_core_options.h](https://github.com/libretro/pcsx_rearmed/blob/master/frontend/libretro_core_options.h)).
- Ideas worth taking ([gpu_async.c](https://github.com/libretro/pcsx_rearmed/blob/master/plugins/gpulib/gpu_async.c)):
  (a) **GPU timing is summed on the emulation side** while queuing, so guest-visible timing never depends on the
  thread; (b) cheap state-only commands (E1-E6 registers) are applied inline when the queue is idle, so they do not
  wake the thread; (c) **partial scanout sync**: it keeps a short history of drawing areas with their queue positions
  and, at display time, waits only up to the last queued draw that overlaps the displayed rectangle (with double
  buffering usually: no wait at all); (d) VRAM→CPU and CPU→VRAM transfers break the batch and sync.

### 2.4 Beetle PSX HW / Mednafen [web + C202 doc]
- The core itself is single-threaded (no threading core option in
  [libretro_core_options.h](https://github.com/libretro/beetle-psx-libretro/blob/master/libretro_core_options.h));
  multi-core use comes from the frontend's "threaded video" (RetroArch `video_threaded`, a frontend-side present
  thread; [RetroPie forum](https://retropie.org.uk/forum/post/225945)). Our vendored `rhi_lib_vulkan.c` (MIT) assumes
  one thread drives it (`bt_lock_queue` is a no-op in our shim), so all of its calls must stay on **one** thread – it
  just need not be the emulation thread.
- The vendored library already supports an **on-disk Vulkan pipeline cache** (`device_pipeline_cache_path`,
  `vkGetPipelineCacheData`), disabled in our shim because `retro_save_directory` is empty
  (`psxrecomp/runtime/beetle_shim/rhi_shim.c:43`). [code, ours]

### 2.5 PCSX2 (GPL) [web]
- MTGS: the EE thread copies GS packets into a ring and never waits except for readbacks / GS memory reads
  ([2007](https://pcsx2.net/blog/2007/graphics-synthesizer-gpus-and-dual-cores), [2009](https://pcsx2.net/blog/2009/thread-counting)).
  MTVU runs VU1 on its own thread with explicit hand-off packets ([2011](https://pcsx2.net/blog/2011/threading-vu1)) –
  possible there because VU1 is a separate processor; the PS1 has none.
- Software GS: "extra rendering threads" split one frame's rasterisation over more threads; returns flatten after
  3-4 ([forum](https://forums.pcsx2.net/Thread-How-many-threads-does-pcsx2-use-or-can-use?pid=294197)). Model for
  item 5 (band-split rasteriser).

### 2.6 Dolphin (GPL) [web]
- Dual core = CPU thread + GPU thread with a FIFO. Plain dual core is **non-deterministic** because the game learns
  of GPU completion when the GPU thread happens to finish; "deterministic dual core" makes the CPU thread act as if
  the work finished instantly and syncs on feedback paths (EFB copies, pokes)
  ([Dolphin forum](https://forums.dolphin-emu.org/Thread-deterministic-dual-core-options)). Our GPU timing is
  emulated in gpu.c independent of raster completion (C92), so we are in the deterministic case by construction.
- "DSP LLE on thread" (audio DSP on a second thread) was a determinism problem for movies/netplay and got
  restricted ([PR #1437](https://github.com/dolphin-emu/dolphin/pull/1437)): evidence that moving a guest-visible
  audio processor to a thread is risky (our SPU: §4 "not recommended").
- Shader stutter: async / background compile and ubershaders
  ([Dolphin blog 2017](https://dolphin-emu.org/blog/2017/07/30/ubershaders/)). For us the cheap equivalent is the
  persistent pipeline cache (item 2).

### 2.7 paraLLEl-RDP / N64 [web]
- Async RDP on Vulkan compute: the CPU only waits at sync opcodes / readbacks; a too-eager "frame start" sync made
  async behave like sync until fixed; async gave ~10 % over sync in the posted table
  ([libretro post](https://www.libretro.com/?p=48721)). Lesson: count and place the waits; one misplaced sync per
  frame erases the gain.

### 2.8 N64Recomp / N64ModernRuntime (static recomp, GPL-3 runtime) [code: n64modernruntime/events.cpp, threads.cpp]
- Thread layout: a **Gfx thread** (RT64 renders display lists), an **SP task thread** (RSP audio tasks), a **VI
  thread** (timing, high priority), and the game's own libultra threads mapped to host threads but **run one at a
  time** (`run_next_thread_and_wait`): the guest is still logically single-threaded
  ([events.cpp](https://github.com/N64Recomp/N64ModernRuntime/blob/main/ultramodern/src/events.cpp),
  [threads.cpp](https://github.com/N64Recomp/N64ModernRuntime/blob/main/ultramodern/src/threads.cpp)).
  This works because it is HLE of libultra with no cycle-exact timing; we emulate the PS1 hardware cycle-exactly, so
  only the "render on its own thread" part transfers to us.

### 2.9 The emulated CPU itself
- Not parallelisable: one in-order R3000, interrupts between any two instructions, memory-mapped devices; QEMU's
  MTTCG maps one host thread per *guest* CPU and is off in deterministic icount mode
  ([QEMU MTTCG](https://www.qemu.org/docs/master/devel/multi-thread-tcg.html)). No PS1 emulator does speculative
  CPU execution.
- **GTE offload: not credible.** GTE ops are 8-23 PS1 cycles (~0.25-0.7 µs) and the next instructions read the
  results; a cross-thread hand-off costs the same order (0.1-1 µs) plus a wait. RTPT batching across a whole model
  would need knowing the guest's next GTE reads ahead of time: not possible without changing guest-visible timing.
- Existing compile threads (our autocompile prepare / watch threads) are the only CPU-side parallelism that fits.

### 2.10 Platform facts used below
- Vulkan: a `VkQueue` (submit, present) must be externally synchronised: one owner thread is simplest
  ([Vulkan spec, threading](https://registry.khronos.org/vulkan/specs/latest/html/vkspec.html#fundamentals-threadingbehavior)).
- OpenGL: a context is current on one thread at a time
  ([Khronos wiki](https://www.khronos.org/opengl/wiki/OpenGL_and_multithreading)) → GL stays on the emulation thread.
- Windows: per-thread EcoQoS opt-out via `SetThreadInformation(ThreadPowerThrottling)`
  ([Microsoft Learn](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-setthreadinformation));
  C201 already does it per process.

---

## 3. Our runtime today: which thread does what (from code)

| Thread | Work | Where |
|---|---|---|
| **Emulation (main) thread** | guest code + cycle model, GTE/PGXP, scheduler/devices (timers, CD-ROM incl. BIN/CHD sector reads + XA decode, MDEC), DMA (OT walk), gpu.c GP0/GP1 + GPUSTAT + PGXP lookup, **the renderer backend** (`gr_*` facade → SW / GL / ours VK / Beetle dual raster), SPU mixing (`spu_render`, batched catch-up in `sdl_audio_pump` at vblank), SDL event pump, OSD, mods frame hooks, rewind capture, debug-server command execution, **present** (GL swap / VK acquire + blit + present, Beetle `vkbeetle_frame` + `beetle_present`), pacer wait | main.cpp `sdl_vblank_present_body` (l. ~7080), present l. ~7880-7940, `sdl_audio_pump` l. 3332, `c201_pacer_wait` l. 55; gpu_render.c; gpu_vk_beetle.c; gpu_vk_renderer.c `beetle_present` l. ~1905 |
| SDL audio thread (SDL-internal) | pulls queued PCM (legacy `SDL_QueueAudio`) or calls the SDL3 stream feed | psx_sdl_audio.cpp |
| Debug I/O thread `psx-dbg-io` + phase sampler | TCP only; commands handed to the main thread (mutex/cond) | debug_server.c l. ~14190, 13518 |
| Freeze heartbeat | watchdog | freeze_heartbeat.c l. 1126 |
| autocompile prepare / watch | code generation pipeline | autocompile.c l. 522, 950, 964 |
| overlay warm / capture writers / startup overlay init | file I/O | overlay_loader.c 1346, overlay_capture.c 1166/1284, main.cpp 12933 |
| hd_texture_pack decode worker | unused by any backend | hd_texture_pack.cpp 1292 |
| Vulkan / GL driver threads | driver-internal | – |

So all emulation **and all rendering and presenting** share one core. The profile of that thread (C202, headless):
cycle model 17 %, SW rasteriser 16.5 % (≈19 % of the thread in the Beetle variant, where it is the 1x shadow raster),
dispatch ~10 %, scheduler/devices ~6 %, memory slow paths ~5 %, SPU 4 %. Renderer share without the shadow raster
(C198 S3 bound, recorders off): OpenGL ~1 %, ours ~7 %, Beetle library ~ a few %.

### 3.1 Every place the main thread touches renderer state (= sync points for a worker)
- **Guest-visible VRAM reads:** GPUREAD / VRAM→CPU (`gr_vram_read`, gpu.c l. 2820); `gpu_read_vram_pixel` (l. 5307);
  mask-check during CPU→VRAM transfer (l. 5338, already "one sync per burst"); `text_xlate.cpp` l. 770 compare.
- **Direct writes into the SW VRAM array from the main thread:** the CPU→VRAM transfer writes `vram[]` word by word
  (gpu.c l. 5348) and `gp0_commit_cpu_to_vram` reads it back (l. 2304); plugin `driver_chicago.c vram_put` (l. 4084,
  R35 slot upload, plus its "check" read). `raster_pixel` / `raster_triangle` (gpu.c l. 3422/3513) have no callers.
- **Presentation from SW VRAM:** 24-bit FMV rows (`gpu_vram_byte`, l. 3020, `gpu_depth24_present_row`), SW-renderer
  present (`gr_render_display[_hires]`), debug `gr_render_display` (debug_server.c l. 8825).
- **State capture / restore:** savestate + rewind (`boot_state.c` l. 120-170, 337: `gpu_get_vram`, `gr_vram_transfer_out`),
  `cosim_state.c`, netplay digest (`netplay_state_digest.c` l. 86) and rollback dirty rows (`gpu_vram_dirty_*`, also
  written by `gpu_sw_renderer.c` l. 640), `vkbeetle_restage_vram`, `vkbeetle_vram_compare` (debug `beetle_vram`).
- **Getters that return renderer state:** `gr_get_draw_area`, `gr_scale`, `gr_texture_filter` (answer from a main-thread
  shadow, no fence).
- **Screenshots:** F9 / runner `present_shot` (VK waits its fence, gpu_vk_renderer.c l. ~1846), native shots.
- **Device-level:** window resize / fullscreen / minimise (swapchain), settings and scale changes, renderer fallback,
  shutdown.

---

## 4. Ranked implementation plan

Common rules for every item:
- **Determinism rule (Dolphin "deterministic dual core"):** no guest-visible value may depend on when a worker runs.
  The worker executes the same `sw_*` / backend calls in the same order on the same VRAM array; every guest-visible
  read happens after a fence that drains everything queued before it; GPU timing stays emulated in gpu.c. Then RAM,
  CPU, GPUSTAT and guest-read VRAM are identical with the worker on or off → replays (c190_replay), rewind, savestates
  and Classic D1 (C61) stay bit-exact by construction; the parity test below proves it.
- **Netplay:** worker forced off (today's single-thread path unchanged; rollback reads VRAM + dirty rows every frame).
- **Switch:** env `PSX_GPU_THREAD=0/1` (default 0 until a probe is approved), plus a log line
  `C205 gpu thread: on (renderer X, core Y)`. Off = byte-identical code path to today.
- **Uncap interplay (C202):** time the emulation thread spends waiting at a fence or for a free ring slot is
  **work, not idle**. It must be booked under `HPROF_GPU` and must NOT feed `host_c202_add_pace`; otherwise a host
  whose worker is the bottleneck would look idle and the Uncap ceiling would climb wrongly.
- **Thread placement (C201):** the worker gets the same priority as the emulation thread, its own EcoQoS opt-out
  (per thread), and a P-core ideal processor different from the emulation thread's. Never park it on an E-core: the
  emulation thread waits on it at fences.
- **PS1-native (Milestone 8):** every item is host-only by nature (the PS1 has a real GPU chip and its own SPU/CD);
  no guest code, data or exe patch changes. Add one line per landed item to the NOTES host-only list.
- **Licence:** design from public behaviour + the ideas in §2; no code from DuckStation/SwanStation/pcsx_rearmed.

### Item 0 (prerequisite, small): measure the sync budget
- Add counters per vblank (always-on, cheap): `gr_*` calls queued-would-be, payload bytes, number of would-be fences
  by reason (GPUREAD, CPU→VRAM start, mask-check, plugin vram_put, FMV, savestate/rewind, debug), and the ring
  position of each fence relative to the frame's last draw. Log via vk_perf / hostprof rows.
- Purpose: decide whether CPU→VRAM transfers can simply fence at their start (if they are few, or happen right after
  DrawSync when the queue is short) or need the staged path (item 1, step c). Driver's sun-flare StoreImage is
  expected once per frame after DrawSync, i.e. after a whole frame of overlap (C198 S0 counted readbacks per frame).
- Test: c202_nm Miami NM=1 and New York NM=1, Beetle 4x; report fences / frame by reason. No behaviour change.

### Item 1 (top): GPU worker thread for the backend in **Beetle** and **software** modes
- **What moves:** all `gr_*` calls after gpu.c's GP0 parse become fixed-size records in an SPSC ring (payload copied:
  CPU→VRAM data, PGXP precise/perspective triangle state). One worker thread replays them on the real backend: in
  Beetle mode **both** the 1x software shadow raster and the Beetle library calls (keeps the library's "one thread
  drives everything" and its uploads read the SW VRAM in order: `bt_flush_dirty`, `bt_vram_transfer_in`); in SW mode
  the SW (SSAA) raster. gpu.c state machine, GPUSTAT, timing, DMA, PGXP lookup stay on the emulation thread
  (DuckStation split).
- **Present moves with it (Beetle):** a "frame" record carries display rect + OSD snapshot; the worker runs
  `vkbeetle_frame` + `beetle_present` (acquire, blit, OSD, `present_shot`, `vkQueuePresentKHR`). The worker owns the
  VkDevice queue. At most **1** present record in flight (back-pressure; DuckStation allows 2; we keep latency ≤ +1
  frame, usually < 1 ms). SDL events stay on the main thread; resize/fullscreen = records.
- **Steps:** (a) ring + worker + fence API, SW backend only (headless benchmark proves throughput + parity);
  (b) Beetle on the worker incl. present; (c) only if item 0 says so: staged CPU→VRAM transfers (main thread writes
  into the existing staging buffer `vram_write_pixels`, the commit is a record; savestate during a transfer = fence +
  apply the partial transfer into the snapshot) – otherwise fence at transfer start; (d) partial display sync à la
  pcsx_rearmed for the SW-present case (draw-area history; wait only to the last draw overlapping the displayed rect).
- **Fences (wait until ring empty):** all §3.1 reads; plugin `vram_put` (or make it a record); savestate save/load,
  rewind capture/restore, netplay switch-on, `beetle_vram`, F9 / runner shots, debug `render_display`, scale/settings
  change, renderer fallback, shutdown. Getters answered from main-thread shadows. Empty-ring fence = one atomic load.
- **Expected share freed:** Beetle 4x: the shadow raster **~19 %** of the emulation thread + the Beetle library
  record/present (a few %), minus enqueue cost (~1-2 %) → **~+20-30 % emulated-CPU headroom** at the same core
  (1 / (1 − 0.19…0.23)). SW renderer at 2x/4x SSAA: more (its raster grows with scale). **Ours 4x: ~0** from this item
  (ours is GPU-authoritative; its record cost is item 4). GL: not touched.
- **Risks:** ordering bugs (a direct `vram[]` access missed → race; mitigate: a debug assert that the ring is empty in
  every `vram[]` accessor when `PSX_GPU_THREAD_CHECK=1`), deadlock at shutdown / device loss, swapchain recreation
  from the wrong thread, frame-pacing change (DuckStation's lesson: present from the render thread, not a third one),
  the C202 Uncap counters (rule above).
- **Effort:** large overall; (a) medium, (b) medium, (c)/(d) small-medium each.
- **Tests:**
  - Parity (new runner `c205_gpu_thread_parity`): STAND benchmark N frames with `PSX_GPU_THREAD=0` and `=1`, compare
    `netplay_state_digest` (RAM + CPU + GPU state + VRAM) at every vblank after a fence: 0 differing frames; Miami day
    (sun flare reads), Chicago night, an FMV, the menu.
  - c190_replay Miami + Chicago inv+nm: 0 differ; rewind_loop Chicago Nightmare 12/12; hang_hunt (deadlocks);
    savestate save/load in driving and mid-FMV; F9 snapshot + runner screenshot; window resize / minimise /
    fullscreen toggle; quit during a level load.
  - Speed: c202_nm STAND=1 NM=0 headless (EMU %, SW renderer) and windowed Beetle 4x at fixed 400 % (thread busy);
    FPS avg / min / seconds < 25 in **New York + Nightmare** and **Miami + Nightmare**, **Beetle 4x and ours 4x**, Uncap
    on (OCFILE = a copy of the user's file); laptop S0 script rows. Expect Beetle busy −15…−20 %, ours unchanged.

### Item 2 (cheap, do alongside item 0): persistent Beetle pipeline cache (+ optional pre-warm)
- **What:** point the shim's `retro_save_directory` to a per-user cache folder (e.g. next to the Uncap memory file,
  per GPU + driver: the library already keys and CRC-checks the blob). Optional later: compile the known pipeline
  permutations on a background thread while the menu runs (requires touching the vendored MIT library: keep it a
  separate, flagged patch).
- **Gain:** 0 % average share, but removes first-use compile hitches – the kind of hitch that once wrote the user's
  Uncap `fail=175` (C202). Also check ours: gpu_vk_renderer.c creates pipelines with `VK_NULL_HANDLE` cache (l. 1378);
  add the same disk cache there.
- **Risk:** none for determinism; a stale/corrupt cache is rejected by the driver header check (delete + rebuild).
- **Effort:** small. **Test:** first vs second start: count pipeline creations and the longest frame in the first
  60 s of Miami Nightmare (vk_perf); the cache file appears; c198_vk_smoke still passes.

### Item 3: present / vsync never blocks the guest (all Vulkan variants)
- Comes for free with item 1(b) for Beetle and with item 4 for ours. Until then, small fix on the main thread: no
  `vkQueueWaitIdle` / fence wait in the per-frame present path except screenshots (ours drains per present: C198 S3
  noted ~5 %). MAILBOX / IMMEDIATE are already preferred (l. 854); on a GPU that only offers FIFO the present
  blocks the guest, which the worker removes.
- **Gain:** ours up to ~5 % of the thread; Beetle < 1 % (65-85 µs per frame) but removes window-move / compositor
  stalls from the guest timeline. **Risk:** low (host-only). **Effort:** small (ours' drain) / part of items 1, 4.
- **Test:** vk_perf present µs per frame; c202_nm windowed while moving the window (no Uncap miss logged).

### Item 4: ours-Vulkan record + present on the worker (only if "ours" stays a user variant after the C198 A/B)
- **What:** the same ring/worker; the worker owns ours' command recording, the ~165 submits/frame and present.
  Readbacks (`vk_renderer_sync_cpu`, StoreImage) remain fences (they already stall today; S2's rect-limited readback
  is what makes them cheap). Do C198 S2 (batching, persistent staging) first – it shrinks the share this item moves.
- **Expected share freed:** ~7 % (C198 S3 bound; recorders off). **Risk:** medium (more state than Beetle).
  **Effort:** medium after item 1. **Test:** as item 1 with ours 4x; c198_vk_smoke.

### Item 5 (only if the worker becomes the bottleneck): band-split software rasteriser
- **What:** inside the worker, split VRAM rows into N bands (2-4 helper threads); each band thread replays **all**
  primitives in order, clipped to its rows (PCSX2 software-GS model). Same order per pixel → bit-exact.
- **When:** item 0/1 counters show the emulation thread waiting at fences or on a full ring (SW renderer at 4x SSAA,
  laptop). **Gain:** the worker's raster time / N; nothing on the emulation thread unless it was waiting.
  **Risk:** low for determinism, medium for overhead on tiny PS1 primitives. **Effort:** medium.
- **Test:** parity runner (digest identical), worker busy % in hostprof, laptop S0 rows.

### Item 6 (minor): rewind/savestate copy off the frame
- Rewind captures a raw ~3 MB state every 15 frames (psx_rewind.c `do_capture`, no compression): already cheap. With
  item 1 it costs one fence per capture. A worker could build the thumbnail and ring entry from a copy. **Gain:**
  < 1 %. **Effort:** small. Only if rewind shows up in hostprof.

### Not recommended (with reasons)
- **SPU mixing on a thread:** `spu_render` (4 %) writes guest-visible state: IRQ9 via the SPU-RAM address compare on
  ADPCM fetches and reverb work-area stores, ENDX/status, capture buffers and the reverb work area in SPU RAM
  (spu.c l. 386-650, 1212-1235). Only the final volume/sum + host resample is host-only (< 2 %) and the host output is
  already on SDL's audio thread. Dolphin's DSP-on-thread determinism trouble is the warning (§2.6).
- **CD read-ahead / decompression thread:** our disc is BIN/CUE (OS page cache; CHD only if the user switches); sector
  reads are small and paced by the emulated drive. Add an HPROF zone around `iso_reader` reads first; build a
  read-ahead thread (DuckStation-style) only if it shows ≥ 2 %.
- **OpenGL on a thread:** GL contexts are thread-bound; GL's renderer share is ~1 %.
- **GTE offload / speculative or parallel R3000:** §2.9.
- **A separate present thread (third thread):** DuckStation removed it for pacing; present from the worker instead.

### Where the bigger single-thread pool still is
Items 1-4 free at most ~25-30 % of the emulation thread (Beetle) or ~7-12 % (ours). The cycle model (17 %) and
dispatch (~10 %) stay on the emulation thread whatever we thread; C202 research items 3, 4 and 7 (IRQ attention
flag, O(1) dispatch, block-level cycle accumulation) remain the complementary, exact path, and they combine with
item 1.

---

## 5. Licence notes
- Our runtime: PolyForm Noncommercial (psxrecomp/LICENSE). Beetle RHI library + upscaler: MIT/ISC (vendored, keep
  notices); our shim and clean-room shaders: ours.
- **DuckStation (CC BY-NC-ND 4.0):** no derivatives: ideas only, never code, never translated code. The command list,
  queued-frame limit and "sync on readback" are general techniques (also in SwanStation/pcsx_rearmed/PCSX2/Dolphin).
- **GPL / LGPL (SwanStation GPL-3, pcsx_rearmed GPL-2+/LGPL-2.1+, Mednafen/Beetle core GPL-2, Dolphin GPL-2+,
  PCSX2 GPL-3, N64ModernRuntime GPL-3):** ideas only. The partial-scanout-sync idea (§2.3) must be re-designed from
  the description, not from the file.
- Downloaded reference copies (read-only, untrusted data, not built or run):
  `D:/recomps/refs/c205_research/duckstation/` (video_thread.h/.cpp, video_thread_commands.h, gpu_backend.h/.cpp,
  gpu.cpp, gpu_hw.cpp, settings_now.h, cdrom_async_reader.h), `.../swanstation/` (gpu_backend.h/.cpp, gpu_sw.cpp,
  gpu_sw_backend.cpp), `.../pcsx_rearmed/` (gpu_async.c/.h, gpu.c/.h), `.../n64modernruntime/` (events.cpp,
  threads.cpp). Online only: PCSX2, Dolphin, paraLLEl-RDP, Mednafen, QEMU, Microsoft, Khronos pages linked above.
  Our own code read: psxrecomp/runtime/src gpu_render.c, gpu_vk_beetle.c, gpu_vk_renderer.c, gpu.c, main.cpp,
  spu.c, psx_sdl_audio.cpp, psx_rewind.c, iso_reader.cpp, debug_server.c, boot_state.c; beetle_rhi/rhi_lib_vulkan.c;
  driver_personal/driver_chicago.c.
