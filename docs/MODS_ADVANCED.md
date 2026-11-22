# Mods: advanced descriptions

The launcher's **Mods** page shows short, plain texts. This page keeps the technical detail behind each option, for the
GitHub upload (C224, 07.11.2026). Feature ids (the names in `mods/state.toml`) are listed in brackets; they never change,
so saved settings keep working across updates.

## Driver 1 Pro (package `driver.chicago`)

### Driver 1 Pro (`chicago-slot`)
On in a fresh install (C224 r2, user Q97); a saved state keeps its own choice. One switch for everything this project adds on top of Driver 1:

- **Driver 2 cities.** Chicago, Havana, Las Vegas and Rio, converted from your own Driver 2 discs at setup time (nothing
  from Driver 2 is shipped), as their own Take a Ride rows on page 2 ("Driver 2 cities"). Los Angeles stays the original
  city, plus Los Angeles by day.
- **Extra maps.** Newtown, the Interview and the Desert in Take a Ride.
- **Weather and car choice.** After a city: Day, Night, Rain, Dawn, Dusk (the Driver 1 cities also Snow); then a car
  select with every Driver 1 and Driver 2 car, grouped by city (each city's own car first).
- **On foot (Driver 2).** Hold UP + TRIANGLE while the car is (almost) standing still to get out and walk as Driver 2's
  Tanner (CROSS / UP runs, SQUARE / DOWN walks back, LEFT / RIGHT turn, he checks his watch when you wait); TRIANGLE next
  to a car gets you in. Take a Ride only, not while the police chase you. The package owns the `driver.on-foot` plugin
  (it used to be the separate option "On foot (Driver 2)" in driver.personal's Gameplay group).
- Off = the original Driver 1 front end and cities (the engine part below stays on).

Before C224 the feature was named "Driver 2 cities (own Take a Ride rows, Los Angeles restored)" in the "Full Pro
experience" group, and had two options:

- `city` "Classic menu only: the Los Angeles row starts" (Chicago / Los Angeles (original)): only for the old classic
  menu where Chicago was the 5th row.
- `menu` "Take a Ride city menu" (Classic (Chicago as the 5th row) / Two pages (Driver 1 / Driver 2 cities)).

Packages built for the two-page menu (`CHI_MENU_PAGES=1`, every setup / probe / test build) no longer declare them; the
plugin then uses the two pages and the original Los Angeles row. Package switch `CHI_C224=0` restores the old layout.

### Driver 1 Pro engine (`model-table`, hidden)
Required by Driver 1 Pro and hidden while it is on (the launcher shows it only if a state switched it off, so it can be
switched back on; "Disable all" skips it). It lets levels use up to 2048 models (Driver 1 allows 800) and keeps the city
object buffer in extra memory; harmless for the original cities. The game code is compiled with these engine patches, so
turning it off breaks every custom map (Driver 2 cities, Newtown, Los Angeles by day, Interview and Desert in Take a Ride)
and runs those parts slower. Old name: "Engine Extensions (required)".

## Driver - Extras (package `driver.personal`)

### Developer
- **Developer Mode** (`dev-mode`): the info panel in the top-right corner (F10 hides it: game FPS, emulation speed,
  position, area) and the car reset: F5 or L3 + Triangle puts the car back on its wheels and repairs it (all damage
  reset). Nothing else. Takes effect on the next launch.
- **Bug report recording** (`dev-tools`, old name "Developer recording tools"): all recording for bug reports: the session
  log (`dev/logs`), snapshots (F9 or L3 + R3 on a controller, or the file `dev/dump.request`) into `dev/dumps`, the freeze
  watchdog and its dumps, the status file, the recent-history recorders and the debug connection for test tools. Off =
  none of this runs. Takes effect on the next launch.
- **Rewind** (`rewind`, moved from Quality of Life): keeps whole-machine snapshots (2 MB RAM + 1 MB VRAM + 512 KB SPU RAM
  each) so you can step back (Select + R3 on a controller, or the Rewind key F8, opens the filmstrip). Off = no snapshots,
  no rewind, no cost. This option alone decides (the runtime's launcher switch is overridden on the first vblank, C179).
  Options (C224, moved here from the launcher's Settings page, which had "Rewind", "Rewind buffer" and "Rewind interval"):
  - `depth` "Steps kept": 50 / 100 / 150 / 200 snapshots (default 50).
  - `interval` "Time between steps": 1 / 4 / 8 / 12 / 15 frames (default 15); FMV playback still captures every 4 frames
    when this is sparser. Reach = depth x interval / 60 s (default about 12.5 s).
  - The environment variables `PSX_REWIND_DEPTH` / `PSX_REWIND_INTERVAL` still win.

### Quality of Life
- **Unlock All** (`unlock-all`, moved from Gameplay): unlocks everything finishing the story unlocks: all eight cheats in
  the Cheats menu and all four cities (Miami, San Francisco, Los Angeles, New York) for Take a Ride and the Driving Games.
  Undercover mission progress is left alone. Saving afterwards keeps the cities on your memory card.
- **Skip Intro** (`skip-intro`): boots straight into the loading screen before the main menu. Driver 1's boot function
  (`main`, 0x8002452C) normally shows three still screens through 0x800508B0 (GFX\CPRIGHT.TIM, GT.TIM, REF.TIM: load,
  64-frame fade-in, a 250-vsync wait, fade-out), runs the memory card check (MCARD.BIN, 0x800EC89C, "Checking MEMORY
  CARDS"), plays the intro movie (PlayMovie 0x8006D610, then the re-init 0x8006D56C) and loads FRONTEND.BIN, whose first
  boot (word 0x800967C0 != 0) shows GFX\MLOAD.TIM (the loading screen) with the bar. With Skip Intro (C224, 20 guarded exe
  words, PS1-native):
  - the first still screen is the loading screen itself (string GFX\CPRIGHT.TIM -> GFX\MLOAD.TIM), shown at once: the
    first-boot word is 0x7A instead of 1 and 0x800508B0 starts its fade-in at that word (3 frames instead of 64; later
    loading screens, word 0, fade as before);
  - while the word is set, 0x800508B0 keeps the display on (SetDispMask(word != 0)), so FRONTEND's own MLOAD follows
    without a black frame;
  - the GT / Reflections screens, their fades, the display-off calls, the memory card check and the intro movie + re-init
    are not called (the three waits are 1 vsync).
  - Host part (plugin `driver.skip-intro`): the PlayStation BIOS start-up logo is skipped too (the runtime's HLE boot-skip,
    as `settings.toml` `fast_boot = true`). Host-only: a real PlayStation always shows its BIOS logo.
  - Story cutscenes (and the Undercover intro movie) still play. Measured (07.11., windowed, paced): main menu 14.8 s after
    launch (before: 28.3 s with the old Skip Intro), the loading screen from the first visible frame on.
  - Before C224: the three waits cut to 1 frame (fades stayed) and PlayMovie(-1) with NFMV.EXE returning at once
    (`disc_user` patch at LBA 63213); the memory card check screen stayed.

### Performance
- **Steady frame rate (Uncap CPU)** (`uncap-gpu`, old name "Uncap CPU"): lets the emulated PlayStation CPU run faster than
  the real one, but only as much as the game needs for a steady 30 frames per second: when frames come late (busy scenes
  such as downtown Chicago or heavy traffic) the speed goes up step by step, up to 10 times; when there is time to spare it
  goes back down. Picture, sound and game logic stay the same; menus, loading screens and the pause menu always run at real
  PlayStation speed. Your PC sets the limit: if it cannot keep up, the speed is lowered at once to what it holds, and that
  limit is remembered for this PC (the next start begins there). Off = real PlayStation speed. Also hooks VSync 0x80079B00
  (frame-wait skip). Takes effect on the next launch.
- **Extra draw distance** (`extra-draw`): draws buildings, the ground and cars 1.5 times further away in every city (the
  game normally stops at about 27000 units). About twice the work per frame, so while it is on the emulated CPU runs
  between 2 and 4 times faster as far as the frames need it (with Uncap CPU on, up to 10 times). Needs a fast PC. Off = the
  original look. Takes effect on the next launch.
- **Full-quality city textures** (`hires-tex`, C334): the Driver 2 cities have more texture data than Driver 1's 9 area
  texture pages hold, so the converter halves part of it (up to 3 times; C7 / C256 / C329). With this option the OpenGL and
  Vulkan renderers draw those textures at their full Driver 2 size: the package carries, per level, a table of every halved
  texture (page position, a hash of its halved texels, the original texels; built from the player's discs at package
  time, never shipped); after each VRAM upload the runtime (gpu_hires.c) finds those textures in the texture pages by
  position and content and fills a host-side index image (4 x 4 sub-texels per VRAM texel, 16 MB) that the textured
  shader reads instead of the halved texel, with the same CLUT. Nothing in the game changes (guest RAM / VRAM / timing are
  the PS1's), so Driver 1 cities and replays stay exact. The software / Beetle renderers and bilinear filtering show the
  halved textures. PC only (a PlayStation has no room for it). Takes effect on the next launch.

### Removed in C224
- **Start at City Select** (`quick-city-select`): on the first main menu after boot it opened Take a Ride's city list
  directly (a FRONTEND.BIN stub at 0x801C0238, one-shot flag 0x80097890). A developer shortcut, off in every published
  copy since 17.10.; removed (user 07.11.). An old state's entry is ignored (and dropped by the migration).
- **On foot (Driver 2)** (`on-foot` in driver.personal): now part of Driver 1 Pro (see above).

## Framework options shown on the same page (packages `psx.*`)
Unchanged by C224 (the framework's own texts): Fast Loading (host pacing). GPU renderer (enhanced) and PGXP Precision
left the Mods page with C225 / Q101 (see 'Renderer and PGXP in Settings' below).
Not offered any more (C224 r2, user 07.11., Q95 / Q96; builds leave the packages out, `driver_personal/manifest_overlay/
*.remove`, build-time `CHI_C224=0` keeps them):
- **CD Speed** (`psx.enhancement.cd-speed`): "Divides the emulated sector delay, so the drive delivers data sooner while the
  game itself keeps running at normal speed. Unlike host pacing this changes WHEN the game receives CD interrupts, so a
  high value can expose timing bugs." Options: multiplier (default 4), Instant (bounded scheduler), sectors per frame (32).
  A state that still has it on just runs at the normal drive speed (the package is not installed).
- **Bezel Artwork** (`psx.presentation.bezel`): an image drawn behind the game when the aspect ratio leaves margins
  (presentation only).

## Launcher Settings page (C224)
- Removed: **Rewind**, **Rewind buffer**, **Rewind interval** (duplicates of the Mods "Rewind"; the Mods option always
  won). Their old tooltips: "Rewind the last few seconds of play (F8, or Select+R3). Off by default: it keeps whole-machine
  snapshots in memory, which costs hundreds of MB and a capture every few frames." / "How many local rewind snapshots to
  keep (50 / 100 / 150 / 200). Each one is a few MB of machine state." / "Frames between rewind snapshots (1 / 4 / 8 / 12 /
  15). FMV still densifies toward 4 when this is sparser."
- Removed: **Optimize FMV Playback** (System): "Train this PC on the intro FMV, then rebuild with profile-guided
  optimization" = the framework's PGO train + rebuild of the game executable; not a player setting here.
- Launcher switch: environment variable `CHI_C224=0` shows the old Settings rows and the old hidden-feature rule.

## Migration of old states
`python driver_personal/publish_playable.py --migrate-state <copy>/mods/state.toml` (also run on every publish): switches
`model-table` back on if a state had it off, drops `quick-city-select` and driver.personal `on-foot`, and moves a
non-default `settings.toml` `rewind_depth` / `rewind_interval` into the Rewind options, and drops CD Speed / Bezel
Artwork entries. It never changes Driver 1 Pro's on / off. Without it an old state still
works (feature ids are unchanged; unknown entries are ignored).

## Renderer and PGXP in Settings (C225 / Q101, user 07.11.)
- **Settings > Display > Renderer** = Vulkan (Recommended) / OpenGL / Software. Vulkan is this project's own renderer
  (C198 / C225: GPU worker thread, software 1x shadow raster as the guest-read authority, render-pass merging, present
  on the worker); it is the default when settings.toml names no renderer. If the PC has no usable Vulkan
  (`vk_renderer_probe` fails) the game runs OpenGL at <= 4x with a toast; if Vulkan passes the probe but does not start
  on the window, the window is reopened for OpenGL. Player text: "How the game is drawn. Vulkan: the fastest and sharpest
  choice, recommended. OpenGL: use it if Vulkan does not work on your PC (the game also switches to OpenGL by itself then).
  Software: the original look, drawn without the graphics card."
- **Internal resolution** (was "Supersampling"): Vulkan 1 / 2 / 3 / 4 / 6 / 8 / 12 / 16x (render targets about 6 MB x
  scale^2; above 4x the renderer lowers a scale the card cannot hold, `vk_clamp_scale_to_device`), OpenGL / Software 1-4x.
  Fresh installs: 2x. Player text: "How sharp the 3D picture is, as a multiple of the PlayStation's. Vulkan: 1x to 16x. 2x
  suits laptops, 4x and more need a desktop graphics card (16x needs about 1.5 GB of video memory). OpenGL and Software:
  up to 4x."
- **PGXP precision** (one switch, replaces "Perspective textures"): sets settings.toml [video] `geometry_correction` and
  `perspective_texturing` together (sub-pixel vertex positions from the GTE + perspective-correct texture coordinates;
  host-side only, the guest's own math is unchanged). Default ON with Vulkan when settings.toml has neither key. Player
  text: "Steadier 3D: stops polygons from wobbling and textures on large roads and walls from warping as the camera moves.
  Only the picture changes, the game plays exactly the same. On by default." The PGXP CPU mode stays an env switch
  (`PSX_PGXP_CPU_MODE=1`).
- **Retired Mods options** (builds leave the packages out: `driver_personal/manifest_overlay/*.remove`; build-time
  `CHI_C224=0` keeps them): **GPU renderer (enhanced)** (`psx.enhancement.gpu-renderer`: Vulkan at a chosen scale 1-16x,
  PGXP switch, renderer variant ours / Beetle) and **PGXP Precision** (`psx.enhancement.pgxp`: geometry correction +
  perspective textures, CPU mode option). A state that still names them is harmless (the packages are not installed).
- **Beetle PSX HW variant** ('Vulkan (Beetle)', MIT rhi_lib_vulkan.c + clean-room shaders, C198): no longer offered to
  players; reachable only with the command line `--renderer vulkan-beetle` (tests, the laptop S0 script) until the user
  decides to drop it (C225: ours is faster on the desktop; laptop S0 pending).
- Runtime / launcher switch: environment variable `CHI_C225S=0` = the old behaviour (OpenGL default from game.toml, Vulkan
  not offered in Settings, 4x cap, the separate 'Perspective textures' row).
- **Migration** (`publish_playable.migrate_c225s`, run with the C224 migration on every publish and by `--migrate-state`;
  only when the copy's exe contains `CHI_C225S`): an enabled 'GPU renderer (enhanced)' becomes settings.toml renderer =
  "vulkan", supersampling = its scale, both PGXP keys = its PGXP value; an enabled 'PGXP Precision' sets both PGXP keys
  true; then both packages' entries leave the state. The Beetle variant is not carried over. Idempotent.
