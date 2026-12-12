"""C741 channel fill (Infrastructure #300, user probe 70 snapshot 20261203-224738-v73155: Chicago canal water with a large
see-through wedge + a gap along the far bank). Converter rule for our display water (WATER_MODEL tiles) in the Driver 2 cities.
Default OFF (CHI_C741_CHAN=1), independent of CHI_C741 (#278 / #283 v1 / v2, rejected for C765). Level data only (cell
objects) = PS1-native; road map, sea_kinds, collision, drowning and C514's drawn-water coverage are NOT changed (display only).

Cause (offline, devtest/infra300/tools/scan.py + in game): sea_kinds decides per connected no-surface area; the Chicago
river runs between big Driver 2 areas that have no surface and no objects at all ('inside'), so whole bank strips of the
river channel join those areas and stay 'inside'. C556 turns only the cells on Driver 2's overhead map's river into water
(its river line is narrower than the channel and a few pixels off), so the channel keeps strips with no tile: at the
snapshot the canal's east half (road cells c438-c443, rows 1016-1040) = Driver 1 draws nothing -> reflected sky band.
Driver 2 draws no water polygon there either (no SHAPE_FLAG_WATER 0x80 model; REDRIVER2 draw.c DrawMapPSX draws only
placed models, sky.c DrawSkyDome shows through, dr2roads.c sdGetCell answers no surface = sea): the whole channel looks the
same in Driver 2, so our water (C499: Chicago = Driver 1's blue water where Driver 2 shows its sea) belongs on the full width.

Rule: 'inside' road cells (no Driver 2 surface) that are not under a standing building's real footprint (hull), a building
vertex box, a flat floor object or a sunk floor (c741_water._ctx), reached from our drawn water within CHI_C741_CHAN_G
4-neighbour steps through such cells with no Driver 2 object over them (occ), plus one step onto object cells (quay walls:
closes the gap under the wall foot) -> road-cell-aligned 3060 tiles (exactly 2 x 2 road cells) whose 4 cells are all
no-surface, non-building, non-floor cells (never under paved Driver 2 surface: the C765 seam lines came from water under
paving). Also 'water' road cells no tile / plane covers within CHI_C741_CHAN_WATERK (12) road cells of the bank
(river cells between the grid tiles and the 4 x 4 far-plane blocks). CHI_C741_CHAN_OVW=K (default 0 = off): only cells within K road cells of Driver 2's overhead-map water.
"""
from __future__ import annotations

import os

ON = os.environ.get("CHI_C741_CHAN", "0") == "1"
G = int(os.environ.get("CHI_C741_CHAN_G", "8"))
OVW = int(os.environ.get("CHI_C741_CHAN_OVW", "0"))
WALL = os.environ.get("CHI_C741_CHAN_WALL", "1") == "1"
CITIES = os.environ.get("CHI_C741_CHAN_CITIES", "CHICAGO").upper().split(",")
WATERK = int(os.environ.get("CHI_C741_CHAN_WATERK", "12"))
PVSFREE = os.environ.get("CHI_C741_CHAN_PVSFREE", "1") == "1"
# C741 sink (Infrastructure #319, user 04.12.: 'the filled canal cells sink cars like the river, as in Driver 2'): CHI_C741_SINK=1
# (default OFF, needs CHI_C741_CHAN=1) writes the road-map word of every 'inside' road cell under a channel tile as our water
# (WATER_MODEL, the tile's surface height) = the same word the river cells carry. The runtime then treats it like the river:
# C253 (car: no Driver 2 plane + water word = deep -> Driver 1's sea ground + drowning) and C770 (Tanner: no plane on a water
# cell = deep). Where Driver 2 has any plane at the point (quay paving, bridge decks, floors) the plane still wins at runtime;
# the cells themselves are no-surface, non-building, non-floor cells by the CHAN rule. Only cells whose final road-map choice is
# still the plain 'inside' ground (0, 0) are changed. Level data only (road map) = PS1-native.
SINK = os.environ.get("CHI_C741_SINK", "0") == "1"
_S = {}


def _ctx(cv, across, down):
    """c741_water's context with the building hulls computed (read only; not left in c741_water's cache)."""
    if "ctx" in _S:
        return _S["ctx"]
    import c741_water as W
    had = W._S.pop("ctx", None)
    hull0 = W.HULL
    W.HULL = True
    try:
        ctx = W._ctx(cv, across, down)
    finally:
        W.HULL = hull0
        W._S.pop("ctx", None)
        if had is not None:
            W._S["ctx"] = had
    _S["ctx"] = ctx
    return ctx


def tiles(cv, across, down, wc, extra=()):
    """Hook in build_world after the C741 exact tiles: [(x, y, z)] road-cell-aligned water tiles for the channel cells.
    wc = the grid tiles placed (3000 cells), extra = tiles already added at road-cell offsets [(x, y, z)]."""
    if not ON or "no_water" in cv.EXPERIMENT or cv.C499_NOWATER or cv.CITY.name not in CITIES:
        return []
    ctx = _ctx(cv, across, down)
    np = ctx["np"]
    from scipy.ndimage import binary_dilation
    rows, H, W, RU, hx, hz = ctx["rows"], ctx["H"], ctx["W"], ctx["RU"], ctx["hx"], ctx["hz"]
    cov = np.zeros((H, W), bool)                         # road cells our water already covers (centre under a tile / plane)
    for cx, cz in wc:
        for i in (0, 1):
            for j in (0, 1):
                r, c = rows - 1 - (2 * cz + j), 2 * cx + i
                if 0 <= r < H and 0 <= c < W:
                    cov[r, c] = True
    for x, y, z in extra:
        c0, r0 = (x - RU // 2 + hx) // RU, (hz - z - RU // 2) // RU
        cov[max(0, r0):r0 + 2, max(0, c0):c0 + 2] = True
    b = cv.FAR_SIZE // RU
    if cv.FAR_WATER:
        for x, y, z in cv.far_water_blocks(across, down):
            if not (cv.inside_world(x - cv.FAR_SIZE // 2, z - cv.FAR_SIZE // 2, across, down)
                    and cv.inside_world(x + cv.FAR_SIZE // 2 - 1, z + cv.FAR_SIZE // 2 - 1, across, down)):
                continue
            r0 = (hz - (z + cv.FAR_SIZE // 2) + RU // 2) // RU
            c0 = (x - cv.FAR_SIZE // 2 + hx + RU // 2) // RU
            cov[max(0, r0):r0 + b, max(0, c0):c0 + b] = True
    block = ctx["hull"] | ctx["bld"] | ctx["floor"] | ctx["sunk"]
    free = ~ctx["land"] & ~block & (ctx["kind"] == 3)
    if WATERK > 0:                                       # 'water' road cells no tile / plane covers (between the grid tiles,
        from scipy.ndimage import distance_transform_edt  # which stop WATER_NEAR cells from surface land, and the 4 x 4
        shore = distance_transform_edt(ctx["kind"] == 1) <= WATERK   # far-plane blocks) within WATERK of the bank
        free |= ~ctx["land"] & ~block & (ctx["kind"] == 1) & shore
    if OVW > 0:
        import c741_water as Wm
        near = binary_dilation(cov, iterations=OVW + G + 2)
        ow = np.zeros((H, W), bool)
        rr, cc = np.nonzero(near & free)
        if len(rr):
            r0, c0 = int(rr.min()), int(cc.min())
            sub = np.zeros((int(rr.max()) - r0 + 1, int(cc.max()) - c0 + 1), bool)
            sub[rr - r0, cc - c0] = True
            ow[r0:r0 + sub.shape[0], c0:c0 + sub.shape[1]] = Wm._ovw(cv, ctx, sub, r0, c0)
        free &= binary_dilation(ow, iterations=OVW)
    walk = free & ~ctx["occ"]
    need = np.zeros((H, W), bool); front = cov.copy()
    nb4 = lambda f: (np.pad(f[1:], ((0, 1), (0, 0))) | np.pad(f[:-1], ((1, 0), (0, 0)))
                     | np.pad(f[:, 1:], ((0, 0), (0, 1))) | np.pad(f[:, :-1], ((0, 0), (1, 0))))
    for _ in range(G):
        front = nb4(front) & walk & ~cov & ~need
        if not front.any():
            break
        need |= front
    if WALL:
        need |= nb4(need | cov) & free & ctx["occ"] & ~cov
    allowed = cov | free                                 # a tile's 4 cells: drawn water or free no-surface cells only
    out, placed = [], np.zeros((H, W), bool)
    left = 0
    for r, c in sorted(zip(*np.nonzero(need)), key=lambda rc: (int(rc[0]), int(rc[1]))):
        r, c = int(r), int(c)
        if placed[r, c]:
            continue
        best = None
        for r0 in (r - 1, r):
            for c0 in (c - 1, c):
                if r0 < 0 or c0 < 0 or r0 + 2 > H or c0 + 2 > W or not allowed[r0:r0 + 2, c0:c0 + 2].all():
                    continue
                x, z = c0 * RU + RU // 2 - hx, hz - r0 * RU - RU // 2
                if not cv.inside_world(x, z, across, down):
                    continue
                gain = int((need[r0:r0 + 2, c0:c0 + 2] & ~placed[r0:r0 + 2, c0:c0 + 2]).sum())
                if best is None or gain > best[0]:
                    best = (gain, r0, c0, x, z)
        if best is None:
            left += 1
            continue
        _, r0, c0, x, z = best
        ys = [ctx["wh"][(cc, rr)] for rr in range(r0 - 2, r0 + 4) for cc in range(c0 - 2, c0 + 4) if (cc, rr) in ctx["wh"]]
        out.append((x, max(ys) if ys else cv.WATER_Y, z))
        placed[r0:r0 + 2, c0:c0 + 2] = True
        for rr in (r0, r0 + 1):                          # C741_SINK: the tile's 'inside' cells (not the drawn water already there)
            for cc in (c0, c0 + 1):
                if ctx["kind"][rr, cc] == 3 and not cov[rr, cc]:
                    _S.setdefault("sink", {})[(cc, rr)] = out[-1][1]
    _S["tiles"] = {(x, z) for x, y, z in out}
    _S["need"] = need; _S["placed"] = placed; _S["cov"] = cov
    print("C741_CHAN: %d channel road cells (G %d, OVW %d, wall %d) -> %d tiles, %d cells left (no 2 x 2 window of free cells)"
          % (int(need.sum()), G, OVW, int(WALL), len(out), left))
    return out


def free(cv, o) -> bool:
    """CHI_C741_CHAN_PVSFREE: a channel tile does not count in the view-radius budget (as C410_PVSFREE / C741_PVSFREE)."""
    return ON and PVSFREE and o.model == cv.WATER_MODEL and (o.x, o.z) in _S.get("tiles", ())


def sink(cv, choice, wheights) -> int:
    """Hook in road_values before the road-map words are written (CHI_C741_SINK=1): the channel tiles' 'inside' cells whose
    choice is still the plain building-block ground (0, 0) become water at the tile's height. Returns the number changed."""
    if not (ON and SINK):
        return 0
    cells = _S.get("sink", {})
    n = kept = 0
    for k, y in sorted(cells.items()):
        if choice.get(k) != (0, 0):
            kept += 1
            continue
        choice[k] = (y, 9)
        wheights[k] = y
        n += 1
    occ = 0
    if "ctx" in _S:
        o = _S["ctx"]["occ"]
        occ = sum(1 for (c, r) in cells if choice.get((c, r), (0, 0))[1] == 9 and o[r, c])
    print("C741_SINK: %d channel cells -> road-map water (%d under a Driver 2 object = quay wall foot), %d kept (choice not plain"
          " ground)" % (n, occ, kept))
    return n
