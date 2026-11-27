# Findings: fun facts and curiosities (Driver 1 / Driver 2)

Interesting things found while working on the project that have no or very little information online.
Not roadmap work: noted here to trace back later. Each entry: what it is, how we know (evidence), where the files are.
(User, 2026-10-13: "for future findings like this ... we should just note it somewhere".)

## F1. FLAT.LEV: an unused flat test ground on the Driver 1 disc (2026-10-13)

**What it is.** Driver 1 (PS1, NTSC-U SLUS-00842) ships 8 level files in `DRIVER/LEVELS`. They are MIAMI, FRISCO, IVIEW, LA, FLAT,
NEWYORK, TRAIN and CREDITS. FLAT is the only one the game never loads. It is level-table entry 4 (`0x80086EC0`, per-level name
"Flat" at `0x80086EE0`), and nothing in the retail game sets CITY to 4.

**What's in it** (offline export with DriverLevelTool, rendered top-down + 3D: `findings/flat_layout.png`):
- tiny: 159 objects, ~7,800 vertices, ~6,400 faces (Chicago converted: ~848,000 faces);
- completely flat: height range ≈ 0;
- one closed square road loop, plus about a dozen scattered pieces (flat tiles, small boxy building/car-park fragments);
- road data: 68 roads, 180 junctions; 54 texture pages; no mission start position.
Looks like a developer test ground for driving on flat ground: a closed loop to lap plus a few test objects.

**What it lacks** (why it can't load as a map):
- no car set: no LOADTIME lumps 25 (car palettes), 22 ×4, 28 (car models);
- none of the engine models every playable level has: SKY01-04, CLEANWHEEL/FASTWHEEL/DAMWHEEL, HUBCAP1, ped heads;
- its model-names lump does not parse as names.

**How we know it's never used:**
- EXP traced every menu route's mission number, CITY and the LEV file read: Take a Ride 0x78/7A/7C/7D, Interview 0xAE, Car park training 0xAD, Desert training 0xAA, Cheats > Credits 0x7F. None reads FLAT.LEV.
- Forcing it via LA's Take a Ride script (CITY opcode → 4) crashes at level start. With IVIEW's car set added it hangs instead (Infrastructure bisect, 13.10.).
- Story-mission scripts beyond the 124-entry MISSION.BLK index were not all scanned, but nothing points to FLAT.

**Online:** no mention found. Checked: almarsguides GameShark lists v1.0/1.1, Unseen64 Driver beta page, Driver Madness LEV threads, web searches.

**Details:** chicago/research_day_music.md (FLAT sections), WORKLOG 13.10. 19:4x-20:3x. The user decided (13.10.) not to make it playable. It was removed from the map selector and the roadmap.

## Related small facts (same investigation)
- The credits city (CREDITS.LEV, which we call "Newtown") is reached in the retail game only via **Cheats > Credits** (mission 0x7F, CITY 7, start 19494,16219). Wikipedia names it **Newcastle** (Reflections' home town) and says it's reachable on PS1 with a cheat device.
- **Interview** (Undercover > New Game, 0xAE) and the **Car park training** (0xAD) use the same map file, IVIEW.LEV. The Desert training (0xAA) uses TRAIN.LEV.
- Take a Ride mission numbers 0x79 and 0x7B are unused. The Take a Ride scripts differ only in the CITY operand (word 5) and the start position/heading (words 12-15).

## Driver 1 (PS1): three unused beta player cars in IVIEW.LEV (Polish, 31.10.)
- IVIEW.LEV (the Interview / garage test level) lump 28 entries 6, 7, 8 are car models that appear nowhere else on the disc:
  105-127 vertices, 190-201 polygons, each with a damage model, the size of the city player cars, but no shared vertices
  with any of them. Their texture pages (62-63, 72-75) are listed in the level's TEXINF table with the names of the
  final cars' paint sets ('1' set 1BON_DM1.., '5' set 5BCK1DM1..) but the level ships no texels for them, and every polygon
  names detail 0 (beta texturing). Their UVs follow the final player-car page template, so the '1' set (Miami's Cutlass,
  pages 75 / 76) and the '5' set (San Francisco's choice 1, pages 61 / 62) texture m06 / m08 cleanly; m07 has no named set.
- They sit on their origin (y -272..-40) while every final car is centred on it (-128..128), so with the Interview cosmetics
  rows (ride -165) they would float ~170 above their wheels: an older model convention, i.e. never usable as shipped.
- Online: TCRF lists beta cop / player cars in the PC version's Interview level (https://new.tcrf.net/Driver_(Windows));
  nothing found for these PS1 IVIEW.LEV entries, their texture-set names or the origin convention.
- Kept drivable in the port as car packs d1_interview_m06 / m08 (retextured from the named sets, bodies moved down 168 / 163).

## Driver 1 December 1998 demo (Euro Demo 43) (lev-analyst, 31.10.)
- Disc `Euro Demo 43 (Europe)` holds a playable Miami demo in `DRIVER/`: DRIVER.EXE (1998-12-16, 405,504 B), LEVELS/MIAMI.LEV
  (1,884,172) + MIAMI.REG (3,166,208, region / cell data) + MIAMI.RTX (3,975,168, region textures), 2 replays, sky BMP folders,
  SOUND.SBK (13 samples, 11-22 kHz) + DRIVER.SBK (21 samples, 44.1 kHz) + DRIVER.XM. The exe also names LEVELS\MIAMI.MAP / .PLT
  and LEVEL2..5.LEV / MIAMI_00/01.LEV (not on the disc).
- **Older LEV format**: no LUMPDESC / LOADTIME / INMEMORY container; a plain lump chain ending in type 255, with an in-LEV
  TEXTURES lump 0 (75 compressed pages + TEXINF with global texture ids), one MODELS lump with all 556 models (cars included;
  no CAR_MODELS lump 28, no TEXTUREINFO 34 / SPOOLINFO / CHAIR / PVS). Polygons store page + a u16 global texture id (retail:
  page + per-page detail). Models have only point normals (retail adds a per-polygon normal block). DriverLevelTool already
  knows it as "old 'Driver 1 DEMO' LEV" (level.cpp LEV_FORMAT_DRIVER1_OLD); our levfile.Lev does not parse it.
- **Cars** (exe loads PLAYERCAR1CLEAN/DAM/LOW, COPCARCLEAN/DAM/LOW, TORINO*): player = a **yellow beta Buick**: same 126 vertices
  as retail Miami's Buick Skylark (m05) but 203 polys (retail 233, 173 shared), its own yellow '0' paint set (0BD1..0BD13, PFR1,
  PBK1/PBK2/PFR2; damage variants 1/3/5BDn and P..DAM1-3 at u+64/128/192) on an older page-A layout. Also unused:
  PLAYERCAR1DAM_OLD (128 v / 171 p) and an untextured PLAYERCAR2 set (126 v / 226 p), neither in retail.
  The cop = retail IVIEW's "Interview Police Car" (96 v / 150 p, identical vertices, damage and low models, identical POLICE1-10
  texels), not retail Miami's cop (87 v). Car cosmetics: 4 rows of 0x104 B (int32 left/right light pairs) at RAM 0x80062F78.
- **Not in the demo**: IVIEW's beta cars m06 / m07 / m08 (nearest demo geometry ≥ 34 units mean vertex distance) and any paint
  set for m07's pages 72 / 73. The demo's page with the 'P' set starts with BIGSKY, BIGSKY exactly like IVIEW's empty page 73,
  and its rects equal retail's page-B template (PBK1 -> xBCK1DM0 ...): page 73 was a page-B paint page whose names were dropped.
- Online: the OpenDriver2Tools source is the only place found that knows this LEV variant; a TCRF check could not be run
  (fetch blocked). Scripts: session scratchpad `scripts/` (demolev, cars, refs2, colors, cos*, m07).
- **Shape study of the beta cars** (lev-analyst, 31.10.; exact point-to-surface distance after centring and a uniform scale fit,
  against all 73 distinct final D1 + D2 car bodies; for scale: distinct final D1 cars sit a median 5.6 (p75 6.7) units from their
  closest other final car, re-used bodies 0-0.4):
  - IVIEW m06 = Miami m06 (1978 Oldsmobile Cutlass Supreme) made 10 % smaller: all 121 vertices match after x1.112, surface
    distance 0.5. The only differences are 37 quads that the final model splits into triangles. An early export, not a new car.
  - IVIEW m08 = San Francisco m05 (Traffic Car 5) made 3.5 % smaller: distance 1.0, 74 of 105 vertices within 5 units; it differs
    only at the bumpers (front 2-3 units, rear up to 13 at the lower centre). Same design, an early version.
  - IVIEW m07 is its own mesh: no shared vertices with any final car. Its closest is Miami m07 (Traffic Car 7) after x1.136 at distance
    6.3, which is as far apart as two different final cars. Roof and glasshouse match Miami m07, but the beta has a flat vertical
    nose with a recessed grille and a deep bumper, a taller vertical tail panel (11-58 % of the height against 3-45 %), and plain
    rectangular wheel openings instead of trapezoid arch cut-outs. It is also 127 vertices / 201 polygons (49 quads) against 107 / 210.
    Most likely an early design of Miami m07 that was later remodelled.
  - Demo 43 Buick: same surface as retail Miami m05 (distance 0.0); new are its polygon split (203 against 233) and the yellow paint
    with black bonnet stripes. Retail's Buick has no alternative paints (Miami's lump 25 only re-colours the traffic pages 3 / 4).
  - Sheet: design/previews/out/cars/beta_compare.png (3/4 renders + side / top silhouettes, beta scaled to the final car).

## Driver 1's area loader trusts empty regions (Infrastructure #185, 20.11.)
- Driver 1's CheckLoadAreaData (0x80033F9C, called by ControlMap every frame) takes the current region's spool record as
  RegionSpoolInfo + spoolinfo_offsets[current_region] without checking for 0xFFFF (= a region without any data). Driver 2's
  version of the same function (REDRIVER2 spool.c) starts with exactly that check and returns. The words are identical in the
  retail disc exe (SLUS_008.42), so this is an original Driver 1 gap, not ours.
- In such a region Driver 1 reads a 'record' 64 KB past the record table. In retail New York that lies past the end of the
  level's resident section (file offset 0xCE243 > 0xCB000), i.e. in whatever the heap holds next, so its area byte depends on
  memory content. In our probe-55 New York it was 0xFF -> area 63 of 5 -> one ~217-sector area read that overran the model
  buffer and all four region buffers -> the PVS decoder ran away over 1 MB -> crash (user snapshot 013950).
- Where: the empty regions sit around every Driver 1 map (NY 40, Miami 32, SF 55, LA 42, Interview 29, Newtown 8, Desert 12
  empty regions border data). The user's spot (NY -88162, -453992) is cell 0 of region 39, one cell past the city's south
  edge next to region 38 (an edge region with data but no area): you get there by leaving the map edge (the car had just been
  flipped / fallen at y 13050), not on a normal road. The Driver 2 cities have no empty regions (every region has a record).
- A native (unpatched emulator) run was not possible here (DuckStation oracle not installed); the outcome on a real PS1 would
  depend on the bytes found there, as in our runs (Miami / SF: harmless area 1; NY: garbage area 15 / 63, crash).

## Driver 2 Las Vegas: a garage-door switch that only plays a sound, and doors that would flap (Infrastructure #195, 20.11.)
- Take a Ride Las Vegas (MISSIONS.BLK 54 / 55) has a switch T0 at (-157889, 643805), right beside the working DOOR03 switch (the
  'garage + door with a switch on the wall' of the fan guides). Pressing it fires TriggerEvent(9) = SetMSoundVar(5): mc_snd.c plays
  the Take a Ride bank's sample 0 ('Vegas special garage door', VOICES2 lump 65, 9,296 B) at (-157800, -250, 643700) - no door
  moves. It works every time (target flag 0x400000).
- The Vegas script runs the three door switches T1..T3 as repeatable threads AND keeps copies T8..T10 at the same spots that start
  only after the main thread has completed T4 (rooftop 'secret area'), T5 (Invincibility), T6 (the secret car) and T7 (its gate) and
  called CompleteAllActiveTargets. That call marks the ACTIVE door points completed; MRProcessTarget then returns 1 for them every
  frame (TargetComplete), so by the code the original T1..T3 threads would toggle their doors every frame from then on (door
  jitter at the closed position). Not checked on a real PS1. Ours keeps one repeatable switch per door (NOTES '#195').

## Driver 1 has a dormant mirror mode (Infrastructure #213, 23.11.)

A word at 0x8009D8F0 (known to GameShark users as "backwards
  mode") is read by both camera builders (FUN_8003D810, FUN_8004EB7C) but never written by the game. Set alone, it mirrors
  the whole 3D world left-right while the HUD stays normal; the cars then draw inside-out (backface sign) and steering /
  minimap stay unmirrored. Together with ANTIPODEAN (a 180-degree roll) it gives a plain vertical flip. Looks like an
  unfinished "mirror" cheat. Proof: devtest/infra213/ab_full.png.

## Driver 1's Interview police car has unused damage textures (lev-analyst, 26.11.)
- The Interview level's "Interview Police Car" (96 v / 150 p) ships real damage art: 7 of its 10 POLICE textures have a
  dented / scratched twin at u+128 on the same page (POLICE10->1COP1 page 3; page 4: POLICE9->2COP1, POLICE6->3COP1,
  POLICE3->4COP1, POLICE5->5COP1, POLICE7->6COP1, POLICE2->7COP1; 40-88 % of texels changed), plus its own dented
  96-vertex damage model.
- But the level's damage table DTI.BIN has an empty row for it (0 dent vertices / 0 damage polygons in all 6 zones), so the
  cop never dents and the 1COP1-7COP1 textures are never shown in the retail game.
- The Interview beta cars m06 / m07 / m08 share one 128-vertex damage model that matches none of them (a leftover of yet another
  car); IVIEW names damage stages for m06 / m08 but ships no texels; m07 has no damage set at all.
- Contact sheet: devtest/_strategy/iview_dmg.png. Scripts: session scratchpad iv/.
