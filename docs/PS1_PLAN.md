# Driver 1 with eight cities on a real PlayStation: the plan

Worker #393, 22.12.2026, ROADMAP C896 / Milestone 8. Desk study: no game was run, nothing was built.
The full feature list is in `features.tsv` (110 rows). Level sizes are in `level_budget.tsv`.

## 1. Summary in plain language

**Is it possible?** A small version: probably yes. All of today's features: no. The eight cities themselves: possible later,
but the four full Driver 2 cities need serious memory work first.

**Why is it hard?** The cities are ordinary Driver 1 level files and already use the PlayStation's picture memory correctly.
But around the original game sits a large PC program (roughly 60,000 lines) that helps it along: it tells the cars how high the ground
is, runs Tanner on foot, the Driver 2 missions, the new menus and much more. A PlayStation has only the disc and 2 MB of memory.
Everything the PC program does must be moved into that space, or left out.

**What the 110 features look like**

| Class | Meaning | Count |
|---|---|---|
| 1 | Works on a PlayStation as it is | 9 |
| 2 | Easy move: little code or ready-made data | 28 |
| 3 | Must be rewritten | 23 |
| 4 | PC only, for good (sharp picture, rewind, Extra draw distance, launcher ...) | 16 |
| 5 | Could come later, not needed for a first version | 34 |

**The biggest problem is memory.** A full Driver 2 city is about 220 to 350 KB too big, in a machine with 2,048 KB.
The good news of this study: **the small Driver 2 multiplayer maps are much lighter.** In our own memory snapshots they already
keep all their buildings and objects in genuine PlayStation memory. The Chicago one still has about 235 KB free.

**Recommendation: go in small steps, ending at Driver 2's Chicago multiplayer map as a free ride.**

1. An unchanged Driver 1 disc that we wrote ourselves. It proves we can make discs.
2. The same disc with our repairs in the game program. It proves they work without the PC program.
3. Newtown and the Desert as places to drive. First new content, lots of free memory.
4. Driver 2's Chicago multiplayer map as a Take a Ride, first with Driver 1's traffic. First real Driver 2 streets on a PlayStation.

Each step ends with a test and a clear stop or go. If a step fails, the steps before it are still worth having.

**What the first version would not have:** Tanner on foot, Driver 2 missions, the full Driver 2 cities, new cheats, car colours, the
new map pages. Driver 1's own story and cities stay on the disc.

**What you need to decide**
- Is there a real PlayStation that can start self-made discs? A normal one refuses them. Without it, we can build and check, but not prove.
- May an emulator be used on another PC for a check in between? DuckStation is not to be used on this PC.

The disc would contain game data, so it could only ever be made from your own discs and could not be handed out.

---

# Technical part

Marks: **[M]** measured in this project, **[C]** calculated from measured numbers, **[E]** estimate, **[G]** general PlayStation knowledge, not
checked here. "NOTES" = `driver_personal/chicago/NOTES.md`, "ARCH" = `NOTES_ARCHIVE.md`.

## 2. Budgets

### 2.1 Main memory (2,048 KB)

| Address | Content | Mark |
|---|---|---|
| 0x80010000 | Driver 1 program, 555,008-byte file | [M] |
| 0x800D0200 / 0x800D4400 | two draw-order tables | [M] ARCH 25419-25470 |
| 0x800D8600 / 0x800F6600 | two primitive buffers, 120 KB each | [M] |
| 0x80115600 | model table, 2048 entries, 8 KB | [M] |
| 0x80117600 .. 0x801F8BBC | level memory, 901 KB | [M] |
| 0x801FABBC .. 0x801FE000 | replay tape, 13 KB fixed | [M] ARCH 17089-17097 |
| up to 0x801FFFF0 | stack | [M] |

The original Driver 2 lived with a level heap of 870,332 bytes (REDRIVER2 `Game/C/system.h:45`), about the same as ours. So a full Driver 2
city can fit in principle, but with Driver 2's own tighter formats and not with today's conversion.

**Free level memory while driving** (highest heap end to 0x801F8BBC):

| Map | Free KB | City objects counted? | Source |
|---|---|---|---|
| Miami / San Francisco / Los Angeles, day | 67 / 80 / 81 | yes | [M] ARCH 25419 |
| New York day | 7; 3.7 in missions 34, 41, 42 | yes | [M] same, ROADMAP C827 |
| Newtown | 406 | yes | [M] own dump reading |
| Interview | about 570 | yes | [M] ARCH 25419 |
| **MP Chicago** | **231-235** | **yes** | [M] own dump reading |
| MP Havana | 201 | yes | [M] own dump reading |
| MP Rio | 133 (an older dump: 77) | yes | [M] own dump reading |
| MP Vegas | 44 (level version unclear, perhaps with Extra draw) | yes | [M], weak |
| Chicago / Havana / Vegas / Rio, day | 156 / 55 / 57 / 150 | **no**, another 184-235 KB | [M] |

**What Driver 2 cities still need on top**

| Item | KB | Mark |
|---|---|---|
| City objects, full city: Chicago 217, Havana 184, Vegas 235, Rio 234 | 184-235 | [M] |
| Ground data resident, full city: Chicago 107, Havana 100, Vegas 102, Rio 139 | 100-139 | [M] |
| Ground data resident, MP map: Chicago 77, Havana 86, Vegas 94, Rio 121 | 77-121 | [M] |
| Ground data after re-packing per region | 44-120 | [E] NOTES C37 |
| Car polygons, six models | 34 (22 used) | [M] |
| Car tables (damage, lamps, wheels) | about 10 | [E] |
| Driver 2 traffic brain incl. road data | 50-59 | [M] |
| Tanner on foot: code 12.6, model 44, glue 6-10 | about 65 | code/model [M], glue [E] |
| Driver 2 mission core / lead-car brain | 13.6 / 51 | [M] |

**Balance**

| Map | After objects, ground, cars, tables | With Driver 2 traffic too |
|---|---|---|
| **MP Chicago** | **about +114 KB** | **about +55 KB** |
| MP Havana | about +71 | about +16, tight |
| MP Rio | about -32 | needs a diet |
| MP Vegas | about -94 (weak starting number) | needs a diet |
| Chicago / Havana / Vegas / Rio, full | about -212 / -273 / -324 / -267 | about 50-59 worse |

All [C] from the tables above; new code (a few KB) not included. Good to roughly 15 KB for the first two rows.

**Ways to win memory for the full cities (later):**
- Driver 2's packed city objects: 8 instead of 16 bytes (REDRIVER2 `Game/engine/cell.h:4-21`), and 2- instead of 4-byte cell entries (`map.c:65-66`). Saves about
  143 / 127 / 182 / 151 KB for Chicago / Havana / Vegas / Rio [C]. This was not in our notes. It needs changes in Driver 1's draw and collision code.
- Re-pack the ground data per region: up to about 50 KB [E].
- Drop the converted Driver 1 ground table once the Driver 2 lookup is native: 26-60 KB [M].
- Smaller area model pools (160-238 KB now, Driver 1's cities use 64-100 KB) [M].

On paper these together cover the gap, but with little to spare once traffic is added, and the savings overlap with untested changes. Unproven; Chicago has the best chance, Vegas the worst.

### 2.2 Free program space

- The patched program differs from the original in 3,575 words [M]. Its unused gaps are used up; an earlier search found no free gap for about 60 words [M].
- New code must therefore be a separate block, loaded from the disc into level memory, or replace something else.

### 2.3 Picture memory (VRAM, 1024 x 512)

Two screen buffers on the left, 14 texture pages plus one short page and the colour strips on the right [M]. All cities already obey this.
**Not a blocker.** The Chicago MP map has a single area, so no texture switch while driving at all.

### 2.4 Sound memory (512 KB)

Free in Take a Ride: 52 KB in Driver 1 cities, 149-176 KB in Driver 2 cities [M]. Tanner's sounds need 12 KB [M]. **Not a blocker** for free rides. Missions use part of it.

### 2.5 Disc

| Item | Sectors | Mark |
|---|---|---|
| Driver 1 disc in total | 317,615 | [M] |
| of which movies | 254,243 (80 %) | [M] |
| of which music and speech / levels | 45,392 / 14,456 | [M] |
| 74-minute / 80-minute disc | about 333,000 / 360,000 | [G] |
| Four Driver 2 cities, day and night / day only | 61,440 / 30,735 | [M] |
| Four MP maps, day and night | 11,928 | [C], night taken as large as day |

- One MP map, or even one full Driver 2 city, fits beside everything already on the Driver 1 disc.
- All eight cities as free rides fit on one disc only if most movies go. Both full stories with all movies need more than one disc.
- Speed: 300 KB per second at double speed [G]. An area change reads 160-265 sectors [M], so 1.1-1.8 s plus head movement [C]. The full cities have 67-116 street cells
  where the car can outrun the loading [M, offline]. The game then stops and waits, as the original does. Today the PC hides this.

### 2.6 Processor and graphics chip

- At 100 % PlayStation speed our PC version gives Miami 25-27, Los Angeles 19-22, New York 22, busy Chicago 20-25 pictures per second [M].
- Those numbers are **too friendly**: our program does not count the drawing time of the graphics chip and not all memory delays. A console will be slower; how much, only a console tells.
- Ground lookup: about 150-250 instructions per call [E]. Driver 2 traffic: about 4,500 instructions per car and frame, 20 cars about 8 % of a 30-FPS frame [M count, optimistic].
- Primitive buffer: Vegas at night filled 95 % of its 120 KB [M]. Guards against overflow exist in the program.

## 3. Hard blockers

1. **Memory of the full Driver 2 cities**: short by about 210-325 KB, more with Driver 2 traffic. City objects now sit in memory a PlayStation does not have (0x9F002000).
2. **The Driver 2 ground lookup is PC code with PC data** (1.4-2.2 MB per city on the host). Without it ramps, bridges, kerbs and garages are wrong. Every Driver 2 map needs it.
3. **No free space in the program** for new code. A loader for extra code blocks comes first.
4. **The patched program depends on the PC program.** Burnt as it is, it would crash: the police code reads its table address from 0x800933D4-E0
   (`exe_patches.py` 2470-2516), which the PC program fills every frame; empty means it writes over the console's own system memory. The light table at 0x80093750 and the
   object switch at 0x80097890 also need a start value. Cure: a small start-up routine on the disc, or leaving those patches out (`CHI_EXCLUDE_PATCHES`).
5. **Area change**: the PC keeps a 168-229 KB copy of the old roads. No room for that; the original waiting must return. (Not needed for the single-area Chicago MP map.)
6. **No tool that writes a disc image.** We can read discs and patch sectors, not lay out a new disc.
7. **New York has 3.7-7 KB free.** Any extra resident code must stay out of New York.
8. **Speed is unproven**, see 2.6.

Not blockers: picture memory, sound memory in free rides, the model table (8 KB, already in real memory), and the 2 x 320 KB primitive buffers (only Extra draw distance,
Nightmare and Hell use them; those stay on the PC).

## 4. Building and testing a disc

**Here already**
- `chicago/psxiso.py` reads disc files; `chicago/build_package.py` changes directory entries; `devtest/c701/tools/patch_mladder.py` recomputes the check codes of a
  sector (compared equal on an untouched sector, ARCH 23219-23221); `psxrecomp/tools/prepare_disc.py`.
- A PlayStation compiler (gcc 12.3, mipsel) that already built the Driver 2 traffic, Tanner and mission core; `mipsrun.c`, which runs such code on the PC and compares it with the host version.
- `D:/recomps/tools/ghq.py` (code map), the runner and its RAM reading.

**Missing:** a disc writer (file system, movie and music sectors, check codes); a start-up routine; a loader for code blocks; an address checker; a "bare" test mode in which our PC version runs
with every helper off and no extra memory.

**Checks possible on this PC, in this order**
1. Disc: write the original again and compare sector by sector. Then list every file through our own reader.
2. Program: search the finished program and code blocks for addresses outside PlayStation memory.
3. New code: run the PlayStation build in `mipsrun` and compare with the host result over many positions.
4. Bare mode in our own PC version: helpers off, extra memory off, any access to it is reported. This needs a build and game runs, so it needs its own go.

**Emulator:** DuckStation must not run on this PC. A check on another PC would need the user's explicit yes. It would show whether the disc starts and the memory plan holds.

**Only a real console proves:** starting a self-made disc at all, disc head movement and loading pauses, real frame rate, memory timing and bad-alignment crashes our version forgives, sound loading, memory cards.

## 5. Options for the first version

| | A. Driver 1, repaired | B. A + Newtown and Desert | C. B + Driver 2 Chicago MP map | D. One full Driver 2 city |
|---|---|---|---|---|
| What the player can do | Original game with our repairs | Also drive in two unused Driver 1 maps | Also drive in Driver 2's Chicago arena, by day | Take a Ride in all of Chicago |
| New work | Disc writer, start-up routine | Two menu entries, start places | Code loader, ground lookup, car data | C plus packed objects, smaller pools, area waits |
| Memory | As the original | About 400 KB free in Newtown [M] | About +114 KB [C] | About -212 KB [C] |
| Disc | Fits | Files already there | About 900 more sectors [M] | About 8,750 more sectors, day [M] |
| Risk | Low | Low | Medium: ground lookup, speed | High: memory may never close |
| Worth | Proof only, little new to see | First new places | First real Driver 2 content | The real goal, too big as a start |

E (all eight cities) comes after D and is no first version.

**Recommended: C, reached through A and B.** A alone shows the player almost nothing. B is safe, but does not touch the Driver 2 problem. D fails on memory before anything can be seen.
C solves the two things every later Driver 2 city needs (code loader and ground lookup) in the map with the most free memory, no area changes, 367 models (below Driver 1's old limit of 800) and
1.8 MB on disc.

## 6. Work steps with stop / go

| Step | Work | Go when | Stop or change when |
|---|---|---|---|
| 1 | Disc writer: write the original Driver 1 disc again | Image equals the original sector by sector, or every difference is explained | Movie or music sectors cannot be reproduced: patch the original image in place instead (enough for A and B) |
| 2 | Start-up routine; sort the program patches into "needed on a console" and "leave out"; address checker | No address outside PlayStation memory can be reached; every word the PC used to fill has a start value | A needed patch cannot live without the PC program: leave it out |
| 3 | Bare mode test of A in our PC version (own go needed) | Miami and New York drive with helpers off; no access to extra memory; New York keeps at least today's free memory | New York runs out: use the original program parts there |
| 4 | **First console test (A)** | Starts, menu, one Miami ride, save and load | Does not start: stop all further work until the reason is known |
| 5 | Newtown and Desert in the menu (B), replacing or sharing existing rows | Both can be driven, back to the menu, again, in bare mode; then on the console | Frame rate clearly below Miami on the console: find out why first |
| 6 | Code loader + ground lookup, with re-packed ground data for the Chicago MP map | PlayStation build equals the host version at every tested position; code and data stay within 80 KB | Over 110 KB, or results differ: re-pack first, do not go on |
| 7 | Chicago MP map in bare mode: level, car data, sounds, start place, Driver 1 traffic | Ride with ramps and kerbs correct; at least 40 KB free at the worst moment | Less than 20 KB free: reduce car models before anything else |
| 8 | **Console test (C) = first version** | Playable, no loading stalls, frame rate close to Miami on the same console | Clearly slower: fewer cars or shorter view; if that is not enough, stay at B |
| 9 | Option: Driver 2 traffic in this map | At least 20 KB still free, no visible slowdown | Otherwise keep Driver 1's traffic |

After that, each with its own go: MP Havana, then the packed objects as a pure memory test for the full Chicago (still on the PC), then Tanner on foot.
The packed-object test decides whether full Driver 2 cities on a console are realistic.

## 7. Risks

- **Ground lookup** is the heart of C and carries many special rules (tunnels, bridges, water). The MP map needs only part of them; which part is not checked yet.
- **Frame rate** may disappoint: our PC figures leave out the graphics chip.
- **Free memory of MP Chicago** comes from existing snapshots, not from a worst-case drive. Step 7 must measure it.
- **Hidden dependence on the PC program**: known cases are listed in blocker 4; more may turn up in step 3.
- **Two versions**: console code and PC code can drift apart. Rule: one source, compiled for both, as already done for the Driver 2 traffic.
- **Console**: a machine that starts self-made discs is required for steps 4, 5 and 8.

## 8. Corrections to older notes

- NOTES.md line 619 calls the replay buffer (up to 80 KB) a place to save memory. It is a fixed 13 KB block (ARCH 17089-17097), so there is nothing to win.
- NOTES give "about 360 KB" as the missing memory for Chicago, without ground data (NOTES 527-534, 58 KB free then). The heap has since shrunk: with ground data included it is
  now about 212 KB for Chicago, and 212-324 KB over the four cities (262-383 KB with Driver 2 traffic).
- The notes list city objects as living in extra memory. For the four MP maps this is no longer true.
