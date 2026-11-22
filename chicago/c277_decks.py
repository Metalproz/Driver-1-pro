"""c277_decks.py - C277 (Infrastructure #88): Miami's overpass decks, drivable in "Driver 1 Pro".

    python c277_decks.py [--input LEV] [--out-lev PATH] [--out-json PATH] [--out-bin PATH] [--grow 24] [--table-only]

Reads Driver 1's MIAMI.LEV (default: inputs.path("d1_MIAMI.lev"), read-only) and writes
  1. the deck table (engine ground answer): work/c277_decks_v1.bin + .json
     u32 'C277', u32 n, n x 14 int32 {minx, maxx, minz, maxz, x0, z0, x1, z1, x2, z2, x3, z3, y_top, 0}
     corners ordered so (xj-xi)*(z-zi) - (zj-zi)*(x-xi) >= 0 for a point inside, every edge; y_top y-down.
  2. a Pro Miami variant LEV (work/var_infra88_miami_decks_v1.lev), deck models only changed:
     - the 5 flat-grey type-9 'lid' quads (y -1757, the deck as seen from above in Driver 1, they would hide a car on
       the deck) become textured type-11 top quads at the road level (y ~-1500, the parapets' bottom vertices),
       texture = the model's own parapet texture, its light concrete half (no new pages);
     - inward parapet faces = the outer parapet faces with reversed winding (same texture / flags), new groups
       (one per quantised facing, light by Driver 1's 45-degree rule, plane = farthest vertex + 4);
     - parapet collision boxes (type 0, outside the parapet line, model y -2400..-1400 = car y 1400..2400 up);
       model 79's slab box (y -1290 +- 50) is kept. Instance 315 takes 79's group table / vertices / boxes at load
       (0x80052434 / 0x80033E54), so its polygons are rebuilt in 79's new order with its own textures.
     Models 72-75 / 315 are spooled with area 5, whose block has 136 bytes free: the grown block is appended at the
     end of the spooled section (area 5 model_offset / model_size in SPOOLINFO; <= model_spool_buffer_size). Model 79
     is in memory: the INMEMORY section grows by whole sectors (header offsets follow).

Model space and world: y-down (lid y -1757 = 1757 up); world = obj + (c*mx + s*mz, my, -s*mx + c*mz), angle =
yang * 2pi / 64 (checked against the chained pieces). Box test (FUN_8003FF0C): |car y (up) + obj y + box ypos|
<= ysize / 2, box angle = obj yang + box yang (64ths), xsize along the box's x axis.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import inputs                                  # noqa: E402
import d1cells                                 # noqa: E402
import d1models                                # noqa: E402
from levfile import Lev, SECTOR, align         # noqa: E402
from mapinfo import SpoolInfo, SPOOLINFO, MODELS  # noqa: E402
from models import Model, POLY_SIZES, HDR_SIZE  # noqa: E402

WORK = os.path.join(HERE, "work")
DECK_SOURCES = (72, 73, 74, 75, 79)            # models with their own deck geometry
INSTANCES = {315: 79}                          # instance -> source
DECK_MODELS = DECK_SOURCES + tuple(INSTANCES)
TOP_Y = -1500                                  # deck road level, model space (y-down)
LID_Y = -1700                                  # lids: type-9 up-facing quads above this
BOX_T = 200                                    # parapet box thickness (outside the parapet line)
BOX_Y0, BOX_Y1 = -2400, -1400                  # parapet box model-y span (y-down)
BOX_OVERLAP = 60                               # box length overlap at joints


# ---------------------------------------------------------------- model helpers
def verts_of(m: Model):
    return [struct.unpack_from("<3h", m.data, m.vertices + 8 * i) for i in range(m.num_vertices)]


def polys_of(m: Model):
    out, q = [], m.poly_block
    for _ in range(m.num_polys):
        t = m.data[q] & 31
        out.append(bytes(m.data[q: q + POLY_SIZES[t]]))
        q += POLY_SIZES[t]
    return out


def quad_idx(p: bytes):
    return list(p[4:8])


def normal_d1(idx, vs):
    """d1models.poly_normal's convention (front face visible while n . cam < n . face), unnormalised."""
    a, b, c = (vs[i] for i in idx[:3])
    u = [b[k] - a[k] for k in range(3)]
    v = [c[k] - a[k] for k in range(3)]
    return (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])


def parse_groups(m: Model):
    """-> (matrix rows [(nx, ny, nz, d)] per group, [(entry u32, [sub u32])])."""
    base = m.point_normals
    hdr = struct.unpack_from("<I", m.data, base)[0]
    ng, mb = hdr & 255, hdr >> 16
    rows = []
    for k in range(mb // 24):
        v = struct.unpack_from("<12h", m.data, base + 4 + 24 * k)
        for r in range(3):
            rows.append((v[3 * r], v[3 * r + 1], v[3 * r + 2], v[9 + r]))
    p = base + 4 + mb
    groups = []
    for _ in range(ng):
        e = struct.unpack_from("<I", m.data, p)[0]
        sb = (e >> 8) & 255
        groups.append((e, [struct.unpack_from("<I", m.data, p + 4 + 4 * k)[0] for k in range(sb // 4)]))
        p += 4 + sb
    return rows[:ng], groups, p


def build_table(rows, groups) -> bytes:
    ng = len(groups)
    nmat = (ng + 2) // 3
    out = bytearray(struct.pack("<I", ng | ((nmat - 1) << 8) | ((24 * nmat) << 16)))
    rows = list(rows) + [(0, 0, 0, 0)] * (3 * nmat - ng)
    for m in range(nmat):
        r = rows[3 * m: 3 * m + 3]
        out += struct.pack("<12h", *r[0][:3], *r[1][:3], *r[2][:3], r[0][3], r[1][3], r[2][3])
    for e, subs in groups:
        out += struct.pack("<I", e) + b"".join(struct.pack("<I", s) for s in subs)
    return bytes(out)


def simple_group(count, nbytes, light, absolute):
    e = count | (4 << 8) | (nbytes << 16) | (light << 26) | (int(absolute) << 30)
    return e, [min(count, 31) | ((nbytes // 4) << 16) | (4 << 24)]


def plane_row(q, members, verts):
    pl = d1models.plane(q, list(range(len(members))), members, verts)
    return pl if pl else (0, 0, 0, d1models.ALWAYS)


# ---------------------------------------------------------------- deck analysis
def analyse(m: Model):
    """Lids, outer parapet faces and the lid-corner -> road-level vertex map of a deck source model."""
    vs = verts_of(m)
    ps = polys_of(m)
    lids, parapets = [], []
    for i, p in enumerate(ps):
        t = p[0] & 31
        if t == 9:
            idx = quad_idx(p)
            n = normal_d1(idx, vs)
            if n[1] > 0 and all(vs[k][1] < LID_Y for k in idx):
                lids.append(i)
        elif t == 11:
            idx = quad_idx(p)
            ys = [vs[k][1] for k in idx]
            hi = [k for k in idx if vs[k][1] < LID_Y]
            lo = [k for k in idx if -1520 < vs[k][1] < -1480]
            if len(hi) == 2 and len(lo) == 2:
                parapets.append(i)
    top2bot = {}
    edges = {}                          # road-level (bottom) edge of each parapet face -> face index
    for i in parapets:
        idx = quad_idx(ps[i])
        hi = [k for k in idx if vs[k][1] < LID_Y]
        lo = [k for k in idx if vs[k][1] >= LID_Y]
        for h in hi:
            b = min(lo, key=lambda k: (vs[k][0] - vs[h][0]) ** 2 + (vs[k][2] - vs[h][2]) ** 2)
            d = math.hypot(vs[b][0] - vs[h][0], vs[b][2] - vs[h][2])
            if d > 8:
                raise ValueError("model %d parapet %d: top %d / bottom %d %.1f apart" % (m.index, i, h, b, d))
            if top2bot.get(h, b) != b:
                raise ValueError("model %d: top vertex %d maps to two bottoms" % (m.index, h))
            top2bot[h] = b
        edges[frozenset(lo)] = i
    for i in lids:
        for k in quad_idx(ps[i]):
            if k not in top2bot:
                raise ValueError("model %d lid %d corner %d has no parapet bottom vertex" % (m.index, i, k))
    return vs, ps, lids, parapets, top2bot, edges


def top_quads(an):
    """Model-space top quads: [(bottom vertex indices in lid order, along-edge flags)]."""
    vs, ps, lids, parapets, top2bot, edges = an
    out = []
    for i in lids:
        b = [top2bot[k] for k in quad_idx(ps[i])]
        along = [frozenset((b[j], b[(j + 1) % 4])) in edges for j in range(4)]
        if along not in ([True, False, True, False], [False, True, False, True]):
            raise ValueError("lid %d: unexpected parapet edges %s" % (i, along))
        out.append((i, b, along))
    return out


# ---------------------------------------------------------------- polygon builders
def tex_rect(lev_ti, page, tex):
    d = lev_ti.details[page][tex]
    return d[2], d[3], d[4], d[5]


def make_top(lid_poly, b, along, tex, rect):
    """Type-11 quad (flag 0x20 like the deck's other faces) over bottom vertices b (lid winding = up-facing),
    UV: along the road = the texture's width, across = its lower (light concrete) half."""
    x, y, w, h = rect
    u0, u1 = x, x + w - 1
    v0, v1 = y + h // 2, y + h - 1
    if along[0]:          # c0-c1 along the road (same side)
        uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
    else:                 # c0-c1 across
        uv = [(u0, v0), (u0, v1), (u1, v1), (u1, v0)]
    return bytes([0x20 | 11, tex[0], tex[1], 0]) + bytes(b) + bytes(c for p in uv for c in p)


def reverse_quad(p: bytes) -> bytes:
    idx = quad_idx(p)
    uv = [p[8 + 2 * k: 10 + 2 * k] for k in range(4)]
    order = [0, 3, 2, 1]
    return p[:4] + bytes(idx[k] for k in order) + b"".join(uv[k] for k in order)


# ---------------------------------------------------------------- collision boxes
def parapet_boxes(an):
    """One type-0 box per collinear run of outer parapet faces, outside the parapet line."""
    vs, ps, lids, parapets, top2bot, edges = an
    segs = []
    for i in parapets:
        idx = quad_idx(ps[i])
        lo = [k for k in idx if vs[k][1] >= LID_Y]
        n = normal_d1(idx, vs)                       # points into the deck (outer face, Driver 1 convention)
        nl = math.hypot(n[0], n[2])
        out_dir = (-n[0] / nl, -n[2] / nl)
        a, c = vs[lo[0]], vs[lo[1]]
        segs.append([(a[0], a[2]), (c[0], c[2]), out_dir])
    # merge collinear neighbours (same outward direction within 0.5 degree, sharing an end point)
    merged = True
    while merged:
        merged = False
        for s in segs:
            for t in segs:
                if s is t:
                    continue
                if abs(s[2][0] * t[2][1] - s[2][1] * t[2][0]) > 0.009 or s[2][0] * t[2][0] + s[2][1] * t[2][1] < 0:
                    continue
                ends = [(p, q) for p in s[:2] for q in t[:2] if math.dist(p, q) < 8]
                if not ends:
                    continue
                pts = s[:2] + t[:2]
                d = (-s[2][1], s[2][0])
                pts.sort(key=lambda p: p[0] * d[0] + p[1] * d[1])
                s[0], s[1] = pts[0], pts[-1]
                segs.remove(t)
                merged = True
                break
            if merged:
                break
    boxes = []
    for a, c, (ox, oz) in segs:
        dx, dz = c[0] - a[0], c[1] - a[1]
        length = math.hypot(dx, dz)
        yang = round(math.atan2(-dz, dx) / (2 * math.pi) * 64) % 64
        th = yang * 2 * math.pi / 64
        ax = (math.cos(th), -math.sin(th))          # box x axis in model space
        # box normal (perpendicular to its own axis) on the outward side
        nb = (-ax[1], ax[0])
        if nb[0] * ox + nb[1] * oz < 0:
            nb = (-nb[0], -nb[1])
        mx, mz = (a[0] + c[0]) / 2, (a[1] + c[1]) / 2
        cx, cz = mx + nb[0] * BOX_T / 2, mz + nb[1] * BOX_T / 2
        err = abs(math.degrees(math.atan2(-dz, dx)) - yang * 360 / 64)
        err = min(err, 360 - err) % 180
        err = min(err, 180 - err)
        boxes.append({"type": 0, "x": round(cx), "y": (BOX_Y0 + BOX_Y1) // 2, "z": round(cz), "flags": 0,
                      "yang": yang, "xsize": round(length) + BOX_OVERLAP, "ysize": BOX_Y1 - BOX_Y0, "zsize": BOX_T,
                      "angle_err_deg": round(err, 2), "end_dev": round(length / 2 * math.sin(math.radians(err)), 1)})
    return boxes


def pack_box(b) -> bytes:
    return struct.pack("<10h", b["type"], b["x"], b["y"], b["z"], b["flags"], b["yang"], 0, b["xsize"], b["ysize"],
                       b["zsize"])


# ---------------------------------------------------------------- model rebuild
PARTS = {"tops", "inner", "boxes"}         # --parts (bisect, C277 v2)
NEW_FLAG = None                                # --new-flag: subdivision flag bits (0x60 mask) of new polygons


def _flag(p: bytes) -> bytes:
    return p if NEW_FLAG is None else bytes([(p[0] & ~0x60) | NEW_FLAG]) + p[1:]


def rebuild_source(m: Model, an, tex_of_page, ti):
    """-> (new model bytes, plan) for a deck source model; plan reused for its instances."""
    vs, ps, lids, parapets, top2bot, edges = an
    rows, groups, _end = parse_groups(m)
    tq = {i: (b, along) for i, b, along in top_quads(an)}
    # find the lid group (all its polygons lids) by walking the stored order
    starts, k = [], 0
    for e, _s in groups:
        starts.append(k)
        k += e & 255
    if k != len(ps):
        raise ValueError("model %d: group counts %d != polys %d" % (m.index, k, len(ps)))
    lid_g = [g for g, (e, _s) in enumerate(groups) if set(range(starts[g], starts[g] + (e & 255))) == set(lids)]
    if len(lid_g) != 1:
        raise ValueError("model %d: lid polygons are not one group" % m.index)
    lid_g = lid_g[0]
    new_ps = list(ps)
    if "tops" not in PARTS:
        lids_new = []
    else:
        lids_new = lids
    for i in lids_new:
        p = ps[i]
        page = ps[parapets[0]][1]
        tex = (page, ps[parapets[0]][2])
        new_ps[i] = _flag(make_top(p, tq[i][0], tq[i][1], tex, tex_rect(ti, *tex)))
    tops = [new_ps[i] for i in lids]
    top_row = plane_row((0, 1, 0), tops, vs)
    e, subs = groups[lid_g]
    nbytes = sum(len(new_ps[i]) for i in lids)
    groups = list(groups)
    rows = list(rows)
    groups[lid_g] = (e & ~(0x3FF << 16) | (nbytes << 16),
                     [(s & 0xFF00FFFF & ~(0xFF << 16)) | ((nbytes // 4) << 16) for s in subs] if len(subs) == 1 else None)
    if groups[lid_g][1] is None:
        raise ValueError("model %d: lid group has %d sub-entries" % (m.index, len(subs)))
    if lids_new:
        rows[lid_g] = top_row
    else:
        groups[lid_g] = (e, subs)
    # inner parapets, grouped by facing like d1models.group_key
    inner = {}
    for i in (parapets if "inner" in PARTS else []):
        q = reverse_quad(ps[i])
        absolute, light, key = d1models.group_key(q, vs)
        inner.setdefault((absolute, light, key), []).append((i, q))
    inner_order = []
    for (absolute, light, key) in sorted(inner, key=lambda k: (k[0], k[1], k[2] or ())):
        members = inner[(absolute, light, key)]
        qs = [q for _i, q in members]
        groups.append(simple_group(len(qs), sum(map(len, qs)), light, absolute))
        rows.append(plane_row(key, qs, vs) if key else (0, 0, 0, d1models.ALWAYS))
        inner_order += [i for i, _q in members]
    table = build_table(rows, groups)
    poly_block = b"".join(new_ps) + b"".join(_flag(reverse_quad(ps[i])) for i in inner_order)
    # boxes: keep the model's own, add the parapet boxes
    old_boxes = b""
    nold = 0
    if m.collision_block:
        nold = struct.unpack_from("<i", m.data, m.collision_block)[0]
        old_boxes = m.data[m.collision_block + 4: m.collision_block + 4 + 20 * nold]
    boxes = parapet_boxes(an) if "boxes" in PARTS else []
    coll = struct.pack("<i", nold) + old_boxes if not boxes and nold else None
    coll = coll if coll is not None else b"" if not boxes else struct.pack("<i", nold + len(boxes)) + old_boxes + b"".join(pack_box(b) for b in boxes)
    vbytes = m.data[m.vertices: m.vertices + 8 * m.num_vertices]
    hdr = bytearray(m.data[:HDR_SIZE])
    t_off = HDR_SIZE
    v_off = t_off + len(table)
    c_off = v_off + len(vbytes)
    p_off = c_off + len(coll)
    struct.pack_into("<h", hdr, 0x0E, len(new_ps) + len(inner_order))
    struct.pack_into("<5i", hdr, 0x10, v_off, p_off, p_off, t_off, c_off if coll else 0)
    data = bytes(hdr) + table + vbytes + coll + poly_block
    plan = {"lids": lids_new, "inner_order": inner_order, "top_quads": tq, "parapets": parapets, "boxes": boxes,
            "nold_boxes": nold, "table": table}
    return data, plan


def rebuild_instance(m: Model, src_an, plan, ti):
    vs = src_an[0]
    ps = polys_of(m)
    new_ps = list(ps)
    par = plan["parapets"]
    tex = (ps[par[0]][1], ps[par[0]][2])
    for i in plan["lids"]:
        b, along = plan["top_quads"][i]
        new_ps[i] = _flag(make_top(ps[i], b, along, tex, tex_rect(ti, *tex)))
    block = b"".join(new_ps) + b"".join(_flag(reverse_quad(ps[i])) for i in plan["inner_order"])
    hdr = bytearray(m.data[:HDR_SIZE])
    struct.pack_into("<h", hdr, 0x0E, len(new_ps) + len(plan["inner_order"]))
    # same layout as the disc's instance: every offset = 36, polygons right after the header
    return bytes(hdr) + block


# ---------------------------------------------------------------- deck table
def world_pt(o, x, z):
    th = o.yang * 2 * math.pi / 64
    c, s = math.cos(th), math.sin(th)
    return (o.x + c * x + s * z, o.z - s * x + c * z)


def orient(q):
    cx = sum(p[0] for p in q) / 4
    cz = sum(p[1] for p in q) / 4
    def ok(qq):
        return all((qq[(i + 1) % 4][0] - qq[i][0]) * (cz - qq[i][1]) - (qq[(i + 1) % 4][1] - qq[i][1]) * (cx - qq[i][0]) >= 0
                   for i in range(4))
    if ok(q):
        return q
    r = [q[0], q[3], q[2], q[1]]
    if ok(r):
        return r
    raise ValueError("quad not convex: %s" % q)


def deck_table(path, analyses, grow):
    """Deck quads per placement. Across-edges (joints) grow outward along the parapet lines by `grow`; at a piece
    end facing another piece's end, by grow + half the longitudinal gap between them (Driver 1's placements leave
    gaps up to ~170 units), so consecutive pieces overlap. Open ends (no partner within 400) grow by `grow` too."""
    lev, hdr, sp, strad, regions = d1cells.extract(path)
    objs, _refs, _fl = d1cells.unique_objects(hdr, sp, strad, regions)
    pieces = []
    for key, o in sorted(objs.items(), key=lambda kv: (kv[1].model, kv[1].x, kv[1].z)):
        if o.model not in DECK_MODELS:
            continue
        src = INSTANCES.get(o.model, o.model)
        vs = analyses[src][0]
        piece = {"model": o.model, "src": src, "x": o.x, "y": o.y, "z": o.z, "yang": o.yang, "quads": []}
        for _i, b, along in top_quads(analyses[src]):
            w = [world_pt(o, vs[k][0], vs[k][2]) for k in b]
            piece["quads"].append({"w": w, "along": along, "y_top": o.y + TOP_Y})
        pieces.append(piece)
    # piece ends: across edges used by one quad of the piece only
    ends = []
    for n, p in enumerate(pieces):
        cnt = {}
        for qi, q in enumerate(p["quads"]):
            for j in range(4):
                if not q["along"][j]:
                    k = frozenset((tuple(map(round, q["w"][j])), tuple(map(round, q["w"][(j + 1) % 4]))))
                    cnt.setdefault(k, []).append((qi, j))
        for k, uses in cnt.items():
            if len(uses) == 1:
                qi, j = uses[0]
                q = p["quads"][qi]["w"]
                m = ((q[j][0] + q[(j + 1) % 4][0]) / 2, (q[j][1] + q[(j + 1) % 4][1]) / 2)
                o2, o3 = q[(j + 2) % 4], q[(j + 3) % 4]
                mo = ((o2[0] + o3[0]) / 2, (o2[1] + o3[1]) / 2)
                ln = math.dist(m, mo)
                ends.append({"piece": n, "quad": qi, "edge": j, "mid": m, "u": ((m[0] - mo[0]) / ln, (m[1] - mo[1]) / ln)})
    for e in ends:
        best = min((f for f in ends if f["piece"] != e["piece"]), key=lambda f: math.dist(e["mid"], f["mid"]))
        d = math.dist(e["mid"], best["mid"])
        e["partner"] = best["piece"] if d < 400 else None
        e["gap"] = ((best["mid"][0] - e["mid"][0]) * e["u"][0] + (best["mid"][1] - e["mid"][1]) * e["u"][1]) if d < 400 else None
        e["lateral"] = abs((best["mid"][0] - e["mid"][0]) * e["u"][1] - (best["mid"][1] - e["mid"][1]) * e["u"][0]) if d < 400 else None
        e["grow"] = grow + max(0.0, e["gap"] / 2) if e["gap"] is not None else grow
        pieces[e["piece"]]["quads"][e["quad"]].setdefault("edge_grow", {})[e["edge"]] = e["grow"]
    recs = []
    for p in pieces:
        for q in p["quads"]:
            pts = q["w"]
            g = [list(x) for x in pts]
            for j in range(4):
                if q["along"][j]:
                    continue
                amount = q.get("edge_grow", {}).get(j, grow)
                a1, a2 = j, (j + 1) % 4
                for a, other in ((a1, (a1 - 1) % 4), (a2, (a2 + 1) % 4)):
                    dx, dz = pts[a][0] - pts[other][0], pts[a][1] - pts[other][1]
                    ln = math.hypot(dx, dz)
                    g[a][0] += dx / ln * amount
                    g[a][1] += dz / ln * amount
            wi = [(round(x), round(z)) for x, z in orient(g)]
            xs, zs = [c[0] for c in wi], [c[1] for c in wi]
            recs.append((min(xs), max(xs), min(zs), max(zs), *[c for pt in wi for c in pt], q["y_top"], 0))
            q["corners"] = wi
            q["raw"] = [(round(x), round(z)) for x, z in orient(pts)]
    return recs, pieces, objs, ends


def check_table(recs):
    bad, maxedge = 0, 0
    for r in recs:
        q = [(r[4 + 2 * k], r[5 + 2 * k]) for k in range(4)]
        cx, cz = sum(p[0] for p in q) / 4, sum(p[1] for p in q) / 4
        for i in range(4):
            (xi, zi), (xj, zj) = q[i], q[(i + 1) % 4]
            if (xj - xi) * (cz - zi) - (zj - zi) * (cx - xi) < 0:
                bad += 1
            maxedge = max(maxedge, abs(xj - xi), abs(zj - zi))
    return bad, maxedge


# ---------------------------------------------------------------- level assembly
def area_block(lev, sp, a):
    gfx, moff, _m, _amb, msize = sp.areas[a][:5]
    blk = lev.spooled[moff * SECTOR: (moff + msize) * SECTOR]
    tail = blk[(msize - 1) * SECTOR:]
    n = struct.unpack_from("<H", tail, 0)[0]
    ids = list(struct.unpack_from("<%dH" % n, tail, 2))
    p, items = 0, []
    for mid in ids:
        size = struct.unpack_from("<i", blk, p)[0]
        items.append((mid, blk[p + 4: p + 4 + max(size, 0)], size))
        p += 4 + max(size, 0)
    return moff, msize, ids, items, p


def spoolinfo_area_off(raw: bytes, a: int) -> int:
    music = struct.unpack_from("<i", raw, 4)[0]
    return 8 + music + 4 + 16 * a


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--input", default=None)
    ap.add_argument("--out-lev", default=os.path.join(WORK, "var_infra88_miami_decks_v1.lev"))
    ap.add_argument("--out-json", default=os.path.join(WORK, "c277_decks_v1.json"))
    ap.add_argument("--out-bin", default=os.path.join(WORK, "c277_decks_v1.bin"))
    ap.add_argument("--grow", type=int, default=24)
    ap.add_argument("--table-only", action="store_true")
    ap.add_argument("--resident", action="store_true", help="v3: deck models in the in-memory pack; area blocks unchanged "
                    "except their id lists (deck ids -> unused dummy ids >= the pack count)")
    ap.add_argument("--parts", default="tops,inner,boxes", help="bisect: subset of tops,inner,boxes ('' = relocation only)")
    ap.add_argument("--new-flag", default=None, help="subdivision bits of the new polygons, e.g. 0x60 (default: 0x20 tops, outer face's for inner)")
    a = ap.parse_args()
    global PARTS, NEW_FLAG
    PARTS = {x for x in a.parts.split(",") if x}
    NEW_FLAG = int(a.new_flag, 0) & 0x60 if a.new_flag else None
    path = a.input or inputs.path("d1_MIAMI.lev")
    raw = open(path, "rb").read()
    lev = Lev.parse(raw)
    import models as M
    import textures
    ti = textures.TexInfo.parse(lev.loadtime.get(34).data)
    mem, count = M.inmem_models(lev)
    area = M.area_models(lev)
    allm = {**area, **mem}
    analyses = {mid: analyse(allm[mid]) for mid in DECK_SOURCES}

    # ---- deck table
    recs, pieces, objs, ends = deck_table(path, analyses, a.grow)
    bad, maxedge = check_table(recs)
    with open(a.out_bin, "wb") as f:
        f.write(b"C277" + struct.pack("<I", len(recs)))
        for r in recs:
            f.write(struct.pack("<14i", *r))
    joints = [e for e in ends if e["gap"] is not None]
    njoint, gap = len(joints), max(e["gap"] for e in joints)
    for p in pieces:
        for q in p["quads"]:
            q.pop("w", None)
    info = {"bin_format": "u32 'C277', u32 n, n x 14 int32: minx, maxx, minz, maxz, x0, z0, x1, z1, x2, z2, x3, z3, "
                          "y_top (Driver 1 y-down), 0; inside test (xj-xi)*(z-zi) - (zj-zi)*(x-xi) >= 0 for every edge",
            "world": "world = obj + (c*mx + s*mz, my, -s*mx + c*mz), angle = yang * 2pi / 64",
            "deck_models": {}}
    for mid in DECK_SOURCES:
        vs, ps, lids, parapets, top2bot, edges = analyses[mid]
        bot = sorted({vs[k][1] for e in edges for k in e})
        top = sorted({vs[k][1] for k in top2bot})
        widths = [round(min(math.dist((vs[a][0], vs[a][2]), (vs[b][0], vs[b][2])) for b in top2bot.values() if b != a))
                  for a in top2bot.values()]
        info["deck_models"][str(mid)] = {
            "where": "inmem" if mid in mem else "area", "instances": [i for i, s_ in INSTANCES.items() if s_ == mid],
            "lid_quads": len(lids), "outer_parapet_faces": len(parapets), "road_level_y": bot, "parapet_top_y": top,
            "placements": sum(1 for p_ in pieces if p_["src"] == mid)}
    summary_head = {"info": info}
    summary = {**summary_head, "records": len(recs), "orientation_failures": bad, "max_edge": maxedge, "grow": a.grow,
               "top_y_model": TOP_Y, "joint_ends": njoint, "open_ends": len(ends) - njoint, "max_joint_gap_raw": gap,
               "max_joint_overlap_raw": -min(e["gap"] for e in joints), "max_joint_lateral": max(e["lateral"] for e in joints),
               "joints": [{"piece": e["piece"], "partner": e["partner"], "gap": round(e["gap"], 1),
                           "lateral": round(e["lateral"], 1), "grow": round(e["grow"], 1)} for e in joints],
               "pieces": [{k: v for k, v in p.items() if k != "quads"} | {"y_top": p["quads"][0]["y_top"],
                           "quads": [q["corners"] for q in p["quads"]]} for p in pieces]}
    print("deck table: %d records (%d pieces), orientation failures %d, max |edge| %d, joint ends %d, max raw gap %s"
          % (len(recs), len(pieces), bad, maxedge, njoint, None if gap is None else round(gap, 1)))
    if a.table_only:
        json.dump(summary, open(a.out_json, "w"), indent=1)
        return

    # ---- models
    new = {}
    plans = {}
    for mid in DECK_SOURCES:
        new[mid], plans[mid] = rebuild_source(allm[mid], analyses[mid], None, ti)
    for mid, src in INSTANCES.items():
        new[mid] = rebuild_instance(allm[mid], analyses[src], plans[src], ti)
    summary["models"] = {str(mid): {"where": "inmem" if mid in mem else "area", "old_size": len(allm[mid].data),
                                    "new_size": len(new[mid])} for mid in DECK_MODELS}
    summary["boxes"] = {str(mid): plans[mid]["boxes"] for mid in DECK_SOURCES}

    # in-memory pack
    mraw = lev.inmem.get(MODELS).data
    cnt = struct.unpack_from("<i", mraw, 0)[0]
    p, parts = 4, [mraw[:4]]
    for i in range(cnt):
        size = struct.unpack_from("<i", mraw, p)[0]
        body = mraw[p + 4: p + 4 + max(size, 0)]
        p += 4 + max(size, 0)
        if i in new and (i in mem or a.resident):
            if i not in mem and size > 0:
                raise SystemExit("in-memory slot %d not empty" % i)
            body = new[i]
            size = len(body)
        parts.append(struct.pack("<i", size) + body)
    tail = mraw[p:]
    lev.inmem.get(MODELS).data = b"".join(parts) + tail
    changed_inmem = [i for i in new if i in mem or a.resident]

    # area blocks holding spooled deck models: rebuilt and appended at the end of the spooled section
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    used = sorted({s[7] for s in sp.spools.values()} - {255})
    sinfo = bytearray(lev.inmem.get(SPOOLINFO).data)
    spooled = bytearray(lev.spooled)
    moved = []
    if a.resident:
        # v3: deck models resident; area blocks stay byte-identical except the id list: deck ids -> unused dummy ids
        lists = {ar: area_block(lev, sp, ar) for ar in used if sp.areas[ar][4]}
        taken = {i for ar in lists for i in lists[ar][2]} | {o.model for o in objs.values()}
        dummies = iter(i for i in range(cnt, 800) if i not in taken)
        for ar, (moff, msize, ids, items, used_bytes) in lists.items():
            hit = [k for k, i in enumerate(ids) if i in new]
            if not hit:
                continue
            base = (moff + msize - 1) * SECTOR
            swaps = {}
            for k in hit:
                d = next(dummies)
                swaps[ids[k]] = d
                struct.pack_into("<H", spooled, base + 2 + 2 * k, d)
            moved.append({"area": ar, "offset": moff, "sectors": msize, "id_swaps": swaps})
        used = []
    for ar in used:
        moff, msize, ids, items, used_bytes = area_block(lev, sp, ar)
        if msize == 0 or not (set(ids) & set(new)):
            continue
        body = b"".join(struct.pack("<i", len(new[mid]) if mid in new else size)
                        + (new[mid] if mid in new else data) for mid, data, size in items)
        nsec = -(-len(body) // SECTOR) + 1
        if nsec > sp.model_spool_buffer_size:
            raise SystemExit("area %d model block needs %d sectors > model spool buffer %d"
                             % (ar, nsec, sp.model_spool_buffer_size))
        idl = struct.pack("<H", len(ids)) + struct.pack("<%dH" % len(ids), *ids)
        blk = body + bytes((nsec - 1) * SECTOR - len(body)) + idl + bytes(SECTOR - len(idl))
        new_off = len(spooled) // SECTOR
        if new_off + nsec > 0xFFFF:
            raise SystemExit("spooled section too big for u16 offsets")
        spooled += blk
        o = spoolinfo_area_off(sinfo, ar)
        old = struct.unpack_from("<4H8B", sinfo, o)
        if (old[1], old[4]) != (moff, msize):
            raise SystemExit("SPOOLINFO area %d record mismatch" % ar)
        struct.pack_into("<H", sinfo, o + 2, new_off)
        struct.pack_into("<B", sinfo, o + 8, nsec)
        moved.append({"area": ar, "old_offset": moff, "old_sectors": msize, "old_used": used_bytes,
                      "new_offset": new_off, "new_sectors": nsec, "new_used": len(body)})
    lev.inmem.get(SPOOLINFO).data = bytes(sinfo)
    lev.spooled = bytes(spooled)
    summary["area_blocks"] = moved

    # ---- assemble (LOADTIME / tpages byte-identical; INMEMORY grows by whole sectors if needed)
    old_body = lev.inmem.build(keep_declared=True)
    body = lev.inmem.build(keep_declared=False)
    cap = max(lev.sizes["inmem"], align(len(body), SECTOR))
    im = body + bytes(cap - len(body))
    lt = lev.sizes["loadtime_raw"]
    head = bytearray(raw[:SECTOR])
    lt_off, lt_sz, tp_off, tp_sz, im_off, im_sz, sp_off, sp_sz = struct.unpack_from("<8I", raw, 8)
    assert lt_off == SECTOR and tp_off == lt_off + lt_sz and im_off == tp_off + tp_sz and sp_off == im_off + im_sz
    struct.pack_into("<8I", head, 8, lt_off, lt_sz, tp_off, tp_sz, im_off, cap, im_off + cap, len(lev.spooled))
    out = bytes(head) + lt + lev.tpages + im + lev.spooled
    with open(a.out_lev, "wb") as f:
        f.write(out)
    summary["lev"] = {"path": a.out_lev, "size": len(out), "input_size": len(raw), "inmem_cap": [im_sz, cap],
                      "spooled": [sp_sz, len(lev.spooled)], "inmem_models_changed": changed_inmem}
    json.dump(summary, open(a.out_json, "w"), indent=1, default=str)
    print("variant: %s (%d bytes, input %d); INMEMORY %d -> %d; spooled %d -> %d; area blocks %s"
          % (a.out_lev, len(out), len(raw), im_sz, cap, sp_sz, len(lev.spooled), moved))
    for mid in DECK_MODELS:
        print("  model %d %s %d -> %d bytes" % (mid, "inmem" if mid in mem else "area", len(allm[mid].data), len(new[mid])))
    for mid in DECK_SOURCES:
        bx = plans[mid]["boxes"]
        if not bx:
            continue
        print("  model %d boxes +%d (kept %d): max angle err %.2f deg, max end deviation %.0f" %
              (mid, len(bx), plans[mid]["nold_boxes"], max(b["angle_err_deg"] for b in bx), max(b["end_dev"] for b in bx)))


if __name__ == "__main__":
    main()
