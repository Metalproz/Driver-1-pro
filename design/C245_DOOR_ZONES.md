# C245 door zones per car model (lev-analyst 08.11., offline)

Question: does Driver 2's FindPointOfCollision door window (REDRIVER2 pedest.c:1579; contact point dz in (colBox.vz - 480, colBox.vz - 200), |dx| in colBox.vx +- 96, D2 units) land on each car's driver door if applied to every car?

Data: probe_d2_cities_44 package (converted levels, car_cbx.bin, specials_day.bin, 75 packs + 75 _x twins), Driver 1 disc levels; scripts `C:\Users\USER\AppData\Local\Temp\claude\4e5552ceff0666e1\bc0743c4-8b54-4c68-9fcc-2142b718acbe\scratchpad\c245` (doorlib.py, build_door_zones.py, write_md.py, sheet.py). JSON: `design/c245_door_zones.json` (248 rows, every slot / pack / twin); this table = 149 unique (geometry, box) models.

## Units and sign convention

- All numbers in **Driver 1 units** (D2 cars as built = D2 x 1.32; `_x` twins = C210 scale). Tanner's window = D2's x 1.32 (tanner.c `sc()`; not scaled by the C210 Tanner factor): (half_l - 634, half_l - 264).
- **dz = along the heading from the car origin (car +0x18/+0x20), +dz = front.** Runtime: dz = rx*sin(dir) + rz*cos(dir), dx = rx*cos(dir) - rz*sin(dir), dir = car +0xF8 (identical to D2 and tanner.c).
- Car **models face -z** in both games (all 150 pack COSR headlights z < 0; roof = min y, y down). The car matrix's column 2 = (sin dir, cos dir) = driving direction (RebuildCarMatrix, NOTES 'Special box'), so a model vertex (x, z) sits at **dz = -z, dx = -x**. Box centre offsets in CBX / CBOX ('cz') are model z: the box centre is at dz = -cz (Chicago bus cz 154: body and box sit 154 behind the origin), box front = half_l - cz.
- The window is measured from the car ORIGIN (D2 uses hd.where.t, not the box centre), so for cars with a big cog shift (buses) D2's own window already sits further back than 'box front - 200'.

## Heuristic (doorlib.cabin)

Side profile = top of the polygon silhouette per slice (80 slices along dz; polygons sampled, not just vertices). Bonnet height = median profile 8-25 % behind the front end. Walking back from the front, the first rise of >= 35 % (bonnet -> max) is the windscreen; it ends at the first plateau (= cab roof, so a taller cargo box behind a cab is ignored). **Windscreen base (A-pillar foot)** = where the profile drops to bonnet + 15 % of (roof - bonnet). **Door** = windscreen base back to the B-pillar: middle of the roof (long roofs) or 15 % ahead of the roof back (short roof: coupe, pickup / truck cab), length clamped to 160..260 (0.8..1.3 m). **Flat front** (no windscreen rise: buses, cab-overs, VW Combi): driver at the very front, door = (front - 4 % of length) back 220. A roof ladder floating above the cab (Rio pumper) is ignored (ground-connected profile, used only when the full one is flat). Checked by eye on 24 side profiles (sedans, coupes, pickups, vans, box / flatbed trucks, ambulance, limo, armored truck, buses, fire trucks, Mini): windscreen base and door land where the drawing shows them.

Verdict: **hit** = D2's window covers >= 75 % of the door, **partial** 40-75 %, **MISS** < 40 %. Recommended window = door +- 30 (front off = half_l - window front; D2 units = / 1.32). Unique models: 136 hit, 8 partial, 5 MISS.

## Recommendation

**(b) per-model door window, but only as data next to the box we already ship.** D2's fixed window is fine for every Driver 1
car (42 / 43 level slots + all D1 packs hit; it reaches on average ~47 onto the front wing ahead of the windscreen base,
which looks acceptable) and for regular D2 sedans / coupes / pickups / trucks / ambulance / limo. It misses the short
and flat-front models: **Austin Mini** (window ends 116 behind the door front), **VW Combi** (window is 250 behind the
door, in the middle of the van, 0 % door), **Ward LaFrance fire truck** (cab-over, 33 %), and partly the two
**buses** (GM TDH 47 %, Flxible 56 %), the **Dodge Tradesman** van (70 %) and Driver 1's **Interview pickup** (61 %).
- Cheapest exact form: two int16 per model, door front offset from half_l and length (rec_front_off / rec_len columns,
  or 0 = D2 default 264 / 370), added to the rows that already carry the box: car_cbx.bin (kind 0/1/2 rows = residents,
  player choices, specials by D2 model), the pack CBOX chunk (and its _x twin, scaled), specials header. The runtime
  already knows which row a car uses (resident model 1-5 -> CBXT, player car -> pack CBOX), so no model lookup is needed.
  PS1-native (a table in the city data block / pack file).
- A runtime geometric rule from the resident's vertices (MODEL +0x0C num_vertices, +0x10 vertex pointer (relocated to an
  absolute address by the loader), SVECTOR {x, y, z, pad} 8 B, y down, front = min z; clean array 0x800A1AB0[k]) is
  possible but NOT reliable from vertices alone: vertex-only windscreen base vs the polygon silhouette: median error 26,
  p90 190, max 326 (51 of 149 models > 60) because roof / bonnet vertices are sparse. Compute offline instead.
- If only a minimal change is wanted: keep D2's window and override just the families above (keys: D2 Havana m11 / m12,
  Chicago m08, Havana m10, Rio m08, Chicago m04, D1 Interview m02 + their packs / twins).
- Note: tanner.c clamps the contact point to +-half_l around the ORIGIN; for the Combi (cz -25) the recommended window
  front (464) is past that clamp (451) - clamp around the box centre (-cz) or cap the window at the box front.

## Where D2's window misses

| verdict | model | box hw/hl | body dz | windscreen base | door dz | D2 window dz | door covered | window front vs door front | rec window dz | rec front off / len (D1) | (D2) | where |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| partial | Traffic Car 2 (pickup) | 186/520 | -601..601 | 319 | 159..319 | -114..256 | 0.61 | -63 | 129..349 | 171 / 220 | 130 / 167 | D1 Interview e2 civilian (res 3); d1_interview_m02 |
| MISS | Ward LaFrance Ambassador fire truck | 263/891 | -857..843 | front (flat) | 555..775 | 257..627 | 0.33 | -148 | 525..805 | 86 / 280 | 65 / 212 | D2 Chicago e8 choice 3; D2 spc Chicago espc8 regional special (res 5); d2_chicago_m08 |
| partial | 1966 GM TDH 5303 bus | 238/920 | -984..846 | front (flat) | 553..773 | 286..656 | 0.47 | -117 | 523..803 | 117 / 280 | 89 / 212 | D2 Havana e4 special slot default (res 5); D2 Havana e7 choice 2; D2 spc Havana espc10 regional special (res 5); d2_havana_m10 |
| MISS | 1970 Austin Mini | 124/277 | -281..273 | 129 | -31..129 | -357..13 | 0.27 | -116 | -61..159 | 118 / 220 | 89 / 167 | D2 Havana e5 choice 0; D2 spc Havana espc12 regional special (res 5); d2_havana_m12 |
| MISS | 1973 Volkswagen Combi | 162/451 | -420..470 | front (flat) | 214..434 | -183..187 | 0.00 | -247 | 184..464 | -13 / 280 | -10 / 212 | D2 spc Havana espc11 regional special (res 5); d2_havana_m11 |
| partial | Flxible New Look bus | 261/1059 | -1129..975 | front (flat) | 671..891 | 425..795 | 0.56 | -96 | 641..921 | 138 / 280 | 105 / 212 | D2 Rio e8 choice 3; D2 spc Rio espc8 regional special (res 5); d2_rio_m08 |
| partial | Traffic Car 2 (pickup) | 168/468 | -541..541 | 287 | 127..287 | -166..204 | 0.48 | -83 | 97..317 | 151 / 220 | 114 / 167 | d1_interview_m02_x |
| partial | 1979 Dodge Tradesman | 191/467 | -507..449 | 280 | 20..280 | -167..203 | 0.70 | -77 | -10..310 | 157 / 320 | 119 / 242 | d2_chicago_m04 |
| MISS | Ward LaFrance Ambassador fire truck | 292/989 | -951..936 | front (flat) | 641..861 | 355..725 | 0.38 | -136 | 611..891 | 98 / 280 | 74 / 212 | d2_chicago_m08_x |
| partial | 1966 GM TDH 5303 bus | 264/1021 | -1092..939 | front (flat) | 638..858 | 387..757 | 0.54 | -101 | 608..888 | 133 / 280 | 101 / 212 | d2_havana_m10_x |
| MISS | 1973 Volkswagen Combi | 180/501 | -466..522 | front (flat) | 262..482 | -133..237 | 0.00 | -245 | 232..512 | -11 / 280 | -8 / 212 | d2_havana_m11_x |
| partial | 1970 Austin Mini | 138/307 | -312..303 | 143 | -41..143 | -327..43 | 0.46 | -100 | -71..173 | 134 / 244 | 102 / 185 | d2_havana_m12_x |
| partial | Flxible New Look bus | 290/1175 | -1253..1082 | front (flat) | 769..989 | 541..911 | 0.65 | -78 | 739..1019 | 156 / 280 | 118 / 212 | d2_rio_m08_x |

## All models

| model | box hw/hl (src) | body dz | ws base | door dz | D2 window dz | cov | verdict | rec window dz | rec front off / len | where |
|---|---|---|---|---|---|---|---|---|---|---|
| Miami Police Car | 186/520 (exe) | -545..591 | 231 | 36..231 | -114..256 | 1.00 | hit | 6..261 | 259 / 255 | D1 Miami e0 cop (res 1); D1 New York e0 cop (res 1); D1 extra Newtown Survival ecop cop (res 1); d1_miami_m00; d1_ny_m00 |
| 1974 Ford Gran Torino Elite | 186/520 (exe) | -576..576 | 175 | -85..175 | -114..256 | 1.00 | hit | -115..205 | 315 / 320 | D1 Miami e1 civilian (res 2); D1 Interview e1 civilian (res 2); D1 Training/Desert e1 civilian (res 2); d1_miami_m01 |
| 1973 Ford Torino | 186/520 (exe) | -535..535 | 152 | -108..152 | -114..256 | 1.00 | hit | -138..182 | 338 / 320 | D1 Miami e2 civilian (res 3); D1 Training/Desert e2 civilian (res 3); d1_miami_m02 |
| 1970 Buick Skylark | 186/520 (exe) | -554..554 | 172 | -88..172 | -114..256 | 1.00 | hit | -118..202 | 318 / 320 | D1 Miami e5 choice 0; D1 Interview e5 choice 0; D1 Training/Desert e5 choice 0; d1_miami_m05; d1demo_miami_buick |
| 1980 Oldsmobile Cutlass Supreme | 186/520 (exe) | -568..568 | 185 | -75..185 | -114..256 | 1.00 | hit | -105..215 | 305 / 320 | D1 Miami e6 choice 1; d1_miami_m06 |
| Traffic Car 7 | 186/520 (exe) | -552..552 | 202 | -58..202 | -114..256 | 1.00 | hit | -88..232 | 288 / 320 | D1 Miami e7 choice 2; d1_miami_m07 |
| 1969 Chevrolet Camaro Z28 | 186/520 (exe) | -545..545 | 130 | -87..130 | -114..256 | 1.00 | hit | -117..160 | 360 / 277 | D1 Miami e8 choice 3; d1_miami_m08 |
| San Francisco Police Car | 186/520 (exe) | -567..567 | 244 | 31..244 | -114..256 | 1.00 | hit | 1..274 | 246 / 273 | D1 San Francisco e0 cop (res 1); d1_frisco_m00 |
| 1978 Pontiac Bonneville Safari (station wagon) | 186/520 (exe) | -533..533 | 218 | -42..218 | -114..256 | 1.00 | hit | -72..248 | 272 / 320 | D1 San Francisco e1 civilian (res 2); d1_frisco_m01 |
| Traffic Car 2 | 186/520 (exe) | -515..515 | 141 | -67..141 | -114..256 | 1.00 | hit | -97..171 | 349 / 268 | D1 San Francisco e2 civilian (res 3); d1_frisco_m02 |
| Traffic Car 5 | 186/520 (exe) | -511..511 | 177 | -80..177 | -114..256 | 1.00 | hit | -110..207 | 313 / 317 | D1 San Francisco e5 choice 0; d1_frisco_m05 |
| San Francisco Taxi | 186/520 (exe) | -571..571 | 207 | -53..207 | -114..256 | 1.00 | hit | -83..237 | 283 / 320 | D1 San Francisco e6 choice 1; d1_frisco_m06 |
| 1981 Dodge Ram (pickup) | 186/520 (exe) | -527..527 | 246 | 30..246 | -114..256 | 1.00 | hit | 0..276 | 244 / 276 | D1 San Francisco e7 choice 2; d1_frisco_m07 |
| Traffic Car 8 | 186/520 (exe) | -514..514 | 200 | -60..200 | -114..256 | 1.00 | hit | -90..230 | 290 / 320 | D1 San Francisco e8 choice 3; d1_frisco_m08 |
| Los Angeles Police Car | 186/520 (exe) | -540..590 | 268 | 44..268 | -114..256 | 0.95 | hit | 14..298 | 222 / 284 | D1 Los Angeles e0 cop (res 1); d1_la_m00 |
| Traffic Car 1 (pickup) | 186/520 (exe) | -510..510 | 220 | 3..220 | -114..256 | 1.00 | hit | -27..250 | 270 / 277 | D1 Los Angeles e1 civilian (res 2); d1_la_m01 |
| Traffic Car 2 | 186/520 (exe) | -496..496 | 208 | -52..208 | -114..256 | 1.00 | hit | -82..238 | 282 / 320 | D1 Los Angeles e2 civilian (res 3); d1_la_m02 |
| Traffic Car 5 | 186/520 (exe) | -571..481 | 129 | -131..129 | -114..256 | 0.93 | hit | -161..159 | 361 / 320 | D1 Los Angeles e5 choice 0; d1_la_m05 |
| 1974 Chevrolet Camaro | 186/520 (exe) | -504..504 | 255 | -5..255 | -114..256 | 1.00 | hit | -35..285 | 235 / 320 | D1 Los Angeles e6 choice 1; d1_la_m06 |
| Los Angeles Police Car (player cop) | 186/520 (exe) | -539..539 | 231 | 41..231 | -114..256 | 1.00 | hit | 11..261 | 259 / 250 | D1 Los Angeles e7 choice 2; d1_la_m07 |
| Traffic Car 8 | 186/520 (exe) | -567..567 | 216 | -44..216 | -114..256 | 1.00 | hit | -74..246 | 274 / 320 | D1 Los Angeles e8 choice 3; d1_la_m08 |
| Traffic Car 1 | 186/520 (exe) | -597..597 | 186 | 26..186 | -114..256 | 1.00 | hit | -4..216 | 304 / 220 | D1 New York e1 civilian (res 2); d1_ny_m01 |
| New York Taxi (dark livery) | 186/520 (exe) | -565..565 | 170 | 10..170 | -114..256 | 1.00 | hit | -20..200 | 320 / 220 | D1 New York e2 civilian (res 3); d1_ny_m02 |
| Traffic Car 5 | 186/520 (exe) | -516..516 | 214 | -46..214 | -114..256 | 1.00 | hit | -76..244 | 276 / 320 | D1 New York e5 choice 0; d1_ny_m05 |
| New York Taxi | 186/520 (exe) | -586..586 | 213 | -47..213 | -114..256 | 1.00 | hit | -77..243 | 277 / 320 | D1 New York e6 choice 1; d1_ny_m06 |
| New York Police Car (player cop) | 186/520 (exe) | -568..568 | 244 | 43..244 | -114..256 | 1.00 | hit | 13..274 | 246 / 261 | D1 New York e7 choice 2; d1_ny_m07 |
| Traffic Car 8 | 186/520 (exe) | -471..471 | 190 | -29..190 | -114..256 | 1.00 | hit | -59..220 | 300 / 279 | D1 New York e8 choice 3; d1_ny_m08 |
| 1979 Cadillac Sedan DeVille | 186/520 (exe) | -550..550 | 204 | -56..204 | -114..256 | 1.00 | hit | -86..234 | 286 / 320 | D1 New York e9 choice 4; d1_ny_m09 |
| Interview Police Car | 186/520 (exe) | -570..570 | 212 | 29..212 | -114..256 | 1.00 | hit | -1..242 | 278 / 243 | D1 Interview e0 cop (res 1); D1 Training/Desert e0 cop (res 1); d1_interview_m00 |
| Traffic Car 2 (pickup) | 186/520 (exe) | -601..601 | 319 | 159..319 | -114..256 | 0.61 | partial | 129..349 | 171 / 220 | D1 Interview e2 civilian (res 3); d1_interview_m02 |
| Traffic Car 6 (untextured) | 186/520 (exe) | -498..524 | 180 | -76..180 | -114..256 | 1.00 | hit | -106..210 | 310 / 316 | D1 Interview e6 choice 1 |
| Traffic Car 7 (untextured) | 186/520 (exe) | -477..495 | 191 | -69..191 | -114..256 | 1.00 | hit | -99..221 | 299 / 320 | D1 Interview e7 choice 2 |
| Traffic Car 8 (untextured) | 186/520 (exe) | -499..488 | 166 | -52..166 | -114..256 | 1.00 | hit | -82..196 | 324 / 278 | D1 Interview e8 choice 3 |
| Jaguar XJ (coupe body, year unsure) | 186/520 (exe) | -514..514 | 140 | -120..140 | -114..256 | 0.98 | hit | -150..170 | 350 / 320 | D1 Newtown e1 civilian (res 2); d1_newtown_m01 |
| Traffic Car 2 (British saloon) | 186/520 (exe) | -512..512 | 184 | -76..184 | -114..256 | 1.00 | hit | -106..214 | 306 / 320 | D1 Newtown e2 civilian (res 3); d1_newtown_m02 |
| 1974 Jaguar XJ6 | 186/520 (exe) | -569..569 | 253 | -7..253 | -114..256 | 1.00 | hit | -37..283 | 237 / 320 | D1 Newtown e5 choice 0; d1_newtown_m05 |
| Chicago Police Car (body: 1976 Plymouth Gran Fury) | 170/504 (car_cbx) | -515..481 | 205 | 2..205 | -130..240 | 1.00 | hit | -28..235 | 269 / 263 | D2 Chicago e0 cop (res 1); d2_chicago_m00 |
| 1972 Oldsmobile 442 | 170/495 (car_cbx) | -510..480 | 154 | -106..154 | -139..231 | 1.00 | hit | -136..184 | 311 / 320 | D2 Chicago e1 civilian (res 2); d2_chicago_m01 |
| 1974 Oldsmobile Delta 88 | 173/520 (car_cbx) | -529..513 | 172 | -88..172 | -114..256 | 1.00 | hit | -118..202 | 318 / 320 | D2 Chicago e2 civilian (res 3); d2_chicago_m02 |
| 1976 Mercury Monarch | 183/523 (car_cbx) | -535..505 | 172 | -88..172 | -111..259 | 1.00 | hit | -118..202 | 321 / 320 | D2 Chicago e3 civilian (res 4); d2_chicago_m03 |
| International Harvester S-Series school bus | 228/870 (car_cbx) | -1016..708 | flat | 419..639 | 236..606 | 0.85 | hit | 389..669 | 201 / 280 | D2 Chicago e4 special slot default (res 5); D2 Chicago e7 choice 2; D2 spc Chicago espc10 regional special (res 5); d2_chicago_m10 |
| 1970 Buick GSX | 170/494 (car_cbx) | -496..496 | 165 | -87..165 | -140..230 | 1.00 | hit | -117..195 | 299 / 312 | D2 Chicago e5 choice 0; D2 spc Chicago espc12 regional special (res 5); d2_chicago_m12 |
| Ford F-800 armored truck | 232/562 (car_cbx) | -580..536 | 346 | 152..346 | -72..298 | 0.75 | hit | 122..376 | 186 / 254 | D2 Chicago e6 choice 1; D2 spc Chicago espc9 regional special (res 5); d2_chicago_m09 |
| Ward LaFrance Ambassador fire truck | 263/891 (car_cbx) | -857..843 | flat | 555..775 | 257..627 | 0.33 | MISS | 525..805 | 86 / 280 | D2 Chicago e8 choice 3; D2 spc Chicago espc8 regional special (res 5); d2_chicago_m08 |
| Havana Police Car (body: 1957 Chrysler Windsor) | 182/500 (car_cbx) | -513..477 | 229 | 36..229 | -134..236 | 1.00 | hit | 6..259 | 241 / 253 | D2 Havana e0 cop (res 1); d2_havana_m00 |
| 1957 Dodge Kingsway | 183/508 (car_cbx) | -520..470 | 172 | -25..172 | -126..244 | 1.00 | hit | -55..202 | 306 / 257 | D2 Havana e1 civilian (res 2); d2_havana_m01 |
| 1953 Chevrolet Bel Air | 172/465 (car_cbx) | -482..416 | 178 | -67..178 | -169..201 | 1.00 | hit | -97..208 | 257 / 305 | D2 Havana e2 civilian (res 3); d2_havana_m02 |
| 1950 Chevrolet Styleline De Luxe | 170/463 (car_cbx) | -497..417 | 182 | -78..182 | -171..199 | 1.00 | hit | -108..212 | 251 / 320 | D2 Havana e3 civilian (res 4); d2_havana_m03 |
| 1966 GM TDH 5303 bus | 238/920 (car_cbx) | -984..846 | flat | 553..773 | 286..656 | 0.47 | partial | 523..803 | 117 / 280 | D2 Havana e4 special slot default (res 5); D2 Havana e7 choice 2; D2 spc Havana espc10 regional special (res 5); d2_havana_m10 |
| 1970 Austin Mini | 124/277 (car_cbx) | -281..273 | 129 | -31..129 | -357..13 | 0.27 | MISS | -61..159 | 118 / 220 | D2 Havana e5 choice 0; D2 spc Havana espc12 regional special (res 5); d2_havana_m12 |
| 1975 International Harvester Loadstar box truck | 235/585 (car_cbx) | -603..561 | 352 | 116..352 | -49..321 | 0.87 | hit | 86..382 | 203 / 296 | D2 Havana e6 choice 1; D2 spc Havana espc9 regional special (res 5); d2_havana_m09 |
| 1975 International Harvester Loadstar flatbed | 235/586 (car_cbx) | -603..561 | 354 | 116..354 | -48..322 | 0.86 | hit | 86..384 | 202 / 298 | D2 Havana e8 choice 3; D2 spc Havana espc8 regional special (res 5); d2_havana_m08 |
| 1973 Volkswagen Combi | 162/451 (car_cbx) | -420..470 | flat | 214..434 | -183..187 | 0.00 | MISS | 184..464 | -13 / 280 | D2 spc Havana espc11 regional special (res 5); d2_havana_m11 |
| Las Vegas Police Car (body: 1980 Dodge St. Regis) | 178/523 (car_cbx) | -530..516 | 204 | 31..204 | -111..259 | 1.00 | hit | 1..234 | 289 / 233 | D2 Las Vegas e0 cop (res 1); d2_vegas_m00 |
| 1971 Dodge Challenger R/T SE | 166/442 (car_cbx) | -454..448 | 120 | -93..120 | -192..178 | 1.00 | hit | -123..150 | 292 / 273 | D2 Las Vegas e1 civilian (res 2); D2 Las Vegas e5 choice 0; d2_vegas_m01 |
| 1972 Lincoln Continental Mark IV | 162/498 (car_cbx) | -498..490 | 166 | -94..166 | -136..234 | 1.00 | hit | -124..196 | 302 / 320 | D2 Las Vegas e2 civilian (res 3); d2_vegas_m03 |
| 1977 Chevrolet K-10 | 164/458 (car_cbx) | -512..406 | 167 | -27..167 | -176..194 | 1.00 | hit | -57..197 | 261 / 254 | D2 Las Vegas e3 civilian (res 4); d2_vegas_m04 |
| 1999 International 4000-Series box truck | 220/607 (car_cbx) | -652..554 | 342 | 133..342 | -27..343 | 1.00 | hit | 103..372 | 235 / 269 | D2 Las Vegas e4 special slot default (res 5); D2 Las Vegas e7 choice 2; D2 spc Las Vegas espc10 regional special (res 5); d2_vegas_m10 |
| 1987 Ford F-350 ambulance | 190/578 (car_cbx) | -652..502 | 246 | 54..246 | -56..314 | 1.00 | hit | 24..276 | 302 / 252 | D2 Las Vegas e6 choice 1; D2 spc Las Vegas espc9 regional special (res 5); d2_vegas_m09 |
| 1986 Lincoln Town Car stretch limousine | 213/880 (car_cbx) | -891..849 | 525 | 265..525 | 246..616 | 1.00 | hit | 235..555 | 325 / 320 | D2 Las Vegas e8 choice 3; D2 spc Las Vegas espc8 regional special (res 5); d2_vegas_m08 |
| 1973 Mercury Cougar | 160/508 (car_cbx) | -512..496 | 153 | -107..153 | -126..244 | 1.00 | hit | -137..183 | 325 / 320 | D2 Las Vegas night e2 civilian (res 3); d2_vegas_m02 |
| 1973 Chevrolet K5 Blazer | 228/577 (car_cbx) | -576..546 | 187 | -73..187 | -57..313 | 0.94 | hit | -103..217 | 360 / 320 | D2 spc Las Vegas espc11 regional special (res 5); d2_vegas_m11 |
| 1957 Ford Ranchero | 166/470 (car_cbx) | -505..413 | 178 | -20..178 | -164..206 | 1.00 | hit | -50..208 | 262 / 258 | D2 spc Las Vegas espc12 regional special (res 5); d2_vegas_m12 |
| Rio Police Car (body: 1965 Plymouth Valiant) | 180/417 (car_cbx) | -411..397 | 164 | 4..164 | -217..153 | 0.93 | hit | -26..194 | 223 / 220 | D2 Rio e0 cop (res 1); d2_rio_m00 |
| 1964 Ford Thunderbird | 164/445 (car_cbx) | -451..433 | 129 | -131..129 | -189..181 | 1.00 | hit | -161..159 | 286 / 320 | D2 Rio e1 civilian (res 2); D2 Rio e5 choice 0; d2_rio_m01 |
| 1971 Ford Corcel GT | 161/444 (car_cbx) | -477..405 | 151 | -9..151 | -190..180 | 1.00 | hit | -39..181 | 263 / 220 | D2 Rio e2 civilian (res 3); d2_rio_m02 |
| 1974 Mercedes-Benz 450SL | 169/466 (car_cbx) | -462..454 | 193 | -44..193 | -168..202 | 1.00 | hit | -74..223 | 243 / 297 | D2 Rio e3 civilian (res 4); d2_rio_m03 |
| 1956 GMC Pumper fire truck | 218/829 (car_cbx) | -924..720 | 419 | 259..419 | 195..565 | 1.00 | hit | 229..449 | 380 / 220 | D2 Rio e4 special slot default (res 5); D2 Rio e7 choice 2; d2_rio_m10 |
| 1956 Dodge C-Series | 182/474 (car_cbx) | -488..458 | 164 | -39..164 | -160..210 | 1.00 | hit | -69..194 | 280 / 263 | D2 Rio e6 choice 1; D2 spc Rio espc9 regional special (res 5); d2_rio_m09 |
| Flxible New Look bus | 261/1059 (car_cbx) | -1129..975 | flat | 671..891 | 425..795 | 0.56 | partial | 641..921 | 138 / 280 | D2 Rio e8 choice 3; D2 spc Rio espc8 regional special (res 5); d2_rio_m08 |
| Cadillac Brougham stretch limousine | 214/801 (car_cbx) | -816..782 | 485 | 225..485 | 167..537 | 1.00 | hit | 195..515 | 286 / 320 | D2 spc Rio espc11 regional special (res 5); d2_rio_m11 |
| San Francisco Police Car | 168/468 (CBOX) | -511..511 | 220 | 28..220 | -166..204 | 0.92 | hit | -2..250 | 218 / 252 | d1_frisco_m00_x |
| 1978 Pontiac Bonneville Safari (station wagon) | 168/468 (CBOX) | -480..480 | 197 | -63..197 | -166..204 | 1.00 | hit | -93..227 | 241 / 320 | d1_frisco_m01_x |
| Traffic Car 2 | 168/468 (CBOX) | -464..464 | 173 | -31..173 | -166..204 | 1.00 | hit | -61..203 | 265 / 264 | d1_frisco_m02_x |
| Traffic Car 5 | 168/468 (CBOX) | -460..460 | 159 | -72..159 | -166..204 | 1.00 | hit | -102..189 | 279 / 291 | d1_frisco_m05_x |
| San Francisco Taxi | 168/468 (CBOX) | -514..514 | 187 | -73..187 | -166..204 | 1.00 | hit | -103..217 | 251 / 320 | d1_frisco_m06_x |
| 1981 Dodge Ram (pickup) | 168/468 (CBOX) | -475..475 | 222 | 27..222 | -166..204 | 0.91 | hit | -3..252 | 216 / 255 | d1_frisco_m07_x |
| Traffic Car 8 | 168/468 (CBOX) | -463..463 | 183 | -77..183 | -166..204 | 1.00 | hit | -107..213 | 255 / 320 | d1_frisco_m08_x |
| Interview Police Car | 168/468 (CBOX) | -514..514 | 191 | 26..191 | -166..204 | 1.00 | hit | -4..221 | 247 / 225 | d1_interview_m00_x |
| Traffic Car 2 (pickup) | 168/468 (CBOX) | -541..541 | 287 | 127..287 | -166..204 | 0.48 | partial | 97..317 | 151 / 220 | d1_interview_m02_x |
| Traffic Car 7 (beta, ny paint) | 186/520 (CBOX) | -477..495 | 191 | -69..191 | -114..256 | 1.00 | hit | -99..221 | 299 / 320 | d1_interview_m07 |
| Traffic Car 7 (beta, ny paint) | 168/468 (CBOX) | -430..446 | 173 | -87..173 | -166..204 | 1.00 | hit | -117..203 | 265 / 320 | d1_interview_m07_x |
| Los Angeles Police Car | 168/468 (CBOX) | -486..532 | 242 | 40..242 | -166..204 | 0.81 | hit | 10..272 | 196 / 262 | d1_la_m00_x |
| Traffic Car 1 (pickup) | 168/468 (CBOX) | -459..459 | 198 | 3..198 | -166..204 | 1.00 | hit | -27..228 | 240 / 255 | d1_la_m01_x |
| Traffic Car 2 | 168/468 (CBOX) | -447..447 | 192 | -68..192 | -166..204 | 1.00 | hit | -98..222 | 246 / 320 | d1_la_m02_x |
| Traffic Car 5 | 168/468 (CBOX) | -514..433 | 116 | -144..116 | -166..204 | 1.00 | hit | -174..146 | 322 / 320 | d1_la_m05_x |
| 1974 Chevrolet Camaro | 168/468 (CBOX) | -454..454 | 229 | -31..229 | -166..204 | 0.90 | hit | -61..259 | 209 / 320 | d1_la_m06_x |
| Los Angeles Police Car (player cop) | 168/468 (CBOX) | -486..486 | 208 | 37..208 | -166..204 | 0.97 | hit | 7..238 | 230 / 231 | d1_la_m07_x |
| Traffic Car 8 | 168/468 (CBOX) | -511..511 | 195 | -48..195 | -166..204 | 1.00 | hit | -78..225 | 243 / 303 | d1_la_m08_x |
| Miami Police Car | 168/468 (CBOX) | -491..532 | 213 | 32..213 | -166..204 | 0.95 | hit | 2..243 | 225 / 241 | d1_miami_m00_x; d1_ny_m00_x |
| 1974 Ford Gran Torino Elite | 168/468 (CBOX) | -519..519 | 157 | -103..157 | -166..204 | 1.00 | hit | -133..187 | 281 / 320 | d1_miami_m01_x |
| 1973 Ford Torino | 168/468 (CBOX) | -482..482 | 137 | -123..137 | -166..204 | 1.00 | hit | -153..167 | 301 / 320 | d1_miami_m02_x |
| 1970 Buick Skylark | 168/468 (CBOX) | -499..499 | 156 | -104..156 | -166..204 | 1.00 | hit | -134..186 | 282 / 320 | d1_miami_m05_x; d1demo_miami_buick_x |
| 1980 Oldsmobile Cutlass Supreme | 168/468 (CBOX) | -512..512 | 167 | -90..167 | -166..204 | 1.00 | hit | -120..197 | 271 / 317 | d1_miami_m06_x |
| Traffic Car 7 | 168/468 (CBOX) | -497..497 | 177 | -83..177 | -166..204 | 1.00 | hit | -113..207 | 261 / 320 | d1_miami_m07_x |
| 1969 Chevrolet Camaro Z28 | 168/468 (CBOX) | -491..491 | 117 | -68..117 | -166..204 | 1.00 | hit | -98..147 | 321 / 245 | d1_miami_m08_x |
| Jaguar XJ (coupe body, year unsure) | 168/468 (CBOX) | -463..463 | 118 | -123..118 | -166..204 | 1.00 | hit | -153..148 | 320 / 301 | d1_newtown_m01_x |
| Traffic Car 2 (British saloon) | 168/468 (CBOX) | -461..461 | 166 | -69..166 | -166..204 | 1.00 | hit | -99..196 | 272 / 295 | d1_newtown_m02_x |
| 1974 Jaguar XJ6 | 168/468 (CBOX) | -513..513 | 229 | -31..229 | -166..204 | 0.90 | hit | -61..259 | 209 / 320 | d1_newtown_m05_x |
| Traffic Car 1 | 168/468 (CBOX) | -538..538 | 168 | 8..168 | -166..204 | 1.00 | hit | -22..198 | 270 / 220 | d1_ny_m01_x |
| New York Taxi (dark livery) | 168/468 (CBOX) | -509..509 | 153 | -7..153 | -166..204 | 1.00 | hit | -37..183 | 285 / 220 | d1_ny_m02_x |
| Traffic Car 5 | 168/468 (CBOX) | -465..465 | 196 | -64..196 | -166..204 | 1.00 | hit | -94..226 | 242 / 320 | d1_ny_m05_x |
| New York Taxi | 168/468 (CBOX) | -528..528 | 191 | -69..191 | -166..204 | 1.00 | hit | -99..221 | 247 / 320 | d1_ny_m06_x |
| New York Police Car (player cop) | 168/468 (CBOX) | -512..512 | 220 | 39..220 | -166..204 | 0.91 | hit | 9..250 | 218 / 241 | d1_ny_m07_x |
| Traffic Car 8 | 168/468 (CBOX) | -424..424 | 167 | -21..167 | -166..204 | 1.00 | hit | -51..197 | 271 / 248 | d1_ny_m08_x |
| 1979 Cadillac Sedan DeVille | 168/468 (CBOX) | -495..495 | 178 | -74..178 | -166..204 | 1.00 | hit | -104..208 | 260 / 312 | d1_ny_m09_x |
| Chicago Police Car (body: 1976 Plymouth Gran Fu | 189/559 (CBOX) | -572..534 | 229 | 2..229 | -75..295 | 1.00 | hit | -28..259 | 300 / 287 | d2_chicago_m00_x |
| 1972 Oldsmobile 442 | 189/549 (CBOX) | -566..533 | 171 | -89..171 | -85..285 | 0.98 | hit | -119..201 | 348 / 320 | d2_chicago_m01_x |
| 1974 Oldsmobile Delta 88 | 192/577 (CBOX) | -587..569 | 190 | -70..190 | -57..313 | 0.95 | hit | -100..220 | 357 / 320 | d2_chicago_m02_x |
| 1976 Mercury Monarch | 203/581 (CBOX) | -594..561 | 184 | -76..184 | -53..317 | 0.91 | hit | -106..214 | 367 / 320 | d2_chicago_m03_x |
| 1979 Dodge Tradesman | 191/467 (CBOX) | -507..449 | 280 | 20..280 | -167..203 | 0.70 | partial | -10..310 | 157 / 320 | d2_chicago_m04 |
| 1979 Dodge Tradesman | 212/518 (CBOX) | -563..498 | 311 | 51..311 | -116..254 | 0.78 | hit | 21..341 | 177 / 320 | d2_chicago_m04_x |
| Ward LaFrance Ambassador fire truck | 292/989 (CBOX) | -951..936 | flat | 641..861 | 355..725 | 0.38 | MISS | 611..891 | 98 / 280 | d2_chicago_m08_x |
| Ford F-800 armored truck | 258/624 (CBOX) | -644..595 | 384 | 169..384 | -10..360 | 0.89 | hit | 139..414 | 210 / 275 | d2_chicago_m09_x |
| International Harvester S-Series school bus | 253/966 (CBOX) | -1128..786 | flat | 489..709 | 332..702 | 0.97 | hit | 459..739 | 227 / 280 | d2_chicago_m10_x |
| 1970 Buick GSX | 189/548 (CBOX) | -551..551 | 186 | -74..186 | -86..284 | 1.00 | hit | -104..216 | 332 / 320 | d2_chicago_m12_x |
| Havana Police Car (body: 1957 Chrysler Windsor) | 202/555 (CBOX) | -569..529 | 254 | 40..254 | -79..291 | 1.00 | hit | 10..284 | 271 / 274 | d2_havana_m00_x |
| 1957 Dodge Kingsway | 203/564 (CBOX) | -577..522 | 192 | -27..192 | -70..300 | 1.00 | hit | -57..222 | 342 / 279 | d2_havana_m01_x |
| 1953 Chevrolet Bel Air | 191/516 (CBOX) | -535..462 | 198 | 20..198 | -118..252 | 1.00 | hit | -10..228 | 288 / 238 | d2_havana_m02_x |
| 1950 Chevrolet Styleline De Luxe | 189/514 (CBOX) | -552..463 | 203 | -57..203 | -120..250 | 1.00 | hit | -87..233 | 281 / 320 | d2_havana_m03_x |
| 1956 Chevrolet Task Force 3100 | 180/437 (CBOX) | -445..423 | 157 | -33..157 | -197..173 | 1.00 | hit | -63..187 | 250 / 250 | d2_havana_m04 |
| 1956 Chevrolet Task Force 3100 | 200/485 (CBOX) | -494..470 | 174 | -37..174 | -149..221 | 1.00 | hit | -67..204 | 281 / 271 | d2_havana_m04_x |
| 1975 International Harvester Loadstar flatbed | 261/650 (CBOX) | -669..623 | 393 | 133..393 | 16..386 | 0.97 | hit | 103..423 | 227 / 320 | d2_havana_m08_x |
| 1975 International Harvester Loadstar box truck | 261/649 (CBOX) | -669..623 | 392 | 132..392 | 15..385 | 0.97 | hit | 102..422 | 227 / 320 | d2_havana_m09_x |
| 1966 GM TDH 5303 bus | 264/1021 (CBOX) | -1092..939 | flat | 638..858 | 387..757 | 0.54 | partial | 608..888 | 133 / 280 | d2_havana_m10_x |
| 1973 Volkswagen Combi | 180/501 (CBOX) | -466..522 | flat | 262..482 | -133..237 | 0.00 | MISS | 232..512 | -11 / 280 | d2_havana_m11_x |
| 1970 Austin Mini | 138/307 (CBOX) | -312..303 | 143 | -41..143 | -327..43 | 0.46 | partial | -71..173 | 134 / 244 | d2_havana_m12_x |
| Rio Police Car (body: 1965 Plymouth Valiant) | 200/463 (CBOX) | -456..441 | 180 | 20..180 | -171..199 | 1.00 | hit | -10..210 | 253 / 220 | d2_rio_m00_x |
| 1964 Ford Thunderbird | 182/494 (CBOX) | -501..481 | 143 | -117..143 | -140..230 | 1.00 | hit | -147..173 | 321 / 320 | d2_rio_m01_x |
| 1971 Ford Corcel GT | 179/493 (CBOX) | -529..450 | 168 | 8..168 | -141..229 | 1.00 | hit | -22..198 | 295 / 220 | d2_rio_m02_x |
| 1974 Mercedes-Benz 450SL | 188/517 (CBOX) | -513..504 | 216 | -44..216 | -117..253 | 1.00 | hit | -74..246 | 271 / 320 | d2_rio_m03_x |
| 1986 Dodge Ram | 160/459 (CBOX) | -473..441 | 179 | -15..179 | -175..195 | 1.00 | hit | -45..209 | 250 / 254 | d2_rio_m04 |
| 1986 Dodge Ram | 178/509 (CBOX) | -525..490 | 199 | -16..199 | -125..245 | 1.00 | hit | -46..229 | 280 / 275 | d2_rio_m04_x |
| Flxible New Look bus | 290/1175 (CBOX) | -1253..1082 | flat | 769..989 | 541..911 | 0.65 | partial | 739..1019 | 156 / 280 | d2_rio_m08_x |
| 1956 Dodge C-Series | 202/526 (CBOX) | -542..508 | 182 | -44..182 | -108..262 | 1.00 | hit | -74..212 | 314 / 286 | d2_rio_m09_x |
| 1956 GMC Pumper fire truck | 242/920 (CBOX) | -1026..799 | 458 | 298..458 | 286..656 | 1.00 | hit | 268..488 | 432 / 220 | d2_rio_m10_x |
| Cadillac Brougham stretch limousine | 238/889 (CBOX) | -906..868 | 538 | 278..538 | 255..625 | 1.00 | hit | 248..568 | 321 / 320 | d2_rio_m11_x |
| 1967 International Harvester Fleetstar | 255/616 (CBOX) | -615..607 | 322 | 117..322 | -18..352 | 1.00 | hit | 87..352 | 264 / 265 | d2_rio_m12 |
| 1967 International Harvester Fleetstar | 283/684 (CBOX) | -683..674 | 357 | 130..357 | 50..420 | 1.00 | hit | 100..387 | 297 / 287 | d2_rio_m12_x |
| Las Vegas Police Car (body: 1980 Dodge St. Regi | 198/581 (CBOX) | -588..573 | 227 | 35..227 | -53..317 | 1.00 | hit | 5..257 | 324 / 252 | d2_vegas_m00_x |
| 1971 Dodge Challenger R/T SE | 184/491 (CBOX) | -504..497 | 135 | -125..135 | -143..227 | 1.00 | hit | -155..165 | 326 / 320 | d2_vegas_m01_x |
| 1973 Mercury Cougar | 178/564 (CBOX) | -568..551 | 170 | -90..170 | -70..300 | 0.92 | hit | -120..200 | 364 / 320 | d2_vegas_m02_x |
| 1972 Lincoln Continental Mark IV | 180/553 (CBOX) | -553..544 | 184 | -76..184 | -81..289 | 1.00 | hit | -106..214 | 339 / 320 | d2_vegas_m03_x |
| 1977 Chevrolet K-10 | 182/508 (CBOX) | -568..451 | 186 | -30..186 | -126..244 | 1.00 | hit | -60..216 | 292 / 276 | d2_vegas_m04_x |
| 1986 Lincoln Town Car stretch limousine | 236/977 (CBOX) | -989..942 | 583 | 323..583 | 343..713 | 0.92 | hit | 293..613 | 364 / 320 | d2_vegas_m08_x |
| 1987 Ford F-350 ambulance | 211/642 (CBOX) | -724..557 | 273 | 60..273 | 8..378 | 1.00 | hit | 30..303 | 339 / 273 | d2_vegas_m09_x |
| 1999 International 4000-Series box truck | 244/674 (CBOX) | -724..615 | 380 | 148..380 | 40..410 | 1.00 | hit | 118..410 | 264 / 292 | d2_vegas_m10_x |
| 1973 Chevrolet K5 Blazer | 253/640 (CBOX) | -639..606 | 208 | -52..208 | 6..376 | 0.77 | hit | -82..238 | 402 / 320 | d2_vegas_m11_x |
| 1957 Ford Ranchero | 184/522 (CBOX) | -561..458 | 197 | -23..197 | -112..258 | 1.00 | hit | -53..227 | 295 / 280 | d2_vegas_m12_x |
