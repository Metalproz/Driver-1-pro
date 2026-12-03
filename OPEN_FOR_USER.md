# Open for you: decisions and checks

Everything that still needs your answer or your test. Strategy keeps this list current: new items are added
as they come up, and answered items move to "Answered" with the date. Ask "what's left?" any time.
Every section is ordered by impact: what changes the engine / the whole game most comes first.

## Decisions waiting for you

- **0.2.0 follow-up: tidy the working folder (asked 29.11.)**: a few project files in your driver_personal folder (README, install kit, recipe files) still hold older content than the 0.2.0 release; one git step brings them in line (no saves, no game files). Recommendation: yes.
- **C740 Extra draw far road (asked 29.11.)**: at your Havana sea-front snapshot (150102) our far promenade and sea-wall steps match Driver 2's own (REDRIVER2 at the same spot). Next time something in the distance looks wrong with Extra draw, take a snapshot and say which thing (e.g. "the road at the top left flickers"). Until then nothing changes.
- **C734 Rio last mission, heli distance (asked 29.11.)**: Driver 2 fails you beyond the same fixed distance from the helicopter everywhere, with no gentler area; ours does exactly the same. (a) give that area you showed a more forgiving distance (goes beyond Driver 2, behind a switch), or (b) keep Driver 2's rule. Recommendation: (a), since you asked for it there.

- **C660 side mirrors (asked 26.11.)**: we checked every car: the Driver 2 cars' mirrors are drawn exactly like in Driver 2 (some use a roof-coloured texture, e.g. Chicago's vinyl-roof car, so they look like a light flat block); Driver 1's own cars have no mirrors at all. What did you mean: (a) a specific car whose mirror looks wrong (name / snapshot), (b) Driver 1 cars should get mirrors, or (c) mirrors should look like real glass / chrome (beyond Driver 2)? Recommendation: (a) with a snapshot, otherwise keep Driver 2's look.



- **C532 / C533 'Stop the truck' (Havana, the bomb truck)**: we played it in story mode with videos on: the truck's damage bar disappears once you take the truck, and after the garage door closes 'Mission Complete' appears. Next time the damage bar stays or the mission doesn't end, please take a snapshot right then.

- **C543 last mission, broken / missing cars**: FIXED 29.11. (cars not drawn while the heli is in view, Extra draw; #272) -> check in probe 66/67 (Rio mission 40).


- **C579 Driver 1 Pursuit cars crashing / leaving lanes**: we found no change of ours on the code that drives the Pursuit target (it matches the original disc code word for word, and a Pro-vs-vanilla run was identical), so it is most likely Driver 1's own behaviour. Please check once: does it also happen with Driver 1 Pro switched off? If yes, it's original Driver 1 (recommendation: leave it); if no, we hunt it down.






## Checks waiting for you
- **Probe 70 (d2 cities 70), ready in Driver Probe Tests** (02.12.): probe 68 + Rio mission 33 limo winnable with Extra draw (C769), no Vulkan memory growth in long sessions (C761), Havana ferry deck (C737), Havana flatbed brake lamps at night (C739), far scenery + memory-safety fixes (C754 / C758 / C759), combined save (C756 / C757); WITHOUT the rejected shore water change (C741 v2). Checks: (1) Rio mission 33 with Extra draw on: catch the limo and finish; (2) one long Vulkan session (1 h+): smooth, no slowdown / crash; (3) Havana ferry deck + a flatbed at night from behind.
- **Probe 61 (d2 cities 61), ready in Driver Probe Tests** (26.11.): your probe-60 list fixed: new launcher Settings / Mods, cheat menu (credits + cheats on page 1, PAGE selector) + MEGA HORN JUMP, MIRROR look left / right + Film Director, Caine's compound corner streak, bus sounds / ground contact / crash sound, bus undersides in Driver 1 cities, Driver 2 demos rebuilt (police, music), LA airport traffic, Chicago ramp dark patches, fewer Rio ground lines. Saves come along from 60. Not yet in: buses tipping less, Driver 2 ground sorting (grey slab) = probe 62.
- **Probe 62 (d2 cities 62), ready in Driver Probe Tests** (27.11.): Rio ground / lines, replay fix, bus tipping, launcher controllers, camera, wreck + theft, near car lights, Interview police damage, Tanner + night peds, D2 engine gears + demo Buick idle, snow (Take a Ride / D2 Survival, day), cheats in missions, skid trails, HELL bus + crash sounds, bus undersides, Survival timer, GTA VIEW, D2 siren + parked police (take them), no parked cars NIGHTMARE / HELL, Chicago curb parking. Checks: (1) listen: D2 engine gears, demo Buick idle, HELL bus; (2) snow sky; (3) GTA VIEW + taking a parked police car. If approved, it ships to build-dev (standing go). **28.11. user: NOT approved - cars do not render (C712); further problems to come; wants probe 63 with the fix quickly, short testing.**
- **Probe 63 (d2 cities 63), ready in Driver Probe Tests** (28.11.): probe 62 + cars visible again (C712), Undercover Load Saved Game fixed (C710), answerphone picture (C709), no false movie freeze alarm (C703_WD); starts on Vulkan with geometry correction + perspective texturing (C713). Checks: (1) Miami Take a Ride: traffic + your car visible, get out and look at the parked car; (2) Undercover: save in the apartment, quit, Load Saved Game -> same city and job; (3) diagonal camera on a Miami street: centre line straight. Coming in 64: on-foot first person (C714), Tanner wobble (C716), particles on exit (C717, recheck in 63), Extra-draw edge (C679), reverse lights (C715), D2 gear jolt (C718), beta content. **User 28.11.: will test after probe 64 arrives.**
  1. Cheats: page layout, MEGA HORN JUMP height, MIRROR look left / right (also in the Film Director).
  2. ALL BUSES in Havana at night with NIGHTMARE: normal bus sounds (no squeal), buses staying on their wheels, crash sound in pile-ups.
  3. Leave the title screen idle for the Driver 2 demos (police chase, music), and drive the LA airport roads day + night.
- **Probe 64 (d2 cities 64), ready in Driver Probe Tests** (28.11.): probe 63 + on-foot first person (C714), steady Tanner (C716), Extra-draw far edge fixed (C679), reverse lights at the right spot on every car (C715), D2 gear-change jolt (C718), beta content from the optional V4.11 / Euro Demo discs (Mods 'Beta content', DRIVER 1 BETA CARS, 'Choose car' garage, beta menu music; C701-C706). Checks: (1) Star Island with Extra draw: drive to the far bridge edge; (2) on foot: first person view + Tanner standing still while the camera turns; (3) beta content: Mods > Beta content on, then the beta cars, the garage and the menu music. Also check in 63/64: particles when getting out (C717). If approved, it ships to build-dev (standing go), then the Quiver release (C711).
- **Probe 65 (d2 cities 65), ready in Driver Probe Tests** (29.11.): probe 64 + no shadow band beside the car you left with Extra draw (C721), cars right beside you stay visible (C720), TV / VCR / arrows / answerphone buttons back after Save Game (C722_CARD), 'Hear Next: Choose Car' hint on the answerphone (C722; the garage opens from 'Choose Car' after Hear Next), full crash sound in Havana / Las Vegas / Rio (C723). Checks: (1) Undercover: Save Game in the flat, return -> TV + answerphone buttons there; Hear Next -> Choose Car -> garage -> mission in that car; (2) drive close past cars / stand next to a parked car: they stay visible; get out with Extra draw on: no dark band; (3) Havana: crash into a wall, full crash sound. Beta Cutlass look = Euro Demo 44's own art (C724, no change). Coming next: Havana sky band even in every direction (C725). Probe 64's checks (Star Island edge, first person, beta content) also apply here.
- **Probe 66 (d2 cities 66), ready in Driver Probe Tests** (29.11.): probe 65 + save screen restored after a card save on the real New Game path (C722 r2), garage without the interview text and engine noise (C726), even Havana sky band at the horizon (C725), fixed bonus-disc panel (C727), cars drawn while the M40 heli is in view (C543). Checks: (1) New Game -> Interview -> Save Game (empty card) -> back: TV, models and buttons there? (2) Rio last mission: chasers/traffic visible with the heli in view? (3) Garage via Hear Next -> Choose Car: no 'Show us what you can do', no engine sound. Known: cars still pop in/out between garage stops and no neighbour cars yet (C726 follow-up).
- **Probe 69 (d2 cities 69), superseded by 70 (not to be shipped). CORRECTION 30.11.: water (C741), the ferry on Vulkan (C737) and truck lamps (C739) are less proven than first reported; deep checkup running, not shipped before its result** (30.11.): everything in probe 68 PLUS combined save (one save keeps Driver 1 progress and the Driver 2 story, saving over an existing file works, C756/C757), Havana / Rio water fix (C741), cars stay on the Havana ferry deck (C737), truck tail / brake lamps on the lenses (C739), M4 end cutscene gate post behind the car (C754). Checks: (1) Save Game in the flat and from a Driver 2 Mission Complete menu over an existing file, then Load (Driver 1) and Load (Driver 2) both continue; (2) Havana: ride the ferry, look at the west-Havana / Rio waterfront water; (3) Chicago M4 'Tailing the drop' end cutscene: post behind the car; truck lamps on the lenses. Probe 68's checks still apply (69 contains it), so 69 alone is enough.
- **Probe 68 (d2 cities 68), superseded by 69 (test 69 instead)** (30.11.): probe 67 + 16 fixes from your probe-67 list (Vegas neon / cop light bar, no grey wedges / road slope, Havana spike + Chicago walls / tunnel ramp, El carriages, M40 gang car, M5 cops, police speech, stolen-cop-car siren on the horn button, flat TV after save, silent flat after the garage, no red glide flash, Driver 1 wall-crash sound, FMV freeze watchdog). Checks: (1) Las Vegas at night: signs and lights look like Driver 2, cop light bar moves; (2) Chicago: El carriages there, mission 5 cops keep up, police car horn button toggles the siren; (3) garage glides: no red flash, back in the flat no leftover music, Save Game -> TV and buttons stay. Not in it yet (probe 69): water fix, truck lamps, ferry cars, cutscene sorting, combined D1+D2 save.
- **Probe 67 (d2 cities 67), ready in Driver Probe Tests** (29.11.): probe 66 + garage with the real cars parked at the neighbouring stops and no popping while gliding (C726 NEIGH, 4 cars loaded at once). Checks: (1) garage glides left/right through all stops: nothing appears/vanishes in view, neighbours look right; (2) chosen car is yours in the mission, flat looks normal afterwards; (3) probe 66's Save Game + Rio heli checks. Known limit: at the far stops 2 more distant spots behind stay empty (VRAM holds 4 cars).
- **Buses clipping / flipping downhill (C638), when you see it again** (24.11.): press the snapshot key right there. We have a fix that measurably keeps bus ends out of the road, but could not find your spot to prove it on screen.
- **Probe 58 (d2 cities 58), ready in Driver Probe Tests, when you play it** (23.11.): probe 57 + 5 new cheats (GIANT, ALL BUSES, GHOST, HORN JUMP, FREEZE TIMER) + CHAOS cars now fly up. Your saves come along from 57.
  1. (answered 23.11.: HORN JUMP good)
  2. (answered 23.11.: ALL BUSES broken in Driver 1 maps -> C636, rework C637)
  3. Las Vegas / Rio door switches: stand still a few seconds, then press TRIANGLE at a switch. If the door keeps opening and closing, that is C635 (an old bug, fix planned for probe 59).
- **Your probe-56 reports fixed in 57/58** (23.11., confirm when you meet them, no special trip needed): C594-C623 (police car wheels, left-car wall collision, secret-car hood, parked cars without driver, car lights / debris, damaged-car get-in sound, cameras after secret car / Show Map, D1 minimap lines, Rio road water, Havana shore / tunnel pillars / cones / secret area, far objects stretching, Vegas magenta faces, Havana secret-car cutscene, overlapping mission texts, C4 + car-bomb sounds, last-mission helicopter, steal-the-keys car stop, mission minimap after cutscene, D2 demos + menu after demo). Not fixed / not found: C592/C593 Caine compound, C607 Havana low walls, C616 rewind.
- **Probe 57 checks** (still valid in 58, 22.11.):
  1. Driver 1 sky look in Driver 2 cities (C559): where no ground is drawn (e.g. the Rio canyon hole) you can see smear trails. OK to keep, or should it change?
  2. Havana "I have the power": the rain now stays while you drive off in a car, and stops when you are on foot outside the zone (as in Driver 2). Check once.
  3. Mods screen in the launcher: the 3 new options (Max Quality (PC only), Smooth edges, Extra-smooth edges), all off by default, read clearly.

### Probe 56 ('d2 cities 56' in Driver Probe Tests, 21.11.) - played 21.11.: checks 1-3 GOOD; feedback list -> C592+ (probe 57)
Your probe-55 list (C528-C583) + bridge r3 (longer jump), Rio canyon floor (B), stadium ramp floor, cheats (no DENSE TRAFFIC), Select Mission car list / start point. First checks:
1. Chicago stadium ramp / tunnel on foot: floor solid near the camera.
2. Rio: stadium-gate secret car (gate opens, drive out) + canyon (even floor, no drowning; the east-wall flip you accepted is still there).
3. Cheats pages 2-4 + Select Mission car list / start-point screen; then a gang mission (M7 / M9): chasers ram harder.

### Probe 55 ('d2 cities 55' in Driver Probe Tests, 19.11.) - superseded by 56
Fixes from your probe-54 list (C476-C519): Driver 1 black minimap arrow again, minimap zoom +20% with red out-of-bounds edges, D2-style map screen (arrow keys, 60 fps), proximity bar under Damage, real car names, player car lit like Driver 1 (no dark spots), D1 shadows sized per car, camera distance like D1, Rio sea/shore/skyline/mountain area, Chicago blue water under the bridges, no drowning in dry void, Havana shore walls gone, Vegas neon/train ends, bench sitters, church sound (day only for now), heli tilt, M5 cops lit, D1 police car keeps its own siren, wall sliding, Rio viaduct hole, tunnel road/walls, tree shadows, reverse lights, LA day revamp, Chicago bridge jump at full speed (your choice B). Not in yet (probe 56): parked cars holding still, the church at dawn, the red triangle under the M40 helicopter arrow.
Answered 20.11.: car look and minimap / map screen GOOD; the bridge: good direction, needs more work (C493 r3). Your 73 new snapshots + list = rows C528-C583, being worked on for probe 56.

### Caine's compound see-through walls + truck corner textures (C592 / C593), when you play it again
Our tests at your snapshots 2-4 and 4 truck views showed nothing. Please record a short video (Win+Alt+R) or take 3-4 snapshots
(F9) from different angles while it's visible, and say where you are (inside which warehouse / which truck).

### Rewind "unloads stuff" (C616), when you see it again
Press F9 right after the rewind that went wrong, and note what disappeared (buildings, textures, cars, sound). Our tests (4 Driver 2 cities x 3 rounds) couldn't make it happen.

### M2 end: camera slowly sinking (C422), when you see it again
Take a snapshot while the camera is sinking (which shot: first after the chase, or later?). In our test runs the first shot of the M2 end stays still, same as Driver 2.

### Car lights flickering, Vulkan (C416), when you see it again
A snapshot or a short clip (Win+Alt+R) while it flickers: which city, which car, Extra draw on or off, rain or not.

### Black spots on cars (C424), when you see them again
A snapshot (or Win+Alt+R clip) where the black spots are clearly visible, and which car (yours or another one). Our tests at your M7 spot found nothing on the cars.

### White pieces through walls in Caine's compound (C427), when you see it again
A snapshot while the white triangles or the bridge girders show through a wall (Mission 7, after the bridges go up). Our camera at your old spot shows it correctly; yours was closer, so the snapshot needs your exact camera position.

### Screen shake (C231), when you see it again
Which cars and city, and what you were doing (speed, straight road / corner / bumps / braking). A short clip helps most: Win+Alt+R starts and stops a recording (Xbox Game Bar), or take 3-4 snapshots in a row while it shakes, like last time.

### Later from you (no reminders)
- Optional, beyond Driver 2 (C520 / C522): a car shadow that hangs over a ledge stretches the same way it does in Driver 2, and night damage smoke is black, as in Driver 1. Should we change either? My recommendation: no, keep them like the originals.
- Custom pictures for the Driver 2 maps on the city menu.
- Car names Strategy's research can't find (C157).

## Answered (latest first)
- **03.12. Quiver catalog (C711)**: submitted with your sign-in; AI answer "mostly AI-generated". Waiting for Quiver review. Optional: "Confirm with GitHub" on the thank-you page links it to your developer portal.
- **02.12. first setup (C762 / C763)**: 1 look A "Road map" only; 2 yes, full experience by PC profile incl. Max Quality on strong PCs, and Vulkan the default on good PCs; 3 no, players wait until the build is done; 4 most confusing = the folder after unzipping: one executable on top, everything else in a subfolder, plus a super short README (Windows warning etc.); 5 yes, #286 leftovers deleted (4.3 GB with 286c / 289s / 289c / 291c / 291 gen) + standing OK to delete leftover files we are sure are unneeded.
- 29.11. C656: the user's new snapshot 154639 (Chicago sunken highway wall, see-through) answers the 'which snapshot' question -> #278.
- 29.11. probe 67: garage -> mission + chosen car GOOD; Rio M40 cars render GOOD (chasers' look / timer / heli gap -> C732-C734); garage glide still not right (C729), flat TV after save still missing (C728); full list -> C728-C750.
- 28.11.: C711 icon = Design concept B (steering wheel); the Quiver zip replaces the Portable zip. Quiver pin (a) applied: Driver preferredVersion v0.3.8 in D:/recomps/apps.json (backup Backups/apps.json.before-pin-20261128). Probe 63 testing waits for probe 64.
- 26.11.: Interview police car damage: YES, as authentic as possible (C694); beta cars: nothing.
- 26.11.: WIDE VIEW strength = x1.4.
- 25.11.: probe 60 reviewed: launcher wizard + main screen great (keep; rework Settings / Mods = C661), MIRROR perfect (look left / right = C663), ALL BUSES perfect (bus noises = C664), undersides good (far LOD = C659), map / police audio / SUPER HORN JUMP / GIANT good, demos still broken (rebuild = C665). New: C655-C667, MEGA HORN JUMP, cheat page layout. Laptop S0b: go, will run it unattended.
- 25.11.: laptop S0 measurement done (8/8 rows). Rows 1-5 full speed (30 fps, a few 130 ms hitches); from row 6 on, regular 0.3-0.4 s stalls every ~0.7 s where the game waits on the laptop graphics card -> C647 follow-up (Strategy).
- 24.11.: ALL BUSES = 8 different vehicles, one per map (Miami VW minibus, LA Chicago armoured truck, NY Vegas ambulance added) (C650).
- 24.11.: MIRROR = build it with Driver 1's mirror switch (C642). Police buses = plain buses, no light bar / paint / police sound, they just chase like gang chasers (C637). One bus model per map, varied across maps. Old repo driver-8-cities stays private (closed). C550 undersides: audit all cars, decent quality required. C579: user comes back to it.
- 23.11. probe 58: HORN JUMP looks good (C630 verified); Smooth edges mod "really good" (C598 verified); ALL BUSES does not work in Driver 1 maps -> C636; rest of the feedback -> C636-C649.
- 21.11. evening: **C590 D5 = B**, and ALL PC-only features become ONE Mods option "Max Quality (PC only)" (C334 textures merged in); **C449** keep as is; old test copies deleted (2.7 GB, your OK); probe 56 played: stadium ramp, Rio secret car, menus, Caine's vans GOOD; your 37-point list + 52 snapshots -> triage #196, new rows from C592.
- 21.11. **C587** Q1 add the Havana lift sound + rule: turn on all D2 content that's present but switched off (C590); Q2 = B (cheats on for the session; the two track switches message only, tracks -> backlog); Q3 own row (C589).
- 20.11. **C493** low raises: keep the longer jump. **C557** Rio canyon = B: full Driver 2 depth, a car that falls in stays down until restart (in probe 56). **C564** SF minimap: keep Driver 1's look (closed).
- 20.11. **C515** (car drops into the water at a lift's start/end): cause found and fixed by #179 (C493 round 3), in probe 56; the 'when you see it again' check is closed.
- 20.11. **C573 DENSE TRAFFIC**: removed for now; moved to the ROADMAP backlog 'Future ideas' for a possible emulator RAM increase.
- 20.11.: probe 55 car look + map approved; bridge -> C493 r3; full feedback list -> C528-C583. Q: why no CD loading? -> answered in chat (CD speed normal; C260 removed the waits, C224 hid the CD Speed option).
- 15.11. **C310 laptop pacing**: run 3 (6/6 rows) proves the fix - the old rule cut the CPU ceiling 200 -> 125 % (Miami 85 % speed, 32 % late frames), the new rule CHI_C310_OC holds 200 % (Miami 98 %, late frames <= 1 %). Goes into probe 53. Remaining Chicago slowdown on battery saver = host speed (optimisation), not the pacer. S0 Desktop folders deleted (results in devtest/infra147).
- 09.11. **Q113** yes: remove the main-menu row 'Undercover (Driver 2)'; Undercover -> New Game (Driver 1) / New Game (Driver 2); pick-any list only via dev Mods 'unlock all' > Select Mission (C288). **Q114** stamp A (letters closer), placed top right, almost over the right-hand letters of the DRIVER logo (C287).
- 09.11. **Probe 45 review:** 1-3 all good (approved -> dev client). **Q112 = A**: car + cops in Driver 2 cities as fast as in Driver 2 (scaled), timers stay Driver 2's (C294). Correction 09.11. 19:40: the '0.6x' was a measurement error (crash into scenery on the test straight); the player car already matches Driver 2 x1.32 within 1.5 %, as the user expected; only the cops are ~8 % too fast -> trimmed to Driver 2. New: C273-C293 (reflections, ped paths, no-go areas, honk at Tanner, Miami bridges, ping pong sides, Tanner night shadow, car shadows, lights through cars, tyre glitch, vanishing buildings, parking, spawn heights, TANK / ONE HIT, PRO stamp, Undercover menu, cone hitbox, LA holes, swap speed, horn, Survival font).
- 08.11. **Q109** A (later: Replay Mission list of finished missions; pick-any list -> cheat/dev option). **Q110** A (own D2 story save). **Q111** A but every cheat may be chosen and must work in D2 missions (no need to test finishability with cheats); car select off in story missions. = go for U1 (#75).
- 08.11. **Q108** yes: Driver 2 cities use Driver 2's gravity scaled to our size (-9842); Driver 1 cities unchanged (#65, C267).
- 08.11. **Q106** MINIS keeps Driver 1's camera. **Q107** HELL + ULTRA SPEED may both be on; either-or groups: NIGHTMARE / HELL, SUPER / ULTRA SPEED, PING PONG / ULTRA only; NIGHTMARE + ULTRA SPEED allowed too (user correction) (#64).
- 08.11. **Q104** yes (taken police car = full felony + D2 stuck rule); the car picked at car select / level start always starts at felony 0. **Q105** no entering cars while a chase is on (user rule beyond D2); where a chase is running when Tanner is in a car (scenarios / missions) the chase music starts at once.
- 08.11. **Q103** walls: free TEXLOW rule now; HUD move (+1/3 page everywhere) later as its own task (C264); no car-special pages, no smaller areas.
- 08.11. **Q102** walls: yes to the free TEXLOW rule + the +1 page; the +1 page turned out to be already used (S2, 20.10.) -> Q103.
- 08.11. **Probe 44 review:** 1-3 all good (approved -> dev client). New: C245-C261 (door zones, chase music rule, horns, enter rules, cones, shadows, wheels, cheats, bridge round 2, Rio water tiles, holes to 98%, walls, render distance, collision, inland water, seamless streaming, D2 traffic pathing).
- 08.11. **Renderer place:** Settings > Display (not Mods > Performance) - as built for probe 45 (Q101).
- 07.11. **Q101** one place for renderer settings (Settings > Renderer: Vulkan default / OpenGL / Software; one PGXP switch; Mods duplicates go; Beetle hidden fallback until the laptop check): yes (#56, probe 45).
- 07.11. **Q99 / Q100 withdrawn by Strategy:** the ride-height table was wrong (the 7 vehicles already look exactly like Driver 2; only the invisible physics pivot differs) and raising the Thunderbird +10 made no measurable difference to the camera. Nothing changed. C231 (screen shake) stays open until we can see it.
- 07.11. **Q98** all four Driver 2 cities open from the start on a new card (when Driver 1 Pro is on): yes, keep (C238 closed; LA / NY keep Driver 1's Undercover locks).
- 07.11. **Q95** hide CD Speed: yes. **Q96** remove Bezel Artwork: yes. **Q97** Driver 1 Pro on by default for a fresh install: yes (C224, #55 applies).
- 07.11. **Probe 43 review:** menu good except D2 cities picture crop + "Interview (beta)" -> "Interview" (C233); round-3 fixes all good; on-foot round 4 (C226-C229); NY crash, screen shake, bus collision (C230-C232); full D2 map audit (C234), Chicago bridges like D2 (C235), cop pathing like D2 (C237).
- 07.11. **Q94 Rio sea:** yes, Driver 2 water in Driver 2 maps (C236).
- 07.11. **Mods client:** "Driver 1 Pro" all-in-one, no Gameplay category, Rewind under Developer, Skip Intro to the loading screen, no "Start at city select", plain-language descriptions, merge/remove duplicate and bloated settings (C224).
- 07.11. **Own Vulkan renderer >= 2% faster than Beetle**, so Beetle can be dropped for distribution (C225).
- 07.11. probe "d2 cities 42": FPS fix works; getting into cars works. New: C204 n-s (police lights on Tanner, cops still searching after swap, car sprites after swaps, footstep / Hey sounds, handbrake state on the left car, Tanner look vs D2), C213 f-k (click sound cut, blink timing, centred page title, Back skips weather for Newtown / Desert / Interview, Miami group first, Desert car select), C206 covers full picture, C214 pause / game-over FPS, C215 Nightmare NY software renderer corruption (snapshots), C216 engine sounds gone after map change, C217 Extra-draw pop-ins.
- 06.11. laptop S0 measure done (probe 41): ~14 FPS in every renderer, Uncap stuck at 100-125 % because the emulation core is full (guest code ~85 % of a core even without dev tools); results in dev/user_logs/s0_laptop_20261106 -> C209 (#39).
- 06.11. probe "d2 cities 41": collision, Driving-Game gate, car sizes, traffic variety good. New: moving cars must stop ~3 s like D2, the left car must keep its physics and stay solid, blocked cars honk, getting into a car did not work, Tanner low quality in Chicago (full Tanner everywhere), Tanner not turning / animating (C204 g-l); FPS still swings 30/20 (C209, log saved); covers lack colours (C206); menu blink / back-to-top / outline / city car first / Interview beta car grey (C213).
- 06.11. On foot rule: no getting out / into other cars in Driver 1 missions or any Driving Game (Survival, Pursuit, ...); Take a Ride only; future Driver 2 missions must be able to allow it (C204).
- 06.11. Q93 = B, 1.11 (C210): per map: Driver 2 cars (and Tanner) x1.11 in Driver 1 cities, Driver 1 cars x0.90 in Driver 2 cities; boxes / wheels / ride height / shadow scaled with them, handling unchanged, classic D1 untouched.
- 06.11. probe "d2 cities 39": on foot + Tanner + everything listed good, Tanner in Vulkan good, map pictures good, New York / Uncap / snapshot / rewind good -> approved (ships to your dev client + laptop copy). New: on-foot camera like Driver 2 but only while on foot (C204 d); the car engine keeps running after getting out (C204 e); sound idea: load only the entered car's sounds in place of the old car's (C204 f); traffic spawns wrecked cars and few colours (C208); pictures v4: less touched up, D2 loading screens zoomed out, "Driver 1 cities" / "Driver 2 cities" rows with D1 / D2 loading-screen art, by a Sonnet 5.5 designer (C206).
- 06.11. Q90 = A (get out: hold UP + TRIANGLE), Q91 = A (Take a Ride only for now, missions later), Q92 = A (D1 pedestrian stand-in for stage 1a); user: D2 Tanner right after (stage 1c next, then 1b any car).
- 05.11. probe 35 check 1: some improvement, but New York still 15-20 FPS (Beetle and ours, 4x, Uncap), CPU low -> C202 (#24); Beetle boot loading screen black and white -> C203 (#24); new feature request: on foot like Driver 2 on all maps, needed for D2 missions -> C204 (#25).
- 04.11. Q89 = A: the Beetle Vulkan variant gets our own (clean-room) shaders matching its layout; no GPL code (C198).
- 04.11. Q88 = A: official LunarG Vulkan SDK 1.4.363.0 installed by Strategy via winget (hash verified, admin prompt confirmed by you) at C:/VulkanSDK/1.4.363.0 (C198).
- 03.11. Q87: yes to all 6 points (extend our renderers, OpenGL fallback, one new Mods option "GPU renderer (enhanced)" off by default, only licence-safe code, measure first, up to 16x / laptop 2x). Addition: ALSO build Beetle PSX's Vulkan renderer in as a second variant so you can compare both; the goal is a Vulkan renderer (C198).
- 03.11. probes "d2 cities 26"-"29" review: all good (laptop no slow start with Uncap CPU on, NY ~30 FPS, horns whole, D1 taxi / cop damage clean, cheats in saved + quick replays, Nightmare replay, Interview car list, car names, Noclip past the map edge) -> approved (ships to your dev client + laptop copy). New: Ping pong bounce 10x stronger than now (C197). New separate Mods option: GPU hardware renderer (Vulkan, PGXP, up to 16x resolution, true colour, texture filters; DuckStation as benchmark) -> design study first (C198).
- 03.11. Q86 = A: "Uncap CPU" becomes a plain on/off; on = the game raises the speed only as far as it needs for 30 FPS, within what the PC can hold (C195).
- 02.11. probe "d2 cities 25" review: D2 traffic (lanes, lights, junctions, Havana start), honking, Survival in Newtown / D2 cities, scores save/load, Dirt Track list, car names in row 1, Nightmare in Vegas, Vegas pole lights: good -> approved (ships to your dev client). New: not every cheat is in replays, e.g. Feather -> all cheats now and in future (C190); some D2 car horns sound glitchy (C191); damage textures glitchy on some cars (C192); Ping pong must trigger on any contact / angle (C193); Interview has no car choice (C194); Uncap CPU speed seems not to work in D1 maps (25 fps at 500 %), check real speed-up, a simple "Uncap CPU" on/off aiming at 30 fps is fine (C195). Q85 = B (Dirt Track Day only). Earlier checks confirmed: own skies per D2 city, D2 sirens, Havana chase music, pause map, Vegas / Rio menu pictures (custom D2 pictures later by you), Havana map fixes OK now, 28.10. / 30.10. freezes OK. Car names: Strategy researches the missing ones; the rest you add later yourself.
- 01.11. Rename "Uncap GPU usage" -> "Uncap CPU speed" (it sets the emulated CPU speed): yes (C179).
- 01.11. Q84 = B: Driver 2 police cars picked as your car use their city's player car engine / horn (AI cops unchanged).
- 01.11. probe "d2 cities 14": rain ambience good. Menu sounds replaced by engine hum / horn after Chicago + Miami rides (fix in progress). New: thunder sound (Driver 1 has none, Driver 2 has it -> both games, C175); engine / horn per car incl. traffic cars + demo Buick, traffic cars without own sounds use the city's player car sounds (C176). Next: any car in Driver 1 cities (C177), then traffic driving like Driver 2 (C129).
- 01.11. Q83: Driver 1 car engine sound in Driver 2 cities: first use free sound memory to give it the full sound (no cut, no quality loss); only where there is no room, shorten the loop (A), lower quality only if a short loop sounds choppy.
- 01.11. Q82 = A: the dark tile in the demo's Miami night-rain sky gets brightened to match (colour fix only).
- 01.11. Q81 = A: with the Euro Demo 43 disc added, Miami Rain uses the demo's night-rain sky; without it the normal Miami rain sky.
- 01.11. Q80 = A: Los Angeles gets its own rain sky with its own skyline (Design), instead of New York's copy.
- 01.11. Q79 = B: Driver 1 cities (Miami, SF, NY, LA) also get Dawn, Dusk and Snow (Driver 1's own tint / snow on the day or rain sky).
  Music, same rotation idea: D1 Dawn = another city's day (Miami -> LA, LA -> Miami, SF -> NY, NY -> SF), D1 Dusk = another
  city's night, different from its rain song (Miami -> SF, LA -> NY, SF -> LA, NY -> Miami), Snow = the city's own day music.
- 01.11. Q78 (rain music): one whole song from another city of the same game, rotated fairly (normal + chase from that song):
  D1 Rain: Miami -> New York night, LA -> San Francisco night, San Francisco -> Miami night, New York -> LA night.
  D2 Rain (another city's night): Chicago -> Havana, Havana -> Las Vegas, Las Vegas -> Rio, Rio -> Chicago.
  D2 Dawn (another city's day): Chicago -> Las Vegas, Havana -> Rio, Las Vegas -> Chicago, Rio -> Havana.
  D2 Dusk (another city's night, different from its rain song): Chicago -> Rio, Havana -> Chicago, Las Vegas -> Havana, Rio -> Las Vegas.
  Day and Night keep each city's own songs.
- 01.11. Q77 / beta cars (your rule: add only if truly different): Interview beta m07 is a distinct body -> added as "Beta Car (Interview)" with New York paint (option A); m06 / m08 are smaller early copies of the Miami Cutlass / SF car -> left out; the 1998 demo Buick (same body as the retail Skylark, yellow paint) is added via the optional Euro Demo 43 disc (C173). Demo police car = the Interview police car already in the list.
- 31.10. probe "d2 cities 12": tyres, lights, smoke, camera good. New: big vehicles burn out / vibrate at standstill (C164), size/weight handling like D2 with regular cars unchanged, mini can't turn (C165), "1970 Mini" loads the wrong car -> name/data checkup (C166, backlog), Driver 1 cars selectable in D2 cities (C157 b), car list back to left/right with a hint (C161), menu move sound in cheats / city / car select (C167), wall + car hitboxes vs models for all cars (C168).
- 31.10. Q76 = A: keep the exact Driver 2 start in Havana and accept oncoming traffic pushing the parked car until Driver 2's own traffic code reaches Havana (C129).
- 31.10. probe "d2 cities 11": car select good. New: page hint + real name for row 1 (C161), per-car ride height / wheels as in D2 (C162), per-car camera distance as in D2 (C163).
- 31.10. "d2 cities 9" stalls at 01:34 / 01:36 (no answer needed): both were 2-second waits on the graphics card driver, not a game bug;
  the game recovered and ran on until you closed it. If it happens often on the same PC, a graphics driver update is worth a try.
- 31.10. Q75: Driver 1 has an idle exhaust puff (your Miami snapshot, undamaged car); every Driver 2 car gets its own
  exhaust point for it (C159, with the car select data). Damage smoke stays at the bonnet.
- 31.10. probe "d2 cities 9": minimap, Show Map, Havana night music, tyre marks, mini roof, damage smoke good. Open: Chicago
  day start must equal Chicago night (C156), mini hitbox when ramming other cars (C150), idle exhaust smoke position for
  every playable car (C159, part of the car select data), Las Vegas night and Rio show no car at all (C147 regression, HIGH).
- 30.10. probe "d2 cities 8": night lights per car good, Havana restart no longer drops the car (C148 OK). New: tyre/skid
  marks too wide (C149), car-car collision gaps (C150), mini hollow corner (C151), exhaust smoke position for all D2 cars
  (C152), Show Map cut off (C153), minimap position off in D2 cities (C154), Havana night music unlike D2 + all D2 music
  checkup (C155), start heading wrong, all D2 cities (C156). Then: car select screen (C157).
- 30.10. probe "d2 cities 7": all listed checks good (Newtown no police / no falling, no black void, horns per car,
  tyres on the road, bus lights) -> approved, shipped to your dev client (C140-C145). Later the same evening: Havana
  mini tyres too big again after driving, restart drops the car from the air, night lights not scaled to the car (C148).
- 30.10. probe "d2 cities 6" review: Newtown spawns police with missing models -> no police in Newtown (C141); black
  void in loading zones instead of D1's "last frame" (C142); horns per car model as in D2 (C143); wheel sizes of every
  D2 car as in D2, Havana mini + Vegas player car first (C144); Chicago bus lights misplaced (C145); Las Vegas night
  still unlike D2, other nights "really good" (C146). Q74: allowed; you added the permission rule (30.10.), C129 traffic work unblocked.
- 30.10. Q72 = B (Driver 2's traffic code in D2 cities, Las Vegas first; C129). Q71: free sound memory in D2 cities by
  dropping Driver 1 sounds that Driver 2 sounds replace (engines, horns), keep the rest, only load what is used; then
  D2 sirens (C137). Q69: keep the start cars for now; backlog: car select screen with every car, real names, only the
  chosen car's data loaded (ROADMAP M6). Q73 = A (Chicago lit night signs, now in "d2 cities 4"). Q70: no push, you
  upload by hand (no reminders). New: Havana mini car shadow / lights / hitbox (C138).
- 28.10. probe "d2 cities 2": laptop speed with Extra draw/Uncap is fine (C119 OK). Issues reported: all D2 maps
  use Havana's day sky (C126), sound at the start of loading (C127), Las Vegas night looks unlike D2 (C128),
  D2 traffic lanes/diagonals/curves (C129), rewind as its own Mods setting (C130), rename "Chicago" section to
  "Full Pro experience" + warning (C131). Git: yes, use it (local commits resumed 28.10.).
- 27.10. Q68 = B: Driver 2 cities stay virtual cities in LA's slot with their own menu rows.

## C301 night look, asked 10.11. 20:10 (Strategy)
1. Exhaust puff at night in D2 cities (Driver 2 has none; ours stays bright white): dim it at night (rec) / hide it in D2 cities / keep.
2. Havana street-lamp halos (ours = Driver 1's big glows, D2 = small lamp lights): match D2 (rec) / keep.
3. Car body ~0.8 of D2's night brightness + headlight pool grey instead of D2's warm tint: match D2 (rec) / keep.

## C317 cutscene skip, asked 11.11. (Strategy)
Driver 2 on PS1 has no cutscene skip (REDRIVER2 added Pause > Skip). Allow skipping mission cutscenes from the pause menu (rec) / no skip, like PS1 D2.
