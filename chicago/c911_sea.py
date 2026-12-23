"""c911_sea.py - C911 (Infrastructure #415, 23.12., user probe 83: with Extra draw the water must reach as far as the view, the
sky stays untouched): the map of open water for the plugin's far water sheet (CHI_C911=1).

From the finished level alone (the player's own conversion, nothing shipped): a 1500-unit grid of
  wet  = cells our water tiles / FARWATER planes cover,
  land = cells with any other object,
  sea  = wet + the empty outside of the map (joined to the map edge) that lies nearer to FARWATER (open lake /
         sea) than to land. Empty blocks inside the city stay dry.
The sea is covered by rectangles, biggest first (3000 grid), then the shores and rivers (1500 grid); each is stretched over its
neighbours so no crack opens between two; the ones on the outer edge run to the horizon (8,000,000 units).
Las Vegas and the multiplayer cut-outs (little open water): only the wet cells, nothing outside. A level without FARWATER planes gets
no file. Asset assets/<city>/c911_sea.bin: "C911", i32 height (y down), u32 n, i32 model index of the water tile, i32 x / z
phase of its 3000 grid (0 / 1500), n x i32 {x0, z0, x1, z1}.

    python c911_sea.py LEVEL.lev OUT.bin [--png MAP.png]
"""
from __future__ import annotations

import os
import struct
import sys
from collections import Counter

R = 1500
PAD = 40                     # road cells of empty outside around the map
FAR = 8_000_000
MAXN, MAXALL = 200, 2048     # rectangles of the first pass / of both (the plugin's table)


def _grids(path):
    import numpy as np
    import d1cells
    lev, hdr, sp, st, regs = d1cells.extract(path)
    names = None
    for L in lev.loadtime.lumps:
        if b"\0FARWATER\0" in L.data:
            names = L.data.split(b"\0")
    if names is None:
        return None
    far = names.index(b"FARWATER")
    ob, _, _ = d1cells.unique_objects(hdr, sp, st, regs)
    ys = Counter(o.y for o in ob.values() if o.model == far)
    if not ys:
        return None
    y = ys.most_common(1)[0][0]
    n_all = Counter(o.model for o in ob.values())
    n_y = Counter(o.model for o in ob.values() if o.y == y)
    tile = next((m for m, n in n_y.most_common() if m != far and n >= 0.9 * n_all[m] and n > 100), None)
    ph = Counter((round((o.x - 1500) / R) * R % 3000, round((o.z - 1500) / R) * R % 3000) for o in ob.values() if o.model == (far if tile is None else tile) and o.y == y)
    A, D = hdr.cells_across, hdr.cells_down
    hx, hz = A // 2 * 3000, D // 2 * 3000
    wet = np.zeros((2 * D, 2 * A), np.uint8)
    land = np.zeros((2 * D, 2 * A), bool)
    for o in ob.values():
        if o.model in (tile, far):
            if o.y != y:
                continue
            r, bit = (1500, 1) if o.model == tile else (3000, 2)
            x0, z0, n = round((o.x - r + hx) / R), round((o.z - r + hz) / R), 2 * r // R
            wet[max(z0, 0):z0 + n, max(x0, 0):x0 + n] |= bit
        else:
            x, z = (o.x + hx) // R, (o.z + hz) // R
            if 0 <= x < 2 * A and 0 <= z < 2 * D:
                land[z, x] = True
    return dict(wet=np.pad(wet, PAD), land=np.pad(land, PAD), x0=-hx - PAD * R, z0=-hz - PAD * R, y=y, tile=tile, far=far, ph=ph.most_common(1)[0][0])


def sea_map(g):
    import numpy as np
    from scipy.ndimage import binary_dilation, distance_transform_edt, label
    wet, land = g["wet"] > 0, g["land"]
    # a street's cells lie close together: closing the 1-cell gaps keeps the empty city blocks 'inside'
    solid = binary_dilation(land, np.ones((3, 3), bool)) & ~wet | land
    lab, _ = label(~solid & ~wet)
    edge = np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))
    outer = np.isin(lab, edge[edge > 0])
    big, n = label(solid)                          # lone objects out in the water are no land for the outside's split
    size = np.bincount(big.ravel())
    main = solid & (size[big] >= 200)
    open_ = (g["wet"] & 2) > 0
    lo, n = label(open_)
    sz = np.bincount(lo.ravel()); sz[0] = 0
    open_ &= sz[lo] >= 400                         # real open water (400 road cells), no river patch
    if open_.sum() < 20000:                        # no city by the sea (Las Vegas, the multiplayer cut-outs): only the water that is there
        return wet
    dw, dl = distance_transform_edt(~open_), distance_transform_edt(~main)
    return wet | (outer & ~land & (dw <= dl))      # (a wet cell with an object: the level has its water there already)


def _largest(m):
    """largest all-True rectangle (r0, c0, r1, c1), r1 / c1 exclusive"""
    import numpy as np
    h = np.zeros(m.shape[1] + 1, int)
    best = (0, None)
    for r in range(m.shape[0]):
        h[:-1] = np.where(m[r], h[:-1] + 1, 0)
        if not m[r].any():
            continue
        st = []
        hh = h.tolist()
        for c, v in enumerate(hh):
            s = c
            while st and st[-1][1] >= v:
                s, w = st.pop()
                if w * (c - s) > best[0]:
                    best = (w * (c - s), (r - w + 1, s, r + 1, c))
            if v:
                st.append((s, v))
    return best


def rects(sea):
    import numpy as np
    H, W = sea.shape[0] // 2, sea.shape[1] // 2
    s = sea[:2 * H, :2 * W].reshape(H, 2, W, 2).all(axis=(1, 3))   # 3000 cells wholly sea
    left = s.copy()
    out = []
    while len(out) < MAXN:
        a, q = _largest(left)
        if a < 6 or min(q[2] - q[0], q[3] - q[1]) < 2:
            break
        r0, c0, r1, c1 = q
        while r0 > 0 and s[r0 - 1, c0:c1].all(): r0 -= 1
        while r1 < H and s[r1, c0:c1].all(): r1 += 1
        while c0 > 0 and s[r0:r1, c0 - 1].all(): c0 -= 1
        while c1 < W and s[r0:r1, c1].all(): c1 += 1
        out.append((r0, c0, r1, c1))
        left[r0:r1, c0:c1] = False
    out = [(2 * r0, 2 * c0, 2 * r1, 2 * c1) for r0, c0, r1, c1 in out]
    # second pass on the 1500 grid: what the big ones leave along the shores, rivers and canals (runs grown to maximal rectangles)
    left = sea.copy()
    for r0, c0, r1, c1 in out:
        left[r0:r1, c0:c1] = False
    H, W = sea.shape
    small = []
    for r0 in range(H):
        for c0 in np.nonzero(left[r0])[0].tolist():
            if not left[r0, c0]:
                continue
            c1 = c0 + 1
            while c1 < W and left[r0, c1]: c1 += 1
            r1, a, b, q = r0 + 1, c0, c1, r0
            while r1 < H and sea[r1, a:b].all(): r1 += 1
            while q > 0 and sea[q - 1, a:b].all(): q -= 1
            while a > 0 and sea[q:r1, a - 1].all(): a -= 1
            while b < W and sea[q:r1, b].all(): b += 1
            small.append((int(left[q:r1, a:b].sum()), (q, a, r1, b)))
            left[q:r1, a:b] = False
    small.sort(reverse=True)
    out += [q for n, q in small[:MAXALL - len(out)]]
    left = sea.copy()
    for r0, c0, r1, c1 in out:
        left[r0:r1, c0:c1] = False
    return sea, left, out


def build(path, out=None, png=None, log=print):
    here = os.path.dirname(os.path.abspath(__file__))
    if here not in sys.path:
        sys.path.insert(0, here)
    g = _grids(path)
    if g is None:
        log("C911: no far water planes in %s: no sheet" % os.path.basename(path))
        return None
    sea = sea_map(g)
    s, left, rc = rects(sea)
    H, W = s.shape
    rec = []
    for r0, c0, r1, c1 in rc:
        rec.append((-FAR if c0 == 0 else g["x0"] + c0 * R, -FAR if r0 == 0 else g["z0"] + r0 * R,
                    FAR if c1 == W else g["x0"] + c1 * R, FAR if r1 == H else g["z0"] + r1 * R))
    blob = b"C911" + struct.pack("<iIiii", g["y"], len(rec), g["far"] if g["tile"] is None else g["tile"], *g["ph"]) + b"".join(struct.pack("<4i", *q) for q in rec)
    if out:
        open(out, "wb").write(blob)
    log("C911: water %d / far %d at %d, %d of %d sea cells covered by %d rectangles (%d bytes)" % (
        g["tile"] or -1, g["far"], g["y"], int(s.sum() - left.sum()), int(s.sum()), len(rec), len(blob)))
    if png:
        import numpy as np
        from PIL import Image
        im = np.zeros(sea.shape + (3,), np.uint8) + 25
        im[g["land"]] = (150, 150, 110)
        im[sea] = (200, 60, 60)
        cov = np.zeros(s.shape, bool)
        for r0, c0, r1, c1 in rc:
            cov[r0:r1, c0:c1] = True
        im[cov] = (40, 90, 200)
        im[sea & ~cov] = (255, 160, 0)
        Image.fromarray(im[::-1]).save(png)
    return blob


if __name__ == "__main__":
    a = sys.argv[1:]
    build(a[0], a[1] if len(a) > 1 else None, a[a.index("--png") + 1] if "--png" in a else None)
