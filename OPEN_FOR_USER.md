# Open for you: decisions and checks

Everything that still needs your answer or your test. Strategy keeps this list current: new items are added
as they come up, and answered items move to "Answered" with the date. Ask "what's left?" any time.
Every section is ordered by impact: what changes the engine / the whole game most comes first.

## Decisions waiting for you

| # | Impact | Question | Recommendation |
|---|--------|----------|----------------|
| Q76 | gameplay (Havana start, traffic AI) | Havana start (C160): Driver 2 itself parks you in the inner lane of the oncoming traffic; Driver 2's traffic steers around you, Driver 1's traffic doesn't, so oncoming cars push your parked car away. Our road conversion is correct. **A** keep the exact spot and accept the pushes until Driver 2's own traffic code reaches Havana (C129); **B** keep the exact spot and teach Driver 1 traffic in Driver 2 cities to brake / steer around a standing player car, like Driver 2 (engine change, replaced later by C129); **C** move the Havana start one lane to the right (same street, same heading) until C129. | **B** |

## Checks waiting for you

### Probe "d2 cities 11" (on your desktop, 31.10.; includes everything from "d2 cities 10")
1. Car select (C157 a): in a Driver 2 city, after Day/Night pick cars from the list (left/right = page, triangle = back). Does each car look, sound and drive right (wheels, lights, shadow, own engine + horn)? Police cars have no siren for you yet; big vehicles keep Driver 1's camera distance.
2. Las Vegas and Rio, day and night: your car is there again (C147); Chicago day starts where Chicago night does (C156).
3. Ramming traffic hits at your car's real size, e.g. the Havana mini (C150); white exhaust puff at the back of a standing, undamaged car (C159).

### Not yet confirmed from earlier probes (optional, whenever you play)
- Sky: each Driver 2 city shows its own sky, day and night (C126); no noise at the start of loading (C127).
- Sounds: Driver 2 sirens; Havana chase music; Driver 2 engine sounds after moving the menu cursor over another city (C120/C121/C137).
- Pause-menu map in every Driver 2 city (C122); Mods > Quality of Life > "Rewind" and the "Full Pro experience" section (C130/C131).
- City menu page 2 pictures for Las Vegas and Rio.

### Questions about your last session
- 30.10. 16:33 and 16:40 (probe "d2 cities 6"): the game froze twice. What were you doing right before (city, menu, ride)? Infrastructure is analysing the dumps (C140).
1. 28.10. ~17:30-17:45 on the laptop (probe "q73 chicago night"): the game froze 3 times and crashed once (after Newtown, while driving a Driver 2 city, after picking LA day). What were you doing, and how did it look (frozen picture, black screen, sound loop)? Cause found + fixed (C135, two bugs: wrong level table for Newtown/Desert; special car overwriting memory after a city switch), now in probe "d2 cities 6". Anything else you noticed?

### Car names for the car select screen (C157, whenever you like)
- Check the proposed real names on the contact sheets in `driver_personal/design/previews/out/cars/`
  (d1_sheet1_miami_sf, d1_sheet2_la_ny, d1_sheet3_newtown_interview_training, d2_sheet1_chicago_havana, d2_sheet2_vegas_rio).
  Driver 2 names are mostly confident; Driver 1 names are guesses or "Traffic Car N" placeholders for you to name. Full table: `design/previews/car_names.json`.

### Waiting for details from you
- Havana map fixes: you said you'd send details later (27.10.).

## Answered (latest first)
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
