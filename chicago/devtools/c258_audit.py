"""c258_audit.py - offline collision audit of a converted Driver 2 city (C258, Infrastructure #67).

    python c258_audit.py CITY CONVERTED.lev [--d2 day|night|PATH] [--json OUT.json] [--top N] [--speed S]
                         [--limits d1|c258]

Driver 1 and Driver 2 both collide cars with the scenery through the models' collision boxes (COLLISION_PACKET, 20 B,
model +0x20); the road map / surface is a separate height system (C16 / C17 / C37). This tool compares, for every
object of Driver 2's default cell lists whose model has boxes:
  A data:   our object at the scaled place with the same model, and our model's boxes = Driver 2's x 1.32 (count, type,
            position, size, yang); Driver 1's model filters (CheckScenaryCollisions 0x8004AD94): collision block,
            num_vertices - 3 < 300, num_point_normals < 300, num_polys < 300, NOCOLLIDE (shape 0x10), flags2 0x800
            (no box for cars).
  B engine: Driver 1's per-frame collection exactly as the exe does it, at sample car positions:
            raw list of the 2 x 2 cells of 3000 at (x + XOFS - 1500) / 3000 (stops after 296 entries, 0x8004B0xx),
            three sorted merges with de-duplication into the same buffer, each stopping at entry 299 (FUN_8004AC88:
            the final list starts AFTER the raw entries -> its room is 299 - raw count), then the model filters,
            the sphere test (bounding sphere + 580 + car speed) and the box list cap of 60 boxes (0x3C).
            Ideal = Driver 2's rule on the same data (every box of every collidable object near the car).
            A box the car can touch at a sample point (box footprint grown by the car's half diagonal 552 + speed)
            that is in the ideal set but not in Driver 1's list = a collision GAP (the car drives through it).
--limits c258: the same simulation with the C258 exe limits (raw cap / merge end from exe_patches c258).
"""
from __future__ import annotations

import argparse, collections, json, math, os, struct, sys
from pathlib import Path

ap = argparse.ArgumentParser()
ap.add_argument("city")
ap.add_argument("lev")
ap.add_argument("--d2", default="day")
ap.add_argument("--json")
ap.add_argument("--top", type=int, default=12)
ap.add_argument("--speed", type=int, default=120, help="car speed term (car + 0x108) for the sphere test")
ap.add_argument("--limits", default="d1", help="d1 = retail limits, or RAW,MERGE,BOXES (e.g. 287,576,60)")
ap.add_argument("--step", type=int, default=500, help="sample spacing inside a window")
ap.add_argument("--spots", type=int, default=0, help="print N test poses at the worst sphere gaps (runner c258_push)")
a = ap.parse_args()
os.environ["CHI_CITY"] = a.city.upper()
CHI = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CHI))
import inputs                                              # noqa: E402
import worldscale as ws                                    # noqa: E402
from cityprofile import P                                  # noqa: E402
from levfile import Lev                                    # noqa: E402
from mapinfo import MapHeader, SpoolInfo, MAP, SPOOLINFO, MODELS   # noqa: E402
from models import Model, model_names                      # noqa: E402
import d1cells                                             # noqa: E402
from d2cells import unpack_cell_pointers, unpack_object    # noqa: E402

BLOCK = 2048
CELL1 = 3000
CAR_REACH = 552                      # car half diagonal (186 x 520 box)
if a.limits == "d1":
    RAW_CAP, MERGE_END, BOX_CAP = 296, 299, 60
else:
    RAW_CAP, MERGE_END, BOX_CAP = (int(v) for v in a.limits.split(","))
SENT = (1 << 30, None)


def d2_default_objects(path):
    lev = Lev.parse(open(path, "rb").read())
    hdr = MapHeader.parse(lev.loadtime.get(MAP).data)
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    mapdata = lev.loadtime.get(MAP).data
    nstrad = hdr.num_straddlers
    sraw = mapdata[48: 48 + 8 * nstrad]
    rs = hdr.region_size
    dflt = {}
    for idx, off in enumerate(sp.region_offsets):
        if off == 0xFFFF:
            continue
        rx, rz = idx % hdr.regions_across, idx // hdr.regions_across
        barrel = (rx & 1) + (rz & 1) * 2
        offset, _ca, _cb, pvs, cd0, cd1, cd2, *_ = sp.spools[off]
        base = offset * BLOCK
        ptrs = unpack_cell_pointers(lev.spooled[base: base + cd1 * BLOCK], rs * rs)
        cells = lev.spooled[base + cd1 * BLOCK: base + (cd1 + cd0) * BLOCK]
        objs = lev.spooled[base + (cd1 + cd0) * BLOCK: base + (cd1 + cd0 + cd2) * BLOCK]
        obase = sum(sp.cell_objects[:barrel])
        num = lambda i: struct.unpack_from("<H", cells, 2 * i)[0]
        for c, ptr in enumerate(ptrs):
            if ptr == 0xFFFF:
                continue
            cx, cz = rx * rs + c % rs, rz * rs + c // rs
            nx = (cx - hdr.cells_across // 2) * hdr.cell_size
            nz = (cz - hdr.cells_down // 2) * hdr.cell_size
            i, kind = ptr, "d"
            while True:
                n = num(i)
                if n & 0x4000:
                    kind = "t"
                    if n & 0x8000:
                        break
                    i += 1
                    continue
                k = n & 0x3FFF
                if k < nstrad:
                    key, raw, ro = ("s", k), sraw, 8 * k
                else:
                    key, raw, ro = (idx, k), objs, 8 * (k - obase - nstrad)
                if ro + 8 <= len(raw) and kind == "d":
                    v, py = struct.unpack_from("<H", raw, ro + 6)[0], struct.unpack_from("<H", raw, ro + 2)[0]
                    if not (v == 0xFFFF and (py & 1)):
                        dflt.setdefault(key, unpack_object(raw, ro, nx, nz))
                if n & 0x8000:
                    break
                i += 1
    return lev, dflt


def all_models(lev):
    raw = lev.inmem.get(MODELS).data
    count = struct.unpack_from("<i", raw, 0)[0]
    p, mem = 4, {}
    for i in range(count):
        size = struct.unpack_from("<i", raw, p)[0]; p += 4
        if size > 0:
            mem[i] = Model.parse(i, raw[p: p + size]); p += size
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    area_m = {}
    for ai, area in enumerate(sp.areas):
        gfx_off, model_off, _mus, _amb, model_size = area[:5]
        if model_size == 0 or (model_off + model_size) * BLOCK > len(lev.spooled):
            continue
        blk = lev.spooled[model_off * BLOCK: (model_off + model_size) * BLOCK]
        tail = blk[(model_size - 1) * BLOCK:]
        n = struct.unpack_from("<H", tail, 0)[0]
        if n > 1500 or 2 + 2 * n > len(tail):
            continue
        ids = struct.unpack_from("<%dH" % n, tail, 2)
        q = 0
        try:
            for mid in ids:
                size = struct.unpack_from("<i", blk, q)[0]; q += 4
                if size > 0:
                    area_m.setdefault(mid, Model.parse(mid, blk[q: q + size])); q += size
        except struct.error:
            continue
    return count, mem, area_m


def boxes_of(m):
    if m is None or not m.collision_block or m.collision_block + 4 > len(m.data):
        return []
    n = struct.unpack_from("<i", m.data, m.collision_block)[0]
    if n <= 0 or n > 64:
        return []
    return [struct.unpack_from("<10h", m.data, m.collision_block + 4 + 20 * j) for j in range(n)
            if m.collision_block + 4 + 20 * j + 20 <= len(m.data)]


class RM:
    """Driver 1's runtime view of one model id (instances: own header counts, the source's pointers)."""
    def __init__(self, mid, mem, area):
        m = mem.get(mid) or area.get(mid)
        self.m = m
        self.ok = m is not None
        if not m:
            self.boxes, self.reason = [], "no data"
            return
        src = m
        if m.instance_number >= 0 and m.instance_number != mid:
            src = mem.get(m.instance_number) or area.get(m.instance_number) or m
        self.boxes = boxes_of(src)
        npn = struct.unpack_from("<h", m.data, 0x0A)[0] & 0xFFFF
        nv, npo = m.num_vertices & 0xFFFF, m.num_polys & 0xFFFF
        r = None
        if not src.collision_block:
            r = "no block"
        elif not ((nv - 3) & 0xFFFF) < 300:
            r = "verts %d" % nv
        elif npn >= 300:
            r = "pnormals %d" % npn
        elif npo >= 300:
            r = "polys %d" % npo
        elif m.shape_flags & 0x10:
            r = "NOCOLLIDE"
        self.reason = r                          # None = Driver 1 collides with it
        self.no_car = bool(m.flags2 & 0x800)      # boxes skipped for cars
        self.sphere = m.bounding_sphere


def box_geom(o, b):
    """World centre (x, y, z), half sizes along the box axes and angle (4096 units), Driver 1's decode."""
    typ, bx, by, bz, _fl, byang, _e, xs, ys, zs = b
    ang = (o.yang & 63) * 2 * math.pi / 64          # matrix 0x800A6E8C[(-yang) & 63] = RotMatrixY(-yang)
    c, s = math.cos(ang), math.sin(ang)
    wx = o.x + bx * c + bz * s
    wz = o.z - bx * s + bz * c
    if typ == 0:
        # Driver 2 CellEmpty / bcollided2d: xsize spans the box's x axis, zsize its z axis (at theta 0: world x / z)
        return (wx, o.y + by, wz, xs / 2, zs / 2, ((o.yang + byang) & 63) * 64, ys)
    if typ == 1:
        return (wx, o.y + by, wz, xs / 2, xs / 2, (o.yang & 63) * 64, ys)
    return None


def touches(g, px, pz, grow):
    wx, _wy, wz, hx, hz, th, _h = g
    ang = th * 2 * math.pi / 4096
    c, s = math.cos(ang), math.sin(ang)
    dx, dz = px - wx, pz - wz
    u = max(0.0, abs(dx * c - dz * s) - hx)
    v = max(0.0, abs(dz * c + dx * s) - hz)
    return u * u + v * v < grow * grow if grow else (u == 0 and v == 0)


def inside(g, px, pz):
    return touches(g, px, pz, 0)


def merge(buf, start, counts, p1, p2, p3):
    i9, i8 = counts[p1], counts[p2]
    i3, i4, i7 = start[p1], start[p2], start[p3]
    while i7 < MERGE_END:
        if i9 == 0:
            u5 = SENT
            if i8 == 0:
                break
        else:
            u5 = buf[i3]
        u2 = SENT if i8 == 0 else buf[i4]
        if u5 == u2:
            i3 += 1; i9 -= 1
            i4 += 1; i8 -= 1
            buf[i7] = u2
        elif u2 <= u5:
            i4 += 1; i8 -= 1
            buf[i7] = u2
        else:
            i3 += 1; i9 -= 1
            buf[i7] = u5
        i7 += 1
    counts[p3] = i7 - start[p3]


def d1_list(chains, cx0, cz0):
    """Driver 1's final object list (nums) for a 2 x 2 window, plus the raw count."""
    buf = [None] * (max(MERGE_END, RAW_CAP) + 8)
    start, n = [0] * 5, 0
    k = 0
    for i in range(2):
        for j in range(2):
            start[k] = n
            for num in chains.get((cx0 + i, cz0 + j), ()):
                if n > RAW_CAP - 1:
                    break
                buf[n] = num; n += 1
            k += 1
    start[4] = n
    counts = [start[1] - start[0], start[2] - start[1], start[3] - start[2], n - start[3], 0]
    merge(buf, start, counts, 0, 1, 4)
    merge(buf, start, counts, 2, 4, 0)
    merge(buf, start, counts, 0, 3, 4)
    return buf[n: n + counts[4]], n


def main():
    city = a.city.upper()
    d2path = inputs.path(P.lev_day) if a.d2 == "day" else inputs.path(P.lev_night) if a.d2 == "night" else a.d2
    d2lev, d2o = d2_default_objects(d2path)
    _c2, mem2, area2 = all_models(d2lev)
    names2 = model_names(d2lev)
    lev, h1, sp1, strad, regions = d1cells.extract(a.lev)
    _c1, mem1, area1 = all_models(lev)
    names1 = model_names(lev)
    XOFS, ZOFS = h1.cells_across // 2 * CELL1, h1.cells_down // 2 * CELL1
    nm = lambda mid: (names1[mid] if mid < len(names1) and names1[mid] else "#%d" % mid)

    # per-cell chains (raw order, nums) + objects by num
    rs = h1.region_size
    nstrad = h1.num_straddlers
    slots_add = [sum(sp1.cell_slots[:b]) for b in range(4)]
    objs_add = [sum(sp1.cell_objects[:b]) for b in range(4)]
    chains, objs = {}, {}
    unsorted = 0
    for reg in regions:
        for c, ptr in enumerate(reg.cell_ptrs):
            if ptr == 0xFFFF:
                continue
            cx, cz = reg.rx * rs + c % rs, reg.rz * rs + c // rs
            lst, i = [], ptr
            while True:
                num, nxt = reg.cells[i]
                if num < nstrad:
                    o = strad[num]
                else:
                    o = reg.objects[num - objs_add[reg.barrel] - nstrad]
                x, y, z, pad, yang, typ = o
                key = num if num < nstrad else (reg.index, num)
                if not (x == -1 and y == -1 and z == -1 and typ == 0xFFFF):
                    lst.append((num, key))
                    if key not in objs:
                        objs[key] = d1cells.CellObject(x, y, z, yang, typ)
                if nxt == 0xFFFF:
                    break
                i = nxt - slots_add[reg.barrel]
            if lst != sorted(lst):
                unsorted += 1
            chains[(cx, cz)] = lst
    rms = {}
    rm = lambda mid: rms.setdefault(mid, RM(mid, mem1, area1))
    out = {"city": city, "lev": a.lev, "limits": [RAW_CAP, MERGE_END, BOX_CAP], "speed": a.speed}
    print("%s: D2 default objects %d, D1 objects %d, cells %d (unsorted chains %d), limits raw %d merge %d boxes %d"
          % (city, len(d2o), len(objs), len(chains), unsorted, RAW_CAP, MERGE_END, BOX_CAP))

    # ---------------- A data diff (collidable D2 objects)
    idx1 = collections.defaultdict(list)
    for num, o in objs.items():
        idx1[(o.x // 64, o.z // 64)].append((num, o))
    cnt = collections.Counter()
    probs = collections.defaultdict(list)
    d2coll = 0
    for k, o in d2o.items():
        m2 = mem2.get(o.model) or area2.get(o.model)
        if m2 and m2.instance_number >= 0 and m2.instance_number != o.model:
            m2 = mem2.get(m2.instance_number) or area2.get(m2.instance_number) or m2
        b2 = boxes_of(m2)
        if not b2:
            continue
        d2coll += 1
        x, z = ws.to_d1(o.x, o.z)
        hit = None
        for gx in (x // 64 - 1, x // 64, x // 64 + 1):
            for gz in (z // 64 - 1, z // 64, z // 64 + 1):
                for num, q in idx1.get((gx, gz), ()):
                    if abs(q.x - x) <= 4 and abs(q.z - z) <= 4 and q.model == o.model:
                        hit = (num, q)
        name = names2[o.model] if o.model < len(names2) else str(o.model)
        rec = dict(model=o.model, name=name, d1=(x, ws.s(o.y), z), d2=(o.x, o.y, o.z))
        if hit is None:
            cnt["missing object"] += 1; probs["missing object"].append(rec); continue
        r = rm(o.model)
        if r.reason:
            cnt["filtered: " + r.reason.split()[0]] += 1; probs["filtered"].append(dict(rec, why=r.reason)); continue
        if r.no_car:
            cnt["(smashable 0x800)"] += 1
        b1 = r.boxes
        if len(b1) != len(b2):
            cnt["box count"] += 1; probs["box count"].append(dict(rec, d1n=len(b1), d2n=len(b2))); continue
        def diff(b2t):
            bad = 0
            for p, q in zip(b1, b2t):
                if p[0] != q[0]:
                    bad += 1; continue
                for f in (1, 2, 3, 7, 8, 9):
                    if abs(p[f] - ws.s(q[f])) > 3 + abs(q[f]) * 0.01:
                        bad += 1; break
                else:
                    if (p[5] - q[5]) & 63:
                        bad += 1
            return bad

        def turn(b, k):                      # convert.turn_model: quadrant k: (x, z) -> (z, -x), box yang + 16 k
            t = list(b)
            for _ in range(k):
                t[1], t[3] = t[3], -t[1]
            t[5] = (t[5] + 16 * k) & 63
            return tuple(t)
        bad = diff(b2)
        if bad and not any(diff([turn(q, k) for q in b2]) == 0 for k in (1, 2, 3)):
            pass
        elif bad:
            cnt["ok (light model turned, convert.light_turns)"] += 1
            continue
        if bad:
            cnt["box values"] += 1; probs["box values"].append(dict(rec, bad=bad))
        else:
            cnt["ok"] += 1
    print("A data: D2 collidable objects %d -> %s" % (d2coll, ", ".join("%s %d" % kv for kv in cnt.most_common())))
    for key, lst in probs.items():
        bym = collections.Counter(r["name"] for r in lst)
        print("   %s: %s" % (key, ", ".join("%s %d" % kv for kv in bym.most_common(a.top))))
    out["A"] = {k: v for k, v in probs.items()}
    out["A_counts"] = dict(cnt)

    coll_nums = {num for num, o in objs.items() if rm(o.model).boxes}
    geoms = {}
    def geo(num):
        if num not in geoms:
            o = objs[num]
            geoms[num] = [g for g in (box_geom(o, b) for b in rm(o.model).boxes) if g]
        return geoms[num]
    # ---------------- C sphere coverage: the object is only tested while the car centre is within
    # bounding sphere + 580 (+ speed) of its origin; a box corner farther out than sphere + 580 - car reach is
    # unprotected at low speed. Driver 2: sphere + 580 D2 (= 766 D1) with its own (horizontal) sphere.
    d2sph = {}
    for k, o in d2o.items():
        m2 = mem2.get(o.model) or area2.get(o.model)
        if m2:
            d2sph[o.model] = m2.bounding_sphere
    cov = []
    seen_m = {}
    for key, o in objs.items():
        r = rm(o.model)
        if not r.boxes or r.reason:
            continue
        if o.model not in seen_m:
            dc = 0.0
            for b in r.boxes:
                typ, bx, by, bz, _fl, byang, _e, xs, ys, zs = b
                if typ == 0:
                    ang = (byang & 63) * 2 * math.pi / 64
                    hx, hz = xs / 2, zs / 2
                    for sx in (-1, 1):
                        for sz in (-1, 1):
                            # corners in model space (box turned by its own yang)
                            cx_ = bx + sx * hx * math.cos(ang) + sz * hz * math.sin(ang)
                            cz_ = bz - sx * hx * math.sin(ang) + sz * hz * math.cos(ang)
                            dc = max(dc, math.hypot(cx_, cz_))
                elif typ == 1:
                    dc = max(dc, math.hypot(bx, bz) + xs / 2 * 1.4142)
            ours = r.sphere + 580 - CAR_REACH - dc
            s2 = d2sph.get(o.model)
            theirs = None if s2 is None else ws.s(s2) + 766 - CAR_REACH - dc
            seen_m[o.model] = (ours, theirs, dc)
        ours, theirs, dc = seen_m[o.model]
        if ours < 0:
            cov.append((ours, theirs, nm(o.model), (o.x, o.y, o.z), r.sphere, dc))
    cm = collections.Counter(c[2] for c in cov)
    port = [c for c in cov if c[1] is not None and c[1] >= 0]
    print("C sphere: placed collidable objects whose boxes reach past sphere + 580 - car reach: %d (models %d); "
          "of them Driver 2 covers %d (port-made)" % (len(cov), len(cm), len(port)))
    worstm = sorted({c[2]: c for c in cov}.values(), key=lambda c: c[0])[:a.top]
    for c in worstm:
        print("   %-14s margin ours %d D2 %s (sphere %d, farthest box corner %d) x%d, e.g. D1 %s"
              % (c[2], c[0], "-" if c[1] is None else int(c[1]), c[4], c[5], cm[c[2]], c[3]))
    out["C"] = [dict(model=c[2], d1=c[3], margin=c[0], d2margin=c[1], sphere=c[4], corner=c[5]) for c in cov]
    if a.spots:
        # test pose: the long face of the box with the farthest corner, 300 in from that end, car 1100 out, facing it
        bykey = {}
        for key, o in objs.items():
            r = rm(o.model)
            if r.boxes and not r.reason and seen_m.get(o.model, (0,))[0] < -150:
                bykey[key] = seen_m[o.model][0]
        spots = []
        used = set()
        for key in sorted(bykey, key=lambda k: bykey[k]):
            o = objs[key]
            if o.model in used:
                continue
            best = None
            for g in geo(key):
                wx, wy, wz, hx, hz, th, h = g
                if h < 400:
                    continue
                ang = th * 2 * math.pi / 4096
                c, s_ = math.cos(ang), math.sin(ang)
                # box axes in world: u = (c, -s) along hx, v = (s, c) along hz (inverse of touches())
                for (ax, ah, bx_, bh) in (((c, -s_), hx, (s_, c), hz), ((s_, c), hz, (c, -s_), hx)):
                    if ah < bh or ah < 600:
                        continue                 # long axis = a, face normal = b
                    for sa in (-1, 1):
                        qx = wx + ax[0] * sa * (ah - 300); qz = wz + ax[1] * sa * (ah - 300)
                        d = math.hypot(qx - o.x, qz - o.z)
                        for sb in (-1, 1):
                            fx = qx + bx_[0] * sb * bh; fz = qz + bx_[1] * sb * bh
                            sx = fx + bx_[0] * sb * 1100; sz = fz + bx_[1] * sb * 1100
                            if best is None or d > best[0]:
                                best = (d, sx, sz, math.atan2(-bx_[0] * sb, -bx_[1] * sb), fx, fz, bh, wy, g)
            if best and best[0] > r.sphere + 580 - 400:
                used.add(o.model)
                g = best[8]
                spots.append(dict(model=nm(o.model), margin=round(bykey[key]), x=round(best[1]), z=round(best[2]),
                                  box="%d,%d,%d,%d,%d" % (g[0], g[2], g[3], g[4], g[5]),
                                  arg="%d,%d,%.4f,%d,%d,%d,%d,%d" % (best[1], best[2], best[3], g[0], g[2], g[3], g[4], g[5]),
                                  heading=round(best[3], 4), face=(round(best[4]), round(best[5])), thick=round(2 * best[6]),
                                  box_y=best[7], obj=(o.x, o.y, o.z)))
            if len(spots) >= a.spots:
                break
        for sp in spots:
            print("   SPOT %s" % json.dumps(sp))
        out["spots"] = spots

    # ---------------- B engine limits
    windows = set()
    for (cx, cz) in chains:
        for i in (0, 1):
            for j in (0, 1):
                windows.add((cx - i, cz - j))
    stats = collections.Counter()
    gaps = collections.defaultdict(lambda: [0, None])      # num -> [points, first point]
    rawmax = []
    sp = a.speed
    for (cx0, cz0) in sorted(windows):
        allnums = []
        for i in range(2):
            for j in range(2):
                allnums += [k for _n, k in chains.get((cx0 + i, cz0 + j), ())]
        uniq = sorted(set(allnums), key=str)
        ucoll = [n for n in uniq if n in coll_nums]
        if not ucoll:
            continue
        stats["windows"] += 1
        fin, raw = d1_list(chains, cx0, cz0)
        rawmax.append((len(allnums), len(uniq), len(fin), cx0, cz0))
        fin = [k for _n, k in fin]
        finset = set(fin)
        lost = [n for n in ucoll if n not in finset]
        nbox = sum(len(geo(n)) for n in ucoll)
        if not lost and nbox <= BOX_CAP:
            continue
        stats["windows at a limit"] += 1
        if lost:
            stats["windows truncating collidable"] += 1
        x0 = cx0 * CELL1 + 1500 - XOFS
        z0 = cz0 * CELL1 + 1500 - ZOFS
        ideal_objs = [n for n in ucoll if objs[n].model not in () and not rm(objs[n].model).reason]
        st = a.step
        for ix in range(st // 2, CELL1, st):
            for iz in range(st // 2, CELL1, st):
                px, pz = x0 + ix, z0 + iz
                # skip points inside a building box (not drivable)
                if any(inside(g, px, pz) for n in ideal_objs for g in geo(n)
                       if abs(objs[n].x - px) < 6000 and abs(objs[n].z - pz) < 6000):
                    continue
                stats["points"] += 1
                # Driver 1's box list
                got, nb = set(), 0
                for n in fin:
                    if n not in coll_nums:
                        continue
                    o = objs[n]; r = rm(o.model)
                    if r.reason:
                        continue
                    rr = r.sphere + sp + 580
                    if (o.x - px) ** 2 + (o.z - pz) ** 2 >= rr * rr:
                        continue
                    for bi, g in enumerate(geo(n)):
                        got.add((n, bi))     # past the 60-box list (or flags2 0x800) the box is collided at once
                for n in ideal_objs:
                    o = objs[n]
                    if abs(o.x - px) > 12000 or abs(o.z - pz) > 12000:
                        continue
                    for bi, g in enumerate(geo(n)):
                        if (n, bi) not in got and touches(g, px, pz, CAR_REACH + sp):
                            gp = gaps[n]
                            gp[0] += 1
                            if gp[1] is None:
                                why = "list" if n not in finset else "sphere"
                                gp[1] = (px, pz, why, "%d,%d,%d,%d,%d" % (g[0], g[2], g[3], g[4], g[5]), g[1], g[6])
                            stats["gap boxes"] += 1
                            break
    rawmax.sort(reverse=True)
    print("B engine: windows with collidable objects %d, at a limit %d, truncating collidable objects %d; "
          "sample points %d, gap hits %d, objects with a gap %d"
          % (stats["windows"], stats["windows at a limit"], stats["windows truncating collidable"], stats["points"],
             stats["gap boxes"], len(gaps)))
    print("   densest windows (raw, unique, final, cx, cz):", rawmax[:6])
    why = collections.Counter(v[1][2] for v in gaps.values())
    print("   gap causes (objects):", dict(why))
    bym = collections.Counter(nm(objs[n].model) for n in gaps)
    print("   gap objects by model:", ", ".join("%s %d" % kv for kv in bym.most_common(a.top)))
    worst = sorted(gaps.items(), key=lambda kv: -kv[1][0])[:a.top]
    for n, (pts, (px, pz, w, *_)) in worst:
        o = objs[n]
        print("   %-12s obj D1 (%d, %d, %d) D2 %s: %d points, e.g. car at (%d, %d) [%s]"
              % (nm(o.model), o.x, o.y, o.z, ws.to_d2(o.x, o.z), pts, px, pz, w))
    out["B"] = [dict(model=nm(objs[n].model), d1=(objs[n].x, objs[n].y, objs[n].z), points=v[0], car=v[1][:2],
                     why=v[1][2], box=v[1][3], box_y=v[1][4], h=v[1][5]) for n, v in gaps.items()]
    out["B_stats"] = dict(stats)
    out["B_dense"] = rawmax[:50]
    if a.json:
        Path(a.json).write_text(json.dumps(out, default=list), encoding="utf-8")
        print("json:", a.json)


main()
