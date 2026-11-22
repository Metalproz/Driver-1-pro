# C268: Driver 2's Undercover story in Driver 1 ("Undercover (Driver 2)") — plan

Planner U2 (Opus, read-only), 2026-11-08. User request 08.11.: the whole Driver 2 Undercover story (all missions,
cutscenes, FMV, sounds / voices, subtitles) as a new main-menu entry **"Undercover (Driver 2)"** next to Undercover;
Driver 1's Undercover stays untouched. Added by the user via Strategy (08.11.): **every mission gets a runner test that
finishes it** (fail / retry paths too), and **a mission select that opens every mission directly** (in U1).

Sources: the user's D2 USA v1.1 disc images (read with `chicago/psxiso.py`), REDRIVER2 `src_rebuild/Game/C/` (cited as
`file.c Function`), NOTES.md, ROADMAP.md. Repeatable summaries (no data is written to the repo):
- `chicago/devtools/u2/d2_missions.py` = every MISSIONS.BLK header / target / script command + every CUT*.R entry.
- `chicago/devtools/u2/str_probe.py` = D1 NFMV vs D2 FMV stream format + SBN subtitles.
(Optional `--json OUT` writes a local dump; disc-derived, never commit it.)

---

## 0. Summary

- **37 story missions** (numbers 1..40; 8, 12 and 36 do not exist in MISSIONS.BLK): Chicago 8, Havana 10, Las Vegas 10,
  Rio 9. Disc 1 = Chicago + Havana (1..20), disc 2 = Las Vegas + Rio (21..40). MISSIONS.BLK is byte-identical on both discs.
- **Cutscenes:** 44 in-engine cutscenes in 33 CUT files (~15,800 frames ≈ 8.8 min at 30 fps; up to 7 streams, 25 of them
  with a walking character), plus **130 recorded chase routes** (13 per chase mission, in 10 missions) in the same files;
  **28 story FMVs** (RENDER1..27 + 28 = credits) + 2 recap movies (RENDER97 disc 1 / RENDER98 disc 2) + non-story RENDER0 /
  96 / 99; **25 XA speech tracks** (XABNK01..04) tied to in-engine cutscenes; 19 mission voice banks in VOICES2.BLK.
- **Key technical finding:** D2's in-engine cutscenes AND its chase targets are *pad-input replays* run through D2's car
  physics (`cutscene.c LoadCutsceneToReplayBuffer`, `TriggerChase`). Those cars are `CONTROL_TYPE_CUTSCENE` = **infinite
  mass** in car-car collisions (`handling.c` CheckCarToCarCollisions lines 586-587), so their paths depend only on their
  pad stream + the static world. Our D2 cities are scaled x1.32, so the streams cannot be fed into Driver 1's physics; they
  must run on a **D2-unit mirror** (as C129 does) with D2's own StepOneCar (`wheelforces.c`, which is Driver 1's lineage:
  `AddWheelForcesDriver1`) and be written kinematically into Driver 1 car slots.
- **FMV good news:** D1 NFMV and D2 FMV streams are the same format (320x176, MDEC v3, 5 sectors / frame, XA 18.9 kHz
  stereo 4-bit). D2's player is `FMV\FMV.EXE`, loaded at 0x800FF800 and `Exec`'d exactly like Driver 1's `NFMV\NFMV.EXE`
  (D1 PlayMovie 0x8006D610 vs REDRIVER2 `fmvplay.c PlayRender`); D2's adds subtitles (SBN), recap cut-offs and credits.
- **Recommended architecture:** the REDRIVER2 mission engine as **one C core, two builds** (host plugin now, mipsel build
  kept compiling for M8), exactly the pattern of C129 / C204 / C237. Per-mission guest data is small (mission <= 5.8 KB,
  in-engine cutscene entry <= 6.2 KB, chase route <= 9.1 KB).
- **U1 =** main-menu row + mission select (all 37) + D2 mission shell + interpreter core + minimal HUD + **M1 "Surveillance
  tip off" finishable end-to-end**, with the mission test harness (tiers 1-3) built and proven on M1.

---

## 1. Inventory of Driver 2's Undercover story

### 1.1 Missions (from MISSIONS.BLK headers / targets / scripts; names = `mission.c MissionName`)

Legend: foot = starts on foot (`type & 2`, `mission.c LoadMission`); timer in s; cops = max cop cars (0 = none);
chase13 = 13 recorded chase routes (one picked at random per try, `GetRandomChase`); lead = LEAD AI route
(`leadai.c`, D2's LEAD.BIN overlay); ev = mission events triggered (`event.c`); cut = in-engine cutscenes (sub 0/1).

| # | Name | City | Time / weather | Type (from targets + script) | Special features |
|---|---|---|---|---|---|
| 1 | Surveillance tip off | Chicago | day | on-foot start, get a car, timed drive (30) | 3 parked cars, 2 points; cut 1 (Tanner walks) |
| 2 | Chase the witness | Chicago | day | chase (chase13) | train event 0 at the end; cut 2 |
| 3 | Train pursuit | Chicago | day | follow the El train (event 1), timed (120) | event-target; cut 1 |
| 4 | Tailing the drop | Chicago | day | tail (chase13), "too close" / "lost him" | proximity bar; cut 2 |
| 5 | Escape to the safehouse | Chicago | day | getaway + lose the tail, timed (220) | 2 cop targets, felony set; cut 1 |
| 6 | Chase the intruder | Chicago | day | on-foot start, chase (chase13) | event 4, doors locked; cut 2 |
| 7 | Caine's compound | Chicago | day | on-foot start, escape, timed (170), cops 2 | 9 cars + 2 multi-car groups, gate events 2, "find another route"; cut 2 |
| 9 | Leaving Chicago | Chicago | night / rain | timed drive (210), cops 2, escort Jones | event 4 (train); cut 2 |
| 10 | Follow up the lead | Havana | day | tail (chase13) | doors locked; cut 2 |
| 11 | Hijack the truck | Havana | day | steal truck (driver escapes), deliver, cops 4 | escort, garage events 2; cut 1 |
| 13 | Stop the truck | Havana | day | chase + steal a bomb-throwing truck, deliver | bombs (`bomberman.c`), garage events; cut 1 |
| 14 | Find the clue | Havana | day / wet | on-foot start, timed (420), check 5 cars | lead AI (332 junctions); cut 1 |
| 15 | Escape to ferry | Havana | day / rain | getaway, cops 2, reach the ferry | ferry event 0 + camera event; no cut |
| 16 | To the docks | Havana | dusk | timed drive (220), cops 2 | 7 cars; cut 1 |
| 17 | Back to Jones | Havana | night | on-foot start, timed (150), cops 2 | enter Jones' car; cut 1 |
| 18 | Tail Jericho | Havana | night | tail, don't get seen (chase13) | doors locked; cut 2 |
| 19 | Pursue Jericho | Havana | night | on-foot start, chase + stop him (chase13) | command 0x1000082 (unhandled in REDRIVER2 too); cut 1 |
| 20 | Escape the Brazilians | Havana | dawn | getaway, cops 2 | events 2; no cut |
| 21 | Casino getaway | Las Vegas | night | on-foot start, getaway, timed (165), cops 2 | event 5; cut 2 |
| 22 | Beat the train | Las Vegas | day | timed race (45) vs train | train event 0 with 9 carriages (`event.c`); cut 1 |
| 23 | Car bomb | Las Vegas | day | on-foot start, drive a bomb car (detonator countdown 180) | bomb timer flags 0x2000, explosion; cut 1 |
| 24 | Car bomb getaway | Las Vegas | day | on-foot start, getaway, timed (120), cops 2 | no cut |
| 25 | Bank job | Las Vegas | day | on-foot start, timed (140), getaway | events 6/5/6, 3 cop targets; cut 2 |
| 26 | Steal the ambulance | Las Vegas | dusk | chase + steal (chase13), cops 4 | ambulance siren (`cars.c` mission 26), driver escapes; cut 1 |
| 27 | Stake out | Las Vegas | day | timed (210), cops 2, stay with Jones | 7 cars; cut 1 |
| 28 | Steal the keys | Las Vegas | dusk | on-foot start, timed (240), chase | lead AI (184 junctions); cut 1 |
| 29 | C4 deal | Las Vegas | night | on-foot start, timed (180), cops 2 | cut 2 |
| 30 | Destroy the yard | Las Vegas | night | on-foot start, timed (150), bombs, cops 2 | events 4/1/2/3, BombTimer, explosions; cut 1 |
| 31 | Bus crash | Rio | day | on-foot start, steal the bus, timed (360) | 9 cars; cut 1 |
| 32 | Steal the cop car | Rio | dusk / rain | timed (100), steal a cop car | events 6/5; cut 1 |
| 33 | Caine's cash | Rio | night / rain | chase the limo, timed (120), cop targets | player model 0; cut 2 |
| 34 | Save Jones | Rio | day | on-foot start, chase + wreck (lead AI 279), timed (240) | cut 1 |
| 35 | Boat jump | Rio | dusk | on-foot start, timed (170), drive onto a ship, set detonators | 5 boat points, events 0-3, BombTimer, camera event; cut 1 |
| 37 | Jones in trouble | Rio | day | timed (170), cops 2, run into the cabin (on foot) | cut 1 |
| 38 | Chase the gunman | Rio | day | on-foot start, ram him off the road (chase13) | cut 1 |
| 39 | Lenny escaping | Rio | day | on-foot start, timed (100), cops 2 | cut 1 |
| 40 | Lenny gets caught | Rio | day | follow the helicopter, cops 2 | event 7 (chopper) + `MISSIONS\PATH40.0` heli path; no cut |

Counts: on-foot starts 18; timed 24; missions with cops 19; chase13 10 (2, 4, 6, 10, 11, 13, 18, 19, 26, 38); lead AI 3
(14, 28, 34); mission events 15 missions. Player car = city model 1 in 27 missions (others 0 / 2 / 3 / 4). Every
mission has messages for wrecked / out of time / drowned / complete in its string block. Script commands used (all in
`mission.c MRCommand`): PlayCutscene, ShowPlayerMessage, TriggerEvent, SetDoorsLocked, SetPlayerFelony, SetStealMessage,
MultiCarEvent, SetCameraEvent, BombTimer, Timer counter on / off, CompleteAllActiveTargets, threads, SetMissionComplete;
plus 0x1000081 (M23, M30) and 0x1000082 (M19) which REDRIVER2 also ignores. SetRaining / AwardPlayerCheat are not used
by the story.

### 1.2 Cutscenes

**In-engine (CUT files):** `REPLAYS\CUT<n>.R` (n < 21) / `REPLAYS\A\CUT<n>.R` (n >= 21), identical on both discs
(`cutscene.c SelectCutsceneFile`). Each file = `CUTSCENE_HEADER` (15 entries offset / size): sub 0-1 = the mission's
in-engine cutscenes, sub 2-14 = the 13 chase routes. Each entry = `REPLAY_SAVE_HEADER` + streams (`STREAM_SOURCE`:
car / pedestrian, model, palette, start position, damage) with run-length pad records + `PLAYBACKCAMERA` list + PING
buffer (civ car spawns). Per city: Chicago 13, Havana 10, Las Vegas 12, Rio 9 cutscenes. Characters: ped model 0 (Tanner
model, palettes 0-3 = Tanner / other characters), model 1 (OTHER_MODEL), model 2 (OTHER_SPRITE). Car streams use city
models 0-4 and specials 9 / 10 / 11. Played by `cutscene.c` TriggerInGameCutscene / HandleInGameCutscene /
CutsceneCameraChange, `director.c` SetPlaybackCamera, `camera.c`, sounds `mc_snd.c` DoCutsceneSound (forced idles /
sirens per mission) + `RequestXA`.

**FMV (STR, FMV\<n/10>\RENDER<n>.STR + .SBN subtitles):** disc 1 RENDER1-15 (+0, 96, 97 recap, 99); disc 2 RENDER16-28
(+0, 96, 98 recap, 99). Names (`Frontend/FEmain.c CutSceneNames`): 1 Red River, 2 The morgue, 3 The witness, 4 Lenny's
apartment, 5 The Cuba connection, 6 The intruder, 7 Meeting Caine, 8 Leaving town, 9 Looking for a lead, 10 Moving out,
11 Watching the truck, 12 Rosanna Soto clue, 13 The dockyard, 14 The hit, 15 Seizing Jericho, 16 Vasquez in Vegas,
17 Trading Jericho, 18 Bank job, 19 The pool hall, 20 Caine's warpath, 21 Caine in Rio, 22 Warning Jones, 23 The
shootout, 24 Lenny's getaway, 25 Lenny gets it, 26 Back in Chicago, 27 Vasquez meets Caine, 28 Credits. RENDER0 / 96 / 99
are outside the ladder (intro / extras / logo: to verify in U4). SBN = u32 count + 44-byte records (timing words + 32-char
line). Recap = RENDER97/98 cut at `glaunch.c RecapFrameLength[chapter]`, played only on Continue.

### 1.3 Dialogue, voices, subtitles, music
- **FMV speech** = XA inside the STR; **FMV subtitles** = SBN files (only FMV has subtitles on the disc; REDRIVER2's XA
  subtitles are a PC addition).
- **In-engine cutscene speech** = 25 XA tracks in `XA\XABNK01..04.XA` (8 channels each), mapping `mc_snd.c xa_data[]`
  {delay, bank, track, mission, cutscene}: bank 0 → missions 1, 2, 3, 4, 9, 10, 13, 14; bank 1 → 18 (cut 1), 22, 23, 25,
  26, 27, 28, 29 (cut 1); bank 2 → 29, 30, 31, 32, 34, 35, 37, 39; bank 3 → 33 (cut 1). Same files on both discs.
- **In-mission speech** (Jones / Jericho / mission phrases, `gamesnd.c MissionSay`, `JerichoSpeak`, `LoadLevelSFX`) =
  VOICES2.BLK banks 19 (Jericho), 20 (Jones), 44 (countdown), 45-63 (one per mission family, see `gamesnd.h`), cop
  phrases 29-43 (`CopSay`), Havana / Vegas extras 64 / 65. We already read VOICES2.BLK at setup (car sounds, sirens).
- **Music:** the city's D2 XM tune (MUSIC.BIN) with the chase cue (`gamesnd.c FunkUpDaBGMTunez`) — already in the project
  (C120 / C246). Mission-specific: none beyond the city tune + chase cue.

### 1.4 Mission flow and branching (`glaunch.c`)
- `MissionLadder[]`: 68 steps (27 FMV, 37 MISSION, 3 RECAP markers, 1 CREDITS), each with a disc bit. Story is **linear** (no branches,
  unlike D1): FMV 1, 2 → M1 → M2 → M3 → FMV 3, 4 → M4 → … → M40 → FMV 25, 26, 27 → credits (render 28) → cheat 5 unlocked.
  Up to 4 FMVs are queued and played in one FMV.EXE run.
- **Fail → retry:** pause / game-over menu Restart = same mission, `NewLevel = 0` (no level reload), new random chase
  (`GetRandomChase`); Quit → frontend. **Complete** → `GAMEMODE_NEXTMISSION`: the player's car (model, damage, position)
  and up to 6 other cars are carried into the next mission (`MissionEndData` → `MissionStartData`, `mgeneric.c
  StorePlayerPosition` / `RestoreCarPosition`).
- **Disc 1 vs 2:** `CheckForCorrectDisc(step.disc)`; on our PC build both images are already inputs (no swap prompt).

### 1.5 Save / progress
`loadsave.c SaveGameData`: `GAME_SAVE_HEADER` = magic 0x54876421 + `gMissionLadderPos` + `MISSION_DATA` (carried cars);
`gFurthestMission` (in the config / profile) unlocks the frontend's Replay Mission list and the FMV viewer.

### 1.6 Frontend pieces
- D2 main menu → Undercover → New game / Load game / **Replay mission** (`FEmain.c MissionSelectScreen`: per-city pages,
  only missions <= gFurthestMission) + FMV viewer (`CutSceneNames`).
- Mission title on the loading screen (`loadview.c DisplayMissionTitle`), city loading pictures `GFX\LOADCHIC / LOADHAVA /
  LOADVEGA / LOADRIO.TIM`, "please wait" between FMVs.
- In-game HUD (`overlay.c`): timer (`HandleTimer`), damage bar, felony bar, target-car damage bar, **proximity bar** for
  tails (`DrawProximityBar`), messages (`SetPlayerMessage`, `pres.c PrintString`), 3D target arrow and stop zone
  (`targets.c Draw3DTarget / DrawStopZone`), minimap blips (`overmap.c`), 3-2-1-go (`Handle321Go`), game-over / complete
  menus (`pause.c`, `mission.c HandleGameOver / SetMissionComplete / SetMissionFailed`).

### 1.7 REDRIVER2 files that implement it
`mission.c` (LoadMission, HandleMission, HandleMissionThreads, MRCommand / MROperator / MRFunction, MRProcessTarget,
MRCreateCar / car requests, Swap2Cars, timers, game over), `mgeneric.c` (car carry-over), `glaunch.c` (ladder, game
start, restart / next mission), `cutscene.c` + `cutrecorder.c` + `replays.c` (streams, chases, pings), `director.c` +
`camera.c` (playback cameras), `fmvplay.c` + FMV.EXE (movies), `xaplay.c` + `mc_snd.c` (XA, cutscene sounds),
`gamesnd.c` (speech, sirens, music cue), `leadai.c` (LEAD AI), `pathfind.c` (cop path AI; PATH.BIN), `cop_ai.c` +
`felony.c` (cops, felony), `pedest.c` (Tanner, characters, escaping drivers), `event.c` (trains, ferry, gates, chopper,
ship, bombs), `bomberman.c` + `job_fx.c` + `debris.c` (bombs, explosions), `overlay.c` / `targets.c` / `overmap.c` /
`pres.c` (HUD), `pause.c` (menus), `loadsave.c` (saves), `Frontend/FEmain.c` (Undercover menu, mission select).

---

## 2. What the project already has vs. what is missing

| Need | Have (where) | Missing / gap |
|---|---|---|
| D2 cities day / night / dawn / dusk / rain | all 4 D2 cities, Day + Night levels, weather + dawn / dusk (C174, D2 formulas) | "wet" (M14), per-mission time set at launch (plugin parse override exists: wx_apply / variant_parse) |
| Start position / car / on-foot start | C156 start points from MISSIONS.BLK headers, C157 car packs (any car), C204 on foot (get out / in, doors-locked rule, drowning, Tanner draw, sounds) | on-foot START (spawn as Tanner), `SetDoorsLocked` binding, mission-specific player car + colour |
| Traffic / cops | C129 D2 civ AI, C261 D2 cop ping + lanes, C237 D2 cop pathing (pathfind.c = PATH.BIN logic), C246 chase music | per-mission cop settings (min / max / speed / power, `gDontPingInCops`, roadblocks), `SetPlayerFelony`, D2 felony rules (`felony.c`) |
| Events | C235 bridges, C240 El trains + Ferris wheel + boats (free-roam set, partial) | mission events: train target (M2/3/9/22), gates / garage doors (M7/11/13/20), ferry (M15), chopper (M40), ship (M35), yard bombs (M30), camera events |
| Mission script interpreter | **none for D2** (D1 has its own MISSION.BLK opcode parser, hooked as mission_parse_entry; different system) | port `mission.c` whole (threads, targets, timers, messages, car requests) |
| Mission target cars | car slots, D2 models, specials (C42), PingIn (C129 / C208) | MRCreateCar into D1 slots, steal / escape / proximity / chase / bomb targets, Swap2Cars, escaping drivers (C228 has a D2 escaping driver) |
| Chase / cutscene cars | C129 D2-unit mirror + controller writing D1 cars | **D2 car sim core** (StepOneCar on the mirror) for replay streams; PADRECORD stream reader; infinite-mass rule |
| LEAD AI | — | port `leadai.c` (2.8 k lines) on the C129 road blob |
| In-engine cutscene director | Driver 1 has its own replay / film director (REPLAY.BLK cutscenes + CUTS.XA for D1's story) and camera code | D2 PLAYBACKCAMERA → D1 camera, D2 streams (cars + characters), PING buffer, skip, letterbox; characters other than Tanner (OTHER_MODEL / OTHER_SPRITE + palettes) |
| HUD | D1 timer, damage / felony bars, D1 message text, our minimap (C154), host primitive drawer (C204 Tanner) | proximity bar, 3D target arrow / stop zone, target-car damage bar wiring, D2 message timing / priority |
| FMV | D1 runs NFMV.EXE (same stream format as D2) | D2 STR on the virtual disc (raw Form 2 sectors incl. XA), FMV.EXE or NFMV + SBN subtitles, recap cut-offs, credits |
| XA voices | runtime plays D1's XA (CUTS.XA etc.) | XABNK01-04 from the D2 image, `xa_data` mapping, cutscene timing |
| Reading D2 data | Option A: D2 images registered as inputs; setup reads them (psxiso.py); runtime serves files past the image end | runtime streaming of D2 FMV / XA (too big to package: ~800 MB STR) → read the D2 images directly at runtime (host-only) |
| Save / progress | D1 memcard saves (Undercover, scores), C181 score blocks in card tails | own D2-Undercover save (ladder pos + carried cars + furthest mission) |
| Menu | C213 / C157 / C206 frontend tables relocated by the plugin, FRONTEND row tables / drawn lists / BLNK wipe known | main-menu row "Undercover (Driver 2)", mission select screen, later New / Continue / Load / Replay mission |
| Replays / determinism | C188 / C190: D2 cities replay bit-exact; runner c190_replay | mission core must be a pure function of game frames + pad (no host time) so Driver 1 replays (= golden runs) stay exact |
| Tests | runner (216 tests), MCP tools (pose / drive / press / read_ram / write_word / wait_word / screenshot / audio) | mission status block + u2 tests (logic / bot / golden), mission bot |

---

## 3. Architecture

### 3.1 Options
- **A. Host-side core (recommended now).** REDRIVER2's mission engine (`mission.c`, the cutscene / chase stream player,
  `leadai.c`, the HUD pieces, the ladder) compiled as a plugin module `chicago/u2/` with D2's types (reusing c129's
  compat layer + c204's Tanner core + c237's pathfind), running at existing entry hooks: GlobalTimeStep entry 0x8001BAC0
  (mission threads, targets, car requests, streams before physics), post-physics FUN_8004C15C (kinematic writes of
  stream cars, as C129), ped draw list FUN_8005DB30 (characters, arrow, bars, as C204), D1 mission parse (launch
  overrides). D1 runs a **"D2 mission shell"**: the D2 city's Take a Ride script (virtual CITY 3, Q68) with D1's own
  mission logic idle; all mission rules come from the D2 core.
  **The same source builds for mipsel** (as C129 / C204: integer-only, no libc), size-checked in every step = the M8 path.
- **B. Guest overlay now (mipsel in main RAM).** Blocked today: the C129 RAM survey found no ~50 KB window in D2 cities
  (cell objects / carry / specials / surface already in mod memory). The mission core is ~30-40 KB code + ~25 KB per-mission
  data. Revisit after the M8 RAM diet.
- **C. Translate D2 scripts to D1 MISSION.BLK opcodes.** Rejected: D1's opcodes are a flat setup list with D1 mission
  types; D2's threaded bytecode, chase streams, lead AI, events and characters have no D1 equivalent.

### 3.2 Stream cars (cutscenes + chases) — the central design
D2 cars with `CONTROL_TYPE_CUTSCENE` re-simulate recorded pad input with D2's physics and are infinite mass against
other cars, so a faithful result needs only: the pad stream, the start state, D2's StepOneCar with the car's D2 handling
(LCF / C165 data, D2 gravity C267 in D2 units) and D2's static world (surface + building collision) **in D2 units**. Plan:
run a small **D2 car sim core** on the C129 D2-unit mirror (positions = (D1 - offset) / 1.32), step it once per game
frame, write position / matrix / velocities x1.32 into the D1 car after physics (C129's kinematic write), and give the D1
car "immovable" collision so the player bounces off it like in D2. World collision on the mirror: D2 surface (C37 asset,
already host-side) + D2 building boxes (from the D2 LEV at setup, as C237 reads obstacles). A **host harness** runs every
stream offline at setup (130 chases + 44 cutscenes) and checks it ends near the mission's next target / train / point,
never goes through buildings, and is identical run-to-run = the regression oracle (no D2 binary needed).
M8: the same sim as guest code (D2 did exactly this on a PS1); pad streams are tiny, baked keyframes would not be.

### 3.3 FMV
Preferred: **D2's own FMV.EXE** read from the user's D2 image, loaded at 0x800FF800 and `Exec`'d with D2's
`RENDER_ARGS` (subtitles, recap length and credits handled by D2's own code); the runtime presents the D2 images as
read-only extra sectors (raw Form 2 incl. XA subheaders) and redirects `\DRIVER2\FMV\...` lookups (directory-record
overlay, as for chicago.lev). Fallback: Driver 1's NFMV.EXE (same format) + a host subtitle overlay from the SBN files.
Host-only (M8): the image splice. PS1 path: a disc-swap prompt to the original D2 disc for FMV / XA (paths and files are
the original ones; D2 itself swaps discs), or a multi-disc build.

### 3.4 Keeping Driver 1 bit-exact (C61) and D1's Undercover untouched
- Everything is gated by one guest flag **U2_ACTIVE** set only by the new menu row (cleared on return to the frontend)
  plus a development switch `CHI_U2` (default OFF until each step is approved; "untested edits default off").
- No change to D1's MISSION.BLK, MLADDER.PSX, REPLAY.BLK, CUTS.XA, its saves or its menu rows; the new row is added
  beside them. Exe words, if any, are guarded (old bytes when the flag is 0), as C204 / C267 do.
- Regression per step: runner undercover_interview, a D1 Undercover first-mission run, c190_replay Miami + one D2 city,
  c213_menu (menu layout), D1 Take a Ride smoke.

### 3.5 Memory / VRAM budget
- Guest RAM per mission (D2's own layout): mission <= 5.8 KB, two resident cutscenes <= 12 KB, one chase <= 9.1 KB,
  replay pad buffers; host state (mirror, sim, threads) in plugin memory (host-only row).
- Cars: up to ~16 targets in a mission (M7: 9 cars + 2 multi-car groups) + traffic + cops: check the D1 slot budget per
  mission; D2's own caps: 1 player + 14 civ + 4 cops + mission cars within 20 (`mission.c` maxCivCars etc.).
- Models / VRAM: D2's `residentModels[5]` per mission (city models + one special 9 / 10 / 11) matches our six resident
  models (C42 r3 b) + specials; extra VRAM: character textures (OTHER_MODEL / OTHER_SPRITE), the 3D arrow, bomb / explosion
  sprites, the chopper / ship event models (LEV event models), mission fonts (D1's font is used). Check per city against
  the C177 VRAM survey; FMV takes VRAM wholesale (D1's player already does).
- CPU: one more sim per stream car (<= 7) is small next to C129's per-car controller.

### 3.6 Host-only list (M8, to add to NOTES when built)
The mission core + mirror + stream sim + lead AI in the plugin (PS1 path: the mipsel build in a main-RAM overlay after the
RAM diet); MISSIONS.BLK / CUT files packaged from the D2 images at setup (PS1 path: files in the built image); D2 image
splice for FMV / XA (PS1 path: disc swap or extra disc); the menu tables written by the plugin (PS1 path: FRONTEND cave /
disc patch, as C157 / C213); the save handled host-side if chosen (PS1 path: an own memcard file via MCARD.BIN routines).

---

## 4. Gated steps (each needs the user's go; one probe per step; no estimates)

Test rule for every step (user 08.11.): **a mission counts as done only when its runner test finishes it**, and its
fail / retry paths pass. Status per mission lives in `chicago/devtools/u2/status.json` (written by the runner) and is
shown in the mission select (✓ finishable / … in progress).

### Mission test harness (built in U1, grows each step)
- **Status block:** the core mirrors its state into a small guest-visible block (mission state running / complete /
  failed + reason, current message id, timer, per-target flags, stream frame) read with `read_ram` / `wait_word`.
- **Runner test `u2_mission`** (`MISSION=n`, `MODE=logic|bot|golden`, `FAIL=…`), on a devtest copy:
  1. **logic** (every mission): start from the mission select, then satisfy each objective in script order by posing the
     player / Tanner at point targets, entering target cars, pushing a target's damage over its limit, keeping tail
     distance by posing behind the stream car; checks the message sequence, cutscene triggers and "complete".
  2. **bot** (finishability with real physics): a player autopilot = Driver 2's own CivControl / route code (C129 core +
     C237 pathfind) driving the player car to the active target; chase / tail = follow the stream car's own trajectory
     (known from the sim) with a lag / distance band; on-foot legs = walk Tanner to the car / point (C204 runner helpers).
     It measures the slack (time left, distance margins) = the balance check for the x1.32 world.
  3. **golden** (regression): the first passing bot (or a human run through the MCP tools) is saved as a Driver 1 replay
     (pad record); after every change it is re-run and must end "complete" bit-exact (requires a deterministic core:
     no host time, D2's Random2 on game frames, as C188).
  4. **fail paths:** timer runs out, wreck (damage poke), drown (pose into deep water), mission-specific (lose the target,
     too close / seen on a tail, target escapes, cops), then **Retry** from the game-over menu → the mission restarts
     clean (new random chase) and logic passes again; **Quit** → back to the mission select.
- Scaling: the targets / script summary from `d2_missions.py` generates each mission's objective list for logic mode;
  bot mode needs only per-type behaviours (point, car-enter, chase, tail, escape, event-follow, on-foot); golden runs
  accumulate one per mission (37) + a full-ladder run in U8.

### U1 — Menu entry + mission select + first mission end-to-end (no cutscenes)
- **Scope:** main-menu row "Undercover (Driver 2)" beside Undercover (D1 FRONTEND row table / drawn list relocated, BLNK
  wipe as C213); its screen = **mission select with all 37 missions** (city pages like D2's Replay Mission screen, names
  from the D2 disc text, ✓ / … status), every mission launchable without progress (U1 says which features are still
  stubbed). D2 mission shell launch (city, time / weather, start, car + colour, on-foot start, cops settings, max damage).
  Core: `mission.c` LoadMission (from the packaged MISSIONS.BLK), HandleMission, HandleMissionThreads, MRCommand /
  MROperator / MRFunction, MRProcessTarget for point + car (enter / steal) targets, timers, messages, SetMissionComplete /
  Failed, HandleGameOver; PlayCutscene = logged no-op. HUD: messages, timer, 3D target arrow, minimap blip. End: D1's
  complete / game-over menu with D2's reason text, Retry / Quit. Harness tiers 1-3 + fail paths on **M1 "Surveillance tip
  off"** (on foot → get a car → reach the point within 30 s; no cops, no chase).
- **D2 functions:** `mission.c` (above), `mgeneric.c` start setup, `targets.c Draw3DTarget`, `overlay.c` timer,
  `pause.c` / `HandleGameOver` texts, `Frontend/FEmain.c MissionSelectScreen` layout.
- **Risks:** main-menu space for one more row (fallback: a two-row page "Driver 1 / Driver 2" inside Undercover); D1's game
  over / restart path re-entering the shell cleanly; the 30 s timer in the x1.32 world (first balance measurement).
- **Test:** u2_mission M1 logic + bot + golden, FAIL=timer / wreck / drown + retry; regression set of 3.4.
- **User checks:** the menu row and mission list look right; M1 plays like D2 (start on foot, timer, messages, finish);
  retry / quit behave.

### U2 — Chicago mission coverage (M2-M7, M9)
- **Scope:** D2 car sim core + chase streams (M2, M4, M6) with the offline harness; tail rules + proximity bar (M4); lose
  the tail / felony / per-mission cops (M5, M7, M9); mission events: El train targets (M2, M3, M9 via C240's trains),
  compound gates + multi-car (M7); SetDoorsLocked (C204), car carry-over not yet (missions start fresh). Mission bot gains
  chase / tail / escape behaviours.
- **D2 functions:** `cutscene.c TriggerChase`, `replays.c` stream reading, `wheelforces.c StepOneCar` /
  `handling.c` (sim core), `mission.c` proximity / chase / escape branches, `overlay.c DrawProximityBar`, `felony.c`,
  `cop_ai.c` settings, `event.c` mission events for Chicago.
- **Risks:** stream sim fidelity (world collision on the mirror), C240 train placement still unconfirmed, cop counts.
- **Test:** u2_mission logic + bot + golden for all 8 Chicago missions; stream harness: 39 Chicago chase routes clean.
- **User checks:** each Chicago mission finishable; chases look like D2 (same routes), tail bar, cops.

### U3 — In-engine cutscenes (system + Chicago's 13)
- **Scope:** cutscene player: streams (cars via the sim core, characters via C204's Tanner core driven by pad records,
  OTHER_MODEL / OTHER_SPRITE characters + palettes), PLAYBACKCAMERA → D1 camera, PING buffer → C129 PingIn, letterbox,
  skip (pause menu), destroy / restore player, DoCutsceneSound, XA speech (XABNK from the D2 image, `xa_data`).
- **D2 functions:** `cutscene.c` (Trigger / Handle / Draw / CameraChange / LoadCutsceneToReplayBuffer), `director.c
  SetPlaybackCamera`, `camera.c`, `pedest.c` (cutscene peds), `mc_snd.c`, `xaplay.c`.
- **Risks:** non-Tanner characters (models / textures not built yet), camera mapping, XA from the second image.
- **Test:** runner u2_cutscene per cutscene (no stall, streams end, camera returns, sound); screenshots for the user.
- **User checks:** Chicago's cutscenes look and sound like D2.

### U4 — FMV, voices, story flow, saves
- **Scope:** the ladder (`glaunch.c` MissionLadder / State_MissionLadder: FMV queues, recap on Continue, credits, cheat
  award), FMV via D2's FMV.EXE (or NFMV + SBN), mission voices (VOICES2 mission banks, MissionSay / JerichoSpeak /
  CopSay), car carry-over (`mgeneric.c`), the Undercover (Driver 2) menu: New game / Continue / Load / Replay mission
  (+ the U1 select as decided in Q1), the save (Q2), disc-2 content from the second image.
- **Risks:** raw Form 2 sector splice in the runtime; FMV.EXE under the recomp runtime (D1's NFMV.EXE path is the model);
  memcard format.
- **Test:** runner u2_ladder (new game → FMV skip → M1 complete → next step; save → load → continue → recap), FMV smoke
  per render (starts, plays, returns), subtitle display.
- **User checks:** story order, FMVs with subtitles, save / continue.

### U5 — Havana (M10, 11, 13-20) + its 10 cutscenes
`leadai.c` (M14, LEAD route data from the mission), steal / escape targets with fleeing drivers (C228), bomb-throwing
truck (`bomberman.c`), garage / ferry / camera events (`event.c`), night / dawn / dusk / rain / wet. Tests as U2 + U3.

### U6 — Las Vegas (M21-M30) + 12 cutscenes
Train race (9 carriages), detonator car + bomb countdown + explosions (`job_fx.c`, `debris.c`), ambulance siren, yard
destruction events, lead AI (M28). Tests as U2 + U3.

### U7 — Rio (M31-35, 37-40) + 9 cutscenes
Bus, cop-car steal, limo, hitman (lead AI M34), ship / boat points + detonators (M35), helicopter event + PATH40.0 (M40).
Tests as U2 + U3.

### U8 — Full campaign pass + M8 audit
Full-ladder golden run (all 37 in order with saves, FMVs skipped by the runner), credits, final polish list, host-only rows
in NOTES, mipsel sizes of every core module vs the RAM plan.

---

## 5. Top risks
1. **Stream cars (chases + cutscenes) in a x1.32 world.** They need D2's physics on a D2-unit mirror with D2 world
   collision; any mismatch makes chase routes drift into walls. Mitigation: infinite-mass rule means a pure, testable
   function of (stream, world); offline harness over all 174 streams before shipping a city.
2. **Balance / finishability.** Player physics are Driver 1's while distances are x1.32: D2 timers (30 s in M1, 45 s in
   M22), tail distances and chase speeds may not fit. Mitigation: the bot measures slack per mission; any scaling of
   timers / radii is a rule beyond D2 and goes to the user.
3. **Breadth of D2 subsystems.** Characters other than Tanner, mission events (trains, ferry, ship, chopper, bombs), lead
   AI, FMV image splice: each is a sizeable port. Mitigation: city-by-city steps, logic-mode tests for every mission from
   U1 so blockers show early; D1 stays bit-exact behind U2_ACTIVE.

---

## 6. Questions for the user (max 3, each with a recommendation)
1. **Mission select after the full story exists (U4):** (A) normal play gets D2's own "Replay mission" list (only finished
   missions, as in D2) and the open-everything select moves to a cheat / developer option; (B) all missions always open;
   (C) remove it. **Recommendation: A** (D2-authentic for players, the test select stays one switch away).
2. **Progress save:** (A) its own memory-card save file "Undercover (Driver 2)", separate from Driver 1's Undercover
   save (PS1-native); (B) share Driver 1's Undercover slot. **Recommendation: A** (no risk to D1 saves, both stories can
   be in progress).
3. **Our extras inside D2 missions:** (A) D2 missions run with D2's rules exactly: the mission's own car, on foot exactly
   where D2 allows, D2 cops / traffic; visual options (renderer, Extra draw) stay usable, gameplay extras (Nightmare,
   Ping pong, car select, other cheats) are off in story missions; (B) allow the extras too. **Recommendation: A**
   (missions are balanced and tested against D2's rules; extras can be opened later per feature).
