# Chicago → Driver 1 port

Driver 2's Chicago replaces Los Angeles
in Driver 1 (USA v1.1, SLUS-00842). Decisions (user, 2026-10-09): replace a D1
city first, 5th city later; milestone 1 = Take a Ride with traffic + cops; D2
music and car models; opening bridges fixed down; no on-foot; D1 look/feel.

## Status (22.12.2026)

All 8 cities run; current state and versions: `ROADMAP.md`. This file = reference (workflow, formats, addresses, patches, host-only
list, resolved bugs) + the newest investigations. Older investigations: `NOTES_ARCHIVE.md`; find them, and everything already
**ruled out**, in `NOTES_INDEX.md`. The first sections date from October; newer facts in later sections win.

## Workflow

| what | where |
|---|---|
| inputs (from the user's discs, not shipped) | Option A (16.10.): read from the registered disc images (`chicago/inputs.py`, disc list `<app>/game.toml [game] discs`, cache `<app>/setup_cache`); the old hand copies `work/d1_*.lev`, `work/d2_CHICAGO.*` only with `CHI_INPUTS=work` |
| converter | `python convert.py` → `work/chicago_d1.lev` (~5 min); one-command setup from the discs: `python setup_chicago.py --build build-test` (day + night + package, cached) |
| package | `python build_package.py --install --chicago work/chicago_d1.lev` (writes mods/preloaded; --install required since 13.10., test copies use CHI_PKG_DIR via dt.prepare; without --chicago the chicago-la feature is dropped!; test-bigmiami removed 13.10., R18) |
| EXE patches | `python exe_patches.py disc/SLUS_008.42.orig --apply disc/SLUS_008.42`, then psxrecomp `generate --bios D:/recomps/games/SCPH1001.BIN`, then `rebuild` |
| plugin source | `driver_chicago.c` (C897) = master with a table of contents; code in `driver_chicago_01_surface.c` .. `_15_peds_frame_register.c`, #included in order (one translation unit). 'driver_chicago.c NAME' in NOTES / WORKLOG / comments = that NAME in one of the parts: `grep -an NAME driver_chicago*.c`. `chicago/split_chicago.py`: join (one file again), update (old one-file diffs), verify |
| test build | `build-test` (CHI_TEST_BUILD=build-test for dt/lab) when the user's dev client is running |
| probe env | probes.json "env" reaches only the converter / package build (publish_playable); the running game never sees it. Runtime switches (plugin getenv, CHI_C88_*) cannot be probed: make the wanted behaviour the default (or package data) before a probe (C90, 24.10.). |
| probe packages | publish_playable.py used to copy mods/packages (incl. driver.personal's manifest) from build-dev, so new features / options from build-test never reached probes. Fixed by Strategy (24.10.): the probe copy overlays the probe build's packages except driver.chicago. After adding a manifest feature, check the probe folder's manifest. |
| user's dev client | `build-dev` (desktop shortcut "Driver (dev client)" = cmd /c "Driver (dev client).bat" since the 44 ship: the bat sets the approved probe's runtime switches); the user plays this, with dev mode, snapshots (F9 / L3+R3), hang dumps, debug server :4370. Never write test packages or state into it; rebuild only when it is not running. |
| frozen release | `build-release` (Quiver launches it); updated only when the user declares a release |
| tests | `devtools/dt.py` (snaps, live, spots, soak, addspot, dis) on copies in `<app>/devtest/`; issue spots in `devtools/spots.json`; results `devtest/_out/` |
| test windows (Infrastructure #47, 07.11.) | every test launch goes through `dt.launch` (runner, mcp_server, all tests): headless by default; DT_WINDOWED=1 copies now open WITHOUT activation (SDL3 hint SDL_WINDOW_ACTIVATE_WHEN_SHOWN=0 via env + STARTUPINFO SW_SHOWNOACTIVATE) and `dt.park_window` moves them off-screen (left of the virtual desktop), to the bottom of the z-order and sets WS_EX_NOACTIVATE (Windows' focus fallback skips it); a ~0.1 s flash at the centre remains while the game creates its window (it moves only once the game pumps messages; removing it needs a runtime start-position option). Checked: OpenGL / Vulkan / Vulkan-Beetle c198_vk_smoke Miami PASS, screenshot + present_shot real pictures, never foreground, EMU 100 % in level (GL frames 16.7 ms); the S0 rows (non-foreground on-screen window, desktop) were 100 % too. DT_FRONT=1 = old behaviour (centred, activated): use it for perf rows that must measure a foreground window (the laptop throttles background windows, C201). spotplay (user play) unchanged |
| silent tests (Infrastructure #70, 08.11., user: no sound from background tests) | `dt.launch` (runner, mcp_server, every test) starts each copy with SDL_AUDIO_DRIVER / SDL_AUDIODRIVER = dummy (SDL3 / SDL2): the dummy device pulls the stream in real time (pacing unchanged) and nothing reaches the speakers; the debug server's audio_wav / audio_stats taps (spu_out, voices) sit before the host device, so WAV captures and spu events are unchanged. Checked: windowed c216_maps chicago,miami 6/6 with WAV rms ~9300 while the game had no MMDevApi / AudioSes loaded (DT_SOUND=1 control: both loaded). `DT_SOUND=1` = audible (old behaviour). Copies started before 08.11. ~19:00 keep their sound until relaunched; spotplay (user play) unchanged |
| user spot play | `Driver (spot).bat` / `devtools/spotplay.py C4|spotname`: windowed copy `devtest/play_<spot>` of build-dev (same exe + installed level, user's input settings, own memcards, port 4377) starting Take a Ride at the spot; menus driven automatically |
| playable copy (laptop) | `python driver_personal/publish_playable.py`: build-dev → `<OneDrive Desktop>/Driver Chicago (playable)` (Play Driver.bat, Play at spot.bat + spots.txt, fixpaths.ps1 rewrites BIOS/disc/memcard paths per PC; dev/ syncs back). Republish after each build-dev update |
| lab | `devtools/lab.py run` (continuous, 6 slots, ports 4400+): job queue `lab.py add capture|soak SPOT experiment=.. env={..} pokes={..}`, converter variants cached as `work/var_*.lev`, idle soaks, regression captures on a new build-dev exe; events in `devtest/_lab/events.log`; **health alert**: 3 failures of one kind in a row or >50% of the last 15 min → `LAB ALERT` line in WORKLOG.md + idle rotation paused (resumes after 3 passes or a new exe); a game that exits (crash, PC=0) is reported as `GAME EXITED PC=.. ra=.. stack ..` (`dt.exit_info`, from run.log + psx_cps_exit_trace.json) instead of ConnectionRefused |
| quiet runner | `devtools/run.py -- CMD` (full log in `devtest/_out/logs/`, capped output) for converter/package/soak/export runs |
| independent LEV check | `devtools/levcheck.py LEV [--world] [--vs OTHER]` → DriverLevelTool parse + texture/OBJ export + counts (2026-10-11: converted 195,243 objects / 847,769 faces / 34 pages; D2 original 220,664 / 1,158,100; LA 63,927 / 323,781) |
| drive test | `devtools/drivetest.py NAME D2X D2Z DIRX DIRZ [--secs N] [--lev LEV] [--port P]`: holds a direction on a test copy and samples the car's height, damage and upside-down counter (lifts, drops, wrecks; the soak/capture jobs don't see those). The car spawns facing north (west at some street spots), its 90° turns are unreliable: test north-bound or straight. Car y is UP (street ≈ 164 at the centre, trench floor 1352 → -1188) |
| restart loop | `devtools/restartloop.py NAME SPOT [--lev LEV] [--port P] [--loops N] [--dir DX,DZ]`: drives straight (into the water at beach_n), waits for Game Over, presses Play Again, then checks alive / kernel / model table / city per loop (C26 reproduction: hangs after a restart at beach_n, pc 0 epc 0x8002D260, with and without the plugin selector) |
| OpenDriver2Tools | binaries `D:/recomps/refs/OpenDriver2Tools-bin/` (DriverLevelTool: D1/D2 viewer with D1 road overlay, OBJ/TGA/overmap export; DriverImageTool: D1 PSX sky unpack, D2 SKYn.RAW; DriverSoundTool: D2 MUSIC.BIN→XM, BLK→WAV); source `D:/recomps/refs/OpenDriver2Tools/` (`regions_d1.cpp`, `d2_types.h`: D1 ROADS 16 B, JUNCTIONS 44 B, ROADBOUNDS 20 B, road-map cell = height s16 \| type 10 bits \| angle 2 bits, roadm = road index per cell) |
| reference source | `D:/recomps/refs/REDRIVER2` (Driver 2 decompiled to C; same engine family), psx-spx for hardware |
| Claude Code | `D:/recomps/CLAUDE.md` (rules, read order), skills `/chi-status /chi-build /chi-spot /chi-levcheck /chi-wrapup`, subagents `chi-investigator` (game runs) / `lev-analyst` (offline), guard hook `D:/recomps/.claude/hooks/guard.py`; `driver_personal/` is a git repo (work/ ignored) |

Converter switches: `CHI_START=x,z` (D2 coords, start position), `CHI_EXPERIMENT`
(`no_coll[=ids]`, `clear_sf6`, `pvs_full`, `no_subremap`, `no_near`, `tile_nocull`,
`no_area_tex`, `no_trench`), `CHI_AREA_TEX` (default 220), `CHI_BIG_TILE` (3000), `CHI_SHRINK`
(3), `CHI_PER_AREA` (1), `CHI_SHARED`, `CHI_RAMP_STEP` (0: a street bridging a trench drops in;
N: stepped ramp), `CHI_WALLTOP` (1: ground on a trench wall follows the trench),
`CHI_MEDIAN_SNAP` (40: a cell that little above a neighbour takes the neighbour's level;
median kerbs in the trench, 1329 beside lanes at 1352, user 02:12).

Menu paths for QA (2026-10-12): Driving Games = from title triangle, right ×4, cross (carousel:
Undercover, Car Chase, Training, Cheats, Driving Games, Take A Ride, Options, High Scores); city list
starts at Miami 1 (Miami 1/2, SF 1/2, LA 1/2 = Chicago slot, NY 1/2). CITY 0x80096834 reads 0 in
Driving Games (not usable there). The timed modes (Pursuit, Getaway, Trail Blazer, Survival, Dirt Track)
end in Game Over within seconds under the dt input harness, but work when the user plays them
(R7): harness artifact, not a bug. Cross Town Checkpoint drives under the harness.

Level slots (EXP, 2026-10-12): disc /DRIVER/LEVELS/ has CREDITS, FLAT, FRISCO, IVIEW, LA, MIAMI, NEWYORK, TRAIN .LEV.
The exe's level path table at RAM 0x80086EC0 (8 pointers to 'LEVELS\*.LEV' strings at 0x80010054..0x800100D8):
0 MIAMI, 1 FRISCO, 2 IVIEW, 3 LA, 4 FLAT, 5 NEWYORK, 6 TRAIN, 7 CREDITS (= the credits city "Newtown"). CITY 0x80096834
holds this index (Take a Ride: Miami 0, SF 1, LA 3, NY 5). Name table 0x8008B328 (8 words); an unknown 0/0x7FFFFFFF
block at 0x80086E60..0x80086EBF. Forcing CITY=7 into Take a Ride crashes in the load (DISPATCH FATAL misaligned target):
a per-city table there is shorter than 8. File offset in SLUS = RAM - 0x80010000 + 0x800.
CITY users (EXP r2): accessed via lui 0x0009 + 0x6834; 78 sites. 8-case switches on CITY (sltiu 8 + jump table):
8004ED88 (tbl 0x800108A8), 80050C8C (0x80010990), 800525BC (0x80010A00), 80052624 (0x80010A20); a 6-case switch at 80052CF8
(tbl 0x80010C18, CITY 6/7 take the default). 18 table-indexed reads (lui bases 0x000A/0x0003/0x000B/0x000C/0x0045/0x0008;
the level table is read at 8006C2FC). CITY is set at 80068A00 (front-end struct 4(t0)), 8006ECC4, 8006EF4C/8006F078 (2080(gp)).
The CITY=7 crash: $ra 0x80077AC8 after jal 0x8007F544 (trampoline), target not from a switch table.
Take a Ride recipe (EXP 13.10.): triangle, right x5, cross, N downs, cross, ~3 s, cross on the Day/Night screen (Day default,
down = Night). The Take a Ride city list has 4 rows: Miami (0 downs, CITY 0), SF (1, CITY 1), LA/Chicago (2, CITY 3), NY (3, CITY 5);
"Miami 1/2" = that Day/Night choice. Day/Night flag candidates 0x801D2DB8 / 0x801D2DC0 (0 day, 1 night; recheck in Chicago).
Per-city RAM data (not changed by Day/Night): 0x800A531C (best table candidate), 0x800A0018, 0x800A0E20, 0x800BD97E, 0x800C0014;
0x8009B23C = the live player block. Details: research_day_music.md.
Day/Night flag = 0x801D2DC0 (set by menu code pc 0x801C2C04; 0x801D2DB8 is a per-frame mirror). Chicago in the LA slot shows NO
Day/Night screen (loads straight in) because original LA has none either (D1: LA is NIGHT-only, user 13.10.; checked with chicago-la OFF). 0x800A531C is filled at load (exe-static 32-B entries from 0x800A6E8C + per-object 32-B records),
its writers don't read CITY → no CITY-indexed exe table needed there; a new city's LEV supplies the records.
**Chicago slot + Day/Night (Infrastructure 13.10.):** row confirm callbacks (FRONTEND) set the Take a Ride mission
0x80096808: Miami 0x78, SF 0x7A, LA 0x7C, NY 0x7D; Miami/SF/NY's then open the Day/Night submenu 0x801C4AE4 (row table
0x801CE0FC, cursor 0x801D2DC0), whose confirm 0x801C4A7C adds the choice to the mission (+0 day, +1 night). MISSION.BLK
(LBA 63177) entry = mission - 0x20 (0x7C -> entry 0x5C: `a 2 2d 1 22 3 ... 13 x z`). Script switch at 0x8006897C (opcode-0x13,
jump table 0x800110D8): opcode 0x1F = night (sets 0x80096850 = 1; Miami/SF/NY night scripts differ only by it), 0x22 = CITY.
Chicago row = LA's highlight callbacks + Miami's confirm; the plugin maps CITY 3 with mission 0x78/0x79/0x7D back to 0x7C,
keeps day/night, points level entry 3 at the day or night LEV (sidecar chicago_slot.bin: 8 day words, LA start, Chicago start,
8 night words) and writes 0x80096850 right after the script parse. Night LEV: `CHI_D2_LEV=work/d2_CHICAGO_night.lev python
convert.py OUT` (same settings; day reconvert == full11 byte-exact); package `--slot --night LEV` (or CHI_NIGHT).

## Formats (both games: LUMPDESC container, `levfile.py`, byte-exact round trip)

- Sections: LOADTIME (lump 35 + sub-lumps), permanent tpages, INMEMORY (36),
  spooled (2048-byte blocks). D1 sub-lump lists: count first, no end marker.
- Roads: D1 ROADMAP 7 / ROADS 8 / JUNCTIONS 9 / ROADSURF 10 / BOUNDS 16, 17;
  D2 STRAIGHTS2 40 / CURVES2 41 / JUNCTIONS2_NEW 43. Shared: TEXTURENAMES 5,
  TEXTUREINFO 34, MODELNAMES 12, PALLET 25, MAP 2, MOCAP 22, CAR_MODELS 28,
  MODELS 1, SPOOLINFO 26, SUBDIVISION 20, OVERLAYMAP 24, CHAIR 33, LOD 21.
- Cells: D1 CELL_OBJECT 16 bytes, plain lists; D2 PACKED 8 bytes, typed
  sub-lists (0x4000 = event marker, e.g. bridges), end bit 0x8000.
- MODEL header identical (36 bytes). D2 bounding sphere = horizontal footprint
  only. Shape flags (REDRIVER2 mdl.h): 0x80 water, 0x400 tile, 0x2000 road,
  0x4000 sprite, 0x4 low barrier (D2 only), 0x10 no-collide.
- D1 surface: tile road map (1500-unit cells, height/type/angle per cell);
  D2: 1024-unit cells with planes/BSP and multi-level (bridges, Lower Wacker).

## Driver 1 engine facts (addresses)

| what | address / value |
|---|---|
| map lump | 0x8002DFEC: cell size must be 3000; regions < 351 |
| LOADTIME buffer | fixed 0x800D8600 (keep loadtime ≤ D1 size) |
| model table | 2048 entries at 0x9F000000 (was 800 at 0x800A0E20; 88 patches) |
| cell object buffer | 0x9F002000, 512 KB (InitCellData 0x80039748) |
| world renderer | 0x800307FC; group table at MODEL+0x1C (`d1models.py`); trap `j self` 0x80030B00 |
| ground tiles | list built in object loop (0x8002D0E0: 128 stack + 512 at *0x8009715C); drawn by 0x800270D4/0x80027240; LOD bands < 2000 near (0x800287A4), < 7000 (0x80097148) mid (0x80027098), < 9000 (0x80097144) far (0x80026FF0); per-poly routine bits at +0x24/+0x28; SUBDIVISION via +0x2C (ptr 0x8009714C) |
| sprites (trees) | 0x8002C6DC, fixed polys at +0 / +0x14 |
| object cull | 0x8002C5F0 (3D, bounding sphere as margin) |
| primitive buffers | 2 × 0x1E000 at 0xD8600 / 0xF6600 (B is followed by the road map tables 0x117220); OTs 0xD0200 / 0xD4400; current 0x80097530 (+0 ptr, +8 start). Per frame: tiles, then all objects in one batch (0x8002D664 → 0x80030ED0), then cars, skid marks (0x8002A084), HUD/minimap (0x80054F84) ≈ 0x5A00 |
| road map lookup | 0x8001EF00: 120 × 120 ring of 4 region tables (ptrs 0x8009D8F4), row parity flipped by *0x80097374 & 1; decoder 0x800354D8 |
| PVS | decoder 0x8003A2A0, counter must hit exactly 0; `pvs.py` |
| areas | switch 0x80033F9C (from 0x80039FE8), load 0x80033B10, model fix-up 0x80033E54 (ids at *0x800972D0), flag 0x800969E8, current 0x800972C0, region 0x8009732C |
| spool queue | 0x800A7BA4 (16-byte entries); reader 0x80034C74; reset 0x800337D4; indices 0x800969EC/F0, write 0x800972B0, sectors left 0x800971F8 |
| VRAM | 16 page slots at x 512–1023 (2 rows); slot→page 0x800BE4F8; CLUT row base per slot 0x800BE1BC+2 (8 rows/slot); area pages load slot 14 → 5 |
| misc | player pos 0x8009B0BC; VSync counter 0x80095250; kernel tables at RAM 0..0xC94 |
| player car | struct 0x8009B0A4 (D2 CAR_DATA-like): +4 matrix (m[1][1] at +0xC), +0x18 pos, +0x24 fposition (<<4), +0x30 quaternion (4096), +0x40 lin vel, +0x4C ang vel, +0xF8 heading, +0x114 damage zones (6 × int, clamp 0xFFF), +0x17C total damage (u16; max at 0x80096E7C; damage routine 0x8003FB98 adds to both; Invincibility path 0x80025AC0 zeroes both each frame = repair). Upside-down rule 0x80023428: m[1][1] < 100 counts game frames at 0x80096920, 181 → damage = max+100 = wrecked. Dev flip: driver_personal.c |

## Road network for traffic (`d1roads.py`, `CHI_ROADS=1`, Infrastructure 13.10.)
- Port of EXP's build_full.py merge v2 (ANYL MAXROADS=420 MINDEG2): D2 straights merged by direction, longest <= 420
  roads (421 resets the game), D2 junctions/curves with >= 2 kept roads = D1 junctions. Roads >= 50% in water (outside the
  converted land; the converter's first road-map pass gives the water cells) are left out: 378 roads / 235 junctions.
- **Lane rule (Miami, verified offline):** a road cell's roadh rot bits (>> 30) = its lane's travel direction: dir-0 (z) roads
  0 on the low-x side / 2 on the high-x side, dir-1 (x) roads 1 low-z / 3 high-z (cell frame of d1roads). The AI's mode
  (+0x30) and the per-road per-mode counts (0x8009E744 rows) follow it; all-rot-0 cells = no traffic. Road cells are forced
  to that rot and their ROADSURF planes stored pre-rotated (`roadsurf_lump(force=)`). Roads are 2-3 cells wide (D2 width
  NumLanes x 1024 x 1.32, at least one cell per direction); D1 NumLanes = cells across, LaneDirs bit k = high-side cell.
- **Junction exit slots (Miami/NY):** slot 0 = road on the -z side (ends there), 1 = +x (starts), 2 = +z (starts), 3 = -x
  (ends); ROADS ConnectIdx[0] = junction at the low end, [1] = high end; entry fromJunc = the road's other-end junction
  (-1 dead end); empty slot (-1, -1, 0, 0). The AI picks its mode as the exit slot it leaves by (EXP: 0x800175EC).
- Heights/water/flags of a roads build are identical to the same build without roads (checked vs full11).
- **Frame (fixed 13.10. 14:xx):** ROADS/JUNCTIONS/ROADBOUNDS use the game's road-map cell (col, row) = floor((x + W*750 + 750)
  / 1500), floor((H*750 - z + 750) / 1500) from the top = convert.py's grid. The spool regions count bottom-up: grid row r
  lives in region rz_n - 1 - r // 60 at row r % 60 (EXP's build_full stored roadm in region r // 60: mirrored, a third of
  the road cells on water; it also rounded instead of floor).
- **Junction cells (Miami, 234/234):** a box of cells valued 0x4000 | junction id, as wide as the crossing roads (2x2..3x3);
  JUNCTIONS (x, z) = the box's low corner; roads start next to it, aligned. 0x80021820 returns 1 only on such a cell, and
  traffic state 2 -> 3 (0x80017F58) needs that plus record +3 (set at 0x80013FB8.. when the car is < 650 from the junction
  (+0x18), the light phase 0x800970D8 & 3 matches its direction and the turn checks pass). 0x8000 = no road.
- Junction record (Miami): type 1 with 3-4 exits (0 at corners), pad byte 0x22.. (runtime bits; 0x800138A0 reads it), entry
  flags 4 with 3-4 exits else 0, extraFlags 0, lights timer/NS/WE 0 (runtime).
- **JUNCBOUNDS (lump 17, Miami 234/234, NY 258/258):** two int32 per junction = its box centre in world units from the
  map centre: ((x + w/2 - W/2) * 1500, (z + h/2 - H/2) * 1500). (build_full's 4 x s16 fit was wrong.) ROADBOUNDS: cells,
  x1 = x - W/2, y1 = z - H/2, x2/y2 inclusive, dir byte.
- **Road cell bits (Miami: 15467 road + 1247 junction cells, all):** roadh bits 26-29 = 0 and bit 0 set (low bits 1);
  other cells 0xF / bit 2 (low bits 4). Our road cells now follow it (water/bridge cells keep the water value).

## Traffic lights in Driver 1 (offline, Infrastructure 13.10.)
- One global cycle: NS state gp+0x8E4 (0x80097054), WE gp+0x8E0 (0x80097050), timer gp+0x8E8. Init 0x80021BEC (NS 1, WE 3,
  300 frames), update 0x80021C10 every frame (from 0x8002340C): 1->2->3->4->1, 300 frames in 1/3, 100 in 2/4. JUNCTIONS'
  lightsTimer/NS/WE are unused. Type-1 junctions apply it: AI 0x80013F48, player red-light check 0x8001AE14.
- 0x800970D8 is a frame counter (rand 0x8004FFF0 reads it); the AI gate's `& 3 == +0x24` is time slicing.
- Glows: 0x80052C10 per object -> per-city table [0x8008AE3C + CITY*4] {kind, model id, name ptr, flag}, ids resolved by
  model NAME at load (0x80052A78, model flag |= 4). CITY 3 (LA, also Chicago): TLIGHT00 k0, TLIGHT01 k1, SLIGHT00 k2,
  SLIGHT01 k3 (flag 1), SLIGHT02 k4. 0x80052CDC draws glow sprites (0x8004343C, colour per state) at per-kind offsets;
  object yang ~0/2048 -> NS state, else WE. Chicago models: TLIGHT01 1179, TLIGHT02 1182 (no kind), SLIGHT01 1174.

## Light glows, car texture pages, Chicago day/night, split cells (Infrastructure 13.10., build b8)
- Glows draw on objects in the 11-entry list 0x800A663C (models with shape flag 0x0004, set at load for the named
  light models). D2 models carried 0x0004 for other reasons (21): cleared in the converter. TLIGHT01 turned a quarter
  (faces -z like LA's; objects yang+16), TLIGHT02 renamed TLIGHT00 (kind 0). Plugin: Chicago glow offsets in CITY 3's
  code (0x800530E4.., helper 0x80053764: x a2-720, y -957/-876/-795, z -100; lamp 560/-1640) while Chicago is loaded.
- **Car texture setup (0x8003BDC8, store 0x8003C218)** writes a CLUT word per car polygon to 0x800BEA04 + 600*(page-5)
  + 20*tex: car textures must sit on pages >= 5 (LA: 5/6). Ours on pages 0-2 overwrote the texture page COUNT table
  0x800BE2F8, so every by-name sprite (0x80052240: FLARE1, LIGHTREF, SMOKE, ...) on a page >= 1 got a garbage record
  (dark squares). texrepack.renumber_permanent swaps the permanent pages to 5.. (keep_carpages = old).
- Chicago by day (plugin s_day_words): CITY==3 compares at 0x800298D8 (fog/sky colours), 0x8003A6B4 (ambient 0x282828),
  0x8003B19C, 0x8003C974, 0x80047030 (sun flare), 0x8004B248 (headlights always), 0x800437E0 (halo) -> 0x7F. Night: LA's
  night (CITY 3) on D2's night LEV, Driver 1 night flag 0x80096850 not set (no double dimming).
  **C39 (13.10.):** level init 0x8002360C also compares CITY with s1 = 3 (set at 0x80023720, so immediate scans miss
  it): 0x8002379C (calls the light halo / trail setup 0x800430B8) and 0x80023CD8 (lights flag 0x800970E8 = 1 -> player
  lamps via 0x8003B064 -> 0x80046234). Chicago day turns both into `b` (s_day_words); 0x800970E8 / 0x80097448 /
  0x80096AA4 then match Miami day. Other s1 compares in that function are not CITY (return values, gp+0x92C = 3).
- **Split cells** (user rule R12: only what is visible may be drivable): a land cell beside a level step >= 300 is
  sampled 4x4 (top D2 level per point); if own level and the neighbour's separate along the axis, the cell gets two
  side-by-side planes (own part / neighbour part, surface info 2: the engine picks by position, the plugin stays out).
  1468 cells in b8 (underbridge ramp's east quarter = the elevated road; c20_p2n deck edge inside the cut's cell).
  keep_fullcells = old. BEACH_GROW default 0 (R12 beach_n).

## City selector, D1 extras, minimap, sky, night water (Infrastructure 13.10., build b11)
- **D1 extras** (pages menu): Newtown/Interview/Training run LA's Take a Ride 0x7C with the script interpreter's CITY
  opcode 0x800689F8 (`lw v0,4(t0)` 0x8D020004) switched to `addiu v0,zero,CITY` while that mission loads; start moved
  like Chicago's (s_level_start). No timer/Game Over (QA-3: Newtown 300 s, Interview 120 s). CHI_EXTRA_LA=0 = their own
  missions (Credits 0x7F / 0xAE / 0xAA, Game Over ~40 s). **FLAT (CITY 4): dropped (user R20)**: a bare dev level
  (no car set, no by-name engine models SKY01-04/wheels/hubcap/ped heads, unreadable model-names lump); crashes at level
  start with any script. Row removed from the selector; fun fact in driver_personal/FINDINGS.md (F1).
- **Sidecar chicago_slot.bin** (27 words): entry 8, LA start 2, Chicago start 2, night entry 8 (0 = none), minimap frame
  6 (0 = LA's overlay), flags (1 = Chicago skies). The plugin also reads the old 12/20-word form.
- **Minimap (C12):** convert default CHI_POLISH_MAP=1; build_package detects a non-LA OVERLAYMAP and stores
  polish_map.params; the plugin writes them into the CITY 3 entry 0x8008B0C8 while Chicago is chosen (in the menu, before
  the level init reads it; 0x80096D2C/30 then follow by themselves), LA's saved values otherwise.
- **Sky (C10):** package ships SKY.BIN = D1's 13 skies byte-identical + Chicago day 13 / night 14 / rain 15 (polish_sky),
  relocated after the night LEV, DRIVER/DATA/SKY.BIN directory record patched (build_package.iso_record; CHI_SKY=0 off).
  Plugin: CITY 3's immediates 0x8004EDE0 (2) / 0x8004EDEC, 0x8004EE00 (rain 3) -> 13|14 / 15 while Chicago is chosen.
- **Night water:** Miami's SEA palette x0.17 (rounded) in the night conversion (texrepack.NIGHT_WATER, CHI_NIGHT_WATER):
  measured Miami Night sea = 0.161-0.181 of Chicago night's per channel, no tint (Chicago night has night flag 0).
- C7: polish_tex default CHI_POLISH_TEX=filter.
- **Car set by city/time (R19, b12):** convert.car_set(): CAR_SETS[(D2 city, day|night)] -> D1 level (CHI_CARS overrides:
  la/miami/sf/ny); Chicago day = Miami, night = LA. The car set gives the car models (28), palettes (25), special (car)
  pages and the car models' other textures (texrepack source "K"); wheels/peds/engine textures stay the base city's
  (LA). Palette entries for pedestrian textures (ARM1, CHEST1, ...) map by name onto the base city's copy. C42 (D2's
  own cars) can plug in as another car set.
- **C40 defaults (b13, user verdict 13.10.):** d1models CHI_POLISH_SUBDIV default "light" (= 0,1000000: every 0x20/0x40
  flagged polygon at the light fixed subdivision level 0x60; "none" warped buildings and was removed); polish_pvs
  CHI_POLISH_PVS default d2 (Driver 2's PVS masks in D1's window) with **32768 bytes per barrel** (C44: LA's larger
  barrel sizes shift the level heap up 57 KB -> full-screen palette/VRAM corruption at fps_drop_2; CHI_POLISH_PVS_BUF=la
  = old sizes, don't use). Check: SPOOLINFO pvs/barrel must stay 32768 x 4.
- **FPS stats for test tools (13.10.):** driver_personal_fps_tick() (driver_personal.c; called by the dev-mode vblank and
  by driver.chicago's model-table vblank, first caller owns it) writes the overlay's own numbers to mod memory
  **0x9F082310** (with the Chicago slot on; allocated on the first frame, logged as "FPS stats at"): +0 magic 0x31535046
  ("FPS1"), +4 FPS, +8 EMU % (once a second, as on the overlay), +12 frames drawn since boot, +16 VBlanks since boot,
  +20 one-second updates. Read with dt: struct.unpack("<6I", d.ram(0x9F082310, 24)); check the magic first.
- **Stall ring STL1 (C45, 13.10.)** right after it at **0x9F082330** (same allocation, 0x130 bytes in all): +0 magic
  0x314C5453 ("STL1"), +4 stalls so far (in game only: >= 6 VBlanks between two game frames, i.e. the draw buffer
  0x80097530 did not swap; only once a region is known, so boot and level loads don't count), +8 longest gap (VBlanks), +12 stalls recorded (ring slot = (n - 1) % 8), +16 ring of 8 x 32 B:
  gap (VBlanks), player x, z (when the next frame came), area before / after (0x800972C0), region before / after
  (0x8009732C), flags (1 = area loading flag 0x800969E8 set during the gap, 2 = spool sectors left 0x800971F8 > 0 during
  the gap, 4 = loading/spool already active when the gap began). Read: struct.unpack("<4I", d.ram(0x9F082330, 16)) and
  struct.unpack("<64I", d.ram(0x9F082340, 256)).

## Converter (`convert.py` + modules)

1. World scale ×1.32, centred (`worldscale.py`): 540 × 570 cells, 18 × 19 regions.
2. Models (`d1models.py`): generated polygon groups/planes; 20/21 → 10/11;
   tiles and sprites kept as is; bounding spheres fitted to vertices; LA's
   engine models appended (BOEING hidden).
3. Visibility (`pvs.py`): per-cell view radius 5–9 by polygon budget.
4. Areas: every region gets 2 switch entries (border: neighbour + own; inner:
   own twice, axes in a checkerboard); the switch rule is simulated cell by
   cell (`loadable_areas`) and each area's set covers every region it can be
   loaded in; areas split above 220 textures (21 areas, 1.65 per region).
6. Road map (`road_levels`, cached pkl → `road_values`): D2 surface per 1500
   cell, one level (D1: first shape polygon wins, 0x8001F274; the test is 2D
   only, height = plane − cell height, plus a hardcoded SF box at 0x8001F34C):
   nearest street level, except (`trench_rule`, switch `no_trench`): a sunken
   level (y ≥ 300 down, trench freeways at 1352) wins over the street above it,
   so a street bridging a trench gets a stepped ramp down into it and up again
   (`CHI_RAMP_STEP` 200: 6 cells of 193 per side along its own road cells,
   kerbs beside the ramp follow it; 0 = plain drop at the bridge edge), and ground
   cells on top of a trench wall take the trench height (`CHI_WALLTOP`; the
   car's centre crosses the cell border before the wall box stops it). Cells
   with a raised deck as well and sea-fixed river-bank cells keep the old rule.
   ROADSURF (`surface_planes` / `roadsurf_lump`, switch `no_surf`): every cell
   whose own or 4-neighbour levels lie ≥ 300 apart gets a surface with one
   full-cell polygon per level (the cell's own level first, then lowest first: the
   engine takes the first while the plugin idles; d relative to the written height,
   quantised to 64) and sloped cells (`cell_slopes`) a tilted own plane; surface
   ids are plain model ids < 900 (the type field doubles as the model whose flags
   say water/grass), info = 1 marks them for the plugin selection, ≤ 320 surfaces
   (43 KB). With `no_surf`, raised decks that continue over streets are flattened
   to the street as before (else the car falls off the deck end; C17).
   Water = model 683 at y 300 (LA: 1544, flag bit 2 clear).
7. Water (`sea_kinds`, `water_cells`, `water_heights`, `far_water_*`): D2 has
   no water surface; D2's overhead map (`d2overlay.py`, LUMP 24, RNC2 tiles,
   +48 px window offset, lake = palette 12, river = 1) classifies connected
   no-surface areas: water / inside (enclosed → plain ground) / void (outside the
   city, drowns as a boundary). Water tiles: LA's tile with real corner vertices
   (LA's has none: far tiles, shape 0x20 via 0x800274B8, read 4 corners from +0x10,
   so stretched tiles shrank to 1500 squares), one per 3000 cell (4 per cell
   overflowed the tile list cap 640 → far gaps); bridge gaps closed (CLOSE 4);
   texture = Miami's SEA, renamed "SEA" (the engine's GetTextureInfo("SEA") at
   0x8004219C gives the near-water page/palette; LA has none → pink water).
   Height: river y 300, lake just under the lowest shore within 12000 (beaches
   sit up to ~2000 below the streets). Beyond the 9000-unit tile range: far
   water planes (model 1214 appended, 6000 units, 2 x 2 quads, only over open
   lake one cell from land; switch no_farwater). Known limit: the narrow river
   beyond 9000 stays thin (planes there would come under the camera).

## Engine patches (`exe_patches.py`, 294 words)

model table (88), cell buffer (4), object guard (16: the batched map-object
draw 0x80030ED0 stops at OBJ_LIMIT 0x16800 per frame), render trap
→ skip model (2), area switch waits while loading (3), spool guard: reset
clears reader/indices/loading flag + empty-entry stop + drained totals (45) + the 4 sector
readers end at a total <= 0 instead of == 0 (4, 2026-10-12: a total gone negative
after a teleport during a load chained into stale queue slots = PC 0 / dispatch
0xB0; the plugin's selection now idles only while the signed total is > 0),
tile guard: tiles (drawn before objects) stop at 0x12000 + tile list cap 640 (26), area switch rewrite
0x8003401C (64: threshold always 13 = 5-cell hysteresis band; Chicago only: a
region whose 2 entries don't name the loaded area, or with none loaded (-1),
loads its own = 2nd entry),
road map RLE decoder rewrite 0x800354D8 (30: bad runs fill the rest, always
ends; old one looped forever on stale buffers after Play Again).
Sea level (11, C35, 2026-10-12): for a water cell whose model is "sea" (flags 0x80)
the ground query 0x8001EEB4 ignores the cell height: ground = wave table value
around y 0 (LA's harbour level) minus a sink term, so cars floated ~1000 above
Chicago's water (drawn 1084 down). 0x8001F0C8..F0FC now add an offset from mod
memory 0x9F082100 (driver_chicago.c: -1084 in Chicago, 0 elsewhere): the redundant
`lui v0,9` and the table-base `addiu` folded into the loads' offsets, the load-delay
nop loads the address. Verified: the car sinks at the drawn water, Game Over.
Model table late use (1, C36): 0x8004B5A4 `lui t7,0xA` (moved to 0x9F00) is the delay
slot of a branch to 0x8004B7A0, whose `addiu t7,t7,0xE20` (0x20C later, missed by the
48-byte lui/use window) still added the old offset: entry index + 904, so model
indices >= 1144 (far water 1214, shore walls 1215) read past the table -> AdEL at
0x8004B7CC -> BIOS handler loop (user freeze 21:11). Now +0. A scan for other
old-table offsets after a lui 0xA found only false positives.
Caves: dead overflow block 0x80051440.., cellsize error block 0x8002E1A0 (both
full); `asm()` in exe_patches.py assembles rewritten routines.
Height-aware road surface selection (C16/C17) is **not an exe patch**: it is done by
`driver_chicago.c` (`surface_select_vblank`): every vblank, for the 3 × 3 cells
around the player (road-map cell via the lookup's own ring addressing: header
0x8009E714, tables 0x8009D8F4, parity 0x80097374; surface pointers 0x8009D904),
a marked surface (SURFACEINFO.info = 1, written by the converter) gets the plane
the car stands on moved to slot 0. Rule since 2026-10-12 (Driver 2's sdGetCell,
user): planes from the top down, the wheel (player y − 160) stays on a plane until
it is below that plane's switch height = Driver 2's own per-level threshold
((256 + thr) × SCALE below, `level_switches`, carried in the SIPOLY pad relative to
the cell height; pad 0 = older level = none) or the midpoint to the next lower
plane, never below that midpoint, at least 64 under the plane; hysteresis 24; the
car's own cell is selected last (shared surfaces). The old rule (highest plane up
to 100 above the wheel) lifted cars 70–90 onto close planes (c20_p2n). Only
the 4 plane words + the nverts/switch word are swapped: a torn read during the engine's loop costs tens of
units, never the other level); the unchanged engine loop then takes it as its first
2D hit. info = 0 (the original cities) is never touched. Limits: player car only;
with traffic/cops (Stage B) each car needs its own selection (or the engine loop);
replays replay the player car, so they follow. Tried and ruled out: a cave in the
exe (no 72 spare words; the "unreferenced" function 0x8006C078 is reached via
0x8006C964 from 0x80025190 → C22 crash: the loop ran in a foreign frame and
returned to address 1) and a cave in mod memory 0x9F082000 (`j` cannot leave the
0x8xxxxxxx segment and the recomp fail-fasts on dispatch outside its image).
build_package.py checks that disc/SLUS_008.42 carries every current patch word
(no hard-coded count); a stale disc exe = "run --apply, generate, rebuild".

## Runtime changes (`driver_personal/runtime_patches/`, originals in `orig/`)

Disc overlays past the image end (iso_reader, mod_runtime), save states keep
mod memory (memory, boot_state), CD DMA into mod memory (dma), write guard
(debug_server), L3+R3 snapshot helper (main.cpp), watchdog underflow fix
(starvation_ring). Plugin `driver_chicago.c`: model table + cell buffer
allocation, empty model (1 culled group, 1 zero polygon), area-switch guard,
size-0 placeholder redirect, ROADSURF plane selection (C16/C17), C33 area-switch
entry hook: psxrecomp function-entry plugin on 0x80033B10 (the switch's texture
page queue), enabled by `game.toml [recompiler] mod_function_entry_funcs =
["0x80033B10"]` (re-apply after updates; `generate` emits the call). Chicago
(city 3) only.

## C47 / C38 shared patch change (14.10., default list 297 -> 307)
- **Exe patches are not visible in RAM:** they live in the generated native code; RAM keeps the original exe image. A
  plugin can't detect them by reading RAM. Code words a plugin writes into RAM make that page "dirty" and it then runs in
  the slow interpreter (C47: the RAM day switches cost +13-15 % host time in dense Chicago).
- **look CITY (exe_patches.look_city_patches):** 8 CITY loads (0x80023634, 0x80023794, 0x80023CD0, 0x8003A6B0, 0x8003C970,
  0x800437DC, 0x8004702C, 0x8004B250) read LOOK_CITY 0x8009789C (gp+0x112C) and 0x800298D8 reads C3 0x80097898
  (gp+0x1128) instead of `li 3` (that site tests CITY < 4 afterwards). The plugin keeps LOOK_CITY = CITY / 0x7F (Chicago by
  day) and C3 = 3 / 0x7F; s_day_words are no longer written. **0x8003B1A4 stays original**: redirected, Chicago by day
  called 0x80079AF0(0x1F800308) (stack to the scratchpad) and the draw crashed at level start (PC 0; bisection).
- **C38:** decoder error path 0x80035670 -> empty region (static); **root fix:** the spool reset tail (0x80051454..5C, run
  at level start and restart) empties the queue (write index, stream sectors 0xA88) and ends in 0x80032DEC's
  end-of-queue path: CdReadyCallback(0) + CdControl(CdlPause). Before, a restart left the drive streaming the old read
  and the new level's reads met a stuck CD interrupt (spool-done wait 0x80033AF8 forever; dump 103933).

## C50 Play Again in the D1 extras (14.10.)
- Newtown / Interview / Training run LA's Take a Ride script (0x7C, CITY opcode switched). The script buffer is a heap
  block (0x80068360: *0x80097098, 0xC00 bytes); in those levels a region read (CD DMA, pc 0x8008160C) lands on it, and
  Play Again parses it again (loader 0x800686C0 re-reads MISSION.BLK, parser 0x80068928(a0 start, a1 end); main loop
  ptr/end at 0x800C6F04 + 0x2B8/0x2B4): the parser sat on a size-0 "opcode" (game frame 1, car y 4524).
- Fix: function-entry hook on 0x80068928 (game.toml mod_function_entry_funcs = 0x80033B10, 0x80068928): for an extra
  level the script moves to 0x800A0D00..0x800A0E20 (static, unused, C48 survey), a0/a1, gp+0x101C and the struct
  fields point there, and the start opcode (0x13) is moved to the level's start before the parse (the re-read script
  names LA's start). Host-only (M8: allocate that buffer statically in guest code). Verified: Newtown 3/3, Interview 2/2,
  Training 2/2, Chicago 2/2 restarts.

## C37 diagonal surfaces (14.10., CHI_DIAG=1, opt-in)
- Where the axis split (split_cells) finds no clean cut between a cell's own level and a neighbour's, `diagonal_cut`
  tries straight cuts in 15-degree steps (axis angles excluded), takes the widest O/N gap, puts the line on a 250 grid
  (else 50), clips the cell square to the neighbour's side and fans it into 1-3 triangles; the surface is
  [neighbour triangles..., own level FULL box] (first match wins, 0x8001F164 / 0x8001F5B0 test nverts 3 with
  0x80024370: inside = every edge cross >= 0 in the poly frame, i.e. clockwise winding). Neighbour offset in 100 steps.
  Surface info stays 2 (not all FULL), so the plugin's plane selection never touches these. Cells with "X" samples
  (stacked, unclear) keep the old result. Chicago day: 165 cells, 230 triangles, no surface dropped (ids fit).
- Debug: `CHI_DIAG_LIST=1|all` (cells with D1/D2 coords), `CHI_DIAG_CELL=col,row` (samples, cut, triangles).
- Test 14.10. (var_c37_diag_day.lev, build-test): a spawn exactly at cell (487,152) flipped the car: its front wheel
  stood in the cell's new 400-high wedge (D2's embankment), i.e. the cut is where D2 has it; a run from (486,152) east
  and south crossed the diagonal cells (487/488, 152/153) smoothly (no fall-through, no stall). The route's one
  pop-up (+870) was at (485,154/155), an old whole-cell step; b15 on the same route pops up as well (+680) and got stuck.
  Steps stay steps (D1 surfaces have no walls): a diagonal only moves the step line onto D2's visible edge.
- M8 budget: ROADSURF (lump 10, in memory) 49,900 -> 66,120 B (+16 KB, b15 vs C37); on PS1 within budget or capped by triangle count.

- **C37 engine (Infrastructure 16.10.)**: exe group SLOPE_DIV (exe_patches.py, shared list 384 -> 417): MapHeight
  (0x8001F8A8..E4) and FindSurfaceD2 (0x8001F2B4..F4) divide the plane term by divisor = 4096 + ((b - 4096) & D2_PLANES)
  (gp+0x1110 = 0x80097880; plugin -1 in Chicago, 0 elsewhere): Driver 2's sdHeightOnPlane, exact slopes from unit
  normals; D1 cities bit-identical (div truncates like the original rounding >> 12). Blocks rescheduled in place
  (one load moved into the preceding beq delay slot, HI/LO hazards >= 2 instructions).
- **Surface capacity**: surfaces are cell-local and rotatable (MapHeight: x / z within the cell, 2 rotation bits,
  height relative to the cell word), so cells share a surface when their pieces match. City-wide CHI_POLISH_SLOPES
  gave 3298 distinct surfaces (896 kept, 3612 cells dropped; ROADSURF would be ~650 KB). polish_slopes now quantizes
  (CHI_POLISH_SLOPES_Q = grid, gradient step, offset step): 125/250/375 grids still 2541/2241/1722 distinct; grid
  750 (pieces split only along cell diagonals) fits all 5417 slope cells under the cap with gradient step 64 (1.6 %)
  and offsets of 16: ROADSURF 61.5 -> 120 KB, in-memory section 336 -> 396 KB (host fine; M8 budget note).
  CHI_POLISH_SLOPES_EXACT now defaults to 0 (unit normals; the engine divides).
- Level work/var_c37_slopes3_day.lev / _night.lev = b16b recipe + CHI_POLISH_SLOPES=1 + Q 750,64,16.
- Checks 16.10. (build-test, drive 2.5 s from the spot, 10 ms samples): diag_ramp: the car drives off the bank top
  and descends 1100 units smoothly (|dy| <= 119 per sample, tilt up to 26 deg) into the river (drowns, as in D2);
  diag_embank / east_ramp_s / c28_bank: no fall-through, no fling, tilt and speeds like b16b. FPS fps_drop_2 0.494 /
  0.4915 vs b16b 0.4932 / 0.4912 (unchanged). Miami and Chicago boot. Teleport tests (writing the car position)
  break the physics in both levels: not usable for slope checks.
- **C55 moon gate (Infrastructure 16.10., shared list 417 -> 426)**: the sky-sun test's CITY load at 0x8004702C
  reads SUN_CITY (gp+0x1114 = 0x80097884; look_city_patches owns that word, CHI_MOON_GATE=0 keeps the LOOK_CITY
  load); plugin writes LOOK_CITY elsewhere (D1 cities unchanged), 0x7F Chicago day, 0x7E Chicago night. The glare
  call at 0x80047068 goes to stub 0x80011868 (MDEC string cave; seeds/ghidra_funcs.txt): SUN_CITY == 0x7E -> return,
  else j 0x800493cc. So at night the disc (D2 SKYMOON, CHI_NIGHT_MOON=1) is drawn without the sun glare. PS1-native.
- **C55 follow-up (Infrastructure 16.10., user review of "look": moon too bright, night looked like day)**: Chicago night
  runs with Driver 1's night flag 0x80096850 = 0 (LA's day Take a Ride + the darkened night LEV), so the sky-sun code
  takes its day branch: disc (FUN_000473F0: 24 x 20 FT4 + a rotating additive ray halo of brightness = visibility count),
  full-screen additive glare tile (FUN_000493CC) and an additive lens-flare chain (0x800470C8.., drawn while s1 != 0).
  The scene itself is dark at the same poses (checked); the brightening came from those effects. Now for Chicago
  (SUN_CITY 0x7E night / 0x7F day): stub 0x80011868 skips the glare tile and clears s1 (no flare chain); the disc block
  0x800474A0..0x8004751C is rewritten in place (same 32 words, load-delay nops removed): a3 = 0 (halo adds nothing) and
  the night moon quad is 30 x 26 (CHI_MOON_HW/_HH = 15/13; day sun and Driver 1 keep 24 x 20). CHI_SUN_SPRITE=0 = old
  disc block. Shared list 454 -> 487. Check 16.10.: night heading sweep at the user's 184636 pose shows the bigger moon
  with no halo/glare and a dark scene; day sun sprite only; Miami boots and drives.
- Look levels work/var_look2_day.lev (CHI_ROADS=1 + CHI_POLISH_TEX_HEIGHT=1, C7) / var_look2_night.lev (CHI_D2_LEV=night
  + CHI_NIGHT_MOON=1). Sanity 16.10. (build-test, devtest/c55, port 4465): Chicago day SUN_CITY 0x7F, night 0x7E, moon
  disc with craters visible while turning at the spawn, no glare; Miami SUN_CITY 0 (= CITY), drives; all alive.

## tricatch.py (C45 corr4 artefact catcher, 14.10.)
- `python devtools/tricatch.py PORT OUT LEVEL --start=D2X,D2Z --legs="1,0,35" [--runs N] [--thresh 0.018]`: drives Chicago by day
  (dt.launch copy), after each area switch screenshots for 3 s; a dark sky band (> thresh) saves hit_N.png + GP0 captures of 6 frames
  (out/runR/gpu: per primitive pc/ra, src = packet address, OT). Routes vary with traffic: use several runs; check hits by eye.

## C17 / C28 height trace (14.10., FAN r13/r14 positions, road map read from RAM: scratchpad cellprobe.py)
- deckfall night_2 "under the world" at D2 (41206,229758): every cell within 6 km is lake water (683, 1080): the car drove
  off the lakeshore and drowned (authentic). floating r13 (y -936): the trench there (4 cells at 1352, edge cells 242) is
  intact; the sink was water depth; not repeated in r14.
- **C28 cause:** shorewall D2 (-179728,558771): between the street (0) and the lake (1080) runs a strip of plain ground at
  1176, i.e. D2's shore bank under the water surface; a car that gets in sits under the water line without drowning
  (stuck, y -997). Fix `CHI_BANK_WATER=1` (road_values): cells whose levels all lie in [WATER_Y+40, RAIL_FLOOR-100) become
  water, flood-filled from water cells through such cells only (trench 1352 stays). Chicago day: 125 cells, at most 3 from
  the water. Test level work/var_c28_bank_day.lev (b15 + switch): the strip reads 683/1080 in game.
- deck lift (day_1 / night_1, y 1091-1370 at D2 (-5334,257052) / (-3007,258017)): the cells there carry both planes (deck
  242: deck + street; ramps 56/69: street + raised 1096-1240 with D2 switch heights 676/845). The selector was not idle
  (no spool in 24 s of driving), so the "idle during spools" theory is out; open: a 0.1-s height trace of FAN's route.

## C17 causes (14.10., FAN r15 deckfall trace + r16 hs_drop, road map from RAM)
- **Drowning vs ground:** FindSurfaceD2 0x8001EEB4 gives each WHEEL sea ground (wave + sea offset 0x9F082100 = -1084,
  minus (100 - *0x800970DC)/2 while sinking) when its cell's model has flag 0x80 (only the water model 683) and y < 0xDC.
  The drowning check FUN_0003A698 looks at the car CENTRE (FUN_000217C8 at car +0xC8): sea + y <= 0xDB -> countdown
  0x80097004 (25) -> timer 0x800970DC (100, decremented in 0x8002360C) -> < 0: Game Over; else both reset. A car
  straddling a street / water edge sinks on its water wheels while its centre is a street cell: no drowning, stuck
  ~1000 below the street (hs_drop: a 1-cell street between a 968 strip and the lake; deckfall end -1004).
- **Lift:** the elevated Lake Shore Drive over the shore water is rasterised into lone deck cells (one plane, +1352)
  touching only at corners; a car entering one from the street is snapped up 1352; along it, it drops through the gaps.
- Other lakeshore pits: ground strips at 968 (above the water) and 1176 (under it, C28 CHI_BANK_WATER).
- Options sent to Strategy: (a) engine: drown when a wheel is on sea ground (PS1-native, done: DROWN_EDGE), (b) solid
  shore walls (user, R22), (c) lone deck cells -> water: withdrawn (they are D2's drivable deck, see C53 / C17 patches).

## C53 / C17 engine patches (14.10., shared list 378)
- **COSMETICS:** LoadCosmetics 0x80052620 reads CARSET 0x800978A0 (was CITY); its jump table 0x80010A20 is a base table
  [0, 8, 0x10, 0x18, 0x482, 0x20, 0, 0x28] (lw a0 + j 0x80052684 instead of jr); entry 4 -> rows at 0x800A16A0 (old
  model-table area behind the C42 damage tables), written by the plugin from assets/cosmetics_day/night.bin (build_package:
  work/var_polish_cosmetics_chicago_<t>.bin or CHI_COSMETICS_<T>) for car set 4. Chicago day with Miami's cars now gets
  Miami's rows (C53). Runtime block 0x8009AF04 (4 x 100 B: player row, rows 5-7).
- **DROWN_EDGE (C17 a):** see "C17 causes"; cave 0x8005265C..80 (the freed case blocks; default block at 0x80052654),
  entered from 0x8003ADC8; FindSurfaceD2's sea-wheel byte 0x800970F8 is sticky (clear at 0x8001F158 removed), the cave
  clears it; DROWN_RANGE 0x800978A8 (gp+0x1138) = 620 in Chicago (plugin), 0 elsewhere.
- **Test packages need the patch env:** the package manifest carries every exe patch as `main_exe` patches that the runtime
  applies to the RAM image (from the original disc); generated code comes from the build. An isolated root test therefore
  needs the opt-in env (e.g. CHI_COSMETICS=1) when the package is built, or RAM data/code words stay original.
- Converter (opt-in): CHI_BANK_WATER=1 (C28). D2 fact: type 0x4080 = curved road plane (REDRIVER2 dr2roads.c); in the
  grid it is the elevated Lake Shore Drive deck at -1352 (ABOVE the street; d2surface's raw height has the other sign).
  The deck-only cells over the water are that drivable deck (not slivers): a CHI_LONE_DECK switch that made them water
  was withdrawn the same day. **Deck fix (CHI_DECK_FIX, default since b16):** after the water-edge rule (which flipped
  filled gaps back), corner gaps of deck-only cells get the deck level (16 cells), and deck-only cells with water in the
  3 x 3 get their land neighbours' levels as lower planes (224 cells; 2476 inland deck-only cells untouched), so a street
  car is kept low (falls under the deck, drowns at the water) instead of being snapped up 1352. CHI_BANK_WATER default
  since b16 (FAN r18: drowns at c28_bank / c28_bank_w, b15 stuck).
  b16b (FAN r19): the lowered deck cells' deck plane carries its own switch 300 under the deck (world["deck_switch"] ->
  SIPOLY pad, e.g. 2020 = deck 1352 up over a 968 cell): with only the deck and a 968 strip plane the midpoint switch lay
  ~190 above the street and a street car with a bounce took the deck (snap 164 -> 1460). Rise from the 968 strip back to
  the street (-698 -> 203): no guard planes from wet neighbours (hs_lift_6_9 rule), so a strip car climbs the street
  cell's edge = the unwalled-step behaviour; the cure is solid shore walls (R22), not more guards.
  **SEL1 debug record** (14.10., for FAN's snap hunt): 0x9F082440 (stats block +0x130, after STL1), every VBlank: "SEL1",
  VBlanks, player cell word, selector y, idle | d2rule<<16 | stacked<<17, best | best height<<16, top switch, slot-0 d.

## M8 study: cell object buffer in main RAM? (14.10., Infrastructure; offline + live reads, no build change)
- D1 sizing (InitCellData 0x80039748 + level loader 0x800346C8): heap gets the model spool buffer (SPOOLINFO, >= 64 KB),
  4 slot buffers (the PVS sizes), cell pointers (window 30^2 x 8 = 7 KB), cell objects ((sum of the 4 slot object maxima
  0x800AB050 + straddlers 0x80097350) x 16 B) and cell data (sum of the 4 slot cell-data maxima x 4 B).
- Chicago b16b live: slot object maxima 2560/3328/2944/3584 = 12416 + 360 straddlers -> **204 KB** (the 512 KB mod buffer is
  2.5x oversized); cell data 17408 words = 68 KB; heap end WITHOUT the objects 0x1DE5B8. LA (computed from its LEV with the
  same formula): objects 9728 (+ its straddlers) ~ 156 KB, heap end ~0x1E15xx -> LA leaves ~123 KB below 2 MB.
- So Chicago needs ~200 KB more than LA in main RAM; with the objects on the heap it would end ~0x210438 (66 KB past 2 MB
  before any stack). Chicago vs LA in main RAM: in-memory models +84 KB, ROADSURF +55 KB, road lumps +15 KB, other lumps
  +18 KB, objects +43 KB, cell data +18 KB, PVS buffers -57 KB.
- Where the objects are: maxima come from ~15 dense downtown regions (up to 3553 objects; LA's densest 2688). 40 % of all
  objects are D2's flat ground tiles (ROAD1 39k, PATH1 19k, BIGGRASS, BIGPATH, MEDIAN1; pitch 1352) in 1-wide strips:
  merging pairs saves 7 % city-wide but only 3-10 % in the densest regions; 2x2 blocks ~0. Exact duplicates: 101.
  SHOREWALL (converter-added) 243 objects in the densest region.
- Levers (estimates): tile strip merging (Nx1) ~-10-15 KB **(NOT lossless: D1 draws tiles beyond 2000 units from one 3x3
  subdivision UV grid per model, a merged strip stretches the texture at mid/far range; Polish; skip without exact UVs)**; shore-wall runs as longer models ~-5-10 KB; in-memory
  models to area spooling (Polish's area/page work) ~-40-80 KB; ROADSURF coarser merging ~-10-20 KB (height risk);
  real stack need (LA's 123 KB slack is likely mostly unused) to be measured. Sum ~70-125 KB: borderline.

## S1/S2: CLUT strip + slot 15 short page (Infrastructure 20.10., exe, all cities; default on)
- **VRAM facts (measured)**: slot 15 (x 960..1023, y 256..511) held the level-load CLUT allocator 0x80097550 (from (960, 256),
  4 per row) and the area slot CLUT blocks (64 x 8, table 0x800BE1BC); rows 427..502 are Driver 1's fixed HUD sprite block
  (uploaded as 960, 459, 64 x 53, so rows 503..511 are inside it too; (1008, 511) is a night CLUT), row 426 the loading CLUT
  (0x8003336C), (320, 511) the loading screen's CLUT (0x800508B0). The loading screen draws 320 x 480 interlaced at x 0..319,
  y 0..479 WHILE the level loads (v1 put area CLUTs at y 240..255 x 0..319: the first area's palettes were overwritten).
  Free in play and during the load: y 240..255 x 320..511 (region A) and y 496..511 x 0..511 (region B).
- **CLUT_STRIP (CHI_CLUT_STRIP, default 1)**: allocator starts at (320, 240); rows 240..242 stay the sky CLUTs' own cursor
  (0x800974E0 copy, as rows 256..258 before) + map CLUT; then region A (12 per row), then region B (32 per row); one advance
  routine ADV (cave 0x80010778) replaces the helper 0x800516AC and its inline copies (0x80051758, 0x80051C84). Area slots: one
  512-wide row each at (0, 496 + slot) (table writes 0x800520A0; area loader 0x8003393C: rect 512 x 1, CLUT words x += 64
  per 4 palettes, 0x800339E0). **Capacity**: region A 192 + region B 32 x first area slot. Chicago var_d2cars16 (first 6):
  allocator ends at (352, 501) = 374 of 384; Polish's slot-15 level ends at (208, 497); Miami (first 9) ends (384, 499).
  Overflow would overwrite the first area slot's CLUT row: a converter-side budget is needed (S2 CLUT dedupe is the real fix).
- **SLOT15 (CHI_S1_SLOT15, default 1)**: a permanent page with TEXTUREINFO flags bit 0x80 (converter CHI_POLISH_S1_SLOT15) goes
  through cave SC (0x800106D0, perm loop call 0x80051DF0): slot index 15 (outside the area loops' 0..14), rect (960, 256),
  upload 64 x 170 (rows 256..425; 0x800517B4 reads the rect height), page/slot tables 0x800BE278 / 0x800BE507 / 0x800BE744;
  running page rect, slot counter and overflow flag 0x8009757C unchanged. Driver 1 levels have no 0x80 page.
- **Cave**: 0x800106D0..0x8001084F = sound debug strings ('Error: Can't allocate SFX buffer' .. 'Bank: %d, Sample: ...'),
  unreferenced (no lui/addiu pair, no pointer word); seeds SC 0x800106D0, ADV 0x80010778.
- **MIPS load delays matter in caves**: the recompiled code honours them for some loads: v2 had `lhu s0, 6(s4)` directly
  before `sh s0, 0x16(sp)` -> Miami's first permanent page uploaded with a wrong height (sun glare gone, blue garbage in
  the sky). Never use a loaded register in the next instruction (also needed on real hardware).
- **Verified 20.10.** (devtest/infra, build-test): every texture CLUT (0x80087030, 4096 entries), the car CLUT table
  0x800BE9FC, tpages, page texels, the 12 sky CLUTs and the HUD block identical to the original layout in Miami, SF, LA, NY
  and Chicago; screenshots at the start pose differ only in moving smoke/traffic (Miami 319 px); Polish's
  var_polish_s1_slot15_1_day.lev: page 9 in slot 15 at (960, 256), rows 0..169 = its LEV texels, 10 CLUTs correct, area rows
  correct, HUD intact. Same CLUT upload sizes as before (no FPS / stall change expected).

## S4 design: RAM back into the 2 MB (Infrastructure 20.10., R39 follow-up; design only, nothing built yet)
- **Budget in play** (R38 captures, var_d2cars16 / d1_MIAMI, heap ptr 0x80097098, stack below 0x801F8B00..0x80200000):
  Miami heap end 0x1B24F0 -> ~280 KB free under the stack; Chicago heap end 0x1EA2AC -> **58 KB free**. Chicago heap
  (no cell objects): PVS buffers 4 x 32 KB, model spool 49 x 2 KB, cell ptrs 7 KB, cell data 68 KB, INMEMORY 341 KB
  (MODELS 202, ROADSURF 60, 24: 21, 20: 19, 9: 11).
- **What lives outside the 2 MB (Chicago)**: cell objects 196 KB (D1 formula: 4 barrel maxima 12160 + 360 straddlers x 16 B;
  the 512 KB mod buffer is reservation slack), C30 carry 54-86 KB used (256 KB reserved), car polygon buffer 34 KB, specials
  ~90 KB, rows / car tables / LTAB ~10 KB, model table 1223 entries x 4 = 5 KB (> 800: D1's table at 0x800A0E20 is now
  the c42m six-model tables), D2 surface table 2.2 MB (C37, host; M8 phase 2 = per-region blocks). **Chicago deficit
  without the surface table: ~420 KB needed vs 58 KB free = ~360 KB.** (22.12.: superseded, now 212-324 KB over with ground data, 262-383 with D2 traffic: docs/PS1_PLAN.md) D1 cities: the original layout fits by design.
- **Pool for the cell buffer gains ~nothing**: per-region placement (Crash-style, regions in any 2 x 2 window must not
  overlap) vs D1's fixed barrel partitions, offline over all regions (scratch s4/pool_bound.py): Chicago objects barrel sum
  190 KB / 2x2 lower bound 174 KB / greedy 218 KB; cell data 68 / 56 / 78; PVS 90 / 88 / 142 (Miami 174 / 144 / 144,
  LA 152 / 128 / 168). D1's partitions are already within 10 % of the bound; the object indices in the cell data carry the
  barrel base (d1cells objs_add), so a pool would also need index relocation at load. Not worth it.
- **Real levers (Chicago)**: PVS buffers sized to the real maxima (converter writes 32768 each; actual 24 / 22 / 22 / 22 KB)
  **-38 KB**; carry as "pin the outgoing area": only possible with a second model spool area (98 KB) or a model-level pool
  in the spool buffer (shared corridor models stay, new area's models fill free 2 KB blocks; load path per model) -
  memory-neutral vs the carry's 86 KB peak, saves reloading shared models; in-memory models to area spooling (Polish, S1
  area work) -40..80 KB; car polygon buffer from fitted models -10..20 KB; specials block shared with the carry pool;
  stack reserve to be measured (58 KB zero run under it).
- **Plan proposed**: S4a (all cities, PS1-native, behind CHI_S4): cell objects back on the heap (original D1 code, no mod
  buffer) when heap end + objects + stack reserve fit, else the mod buffer (Chicago until the diet lands); carry in a
  heap-tail pool for D1 cities (Miami: ~106 KB slack after the objects). S4b (Chicago diet, converter): tight PVS, area
  spooling of in-memory models (with Polish). S4c: model-level spool pool replacing the carry. Measure each: free RAM in
  play (Miami + Chicago), STL1 stalls, FPS, area-switch screenshots (C30 / C68 classes).

## S4a (Infrastructure 20.10.): Driver 1 cities fully in the 2 MB (exe + plugin + converter; opt-in CHI_S4)
- **Model table in main RAM (all cities, always)**: NEW_BASE 0x80115600 (2048 entries, 8 KB); the level heap starts 8 KB higher
  (0x800228DC: 0x80115600 -> 0x80117600); cave ZT (0x80010814, called instead of 0x800505E0 at 0x800228F0) clears the table at
  every level start (the frontend used that RAM). C68 stub and the late-use fix 0x8004B7B0 follow NEW_BASE. The plugin keeps
  allocating an (unused) 8 KB block at 0x9F000000 so the other mod blocks keep their addresses (alloc_fixed order).
- **Sea level / Chicago flag** are RAM words 0x80097888 / 0x8009788C (gp+0x1118 / +0x111C, no exe xrefs; were 0x9F082100/04).
- **Cell objects (S4 flag 0x80097890 = gp+0x1120, plugin: env CHI_S4=1 or a file chi_s4.flag next to the exe)**: InitCellData
  (0x800397CC: `move t8, ra; jal S4C; nop; move ra, t8`, it is a leaf) calls cave S4C (0x800107C8): flag set and the heap end
  after objects + cell data below 0x801F8000 -> objects on the heap (Driver 1's own layout); else the mod buffer 0x9F002000.
- **Converter CHI_S4=1**: SPOOLINFO PVS barrel buffers sized like Driver 1 sizes its own levels (LoadRegionData 0x800342D4
  spools roadm to +0, roadh to +0x1000, then the PVS to +0: need = max(roadm, 0x1000 + roadh, pvs) per barrel; reproduces
  Miami / LA / NY / SF exactly). Chicago 4 x 32 KB -> 24/22/22/22 KB (-38 KB). Level work/var_s4a_1_day.lev (cars1 recipe).
- **Measured (build-test, start pose + 18 s drive)** - free RAM between heap end and the stack (deepest stack write in NY
  0x801FAC04 = 21 KB, painted-stack test): S4 on: Miami heap end 0x1E5750 (objects on the heap, 77 KB free), SF 0x1E48F4 (80),
  LA 0x1E6AA0 (72), NY 0x1F704C (objects on the heap, **14 KB gap to the deepest stack**; Driver 1's own NY had 22 KB: the
  model table's 8 KB); S4 off: Miami 0x1B44F0 (151 KB, objects in mod memory). Chicago: off 0x1EC2AC (50 KB, the 8 KB shift),
  S4a level 0x1E2AAC (88 KB); its cell objects (196 KB) stay in mod memory. FPS / STL1 stalls unchanged (same counts).
- **Still host-only for Chicago**: cell objects 196 KB, C30 carry <= 86 KB, car polygon buffer 34 KB, specials ~90 KB, civ rows /
  car tables ~10 KB, D2 surface table 2.2 MB; frontend menu block 0x9F082110 (all cities, Chicago-slot menu); dev FPS1/STL1.
- **Lesson**: hand-encoded MIPS words are a trap (0x0300C021 is `addu t8, t8, zero`, not `move t8, ra`); always asm().
- **Probe 'optimisation 1' hang (21.10.)**: AdEL at 0x8002CF60 on every map = a model-table use the linear site scan missed:
  0x8002CED4 `beqz v0, 0x8002CF48` has the (patched) `lui t7, 0xA` in its delay slot and the far-object block 0x8002CF48 adds
  0xE20 itself (C36 class). Fixed in MODEL_TABLE_LATE (0x8002CF4C). Since the 0x9F000000 table move it had read entry + 904
  for those far objects (wrong / no far models); a branch-following scan (scratch mtscan.py) finds no further site.

## Chicago sky/haze words (14.10., Design DAY_GRADE / SKY_SPRITES)
- Night moon: the plugin writes 0x80096C24 (x, y, z halfwords; the sun/flare routine's day vector, also used at night) =
  D2's moon_position (-32000,-11500,-18000) while Chicago night is loaded, D1's (-32000,-11000,-5000) otherwise.
  Verified in game. Host-only (M8: per-city vector or night LEV).
- Day haze: 0x80097138 / 0x80097150 are set by 0x800298BC per CITY (Chicago day: C3 0x7F -> default branch = Miami's
  ef ef ef) and read by 0x800270D4 (called from the map draw 0x8002C8FC -> 0x8002D0F4) into scratchpad POLY_F4 colours.
  Live pokes to red/blue in Chicago day changed nothing visible in a street view (test 14.10.): this word does not drive
  the far fade seen there; the haze is likely the D2 sky band or a depth-cue colour elsewhere. Not implemented.

## Host-only parts (Milestone 8: real PS1 hardware; user 13.10.) — each with a possible PS1 path
New engine features need a PS1-native path (guest MIPS in the exe, data within 2 MB RAM / 1 MB VRAM / CD).
| host-only today | where | possible PS1 path |
|---|---|---|
| C857 (#367, 12.12.): car select carousel pictures (CHI_C857, default OFF): the plugin reads assets/c857/<stem>.pic, uploads it to frontend VRAM (832,256) + CLUT (768,510) and links a raw POLY_FT4 + DR_TPAGE after the menu background quad at FRONTEND's frame present | chicago/c857/c857_carousel.c (c857_tick / c857_present via c308_vsync_entry) | one CD file per city (pictures in carousel order, 10 sectors each, sector aligned), a FRONTEND stub at 'jal VSync' 0x801C11F8 linking the same 2 nodes, LoadImage from a 3-picture RAM cache (56 KB in the free level heap), CdRead of the new neighbour on a page turn; pictures generated on the player's PC (c857_carpics.py) |
| C836 (#351, 08.12.): Driver 2 cop speech gate: a queued audible phrase (D2 phrase slot with its rate set, or a bank-4 line >= 100) resets the C736 TimeSinceLastSpeech counter in the same frame (CHI_C836, default OFF) | chicago/u2/u2_c139.c c736_frame / c836_queued_audible | the same counter rule in the guest cop-speech code (Driver 2's ControlSpeech order: ControlCops then SoundTasks in one StepSim); no host data |
| C831 (#347, 08.12.): texel-footprint filter for minified textures in Max Quality (PSX_C831_TEXFOOT + Mods 'Max Quality (PC only)'): our Vulkan / OpenGL texture shaders average 4 footprint samples where a pixel covers > 1 texel | psxrecomp runtime gpu.c c831_mode, geo_tex.vert/.frag, gpu_gl_renderer.c TEX_VS/TEX_FS, both renderers' gpu_textured_triangle | none needed: the PS1 path is the option off (Driver 1's nearest sampling, unchanged); a real PS1 GPU cannot filter textures |
| C796 (a) (#318, 04.12.): Driver 2's car physics for the player on Rio's M35 ship + the jump off it (CHI_C796_D2PHYS): host u2_carsim + Rio d2sf + event.c ship surface stepped from c129_post_physics_entry, state kept on the host (rewind aborts to Driver 1) | chicago/u2/u2_c796d.c, driver_chicago.c c129_post_physics_entry | u2_carsim is integer C without libc (mipsel build, C268): a guest port of the same step in dead space called from GlobalTimeStep's car-0 branch while the same ship test holds; Rio's d2sf (or just the dock tiles) + the ship surface as guest data |
| C789 / C796 (#307, 04.12.): M15 / M35 boat sub-list objects (deck, ramps, hull, crates) moved + relinked with the boat (CHI_C789 Havana, CHI_C796 Rio), drawn by #89's host draw hook; gStopCops (CHI_C789); the boat plane's slope (CHI_C796) | chicago/u2/u2_c789.c, u2_events2.c, driver_chicago.c d2sf_height_from | cell relink + stop-cops = guest-data writes (PS1: in the guest event / cop code); draw = Driver 2's DrawEvents camera in guest code; slope = the guest FindSurfaceD2 replacement answers the event plane with a / b / c |
| C787 (#305, 04.12.): Driver 2 burnout constants for Driver 2 cars (CHI_C787): the plugin writes 3 code words (spin thrust 0x8001E1C8, release 0x8002009C / 0x800200A4) after physics when the car changes | chicago/c787/c787_burn.c (c129_post_physics_entry) | car select / level load guest code writes the same 3 immediates from the car's HNDL powerRatio (or a per-car spin thrust + release in the car data read by StepOneCar / FUN_8002xxxx), no host state |
| C788 (#306, 03.12.): U2 end latch re-derived after a rewind / state load (CHI_C788): the host latch s_u2_ended_done follows the restored guest U2State.ended | chicago/u2/u2_plugin.c u2_state_load | rewind / save states are host-only features; a PS1 build would keep the latch inside the guest U2State (or derive it each frame from ended, as Driver 2's HandleGameOver does) - no host state needed |
| C139 / C643 / C644 (#209, 23.11.): Driver 2 cop phrases + the loudhailer phrase uploaded into Driver 1's bank-3 SPU block (C644: Driver 1's radio bytes overwritten with silent blocks, table entries cleared), the take / guard / loudhailer channel lock in the plugin vblank | chicago/u2/u2_c139.c | Driver 1's FUN_8004C29C loads the city's VOICES2 cop lumps (29+) instead of VOICES lump 1 in a Driver 2 city (one CD read + FUN_8004E214, table from the lump header); the trigger / loudhailer logic is integer guest-portable |
| C358 / C359 / C360 (#116, 11.11.): director icons copied into the D2 level's pair page + TEXTURE_DETAILS words (CHI_C360_ICONS), the Take a Ride start written at the parse (CHI_C360_START), the director exit -> end menu (CHI_C360_EXIT), heap + VRAM snapshot / restore around the card screen (CHI_C360_CARD), replay chase cuts scaled per car (CHI_C358), the demo pool decision + Driver 1 rotation step-back (CHI_C359_POOL), Driver 1's spawn ring during attract demos (CHI_C359_RING) | chicago/c360/c360_director.c, c358/c358_replaycam.c, c309/c309_demo.c, driver_chicago.c, driver_gameplay.c | icons: the converter puts LA's icon rectangle + names on the D2 level's first pair page; start: guest rewrite at the parse (or the converted script's start); exit: one exe word in ControlReplay case 8 (0x8009763C = 1 in a D2 city); card: a full level reload after the card screen (0x800967BC = 1 at FUN_80024F1C's loop top); C358: the scale in the camera-cut code from a per-car word (C163's row); C359: XRING = 0 when the demo word is set (gameplay code), the pool in the FRONTEND idle path |
| C349 / C351 / C355 (#114, 11.11.): the on-foot camera handover (u2_frame_entry), Driver 2's end menus (FUN_8006C964 table words), the story ladder stub written at runtime into Driver 1's dead FUN_8006EEC4 + the 0x800247FC jal, the plugin's ladder answers, FMV.EXE written into RAM by the host, the Driver 2 disc image swap (runtime psx_mod_swap_disc), the D2 save block in the card file | chicago/u2/u2_story2.c, runtime_patches/c355-runtime.diff | the stub + its ladder table assembled into the built exe (same dead region) + exe patches for the jal / table words; FMV.EXE via CdReadFile after Driver 2's own 'insert disc 1 / 2' prompt (the player swaps discs, as in Driver 2); the save block = the same card file |
| C334 (11.11.): 'Full-quality city textures' (Mods, PC only): the Driver 2 cities' textures that the converter halves for the PS1's 9 area pages are drawn at full size from host tables (16 MB index image, 4 x 4 sub-texels per VRAM texel of x 512..1023, matched by position + content after every VRAM upload) | runtime gpu_hires.c + gpu_vk_renderer.c / geo_tex.frag, plugin driver_gameplay.c hires_tex_activate, package assets/<city>hires_*.hrt | none needed: the PS1 path keeps the C329 budget textures (option off = exactly that) |
| C181 (02.11.): Driving Games weather / car screens for races (RCAVE / RCAVE2 FRONTEND words), Survival skips, SWPF (the confirmed new-map table), the stage-4 FRONTEND (0x801C4BFC / 4CE4 / 7A70 / 798C / 79EC) and MCARD (0x800E8624 / 9B54) site words, the viewer name table (mod memory), score suppression byte 0x800C71E8 (PING PONG), D2 / Newtown Survival script rewrites (parse hook) | driver_chicago.c | FRONTEND / MCARD disc patches (the exe caves SWIN..VCNT are guest code already), the name table as FRONTEND data, a mission-script patch per map in MISSION.BLK |
| C181 Newtown cop (02.11.): nt_cop.bin load, VRAM block + CLUT upload, cop model / tpage / CLUT / COS / zone words | driver_chicago.c nt_cop_* | a CD file read at the Newtown level load + the same writes in a guest stub |
| (S4 measure 20.10.) Chicago in play: 58 KB free under the stack; mod memory needs ~420 KB (cell objects 196, carry <= 86, car polygons 34, specials ~90, rest ~15) -> deficit ~360 KB without the D2 surface table (22.12.: superseded, docs/PS1_PLAN.md) | see "S4 design" | S4a: D1 cities fully in 2 MB; Chicago needs the data diet (tight PVS -38 KB, in-memory models to area spooling, model-level spool pool) |
| mod memory 0x9F000000.. (Expansion 1: model table 2048 x 4, cell object buffer 512 KB, sea level / Chicago flag, menu block, FPS1/STL1) | exe_patches NEW_BASE, driver_chicago.c alloc_fixed | fit into main RAM: model table in a freed exe/heap area, cell buffer sized to the level (spool-limited), small blocks in a code cave; FPS1/STL1 are dev-only (drop) |
| model slots past 800 (2048) | exe_patches model table (88 words) | converter keeps a level <= 800 models (dedupe / merge), or the table in main RAM (above) |
| plugin logic (driver_chicago.c: Chicago slot / level table entry 3 swap, start move, menu pages + rows, Day/Night remap (Chicago + C63 LA day: entry swap, night flag, sky, song), CITY-opcode switch for the D1 extras, glow / day / sky / minimap code-word switches, sea level flag, ROADSURF plane selection, area-switch guard, C33 entry hook) | vblank / function-entry plugins | guest code in a code cave of the exe (or the FRONTEND overlay for menu work), driven by the same data (level table rows, per-city tables extended to a 9th city index instead of switching CITY 3 words) |
| runtime changes (disc overlays past the image end, CD DMA into mod memory, save states with mod memory, write guard, watchdog fix) | runtime_patches/chicago-runtime.diff | DMA/overlays disappear with a real disc image; save states / guards are dev-only |
| files relocated past the disc end (chicago.lev, chicago_night.lev, SKY.BIN with Chicago skies), directory-record patches, FRONTEND.BIN patches | build_package disc_user overlays + patches | build a new ISO / BIN: files in the file system (LEVELS/CHICAGO.LEV etc.), FRONTEND patched in place |
| plugin-only measurement (FPS1 / STL1 blocks, dev mode, overlay) | driver_personal.c | dev-only, not needed on hardware |
| Chicago menu picture (14.10.): plugin uploads design/previews CHICAGO (4-bit 128x232 + CLUT) over LA2's VRAM slot (512,0)/(960,273) via GP0 0xA0 while the Chicago row is highlighted, restores LA2 otherwise | driver_chicago.c preview_vblank, build_package CHI_PREVIEW | an 8th FRNT.B1 page (relocated file) + TPDATA/FECLUT entries + the Chicago row's own quad texpage/CLUT (FRONTEND overlay loader to decode) |
| setup from the disc images (Option A: psxiso.py, inputs.py, setup_chicago.py; Python on the player's PC) | chicago/ | M8 disc builder reads the same two disc sets and writes a new image instead of overlays |
| converter output limits checked only on the host (texture page budget, spool buffers, PVS barrels 32768) | convert.py / texrepack / polish_pvs | already PS1 limits (keep them): VRAM slots, spool buffer sizes, heap layout (C44) |
| C88 Nightmare / C92 Uncap (25.10.): the 24-slot cop array (47 KB) in mod memory, chaser assignment at spawn (plugin hook FUN_8001B720), cheats menu pages, Uncap CPU overclock + frame-wait skip (runtime) | driver_chicago.c, driver_gameplay.c, psxrecomp runtime | slots in RAM under the stack (Miami 77 / SF 80 / LA 72 KB free fit 24); **New York: only ~8 slots fit (14 KB free)**, so the real-PS1 build caps NY Nightmare at ~8 chasers (no cap on PC); chaser assignment as guest code in the spawn; Uncap has no PS1 equivalent (off = PS1 reference) |
| C94 Extra draw distance (25.10.): 27 x 27 PVS buffer + 4096-entry object list in mod memory, 2 x 0x50000 primitive buffers in the GPU-DMA aperture 0x00F00000, ~2x guest CPU per frame (needs Uncap) | driver_gameplay.c extra-draw, exe c94 words | none at 1.5x (RAM + CPU); the toggle off is the PS1 reference |
| C212 (06.11.; default ON since #40, CHI_C212=0 off; inert where the C211 lock runs): instant CD (runtime 'instant' scheduler, cdrom_set_speed(0)) while Driver 1's spool-sync wait 0x800334B4 holds the game during an area load, Extra draw only | driver_gameplay.c c212_wait_entry (VSync hook, ra 0x800335AC) | the xd levels / Extra draw are host-only anyway; for the normal (PS1) levels: an area layout without switches at region edges on streets (loads start 13 cells before the edge, no wait) - converter, OPEN (polish_areas CHI_C212_STALL_W tried: -39 % edge freezes but +6.7 points texture halving) |
| C211 + C211 lock (06./07.11.; both default ON since #40, CHI_C211=0 / CHI_C211_LOCK=0 off): rand seed per game step + CD lock (sectors only in a window per game step, pause hold) for exact replays; D2 cities + Driver 1 cities with Uncap / Extra draw | driver_gameplay.c c211_* / c211_lock_step, runtime cdrom_lock_* (c211-runtime.diff) | the seed / C208 pick guard / Random2 pick are guest-native; the lock is host-only (a real drive cannot stop between sectors): stage spool sectors, commit them at a fixed point per game step (NOTES 'C211 #40' M8) |
| C260 (08.11.): dense spool reads instead of Driver 1's spool-sync wait in the D2 cities (lock window read at GlobalTimeStep when FUN_80032F98 says a wait is due), runtime knobs cdrom_lock_set_rate / cdrom_set_data_present_delay / cdrom_set_lock_pause_cap (lock only), K = 24 x cd-speed | driver_gameplay.c C260, runtime_patches/c260-runtime.diff | an area layout without switches inside the 6-cell wait guard on streets (converter; devtools/c260_amap.py is the checker; NOTES 'C260' M8) |
| C96 / C101 (25.10.): Nightmare / Hell levels on the 2 x 0x50000 aperture primitive buffers; the _xd level pair + XTMP buffer for Extra draw distance | driver_gameplay.c dp_big_prim_buffers, driver_chicago.c | Nightmare: Driver 1 buffers + its own car budget (near cars low-poly beyond ~11 full models); xd: none (feature host-only) |
| C129 D2 traffic (30.10., Strategy decision; phase 3 02.11.): the Driver 2 civ-AI core (REDRIVER2 civ_ai.c road following + CivControl / PingIn, chicago/c129) runs host-side in the plugin: entry hooks FUN_80016B24 (spawn picker: PingIn point) and GlobalTimeStep 0x8001BAC0 (controls, light fields), D2 cities in CHI_C129_CITIES (all four since 'd2 cities 23'; + junction lights from Driver 1's two light bytes, Driver 2 horns through the host sound code's step 6, C184 Nightmare feed); needs ~50 KB guest RAM as an overlay (19.8 KB code, 21-29 KB road blob, ~9 KB state) | driver_chicago.c (hook) + chicago/c129 | the identical core built for mipsel (verified against the host path in every C129 test) as a recompiled overlay at a fixed main-RAM window once the RAM diet frees ~50 KB in D2 cities; diet candidate: Driver 1's replay recording buffer (0x801E0000.., up to ~80 KB in play) shrunk in D2 cities (22.12.: wrong, it is a fixed 13 KB block, nothing to win: docs/PS1_PLAN.md) |
| C190 / C193 (03.11.): Ping pong's replay bit moved into the exe cheat table (guest now); the C193 sling floor PPF and the C180 caps are plugin-written; Nightmare's per-frame pass (post-physics hook) and its replay-start resets (0x800C4C98, C184 clock) | driver_chicago.c c180_vblank, nightmare_frame, mission_parse_entry | PPF as a constant in FLCV; the chaser pass as guest code in the AI update (C88 row) |
| C162 / C163 (31.10.): AI spawn height per model (fresh AI car lifted by row 0 - row m), cop light bar measured from the cop model, per-car chase camera / in-car eye words | driver_chicago.c specials_vblank, cop_bar_measure, cam_vblank | spawn site FUN_80020A64 indexes COS by the AI record model; converter writes COPW + x table; the camera init site reads a per-car word pair from the cosmetics row tail |
| C198 / C199 / C200 (03.11.; C198 S1 04.11.: Vulkan backend + builtin Mods option psx.enhancement.gpu-renderer; C198 Beetle 04.11.: 'Vulkan (Beetle)' variant = vendored MIT rhi_lib_vulkan.c + clean shim + clean-room shaders, dual raster with the software rasterizer): the GPU renderer track (Mods 'GPU renderer (enhanced)', Vulkan / GL backends, PGXP precedence C199) is host-only by nature: the option off = today's path; a PS1 draws natively. C200's per-frame specials pass is the same host code as before (frame-timed instead of vblank-timed) | none needed (rendering); C200 as the C42 specials rows | |
| C204 (05.-06.11.): on foot: the Tanner rules binding (plugin post-physics, code words), 1c Driver 2's 3D Tanner drawer (host-emitted primitives at the FUN_8005DB30 entry hook, projection via the runtime GTE), the TPK1 asset in host memory, the VRAM upload (992, 320) + CLUTs (960, 320 / 321) | chicago/c204/c204_plugin.c (tanner.c / tanner_draw.c are integer-only and build for mipsel: 5.3 + 4.3 KB, no external symbols) | guest code: tanner.c + tanner_draw.c compiled for mipsel + a small emitter (the same loop as 0x80037C9C) called from the ped draw list; TPK as one CD file loaded at level start into main RAM (~44 KB: needs the NY RAM diet), texture via LoadImage at level load |
| C204 (d) (06.11.): Tanner's collision (Driver 1 scenery walk + Driver 2 TannerCollision / car push), door camera words, engine-mute code words | chicago/c204/c204_plugin.c (tanner_coll.c is integer-only, mipsel-ready) | guest code: the same scenery walk + tanner_coll.c in the mipsel core; engine mute = 2 exe words switched by a guest flag |
| C204 round 2 (Infrastructure #37, 06.11.): Driver 2's Tanner box for Driver 1-driven traffic (brake / carPauseCnt / horn request: foot_traffic), felony per car + police flags (car_fel / car_cop in the guest block), per-taken-model camera (C163) | chicago/c204/c204_plugin.c, driver_chicago.c cam_vblank / horn step | guest: the same loop at GlobalTimeStep's entry (state already in the guest block); C129's Tanner branch is in d2civ_ctrl.cpp (builds for mipsel); horns = guest sound call |
| C208 (06.11.): Driver 2 ping-out = Driver 1's despawn (FUN_80017C50 replica on record / free stack) + the fed C129 spawn's random model + paint (SPAWN / PALT bytes set before Driver 1's picker spawns, restored after) | driver_chicago.c c208_pingout / c208_pick | the PS1 overlay of the C129 core calls FUN_80017C50 itself and writes the two tables around the picker's candidate (2 x 16 bytes, no new RAM) |
| C206 v6 (06.11.): two more selector pictures (D1CITIES / D2CITIES, page rows) + LA quad word while a page row is highlighted | driver_chicago.c c206_* | as the other C206 pictures: FRNT page entries + TPDATA / FECLUT rows; the quad word in the page rows' own FRONTEND handlers |
| C205 / C205b (06.11.): emulator helper threads (GPU worker thread for the software / Beetle renderers, Vulkan (ours) present without a GPU wait, asynchronous dev display-ring readback, developer-tool gates, optional store-recorder worker, Vulkan pipeline caches on disk) | psxrecomp/runtime gpu_render.c, gpu_vk_renderer.c, debug_server.c (runtime_patches/c205a/c205b-runtime.diff) | none needed: a PS1 has its own GPU chip; nothing of this touches guest code or data |
| C225 (07.11., #56): own Vulkan renderer faster than Beetle: GPU worker thread for Vulkan (ours), software 1x shadow raster as the guest-read authority, render-pass merging, asynchronous present on the worker (+ OSD snapshot, sent-message pump in worker waits); bench command c225_bench + host_prof vblank-interval stats | psxrecomp/runtime gpu_vk_renderer.c, gpu_render.c/.h, main.cpp, host_c201.c, debug_server.c (runtime_patches/c225-runtime.diff) | none needed: the renderer is host-only by nature (a PS1 draws with its own GPU); no guest code / data touched |
| C209 (06.11.): Uncap ceiling rules for Extra draw (warm-up climbs, jump climbs by thread load, proportional miss cut; the 'repeated hitches = miss' rule never fired (C447 #151: CHI_C447_HITCH=1, default OFF, hands 3 hitches to C310 keep / climb, never a cut)) + uncap_log.txt diagnostics | driver_gameplay.c overclock_guard / c209_log | none needed: a PS1 has no overclock (rules off = PS1 timing) |
| C209T (06.11., #39): patched exe words blessed into the runtime's text-guard reference (end-user installs run the patched functions natively, as the test copies) | chicago/c209/c209_textref.c (+ generated .inc) | none needed: a PS1 runs the patched exe from the disc directly (no recompiled code, no guard); no overclock on a PS1. D2-style guest budget for Extra draw (REDRIVER2 draw.c: goFaster halves the cell spiral, MAX_DRAWN_* caps, farClip 60000) = the PS1 path for C94 |
| C647 / C648 (23.11., #211): CHI_C647_UA speed floor (Uncap / Extra draw), PSX_C647_RING dev ring copy on the GPU worker, PSX_C648_EDGE / _UV / C648 / _SS renderer seam fixes | driver_gameplay.c c647_learn; gpu_vk_renderer.c / gpu.c / debug_server.c | none needed: a PS1 runs at 100 % CPU (no Uncap), has no dev ring and draws at 1x (no seam fill) |
| C647 (25.11., #220): PSX_C647_NOBLOCK (fence / acquire timeout, skipped present), PSX_C647_VKLOG + PSX_C647_STALLTEST (diagnostics / test aid) | gpu_vk_renderer.c acquire_present / c647_* | none needed: a PS1 has no swapchain or host present path |
| C214 (07.11., #46): in-level menu frames (pause / game over, FUN_80025C04) keep the level's CPU overclock, the VSync(0) wait at 100 %, frames held to 2 vblanks | driver_gameplay.c c214_menu_vsync | none needed: no overclock on a PS1 (the menus run at the speed the world draw allows, as in Driver 1) |
| C217 (07.11., #46): Extra draw's 16-bit range test (exe c217 in cull_objects, PS1-native) is armed by the plugin-written mask XWRAP 0x800939C0 | driver_gameplay.c c217_vblank | PS1-native code; on a PS1 the word would be set by guest code with the (host-only) Extra draw window |
| C204 (t) (07.11., #48): Driver 2's TannerShadow (CHI_C204_SHADOW) - light-camera projection + sprite build + banded window / ground-quad packets emitted by the host drawer | chicago/c204/c204_plugin.c sh_draw (called from c204_draw_entry) | guest: the same packets from a guest drawer (GTE RTPT with the light matrix, ~40 primitives / frame, one OT slot); the 64 x 14 band area under the frame buffer is plain VRAM, PS1-legal (DR_ENV + GP0 01 flush) |
| C220 (07.11., #52): the left car's hold on slopes (CHI_C204_LEFTHOLD, within LEFTCAR): 48 StepOneCar words 0x8001E698.. (Driver 2's flat normal for slow locked wheels) + 52 GlobalTimeStep words 0x8001BD40.. (Driver 2's angular zero at rest), written by the plugin only while a left car exists | chicago/c204/c204_plugin.c code_flat / code_rest (binding: left_cars_step / c204_post_physics) | guest: the words are plain R3000 code (PS1-legal: load / mult hazards kept) and only act on locked byte 2, so a PS1 build can carry them permanently as an exe patch group (every other car computes what it did); the empty flag byte is already written by the lock words from the guest block |
| C221 (07.11., #53): the empty own car (car 24) keeps the own car's car-car box (CHI_C204_LEFTBOX, within LEFTCAR): CBXT[0] half x / z = the PBX / PBZ stashed at the exit, car 24's reach (+0x16); written at GlobalTimeStep's entry + by the vblank writers through one accessor | chicago/c204/c204_plugin.c own_box_step / chi_c204_left_own_box, driver_chicago.c cbx_vblank / C40 reach loop / c3_box | guest: two stores in the guest exit routine (stash) and timestep hook (CBXT[0] word, car 24 +0x16); or a PS1 exe patch in CBOX (c150): "car == car 0 OR (model 0 and the guest block's empty[24])" -> PBX / PBZ |
| C222 (07.11., #54): Driver 2's rest rule (GlobalTimeStep: angular velocity 0 at rest) for every Driver 2-driven traffic car (CHI_C222): #52's 52 GlobalTimeStep words 0x8001BD40.. rearranged to also test a 32-byte rest table[car id], written at GlobalTimeStep's entry from the traffic records (state 10); words on while C129 phase 3 runs | chicago/c204/c204_plugin.c rest_words / code_rest / chi_c222_rest_frame, driver_chicago.c c129_timestep_entry | guest: the words are plain R3000 code (an exe patch group on a PS1); the table fill = a 22-step loop over the traffic records in the guest C129 overlay (or test record state 10 in the words directly: 6 more words) |
| C224 (07.11., #55): Skip Intro's BIOS logo skip (plugin driver.skip-intro -> psx_mod_request_boot_skip = the runtime's HLE boot-skip) + the launcher's Mods / Settings cleanup (recomp-ui) | driver_personal.c skip_intro_activate, main.cpp, launcher_imgui.cpp | none for the BIOS logo (a real PS1 always shows it); the rest of Skip Intro is guarded exe words (PS1-native). The launcher is host UI (a PS1 build has no launcher; its options would be fixed at disc-build time) |
| C261 (08.11., #69): Driver 2's RoadInCell for PingIn (driver_chicago.c c261_road_in_cell on the C37 surface asset), the requestCopCar ping (c129 core) and the host-side cop conversion (c261_make_cop = FUN_80063B74 + FUN_8001548C) + re-adoption of Driver 1 traffic | host plugin (CHI_C261) | RoadInCell on RoadMapDataRegions of the 4 loaded regions in guest RAM (as Driver 2; with C37 phase 2); the picker cave calls FUN_80063B74 itself; core in the C129 overlay |
| C300 (10.11., #96): Extra draw's forward ping ring / in-view ping-out hold (CHI_C300_PING) for the C129 traffic, and the plugin-written words XCAR 0x800939C8 (car list limit, exe c300 = PS1-native) / XTB2 39000 (CHI_C300_FAR) | driver_chicago.c c300_ping_frame / c300_keep, chicago/c129 d2civ_ctrl.cpp (c129_xd_*), driver_gameplay.c extra_draw_vblank | the mipsel C129 core takes the same three words (already in the shared source); XCAR / XTB2 written by the level-load code with the Extra-draw window values |
| C305 / C299 (10.11., #95): MINIS effects at the mini car - ShowCarlight point + 120 / full-matrix offsets / 4 / siren size / 4, car smoke and spark slots scaled before their first update, mission arrow over a car target, tyre-track strips, C281 sort box (entry hooks 0x80043FDC / 0x80047A90 / 0x80047FA4 / 0x80048660 / 0x80056A18 / 0x80056754 / 0x8002A084) | driver_chicago.c c305_* | exe caves (the C299 code, ~150 words + ~120 for the slot / arrow / strip parts) once strictly dead space exists (NOTES '#95 C306' map: none left today); the arithmetic is integer-only |
| C391 (#148, 15.11.): package / disc prefetch on worker threads at process start + the CD DATA hold until warm (CHI_C391_PREFETCH, default off), cold-open test aid CHI_C391_SIMSLOW | chicago/c391/c391_prefetch.c, runtime cdrom.c cdrom_c391_hold_set (runtime_patches/c391-runtime.diff) | none needed: a PS1 reads its CD; no host files to warm |
| C310 (10.11., #104): frame-pacing log PSX_C310_LOG + smooth catch-up PSX_C310_PACE / _REPAY_MS (default off) + headless pacing aid | runtime host_c201.c host_c310_wait (main.cpp c201_pacer_wait) | none needed: a PS1 has no host pacer (the guest runs on the real vblank) |
| C871B (13.12., #357): Uncap 'keep speed, drop frames' - a 3-s emulation average < 95 % is a miss even with frames on time; C310 climb only at >= 97 % emulation (CHI_C871B=1, default OFF) | driver_gameplay.c overclock_guard | none needed: a PS1 has no overclock (frames get late as on the PS1) |
| C308 / C327 (11.11., #103): C327 = PRO merged into the menu picture's texture at FRONTEND's present (default after #103's window; C308 = the stamp linked into FRONTEND's own OT at its frame present (VSync entry hook, ra 0x801C1200) + the texture preload / post-level claim of VRAM (832, 256) | chicago/c287/c287_stamp.c c308_* | a FRONTEND.BIN stub in place of 'jal 0x80079B00' at 0x801C11F8 linking the 3 nodes when the OT holds the logo quads; texture + CLUT in FRONTEND's TIM data |
| C309 (11.11., #103): Driver 2 attract demo puppet playback - track files (REDRIVER2 recording of the user's ATTRACT.40N, 1.3-2.4 MB each), per-frame car / camera writes, the pool pick at the loading screen's VSync | chicago/c309/c309_demo.c; tracks: devtest/infra103_r2 tools/r2demo.py + chicago/c309/make_tracks.py -> package assets/c309 (CHI_C309_TRACKS) | tracks on the built disc (delta-packed), streamed like a replay; a guest routine at the GlobalTimeStep / FUN_8004C15C entries writes the records + camera words; the recorder stays a PC setup step |
| C837 (#355, 09.12.): Driver 2 attract demos with REDRIVER2's recorded 'clear path' traffic - track files attract40N.c837.trk (1.5-2.6 MB each, recorded on this PC with a private REDRIVER2 build), per-frame puppet writes (CHI_C837, default OFF) | chicago/c309/c837_demo.c; tracks: devtest/infra355 r2rec.sh / iterk2.sh + chicago/c309/make_tracks.py | same as C309: tracks on the built disc, streamed like a replay, a guest routine writes the puppet records; the recorder stays a PC setup step |
| C332 (11.11., #107): Driver 2 grass grip + bumps in D2 cities (Driver 1's water branch reused: 3 read words flipped while a wheel / body point is on a D2 grass plane) | driver_chicago.c c332_after (runtime CHI_C332) | a 3-word exe patch in the surface query: test the D2 grass surface id in FindSurfaceD2's result and take Driver 1's existing water / grass branch (no new RAM) |
| C334 (planned 11.11., #106): PC-only full-quality D2 textures (Mods option, default off) | psxrecomp/runtime gpu_hires.c + GL / Vulkan shaders, converter tables | none: PS1 keeps the C329 budget textures by design (user 11.11.: PC-only enhancements are Mods options) |
| C347 / C348 (11.11., #113): the exit-side car list incl. the own empty car (plugin binding of tanner.c); Tanner's texture kept in the VRAM strip y 240..253 with a per-draw host VRAM compare | chicago/c204/c204_plugin.c env_exit_blocked / tex_keep | C347: guest binding of the integer rules core; C348: the strip is a fixed free home (PS1-native), the per-draw compare = StoreImage or dropped (the strip is never streamed) |
| C414 (14.11., #141): far cars' head beam / pool / shadow skipped past 30000 / 32000 on an axis while Extra draw is on (16-bit wrap) | driver_chicago.c beam_entry + c414_shadow_sweep (runtime CHI_C414) | the same axis test as a guest cave in the car list loop 0x80014B48 (~10 dead words; none free in the C306 map) or Driver 2's VIEW_DRAW_DISTANCE for cars |
| C416 (14.11., #141): no PGXP perspective for primitives in the GPU-DMA aperture | psxrecomp/runtime gpu.c prepare_texture_triangle (PSX_C416_APERTURE) | none needed: renderer / PGXP are host-only by nature |
| C441 (14.11., #141): Driver 2 dawn missions on the day level | chicago/u2/u2_plugin.c u2_night_level (runtime CHI_C441) | plugin-logic row (U2 mission shell is host-side today) |
| C426 (15.11., #146): Driver 2's DrawTargetArrow on the minimap (CHI_C426) | chicago/u2/u2_c426.c (4 packets in the HUD hook) | DrawTargetArrow in place of FUN_80055CA0 (~40 instructions, same words) |
| C436 r3 (15.11., #146): chase-number seed + closer ring out of the camera view (CHI_C436) | driver_chicago.c c436_prep / c436_visible, c129 core c129_set_c436_ping | the same ring choice in the guest picker; the mipsel C129 core takes the same five words |
| C462 (17.11., #167): CD DMA past mod memory drained into a sink (CHI_C462) | psxrecomp/runtime dma.c cdrom_dma_addr / next | none needed: mod memory is host-only; a PS1 has no Expansion-1 RAM and its CD DMA wraps inside the 2 MB RAM |
| C466 (17.11., #167): slot-state mod-memory layout check + host re-sync (CHI_C466) | psxrecomp/runtime memory.c / boot_state.c / savestate.c, u2/u2_c448.c | none needed: save states / mod memory are host features |
| C465 (17.11., #167): C148 LSZ table 0x80093750 is zeroed by intr.c's boot / FMV memclr | driver_chicago.c DrawCar entry hook writes it per car | a guest writer (DrawCar entry) or a table outside 0x80093310..0x80093A00 (exe window) |
| C483 (18.11., #172): map screen layout words MFP / ML50 / MK / MST / MKT (Driver 2's DrawFullscreenMap view, d-pad pan) | driver_chicago.c c172_map_vblank (runtime CHI_C483) + exe MAPC D2 branch / TGTC | the same arithmetic in MAPC (~90 words: player / target col-row x 51 / 32, clamp, pan state) |
| C511 (18.11., #172): decoded map-tile cache (all tiles of the lump RNC2-decoded once into host memory while the map screen is open) | driver_chicago.c c511_cache (runtime CHI_C511) + exe DCAC | none: PS1 decodes per tile as before (MDRW + MCUL are guest code) |
| C494 / C510 (18.11., #172): minimap zoom word MZ + compass vector, out-of-range fill byte | driver_chicago.c c172_map_vblank / minimap_vblank (CHI_C494 / CHI_C510) | city data block words (zoom 307, fill = road index x 0x11) |
| C481 per-model zBias OT offset (#180, CHI_C481): the plugin adds max(zBias - 64, 0) x 4 x 1.32 slots to the object OT bases (scratch 0x1F8001AC, a2) at every world_renderer 0x800307FC entry | driver_chicago.c c481_draw_entry | 6-8 words in world_renderer's entry: lbu model byte +7, subtract 64 (clamp 0), scale, add to a2 and the 0x1AC base (cave) |
| C772 / C776 (03.12., #295): trimmed diagnostic rings (PSX_C772), mod overlay validation copy without payloads (PSX_C776) | psxrecomp runtime (dirty_ram_interp / audio_trace / spu / debug_server / crash_trace / main, mod_runtime.cpp) | none needed: host RAM only, no guest change |
| C773 / C774 (03.12., #295): launcher idle redraw (CHI_C773), RAM-aware parallel city conversions (CHI_C774) | recomp-ui launcher_imgui.cpp, install/backend.py | none needed: PC launcher / first setup only |
| C777 (03.12., #297): fence-free plugin VRAM reads on the GPU worker (PSX_C777): host copies of small VRAM rects, re-read only after a write that may touch them was issued; C553 / C373 / spc check read copies, vram_put only queues its block | psxrecomp runtime gpu_render.c / gpu.c (runtime_patches/c777-runtime.diff), driver_chicago.c, c373_card.c | none needed: the C205 worker / fences are host renderer threading; a PS1 reads its own VRAM (StoreImage) with no worker; the guest code is unchanged |
| C778 (03.12., #297): rewind depth by PC memory (CHI_C778): no depth chosen in Mods = 50 snapshots above 8 GB installed RAM, 20 at 8 GB or less | driver_personal.c c778_auto_depth, runtime psx_rewind_set_depth_exact + psx_mod_option_is_set (runtime_patches/c778-runtime.diff) | none needed: rewind is a host feature (whole-machine snapshots in PC memory); a PS1 has no rewind |
| C781 (03.12., #298): Vulkan ground / road-line wobble fix (PSX_C781): no C547 growth for slender untextured triangles; generated PGXP_* hooks behind one runtime word (PSX_C781_HOOKS), aperture shadow, tolerance clamp off, real aperture addresses for perspective UVs | psxrecomp runtime gpu_vk_renderer.c / pgxp.cpp / pgxp_hooks.h / gpu.c / debug_server.c + root CMakeLists (runtime_patches/c781-runtime.diff) | none needed: renderer seam fill and PGXP shadows are host-only (shadows never write guest words); a PS1 draws affine with its own integer vertices |
| C781-OPT step 3 (#348, 09.12.): PSX_C348_CYCSPLIT, compile-time (-DPSX_C348_CYCSPLIT=1), default OFF / in no build: psx_cyc_step hot/cold split (same timing state changes) | psxrecomp runtime psx_cyc.h (runtime_patches/c348-cycsplit-runtime.diff) | none needed: host code layout of the timing model; guest cycles identical |
| C795 (04.12., #312): Rio M35 ship detonators: Driver 2's plant click + countdown ticks (CHI_C795, with CHI_C617) | driver_personal chicago/u2/u2_c617.c (plugin: sample upload into the mission block + a Driver 1 one-shot voice keyed from the host) | Driver 2's mission bank (VOICES2 lump 61) loaded into SPU RAM at the level start + a guest DoMissionSound case 35 (as C617 / C614) |
| C802 (05.12., #321): textured quads whose 4 corners are PGXP-precise skip gpu.c's 2D rect fast path (PSX_C802), so screen-aligned wall / facade cells match their precise neighbours (no cracks / texture jumps) | psxrecomp runtime gpu.c gp0_exec_textured_quad + debug_server.c test aid (runtime_patches/c802-runtime.diff) | none needed: precise positions only feed the upscaled renderers; a PS1 draws every quad with its integer corners |
| C806 (06.12., #326): far cars / thin far detail clean in the present: FXAA on the rendered pixel grid (span 2, edge threshold 0.25) instead of per window pixel; a picture larger than the window (4x) is box-averaged instead of 2-tap shrunk (Vulkan aa.comp mode 2, OpenGL PRESENT_FS u_sharp 3) | psxrecomp runtime shaders/aa.comp, gpu_vk_renderer.c, gpu_gl_renderer.c, gpu.c c806_on, debug_server.c test aid (runtime_patches/c806-runtime.diff; switch PSX_C806, default OFF) | none needed: present-only (host window scaling); a PS1 shows the 1x frame |
| C811 / C812 (07.12., #331): plain message boxes on launcher-no-GL3.3 and every early exit + crash minidump (crash\Driver1Pro_*.dmp) + crash box, silent under test / headless switches | psxrecomp runtime main.cpp (c811_fatal, c811_launcher_unavailable), crash_trace.c (psx_c811_quiet, psx_c812_crash_notice) | none needed: Windows host shell only (launcher, SDL, dbghelp); the PS1 path has no launcher, a PS1 crash stays the console's own |
| C875 (13.12., #368): Driver 2's music traffic car: the city's VOICES2 lump 21 + 2 city + night sample 5 copied into the top of C590's free SPU middle and played on an idle effect channel (CHI_C875) | driver_personal/chicago/u2/u2_c875.c (host SPU RAM memcpy + SPU register writes from the vblank hook) | designate / flags / mix = integer guest code; the sample = SPU DMA from the level's sound lump on the CD at level load (as C590 D5) |

- **C42 r3 (b) six resident car models** (exe c42m is guest code + fixed RAM): host-only are the car polygon buffer for car
  set 4 (mod memory, 1400 entries = 34 KB; 6 Driver 2 models use ~900 entries = 22 KB, Driver 1's buffer 0x800AB728 holds
  666), the civilian zone rows (3.6 KB) and the DentCar level table (1.5 KB) in mod memory, and the plugin's choices (spawn
  list, PBUF/PCAP). The six-model tables sit in the old model-table area 0x800A0E20.. (free only because the model table
  moved to 0x9F000000, itself host-only). PS1 path: a 22 KB main-RAM buffer (or smaller fitted models) + the rows in RAM.
- **C37 phase 1 surface lookup** (driver_chicago.c d2sf_entry + assets/d2_surface.bin, 2.2 MB in host memory): Milestone 8 phase 2 = the same lookup as guest code in audited dead space (dead-code audit needed) + per-region surface blocks streamed with the region spool (~11-30 KB per Driver 1 region).
- **C157 car select** (31.10.): host-only = pack files read by the plugin, the pair blocks / models copied into mod memory
  (H-tex / H-model entry hooks), the rows overlay on the plugin's choice tables, the SNDB bank appended to the host CSX2,
  the menu re-lay (11 FRONTEND words + tables in guest memory written by the plugin). PS1 path: packs as one CARS file on the
  CD; the pair loader's CD read (0x80051F94 LBA / sectors + saved 0x80097580/84) and lump 28 entry 5 point into it; the
  rows ship in the pack and a small guest copy loop writes them; the menu = a FRONTEND cave stub (phase-1 confirm + page
  turn). The c157 exe limit (mod-memory models) is not needed on PS1 (packs in main RAM).
- **C163 v2 / C165 / C167 / C172 (Infrastructure #6 01.11.)**: host-only = the plugin writes the per-car camera words (C163),
  the TWST twist table 0x800937B0 (C165; pack HNDL / spt.bin Z block), the FRONTEND code words of the cheats screen and the
  Day/Night loop (C167) and the triangle word 0x801C2778 + the grouped car-select tables (C172). PS1 path: the level / pack ships
  a per-model word block that the level init copies (TWST, camera pair), FRONTEND disc patches for C167, the C172 screens as a
  FRONTEND cave stub. The exe parts (c165 FUN_8001F490, c167 / c168 caves) are PS1-native.

## Option A: discs as inputs (Infrastructure 16.10., R25; Milestone 3)
Every Driver 1 / Driver 2 input is read from the player's own disc images; nothing derived ships. One version each:
D1 USA v1.1 (SLUS_008.42), D2 USA v1.1 disc 1 (SLUS_011.61) + disc 2 (SLUS_013.18).
- **Reader** `chicago/psxiso.py` (stdlib; adopted from EXP's d2iso prototype): ISO9660 on MODE2/2352 BIN or CUE, Form 1 user
  data at +24; `tree / get [--raw] / find`. The one reader for both games.
- **Registry = the app's own disc list** (16.10. r2, user: the launcher must name all 3 discs, originals in
  D:/recomps/games, no disc1.bin): `<app>/game.toml [game] discs = [D1, D2 disc 1, D2 disc 2]`, `disc_serials =
  [SLUS-00842, SLUS-01161, SLUS-01318]`, `boot_discs = 1` (written by `python chicago/inputs.py register IMG.cue ...` into
  the root game.toml + build-test + build-wip; never build-dev or the frozen release). An image is identified by its ISO
  volume id (SLUS_00842 / SLUS_01161 / SLUS_01318) + boot exe md5 (D1 eee7d057..., D2 both 22ad9643...); wrong disc /
  version / not MODE2 = clear message. Full-image md5 of the Redump dumps kept in `inputs.PROFILES` (info only).
  D1 fallback: disc.cfg.
- **Runtime patch (main.cpp, `runtime_patches/chicago-runtime.diff` last section)**: `[game] boot_discs = N` (read straight
  from game.toml; 0/absent = upstream) -> only the first N roster discs boot. The launcher's Disc Selection lists all three
  with labels "<image> - game disc" / "<image> - setup input (Driver 2 city data): OK | MISSING | WRONG DISC (needs
  SLUS-01161, found ...) | NOT A PS1 DISC IMAGE"; the same lines + a fix hint go to the log at startup ("Disc Selection N",
  "input disc N"). A launch / persisted selection of an input disc boots disc 1 ("disc N ... is a setup input ...; booting
  disc 1"), clamped right after the settings read (before the mod/package target check) and after the launcher. Save
  states keep their unscoped names (scope only when more than one disc boots). Verified 16.10. (build-test copy, port 4461):
  labels OK, Chicago day + Miami drive, missing/wrong input discs reported, selected=2/3 boots disc 1.
- **Automatic build at game start (r3, 16.10., user: "load content from the Driver 2 discs like from the Driver 1 disc")**:
  `game.toml [game] prelaunch = "python driver_personal/chicago/setup_chicago.py --auto"` (root, build-test, build-wip,
  build-dev). The runtime (main.cpp run_prelaunch, right before the mod commit, never headless or with PSX_NO_PRELAUNCH=1)
  runs `<prelaunch> --build-dir <exe dir> --check` hidden: 0 = the build's package stamp (`setup_stamp.txt`: level keys of
  all chicago/*.py + recipe CHI_ROADS=1 + CHI_POLISH_MUSIC=1 + slot/pages, input md5s, D1 image, patched exe, preview) is
  current -> boot at once (~1 s); 10 = due -> `<prelaunch> --build-dir <exe dir>` in its own console window "Building
  Chicago from your Driver 2 discs" (streams the converter, ~9 min after a code change, seconds when only the package is
  due), installs atomically (pkg.new -> pkg), log setup_cache/logs/auto.log, then the boot continues. Driver 2 disc 1
  missing/wrong: a package without the Chicago row (engine extensions only; D1 cities work, an enabled chicago-slot
  feature that no package declares is ignored), console message + launcher label MISSING. Any failure: message box,
  boot continues. dt.prepare and publish_playable (fixpaths) strip `prelaunch` (test/laptop copies keep their own or
  the PC-built package). Verified 16.10. (build-test copy): run 1 built (511 s) then booted, run 2 booted in 4 s with
  Chicago (song 8); no-D2 check -> package without chicago-slot. dt.py defaults to build-test (spotplay keeps build-dev).
  Player tool form (Python on the player's PC vs a built tool) still open.
- **R27 3-disc probes (16.10.)**: probes.json `"discs": 3` (default for every entry except the six of 16.10. in
  publish_playable.LEGACY_ONE_DISC, which keep the 1-disc copy; `"discs": 1` forces the old form). A 3-disc probe: both
  Driver 2 images (.bin + .cue, original names) copied once into `<probe root>/_disc` (size/time; a fresh copy is
  md5-checked against the Redump dump), the copy's game.toml keeps the roster (3 discs, disc_serials, boot_discs = 1) +
  `require_discs = 3`, prelaunch stripped (Chicago still built on this PC and shipped), PROBE3 fixpaths.ps1 rewrites the
  3 disc paths to `_disc`. Runtime: `[game] require_discs = N` (opt-in, default off) -> message box "Discs required ...
  Disc 3 (<image>): MISSING | WRONG DISC ..." and exit 1 unless the first N roster discs are present and correct.
  Test overrides: CHI_PROBES_FILE, CHI_PROBE_ROOT (publish_playable). Verified offline 16.10. (dummy probe in devtest,
  build-test exe): Chicago (song 8) + Miami with 3 discs; D2 disc 2 removed -> refused with that message.
- **C45 quay round 4 (Infrastructure 16.10.), exe group NEAR_SUB (exe_patches.py, shared list 384 -> 501)**: Driver 2's
  near-only subdivision for D2 cities (gate gp+0x1124 = 0x80097894, bits 1 world / 2 tiles, plugin 3 in Chicago;
  CHI_NEAR_SUB_BITS tests) + piece drop (gp+0x113C = 0x800978AC, plugin 96; CHI_NEAR_PIECE). Textured-quad handler
  table entry -> cave WQ (diagonal >= 64 px pre-filter, then GTE depth of the 4 vertices, any SZ < 600 -> 4x4 handler
  0x80030F60, else an inline copy of the plain handler); tile near band entry depth < 2300 -> cave (near if depth <
  radius + 100); 0x80030C20 drops pieces with avg sz / 2 < 0x20 + NEAR_PIECE. Cave in the libgpu debug strings
  0x80011924..0x80011AD7, seeded (seeds/ghidra_funcs.txt, KSEG0 lines: the old 0x000xxxxx seeds were never loaded).
  - Findings: Polish's loop counter counts legit big near polygons too (player car at OT 7, near walls) and the scripted
    drive is not deterministic (runs differ by 25000 units), so "0/48" is not measurable with it. Glitch sources
    identified: GATE 1204 quads, SHOREWALL 1215 (its object gets near level 0 at the camera, so D1's per-object near
    level cannot gate this), water tile 683 (mid band while its edge reaches the camera). The start-pose wedge
    (SHOREWALL) is gone; residual dark beams still show in some loop frames (source not pinned yet).
  - FPS fps_drop_2 (b16b, 2 runs each): off 0.4900 / 0.4925, on 0.4828 / 0.4839 (-1.3 %; world -0.4, tiles -0.8).
  - Test harness: scratchpad it.py (pt.py clone, port 4463, --exepatch for interpreted test words), hook_loop4.py,
    hook_pick.py (polygons under screen points, triangle test as the GPU draws), hook_fps.py.
- **C45 round 5 (Infrastructure 16.10.): the dark beams were stale screen points, a converter bug.**
  - Deterministic camera test (scratch c45cam.py + camcount.py): plugin test hook CHI_TEST_POSE=<file> (driver_chicago.c
    test_pose_vblank, env-gated, host-only) holds the player car at "x y z angle" every vblank, so the chase camera settles
    on the same view; 5 anchors from the user's quay snapshots (003234/003300/140923/140902/003320) x 8 headings x
    near/far (700 back) = 80 frames, GPU frame decoded. Glitch = textured quad whose two triangles have opposite winding
    (twist, both >= 60 px^2) or a vertex at the GTE clamp with >= 400 px^2 on screen. Camera position RAM 0x8009D768.
  - Cause: Driver 1's world renderer transforms only the first tri_verts (model header byte +6) vertices into the
    screen cache when an object is near (depth - radius < 9000) and shape flag 0x8000 is clear; 0x20/0x40 polygons
    recompute their vertices, but plain ones (flags & 0x60 == 0) read the cache, so a vertex >= tri_verts takes the
    previous object's screen point -> twisted quads = the dark diagonal beams/wedges (SHOREWALL 1215 had 0; traced:
    written by the plain handler with all 4 SZ 3000..9600, i.e. not near-plane at all). Chicago's models all carried 0.
  - Fix (converter, default on, CHI_TRI_VERTS=0 = old): d1models.near_vertex_count sets byte +6 = highest vertex
    index of a plain polygon + 1 (instances take their source's; FARWATER/SHOREWALL too; tiles/sprites untouched).
    Camera test, original engine: 43/80 frames -> 7/80 (twists 0; the rest are thin ground strips with a clamped
    vertex below the car). NEAR_SUB (round 4) did not touch the beams (the quads were far); it stays opt-in.
  - Level work/var_c45_tv2_day/_night.lev (look2 recipe + the fix). Checks 16.10.: FPS fps_drop_2 0.4949 / 0.4950 vs
    look2 0.4947 / 0.4947 (unchanged); l_down_e drive + turn sweep clean; Miami boots and drives (converter-only change).
    Remaining "clamped vertex" polygons in the camera set: thin ground strips (tpage 28) under/beside the car with a
    vertex behind the camera (Driver 1 has no near clipping; same road texture, not visible in the shots; most are
    larger than the GPU's 1023 x 511 limit and dropped) and traffic cars pushed into the held car (car pages). No twisted
    quads (the beams) in any frame.
- **C61 (16.10.)**: Undercover opened the city list = the dev feature "Start at City Select" (driver.personal
  quick-city-select, enabled in build-dev's and even build-release's state): its stub jumped to Take a Ride while the
  game mode 0x800967F4 was 0, which it is again after backing out. Now one-shot per boot (flag 0x80097890) in
  build-test / build-wip's driver.personal manifest; mods/preloaded untouched (agents must not write it).
- **C62 (16.10.)**: LA minimap all red = minimap_vblank copied "LA's entry" from RAM on the first vblank, which during
  boot ran before the exe was loaded (garbage saved, written back forever). LA's exe values are now constants.
- **C64 / C65 (16.10.)**: Interview runs its own mission 0xAE (via_la_for: original setup, flag 0x80096854 = 1,
  traffic, song 1 = New York night); the selector's "Training" row is "Desert" (CITY 6 via LA's Take a Ride) with
  Miami's night song 4 (MUSIC_XOR for mission 0x7C only).
- **Exe from the image**: `d1_SLUS_008.42` (inputs.py, md5 eee7d057...) replaces disc/SLUS_008.42.orig as build_package's
  patch base (work mode still uses .orig). `python setup_chicago.py --check-exe`: exe_patches --apply on it == disc/
  SLUS_008.42 (aad320a4..., 16.10.), so the patched recompiler input is reproducible from the player's image.
- **Resolver** `chicago/inputs.py`: `inputs.path(name)` / `read(name)` with the old work/ names (d1_LA/MIAMI/FRISCO/NEWYORK/
  IVIEW/FLAT.lev, d1_SKY.BIN, d1_MUSIC.BIN, d2_CHICAGO.LEV / _night.lev / .DEN / .LCF, d2_SKY0.RAW, d2_MUSIC.BIN,
  d2_CITY.RAW): extracted once into `<app>/setup_cache/inputs/<d1_usa_v11|d2_usa_v11>/`, each checked against its md5
  (size + md5 table in `inputs.INPUTS`). Mode `CHI_INPUTS`: auto (default: discs when registered, else chicago/work),
  disc, work (the old hand copies; untouched). `CHI_D2_LEV` = day (default) / night / a path; the old spelling
  `work/d2_CHICAGO_night.lev` goes through the resolver too. Converter caches (*.pkl) go to `setup_cache/convert` in disc
  mode (`inputs.cache_dir()`; work mode keeps chicago/work as before). Day/night is decided by `inputs.is_input`, not by
  the path string. `CHI_D2_SKY`, `CHI_MUSIC_BIN`, `CHI_COSMETICS_*` = file overrides for experiments.
- Callers switched: convert.py (D2 LEV, LA base, car-set levels, DEN, caches), texrepack.py (Miami sea, night darkening
  day LEV, __main__), build_package.py (DISC_BIN = registered D1 image, D1 SKY.BIN, minimap D2 overlay + LA lump,
  car-set refs, **music built at package time** = polish_music.chicago_music(D1 MUSIC.BIN, D2 MUSIC.BIN) under
  CHI_POLISH_MUSIC=1, cosmetics generated from the D2 LCF when car set 4 has no override), polish_sky (SKY0.RAW),
  polish_map/polish_cosmetics/texbudget mains, polish_areas/polish_pvs caches. polish_slopes/cars/carmix take
  convert's D2 data already. The D1 exe (`disc/SLUS_008.42.orig`) is the app's own extraction from the D1 disc.
- **One command** `python chicago/setup_chicago.py --build NAME | --pkg DIR [--force] [--levels-only]`: discs only
  (`--inputs work` for comparisons) -> convert day + night (RECIPE `CHI_ROADS=1`; other CHI_* from the environment)
  -> build_package --slot (CHI_SLOT, CHI_MENU_PAGES=1) -> md5 list. Levels cached as `setup_cache/out/chicago_<tod>_<key>.lev`,
  key = md5(chicago/*.py + CHI_* level switches + input md5s): a rerun with nothing changed takes seconds; older
  outputs of the same time of day are pruned. Refuses build-release; build-dev only with `--dev` (user's go).
  dt.prepare / probes.py / publish_playable.py build their packages with build_package, so they read the discs too.
- **Check 16.10.**: (1) today's code from work/ (CHI_ROADS=1) == var_roads_b16b day/night (md5 16dcfd49.../408653b5...);
  (2) setup_chicago from the discs only (fresh setup_cache, caches recomputed): chicago.lev, chicago_night.lev identical,
  sky.bin 5023e0f8... == probe "city selector" (old code), music.bin a2ac6216... == the hand-made
  var_polish_music_chicago.BIN, chicago_slot.bin and manifest identical (only the music bit / music entries differ when
  CHI_POLISH_MUSIC=1); (3) audit hook: the converter opened 0 files under chicago/work, build_package only the level given
  on its command line. Sanity (build-test, port 4461, l_down_e, Chicago day via the city menu): CITY 3, sky 13, song 8,
  drove 28k units, alive, no fatal.
- **Ship audit** (what must never be published; driver_personal/.gitignore): disc images, chicago/work, *.lev/*.bin/
  *.orig/*.wav (before) + *.raw/*.tim/*.4bit/*.clut/*.cue, design/out/, design/previews/out/, setup_cache/ (added
  16.10.). Packages (mods/preloaded, build-*/mods/packages/driver.chicago, probe and playable copies) are built
  locally from the discs and stay local. Open: (a) `chicago_preview.bin` (class c) is Design's picture made from D2's
  sky panorama + a **game screenshot** (design_src/chicago_street.png): no disc recipe possible as is; the package
  takes it only when design/previews/out/CHICAGO.* exists locally (CHI_PREVIEW=0 = LA's picture). (b) findings/*.png
  and design/*.png are game screenshots/renders; 9 findings PNGs are tracked in git.
- **Disc copies (16.10. r2)**: app root game.toml/disc.cfg, build-test (game.toml, settings) and the build-dev config
  (single disc = the original D1 .cue/.bin; its 10-12 exe lacks boot_discs, so its 3-disc roster waits for a build-dev
  rebuild) all use the D:/recomps/games originals. publish_playable/probes copy the ORIGINAL D1 image under its own name
  into `disc/` / `_disc/` (+ the patched SLUS_008.42 + SYSTEM.CNF); fixpaths.ps1 rewrites the copy's game.toml to one disc
  (the D2 discs stay on the PC; the package is prebuilt). Still on <app>/disc/disc1.*: the frozen release build (disc.cfg,
  settings, game.toml), build-ovl, catalog_identity.json + [prepare_disc] (the setup wizard's own copy names),
  devtest/_root_np (hard link of disc1.bin). Old work/*.pkl caches deleted (414 MB); regionsweep reads road_levels from
  inputs.cache_dir().

- **C69 auto-build bound to the exe (Infrastructure 16.10.)**: the pre-launch build hashed the shared code, so a build
  whose exe was older (build-dev, 15:27 run, unfinished, package untouched) would have got a package built for newer
  engine patches. Now `<build>/chicago_exe.json` (written by `setup_chicago.py --mark BUILD`, build-dev only with --dev)
  binds the build's exe md5 to code_key() (converter + package scripts + disc/SLUS_008.42); auto() skips and logs
  ("skipped, package left as is") when the marker is missing, the exe is not the marked one or the code moved on;
  the package stamp also carries the exe md5. Mark a build right after installing a freshly generated exe (build-test
  after each regenerate; build-dev as part of a ship). build-dev has no marker yet: it keeps its 13:12 package.

- **C68 hang in probe "look" (Infrastructure 16.10., root cause EXP research_hang_look.md)**: FUN_0005F0EC (ambient
  objects on non-road cells listed by FUN_000143CC; runs while DAT_000976C8 != 0) ignores FUN_000217C8's result, which
  writes the cell model index only for a non-zero road-map cell word. Chicago has zero cell words inside its own
  960 x 1260 grid (map header DAT_0009E714/18, not an LA constant); the stale stack value indexed the model table out of
  range -> lhu AdEL at 0x8005F350 -> BIOS exception loop. Exe group C68 (list 438 -> 454, default on, CHI_C68=0 off):
  the call goes through stub 0x800118B4 (unused libgpu "$Id: sys.c" text, seeded) that clears local_30[0] first and
  falls back to model 0 for a null table entry. The index is the road map's 10-bit id (converter keeps road-map ids
  < 900), so no 11th bit is needed. Snapshots (driver_personal.c write_regs_json) now add badvaddr and the
  interrupted guest context from the BIOS TCB (0x108 -> PCB -> TCB: +8 r0..r31, +0x88 EPC, +0x94 SR, +0x98 cause) plus
  64 words at the guest sp; validated on the 184920 hang dump (EPC 0x8005F350, cause 0x10, sp 0x1F800330, ra 0x8005F328).
  Sanity 16.10.: Chicago day boots, idles and drives at the hang position; the spawner was not active there (flag 0).

- **C67 affine facade seams (Infrastructure 16.10.)**: exe group C67 (shared list 487 -> 554, CHI_C67=0 off): the light
  quad handler entry (table 0x9C, set at 0x8002D564/68; 0x80030718 = fixed 2 x 2 split for every 0x40/0x60 quad and 0x20
  quads at near level 0x10) -> cave LQ 0x80011924 (libgpu debug strings, seeded; shares NEAR_SUB's cave, the two are
  exclusive). In a Driver 2 city (D2_PLANES != 0) LQ projects the 4 corners (RTPT + RTPS), writes their screen points
  into the cache (v1 + 0x1F0, so the plain handler is right even for vertices >= tri_verts) and applies Driver 2's rule
  (REDRIVER2 draw.c): diff * 4 <= minZ - 350 -> plain 0x8003056C; minZ - C67_FINE < diff * 2 -> 4 x 4 0x80030F60; else
  the original 2 x 2. Driver 1 cities: straight to 0x80030718.
  - FPS fps_drop_2 (2 runs each, tv2 level): base 0.4927 / 0.4948; D2's FINE 150: 0.4918 / 0.4922 (4 x 4 too often);
    no 4 x 4 at all: 0.4967 / 0.4963; **FINE 0 (default): 0.4938 / 0.4946** = baseline. CHI_TRI_VERTS=all (count every
    polygon's vertices) cost 0.4 % and is not needed (the cave writes the cache): default stays "plain".
  - Camera set (80 quay poses): world twists still 0; the few flagged polygons are traffic cars pushed into the held car
    (different frames every run). l_down_e drive + turn: no holes.

- **C70 quay wall faces at/under the car (Infrastructure 16.10., user snapshot 202133)**: not near-plane strips but draw
  order. The faces were the land-side parts of quay walls that hang from street level to the water (999/1000 at the pose,
  traced via the packet writer's a1 -> model table; plus SHOREWALL 1215): Driver 1 sorts every polygon of a 'sorted'
  model by its own average depth, and a wall piece 2400 units away sorted nearer than the big road-tile pieces in front
  of it, so it was drawn over the road. (Tests that did not help: hiding via num_polys - the renderer walks the group
  table; flipping the group plane; an NCLIP back-face cull in LQ - it also culled real railings, kept as opt-in
  CHI_C70_CULL.) Fix, converter, default on (CHI_LOW_WALLS=0 = old): low walls (every placement: top at most 400 above
  the street, bottom at least 850 below; 60 models) get their polygons that lie wholly 50+ below the street into groups
  ahead of the 'sorted' group (d1models.BELOW_Y / plan_groups), so those are drawn at the object's depth, behind the
  road; parapets and railings above the street stay sorted. SHOREWALL's single group is unsorted entirely.
  Checks: user pose clean (faces gone, railing intact), 96-frame camera set clean (left: thin road strips with a clamped
  vertex, traffic cars), FPS fps_drop_2 0.4912 / 0.4916 vs 0.4910 / 0.4916. Levels work/var_c70_lw2_day/_night.lev.

- **C55 correction / C7 / C67 round 2 (Infrastructure 16.10., user review of "look 2")**:
  - C55: by DAY a Driver 2 city keeps Driver 1's sun glare tile, lens flare and ray halo again (SUN_CITY 0x7F takes the
    original path); only at NIGHT (0x7E) the stub skips glare + flare and the disc block zeroes the halo; moon quad 36 x 30
    (CHI_MOON_HW/_HH 18/15). Stub is 8 words again (0x80011868..87).
  - C7 adopted: polish_tex CHI_POLISH_TEX_HEIGHT default 1, CHI_POLISH_TEX_HIGH default 1536.
  - C67 r2: the user's remaining cuts (snapshots look 2 212541..) were on 0x60 facade quads ~110 x 75 px that LQ drew
    plain (small depth spread). LQ now splits a quad whose v1-v3 screen diagonal |dx| + |dy| >= C67_PX (96, GTE SXY0/SXY2
    after the RTPS) even with a small spread (2 x 2, or 4 x 4 by the FINE rule). Cave 105 words, into the GPU-timeout
    text (0x80011A98..AC8; sprintf's digit tables from 0x80011AD8 stay). FPS fps_drop_2 0.4888 / 0.4924 / 0.4884 / 0.4934
    vs 0.4912 / 0.4916 / 0.4910 / 0.4916 (-0.1 %, within the run-to-run spread). Flags-0 quads (1368 of 5070 textured
    quads) still take the plain handler unchanged.

- **C70 round 2 (Infrastructure 16.10., user snapshots "look 3 + quay" 222454..222539)**: the tall dark slab beside the
  balustrade was a SHOREWALL hanging from a raised level (instance at y -1594: the 2000-high wall then stands above the
  street); 120+ such instances city-wide. Polish's CHI_POLISH_SHOREFIX (bank level of the land neighbours instead, else no
  wall) is now the default (CHI_POLISH_SHOREFIX=0 = old). The large dark rectangle over the river is no geometry: only the
  sky dome (OT 0, tp 8) is drawn there, its dark lower band shows where the far bank is not drawn (visibility / C56 sky
  band, not C70). Camera set now 128 poses (+ 222505, 222526 anchors): no wall faces, railings intact; FPS fps_drop_2
  0.4918 avg of 4 vs 0.4924 (noise). Levels work/var_combo2_day/_night.lev. devtest/_c45root deleted.

- **C37 Option B design (Infrastructure 16.10., user's choice): Driver 2's own surface lookup in the engine, D2 cities.**
  - Why: Driver 1's road map has one surface per 1500 cell; the converter approximates D2's per-1024-cell BSP of planes
    with shared, quantised plane lists (cap ~900 ids), and stacked levels get full-cell planes swapped by a host-side
    selector -> floating / clipping beside ramps (slope_float etc.), coarse diagonal banks. slope_ref is right only where
    a single level fits the approximation.
  - Data: per Driver 2 cell (1024 D2 units) the original record: cell entry (one BSP root, or a level list
    [threshold, root] for stacked cells), BSP nodes (angle 11 / dist 12 / offset 8 bits), planes (surf, a, b, c, d).
    The converter re-packs the D2 records that overlap each Driver 1 region (30 x 30 cells of 1500 = 45000 units,
    about 44 x 44 D2 cells) into a new block appended to that region's spool data (after roadm/roadh), with a 44 x 44
    cell index (2 bytes each) + node / plane arrays local to the block. Size estimate from D2's own blocks (16 KB median,
    31 KB max per 65536-unit D2 region): about 7 KB median, 15 KB max per Driver 1 region; 4 resident regions =
    30-60 KB RAM (the road map tables already resident are 4 x 14.4 KB). Measured exactly before building.
  - Streaming: the block rides with Driver 1's existing region spool (same CD read, same ring slot of 4), so no new
    loader; a per-slot pointer (scratch words) is set where the road-map table pointer is set (0x8009D8F4 ring).
  - Lookup (guest code, PS1-native): D1 (x, z) -> D2 (fixed-point scale + offset, worldscale), region slot, cell index,
    BSP walk with the exe's own rcossin table (PsyQ rcos/rsin), plane -> height = -d - (a x + c z) / b (D2
    sdHeightOnPlane; the C37 SLOPE_DIV division), y_D1 = -height x SCALE; normal = (a, b, c) for the car's tilt.
    Stacked cells: D2's sdGetCell rule (the wheel stays on a level until it is below that level's switch height), so
    the host-side selector (driver_chicago.c surface_select_vblank) is no longer needed in D2 cities.
  - Hooks: MapHeight (0x8001F5B0) and FindSurfaceD2 (0x8001EEB4) branch to the cave when CITY is a Driver 2 city
    (D2_PLANES word) and the cell has D2 data; else the original code (water cells, outside, Driver 1 cities).
  - Fallback: no D2 block / cell entry -1 (sea) -> the Driver 1 road map as today (water model, drowning, map edge).
  - Measured 17.10.: D2's region block = 8-byte header + a 64 x 64 cell table (8 KB) + planes / level lists / nodes
    (1.8-23 KB). A Driver 1 region (30 x 3000 = 90000 D1 units = ~67 D2 cells across) re-packed: ~9 KB cell index
    (2 B per D2 cell) + 2-23 KB planes/nodes -> ~11-30 KB per region, 44-120 KB for 4 resident regions (vs the road map
    tables' 4 x 14.4 KB). Compacting the index (only cells with data, or 1 B per cell into a per-region list) roughly
    halves it.
  - Code space is the blocker for the native lookup: ~150-250 words of guest code (cell index, BSP walk with
    rcos/rsin, plane height, normal, level choice by switch height, two hooks). All known caves are used (C45/C67 libgpu
    strings, MDEC strings, C68 $Id text, DROWN_EDGE). A dead-code audit is needed (Ghidra: every function without
    call / jump / pointer references; a first call-only scan lists 171 candidates, most of them reached by j / jalr).
  - Phased plan: phase 1 = the lookup as a host function-entry hook (mod_function_entry_funcs on MapHeight /
    FindSurfaceD2 + a 4-word early-return patch reading a mailbox), all D2 surface data loaded into mod memory from the
    package (2.2 MB, host) -> correct D2 slopes for the user to judge in days; phase 2 = the same lookup as guest code
    in audited dead space + the per-region blocks streamed with the region spool (PS1-native, M8).
  - Code space: the BSP walk + plane evaluation is ~80-120 words; caves needed (to be found; the libgpu/MDEC string caves
    are used). Test: slope_ref unchanged, slope_float / 223147 / 223234 / 223249 no float or clip, diag_ramp /
    diag_embank / a river bank follow the ground, FPS fps_drop_2 unchanged.

- **C70 round 3 (Infrastructure 17.10., user "quay 2": walls no longer broken but disappear, visible only from one
  part)**: round 2 sent EVERY below-street polygon of the 60 low-wall models to object depth, including the faces that
  look at the river: from the water side / bridges those then lost the painter's order against the water tile pieces.
  Now only the UNDERGROUND faces go there: a below-street wall polygon whose visible side (-normal) looks at land (no
  sea_kinds water cell 400 units in front) at most placements (convert.low_wall_models -> d1models.BELOW_Y as a set of
  polygon indices). 15 models keep such faces. Water-facing faces are depth-sorted again. Checks: 128-pose camera set +
  user poses (202133, 222505): no faces over the road, railings intact; FPS 0.4947 / 0.4929 vs 0.4935 / 0.4929. The
  user's exact quay-2 camera (off the chase position) could not be reproduced with the held-car camera.
  Levels work/var_c70r3_day/_night.lev.
- **build_package: frame-less minimap lumps (17.10.)**: levels converted before the C12 default (no stored map frame,
  e.g. var_roads_b16b) were packaged with the new F=1 frame -> tile upload overran, garbage VRAM, void world (Design's
  harness). Such lumps now fall back to the old F 1.5 frame (env overrides).

- **C73 draw distance analysis (Infrastructure 17.10., offline + 1 capture at 222505)**:
  - Reach: objects are drawn from cells within a per-cell view radius of 5..9 cells x 3000 = 15000..27000 D1 units
    (= ~11400..20500 D2 units; D2: 16000-22000), chosen by the converter (pvs.radius_grid) so the polygons in range
    fit the per-frame primitive buffer (0x1E000 B x 0.72 at ~20 B/polygon = ~5500 polygons); the exe's cell loop
    (FUN_0002C8FC) is hard-wired to a 19 x 19 window (radius 9). Areas' model sets come from the same radii.
  - At the bridge view (222505) only 12 polygons sit at OT 0: the sky dome (tpage 8, LA's sky models 0..3); 58 far
    polygons are water / quay walls; no building across the river is drawn. The "dark rectangle" is the dome's lower
    band showing through where no far geometry is, not towers drawn dark.
    Correction (Polish 17.10.): that band showed the city-selector preview picture: the plugin re-uploaded
    chicago_preview.bin over VRAM x 512, y 0..227 (left half of the sky page 8) every vblank in game, because the
    menu mark stays in RAM and the Chicago row stays under the cursor. Fixed in driver_chicago.c preview_vblank
    (uploads / restores only when the highlighted row changes); the 222505 view now shows the d2v3 skyline.
  - No depth cue to tune: Driver 1 keeps the camera position in the GTE far-colour registers (RFC/GFC/BFC; read by
    world_renderer 0x800307FC and cull_objects 0x8002C5F0), so a far colour / fog for Chicago day needs new code.
  - Limits for more reach: the 19 x 19 window constant + cell pointer window (30^2 x 8 B), slot object buffers, the
    primitive buffers (2 x 120 KB, fixed in D1 RAM) and the polygon cost. Options: (a) a far "skyline" set: a few
    boxes per tall building (D2's own LOW_ set has only 10 small models), drawn beyond the radius in a cheap pass
    (~2-6 polygons each, ~100-300 towers -> 0.5-2 K polygons, one extra model area ~30-60 KB); (b) radius by view
    direction (open water / lake views get 10-12 where the cost allows; needs the window constant raised: RAM
    +~7 KB per +2 cells, FPS cost only in those views); (c) cheapest: give the dome's lower band a Driver 2 skyline
    texture (C46 sky) so the gap reads as distant city.

- **C37 phase 1 done (Infrastructure 17.10.): Driver 2's own surface lookup as a host hook.**
  - game.toml mod_function_entry_funcs += MapHeight 0x8001F5B0, FindSurfaceD2 0x8001EEB4 (regenerated); plugin
    driver_chicago.c d2sf_entry: on every call in a Driver 2 city it looks the query point (a0: x, y down, z) up in
    assets/d2_surface.bin (d2surf_asset.py; build_package CHI_D2_SURF=1, ~2.2 MB: D2's region blocks + curves) exactly
    like sdGetCell (level list by the wheel's height, BSP with precomputed rcos/rsin, sdHeightOnPlane, y down) and writes
    that plane (unit normal, d for the exact height at the point, in the cell's rotated (u, v) frame: bit30 swaps,
    bit31 negates) with a full footprint into polygon 0 of the cell's ROADSURF surface; a cell without a surface borrows
    a one-polygon scratch surface (mod memory) unless Driver 2 is flat within 40 of Driver 1's height (street). Driver 1
    water cells (model flags2 0x4000) and Driver 2 sea keep Driver 1. Cached per surface (plane, rotation, height).
    The vblank plane selector is off while it runs.
  - Checks 17.10. (var_slopes2_day = slopes3 recipe + current defaults; car centre vs Driver 2's level x 1.32 + 164):
    slope_ref mean 6 / max 47 (drive), slope_float 6 / 61, 223147 4 / 67, diag_embank 21 (flat offset), quay 3,
    riverbridge 22 (0 / 1 max tilt 4-15 deg). FPS fps_drop_2 0.4939 / 0.4933 vs 0.4907 / 0.4911 (the first version cost
    3-5 %: per-call guest writes; fixed by the cache, the street skip and direct RAM reads).
  - Open for the user's judgment: at the foot of 45-55 deg banks (diag_ramp spawn, c28_bank_w) Driver 1's car physics
    rolls the car over on the exact slope (the earlier approximated planes were gentler). shore_bank (C28 bank stored
    under the water line, converted to water) keeps Driver 1's water by design.
  - Switches: CHI_D2_SURF=1 (package), CHI_D2SF_MAXTILT (contact normal tilt cap, default 30), CHI_D2SF_DEBUG,
    CHI_D2SF_STAGE (profiling), CHI_D2SF_GSIGN (test).

## Resolved (cause → fix)

- C277 (#88) Pro Miami deck level crashed at an area switch (RAM 0x8009429C.. overwritten by the vertex loop) → rebuilding /
  appending an area's model block shifts model offsets past spool +0xA000, where a Driver 1 switch stages the next
  area's texture pages while the old models are still drawn (C33 family; no redirect outside the D2 cities). RULE /
  ruled out: never rebuild or move a Driver 1 area model block (any size, any subdivision flag); add geometry as
  RESIDENT models and rename the old copies' ids in the block (c277_decks.py --resident).
- C277 (#88) civilians could be created on a deck → CreateCar 0x8001AF2C calls MapHeight with an unset y (stack
  garbage) → exe c277 v2 skips the deck query for that caller (ra 0x8001AFF4).
- RIO-5 (#88) Rio night pale facades → Driver 1's area-page callback skips re-uploading a resident page (per-area
  page contents) → exe c295p + CHI_C295P. CHI-005 (#88) fixed-bridge piers ghosted → converter CHI_CHI005_PIERS.
- C25 kernel zeroed + freeze at the north map edge → the engine loads a 2 × 2
  window of regions and, in the top region row, asks for the row above the map.
  LA's SPOOLINFO has a ring of empty regions (265 of 324 entries 0xFFFF); Chicago
  filled all 342 of the engine's 350-entry table, so above-map indices ≥ 350
  (column 8 on) read past the table into the spool records → garbage offset →
  CD read into address 0. Fix: an empty ring: `CHI_WORLD=480x630` (16 × 21
  regions = 336; `worldscale.py`; D1 coordinates unchanged, only the grid).
  Verified 2026-10-11 15:1x on build-test (retail BIOS): alive, kernel intact,
  all-spot captures clean. Not the default yet (resume: soaks, flip, combined run).
  Side findings: build-test had no `bios.cfg` → its copies ran OpenBIOS; and
  `dt.kernel_ok` reads "kernel BAD" from the menu on under OpenBIOS (false
  positive). A 5-parallel `dt.py spots` run can spawn with area 0 (loading race)
  and then report wrong models: rerun sequentially before believing it.
- C16 car lifted onto the bridge when driving under it (sunken freeway) → D2
  trenches lie 1352 below street level (y 1352 down); where a street bridges them
  the cell has levels 0 and 1352 and "nearest street level" chose the bridge, so
  the car was snapped up 1264 and wrecked (drivetest baseline). Fix: `trench_rule`
  (lower level wins + wall-top cells, 2026-10-11): 619 sunken cells, 113 under a
  bridging road (8 crossings: trench cols 429-434 at rows 552-554, 716-718, 826-830;
  cols 661-664 at 734-735, 770-772, 826-830, 876-877; E-W trench rows 506-510 at
  cols 405-408), ~2900 wall-top cells. Driving under the bridges works (user,
  02:09). The street over the bridge (and every other two-level cell: decks over
  streets, wall tops, lanes beside ramps) → ROADSURF planes (`surface_planes`:
  every level of the cell and its 4 neighbours ≥ 300 apart, lowest first, info = 1,
  ~14.5k cells, 320 surfaces) + `driver_chicago.c` moving the plane nearest the
  player's height first each vblank (see Engine patches). Verified 2026-10-11 13:10
  on build-test: under and over the bridge at full speed, soaks clean.
- Crashes in some streets → stale models: Driver 1 only switches areas in
  border regions → switch entries everywhere + visibility-based area sets.
- Frozen picture (music on) → placeholder (size-0) models drawn while loading →
  redirect to the empty model.
- Picture freeze + music stop, kernel overwritten → empty model had 0 polygons,
  tile loop decrements first → 1 zero polygon.
- C33 freeze at an area switch (hang 193318, 9 → 1): I_MASK and timer-1 mode both
  0x071A → vblank masked, VSync waits forever (heartbeat: raise count runs, deliver
  stops). The kernel TCB (0x0E200) keeps the last exception's registers: vertex loop
  0x80030A44, count 0x4F8D, GTE stores past the scratchpad into the I/O area = a
  model read from texel data. The switch queues the new area's texture pages staged
  at spool buffer + 0xA000 (block 20, `ori a1,0xa000` 0x80033B2C, request queue
  0x800A7BA4: 7 × 17 blocks type 1, then models type 3); the old area's models
  (area 9: 36 blocks) sit there and the first sector lands ~13 ms after the
  request, often before the vblank hook's redirect → function-entry hook at
  0x80033B10 redirects the spool entries before any request (see Runtime changes).
  12 Chicago areas have > 20 model blocks (LA too, max 49).
- Play Again crash / scrambled textures → spool reset left the CD reader
  running → reset fixes (+ loading flag, else deadlock).
- Wrong models (DIESEL street, fragments) → second area switch during a load →
  switch waits for the load.
- Invisible buildings / holes / noise → page loader writes npal/4+1 CLUT rows;
  32 palettes zeroed the next slot's first 4 → max 31.
- Fatal "GP0 unknown command" → primitive buffer overflow by ground tiles →
  tile guard; tile list unbounded → cap 640.
- Curves/junctions black → DETAIL_* LOD textures missing from areas → LOD
  targets inherit areas. Trees as black quads → sprites kept as is.
- Distance tile textures wrong → SUBDIVISION UVs remapped. Tall objects
  vanishing → bounding spheres fitted. LA plane in a street → hidden.

## Open issues

- **Teleport-only fatals (C34 family, parked 2026-10-12):** teleporting the car into a new
  area while loads are in flight gives varying fatals (kernel at 0x0..0x200 overwritten →
  dispatch 0xB0; a smashed $ra 0x4E709A99, halt EPC 0x80079CA0), consistent with a spool
  read streaming to a stale queue slot's destination. Natural spawns/drives: none seen.
  Possible guard for later: the plugin, while no read is in flight, clears spool queue
  entries (0x800A7BA4, 16 B) whose destination lies outside the known spool buffers
  (the exe's chain end 0x80034CF8.. has no spare words for a bounds check).
- **Missing ground** at some spots (park: a band directly under/around the car,
  i.e. the near tile range 0x800287A4; freeway: all ground under the overpass).
  Gaps now show the clear colour (driver_chicago.c clears both DRAWENVs to dark
  water blue while a level runs; D1 never clears the frame). Not water (nearest
  river object 43k away), not flag 0x20 single-quad path, not PVS (pvs_full),
  tiles are listed (draw stamps) and all objects are in memory. Ruled out: tile LOD thresholds, SUBDIVISION data and
  UVs, sprite shadows, big-tile cell listing (CHI_BIG_TILE 1500), near-range
  NCLIP (tile_nocull), palettes/transparency, primitive limits, palettes of the band's primitives.
  Park details: the hole is where single-polygon grass tiles (#76, 0x0421 /
  flags2 0x4000, 1378 wide, y -22) have their centre within 2000 of the camera
  (near range). Their SUBDIVISION grids match their polygons. Unlike Driver 1's
  own single-polygon tiles (vertex pointer = polygon block, size 2120 / sphere
  1060), they carry real vertex arrays. fn tracing (fn_filter/fn_entry_dump)
  records only part of the calls; GPU dump "pc" = running code, not the emitter.
- Far water as separate squares → shrinking corner-less tiles + tile list cap →
  real corner vertices, one tile per cell, far planes (2026-10-11).
- Pink water near a sinking car → missing "SEA" texture → renamed (2026-10-11).
- Water inside building blocks / smear beside bridges → D2 "no surface" read
  as sea → D2 overhead map classification, water y 300 (2026-10-11).
- Black/missing buildings at some starts → start inside the 5-cell band kept
  area -1 → own-area rule also for -1 (area switch rewrite).
- Fixed 2026-10-10: cars falling through streets = primitive overflow into the
  road map tables (peak 0x235A4 > 0x1E000), now object guard + lower tile cap.
  Verify drowning (car driving into the river) again with intact road tables.
- Rare stall (1/19 soaks, overpass_s near the south edge): CPU stuck in the BIOS
  file-read device call 0xBFC128A8 in exception context, CD IRQ pending
  (starvation watchdog). Before it: libcd 0x80079B1C/0x80079CAC.
- Overpasses stretch close to the camera (no near-plane clipping in D1).
- Texture downscaling in dense areas (~600 halvings now; near-aware).
- Sky box seams (LA sky over Chicago); loading bar stops halfway (sized for LA).
- Minimap still LA; damaged wheel textures; LA with engine patches but without
  chicago-la hangs while loading (0x80035524, older).
- Stage B (roads/traffic/cops), D2 cars and music, 5th city.
- Two-level cells (C16/C17), remaining limits of the plugin selection: it follows
  the player only; traffic and cops (Stage B) will need per-car selection or a
  real engine loop (no spare exe words; see Engine patches). Data-only history:
  plain drop (`CHI_RAMP_STEP=0`, the user's car fell through the deck and
  flipped), stepped ramps (200: car inside the geometry over 6 cells, "worse"),
  a blocked crossing (barrier objects, not built). C17 ramps now get sloped
  ROADSURF planes (`cell_slopes`: D2 heights 300 off the centre, per-axis planar
  test) and decks are no longer flattened; smoothness at `rampsink` and the
  launch at the top of the trench exit ramps (full speed: the car jumps and may
  land on its roof, drive test 03:06) are for the user's test.
- Trench ends: the col 661-664 freeway runs into river tunnels (rows 733 and
  787 read sea, the surface has no planes in D2 tunnels) and under a street at
  row 878 (reads grass): the car is lifted/wrecked at those portals (C20).
  `trench_ends` (2026-10-12): covered stretches <= TUNNEL_GAP filled at trench
  depth; street gaps <= BRIDGE_GAP (2) between trench cells at the same depth =
  bridge (D2 samples only the bridge; the trench runs under, the street stays a
  plane); remaining dead ends rise over END_RAMP cells, only where the trench is
  <= END_RAMP wide across the end (without it 1898 of 2932 ramp cells were side
  ramps along beaches and wide sunken areas) and no trench cell at that depth
  lies within 3 cells ahead (+-2 beside the end's width): a bend is no end
  (wallstop1: a false ramp in the curving trench flipped the car); 346 ramp
  cells remain, the C20 freeway ends included; holes beside the trench filled at
  depth except void cells (drowning boundary). A ramp cell keeps its own street
  plane even inside the widened sep. Review 2026-10-12 (user /code-review): #2
  was wrong (inside cells have no D2 level, so there is no street to lose).
- C17 decks/ramps: ramps climb in 135–300 steps (one height per cell; smooth
  slopes need ROADSURF shapes), and the deck flattening drops the car halfway up
  (Live test, spot `rampsink`). Mirror of C16: a deck over a street can keep its
  height only if the street car is lifted, or drop the deck car at each crossing.

## #373 C871B=2 rework after the laptop S0j regression (Infrastructure #360, 15.12.; devtest/infra373/c871b: s0rows.py / s0guard.py / s0sec.py (S0 summaries), s0model.py (host model fit), guardunit.c 'model', s0sim.py, unit_e.py -> out_e.txt, sim_f.txt, patch_e.py, pre_e/ (backup), i871e.py, go_e.sh)
- **Cause (S0j ac_0915 vs S0h ac_2314, same laptop + settings, read only):** S0j chase rows have 13 C189 cuts ('emulation 78-94 % at CPU
  275-375 % (host idle 0-2 %, thread busy 97-116 %) ... retry after 60 s'), 53 C310 climbs, 1 keep; S0h has 0 cuts, 125 climbs, 88 keeps.
  With CHI_C871B=1 a C310 climb needs a measured 3-s average >= 97 % and a keep >= 95 %, so seconds at 87-94 % fell to the C189 miss
  cut (C209 target cur x (a3-3) %), the speed was stored as failing (fail=275..375, explore=0) and climbs stop one step below it for the
  60-s back-off: e.g. row 4 275 -> 225, then 250 % with ~100 % late frames for 50 s (16-20 fps). Not only the 15.12. climb limit:
  rule (1) / (2) of C871B=1 (#357, probe 79) did it.
- **Why the emulation % misleads here:** the laptop's c310 pace csv per game frame (rows = seed-200 chases, frame n = same scene in both
  runs) fit a model 'vblank = max(16.68 ms, O + w x guest speed used)' with O ~ 8-12 ms of host work per vblank (Vulkan 4x + FXAA) and w
  ~ 0.02-0.03 ms per %. A higher ceiling gives 2 vblanks per game frame instead of 3-4, so MORE game frames per second although the
  vblanks (emulation %) slow to 80-92 %: S0h row 4 at 475 %: 24-26 game frames/s at 78-87 % emulation; S0j at 250 %: 16-20 at 100 %.
  Driver 1's game time runs per game frame, so with C871B=1 the game itself (cars, timers) ran slower (20 fps = 68 % game speed), only
  the vblank-timed parts (sound) stayed real time.
- **Rework CHI_C871B=2 (driver_gameplay.c, landed 15.12.; =0 / =1 unchanged: unit 20000 random s x 2 seeds x 4 configs identical):**
  probe 78's rules (C310 climb on late frames at any emulation %, keep when frames are on time) + an emulation floor 80 %
  (CHI_C871B_FLOOR): each C310 climb gets a verdict after 1 s (that second >= 97 %: the next climb may follow at once) or 3 measured s;
  below the floor it goes back one step and that speed counts as failing (C189 back-off, C310 climbs stop below it); a keep below the
  floor is a miss cut toward the floor (cur x a3 / 80); late frames with a blocked climb above the floor hold (no cut). A frame-count
  test ('fewer game frames than before the climb') exists as test knob CHI_C871B_DROP (default 100 = off): on the laptop traces the
  chase scene changes the frame cost by 30-40 % within seconds, so 3-s frame counts reverted good climbs (-0.5..-3 fps in the model).
- **Model replay (real guard code, 8 rows, 2 laps, measured lap; 2 parameter sets O 8 / w 0.03 and O 12 / w 0.022):** fps probe 78 /
  probe 80 / rework: Havana 1 27.5 / 25.4 / 27.5, 2 26.2 / 22.9 / 26.1, Vegas 4 26.3 / 23.6 / 26.2, Havana 5 27.0 / 24.4 / 27.0, Vegas 6
  24.9 / 20.5 / 24.5, Havana 7 25.5 / 22.0 / 25.1, Havana 10 27.1 / 25.3 / 26.9 (set 2: probe 80 18-24, rework within 0.2 fps of probe 78
  in 7 of 8 rows); late frames 2-24 / 351-1182 / 17-130; emulation 83-92 / 97-98 / 85-92 %; ceilings 575-690 / 350 / 470-540. From the
  level start the rework is 0.3-1.3 fps behind probe 78 (3-s verdicts below 97 %). The model reproduces the measured direction (S0j
  -2..-7 fps) but not every absolute value (fit error ~1-3 fps per row).
- **Unit (out_e.txt, FAILS 0):** runaway 70 % / 75 % emulation + 30 % late: probe 78 1000 %, rework max 325; frames on time at 70 %:
  probe 78 keeps, rework cuts toward the floor; at 85 %: keeps like probe 78; hitches / repeated hitches: no cut; host model H 200 N 400:
  probe 78 450 % at 44 %, probe 80 175-225 at 99 %, rework 250-275 at 80 %; laptop-like H 380 N 450: 500 at 76 % / 400 at 95 % / 450 at
  84 %; strong / middle / just-enough PCs reach the need in 4 / 4 / 12 s (probe 78 4 / 4 / 10, probe 80 4 / 4 / 14).
- **In game (build84 = live tree exe d6ee6a5d, probe-80 env + CHI_C871B=2, CHI_C310_SLOW=300, Chicago 120 s, hidden + silent):** i871e
  4/4: 2 climbs 100 -> 125 at 85-86 %, both judged after 3 s at 70-71 % emulation and taken back to 100 % (floor), no misses, alive.
- **Open for Strategy / user:** the floor value (80 % = sound at 80 % speed in the heaviest chase seconds, game speed ~85-90 %) is a
  trade-off; probe 78 had no floor (77-87 % seconds), C871B=1 had 95-97 %.

## #373 probe 80 assembly (Infrastructure #360 for Strategy, 15.12.; devtest/infra373: tools/gen_entry80.py + sheet80.py, p80/ (list80.txt, go80.sh, pack2.sh, walk80.py = launcher check, pur_m1.txt), env373.py I373_P=80)
- **Exe:** build83 = build77's file list + live-tree exe d3de4f1b3e76ad299c1f07209312374c (#358 guest code: generated / disc / seeds / c809var /
  CMakeLists == #358; host code + psxrecomp + recomp-ui from the live tree incl. C876 r2, C873 r2b, C869 r2 + beta guard, C579, C880 launcher /
  runtime, C881, C871B; thin LTO, -DPSX_C809_PGXP_INLINE=1 -DPSX_C348_CYCSPLIT=1). The package is built from the same tree by every run.
- **Entry:** devtest/infra373/probe80_entry.json 'd2 cities 80' = probe 79's + run_env CHI_C579 / CHI_C880 (C876 / C869 / C873 / C871B stay 1;
  no CHI_C875_SOLO, no test aids); env unchanged (CHI_C868_PICS / C869_PAL / C873_PKG, Vegas var_i370_c874b).
- **Gates (build83 + entry env, port 4466, hidden + silent):** c190 x5 exact (CHI_C634=1; 0 differ); c306_card 2/2; c204_onfoot 8/8;
  undercover_interview 3/3; c213_menu 45/47 (the 2 stale expectations, as probe 79); c627_cheats C876=1 order 24/24, pairs 30/30; c876_real
  Chicago 8/8; c873_glide Chicago 16 glides dot inside on every frame + start at point 4 'Prairie Avenue' 8 units away, heading exact; i370_paint
  Miami car paint Down x2 1/1 (picture = in game); launcher (old state Pro OFF): grey 'On' + 'Always on', after PLAY only chicago-slot
  false -> true (12 of 13 entries unchanged), log 'C880 ... switched on'; Miami Pursuit chase 13 with Extra draw 1201 frames: c579 trace
  vs the original exe (#370 van_m1) IDENTICAL over 1227 common frames.
- **c876_real Miami 6/8 twice (not a probe-80 change):** after landing, the drive goes into the next region, the car sinks and C683 calls it
  stuck -> Driver 1's game over (f872 / f874); the 'restart: normal street' check then fails. #371's accepted run on build371v logged the
  same 'C683 f827 wrecked: stuck 1 -> game over' but read the exit word before it was set. Open question for Strategy / #371.
- Sheet out/sheet80.png (viewed).

## #373 C881 code-review fixes of the probe-79 code (Infrastructure #360, 14.12.; devtest/infra373/c881: patch881.py, pre/ (backups), unit/ (rununit.py, guardunit.c, cheatunit.c = the REAL code cut out of the live files, old and new), i881_exit.py, list881.txt; results out/c881_unit.txt)
- All 8 findings were right in the code. Switches unchanged (CHI_C872, CHI_C871B, CHI_C447_HITCH; the cheat mask / page are plain fixes).
- **1 / 2 c872_hostio.c:** atexit drain (c872_drain, <= C872_EXIT_MS 3 s) + the summary line; c872_take_tmp at start: a whole .tmp
  NEWER than the main file is swapped in, or read while the old file is still held (torn / empty / older .tmp = ignored, deleted);
  each failed write one log line (first 10). Also found by the unit: while a swap was stuck, a NEWER text stayed in memory only (the
  .tmp kept the older one) -> a stuck swap now gives way to the newer text.
- **3 C632:** the writer removes the old oc_host_<PC name>.txt (+ .tmp) after the new file is really written (c872_remove_after), also
  one that an earlier C872 session left behind; held by another program = kept, next write tries again. No PC name in the log.
- **4 C871B:** 95-96 % with late frames and a blocked climb (cap + 25 >= failing speed) went to the miss cut and ratcheted 300 -> 125 %
  in 30 s; now 'C871B hold' (only < 95 % cuts). **5 C447:** C310's climb / keep conditions are one function each (c310_climbs /
  c310_keeps), also asked by the hitch rule: with C871B it no longer hands over a hitch that would end in the cut (300 -> 100 % before).
  20000 random seconds with C871B off: ceiling trace identical to the old code (plain, C447_HITCH, C310 off).
- **6 ch_exclusive:** 64-bit mask (C_GTA = 32, NODR 33, FAULT 34). On x86 the old shift happened to wrap to the same bit on both sides,
  so nobody saw a fault. **7 C641 layout:** 9 cheats on page 5 only with CHI_C662=0 + MIRROR, CHAOS, DENSE, BUSES, NO DROWNING and
  FAULTS all on; now max 8 per page, the 9th goes to page 2. 524288 switch sets: every cheat exactly once in both layouts. (WIDE /
  GTA VIEW / MEGA have no row in the C641 layout, as before.)
- **Seen, NOT changed (C871B):** after each C310 climb the 3-s average restarts and reads 100 %, so the 'climb only at >= 97 %' limit is
  skipped while frames stay late: unit, 70 % emulation + 30 % late frames from 300 %: the ceiling ran to 1000 %.
- **9 laptop stall 20261214-184653-v2540:** not C872 and no host stall: heartbeat fatal 'GPU GP0 unknown command 0xF1 (word 0xF13D0007)'
  at vblank 2540, Chicago. A fatal halt with the debug server on (dev mode) stops the emulation thread in a serve loop, so the 3-s
  watchdog calls it 'host stall'. The session (log 184619) has none of Driver 1 Pro's menu lines (C213 / C857 / C869 / C873), the one before
  (183110) has them, the next one's state.toml (18:48:28) has chicago-slot = false -> the crash with Driver 1 Pro off (no fix wanted,
  C880 makes it unreachable).
- **Proof:** units above; build81 (6906e0da, probe-79 env): c190 x5 exact (CHI_C634=1); c627_cheats (+ C876=1 rows, shared test edit)
  C662 order 24/24 (NO DROWNING, RETURN TO FAULTS on page 4), pairs 30/30 (WIDE / GTA VIEW both ways), C641 full layout 22/22 (RETURN TO
  FAULTS row 8 of page 2, toggles only 33CC=8000); real exe with its oc_host file held: exit 0.3 s, text left in the .tmp, failure +
  summary logged; next start 'newer text taken from its .tmp', 1 background write, .tmp gone (i881_exit NEXT=1 shows 1/2: the test read
  game.log before the runner wrote it; the lines are in the run's game.log 20261215-004008).
- **C871B climb limit (Strategy go 15.12., same switch CHI_C871B, inert off; devtest/infra373/c871b: patch.py, pre/, guardunit.c +
  mkslice.py + unit.py (real code cut out, old vs new), out.txt, i871_run.py, pack.sh / go.sh):** the C310 climb/keep branches reset the
  3-s window (nr = 0), and a3 then counts as 100, so the 97 % rule passed on every 3rd second after a climb. Now `c310_climbs(a3,
  measured)`: with C871B on a climb needs a REAL 3-s average (nr >= 3) of >= 97 % and must stay below a failed speed (cap + 25 <
  s_c189_fail); the C447 hitch rule calls it with measured = 1. Unit (old -> new): 70 % emulation + 30 % late 300 -> 1000 % vs max 300,
  cut to 100; 94 % + late -> 1000 vs max 325 then cut; 95-96 % + late -> 1000 vs held 325; 96 % on time 300 = 300; single hitch equal
  (with late frames around it 425 vs 350); repeated hitches + late -> 1000 vs 300; steady 100 % equal; 100 % + 30 % late still climbs
  (800 in 60 s vs 1000, +25 per 3 s). Good-PC time to its needed ceiling (host model): strong / heavier / middle PCs 4/4, 1/1, 4/4 s,
  'just enough' 10 vs 14 s; a too-slow PC old 175-450 at 78 % emulation, new 175-225 at 99 %. C871B off: 20000 random s x 2 seeds x
  {default, C447_HITCH, C310_OC=0, C209=0} identical traces. In game build82 (ec290629, probe-79 env): i871_run (CHI_C310_SLOW=250)
  4/4: 2 C310 climbs, both at >= 97 % (100, 99), 71 s apart; c190 x5 exact (965 / 988 / 384 / 281 / 1009 frames).

## #373 probe 79 assembly (Infrastructure #360 for Strategy, 14.12.; devtest/infra373: tools/gen_entry79.py + sheet79.py (+ mkgen.py / mkbuild.sh / assemble.py as for 78), env373.py I373_P=79, list79*.txt, tests79/ (frozen copies of #367 i369_colour, #372 c873_card, #370 i370_water, #371 c870_shine / c876_faults, #369 c877_chase (probe-79 env), c213_menu (probe-entry env, I373_P)))
- **Exe:** build79 = build77's file list + live-tree exe 336041f5f51bf1d214d39670ed519b1e (#358 guest code: generated / disc / seeds / c809var /
  CMakeLists == #358; host code + psxrecomp from the live tree incl. C867 / C869 / C870 / C871B / C872 / C873 / C875 / C876 / C877; thin LTO,
  -DPSX_C809_PGXP_INLINE=1 -DPSX_C348_CYCSPLIT=1). vs build77 only Driver_Recompiled.exe + game.toml (NO_LOOSE_EXE) differ.
- **Entry:** devtest/infra373/probe79_entry.json 'd2 cities 79' = probe 78's + run_env CHI_C867 / C869 / C870 / C872 / C873 / C875 / C876 / C877 /
  C871B, env + CHI_C868_PICS / C869_PAL / C873_PKG, Vegas story levels var_i370_c874b (XD pair by name). No test aids (_SOLO / _FORCE / _CHECK / _LOG).
- **Gates (build79 + entry env, package built by the runner):** c190 x5 exact (CHI_C634=1), c306_card 2/2, c204_onfoot 8/8, undercover_interview
  3/3; smoke: i369_colour 2/2, c873_card Chicago / Havana / arena 1 3/3 each, i370_water Vegas Lakes shore NO DROWNING 3/3, c870_shine Torino
  Havana 3/3, c876_faults Chicago 10/10, c877_chase 2 of 3 (one 402 < 500 units drive-off after entering, one lost the pursuit before the
  on-foot step; the entry itself never refused). c213_menu 45/47 on build79 AND on build78 + probe-78 env (control): 'Chicago cars top =
  1970 Buick GSX' (now '1972 Oldsmobile 442') and 'Desert own group' = stale test expectations, pre-existing. The runner's c213_menu
  defaults (packs polish_carpacks_9, gone) no longer build a package: use the tests79 copy (probe entry env). Sheet out/sheet79.png.

## #373 C878 High-Scores card save 'Accept returns to the name grid' (Infrastructure #360, 13.12.; devtest/infra373/c878)
- **Not a regression, harness only.** c306_card hs failed on probes 74..78 (also LLE BIOS, PSX_C840_GATE dropped, C872 on/off);
  the save itself works. MCARD's name grid 0x800EB728 ignores X on Accept until >= 1 character was typed (retail rule, branch
  0x800EBD0C, see #282 C757). The old SAVE seq 'cross wait3 left cross wait4 accept cross' only passed (14.11.) while its
  wall-clock 'left cross' typed a character on the grid; on 7x builds the grid shows the untouched 'DRIVER (SCORES) -' and the
  'accept' poke (0x801FFD0C/14/5C) does not move the live cursor, the X types instead.
- Proof (build78, i878_save.py): cursor on Accept (screen: Accept red), X 17 times over 62 s, no typed char -> no card write
  (run 20261213-223524); one typed char first -> block 1 'BASLUS-00842@..' in memory and in the file at the first poll.
- Fix (test only): c306_card hs_accept = X once (types a char), DOWN/RIGHT to Accept, X until the in-memory card directory
  gains a block (<= 6). 0x801FFD14 (selected char) is a reused stack word, reads toggle 21/58 for long stretches: the
  loop works by retrying, not by the reading. 2/2 PASS on build78 + i878_reload.py (KEEPCARDS: card file == runtime card
  md5 dd077152, Load High Scores screen lists 'DRIVER (SCORES) -!!'). Old flow: SAVESEQ=... still accepted.
- Player impact: none new (retail needs a typed char; D1 PS1 behaves the same). C757 covers the in-level overwrite case.

## #373 C872 window 'Not Responding' (Infrastructure #360 for Strategy, 13.12.; devtest/infra373/c872: hangwatch.py, oplock.py, prep872.py, run872.py, tests/i872_hang.py)
- User probe 78 (OneDrive Desktop folder, Vulkan): window sometimes 'Not Responding' while the game runs on. Static: the window thread IS the
  emulation thread; it pumps the Win32 queue once per guest vblank (main.cpp sdl_vblank_present_body SDL_PollEvent; gpu_render.c wk_spin_until
  also peeks sent messages while waiting for the C225 worker). Slow emulation alone cannot hang it (36+ pumps/s at 60 %): only a single host
  call that blocks the emulation thread >= 5 s can.
- Harness: hangwatch.py = external WM_NULL ping latency (50 ms) + IsHungAppWindow runs + window-thread RIP/stack samples during stalls (DbgHelp
  exports; the exe has no PDB). oplock.py = a sync-client-like holder: read handle + RWH oplock, the break acknowledged only after HOLD s (a
  busy OneDrive). Copy c872copy = build-dev (= probe 78) + the user's probe Mods state / settings (pad unbound), probe 78 run_env.
- Results (Chicago ride, hidden Vulkan window): base max pump gap 27 ms; CPU contention (game + 4 busy procs pinned to 2 cores) 45 ms; window
  1x1 (minimise / zero extent) 16 ms; oplock on oc_host / heartbeat / cards without a game rewrite 30 ms. Forced speed-guard saves
  (CHI_C310_SLOW=400 CHI_C310_OC=0) with the oplock held 10 s: the window thread sits 10.0 s in ntdll!NtOpenFile (c189_save C461
  remove(oc_host)) twice, IsHungAppWindow true 5.1 s each = the user's symptom. CHI_C872=1, same breaks (2 x 10 s): max pump gap 0.11 s, no
  hung, oc_host still updated by the writer.
- Fix CHI_C872 (runtime, default OFF; chicago/c872/c872_hostio.c, included from driver_personal.c; c189_save in driver_gameplay.c): the
  oc_host rewrite goes to one background writer thread (latest content per path, .tmp + MoveFileEx REPLACE, retries 30 s). Host-only (M8).
- Same class, not changed: memcard_flush rewrites the whole 128 KB card file on the emulation thread after EVERY sector write (sio.c
  MC_WRITE_CHK) = a save in a OneDrive folder can hang the window the same way (runtime-side follow-up); dev snapshots write ~7 MB + PNG on the
  emulation thread. The dev heartbeat (freeze_heartbeat.c, own thread) replaces psx_freeze_heartbeat.json 10x per second with WRITE_THROUGH in
  the game folder = constant OneDrive sync work (dev copies only).
- Open: one 5.8 s stall with the window thread inside win32u!NtUserPeekMessage (kernel, no user callback) in a fix-on run without any file
  break = the probe-50 note (starvation_ring.c C412: ~5 s inside NtUserPeekMessage); cause outside the file path (win32k / another process),
- Follow-ups (Strategy 13.12., same switch CHI_C872, runtime, default OFF; backups devtest/infra373/c872/pre):
  - memcard.c: memcard_flush (sio.c MC_WRITE_CHK, every sector) only copies the card image into a per-card slot (latest wins =
    ordered + coalesced); one writer thread writes <card>.tmp (FlushFileBuffers) and MoveFileEx REPLACE | WRITE_THROUGH; a failed
    swap keeps the image queued (retries, never dropped). memcard_flush_all (atexit + shutdown) and rebind_dir / rebind_paths /
    reload_bound drain first (30 s, then a direct write; a complete .tmp left behind is taken at the next load). Exit can take up
    to the drain time while a sync client holds the card.
  - freeze_heartbeat.c: ring + wedge detection + automatic dump still every 100 ms; psx_freeze_heartbeat.json replaced at most
    1x/s and not while frame + cycles stand still (again every 10 s; always with a fatal reason). Measured 10 replacements / 10 s.
  - Proof: unit test devtest/infra373/c872/unit (cardunit.exe = live memcard.c; 6 x 16 sector writes + flush per sector, lock
    arrives after the card loaded): ON + oplock 10 s: memcard_flush <= 0.2 ms, card == expected image; ON + deny 12 s + exit
    right away: exit waits (12.8 s), card == expected; OFF + oplock 2 s: memcard_flush 2009 ms per write (window stall);
    OFF + deny + exit: card != expected = the old code LOSES the save. In game (i872_card, build_c872 exe 08ce225b): both cards
    held 10 s at the boot card writes -> pump max 15-29 ms (OFF control with 1 s holds: 1.0 s stall in NtCreateFile), file ==
    runtime card image after the holds and after a normal exit. c190 x5 exact with CHI_C634=1 + CHI_C872=1 PASS.
  - Not proven in game: a real High-Scores save. c306_card (and the closed-loop variant) reach the name grid, Accept (code 0x81)
    + cross returns to the grid, no card write, ALSO on build78 without C872 (c306 passed in November) = pre-existing.
  - Release kit: memcard.c is not in install/kit/overlay; freeze_heartbeat.c is (overlay copy not updated).
  not reproduced on demand.

## #373 probe 78 assembly (Infrastructure #360 for Strategy, 13.12.; devtest/infra373: tools/mkgen.py + mkbuild.sh + assemble.py + gen_entry.py + stage78.py + sheet78.py, run.sh / lane.sh / env373.py (draft entry env + run_env, port 4466, copy infra373a), list_gates.txt, tests/ (frozen copies of #360 / #361 / #367 / #368 / #370 / #371 / #372 tests), s0h/ (S0h laptop package tools), out/)
- **Exe:** build78 = build77's file list + live-tree exe 5e1ac2503b52ceab2c1f2890fd90ad06 (gen = #358 / #364 recipe: infra358 guest code, generated / disc / seeds
  unchanged since 28.11., host code + psxrecomp from the live tree incl. C840 / C852 / C857-C863 / C851 / C859; thin LTO, -DPSX_C809_PGXP_INLINE=1
  -DPSX_C348_CYCSPLIT=1). vs build77 only Driver_Recompiled.exe + game.toml (NO_LOOSE_EXE) differ.
- **Entry:** devtest/infra373/probe78_entry.json 'd2 cities 78' = 77b's - CHI_C849 + run_env CHI_C359 / C850 / C858 / C851 / C862 / C863 / C857 /
  C860 / C859 / C861 / PSX_C852 / PSX_C840_GATE (CHI_353_MP, CHI_C656 kept), env + CHI_C851_PKG / CHI_C857_PICS, MP levels var_p78mp2, Vegas story
  var_i370_c864 (XD pair by name). probes.py verify (temp file): only the known MP-key false positive.
- **Gates (build78 + entry env, package built by the runner):** c190 x5 exact (Chicago 945 / Havana 985 / Las Vegas 378 / Rio 282 / Miami 1005);
  carousel Miami + all groups to Havana 9/9; MP arena Cabrini Green 6/6; c627_cheats C861 order 24/24; rewind x3 MIRROR 7/7; Rio cop car in NY 2/2;
  Rio cop radio 7 key-ons all the right Driver 2 phrases (fp368); C851_PKG: package holds assets/cars/c851_siren.bin, game log 'C851 siren / lamp data
  loaded (21120 bytes)' without CHI_C851_FILE, player siren WAV = lump 68 (Vegas ambulance) NCC 0.90 / 0.89 (= #361). User Vegas grass spot (night,
  -35851,74366): dry, no countdown. Sheet devtest/infra373/out/sheet78.png.
- **Vegas real water:** the Lakes oval (AUTO shore -39750,295663, water cells): the car drops onto the lake floor ~1100 below the drawn water plane
  (sea -40, car y -1142) and drives there, cheat ON and OFF alike (no countdown either way) = no drowning water there in our Vegas level; not C861.
- **S0h:** devtest/infra373/s0h (s0h_publish.py, s0h_measure.ps1, s0h_watch.ps1; = S0g without plain-exe rows): rows Havana full / C840 off /
  C781 off / Vegas full / Havana / Vegas C840 off / Havana C840 off / Chicago / Chicago C840 off / Havana. Checked on this PC from a private probe root
  (rows 1-2 + row 4 run, 10 s rows); publish: python devtest/infra373/s0h/s0h_publish.py once 'd2 cities 78' is on the Desktop.

## #371 C862 cars inside-out after a rewind with MIRROR on (Infrastructure #371, 12.12.; user probe 'd2 cities 77b' snap 20261212-152611-v154811 (copy devtest/infra371/snap); devtest/infra371: run.sh / env371.py / pre.py / lane.sh (probe-77b env, port 4462, copy infra371a, hidden + silent, one game slot), tests/c862_rewind.py, tools/ (c862_edit.py = the shared edit, mkgen.py + mkbuild.sh + assemble.py = private build, plancmp.py, sheet.py, wl.py, docs.py), gen/ (infra364 gen copy + live-tree junctions), build371/ (exe d6436b5d = 77b + C862), out/)
- **Snapshot:** MIRROR was on (0x8009D8F0 = 1, replay header bit 31; C642 input / map / director / C663 groups ours) but the C642
  cull group was half Driver 1's: NormalClip 0x8007B208, near tiles 0x80028A5C, DrawWheelObject 0x8003B8C8 ours, the two car-body
  drawers' words 0x8003E0E0 + 0x8003E378..84 back to the C66 plan form -> every car body (player + traffic; FUN_8003DF94 /
  FUN_8003E244) culled with the unmirrored NCLIP sign under a mirrored camera = drawn inside-out; wheels / world / shadows fine.
- **Cause:** after a rewind load psx_rewind do_load -> psx_frontend_on_savestate_loaded -> mod_runtime_on_savestate_loaded re-applies
  EVERY main_exe plan word over the restored RAM (C166 only stopped the dirty marking of unchanged bytes). C642's car-body words sit
  inside C66's plan words (exe_patches.py c66_patches: 0x8003E0E0 and the shifted quad block 0x8003E35C..A0), so those 5 words went
  back to the plan; c642_group (all-or-nothing: a group that is neither all Driver 1's nor all ours = 'another exe', left alone)
  then never repaired the mixed group -> inside-out for the rest of the session (until MIRROR is toggled). Mirror only: without
  MIRROR the cull words are the plan's anyway. Same for F-key state loads (savestate.c, same re-apply) - not changed here.
- **Other plan words changed at run time (same bug class, wider than MIRROR):** in Chicago 44 more plan words hold plugin values
  (tools/plancmp.py vs the copy's real package manifest, 3629 patches; Miami: none). The old re-apply reset them all, and the user's
  post-rewind RAM shows 43 of 44 still at the plan form (only OTCS 0x80093B5C re-written per frame): C751 near-piece test
  0x80027F08..28 (c335_coplight.c: host s_c751_mode stays 1, never re-writes = C751 lost after any rewind in a Driver 2 city), the
  code group 0x800281E4..0x80028250, C42M SPAWN table 0x800932C0..F8, LSZ car-light sizes 0x80093750..58, C42 civ verts pointers
  0x8008A6EC / 0x8008A72C (back to 0x800A0E20 - 300), MAPC / C565 hook 0x8008A528. Plausibly behind C616 ('rewind sometimes
  messes up'); with CHI_C862 they all stay as snapshotted.
- **Fix CHI_C862 (runtime, default OFF; psxrecomp psx_rewind.c + mod_runtime.cpp, exact inserts):** do_load sets s_c862_rewind_load
  around psx_frontend_on_savestate_loaded (accessor psx_rewind_in_load(), stub 0 in the no-snap build); with CHI_C862=1 and a
  REWIND load (ring state = this session, this plan; main_applied) the plan is re-applied per aligned 4-byte chunk ONLY where the
  restored RAM still holds the exe's expected bytes; already the plan's = nothing; anything else (a plugin's run-time code word) is
  kept = the snapshot exactly. Log 'psxrecomp: C862 rewind: plan words kept N (changed at run time), re-applied M' (first 8 loads).
  Off / F-key loads = the old full re-apply ('reapplied mod plan ... after savestate restore'). PS1 path (M8): host-only by nature
  (the rewind ring + the mod plan re-apply are host features; on PS1 the guest words simply stay as they are).
- **Runner c862_rewind (new):** MIRROR poked in the frontend, Take a Ride (CITY / NIGHT), drive, N real rewinds (debug cmd 'rewind'
  go -BACK) with driving between, shot + all 8 C642 cull words after each (DUMP=1 saves RAM 0x80010000..0x800A0000 per shot).
  Results (probe-77b env): 77b exe (no switch) Chicago night: rewind 1-3 cull NNNooooo, cars inside-out (= the user's snap);
  build371 switch OFF: identical NNNooooo x3 + 'reapplied mod plan' (= unchanged); ON: Chicago night 7/7 NNNNNNNN x3 (kept 49 =
  5 C642 + 44), Miami 7/7 (kept 5), Havana 7/7 (kept 49; traffic car right way out too); ON MIRROR=0 Chicago 6/6 cull Driver 1's x3
  (kept 44). Sheet devtest/infra371/out/sheet_c862.png (OFF before / rw1-3, ON before / rw1-3, Miami + Havana before / rw3).
- **Gates:** c190 x5 with CHI_C634=1 + CHI_C862=1 (build371, Extra draw, rewind on): 5/5 PASS bit-exact (Chicago 967, Havana 989, Vegas 382,
  Rio 279, Miami 1011 frames). Not run: F-key state loads (code path unchanged), Tanner on foot (c204 cull is host-side, follows MIRR).
- **Follow-up (Strategy 18:48, accepted + 2 asks):**
  - **F-key loads of THIS session's states (CHI_C862, same switch; tools/c862b_edit.py + c862c_edit.py):** with the switch on every
    state carries a raw section 0x15 = a 64-bit per-process nonce (QPC ^ pid ^ address), counted in the header's section_count
    (first try forgot the count: the loader stopped before the section -> full re-apply; fixed); a load sets s_c862_same_session
    when the nonce matches (psx_state_load_same_session()); mod_runtime takes the C862 path for a rewind OR a same-session load.
    States from older probes / other sessions / switch off = no or another nonce = the old full re-apply. Guard: when the restored
    RAM holds none of the plan words (a state from before the exe load) it falls back to the full re-apply. Older builds skip the
    unknown section. (The log line still says 'C862 rewind:' for both.)
  - **C616 retest (c862_words.py, MIRROR off, 3 rewinds, plugin words before vs after):** ON Chicago 10/10 and Havana 10/10, every
    plugin word (C751 near-piece test, C42M spawn, civ verts, code 0x800281E4.., MAPC) as before, C751 ours after each rewind;
    OFF Chicago: C751 back to the C344 / Driver 1 test after every rewind and never re-written (s_c751_mode stays 1). LSZ
    0x80093750.. turned out to be per-car light sizes re-written whenever a car is drawn (dynamic, not compared). Pictures in both
    look normal in daylight (sheet devtest/infra371/out/sheet_c616.png): the C751 loss shows only at camera-plane pieces.
  - **C862 + C863 (#372) together:** no fight - C862 stops the mix, C863 only acts on a mixed group. build371c (live tree incl.
    CHI_C863) with both on: Chicago night MIRROR on + toggles (restored MIRR 1 while live 0) 3 rewinds: cull 8 x ours each time,
    C863 never fired; Miami MIRROR off + toggles (restored 0 while live 1): 8 x Driver 1's each time; F-key same session (save,
    toggle, load) x2: 8 x ours, 'kept 49', no C863 heal; F-key cross-session (slot saved by the previous session's process, copied back into the fresh copy; after driving the same 20 s so C466 accepts the layout): LOADED + 'reapplied mod plan' (nonce differs = the old full re-apply, as wanted) -> 'C863 C642 cull: 5 mixed words healed to ours' -> 8 x ours (the runner's 'frame jumped' check failed only because both sessions stood at nearly the same frame, 614 -> 646). c190 x5 on build371c (C634 + C862): 5/5 bit-exact (968 / 988 / 387 / 283 / 1014 frames). Build devtest/infra371/build371c (exe ac25b589 = 77b + C862 steps 1-2b + live tree incl. CHI_C863). Sheet devtest/infra371/out/sheet_c616.png. Earlier build371b (nonce not counted)
    showed the fallback case: full re-apply -> C863 healed the cull group (5 words) but C751 stayed lost.
## #372 C863 / C865: the Rio police car as the player car in New York looks broken; chasers drawn wrong (Infrastructure #372, 12.12.; user probe 'd2 cities 77b' snaps 20261212-152829 (Rio police car, NY, night, NIGHTMARE) + 153523 (NY, d1_frisco_m08_x); devtest/infra372: snap/ + snap2/ (copies), tests/i372_car.py (Take a Ride CITY with a pack: POSE / FEL / POKES, words + models + COS row 0 + car-0 matrix, shots rear / side (look L2) / moving), tests/i372_chase.py (NIGHTMARE + INVINCIBILITY + felony, drive + wait shots, OWN=1 = own car, I372_VRAM=1 = VRAM + CLUT table + GPU frame dumps), tests/c190w.py, tools/ (cpk.py, bounds.py = pack sizes vs slots, whichpack.py / snapcar0.py / dent.py / wheels.py = snapshot checks, vramdiff*.py / clutcmp.py / frametex*.py, sheet.py, patch372.py = the landed hunks, mkgen.py / mkbuild.sh / assemble.py = private build gen/ + build372 (= build77b + exe 62edf306: live tree + C863)), run.sh / lane.sh / pre.py / env372.py (probe-77b env + run_env + CHI_C634=1, port 4461, copy infra372a, hidden + silent, slot.py), lists list_c190 / list_c865 / list_extra, out/ (sheets, lane.txt))
- **Cause (C863 + C865, one bug): a MIXED C642 MIRROR group.** Both NY snaps hold the 'cull' group (c642_mirror.c s_c642_cull) as NNNooooo with MIRROR off (0x8009D8F0 = 0): NormalClip 0x8007B208 = 0x00021023, near tiles 0x80028A5C = 0x1C40000C, DrawWheelObject 0x8003B8C8 = 0x18400003 in our mirrored form, the five car-body words Driver 1's. Snaps 151240 / 151354 earlier in the session: oooooooo; Chicago snap 152611 (MIRROR + rewind, #371's C862) is where it got mixed: a rewind load re-applies exe-plan words over RAM (#371). c642_group() only switches all-old <-> all-new and leaves a mixed group 'alone' (logged once) for the rest of the session -> inverted facing tests on wheels (DrawWheelObject), every NormalClip caller (20 model polygon handlers incl. the cars' LOD / chaser paths) and near tiles in every later level, whatever car is chosen.
- Repro: i372_car NY Rio police car + POKES of the three words (77b exe): side view without wheels (out/s863_ba.png row 1); clean words: right (row 3). The detached wheel / inside-out chaser bodies of the user's view come from the same inverted tests.
- Flares 'floating above the roof': Driver 1's light-bar flash at COPP (y -202 = the twin's modelled bar top -205 + 3); CHI_C851 (#361, default OFF) puts it on Driver 2's lamp (log 'C851 lamp of d2_rio_m00_x: x 9 y -165 z -1' = 1.11 x (1.32 x (cog + policeLight) + shift), REDRIVER2 cosmetic.c AddCopCarLight ~408-422, GameLevel 3: x = cog.vx, y = policeLight.vy + cog.vy, z = policeLight.vz + cog.vz; Rio m0 policeLight (-6,-75,-6), cog (0,-85,0)); out/s863_c851.png.
- **Fix CHI_C863 (default OFF, runtime, c642_mirror.c c863_heal):** when a group is neither all-old nor all-new but every word is one of the two, each word is written to the wanted state (want = MIRR for 'cull', fx for the others) and logged 'C863 C642 <group>: n mixed words healed to ours / Driver 1's'; a word that is neither (another exe) still stays alone. Complements CHI_C862 (#371: no mixed group after a rewind load) by healing any that is already there. M8: host-side today (c642_mirror.c is a host hook writing code words); PS1 path = the same check in the guest vblank hook that toggles the words.
- C865 memory bounds (tools/bounds.py over the 174 packs of the 77b package): model block need max 15392 B (d2_rio_m10_x) vs slot 32768; page max 29827 B (d2_havana_m02_x PGB) vs 40960 (pack_tex_entry refuses more); MCLN / MDMG nverts max 128 = the dent buffer (0x400 per car = 128 x 8); MDMG npolys max 254 < 260 player damage bytes; Rio m00 / m00_x: MCLN 128 v / 194 p, MDMG 128 / 254, PGA 1604 B, PGB 23824 B. Runtime: VRAM of a Rio-police chase vs an own-car chase (NY, NIGHTMARE): only the pair pages (x 512-639, y 256-511) + CLUT rows 496-499 differ; every civilian / cop texture page + CLUT and the CLUT word table 0x80087030 for the car pages are identical; snapshot CLUT block 0x800BE990..0x800BEA40 intact -> no corruption.
- Side find (not fixed, car menu = #367's area): the C210 twin pick is inverted in the user's session: 152611 Chicago with d2_chicago_m03_x (own D2 city) and 153523 NY with d1_frisco_m08_x (a D1 car in a D1 map); 152829 (Rio police in NY = _x) is right. pd1 = cm_d1_city() at the car confirm (driver_chicago.c ~6811) reads MENU_CURSOR through page_rows(): suspect a stale page / cursor when the car list is reached by the user's path (runner Take a Ride picks are right). **Corrected by C866 (#367, 12.12.): 152611 = New York, 153523 = Las Vegas; the twin pick is correct in all three snaps (NOTES 'C866').**
- Tests (build372 = exe 62edf306 live tree + C863; build372b = exe aaff8878 + #371's CHI_C862 runtime; probe-77b env + CHI_C634=1): before / after NY Rio police car with the three leftover words poked: 77b wheels gone (side), C863 'healed' + wheels back (out/s863_ba.png); C863 + C851: lamp on the bar (out/s863_c851.png); C865 chase (NY, NIGHTMARE, INVINCIBILITY, damaged chasers +0x17C up to 17924): 77b mixed = inside-out traffic bodies (inside of a taxi filling the rear view), C863 = drawn right (out/s865_ba.png); the red triangles at the bottom = Driver 1's pursuer indicator (NOTES C96), also with the own car (tools/redtri.py: own 1624 / Rio 1532 px mean). c190 x5 (CHI_C634 + C863 + C851, REWIND on): Chicago / Havana / Las Vegas / Rio / Miami 927 / 985 / 376 / 279 / 1004 frames, 0 differ. Combined with C862 (tests/i372_rw.py, NY night Rio police car, chasers, 3 real rewinds): C862 + C863 MIRROR on: cull NNNNNNNN after every rewind ('C862 rewind: plan words kept 5'), MIX poke healed to ours; MIRROR off: oooooooo x3 + MIX healed to Driver 1's; C863 alone, MIRROR on: 'C863 C642 cull: 5 mixed words healed to ours' after every rewind, NNNNNNNN x3 (out/s863_rw.png). A torn 32-bit debug-server poke can log 'left alone' once; healed on the next vblank.
- Rio police car in Rio (build372b, C862 + C863): no C863 line, wheels + lamp as before (out/s863_rio.png). Scope matrix reduced to NY (clean / mixed / healed) + c190 cars 53 / 74 / 78 in all five cities: the cause is car-independent (code words, not pack data). Open: adopt CHI_C863 with CHI_C862 (recommended: C862 stops new mixes at rewind loads, C863 heals old states / F-key loads / any other source); the twin side find goes to #367.

## C866 C210 twin 'picked the wrong way round' = a misread map, not a bug (Infrastructure #367, 12.12.; #372 side find; devtest/infra367: snap866/ (copies of the user's 'd2 cities 77b' dumps 152611 + 153523), tools/vertfind.py (every pack's MCLN vertex block searched in ram.bin / mod.bin), tools/car0pack.py, tools/whichpack.py)
- Method: the player car's clean model sits at 0x800B09BC in all three user snaps; its vertex block matches exactly one pack of
  the user's probe package. The map: CITY_WORD 0x80096834 (0 Miami, 1 SF, 3 LA slot = every Driver 2 city, 5 New York),
  MISSION_NUMBER 0x80096808, the level's traffic packs found in RAM, the screenshot.
- 152611: CITY 5 = **New York** (mission 0x67 = a Driving Game, timed, night rain; RAM holds d1_ny_m00..m09) with
  d2_chicago_m03_x = a Driver 2 car in a Driver 1 map -> twin, correct. (#371 / #372 took it for Chicago.)
- 153523: CITY 3 (LA slot) mission 0x7C, RAM holds d2_vegas_* = **Las Vegas** (palms, lakes, desert hills in the shot) with
  d1_frisco_m08_x = a Driver 1 car in a Driver 2 map -> twin, correct. (#372 took it for New York.)
- 152829 (cross-check): CITY 5 New York with d2_rio_m00_x -> correct (as #372 found).
- Code: pd1 = cm_d1_city() at the car confirm reads MENU_CURSOR, but any change of MENU_CURSOR while the Day / Night / car
  screens are open closes them (car_menu_vblank 'DN left': ccur != city_cur -> s_cm_open = 0), so at a confirm it is the
  confirmed map row. C210's rule (driver_chicago.c c210_twin_path) is car game vs TARGET MAP game; taking the city from the
  confirmed car GROUP (the C866 brief's idea) would break it (the group is the car's own city, always the same game as the car
  -> never a twin). No CHI_C866 code: nothing to fix. Optional hardening if wanted later: latch wx_map_of_row() when the Day /
  Night screen opens.
- **Proof 12.12. (build78mp, port 4469):** C852: C849 repros with CHI_C849 dropped + PSX_C852=1 Chicago 6/6, Las Vegas Survival 6/6
  alive; control (both OFF, same exe) GP0 unknown command 0xFD in round 0. c190 x5 bit-exact (CHI_C634=1, 77b run_env + PSX_C852=1
  + var_p78mp2): Chicago 979 / Havana 983 / Vegas 379 / Rio 282 / Miami 1003 frames. Texture sheets out/sheet78_{track,vegas_havana}.png
  (Ghost Town brick wall sharper; North Vegas shows thin floating white bars over the desert before AND after = a candidate for the
  user's 'floating rails', not investigated).

## #357 C840 / C781 cost: PSX_C840_GATE (Infrastructure #357 PC lane, 10.-12.12.; devtest/infra357: tools/edit_gate.py (the landed hunks; --vhash = private vertex-hash aid, never landed), edit_census.py + cen.py (PRIVATE per-block hook census), mkcold.py (cold table -> chicago/c840/c840_gate.c), mkgen78.py / mkbuild78.sh (private probe-77b tree gen78 + exe 5987f900 = build357h), psum.py, pxd.py, vdcmp.py, userwait.py (PERF RULE: no user game; 10-min checks, 3 h give-up), perflane.sh; tests/i357_bench.py (same-state ABAB, live pgxp toggles, rows with a user game thrown away), i357_demobench.py (alternating-launch exe A/B over attract demos), i357_census.py, i357_vh.py, i357_shot.py; out/perf78.jsonl, off78.jsonl, sheet357_gate78.png; s0g_rows.txt)
- **C806 has no real cost:** S0f ac_0934 row 6 (PSX_C806=0) drove a lighter route (closed-loop wall-clock autopilot: GPU-worker records/vb
  4290 vs 8900-9440, disp/f 1496 vs 2900-3800 = guest-side work a present-path switch cannot change); S0g ac_1910 agrees (28.85 / 26.72 vs
  29.37 / 26.66). c806_on() is used only in vk_renderer_present_vram / aa_record.
- **C781's cost = the CPU PGXP hook dataflow** (PGXP_LOAD / STORE / ALU / MULDIV / COP2 in generated code): ~1.14M hook calls per game frame
  in the Havana chase. Census (11 runs, per block leader: calls / precise-in / precise-dst-reg / linear / stack / other-memory dst): code
  that never moves a precise value toward a vertex (collision CheckScenaryCollisions, cop AI, FUN_00061c58 170M calls ...) = 45 % of all
  hook calls overall, 58-68 % in chases, 23-30 % in plain driving.
- **Fix PSX_C840_GATE=1** (runtime, default OFF; TCP pgxp {"c840":0|1}): g_c840_map = 1 bit per guest RAM word, cleared over 265 cold
  function ranges (Ghidra bounds; chicago/c840/c840_gate.c registered by a constructor); the inline block observer sets g_pgxp_cpu_hooks =
  hot ? want : 0 at every block leader while the gate is on. Off = one load + branch per block. Shadows only (guest state untouched).
- **Exactness:** vertex-output hash over 250k-400k PGXP consumer outputs (non-USER settings; USER / Uncap is nondeterministic even with the
  gate off): gate on == gate off in Havana, Chicago, NY night, Vegas, Rio, Miami, Frisco, LA; one USER pair byte-identical. Paused frame
  base vs gate 144 px (radar blips) < base vs base 2382 px << C781 off 456,615 px (sheet357_gate78.png). c190 x5 PASS with the gate
  (CHI_C634=1; chicago / havana / vegas / rio / miami).
- **Timing (12.12., desktop, probe-77b recipe + gate, USER settings, same state reloaded, ABAB n6, paired per rep):** Havana chase guest
  -0.65 ms/vb (sd 0.38; C781 off -1.63), Vegas chase -0.63 (sd 0.11; C781 off -1.46), Chicago day -0.07 (sd 0.16, i.e. none; C781 off
  -0.96), Havana 2-core weak sim work -0.98 ms/vb, FPS +0.63 (C781 off +1.69). Desktop FPS sits at the 30 cap: guest / work ms are the
  measure. Off-cost vs the 77b exe (alternating launches, D1 Miami demo / D2 demo 400): +0.03 / +0.13 ms/vb, inside the launch spread.
  So the gate recovers ~40 % of C781's guest cost in chases, nothing in calm driving (the rest of C781 = the hot-code hooks + the
  aperture shadow + thin-triangle exemption).
- **Method notes:** pgxp JSON states do not survive slot.py -> env.exe on Windows (quotes); i357_bench accepts 'c781:1,c840:0'. Ports
  4465 / 4466 are now used by #368 / #367 -> #357 runs on 4469.
- **M8:** host-only (PGXP itself is host-only); belongs under Mods 'Max Quality (PC only)' like the rest of C781. NOTES host-only list:
  the PGXP rows cover it.

## #369 C860 Driver 2 MP maps: traffic quality (Infrastructure #369, 12.12.; user snap 'd2 cities 77b' 20261212-151354 (Chicago MP under the El, cars on pavements / across lanes), copy devtest/infra369/snap; devtest/infra369: run.sh / lane.sh / env369.py ('d2 cities 77b' env + run_env, I369_NEW / I369_DROP, port 4464, copy infra369a, hidden + silent, slot.py), tests/i369_traffic.py (MP MAP SELECT or Take a Ride entry, POSES / DRIVE / IDLE, trace.csv of every AI record + shots), tests/i369_c190mp.py (c190_replay through the MP menu), tests/i369_demo.py, tools/metric369.py + m369.py + table369.py (off-lane metric), lanecont.py / breakfix3.py (lane-direction breaks, all 8 levels), backref.py / vjn.py / vsurf.py (Vegas twins), patch369.py (the landed hunks), gen/ + mkbuild.sh + assemble.py (private build), out/lane.txt, out/sheet369.png)
- **Metric** (m369): every traffic record within 2500 D1 of the player, sampled ~10 Hz, classified against the level's Driver 2 lanes (c261_lanes.D2Lanes, D1 -> D2 worldscale): lane / parked / junction box / no-AI lane = good; angled (> 30 deg off the lane), off-lane (no lane within 1 lane width), wrong-way, no road, kerb (parking lane, moving > 1500 D1/s) = bad. Pursuit (state 4) excluded. Spawns on non-road = first sample of a record on no road surface. Stuck = moved < 200 in 8 s outside lanes / parking.
- **Cause 1 (all 4 MP maps):** the MP sets are asset ids 4..8 (#353); `c129_city_sync` asked `c129_city_on(s_assets_city)`, which never matches CHI_C129_CITIES '0123' -> on MP maps C129 (Driver 2 civ AI) was off and Driver 1's own traffic AI (records state 2 / 3) drove the converter's axis road map: cars cutting corners through junction boxes, driving in parking lanes ('kerb'), spawning on pavements. User snap: every car state 2 / 3, car 10 on the pavement past T-junction 0x29. **Fix CHI_C860=1** (runtime, default OFF): the set's parent city decides (`d2_parent`), the MP set's own c129_roads.bin / d2_surface.bin load (the reload still keys on the set). Driver 2 itself never ran civ cars in MP (civ_ai.c PingInCivCar :1943-1947 in the PS1 original: NumPlayers > 1 -> no civ cars; mission.c InitialiseMissionDefaults :229-245) -> traffic on MP maps stays beyond Driver 2 (as #349), now with Driver 2's own logic.
- **Cause 2 (Las Vegas MP data):** straights 27 / 77 (on the surface, RoadInCell) are exact duplicates (Midx / Midz / length / angle) of 151 / 152, which junctions 26 / 27 / 57 / 64 list; 27 / 77 name those junctions without a back reference -> GetNextRoadInfo (civ_ai.c :376-391, `exitFrom == -1` -> CIV_STATE_SET_CONFUSED :389, macro :80-85 = THRUST_STOP + CTRL_EMPTY) stops every car on 27 / 77 at both ends. **Fix (under CHI_C860, test aid CHI_C860_TWIN=0):** detect on Driver 2's links, then apply (both twins name the junction; an in-place pass swaps back, the first build369 did exactly that): a junction exit that is the twin of a straight naming the junction without back reference points at that straight. Story levels + other MP levels: 0 cases (log 'C860 road blob: N junction exits re-pointed').
- **Cause 3 (Rio MP data):** Centro boulevard 0x45-0x50 (5-unit roads, LaneDirs 0 / 2 / 6 where every story boulevard has 0x18, fed by two-way 2-unit splits whose units don't line up) + Circuit 0x33 / 0x34 join straights without a junction whose lanes run opposite ways. civ_ai.c 'road continuation using connections' (:687-810) takes the new lane from the old node's lateral position (:739-740) with no AI / direction check and sets startDist by the new lane's direction (:825-828) -> the car turns back and stands CONFUSED at junction 0x1c (Rio spawn-1 after-runs before this fix: 2 cars wrong-way at D1 (171900, 491500) for up to 58 s). **Fix (under CHI_C860, MP sets only, test aid CHI_C860_BREAKS=0):** a lane is BAD when its continuation at the end it travels to (dir 0 -> ConnectIdx 0 / 1, dir 1 -> 2 / 3; straight-to-straight) lands in an opposite lane or a BAD lane (fixed point); every unit holding a BAD lane loses its AI bit (no PingIn, junction exit or lane change into it). A first version cleared only the units at the break (13) - cars still flowed in from upstream through non-AI lanes (continuation ignores AI). Offline on all 8 levels (breakfix3.py): MP Chicago / Havana / Vegas 0, Rio MP 17 units (log: 'C860 road blob: 17 AI units cleared'); story levels would get 0 / 12 / 10 / 4 but are never touched (MP sets only, bit-identical).
- **Checked, not causes:** MP connection indices all in range; dead ends rare (Vegas MP 1, Rio MP 3; story Vegas 5); MP roads co-located with story roads (median 256 from story lanes); per-set blobs / surfaces use story offsets. Chicago MP has 0 parking straights (story 103) -> C698 Chicago curb parking stays story-only (s_assets_city == 0).
- **Results** (m369, per map sample-weighted, before = build77b ('d2 cities 77b'), after = private build + CHI_C860=1; 2 spawns per map, DRIVE 40 s + IDLE 20 s, fixed bot route):
  | map (2 spawns each) | before off-lane | after off-lane | before main class | spawns on non-road before -> after | stuck before -> after | D2-driven after |
  |---|---|---|---|---|---|---|
  | Chicago MP | 13.8 % | 1.1 % | angled 4.2, no road 0.8 | 10/112 -> 0/75 | 3 -> 1 | 97 % |
  | Havana MP | 22.0 % | 0.9 % | kerb 21.5 | 2/86 -> 0/73 | 2 -> 2 | 95 % |
  | Las Vegas MP (spawns 1 + 3) | 16.3 % | 3.1 % (final bits build369e; 2.2 points = one civ car crawling through a turn on straight 0x2b, 18k from the player) | kerb 14.8 | 4/51 -> 0/42 | 2 -> 1 | 100 % |
  | Rio MP | 28.2 % | 4.8 % (1.1 % without 2 parked cars the bot shoved off the road at spawn 2) | kerb 17.2, wrong-way 3.1 | 4/99 -> 0/66 | 14 -> 3 | 100 % |
  | Chicago story (control) | 3.2 % | 0.2 % | (pursuit interaction before; story code path unchanged) | 0/57 -> 0/72 | 1 -> 0 | 100 % |
  User spot alone (Chicago MP spawn 2 + pose X 314800 Z -624662): 20.9 % -> 1.4 %, pavement spawns 7 -> 0. Rio after = build369e (17-unit rule); the 13-unit first rule left 2 cars wrong-way for 58 s (17.0 %). Vegas re-measured on the final bits (build369e, Strategy's condition 12.12.; the first after-runs used build369 whose twin pass swapped back). Twin proof on build369e (trace road sequence per record, tools/twinpath.py): player beside 27 (twinE, devtest/_out/runner/20261212-222859): 6 cars drive 27 and leave it through both re-pointed junctions, e.g. rec 6 0x55 > J26 (t 59) > 27 (t 60) > J27 (t 75) > 0x4e > J30 > 0x1e, rec 7 0x4e > J27 > 27 > J26 (t 65) > 0x55; 77 (twinC 20261212-221301): rec 6 77 > J64 (t 105) > 0x34, rec 9 J57 > 77 > J64 > 0x34, longest stand on 27 / 77 under 3 s (two cars later park in 0x4e / 0x55's parking lane). With the player standing ON 27 (twinD) cars wait behind / in front of it (expected). Sheet devtest/infra369/out/sheet369.png (before | after: Chicago user spot, Havana / Vegas drive shots, Rio Centro boulevard).
- **Gates:** build369e (exe 505d9257 = live tree + these hunks, 'd2 cities 77b' recipe) with CHI_C860=1: c190 x5 with CHI_C634=1, Extra draw, rewind on = 5/5 PASS bit-exact (Chicago 948, Havana 985, Vegas 378, Rio 279, Miami 1009 frames); c190 through the Chicago MP menu (i369_c190mp, spawn 2): PASS bit-exact (MP set 4, 1009 frames, D2 civ traffic on); attract demos off vs on (i369_demo, CHI_C837 dropped as #348): D1 demo (Miami, mission 0xb4) 2747 / 2747 frames and Driver 2 demo 400 (Chicago day) 1380 / 1380 frames, player + every car hash identical -> Miami + Chicago story traffic bit-identical with the switch on.
- **PS1 (M8):** host-only today, like all of C129 (Driver 2 civ AI runs host-side). The three fixes are pure data: the gate is the set's parent city; the twin re-pointing and AI-bit clearing edit the per-set road blob once at load (doubles + sin / cos at load only) and can be baked by the converter into the MP sets' road lumps for a guest path.
- **Not done / open:** curves are not part of the lane-break walk (Rio MP's breaks are all straights); cars the player shoves off the road stand there (Driver 2 behaviour; Rio spawn 2 after: 2 parked cars hit by the bot at the start = 7.3 of its 8.8 %).

## #370 C861 NO DROWNING cheat + C864 Las Vegas water on grass (Infrastructure #370, 12.12.; devtest/infra370: run.sh / lane.sh / env370.py (probe 77b env, port 4463, copy infra370a), tests/i370_water.py, tools/, c864/, out/)
- **How drowning works (all paths, player only):** FindSurfaceD2 0x8001EEB4 sea branch (player query a3 == 0, model flag 0x80, y < 0xDC):
  ground = wave table + SEA_LEVEL 0x80097888 (0 in D1 cities, the water surface in D2 cities), sinking (100 - timer) / 2 once the
  countdown 0x80097004 hits 0. DrawCar FUN_8003A698 centre tests start / reset the countdown: in-car view block 0x8003A774 andi 0x80 /
  0x8003A778 beqz; general block 0x8003ADC4 / 0x8003ADC8 beqz (C17 DROWN_EDGE cave word 0x10405E24, D1 0x1040002B); city_index 1 (SF)
  always resets = no drowning in San Francisco (as Driver 1). FUN_8002360C 100-frame sequence -> exit 0x8009709C = 1. D2 cities: C236
  (wheel drag -87 x v, water damage MaxDamage/80 per frame with 4 water wheels, death fade y < -1288), C253 (deep water = Driver 1's sea
  ground + flag per player query, fade 64), C741 canal sink cells, C770 Tanner (tannerDeathTimer via env_deep).
- **C861 (runtime CHI_C861, default OFF; chicago/c861/c861_nodrown.c + exact inserts in driver_chicago.c / c204_plugin.c):** cheat row
  NO DROWNING = SPD2 0x800933CC bit 0x4000 (C662 layout: page 4 after GHOST, PING PONG / ULTRA open page 5; C641 layout: page 4 after ALL
  BUSES), not either-or, off in attract demos (c5_demo). While set (and the game runs): DrawCar words 0x8003A778 -> 0x1000001C and
  0x8003ADC8 -> 0x1000002B (unconditional branches = the not-in-water path every frame; the sea ground stays, so the car rests on the
  water surface), restored to the saved word (C17 or D1) when cleared; unknown words = hands off + log. c236_wheel: the player's wheels
  count dry (no drag, no water damage, no fade). Tanner: env_ground returns the water surface (D2 deep -> SEA_LEVEL, shallow type 6 ->
  the D2 plane, D1 sea cells -> SEA_LEVEL), env_deep off. Traffic / cops unchanged. Cheat off = old code words = bit-identical (c190).
  Test aids CHI_C861_FORCE=1 (cheat on without the menu), CHI_C861_LOG=1 (on / off lines with the words).
- **Replays:** the cheat lives in SPD2 like the other SPD2 cheats: Quick Replay / rewind keep it (forced-cheat c190 Chicago exact).
  The memcard replay header word 0x80097644 has no free bit (0-3 D1, 4-20 C190 table + variant, 21-29 #191 / #204, 30 C639, 31
  MIRROR): a saved replay recorded with NO DROWNING plays back without it (Strategy 12.12.: accepted, leave it).
- **M8:** two code words in the guest exe toggled per frame (a guest-side flag test in the two branches = ~4 instructions each); the
  wheel / Tanner parts sit in host hooks that are already on the C236 / C204 M8 list.
- **Tests (build370 = live tree incl. C861, probe 77b env, hidden Vulkan, silent; tests/i370_water.py: cheat first, #288 walk-in +
  drop at the spot, throttle 7 s, samples every 0.25 s):** ON: no countdown, no end, rests on the water and drives 20-46k units /
  OFF: Driver 1's drowning + Game Over: Chicago lake (110250, 538500) PASS, C741 canal (-60000, -588000) PASS (ON y -995 at sea -1084),
  Havana sea front (-29250, 205500) PASS, Las Vegas lake (282750, -156300) PASS, NY river (42000, -309000) PASS. Rio sea (83250,
  -592793, shallow): ON 0 damage 33k units, OFF wrecked 22000 in 4 s (C236). SF bay (-548250, 131998): no drowning ON or OFF (Driver 1's
  SF reset). Miami / LA: no sea cell on the road map within 58 cells of the start (#308: Miami's sea is off the map, LA has none).
  Tanner (c770_drown Chicago north beach, CHI_C861_FORCE=1, MODE=dry): walks / stands on the lake at y -820 for 8 s, no message, no
  end PASS. c627_cheats C662=1 C685=1 C691=1 C861=1 ONLY=order 24/24 (runner edit: additive C861=1 block). c190_replay x5 (Chicago /
  Havana / Vegas / Rio / Miami, Extra draw, CHI_C634=1, CHI_C861=1 not selected, C864 Vegas levels) 5/5 exact; Chicago with
  CHI_C861_FORCE=1 exact. Sheet devtest/infra370/out/c861_sheet.png.
- **C864 cause (user snap 20261212-153523 = Las Vegas night, car on road type 426 = sea + water flags at the Vegas water height 40,
  countdown 0, timer 56 = sinking on grass):** convert.py C826_FILL with #352's CHI_C826_FILL_VOID=1 counted EVERY Driver 2 void cell
  (no surface, joined to the map edge) as water. Vegas' map-edge void is desert / grass drawn by D2 terrain models (e.g. 424 / 895), not
  sea: land within FILL_NEAR 3 of it got C410 display tiles (5004 tiles), and the void road cells under them counted as drawn water for
  C514 = drowning (3202 road cells in 277 patches along the Vegas map edge; largest around D1 (246166, -619666), (657602, -550352),
  (643576, -717780), (606095, -48845), (442919, 167669)). Fix CHI_C864=1 (converter, default OFF, needs FILL_VOID): only void regions
  (4-connected) that touch Driver 2 water count (CHI_C864_GROW=N > 0 = within N steps instead, test aid). Offline (c864/fillcmp.py):
  Chicago / Havana / Rio all void joins water = identical sets (tiles 18184 / 11332 / 12044, unchanged); Vegas tiles 5323 -> 319,
  drowning ground cells 3202 -> 0, the user cell no water. Levels work/var_i370_c864_vegas_{day,night,xd_day,xd_night}.lev (77b recipe
  env + CHI_C864=1, c864/conv864.py). In game at the user spot: before = car on water drawn over grass, cheat off = Game Over; after =
  grass, no water, no end. Sheet devtest/infra370/out/c864_sheet.png.
- **C864 checks (Strategy 12.12.; sheet devtest/infra370/out/c864_check2.png):** (1) the C861 'Las Vegas lake' spot (282750, -156300)
  where the car drowned on concrete docks was the same C864 bug (void inside the docks yard, under 77b's fill tiles): on the C864
  levels the cells read word 3c000004 (type 0, ground), the car drives 14k units north at y ~117, no countdown; offline the cells are
  void, not under a tile. No rule change needed (so the C861 sheet's Vegas frame shows C864 water, not real Vegas water). (2) The red
  oval under the car = Driver 1's brake / reverse light pool at night (FUN_80040BAC back pool): only while SQUARE is held, gone after;
  on 77b the same spot is water, where the pool hardly shows. Not a bug.
- **C867 Las Vegas Lakes (13.12.; sheet devtest/infra370/out/c867_sheet.png):** at (-39750, 295663) heading -90 the car slides to
  y -1141 and stays, cheat off, no countdown, no damage - IDENTICAL on var_p77_vegas_day (77b) and var_i370_c864_vegas_day (cells
  word 3daa002c = type 426, h 40, flags 0021/4000 on both; offline fillcmp: same kinds, the fill does not touch the bowl) = not C864.
  Cause: D2's Lakes bowl is SURF_GRASS (4) from 0 down to D2 -937 (= D1 ~-1237) under the lake model, beyond it no surface (sea plane 9,
  d2at.py). C253 takes the D2 plane on our water cells when one exists (deep only for none / type 9), so the car follows the grass
  slope under the drawn water; C236 counts only type 6 / 9 wheels (= REDRIVER2 main.c (wheel->surface & 7) == 1) -> no damage, no
  fade; at the deep edge C253 answers Driver 1's sea ground at -40, 1100 ABOVE the car = a wall (the car stops; the black wedges are
  the view from under the drawn water). Driver 2 itself also drives down the grass slope, but at the edge its sea plane (-2048) lets
  the car fall: wheels above water + y < -1000 -> gDieWithFade. Fix plan (after probe 78, runtime CHI_C867, d2sf hook, one compare):
  for the player on our water cell whose D2 plane lies more than a margin (e.g. 300 D1) below the cell's water height, answer as
  deep (C253: Driver 1's sea ground at the surface + drowning; NO DROWNING: rests on the surface like everywhere else); traffic keeps
  the D2 slope. Proof: Lakes ON / OFF, the shore slope dry above the waterline, c190 Vegas.
- **C867 fix (runtime CHI_C867, default OFF; CHI_C867_MARGIN default 300; driver_chicago.c c867_on / c867_deep before c253_post +
  one line in c253_post (the draw's centre flag) + one in the d2sf hook's C253 player block):** a non-water Driver 2 plane (not 6 / 9 /
  event leaf 16-31) more than the margin below SEA_LEVEL on our water cell = deep for the player. Tests (build370b exe 25041c27, 77b
  env + CHI_C861=1 + C864 Vegas levels; sheet devtest/infra370/out/c867_fix_sheet.png): Lakes (-39750, 295663) heading -90: cheat off
  = countdown at the drop, sinks at the surface, Game Over at t 6 s (before: lake floor -1141, no end); NO DROWNING = down the upper
  slope to y -237, one bump onto the surface at the deep edge (y 389), then 15k units on the surface at y 40-100. Upper shore slope
  (-36750, 292663) short drive: dry (y -7). User grass spot + docks: no water, dry. Chicago lake / Havana sea drown as before, Rio sea
  wrecked 22000 as before. Traffic: player queries only (a3 == 0). c190 x5 exact (CHI_C634=1, CHI_C861=1, CHI_C867=1, C864 levels).
  Seen, not changed: a flat grey quad over the water at the upper Lakes shore (shot 5 of the sheet), also without the cheat.
- **C867 follow-up (Strategy 13.12.; build370d exe 9d70a29b; sheet devtest/infra370/out/c867_followup_sheet.png):** with NO DROWNING
  the margin is 0 and a C867 deep answer is a FLAT plane at SEA_LEVEL (c867_flat, no Driver 1 wave dips; the Lakes' drawn water is
  Driver 2's flat lake model): on the water cells the car rides at y 40-100 (was down to -237 + a bump to 389); left: one short climb
  where the converter's water cells begin (the D2 grass slope already lies a little under the lake on the land cells before them).
  c190 Vegas exact (CHI_C861 + CHI_C867 + C864 levels). Grey patch: also on build78 + the 77b level without C867 = older, not C867.
  GP0 capture (out/gpu/doff_*.json): no primitive covers it; the uniform grey (120) is the sky's lower band (0x80075464 / 0x80075C9C,
  drawn first) showing through = a HOLE in the lake surface (no D2 lake piece and no C410 / C826 display tile drawn there). Ours
  (converter / draw side); not fixed here (needs the object / tile map of those cells).
- **C874 Las Vegas Lakes edge (13.12.; converter CHI_C874, default OFF, Las Vegas only; CHI_C874_DEPTH 30, CHI_C874_GROW 8):**
  c864/lakesmap.py (ASCII map of tiles / kinds / D2 ground) showed a 2-4 cell band of land road cells along the Lakes shore whose D2
  GRASS lies under the water level with neither our water tile nor a water road cell: from the shore the lake had holes (the grey
  patch = the sky's lower band through it, the white strip at the water-cell border) and the player drove down the slope under the
  drawn water to the first water cell (the climb). c874_band() = those cells (grass deeper than 30 under the water, 4-joined to the
  lake's water cells within 8 steps, no 6 / 9 surface): road cells -> type 9 (water road cell at the water height; C253 / C867 then
  handle them like the lake) + their 3000 cells -> water tiles (482 road cells, Vegas tiles 319 -> 442). Levels
  work/var_i370_c874_vegas_{day,night,xd_day,xd_night}.lev (77b recipe + CHI_C864=1 + CHI_C874=1, c864/conv864.py). Chicago / Havana /
  Rio day with CHI_C864=1 CHI_C874=1 = byte-identical to var_p77 (.lev, .spc, .hrt, .lvl). In game (build370d, C861 + C867): 5 still
  angles before / after (devtest/infra370/out/c874_angles.png): grey patch and white strip gone; NO DROWNING from the shore: y -15
  then one hop to 116 at the band's first cell (was -237 + 389), then the surface; cheat off: countdown at x -37400 in the band,
  Game Over; grass spot + docks dry (c874_shore.png); c190 Vegas exact. Left: the small hop (a cell whose centre is above the
  30 threshold but whose slope dips under the water at its far edge).
  r2 (13.12., hop fix): low(cell) = the deepest D2 grass point over the cell's centre + 4 corners (CHI_C874_CORNERS 1, 0 = r1
  centre rule), threshold CHI_C874_DEPTH 0 (was 30) -> 605 band cells (r1 482); the start cell at x -36000 now in the band.
  Levels work/var_i370_c874b_vegas_{day,night,xd_day,xd_night}.lev (r1 levels deleted). Chicago / Havana / Rio still byte-
  identical to var_p77. In game: NO DROWNING shore entry (x -36750 west) lands at y 29 and rides the waves 29..117 from the first
  frame (r1: -6..-15 for 2.3 s then the hop to 116); cheat off sinks to -301 with the countdown in the band, Game Over; grass spot
  + docks dry; 6 angles clean; c190 Vegas exact (devtest/infra370/out/c874b_sheet.png).

## #371 C870 frozen car shine = car models without point normals, not the rewind (Infrastructure #371, 13.12.; user probe 'd2 cities 78' snap 20261213-024359-v31146, copy devtest/infra371/snap870 + the probe's log)
- **Shine code (Driver 1's own):** DrawCar FUN_8003A698 -> (param_2 = 0) FUN_8003BA7C(car, 0x800AB454) at 0x8003AEA4 fills the env
  UV table, one u / v byte pair per POINT NORMAL of the model at *0x800A1AB0 (+0x0A count, +0x1C normals): RTV0 with the
  transposed car matrix (FUN_8004EB10 of 0x8009B0A8 + 0x18C x car), u = (4096 - IR1) >> 7 + (car x >> 8 & 63), v = (4096 - IR3)
  >> 7 + (-(car z >> 8) & 63), pointer to scratchpad 0x1F800038. FUN_8003DF94 (K147 cave s0 = 1) / the C364 drawer (c364_look.c,
  Driver 2 cities) emit the additive env prims with uv = table[record normal index]. Our variants patch the words: C273R (sky
  page 126, sra 8, & 31, v 42), C472 (triangle-wave u scroll, 0x8003BADC..BAEC), C488 (v base 0), C553 (BIGSKY: Driver 1 words +
  'addiu v0, v1, 0x1000 + off x 128' at 0x8003BB68 / BB90).
- **Cause:** the user's car = car 2 '1973 Ford Torino' (d1_miami_m02_x.cpk; log 'C364 car 0 ... normals 0'), one of C380's 17 Driver
  1 pack models with num_point_normals 0 -> the loop runs 0 times, the table is never written: zero on a fresh boot, leftovers
  of an earlier car (the user rode car 69 before) otherwise = a fixed reflection that never moves. Independent of rewind / C862:
  c870_shine CAR=2 Havana + Miami 0 of 11 table changes in every phase, already before the first rewind; CAR=0 / 69 (normals 119-120) 8-11 of 11
  in all phases after 3 rewinds with C862 + C863 on. (The user log's later 'C553 no free 128 / 64 window' lines came after the
  snapshot; C553 words in the snapshot were intact.)
- **Fix CHI_C870=1** (runtime, default OFF; c364_look.c c870_envuv + entry plugin 'driver.c870' at DrawCar 0x8003A698, already
  in mod_function_entry_funcs): car a0 with param_2 = 0 and *0x800A1AB0 without point normals -> normals rebuilt per normal index
  (C380's face-normal sum, slot 0's group 0x000A1078 env lists + GT records, the model's own undamaged vertices +0x10 like Driver
  1's stored normals), then FUN_8003BA7C's rule from its CURRENT code words: the scroll block 0x8003BAD8..BAF8 run by a tiny
  interpreter (sll / srl / sra / addu / subu / and / or / xor / addiu / andi / ori / xori; else hands off), the neg / sra words
  0x8003BB68..BBA0 decoded ('addiu v0, v1, imm' + 'sra v0, v0, n' only). The guest loop then writes nothing over it; covers the
  C364 drawer and Driver 1's FUN_8003DF94 (Driver 1 cities: r1 inside the C364 drawer missed Miami, 0 of 11). Test aid
  CHI_C870_CHECK=1: the same rule on stored normals vs Driver 1's freshly written table (C364 path): 119 of 119 pairs equal.
- **Proof** (build371f = 77b guest + live tree, port 4462): c870_shine CAR=2 (Ford Torino) with CHI_C870 + C862 + C863: Havana and
  Miami, MIRROR off and on: 11 of 11 table changes before and after each of 3 rewinds, C642 cull 8/8 = wanted (oooooooo /
  NNNNNNNN); sheet devtest/infra371/out/sheet_c870.png (OFF rows frozen vs C870 rows); c862_words (Chicago night, MIRROR toggles,
  3 rewinds) 10/10; c190 x5 with CHI_C634=1 + C870 + C862 PASS (default cars have normals: C870 idle there). The check aid ran on
  C553 words only (Havana day; at night C364 does not draw, no check); the C472 / C273R words (Miami pack) only via the moving table.
- **M8 / host-only:** the table fill is host code. PS1-native path = C380's note: the 17 models' point normals rebuilt offline
  into the car packs, then Driver 1's own loop fills the table and CHI_C870 is a no-op.

## #371 C876 RETURN TO FAULTS cheat = the Driver 2 GameShark 'Region -20000 HEX, press L1' glitch (Infrastructure #371; r1 13.12. WRONG, r2 14.12.; user code devtest/infra371/c876/code.txt)
- **Beyond Driver 2** (a GameShark glitch the user played). Runtime switch CHI_C876 (default OFF): the cheat row exists only with it, off = nothing
  written. Test aids: CHI_C876_FORCE=1 (on without the menu), CHI_C876_LOG=1. r1 (13.12.) is void: it read the value as 0xFFFE0000 = 'ground raised',
  dropped 9 regions by 173016, added a city-wide floor and lifted / launched cars on normal lower streets.
- **THE EXACT RULE (Driver 2 USA v1.1 SLUS_011.61):** hook at 0x8005AC14, every frame while L1 (0x800D93CE & 4) is held: the barrel slot whose
  regions_unpacked[] 0x800DA188 = current_region (gp + 0x1074), loading_region[] 0x800AB350 = -1, header type 2 -> every sdPlane with b = 0x4000
  and d = 0 gets d = 0xBFFE0000. sdHeightOnPlane 0x80012EF0 takes that as a DIRECT height (d ^ 0x40000000) = -0x20000: the region's height-0 flat
  ground goes DOWN by 131072 = 2 x 65536. One region; kerbs / pavements (+17), slopes, decks, curves stay: a car standing on one of them does not drop.
- **How long it stays down:** the write repeats while L1 is held (it finds nothing after the first time: d is no longer 0). After the release the
  planes STAY down until the region is read from the CD again (its slot went to another region) or the game / level restarts. Nothing puts them
  back; switching the cheat row off neither (ours the same: off = no new drops).
- **The picture:** only 16 bits of (object - camera) reach the GTE, so the city is drawn again every 65536 units of height: street above -> only sky and
  its mirror image below the horizon (sky.c PlotHorizonMDL: 8 reflected polygons per quadrant at half colour, every frame) -> the next copy comes up from
  below, is passed at -65536 -> the car lands in the second copy = a normal looking street. Buildings test 32-bit heights: nothing collides there.
- **Confirmed by real Driver 2 states** (#369: devtest/i879/snapshots 001-009, Chicago; reader devtest/infra371/c876/d2ref.py): region 136 = 23 of 130
  planes, all 23 down after L1, still down after the release and from the next region; neighbours 135 / 152 / 151 untouched; car y 30 -> -131042;
  traffic of the region falls with the player, new traffic drives on the lowered street, traffic elsewhere stays at 30; in region 152 (not lowered) the
  car sinks slowly (-131539 -> -135359), flips, 'You wrecked your vehicle'. **Still open (no state yet):** ground back after a region reload
  (real game: REDRIVER2 map.c / spool.c only; ours does it), over water, inside a building, Havana / Las Vegas / Rio. The user adds states from the laptop.
- **Ours** (chicago/c876/c876_faults.c). State {current 4 slots, lowered flags, fell} in a frame-stamped log (rewind / replay / restart identical).
  Driver 2 cities: the same planes of the C37 host asset (Driver 2's own region blocks) 0 <-> the drop; the 4 slots follow CheckUnpackNewRegions (map.c,
  18 of 32 cells). Driver 1 cities: Driver 1's own slots regions_unpacked 0x800A8024 / current_region 0x8009732C (60 x 60 cells); its cell heights are
  16 bit, so FindSurfaceD2 0x8001EEB4 / MapHeight 0x8001F5B0 are answered: flat, exactly height 0, in a lowered region -> 131072 lower (c876_d1_ground).
  - Driver 1's StepOneCar lifts a car onto ANY ground above (no 799 limit, C387): while faults exist a StepOneCar point with its ground >= 800
    (Driver 2 units) above gets ground just under the body point / Driver 2's wheel compression 12 (= the slow sinking, wheelforces.c).
  - An answer = a borrowed surface pointer (+ water flags off) of the cell's type, given back at the next query / draw / after the physics. **Never from the
    vblank:** it interrupts the guest's lookup; r2's first build did that and Miami's car jumped back to the street (record now in guest memory).
  - Drawing: GTE camera y (cop2r22) moved by whole 65536 steps to the object's copy (c876_cam_y at 0x8002C5F0, 0x80026794, 0x8002680C, 0x800307FC; C656 and
    C481 use the same y). The mirrored sky (c876_sky, 0x8002A084) is drawn only while the player is under the city.
- **White ground of r1 (r2a 'glitch_0')** = our drawing, not Driver 2: Driver 1 never clears the frame, and ground that is not redrawn keeps its
  old pixels, on which the (additive) tyre smoke piles up to white. The ground was missing because two of our draw tests used the 32-bit camera height: the
  tile back-face pass C656 saw the street 'from below' (10000-30000 pieces culled per log period on the repeat run) and the object cull 0x8002C5F0 dropped near
  objects (with CHI_C656=0 one of three pictures still went white). Both now get the camera height of the object's own city copy (c876_cam_y); no white
  ground in any r2 picture (repeat of the old build: out/white_cause.png)
- **r2a 'fall_7' (car hidden in a wall)** = expected, not a camera fault: PlaceCameraFollowCar and Driver 1's FUN_8003CFE8 test 32-bit heights, so no wall stops
  the camera or the car down there; Driver 2 has the same picture whenever the car is inside a building's drawn copy.
- **Our only two deviations:** (1) the drop is 131072 of OUR units (Driver 2's x the 1.32 city scale = 173016 is no multiple of 65536: the copies
  would not line up); (2) the water Game Over, drowning and water damage stay off for the player once he fell through (c876_fallen; user).
  A wreck by damage still ends the game, as in Driver 2 (states 008 / 009).
- **M8 / host-only:** Driver 2 cities = the same plane writes from guest code on the spooled blocks + the two query rules; Driver 1 cities = the query rule.
- **Proof (build371v, exe 595df51a; tests/c876_real.py, sheets devtest/infra371/out/c876_real_vs_ours.png, c876_8cities.png, white_cause.png):** c876_real PASS 8/8 in all 8 cities (Chicago 137 -> -130934 in 5.5 s of game
  time = 330 steps, real Driver 2 30 -> -131042; Havana, Las Vegas, Rio, Miami, San Francisco, Los Angeles, New York the same 131072 +- settling): lowered, falls, lands, drives
  below, no Game Over, restart = normal street, quit = menu alive. Havana's menu start stands at height 2836 = **nothing happens there** (exact rule), so
  its run starts at (-363744, -192538). Traffic: cars of the lowered region fall too, others stay on the street (San Francisco 9 up / 10 down, New York 11 / 7).
  Car on a kerb-height surface (Chicago 216522, -202669, height 17): does not drop. Next region: sinks ~23 Driver 2 units a step (real 18-25), flips, wrecked (the last
  two on build371u = v without the squashed-mirror fit). Rewind to before the press + L1 again: Chicago + Miami PASS. Region read again: Chicago PASS ('unloaded (slot 0 ->
  region 138)', 23 planes back, car on the street); Miami PASS too (towards the west; hops towards the sea never replaced the slot, so the ground stayed down, as it should). The order of pictures matches states 001-005; the last wreck picture
  differs (ours: only sky, real: tilted skyline; no car in either). Cheat off (CHI_C876=1 set, row not on) + CHI_C634=1: c190 x5 bit-exact on build371v (Chicago, Havana, Las Vegas, Rio, Miami).
## #369 C877 Tanner chased on foot cannot enter cars (Infrastructure #369, 13.12.; user 13.12. 'when Tanner is chased by the police while on foot, he can't get into the cars he normally could. It has to work'; devtest/i877: run.sh / lane.sh / env877.py (probe 'd2 cities 78' env + run_env), tests/c877_chase.py, tools/patch877.py (the shared edit), build877 = build78 + exe 43bc0a52)
- **Cause = our own rule, not Driver 1 or the D2 port:** Q105 (user 08.11., BEYOND DRIVER 2, inside CHI_C248): c204_plugin.c chase_on_tanner()
  masks TRIANGLE on foot while a pursuit is on Tanner; with C474 (probe 78 run_env) = a record in Driver 1's pursuit state 4 with a live cop slot
  whose close-pursuit flag is set or that is within the cops' front sight distance (0x8009775A), or (in a car only) 0x8009770C > 0 with felony
  >= 0x293. Log 'driver.personal: C248 f.. TRIANGLE refused: a pursuit is on (position known N)'.
- **Driver 2's rule (REDRIVER2):** pedest.c:2684-2716 TRIANGLE (tannerPad & TANNER_PAD_ACTION, no gTannerActionNeeded) -> if !gCantDrive (mission
  flag, mission.c:136 / :316) DeActivatePlayerPedestrian (pedest.c:2983-3016): FindClosestCar (civ_ai.c:171, nearest car of ANY control type,
  |dy| < 800, |dx|, |dz| < 4096) -> special slot: FindPointOfCollision (door), else TannerCanEnterCar (ai.c:20-47): CIV_AI or CUTSCENE control,
  not CONTROL_FLAG_COP / COP_SLEEPING (patrol, pursuit, roadblock cops; a cop sets gCopCarTheftAttempted, mission.c:3234 only), not flipped
  (where.m[1][1] > 99), |FIXEDH(wheel_speed)| < 3, range 2 x colBox.vx (x2 cheat13, cap 5000). No felony / pursuit / player_position_known test:
  Driver 2 lets Tanner in during a chase. Exceptions = cops and moving cars; nearest-car-only means a cop parked closest still blocks (as in D2).
- **Fix CHI_C877=1** (runtime getenv, default OFF): '!c877_on() &&' in the Q105 refusal; everything else unchanged (C248 cop lock, the rules core's
  speed / range / C245 door window, C681 felony on taking in a cop's view, Q105 (2) chase music at once).
- **Runner c877_chase** (Take a Ride; MODE=chase: felony 0x1000 until a pursuer within 4000 for 4 s, stop with the felony held, then felony 0 +
  0x8009770C 0 poked during the UP+TRIANGLE press (test nudge: TannerStuckInCar needs both), pursuers stay in state 4 next to Tanner; then
  TRIANGLE with CHI_C204_TEST_BRING (2 = nearest civilian with driver, 1 = parked) set down beside him; EXPECT=refused = repro; MODE=control =
  no pursuit). Results (13.12., port 4464): build78 Chicago (pursuers 896 / 1491) and Miami (11664, C474 sight) 4/4 refused (4 log lines each);
  build877 + C877 Chicago (pursuer 1091) / Miami (2453) / Chicago parked (319): in at the first press, 0 refusals, drove 3770 / 9259 / 4807 u in
  4 s (taking in a cop's view: C681 felony 0 -> 659 = the chase goes on in the new car); control Chicago + Miami on build78 and build877 + C877:
  in + drive, 0 refusals (8343 / 8552, 11637 / 10871 u). c190_replay x5 on build877 + C877 + CHI_C634=1: Chicago / Vegas / Rio / Miami exact,
  Havana exact on the rerun (first run: a host-stall dump at vblank 7455 under load, its replay checks exact). Sheet devtest/i877/sheet877.png (frame series per run).
- **Beyond Driver 2, left as is (flag):** C681 (taking a car in a cop's view raises the felony; D2 notes a felony only for the police model);
  Driver 1's pursuers keep chasing a pedestrian at felony 0 (Driver 2: ControlCops drops the pursuit), so cops can crowd Tanner and, being the
  nearest car, block entry by the D2 nearest-car rule.
- **M8:** guest-state reads only (plugin rule); a PS1 path = the same test dropped in the on-foot step.

## #372 C873 start-point map card (option A) (Infrastructure #372, 13.12.; user: 'a start-point picker like Driv3r's location select'; answers 13.12.: A now, C later; the card REPLACES the list, maps without a map keep it; no 3D preview; devtest/infra372/c873: DESIGN.md, run873.sh / lane873.sh / env873.py ('d2 cities 78' env + run_env + CHI_C634=1, port 4461 / 4467, copy infra372c, hidden + silent, slot.py), tests/c873_card.py, tests/c873_c190.py, tests/c873_cap.py, tools/cardview.py (offline card check), tools/sumlane.py, patch873.py (the runtime hunks), patch873_pkg.py (build_package hook), assemble873.py; build devtest/infra372/build873 = probe 78's build + my exe)
- **Beyond Driver 2 / Driver 1:** neither game has a start-point choice (Take a Ride / Survival start at one fixed point). Driver 1 UI art
  only: the name in Driver 1's gold font (list flag 0x201), title / hint in Driver 1's small font (0x202), Driver 1's cursor sound
  (C167 via the C172 page turn), the menu background unchanged.
- **Switches:** runtime CHI_C873=1 (default OFF; off = C562's 'Choose where to start' list byte for byte, every hook returns the old
  value); package CHI_C873_PKG=1 (default OFF) = build_package runs chicago/c873/c873_cards.py -> assets/c873/<key>.cmc (disc-derived,
  made on the player's PC, never git). Needs C562 (CHI_C562=1); C780 rows 5-8 and C835 (Survival rows 5-8) come along through
  c562_nslots / c562_spot. A map without a card file keeps the list. CHI_C873_DIR = dev knob (cards from another folder).
- **Flow:** C562's phase 3 of the Day/Night screen (after the car, Free Ride + Survival). cm_rows_cap = 1 in phase 3 with a card, so
  Driver 1's row handler keeps one row and the C172 page turn (LEFT / RIGHT, wrap-around, C167 sound) steps the points: page k =
  point k = C562 row k (0 Default Spawn, 1..3 C562, 4..7 C780). Cross = c562_choose(k) (same parse rewrite '0x13 x z' + '0x34 heading',
  Survival cop 6000 behind), Triangle = back to the cars (C562). Maps: Miami, SF, LA, NY, Newtown, Chicago, Havana, Las Vegas, Rio
  (wx map 0, 1, 2, 4, 9, 5..8); Desert / Interview keep the list (no map: FLAT / IVIEW have no lump 24). C859 MP arenas (CHI_C859=1):
  c562_screen now returns c873_arena_card() on an arena row (0 without the card = as before), c562_nslots = 1, c562_choose keeps
  m859_dn_open's pick (log 'C873 arena start kept'); #353 MP sets without C859 keep their list.
- **Screen:** left = the whole map (overview <= 120 x 120 texels, 1 px x 2 lines a texel) with every point (gold dots; the chosen one
  white with a heading tick; arenas: the arena's rectangle in white); right = 160 x 90 texel close-up of the map at full detail centred
  on the point (it glides ~10 frames to the next one), the start direction as a white arrow (black outline), other points in view as
  gold dots; under it the point's name (gold); title 'Choose where to start   k / n'; hint 'Left / Right: more start points'.
- **Card file** (c873_cards.py docstring): 'C873' v1, W H OW OH, affine D1 (x, z) -> map px (a b d e x 2^24, c f x 2^8), 16-colour CLUT
  (0x0000 -> 0x8000), default starts [Free Ride day, night, Survival] (D1 units), arena rect, empty colour, 4-bit map + overview.
  - Driver 1 maps: lump 24 of the D1 LEV, col = oc + z / 2812, row = orr + x / 2812 (NOTES '#299'; LA = #299's fit); SF and LA store
    the map turned (labels sideways): the card turns SF 90 degrees clockwise and LA 90 degrees counter-clockwise = exactly the
    in-game pause map (c873_cap Show Map shots 20261213-201302 SF, 20261213-222229 LA); Miami / NY as stored.
  - Driver 2 maps: the D2 day LEV's overlay map through minimap_cal.CAL (C154: the frame the engine draws the player in) and
    worldscale (D1 = 1.32 x D2 - 1.32 x centre_d2).
  - Newtown (CREDITS.LEV has no lump 24): drawn from its road map (spooled roadm cells of 1500 units, 3 px a cell, D1 map colours:
    white road, red kerb, green ground), col = (x + 225750) / 500 - c0, row = (225750 - z) / 500 - r0.
  - Arenas: the city map with everything outside the C859 tile rect blanked (turned MP grid -> D2 picture: col = ty, row = A - 1 - tx,
    A = h / 32), the city's overview + the rect; point = the arena's start (m353_spot for pick > 0, else cityprofile.MP_349).
  - Default starts: D1 MISSION.BLK Take a Ride / Survival starts (spawned exactly in Miami FR + Survival); D2 C156_DRIVE (day / night) / C181_SURVIVAL; Newtown (18000, 7500) (driver_chicago.c start table, road 8).
  - Sizes: D1 43-87 KB, D2 100-133 KB, Newtown 86 KB, arenas = their city's size (21 files 2.2 MB; built in ~1.5 s). Later
    saving: an arena card could reference its city's map (header + rect only).
- **Drawing (C857's picture path):** c873_present from c308_vsync_entry (after c857_present; FRONTEND present ra 0x801C1200): overview
  -> VRAM (928, 320) (tpage 14, u 128..), close-up (960, 320) (tpage 15), CLUT (768, 509) (16 entries) - clear of C857's slot
  (832..919, rows 256..359) and the measured free block; re-uploaded when VRAM no longer holds them (peek). 116-124 words at the
  frame's free primitive pointer (bound: the frame's 0x1E000 buffer, or the Extra-draw aperture), linked after the last menu
  background quad (c857_bg_node): frames (TILE 0x60), the two raw opaque POLY_FT4 (0x2D), markers (TILE / LINE_F2 0x40 / POLY_F3
  0x20), DR_TPAGE back to the background's page. Nothing during a wipe / pending change.
- **M8 / host-only:** the plugin's card file read, close-up crop (nibble copy), VRAM upload and OT link (as C857). PS1-native path:
  one CD file per map read when the screen opens (freed when it closes; one card <= 133 KB of the ~690 KB free frontend heap), the
  crop + LoadImage + the same nodes from a FRONTEND stub at 'jal VSync' 0x801C11F8; the points stay C562's table (guest data).
- **Arena names:** the card shows 'Cabrini Green' (the label after 'City: '), the title 'Chicago: Choose where to start'; long names
  move left so they end inside the screen.
- **Proof** (build873 = probe 78's build + exe e81a71bc (live tree of 16:30 + C873), env 'd2 cities 78' + CHI_C634=1 + CHI_C873=1 +
  CHI_C873_PKG=1, runner c873_card / c873_multi; out/lane873.txt; sheet devtest/infra372/c873/sheet873.png):
  - Card sheets Left/Right through every point, log 'point k / n' per step + wrap to 1: Chicago, Miami, SF, LA, NY, Newtown (4),
    Havana, Las Vegas, Rio (8 each) all PASS.
  - Spawn after Cross, Free Ride: Greektown 2 units off, Miami Default 0, SF Marin 0 / Waterfront 0, LA Hillside 169 / Downtown 0,
    NY Downtown 0, Havana Vedado 1, Vegas Ghost Town 1, Rio Leblon 0, Newtown Default 0 (start table (18000, 7500)), the four D2
    Defaults 2-13; headings within 4 of 4096. Survival: Chicago Gold Coast 0, Miami Default 0, Rio Copacabana 0.
  - Triangle -> the car carousel, Cross -> the card again (point 1).
  - MP arenas (C859): Cabrini Green 1, Old Havana 1, Rio Centro 1, Ghost Town 2, Circuit 0 units off (one-point cards, the cut-out
    + the rect on the overview, log 'C873 arena start kept').
  - Desert keeps the list (Rock Arch chosen by Down), Interview starts as before (no start-point screen).
  - Switch off (no CHI_C873) on my exe vs probe 78's exe: the list screen and the chosen row pixel-identical (0 px differ), same
    C562 log.
  - c873_c190 (c190_replay with a card pick) x5, CHI_C634=1, XDRAW + rewind: Chicago Greektown 969 frames, Havana East Havana 1003,
    Vegas Ghost Town 412, Rio Leblon 267, Miami West Miami 1029: 0 differ each.

## #357 C871 / C871B (Infrastructure #357, 13.12.): user probe-78 lag (Rio Survival + NIGHTMARE pile) and the Uncap overload rule
- **Snapshot 20261213-025958 (copy devtest/infra357/snap871):** Rio Survival (mission 0x66, type 0x13), rain 0x80, NIGHTMARE + FEATHER +
  INVINCIBILITY + NO DROWNING; 22 of 22 AI records = pursuing cops (6 wrecked, 18 within 7000), no civ / parked (Driver 2 Survival:
  maxCopCars 4, civ 14 / parked 7, MAX_CARS 20; D2 wrecks (totalDamage > 27000) stop + AI off after 85 frames, ping out beyond 24000).
  The user's uncap_log at the snapshot: CPU 825 %, emulation 59-70 %, 'C310 keep ... ceiling kept'.
- **Cost split (runner devtest/infra357/tests/c871_surv.py, build78 copy, user settings, pile repro = player held at the spot):** work
  17.55 ms / vblank, EMU 95 %, 3798 GP0 packets / frame; guest samples: car-car box test FUN_80067C9C -> 80067838 -> 80067A44 (from
  GlobalTimeStep 0x8001C508) 10.7 %, physics / surface ~8.5 %, cop AI (0x80061C58 / 0x80062DB0) ~5 %, car body draw (0x8003DF94 /
  0x8003E244) ~9 %, map draw ~16 %. C781 off -1.53 ms, C840 gate off +1.02 ms, rain off -0.18 ms (126 packets). User decision:
  NIGHTMARE / wreck rules stay as they are.
- **Driver 1's game time is per game frame:** the Survival timer 0x80096AB8 counts game frames (30 per second); timer speed = FPS / 30
  with any Uncap rule (as on a PS1). C871B keeps sound / emulation real-time; the timer and the cars still slow with the FPS.
- **C871B proof (tests/c871b_proof.py, private exe f14b9dce = build78 + live tree, Uncap memory seeded ok=1000 like the user's file;
  out/c871b.jsonl (OFF + first version) / c871c.jsonl (landed version)):** pile desktop OFF EMU 90.2 / 77.1 %, audio 0.90 / 0.77,
  host underruns 154k / 385k -> ON 100.1 / 98.1 %, 1.00 / 0.98, 0 / 15.5k (FPS 27.1 / 23.1 -> 30.0 / 19.1, scene-dependent);
  CHI_C310_SLOW=200: EMU 41.0 -> 95.4 %, underruns 1.03 M -> 71k; 2-core job sim: 45.6 -> 97.6 %, 513k -> 0; calm Take a Ride Chicago
  OFF / ON identical (EMU 100.1, FPS 30.0, no guard line); c190 x5 PASS (CHI_C634=1). A first version that also dropped the
  'best second >= 98 %' hitch rule cut the ceiling once in calm driving and was removed.

## Old automatic crash / freeze records (documented 14.12., then deleted with the user's OK, C882)
Ten psx_freeze_dump files (1.16 GB). Kept per record in dev/user_logs/crash_records_1412/*_digest.json: every scalar field (registers,
IRQ / DMA / MDEC / SIO state), the 64 heartbeats before the event, host stack samples, and the last 200 entries of each trace ring.
Not kept: the full trace rings. No RAM image was in them (only scratchpad and a few RAM peeks).
- **10.12. 20:05 (frame 140496) and 21:13 (frame 70065), probe 77, 'fatal'** = C849: Chicago MP map / Las Vegas MP Survival, GPU DMA ran into level
  model data with Extra draw. Fixed (CHI_C849 in 0.4.0, root fix PSX_C852 since probe 78). The user snapshots of both are in dev/dumps.
- **October, build-dev, first Chicago builds. Cause NOT determined; no row or note named these files:**
  10.10. 21:12 hard_freeze frame 11253 (file cut off: the writer was interrupted) | 11.10. 00:05 slow_frames 28862 | 11.10. 00:41 hard_freeze 156919 |
  11.10. 14:23 hard_freeze 3946 | 11.10. 14:27 slow_frames 16812 | 11.10. 18:32 slow_frames 29952 | 11.10. 18:36 hard_freeze 44399 | 24.10. 01:12 slow_frames 188409.
  Common picture: in all eight the frame counter still advanced (about 270-280 frames in the last 6-8 s, i.e. roughly 35-46 per s instead of 60), so despite
  the label 'hard_freeze' the game was slow, not dead. Two to four host stacks wait in NtWaitForSingleObject below the exe, one sits in the NVIDIA OpenGL
  driver (18:32). The exes of that time are gone, so the addresses can't be resolved any more.

## #370 C579 Driver 1 Pursuit: the target's path, original vs probe 79 (Infrastructure #370, 14.12.; devtest/infra370)
- **Corrects #192:** 'sessions not seed-fixed' was the chase number: the level start picks chase VSync(-1) % 15 (last one 0x80096914) =
  REPLAYS/REPLAY.BLK entry course x 20 + n (FUN_8005C318). Same chase number = the whole race is deterministic.
- **How a Pursuit runs:** types 3 (byte 0x80096898): car 23 (0x8009D438) = ProcessCarPad with the recorded RLE pads (FUN_8005BF2C,
  stream 0x801FC32C, 3 bytes per entry, length *0x80097668); traffic = recorded ping-ins (0x801FCEE4: frame, ring cell, heading; FUN_80058A00
  -> cell index in the spawn ring 0x80099B08); past the recording's end, after a win or mission over it only brakes (pad 0x10). Car-car hits
  never move car 23 (GlobalTimeStep 0x8001C9FC, types 3 / 6): contact only adds damage.
- **Tools:** chicago/c579/c579_pursuit.c (trace, off unless CHI_C579_LOGF; CHI_C579_CHASE=n:n.. forces the chase, CHI_C579_FOLLOW=D puts the
  player on the target's state D frames ago, CHI_C579_UP height, 0 = contact), tests/i579.py (whole chases via pause > Restart, debug-server turbo),
  tools/pur.py (first differing frame), crash.py (one-frame speed change > 90000), plot579.py. Baseline = today's host code around the
  ORIGINAL SLUS_008.42 (tools/mkvan.py + mkbuildvan.sh, plugin driver.personal only): Pro off + CHI_EXCLUDE_PATCHES=all still hangs at the
  level load on a patched exe (0x80016DA0: the cop-slot clear loop whose bound words only the plugin sets) = the user's 'crashes with Pro
  off'; not fixed here. The forced chase number can slip by one (a VBlank between the write and VSync(-1)): check the length.
- **Result:** probe-79 exe + env vs original exe, per game frame: target (x y z, heading, velocity, wheel speed, steer, thrust, damage),
  Random2 table and traffic identical: Miami 1 chases 0 (2833 frames), 7 (1857), 8 (3472), 13 (3809); SF 1 0 / 2 (3476 / 3472); NY 1 0 / 2 (3077 /
  3378); LA 1 0 / 2 (2786 / 3476; one traffic car differs from f2111 in chase 0, target identical; by day Pro runs LA's day level file). Also
  identical: player ramming the target from frame 4 (17 hits, wrecked at f80..., same frame), player 60 frames behind, Extra draw + Uncap
  + rewind, 'Rain' chosen. Rain is only the sky there: the Pursuit set-up FUN_80026040 clears the rain byte after C181 set it, so the road
  stays dry (wetness 0x80097424 = 0) and the recorded pads fit.
- **User snapshot 20261214-184947-v6704:** Miami 1, chase 13, frame 656: target state = the original's, recording in RAM intact, 7381
  damage from the player's hits.
- **The crashes are recorded:** 30 chases measured (Miami 1 all 15, SF / LA / NY 1 five each): 28 have a one-frame velocity jump > 90000 (a wall or a kerb) at least once, 6 have a hard hit (speed
  -40 % or more in one frame) in the middle (Miami 1 chases 3, 4 (same data), 8; SF 1 0; NY 1 2, 7), 14 end in one (the recording stops shortly
  after the crash). The recorded pads react to them (gas off, brake / reverse, drive on), i.e. they happened when the chase was recorded;
  the original exe shows the same crash at SF 1 chase 0 f1065 (out/c579_frames.png).
- **Our one difference, fixed behind CHI_C579=1 (runtime, default OFF; driver_gameplay.c, beside C359):** Extra draw's spawn ring (C303,
  radius 25) maps the recorded ping-in cells to other road cells, so other cars than the recorded ones stood on the road (from frame 0 in Miami
  chase 13 / 2). With CHI_C579=1 the ring word stays 0 (radius 19) while the mission type is 0x14: traffic + Random2 identical to the
  original again in all 4 cities. Player handling and other modes untouched. PS1-native (RAM word of the exe's C303 rule).
- **Independent check:** the original disc in DuckStation (private copy, interpreter, hidden desktop, guest RAM over its shared memory: tools/ds579.py + ds579_run.py): SF 1 chase 0, 1300 frames: 1285 sampled frames bit-identical to our baseline, the other 14 were read in the middle of a game step; the same crash at f1065.
- **Gate:** c190 x5 exact (Chicago, Havana, Las Vegas, Rio, Miami; build370f = probe 79's mods + the live tree, exe df7caf57, CHI_C579=1, Extra draw, rewind). The slip of the forced chase number was seen once (SF 'chase 2' under Extra draw = chase 3: length 4302) and rechecked: chases 2 and 3 identical.
- **Idea if the user wants cleaner chases:** at the pick (0x80022A84..) skip the chase numbers with a hard hit in the middle (a 15-bit mask per
  course; PS1-native); needs SF 1 / LA 1 / NY 1 chases 1 3 4 6 8 10-14 and the four '2' courses measured first.

## #372 C873 r2 (Infrastructure #372, 14.-15.12.; probe 79 feedback: marker jump, Driver 1 player dot, one centred map; devtest/infra372/c873/r2, sheet devtest/infra372/c873/sheet873r2.png, series devtest/infra372/c873/series873r2.png)
- **r2 (14.12., user on probe 79: 'the marker jumps', dot instead of the arrow, no overview, one larger centred map).** This replaces the
  Screen / Card file / Drawing / Arena names points above; flow, switches and points are unchanged. Files: c873_mapcard.c, c873_cards.py.
  - **Cause of the jump:** r1 drew the marker at the NEW point relative to the window that was still gliding from the OLD point, with no
    clipping. Miami 4 -> 3 = (-117, 154) in a 160 x 90 window on the first frame (= bottom left, under the overview), inside from the 4th
    frame on. Not the edge clamp, not a 16-bit wrap. In r1 118 of the 136 Free Ride day glides left the frame at least once.
  - **Fix:** window and dot both come from the one gliding position (smoothstep, 16 presents), the window is clamped to the map, so the
    dot is inside by construction. A press during a glide starts from where the dot is. Reopening the card or a new map = no glide.
  - **Player dot:** Driver 1's minimap draws the player as a white TILE_1 (FUN_80055530) over the texture SUN2 (80 x 78, 4-bit, light
    sprite 0x800B9170) drawn subtractively (FUN_8005717C, size 2 = 6 x 4 px of 512 x 240, abr 2, colour 0x404040). The card uses the
    same texture + CLUT from the player's MIAMI.LEV with the same blend, enlarged to 14 px x 26 lines (white point 3 x 6), colour 0x808080
    because the card's map is drawn at full brightness (the minimap's map at 100 / 128 under a grey veil).
  - **Layout** (320 x 448): title line 134, map 252 x 92 texels (= 252 px x 184 lines) at (34, 178), name list y 365, hint y 392 with the
    count 'k / n'. Free band = line 171 (PRO stamp's end) .. 426 (background border). Mock-ups r2/mock_AB.png: A = this one; B = 288 x 102
    with arrows beside the name and no hint. A chosen: B pushes the name to the bottom border and has no room for the hint.
  - **Arenas:** the city's map round the arena's middle, everything outside the C859 rect at half brightness (semi black TILE, abr 0);
    title 'Your start point', hint 'Chicago multiplayer map'. Same layout, no blank area.
  - **Card file v2:** 136-byte header ('C873', u16 2, flags, W H, DW DH, affine, CLUT, defaults, rect, empty, char base[16]), map, dot
    CLUT, dot texels. Arena card = header only (base = city card): 21 files 0.76 MB instead of 2.2 MB. An r1 exe (probe 79, build79) does
    not read v2 cards and an r2 exe does not read v1: that map then shows the list. Build exe and package from the same tree.
  - **VRAM:** map (960, 320) 63 x 92 hw, CLUT (768, 509); dot (928, 320) 20 x 78 hw, CLUT (928, 398): all in the free block. M8: as r1,
    LoadImage 11.6 KB a present while gliding, else none; no floating point any more.
  - **Dev knob** CHI_C873_LOG=1: 'C873G key k step dot window' per present. Tests c873_glide.py (every neighbour pair both ways + wrap,
    BURST=1 = shot series), pack873.sh (one slot for a list), tools/r2table.py (offline table r1 / r2), tools/sheet_r2.py.
  - **Dot min / max, in game (every frame logged, window 252 x 92, both directions + wrap, Free Ride day; 136 glides x 16 frames):**

    | map | glides | x | y | r1 (160 x 90): x, y |
    |---|---|---|---|---|
    | Miami | 16 | 42..206 | 14..59 | -117..278, -63..154 |
    | San Francisco | 16 | 15..220 | 18..68 | -172..333, -194..285 |
    | Los Angeles | 16 | 67..237 | 32..46 | -153..314, -20..111 |
    | New York | 16 | 27..230 | 13..53 | -154..314, -74..165 |
    | Newtown | 8 | 126..126 | 46..46 | 38..123, 4..86 |
    | Chicago | 16 | 42..126 | 46..46 | -58..219, -256..347 |
    | Havana | 16 | 126..187 | 34..46 | -142..304, -142..233 |
    | Las Vegas | 16 | 12..187 | 46..46 | -38..182, -241..332 |
    | Rio | 16 | 118..153 | 46..46 | -33..194, -215..306 |

    r1 column and the night / Survival start sets: offline with the game's formula (296 glides in all sets, 0 outside for r2).
  - **Seen, not changed:** some C562 / C780 names contradict the map now that both are on one screen: Miami 'South Miami' = Coral Gables,
    'West Miami' = Bal Harbour; New York 'Downtown' = Brooklyn; San Francisco 'Waterfront' = Presidio / Pacific Heights.
- **Proof r2** (build devtest/infra372/build873 = probe 79's build + exe e7f607e6 (live tree 14.12. 19:03 + r2), env 'd2 cities 79' +
  CHI_C634=1, cards CHI_C873_DIR = r2 cards, lane out/lane873.txt): before = probe 79's build79, Miami 4 -> 3 shot series (arrow under the
  overview, bottom left); after = the same, dot inside; every neighbour pair both ways + wrap in all 9 maps logged per frame (table
  above, 0 frames outside); starts at the chosen point 0-12 units off, heading within 1 (9 maps Free Ride, Chicago Survival, 5 arenas
  1 / 3 / 4 / 6 / 8 within 2 units); Desert keeps the list; packaged cards (CHI_C873_PKG=1 from the live c873_cards.py) load + spawn
  (Havana / Chicago); switch off = list pixel-identical to r1's off run (0 px); c190 x5 with a card pick bit-exact (986 / 996 / 403 /
  265 / 1035 frames).


- **r2b (15.12., Strategy on sheet873r2):** (1) the subtitle covered by the PRO stamp: title list y 134 -> 148 (letters rows 158-171,
  the stamp's slanted left edge is at x >= 252 there, the title ends at x 215: 37 px clear; r1/r2 ended at 215 next to the stamp's
  edge at 217), map 252 x 90 texels at (34, 184), name y 366, hint y 393 (bottom of the hint 420, border 426). (2) Card names = the
  district the city's own map prints where the point starts, Driver 1 maps only (k_c873_names in c873_mapcard.c; C562's table, its
  list, the start positions, order and count unchanged; the Driver 2 names already match their maps' labels; Newtown's drawn map has
  no labels):

  | map | point | old name | new name | map label it comes from |
  |---|---|---|---|---|
  | Miami | 3 | South Miami | Coral Gables | CORAL GABLES (the point is at the label) |
  | Miami | 4 | West Miami | Bal Harbour | BAL HARBOUR (north tip of the beach) |
  | San Francisco | 2 | Downtown | Russian Hill | RUSSIAN HILL (nearest label; DOWN TOWN is printed on the east side) |
  | San Francisco | 3 | Waterfront | Presidio | PRESIDIO (west end of the grid at the Presidio) |
  | San Francisco | 4 | Palace of Fine Arts | Pacific Heights | PACIFIC HEIGHTS (just south of the label) |
  | San Francisco | 6 | Embarcadero | Downtown | DOWN TOWN (south end of that column) |
  | San Francisco | 8 | Russian Hill | Chinatown | CHINATOWN (between RUSSIAN HILL and CHINATOWN; Russian Hill went to point 2) |
  | Los Angeles | 3 | West Side | Santa Monica | SANTA MONICA (the point is in the Santa Monica block) |
  | New York | 4 | Downtown | Brooklyn | BROOKLYN (across the East River) |

  Kept (agree with the map): Miami Downtown / Causeway / Downtown North / North Beach / Miami River, SF Marin / Telegraph Hill, LA
  Downtown / East Side / Beverly Hills / Freeway / Warehouse District / Hillside, NY Midtown (by the park) / Uptown / Riverside / West
  Side Highway / East River / Upper West Side, all Driver 2 points. Checked on r2/names_d1.png, names_d2.png, full_a.png, full_b.png.
- **Proof r2b** (exe 30761d43 = live tree 15.12. + r2b, cards from the package (CHI_C873_PKG=1, live c873_cards.py), lane out/lane873.txt):
  sheet devtest/infra372/c873/sheet873r2b.png (9 maps + 5 arenas), names873r2b.png (the 9 renamed cards); all 9 maps every glide both
  ways + wrap, dot inside every frame (x 12..237, y 13..66 of 252 x 90); starts at the chosen point 0-12 units, heading within 1
  (Coral Gables, Downtown (SF 6), Santa Monica, Brooklyn among them), 5 arenas within 2; c190 x5 bit-exact (987 / 1000 / 404 / 267 /
  1025 frames); switch off = Chicago list + chosen list pixel-identical to r1's off run (0 px).

## #372 C883 more start points + Newtown / Desert cards (Infrastructure #372, 15.12.; user probe 80: 'lets add 4 more spawns for each map *less for smaller ones* for more variety. lets rework the map preview for newtown, it doesnt look like it matches the driveable lanes, not sure though. lets give it a better view. lets also add one for desert. doublecheck that this all works too in the survival minigame.'; devtest/infra372/c883: tools/ (d1grid.py, cands.py, plot.py, traf.py, raster.py, cardview.py, ntproof.py), tests/c883_roads.py + c883_multi.py, list_ride / list_surv / list_gates.txt, picks.json, table883.c)
- **Switch:** CHI_C883=1 (runtime, default OFF; needs CHI_C780=1 like C780's rows, Survival also CHI_C835=1). chicago/c562/c562_spawn.c:
  table s_c883_spots (block /*@C883TABLE@*/, 36 rows); c562_spot() serves them after C780's four (cities: rows 9-12) or after
  C562's three (Newtown / Desert: rows 5-6); c562_nslots() 12 instead of 8 with the switch. driver_chicago.c cm_rows_cap: the start
  list (no card) takes 12 rows a page with the switch (row step 22, as C704's groups). Off = byte-identical behaviour.
- **Driver 1 lanes (runner c883_roads, traffic sampled 60 s at the default start, Miami 961 + NY ~830 samples):** the road-map
  cells' rot bits (roadh >> 30) do NOT give the travel direction on Driver 1's own maps (Miami: bits 1 and 3 each seen with both
  headings 1024 / 3072). Traffic keeps to the (cos h, -sin h) side of the road centre line (h = heading, 4096 a turn; Miami 762+ /
  141-, NY 724+ / 2-): +750 on 2-cell roads, +1500 (outer lane) or 0 (centre) on 3-cell roads. New D1 points: a straight road
  (>= 5 cells of the same road id each way), heading along it towards the city's road-cell centroid, that lateral offset.
- **Driver 2 cities:** a legal AI lane of a STRAIGHTS2 straight (devtools/c261_lanes, REDRIVER2 civ_ai: lane = (NumLanes*512 -
  lat)/512, direction bit LaneDirs >> (lane/2), parking lanes skipped), as C780's d2lane.py; every Chicago C562 / C780 point agrees
  with that rule (heading diff 0).
- **Points (farthest from the existing 8 + the card default, inside the card map, names from the map's own labels or what the
  place is):** Miami Dodge Island / Star Island / Coconut Grove / Intracoastal; SF Nob Hill / Golden Gate / Financial District /
  South of Market; LA LAX / Pacific Coast / LA River / Hollywood; NY Battery Park / Chinatown / Harlem / Upper East Side; Chicago
  Navy Pier / Meigs Field / Goose Island / Downtown; Havana Necropolis / Atares / Universidad / Colon; Las Vegas Airport / Upper
  Strip / Tropicana / North Vegas; Rio Santa Tereza / Tijuca / Ipanema / Urca; Newtown West Road (the sunken west road) / East
  End (an AI road); Desert Canyon Bowl (the bowl past the runway's north end) / Sand Flats (a dirt track of the south basin).
- **Newtown card (new chicago/c873/c883_cards.py, key newtown_c883):** C873's card came from the road-map cells; Newtown's
  non-AI road cells (0x8000) are only the edge strips of its roads, so most roads showed as pairs of thin lines and real roads
  (the cross road, the piers, the south bridge end) were missing. The new card is a top view of the drawn world from the LEV
  itself (no DriverLevelTool): every cell object's near-horizontal polygons (an instance = its source's vertices + its OWN
  polygons, i.e. textures), textured per texel from texpages, highest surface wins except surfaces > 6000 above the lowest one
  (bridge trusses) and ground tiles (shape 0x400) lose ties to decals (Desert dirt tracks). Classes: road = the polygon's mean
  texel colour is dark (max channel < 72), water = blue below the road level, raised = > 600 above the road level, sand / track
  = warm ground, pavement = the rest; majority of 2 x 2 samples, specks / holes cleaned, red kerb line round the roads (Driver 1
  pause-map colours). View: turned 90 degrees clockwise (north to the right) so the long bridge / runway runs across the wide
  252 x 90 window; 700 units a pixel (Newtown 284 x 217), Desert 850 (270 x 167). Verified against DriverLevelTool's OBJ export
  (same extents; NB DLT's OBJ x = -world x).
- **Desert card (desert_c883):** same builder (TRAIN.LEV); default start = s_level_start[6] (25227, 29933). c873_key: case 9 ->
  newtown_c883, case 10 -> desert_c883 only with CHI_C883 (else C873's Newtown card / Desert's list). c873_cards.build writes the
  two extra cards only with CHI_C883=1 at package time.
- **M8:** the table and the cards are host plugin data like C562 / C873 (PS1 path: the same script operands; the card picture
  would be a precomputed 4-bit image on the disc).
- **Replaced after the first lane (16.12.):** Havana 'Tunnel' (-511412, -67506) = inside the river tunnel: drown timer at once
  (start, ride + Survival FAIL) -> Necropolis; Newtown 'Crossroads' (-9000, 57000) = on a slope (settled 1032 off, rolled 1219
  in 3 s) -> West Road (-45000, 21000); Las Vegas 'Mid Strip' (-88915, -201396) and Rio 'Cosme Velho' (-121891, -8944) passed
  every check but the start frame showed the car on grass under an overpass (a Driver 2 straight's lane point next to an
  elevated road; a green-pixel scan of all 36 start frames found only these two) -> Tropicana / Tijuca. Lesson: check the
  start frame, not only landed / dry.
- **Survival status:** the 8 cities + Newtown (CHI_C181_NT path, already in the probe env) take the new rows (C835 rules); Desert
  has no Survival row in Driving Games > Survival ('row 6 not reachable'), unchanged.
- **Proof (build devtest/infra372/build873 = probe 79's build + the live tree's exe, cards from the live builder through the
  package path CHI_C873_PKG=1 + CHI_C883=1; final exe b5dd5909):** Free Ride, all 36 points (runner c883_multi: on spot
  within 700 / heading 300 - measured 0-5 units, 0 heading diff -, landed, 20 s drive holding the heading, dry, no fall, Restart
  back on the spot): PASS; Survival 34 rows (8 cities x 4 + Newtown 2; first sample within 1500, start + cop written, a cop
  record, the cop closes in (e.g. 5735 -> 1003), dry and running at +12 s): PASS; glides with 12 rows (c873_glide, Right through
  all + wrap, Left through all + wrap, CHI_C873_LOG): every frame of the dot inside 252 x 90 on all 10 cards; the list without
  the card reaches row 11 (c873_card, CHI_C873 off); c190 x5 bit-exact with CHI_C883 off (988 / 993 / 406 / 265 / 1038 frames,
  Vegas again 406 on the final exe). Sheets: devtest/infra372/c883/sheet883.png (36 points: card at the point + start frame),
  nt_old_new_desert.png (old vs new Newtown card with the real asphalt overlaid in blue + the Desert card).

## #369 C886 LEAVE CAR cheat (Infrastructure #369, 15./16.12.; user 15.12. 'it lets you get out of the car at ANY time - speeding, jumping, getting chased, upside down - the chases dont need to stop'; devtest/i886: tools/patch886.py + patch886b.py (test aid) + patch886c.py (r1b) = the shared edits, patch886t.py = c627 test edit, tests/c886_leave.py, run.sh / lane.sh / env886.py (probe-80 entry env), build886 = build83 + exe ee40156b)
- **Switch:** CHI_C886 (runtime, default OFF; off = no row, nothing read or written: c190 x5 exact). Cheat word SPD2 0x800933CC bit 0x10000
  (RAM, so replays / rewind / C695 follow it; never in the attract demo). Test aids: CHI_C886_FORCE=1 (on without the menu), CHI_C886_KICK=<file>
  'vy wx wy wz frames' (car 0's y / angular velocity at the timestep entry; KVY 300000 x 3 frames = a 1200-unit jump, KW 2500000 = a roll onto
  the roof in ~0.6 s; linear velocity = wheel_speed units, 700000 = full speed).
- **Menu (driver_chicago.c):** C_LEAVE row 'LEAVE CAR' (own 12-byte label, Driver 1 menu font), no either-or partner, added LAST in the C662
  and C641 layouts = the next free row. Probe-80 switches: page 5 is full (7 cheats) -> page 6 = LEAVE CAR + PAGE 1, page 5's selector reads
  PAGE 6; no other row moves (c627_cheats C886=1 ONLY=order 26/26, ONLY=rows LEAVE CAR = only bit 0x10000, 3/3).
- **Driver 2 base (REDRIVER2):** handling.c:1121-1131 ProcessCarPad (UP + TRIANGLE unless ai.c:50-90 TannerStuckInCar(1)) -> pedest.c:2777
  ActivatePlayerPedestrian (wbody = colBox.vx + 90, door side else other side, pedest.c:2902 y = -130 - MapHeight) -> PedGetOutCar ->
  players.c:93 ChangeCarPlayerToPed (car -> CIV_AI, THRUST_STOP, CTRL_EMPTY). In C204: c204_begin_exit / park_car / leave_taken /
  left_cars_step, unchanged.
- **Beyond Driver 2 (user rule; Driver 2 needs a stop):** with the cheat TannerStuckInCar is not asked (felony + position known, speed,
  m11 <= 99, rear wheels in water); kept: lockAllTheDoors (s_u2_doors, a Driver 2 mission script) and onfoot_allowed() (on foot only where it
  exists: Take a Ride 0x78-0x7E incl. Newtown / Desert, Driver 2 story missions). Also off with the cheat: the Q105 refusal on foot (C248), and
  C683's 'stuck' (a car wrecked in a chase lets him out instead of Driver 1's wreck end). Driver 1's own end states (exit code, mission over,
  Driver 1's wreck sequence) still block the exit.
- **Rule (c204_plugin.c block 'C886', before c683_may_leave):** c886_exit = Driver 2's fresh ped (c204_begin_exit without the wall test),
  then 12 spots around the car (door side, other side, both x 2, behind, in front, 4 corners, both x 3), each on env_ground (= MapHeight) at
  Tanner's own height: not off the map / void, ground not > 600 above the car centre, env_exit_blocked (scenery boxes + cars) free. Passes:
  dry ground within 400 of the car's own ground, then dry at any level, then water (C770 drowning unless NO DROWNING). None -> no exit this
  frame, the next frame tries again while UP + TRIANGLE is held. Car moving (|wheel speed| > 2), overturned (m11 <= 99) or > 300 over its
  ground (at rest the centre is 114-168 over it) -> no get-out animation (frame = EXIT_FRAMES: Tanner stands the next frame), else Driver 2's.
  The car: park_car / leave_taken copy it with its velocities -> Driver 2's empty car (no thrust, wheels locked) skids, flies, tumbles out.
- **r1b (found by the 24-exit run):** a left car's locked wheels read wheel speed 0 while it still slides / flies, so a still-held TRIANGLE put
  Tanner straight back into the car flying away (4 of 24). With the cheat, cars_for_foot marks a car Tanner left as not enterable while its
  body speed >= 3 << 12 (Driver 2's TannerCanEnterCar limit, same units) or it is > 300 over its ground (c886_moving). Same run: a roll on a
  bridge put him on the river bank 1400 below (side 2 = water, side -2 = bank) -> the own-level pass.
- **Felony / cops:** Driver 2's rule stays (felony belongs to the car, 0 on foot; back with that car). Driver 1's pursuers keep state 4 and
  position known 2 and drive at car 0 = Tanner: chase run felony 0x1000, out at wheel speed -94, 8 s on foot: both pursuers stay, nearest
  2505 -> 2531 (minimum over the samples), back into a brought car while chased, drove 1672.
- **M8:** host-only binding like the rest of C204 (the same tests in guest code next to the exit); the menu row = the C252 tables + SPD2 bit.
- **Proof (build886, probe-80 entry env, CHI_C886=1 + FORCE, port 4468, hidden + silent; sheet devtest/i886/out/sheet886.png, runs
  devtest/_out/runner/2026121[56]-*-c886_leave):** Chicago speed (wheel speed 154, car slid 3183 in 1.2 s, Tanner on the street, y steady,
  back in + 2818), air (car 829 over the ground, rising; out at once, car on 4366 / 6029, Tanner on the street), roof (m11 -1790, 1088 over the
  ground; car tumbled on 3435 / 5189), chase (above), Miami speed (Driver 1 city, ws 189, car slid 4187). 24 random exits Chicago (speed / air /
  roll, seed 886) + 12 Miami (seed 7): all out, still on foot 1 s later, back in, game alive; spots 0 / 1 only. The air row of the sheet
  ran on the build before r1b (r1b changes only re-entry and spot order; air covered again in both random runs).
- **Gates (build886):** c190 x5 bit-exact with the switch off (CHI_C634=1; Chicago 964, Havana 980, Vegas 390 frames, Rio, Miami 0 differ);
  c204_onfoot 8/8 off and 8/8 with CHI_C886=1 + FORCE; c627_cheats order 26/26 + LEAVE CAR row 3/3 (page 6 picture: run
  20261216-042406-c627_cheats/p662_6.png).
- **r2 (Strategy review 16.12.: page 6's selector read 'PAGE 1   OFF'):** a short last page puts the PAGE row on row 2, and Driver 1's
  row-2 path always draws its own On / Off. driver_chicago.c c886_menu_row2: while row 2 is the PAGE row its branch 0x801C7624 becomes
  'b' to the shared C252 / C876 block (no value for unlock +4 = -1, the word C876 uses for its own row 2); Driver 1's word back on other
  pages / on leaving unless C876's block owns it. Final exe d206718e (build886): c627 order 27/27 with C886 + C876 on and with C886 on +
  C876 off (p662_6 = LEAVE CAR + 'PAGE 1' without a value; new C886-only check: selector presses + page turns leave no cheat on);
  without C886 24/24 with C876 on and off (5 pages, page 5 'PAGE 1' = probe 80); LEAVE CAR row 3/3; air case again PASS 5/5;
  c190 x5 exact; c204_onfoot 8/8. Picture: devtest/i886/out/menu886.png (pages 5 / 6, C876 on / off).
- **r3 (user 16.12.: 'lets not have a felony bar meter for tanner on foot'; CHI_C886_HUD, runtime, default OFF, independent of CHI_C886):**
  c204_plugin.c c886_hud (called in c204_post_physics every frame): Driver 1's felony bar PERCENTAGE_BAR 0x800BE998 +0x18 active = 0 on
  every on-foot frame (bar + 'Felony' label gone; normal exit and LEAVE CAR, Driver 1 and Driver 2 cities); the level's in-car value
  (remembered every in-car frame, reset at each mission parse) written back on the first frame in a car. Damage bar untouched. BEYOND
  DRIVER 2: Driver 2 keeps both bars on foot (overlay.c:717-726 DisplayOverlays draws PlayerDamageBar / FelonyBar for any player type;
  main.c:2130-2135 FelonyBar.position = the pedestrian felony; main.c:2196-2198 PlayerDamageBar.position = 0 for a non-car player =
  an empty Damage bar, as our C204 (m) does). Exe 2c7507ba (build886): bar word in car 1 / on foot 0 / back in 1 (Chicago + Miami normal
  exit, chase with LEAVE CAR: hidden f2723, back f2990); switch off: 1 / 1 / 1; c190 x5 exact; c204_onfoot 8/8 off and 8/8 with
  CHI_C886_HUD=1. Sheet devtest/i886/out/sheet886_hud.png.
- **Open:** missions with lockAllTheDoors keep the doors locked (asked?); Driving Games / modes without on foot get no exit (the user's
  'where on foot exists'); a Driver 2 city other than Chicago only in c204_onfoot (no C886 run in Havana / Vegas / Rio).

## #375 C579 r2 Pursuit recordings fixed (Infrastructure #375, 15.-16.12.; devtest/infra375)
- **User decision 15.12.:** fix the recordings whose target hits a wall in the middle of the chase (intended route kept, small changes
  before the crash); the end crashes stay. Runtime switch **CHI_C579R=1** (default OFF; nothing registered when off).
- **Inventory (all 8 Pursuit courses = 120 chases, identical recordings merged; build83 / build375p, player 20 frames behind,
  out/inventory.json, tools/invsum.py + invtable.py):** hard hit = one-frame speed change > 90000 with the speed after <= 60 %; END =
  < 150 frames to the recording's effective end (last frame with input) or no recovery to 50 % speed with < 300 frames left; else MIDDLE.
  Middle hits (frame, speed before -> after in units/frame): Miami 1 ch3/4 1335 (87->46), ch8 1251 (122->24); Miami 2 ch5 825 (125->58) +
  1655 (240->20), ch6 670 (104->33); SF 1 ch0/1 1065 (257->58); SF 2 ch1 920 (61->28), ch2 952 (145->41); LA 1 ch13 1680 (152->43); LA 2
  ch10 2168 (102->2, head-on while braking for a left turn) + 2205 (while reversing), ch11 1902 (133->19), ch14 1990 (122->72) + 2476 (147->20);
  NY 1 ch2 1963 (197->11) + 2168 (then pinned to frame 3348 while the pads drive on: the replay lost the recording there), ch6 2336 (end of a
  handbrake U-turn) + 2438, ch7 869 (96->23), ch8 1136 (143->12) + 1423 (243->15), ch13 1739 (179->26) + 1778; NY 2 none. Every other hard
  hit is an end crash. NY 1 ch3: the mission ends at f~3355 in every run (pad 0x10 from there; no hit) - not investigated.
- **Why not a short patch:** (1) small pad edits before the impact avoid the hit but the open-loop pads afterwards lead to U-turns or
  later crashes; (2) rejoining the original state failed (SF 1 ch0 rejoined at 155 units / -1.3 deg, the hill crests amplified that into
  a crash at f1365); (3) original entries + corrections failed the same way; (4) a greedy minimal-mutation search on the original pads
  (tools/greedy.py) moves the first hit only a little further (NY 1 ch2: gas off 8 frames at 1924 -> next hit 2052). Driver 1's pads are
  open loop, so every small state difference grows.
- **Method (tools/seg376.py + the private applier c579r.c, CHI_C579R_EDITF test aid):** from the crash window start A (30-40 frames
  before the hit) the entries are rewritten as uniform entries (4 frames, fewer if the 1000-entry stream is full; frame count kept) by a
  closed-loop driver: phase A (A..rec, + extra windows) = pure pursuit on the original path with a time-smoothed schedule (or a monotone
  Hermite speed profile, --hermw) + optional side offsets at the window's own crash; phase S (rec..end) = the original's own steering /
  throttle / brake duty AT THE CAR'S PLACE on the original path (spatial feed-forward) + course-angle / lateral / speed feedback.
  Candidates run in the real game (search server tests/srch375.py: headless, turbo, savestates, segment-wise with backtracking over 23
  controller variants; fail = hard hit (search: speed after <= 60 %, 75 % for the harder cases), > 1400 units off the path, loop, spin
  (> 100 deg vs the original), wrong way, stuck, and (ed80, --slipx) a slide > 50 deg (40 in a window) beyond the original's slip).
  Time-aligned: the schedule ends at the original's place at frame rec, so the fixed car loses the crash time as a slow-down where the
  original crashed (the target keeps the original's pace; never clearly ahead). LA 2 ch10: the reversing detour (2152..2248) is cut out of
  the reference (tools/bridge.py) = time-shifted. End: --endcrash F = the fixed entries run to the stream end and the controller follows the
  original into its own end crash (checks stop at F); --end F (LA 2 ch14 2440, NY 1 ch8 1393) = the original's own entries play from F
  (their 2476 / 1423 crashes are treated as the end sequence); NY 1 ch2 --hold 2160 = drive to the place where the original got pinned and
  stop there (the original's route after 2168 is lost).
- **Delivery:** c579r_edits.json (our entries + FNV-1a hash of the original 3000-byte stream + 20-byte header) -> c579r_table.inc;
  c579r.c checks course / chase / hash on the first live frame (and after any step back of the frame counter) and replaces only
  entries the game has not read yet. Another disc version (other hash) stays unpatched. No disc data in the table (only our entries).
  Test aids (host only): CHI_C579R_EDITF (edit file instead of the table), CHI_C579_FOLLOWL / UPL / TDMG0L (per-chase player setup).
- **PS1 path (M8):** c579r_edits.py apply_blk() = the same edits on REPLAY.BLK when the PS1 disc is built (CD data, same hash
  check); no guest code.
- **Finding:** full streams (SF 1 ch0/1, LA 1 ch1/8, course 36 ch2): the 1000 entries end before the recording's length, the
  rest is read from the ping-in table that follows (garbage pads) -> FINDINGS candidate.
- **Fixes (16 recordings = 18 chase slots; tag, window A..rec, entries replaced from index i0: old -> new):** Miami 1 ch3/4 mi1c3
  1296..1395 (264: 347 -> 410); Miami 1 ch8 mi1c8b 1212..1320 (277: 521 -> 716); Miami 2 ch5 mi2c5b 785..890 + 1615..1765 (90: 139 ->
  290); Miami 2 ch6 mi2c6b 630..725 (96: 568 -> 798); SF 1 ch0/1 sf1c0c 1028..1181, our entries cover 1028..5136 (193: 807 -> 807; see below); SF 2 ch1 sf2c1 876..975 (132: 117 -> 171); SF 2 ch2 sf2c2
  911..1060 (142: 423 -> 518); LA 1 ch13 la1c13b 1642..1745 (294: 360 -> 530); LA 2 ch10 la2c10 2116..2122 + 2140..2260, reversing detour
  2152..2248 bridged (298: 95 -> 242); LA 2 ch11 la2c11h 1862..1972, stops at the place of its end crash 2623 (traffic; the fixed car
  arrives 44 frames later, would miss it and drive on 5400 units off the route) (273: 99 -> 203); LA 2 ch14 la2c14w 1951..2050 + 2446..2534
  (244: 95 -> 207); NY 1 ch6 ny1c6 2295..2480 (botched handbrake U-turn -> clean right turn) (237: 45 -> 119); NY 1 ch7 ny1c7 827..935
  (96: 136 -> 324); NY 1 ch8 ny1c8w 1097..1210 + 1393..1478 (107: 52 -> 167); NY 1 ch13 ny1c13d 1699..1830 (143: 42 -> 133); NY 1 ch2
  hny1c2 1924..2049, --hold 2160 (141: 108 -> 362). Every fix replaces the entries from A to the stream end (open-loop original entries after
  a small change drift off the route: NY 1 ch8 with the original's own entries from 1393 left the route by 7661 units and crashed 3x).
- **Proofs (private build375t exe 8863a27d / build375u exe 03dd5604 = live tree + these files; runner tests/inv375.py, CHI_C579R=1, player 10 frames behind,
  out/lane375.txt, tools/finalsum.py / tailchk.py):** every fix: 5 repeated runs bit-identical (target position, speed, pads, every frame
  to the recording end + 30), the ramming run (player 4 frames behind, CHI_C579_FOLLOWL/UPL/TDMG0L) identical to them (damage only),
  duplicates (Miami 1 ch4, SF 1 ch1) identical; 0 hard hits from A to the end of the checks; route = the original's streets in the same
  order (nearest-original-frame order never goes back); max distance to the original's path outside the windows (units): mi1c3 709, mi1c8b
  1380 (wide line in a bend), mi2c5b 868, mi2c6b 925, sf1c0c 1174, sf2c1 981, sf2c2 1389, la1c13b 1156, la2c10 331, la2c11h 877, la2c14w 204,
  ny1c6 106, ny1c7 867, ny1c8w 184, ny1c13d 745, hny1c2 50. No jumps (largest one-frame step 213 units at NY 1 ch13 f1725 = the scrape).
  Moderate contacts left (speed after 60-85 %): NY 1 ch13 f1724 176 -> 113, NY 1 ch2 f1938 164 -> 129 (the original's own contact),
  LA 2 ch14 f2488 62 -> 52, SF 1 f1988 179 -> 121 (the original scrapes the same wall at 1981, 188 -> 148). End crashes kept (fixed vs original): mi1c3 2863/2862, mi2c5b 1915/1886, sf2c2 2934/2928, la2c14w
  2561/2559, ny1c6 2667/2663, ny1c7 2017/2016, ny1c8w 1513/1484, ny1c13d 2093+2162/2060+2136, mi1c8b 4095 (after the recording end;
  original 4027); none in sf2c1 / la1c13b / la2c10 / la2c11h / mi2c6b (target still driving or stopped at the end).
- **Pace (lag at the end of the checks, frames; - = behind the original = easier to catch):** mi1c3 +2.7, mi1c8b -93, mi2c5b -28, mi2c6b
  -149, sf1c0c -114, sf2c1 -6, sf2c2 -23, la1c13b -49, la2c10 +40 (time-shifted: the cut detour), la2c11h -44, la2c14w -1, ny1c6 -4, ny1c7 -16,
  ny1c8w -19, ny1c13d -22, hny1c2 -19 (then stands). Time-aligned windows keep the crash time as a slow-down at the crash place (min speed
  in the window 12-99 u/f; e.g. Miami 2 ch5 window 2 brakes 242 -> 24 u/f where the original hit the wall at 240 u/f).
- **Gates:** 16/16 on the final private builds (build375t for 15; build375u = t + the SF 1 ch0/1 record, SF 2 ch1 rerun on u bit-identical to t in all 6 runs): 5 repeated runs identical + the ramming run identical, duplicates identical (Miami 1 ch4, SF 1 ch1); frame series 32/32 PASS (img/final/fs_*.png); unfixed chases with the switch ON = OFF bit-identical (every traced frame, every car) in all 8 courses (Miami 1 ch0, Miami 2 ch0+3, SF 1 ch3, SF 2 ch7, LA 1 ch5, LA 2 ch0, NY 1 ch0, NY 2 ch0); c190 x5 with the switch off (CHI_C634=1, Extra draw, rewind) PASS 3/3 each (replay bit-exact) on build375u.
- **Search rules added late (seg376):** ed80 --slipx 50:40 (slide > 50 deg beyond the original's slip, 40 in a window, on 3 checks = fail:
  NY 1 ch13's first fix spun out at f1960-2000 (slip +72 deg), Miami 2 ch5's slid 55 deg in window 2); ed82 --stuckn/--stuckv (a pinned
  car in a crawl window). SF 1 ch0/1: the original 1000 entries end at f4924 (recording 5136); after that Driver 1 reads the ping-in table behind the stream as pads (in the original too: its end crashes 5060/5088 come from there); our first fix (entries to 4924) hit at 4986 in that zone, so sf1c0c covers to 5136 with the same 807 entries (--end 5136, ~5 frames each).
- **Open:** NY 1 ch2 = partial (the original is pinned from 2168 to 3348 while its pads drive on = its route after 2168 is lost; the fix
  drives without the 1963 crash to that place and stands there; inventing a route = user decision). Story-mission courses
  (7/12/25/28/36/41) not measured. NY 1 ch3: the mission ends at f~3355 in every run (pad 0x10, no hit) - not investigated.

## #360 C887 r2 Extra draw: street / ground not connected between the normal range and the far ring (Infrastructure #360, 16.12.; user probe 80 snaps 20261215-191956 / 192001 = Driver 1 SF Survival, Extra draw on; devtest/infra373/c887 (c887_snap.py = snapshot CAMERA replay in a START pause, c887_view.py LIFT / HOLES / HIRES, c887_perf.py, gen_words.py, edgedist.py), build86 e64ce0b2, copy infra373a, port 4400)
- **Cause:** ground / road TILES (shape 0x400 / 0x80) keep C217's 16-bit axis cut and Driver 1's tile transform (0x8002680C / 0x80026794:
  object - camera offset into IR, MVMVA with the camera matrix in LCM, translation read back from the SATURATED IR) while plain buildings,
  hills and hedges take C283 / C546's FAR path to the window edge (39-42k). From a raised camera the ground ended on a straight line at
  camera dz ~32.7k (edgedist.py on the dome-off replay: 33.2k / 32.6k) with sky dome between it and the far objects. Ruled out: the
  640 tile list cap (2048 entries: no change), PVS (Driver 1's 19 x 19 fully visible ahead), area residency (ground models in area 10),
  C679_DEPTH (0 / ZCUT 45000 identical). c342_holes missed it (car-height camera, 0.9 x reach band).
- **Fix CHI_C887=1 (runtime, default OFF, driver_gameplay.c c887_vblank; only while Extra draw owns the window and FARW = 1):** (1) C283W's
  mask word 0x80093D38 (ori 0x448C -> 0x400C) lets tiles enter cull_objects at +4 (no axis cut); (2) the two tile setups share one
  rewritten body (54 words 0x80026794..0x80026868, gen_words.py): |x| + |z| >= 0x7000 -> offset halved into IR, MVMVA, TR = MAC1..3 x 2
  (C546's rule, exact to one unit); nearer tiles bit for bit as Driver 1 (MAC == IR, shift 0). Switch off / Extra draw off = Driver 1's
  words. Host-only code words (interpreted); M8: the same words as an exe group.
- **Proof:** user spot 2 replay (c887_fix2.png / c887_full.png): ground now reaches the hedge / hill; seam pixels (dome-off, ground ray
  30k .. 0.9 x reach, raised camera 2500) LA 49 -> 11, Chicago 102 -> 8, Miami 57 -> 9, SF 62 -> 14 (c887_cities_hr.png); NY / Havana /
  Vegas / Rio start views unchanged (no seam there at those poses). c190 Chicago Extra draw x5 PASS exact with the switch off.
- **Cost (desktop, process CPU s/s, PERF=1, raised far view, 2 x 3 x 20 s):** Chicago 1.213 -> 1.258 (+3.7 %), SF 0.951 -> 0.967 (+1.7 %),
  FPS 30 / EMU 100 % both. Interpreted code words + the extra far tiles; an exe group would remove the interpreter part. Laptop not measured.

## #372 C889 Havana harbour tunnel drowns the player (Infrastructure #372, 16.12.; user probe 80 snap 20261216-171715-v7386: 'i drove under this tunnel and the water ended my game. driving under the water in havana should not kill the player ... no extra water effects while driving inside the tunnel'; devtest/infra372/c889: patch889.py, tests/c889_tunnel.py + c889_survey.py, scan.py / ptypes.py / prof.py / survey_pts.py (offline Driver 2 surfaces), sheet889.py, proof/)
- **Snapshot:** player (370999, -2366, 320045) in the tunnel, damage 0, drowning timer 0x800970DC = 70, countdown 0x80097004 = 0, SEA_LEVEL
  -160 = Driver 1's own drowning (centre test -> 100-frame sink -> 'Your vehicle's wrecked'), not C236 water damage.
- **Cause:** our road cells over the tunnel are the converter's water (the harbour is drawn above). Under them Driver 2 has only the
  tunnel ROAD plane (curves 0x4020-0x4024 / straights 32, 33, 589, 193; west tunnel 599, 600, 605, 608, curves 0x406C) ~2570 below
  street level. C867 (#370, on in probe 80) counts any non-water plane more than 300 below SEA_LEVEL on our water as 'deep' (made
  for the Vegas Lakes grass bowl) -> c253_water_flag sets Driver 1's sea flag -> drowning; with NO DROWNING the car would be lifted
  onto the flat water surface (c867_flat). Without C867 the tunnel is dry (no plane type 6 / 9 there). C236 wet wheels: 0 in every
  logged frame (the road plane is not 6 / 9); Tanner's deep test C770 already uses the surface type only.
- **Driver 2:** water by the surface type under the wheel only: wheelforces.c 278-299 (wheel->surface |= 1 only for SURF_WATER 6 /
  SURF_DEEPWATER 9), main.c UpdatePlayerInformation 2149-2186 (4 wet wheels -> MaxPlayerDamage / 80; fade only for wet airborne
  wheels and y < -1000, commented 'fix for Havana tunnels and Chicago freeway'); dr2roads.c sdGetCell 320-417 (level by height).
- **Fix CHI_C889=1 (runtime, default OFF; driver_chicago.c c889_on / c889_dry):** a point on our water cell whose Driver 2 plane is a
  road (surface >= 32 = GetSurfaceIndex >= 0, curves included) and that is within CHI_C889_NEAR (D1, 700) above that road is not
  C867-deep (both C867 calls: c253_post and the d2sf C253 player block). A car falling into the harbour above the tunnel meets the
  surface ~2400 above the road first, stays C867-deep and drowns (or rests on the water with NO DROWNING). Tanner: on our water
  chi_c204_d2_height returned 'no height' (-> Driver 1's water-cell height 11 = Tanner lifted onto the water and drowned by the car-0
  drowning path); with C889 it returns the tunnel road when Tanner is within 700 above it. Terrain bowls (grass 4 / sand 11 /
  concrete 0: Vegas Lakes, lake / sea floors) keep C867 unchanged. Test aid CHI_C889_LOG=1 (pos, plane, deep, water, sea flag,
  countdown / timer / end, wet wheels, pad motors). M8: one surface compare + the plane height C867 computes anyway.
- **Survey (offline, d2surface, every Driver 2 plane > 400 below street, not 6 / 9 / events):** Havana harbour tunnel (D1 x ~354-374k,
  z 168-347k), Havana west tunnel (D1 x ~-511k, z -93k..-59k), Chicago sunken freeway (road / curve planes); Rio (concrete sea
  floor) and Las Vegas (Lakes grass) have no deep road planes -> C889 cannot change them. Runtime poses on every deep straight road
  point (c889_survey): Havana OFF drowned on the west tunnel (point 3, game ended at 4), ON 17 / 17 dry; Chicago 31 / 31 dry OFF and
  ON (the freeway is not under our water) = Chicago unchanged.
- **Tests (#372 exe ce11f46e from gen = live after landing, Take a Ride Havana, autopilot along the tunnel centreline):** OFF drive in from the street
  (372269, 160000): down the ramp to y -2574, drowning starts at z 205269 (timer 82 -> end), car floats up; ON same drive (landed exe, REPAIR aid:
  one earlier ON run ended 'wrecked' by crash damage 22084 from the autopilot's wall / traffic hits, no water state): z 160000 -> 352083,
  deepest -2597, countdown 25 / timer 100 / end 0 / sea flag 0 / wet 0 all the way; ON + NO DROWNING (C861 forced): through,
  no lift; control ON: south quay (373250, 190000) north into the harbour above the tunnel: drowning at z 201431 -> end; control ON +
  NO DROWNING: rests on the water (lowest y -64 past the quay); Tanner ON: out of the car at z ~304700, stays at y -2576, no end.
  Pad motors: only collision / skid values (large 1 .. 159), also on dry streets (sea run surface 16 / 57 ticks); none tied to water.
  Splash / water sound / drag: Driver 1's come with the sea flag (never set in the tunnel with C889), C236's drag / damage with wet
  wheels (0 in every frame). c190 x5 (Chicago / Havana / Vegas / Rio / Miami, Extra draw, rewind) 0 differ with the switch off.
  Proof: proof/c889_tunnel_off_on.png (OFF wreck / ON clean / ON + NO DROWNING), proof/c889_sea_control.png.
- **Seen, not C889:** right after a teleport onto the ramp / quay (pose) the first frames show the harbour backdrop with car trails
  (no tunnel / ground drawn yet); driving in from the street draws the tunnel normally. Tanner cannot walk off the south quay (stops
  at y 193), so 'Tanner into the harbour above the tunnel' was not testable there; C770's rule there is unchanged.
- **Review r1 (17.12.):** c190 x5 with CHI_C889=1: 0 differ (Chicago 1004 / Havana 1005 / Vegas 398 / Rio 267 / Miami 1041 frames). Harbour backdrop
  + car trails in the first frames after a teleport (pose) = not C889: identical pose 372269,160000 twice unset / twice =1 -> all 4 show it
  (proof/c889_pose_ab.png, f000-f060); across all 28 C889 runs the f000 artifact (black lower-frame share > 0.03) shows with the switch off
  4x and on 11x, clean off 4x / on 9x (same exe both ways) = intermittent after the long teleport (world not drawn until the area loads).
- **r2 (17.12., Strategy: the Tanner ground change also reached chi_c204_d2_height's other callers):** chi_c204_d2_height is back
  to its pre-C889 text (git diff: no change in the function); Tanner's tunnel ground is a new chi_c889_tanner_ground, called only from
  c204_plugin.c env_ground_c204 after chi_c204_d2_height said 'no height' = C638 / C666 corners and c562 / u2 placement are unchanged by
  construction. Exe 95acfbde: Tanner out in the tunnel stays at y -2532 (road -2569), no end; tunnel drive ON clean (deepest -2603,
  flag 0, wet 0); c190 x5 CHI_C889=1 see WORKLOG r2 line.

## #360 C890 Driver 2 MP-map minimaps: player dot beside the road lines (Infrastructure #360, 16.12.; user probe 80 snap 20261216-172335-v31882, Rio Flamengo night)
- **Cause:** not our marker maths. Driver 2's REG pictures (MAPS/REG<region>.<city>, 64 x 64 cells of 2048, 4-bit, 1 cell = 1
  minimap texel with C856) are drawn off the real roads by up to ~0.75 cell. Mapping = REDRIVER2 overmap.c WorldToMultiplayerMap
  (col = (x - x0) / 2048, row = 32 - (z - z0) / 2048, x0 = (reg % ra) * 65536 - cells_across * 1024). User spot (D2 179919, 22052,
  Flamengo reg 135): the road straight is at z 22016 = row 21.25, the REG road line is row 20. Road points on a road cell with
  Driver 2's frame: Flamengo 67 %, Plaza 52 %, Lakes 62 %. Driver 2 truncates its dot too, so its own dot is off the same way
  (our fix goes beyond Driver 2: registration only, no new art).
- **Fix CHI_C890=1 (converter, default OFF, needs CHI_C856=1):** d2overlay.C890_SHIFT = per-arena (dc, dr) cell shift, applied
  with floor inside mp_regs' C856 path. Fitted per arena on all road points (fit2.py REG space; Cabrini Green / Lakes / Ghost
  Town from fit3.py engine frame). Tracks (Mountain Track, Circuit) are not in the table = C856 exactly. Only lump 24 differs
  (levdiff.py vs var_p78mp2, all 8 levels, same sizes). Levels work/var_c890_{rio,chi,hav,veg}_{day,night}.lev (conv890.sh).
- **Offline (engine frame, all road points, on-road share C856 -> C890):** Centro 0.53 -> 0.93, Flamengo 0.50 -> 0.77 (p90 dist
  1.84 -> 0.74), Plaza 0.46 -> 0.95, Old Havana 0.87 -> 0.93, Downtown 0.60 -> 0.94, Lakes 0.52 -> 0.91, Ghost Town 0.91 -> 0.98,
  North Vegas 0.93 -> 1.00, River North 0.79 -> 0.90, Cabrini Green 0.67 -> 0.89 (evalc890.py, eval_<CITY>.json).
- **In game (driven, c890_drv.py from each arena start, 3 points, build86, 24/24 PASS):** c890_sheet.png. Flamengo (user area)
  dot-to-red 2.9 -> 1.6 px at all 3 points (on the line); most other start points already 0.7-1.6 px before and after;
  Downtown 2 / North Vegas 1 point 1.6 -> 2.5 px; Old Havana 2 of 6 captures missing. Teleport-based minimap shots are
  INVALID: Driver 1's tile ring 0x800BEEAC (FUN_8005474C) shifts one tile per frame, a teleport leaves stale tiles.
- **Residual (not paintable):** Driver 1's marker sits +-0.5-1 texel off, heading-dependent (whole texels + GTE rounding, C154;
  mean U - Ua -0.35..-0.48, flips at heading 180). Not folded into the paint.
- Tools devtest/infra373/c890/ (regat / fit2 / fit3 / evalc890 / ingame_drv / mksheet890), tests/c890_drv.py.
- **r2 (17.12., Strategy review of r1: 'no area may get worse', tracks in, >= 6 driven points per area, GPU marker method):**
  - r1's 'worse' Downtown / North Vegas points were a METRIC artifact: the screenshot metric counted red only at R >= 110; the
    dot sprite darkens what is under it, a road line straight through the dot reads 480000 / 200000 there (grass stays grey
    383828), so Downtown point 0 (line exactly under the dot) read 2.5 px. r2 metric shot2.py counts red-tinted pixels under
    the dot (R >= 0x18, R > 1.7 G, R > 1.7 B): r1's 72 shots re-read -> every city point <= 1.6 before AND after except
    Flamengo before (2.5); Mountain Track 2.5 both (not in the r1 table).
  - GPU marker method (eval2.py): per measured pose our bitmap is drawn through that frame's GPU tile transform (tf890.py =
    recon.py's fit; raster sample at the pixel corner, OFS 0.0: 59 / 70 r1 shots equal, 0.5 only 48), nearest road pixel to
    the dot centre -> BOTH paints compared at the SAME pose (304 poses). Street flag: the car within a Driver 2 straight /
    curve's half width + 512 (lumps 40 / 41; curves radius inside * 1024 + lanes * 512, REDRIVER2 civ_ai.c), tracks: on the
    track surface.
  - Table r2: + Mountain Track (0.75, 0.125), Circuit (0.375, -0.75): the tracks have no road records; their REG red cells
    centred on Driver 2's own track surface (d2surface top level: Mountain Track concrete 0, Circuit sand 11; fit6.py CENTRE=1,
    cell centres on the surface 39 -> 70 % / 56 -> 86 %). Ghost Town (942) OUT (offline gain 0.91 -> 0.94 only, its driven
    route got worse in game) = C856 exactly. Levels work/var_c890b_{rio,veg}_{day,night}.lev (only lump 24 vs r1),
    var_c890_{chi,hav}_* unchanged.
  - In game (tests/c890_drv2.py, 8 points per run: start, 3 x 2.5 s along the start heading, U-turn, 3 back; ROUTE=rev =
    U-turn first, ROUTE=side = +-90 deg for North Vegas whose start heading crosses its street; 40 runs build86, all PASS;
    Old Havana's missing captures fixed by a 6 x 2.5 s retry): AFTER runs, every street point <= 1.6 px in every area (street
    points RN 8, CG 12, Plaza 8, Old Havana 11, Downtown 8, Lakes 8, North Vegas 8, Centro 8, Flamengo 12, Mountain Track 8,
    Circuit 8; Ghost Town 2: its start sits beside the road, unchanged paint). BEFORE runs: Flamengo 8 / 14 street points
    fail (2.5-3.8 px), Mountain Track 6 / 8 (2.1-2.9). Same pose: 50 better, 4 worse, all OFF street (Downtown kerb 0.7 -> 1.6,
    Lakes grass beside the lake road 0.7 -> 1.6 / 2.5 -> 3.5 / 2.1 -> 3.8). Tinted frames (damage flash) read via the GPU metric.
  - C154 wobble (GPU marker - analytic marker of the car position, 304 poses): dU -1.20..+0.90, dV -1.08..+0.73 texels (sd
    0.50 / 0.42; 1 texel = 1.2-1.8 native px); heading-dependent mean dU -0.59 heading N, +0.32 S, dV -0.58 E, +0.21 W: a
    +-0.5 texel flip, Driver 1's own (whole texels + GTE rounding), not paintable.
  - Proof c890_sheet2.png (route 1), c890_sheet2_rev.png, c890_sheet2_side.png; table table2.txt; tools eval2 / shot2 / tf890 /
    fit4 (+ curves) / fit5 / fit6 / streetzoom / table2 / worse / mksheet2.

## #370 C891 Oncoming head-beam pool breaks into wedges / pieces and vanishes near the camera (Infrastructure #370, 16./17.12.; user probe 80 snaps 20261216-172413..172425 (6), Driver 2 MP map Rio night, 'the lights while driving closer to cars just render out the lights even though it should still be in view'; devtest/infra370: tests/i891.py (modes BLOCK / CREEP / ONC / PAUSE / SNAPS), tools/c281snap.py / pool891.py / absheet891.py / creepab891.py, build891 exe c28a62ee = probe-80 gen + CHI_C891)
- **The user's scene:** an oncoming car brakes for the player (Driver 2's Tanner box) and squeezes past at lx -217..-392, so its
  head pool (FUN_80040BAC: 4 sQuads FUN_8002B9BC, car z -550 .. -2250) reaches toward the chase camera. Repro in i891 CREEP
  (player held by CHI_TEST_POSE, Rio MP night, the same car / spot every run with PICKH=3.14).
- **Cause 1 (main): Driver 1's near clipper.** Once a pool vertex is nearer than camera z 1001, sQuad sends the quad through
  clippedPoly FUN_8002B560 (side planes only; colour copied to the cut vertices). The output is hard-edged flat G3 wedges
  (the user's grey / white triangles) or only slivers. Creep dumps: the oncoming car's pool = 1-2 G3 slivers at the screen's
  lower right, the same with CHI_C891 off and on (runs 20261217-013315 / 015122). This is the C745 wedge family: original
  Driver 1. REDRIVER2's sQuad has the same branch under #if 0 (its PC build always draws the whole G4).
- **Cause 2: C281's sort bias** (driver_chicago.c c281_pool_sort, default ON). With a car standing in the beam box, the sort
  word 0x80097480 becomes (camera z of that car + 600) - zmid, so the ground nearer than the player's far end covers the pool.
  User RAM: bias 782 / 1205 / 1317 / 1473 / 1694 in 5 of 6 snaps (1205 = the word in that snap).
- **CHI_C891=1 (runtime, default OFF; shared edit in driver_chicago.c 16.12.) fixes cause 2 only.** A car NEARER the camera
  than the beam car no longer moves the pool, as in Driver 2 (sQuad: average z + LightSortCorrect -200, shadow.c:861). A car
  BEYOND it (C281's own case, 165231) still does. Test aid CHI_C891_ABFILE. M8: one compare in C281's guest cave.
  **Not worth adopting alone:** with the pool at its own depth it also draws over the body of the car standing in it (Driver 1
  car polygons sort one by one). Seen as a light triangle over the player's rear when the oncoming car stops nose to nose
  (sheet c891_riomp_creep_ab.png rows 1-2), and the wedges of cause 1 stay.
- **Ruled out:** oversize prims (none); C678 fades (CHI_C678_FRONT fades by the pool's near edge at the beam car: never fired);
  Extra draw / C805 / C806; a subdivision blow-up (pool prims <= 14 per frame).
- **Cost:** none measurable. 29.4-30.5 FPS with C891 off and on. GP0 per frame within noise (Rio 1739-1932 off against
  1743-1985 on at the same poses; Miami 1695-1889 against 1802-1924). The user's EMU 59-66 % dip is not from the pool.
- **D1 city (Miami):** off and on look the same (c891_miami_block / _pause): no regression.
- **c190 x7 with CHI_C891=1 (build891, probe-80 env, Extra draw, rewind):** 7/7 PASS.
- **r2 (CHI_C891=1, the same switch, 17.12.; chicago/c891/c891_pool.c + 3 hook lines in driver_chicago.c; exe 1f1ff2cc,
  devtest/infra370/build891b):** Driver 2's sQuad behaviour (REDRIVER2 shadow.c:792, its clip branch is #if 0) for the
  head-beam pool only. At MapHeight's entry for the pool's 12th point (ra 0x80040EB0) the 12 points are read from
  FUN_80040BAC's frame (sp+0x10; point 11's height from the plane through points 3 / 6 / 9). When a quad reaches camera
  z < 1001 or a car stands in the beam nearer the camera, the runtime draws the 4 quads and zeroes the brightness bytes
  0x80097458 / 60, so the guest's quad loop draws nothing for that pool (sQuad 0x8002B9BC has no entry hook; adding one
  needs a regeneration). Per quad: colour b*80 on vertex 1, cut at camera z 300 and at a guard band +-500 / +-250 px with
  the colour interpolated, fanned into G3 0x32 + Driver 1's null FT3 in OT slot (avg z + word 0x80097480) >> 3, projected
  by the GTE (RTPT, identity rotation, registers restored), PGXP shadows stored. Otherwise Driver 1's whole G4s and its
  clipper for everything else.
  - **Near-car rule:** the pool part seen inside a near car's screen outline (convex hull of its box corners 275 x 640 x
    height + 5 %) is ground behind that box (camera above the ground), so it sorts behind the car's far end (+160 = past
    Driver 1's car bias (OTZ >> 1) + 8) and the car draws over it. The rest keeps its own depth. r2a used the car's x / z
    strip beyond its near end: that also hid the lit road beside and below the car (a hard dark edge, Rio block).
  - **Results:** creep A/B matched by gap (out/c891r2b_creep_ab.png, runs 20261217-025639 off / 030053 on): the stop at
    gap 1161 lat 250 = before cut at a hard horizontal edge, after continuous beside the player, no light on its rear;
    squeeze-past gaps 540-215 = before dim or gone, after continuous until the car passes. Rio block
    (c891r2b_block_zoom.png): continuous, no edge. Miami block / pause (c891r2b_miami_block / _pause): as off, the fade
    toward the camera is smoother (Driver 1's clipper copied the lit colour to the cut vertices). Miami night pass
    (c891r2b_miami_pass): pools whole.
  - **Cost:** FPS the same (29.5-30.5 off and on). GP0 per frame +3..+234 (Miami block 1671-1974 off against 1861-2035
    on; Rio block 1890 / 1893); pause scene within noise.
  - **c190 with CHI_C891=1 (build891b, probe-80 env):** 6/6 PASS 3/3 (Chicago, Havana, Vegas, Rio, Miami, Rio night; replay reaches its recorded end exactly).
  - **r3 check under the full probe-81 env (17.12., Strategy held C891 out of probe 81 after reading #360's creep sheet
    devtest/infra373/p81/c891_p81_creep_ab.png as 'pool mostly gone with =1'):** not reproduced, no code change. #360's own runs
    (065832 off / 070256 on, build_p81 d6994607 = r2b code) zoomed (out/c891r3_p81zoom.png, c891r3_p81_creep_crop.png): on has
    the brighter, wider pool at every matched gap from 1124 to 363. Pool-area luminance (x 60-77 %, y 55-98 %) is +13..+21 over
    off down to gap 720 and +3..+10 down to 363. At negative gaps their off run is brighter only because a second oncoming car
    (and its pool) was in that run's traffic and not in the on run (c891r3_p81zoom2.png). My own pair under the same env and
    settings (devtest/infra370/run891n.sh, 083254 off / 083716 on, c891r3_creep_crop.png): stop at gap 1158 lat 250 = off cut at
    a hard edge, on continuous (+31); squeeze-past = on +2..+14 down to gap 420, equal (+-0.4) from 340 through the pass. No
    light on the player's rear. Hence no switch to bisect (C546OT / C281 / C887 / C884F / Extra draw all in that env).
    Miami night pass (c891r3_miami_pass.png) = same as off. Rio block lat 600 (c891r3_block600.png): off = Driver 1's
    hard wedge, on = smooth. c190 x5 with =1 under the full env: 5/5 PASS 3/3. Test notes: the CHI_C891_ABFILE in-run
    toggle is unusable for the creep (the car passes in about 3 s); the Rio MP pause pose is not drawn (drawn False).
  - **M8 (PS1 path, host-only for now):** a guest cave in place of sQuad's 1001 branch for FUN_80040BAC's calls (integer
    clip at z 300 + the guard band, RTPT, the same G3 / FT3 words) plus the near-car hull in guest code (8 RTPS + a hull of
    8 points). That is an exe patch, private exe copy only until it is adopted.

## #369 C888 Havana M16 'To the docks': ferry 2's platform does not move (Infrastructure #369, 16./17.12.; user probe 80 snaps 20261216-171602-v3051 / -171608-v3382, copied to devtest/i888/snaps)
- **Cause (offline, devtest/i888/tools/subl.py = d2cells.sublist_levels on the D2 HAVANA.LEV):** ferry 2 has the same level-0 cell
  sub-list as ferry 1 at its home D2 (315750, 130740): FERRY 1476 + deck 1484 (z +360) + ramps 1468 / 1469 x 2 (z -1770 / +1770),
  plus a level-100 copy of the docked ferry at (315723, 135960) (FERRY, deck 136316, ramps 134183 / 137738) and 5 x model 391
  (level 100 only, y -17, z ~137600-138000 at the dock edge). REDRIVER2: M16's CutsceneEvent -> TriggerEvent(1) (event.c ~3531)
  moves the Havana ferry event to HavanaFerryData[6..]; SetCamera(ev) (flags -0x77ad has 0x800 -> events.draw = 0) draws the
  level-0 list through the event camera with BoatOffset z = data[4] - position.vz, so the home deck sails along; level-100 lists
  are never drawn in play (cell.c GetFirstPackedCop level -1). Ours: #89 moved only the FERRY stand-in, C789 only ferry 1 ('Ferry 2
  has deck pieces too: not handled'), so ferry 2's deck + ramps stayed at home and the level-100 deck + ramps at the dock end were
  drawn static: the car rode the invisible EventSurface plane across a platform 'placed there poorly'.
- **Fix CHI_C888=1 (runtime getenv, default OFF; chicago/u2/u2_c789.c):** C789's learn / move / relink / bob for ferry 2 (c789_boat
  boat 11 = Havana boat_set 1, home HavanaFerryData[9] / [10]; learnt at home even if the boat already stepped on its trigger frame;
  switching boats resets the learnt set) + c888_dock_frame: during a Driver 2 mission in Havana every listing of a level-100 deck /
  ramp around ferry 2's dock end (not ferry 2's own learnt objects) is unlinked from the cell lists each frame (region reloads
  rebuild them; unlinked again). Models 1484 / 1468 / 1469 have no Driver 1 collision block: collision unchanged; the deck plane
  (u2e2_plane) and carsOnBoat carry unchanged. Model 391 x 5 left as is. PS1 (M8): guest data writes as C789; bob = C235 host hook.
- **Tests (exe d1e19b49, devtest/i888/build888 = build886 + exe; runner u2_events2 EVENT=boat, i886 lane):** M16 OFF / ON both rode
  +5922 / +5974 D1, no drowning, drove off, mission running; ON log: 5 ferry-2 objects learnt f1, deck at +6711 D1 by f180, dock-end
  copy unlinked (13 listings). The test's 'docked at 135960' check fails OFF and ON alike (14 s trace ends at D2 z 135286 / 135310,
  timing). Frame series devtest/i888/out/m16_big.png (OFF 03/04: the static platform in front of the dock beside the moving ferry;
  ON 03: the deck sails with the ferry, no static platform). M15 OFF / ON identical (mission complete, end 425521 / 18187; the
  'ride across' check fails alike = trace timing). c190 x5 OFF and ON (CHI_C888=1): 10/10 PASS 3/3.
- **r2 (Strategy review 17.12.):** (1) player camera: with the intro cutscene skipped (I886_DROP=CHI_U2_CUTPLAY) the player view is on
  from frame 2 of the ride: OFF frames 07-09 show the car leaving ferry 2's deck and driving over open water between the static
  home deck and the static docked copy; ON keeps the deck under the car the whole way (devtest/i888/out/m16_sail_nocut.png). With the
  cutscene on (the user's setting) the player view starts ~8 s in, when the ferry is within ~1500 D1 of the dock, and OFF / ON look
  alike there (out/m16_sail.png): the user's 'placed there poorly' is the cutscene plus the gap phase. (2) runner u2_events2 M16
  (SHARED test edit, backup devtest/i888/backup/u2_events2.py.pre888): trace 22 s (M16_SECS), frame interval M16_SHOT, then waits
  (M16_DOCK, max 40 s) until the ferry is at 135960 before the docked check + frame m16_docked: 5/5 PASS OFF / ON / ON with the
  cutscene (the old 14 s trace ended in the eased approach on a loaded PC). Arrival frames out/m16_arrive.png: deck + ramps line up
  at the dock, nothing doubled or missing, the car drives off onto land. (3) Havana free ride (devtest/i888/tests/c888_free.py, frames
  at the dock end and at ferry 2's start, out/free_ends.png): OFF / ON identical, every deck / ramp / FERRY listing present at both
  ends; C888 has no effect outside Driver 2 missions (c888_dock_frame needs an active U2 mission in Havana; the ferry-2 move needs
  M16's TriggerEvent 1).
