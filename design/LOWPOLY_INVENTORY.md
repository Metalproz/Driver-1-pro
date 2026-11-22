# C227(a) Low-poly (LOD) inventory: every car model, every city, every car pack

Generated 2026-11-07 (lev-analyst for Infrastructure #57), offline, read-only. Machine-readable: `design/lowpoly_inventory.json`. Script: `C:\Users\USER\AppData\Local\Temp\claude\4e5552ceff0666e1\bc0743c4-8b54-4c68-9fcc-2142b718acbe\scratchpad\lod\build_inventory.py` (helpers `lodlib.py` next to it).
Sources: D1 USA v1.1 levels (setup_cache + CREDITS/TRAIN from the disc image), D2 USA v1.1 levels (reference pairs), probe 43 package (`devtest/_probe_pkgs/probe_d2_cities_43`: converted D2 city levels, specials sidecars, 74 car packs + 74 `_x` twins, nt_cop.bin).

**Engine facts that matter for Design** (FUN_8002E230 = Driver 1's far-car draw, LOWM 0x800A11F8[6]; NULL = car not drawn):
- Far cars get **no wheels, no shadow, no damage**: the low model is the whole silhouette. Driver 2 lows therefore have their wheels/tyres baked in (their bottom reaches -4..30 units, median 66, below the clean body's bottom); Driver 1 lows don't (D1 bodies sit low).
- Polygons are dispatched by the first byte through handler table 0x80089FFC (types 0-11, 16-23 valid; 12-15, 24-31 = NULL = skipped); palettised civilians go through 0x8008A1BC[type & 7]. Use only the types existing lows use: F3 (0), F4p (17), FT3 (20), FT4 (21), GT3 (22), GT4 (23), FT3/FT4 (4/5).
- Vertices: screen XY are written to scratchpad 0x1F800044 (4 B each) and Z below 0x1F800240 -> **<= 125 vertices** (existing lows: D1 16-36, D2 52-91).
- Driver 1's per-model low row (0x800A1210, 6 x 50 B, cleared per low polygon by FUN_8003E540; filler FUN_8003ECCC is an empty stub) fits 50 polygons; D2 lows (66-126) already run past it harmlessly (rows stay zero). **<= 50 polygons = native-safe.**
- Textures: Driver 2 lows reuse the clean model's own textures (39 of 39 D2 pairs: low (page, texture) set is a subset of the clean's). Driver 1 lows use separate low-detail textures (cop: POLICE / POL1 + page-0 texture 0; civilians: SIDE1 / TOP1 / UNDER; LA choice 0: page 255 only), 2 of 19 D1 pairs are subsets. -> designed lows should **reuse the clean model's textures** (no new VRAM, works in packs via page bytes 0xFA/0xFB).
- Player car = resident 0. Packs (car select) replace clean/damage/low[0] only for choice 0, and low[0] **only when the pack has an MLOW chunk** (driver_chicago.c pack_model_entry: `if (!c) continue;`), otherwise low[0] keeps the level's choice-0 low.

## Existing pairs: low/clean ratios (budget reference)

| set | pairs | low/clean polys min / median / max | low/clean verts | low size |
|---|---|---|---|---|
| D1 cop lows (36 v / 50 p) | 5 | 0.33 / 0.34 / 0.34 | 0.38 / 0.40 / 0.41 | 36 v / 50 p |
| D1 civilian / generic lows | 14 | 0.08 / 0.11 / 0.15 | - | 16-20 v / 14-18 p (a shared box) |
| D2 (all 4 cities, disc, vs the unfitted clean) | 39 | 0.26 / 0.30 / 0.50 | 0.41 / 0.46 / 0.73 | 52-91 v (median 58) / 66-126 p (median 74) |

Recommended budget for a missing Driver 1 car (clean 146-250 polygons): **36-45 vertices, 40-50 polygons** (the D1 cop pair, the only car-shaped D1 low; D2 ratio 0.30 x 230 = 69 would exceed the native 50 row). Mostly GT4/FT4 quads, flat F3 for dark glass/underside, textures = the clean model's own (body sides, bonnet, roof, front/back).

## 1. Per city: every lump-28 slot (clean v / p, low v / p)

bbox = low vs clean width / length difference and the fraction of low vertices near a clean vertex (height ignored: D2 lows include wheels). SHARED = Driver 1's shared low box reused by several different cars (retail behaviour).

### Driver 1 cities (retail levels)

| city | entry | role | name | clean B / dmg B / low B | clean v / p | low v / p | low/clean | bbox | clean types | low types | status |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Miami | 0 | cop (resident 1) | Miami Police Car | 5052 / 732 / 1700 | 87 / 149 | 36 / 50 | 0.34 | ok (w -6%, len -1%, near 1.00) | F3:24 FT3:10 FT4:6 GT3:96 GT4:13 | F4p:3 FT3:32 FT4:15 | OK |
| Miami | 1 | civilian (resident 2) | 1974 Ford Gran Torino Elite | 4668 / 836 / 672 | 100 / 134 | 16 / 16 | 0.12 | ok (w -1%, len -3%, near 1.00) | F3:24 FT3:10 FT4:8 GT3:38 GT4:54 | FT4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Miami | 2 | civilian (resident 3) | 1973 Ford Torino | 4576 / 916 / 672 | 110 / 124 | 16 / 16 | 0.13 | ok (w +2%, len +5%, near 1.00) | F3:14 F4:4 FT4:9 GT3:26 GT4:71 | FT4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Miami | 5 | player choice 0 | 1970 Buick Skylark | 8992 / 1044 / - | 126 / 233 | **MISSING** | - | - | F3:22 FT3:20 FT4:5 GT3:176 GT4:10 |  | MISSING |
| Miami | 6 | player choice 1 | 1980 Oldsmobile Cutlass Supreme | 8992 / 1004 / - | 121 / 237 | **MISSING** | - | - | F3:24 FT3:28 FT4:1 GT3:184 |  | MISSING |
| Miami | 7 | player choice 2 | Traffic Car 7 | 7900 / 892 / - | 107 / 210 | **MISSING** | - | - | F3:24 FT3:30 GT3:156 |  | MISSING |
| Miami | 8 | player choice 3 | 1969 Chevrolet Camaro Z28 | 9428 / 1044 / - | 126 / 248 | **MISSING** | - | - | F3:20 FT3:36 GT3:192 |  | MISSING |
| San Francisco | 0 | cop (resident 1) | San Francisco Police Car | 5044 / 748 / 1900 | 89 / 148 | 36 / 50 | 0.34 | ok (w -8%, len -6%, near 1.00) | F3:24 FT3:6 FT4:8 GT3:94 GT4:16 | F4:3 GT3:32 GT4:15 | OK |
| San Francisco | 1 | civilian (resident 2) | 1978 Pontiac Bonneville Safari (st | 4972 / 676 / 672 | 80 / 146 | 16 / 16 | 0.11 | ok (w +7%, len +5%, near 0.88) | F3:20 FT3:4 FT4:10 GT3:112 | FT4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| San Francisco | 2 | civilian (resident 3) | Traffic Car 2 | 4644 / 628 / 672 | 74 / 138 | 16 / 16 | 0.12 | ok (w -4%, len +9%, near 1.00) | F3:20 FT3:18 FT4:2 GT3:94 GT4:4 | FT4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| San Francisco | 5 | player choice 0 | Traffic Car 5 | 7516 / 852 / - | 102 / 200 | **MISSING** | - | - | F3:24 FT3:26 GT3:150 |  | MISSING |
| San Francisco | 6 | player choice 1 | San Francisco Taxi | 5628 / 748 / - | 89 / 146 | **MISSING** | - | - | F3:24 FT3:6 FT4:8 GT3:90 GT4:18 |  | MISSING |
| San Francisco | 7 | player choice 2 | 1981 Dodge Ram (pickup) | 9144 / 1044 / - | 126 / 242 | **MISSING** | - | - | F3:20 FT3:43 FT4:6 GT3:173 |  | MISSING |
| San Francisco | 8 | player choice 3 | Traffic Car 8 | 8220 / 924 / - | 111 / 218 | **MISSING** | - | - | F3:24 FT3:30 GT3:164 |  | MISSING |
| Los Angeles | 0 | cop (resident 1) | Los Angeles Police Car | 4860 / 748 / 1888 | 89 / 148 | 36 / 50 | 0.34 | ok (w -5%, len -2%, near 1.00) | F3:4 FT3:120 FT4:24 | F4p:3 GT3:32 GT4:15 | SHARED (D1 retail low) |
| Los Angeles | 1 | civilian (resident 2) | Traffic Car 1 (pickup) | 4236 / 604 / 556 | 71 / 132 | 16 / 14 | 0.11 | ok (w -6%, len -0%, near 0.88) | F3:34 F4:4 GT3:92 GT4:2 | FT4:14 | OK |
| Los Angeles | 2 | civilian (resident 3) | Traffic Car 2 | 5028 / 700 / 664 | 83 / 149 | 16 / 16 | 0.11 | **off** (w +15%, len +13%, near 0.75) | F3:24 FT3:6 FT4:8 GT3:108 GT4:3 | F4p:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Los Angeles | 5 | player choice 0 | Traffic Car 5 | 8420 / 1020 / 932 | 123 / 217 | 20 / 18 | 0.08 | **off** (w -1%, len +3%, near 0.80) | F3:24 FT3:10 FT4:10 GT3:158 GT4:15 | GT4:18 | SHARED (D1 retail low) |
| Los Angeles | 6 | player choice 1 | 1974 Chevrolet Camaro | 9432 / 1044 / - | 126 / 249 | **MISSING** | - | - | F3:24 F3:1 FT3:32 GT3:192 |  | MISSING |
| Los Angeles | 7 | player choice 2 | Los Angeles Police Car (player cop | 9684 / 1052 / - | 127 / 250 | **MISSING** | - | - | F3:24 GT3:226 |  | MISSING |
| Los Angeles | 8 | player choice 3 | Traffic Car 8 | 8236 / 924 / - | 111 / 218 | **MISSING** | - | - | F3:24 FT3:26 GT3:168 |  | MISSING |
| New York | 0 | cop (resident 1) | New York Police Car | 5052 / 732 / 612 | 87 / 149 | 16 / 16 | 0.11 | ok (w -8%, len -3%, near 1.00) | F3:24 FT3:10 FT4:6 GT3:96 GT4:13 | FT3:4 FT4:12 | SHARED (D1 retail low) |
| New York | 1 | civilian (resident 2) | Traffic Car 1 | 5012 / 684 / 672 | 81 / 150 | 16 / 16 | 0.11 | ok (w -13%, len -8%, near 1.00) | F3:24 FT3:18 FT4:4 GT3:102 GT4:2 | FT4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| New York | 2 | civilian (resident 3) | New York Taxi (dark livery) | 4968 / 732 / 672 | 87 / 147 | 16 / 16 | 0.11 | ok (w -9%, len -3%, near 1.00) | F3:24 FT3:10 FT4:11 GT3:92 GT4:10 | FT4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| New York | 5 | player choice 0 | Traffic Car 5 | 9228 / 1044 / - | 126 / 239 | **MISSING** | - | - | F3:22 FT3:15 FT4:5 GT3:193 GT4:4 |  | MISSING |
| New York | 6 | player choice 1 | New York Taxi | 5628 / 748 / - | 89 / 146 | **MISSING** | - | - | F3:24 FT3:6 FT4:8 GT3:90 GT4:18 |  | MISSING |
| New York | 7 | player choice 2 | New York Police Car (player cop) | 9500 / 1052 / - | 127 / 250 | **MISSING** | - | - | F3:24 FT3:30 GT3:196 |  | MISSING |
| New York | 8 | player choice 3 | Traffic Car 8 | 8404 / 940 / - | 113 / 222 | **MISSING** | - | - | F3:24 FT3:24 GT3:174 |  | MISSING |
| New York | 9 | player choice 4 | 1979 Cadillac Sedan DeVille | 7316 / 996 / - | 120 / 236 | **MISSING** | - | - | F3:24 FT3:212 |  | MISSING |
| Interview (IVIEW) | 0 | cop (resident 1) | Interview Police Car | 5296 / 804 / 1888 | 96 / 150 | 36 / 50 | 0.33 | ok (w -2%, len -3%, near 1.00) | F3:16 F4p:4 FT3:10 FT4:7 GT3:86 GT4:27 | F4p:3 GT3:32 GT4:15 | SHARED (D1 retail low) |
| Interview (IVIEW) | 1 | civilian (resident 2) | Traffic Car 1 | 4764 / 836 / 664 | 100 / 134 | 16 / 16 | 0.12 | ok (w -1%, len -3%, near 1.00) | F3:24 FT3:10 FT4:8 GT3:38 GT4:54 | F4p:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Interview (IVIEW) | 2 | civilian (resident 3) | Traffic Car 2 (pickup) | 3864 / 660 / 664 | 78 / 107 | 16 / 16 | 0.15 | ok (w -9%, len -7%, near 0.88) | F3:8 F4:4 FT3:18 FT4:5 GT3:36 GT4:36 | F4p:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Interview (IVIEW) | 5 | player choice 0 | Traffic Car 5 | 8992 / 1044 / 932 | 126 / 233 | 20 / 18 | 0.08 | ok (w -6%, len -2%, near 1.00) | F3:22 FT3:20 FT4:5 GT3:176 GT4:10 | GT4:18 | SHARED (D1 retail low) |
| Interview (IVIEW) | 6 | player choice 1 | Traffic Car 6 (untextured) | 8116 / 1060 / - | 121 / 201 | **MISSING** | - | - | F3:16 F3:8 GT3:140 GT4:37 |  | MISSING |
| Interview (IVIEW) | 7 | player choice 2 | Traffic Car 7 (untextured) | 8292 / 1060 / - | 127 / 201 | **MISSING** | - | - | F3:12 F4:8 GT3:140 GT4:41 |  | MISSING |
| Interview (IVIEW) | 8 | player choice 3 | Traffic Car 8 (untextured) | 7604 / 1060 / - | 105 / 190 | **MISSING** | - | - | F3:16 GT3:158 GT4:16 |  | MISSING |
| Newtown (CREDITS) | 0 | cop (resident 1) | (placeholder, not a car) | 908 / 236 / 908 | 25 / 24 | 25 / 24 | 1.00 | ok (w +0%, len +0%, near 1.00) | FT3:8 FT4:16 | FT3:8 FT4:16 | placeholder (not a car) |
| Newtown (CREDITS) | 1 | civilian (resident 2) | Jaguar XJ (coupe body, year unsure | 5252 / 836 / 664 | 100 / 149 | 16 / 16 | 0.11 | ok (w -2%, len +9%, near 1.00) | F3:16 F4:4 FT3:4 FT4:8 GT3:82 GT4:35 | F4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Newtown (CREDITS) | 2 | civilian (resident 3) | Traffic Car 2 (British saloon) | 5268 / 836 / 664 | 100 / 150 | 16 / 16 | 0.11 | ok (w +4%, len +9%, near 0.75) | F3:16 F4:4 FT3:6 FT4:10 GT3:84 GT4:30 | F4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Newtown (CREDITS) | 5 | player choice 0 | 1974 Jaguar XJ6 | 8976 / 1044 / - | 126 / 233 | **MISSING** | - | - | F3:24 FT3:16 FT4:5 GT3:178 GT4:10 |  | MISSING |
| Training/Desert (TRAIN) | 0 | cop (resident 1) | Training Police Car (untextured) | 5232 / 804 / 1888 | 96 / 150 | 36 / 50 | 0.33 | ok (w -2%, len -3%, near 1.00) | F3:16 F4:4 FT3:10 FT4:7 GT3:86 GT4:27 | F4p:3 GT3:32 GT4:15 | OK |
| Training/Desert (TRAIN) | 1 | civilian (resident 2) | Traffic Car 1 | 4668 / 836 / 664 | 100 / 134 | 16 / 16 | 0.12 | ok (w -1%, len -3%, near 1.00) | F3:24 FT3:10 FT4:8 GT3:38 GT4:54 | F4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Training/Desert (TRAIN) | 2 | civilian (resident 3) | Traffic Car 2 | 4576 / 916 / 664 | 110 / 124 | 16 / 16 | 0.13 | ok (w +2%, len +5%, near 1.00) | F3:14 F4:4 FT4:9 GT3:26 GT4:71 | F4:1 GT3:4 GT4:11 | SHARED (D1 retail low) |
| Training/Desert (TRAIN) | 5 | player choice 0 | Traffic Car 5 | 8992 / 1044 / - | 126 / 233 | **MISSING** | - | - | F3:22 FT3:20 FT4:5 GT3:176 GT4:10 |  | MISSING |
| FLAT | - | (no lump 28: no car models) | | | | | | | | | - |

### Converted Driver 2 cities (probe 43 package; day; night rows only where different; _xd levels identical: True)

| city | entry | role | name | clean B / dmg B / low B | clean v / p | low v / p | low/clean | bbox | clean types | low types | status |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Chicago | 0 | cop (resident 1) <- D2 m0 | Chicago Police Car (body: 1976 Ply | 9716 / 1060 / 3448 | 128 / 148 | 68 / 88 | 0.59 (0.35 of D2 252) | ok (w -5%, len -1%, near 1.00) | F3:8 F4:4 FT3:2 FT4:13 GT3:34 GT4:87 | F3:16 FT3:9 GT3:63 | OK |
| Chicago | 1 | civilian (resident 2) <- D2 m1 | 1972 Oldsmobile 442 | 9572 / 1052 / 3004 | 127 / 142 | 58 / 76 | 0.54 (0.31 of D2 248) | ok (w -7%, len -2%, near 1.00) | F3:8 F4:4 FT3:4 FT4:12 GT3:24 GT4:90 | FT3:38 GT3:36 GT4:2 | OK |
| Chicago | 2 | civilian (resident 3) <- D2 m2 | 1974 Oldsmobile Delta 88 | 9420 / 1044 / 2468 | 126 / 145 | 56 / 72 | 0.50 (0.30 of D2 244) | ok (w -1%, len +1%, near 1.00) | F3:8 F4:4 FT3:2 FT4:14 GT3:36 GT4:81 | F3:32 FT3:4 GT3:36 | OK |
| Chicago | 3 | civilian (resident 4) <- D2 m3 | 1976 Mercury Monarch | 9812 / 1076 / 2644 | 128 / 149 | 56 / 72 | 0.48 (0.28 of D2 254) | ok (w -6%, len -4%, near 1.00) | F3:8 F4:4 FT3:6 FT4:11 GT3:34 GT4:86 | F3:24 FT3:6 GT3:42 | OK |
| Chicago | 4 | special slot (resident 5, default) <- D2 m10 | International Harvester S-Series s | 9688 / 1084 / 3292 | 128 / 145 | 70 / 90 | 0.62 (0.35 of D2 254) | ok (w -14%, len -0%, near 1.00) | F3:6 F4:6 FT3:7 FT4:18 GT3:29 GT4:79 | F3:32 FT3:2 GT3:56 | OK |
| Chicago | 5 | player choice 0 <- D2 m12 | 1970 Buick GSX | 9716 / 1068 / 2468 | 128 / 213 | 56 / 72 | 0.34 (0.29 of D2 252) | ok (w -12%, len -4%, near 1.00) | F3:12 F4:2 FT3:14 FT4:9 GT3:150 GT4:26 | F3:32 FT3:4 GT3:36 | OK |
| Chicago | 6 | player choice 1 <- D2 m9 | Ford F-800 armored truck | 8828 / 980 / 3196 | 118 / 162 | 68 / 88 | 0.54 (0.39 of D2 228) | ok (w -19%, len -1%, near 0.76) | F3:8 F4:4 FT3:8 FT4:7 GT3:80 GT4:55 | F3:32 FT3:2 GT3:54 | OK |
| Chicago | 7 | player choice 2 <- D2 m10 | International Harvester S-Series s | 9688 / 1084 / 3292 | 128 / 211 | 70 / 90 | 0.43 (0.35 of D2 254) | ok (w -14%, len -0%, near 1.00) | F3:6 F4:6 FT3:17 FT4:13 GT3:151 GT4:18 | F3:32 FT3:2 GT3:56 | OK |
| Chicago | 8 | player choice 3 <- D2 m8 | Ward LaFrance Ambassador fire truc | 9388 / 1044 / 4108 | 126 / 167 | 86 / 108 | 0.65 (0.44 of D2 244) | ok (w -8%, len +0%, near 1.00) | F3:10 F4:4 FT3:10 FT4:10 GT3:70 GT4:63 | F3:32 FT3:2 GT3:74 | OK |
| Havana | 0 | cop (resident 1) <- D2 m0 | Havana Police Car (body: 1957 Chry | 9796 / 1068 / 2616 | 128 / 149 | 58 / 75 | 0.50 (0.30 of D2 254) | ok (w -6%, len -2%, near 0.93) | F3:8 F4:4 FT3:6 FT4:11 GT3:32 GT4:88 | F3:32 FT3:1 FT3:2 GT3:40 | OK |
| Havana | 1 | civilian (resident 2) <- D2 m1 | 1957 Dodge Kingsway | 9716 / 1060 / 2300 | 128 / 148 | 52 / 68 | 0.46 (0.27 of D2 252) | ok (w -6%, len -2%, near 0.92) | F3:8 F4:4 FT3:6 FT4:11 GT3:30 GT4:89 | F3:32 FT3:2 GT3:34 | OK |
| Havana | 2 | civilian (resident 3) <- D2 m2 | 1953 Chevrolet Bel Air | 9916 / 1068 / 2508 | 128 / 148 | 54 / 74 | 0.50 (0.29 of D2 252) | ok (w -5%, len -2%, near 0.70) | F3:4 F4:2 FT3:4 FT4:9 GT3:38 GT4:91 | F3:32 FT3:6 GT3:36 | OK |
| Havana | 3 | civilian (resident 4) <- D2 m3 | 1950 Chevrolet Styleline De Luxe | 9668 / 1060 / 2604 | 128 / 149 | 58 / 70 | 0.47 (0.28 of D2 252) | ok (w -4%, len -2%, near 1.00) | F3:8 F4:4 FT3:6 FT4:14 GT3:32 GT4:85 | F3:24 FT3:2 GT3:44 | OK |
| Havana | 4 | special slot (resident 5, default) <- D2 m10 | 1966 GM TDH 5303 bus | 9612 / 1068 / 2940 | 128 / 144 | 66 / 82 | 0.57 (0.33 of D2 250) | ok (w -16%, len -3%, near 0.91) | F3:8 F4:4 FT3:4 FT4:13 GT3:28 GT4:87 | F3:32 FT3:2 GT3:48 | OK |
| Havana | 5 | player choice 0 <- D2 m12 | 1970 Austin Mini | 9600 / 1068 / 2252 | 128 / 219 | 54 / 66 | 0.30 (0.26 of D2 250) | ok (w -12%, len -4%, near 0.70) | F3:16 FT3:23 FT4:4 GT3:151 GT4:25 | F3:32 FT3:2 GT3:32 | OK |
| Havana | 6 | player choice 1 <- D2 m9 | 1975 International Harvester Loads | 9016 / 996 / 3132 | 120 / 162 | 61 / 86 | 0.53 (0.37 of D2 232) | ok (w +0%, len -2%, near 0.72) | F3:8 F4:4 FT3:7 FT4:6 GT3:77 GT4:60 | F3:24 FT3:10 GT3:52 | OK |
| Havana | 7 | player choice 2 <- D2 m10 | 1966 GM TDH 5303 bus | 9612 / 1068 / 2940 | 128 / 180 | 66 / 82 | 0.46 (0.33 of D2 250) | ok (w -16%, len -3%, near 0.91) | F3:8 F4:4 FT3:6 FT4:12 GT3:98 GT4:52 | F3:32 FT3:2 GT3:48 | OK |
| Havana | 8 | player choice 3 <- D2 m8 | 1975 International Harvester Loads | 9176 / 1012 / 2684 | 122 / 169 | 56 / 78 | 0.46 (0.33 of D2 236) | **off** (w +0%, len -2%, near 0.64) | F3:8 F4:4 FT3:11 FT4:4 GT3:83 GT4:59 | F3:32 FT3:2 GT3:44 | OK (D2's own pair) |
| Las Vegas | 0 | cop (resident 1) <- D2 m0 | Las Vegas Police Car (body: 1980 D | 9644 / 1060 / 3132 | 128 / 143 | 60 / 78 | 0.55 (0.31 of D2 250) | ok (w -5%, len -4%, near 1.00) | F3:8 F4:4 FT3:6 FT4:12 GT3:22 GT4:91 | FT3:34 GT3:44 | OK |
| Las Vegas | 1 | civilian (resident 2) <- D2 m1 | 1971 Dodge Challenger R/T SE | 9572 / 1052 / 2300 | 127 / 148 | 52 / 68 | 0.46 (0.27 of D2 248) | ok (w -6%, len -10%, near 1.00) | F3:8 F4:4 FT3:6 FT4:11 GT3:34 GT4:85 | F3:32 FT3:2 GT3:34 | OK |
| Las Vegas | 2 | civilian (resident 3) <- D2 m3 | 1972 Lincoln Continental Mark IV | 9420 / 1044 / 2852 | 126 / 144 | 56 / 72 | 0.50 (0.30 of D2 244) | ok (w -1%, len -1%, near 1.00) | F3:8 F4:4 FT3:2 FT4:14 GT3:34 GT4:82 | FT3:36 GT3:36 | OK |
| Las Vegas | 3 | civilian (resident 4) <- D2 m4 | 1977 Chevrolet K-10 | 9720 / 1068 / 2444 | 128 / 148 | 58 / 70 | 0.47 (0.28 of D2 252) | ok (w -12%, len -3%, near 0.83) | F3:8 F4:4 FT3:9 FT4:11 GT3:29 GT4:87 | F3:32 FT3:2 GT3:36 | OK |
| Las Vegas | 4 | special slot (resident 5, default) <- D2 m10 | 1999 International 4000-Series box | 9784 / 1076 / 3036 | 128 / 138 | 61 / 86 | 0.62 (0.34 of D2 252) | ok (w +7%, len -5%, near 0.85) | F3:8 F4:4 FT3:1 FT4:9 GT3:19 GT4:97 | F3:32 FT3:2 GT3:52 | OK |
| Las Vegas | 5 | player choice 0 <- D2 m1 | 1971 Dodge Challenger R/T SE | 9572 / 1052 / 2300 | 127 / 173 | 52 / 68 | 0.39 (0.27 of D2 248) | ok (w -6%, len -10%, near 1.00) | F3:12 F4:2 FT3:6 FT4:11 GT3:80 GT4:62 | F3:32 FT3:2 GT3:34 | OK |
| Las Vegas | 6 | player choice 1 <- D2 m9 | 1987 Ford F-350 ambulance | 9412 / 1044 / 3508 | 126 / 173 | 66 / 88 | 0.51 (0.36 of D2 244) | ok (w +0%, len -4%, near 1.00) | F3:8 F4:4 FT3:10 FT4:9 GT3:84 GT4:58 | FT3:40 GT3:48 | OK |
| Las Vegas | 7 | player choice 2 <- D2 m10 | 1999 International 4000-Series box | 9784 / 1076 / 3036 | 128 / 169 | 61 / 86 | 0.51 (0.34 of D2 252) | ok (w +7%, len -5%, near 0.85) | F3:8 F4:4 FT3:5 FT4:7 GT3:77 GT4:68 | F3:32 FT3:2 GT3:52 | OK |
| Las Vegas | 8 | player choice 3 <- D2 m8 | 1986 Lincoln Town Car stretch limo | 9700 / 1076 / 2620 | 128 / 194 | 58 / 70 | 0.36 (0.28 of D2 252) | ok (w +7%, len -0%, near 1.00) | F3:8 F4:4 FT3:14 FT4:9 GT3:118 GT4:41 | F3:24 FT3:10 GT3:36 | OK |
| Las Vegas (night) | 2 | civilian (resident 3) <- D2 m2 | 1973 Mercury Cougar | 9108 / 1012 / 2796 | 122 / 140 | 56 / 70 | 0.50 (0.30 of D2 236) | ok (w -11%, len -2%, near 1.00) | F3:8 F4:4 FT3:2 FT4:13 GT3:34 GT4:79 | FT3:34 GT3:36 | OK |
| Rio | 0 | cop (resident 1) <- D2 m0 | Rio Police Car (body: 1965 Plymout | 9800 / 1068 / 2772 | 128 / 143 | 64 / 78 | 0.55 (0.31 of D2 254) | ok (w -14%, len -12%, near 1.00) | F3:8 F4:4 FT3:3 FT4:12 GT3:23 GT4:93 | F3:32 FT3:4 GT3:42 | OK |
| Rio | 1 | civilian (resident 2) <- D2 m1 | 1964 Ford Thunderbird | 9732 / 1068 / 2480 | 128 / 145 | 54 / 73 | 0.50 (0.29 of D2 252) | ok (w -11%, len +0%, near 0.81) | F3:8 F4:4 FT3:6 FT4:11 GT3:26 GT4:90 | F3:32 FT3:5 GT3:36 | OK |
| Rio | 2 | civilian (resident 3) <- D2 m2 | 1971 Ford Corcel GT | 9460 / 1068 / 2564 | 128 / 148 | 56 / 72 | 0.49 (0.29 of D2 248) | ok (w +4%, len -0%, near 1.00) | F3:8 F4:4 F3:12 FT3:6 FT4:11 GT3:24 GT4:83 | F3:24 FT3:12 GT3:36 | OK |
| Rio | 3 | civilian (resident 4) <- D2 m3 | 1974 Mercedes-Benz 450SL | 9740 / 1076 / 2652 | 128 / 143 | 54 / 78 | 0.55 (0.31 of D2 252) | ok (w -8%, len -3%, near 0.85) | F3:8 F4:4 FT3:6 FT4:12 GT3:24 GT4:89 | F3:32 FT3:6 GT3:40 | OK |
| Rio | 4 | special slot (resident 5, default) <- D2 m10 | 1956 GMC Pumper fire truck | 9580 / 1036 / 4740 | 125 / 152 | 91 / 126 | 0.83 (0.50 of D2 254) | ok (w +1%, len -1%, near 1.00) | F3:8 F4:4 F3:8 FT3:4 FT4:12 GT3:30 GT4:86 | F3:32 F3:2 FT3:2 GT3:90 | OK |
| Rio | 5 | player choice 0 <- D2 m1 | 1964 Ford Thunderbird | 9732 / 1068 / 2480 | 128 / 219 | 54 / 73 | 0.33 (0.29 of D2 252) | ok (w -11%, len +0%, near 0.81) | F3:10 F4:3 FT3:22 FT4:3 GT3:156 GT4:25 | F3:32 FT3:5 GT3:36 | OK |
| Rio | 6 | player choice 1 <- D2 m9 | 1956 Dodge C-Series | 9796 / 1076 / 2444 | 128 / 177 | 58 / 70 | 0.40 (0.28 of D2 254) | ok (w -8%, len +4%, near 1.00) | F3:12 F4:2 FT3:6 FT4:13 GT3:86 GT4:58 | F3:32 FT3:2 GT3:36 | OK |
| Rio | 7 | player choice 2 <- D2 m10 | 1956 GMC Pumper fire truck | 9580 / 1036 / 4740 | 125 / 173 | 91 / 126 | 0.73 (0.50 of D2 254) | ok (w +1%, len -1%, near 1.00) | F3:8 F4:4 F3:8 FT3:4 FT4:12 GT3:72 GT4:65 | F3:32 F3:2 FT3:2 GT3:90 | OK |
| Rio | 8 | player choice 3 <- D2 m8 | Flxible New Look bus | 9612 / 1068 / 2940 | 128 / 180 | 66 / 82 | 0.46 (0.33 of D2 250) | ok (w -16%, len -3%, near 1.00) | F3:8 F4:4 FT3:8 FT4:11 GT3:96 GT4:53 | F3:32 FT3:2 GT3:48 | OK |
| Chicago | spc8 | regional special (resident 5) | Ward LaFrance Ambassador fire truc | 9388 / 1044 / 4108 | 126 / 142 | 86 / 108 | 0.76 (0.44 of D2 244) | ok (w -8%, len +0%, near 1.00) | F3:6 F4:6 FT3:8 FT4:11 GT3:26 GT4:85 | F3:32 FT3:2 GT3:74 | OK |
| Chicago | spc9 | regional special (resident 5) | Ford F-800 armored truck | 8828 / 980 / 3196 | 118 / 132 | 68 / 88 | 0.67 (0.39 of D2 228) | ok (w -19%, len -1%, near 0.76) | F3:8 F4:4 FT3:4 FT4:9 GT3:24 GT4:83 | F3:32 FT3:2 GT3:54 | OK |
| Chicago | spc10 | regional special (resident 5) | International Harvester S-Series s | 9688 / 1084 / 3292 | 128 / 145 | 70 / 90 | 0.62 (0.35 of D2 254) | ok (w -14%, len -0%, near 1.00) | F3:6 F4:6 FT3:7 FT4:18 GT3:29 GT4:79 | F3:32 FT3:2 GT3:56 | OK |
| Chicago | spc12 | regional special (resident 5) | 1970 Buick GSX | 9716 / 1068 / 2468 | 128 / 152 | 56 / 72 | 0.47 (0.29 of D2 252) | ok (w -12%, len -4%, near 1.00) | F3:8 F4:4 FT3:10 FT4:11 GT3:36 GT4:83 | F3:32 FT3:4 GT3:36 | OK |
| Havana | spc8 | regional special (resident 5) | 1975 International Harvester Loads | 9176 / 1012 / 2684 | 122 / 140 | 56 / 78 | 0.56 (0.33 of D2 236) | **off** (w +0%, len -2%, near 0.64) | F3:8 F4:4 FT3:5 FT4:7 GT3:31 GT4:85 | F3:32 FT3:2 GT3:44 | OK (D2's own pair) |
| Havana | spc9 | regional special (resident 5) | 1975 International Harvester Loads | 9016 / 996 / 3132 | 120 / 137 | 61 / 86 | 0.63 (0.37 of D2 232) | ok (w +0%, len -2%, near 0.72) | F3:8 F4:4 FT3:5 FT4:7 GT3:29 GT4:84 | F3:24 FT3:10 GT3:52 | OK |
| Havana | spc10 | regional special (resident 5) | 1966 GM TDH 5303 bus | 9612 / 1068 / 2940 | 128 / 144 | 66 / 82 | 0.57 (0.33 of D2 250) | ok (w -16%, len -3%, near 0.91) | F3:8 F4:4 FT3:4 FT4:13 GT3:28 GT4:87 | F3:32 FT3:2 GT3:48 | OK |
| Havana | spc11 | regional special (resident 5) | 1973 Volkswagen Combi | 8828 / 980 / 2772 | 118 / 133 | 58 / 76 | 0.57 (0.33 of D2 230) | ok (w -5%, len -7%, near 0.86) | F3:8 F4:4 FT3:8 FT4:10 GT3:20 GT4:83 | F3:24 FT3:2 GT3:50 | OK |
| Havana | spc12 | regional special (resident 5) | 1970 Austin Mini | 9600 / 1068 / 2252 | 128 / 146 | 54 / 66 | 0.45 (0.26 of D2 250) | ok (w -12%, len -4%, near 0.70) | F3:8 F4:4 FT3:9 FT4:11 GT3:27 GT4:87 | F3:32 FT3:2 GT3:32 | OK |
| Las Vegas | spc8 | regional special (resident 5) | 1986 Lincoln Town Car stretch limo | 9700 / 1076 / 2620 | 128 / 148 | 58 / 70 | 0.47 (0.28 of D2 252) | ok (w +7%, len -0%, near 1.00) | F3:8 F4:4 FT3:8 FT4:12 GT3:32 GT4:84 | F3:24 FT3:10 GT3:36 | OK |
| Las Vegas | spc9 | regional special (resident 5) | 1987 Ford F-350 ambulance | 9412 / 1044 / 3508 | 126 / 147 | 66 / 88 | 0.60 (0.36 of D2 244) | ok (w +0%, len -4%, near 1.00) | F3:8 F4:4 FT3:6 FT4:11 GT3:36 GT4:82 | FT3:40 GT3:48 | OK |
| Las Vegas | spc10 | regional special (resident 5) | 1999 International 4000-Series box | 9784 / 1076 / 3036 | 128 / 138 | 61 / 86 | 0.62 (0.34 of D2 252) | ok (w +7%, len -5%, near 0.85) | F3:8 F4:4 FT3:1 FT4:9 GT3:19 GT4:97 | F3:32 FT3:2 GT3:52 | OK |
| Las Vegas | spc11 | regional special (resident 5) | 1973 Chevrolet K5 Blazer | 7676 / 868 / 2732 | 104 / 117 | 56 / 68 | 0.58 (0.34 of D2 200) | ok (w -6%, len -4%, near 0.86) | F3:8 F4:4 FT3:2 FT4:12 GT3:24 GT4:67 | FT3:34 GT3:34 | OK |
| Las Vegas | spc12 | regional special (resident 5) | 1957 Ford Ranchero | 9348 / 1036 / 2828 | 125 / 145 | 58 / 70 | 0.48 (0.29 of D2 242) | ok (w -12%, len +0%, near 1.00) | F3:8 F4:4 FT3:8 FT4:10 GT3:32 GT4:83 | FT3:32 FT3:2 GT3:36 | OK |
| Rio | spc8 | regional special (resident 5) | Flxible New Look bus | 9612 / 1068 / 2940 | 128 / 141 | 66 / 82 | 0.58 (0.33 of D2 250) | ok (w -16%, len -3%, near 1.00) | F3:8 F4:4 FT3:4 FT4:13 GT3:22 GT4:90 | F3:32 FT3:2 GT3:48 | OK |
| Rio | spc9 | regional special (resident 5) | 1956 Dodge C-Series | 9796 / 1076 / 2444 | 128 / 149 | 58 / 70 | 0.47 (0.28 of D2 254) | ok (w -8%, len +4%, near 1.00) | F3:8 F4:4 FT3:6 FT4:13 GT3:34 GT4:84 | F3:32 FT3:2 GT3:36 | OK |
| Rio | spc11 | regional special (resident 5) | Cadillac Brougham stretch limousin | 9692 / 1076 / 2428 | 128 / 146 | 58 / 70 | 0.48 (0.28 of D2 252) | ok (w -10%, len -1%, near 1.00) | F3:8 F4:4 FT3:8 FT4:12 GT3:28 GT4:86 | F3:32 FT3:2 GT3:36 | OK |

### Driver 2's own levels (disc, reference pairs; models 5-7 empty)

| city | entry | role | name | clean B / dmg B / low B | clean v / p | low v / p | low/clean | bbox | clean types | low types | status |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Chicago | 0 | cop | Chicago Police Car (body: 1976 Ply | 9716 / 1060 / 3448 | 128 / 252 | 68 / 88 | 0.35 | ok (w -5%, len -1%, near 1.00) | F3:16 FT3:28 GT3:208 | F3:16 FT3:9 GT3:63 | OK |
| Chicago | 1 | traffic | 1972 Oldsmobile 442 | 9572 / 1052 / 3004 | 127 / 248 | 58 / 76 | 0.31 | ok (w -7%, len -2%, near 1.00) | F3:16 FT3:28 GT3:204 | FT3:38 GT3:36 GT4:2 | OK |
| Chicago | 2 | traffic | 1974 Oldsmobile Delta 88 | 9420 / 1044 / 2468 | 126 / 244 | 56 / 72 | 0.30 | ok (w -1%, len +1%, near 1.00) | F3:16 FT3:30 GT3:198 | F3:32 FT3:4 GT3:36 | OK |
| Chicago | 3 | traffic | 1976 Mercury Monarch | 9812 / 1076 / 2644 | 130 / 254 | 56 / 72 | 0.28 | ok (w -6%, len -4%, near 1.00) | F3:16 FT3:28 GT3:210 | F3:24 FT3:6 GT3:42 | OK |
| Chicago | 4 | traffic | 1979 Dodge Tradesman | 9812 / 1076 / 2988 | 130 / 254 | 60 / 76 | 0.30 | ok (w -7%, len -4%, near 0.93) | F3:16 FT3:28 GT3:210 | F3:16 FT3:2 GT3:58 | OK |
| Chicago | 8 | special | Ward LaFrance Ambassador fire truc | 9388 / 1044 / 4108 | 126 / 244 | 86 / 108 | 0.44 | ok (w -8%, len +0%, near 1.00) | F3:18 FT3:30 GT3:196 | F3:32 FT3:2 GT3:74 | OK |
| Chicago | 9 | special | Ford F-800 armored truck | 8828 / 980 / 3196 | 118 / 228 | 68 / 88 | 0.39 | ok (w -19%, len -1%, near 0.76) | F3:16 FT3:22 GT3:190 | F3:32 FT3:2 GT3:54 | OK |
| Chicago | 10 | special | International Harvester S-Series s | 9688 / 1084 / 3292 | 131 / 254 | 70 / 90 | 0.35 | ok (w -14%, len -0%, near 1.00) | F3:18 FT3:43 GT3:193 | F3:32 FT3:2 GT3:56 | OK |
| Chicago | 12 | secret car | 1970 Buick GSX | 9716 / 1068 / 2468 | 129 / 252 | 56 / 72 | 0.29 | ok (w -12%, len -4%, near 1.00) | F3:16 FT3:32 GT3:204 | F3:32 FT3:4 GT3:36 | OK |
| Havana | 0 | cop | Havana Police Car (body: 1957 Chry | 9796 / 1068 / 2616 | 129 / 254 | 58 / 75 | 0.30 | ok (w -6%, len -2%, near 0.93) | F3:16 FT3:28 GT3:210 | F3:32 FT3:1 FT3:2 GT3:40 | OK |
| Havana | 1 | traffic | 1957 Dodge Kingsway | 9716 / 1060 / 2300 | 128 / 252 | 52 / 68 | 0.27 | ok (w -6%, len -2%, near 0.92) | F3:16 FT3:28 GT3:208 | F3:32 FT3:2 GT3:34 | OK |
| Havana | 2 | traffic | 1953 Chevrolet Bel Air | 9916 / 1068 / 2508 | 129 / 252 | 54 / 74 | 0.29 | ok (w -5%, len -2%, near 0.78) | F3:8 FT3:22 GT3:222 | F3:32 FT3:6 GT3:36 | OK |
| Havana | 3 | traffic | 1950 Chevrolet Styleline De Luxe | 9668 / 1060 / 2604 | 128 / 252 | 58 / 70 | 0.28 | ok (w -4%, len -1%, near 1.00) | F3:16 FT3:34 GT3:202 | F3:24 FT3:2 GT3:44 | OK |
| Havana | 4 | traffic | 1956 Chevrolet Task Force 3100 | 9076 / 996 / 2540 | 120 / 236 | 58 / 70 | 0.30 | ok (w -7%, len +0%, near 0.86) | F3:16 FT3:28 GT3:192 | F3:24 FT3:8 FT3:2 GT3:36 | OK |
| Havana | 8 | special | 1975 International Harvester Loads | 9176 / 1012 / 2684 | 122 / 236 | 56 / 78 | 0.33 | **off** (w +0%, len -2%, near 0.64) | F3:16 FT3:19 GT3:201 | F3:32 FT3:2 GT3:44 | OK (D2's own pair) |
| Havana | 9 | special | 1975 International Harvester Loads | 9016 / 996 / 3132 | 120 / 232 | 61 / 86 | 0.37 | ok (w +0%, len -2%, near 0.72) | F3:16 FT3:19 GT3:197 | F3:24 FT3:10 GT3:52 | OK |
| Havana | 10 | special | 1966 GM TDH 5303 bus | 9612 / 1068 / 2940 | 129 / 250 | 66 / 82 | 0.33 | ok (w -16%, len -3%, near 0.91) | F3:16 FT3:30 GT3:204 | F3:32 FT3:2 GT3:48 | OK |
| Havana | 11 | special | 1973 Volkswagen Combi | 8828 / 980 / 2772 | 118 / 230 | 58 / 76 | 0.33 | ok (w -6%, len -7%, near 0.86) | F3:16 FT3:28 GT3:186 | F3:24 FT3:2 GT3:50 | OK |
| Havana | 12 | secret car | 1970 Austin Mini | 9600 / 1068 / 2252 | 129 / 250 | 54 / 66 | 0.26 | ok (w -12%, len -4%, near 0.70) | F3:16 FT3:31 GT3:203 | F3:32 FT3:2 GT3:32 | OK |
| Las Vegas | 0 | cop | Las Vegas Police Car (body: 1980 D | 9644 / 1060 / 3132 | 128 / 250 | 60 / 78 | 0.31 | ok (w -6%, len -4%, near 1.00) | F3:16 FT3:30 GT3:204 | FT3:34 GT3:44 | OK |
| Las Vegas | 1 | traffic | 1971 Dodge Challenger R/T SE | 9572 / 1052 / 2300 | 127 / 248 | 52 / 68 | 0.27 | ok (w -6%, len -11%, near 1.00) | F3:16 FT3:28 GT3:204 | F3:32 FT3:2 GT3:34 | OK |
| Las Vegas | 2 | traffic | 1973 Mercury Cougar | 9108 / 1012 / 2796 | 122 / 236 | 56 / 70 | 0.30 | ok (w -11%, len -2%, near 1.00) | F3:16 FT3:28 GT3:192 | FT3:34 GT3:36 | OK |
| Las Vegas | 3 | traffic | 1972 Lincoln Continental Mark IV | 9420 / 1044 / 2852 | 126 / 244 | 56 / 72 | 0.30 | ok (w -1%, len -1%, near 1.00) | F3:16 FT3:30 GT3:198 | FT3:36 GT3:36 | OK |
| Las Vegas | 4 | traffic | 1977 Chevrolet K-10 | 9720 / 1068 / 2444 | 129 / 252 | 58 / 70 | 0.28 | ok (w -12%, len -3%, near 0.83) | F3:16 FT3:31 GT3:205 | F3:32 FT3:2 GT3:36 | OK |
| Las Vegas | 8 | special | 1986 Lincoln Town Car stretch limo | 9700 / 1076 / 2620 | 130 / 252 | 58 / 70 | 0.28 | ok (w +7%, len -0%, near 1.00) | F3:16 FT3:32 GT3:204 | F3:24 FT3:10 GT3:36 | OK |
| Las Vegas | 9 | special | 1987 Ford F-350 ambulance | 9412 / 1044 / 3508 | 126 / 244 | 66 / 88 | 0.36 | ok (w +0%, len -4%, near 1.00) | F3:16 FT3:28 GT3:200 | FT3:40 GT3:48 | OK |
| Las Vegas | 10 | special | 1999 International 4000-Series box | 9784 / 1076 / 3036 | 130 / 252 | 61 / 86 | 0.34 | ok (w +7%, len -5%, near 0.85) | F3:16 FT3:19 GT3:217 | F3:32 FT3:2 GT3:52 | OK |
| Las Vegas | 11 | special | 1973 Chevrolet K5 Blazer | 7676 / 868 / 2732 | 104 / 200 | 56 / 68 | 0.34 | ok (w -6%, len -4%, near 0.86) | F3:16 FT3:26 GT3:158 | FT3:34 GT3:34 | OK |
| Las Vegas | 12 | secret car | 1957 Ford Ranchero | 9348 / 1036 / 2828 | 125 / 242 | 58 / 70 | 0.29 | ok (w -12%, len +0%, near 1.00) | F3:16 FT3:28 GT3:198 | FT3:32 FT3:2 GT3:36 | OK |
| Rio | 0 | cop | Rio Police Car (body: 1965 Plymout | 9800 / 1068 / 2772 | 129 / 254 | 64 / 78 | 0.31 | ok (w -15%, len -12%, near 1.00) | F3:16 FT3:27 GT3:211 | F3:32 FT3:4 GT3:42 | OK |
| Rio | 1 | traffic | 1964 Ford Thunderbird | 9732 / 1068 / 2480 | 129 / 252 | 54 / 73 | 0.29 | ok (w -11%, len +0%, near 0.81) | F3:16 FT3:28 GT3:208 | F3:32 FT3:5 GT3:36 | OK |
| Rio | 2 | traffic | 1971 Ford Corcel GT | 9460 / 1068 / 2564 | 129 / 248 | 56 / 72 | 0.29 | ok (w +4%, len -0%, near 1.00) | F3:16 F3:12 FT3:28 GT3:192 | F3:24 FT3:12 GT3:36 | OK |
| Rio | 3 | traffic | 1974 Mercedes-Benz 450SL | 9740 / 1076 / 2652 | 130 / 252 | 54 / 78 | 0.31 | ok (w -9%, len -3%, near 0.85) | F3:16 FT3:30 GT3:206 | F3:32 FT3:6 GT3:40 | OK |
| Rio | 4 | traffic | 1986 Dodge Ram | 9732 / 1068 / 2444 | 129 / 252 | 58 / 70 | 0.28 | ok (w -9%, len -4%, near 1.00) | F3:16 FT3:28 GT3:208 | F3:32 FT3:2 GT3:36 | OK |
| Rio | 8 | special | Flxible New Look bus | 9612 / 1068 / 2940 | 129 / 250 | 66 / 82 | 0.33 | ok (w -16%, len -3%, near 1.00) | F3:16 FT3:30 GT3:204 | F3:32 FT3:2 GT3:48 | OK |
| Rio | 9 | special | 1956 Dodge C-Series | 9796 / 1076 / 2444 | 130 / 254 | 58 / 70 | 0.28 | ok (w -8%, len +4%, near 1.00) | F3:16 FT3:32 GT3:206 | F3:32 FT3:2 GT3:36 | OK |
| Rio | 10 | special | 1956 GMC Pumper fire truck | 9580 / 1036 / 4740 | 125 / 254 | 91 / 126 | 0.50 | ok (w +2%, len -1%, near 1.00) | F3:16 F3:8 FT3:28 GT3:202 | F3:32 F3:2 FT3:2 GT3:90 | OK |
| Rio | 11 | special | Cadillac Brougham stretch limousin | 9692 / 1076 / 2428 | 130 / 252 | 58 / 70 | 0.28 | ok (w -9%, len -0%, near 1.00) | F3:16 FT3:32 GT3:204 | F3:32 FT3:2 GT3:36 | OK |
| Rio | 12 | secret car | 1967 International Harvester Fleet | 9756 / 1092 / 2344 | 132 / 253 | 60 / 79 | 0.31 | ok (w -5%, len -1%, near 0.87) | F3:18 FT3:30 GT3:205 | F3:32 FT3:46 FT4:1 | OK |

### Extra model files

| city | entry | role | name | clean B / dmg B / low B | clean v / p | low v / p | low/clean | bbox | clean types | low types | status |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Newtown Survival cop | cop | cop (resident 1, C181) | Miami Police Car (repacked) | 5052 / 732 / 1700 | 87 / 149 | 36 / 50 | 0.34 | ok (w -6%, len -1%, near 1.00) | F3:24 FT3:10 FT4:6 GT3:96 GT4:13 | F4p:3 FT3:32 FT4:15 | OK |

## 2. Car packs (probe 43, `assets/cars/*.cpk`; `_x` twins carry the same chunks: True)

| pack | name | clean v / p | MLOW v / p | low/clean | bbox | low pages | status |
|---|---|---|---|---|---|---|---|
| d1_frisco_m00 | San Francisco Police Car | 89 / 148 | 36 / 50 | 0.34 | ok (w -8%, len -6%, near 1.00) | 251 | OK |
| d1_frisco_m01 | 1978 Pontiac Bonneville Safari (station  | 80 / 146 | 16 / 16 | 0.11 | ok (w +7%, len +5%, near 0.88) | 250 | SHARED (D1 retail low) |
| d1_frisco_m02 | Traffic Car 2 | 74 / 138 | 16 / 16 | 0.12 | ok (w -4%, len +9%, near 1.00) | 250 | SHARED (D1 retail low) |
| d1_frisco_m05 | Traffic Car 5 | 102 / 200 | **MISSING** | - | - | - | MISSING |
| d1_frisco_m06 | San Francisco Taxi | 89 / 146 | **MISSING** | - | - | - | MISSING |
| d1_frisco_m07 | 1981 Dodge Ram (pickup) | 126 / 242 | **MISSING** | - | - | - | MISSING |
| d1_frisco_m08 | Traffic Car 8 | 111 / 218 | **MISSING** | - | - | - | MISSING |
| d1_interview_m00 | Interview Police Car | 96 / 150 | 36 / 50 | 0.33 | ok (w -2%, len -3%, near 1.00) | 251,255 | SHARED (D1 retail low) |
| d1_interview_m02 | Traffic Car 2 (pickup) | 78 / 107 | 16 / 16 | 0.15 | ok (w -9%, len -7%, near 0.88) | 250,251 | SHARED (D1 retail low) |
| d1_interview_m07 | Traffic Car 7 (beta, ny paint) | 127 / 201 | **MISSING** | - | - | - | MISSING |
| d1_la_m00 | Los Angeles Police Car | 89 / 148 | 36 / 50 | 0.34 | ok (w -5%, len -2%, near 1.00) | 250,251 | SHARED (D1 retail low) |
| d1_la_m01 | Traffic Car 1 (pickup) | 71 / 132 | 16 / 14 | 0.11 | ok (w -6%, len -0%, near 0.88) | 250,255 | OK |
| d1_la_m02 | Traffic Car 2 | 83 / 149 | 16 / 16 | 0.11 | **off** (w +15%, len +13%, near 0.75) | 250 | SHARED (D1 retail low) |
| d1_la_m05 | Traffic Car 5 | 123 / 217 | 20 / 18 | 0.08 | **off** (w -1%, len +3%, near 0.80) | 255 | SHARED (D1 retail low) |
| d1_la_m06 | 1974 Chevrolet Camaro | 126 / 249 | **MISSING** | - | - | - | MISSING |
| d1_la_m07 | Los Angeles Police Car (player cop) | 127 / 250 | **MISSING** | - | - | - | MISSING |
| d1_la_m08 | Traffic Car 8 | 111 / 218 | **MISSING** | - | - | - | MISSING |
| d1_miami_m00 | Miami Police Car | 87 / 149 | 36 / 50 | 0.34 | ok (w -6%, len -1%, near 1.00) | 250,251 | OK |
| d1_miami_m01 | 1974 Ford Gran Torino Elite | 100 / 134 | 16 / 16 | 0.12 | ok (w -1%, len -3%, near 1.00) | 250 | SHARED (D1 retail low) |
| d1_miami_m02 | 1973 Ford Torino | 110 / 124 | 16 / 16 | 0.13 | ok (w +2%, len +5%, near 1.00) | 250 | SHARED (D1 retail low) |
| d1_miami_m05 | 1970 Buick Skylark | 126 / 233 | **MISSING** | - | - | - | MISSING |
| d1_miami_m06 | 1980 Oldsmobile Cutlass Supreme | 121 / 237 | **MISSING** | - | - | - | MISSING |
| d1_miami_m07 | Traffic Car 7 | 107 / 210 | **MISSING** | - | - | - | MISSING |
| d1_miami_m08 | 1969 Chevrolet Camaro Z28 | 126 / 248 | **MISSING** | - | - | - | MISSING |
| d1_newtown_m01 | Jaguar XJ (coupe body, year unsure) | 100 / 149 | 16 / 16 | 0.11 | ok (w -2%, len +9%, near 1.00) | 250 | SHARED (D1 retail low) |
| d1_newtown_m02 | Traffic Car 2 (British saloon) | 100 / 150 | 16 / 16 | 0.11 | ok (w +4%, len +9%, near 0.75) | 250 | SHARED (D1 retail low) |
| d1_newtown_m05 | 1974 Jaguar XJ6 | 126 / 233 | **MISSING** | - | - | - | MISSING |
| d1_ny_m00 | New York Police Car | 87 / 149 | 16 / 16 | 0.11 | ok (w -8%, len -3%, near 1.00) | 250,255 | SHARED (D1 retail low) |
| d1_ny_m01 | Traffic Car 1 | 81 / 150 | 16 / 16 | 0.11 | ok (w -13%, len -8%, near 1.00) | 250 | SHARED (D1 retail low) |
| d1_ny_m02 | New York Taxi (dark livery) | 87 / 147 | 16 / 16 | 0.11 | ok (w -9%, len -3%, near 1.00) | 250 | SHARED (D1 retail low) |
| d1_ny_m05 | Traffic Car 5 | 126 / 239 | **MISSING** | - | - | - | MISSING |
| d1_ny_m06 | New York Taxi | 89 / 146 | **MISSING** | - | - | - | MISSING |
| d1_ny_m07 | New York Police Car (player cop) | 127 / 250 | **MISSING** | - | - | - | MISSING |
| d1_ny_m08 | Traffic Car 8 | 113 / 222 | **MISSING** | - | - | - | MISSING |
| d1_ny_m09 | 1979 Cadillac Sedan DeVille | 120 / 236 | **MISSING** | - | - | - | MISSING |
| d1demo_miami_buick | 1970 Buick Skylark (1998 demo) | 126 / 203 | **MISSING** | - | - | - | MISSING |
| d2_chicago_m00 | Chicago Police Car (body: 1976 Plymouth  | 128 / 173 | 68 / 88 | 0.51 | ok (w -5%, len -1%, near 1.00) | 250,251 | OK |
| d2_chicago_m01 | 1972 Oldsmobile 442 | 127 / 177 | 58 / 76 | 0.43 | ok (w -7%, len -2%, near 1.00) | 250,251 | OK |
| d2_chicago_m02 | 1974 Oldsmobile Delta 88 | 126 / 191 | 56 / 72 | 0.38 | ok (w -1%, len +1%, near 1.00) | 250,251 | OK |
| d2_chicago_m03 | 1976 Mercury Monarch | 128 / 241 | 56 / 72 | 0.30 | ok (w -6%, len -4%, near 1.00) | 250,251 | OK |
| d2_chicago_m04 | 1979 Dodge Tradesman | 128 / 172 | 60 / 76 | 0.44 | ok (w -7%, len -4%, near 0.93) | 250,251 | OK |
| d2_chicago_m08 | Ward LaFrance Ambassador fire truck | 126 / 167 | 86 / 108 | 0.65 | ok (w -8%, len +0%, near 1.00) | 250,251 | OK |
| d2_chicago_m09 | Ford F-800 armored truck | 118 / 162 | 68 / 88 | 0.54 | ok (w -19%, len -1%, near 0.76) | 250,251 | OK |
| d2_chicago_m10 | International Harvester S-Series school  | 128 / 211 | 70 / 90 | 0.43 | ok (w -14%, len -0%, near 1.00) | 250,251 | OK |
| d2_chicago_m12 | 1970 Buick GSX | 128 / 213 | 56 / 72 | 0.34 | ok (w -12%, len -4%, near 1.00) | 250,251 | OK |
| d2_havana_m00 | Havana Police Car (body: 1957 Chrysler W | 128 / 210 | 58 / 75 | 0.36 | ok (w -6%, len -2%, near 0.93) | 250,251 | OK |
| d2_havana_m01 | 1957 Dodge Kingsway | 128 / 192 | 52 / 68 | 0.35 | ok (w -6%, len -2%, near 0.92) | 250,251 | OK |
| d2_havana_m02 | 1953 Chevrolet Bel Air | 128 / 193 | 54 / 74 | 0.38 | ok (w -5%, len -2%, near 0.70) | 250,251 | OK |
| d2_havana_m03 | 1950 Chevrolet Styleline De Luxe | 128 / 195 | 58 / 70 | 0.36 | ok (w -4%, len -2%, near 1.00) | 250,251 | OK |
| d2_havana_m04 | 1956 Chevrolet Task Force 3100 | 120 / 158 | 58 / 70 | 0.44 | ok (w -7%, len +0%, near 0.86) | 250,251 | OK |
| d2_havana_m08 | 1975 International Harvester Loadstar fl | 122 / 169 | 56 / 78 | 0.46 | **off** (w +0%, len -2%, near 0.64) | 250,251 | OK (D2's own pair) |
| d2_havana_m09 | 1975 International Harvester Loadstar bo | 120 / 162 | 61 / 86 | 0.53 | ok (w +0%, len -2%, near 0.72) | 250,251 | OK |
| d2_havana_m10 | 1966 GM TDH 5303 bus | 128 / 180 | 66 / 82 | 0.46 | ok (w -16%, len -3%, near 0.91) | 250,251 | OK |
| d2_havana_m11 | 1973 Volkswagen Combi | 118 / 161 | 58 / 76 | 0.47 | ok (w -5%, len -7%, near 0.86) | 250,251 | OK |
| d2_havana_m12 | 1970 Austin Mini | 128 / 219 | 54 / 66 | 0.30 | ok (w -12%, len -4%, near 0.70) | 250,251 | OK |
| d2_rio_m00 | Rio Police Car (body: 1965 Plymouth Vali | 128 / 194 | 64 / 78 | 0.40 | ok (w -14%, len -12%, near 1.00) | 250,251 | OK |
| d2_rio_m01 | 1964 Ford Thunderbird | 128 / 219 | 54 / 73 | 0.33 | ok (w -11%, len +0%, near 0.81) | 250,251 | OK |
| d2_rio_m02 | 1971 Ford Corcel GT | 128 / 209 | 56 / 72 | 0.34 | ok (w +4%, len -0%, near 1.00) | 250,251 | OK |
| d2_rio_m03 | 1974 Mercedes-Benz 450SL | 128 / 202 | 54 / 78 | 0.39 | ok (w -8%, len -3%, near 0.85) | 250,251 | OK |
| d2_rio_m04 | 1986 Dodge Ram | 128 / 181 | 58 / 70 | 0.39 | ok (w -9%, len -4%, near 1.00) | 250,251 | OK |
| d2_rio_m08 | Flxible New Look bus | 128 / 180 | 66 / 82 | 0.46 | ok (w -16%, len -3%, near 1.00) | 250,251 | OK |
| d2_rio_m09 | 1956 Dodge C-Series | 128 / 177 | 58 / 70 | 0.40 | ok (w -8%, len +4%, near 1.00) | 250,251 | OK |
| d2_rio_m10 | 1956 GMC Pumper fire truck | 125 / 173 | 91 / 126 | 0.73 | ok (w +1%, len -1%, near 1.00) | 250,251 | OK |
| d2_rio_m11 | Cadillac Brougham stretch limousine | 128 / 192 | 58 / 70 | 0.36 | ok (w -10%, len -1%, near 1.00) | 250,251 | OK |
| d2_rio_m12 | 1967 International Harvester Fleetstar | 128 / 238 | 60 / 79 | 0.33 | ok (w -4%, len -1%, near 0.87) | 250,251 | OK |
| d2_vegas_m00 | Las Vegas Police Car (body: 1980 Dodge S | 128 / 175 | 60 / 78 | 0.45 | ok (w -5%, len -4%, near 1.00) | 250,251 | OK |
| d2_vegas_m01 | 1971 Dodge Challenger R/T SE | 127 / 173 | 52 / 68 | 0.39 | ok (w -6%, len -10%, near 1.00) | 250,251 | OK |
| d2_vegas_m02 | 1973 Mercury Cougar | 122 / 172 | 56 / 70 | 0.41 | ok (w -11%, len -2%, near 1.00) | 250,251 | OK |
| d2_vegas_m03 | 1972 Lincoln Continental Mark IV | 126 / 194 | 56 / 72 | 0.37 | ok (w -1%, len -1%, near 1.00) | 250,251 | OK |
| d2_vegas_m04 | 1977 Chevrolet K-10 | 128 / 181 | 58 / 70 | 0.39 | ok (w -12%, len -3%, near 0.83) | 250,251 | OK |
| d2_vegas_m08 | 1986 Lincoln Town Car stretch limousine | 128 / 194 | 58 / 70 | 0.36 | ok (w +7%, len -0%, near 1.00) | 250,251 | OK |
| d2_vegas_m09 | 1987 Ford F-350 ambulance | 126 / 173 | 66 / 88 | 0.51 | ok (w +0%, len -4%, near 1.00) | 250,251 | OK |
| d2_vegas_m10 | 1999 International 4000-Series box truck | 128 / 169 | 61 / 86 | 0.51 | ok (w +7%, len -5%, near 0.85) | 250,251 | OK |
| d2_vegas_m11 | 1973 Chevrolet K5 Blazer | 104 / 134 | 56 / 68 | 0.51 | ok (w -6%, len -4%, near 0.86) | 250,251 | OK |
| d2_vegas_m12 | 1957 Ford Ranchero | 125 / 168 | 58 / 70 | 0.42 | ok (w -12%, len +0%, near 1.00) | 250,251 | OK |

Packs: 75 total, 56 with MLOW, **19 without** (all Driver 1 player-choice packs except LA m05, + the demo Buick).

## 3. Missing low models = Design's work list (21 unique clean geometries)

Budget per car: 36-45 v / 40-50 p (see above). Texture list = the clean model's (page:texture=name in its source level; in packs the same textures sit on pack pages 0xFA/0xFB). 'similar' = another missing entry with the same vertex + polygon count (same dims = the same body: design once; other dims = same topology, a variant).

| # | shape | name | clean v / p / dims (x*y*z) | used by | clean textures | similar |
|---|---|---|---|---|---|---|
| 1 | 03fa45a5 | 1970 Buick Skylark | 126 / 233 / 404x244x1108 | Miami e05 (player choice 0); Training/Desert (TRAIN) e05 (player choice 0); pack d1_miami_m05; pack d1demo_miami_buick | CBCK1DM0, CBCK2DM0, CFNT2DM0, UNDER, CBON_DM0, CFNT1DM0, CROF_DM0, CWNG3DM0, CWNG2DM0, CWNG1DM0, CWIN_DM0, CSWN_DM0 | b09ef392 (same v/p, other dims) |
| 2 | 156c7366 | 1980 Oldsmobile Cutlass Supreme | 121 / 237 / 432x256x1136 | Miami e06 (player choice 1); pack d1_miami_m06 | UNDER, 1BON_DM0, 1FNT1DM0, 1ROF_DM0, 1WNG3DM0, 1WNG2DM0, 1WNG1DM0, 1WIN_DM0, 1SWN_DM0, 1BCK1DM0, 1BCK2DM0, 1FNT2DM0 | - |
| 3 | fd20a8a2 | Traffic Car 7 | 107 / 210 / 446x240x1104 | Miami e07 (player choice 2); pack d1_miami_m07 | UNDER, 6BON_DM0, 6FNT1DM0, 6ROF_DM0, 6WNG3DM0, 6WNG2DM0, 6WNG1DM0, 6WIN_DM0, 6SWN_DM0, 6BCK1DM0, 6BCK2DM0, 6FNT2DM0 | - |
| 4 | 333af326 | 1969 Chevrolet Camaro Z28 | 126 / 248 / 458x244x1090 | Miami e08 (player choice 3); pack d1_miami_m08 | UNDER, 3BON_DM0, 3FNT1DM0, 3ROF_DM0, 3WNG3DM0, 3WNG2DM0, 3WNG1DM0, 3WIN_DM0, 3SWN_DM0, 3BCK1DM0, 3BCK2DM0, 3FNT2DM0 | - |
| 5 | e613aeca | Traffic Car 5 | 102 / 200 / 404x244x1022 | San Francisco e05 (player choice 0); pack d1_frisco_m05 | UNDER, 5BON_DM0, 5FNT1DM0, 5ROF_DM0, 5WNG3DM0, 5WNG2DM0, 5WNG1DM0, 5WIN_DM0, 5SWN_DM0, 5BCK1DM0, 5BCK2DM0, 5FNT2DM0 | - |
| 6 | 2c179952 | San Francisco Taxi | 89 / 146 / 378x278x1142 | San Francisco e06 (player choice 1); pack d1_frisco_m06 | UNDER, DBON_DM0, DFNT1DM0, DROF_DM0, DWNG3DM0, DWNG2DM0, DWNG1DM0, DWIN_DM0, DSWN_DM0, DSGN_DM0, DBCK1DM0, DBCK2DM0, DFNT2DM0 | 984ef106 (same v/p, other dims) |
| 7 | 53597611 | 1981 Dodge Ram (pickup) | 126 / 242 / 394x270x1054 | San Francisco e07 (player choice 2); pack d1_frisco_m07 | EBON_DM0, EFNT1DM0, EROF_DM0, ESWN_DM0, EWIN_DM0, EWNG1DM2, EWNG2DM0, EWNG3DM0, EBCK1DM0, EBCK2DM0, EFNT2DM0, UNDER | - |
| 8 | b4cddd44 | Traffic Car 8 | 111 / 218 / 408x220x1028 | San Francisco e08 (player choice 3); pack d1_frisco_m08 | UNDER, 7BON_DM0, 7FNT1DM0, 7ROF_DM0, 7SWN_DM0, 7WIN_DM0, 7WNG1DM0, 7WNG2DM0, 7WNG3DM0, 7BCK1DM0, 7BCK2DM0, 7FNT2DM0 | 2f5421b0 (same v/p, other dims) |
| 9 | 3b9b234b | 1974 Chevrolet Camaro | 126 / 249 / 390x224x1008 | Los Angeles e06 (player choice 1); pack d1_la_m06 | UNDER, BBON_DM0, BFNT1DM0, BROF_DM0, BWNG1DM0, BWNG2DM0, BWNG3DM0, BWIN_DM0, BSWN_DM0, BBCK1DM0, BBCK2DM0, BFNT2DM0 | - |
| 10 | cbbaeccc | Los Angeles Police Car (player cop) | 127 / 250 / 364x271x1078 | Los Angeles e07 (player choice 2); pack d1_la_m07 | UNDER, 9BON_DM0, 9FNT1DM0, 9ROF_DM0, 9WNG3DM0, 9WNG2DM0, 9WNG1DM0, 9WIN_DM0, 9SWN_DM0, 9LGT_DM0, 9BCK1DM0, 9BCK2DM0, 9FNT2DM0 | 9e89f5bc (same v/p, other dims) |
| 11 | 2f5421b0 | Traffic Car 8 | 111 / 218 / 442x252x1134 | Los Angeles e08 (player choice 3); pack d1_la_m08 | UNDER, 4BON_DM0, 4FNT1DM0, 4ROF_DM0, 4WNG3DM0, 4WNG2DM0, 4WNG1DM0, 4WIN_DM0, 4SWN_DM0, 4BCK1DM0, 4BCK2DM0, 4FNT2DM0 | b4cddd44 (same v/p, other dims) |
| 12 | 3526cb7e | Traffic Car 5 | 126 / 239 / 382x236x1032 | New York e05 (player choice 0); pack d1_ny_m05 | UNDER, 1BON_DM0, 1FNT1DM0, 1ROF_DM0, 1WNG3DM0, 1WNG2DM0, 1WNG1DM0, 1WIN_DM0, 1SWN_DM0, 1BCK1DM0, 1BCK2DM0, 1FNT2DM0 | - |
| 13 | 984ef106 | New York Taxi | 89 / 146 / 388x286x1172 | New York e06 (player choice 1); pack d1_ny_m06 | DBON_DM0, DFNT1DM0, DROF_DM0, DWNG3DM0, DWNG2DM0, DWNG1DM0, DWIN_DM0, DSWN_DM0, SDE3, DBCK1DM0, DBCK2DM0, DFNT2DM0, UNDER, SGN | 2c179952 (same v/p, other dims) |
| 14 | 9e89f5bc | New York Police Car (player cop) | 127 / 250 / 382x286x1136 | New York e07 (player choice 2); pack d1_ny_m07 | UNDER, 9BON_DM0, 9FNT1DM0, 9ROF_DM0, 9SWN_DM0, 9WNG3DM0, 9WNG2DM0, 9WNG1DM0, 9WIN_DM0, 9LGT_DM0, 9BCK1DM0, 9BCK2DM0, 9FNT2DM0 | cbbaeccc (same v/p, other dims) |
| 15 | a6072e81 | Traffic Car 8 | 113 / 222 / 390x224x942 | New York e08 (player choice 3); pack d1_ny_m08 | UNDER, 8BON_DM0, 8FNT1DM0, 8ROF_DM0, 8WNG3DM0, 8WNG2DM0, 8WNG1DM0, 8WIN_DM0, 8SWN_DM0, 8BCK1DM0, 8BCK2DM0, 8FNT2DM0 | - |
| 16 | 5dc98cdc | 1979 Cadillac Sedan DeVille | 120 / 236 / 386x226x1100 | New York e09 (player choice 4); pack d1_ny_m09 | UNDER, 2BON_DM0, 2FNT1DM0, 2ROF_DM0, 2WNG3DM0, 2WNG2DM0, 2WNG1DM0, 2WIN_DM0, 2SWN_DM0, 2BCK1DM0, 2BCK2DM0, 2FNT2DM0 | - |
| 17 | 6f67a8b1 | Traffic Car 6 (untextured) | 121 / 201 / 390x232x1022 | Interview (IVIEW) e06 (player choice 1) | UNDER, 1BON_DM1, 1SWN_DM0, BIGSKY | - |
| 18 | 72f98f54 | Traffic Car 7 (untextured) | 127 / 201 / 392x217x972 | Interview (IVIEW) e07 (player choice 2) | UNDER, ?, BIGSKY | 48ca7fa2 |
| 19 | 410e6c5a | Traffic Car 8 (untextured) | 105 / 190 / 390x235x987 | Interview (IVIEW) e08 (player choice 3) | UNDER, ?, BIGSKY | - |
| 20 | b09ef392 | 1974 Jaguar XJ6 | 126 / 233 / 426x262x1138 | Newtown (CREDITS) e05 (player choice 0); pack d1_newtown_m05 | UNDER, GBON_DM0, GFNT1DM0, GROF_DM0, GWNG3DM0, GWNG2DM0, GWNG1DM0, GSWN_DM0, GWIN_DM0, GBCK1DM0, GBCK2DM0, GFNT2DM0 | 03fa45a5 (same v/p, other dims) |
| 21 | 48ca7fa2 | Traffic Car 7 (beta, ny paint) | 127 / 201 / 392x217x972 | pack d1_interview_m07 | (pack only) | 72f98f54 |

## 4. Mismatches (slot whose far model is not its own car, or nothing)

**A. Car-select packs without MLOW (19): d1_frisco_m05, d1_frisco_m06, d1_frisco_m07, d1_frisco_m08, d1_interview_m07, d1_la_m06, d1_la_m07, d1_la_m08, d1_miami_m05, d1_miami_m06, d1_miami_m07, d1_miami_m08, d1_newtown_m05, d1_ny_m05, d1_ny_m06, d1_ny_m07, d1_ny_m08, d1_ny_m09, d1demo_miami_buick.** The plugin keeps the level's own choice-0 low in LOWM[0]:

| target city | LOWM[0] with such a pack | effect |
|---|---|---|
| Miami | 0 (choice 0 has no low) | **car vanishes** beyond the LOD distance |
| San Francisco | 0 (choice 0 has no low) | **car vanishes** beyond the LOD distance |
| Los Angeles | e05's low: Traffic Car 5 (20 v / 18 p) | **wrong car** at distance |
| New York | 0 (choice 0 has no low) | **car vanishes** beyond the LOD distance |
| Interview (IVIEW) | e05's low: LA choice 0's box (20 v / 18 p) | **wrong car** at distance |
| Newtown (CREDITS) | 0 (choice 0 has no low) | **car vanishes** beyond the LOD distance |
| Training/Desert (TRAIN) | 0 (choice 0 has no low) | **car vanishes** beyond the LOD distance |
| Chicago | e05's low: 1970 Buick GSX (56 v / 72 p) | **wrong car** at distance |
| Havana | e05's low: 1970 Austin Mini (54 v / 66 p) | **wrong car** at distance |
| Las Vegas | e05's low: 1971 Dodge Challenger R/T SE (52 v / 68 p) | **wrong car** at distance |
| Rio | e05's low: 1964 Ford Thunderbird (54 v / 73 p) | **wrong car** at distance |

Fix = give those packs an MLOW (the designed lows of section 3): pack_model_entry then sets LOWM[0] itself.

**B. Driver 1 retail shared lows** (original game data, not caused by the port; listed so Design knows which D1 lows are not car-specific):

| low shape | low v / p / dims | used by (clean geometry differs) |
|---|---|---|
| bf702f89 | 16 / 16 / 420x250x1120 | Miami e01 1974 Ford Gran Torino El; Miami e02 1973 Ford Torino; San Francisco e01 1978 Pontiac Bonneville ; San Francisco e02 Traffic Car 2; Los Angeles e02 Traffic Car 2; Interview e01 Traffic Car 1; Interview e02 Traffic Car 2 (pickup); Newtown e01 Jaguar XJ (coupe body, y; Newtown e02 Traffic Car 2 (British s; Training/Desert e01 Traffic Car 1; Training/Desert e02 Traffic Car 2 |
| dd3cdd87 | 36 / 50 / 368x284x1102 | Los Angeles e00 Los Angeles Police Car; Interview e00 Interview Police Car |
| ea1a4ed3 | 20 / 18 / 378x230x1085 | Los Angeles e05 Traffic Car 5; Interview e05 Traffic Car 5 |
| d5ab63ef | 16 / 16 / 368x260x1100 | New York e00 New York Police Car; New York e01 Traffic Car 1; New York e02 New York Taxi (dark live |

- The 16 v / 16 p box (420 x 250 x 1120, textures SIDE1 / TOP1 / UNDER) is Driver 1's generic far civilian in every D1 city but New York (own 368 x 260 x 1100 box, also used for NY's cop). LA e01's 16 v / 14 p low is the only car-specific D1 civilian low.
- Interview e05 (the Miami Buick body) carries LA e05's low (20 v / 18 p, all polygons page 255 = untextured); on LA's own car it is centred 72 units off. Retail oddity; FINDINGS candidate.

**C. Converted Driver 2 cities: no mismatch.** Every lump slot e00-e08 and every regional special carries the low of the same Driver 2 model (auto-matched by low v / p and the x1.32 scale; bbox ok). Player choices: Chicago / Havana 0-3 = D2 m12 / m9 / m10 / m8; Las Vegas / Rio 0-3 = D2 m1 / m9 / m10 / m8. Las Vegas / Rio choice 0 is the same car as civilian e01 (D2 m1), so LOWM[0] and LOWM[2] are the same low (54 v / 73 p in Rio). That explains the Rio snapshot (same page / texture list, 219-poly clean = Rio e05): it is not a mismatch unless a pack without MLOW is active (case A).

**D. Packs with MLOW: no mismatch.** All 39 D2 packs and the D1 cop / civilian packs carry their own slot's low (bbox ok; D1 civilians = the shared box of B). Low page bytes: 250 / 251 (= 0xFA / 0xFB) plus 255 in four D1 lows (LA m01 1, LA m05 18, NY m00 1, Interview m00 19 polygons); no 0xFC (UNDER) in any MLOW (pack_put_model rewrites only 0xFA / 0xFB).

## 5. How a designed low model gets in (proposal; Infrastructure #57 decides)

- **Target format = the MLOW chunk / lump-28 low blob**: `int size + MODEL` (36-byte header, offsets relative, verts 8 B each, polygons as in section 1, +0xA point-normal count / +0x1C point normals only if GT3 / GT4 are used; FT3 / FT4 / F3 need none), in the **clean model's coordinate frame and units** (D1 player cars: D1 units, y down, same origin as the clean; bounding sphere +8 = the clean's).
- **Easiest path:** Design delivers per car one blob whose polygons use the **source D1 level's own (page, texture) numbers** (the clean's, section 3). polish_carpack.build_d1 already takes the level's low (`blob(2)`) through the same retexture / remap as MCLN, so the blob dropped in where retail has -1 becomes an MLOW chunk in the pack with **no plugin change** (pack_model_entry -> LOWM[0]). Packs cover car select in every city; Driver 1's own levels (choices 1-4 without a pack, disc files) need one extra step: either route those choices through their pack or a small plugin write of LOWM[0] after FUN_800527BC. PS1 path: the same blob in the pack file on CD.
- If Design prefers a modelling tool: OBJ (vertices in clean units, faces = quads / tris, `usemtl <texture name>` + UVs in 0..255 page texels) plus a small OBJ -> MODEL writer (polish_d1demo.convert_clean / face_normal / check() already build and validate a MODEL with normals). More work for Infrastructure; the blob is the integration target either way.
- Checks for every delivered low: v <= 125 (scratchpad), p <= 50 (native row), types only 0 / 4 / 5 / 17 / 20-23, every texture in the clean's list, bbox within ~10 %% of the clean in x / z, bottom at the clean's bottom (no wheels drawn far away: include wheel arches / tyres as dark F3 if wanted).


## Integration status (Infrastructure #57, 07.11.)
- Design's 18 slim lows are in `chicago/work/polish_carpacks_10` (= packs_9 + MLOW; `make_lowpoly.py --slim --inplace` with
  `CHI_LOWPOLY_PACKS=<dir>` does the same to any pack dir; setup_chicago `C227_LOWS` switch for the end-user build).
- Driver 1 levels' own cars (no pack picked) get the same lows on their own pages (`chicago/c227_lows.py` -> package
  `assets/c227_lows.bin`, build_package `CHI_C227_LOWS=1`): 19 cars. The Euro Demo 43 Buick takes Miami m05's.
- Still without a low model: Interview e06 / e08 (no pack has those bodies); LA / Interview e05 keep the retail 20-vertex box.
- Mismatch A fixed in the plugin (a pack without MLOW no longer keeps the level's choice-0 low); Rio / Las Vegas choice 0's low
  now drawn in the car's own paint (lod_entry, model 0 = base CLUTs).
