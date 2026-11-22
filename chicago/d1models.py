"""d1models.py — make Driver 2 model data drawable by Driver 1's renderer.

The MODEL header is the same in both games, but Driver 1's world renderer
(0x80030980) reads the field at +0x1C (Driver 2: point normals) as a polygon
group table, and Driver 2's point normals there crash it.

Group table (decoded from the renderer and LA's models):
    u32 header   ngroups | nmat << 8 | matbytes << 16     nmat = (ngroups - 1) // 3
    matrices     ceil(ngroups / 3) x 24 bytes. Each loads the GTE light matrix
                 (3 plane normals, 4096 = 1.0) and the background colour
                 (3 plane distances). MVMVA gives one value per group; a group
                 is drawn when its value > 0 (back-face culling of whole groups).
    per group    u32 entry   count | subbytes << 8 | polybytes << 16 (10 bits)
                             | light << 26 (3 bits) | absolute << 30 | sorted << 31
                 sub-entries (subbytes / 4) x u32, the LOD thresholds:
                             s16 threshold (drawn if threshold / 2 + value > 0),
                             skip count & 0x1F, skip bytes / 4 << 16, entry bytes << 24
    light   = facing direction in 45 degree steps, added to the model's own
              rotation (absolute: used as is, for roofs and floors)
    sorted  = from this group on, polygons are depth-sorted (one per model)
The polygons must be stored in group order. Instanced models take the group
table (and vertices) from their source model at load time (0x80052434), so an
instance's polygons are put in the same order as its source's.

Ground tiles and other flat-shaded models (shape flags 0x0400 / 0x2000) are
drawn by a different path (0x80027240 ...) that takes type 21 polygons with an
explicit colour + GPU code 0x2C and no group table; both games store them the
same way, so they are kept as is (+0x1C = polygon block, as in Driver 1).
Sprite models (shape flag 0x4000: trees) are kept as is for the same reason.

Converted groups hold polygons with the same facing (normal quantised to
1/32) and get that plane, with the distance of the farthest vertex, so whole
back-facing groups are skipped like in Driver 1 (the per-frame primitive
buffer, 0x1E000 bytes at 0x800513D4, overflows without it downtown). Mixed
groups always pass (zero normal, distance 0x7FFF). Each group has one
sub-entry that always draws. Polygon types 20/21 carry an extra colour word in Driver 2
whose meaning differs in Driver 1, so they become the plain textured types 10/11.
"""
from __future__ import annotations

import math
import struct

from models import Model, POLY_SIZES, HDR_SIZE

VERT_OFF = {8: 1, 9: 1, 10: 4, 11: 4, 20: 4, 21: 4}
SHRINK = {20: 10, 21: 11}          # drop the trailing colour word
MAX_GROUP_POLYS = 255
MAX_GROUP_BYTES = 0x3FC            # 10-bit field, and the sub-entry's byte count / 4 is 8 bits
MAX_GROUPS = 255
ALWAYS = 0x7FFF                    # plane distance that always passes (with a zero normal)
NORMAL_STEPS = 32                  # normal quantisation for grouping (about 1.8 degrees)
PLANE_MARGIN = 4
TILE_FLAGS = 0x0400 | 0x2000       # drawn without a group table


SPRITE_FLAG = 0x4000               # trees: billboard + shadow, drawn by 0x8002C6DC


def is_tile(m: Model) -> bool:
    """M3 Las Vegas: a model flagged 0x2000 alone with textured polygons (10 / 11, Vegas 385) is no ground tile for
    Driver 1: kept as is, the world renderer read its polygon block as a group table (crash 'unknown dispatch' at
    0x80030B5C). Only 0x0400 or 0x2000 with type-21 polygons (every Chicago / Havana tile) stays a tile."""
    if m.shape_flags & 0x0400:
        return True
    if m.shape_flags & 0x2000:
        return all(t == 21 for t in m.poly_types())
    return False


def is_sprite(m: Model) -> bool:
    """Sprite models are drawn by a fixed-layout path (0x8002C6DC) that reads
    the two type-21 polygons at +0 and +0x14 of the polygon block and fixed
    vertices, as stored by both games; they must not be regrouped or shrunk."""
    return bool(m.shape_flags & SPRITE_FLAG)


def split_polys(m: Model):
    out, q = [], m.poly_block
    for _ in range(m.num_polys):
        t = m.data[q] & 31
        size = POLY_SIZES[t]
        rec = m.data[q: q + size]
        if t in SHRINK:
            rec = bytes([(rec[0] & 0xE0) | SHRINK[t]]) + rec[1: POLY_SIZES[SHRINK[t]]]
        out.append(rec)
        q += size
    return out


# CHI_POLISH_SUBDIV (Polish, C40; default "light" since b13, user verdict 13.10.; empty =
# Driver 2's flags unchanged): Driver 1 subdivides polygons flagged 0x20 (near: < 6000 / < 9000
# units, handlers +0x20 / +0x10, routine 0x8003110C) or 0x40 (fixed +0x10 level) in the
# per-object renderer (0x80030B08); the subdivision is the biggest renderer cost in dense
# Chicago. "A,B" clears them on polygons whose longest edge is < A units, makes it the lighter
# fixed level (0x60, as LA's small polygons) below B, and keeps Driver 2's flags above;
# "light" = 0,1000000 (every flagged polygon at the light level). Clearing all flags ("none")
# warped buildings (user) and was dropped.
_SUBDIV = __import__("os").environ.get("CHI_POLISH_SUBDIV", "light").strip()
if _SUBDIV == "light":
    _SUBDIV = "0,1000000"


# CHI_POLISH_SUBDIV_LONG=L (Polish, quay artefact 16.10.; off when unset): models longer than L units (river quay
# walls 1113-1115, 9462 long) keep Driver 2's near flag 0x20 under "light": 0x60 picks the fixed light level
# (handler +0x10) even next to the camera, so their wall strips beside / behind the camera were drawn
# stretched (no near clipping); 0x20 gets the full near subdivision (< 6000 units, handler +0x20) like LA's walls.
_SUBDIV_LONG = int(__import__("os").environ.get("CHI_POLISH_SUBDIV_LONG", "0") or 0)
_SUBDIV_TALL = int(__import__("os").environ.get("CHI_POLISH_SUBDIV_TALL", "0") or 0)   # C67 (Polish 16.10.)


# CHI_POLISH_NEARALL=E (Polish, C45 quay round 3, 16.10.; off when unset): Driver 2 subdivides EVERY textured quad
# near the camera (REDRIVER2 PlotBuildingModelSubdivNxN: 2x2 / 4x4 when diff*4 > minZ-350, sub-quads with
# avg z <= 5 dropped), whatever its flags; Driver 1 only subdivides polygons flagged 0x20 / 0x40. Here every
# polygon whose longest edge is >= E units (all models, also the converter's own: shore walls, far water, the
# water tile) gets the full near flag 0x20 (handler +0x20 below 6000 units) - the D2 rule in D1's terms.
_NEARALL = int(__import__("os").environ.get("CHI_POLISH_NEARALL", "0") or 0)


def polish_nearall(polys, verts):
    out, n = [], 0
    for p in polys:
        t = p[0] & 31
        off = VERT_OFF.get(t)
        if off is not None and t in (9, 11, 21, 10, 20, 8, 22):
            nv = 4 if t in (9, 11, 21) else 3
            pts = [verts[i] for i in p[off:off + nv] if i < len(verts)]
            edge = max((math.dist(a, b) for a in pts for b in pts), default=0)
            if edge >= _NEARALL and (p[0] & 0x60) != 0x20:
                p = bytes([(p[0] & ~0x60) | 0x20]) + p[1:]
                n += 1
        out.append(p)
    return out, n


def polish_subdiv(polys, verts):
    if _NEARALL:
        polys, n = polish_nearall(polys, verts)
        return polys, {"nearall": n}
    if not _SUBDIV:
        return polys, None
    lo, hi = (int(v) for v in _SUBDIV.split(","))
    out, st = [], {"cleared": 0, "light": 0, "kept": 0, "long_kept": 0}
    if _SUBDIV_LONG and verts:
        xs, zs = [v[0] for v in verts], [v[2] for v in verts]
        if max(max(xs) - min(xs), max(zs) - min(zs)) >= _SUBDIV_LONG:
            for p in polys:
                t = p[0] & 31
                if VERT_OFF.get(t) is not None and p[0] & 0x60 == 0x20:
                    st["long_kept"] += 1
            return polys, st
    for p in polys:
        t = p[0] & 31
        off = VERT_OFF.get(t)
        if off is None or not (p[0] & 0x60):
            out.append(p)
            continue
        nv = 4 if t in (9, 11, 21) else 3
        pts = [verts[i] for i in p[off:off + nv] if i < len(verts)]
        edge = max((math.dist(a, b) for a in pts for b in pts), default=0)
        if _SUBDIV_TALL and pts and max(v[1] for v in pts) - min(v[1] for v in pts) >= _SUBDIV_TALL and nv == 4:
            # C67: tall facade quads get the full near subdivision (0x20) like D2 gives every near quad: the
            # light fixed level left large affine triangle seams (diagonal cuts across window grids, user 16.10.)
            b0, k = (p[0] & ~0x60) | 0x20, "tall"
            st[k] = st.get(k, 0) + 1
            out.append(bytes([b0]) + p[1:])
            continue
        if edge < lo:
            b0, k = p[0] & ~0x60, "cleared"
        elif edge < hi:
            b0, k = p[0] | 0x60, "light"
        else:
            b0, k = p[0], "kept"
        st[k] += 1
        out.append(bytes([b0]) + p[1:])
    return out, st


def poly_normal(poly: bytes, verts):
    """Unit normal (x, y, z) in Driver 1's convention (the one its group planes
    use: a face is front-facing while n . camera < n . face), or None."""
    t = poly[0] & 31
    off = VERT_OFF.get(t)
    if off is None:
        return None
    idx = poly[off: off + 3]
    if max(idx) >= len(verts):
        return None
    a, b, c = (verts[i] for i in idx)
    u = [b[k] - a[k] for k in range(3)]
    v = [c[k] - a[k] for k in range(3)]
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    length = math.sqrt(sum(x * x for x in n))
    return None if length == 0 else tuple(x / length for x in n)


def group_key(poly: bytes, verts):
    """(absolute, light index, quantised normal or None), matching Driver 1's
    own data: walls get a light direction in 45 degree steps, roofs and
    floors the absolute light 0."""
    n = poly_normal(poly, verts)
    if n is None:
        return True, 0, None
    q = tuple(round(x * NORMAL_STEPS) for x in n)
    if abs(n[1]) >= 0.7:
        return True, 0, q
    return False, round(math.degrees(math.atan2(-n[2], n[0])) / 45) % 8, q


def plane(q, members, polys, verts):
    """Culling plane (nx, ny, nz, d) for polygons sharing quantised normal q:
    drawn while n . camera < d, with d = the farthest vertex along n."""
    length = math.sqrt(sum(x * x for x in q))
    n = [round(x / length * 4096) for x in q]
    # C345: [:4] also read a triangle's pad byte as a 4th vertex index (any vertex, e.g. 0 = the far side of the model),
    # pushing the plane out by up to the model's size; with CHI_C345_PLANES only the polygon's own 3 / 4 vertices count.
    far = max(sum(n[k] * verts[i][k] for k in range(3))
              for p in members
              for i in polys[p][VERT_OFF[polys[p][0] & 31]:][:(4 if not C345_PLANES or polys[p][0] & 31 in (9, 11, 21) else 3)]
              if i < len(verts))
    d = -(-far // 4096) + PLANE_MARGIN
    return (*n, d) if -32768 < d < 32767 else None


# C70 (16.10.): model id -> model-space y below which a polygon lies wholly under the street at every placement
# (convert.py fills it for the low quay walls). Those polygons go into groups ahead of the 'sorted' group, so
# Driver 1 draws them at the object's depth (behind the road) instead of sorting each one (drawn over the road).
BELOW_Y = {}


# C408 (Infrastructure #138, 14.11.): Driver 2 pushes some models back in the ordering table by their header zBias (byte +7):
# REDRIVER2 draw.c DrawAllBuildings 'plotContext.ot = ot + 8 + max(zBias - 64, 0) * 4' (RenderModel the same). Its flat ground
# floors that lie UNDER other geometry carry it (Las Vegas 895 / 896 = the 5400 quad under the freeway on-ramps, zBias 104; Havana
# 1180; Rio 248 / 876 = the waterfront promenade floors, 90 / 87), so the deck / road tiles over them always win. Driver 1 has no
# zBias (the byte is 0 in all its cities) and sorts every polygon of a converted model by its own depth: those floors drew over the
# ramp decks and road ('see-through ramps / ground'). Driver 1's own tool for ground-level polygons is the unsorted list (groups
# ahead of the 'sorted' group: one per-model list at OT z / 8 + 1024, LA's ground-level polys; C70 uses it): CHI_C408_ZBIAS=1 sends
# every polygon of such a floor there. Floor = zBias > 64, not a tile / sprite, >= C408_UP of its polygon area facing up and every
# vertex within C408_Y of the model's origin height. Level data only (PS1-native). Default OFF.
C408_ZBIAS = __import__("os").environ.get("CHI_C408_ZBIAS", "0") == "1"
C408_UP = float(__import__("os").environ.get("CHI_C408_UP", "0.9") or 0.9)
C408_Y = int(__import__("os").environ.get("CHI_C408_Y", "256") or 256)
ALL_BELOW = -(1 << 30)                 # BELOW_Y value: every polygon of the model is 'below' (unsorted)


def c408_floor(m: Model, src: Model | None = None) -> bool:
    """A Driver 2 flat floor that Driver 2 draws behind other geometry (zBias > 64); see C408_ZBIAS."""
    if m.data[7] <= 64 or is_tile(m) or is_sprite(m) or m.num_polys == 0:
        return False
    g = src or m
    try:
        vs = vertices(g)
        polys = split_polys(m)
    except (struct.error, KeyError):
        return False
    up = tot = 0.0
    for p in polys:
        t = p[0] & 31
        if t not in VERT_OFF:
            continue
        nv = 4 if t in (9, 11, 21) else 3
        idx = [i for i in p[VERT_OFF[t]: VERT_OFF[t] + nv] if i < len(vs)]
        if len(idx) < 3:
            continue
        if any(abs(vs[i][1]) > C408_Y for i in idx):
            return False
        a, b, c = (vs[i] for i in idx[:3])
        u = [b[k] - a[k] for k in range(3)]
        v = [c[k] - a[k] for k in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        ln = math.sqrt(sum(x * x for x in n))
        area = ln * (1.0 if nv == 4 else 0.5)
        tot += area
        if ln and n[1] / ln >= 0.7:
            up += area
    return tot > 0 and up / tot >= C408_UP


def _below(poly, verts, below_y):
    if below_y is None:
        return False
    t = poly[0] & 31
    if t not in VERT_OFF:
        return False
    n = 4 if t in (9, 11, 21) else 3
    idx = [i for i in poly[VERT_OFF[t]: VERT_OFF[t] + n] if i < len(verts)]
    return bool(idx) and all(verts[i][1] >= below_y for i in idx)


# C345 (Infrastructure #112, 11.11.): Driver 2 culls every building polygon on its own (REDRIVER2 draw.c
# PlotBuildingModelSubdivNxN: NCLIP, opz > 0), Driver 1 a whole group by one plane through the group's FARTHEST vertex.
# A group of same-facing polygons on different planes (pillar faces of a gateway, facade steps, El track sides) therefore
# draws the back of its nearer polygons while the camera is between the planes (up to 2539 units, Chicago model 814;
# 3-7 % of the D2 wall polygons, offline band audit devtest/infra112/band.py): walls drawn in front of the camera.
# CHI_C345_PLANES=1 splits each facing bucket into plane clusters (polygons whose planes lie within C345_TOL units),
# each with its own plane = Driver 2's per-polygon back-face rule within C345_TOL + PLANE_MARGIN. When a model would
# need more than C345_BUDGET buckets, the adjacent clusters with the smallest gap are merged first. Level data only
# (Driver 1 cities are not converted), PS1-native. Default OFF.
C345_PLANES = __import__("os").environ.get("CHI_C345_PLANES", "0") == "1"
C345_TOL = int(__import__("os").environ.get("CHI_C345_TOL", "16") or 16)
C345_BUDGET = int(__import__("os").environ.get("CHI_C345_BUDGET", "120") or 120)


def _plane_span(poly, n, verts):
    t = poly[0] & 31
    nv = 4 if t in (9, 11, 21) else 3
    ds = [sum(n[k] * verts[i][k] for k in range(3)) for i in poly[VERT_OFF[t]: VERT_OFF[t] + nv] if i < len(verts)]
    return (min(ds), max(ds)) if ds else (0.0, 0.0)


def c345_split(buckets, polys, verts):
    """{key: members} -> {key + (cluster,): members}: plane clusters per facing bucket (see C345_PLANES)."""
    clusters = {}                                     # key -> [[lo, hi, members], ...] sorted by plane distance
    for key, members in buckets.items():
        q = key[3]
        if q is None:
            clusters[key] = [[0.0, 0.0, list(members)]]
            continue
        ln = math.sqrt(sum(x * x for x in q))
        n = [x / ln for x in q]
        spans = sorted((_plane_span(polys[i], n, verts), i) for i in members)
        cl = []
        for (lo, hi), i in spans:
            if cl and hi - cl[-1][0] <= C345_TOL:
                cl[-1][1] = max(cl[-1][1], hi); cl[-1][2].append(i)
            else:
                cl.append([lo, hi, [i]])
        clusters[key] = cl
    total = sum(len(c) for c in clusters.values())
    while total > C345_BUDGET:                        # merge the cheapest adjacent pair (smallest added band)
        best = None
        for key, cl in clusters.items():
            for j in range(len(cl) - 1):
                cost = cl[j + 1][1] - cl[j][1]
                if best is None or cost < best[0]:
                    best = (cost, key, j)
        if best is None:
            break
        _c, key, j = best
        a, b = clusters[key][j], clusters[key][j + 1]
        clusters[key][j: j + 2] = [[a[0], max(a[1], b[1]), a[2] + b[2]]]
        total -= 1
    out = {}
    for key, cl in clusters.items():
        for j, (_lo, _hi, members) in enumerate(cl):
            out[key + (j,)] = sorted(members)
    return out


def plan_groups(polys, verts, below_y=None):
    """-> (order, groups): order = new polygon order (old indices); groups =
    [(absolute, light, plane or None, count, nbytes, below)]; below groups first (C70). below_y: a y threshold
    (every polygon wholly below it) or a set of polygon indices (C70 round 3: the underground faces only)."""
    buckets = {}
    for i, p in enumerate(polys):
        below = (i in below_y) if isinstance(below_y, (set, frozenset)) else _below(p, verts, below_y)
        buckets.setdefault((not below,) + group_key(p, verts), []).append(i)
    if len(buckets) > MAX_GROUPS // 2:          # too many facings: no culling planes
        merged = {}
        for (above, absolute, light, _q), members in buckets.items():
            merged.setdefault((above, absolute, light, None), []).extend(members)
        buckets = merged
    elif C345_PLANES:
        buckets = c345_split(buckets, polys, verts)
    order, groups = [], []
    for key in sorted(buckets, key=lambda k: (k[0], k[1], k[2], k[3] or ()) + tuple(k[4:])):
        above, absolute, light, q = key[:4]
        members = buckets[key]
        pl = plane(q, members, polys, verts) if q is not None else None
        cur, nbytes = [], 0
        for i in members:
            size = len(polys[i])
            if cur and (len(cur) == MAX_GROUP_POLYS or nbytes + size > MAX_GROUP_BYTES):
                groups.append((absolute, light, pl, len(cur), nbytes, not above))
                order += cur
                cur, nbytes = [], 0
            cur.append(i)
            nbytes += size
        if cur:
            groups.append((absolute, light, pl, len(cur), nbytes, not above))
            order += cur
    if len(groups) > MAX_GROUPS:
        raise ValueError("model needs %d polygon groups (max %d)" % (len(groups), MAX_GROUPS))
    return order, groups


def group_table(groups) -> bytes:
    ng = len(groups)
    nmat = (ng + 2) // 3
    out = bytearray(struct.pack("<I", ng | (max(nmat - 1, 0) << 8) | ((24 * nmat) << 16)))
    for m in range(nmat):
        rows = [g[2] or (0, 0, 0, ALWAYS) for g in groups[3 * m: 3 * m + 3]]
        rows += [(0, 0, 0, ALWAYS)] * (3 - len(rows))
        L = [c for r in rows for c in r[:3]]
        bk = [r[3] for r in rows]
        out += struct.pack("<10h", L[0], L[1], L[2], L[3], L[4], L[5], L[6], L[7], L[8], bk[0])
        out += struct.pack("<2h", bk[1], bk[2])
    first_sorted = next((k for k, g in enumerate(groups) if not g[5]), None)   # C70: below-street groups unsorted
    for k, (absolute, light, _pl, count, nbytes, _below) in enumerate(groups):
        out += struct.pack("<I", count | (4 << 8) | (nbytes << 16) | (light << 26)
                           | (int(absolute) << 30) | ((1 if k == first_sorted else 0) << 31))
        out += struct.pack("<I", min(count, 31) | ((nbytes // 4) << 16) | (4 << 24))
    return bytes(out)


def vertices(m: Model):
    return [struct.unpack_from("<3h", m.data, m.vertices + 8 * i) for i in range(m.num_vertices)]


def rebuild(m: Model, polys, order, table: bytes | None) -> bytes:
    """Rewrite the polygon block in place (it can only shrink) and append the
    group table; table None keeps +0x1C (instances get it from their source)."""
    data = bytearray(m.data)
    block = b"".join(polys[i] for i in order)
    old_end = m.poly_block + sum(POLY_SIZES[m.data[q] & 31] for q in _offsets(m))
    data[m.poly_block: old_end] = block + bytes(old_end - m.poly_block - len(block))
    if table is not None:
        while len(data) % 4:
            data.append(0)
        struct.pack_into("<i", data, 0x1C, len(data))
        data += table
    return bytes(data)


def _offsets(m: Model):
    q = m.poly_block
    for _ in range(m.num_polys):
        yield q
        q += POLY_SIZES[m.data[q] & 31]


def standalone(m: Model, src: Model) -> Model:
    """Copy an instance's source geometry into it (vertices, collision)."""
    coll = b""
    if src.collision_block:
        n = struct.unpack_from("<i", src.data, src.collision_block)[0]
        coll = src.data[src.collision_block: src.collision_block + 4 + 20 * n]
    polys = m.data[m.poly_block: m.poly_block + sum(POLY_SIZES[m.data[q] & 31] for q in _offsets(m))]
    verts = src.data[src.vertices: src.vertices + 8 * src.num_vertices]
    hdr = bytearray(m.data[:HDR_SIZE])
    v_off = HDR_SIZE
    c_off = v_off + len(verts)
    p_off = c_off + len(coll)
    struct.pack_into("<h", hdr, 4, -1)
    struct.pack_into("<h", hdr, 0x0C, src.num_vertices)
    struct.pack_into("<5i", hdr, 0x10, v_off, p_off, p_off, p_off, c_off if coll else 0)
    return Model.parse(m.index, bytes(hdr) + verts + coll + polys)


# C67 (16.10.): the exe's light-handler cave (exe_patches c67) can send 0x20 / 0x40 / 0x60 quads of a Driver 2 city
# to the plain handler too, which reads the screen cache: count every polygon's vertices (default). "plain" = only the
# always-plain polygons (the C45 round 5 rule; for an exe without C67).
import os as _os
TRI_VERTS_ALL = _os.environ.get("CHI_TRI_VERTS", "plain") == "all"


def near_vertex_count(data: bytes) -> bytes:
    """C45 (Infrastructure 16.10.): set the header byte +6 ("tri_verts") so a model's always-plain polygons work
    near the camera. Driver 1's world renderer (0x800307FC) transforms only the first tri_verts vertices into the
    screen-coordinate cache when the object is near (depth - radius < 9000, near level != 0) and the model lacks
    shape flag 0x8000; polygons flagged 0x20 / 0x40 recompute their own vertices (subdivision handlers), but a
    plain one (flags & 0x60 == 0) reads the cache, so a vertex index >= tri_verts gets a stale screen point from
    the previous object: the dark diagonal beams / wedges at the quay (SHOREWALL, tri_verts 0). Driver 2's byte
    means something else; Chicago's models carry 0. Value = highest vertex index of a plain polygon + 1 (with TRI_VERTS_ALL: of any polygon)."""
    m = Model.parse(0, data)
    if m.num_polys == 0 or m.poly_block >= len(data) or is_tile(m) or is_sprite(m):
        return data
    q, mx = m.poly_block, -1
    for _ in range(m.num_polys):
        t = data[q] & 31
        size = POLY_SIZES.get(t)
        if size is None:
            break
        if (TRI_VERTS_ALL or data[q] & 0x60 == 0) and t in VERT_OFF:
            n, o = (4 if t in (9, 11, 21) else 3), VERT_OFF[t]
            mx = max(mx, max(data[q + o: q + o + n]))
        q += size
    if mx < data[6]:
        return data
    b = bytearray(data)
    b[6] = min(255, mx + 1)
    return bytes(b)


def convert_models(models: dict[int, bytes]) -> tuple[dict[int, bytes], dict]:
    """Convert a set of Driver 2 models (index -> data, instances resolved
    within the set). Returns (index -> new data, stats)."""
    import polish_tess                     # CHI_POLISH_TESS=MAXSPAN (Polish, quay_wall): split oversized quads
    models, tstats = polish_tess.tessellate_all(models)
    parsed = {i: Model.parse(i, d) for i, d in models.items()}
    out, plans = {}, {}
    stats = {"models": 0, "groups": 0, "tiles": 0, "sprites": 0, "instances": 0, "deinstanced": 0, **tstats}
    for i, m in parsed.items():
        if is_tile(m) or is_sprite(m):
            data = bytearray(m.data)
            struct.pack_into("<i", data, 0x1C, m.poly_block)
            if _NEARALL and is_tile(m) and m.poly_block < len(data):   # flag byte only, in place
                try:
                    vs = vertices(m)
                except struct.error:              # tiles without own corner vertices: unchanged
                    vs = []
                q = m.poly_block
                for _ in range(m.num_polys):
                    size = POLY_SIZES[data[q] & 31]
                    fixed, _ = polish_nearall([bytes(data[q:q + size])], vs)
                    data[q] = fixed[0][0]
                    q += size
            out[i] = bytes(data)
            stats["sprites" if is_sprite(m) and not is_tile(m) else "tiles"] += 1
            continue
        if m.num_polys == 0 or m.instance_number >= 0 and m.instance_number != i:
            continue
        polys = split_polys(m)
        polys, sst = polish_subdiv(polys, vertices(m))
        if sst:
            for k, v in sst.items():
                stats["subdiv_" + k] = stats.get("subdiv_" + k, 0) + v
        order, groups = plan_groups(polys, vertices(m), BELOW_Y.get(i))
        plans[i] = (order, [len(polys[k]) for k in order])
        out[i] = rebuild(m, polys, order, group_table(groups))
        if m.shape_flags & 0x2000:                  # M3 Vegas 385 (see is_tile): no tile path for its group table
            out[i] = struct.pack("<H", struct.unpack_from("<H", out[i], 0)[0] & ~0x2000) + out[i][2:]
        stats["models"] += 1
        stats["groups"] += len(groups)
    for i, m in parsed.items():
        if i in out:
            continue
        if m.num_polys == 0:
            out[i] = m.data
            continue
        src = m.instance_number
        polys = split_polys(m)
        if _SUBDIV and src in parsed:
            polys, _ = polish_subdiv(polys, vertices(parsed[src]))
        plan = plans.get(src)
        if plan and len(polys) == len(plan[0]) and [len(polys[k]) for k in plan[0]] == plan[1]:
            out[i] = rebuild(m, polys, plan[0], None)
            stats["instances"] += 1
            continue
        if src not in parsed:
            raise ValueError("model %d instances %d, which is not in the set" % (i, src))
        alone = standalone(m, parsed[src])
        polys, _ = polish_subdiv(split_polys(alone), vertices(alone))
        order, groups = plan_groups(polys, vertices(alone), BELOW_Y.get(i))
        out[i] = rebuild(alone, polys, order, group_table(groups))
        stats["deinstanced"] += 1
    return out, stats


# C429 / C432 (Infrastructure #143 helper, 14.11.; default OFF, level data only = PS1-native). Driver 1's world renderer
# (0x800307FC) draws a polygon WHOLE unless it is flagged 0x20 / 0x40 / 0x60: no near clipping, no behind-the-camera test
# (NOTES C66 / C255 (B)). A plain polygon crossing the camera plane is GTE-saturated (SZ 0 -> divide overflow -> SX/SY =
# OF + 2 x view x/y, clamped +-1024): too large -> the GPU rejects it (C429: fence / base bottoms near the camera missing =
# 'see-through'), else drawn as a huge flat quad; a plain polygon wholly BEHIND the camera that passes the group plane
# (double-sided fences: one of the twin faces always does) is drawn the same way over the screen (C432: chain-link
# 'in front of the camera'). Flagged polygons near the camera (depth - radius < 9000) go to the 2 x 2 / 4 x 4 handlers,
# whose piece loop 0x80030C20 drops pieces with avg SZ / 2 < 32 and re-splits pieces with a corner off screen = Driver 2's
# rule (REDRIVER2 draw.c PlotBuildingModelSubdivNxN subdivides EVERY near quad, NCLIP per polygon; tile.c drawMesh drops
# pieces with z <= 5). Driver 2's data leaves ~15 % of Chicago's object polygons unflagged (fences 774 / 977, barrier bases
# 767 / 769, TLIGHT01, FENCE_TASTIC ...) because Driver 2 does not need the flag. Applied after convert_models to the
# models PLACED in the world (convert.py sets C43X_PLACED; car / pedestrian / cutscene models are left alone):
#   CHI_C432_NEAR=1: plain textured polygons that have a reverse twin (same vertex positions) in the model.
#   CHI_C429_NEAR=1: plain textured polygons whose lowest vertex is within CHI_C429_GROUND (300) of the model origin
#                    (barrier bases + their tops, fence / gate bands, walls / props standing on the street); =all: every plain one.
#   CHI_C429_FLAG / CHI_C432_FLAG: 0x60 (default: the 'light' level as CHI_POLISH_SUBDIV, C67's LQ cave applies Driver 2's
#                    near rule) or 'full' = 0x20 (4 x 4 below 6000).
_C432 = _os.environ.get("CHI_C432_NEAR", "0")
_C429 = _os.environ.get("CHI_C429_NEAR", "0")
_C429_GROUND = int(_os.environ.get("CHI_C429_GROUND", "300") or 300)
_FLAG = {"full": 0x20, "0x20": 0x20, "32": 0x20}
_C432_FLAG = _FLAG.get(_os.environ.get("CHI_C432_FLAG", ""), 0x60)
_C429_FLAG = _FLAG.get(_os.environ.get("CHI_C429_FLAG", ""), 0x60)
C43X_ON = _C432 == "1" or _C429 in ("1", "all")
C43X_PLACED: set = set()
# #150 (15.11.): models Driver 1 draws as EVENTS (DrawEvents FUN_80031AE0 -> FUN_8002E6B8) are never flagged: that drawer
# indexes its handler / size tables (0x80089FFC / 0x80089F1C) with the WHOLE type byte (no & 31, unlike the world renderer),
# so a 0x60-flagged polygon (type 0x6A) jumped to data 0x00DB00DA = DISPATCH FATAL (probe-53 gate i144_m7: M7's LORRY trucks,
# 2/2). Names = every model our plugins hand to DrawEvents (u2_trucks LORRY, c240 ELTRAIN, u2_events2 TRAIN / DETONATOR /
# CHOPPER*) + the C235 / C240 stand-ins (FRAME / HUB / CAR / FERRY / BOAT01) for safety. convert.py removes them from
# C43X_PLACED by name.
C43X_EVENT_NAMES = {"LORRY", "ELTRAIN", "TRAIN", "DETONATOR", "CHOPPERCLEAN", "CHOPPERDAM", "FRAME", "HUB", "CAR", "FERRY",
                    "BOAT01"}


def c43x_near(polys, verts):
    """-> (polys, {'c432': n, 'c429': n}): plain textured polygons near the street / double-sided get a subdivision flag."""
    keys, info = {}, []
    for p in polys:
        t = p[0] & 31
        if t not in (10, 11) or p[0] & 0x60:
            info.append(None)
            continue
        idx = list(p[4:4 + (4 if t == 11 else 3)])
        if max(idx) >= len(verts):
            info.append(None)
            continue
        key = frozenset(verts[i] for i in idx)
        keys[key] = keys.get(key, 0) + 1
        info.append((key, idx))
    out, st = [], {"c432": 0, "c429": 0}
    for p, it in zip(polys, info):
        fl = None
        if it is not None:
            key, idx = it
            if _C432 == "1" and keys[key] > 1:
                fl, which = _C432_FLAG, "c432"
            elif _C429 in ("1", "all"):
                if _C429 == "all" or max(verts[i][1] for i in idx) >= -_C429_GROUND:
                    fl, which = _C429_FLAG, "c429"
        if fl is None:
            out.append(p)
            continue
        out.append(bytes([(p[0] & ~0x60) | fl]) + p[1:])
        st[which] += 1
    return out, st


def c43x_apply(conv: dict, placed=None):
    """C429 / C432 on converted models (flag bits of the polygon type byte only, in place; group tables unchanged)."""
    placed = C43X_PLACED if placed is None else placed
    parsed = {i: Model.parse(i, d) for i, d in conv.items()}
    out, st = dict(conv), {"models": 0, "c432": 0, "c429": 0}
    for i, m in parsed.items():
        if i not in placed or m.num_polys == 0 or is_tile(m) or is_sprite(m):
            continue
        src = parsed.get(m.instance_number) if m.instance_number >= 0 and m.instance_number != i else m
        if src is None:
            continue
        try:
            verts = vertices(src)
            offs = list(_offsets(m))
        except (struct.error, KeyError):
            continue
        polys = [m.data[q: q + POLY_SIZES[m.data[q] & 31]] for q in offs]
        new, s2 = c43x_near(polys, verts)
        if not (s2["c432"] or s2["c429"]):
            continue
        data = bytearray(m.data)
        for q, p in zip(offs, new):
            data[q] = p[0]
        out[i] = bytes(data)
        st["models"] += 1
        st["c432"] += s2["c432"]
        st["c429"] += s2["c429"]
    return out, st
