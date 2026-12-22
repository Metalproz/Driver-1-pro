"""c883_cards.py - C883 (Infrastructure #372, 15.12.): Newtown + Desert start-point map cards drawn from the level's own
geometry (build_package CHI_C873_PKG=1 with CHI_C883=1; default OFF = C873's Newtown card, no Desert card).

User 15.12. (probe 80): 'lets rework the map preview for newtown, it doesnt look like it matches the driveable lanes ... lets
give it a better view. lets also add one for desert.' C873's Newtown card came from the road-map cells (1500 units): its
non-AI road cells (0x8000) are only the edge strips of the roads, so most roads showed as pairs of thin lines. These cards
are a top view of the drawn world instead:

- Every cell object (d1cells.unique_objects) of CREDITS.LEV / TRAIN.LEV, its model's near-horizontal polygons (|n.y| >= 0.5;
  an instance = its source's vertices + its own polygons) rotated by yang (64 steps), textured from the level's texture
  pages (texpages.read_pages, per texel through the detail's CLUT, colour 0 = see-through); the highest surface wins,
  except surfaces more than GAP above the lowest one at that point (bridge trusses, signs) and ground tiles (shape flag
  0x400) lose ties against decals at the same height (Desert dirt tracks).
- Each sample is classed (road = dark asphalt, water = blue below the road level, raised = walls / rocks / roofs well above
  the road level, sand / track = warm ground, pavement = the rest), the classes go to card pixels by majority (2 x 2
  samples), and roads get Driver 1's red kerb line (as the D1 pause maps).
- View (user: 'a better view'): both towns are long north-south, so the card is turned 90 degrees clockwise (north to the
  right, the long bridge / runway runs across the wide 252 x 90 window) at a scale that fits the drivable area.
Output = c873_cards' card dict (w, h, px, clut, aff, defaults, empty); file format unchanged (v2).
"""
from __future__ import annotations

import math
import os
import struct
import tempfile

import numpy as np

ROAD_MAX = 72         # a polygon whose texels average darker than this (max channel) is road
GAP = 6000            # a surface more than this above the lowest one at the same point = overhead
ROAD, KERB, VOID, WATER, PAVE, RAISED, SAND, TRACK = range(8)


def bgr555(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


# class -> colour (Driver 1 pause-map colours: white road, red kerb, park green, sea blue, pink block, mauve)
PAL = {"newtown": [(255, 255, 255), (222, 41, 90), (197, 230, 164), (164, 230, 255), (246, 205, 213), (164, 139, 180),
                   (246, 255, 222), (246, 255, 222)],
       "desert": [(255, 255, 255), (222, 41, 90), (115, 66, 33), (164, 230, 255), (246, 205, 213), (189, 123, 82),
                  (246, 226, 180), (205, 164, 115)]}
# key: (level, map units per card pixel, Free Ride default start (x, z, rot), Survival default) - the defaults as C873 / C181
VIEW = {"newtown": ("CREDITS", 700, (18000, 7500, 0), (18000, 7500, 0)),
        "desert": ("TRAIN", 850, (25227, 29933, 0), (25227, 29933, 0))}   # Desert: s_level_start[6] (driver_chicago.c)


def _c555(v):
    return ((v & 31) << 3, ((v >> 5) & 31) << 3, ((v >> 10) & 31) << 3)


def topdown(level, U):
    """(rgb uint8 HxWx3, hgt float HxW (world y, y down, +inf = nothing), x0, z1): pixel (i, j) = world x0 + (j + .5) U,
    z1 - (i + .5) U (north up, x east)"""
    from c227_lows import d1_level
    from models import inmem_models, area_models, POLY_SIZES
    from texpages import read_pages
    import d1cells
    raw = d1_level(level)
    fd, p = tempfile.mkstemp(suffix=".lev")
    with os.fdopen(fd, "wb") as f:
        f.write(raw)
    try:
        lev, hdr, sp, strad, regs = d1cells.extract(p)
    finally:
        os.remove(p)
    objs, _refs, _fl = d1cells.unique_objects(hdr, sp, strad, regs)
    mem, _n = inmem_models(lev)
    allm = {**area_models(lev), **mem}
    ti, pages = read_pages(lev)
    lut_cache = {}

    def tex(pg, k):
        if (pg, k) not in lut_cache:
            img = None
            try:
                P = pages[pg]
                cl = struct.unpack("<16H", P.cluts[k][:32])
                lut = np.array([_c555(v) + (0 if v == 0 else 255,) for v in cl], np.uint8)
                t = np.frombuffer(bytes(P.texels), np.uint8).reshape(256, 128)
                idx = np.empty((256, 256), np.uint8)
                idx[:, 0::2] = t & 15
                idx[:, 1::2] = t >> 4
                img = lut[idx]
            except (KeyError, IndexError, struct.error, ValueError):
                img = None
            lut_cache[(pg, k)] = img
        return lut_cache[(pg, k)]

    QUAD = {1, 5, 7, 9, 11, 17, 19, 21, 23}
    TRI4 = {4, 10, 20, 22}
    TRI1 = {0, 8, 16, 18}
    TEX = {4, 5, 6, 7, 10, 11, 20, 21, 22, 23}
    pc = {}

    def polys(mid):
        if mid in pc:
            return pc[mid]
        out = []
        m = allm.get(mid)
        if m is not None and not (m.shape_flags & 0x4000):          # sprites (trees) have no floor
            src = allm.get(m.instance_number, m) if (m.instance_number >= 0 and m.instance_number != m.index) else m
            try:
                vs = [struct.unpack_from("<3h", src.data, src.vertices + 8 * i) for i in range(src.num_vertices)]
            except struct.error:
                vs = []
            pm = m if m.num_polys else src
            q = pm.poly_block
            for _ in range(pm.num_polys if vs else 0):
                if q >= len(pm.data):
                    break
                t = pm.data[q] & 31
                size = POLY_SIZES.get(t)
                if not size:
                    break
                rec = pm.data[q:q + size]
                q += size
                if t in QUAD:
                    idx = list(rec[4:8])
                elif t in TRI4:
                    idx = list(rec[4:7])
                elif t in TRI1:
                    idx = list(rec[1:4])
                else:
                    continue
                if len(idx) == 4 and idx[2] == idx[3]:
                    idx = idx[:3]
                if any(i >= len(vs) for i in idx):
                    continue
                P = [vs[i] for i in idx]
                ax, ay, az = (P[1][k] - P[0][k] for k in range(3))
                bx, by, bz = (P[2][k] - P[0][k] for k in range(3))
                nx, ny, nz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
                nn = math.sqrt(nx * nx + ny * ny + nz * nz)
                if nn == 0 or abs(ny) / nn < 0.5:
                    continue
                tx = (rec[1], rec[2], [(rec[8 + 2 * j], rec[9 + 2 * j]) for j in range(len(idx))]) \
                    if t in TEX and size >= 16 else None
                col = (rec[-4], rec[-3], rec[-2]) if size >= 12 else (128, 128, 128)
                out.append((P, col, tx))
        pc[mid] = out
        return out

    inst = []
    for o in objs.values():
        a = o.yang * 2 * math.pi / 64
        c, s = math.cos(a), math.sin(a)
        m = allm.get(o.model)
        bias = 3 if (m is not None and m.shape_flags & 0x400) else 0
        for P, col, tx in polys(o.model):
            inst.append(([(o.x + v[0] * c + v[2] * s, o.y + v[1] + bias, o.z - v[0] * s + v[2] * c) for v in P], col, tx))
    if not inst:
        raise ValueError("%s: no floor polygons" % level)
    x0 = min(v[0] for W, _c, _t in inst for v in W)
    x1 = max(v[0] for W, _c, _t in inst for v in W)
    z0 = min(v[2] for W, _c, _t in inst for v in W)
    z1 = max(v[2] for W, _c, _t in inst for v in W)
    Wd, Hd = int((x1 - x0) / U) + 2, int((z1 - z0) / U) + 2
    rgb = np.zeros((Hd, Wd, 3), np.uint8)
    pr = np.zeros((Hd, Wd), bool)                       # the polygon drawn there is asphalt (its mean colour is dark)
    hg = np.full((Hd, Wd), np.inf)
    low = np.full((Hd, Wd), -np.inf)
    for ps in (0, 1):
        for W, col, tx in inst:
            px = [((v[0] - x0) / U, (z1 - v[2]) / U, v[1]) for v in W]
            for t3 in ((0, 1, 2),) + (((0, 2, 3),) if len(px) == 4 else ()):
                (ax, ay, ah), (bx, by, bh), (cx, cy, ch) = (px[i] for i in t3)
                lx, hx = int(max(0, math.floor(min(ax, bx, cx)))), int(min(Wd - 1, math.ceil(max(ax, bx, cx))))
                ly, hy = int(max(0, math.floor(min(ay, by, cy)))), int(min(Hd - 1, math.ceil(max(ay, by, cy))))
                if hx < lx or hy < ly:
                    continue
                d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
                if abs(d) < 1e-9:
                    continue
                gx, gy = np.meshgrid(np.arange(lx, hx + 1) + 0.5, np.arange(ly, hy + 1) + 0.5)
                l1 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / d
                l2 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / d
                l3 = 1 - l1 - l2
                inside = (l1 >= -0.01) & (l2 >= -0.01) & (l3 >= -0.01)
                if not inside.any():
                    continue
                h = l1 * ah + l2 * bh + l3 * ch
                if ps == 0:
                    sub = low[ly:hy + 1, lx:hx + 1]
                    w = inside & (h > sub)
                    sub[w] = h[w]
                    continue
                sub = hg[ly:hy + 1, lx:hx + 1]
                w = inside & (h < sub) & (h >= low[ly:hy + 1, lx:hx + 1] - GAP)
                img = tex(tx[0], tx[1]) if tx else None
                dst = rgb[ly:hy + 1, lx:hx + 1]
                if img is None:
                    sub[w] = h[w]
                    dst[w] = col
                    pr[ly:hy + 1, lx:hx + 1][w] = max(col) < ROAD_MAX
                    continue
                (ua, va), (ub, vb), (uc, vc) = (tx[2][i] for i in t3)
                uu = np.clip((l1 * ua + l2 * ub + l3 * uc).astype(int), 0, 255)
                vv = np.clip((l1 * va + l2 * vb + l3 * vc).astype(int), 0, 255)
                tc = img[vv, uu]
                ok = w & (tc[..., 3] > 0)
                sub[ok] = h[ok]
                dst[ok] = tc[..., :3][ok]
                if ok.any():
                    pr[ly:hy + 1, lx:hx + 1][ok] = tc[..., :3][ok].mean(0).max() < ROAD_MAX
    return rgb, hg, pr, x0, z1


def classify(rgb, hg, pr):
    """class per sample (ROAD / WATER / RAISED / SAND / TRACK / PAVE / VOID); road = the polygon's mean colour is dark
    (whole asphalt polygons: lane markings and dark texels in rocks do not decide)"""
    r, g, b = (rgb[..., k].astype(int) for k in range(3))
    hit = np.isfinite(hg)
    road = hit & pr
    ground = float(np.median(hg[road])) if road.any() else float(np.median(hg[hit]))
    cls = np.full(hg.shape, VOID, np.uint8)
    cls[hit] = PAVE
    warm = hit & (r > b + 40)
    cls[warm] = SAND
    cls[warm & (r + g + b < 360)] = TRACK
    cls[hit & (b > r + 12) & (hg > ground + 1500)] = WATER
    cls[hit & (hg < ground - 600) & ~road] = RAISED
    cls[road] = ROAD
    return cls


def _nroad(road):
    n = np.zeros(road.shape, np.int8)
    n[1:, :] += road[:-1, :]
    n[:-1, :] += road[1:, :]
    n[:, 1:] += road[:, :-1]
    n[:, :-1] += road[:, 1:]
    return n


def _clean(px):
    """road specks (a road pixel with at most one road neighbour) go, holes in a road (3-4 road neighbours) close"""
    for _ in range(2):
        road = px == ROAD
        n = _nroad(road)
        speck = road & (n <= 1)
        if speck.any():
            pad = np.pad(px, 1, mode="edge")
            nb = np.stack([pad[:-2, 1:-1], pad[2:, 1:-1], pad[1:-1, :-2], pad[1:-1, 2:]], 2)
            nb = np.where(nb == ROAD, 255, nb)
            fill = np.array([np.bincount(v[v != 255], minlength=8).argmax() if (v != 255).any() else VOID for v in nb[speck]], np.uint8)
            px[speck] = fill
        road = px == ROAD
        px[~road & (_nroad(road) >= 3) & (px != WATER)] = ROAD
    return px


def card(key):
    """C873 card dict for 'newtown' / 'desert' (turned 90 degrees clockwise: card px = (z - zmin) / S, py = (x - xmin) / S)"""
    level, S, fr, sv = VIEW[key]
    U = S / 2.0
    rgb, hg, pr, x0, z1 = topdown(level, U)
    cls = classify(rgb, hg, pr)
    H0, W0 = cls.shape
    # turn: card column = world z rising (= sample row falling), card row = world x rising (= sample column)
    t = cls[::-1, :].T                                   # t[col_x, row_z_up]
    m = 8                                                # margin (card px)
    tw, th = t.shape[1] // 2, t.shape[0] // 2
    w, h = max(252, tw + 2 * m), max(90, th + 2 * m)
    w += w & 1
    ox, oy = (w - tw) // 2, (h - th) // 2
    big = np.full((h * 2, w * 2), VOID, np.uint8)
    big[oy * 2:oy * 2 + th * 2, ox * 2:ox * 2 + tw * 2] = t[:th * 2, :tw * 2]
    blocks = big.reshape(h, 2, w, 2).transpose(0, 2, 1, 3).reshape(h, w, 4)
    counts = np.stack([(blocks == k).sum(2) for k in range(8)], 2)
    counts[..., VOID] = counts[..., VOID] * 2 - 1        # a pixel is VOID only when it is mostly nothing
    counts[..., ROAD] = counts[..., ROAD] * 2            # thin roads survive
    px = counts.argmax(2).astype(np.uint8)
    px = _clean(px)
    road = px == ROAD
    nb = np.zeros_like(road)
    nb[1:, :] |= road[:-1, :]
    nb[:-1, :] |= road[1:, :]
    nb[:, 1:] |= road[:, :-1]
    nb[:, :-1] |= road[:, 1:]
    px[nb & ~road & (px != WATER)] = KERB
    # world -> card: px = (z - zw0) / S + ox, py = (x - x0) / S + oy, zw0 = the lowest sample row's z
    zw0 = z1 - H0 * U
    s = 1.0 / S
    aff = [0.0, s, ox - zw0 * s, s, 0.0, oy - x0 * s]
    pal = [bgr555(*c) or 0x8000 for c in PAL[key]] + [0x8000] * 8
    if fr is None:
        fr = sv = (0, 0, 0)
    return dict(w=w, h=h, px=bytes(px.ravel()), clut=pal, aff=aff, defaults=(fr, fr, sv), empty=VOID)
