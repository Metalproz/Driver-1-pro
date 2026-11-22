# C227 low-poly rules (Design, 07.11.)

Measured on the 56 existing pairs in `chicago/work/polish_carpacks_8` (17 Driver 1 + 39 Driver 2; `design/lowpoly/pairstats.py`,
numbers in `pairstats.json`). Sheet: `design/out/lowpoly/C227_rules_pairs.png` (D1 cop, D1 traffic, D2 civilian, D2 bus, D2 mini, then two of ours).

| | D1 cop | D1 traffic (one generic shape for all) | D2 (39 cars) | ours (18 D1 player-class cars) |
|---|---|---|---|---|
| verts high -> low | 90 -> 32 (0.36) | 88 -> 16 (0.19) | 126 -> 60 (0.48; 52-91) | 90-130 -> 74-94 |
| polys high -> low | 149 -> 43 (0.29) | 139 -> 16 (0.12) | 186 -> 78 (0.42; 66-126) | 200-250 -> 57-80 (0.23-0.43) |
| polygon types | tris + quads, 6 flat | 12 quads + 4 tris | tris only, ~24 flat | textured quads/tris + flat tris |
| textures | 2 own baked (POLICE, POL1), 0 % shared with high | 2-3 baked (SIDE1, TOP1), 18 % shared | **same textures as the high model (100 %)** | same as high (100 %), nothing new in PGA/PGB |
| wheels | painted into the side texture | painted | **geometry stubs below the sill (flat black, 16-32 polys)** | geometry: 4 flat-black hexagon wheels (10 tris each) |
| bbox vs high | L 0.97 W 0.95 H 0.97 | L 1.03 W 0.99 H 0.97 | L 0.98 W 0.93 H 1.16 (low reaches 43 units lower = wheel bottoms) | same: L/W within a few %, H + ~42 (tyre bottom) |
| UV use | small pieces of baked textures | baked | **whole-texture quads: 60 % of low polys cover >= 90 % of the texture rect (high polys 24 % avg)** | whole texture rect per panel |

## Rules derived
1. **Shell, not detail.** One quad (two tris) per texture panel (hood, roof, windscreen, each side wing / door, back, front, underside); no
   interior, no mirrors / handles / lamps as geometry. D2 low = ~0.4 x the polys, ~0.5 x the verts; D1 = 0.1-0.3 x.
2. **Textures: reuse the high model's own page / CLUT indices** (D2 rule; D1's baked low textures cost page space and a baked side view per car).
   Each panel maps the *whole* texture rectangle onto its big quad (the car keeps its paint, windows, lamps, livery, damage-free).
3. **Silhouette first.** Same length / width as the high body (within 3-7 %), same roof, hood and boot lines; corners sit on real vertices of
   the high model (ours reuse them), panels may cut curves (up to ~40 units).
4. **Wheels** are drawn separately for high models but NOT in the far-car branch (C170), so a low model carries its own: D2 hangs flat dark
   boxes below the sills, reaching the tyre bottom (+43 on the body bbox). Ours: hexagon (side view) in flat black (colour 0,0,0), width = tyre
   (+-24 about the wheel centre from the COSR wheelDisp), top inside the arch, tread faces bottom + two slants.
5. **Budget** (PS1): <= 100 verts, <= 80 polys (D2: 52-91 / 66-126; D1 cop 32 / 43). Textured quad = 1 buffer entry, flat quad = 2, tri = 1 (C58).
6. **Winding / records** as the retail D1 low models (Miami cop m00 low): per-polygon normal block (cross(v1-v0,v2-v0) x 4096, d = n.v0),
   no point normals, types 21 / 20 (textured quad / tri), 0 (flat tri), tails 0x11 / 0x01 (x-facing +/-) and 0xB8 / 0xA8 (z-facing +/-).
7. **Check at the swap distance** (D1 far-car distance 10000 units, ~29 px long): high and low are indistinguishable; at 5000 still hard to tell
   (`C227_swap_distance_*.png`).

## Not copied on purpose
- D1's generic traffic low (one shape for every civilian car) is too crude for player-class cars; the D1 player lows that exist (LA / Interview m05, flat prism) are placeholders.
- Roof signs / small badge patches (< 1200 sq. units) are left out (taxi light stays only where it is part of a larger texture panel).
