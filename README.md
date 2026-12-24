# Driver 1 Pro

**Driver 1 Pro** is Driver (1999) on your PC, with the cities of both Driver 1 and Driver 2 in one place.
You drive Driver 1's **Miami, San Francisco, Los Angeles and New York** and Driver 2's **Chicago, Havana,
Las Vegas and Rio de Janeiro**, and you can play **Driver 2's story** too. It runs on
[driver-recomp](https://github.com/alexbeavs-ps1-ports/driver-recomp), which turns the PlayStation game into a
native PC program. On top of that come sharper graphics, smooth edges, rewind, a big cheat menu and a friendly
launcher. Everything is built on your PC from **your own discs**. No game files are included or downloaded.

> This is an unofficial fan project. Driver and Driver 2 are by Reflections Interactive. It is not affiliated
> with or endorsed by the rights holders.

## Features

**The big things**
- **Driver 1 and Driver 2 cities in one game.** Take a Ride has two pages: Driver 1's cities and Driver 2's cities.
- **Pick the time and weather** for every city: Day, Night, Rain, Dawn or Dusk (Driver 1's cities also get Snow).
- **Driver 2's story.** Undercover has *New Game (Driver 1)* and *New Game (Driver 2)*. All 37 Driver 2
  missions, in order, with their own save.
- **Get out and walk**, like Tanner in Driver 2: stop the car, then hold Up + Triangle. In Take a Ride you can
  take another car.
- **Any car in any city.** A car select screen lists every Driver 1 and Driver 2 car.
- **Driver 2 as it was** in its cities: its traffic, police, cars, music, skies, sounds and car physics.
- **Pick your car's colour** in the car select (Up / Down), from the paints the game itself has.
- **See where you start:** a map of the city shows the start point; Left / Right moves to the next one.
- **Extra places** in Take a Ride: Newtown, Los Angeles by day, the Interview and the Desert.
- **Film Director and replays** work in every city. Cheats you use are recorded in replays.

**Quality of life**
- **Easy first setup.** A short guide: add your three disc images (each one is checked right away), press
  *Build my game*, wait, then one big PLAY button.
- **Rewind:** made a mistake? Press F8 (or Select + R3), pick a moment and go back.
- **Cheat menu with 36 cheats** on several pages: Driver 1's own plus new ones like Mirror, Giant, All Buses
  or GTA View. Every cheat is explained under [Cheats](#cheats).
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
- **The original is still there.** Driver 1's own cities, missions, menus and look are all in it.

## What you need

- **Windows 10 or 11, 64-bit.** Developed and tested on Windows 11. You don't need anything else installed first:
  no Visual C++ package, .NET, DirectX package or Python. Driver 1 Pro brings or downloads everything it needs.
- **A PC or laptop from the last few years.** Tested on a desktop PC and a 2025 mid-range laptop. Older
  machines have not been tested yet: there, use Sharpness 1x or 2x and leave Extra draw distance off.
- **A graphics card driver with Vulkan or OpenGL 3.3.** Almost every PC from about 2012 on has one. Use the driver
  from Windows Update or from NVIDIA, AMD or Intel. Integrated laptop graphics work at Sharpness 2x. Driver 1 Pro does
  **not** work over Remote Desktop, in a virtual machine, or on a PC that only has the "Microsoft Basic Display
  Adapter". If the driver is missing, Driver 1 Pro tells you so when it starts.
- **A normal folder that you can write to.** Unzip into a short folder (path up to about 100 characters), not into
  Program Files. Good: `Documents`, `Desktop` or `D:\Games`. Your disc images may be in a folder with letters like
  ä, ö, ü or é; the Driver 1 Pro folder itself needs a path with English letters only (if it isn't, the launcher
  tells you to move it).
- **About 5 GB free disk space**: about 3 GB for Driver 1 Pro and its tools, plus your disc images (about 2 GB).
- **An internet connection for the first setup** (about 290 MB of free tools; nothing else to install).
- **Your three discs**, US versions (NTSC-U). Other versions or regions are not accepted:

  | Disc | Serial (printed on the disc and the case spine) |
  |---|---|
  | Driver (USA), version 1.1 | SLUS-00842 |
  | Driver 2 (USA), Disc 1, version 1.1 | SLUS-01161 |
  | Driver 2 (USA), Disc 2, version 1.1 | SLUS-01318 |

  The version number is not printed. The launcher checks it when you add the disc image.
- **Optional:** a copy of your own PlayStation's BIOS, model **SCPH-1001** (USA, BIOS v2.2, 512 KB).
  You don't need it: the free **OpenBIOS** is included and works for everybody.
- **Optional:** Driver 1 beta and demo discs unlock beta content (Mods > *Beta content*): the *Euro Demo 43*
  (Europe) magazine demo disc (SCED-01153), the *Euro Demo 44* demo disc and the *V4.11* beta disc. They add beta
  cars, beta skies, the beta menu music, a cut cutscene and an Undercover car garage. Without them the game is
  complete; the beta items stay greyed with a hint naming the disc.

## Install

**1. Make disc images of your own discs.** Use a PC with a CD/DVD drive and any free CD-copying program that
can save a disc as **BIN/CUE**. If it asks for a mode, pick *raw* / *2352 bytes per sector*. Copy each disc on
its own: Driver, Driver 2 disc 1 and Driver 2 disc 2. You get a small `.cue` and a big `.bin` file for each.
Keep each pair together. Plain `.iso`, `.chd`, `.pbp` or `.ecm` files don't work.

**2. Download Driver 1 Pro** from the [Releases page](https://github.com/Metalproz/Driver-1-pro/releases):
**Driver-1-Pro-<version>.zip**. Unzip it (right-click > *Extract All*) into a short folder (path up to about 100
characters), not into Program Files. The folder holds just three things:
- **Driver 1 Pro.exe**: start this one.
- **README.txt**: the few things to know for the first start.
- **Driver 1 Pro files**: everything else (the launcher, its tools, later the game built from your discs and your
  saves). Keep it next to *Driver 1 Pro.exe*.

Nothing is installed on Windows; delete the folder to remove Driver 1 Pro.

**Or install with Quiver Launcher.** [Quiver Launcher](https://quiverlauncher.com) installs and updates PC ports for
you. Search the catalog for **Driver 1 Pro** and press **Install**. Quiver downloads
`Driver-1-Pro-<version>-windows-x64.zip` from this repository's Releases page and puts it in its own folder. Press
**Play**: the Driver 1 Pro setup guide opens, exactly as described in *Playing* (your disc images,
**Build my game**, then **PLAY**). If Quiver asks which file to download, pick `Driver-1-Pro-<version>-windows-x64.zip`.

When Quiver offers an update, just accept it. Your saves, settings, Mods choices, disc setup and the game built from
your discs stay. The next start shows the launcher once: it checks what the update changed and rebuilds only that
(often nothing). Then **PLAY** works as before.

Nothing else needs to be installed. The tools Driver 1 Pro needs (Python, Driver Recompiled 0.3.6 and its build
tools, about 290 MB) come from their official websites, are checked with a fingerprint (SHA-256) and stay inside
the Driver 1 Pro folder. The first setup needs an internet connection; after that everything works offline.

**3. Start Driver 1 Pro.exe.** Its setup guide opens (see *Playing*): add your three disc images, press
**Build my game**, wait while your PC builds the game from your Driver disc and the four Driver 2 cities from your
Driver 2 discs (about an hour, once; you can keep using your PC, pause it, or close it and go on later), then
press **PLAY**.

**"Windows protected your PC".** Driver 1 Pro's files are not code-signed yet, so Windows SmartScreen may warn
the first time you open *Driver 1 Pro.exe*. Click **More info**, then **Run anyway**. (Code signing for
open-source projects is being looked into.)

**Tip:** right-click the downloaded zip > **Properties** > tick **Unblock** > **OK** before unzipping; then Windows
won't ask at all.

**Updating.** Open your Driver 1 Pro folder (the one with *Driver 1 Pro.exe* in it; for an install made with
the old Installer, type `%LOCALAPPDATA%\Programs\Driver 1 Pro` in Explorer's address bar). Extract the new zip right
into that folder and choose *Replace the files*. Then start *Driver 1 Pro.exe* and press *Build my game* once.
Your saves, settings, Mods choices and disc setup stay. Extracting into a new folder starts a fresh install
instead. Quiver: just accept the update.

**Uninstalling.** Delete the Driver 1 Pro folder. To keep your memory cards, copy their *saves* folder first:
*Driver 1 Pro files\saves* in a download you unzipped fresh, or the *saves* folder right next to *Driver 1 Pro.exe*
in an older folder you updated (or a Quiver install). An older installer version: Windows *Settings > Apps > Driver 1
Pro > Uninstall*.

## Playing

**First start.** The launcher opens a short guide with four stops, shown as a road at the top:
1. **Start:** what happens, and a quick check of your PC (Windows, free space, graphics).
2. **Discs:** drop your three disc images (or a whole folder) anywhere on the window, press *Choose files...*,
   or *Look on this PC* (it looks in Downloads, Desktop, Documents and USB drives; nothing leaves your PC).
   Each disc gets a green tick only when it is the right game, the right version and a complete copy; otherwise
   it says what is wrong and what you need instead.
3. **Build:** one press on **Build my game** gets the free tools, builds the game from your Driver disc and the
   Driver 2 cities, with the time left. You can pause it, make it quieter, or close it: finished parts are kept
   and it goes on where it stopped, even after a restart. Your PC does not go to sleep while it builds. If
   something stops it (a full disk, no internet), it says so plainly, with *Try again* and *Copy report*.
4. **Drive:** **PLAY**. A plugged-in controller is used for player 1.

The free BIOS is used; your own SCPH-1001 BIOS can be chosen later in Settings.

Next time you get the main screen: one big **PLAY**, plus Mods, Settings and Disc setup.
The Discs stop has two help buttons: *I only have the discs, not copies* and *Where is the number on my disc?*

**Controls.** Driving uses Driver's own controls; a controller is recommended. Keys can be changed in
Settings. The new keys:
- Get out of the car: stop, then hold **Up + Triangle**. Get in: walk to a car and press Triangle.
- Rewind: **F8**, or **Select + R3**.
- Cheat menu pages: **Left / Right**.
- Developer Mode (Mods): **F5** or **L3 + Triangle** puts the car back on its wheels; **F10** shows the info
  panel; **F9** or **L3 + R3** saves a snapshot for bug reports.

**Saves** are memory card files: `saves/card1.mcd` and `saves/card2.mcd`, in *Driver 1 Pro files* for a download
you unzipped fresh, or right next to *Driver 1 Pro.exe* in an older folder you updated (or a Quiver install).
Driver 2's story has its own save on the card. Back up this folder now and then.

## Cheats

Driver 1 Pro has a big cheat menu: Driver 1's own cheats plus many new ones. They work in Take a Ride and in
the missions, in all eight cities.

**Opening the menu.** Choose **Cheats** on the main menu, as in the original game. A cheat shows up once it is
unlocked: finish the Undercover story as in the original, or switch on **Unlock All** in the launcher's Mods
list to unlock every cheat (and every city) at once.

**Using it.** Up / Down picks a cheat, Cross turns it On or Off, **Left / Right** turns the pages, Triangle
leaves. Cheats stay on until you turn them off, and replays record the cheats you used.

**Pairs.** Some cheats can't run together, so turning one on turns its partner off:
Tank / One Hit, Nightmare / Hell, Minis / Giant, Infinite Mass / Feather, Low Gravity / High Gravity,
Horn Jump / Super Horn Jump / Mega Horn Jump, Super Speed / Ultra Speed, Ping Pong / Ping Pong Ultra,
Wide View / GTA View.

### Driver 1's own cheats

- **Credits**: plays the credits, as in the original game.
- **Invincibility**: your car takes no damage.
- **Immunity**: the police leave you alone.
- **Rear Wheel**: the car steers with its back wheels, like a forklift.
- **Minis**: your car shrinks, together with everything that belongs to it (wheels, lights, smoke, camera,
  how close you need to be to hit something, Tanner getting in and out). Partner: Giant.
- **Stilts**: your car rides high above its wheels on long legs.
- **Antipodean**: the world is turned upside down. Works together with Mirror.

### Damage and difficulty

- **Tank**: your car takes about five times as much damage before it's wrecked. Partner: One Hit.
- **One Hit**: the first real hit wrecks your car. Partner: Tank.
- **Nightmare**: every traffic car chases you like a police car. Partner: Hell.
- **Hell**: like Nightmare, but the chasers never wreck and drive about twice as hard. Partner: Nightmare.
  With Nightmare or Hell on, no parked cars are placed.
- **Freeze Timer**: mission countdowns stop, in Driver 1 and Driver 2 missions. A bomb timer that only starts
  once you've planted the detonators (Driver 2) still runs.

### Your car

- **Giant**: your car grows to one and a half times its size, with everything that belongs to it, and it hits
  harder. A car you take over keeps its own size. Partner: Minis.
- **Low Poly**: every other car is drawn with its simple low-detail model, at any distance. Your own car stays
  fully detailed.
- **Infinite Mass**: you act as if you were infinitely heavy: cars you hit fly away and you're hardly pushed.
  Partner: Feather.
- **Feather**: the opposite: you can't push other cars at all and bounce off them. Partner: Infinite Mass.
- **Ghost**: you drive through every other car (traffic, parked, police, mission cars). Walls and buildings
  still stop you. Missions where you have to ram a car can't be finished with it on.
- **Handling**: about one and a half times the grip: sharper turns, less sliding.

### Physics and speed

- **Low Gravity**: you fall more slowly and jump higher. Partner: High Gravity.
- **High Gravity**: about one and a half times normal gravity. Partner: Low Gravity.
- **Horn Jump**: the horn makes the car hop, once per landing. In a police car, any R1 press hops.
- **Super Horn Jump**: a hop about three times as big; the landing doesn't damage the car.
- **Mega Horn Jump**: twice as big again, a very high jump.
- **Super Speed**: a stronger engine and about twice the top speed. Partner: Ultra Speed.
- **Ultra Speed**: about twice as strong again. Partner: Super Speed.
- **Noclip**: you drive through buildings, walls and scenery. You still hit other cars and stay on the ground.
- **No Drowning**: you drive over water instead of sinking, and Tanner can walk on deep water.

### The world, traffic and camera

- **Mirror**: the whole city is flipped left to right (roads, traffic, minimap, missions, sky). Menus, cars and
  steering stay normal: left is still left. Works together with Antipodean.
- **Ping Pong**: when two cars collide they fly apart much harder than normal. Partner: Ping Pong Ultra.
- **Ping Pong Ultra**: the same, twice as strong. Partner: Ping Pong.
- **Chaos**: about once a second, one random traffic or police car is flung in a random direction. It never
  picks your car.
- **All Buses**: every traffic and police car becomes a bus or truck, one model per city. The police buses are
  plain and silent (no light bar, no siren) but still chase you like police.
- **Wide View**: the chase camera sits further back and higher. Partner: GTA View.
- **GTA View**: the camera looks straight down from high above your car, like the first GTA games. North is
  always up, and the draw distance is shorter. Partner: Wide View.

### Coming in the next version

- **Leave Car**: get out at any time (Up + Triangle): at full speed, in mid-air, upside down or in the middle of a
  chase. The police keep chasing you, and the car rolls on without you.
- **Return to Faults**: hold **L1** on a flat street and the ground under you drops away. You fall to a lower
  level and land on a street you can drive on, like Driver 2's famous glitch. Drive into the next part of the
  city and the car sinks and is wrecked; **Play Again** brings the street back. On a hill or a kerb, L1 does
  nothing.

**Records.** As in the original game, some cheats (for example Rear Wheel, Minis and Stilts) keep that run out
of the high-score records.

## Questions and problems

**The launcher or game window is black.** This happens over remote desktop on a PC with no monitor connected:
OpenGL windows show black there. Play at the PC itself with a monitor connected.

**"This is a different disc" or "This is Driver, but a different release".** Only the three US discs above
are accepted. European, Japanese and other releases have different files and would give a broken result.

**"Not a readable disc image".** Make a new BIN/CUE copy in raw mode (2352 bytes per sector), and pick the
`.cue` file, not the `.bin`.

**Do I need a BIOS?** No. The free OpenBIOS is included. Your own BIOS must be from a SCPH-1001 console.
It is made from your own PlayStation; if that sounds complicated, keep the free one.

**The tools could not be downloaded.** The first setup needs internet (about 290 MB). Check the connection and press *Try again*. If it still stops at a download, check the PC's date and time and let Windows Update run once. Details are in `install_log.txt` in the Driver 1 Pro folder.

**Smart App Control or my antivirus blocks it.** Allow *Driver 1 Pro.exe* and its folder, or turn Smart App Control off
(Windows Security > App & browser control). The first start builds the game on your PC, and Windows does not know
those files yet.

**Driver 1 Pro stops with an error message.** Please open an issue on the
[Issues page](https://github.com/Metalproz/Driver-1-pro/issues) and attach the files the message lists:
`psx_last_run_report.json` and the `.dmp` file from the `crash` folder.

**The build stopped.** The guide says why (for example a full disk) and what to do. Finished parts are kept; press *Try again*. *Copy report* gives a short report for a bug report (no names or folder paths).

**The game is slow on my laptop.** Plug it in. Set Sharpness to 2x, and switch off Extra draw distance,
Max Quality and Extra-smooth edges.

**Vulkan is missing in Settings.** Your graphics driver may be too old for Vulkan: update it from your graphics card maker's website, or use OpenGL.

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
  hooked into the game (Driver 2 traffic AI, on foot, story missions, cheats, menus). `driver_chicago.c` is a
  short master file: its code is in the parts `driver_chicago_01_surface.c` .. `_15_peds_frame_register.c`,
  #included in that order as one translation unit (table of contents in the master).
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
   to `CODEGEN_SETUP_SOURCES` (not the `driver_chicago_NN_*.c` parts: `driver_chicago.c` includes them); add the POST_BUILD steps that copy `mods/preloaded/packages` and apply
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

The installer does all of this by itself: `install/` holds the pinned downloads (`pins.json`), the framework changes as whole files (`install/kit`, refreshed with `install/make_kit.py`), the backend (`install/backend.py`: tools, game build, Prepare, launcher shell) and the release builder (`install/make_release.py`). A build from a fresh clone gives the same generated code and objects as the development tree (see `chicago/NOTES.md` #232).

### How updates keep your files

Quiver (and unzipping the portable zip over an older copy) updates by unpacking the new release over the folder:
files in the zip replace the old ones, nothing is deleted. The `Driver-1-Pro-<version>-windows-x64.zip` therefore
never contains a file your copy changes: no `game.toml` (your disc list), `bios.cfg` (your BIOS choice),
`settings.toml`, memory cards, Mods state, tools or the game build. The launcher creates `game.toml` and `bios.cfg`
on the first start. `driver1pro_release.txt` names the version; until the launcher's **Prepare** check has run for
that version, the launcher does not hand over to the old game build. Files an older release shipped and the new one
does not are removed only if they are unchanged (`driver1pro_files.txt`).

### Re-apply after a Quiver update

Quiver lists this folder as its app "Driver". Accepting a driver-recomp update there (28.11.: v0.3.8 over our v0.3.6 tree)
extracts the new release zip over the folder: `psxrecomp/`, `recomp-ui/`, `CMakeLists.txt`, `game.toml`, `seeds/` and the root
files are overwritten and new upstream files appear; `driver_personal/`, `build-*/`, `generated/`, `disc/` and `saves/` stay.
Symptoms: compile errors around `mod_plugins.h` (psx_mod_swap_disc, psx_mod_set_cpu_overclock), build_package says
"Driver (USA) (v1.1) is not registered".

1. Don't start Driver from Quiver until this is done; announce the window in WORKLOG (nobody builds meanwhile).
2. `python driver_personal/install/reapply_after_update.py --dry-run`: check `OUT/inventory.txt` (kit / upstream / new / game.toml).
3. `python driver_personal/install/reapply_after_update.py --prove`: restores from `install/kit` and the pinned v0.3.6 zip
   (`install/pins.json`), moves the newer release's extra files to `OUT/quarantine`, rebuilds `game.toml` (dev prelaunch +
   disc roster), then checks a scratch `generate` against `generated/` and a scratch build for 0 errors. It never writes
   `build-dev/`, `build-release/`, `saves/` or `dev/`.
4. If the disc roster is gone: `python driver_personal/chicago/inputs.py register IMAGE.cue ...` with your own images.
5. Exact check (optional, `chicago/NOTES.md` #260): a rebuild at the same build path gives objects identical to the last
   build except for sources edited since; a relinked exe differs from the old one only in the link timestamp.
6. Stop it happening again: with Quiver closed, set the Driver entry's `"preferredVersion"` in `D:\recomps\apps.json` to the
   version in `version.txt` (`chicago/NOTES.md` #260).

## Repository layout

| Path | What |
|---|---|
| `chicago/` | converter, package builder, disc input reader (`inputs.py`, `psxiso.py`), exe patches, plugin sources (`c###/`) |
| `chicago/NOTES.md` | the technical record: formats, engine addresses, every fix and its proof, ruled-out ideas |
| `chicago/devtools/` | `dt.py` (snapshots, live inspection, test launches), `levcheck.py`, `run.py`, `runner/` (automated game tests + MCP server) |
| `driver_chicago.c` + its parts `driver_chicago_NN_*.c`, `driver_personal.c`, `driver_gameplay.c` | plugins: Driver 2 cities, Developer Mode, Unlock All |
| `manifest_overlay/` | the Mods entries (Skip Intro as byte-checked exe patches) |
| `runtime_patches/` | psxrecomp / launcher changes as diffs, history (licence below) |
| `install/` | installer + portable backend, pinned downloads, the framework kit (whole-file overlay of psxrecomp / recomp-ui, the source of truth for installs), release builder, setup wizard, SignPath / CI preparation |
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

Long term, Driver 1 Pro should also run on a real PlayStation. New engine features therefore get a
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
