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
- The level itself proves it (23.12.2026): a town sign in CREDITS.LEV reads "City of Newcastle upon Tyne", and its textures are named TBRIDGE, SWINGB1 and QUAYSIDE (Tyne Bridge, Swing Bridge, Quayside).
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

## Driver 1 betas: car select (V4.11, Euro Demo 43 / 44) (lev-analyst, 27.11.)
- **V4.11 (11 April 1999, SLES_018.16) has a working 3D garage car select** in FRONTEND.BIN (overlay base 0x801C0000):
  screen loop 0x801CB540 (loads GFX\TITLE.TIM, sets city 0x800845A8 = 2 = IVIEW and calls the level init 0x800218E8, then
  LEFTARRO / RIGHTARR sprites 0x801CB860 and the models PLAYER1SF, PLAYER4SF, PLAYER1LA, PLAYER2LA, PLAYER4LA + GWHEEL by name
  0x801CBD68). Pad 0x801CB8AC: LEFT / RIGHT move to the neighbour stop and start a camera glide (0x801CBE00, 6 keys at
  0x801CDA7C, about x -15100..-12500, y -360..-240, z -20400..-21400); CROSS writes the choice from the row 0x801CDCD4 (0, 1, 2)
  to the player car type 0x800845B0 (= car slot 5 + n, final 0x8009683C); TRIANGLE backs out. Pulsing arrows 0x801CB9C4 appear
  only where a neighbour exists (3 stops, table 0x801CDC00). 0x801CBB3C draws the 5 cars parked in a row in the Interview garage
  (0x801CDC34: x -16170 / -15000 / -13570 / -12570 / -11570, y -165, z -20584 / -22224; yaw 0x801CDC84) with 4 GWHEELs each.
- **Hook: the Undercover answerphone screen.** The mission ladder's choice sets (DATA\MLADDER.PSX, 28 sets of 4 x {u16 flags,
  u16 data, i32 next}) become list rows (0x801C8A98): flag 2 = job offer, 4 = plain message, **8 = row type 2 = "car select"**;
  accepting a type-2 row calls 0x801CB540 (0x801C8618) and then rebuilds the screen with the old city. MLADDER.PSX is byte-identical
  in V4.11 and the final and has no flag 8 (flags 2 x40, 1 x68, 4 x4), so the garage is unreachable in V4.11 without a data edit:
  dead code with complete data. Probably the "car select before some missions" of the rumour.
- **Euro Demo 44** (DRIVER.EXE 10 Feb 1999, SCED_018.18; frontend demo-only): the flag 8 -> type 2 mapping exists (0x801C7B04)
  but the accept handler (0x801C6FA8) has no car-select branch, and no PLAYERxx model names anywhere; only DEMO.LEV on the disc.
  **Euro Demo 43** (Dec 1998 Miami demo, no frontend overlay): nothing.
- **Final v1.1:** the garage code and its strings are gone (FRONTEND.BIN accept handler 0x801CA9C4 like Demo 44's), but the list
  still turns flag 8 into a type-2 row (0x801CAEA0) that does nothing. **The assets survived in IVIEW.LEV's MODELS lump:**
  PLAYER1LA (= LA m05, re-centred), PLAYER2LA (= LA m06 at 91 % size), PLAYER4LA (= LA m08, identical), PLAYER1SF (= San Francisco
  m05), PLAYER4SF (= San Francisco m08, identical), GWHEEL, plus PLAYER1CLEANOLD / DAMOLD (an older Miami Buick, 127 v); all
  textured from IVIEW pages 78 / 79 (paint sets A, B, 4, 5, 7, texels present). Nothing in the final exe names them.
  Also dormant in the final exe: a request switch 0x80025C68 (code 0x8009684C, never set) whose case 9 cycles the player car
  type 0..3 and restarts (0x80025DF0). 'CHOOSECA' in all three exes is the replay director's "You or Pursuer" icon, not this.
- Online: TCRF's Driver (Windows) page mentions beta cars in the Interview level; no source found for the PS1 garage screen
  (no web check this time). Scripts: devtest/beta_carsel/scripts/ (iso.py, mdis.py, xref.py, mladder.py, cmpcars.py, ivtex.py).

## Driver 1 betas: cut content (V4.11, Euro Demo 43 / 44) (lev-analyst, 27.11.)
Static survey against the final v1.1 disc (file hashes, string diffs, lump / model / placement comparison, MIPS). Full list with
status and recovery ideas: devtest/beta_carsel/cut_content.json; sheet: devtest/beta_carsel/cut_sheet.png. The garage car
select is the section above (C701).
- **A cut FMV:** V4.11 has DRIVER/FMV/1/RENDER14.STR (1710 frames, ~114 s, 320x192): a night street with a neon sign, two men in
  an alley. The mission ladder (MLADDER.PSX, identical in V4.11 and the final) plays FMV 11 then FMV 14 at step 110, after Los
  Angeles mission 29 (Maya / hospital). The final disc has no RENDER14, so the final game skips it. The ladder's ending branch
  also asks for FMV 70 and 71 (steps 178 / 179), which no disc has. Other FMV changes: all V4.11 movies are 320x192 (final
  320x176); the final adds RENDER0, 29, 72-74.
- **Unused XA audio:** V4.11 SOUND/NC.XA (8 clips, 80 s) is opened by the XA init 0x8006463C only for mask bit 2, and no caller
  passes it, so it is unused even in V4.11; the final dropped the file. MV3 ch3 (38.7 s, final 12.4 s), MV5 ch6 (97.6 s) and
  MV1 ch4 (15.4 s) differ from the final. The mission sound banks VOICES01-06.SBK are mostly the final's recordings in another
  encoding (envelope match), but VOICES05 #2 (8.4 s) and about 10 short samples have no counterpart.
- **Cars:** Demo 44's Miami traffic cars m06 / m07 / m08 are the full-size, textured relatives of the IVIEW beta cars (m08 is
  its own 110-vertex body). V4.11 New York's player car 1 is the IVIEW beta m06 at full size with real New York paint.
  V4.11 Miami m07 (117 v) sits between the IVIEW m07 and the final m07. V4.11 Newtown (CREDITS.LEV) has two traffic bodies
  that match no final car (94 v and 127 v), and New York lists unused models OLD_CIV1CLEAN / OLD_CIV2CLEAN (the latter its own body).
- **Levels:** same map sizes; 2-5 % of object positions differ in the four cities. San Francisco lost 35 named models
  (kerb details, alley pieces, building parts, a PED1 base / head, MUG, HUBCAP), an EVENTMODELS lump (12 KB) and tram /
  chopper textures. The final added much to Los Angeles (+7,400 placements) and New York (+6,250). V4.11's Newtown is half
  the final size, the training ground has no cone sets. The V4.11 LEVs use the older plain lump chain (TEXTURES lump 0 in
  the LEV, a CAMERAPATHS lump 18 in every level), with spool data from the next 2 KB boundary after lump 27's header.
- **Missions:** 114 single CDM scripts. A developer script M49 'Test 3: A regular Civilain car adjacent to player and Two
  Bad guy cars.', M50 ('filename'), a chase test M0 and stubs have no final counterpart.
- **Screens and text:** Demo 44's demo end cards (MISSION1 / MISSION2 / FINI) and ESCREEN 'TO COME IN THE FINAL VERSION OF
  DRIVER' with a feature list; V4.11 loading screens captioned 'Playable Demo Mission' / 'loading time to be optimised'.
  V4.11 says 'Damn, he got away.' (final 'Man, ...') and 'Watch the paintwork!!!' (final 'paintjob').
- **Debug and leftovers:** V4.11 prints the car position ('car X .. Y .. Z ..') and the Invincible / Immunity flags every
  frame (0x8002333C). Demo 43 / 44 have a debug camera list (Fixed Zoom, In Cop 1 / 2 ...), Demo 44 a felony reason list
  ('Driving without lights', 'FEDERAL OFFENCE', ...) and a PC menu leftover in its PS1 frontend (key redefine, 'Mad Catz Thingy',
  'You are kidding'). The V4.11 disc also carries Demo 43's DRIVER.SBK / SOUND.SBK / DRIVER.XM unchanged.
- Not compared: handling, felony and cop tables. Online: nothing found for RENDER14 or NC.XA (no web check this time).
  Scripts: devtest/beta_carsel/scripts/ (inventory, levcmp, cellcmp, poscmp, carmatch, missions, xach, vag, envmatch, sheet).

## Driver 1 betas: car paint, menu music and skies (C704-C706) (lev-analyst, 27.11.)
- **Old LEV textures decode:** in Euro Demo 43 / 44 and V4.11 the TEXTURES lump 0 = {n pages, n details, (n + 1) x {u32, offset},
  n x detail lists}, pages in Driver 1's compressed format (devtest tool beta_carsel/scripts/oldlev_tex.py). V4.11 polygons already
  name page / detail like retail; the two demos store a u16 global texture id at +2. Every beta car renders with its own paint
  (devtest/beta_carsel/c704_cars.png): Demo 44's Interview-family cars carry paint sets 1 (red Cutlass), 6 (white sedan) and 3 (blue
  coupe with black stripes); V4.11 New York's player car 1 is the Interview m06 body in the same red '1' paint; V4.11 Newtown's two
  lost traffic cars are blue, New York's OLD_CIV1 / OLD_CIV2 black (OLD_CIV1 with a roof sign).
- **Beta cosmetics tables:** V4.11 keeps retail's 100-B rows (exe file 417728; Miami, SF, Interview, LA, NY, Newtown x 8 rows);
  Demo 44 has five 0x104-B rows (file 407676: player, residents 1-3, a large vehicle), so its m06-m08 had no wheel data.
- **V4.11's main-menu music is a different track:** FRONTEND.BIN plays MV5.XA channel 6 (97.6 s) at 0x801C0DF8 / 0x801C29BC;
  the final plays channel 7 (116.4 s), and its channel 6 became a 17.6 s mission call. Music features match, the envelopes
  do not (0.46).
- **NC.XA = the answerphone messages of the cut car-select rows (likely):** Euro Demo 44's frontend opens NC.XA and plays it as
  XA type 2 (channel = data + 4) for the MLADDER flag-8 rows; V4.11 turned those rows into the garage and never opens NC.XA.
  The clips are phone-band speech like the final messages but noisier. Content not transcribed (no local speech-to-text runtime).
- In-mission XA table (V4.11 RAM 0x8007C564, final file 0x7D8D4: mission -> XA value): V4.11 values for missions 10 and 20-30 are
  one higher than the final's, and mission 43 used CUTS channel 7 where the final uses MV5 channel 6. MV3 channel 3 (38.7 s of
  music-like audio in V4.11) is referenced by neither build.
- **Skies:** all three betas share DAYSKY (= retail 4), NIGHTSKY (= retail 5), RAINSKY and NRAINSKY (byte-identical across the
  builds). V4.11 adds a NEWYORK set: an earlier New York day skyline (closest retail sky 7, but sharper, without the haze copies).

## Driver 2 multiplayer levels: a cut Chicago arena and stray Havana objects (Infrastructure #349, 08.12.)
- **Chicago REG165 = a map without an arena:** both Driver 2 discs carry MAPS/REG165.0, a finished 64 x 64 multiplayer map
  (overmap.c InitMultiplayerMap format) for Chicago region 165, but MLEVELS/MNLEVELS CHICAGO.LEV hold no geometry there and no
  MISSIONS.BLK entry uses region 165. The 13 REG files otherwise match the 12 used arenas one to one, so region 165 looks like a
  third Chicago arena that was cut late (map drawn, level and missions removed).
- **Havana MP regions 157 / 158:** the Havana multiplayer level has 3 stray objects in regions 157 / 158, far from both arenas
  (Plaza 55, Old Havana 108), with no map and no mission. Likely leftovers from an earlier arena layout.
- Rio's secret race tracks (Mountain Track r156, Circuit r58) are also in the Rio multiplayer level (87 % / 99 % the same
  geometry as the story level, where they sit behind gates); Driver 2 starts them from the main-menu cheats (FEmain.c
  FE_MAKEVAR(12, ..) -> missions 480 / 482).
