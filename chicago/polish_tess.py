"""polish_tess.py - split oversized polygons (Polish, 16.10.; quay_wall).

Switch CHI_POLISH_TESS=MAXSPAN (Driver 1 units, e.g. 1500; off when unset). Driver 1 draws a polygon whose
vertices pass behind the camera stretched across the screen (no near clipping; its near subdivision 0x8003110C
only acts close to the camera and still projects the corners). Driver 2's river quay wall model (1115: two
256 x 7152 quads, 9440 D1 units long) showed as huge grey planes at quay_wall. Such quads (FT4 type 11, GT4
type 21) are cut into strips along their long sides, each at most MAXSPAN long, UVs and normals interpolated
like the corners. City-wide: 35 polygons in 11 models longer than 3000 D2 units.

Runs on the converted (scaled) model data before d1models.convert_models; instances keep their own polygons
(none of the affected models is instanced in Chicago - checked by the caller's stats).
"""
from __future__ import annotations

import math
import os
import struct

from models import Model, POLY_SIZES


def max_span():
    v = os.environ.get("CHI_POLISH_TESS", "")
    return int(v) if v.isdigit() else 0


# C548 (Infrastructure #187 r3 / r4, 20.11.; default OFF): CHI_C548_TRI=MAXEDGE (D1 units, e.g. 1000). The user's stadium ramp
# floor (Chicago model 1118, snaps 6 / 9): flat FT3 floor triangles with ~2400-unit edges right under Tanner. Driver 1 near-splits
# QUADS flagged 0x40 / 0x60 (C67's LQ cave: 4 x 4 + the piece loop that re-splits pieces with a corner off screen and drops the
# ones behind), but a triangle reaches the GPU as one primitive: seen from the on-foot camera ~460 above it, corners behind the
# camera saturate and the PS1 GPU rejects the oversize primitive -> street / sky through the floor (not a piece drop:
# CHI_C70_NEAR has no say). PS1-native fix = level data, every textured triangle (FT3 10 / 20) with an edge above MAXEDGE:
#   1. paired with a neighbour triangle sharing one of its edges (same type / flags / page / texture, same UVs at the shared
#      corners, coplanar, convex union) into ONE quad (FT4 11 / 21, same record size) - no new vertex, no new edge;
#   2. else split into 3 edge quads (v_i, v_i+1, p_i+1, p_i) around a small inner triangle (p_i 85 % of the way to the
#      centroid): every original edge stays whole, the new points are interior and shared by the pieces;
#   unless the model would pass 128 vertices (#186: screen-cache indices >= 132 read garbage) or a new point / inner edge would
#   touch other geometry of the model (coplanar overlays / twins: T-junctions) - then the triangle stays.
# The quads take the quads' near path. Tried and dropped (r3 / r4): 4-way midpoint splits (pieces under a close camera still
# saturate; midpoints ON shared edges = T-junction cracks, white dashes) and a doubled-corner quad (v0 v1 v2 v2: not drawn).
C548_VMAX = 128


def c548_tri():
    v = os.environ.get("CHI_C548_TRI", "")
    return int(v) if v.isdigit() else 0


C548_INNER = 0.85                                # interior points: v_i + 0.85 x (centroid - v_i) -> inner triangle at 15 %


def _split_tri(p: bytes, verts: list, added: list, edge: int):
    """p: one FT3 (type 10 / 20) polygon; returns [p] or 3 edge QUADS (v_i, v_i+1, p_i+1, p_i) + the small inner triangle
    (p0, p1, p2): every original edge stays whole on its quad (no T-junction cracks against the neighbours, #187 r4), the new
    points are interior only and shared by the pieces; the quads take the quads' near path (C67 LQ 4 x 4 + piece loop)."""
    vi = list(p[4:7])
    allv = verts + added
    if max(vi) >= len(allv):
        return [p]
    P = [allv[i] for i in vi]
    if max(math.dist(P[a], P[b]) for a, b in ((0, 1), (1, 2), (2, 0))) <= edge:
        return [p]
    if len(allv) + 3 > C548_VMAX:
        return [p]
    uv = [(p[8 + 2 * k], p[9 + 2 * k]) for k in range(3)]
    c = tuple((P[0][k] + P[1][k] + P[2][k]) / 3 for k in range(3))
    cu = tuple((uv[0][k] + uv[1][k] + uv[2][k]) / 3 for k in range(2))
    ip, iu = [], []
    for k in range(3):
        added.append(_lerp(P[k], c, C548_INNER)); ip.append(len(verts) + len(added) - 1)
        iu.append(_lerp(uv[k], cu, C548_INNER))
    quad_t = 11 if (p[0] & 31) == 10 else 21

    def quad(r, t):                              # ring order 0-1-2-3, the triangle's winding kept
        q = bytearray(p)
        q[0] = (p[0] & 0xE0) | quad_t
        for k in range(4):
            q[4 + k] = r[k]
            q[8 + 2 * k] = max(0, min(255, t[k][0])); q[9 + 2 * k] = max(0, min(255, t[k][1]))
        return bytes(q)
    out = [quad((vi[k], vi[(k + 1) % 3], ip[(k + 1) % 3], ip[k]), (uv[k], uv[(k + 1) % 3], iu[(k + 1) % 3], iu[k])) for k in range(3)]
    inner = bytearray(p)
    inner[4], inner[5], inner[6] = ip
    for k in range(3):
        inner[8 + 2 * k] = max(0, min(255, iu[k][0])); inner[9 + 2 * k] = max(0, min(255, iu[k][1]))
    return out + [bytes(inner)]


def _lerp(a, b, t):
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(a, b))


def _split_quad(p: bytes, t: int, verts: list, span: int):
    """p: one FT4/GT4 polygon (bytes); returns (new polygons, new vertices to append)."""
    vi = list(p[4:8])
    if max(vi) >= len(verts):
        return [p], []
    P = [verts[i] for i in vi]
    if t == 11:
        uv_at = 8
    else:                                   # GT4: v0..v3, n0..n3, uv0..uv3
        uv_at = 12
    uv = [(p[uv_at + 2 * k], p[uv_at + 2 * k + 1]) for k in range(4)]
    d01, d12 = math.dist(P[0], P[1]), math.dist(P[1], P[2])
    # ring 0-1-2-3: split along 1->2 / 0->3 when those are the long sides, else along 0->1 / 3->2
    if d12 >= d01:
        a0, a1, b0, b1 = 0, 3, 1, 2          # strip k: (A_k, B_k, B_k+1, A_k+1) keeps the ring order 0,1,2,3
        L = d12
    else:
        a0, a1, b0, b1 = 0, 1, 3, 2          # strip k: (A_k, A_k+1, B_k+1, B_k) at ring positions 0, 1, 2, 3
        L = d01
    n = math.ceil(L / span)
    if n <= 1:
        return [p], []
    base = len(verts)
    newv, idx = [], {}

    def vid(side, k):
        """vertex index for point k (0..n) on side 'A' (a0->a1) or 'B' (b0->b1)."""
        if (side, k) in idx:
            return idx[(side, k)]
        if k == 0:
            i = vi[a0] if side == "A" else vi[b0]
        elif k == n:
            i = vi[a1] if side == "A" else vi[b1]
        else:
            s0, s1 = (P[a0], P[a1]) if side == "A" else (P[b0], P[b1])
            newv.append(_lerp(s0, s1, k / n))
            i = base + len(newv) - 1
        idx[(side, k)] = i
        return i

    def uvat(side, k):
        u0, u1 = (uv[a0], uv[a1]) if side == "A" else (uv[b0], uv[b1])
        return _lerp(u0, u1, k / n)

    out = []
    for k in range(n):
        # corners in the original ring positions
        corner = {a0: ("A", k), b0: ("B", k), b1: ("B", k + 1), a1: ("A", k + 1)}
        q = bytearray(p)
        for pos in range(4):
            side, kk = corner[pos]
            q[4 + pos] = vid(side, kk)
            u, v = uvat(side, kk)
            q[uv_at + 2 * pos] = max(0, min(255, u))
            q[uv_at + 2 * pos + 1] = max(0, min(255, v))
        out.append(bytes(q))
    if base + len(newv) > 255:               # vertex indices are bytes
        return [p], []
    return out, newv


def _pair_tris(polys: list, verts: list, edge: int):
    """C548 r4: a big triangle (longest edge > edge) and a triangle sharing one of its edges become ONE quad when both have
    the same type / flags / page / texture (bytes 0..3), the same UVs at the shared corners, lie in one plane (normals within
    ~2.5 degrees) and the union is convex: no new vertex and no new edge = no crack (Driver 2's floors often store a quad as
    two triangles). Returns (polygons, pairs merged); the quad takes the first triangle's place."""
    def tri_pts(p):
        return [verts[i] for i in p[4:7]] if max(p[4:7]) < len(verts) else None

    def nrm(P):
        u = [P[1][k] - P[0][k] for k in range(3)]; v = [P[2][k] - P[0][k] for k in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        ln = math.sqrt(sum(c * c for c in n))
        return tuple(c / ln for c in n) if ln else None
    tris = [i for i, p in enumerate(polys) if (p[0] & 31) in (10, 20) and tri_pts(p)]
    used, out, merged = set(), list(polys), 0
    for i in tris:
        if i in used:
            continue
        p = polys[i]; P = tri_pts(p)
        if max(math.dist(P[a], P[b]) for a, b in ((0, 1), (1, 2), (2, 0))) <= edge:
            continue
        n1 = nrm(P)
        best = None
        for j in tris:
            if j == i or j in used or polys[j][:4] != p[:4]:
                continue
            q = polys[j]; Q = tri_pts(q); n2 = nrm(Q)
            if not n1 or not n2 or sum(a * b for a, b in zip(n1, n2)) < 0.999:
                continue
            for e in range(3):                      # edge (a, b) of p, walked b -> a in q (same winding)
                a, b = e, (e + 1) % 3
                for f in range(3):
                    c, d = f, (f + 1) % 3
                    if Q[c] == P[b] and Q[d] == P[a] and q[8 + 2 * c: 10 + 2 * c] == p[8 + 2 * b: 10 + 2 * b]                             and q[8 + 2 * d: 10 + 2 * d] == p[8 + 2 * a: 10 + 2 * a]:
                        best = (j, e, f)
                        break
                if best:
                    break
            if best:
                break
        if not best:
            continue
        j, e, f = best
        q = polys[j]
        a, b, o = e, (e + 1) % 3, (e + 2) % 3     # p: shared edge a-b, own corner o
        x = (f + 2) % 3                            # q: its own corner
        ring = [(p[4 + o], p[8 + 2 * o: 10 + 2 * o]), (p[4 + a], p[8 + 2 * a: 10 + 2 * a]),
                (q[4 + x], q[8 + 2 * x: 10 + 2 * x]), (p[4 + b], p[8 + 2 * b: 10 + 2 * b])]   # o, a, x, b
        R = [verts[r[0]] for r in ring]
        crs = []                                   # convex: all turns the same way around the plane normal
        for k in range(4):
            u = [R[(k + 1) % 4][m] - R[k][m] for m in range(3)]; v = [R[(k + 2) % 4][m] - R[(k + 1) % 4][m] for m in range(3)]
            c3 = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
            crs.append(sum(c3[m] * n1[m] for m in range(3)))
        if not (all(c > 0 for c in crs) or all(c < 0 for c in crs)):
            continue
        quad = bytearray(p[:4] + bytes(len(p) - 4))
        quad[0] = (p[0] & 0xE0) | (11 if (p[0] & 31) == 10 else 21)
        for k, (vi, uv) in enumerate(ring):
            quad[4 + k] = vi
            quad[8 + 2 * k: 10 + 2 * k] = uv
        if len(p) > 16:                            # type 20 / 21: the trailing colour word
            quad[16:20] = p[16:20]
        out[i] = bytes(quad); out[j] = None
        used.update((i, j)); merged += 1
    return [p for p in out if p is not None], merged


def _c548_overlap(parts, allv, oldv, polys):
    """True when the split would touch other geometry of the model: a new (interior) point on an existing polygon edge, or an
    existing vertex on a new inner edge (coplanar overlays / twins through the triangle) - then the triangle stays whole
    (r4: 3 Las Vegas models got T-junctions that way)."""
    def on_seg(p, a, b):
        ab = [b[i] - a[i] for i in range(3)]; L2 = sum(c * c for c in ab)
        if not L2:
            return False
        ap = [p[i] - a[i] for i in range(3)]; t = sum(ap[i] * ab[i] for i in range(3)) / L2
        if not 0.001 < t < 0.999:
            return False
        return sum((ap[i] - t * ab[i]) ** 2 for i in range(3)) < 4
    nv = len(oldv)
    newpts = [allv[i] for i in range(nv, len(allv))]
    old_edges = set()
    for q in polys:
        t = q[0] & 31
        if t not in (10, 11, 20, 21, 22, 23):     # textured types with their corners at +4
            continue
        k = 4 if t in (11, 21, 23) else 3
        idx = [i for i in q[4:4 + k]]
        if max(idx) >= nv:
            continue
        for a in range(k):
            old_edges.add((idx[a], idx[(a + 1) % k]))
    for p in newpts:
        if any(on_seg(p, oldv[a], oldv[b]) for a, b in old_edges):
            return True
    new_edges = set()
    for q in parts:
        k = 4 if (q[0] & 31) in (11, 21) else 3
        idx = list(q[4:4 + k])
        for a in range(k):
            if idx[a] >= nv or idx[(a + 1) % k] >= nv:
                new_edges.add((idx[a], idx[(a + 1) % k]))
    return any(on_seg(v, allv[a], allv[b]) for v in oldv for a, b in new_edges)


def tessellate(data: bytes, span: int, tri: int = 0):
    """One model (own vertices): (new data, number of polygons split) - unchanged when nothing is long.
    tri = C548's triangle edge limit (0 = triangles untouched)."""
    m = Model.parse(-1, data)
    if m.instance_number >= 0 or m.num_polys == 0 or m.vertices <= 0 or m.poly_block >= len(data):
        return data, 0
    verts = [struct.unpack_from("<3h", data, m.vertices + 8 * i) for i in range(m.num_vertices)]
    polys, q = [], m.poly_block
    for _ in range(m.num_polys):
        t = data[q] & 31
        polys.append(bytes(data[q: q + POLY_SIZES[t]]))
        q += POLY_SIZES[t]
    poly_end = q
    newpolys, added, split = [], [], 0
    if tri:                                       # C548 r4: big triangles paired with an edge neighbour into one quad first
        polys, merged = _pair_tris(polys, verts, tri)
        split += merged
    for p in polys:
        t = p[0] & 31
        if tri and t in (10, 20):
            n0 = len(added)
            parts = _split_tri(p, verts, added, tri)
            if len(parts) > 1 and not _c548_overlap(parts, verts + added, verts + added[:n0], polys):
                newpolys += parts
                split += 1
                continue
            del added[n0:]
        if span and t in (11, 21):
            pts = [verts[i] for i in p[4:8] if i < len(verts)]
            if max((math.dist(a, b) for a in pts for b in pts), default=0) > span:
                parts, nv = _split_quad(p, t, verts + added, span)
                if len(parts) > 1:
                    added += nv
                    newpolys += parts
                    split += 1
                    continue
        newpolys.append(p)
    if not split:
        return data, 0
    # rebuild: vertex block grows by the new vertices, polygon block by the new polygons; other blocks shift
    vblock = b"".join(struct.pack("<4h", x, y, z, 0) for x, y, z in verts + added)
    pblock = b"".join(newpolys)
    hdr_fields = {k: struct.unpack_from("<i", data, k)[0] for k in (0x10, 0x14, 0x18, 0x1C, 0x20)}
    v_end = m.vertices + 8 * m.num_vertices
    segs = sorted({off for off in hdr_fields.values() if 0 < off < len(data)} | {m.vertices, m.poly_block})
    pieces, newoff, pos = [], {}, 0x24 if min(segs) >= 0x24 else min(segs)
    head = bytearray(data[:min(segs)])
    out = bytearray(head)
    for k, s in enumerate(segs):
        e = segs[k + 1] if k + 1 < len(segs) else len(data)
        newoff[s] = len(out)
        if s == m.vertices:
            out += vblock + data[v_end:e]
        elif s == m.poly_block:
            out += pblock + data[poly_end:e]
        else:
            out += data[s:e]
        while len(out) % 4:
            out.append(0)
    for k, off in hdr_fields.items():
        if off in newoff:
            struct.pack_into("<i", out, k, newoff[off])
    struct.pack_into("<h", out, 0x0C, len(verts) + len(added))
    struct.pack_into("<h", out, 0x0E, len(newpolys))
    return bytes(out), split


def tessellate_all(models: dict):
    """{index: data} -> ({index: data}, stats). Instances of a tessellated model keep their own polygons."""
    span = max_span()
    tri = c548_tri()
    if not span and not tri:
        return models, {}
    out, split, nm = {}, 0, 0
    for i, d in models.items():
        nd, s = tessellate(d, span, tri)
        out[i] = nd
        if s:
            split += s; nm += 1
    return out, {"tess_polys": split, "tess_models": nm, "c548_tri": tri}
