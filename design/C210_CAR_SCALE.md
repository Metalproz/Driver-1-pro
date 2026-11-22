# C210 car scale: Driver 1 cars vs Driver 2 cars (lev-analyst, 06.11., offline)

User (06.11.): D1 cars look a little bigger than D2 cars in every map; D2 cars in D1 maps look slightly too small.
Scripts: `design/c210/c210_packs.py` (all 74 packs of `chicago/work/polish_carpacks_8`: MCLN extents, WHEL, CBOX),
`c210_storey.py` (storey spacing of tall building models), `c210_kerb.py` (flat tiles with a kerb step).

## 1. Measured car sizes (D1 units; D2 cars as built today = D2 x 1.32)

| group | n | length | width | body height | wheel R | car-car box (full x / z) |
|---|---|---|---|---|---|---|
| D1 all (Miami, SF, LA, NY, Newtown, Interview) | 35 | 1087 | 404 | 257 | 73 | 372 / 1040 (exe constant, every car) |
| D2 Chicago (m00-03, 12) | 5 | 1012 | 368 | 219 | 66.8 | 346 / 1014 |
| D2 Havana (m00-04; no Mini) | 5 | 932 | 361 | 237 | 66.6 | 355 / 949 |
| D2 Rio (m00-04) | 5 | 881 | 343 | 217 | 59.8 | 334 / 892 |
| D2 Las Vegas (m00-04, 12) | 6 | 963 | 363 | 215 | 64.2 | 332 / 966 |
| **D2 all regular** | 21 | 948 | 359 | 222 | 64.3 | 341 / 956 |
| **D1 / D2 ratio** | | **1.146** | **1.124** | **1.160** | **1.135** | 1.09 / 1.09 |

So a regular D2 car is **~12 % smaller** than a regular D1 car (length -13 %, width -11 %, height -14 %, tyres -12 %).
Its collision box is 8 % smaller than D1's (the D1 box is one exe constant, a little smaller than most D1 bodies).

Against the real cars (names from design/previews/car_names.json, rough real lengths):
- D1: 211 D1 units per metre (sd 13, 10 cars: Gran Torino 5.47 m = 1152, '69 Camaro 4.72 m = 1090, DeVille 5.62 m = 1100, ...).
- D2: 143 D2 units per metre (sd 8, 17 cars: Delta 88 5.69 m = 789, Mini 3.05 m = 420, Bel Air 4.97 m = 680, ...)
  = 188 D1 units per metre after x 1.32.
- Both games model their cars true to their own world (see 3); only the unit differs: 211 / 143 = 1.48.

## 2. What D2 cars get today

| part | D2 car (any map) | D1 car (any map) |
|---|---|---|
| model vertices + bounding sphere (clean / damage / low) | x 1.32 (polish_cars.SCALE, C57) | x 1.0 |
| cosmetics row (lights, smoke, exhaust, wheel disp / ride rows C144/C162) | x 1.32 + cog shift | D1 own |
| wheel size (WHEL) | LCF wheelSize x 1.32 | 73 / rim 101 |
| car-car + wall box (CBOX, C150/C168) | colBox x 1.32 | 186 / 520 exe |
| shadow (SHDW), light sizes | cPoints x 1.32; D2 fixed light sizes x 1.32 | D1 engine |
| camera (C163) | regular = D1 camera; big / small by D2 distance ratio | D1 |
| thrust | D2 powerRatio x 1.32 (THRS) | D1 |

The same factor is used in D1 and D2 maps: one CPK per car, no target-dependent scale (plugin has none either).

## 3. Each game's world vs its cars (why the gap exists)

| measure | D1 | D2 (own units) | D1 / D2 |
|---|---|---|---|
| storey (mode of vertex-level spacing, tall models) | 750 (all 4 cities) | 512 (1024 = 2 storeys) | 1.465 |
| road tile width (worldscale.py) | ~1550 | ~1060 | 1.46 |
| lane | (D1 AI cell 1500 = nav grid, not a painted lane) | 512 (dr2roads.h lanes x 512) | - |
| kerb step (flat tiles, rough) | 25-29 | 15-19 | ~1.5 |
| units per real metre (cars) | 211 | 143 | 1.48 |
| regular car length / storey | 1087 / 750 = 1.45 | 718 / 512 = 1.40 | cars 3 % bigger in D1 |
| people | D1 has no pedestrians | Tanner/peds root ~130 above ground (~0.95 m hip) | - |

So in each original game a car has the same size relative to its own world (within ~3 %). The true D2 -> D1 factor
is **~1.46**, but our world scale is **1.32** because Driver 1's 350-region cap only fits Chicago at 1.32
(worldscale.py docstring). D2 cars follow the world (x 1.32), so:
- D2 cars in D2 maps: faithful (they match the converted buildings and lanes).
- D1 cars in D2 maps: ~11 % too big (factor 1.32 / 1.465 = 0.90 would be right).
- D2 cars in D1 maps: ~10-12 % too small (factor 1.465 / 1.32 = 1.11 would be right; 1.146 to match D1 means exactly).
That is the user's observation: the gap is ours (the 1.32 cap), not in the originals.
Scaling the D2 cities up to 1.46 is ruled out (region cap).

## 4. Options

| | what changes | where | C61 (classic D1) | PS1 (M8) | verdict |
|---|---|---|---|---|---|
| A: D2 cars x 1.11 everywhere (car scale 1.465) | all pack data: models, COSR, WHEL, CBOX, SHDW, ride rows, specials; converter lump 28 / cos / box / whl / spc for D2 traffic | polish_carpack + polish_cars/convert (one SCALE switch) | untouched | data only | fixes D1 maps, but D2 cars become 11 % too big for D2 roads/buildings (car width / lane 0.53 -> 0.59), C129 traffic gaps, and every approved D2-city car (C144/C162/C163/C168) changes. No. |
| B: per map: D2 cars x 1.11 in D1 maps; D1 cars x 0.90 in D2 maps | the same pack fields, per target | pack builder emits a second variant per car (D2 car -> "D1-map" pack, D1 car -> "D2-map" pack); loader picks by target city | untouched (D1 car in D1 city loads no pack) | data / files on CD | **recommended** |
| C: only D1 cars x 0.90 in D2 maps | D1 packs only | as B, half of it | untouched | data | fixes half the report (D2 cars in D1 maps stay small) |
| D: leave as is | - | - | - | - | not faithful: in the originals both car sets match their worlds |

B details:
- D2 car in a D1 map, factor 1.11 (= world ratio 1.465 / 1.32; leaves the originals' own 3 % gap): model, MDMG, MLOW,
  bounding spheres, COSR (lights, smoke, fire, exhaust, wheel disp / ride rows), WHEL (64 -> 71, D1 73), CBOX
  (341 / 956 -> 378 / 1061 = D1's 372 / 1040 within 2 %: boxes stay matched to the body, C168), SHDW, light sizes
  (pps length ratio). Specials (bus, fire engine) the same factor.
- D1 car in a D2 map, factor 0.90: the same fields of the D1 packs (WHEL 73 -> 66, CBOX 186 / 520 -> 168 / 468).
- Unchanged: thrust THRS and HNDL twist (speed stays each map's own; regular-size band of C165 still 'regular');
  C163 camera: regular cars keep D1's camera (still regular after the factor), big / small keep their D2 ratio.
- Do it in the builder (pc.SCALE x factor, then the existing fit / ride / shadow code), not at load time: every
  derived value is computed once in Python, exactly as for today's packs; the loader only picks the file.
- Checks after: c162_ride, c168_walls, c163_cam, c157_carpack in one D1 and one D2 city; side-by-side screenshot
  D1 car vs D2 car in Miami and in Chicago.

Decision for the user: B (recommended) or A; factor 1.11 (faithful) or 1.146 (exact D1 average length).
