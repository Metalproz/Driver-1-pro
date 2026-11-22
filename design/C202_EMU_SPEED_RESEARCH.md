# C202 – Emulation speed research (outside knowledge for Infrastructure #23)

Author: Emu speed research agent (Opus, research only), 2026-11-05. No code changed, no game run.
Scope: why other PS1 emulators and static recomps are cheap, what that means for our psxrecomp
runtime, and a ranked action list. Licences: DuckStation = CC BY-NC-ND 4.0 (ideas only, never code);
Mednafen/Beetle, PCSX-Redux emulator, pcsx_rearmed, Lightrec, Dolphin, PCSX2 = GPL (ideas only
unless clean-room); N64Recomp, OpenBIOS (PCSX-Redux), PerfView, Tracy, samply = MIT/BSD/Apache
(reusable with notice). Our runtime itself is PolyForm Noncommercial (psxrecomp/LICENSE).

---

## 0. What the outside view says in one paragraph

No PS1 emulator runs the R3000 on more than one core. They are fast because one emulated
instruction costs only a few host instructions: they count cycles **per block at compile time**
(not per instruction at run time), check events with **one compare per block** (a "downcount"),
look up the next block in **O(1)** (or jump to it directly through block linking), and send RAM
loads and stores to host memory **inline**. The I-cache and the load-delay stall model are off or
approximated by default. The second core goes to **GPU work**: command processing and rasterisation
run on a GPU thread fed by a FIFO, and the CPU thread waits only when the guest reads VRAM back.
Our runtime has the right high-level shape (AOT code, an event-deadline device scheduler, a
vblank idle skip), but its generated code still pays a Mednafen-exact timing model, several
out-of-line calls and debug hooks on **every** instruction, block, call and store. On top of that,
the dual GPU raster (1x software shadow plus Vulkan) runs on the emulation thread.

---

## 1. Local findings: what our generated code actually does (read-only analysis)

Sources: `psxrecomp/runtime/include/psx_cyc.h`, `psx_cycles.h`, `psx_icache.h`, `cpu_state.h`,
`runtime/src/interrupts.c`, `memory.c`, `fntrace.c`, `dirty_ram_interp.c`, `debug_server.c`,
`generated/SLUS_008.42_*`, and a disassembly (llvm-objdump) of the **build-test objects of
27.10.** (`build-test/CMakeFiles/psx-runtime.dir/generated/SLUS_008.42_full_00..09.c.obj`).
Build: clang -O3, `PSX_ENABLE_BLOCK_CYCLES=1`, **no** `PSX_NO_DEBUG_TOOLS`, `BUILD_LTO=OFF`, PGXP off.

| # | Finding | Evidence |
|---|---|---|
| L1 | **The `static inline` timing helpers are NOT inlined.** Clang emitted local out-of-line copies and calls them. In full_00..09 (~35k guest instructions, ~464k host instructions): 26,285 call sites of `psx_cyc_step` (≈1 per guest instruction), 11,805 `psx_icache_fetch` (extern, out of line, 1 per 16-byte line), 4,310 `psx_advance_cycles`, 3,515 `psx_cyc_load_word`, 2,275 `psx_cyc_bb_defer_flush`, 4,466 `psx_check_interrupts_at`, 5,438 `debug_server_cyc_observe`, 464 `debug_server_log_call_entry`. `psx_cyc_step` itself calls `psx_cyc_charge` out of line on the common no-give-back path. | objdump `-d -r`, relocation targets of `callq` |
| L2 | **`.refptr` indirection on every global.** MinGW clang reaches each extern global through a `.refptr.*` pointer load (e.g. `g_psx_cyc_bb_defer`, `g_psx_precise_slice`, `g_ls_mode`), so each check costs 2 dependent loads. | same disassembly |
| L3 | **Per-instruction work even when inlined:** `psx_cyc_step` = ReadAbsorb decrement or charge, dependency mask loop, LDS commit, about 6 `CPUState` byte stores. `psx_cyc_charge` checks ~6 globals (`g_ls_replay_active`, `g_event_step_conservative`, `psx_in_device_service`, `g_psx_cyc_local_acc`, `g_psx_cyc_batch`, `g_psx_cyc_bb_defer`). Mednafen's interpreter does this too (and runs whole-system at ~2.5x on a 7700K, §2.2). A recompiler does not. | `psx_cyc.h` |
| L4 | **Per branch:** out-of-line `psx_check_interrupts_at`, then `savestate_pending()`, `psx_check_interrupts`, batch flush, `psx_netplay_active()` (twice) and several fast-exit branches. Periodic maintenance (savestate/rewind/selfcheck/debug poll) runs every 0x4000 checks. | `interrupts.c:1116, 2213` |
| L5 | **Per block leader:** `debug_server_cyc_observe` call (returns early unless dev tools are armed, but it is still a call) plus a `psx_slice_block` flag check. **Per function entry:** `debug_server_log_call_entry` → `cyc_watch_observe`, `card_mgr_trace_record`, `sreg_trace_record`, `call_focus_record`, `ls_suppress_begin/end` … | `debug_server.c:2070` |
| L6 | **Per CPS hop** (each `jal` returns to the trampoline, and so does each `jr ra` and each split branch; 6,087 + 2,218 + 2,092 static sites): `fntrace_record` (always-on rings, `mod_runtime_on_dispatch`, `text_xlate_on_dispatch`, parity, bail check), BIOS HLE hook, native-call stub probe, **binary search over 13,032 BIOS entries** (misses for game code), then `dirty_ram_dispatch` (getenv-cached guards, `fntrace_maybe_mark_game_started`, `xprobe_event`), then `psx_game_text_native_ok` (**binary search over 20,809 entries** + range validation with page bitmaps), `ls_func_enter/exit`, and `psx_dispatch_game_compiled`, which runs **the same binary search and range validation again**, then `psx_check_interrupts_dispatch_entry` and `psx_vsync_query_hle_try`. Direct calls also get a stale-static guard (`psx_game_text_native_ok`, one more binary search) before the C call. | `SCPH1001_dispatch.c:27487`, `SLUS_008.42_dispatch.c:24765`, `dirty_ram_interp.c:2397` |
| L7 | **Per RAM store:** an indirect call through `cpu->write_word`, then `psx_write_word` → `_raw`, which does ~10 checks and calls (`fntrace_is_game_started` twice, `debug_server_trace_write_check`, `parity_trace_note_write`, `card_data_writes_check`, `dirty_ram_mark_kernel_write`, `text_guard_note_write`, `overlay_watch_note_write`) before a byte-wise write. In the kernel window, `kbless_note_write` loops over **all** kernel bodies (a few hundred) on every store, including the TCB register saves on every exception. | `memory.c:1685–1790, 305` |
| L8 | **Scratchpad loads take the slow path**: the inline `psx_cyc_load_word` fast path covers only `phys < 0x800000` (RAM). Driver keeps matrices and vertex scratch in the scratchpad (0x1F800000), so those loads go to `_slow` out of line. | `psx_cyc.h` |
| L9 | **Interpreted kernel code:** the dev-client report (`build-dev/psx_last_run_report.json`) shows ~960 dirty-RAM interpreter blocks per frame, all in the kernel exception path (0xDE8–0xE44, 0xC80–0xCEC, 0x641C, 0x6594). The kernel bless guard (`psx_kernel_bless_dispatchable`) rejects these bodies, so each IRQ runs the BIOS handler through the Mednafen-style interpreter. | report summary script |
| L10 | **The GPU runs on the emulation thread:** `gpu_vk_beetle.c` uses a "dual raster" design. The 1x software rasterizer stays the VRAM authority, and Beetle records and submits Vulkan at 4x, all on the same thread (`bt_lock_queue` is a no-op: "one thread drives everything"). The SPU is also mixed on the emulation thread. The only worker threads are autocompile, overlay capture/loader, the debug server, the heartbeat and the lobby. | `gpu_vk_beetle.c` header, grep for thread creation |
| L11 | **What already matches best practice:** the event-deadline device scheduler (`psx_devices_service_to_now`, deadlines with a 16K hard cap) is DuckStation's timing-event and downcount idea. The C92 frame-wait skip is better than DuckStation, which has no idle skip: with it, a high overclock costs nothing while the game waits for vblank. The overclock scales CPU charges, not device time (equivalent to DuckStation, which scales device periods). | `psx_cycles.c` |

Rough per-instruction cost: ~13–16 inline host instructions plus 1–2 out-of-line calls
(≈30–50 more host instructions with prologue, epilogue and spills, and they stop clang from
keeping guest registers in host registers). A DuckStation-style recompiler emits about 1–5 host
instructions per guest instruction. How much of the measured 0.25–0.45 core this accounts for
(versus dispatch, GPU raster and Vulkan) must come from the profile (§7). Infrastructure #23 has
already found that the desktop is **not** CPU-bound at fixed 1000 % (30 FPS at 66 % busy) and that
the C189/C201 guard learned a false miss; the items below are about headroom and the laptop.

---

## 2. Q1: How fast PS1 emulators keep CPU emulation cheap

### 2.1 DuckStation (CC BY-NC-ND: ideas only)
- **Cycles counted at compile time.** The recompiler adds 1 tick per instruction (`m_cycles++`).
  GTE stalls are computed statically inside the block (`m_gte_done_cycle`). Load wait states are
  not charged on the fastmem path. The block's total is added to `pending_ticks` once, and the
  block ends with one compare against `downcount`
  ([cpu_recompiler.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/cpu_recompiler.cpp)).
  → For us: precompute per block what can be precomputed (L3), and publish once per block.
- **The I-cache is not emulated by default.** The `cpu_recompiler_icache` setting defaults to false
  ([settings.h](https://github.com/stenzek/duckstation/blob/master/src/core/settings.h)). With it
  on, the cost is per block (`icache_line_count` gathered at compile time, one tag check pass at
  block entry), not per line at run time
  ([cpu_code_cache.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/cpu_code_cache.cpp)).
  Community settings guides list it OFF ([speedrun.com guide](https://www.speedrun.com/disruptor/news/13eov7x4)).
- **Interrupts are checked only when something changes.** `SetIRQRequest` /
  `CheckForPendingInterrupt` run when the IRQ line or COP0 SR/CAUSE changes (it sets downcount = 0
  so the next block boundary leaves the JIT), never per branch
  ([cpu_core.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/cpu_core.cpp)).
  → For us: replace the per-branch call with an inline "attention" flag (action A3).
- **Timing events.** A sorted list or heap of device events; the CPU downcount is the head's due
  time; callbacks receive their "late" ticks
  ([timing_event.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/timing_event.cpp)).
  We already have the same thing (L11).
- **O(1) block lookup plus block linking.** There is a two-level code LUT indexed by PC
  (`g_code_lut`). Blocks patch direct jumps to their successors (`LinkBlock`), a self-link fast
  path for loops arrived in 2019, and a "fast block lookup array" commit claims up to 15 %
  ([commit history mirror](https://repo.retrodeck.net/Xargon/Duckstation/commits/commit/77d861e7dfd5aa515ebd230f370761a9d0ca4e77/src/core/cpu_code_cache.cpp)).
  → For us: a direct-mapped PC→entry table, no binary searches (A5).
- **Fastmem plus self-modifying code (SMC) tracking.** Host RAM is mapped at a fixed base, so
  loads and stores are a single host instruction. Writes to code pages are caught by page
  protection; a page is switched to "manual check" after 4 invalidations
  (`INVALIDATE_COUNT_FOR_MANUAL_PROTECTION`), and a write site is backpatched to the slow path
  after 10 faults. The commit message names a gain in **Driver 2**
  ([mirror commits](https://repo.retrodeck.net/Xargon/Duckstation/commit/21938e14c6f8a413d5c98341d8289a45d3e2e558)).
  → For us: one per-page "has code" bit, checked inline on stores (A6), instead of a chain of
  hook calls.
- **Overclock.** `UpdateOverclock()` rescales `ticks_per_second` and calls `CPUClockChanged()`
  on the SPU, CD-ROM, GPU and timers, so the device periods are in scaled ticks
  ([system.cpp](https://github.com/stenzek/duckstation/blob/master/src/core/system.cpp)). The
  overclock is a fixed user fraction and is saved in states (a taint flag). DuckStation has **no
  idle skip**, so 400 % really costs 4x host CPU; our C92 skip avoids that.

### 2.2 Mednafen / Beetle PSX (GPL: ideas only)
- Our cycle model is a transcription of Mednafen's interpreter (`psx_cyc.h` header comment).
  The Beetle **interpreter** with that model ran whole games at 132–216 FPS on an i7-7700K
  (2.2–3.6x real time). The Lightrec dynarec ran them at 223–414 FPS
  ([libretro dynarec article](https://www.libretro.com/?p=47958)). So a faithful *interpreter*
  is already as fast as our AOT code is today: the AOT gain is being eaten by hook overhead.
- Beetle's dynarec has a knob **"DMA/GPU/MDEC/Timer Event Cycles"**: maximum CPU cycles between
  device checks, default 128, up to 512, "higher number will be faster". 512 gave roughly +10–35
  FPS ([core options](https://github.com/libretro/beetle-psx-libretro/blob/master/libretro_core_options.h),
  [article](https://www.libretro.com/?p=47958)). Our deadline scheduler already avoids the need,
  but it confirms that event granularity is a recognised speed lever.

### 2.3 Lightrec (GPL, Beetle and pcsx_rearmed on x86/AArch64)
- MIPS is turned into an IR, optimisation passes run, and the backend is GNU Lightning. **Runtime
  profiling of I/O sites:** generated code records whether an access hit RAM or hardware, and the
  recompile emits direct RAM access. Blocks jump straight to the next block. A **compile thread**
  works in the background while the interpreter runs uncompiled blocks
  ([lightrec repo](https://github.com/pcercuei/lightrec), [FOSDEM 2025 talk](https://archive.fosdem.org/2025/schedule/event/fosdem-2025-6079-writing-a-dynarec-step-by-step/)).
  → For us: the "profile the access, then specialise the access" idea maps onto emitter hints:
  per-site "RAM / scratchpad / MMIO" classification from a profiling run (A6, A9).

### 2.4 pcsx_rearmed (GPL)
- Ari64's ARM dynarec keeps the cycle count in a host register as a downcount and adds a static
  per-block count times a **cycle multiplier**. The core option `pcsx_rearmed_psxclock` (default
  57, range 30–100) sets the average CPI. Users note "pcsx_rearmed does not have accurate timing
  so the cpu clock option does not have a 'correct' setting"
  ([RetroPie thread](https://retropie.org.uk/forum/post/269332),
  [libretro docs](https://docs.libretro.com/library/pcsx_rearmed/)). So a fixed average CPI is
  enough for most games, but not for all.

### 2.5 PCSX-Redux / OpenBIOS (emulator GPL; **OpenBIOS MIT**)
- OpenBIOS is an MIT-licensed reimplementation of the kernel
  ([pcsx-redux](https://github.com/grumpycoders/pcsx-redux); licence confirmed by Debian/Libreboot
  packaging). We already bundle `bios/openbios.bin` and an AOT `OpenBIOS_full.c`. Its kernel code
  could be reused or studied legally, unlike Sony's.

**Why 2–10x speed is cheap for them:** per-instruction cost is a few host instructions; device
checks are one compare per block; there are no debug hooks in release; and the GPU runs on its
own thread. A 4x overclock then costs 4x a small number. For us it costs 4x a large number,
unless the idle skip removes it.

---

## 3. Q2: Static recompilation specifics

- **N64Recomp (MIT).** One C function per MIPS function. **`jal` is a direct C call**;
  `jalr` uses `LOOKUP_FUNC(reg)` (the runtime may use any table); `jr` through jump tables becomes
  `switch`. Relocatable overlays are handled by patching `lui/addiu/ld/st` immediates. The README
  says nothing about emulating instruction timing; its performance claim is only "significantly
  faster than interpreters or dynamic recompilation"
  ([N64Recomp](https://github.com/N64Recomp/N64Recomp)). The runtime (N64ModernRuntime /
  "ultramodern") reimplements libultra threads, timers and VI timing on the host instead of
  emulating them per instruction ([ultramodern README mirror](https://gitee.com/pppppppppppppppppppp/N64ModernRuntime)).
- **XenonRecomp (Xbox 360).** Direct calls for `bl`. **Indirect calls go through a "perfect hash
  table"**: a pointer at `base + guest_addr*2`, one load, O(1). Jump tables become `switch`
  (found by XenonAnalyse). The biggest win came from **registers as C locals** instead of context
  struct fields (`non_volatile_as_local`, `cr_as_local` …): "reduced frame times by several
  milliseconds", most of it from the local-variable optimisation. All memory accesses are
  `volatile` to stop Clang from reordering them
  ([XenonRecomp README](https://cdn.jsdelivr.net/gh/hedge-dev/XenonRecomp@main/README.md)).
  → For us: clang can only keep `cpu->gpr[]` in host registers across a block if no opaque
  calls or indirect calls intervene. Removing L1/L5/L7 calls from the common path gives this
  "registers as locals" effect for free, inside each block.
- **psxrecomp upstream (mstan, PolyForm NC):** the recompiled LLE BIOS is "the foundation and the
  correctness oracle". There is an optional HLE layer (`bios_hle`, on by default upstream) that
  falls through to LLE; the interpreter is a "safety net and coverage feeder"
  ([github.com/mstan/psxrecomp](https://github.com/mstan/psxrecomp)). Other PS1 recomps (RecompOne,
  the Crash and Strider 2 ports) give no performance data; the Strider 2 port reportedly keeps
  PS1 slowdown, which hints at a cycle-faithful timing model
  ([generationamiga](https://www.generationamiga.com/2026/08/27/strider-2-gets-a-promising-new-pc-recompilation-based-on-the-ps1-release/)).
- **What typically makes a static recomp slow, and the usual fixes:**
  1. Per-instruction cycle counters → static per-block counts, published at block end.
  2. Interrupt checks per block or branch → downcount compare, or a flag set by the event system.
  3. Function-pointer dispatch through a search → O(1) table, or direct calls.
  4. Memory handler calls → inline RAM path plus a range check; handlers only for MMIO.
  5. Debug hooks in release → compiled out, or one flag check.
  6. Context-struct registers → locals, or no opaque calls inside a block.
  7. Self-modifying code → page or "code bit" tracking with per-page invalidation; do not
     re-validate on every dispatch.

---

## 4. Q3: BIOS / kernel cost

- Real BIOS kernel code in RAM (0x500–0x8500, handler around 0xC80–0xE44) is cheap in a JIT
  emulator: DuckStation compiles it like any RAM code, and invalidation tracks pages.
  pcsx_rearmed can fall back to an **HLE BIOS** (`psxbios.c`) when no BIOS file is present, with
  lower compatibility (memory-card and black-screen issues in some games)
  ([libretro docs](https://docs.libretro.com/library/pcsx_rearmed/)).
- **For us (L9):** ~960 interpreted kernel blocks per frame is a known, fixable cost. Options,
  best first:
  1. Find out why `psx_kernel_bless_dispatchable` rejects 0xC80–0xE44 (read the
     `kbless_mismatches` and `kbless_invalidations` counters). If a library patched the handler,
     **AOT-compile the patched variant**, keyed by content hash. The overlay capture/compile
     pipeline already does this for overlays. Exact and deterministic.
  2. Fix `kbless_note_write` (L7): index the bodies by page, or keep a bitmap of "bytes that
     belong to some body", so TCB and event-table data stores cost O(1).
  3. HLE of the exception dispatcher (`bios_hle.c` already covers the B0 events): fast, but it
     changes cycle counts against the LLE oracle. That is deterministic, but not PS1-exact; use
     it as the last resort.
- **Cheap VSync, IRQ and root-counter handling**: the deadline scheduler plus the C92 frame-wait
  skip already do the PCSX2/Dolphin-style "idle loop" skip. The remaining per-IRQ cost is the
  interpreted handler (above) and the TCB store hooks.

---

## 5. Q4: Multi-core options that work in PS1-class emulators

| What | Who does it | Sync points / determinism | Fit for us |
|---|---|---|---|
| **GPU thread** (command FIFO; SW and HW renderers run on it) | DuckStation: `gpu_use_thread = true` by default, `gpu_max_queued_frames = 2`, `PushCommandAndSync` for `ReadVRAM` ([settings.h](https://github.com/stenzek/duckstation/blob/master/src/core/settings.h), [gpu_backend.h](https://github.com/stenzek/duckstation/blob/master/src/core/gpu_backend.h)). It removed "threaded presentation" in 2024 for worse frame pacing ([mirror commit](https://repo.retrodeck.net/Xargon/Duckstation/commit/3a4ac13c267f27dc4631169200491efe26b1154b.patch)). | Guest-visible GPU state (GPUSTAT, FIFO model, timing) stays on the CPU thread; only rendering moves. Sync on VRAM→CPU reads, savestates and screenshots. Deterministic. | **High**: move the 1x software shadow raster **and** Beetle's Vulkan recording/submission (L10) to one GPU thread; that keeps Beetle's "one thread drives everything" assumption. Sync on `vram_read` / `transfer_out` / StoreImage / savestate / rewind capture. |
| **MTGS ring buffer** (PCSX2) | The EE copies GS packets into a ring and never waits, except on readback of FINISH/SIGNAL or GS memory; it sleeps instead of spinning when the ring is full ([PCSX2 blog 2007](https://pcsx2.net/blog/2007/graphics-synthesizer-gpus-and-dual-cores), [2009](https://pcsx2.net/blog/2009/thread-counting), [2011 MTVU](https://pcsx2.net/blog/2011/threading-vu1)). | The emulated timing stays on the EE side, so state stays consistent; the GS just lags behind. | Same pattern as the row above. |
| **Deterministic dual core** (Dolphin) | The CPU thread acts as if the GPU finished immediately; real work runs later on the GPU thread. Feedback paths (EFB/XFB readbacks, pokes, queries) must sync or are disabled for netplay ([Dolphin forum](https://forums.dolphin-emu.org/Thread-deterministic-dual-core-options)). | This is the rule for us: no guest-visible value may depend on when the worker runs. | Our GPU timing model is not derived from raster completion (C92 notes "GPU raster time is not emulated"), so the move is safe. |
| **parallel-psx** (Vulkan PS1 GPU) | Tracks VRAM hazards in 8x8 blocks and inserts barriers and batch flushes only on hazards ([README](https://rust-digger.code-maven.com/src/apollo-hyper-libretro-core-beetle-ngb-0.1.0/beetle-psx-libretro/parallel-psx/README.md)). | GPU-side only. | Already vendored (Beetle RHI); move it off the emulation thread. |
| **Async CD read-ahead** | DuckStation (readahead sectors), most emulators. | Host I/O only; data and guest timing are unchanged. | Low gain, unless CHD decompression shows in the profile. |
| **SPU on a thread** | Rare. Mednafen and DuckStation mix on the CPU thread (it is cheap). | SPU RAM, IRQ9 and capture buffers are guest-visible. | Low priority. If needed, offload only host output (resampling, effects) and keep guest-visible voice state. |
| **Rewind / savestate compression** | Common in emulators that rewind. | Snapshot copy on the emulation thread, compression on a worker. | Check `psx_rewind.c` cost in the profile. |
| **Present / swap** | All. | The emulation thread must never block in vsync present. | Check that `SDL_GL_SwapWindow` / `vkQueuePresent` (FIFO) does not stall the guest loop. |

**Can the R3000 itself run in parallel? No.** It is one in-order core with load-delay slots,
interrupts that can land between any two instructions, and memory-mapped devices. Each
instruction depends on the previous architectural state. Multi-threaded binary translation
(QEMU MTTCG) gives each *guest* vCPU its own host thread, so a one-CPU guest still uses one
thread; MTTCG is also disabled under `icount`, deterministic mode
([QEMU MTTCG doc](https://www.qemu.org/docs/master/devel/multi-thread-tcg.html)). No PS1 emulator
runs speculative parallel CPU emulation; the only practical parallelism is the CPU/GPU split
(plus compile threads, as in Lightrec and our autocompile).

---

## 6. Q5 and Q6: "Uncap" options and Driver specifics

- **CPU overclock** (DuckStation, Beetle, pcsx_rearmed) is the standard remedy, and players
  report that Driver and Driver 2 "profited from the virtual overclock with no added issues"
  ([RetroPie forum](https://retropie.org.uk/forum/post/266849)). Other users warn about physics
  or speed side effects in some games ([ngemu thread](https://www.ngemu.com/threads/trying-to-get-60fps-for-games-and-still-getting-lag-on-driver-2.209029/)).
  Overclocks are **fixed** settings everywhere; none of the emulators adapts it to host speed. Our
  adaptive guard (C178/C189/C201) is unusual, and #23 has just found that it learned a false miss.
  Lessons for the guard:
  - Measure the **emulation thread's busy fraction** over seconds (QueryThreadCycleTime or
    GetThreadTimes, or the pacer-idle counter #23 is adding), not single-frame misses.
  - Never let a one-off hitch (shader compile, disk, OS) set a "failing speed".
  - Because of the C92 idle skip, a high cap costs nothing while idle. The cap only needs to
    drop when busy stays ≥ ~90 % for several seconds, and then FPS drops anyway.
- **Frame skip / skip duplicate frames** save host GPU time only, not guest CPU time. With our
  dual raster they would save software-raster time, but only if the shadow is rasterised lazily
  (on the GPU thread, synced on reads).
- **60 FPS patches**: I found **no** Driver 1 60 FPS cheat in public sources. Such patches change
  the game's vblank wait (2→1) and double the per-frame work, so they need a 2x+ overclock
  ([CookiePLMonster on PS1 cheats](https://cookieplmonster.github.io/2020/09/27/introducing-ps1-cheat-codes)).
  For Driver this would also halve physics time steps per vblank unless the timestep is scaled;
  this is out of scope for C202.
- **Driver-specific timing (from our own refs):** Driver 1 steps physics once per game frame
  after waiting ≥ 2 vblanks (C92 note), so a slow frame means slow motion. Driver 2's PS1 main
  loop (REDRIVER2 `State_GameLoop`, `refs/REDRIVER2/src_rebuild/Game/C/main.c:1543`) has
  **`gMultiStep`**: it runs up to 3 `StepGame()` per drawn frame from a 32 Hz clock, so game speed
  stays constant at the cost of visual FPS. REDRIVER2's PC build simply steps at 30 Hz
  (`FilterFrameTime`: 2 vblanks). A D1 exe patch with the same multi-step catch-up would keep
  Nightmare at full game speed even when the host or overclock cannot reach 30 FPS. It is
  PS1-native (M8-compatible) but changes the feel; replays need checking. This is a fallback, not
  the fix.
- **Nightmare** (many AI cars): per-car AI, collision and car drawing scale with the car count,
  so guest work per frame grows several-fold. That is why it needs ~400 % or more, and why the
  host cost per guest cycle matters.

---

## 7. Q7: Profiling on Windows without installs (for #23)

1. **In-process sampler (recommended, no admin, ~100 lines):** a host thread wakes every ~1 ms,
   calls `SuspendThread(emu)`, `GetThreadContext(CONTEXT_CONTROL)` to read `Rip`, then
   `ResumeThread`, and adds `Rip` to a histogram. Optionally one `RtlLookupFunctionEntry` +
   `RtlVirtualUnwind` step attributes helper samples to the calling generated function, since the
   exe has `.pdata` unwind info. **Symbolise offline from the COFF symbol table:** the build-test
   exe is not stripped (`llvm-nm` shows ~28k `T` symbols), so `llvm-nm --numeric-sort` plus a
   binary search maps `Rip` to `func_8XXXXXXX` (= Driver guest address → Ghidra via `ghq.py`) or to
   runtime helpers. No PDB is needed. While L1 is unfixed, the out-of-line helpers show up
   separately, which is useful for this diagnosis.
2. **Built-in WPR (admin):** `wpr -start CPU -filemode` … `wpr -stop c202.etl` (wpr.exe ships with
   Windows 10/11). To read it without the WPA GUI:
   - **PerfView**: MIT, a single exe, no install; open the .etl → CPU Stacks
     ([perfview](https://github.com/microsoft/perfview)).
   - **wpaexporter** with a saved `.wpaProfile` (part of WPT, needs the ADK install)
     ([MS Q&A](https://learn.microsoft.com/en-us/answers/questions/1457753/wpaexporter-exe-only-exports-cpu-usages-by-process)).
   - **samply** (MIT/Apache): its Windows support records through ETW and converts the ETL; it
     needs admin ([samply 0.13 source](https://docs.rs/crate/samply/0.13.1/source/src/windows/import.rs)).
   For symbols in ETW tools, build with **`-gcodeview` and `-Wl,--pdb=`** (the llvm-mingw route
   to a PDB) ([llvm-mingw docs](https://docsearch.algolia.com/mcp/docs/repo/mstorsjo/llvm-mingw)).
3. **Tracy** (BSD-3): instrument ~10 zones (guest CPU slice, device service, GPU software raster,
   Vulkan record/submit, SPU mix, present, rewind capture) to get a per-frame timeline. That is
   the quickest way to size the "move to GPU thread" win before building it.
4. Alternatives: Intel VTune and AMD uProf (free, installers); Superluminal (commercial, trial);
   Very Sleepy (GPL, portable zip).
5. **Static check for L1 (free, already done here):** `llvm-objdump -d -r` on a generated `.obj`
   and count `callq` relocations to `psx_cyc_*` / `psx_icache_fetch` / `debug_server_*`. Re-run it
   after each inlining change to confirm the calls are gone.

---

## 8. Top 10 actions for psxrecomp (ranked by expected gain against effort and risk)

"Exact" means guest-visible state is byte-identical (passes the upstream
`docs/HOST_OPTIMIZATION_CONTRACT.md` gate). Gains are estimates to be confirmed by the §7 profile.

1. **Force-inline the hot helpers and remove `.refptr` (L1, L2).** Mark `psx_cyc_step`,
   `psx_cyc_base`, `psx_cyc_charge` (fast part), `psx_cyc_load_*`, `psx_advance_cycles(_scaled)`,
   `psx_cyc_bb_defer_flush` and an inline icache **hit** check (`psx_icache_fetch_interp` already
   exists) with `__attribute__((always_inline))`. Move the rare paths into `noinline, cold`
   functions. Compile with clang **`-fno-auto-import`** (MinGW; the link fails loudly if anything
   truly needs auto-import), or give hot globals hidden visibility
   ([LLVM commit](https://github.com/llvm/llvm-project/commit/f9f2fdcf03d9a64741e24a5d480842551163ef4d),
   [D61670](https://reviews.llvm.org/D61670?id=)). *Gain: high. Effort: low. Exact (no semantic
   change).* Verify with the objdump call count.
2. **Debug hooks out of the hot path (L5, L6, L7).** Split the TCP debug server (keep it; dt.py
   and the runner need it) from the per-block, per-function, per-store and per-dispatch trace
   hooks. Gate all hooks behind **one** inline `if (unlikely(g_trace_armed))`, or compile them out
   in the user and playable builds. *Gain: high. Effort: low–medium. Exact (host-only state).*
3. **Interrupt "attention" flag instead of a per-branch call (L4).** Inline
   `if (unlikely(g_irq_attention)) psx_check_interrupts_at(...)`. Set the flag wherever
   `(i_stat & i_mask)`, SR, CAUSE, the savestate request, netplay or idle-skip state can change;
   move the 0x4000-check maintenance polls into `psx_devices_service_to_now` (≤ 16K cycles) or
   vblank. This is DuckStation's model. *Gain: medium–high. Effort: medium. Exact if the flag
   covers every slow-path trigger (use the `cycle_testrom` seam plus checkpoint hashes).*
4. **O(1) dispatch with cached validity (L6).** Use a direct-mapped table (2 MB RAM / 4 = 512K
   slots, or DuckStation-style two-level) from PC to game, BIOS or overlay entry. Give each entry a
   "validated at text-generation N" stamp, and bump a per-page generation only in
   `text_guard_note_write` or overlay loads. That removes 3 binary searches, 2 range scans and the
   per-direct-call guard per hop. Also drop the duplicated `psx_game_text_native_ok` inside
   `dirty_ram_dispatch_inner`, which `psx_dispatch_game_compiled` repeats. *Gain: medium–high
   (depends on hop rate: measure `g_disp_tail_seq` per vblank). Effort: medium. Exact.*
5. **Store and scratchpad fast paths (L7, L8).** Emit an inline RAM store:
   `if (phys < 2MB && !g_store_hooks && !code_page_bit[phys>>12]) memcpy`, and use the existing
   slow chain otherwise. Add an inline scratchpad load and store path. Make the kernel-window
   `kbless_note_write` O(1). *Gain: medium. Effort: low–medium. Exact.*
6. **GPU worker thread (L10).** Move the software shadow raster and Beetle Vulkan record/submit
   (and GL if used) to one GPU thread with a FIFO (DuckStation GPU thread, PCSX2 MTGS, Dolphin
   deterministic dual core). Sync on guest VRAM reads, savestate, rewind and screenshots. GPUSTAT
   and timing stay on the emulation thread. *Gain: potentially the largest single item in
   Nightmare (many polygons), so size it with Tracy zones first. Effort: medium–high.
   Deterministic.*
7. **Block-level cycle accumulation (L3).** Within a basic block, the ReadAbsorb/LDS pipeline
   effects depend only on register numbers, the load positions and the entry state. Let the
   emitter precompute the constant part, carry the residue in a local, and publish once per block
   or before MMIO / IRQ edges. Data-dependent parts (mult latency, MMIO waits, icache misses) stay
   at run time. *Gain: high. Effort: medium–high (emitter). Exact; verify with
   `tools/cycle_testrom/measure.py` against Beetle.*
8. **Stop interpreting the kernel exception path (L9).** Diagnose the bless mismatch, then
   AOT/autocompile the patched kernel variant keyed by content hash (overlay machinery).
   *Gain: low–medium (per IRQ). Effort: medium. Exact.*
9. **PGO** (`-fprofile-instr-generate` / `-fprofile-instr-use`, trained on the c202_nm Nightmare
   run) for generated code and runtime; optionally ThinLTO for the runtime TUs only, since the
   61 MB of generated C would make full LTO links heavy. *Gain: medium. Effort: low–medium.
   Exact.*
10. **Optional "fast timing" tier under Uncap: a policy decision for the user via Strategy and
    Roadmap.** With Uncap on, timing is already not PS1-exact, so a second emitter variant could
    use DuckStation's defaults: no icache model, 1 tick per instruction plus statically computed
    load and GTE stalls (or a pcsx_rearmed-style CPI), one event check per block. It stays
    **deterministic** (no host time enters), so rewind, savestates and in-game replays keep
    working. It is **not** exact against the faithful path, which conflicts with upstream's
    contract §7 ("faithful … authoritative") and doubles the generated code size. *Gain: very
    high on top of 1–7. Effort: medium. Do 1–7 first; take this only if the laptop still falls
    short.*

Not recommended: speculative or parallel R3000 execution (§5); frame skip as a CPU fix (§6);
any HLE that changes guest-visible cycle counts while an exact path is affordable.

---

## Sources (main)
DuckStation [repo](https://github.com/stenzek/duckstation) (cpu_recompiler.cpp, cpu_code_cache.cpp, cpu_core.cpp,
timing_event.cpp, system.cpp, settings.h, gpu_backend.h; CC BY-NC-ND) ·
[libretro Beetle dynarec article](https://www.libretro.com/?p=47958) ·
[Beetle core options](https://github.com/libretro/beetle-psx-libretro/blob/master/libretro_core_options.h) ·
[Lightrec](https://github.com/pcercuei/lightrec) · [FOSDEM 2025 dynarec talk](https://archive.fosdem.org/2025/schedule/event/fosdem-2025-6079-writing-a-dynarec-step-by-step/) ·
[pcsx_rearmed docs](https://docs.libretro.com/library/pcsx_rearmed/) · [RetroPie psxclock thread](https://retropie.org.uk/forum/post/269332) ·
[N64Recomp](https://github.com/N64Recomp/N64Recomp) · [XenonRecomp README](https://cdn.jsdelivr.net/gh/hedge-dev/XenonRecomp@main/README.md) ·
[psxrecomp upstream](https://github.com/mstan/psxrecomp) · [PCSX-Redux](https://github.com/grumpycoders/pcsx-redux) ·
[QEMU MTTCG](https://www.qemu.org/docs/master/devel/multi-thread-tcg.html) · PCSX2 blog ([2007](https://pcsx2.net/blog/2007/graphics-synthesizer-gpus-and-dual-cores), [2009](https://pcsx2.net/blog/2009/thread-counting), [2011](https://pcsx2.net/blog/2011/threading-vu1)) ·
[Dolphin deterministic dual core](https://forums.dolphin-emu.org/Thread-deterministic-dual-core-options) ·
[CookiePLMonster PS1 cheats](https://cookieplmonster.github.io/2020/09/27/introducing-ps1-cheat-codes) ·
[LLVM -fno-auto-import](https://github.com/llvm/llvm-project/commit/f9f2fdcf03d9a64741e24a5d480842551163ef4d) ·
[llvm-mingw PDB](https://docsearch.algolia.com/mcp/docs/repo/mstorsjo/llvm-mingw) · [PerfView](https://github.com/microsoft/perfview) ·
[samply Windows](https://docs.rs/crate/samply/0.13.1/source/src/windows/import.rs).
