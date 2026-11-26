# Driver 1 Pro

**Driver 1 Pro** is Driver (1999) on your PC, with all eight cities of the first two games in one place.
You drive Driver 1's **Miami, San Francisco, Los Angeles and New York** and Driver 2's **Chicago, Havana,
Las Vegas and Rio de Janeiro**, and you can play **Driver 2's story** too. It runs on
[driver-recomp](https://github.com/alexbeavs-ps1-ports/driver-recomp), which turns the PlayStation game into a
native PC program. On top of that come sharper graphics, smooth edges, rewind, a big cheat menu and a friendly
launcher. Everything is built on your PC from **your own discs**. No game files are included or downloaded.

> This is an unofficial fan project. Driver and Driver 2 are by Reflections Interactive. It is not affiliated
> with or endorsed by the rights holders.

## Features

**The big things**
- **8 cities in one game.** Take a Ride has two pages: Driver 1's cities and Driver 2's cities.
- **Pick the time and weather** for every city: Day, Night, Rain, Dawn or Dusk (Driver 1's cities also get Snow).
- **Driver 2's story.** Undercover has *New Game (Driver 1)* and *New Game (Driver 2)*. All 37 Driver 2
  missions, in order, with their own save.
- **Get out and walk**, like Tanner in Driver 2: stop the car, then hold Up + Triangle. In Take a Ride you can
  take another car.
- **Any car in any city.** A car select screen lists every Driver 1 and Driver 2 car.
- **Driver 2 as it was** in its cities: its traffic, police, cars, music, skies, sounds and car physics.
- **Extra places** in Take a Ride: Newtown, Los Angeles by day, the Interview and the Desert.
- **Film Director and replays** work in every city. Cheats you use are recorded in replays.

**Quality of life**
- **New launcher with a setup guide.** It walks you through your three discs and the BIOS, checks each one
  right away, prepares the Driver 2 cities and gives you one big PLAY button.
- **Rewind:** made a mistake? Press F8 (or Select + R3), pick a moment and go back.
- **Cheat menu with 29 cheats** on four pages after the credits page (Left / Right turns pages):
  - Invincibility, Immunity, Tank, One Hit, Nightmare, Hell, Freeze Timer
  - Minis, Giant, Stilts, Rear Wheel, Low Poly, Infinite Mass, Feather, Ghost
  - Low Gravity, High Gravity, Horn Jump, Super Horn Jump, Super Speed, Ultra Speed, Handling, Noclip
  - Antipodean, Mirror (the whole city flipped left to right), Ping Pong, Ping Pong Ultra, Chaos, All Buses
- **Unlock All** (all cheats and cities at once), **Select Mission** (any mission of either story) and
  **Skip Intro** (straight to the loading screen).
- **Car reset** (F5, or L3 + Triangle) and a small info panel (F10) in Developer Mode.

**Looks and speed** (Settings and Mods in the launcher)
- **Vulkan renderer** (default), with OpenGL and a software renderer as fallbacks.
- **Sharper picture:** draw the 3D world at up to 16 times the PlayStation's resolution.
- **Steady 3D:** no more wobbling polygons or warping road textures.
- **Smooth edges** (fast anti-aliasing) and **Extra-smooth edges** (supersampling, for strong graphics cards).
- **Extra draw distance:** see buildings, roads and cars 1.5 times farther.
- **Steady frame rate:** keeps busy scenes at 30 frames per second when your PC can manage it.
- **Max Quality (PC only):** Driver 2's cities with all their original texture detail and every background sound.

## Why play Driver 1 Pro?

- **Native code, not CPU emulation.** driver-recomp translates the game's PlayStation program into C and
  compiles it for your PC. Only the console's graphics, sound and CD parts are still emulated.
- **Two games in one.** Driver 1's game with Driver 2's four cities and its story, in the same menus, with
  cars from both games.
- **Things you can't do on a PlayStation:** high resolution, smooth edges, rewind, longer draw distance, a
  steadier frame rate, and new cheats like Mirror, Giant or All Buses.
- **Many fixes and Driver 2 details** in the Driver 2 cities (traffic, police, sounds, water, lights), checked
  side by side against Driver 2's own code ([REDRIVER2](https://github.com/OpenDriver2/REDRIVER2)).
- **Your discs, your game.** Everything is made on your PC from the discs you own. Nothing is downloaded.
- **The original is still there.** Switch *Driver 1 Pro* off in Mods and you have plain Driver 1.

## What you need

- **Windows 10 or 11, 64-bit.** Developed and tested on Windows 11.
- **A PC or laptop from the last few years.** Tested on a desktop PC and a 2025 mid-range laptop. Older
  machines have not been tested yet: there, use Sharpness 1x or 2x and leave Extra draw distance off.
- **Graphics** that support Vulkan or OpenGL. Integrated laptop graphics work at Sharpness 2x.
- **About 5 GB free disk space** (your disc images take about 2 GB of it).
- **Python 3** (free, from python.org). The launcher uses it to build the Driver 2 cities from your discs.
- **Your three discs**, US versions (NTSC-U). Other versions or regions are not accepted:

  | Disc | Serial (printed on the disc and the case spine) |
  |---|---|
  | Driver (USA), version 1.1 | SLUS-00842 |
  | Driver 2 (USA), Disc 1, version 1.1 | SLUS-01161 |
  | Driver 2 (USA), Disc 2, version 1.1 | SLUS-01318 |

  The version number is not printed. The launcher checks it when you add the disc image.
- **Optional:** a copy of your own PlayStation's BIOS, model **SCPH-1001** (USA, BIOS v2.2, 512 KB).
  You don't need it: the free **OpenBIOS** is included and works for everybody.
- **Optional:** the *Euro Demo 43* (Europe) magazine demo disc (SCED-01153) adds a beta car and a rainy
  Miami night sky.

## Install

There is **no ready-to-play download** and no one-click installer yet. The game program contains Driver's own
code, so it can't be shared. You build it once on your PC from the source code here and your own discs.
Today that needs some computer experience. These steps have not yet been tried on a fresh PC.

**1. Make disc images of your own discs.** Use a PC with a CD/DVD drive and any free CD-copying program that
can save a disc as **BIN/CUE**. If it asks for a mode, pick *raw* / *2352 bytes per sector*. Copy each disc on
its own: Driver, Driver 2 disc 1 and Driver 2 disc 2. You get a small `.cue` and a big `.bin` file for each.
Keep each pair together. Plain `.iso`, `.chd`, `.pbp` or `.ecm` files don't work.

**2. Install Python 3** from python.org (tick *Add python.exe to PATH*). Then open a command prompt and run:
```
python -m pip install numpy pillow scipy
```

**3. (Optional) Install the Vulkan SDK** from vulkan.lunarg.com if you want the Vulkan renderer. Without it
the game is built with OpenGL only.

**4. Install Driver Recompiled v0.3.6.** Get the setup zip from the
[driver-recomp releases](https://github.com/alexbeavs-ps1-ports/driver-recomp/releases), unzip it, start
`Driver_Recompiled` and give it your Driver disc image. Follow its *Generate & rebuild* guide: it downloads
its own build tools and builds the game once. Check that Driver 1 starts.

**5. Add Driver 1 Pro.** Put this repository into the game folder as a folder named `driver_personal`:
```
git clone https://github.com/Metalproz/Driver-1-pro.git driver_personal
```

**6. Rebuild with Driver 1 Pro.** Apply the changes and rebuild, as described in
[Building from source](#building-from-source) below.

**7. Start the game.** The launcher's setup guide opens and asks for your discs (see *Playing*).

## Playing

**First start.** The launcher opens a short guide:
1. Welcome.
2. **Driver disc:** press *Choose disc image...* and pick the `.cue` file, or drag it onto the window.
   A green tick means it's the right disc. A red cross tells you what's wrong.
3. **Driver 2 disc 1** and 4. **Driver 2 disc 2**, the same way.
5. **BIOS:** keep the free BIOS, or pick your own SCPH-1001 file.
6. **Prepare:** builds the Driver 2 cities from your discs. This runs once and again only after updates.
7. **Play.**

Next time you get the main screen: one big **PLAY**, plus Mods, Settings and Disc setup.
Each step has a *Where do I get this?* and a *Which version do I need?* button.

**Controls.** Driving uses Driver's own controls; a controller is recommended. Keys can be changed in
Settings. The new keys:
- Get out of the car: stop, then hold **Up + Triangle**. Get in: walk to a car and press Triangle.
- Rewind: **F8**, or **Select + R3**.
- Cheat menu pages: **Left / Right**.
- Developer Mode (Mods): **F5** or **L3 + Triangle** puts the car back on its wheels; **F10** shows the info
  panel; **F9** or **L3 + R3** saves a snapshot for bug reports.

**Saves** are memory card files in the game folder: `saves/card1.mcd` and `saves/card2.mcd`. Driver 2's story
has its own save on the card. Back up this folder now and then.

**Updating.** In the `driver_personal` folder run `git pull`, then repeat step 6. The launcher prepares the
cities again by itself when they need it. Your saves stay where they are.

## Questions and problems

**The launcher or game window is black.** This happens over remote desktop on a PC with no monitor connected:
OpenGL windows show black there. Play at the PC itself with a monitor connected.

**"This is a different disc" or "This is Driver, but a different release".** Only the three US discs above
are accepted. European, Japanese and other releases have different files and would give a broken result.

**"Not a readable disc image".** Make a new BIN/CUE copy in raw mode (2352 bytes per sector), and pick the
`.cue` file, not the `.bin`.

**Do I need a BIOS?** No. The free OpenBIOS is included. Your own BIOS must be from a SCPH-1001 console.
It is made from your own PlayStation; if that sounds complicated, keep the free one.

**"Install Python 3" at the Prepare step.** Install Python (step 2 of Install) and start the game again.

**The game is slow on my laptop.** Plug it in. Set Sharpness to 2x, and switch off Extra draw distance,
Max Quality and Extra-smooth edges.

**Vulkan is missing in Settings.** The game was built without the Vulkan SDK. Install it (step 3) and
rebuild, or use OpenGL.

**Known issues.** Work is ongoing. A few things are still open, for example Driver 2's idle demos on the
title screen and some see-through ground at certain camera angles in Driver 2 cities. The full list is in
[ROADMAP.md](ROADMAP.md).

---

# Technical information

## How it works

- **driver-recomp v0.3.6** (Driver, USA v1.1, SLUS-00842) statically recompiles Driver 1's PlayStation
  program to C with the **psxrecomp** framework. The psxrecomp runtime emulates the GPU, SPU, CD and other
  hardware, and runs mod plugins.
- **Converter** (`chicago/convert.py` + modules): turns each Driver 2 city (day and night `.LEV`, `.DEN`,
  `.LCF`, skies, music) into a Driver 1 level. Inputs come only from the player's registered disc images
  (`chicago/inputs.py`, checked by volume id and MD5).
- **Package** (`chicago/build_package.py`, `chicago/setup_chicago.py`): builds the levels, car packs, skies,
  music and disc patches into the `driver.chicago` mod package. The runtime runs
  `setup_chicago.py --auto` before launch (game.toml `prelaunch`) and rebuilds only when inputs, code or
  switches changed.
- **Engine patches** (`chicago/exe_patches.py`): MIPS patches to Driver 1's executable (bigger model table,
  cell buffer, area streaming, Driver 2 physics words and more). The patched exe is what gets recompiled.
- **Plugins** (`driver_chicago.c`, `driver_personal.c`, `driver_gameplay.c`, `chicago/c*/`): host-side code
  hooked into the game (Driver 2 traffic AI, on foot, story missions, cheats, menus).
- **Runtime patches** (`runtime_patches/`): changes to the psxrecomp runtime (renderers, launcher, disc
  roster, pacing). `runtime_patches/orig/` holds unmodified upstream copies.
- **Switches:** every new feature sits behind a `CHI_*` / `PSX_*` switch, off by default until tested.
  Converter switches go in the build environment; runtime switches are read with `getenv` at start.
  `probes.json` holds the exact set for each test build (this snapshot: `d2 cities 60`, plus later work
  behind switches).

## Building from source

From the game folder (the parent of `driver_personal`), after driver-recomp v0.3.6 is set up:

1. `CMakeLists.txt`: before `include(".../runtime.cmake")` add
   `set(PSX_DEBUG_TOOLS ON CACHE BOOL "TCP debug server + heartbeat" FORCE)`; add `driver_personal.c`,
   `driver_gameplay.c`, `driver_chicago.c`, `chicago/c129/c129_plugin.cpp` and `chicago/c204/c204_plugin.c`
   to `CODEGEN_SETUP_SOURCES`; add the POST_BUILD steps that copy `mods/preloaded/packages` and apply
   `manifest_overlay.cmake`. The original file is kept as `CMakeLists.upstream.txt`.
2. `game.toml`: `disc = "disc/disc1.cue"`; under `[game]`:
   `prelaunch = "python driver_personal/chicago/setup_chicago.py --auto"`; under `[recompiler]` the
   `mod_function_entry_funcs` hooks the plugins need (C33 area switch `0x80033B10` and the others named in
   `chicago/NOTES.md`). The launcher writes the disc list itself.
3. Runtime: apply `runtime_patches/*.diff` to `psxrecomp/` (and `recomp-ui/` where named).
4. Engine patches, then recompile and build:
   ```
   copy disc\SLUS_008.42 disc\SLUS_008.42.orig
   python driver_personal/chicago/exe_patches.py disc/SLUS_008.42.orig --apply disc/SLUS_008.42
   python psxrecomp/psxrecomp_cli.py generate --project-root . --config game.toml --disc disc/disc1.cue --bios PATH_TO_BIOS
   python psxrecomp/psxrecomp_cli.py rebuild --project-root . --config game.toml --build-dir build-release --target psx-runtime --exe-basename Driver_Recompiled --disc disc/disc1.cue --no-pgo --prune-after build-intermediates
   ```
5. Start `build-release/Driver_Recompiled.exe`. The launcher registers the discs and runs the Prepare step
   (`python driver_personal/chicago/setup_chicago.py --build ...` by hand also works).

Not in this repository yet, so a fresh build from it alone is incomplete: the new launcher's recomp-ui source
files (C653 / C661), the full `mod_function_entry_funcs` list and the recompiler seed list additions. An
installer that bundles these is planned.

## Repository layout

| Path | What |
|---|---|
| `chicago/` | converter, package builder, disc input reader (`inputs.py`, `psxiso.py`), exe patches, plugin sources (`c###/`) |
| `chicago/NOTES.md` | the technical record: formats, engine addresses, every fix and its proof, ruled-out ideas |
| `chicago/devtools/` | `dt.py` (snapshots, live inspection, test launches), `levcheck.py`, `run.py`, `runner/` (automated game tests + MCP server) |
| `driver_chicago.c`, `driver_personal.c`, `driver_gameplay.c` | plugins: Driver 2 cities, Developer Mode, Unlock All |
| `manifest_overlay/` | the Mods entries (Skip Intro as byte-checked exe patches) |
| `runtime_patches/` | psxrecomp / launcher changes as diffs (licence below) |
| `design/` | art and design notes (no game art) |
| `probes.json`, `probes.py` | test build recipes |
| `ROADMAP.md`, `WORKLOG.md`, `FINDINGS.md` | status and open issues, work log, curiosities |
| `driver_dbg.py` | client for the runtime's local TCP debug server (`127.0.0.1:4370`) |

## Dev tools

- `python driver_personal/driver_dbg.py frame | read ADDR N | watch ADDR N | snapshot` while the game runs
  (debug server, `PSX_DEBUG_TOOLS`).
- `chicago/devtools/runner`: `python -m runner list | run NAME` (from `chicago/devtools`), reports with
  screenshots and sound capture; test copies only.
- `chicago/devtools/levcheck.py`: checks converted levels with OpenDriver2Tools' DriverLevelTool.
- Mods *Bug report recording*: logs in `dev/logs/`, snapshots (RAM, registers, screen) in `dev/dumps/`.

## The PlayStation goal

Long term, the eight-city game should also run on a real PlayStation. New engine features therefore get a
PS1-native path where possible (MIPS patches in the game exe, data within PS1 RAM / VRAM / CD limits), and
every host-only part is listed in `chicago/NOTES.md`. PC-only extras live in the one Mods option
*Max Quality (PC only)*.

## Credits and licences

- [driver-recomp](https://github.com/alexbeavs-ps1-ports/driver-recomp): the Driver 1 recompilation this
  builds on. This project's code is **GPL-3.0** like it (see `LICENSE`).
- **psxrecomp**: the recompiler / runtime framework used by driver-recomp, **PolyForm Noncommercial 1.0.0**.
  The files under `runtime_patches/` are patches to it and copies of its sources, under that licence
  (`runtime_patches/LICENSE-psxrecomp.txt`): noncommercial use only.
- [REDRIVER2](https://github.com/OpenDriver2/REDRIVER2): reverse-engineered Driver 2 source. Many Driver 2
  features here are ported from its functions (cited in the code and in `chicago/NOTES.md`).
- [OpenDriver2Tools](https://github.com/OpenDriver2/OpenDriver2Tools): Driver 1 / Driver 2 level and data
  formats (DriverLevelTool, `regions_d1.cpp`, `d2_types.h`).
- Driver and Driver 2 are by Reflections Interactive. Unofficial fan project, not affiliated with or
  endorsed by the rights holders. **No game data is included**: you need your own Driver 1 disc and both
  Driver 2 discs.
