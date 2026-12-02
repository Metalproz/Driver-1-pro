"""C741 (Infrastructure #278, user probe 67: 'empty blind spots where our water was added, mostly Havana / Chicago / Rio;
don't fill houses, remove water in houses'): converter rule set for our display water (723 tiles + FARWATER planes) in the
Driver 2 cities. All behind default-OFF switches (CHI_C741=1 master); with the master OFF every hook returns its input
unchanged (byte-identical levels). Level data only (cell objects) = PS1-native. sea_kinds, the road map, collision and
drowning are not changed (display only; C514's 'drawn water' coverage follows the drawn set as for C410).

Causes (offline sweep devtest/infra278/c741, probe-62 recipe levels = probe 67, Extra draw):
  HW  far planes stop short: far_water_blocks' reach is a 4-neighbour (Manhattan) dilation of C410_REACH 40 / FAR_REACH 24
      road cells = only ~0.7 x that diagonally, while the Extra-draw window is a 27 x 27 SQUARE of 3000 cells (most PVS
      masks = the whole window): open water up to ~37 road cells from land is in view with no plane. Also blocks where open
      water meets unoccupied void (map-edge 'void' beyond the city) need all 16 cells 'water' -> neither tile nor plane.
  HO  shore cells under Driver 2 quay / pier / promenade objects (void, not 'water': C410 skips occupied void) next to our
      water got no tile: a strip of reflected sky between the quay face and our water.
  HOUSE  our 3000 tile sits half a road cell off the road grid and covers 2 x 2 road cells: at quays / river banks it reaches
      into road cells under standing Driver 2 buildings that have no floor (no D2 surface, no flat floor object): our water
      shows inside the house (doors / windows / arcades). Driver 2 shows its reflection there.
  (Not fixable here: the band between the Extra-draw window edge (13 cells, ~40500) and the horizon over open sea (user
   snapshot 145503) = D1's reflection band (C559=2 reflected sky) - no cell beyond the window is ever drawn.)

Rules:
  CHI_C741_HOUSE (default 1): a grid tile whose road cells (convert's 2 x 2 convention) include a 'house' cell (no D2
      surface, under a standing building footprint (bottom >= -50, top >= 1000, not flat, radius >= 600), no flat floor object
      above the water, not on Driver 2's overhead-map water) is replaced by road-cell-aligned tiles (exact 2 x 2 road cells,
      CHI_C741 'exact' tiles) over its other no-surface cells, avoiding every house cell.
  CHI_C741_SHORE (default 1): exact tiles over 'HO' cells (no D2 surface, under a non-building Driver 2 object, within 2 road
      cells of display water / a tile, not a house, no flat object floor deeper than the water = dry moats / lower quays).
  CHI_C741_FILL (default 1): far planes by EUCLIDEAN distance from land (CHI_C741_REACH 40 road cells with Extra draw,
      CHI_C741_REACH_N 26 without; the original blocks always stay) incl. mixed blocks (every cell display water or
      unoccupied void, >= CHI_C741_MIX (8) display water); then exact tiles over display-water cells that neither a tile nor
      a plane covers (outside the outer region ring).
  CHI_C741_LAKE (default 0 = off, #278: untested in game; v2 Vegas xd_day was built with it on, gain 4): far planes also at any road-cell offset (packed, no overlap), CHI_C741_LAKE_M (2) road cells
      from land, overlapping allowed when a plane adds >= CHI_C741_LAKE_GAIN (8) uncovered cells: in game our TILES do not show in the mid tile band (Las Vegas lake / Havana harbour: near strip, grey band,
      then planes), the FARWATER planes (objects) do.
  CHI_C741_DRY (default 0; =1 all cities or a city list, recommended RIO): enclosed sea_kinds water areas that Driver 2's map paints as land (city blocks
      beside a river / map lines) lose their water. Offline: Chicago 6218 road cells, 4660 of them with no Driver 2 object at
      all -> they would show the reflection band instead (new blind spots).
  CHI_C741_PVSFREE (default 1): the added planes / tiles do not count in pvs.py's view-radius budget (as C410_PVSFREE).
Hooks: devtest/infra278/c741/HOOKS.txt (end of water_cells, after the tile loop in build_world, end of far_water_blocks,
the view-radius cost loop).
"""
from __future__ import annotations

import os
import struct

ON = os.environ.get("CHI_C741", "0") == "1"
_HMODE = os.environ.get("CHI_C741_HOUSE", "2")   # #283: default 2 (in-game sweep 4 cities VK); 1 = #278 v1 rule, 0 = off
HOUSE = ON and _HMODE in ("1", "2")
# #283 (Strategy review of sweep2: the v1 house rule cut holes at house poses in 3 cities): CHI_C741_HOUSE=2 = house cells
# from the building's real xz footprint (convex hull of its rotated vertices, cell centre >= CHI_C741_HOUSE_IN inside) instead
# of the rotated vertex box (a turned building's box reached over open water); a removed grid tile's every other cell is
# re-covered (v1: only no-surface cells -> D2 'land' cells without drawn objects became holes); house cells drop no far plane.
HULL = HOUSE and _HMODE == "2"
HOUSE_IN = int(os.environ.get("CHI_C741_HOUSE_IN", "0"))
# #283: CHI_C741_DRYGEOM=1 = CHI_C741_DRY only dries cells that hold Driver 2 geometry (centre inside the xz hull of an object
# with radius >= CHI_C741_BLD_R): an object-less dry cell keeps its water (v1: Rio Centro holes -> smear, nothing drawn there).
DRYGEOM = ON and os.environ.get("CHI_C741_DRYGEOM", "1") == "1"   # #283: default on (with CHI_C741=1); v1 levels = CHI_C741_HOUSE=1 CHI_C741_DRYGEOM=0
SHORE = ON and os.environ.get("CHI_C741_SHORE", "1") == "1"
FILL = ON and os.environ.get("CHI_C741_FILL", "1") == "1"
_DRY = os.environ.get("CHI_C741_DRY", "0")          # "1" = every city, or a city list (e.g. RIO)
DRY = ON and _DRY not in ("", "0")
PVSFREE = ON and os.environ.get("CHI_C741_PVSFREE", "1") == "1"
LAKE = ON and os.environ.get("CHI_C741_LAKE", "0") == "1"   # #278: default OFF until tested in game (v1 levels = without LAKE)
LAKE_M = float(os.environ.get("CHI_C741_LAKE_M", "2"))
LAKE_GAIN = int(os.environ.get("CHI_C741_LAKE_GAIN", "8"))
REACH_XD = int(os.environ.get("CHI_C741_REACH", "40"))
REACH_N = int(os.environ.get("CHI_C741_REACH_N", "26"))
MIX = int(os.environ.get("CHI_C741_MIX", "8"))
BLD_R = int(os.environ.get("CHI_C741_BLD_R", "600"))
HA_MAX = int(os.environ.get("CHI_C741_HA_MAX", "5000"))
HA_LAND = float(os.environ.get("CHI_C741_HA_LAND", "0.8"))
HA_BLD = float(os.environ.get("CHI_C741_HA_BLD", "0.3"))
HA_DRY = float(os.environ.get("CHI_C741_HA_DRY", "0.2"))
HA_OVW = float(os.environ.get("CHI_C741_HA_OVW", "0.5"))
_S = {}


def _ctx(cv, across, down):
    """Arrays [row, col] over the road-cell grid (row 0 = max z, as sea_kinds): kinds, display kinds, D2 surface, Driver 2
    object footprints (occ = 0.7 x radius as C410; bld = standing building vertex box; floor = flat object above the water;
    sunk = flat object floor deeper than the water), water heights. Cached per conversion."""
    if "ctx" in _S:
        return _S["ctx"]
    import math
    import numpy as np
    import d2cells
    ws = cv.ws
    rows = down // cv.REGION_CELLS * 60
    H, W = rows, across * 2
    hx, hz = across // 2 * cv.CELL, down // 2 * cv.CELL
    RU = cv.ROAD_UNIT
    kinds = cv.sea_kinds(across, down)
    dk = cv.c410_display_kinds(across, down) if cv.C410_VOIDWATER else kinds
    code = {"water": 1, "void": 2, "inside": 3}
    kind = np.zeros((H, W), np.int8); dkind = np.zeros((H, W), np.int8)
    for (c, r), v in kinds.items():
        if 0 <= c < W and 0 <= r < H:
            kind[r, c] = code[v]
    for (c, r), v in dk.items():
        if 0 <= c < W and 0 <= r < H:
            dkind[r, c] = code[v]
    grid = cv.road_levels(dict(across=across, down=down, rx_n=across // cv.REGION_CELLS, rz_n=down // cv.REGION_CELLS))
    land = np.zeros((H, W), bool)
    for (c, r), lv in grid.items():
        if 0 <= c < W and 0 <= r < H and any(t not in (6, 9) for _, t in lv):
            land[r, c] = True
    wh = cv.water_heights(across, down)
    wy = np.full((H, W), cv.WATER_Y, np.int32)
    for (c, r), y in wh.items():
        if 0 <= c < W and 0 <= r < H:
            wy[r, c] = y
    _, _, objects, _ = d2cells.extract(cv.D2_LEV)
    d2 = cv.Lev.parse(open(cv.D2_LEV, "rb").read())
    allm = {**cv.area_models(d2), **cv.inmem_models(d2)[0]}
    occ = np.zeros((H, W), bool); bld = np.zeros((H, W), bool); sunk = np.zeros((H, W), bool); floor = np.zeros((H, W), bool)
    hull = np.zeros((H, W), bool); geom = np.zeros((H, W), bool)     # #283: standing-building footprints / big-object footprints
    ext = {}
    for o in objects.values():
        m = allm.get(o.model)
        if m is None or m.shape_flags & 0x80:
            continue
        if o.model not in ext:
            src = allm.get(m.instance_number, m) if m.instance_number >= 0 and m.instance_number != o.model else m
            try:
                vs = [struct.unpack_from("<3h", src.data, src.vertices + 8 * k) for k in range(src.num_vertices)] if src.vertices > 0 else []
            except struct.error:
                vs = []
            ext[o.model] = vs or None
        vs = ext[o.model]
        if not vs:
            continue
        rad = max(max(abs(v[0]), abs(v[2])) for v in vs)
        top, bot = ws.s(-min(v[1] for v in vs) - o.y), ws.s(-max(v[1] for v in vs) - o.y)   # above the street, D1 units
        x, z = ws.to_d1(o.x, o.z)
        R = ws.s(rad) * 0.7
        c0, c1 = int((x - R + hx) // RU), int((x + R + hx) // RU)
        r0, r1 = int((hz - (z + R)) // RU), int((hz - (z - R)) // RU)
        occ[max(0, r0):max(0, r1 + 1), max(0, c0):max(0, c1 + 1)] = True
        flat = top - bot < 300
        standing = bot >= -50 and top >= 1000 and not flat and ws.s(rad) >= BLD_R
        if (HULL or DRYGEOM) and ws.s(rad) >= BLD_R:            # #283: real xz footprint (convex hull) -> cells inside it
            a = (o.yang & 63) * 2 * math.pi / 64; ca, sa = math.cos(a), math.sin(a)
            pts = sorted({(ws.s(v[0] * ca + v[2] * sa), ws.s(-v[0] * sa + v[2] * ca)) for v in vs})
            hp = _hull(pts)
            if len(hp) >= 3:
                hc0, hc1 = int((x + min(p[0] for p in hp) + hx) // RU), int((x + max(p[0] for p in hp) + hx) // RU) + 1
                hr0, hr1 = int((hz - (z + max(p[1] for p in hp))) // RU), int((hz - (z + min(p[1] for p in hp))) // RU) + 1
                cc, rr = np.meshgrid(np.arange(max(0, hc0), max(0, min(W, hc1 + 1))), np.arange(max(0, hr0), max(0, min(H, hr1 + 1))))
                if cc.size:
                    px = cc * RU - hx - x; pz = hz - rr * RU - z
                    ins = np.ones(cc.shape, bool)
                    for k in range(len(hp)):
                        (ax, az), (bx, bz) = hp[k], hp[(k + 1) % len(hp)]
                        L = math.hypot(bx - ax, bz - az) or 1.0
                        ins &= ((bx - ax) * (pz - az) - (bz - az) * (px - ax)) / L >= HOUSE_IN
                    geom[rr[ins], cc[ins]] = True
                    if standing:
                        hull[rr[ins], cc[ins]] = True
        if standing or flat:
            a = (o.yang & 63) * 2 * math.pi / 64; ca, sa = math.cos(a), math.sin(a)
            xs = [ws.s(v[0] * ca + v[2] * sa) for v in vs]; zs = [ws.s(-v[0] * sa + v[2] * ca) for v in vs]
            bc0, bc1 = int((x + min(xs) + hx + RU // 2) // RU), int((x + max(xs) + hx + RU // 2) // RU)
            br0, br1 = int((hz - (z + max(zs)) + RU // 2) // RU), int((hz - (z + min(zs)) + RU // 2) // RU)
            box = (slice(max(0, br0), max(0, br1 + 1)), slice(max(0, bc0), max(0, bc1 + 1)))
            if standing:
                bld[box] = True
            elif -top > wy[box].min() + 100:
                sunk[box] = True                                  # a dry floor deeper than our water (moats, lower quays)
            elif top <= 1500:
                floor[box] = True                                 # a floor above the water (no water seen there)
    ctx = dict(np=np, H=H, W=W, rows=rows, hx=hx, hz=hz, RU=RU, kinds=kinds, dk=dk, kind=kind, dkind=dkind, land=land, wh=wh,
               wy=wy, occ=occ, bld=bld, sunk=sunk, floor=floor, ws=ws, hull=hull, geom=geom)
    _S["ctx"] = ctx
    return ctx


def _hull(pts):
    """Convex hull (Andrew's monotone chain) of sorted unique (x, z) points, counter-clockwise (x right, z up)."""
    if len(pts) < 3:
        return list(pts)
    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, up = [], []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(up) >= 2 and cross(up[-2], up[-1], p) <= 0:
            up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]


def _ovw(cv, ctx, mask, r0=0, c0=0):
    """Driver 2 overhead-map water at the centre of every road cell in mask (no slack, as C556); mask = a window whose
    top-left road cell is (r0, c0)."""
    np = ctx["np"]
    from d2overlay import Overlay
    if "ov" not in _S:
        _S["ov"] = Overlay(cv.D2_LEV)
    ov, ws = _S["ov"], ctx["ws"]
    out = np.zeros(mask.shape, bool)
    for r, c in zip(*np.nonzero(mask)):
        out[r, c] = ov.at(*ws.to_d2(int(c + c0) * ctx["RU"] - ctx["hx"], ctx["hz"] - int(r + r0) * ctx["RU"])) in cv.MAP_WATER
    return out


def house_cells(cv, across, down):
    """CHI_C741_HOUSE: road cells inside / under a standing Driver 2 building with no floor (no D2 surface, no flat floor
    object above the water) and not on Driver 2's overhead-map water."""
    if "house" in _S:
        return _S["house"]
    ctx = _ctx(cv, across, down)
    np = ctx["np"]
    h = (ctx["hull"] if HULL else ctx["bld"]) & ~ctx["land"] & ~ctx["floor"]
    if h.any():
        h &= ~_ovw(cv, ctx, h)
    _S["house"] = h
    return h


def dry_cells(cv, across, down):
    """CHI_C741_DRY: road cells of enclosed 'water' areas that Driver 2's own map paints as land (city blocks)."""
    if "dry" in _S:
        return _S["dry"]
    ctx = _ctx(cv, across, down)
    np = ctx["np"]
    H, W = ctx["H"], ctx["W"]
    dry = np.zeros((H, W), bool)
    if not DRY or (_DRY != "1" and cv.CITY.name not in _DRY.upper().split(",")):
        _S["dry"] = dry
        return dry
    from scipy.ndimage import label, binary_dilation
    lab, n = label(ctx["kind"] == 1)
    size = np.bincount(lab.ravel())
    edge = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))) - {0}
    cand = [L for L in range(1, n + 1) if L not in edge and size[L] <= HA_MAX]
    rep = []
    for L in cand:
        rr, cc = np.nonzero(lab == L)
        r0, r1, c0, c1 = max(0, rr.min() - 3), min(H, rr.max() + 4), max(0, cc.min() - 3), min(W, cc.max() + 4)
        m = lab[r0:r1, c0:c1] == L
        ring = binary_dilation(m, iterations=2) & ~m
        nr = max(1, int(ring.sum()))
        if (ring & ctx["land"][r0:r1, c0:c1]).sum() / nr < HA_LAND or (ring & ctx["bld"][r0:r1, c0:c1]).sum() / nr < HA_BLD:
            continue
        ow = _ovw(cv, ctx, binary_dilation(m, iterations=1), r0, c0)
        share = (ow & m).sum() / m.sum()
        if share >= HA_OVW:
            continue
        d = m if share < HA_DRY else m & ~binary_dilation(ow, structure=np.ones((3, 3), bool))
        if DRYGEOM:
            d = d & ctx["geom"][r0:r1, c0:c1]                     # #283: object-less cells keep their water
        dry[r0:r1, c0:c1] |= d
        rep.append((int(m.sum()), round(float(share), 2), int(d.sum())))
    _S["dry"] = dry
    print("C741 dry: %d enclosed water areas checked, %d dry road cells in %d areas" % (len(cand), int(dry.sum()), len(rep)))
    return dry


def _conv(rows, cx, cz):
    """convert's road cells of a 3000 tile cell (water_cells' 2 x 2 convention = the cells whose centre the tile covers)."""
    return [(rows - 1 - (2 * cz + j), 2 * cx + i) for i in (0, 1) for j in (0, 1)]


def water_cells(cv, across, down, wc):
    """Hook at the end of convert.water_cells: wc = sorted [(cx, cz)] 3000 tile cells -> list without the tiles that
    reach into houses / dry blocks (their other cells get exact tiles in extra_tiles)."""
    if not ON or "no_water" in cv.EXPERIMENT:
        return wc
    ctx = _ctx(cv, across, down)
    np = ctx["np"]
    rows, H, W = ctx["rows"], ctx["H"], ctx["W"]
    bad = np.zeros((H, W), bool)
    if HOUSE:
        bad |= house_cells(cv, across, down)
    bad |= dry_cells(cv, across, down)
    dry = dry_cells(cv, across, down)
    orphan = None
    if dry.any():                    # land-gap fills (WATER_CLOSE) between dry blocks: no display water within 3 cells
        from scipy.ndimage import binary_dilation
        keep = (ctx["dkind"] == 1) & ~bad
        orphan = binary_dilation(dry, iterations=3) & ~binary_dilation(keep, iterations=3)
    out, gone = [], []
    for t in wc:
        cells = [(r, c) for r, c in _conv(rows, *t) if 0 <= r < H and 0 <= c < W]
        if t not in cv.BASIN_CELLS and (any(bad[rc] for rc in cells) or
                                        (orphan is not None and cells and all(orphan[rc] for rc in cells))):
            gone.append(t)
            continue
        out.append(t)
    _S["gone"] = gone
    _S["grid"] = list(out)
    print("C741 water tiles: %d grid tiles reach into houses%s (replaced by road-cell-aligned tiles)" % (
        len(gone), " / dry blocks" if DRY else ""))
    return out


def far_blocks(cv, across, down, fw):
    """Hook at the end of convert.far_water_blocks: fw = [(x, y, z)] -> corrected list (originals stay unless dry)."""
    if not ON or "no_water" in cv.EXPERIMENT:
        return fw
    ctx = _ctx(cv, across, down)
    np = ctx["np"]
    from scipy.ndimage import binary_dilation, distance_transform_edt
    H, W, RU = ctx["H"], ctx["W"], ctx["RU"]
    hx, hz = ctx["hx"], ctx["hz"]
    b = cv.FAR_SIZE // RU
    bad = dry_cells(cv, across, down) | (house_cells(cv, across, down) if HOUSE else np.zeros((H, W), bool))
    drop = dry_cells(cv, across, down) if HULL else bad          # #283: a house cell drops no existing far plane
    out, gone = [], 0
    for x, y, z in fw:
        r0 = (hz - (z + cv.FAR_SIZE // 2) + RU // 2) // RU
        c0 = (x - cv.FAR_SIZE // 2 + hx + RU // 2) // RU
        if drop[max(0, r0):r0 + b, max(0, c0):c0 + b].any():
            gone += 1
            continue
        out.append((x, y, z))
    added = []
    from scipy.ndimage import distance_transform_edt
    if FILL:
        land = ctx["land"]
        near_land = binary_dilation(land, iterations=cv.FAR_SHORE)
        dist = distance_transform_edt(~land)
        reach = REACH_XD if cv.pvs.XDRAW else REACH_N
        water = (ctx["dkind"] == 1) & ~bad
        void_ok = (ctx["kind"] == 2) & ~ctx["occ"] & ~bad
        have = {(x, z) for x, y, z in fw}
        for bz in range(0, H - b + 1, b):
            for bx in range(0, W - b + 1, b):
                x = bx * RU - hx + cv.FAR_SIZE // 2 - RU // 2
                z = hz - bz * RU - cv.FAR_SIZE // 2 + RU // 2
                if (x, z) in have:
                    continue
                sw = water[bz:bz + b, bx:bx + b]; sv = void_ok[bz:bz + b, bx:bx + b]
                if not (sw | sv).all() or sw.sum() < min(MIX, b * b) or near_land[bz:bz + b, bx:bx + b].any():
                    continue
                if dist[bz + b // 2, bx + b // 2] > reach:
                    continue
                if not (cv.inside_world(x - cv.FAR_SIZE // 2, z - cv.FAR_SIZE // 2, across, down)
                        and cv.inside_world(x + cv.FAR_SIZE // 2 - 1, z + cv.FAR_SIZE // 2 - 1, across, down)):
                    continue
                cells = [(bx + i, bz + j) for i in range(b) for j in range(b)]
                added.append((x, max(ctx["wh"].get(k, cv.WATER_Y) for k in cells), z))
        out += added
        _S.setdefault("far", set()).update((x, z) for x, y, z in added)
    if LAKE:
        # C741_LAKE (#278 in game: Las Vegas lake / Havana harbour): our water TILES do not show in the mid tile band (grey
        # C516 / reflection band between the near strip and the far planes), the planes (objects) do. Planes at any road-cell
        # offset (not only 4 x 4-aligned blocks), CHI_C741_LAKE_M (2) road cells from land instead of FAR_SHORE 4, greedy (a plane
        # may overlap others when it covers >= CHI_C741_LAKE_GAIN (8) still uncovered cells; same model / y), over display water (+ unoccupied void as FILL) within the reach.
        land = ctx["land"]
        dist = distance_transform_edt(~land)
        reach = REACH_XD if cv.pvs.XDRAW else REACH_N
        water = (ctx["dkind"] == 1) & ~bad
        okc = (water | ((ctx["kind"] == 2) & ~ctx["occ"] & ~bad)) & (dist > LAKE_M) & (dist <= reach + b)
        if cv.C476_RIOWATER:
            for c, r in cv.d2_sea_tile_cells(across, down):
                if 0 <= r < H and 0 <= c < W:
                    okc[r, c] = False
        taken = np.zeros((H, W), bool)
        for x, y, z in out:
            r0 = (hz - (z + cv.FAR_SIZE // 2) + RU // 2) // RU
            c0 = (x - cv.FAR_SIZE // 2 + hx + RU // 2) // RU
            taken[max(0, r0):r0 + b, max(0, c0):c0 + b] = True
        # a window is placeable when all its cells are ok and none is taken: 2-D sums over b x b windows
        def wsum(a):
            s = np.zeros((H + 1, W + 1), np.int32)
            s[1:, 1:] = a.astype(np.int32).cumsum(0).cumsum(1)
            return s[b:, b:] - s[:-b, b:] - s[b:, :-b] + s[:-b, :-b]       # [r0, c0] for windows r0..r0+b-1
        lake = []
        need = water & okc & ~taken
        for _ in range(8):                                   # a few greedy passes: largest free windows first
            place = (wsum(okc) == b * b) & (wsum(water) >= min(MIX, b * b))
            gain = wsum(need & ~taken)
            cand = np.argwhere(place & (gain >= LAKE_GAIN))
            if not len(cand):
                break
            cand = sorted(cand.tolist(), key=lambda rc: -gain[rc[0], rc[1]])
            n0 = len(lake)
            for r0, c0 in cand:
                if (need[r0:r0 + b, c0:c0 + b] & ~taken[r0:r0 + b, c0:c0 + b]).sum() < LAKE_GAIN:
                    continue
                x = c0 * RU - hx + cv.FAR_SIZE // 2 - RU // 2
                z = hz - r0 * RU - cv.FAR_SIZE // 2 + RU // 2
                if not (cv.inside_world(x - cv.FAR_SIZE // 2, z - cv.FAR_SIZE // 2, across, down)
                        and cv.inside_world(x + cv.FAR_SIZE // 2 - 1, z + cv.FAR_SIZE // 2 - 1, across, down)):
                    continue
                taken[r0:r0 + b, c0:c0 + b] = True
                cells = [(c0 + i, r0 + j) for i in range(b) for j in range(b)]
                lake.append((x, max(ctx["wh"].get(k, cv.WATER_Y) for k in cells), z))
            if len(lake) == n0:
                break
        out += lake
        _S.setdefault("far", set()).update((x, z) for x, y, z in lake)
        print("C741 lake planes: +%d (any road-cell offset, %g road cells from land)" % (len(lake), LAKE_M))
    print("C741 far planes: %d dropped (houses / dry blocks), %d added (Euclidean reach %d incl. mixed water / void blocks)" % (
        gone, len(added), REACH_XD if cv.pvs.XDRAW else REACH_N))
    return out


def extra_tiles(cv, across, down, wc):
    """Hook in build_world after the grid-tile loop: [(x, y, z)] road-cell-aligned water tiles (one 3060 tile = exactly 2 x 2
    road cells) for (1) the no-surface cells of grid tiles removed for houses, (2) shore cells under quay / pier objects,
    (3) display water no tile / plane covers. Never over a house / dry cell; wc = the grid tiles actually placed."""
    if not ON or "no_water" in cv.EXPERIMENT or cv.C499_NOWATER:
        return []
    ctx = _ctx(cv, across, down)
    np = ctx["np"]
    from scipy.ndimage import binary_dilation
    rows, H, W, RU, hx, hz = ctx["rows"], ctx["H"], ctx["W"], ctx["RU"], ctx["hx"], ctx["hz"]
    house = house_cells(cv, across, down) if HOUSE else np.zeros((H, W), bool)
    bad = house | dry_cells(cv, across, down)
    cov = np.zeros((H, W), bool)                       # cells whose centre a placed tile / plane covers
    for t in wc:
        for r, c in _conv(rows, *t):
            if 0 <= r < H and 0 <= c < W:
                cov[r, c] = True
    b = cv.FAR_SIZE // RU
    farcov = np.zeros((H, W), bool)
    if cv.FAR_WATER:
        for x, y, z in cv.far_water_blocks(across, down):
            if not (cv.inside_world(x - cv.FAR_SIZE // 2, z - cv.FAR_SIZE // 2, across, down)
                    and cv.inside_world(x + cv.FAR_SIZE // 2 - 1, z + cv.FAR_SIZE // 2 - 1, across, down)):
                continue
            r0 = (hz - (z + cv.FAR_SIZE // 2) + RU // 2) // RU
            c0 = (x - cv.FAR_SIZE // 2 + hx + RU // 2) // RU
            farcov[max(0, r0):r0 + b, max(0, c0):c0 + b] = True
    ds = np.zeros((H, W), bool)
    if cv.C476_RIOWATER:
        for c, r in cv.d2_sea_tile_cells(across, down):
            if 0 <= r < H and 0 <= c < W:
                ds[r, c] = True
    need = np.zeros((H, W), bool); why = {}
    nosurf = ~ctx["land"] & ~bad
    if HOUSE:
        for t in _S.get("gone", ()):
            for r, c in _conv(rows, *t):
                if 0 <= r < H and 0 <= c < W and (nosurf[r, c] or (HULL and not bad[r, c])):   # #283: every non-house cell
                    need[r, c] = True; why.setdefault((r, c), "house")
    if SHORE:
        keep = ((ctx["dkind"] == 1) & ~bad) | cov
        near = binary_dilation(keep, structure=np.ones((3, 3), bool), iterations=2)
        ho = nosurf & ctx["occ"] & ~ctx["bld"] & ~ctx["sunk"] & (ctx["kind"] != 1) & near
        for r, c in zip(*np.nonzero(ho & ~need)):
            need[r, c] = True; why.setdefault((int(r), int(c)), "shore")
    if FILL:
        from scipy.ndimage import distance_transform_edt
        inview = distance_transform_edt(~ctx["land"]) <= (REACH_XD if cv.pvs.XDRAW else REACH_N)
        hw = (ctx["dkind"] == 1) & ~bad & ~cov & ~farcov & ~ds & inview
        for r, c in zip(*np.nonzero(hw & ~need)):
            need[r, c] = True; why.setdefault((int(r), int(c)), "fill")
    need &= ~cov & ~farcov & ~ds
    out, placed = [], np.zeros((H, W), bool)
    stats = {"house": 0, "shore": 0, "fill": 0}
    skipped = 0
    for r, c in sorted(zip(*np.nonzero(need)), key=lambda rc: (int(rc[0]), int(rc[1]))):
        r, c = int(r), int(c)
        if placed[r, c]:
            continue
        best, ring = None, False
        for r0 in (r - 1, r):
            for c0 in (c - 1, c):
                if r0 < 0 or c0 < 0 or r0 + 2 > H or c0 + 2 > W or bad[r0:r0 + 2, c0:c0 + 2].any():
                    continue
                x, z = c0 * RU + RU // 2 - hx, hz - r0 * RU - RU // 2
                if not cv.inside_world(x, z, across, down):
                    ring = True
                    continue
                gain = int((need[r0:r0 + 2, c0:c0 + 2] & ~placed[r0:r0 + 2, c0:c0 + 2]).sum())
                if best is None or gain > best[0]:
                    best = (gain, r0, c0, x, z)
        if best is None:
            skipped += not ring
            continue
        _, r0, c0, x, z = best
        ys = [ctx["wh"][(cc, rr)] for rr in (r0, r0 + 1) for cc in (c0, c0 + 1) if (cc, rr) in ctx["wh"]]
        out.append((x, max(ys) if ys else cv.WATER_Y, z))
        placed[r0:r0 + 2, c0:c0 + 2] = True
        stats[why.get((r, c), "fill")] += 1
    _S["exact"] = {(x, z) for x, y, z in out}
    _S["exact_cells"] = {(int(cc), int(rr)) for rr, cc in zip(*np.nonzero(placed))}
    print("C741 exact tiles: %d (house replacements %d, shore %d, fill %d), %d cells left (no house-free tile fits; outer region ring not counted)" % (
        len(out), stats["house"], stats["shore"], stats["fill"], skipped))
    return out


def exact_cells() -> set:
    """Road cells (col, row) under the exact tiles (for build_world's _VIS['cells'], C514's drawn-water coverage)."""
    return set(_S.get("exact_cells", ()))


def free(cv, o) -> bool:
    """CHI_C741_PVSFREE: a tile / far plane that C741 added (not counted in the view-radius budget)."""
    if not PVSFREE:
        return False
    if o.model == cv._C410.get("fmodel"):
        return (o.x, o.z) in _S.get("far", ())
    if o.model == cv.WATER_MODEL:
        return (o.x, o.z) in _S.get("exact", ())
    return False


def blocked(cv, across, down, x, z) -> bool:
    """For QUAY_FILL (Chicago): True when a 3060 water tile at (x, z) would cover a house cell (road cells whose centre
    lies under it), so the quay filler skips it like a street cell."""
    if not HOUSE:
        return False
    ctx = _ctx(cv, across, down)
    h = house_cells(cv, across, down)
    RU, hx, hz = ctx["RU"], ctx["hx"], ctx["hz"]
    for c in range(-(-(x - 1500 + hx) // RU), (x + 1500 + hx - 1) // RU + 1):
        for r in range(-(-(hz - z - 1500 + 1) // RU), (hz - z + 1500) // RU + 1):
            if 0 <= r < ctx["H"] and 0 <= c < ctx["W"] and h[r, c] and abs(c * RU - hx - x) < 1500 and abs(hz - r * RU - z) <= 1500:
                return True
    return False
