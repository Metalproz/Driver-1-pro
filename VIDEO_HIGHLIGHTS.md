# Driver: 8 Cities — video context brief

This file is a stand-alone briefing for making a video about this project. It summarises the project's own docs
(ROADMAP, WORKLOG, FINDINGS, OPEN_FOR_USER, probe plans and feedback) as of **2026-11-21**. Every claim here comes from those docs.
Where a feature has only been checked in a test build, it says so.

Status labels used throughout:
- **[DEV]**: shipped in the dev build (the owner's everyday copy, approved after testing). The dev build matches approved probe 45.
- **[PROBE]**: in the latest test probe (probe 56, published 2026-11-21) or an earlier probe after 45. It plays, but final approval
  or polish is still pending.
- **[WIP]**: in progress or planned. Built in a private test copy, queued for the next probe (57), or still a decision.

---

## 1. The pitch, and what this is NOT

**Pitch.** Driver (1999, Reflections, PS1) never had Driver 2's cities. This project puts all of them into Driver 1. It starts
from *driver-recomp*, a static recompilation of the PS1 game. Static recompilation means the original PlayStation program was translated
into native PC code, so it runs as a normal Windows program with its own Vulkan / OpenGL renderer instead of in an emulator. On top of that, the project adds
Driver 2's four cities (Chicago, Havana, Las Vegas, Rio) next to Driver 1's Miami, San Francisco, Los Angeles and New York.
It also brings over Driver 2's cars, traffic, music, skies, weather, moving city objects, getting out of the car and walking, Driver 2's
whole "Undercover" story campaign, new cheats, and a cleaned-up Mods launcher called **"Driver 1 Pro"**. Driver 1's look and
feel stays: menus, fonts, HUD and minimap art remain Driver 1's on purpose. The long-term goal is that it all runs on a real
PlayStation one day.

**What it is NOT:**
- Not an official product, not affiliated with Reflections / Ubisoft / the publishers, and not a release. It is a personal, local
  hobby project.
- Not a download of the games. **No game data is shipped.** The player must own **both games' discs** (Driver 1 USA v1.1, plus
  Driver 2's two discs). The tools read and convert the city data from the player's own discs on their own PC.
- Not built from scratch. Credit the projects it stands on:
  - **driver-recomp** by **alexbeavs** (alexbeavs-ps1-ports, built with the **psxrecomp** toolchain): the recompiled Driver 1 base.
  - **REDRIVER2**: the community reverse-engineered source of Driver 2. Driver 2 behaviour (missions, traffic, bridges, events)
    is ported from its functions rather than invented.
  - **OpenDriver2Tools** (DriverLevelTool and others): tools and format knowledge for both games' level files.
  - Beetle PSX's renderer is used only as the speed benchmark the project's own renderer has to beat.

---

## 2. The 8 cities (plus extras)

| City | From | What you can play |
|---|---|---|
| Miami | Driver 1 | Original: Undercover story, Take a Ride, all Driving Games. New: Dawn / Dusk / Snow weather, Driver 2 cars, walking. [DEV] |
| San Francisco | Driver 1 | Same as Miami. [DEV] |
| Los Angeles | Driver 1 | Same, plus **LA by Day** (LA was night-only in the original) and its own rain sky. [DEV] |
| New York | Driver 1 | Same as Miami. [DEV] |
| **Chicago** | Driver 2 | Take a Ride day / night / rain / dawn / dusk, Driver 2 traffic and music, lift bridges that rise and fall, El trains, Ferris wheel, Survival. [DEV] Story missions and the stadium secret car. [PROBE] |
| **Havana** | Driver 2 | Take a Ride (all weathers), ferry, Driver 2 water. [DEV] Story missions and secret area / car. [PROBE] |
| **Las Vegas** | Driver 2 | Take a Ride (all weathers), Survival. [DEV] Story missions and secret car. [PROBE] Moving monorail and the garage-door / rooftop switches. [WIP] |
| **Rio de Janeiro** | Driver 2 | Take a Ride (all weathers), sea you can drown in, boats. [DEV] Story missions, the canyon at full Driver 2 depth, and the secret car behind a stadium gate. [PROBE] |
| Extras: Newtown, Interview, Desert | Driver 1 (hidden / training maps) | Free driving from the city menu. Newtown is the hidden credits city, Interview is the car-park test level, Desert is the training map. [DEV] |

All four Driver 2 cities are open from the start on a new memory card when Driver 1 Pro is on.

---

## 3. Top "wow" highlights (ranked by how good they look on video)

1. **Driver 2's cities running inside Driver 1's engine.** Chicago, Havana, Las Vegas and Rio sit in the same menu as Miami and
   New York and drive with Driver 1's handling and HUD. *[DEV]*
   *Film:* Main menu → Take a Ride → the Driver 2 page of the city list (each city has its own menu picture) → pick a city.
   Cut quickly between Miami and Chicago.
2. **Driver 2's "Undercover" story in Driver 1.** All 37 Driver 2 story missions load with Driver 2's city, weather, timer and cars.
   The whole M1→M40 chain has been completed in one automated session. Missions include chases, the bomb truck, Caine's
   compound and the final helicopter chase. *[PROBE]* (the owner approved "missions playable" in probe 46).
   *Film:* Undercover → New Game (Driver 2). Early chase missions in Chicago are the safest choice.
3. **Get out and walk (Tanner on foot).** Like Driver 2: step out, walk, take any car that isn't a police car. Works in all
   8 cities. *[DEV]* (Take a Ride only. Driver 2 missions use it as Driver 2 did.)
   *Film:* Take a Ride in any city, hold UP + TRIANGLE to get out, walk to a parked or slowed car, TRIANGLE to get in.
4. **Any car in any city: the car select.** Driver 1 and Driver 2 cars, police cars and special vehicles, in every city. Each
   car comes with its own engine sound, horn, lights, shadow and wheel sizes, scaled to the map. *[DEV]* (real car names and a later
   look pass are [PROBE]).
   *Film:* Take a Ride → city → car list. A Driver 1 car in Rio, or a Driver 2 bus in San Francisco.
5. **Chicago's lift bridges.** The river bridges go up and down on Driver 2's own timer loop, up to about 70 degrees.
   *[DEV]* (the Driver 2-style nose-up / stall on steep raises is [PROBE]).
   *Film:* Chicago, Take a Ride, drive to the river crossings and wait for a bridge to rise. Jump it.
6. **Secret cars and hidden areas.** Driver 2's secret-car scripts are ported. In the Chicago stadium you press TRIANGLE at the
   ticket booth, a cutscene plays, the gate opens, the crowd cheers, and the car waits in the tunnel. Rio's secret car is behind a
   gate that swings open. Havana and Las Vegas have theirs too. *[PROBE]* (owner approved the Chicago stadium ramp and the Rio secret car in probe 56).
   *Film:* Chicago stadium ticket booth (on foot) → gate → tunnel.
7. **A living Driver 2 city.** El trains run on Chicago's elevated track, the Ferris wheel turns, and the Havana ferry and Rio boats
   bob on the water. *[DEV]* Next round: the Las Vegas pyramid monorail moves (Driver 2 has it on the disc but switched off),
   garage doors and wall switches work, the Havana lift motor sound, and Tanner can sit on benches. *[WIP]*
   *Film:* Chicago El deck at street level; Havana harbour.
8. **Weather and time of day everywhere.** Day, Night, Rain, Dawn and Dusk for every city, plus Snow for Driver 1's cities, which
   Driver 1 never had. Each weather has its own sky and a music rotation borrowed from other cities. *[DEV]*
   *Film:* the same street in one city shown day → dusk → night → rain.
9. **LA by Day.** Los Angeles was night-only in Driver 1. Now it has a daytime version built from Driver 1's own data, recoloured,
   with the hidden track "The Briefcase" as its music. *[DEV]*
   *Film:* Take a Ride → Los Angeles → Day.
10. **New cheats.** Driver 1's 8 original cheats plus new pages: Low Gravity, Infinite Mass, Super / Ultra Speed, Feather,
    Nightmare, Hell (chasers that never wreck), Low Poly, Noclip (drive through buildings), Ping Pong (and Ultra). *[DEV]* Newer ones:
    Tank, One Hit, Chaos (a random car gets launched every second), High Gravity, Handling. *[PROBE]*
    Cheats are recorded in replays.
    *Film:* Cheats menu pages 2-4. Hell or Chaos in a Driver 2 city looks the wildest.
11. **Driver 2 traffic and cops in Driver 2 cities.** Traffic follows Driver 2's own road model: diagonal streets, curves, proper
    junctions, working traffic lights. *[DEV]* Driver 2-style police rules, roadblocks and harder-ramming gang chasers. *[PROBE]*
    *Film:* a Havana or Las Vegas junction at street level.
12. **Driver 2 attract demos and the Film Director.** Leave the main menu idle and Driver 2's own recorded demos now play
    alongside Driver 1's. Driver 1's Film Director (replay editor) works in the Driver 2 cities. *[PROBE]* (some demos still get stuck).
    *Film:* idle at the main menu; Quick Replay after a chase.
13. **Driver 2's music and sound.** Each Driver 2 city has its Driver 2 day / night and chase music, Driver 2 sirens and horns, and
    Driver 2 thunder in rain (added to Driver 1 cities too). *[DEV]* (thunder: [PROBE]).
14. **The "Driver 1 Pro" Mods launcher.** One switch turns everything on (Driver 2 cities, engine extensions, walking). Skip Intro
    boots straight to loading, Rewind sits under Developer, the descriptions are written for players, and a red PRO stamp appears
    on the main menu. *[DEV]* (the stamp and the Undercover New Game (Driver 1 / Driver 2) split: [PROBE]).
    *Film:* the game launcher's Mods screen, then the main menu.
15. **Built for real PS1 hardware (the long-term goal).** Every new engine feature must have a "PS1-native" path that fits the
    PS1's 2 MB RAM, video memory and CD. PC-only extras, like full-quality Driver 2 textures, are kept separate. They will become one opt-in
    Mods option, "Max Quality (PC only)". *[WIP]*: a design rule and a milestone, **not yet running on a PS1**.

Honourable mentions: Rewind (scrub back in time, Developer option) [DEV]; seamless driving with no CD-load stops in Driver 2
cities [DEV]; Driver 2 water and drowning in Driver 2 cities [DEV]; tilting on Driver 2's diagonal slopes [DEV]; Survival mode
in the Driver 2 cities and Newtown [DEV]; a new Driver 2-style map screen and minimap fixes [PROBE].

---

## 4. Full feature list by category

**Cities and world**
- 4 Driver 2 cities converted from the player's discs, each with its own city-menu row and picture. [DEV]
- Day / Night / Rain / Dawn / Dusk in Driver 2 cities, plus Dawn / Dusk / Snow in Driver 1 cities. [DEV]
- LA by Day, and LA's own rain sky with its own skyline. [DEV]
- Hidden Driver 1 maps playable from the menu: Newtown (credits city), Interview, Desert. [DEV]
- Driver 2 water, drowning and quays; Rio sea; tilting on diagonal slopes like Driver 2. [DEV]
- Seamless streaming (no CD stops) in Driver 2 cities. [DEV]
- Extra draw distance option (farther view, 30 FPS target). [DEV]
- Rio canyon at full Driver 2 depth, fewer see-through tiles, water fixes in Havana / Las Vegas. [PROBE]

**Cars and traffic**
- Car select: Driver 1 and Driver 2 cars in every city, with own sounds, horns, lights, shadows, wheels and exhaust. [DEV]
- Size scaling: Driver 2 cars ×1.11 in Driver 1 cities, Driver 1 cars ×0.90 in Driver 2 cities, with hitboxes and shadows scaled too. [DEV]
- An unused beta car body found on the Driver 1 disc, drivable as "Beta Car (Interview)". [DEV] (the Interview car list was approved in probes 26-29)
- Driver 2 traffic logic in all four Driver 2 cities (lanes, curves, junction lights); civilians honk. [DEV]
- Real car names; Driver 1-style lighting on player cars. [PROBE]
- Sirens on fire trucks / ambulances for the player; parked cars stay put on hills. [PROBE]

**Cops and chases**
- Police in Driver 2 cities with Driver 2 sirens; a Driver 2 police car as your own car (siren button, light bar). [DEV]
- Driver 2 car and cop speed in Driver 2 cities; Driver 2 roadblock / radio rules; gang chasers ram harder. [PROBE]
- Scripted chases checked over hundreds of automated runs (e.g. 189 runs, 0 set-backs). [PROBE]
- Police voice lines per city (Driver 2 has different ones). [WIP]

**Missions and story**
- Driver 1's Undercover unchanged. [DEV]
- Driver 2's 37 story missions with cutscenes, mission music, failure rules, Driver 2-style end menu, own story save. [PROBE]
- Undercover → New Game (Driver 1) / New Game (Driver 2); Select Mission list for any mission (developer unlock). [PROBE]
- Survival in Driver 2 cities and Newtown, car + weather choice in Driving Games. [DEV]
- Choose any car and start point in Select Mission / Free Ride / Survival. [PROBE] (car choice not yet applied in every mission)

**Interactive things and secrets**
- Chicago lift bridges, El trains, Ferris wheel; Havana ferry and Rio boats. [DEV]
- Secret cars in Chicago (stadium), Rio (gate), Havana and Las Vegas. [PROBE]
- Las Vegas monorail, garage doors and switches, Invincibility / Immunity switches, Havana lift sound, boat foam, Tanner sitting on benches,
  the "I have the power" switch. [WIP] (accepted for probe 57)
- Tree leaves and birds, hubcaps coming off. [WIP]

**Audio**
- Driver 2 city music (day / night / chase), weather music rotation. [DEV]
- Per-car engine and horn sounds; Driver 2 sirens; sound memory reorganised to make room. [DEV]
- Driver 2 thunder in rain (both games' cities). [PROBE]

**Visuals and renderer**
- Own Vulkan renderer (default) with OpenGL and software fallbacks, one place in Settings > Display. [DEV]
- Sun, moon and Driver 2 skies; night signs; car glows and night lights per car. [DEV]
- Goal: own renderer ≥ 2 % faster than Beetle so Beetle can be dropped. [WIP] (not yet confirmed on both test PCs)
- Optional anti-aliasing (smoother diagonal edges) for the project's own renderer. [WIP]
- "Max Quality (PC only)" umbrella option (full-quality Driver 2 textures and more). [WIP]

**Menus, Mods and cheats**
- Driver 1 Pro all-in-one Mods option, Skip Intro, plain-language descriptions; Driver 1 UI art kept. [DEV]
- 8 classic cheats plus ~10 new ones; either-or pairs (Super / Ultra Speed, Nightmare / Hell, Ping Pong / Ultra). [DEV]
- Tank, One Hit, Chaos, High Gravity, Handling, Feather / Infinite Mass pair, Low Poly keeps your own car detailed. [PROBE]
- PRO stamp on the main menu, Driver 2-style map screen (in Driver 1's art style). [PROBE]

**Dev and test tooling** (behind the scenes)
- Developer Mode: logs, F9 / L3+R3 snapshot (RAM, screen) for bug reports, F10 overlay (FPS, position), flip-car button, Rewind. [DEV]
- Automated test runner that drives the game by itself (368 test scripts), takes screenshots and records audio. [DEV tooling]

---

## 5. Behind the scenes (dev-log material)

**Scale (from the docs, as of 2026-11-21):**
- Started 2026-10-09. The issue list runs from **C1 to C622** (about 615 rows of bugs, features and requests).
- The test-build series "d2 cities" is at **probe 56**. Earlier test builds had their own names ("havana 1", "la day 6", "minimap 2" …).
- The engine work began with **278 patched instruction words** in Driver 1's program. By probe 50 the build marker counted
  **3,393 code patches**.
- First engine limits raised: the model table went from 800 to **2,048** models, because Chicago has far more objects than any
  Driver 1 city. Converted Chicago has about **848,000 faces**, against about 6,400 in Driver 1's unused flat test level.
- The shared work log has about 4,000 entries. The technical notes file is about 20,000 lines.
- **368** automated test scripts. A 7.5-hour unattended soak (all 8 cities day + night, the whole Driver 2 story chain, attract
  demos) finished with **0 crashes or hangs**.

**How it's made: an AI agent team, with the owner as the only decision-maker.** The work is split between AI agents
(Claude), each with one role:
- *Strategy* plans and assigns work.
- *Infrastructure* is the only role that changes code. It runs as numbered tasks; the latest are #196-#200.
- *QA* testers, an *experiments* agent, a *Polish* agent for small non-engine fixes, a *Design* agent for skies / sprites / textures, and a
  *FAN* agent that plays like a Driver fan and reports obvious glitches.
- One "Roadmap" chat is the only channel for questions to the owner.

The owner plays the game and approves every step. Untested changes stay behind switches that are off by default.

**The probe loop.** Agents fix → automated "gates" run on a test copy (mission sweeps, 5× exact-replay checks, chase sets, 8-city
smoke tests) → a **probe** (a self-contained test build) is published → the owner plays it and takes snapshots → feedback
becomes new C-rows. Approved probes are copied into the dev build. Example: after probe 56 the owner sent a 37-point list, which became
rows C592-C622 the same evening.

**Hard problems solved (plain-language stories):**
- *Cars falling through the streets.* Chicago has so much detail that the drawing buffer overflowed into the road-collision tables.
  Fix: a guard that stops drawing map objects before the buffer is full.
- *Invisible buildings and noise.* Texture pages held 32 colour palettes, and the 32nd overwrote the next page. Fix: at most 31.
- *Crashes from "stale" buildings.* Driver 1 only swaps city data at region borders, but Chicago needs swaps mid-region.
  Fix: the area-switch routine was rewritten inside the game's program.
- *Freezes at the north edge of Chicago.* The engine reads a 2×2 block of regions and ran past the end of the table. Driver 1's
  cities have an empty border ring; Chicago didn't. Fix: the converter adds that ring.
- *An original Driver 1 bug.* Driver 1's loader doesn't check for "empty" regions at the map edges. Driver 2's version does.
  In New York this could load garbage and crash. It is an original 1999 gap, found and documented here.
- *Making a 3-D city fit a 2-D-ish engine.* Driver 2 has multi-level roads, Driver 1 a single level. The world is scaled ×1.32,
  flattened where needed, and cars still tilt on Driver 2's diagonal slopes.
- *Sound memory.* Driver 1 already uses all 24 sound voices. Driver 2 sirens fit only after the Driver 1 sounds that Driver 2 replaces
  were dropped from memory in Driver 2 cities.
- *Laptop slow-motion surges.* The frame pacer repaid lost time in bursts. A new rule held full speed (Miami 85 % → 98 %).

---

## 6. Fun findings (curiosities with little or nothing online)

- **FLAT.LEV**: Driver 1's disc ships an unused level, a tiny flat test ground with one square road loop and a few test
  objects. The game never loads it. It has no car set, so forcing it crashes.
- **Newtown** is the credits city, reachable in the retail game only via Cheats → Credits. Wikipedia calls it Newcastle
  (Reflections' home town).
- **Three beta cars hidden in IVIEW.LEV** (the Interview level). Two are early, slightly smaller versions of final Miami / San
  Francisco cars. The third is a distinct early design and is now drivable as "Beta Car (Interview)".
- **The December 1998 Driver demo** (Euro Demo 43) uses an older level format and a yellow beta Buick with black bonnet stripes.
  Its cop car is the retail Interview-level police car.
- **Las Vegas' fake garage switch**: in Driver 2's Take a Ride Vegas, a wall switch right next to a working garage door only
  plays a "garage door" sound and moves nothing. By the code, three other doors would also flap every frame after the
  rooftop secrets are done.
- **Driver 1's empty-region gap** (see "hard problems"): an original Driver 1 bug that Driver 2's code fixed.

---

## 7. Known limitations / still in progress (don't over-promise)

- **Not on a real PS1 yet.** It is a design goal, and several parts are still PC-only.
- **Driver 2 story missions are in test builds**, not yet in the approved dev build. Probe-56 feedback lists mission bugs:
  overlapping messages, missing C4 / bomb-timer sounds, missing helicopter textures in the final mission, and a minimap that
  doesn't refocus after some intros.
- **Visual glitches remain** in places. Some building interiors and walls look see-through at certain angles (Caine's compound,
  Havana tunnel and secret area), far objects stretch, Rio shows water through some road tiles, the sky below the horizon still differs
  from Driver 1's look, and car light / smoke positions are off on some cars.
- **Gameplay rough edges:** a car you get out of can lose wall collision, some parked cars have drivers, and the chosen car isn't used in
  every mission. Fixes for these are in progress.
- **Attract demos** can still get stuck, and returning from one can break the main menu. A fix is in progress.
- **Rewind** occasionally unloads things (could not be reproduced yet).
- **Performance:** dense downtown Chicago runs a bit below Driver 1's cities. A rare Chicago hang (C81) is unresolved and waits for a snapshot.
- **Renderer vs Beetle** speed goal not yet confirmed. Anti-aliasing is still being researched.
- A "Dense traffic" cheat was dropped because of PS1 memory limits.
- Per-city Driver 2 police voices are not done.

---

## 8. Terminology (use these consistently)

- **D1 / D2**: Driver (1999) / Driver 2 (2000), both PS1.
- **Recomp / driver-recomp**: the PS1 program translated to native PC code (the base this project builds on).
- **Driver 1 Pro**: the one Mods-launcher switch that turns on all of this project's additions. Off = classic Driver 1.
- **Take a Ride**: Driver 1's free-roam mode (pick city, time / weather, car).
- **Undercover**: the story mode. D1's own campaign, and now D2's campaign as "New Game (Driver 2)".
- **Driving Games**: Driver 1's mini-modes: Pursuit, Getaway, Cross Town Checkpoint, Trail Blazer, Survival, Dirt Track.
- **Tanner**: the hero. "On foot" = Tanner walking outside the car.
- **Probe**: a numbered, self-contained test build the owner plays and reviews (latest: probe 56, "d2 cities 56").
- **Dev build (build-dev)**: the owner's everyday copy, updated only with approved probes. **build-release** is frozen until a
  release is declared.
- **C-row (C123)**: one numbered issue / feature in the roadmap.
- **Snapshot**: a one-button capture (screen + memory) the owner takes in game to report a bug.
- **Gates / runner**: the automated tests every probe must pass before publishing.
- **REDRIVER2**: reverse-engineered Driver 2 source, used as the reference for all Driver 2 behaviour.
- **PS1-native vs PC-only**: works within real PS1 limits vs needs a PC (PC-only extras go into "Max Quality (PC only)").
- **Extra draw distance / Uncap CPU**: options for a farther view and holding 30 FPS on weaker PCs.

---

## 9. Rules for the video

- **Requires your own discs.** Say it clearly: you need Driver 1 (USA) and both Driver 2 discs. No game data, disc images,
  converted levels or game files are shared or linked. Don't imply a download of the game.
- **Credit upstream:** driver-recomp by alexbeavs (psxrecomp), REDRIVER2, OpenDriver2Tools. Say it's an unofficial fan
  project, not affiliated with the original developers or publishers.
- **No private info:** don't show or name the owner, their accounts, emails, desktop, folder paths or file names from their PC, or
  their save files. Keep any screen capture to the game window and the launcher.
- **Status honesty:** use the labels. Say "in testing" for [PROBE] items and "planned" for [WIP]. Never say it runs on a real PS1
  yet. No release dates or time estimates.
- **Terms:** use the names in section 8 (Driver 1 Pro, Take a Ride, Undercover, Driving Games, probe, dev build).
- **Keep Driver 1's identity:** the project's own rule is that menus, fonts and HUD stay Driver 1's. Present it as "Driver 1 with
  Driver 2's world", not as a Driver 2 remake.
