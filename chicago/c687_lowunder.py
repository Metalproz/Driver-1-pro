"""C687 (Infrastructure #240, 26.11.; user probe 61: 'the undersides of buses and trucks don't have good quality in the
further-distance poly version, they look weird'): the specials' LOW (far) model underside drawn like the near one.

Cause: every special's low model is Driver 2's own low model (the same polygons / UNDER texture REDRIVER2 draws past
CAR_LOD_SWITCH_DISTANCE, cars.c DrawCar -> NewLowCarModel): its whole floor is ONE textured rectangle (2 FT3 triangles) that
stretches the city's shared car UNDER (32 x 64, made for a ~4.5 m car) once over the vehicle's full length. The near (clean)
model tiles the same UNDER in 5-8 sections along the floor (half / mirrored copies, Driver 2's own UVs). On a car the far
stretch is ~1.5 x; on a bus / truck (floors of 1050 - 2050 units) it is 2.5 - 4 x lengthwise: big blurred blobs instead of
the near model's chassis pattern, and a visible jump at the LOD switch.

Fix (CHI_C687=1 at the package build, default OFF; PS1-native data): in every specials asset (specials_<day|night>.bin,
specials_xd_<day|night>.bin of the 4 Driver 2 cities = the regional specials and every ALL BUSES vehicle on all 8 maps) the
low model's floor is cut along the near model's own UNDER section borders (z, and x only where one quad cannot follow the
near mapping) and every piece gets the near model's UVs at its corners (the clean model's UNDER triangles' affine u / v
evaluated there) -> the far floor shows the near floor's UNDER layout. Same texture, page, CLUT and UV box (C659's retarget
+ box scaling and C637's slot remap work unchanged); the floor's own plane, outline, winding and tail bytes; low model
+N vertices, floor polygons 1-8 -> FT4 / FT3 pieces. A low model whose floor cannot be rebuilt is left unchanged.
Usage: python c687_lowunder.py IN.bin [OUT.bin]   (report per entry)
"""
from __future__ import annotations

import os
import struct

PS = [8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24] + [0] * 8
HDR = "<3hBB4h5i"
MAX_NV = 128            # Driver 1's per-car vertex buffers (0x400 B = 128 vertices); every low model stays below
MAX_PIECES = 40
RDEPTH = int(os.environ.get("CHI_C687_RDEPTH", "2"))   # refine: halve a piece at most this often
RTOL = float(os.environ.get("CHI_C687_RTOL", "6"))     # refine only pieces off by more than this (texels)
TOL = float(os.environ.get("CHI_C687_TOL", "3"))   # texels: one piece must follow the near mapping within this


def _polys(m):
    nv, npol = struct.unpack_from("<hh", m, 12)
    vo, po = struct.unpack_from("<ii", m, 16)
    V = [struct.unpack_from("<3h", m, vo + 8 * i) for i in range(nv)]
    out, q = [], po
    for i in range(npol):
        t = m[q] & 31
        sz = PS[t]
        if not sz:
            raise ValueError("poly type %d" % t)
        rec = dict(i=i, t=t, q=q, sz=sz, page=None, tex=None, vi=[], uv=[])
        if t in (20, 21, 22, 23):
            rec["page"], rec["tex"] = m[q + 1], m[q + 2] | (m[q + 3] << 8)
            k = 4 if t & 1 else 3
            rec["vi"] = list(m[q + 4:q + 4 + k])
            uo = 8 if t <= 21 else 12
            rec["uv"] = [(m[q + uo + 2 * c], m[q + uo + 2 * c + 1]) for c in range(k)]
        elif t in (0, 8, 16, 18):
            rec["vi"] = list(m[q + 1:q + 4])
        elif t in (1, 17, 19):
            rec["vi"] = list(m[q + 4:q + 8])
        out.append(rec)
        q += sz
    return V, out, po, q


def _normal(V, vi):
    a, b, c = (V[k] for k in vi[:3])
    ax, ay, az = (b[j] - a[j] for j in range(3))
    bx, by, bz = (c[j] - a[j] for j in range(3))
    n = (ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx)
    l = (n[0] ** 2 + n[1] ** 2 + n[2] ** 2) ** 0.5 or 1.0
    return n[0] / l, n[1] / l, n[2] / l


def _pnormal(V, vi):
    """a polygon's normal by Newell's method (fit_model quads can start with a collinear / thin corner triangle)"""
    n = [0.0, 0.0, 0.0]
    for k in range(len(vi)):
        a, b = V[vi[k]], V[vi[(k + 1) % len(vi)]]
        n[0] += (a[1] - b[1]) * (a[2] + b[2])
        n[1] += (a[2] - b[2]) * (a[0] + b[0])
        n[2] += (a[0] - b[0]) * (a[1] + b[1])
    l = (n[0] ** 2 + n[1] ** 2 + n[2] ** 2) ** 0.5
    return (n[0] / l, n[1] / l, n[2] / l) if l else (0.0, 0.0, 0.0)


def _tris(p):
    vi, uv = p["vi"], p["uv"]
    if len(vi) == 4:          # ring order (0,1,2) + (0,2,3) (fit_model / Driver 1)
        return [((vi[0], vi[1], vi[2]), (uv[0], uv[1], uv[2]) if uv else None),
                ((vi[0], vi[2], vi[3]), (uv[0], uv[2], uv[3]) if uv else None)]
    return [(tuple(vi), tuple(uv) if uv else None)]


def _affine(V, tri, uv):
    """(u, v) as affine functions of (x, z) over the triangle: f(x, z) and its barycentric test"""
    (x0, z0), (x1, z1), (x2, z2) = ((V[k][0], V[k][2]) for k in tri)
    d = (x1 - x0) * (z2 - z0) - (x2 - x0) * (z1 - z0)
    if abs(d) < 1e-6:
        return None

    def bary(x, z):
        w1 = ((x - x0) * (z2 - z0) - (x2 - x0) * (z - z0)) / d
        w2 = ((x1 - x0) * (z - z0) - (x - x0) * (z1 - z0)) / d
        return 1 - w1 - w2, w1, w2

    def f(x, z):
        w = bary(x, z)
        return (sum(w[k] * uv[k][0] for k in range(3)), sum(w[k] * uv[k][1] for k in range(3)))
    return f, bary


def _under_key(V, polys):
    """(page, tex) of the clean model's floor texture: down-facing textured polygons near the bottom, largest area"""
    ys = [v[1] for v in V]
    ymin, ymax = min(ys), max(ys)
    area = {}
    for p in polys:
        if p["page"] is None or len(p["vi"]) < 3:
            continue
        n = _pnormal(V, p["vi"])
        cy = sum(V[k][1] for k in p["vi"]) / len(p["vi"])
        if abs(n[1]) > 0.85 and cy > ymax - 0.3 * (ymax - ymin):
            xs = [V[k][0] for k in p["vi"]]; zs = [V[k][2] for k in p["vi"]]
            area[(p["page"], p["tex"])] = area.get((p["page"], p["tex"]), 0) + (max(xs) - min(xs)) * (max(zs) - min(zs))
    return max(area, key=area.get) if area else None


def _area2(P):
    """twice the signed x / z area of a polygon [(x, y, z), ..]"""
    return sum(P[i][0] * P[(i + 1) % len(P)][2] - P[(i + 1) % len(P)][0] * P[i][2] for i in range(len(P)))


def _hull(pts):
    pts = sorted(set(pts), key=lambda p: (p[0], p[2]))
    if len(pts) < 3:
        return pts

    def cr(o, a, b):
        return (a[0] - o[0]) * (b[2] - o[2]) - (a[2] - o[2]) * (b[0] - o[0])
    lo, up = [], []
    for p in pts:
        while len(lo) >= 2 and cr(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(up) >= 2 and cr(up[-2], up[-1], p) <= 0:
            up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]


def _clip(P, axis, c, keep_ge):
    """Sutherland-Hodgman: the part of convex polygon P with coord[axis] >= c (keep_ge) or <= c; y interpolated"""
    out = []
    for i in range(len(P)):
        a, b = P[i], P[(i + 1) % len(P)]
        ia = (a[axis] >= c) if keep_ge else (a[axis] <= c)
        ib = (b[axis] >= c) if keep_ge else (b[axis] <= c)
        if ia:
            out.append(a)
        if ia != ib:
            t = (c - a[axis]) / (b[axis] - a[axis])
            out.append(tuple(a[k] + t * (b[k] - a[k]) for k in range(3)))
    return out


def fix_low(clean: bytes, low: bytes, tol: float = None):
    """-> (new low bytes or None, note)"""
    tol = TOL if tol is None else tol
    CV, CP, _, _ = _polys(clean)
    key = _under_key(CV, CP)
    if key is None:
        return None, "no clean UNDER"
    LV, LP, lpo, lend = _polys(low)
    floor = [p for p in LP if (p["page"], p["tex"]) == key and len(p["vi"]) >= 3 and abs(_pnormal(LV, p["vi"])[1]) > 0.85]
    if not floor:
        return None, "low has no UNDER floor"
    sign = _pnormal(LV, floor[0]["vi"])[1]
    if any((_pnormal(LV, p["vi"])[1] > 0) != (sign > 0) for p in floor):
        return None, "low floor polygons face both ways"
    # the floor as convex polygons (x / z, 3D points): one hull if the union is convex, else its own polygons
    tris = [[LV[k] for k in tri] for p in floor for tri, _ in _tris(p)]
    tot = sum(abs(_area2(t)) for t in tris)
    H = _hull([v for t in tris for v in t])
    polys3 = [H] if abs(abs(_area2(H)) - tot) <= 0.01 * tot else [[LV[k] for k in p["vi"]] for p in floor]
    # the near (clean) model's floor: every polygon facing like the UNDER floor in the bottom part of the model, with its
    # texture (or flat colour) and affine UV map; a point takes the LOWEST one covering it (what you see from below)
    ys_ = [v[1] for v in CV]
    ylo = max(ys_) - 0.5 * (max(ys_) - min(ys_))
    usign = None
    for p in CP:
        if (p["page"], p["tex"]) == key and abs(_pnormal(CV, p["vi"])[1]) > 0.85:
            usign = _pnormal(CV, p["vi"])[1] > 0
            break
    T, cut_x, cut_z, boxes = [], set(), set(), {}
    for p in CP:
        if len(p["vi"]) < 3 or max(p["vi"]) >= len(CV):
            continue
        n = _pnormal(CV, p["vi"])
        cy = sum(CV[k][1] for k in p["vi"]) / len(p["vi"])
        if abs(n[1]) <= 0.85 or (n[1] > 0) != usign or cy < ylo:
            continue
        if p["page"] is not None:
            k_ = (p["page"], p["tex"])
            b_ = boxes.setdefault(k_, [255, 0, 255, 0])
            for u, v in p["uv"]:
                b_[0] = min(b_[0], u); b_[1] = max(b_[1], u); b_[2] = min(b_[2], v); b_[3] = max(b_[3], v)
        elif p["t"] in (0, 1):
            k_ = ("flat", bytes(clean[p["q"] + 4:p["q"] + 8]) if p["t"] == 0 else bytes(clean[p["q"] + 8:p["q"] + 12]))
        else:
            continue
        for tri, uv in _tris(p):
            a = _affine(CV, tri, uv if uv else ((0, 0),) * 3)
            if a:
                T.append((a[0], a[1], k_, tuple(CV[k][1] for k in tri)))
            for k in tri:
                cut_x.add(CV[k][0]); cut_z.add(CV[k][2])
    if not any(t[2] == key for t in T):
        return None, "clean UNDER has no triangles"

    def at(x, z):
        """(key, f) of the lowest near floor polygon covering (x, z), (None, None) = a hole"""
        cand = []
        for f, bary, k_, ty in T:
            w = bary(x, z)
            if min(w) >= -0.003:                     # the point's own height on that polygon decides the layer
                cand.append((min(w), w[0] * ty[0] + w[1] * ty[1] + w[2] * ty[2], k_, f))
        if not cand:
            return None, None
        ymax = max(c[1] for c in cand)           # the lowest layer; in it the polygon the point is deepest inside
        best = max((c for c in cand if c[1] >= ymax - 4), key=lambda c: c[0])
        return best[2], best[3]

    def uv_in(x, z, sx, sz, k_):
        """the near mapping of texture k_ at (x, z); the triangle is picked a few units towards the piece's inside"""
        l = (sx * sx + sz * sz) ** 0.5
        if l > 0:
            sx, sz = sx / l, sz / l
        f = None
        for d in [3] + [3 + 8 * k for k in range(1, 60)]:
            px, pz = x + d * sx, z + d * sz
            kk, ff = at(px, pz)
            if kk == k_:
                f = ff
                break
            if l == 0:
                break
        if f is None:                               # nearest triangle of that texture (largest min barycentric)
            bd = None
            for f2, bary, k2, _ in T:
                if k2 == k_:
                    m_ = min(bary(x + 3 * sx, z + 3 * sz))
                    if bd is None or m_ > bd:
                        f, bd = f2, m_
        u, v = f(x, z)
        b_ = boxes[k_]
        return (min(max(u, b_[0]), b_[1]), min(max(v, b_[2]), b_[3]))

    def err(Q, k_):
        """max texel error of a piece drawn as the GPU would (fan triangles from corner 0) vs the near mapping"""
        if not isinstance(k_, tuple) or k_[0] == "flat":
            return 0.0
        cx = sum(v[0] for v in Q) / len(Q); cz = sum(v[2] for v in Q) / len(Q)
        uv = [uv_in(v[0], v[2], cx - v[0], cz - v[2], k_) for v in Q]
        e = 0.0
        for i in range(1, len(Q) - 1):
            tri = [Q[0], Q[i], Q[i + 1]]
            for w in ((1 / 3, 1 / 3, 1 / 3), (0.6, 0.2, 0.2), (0.2, 0.6, 0.2), (0.2, 0.2, 0.6)):
                x = sum(w[j] * tri[j][0] for j in range(3)); z = sum(w[j] * tri[j][2] for j in range(3))
                kk, f = at(x, z)
                if kk != k_:
                    continue
                want = f(x, z)
                got = [w[0] * uv[0][c] + w[1] * uv[i][c] + w[2] * uv[i + 1][c] for c in range(2)]
                e = max(e, abs(got[0] - want[0]), abs(got[1] - want[1]))
        return e

    def keyof(xa, xb, za, zb):
        from collections import Counter
        c = Counter(at(xa + fx * (xb - xa), za + fz * (zb - za))[0] for fx in (0.2, 0.5, 0.8) for fz in (0.2, 0.5, 0.8))
        return c.most_common(1)[0][0]

    def merge(vals, lo, hi, gap):
        out = [lo]
        for c in sorted(vals):
            if c - out[-1] >= gap and hi - c >= gap:
                out.append(c)
        out.append(hi)
        return out
    allv = [v for P in polys3 for v in P]
    xl, xr = min(v[0] for v in allv), max(v[0] for v in allv)
    z0, z1 = min(v[2] for v in allv), max(v[2] for v in allv)
    zc = merge(cut_z, z0, z1, 40)
    xc = merge(cut_x, xl, xr, 40)
    pieces = []

    def refine(Q, k_, depth):
        """split a piece at its z (then x) middle while it cannot follow the near mapping"""
        if depth >= RDEPTH or err(Q, k_) <= max(tol, RTOL):
            pieces.append((Q, k_))
            return
        xs_ = [v[0] for v in Q]; zs_ = [v[2] for v in Q]
        axis = 2 if (max(zs_) - min(zs_)) >= (max(xs_) - min(xs_)) else 0
        vals = zs_ if axis == 2 else xs_
        m_ = (min(vals) + max(vals)) / 2
        for half in (_clip(Q, axis, m_, False), _clip(Q, axis, m_, True)):
            if len(half) >= 3 and abs(_area2(half)) >= 1:
                refine(half, k_, depth + 1)
    for P in polys3:
        for a in range(len(zc) - 1):
            za, zb = zc[a], zc[a + 1]
            S = _clip(_clip(P, 2, za, True), 2, zb, False)
            if len(S) < 3 or abs(_area2(S)) < 1:
                continue
            sx0, sx1 = min(v[0] for v in S), max(v[0] for v in S)
            xs = [sx0] + [c for c in xc if sx0 + 20 < c < sx1 - 20] + [sx1]
            ks = [keyof(xs[i], xs[i + 1], za, zb) for i in range(len(xs) - 1)]
            i = 0
            while i < len(xs) - 1:
                j = i + 1
                while j < len(xs) - 1 and ks[j] == ks[i]:
                    Qm = _clip(_clip(S, 0, xs[i], True), 0, xs[j + 1], False)
                    if err(Qm, ks[i]) > tol:
                        break
                    j += 1
                Q = S if (i == 0 and j == len(xs) - 1) else _clip(_clip(S, 0, xs[i], True), 0, xs[j], False)
                if len(Q) >= 3 and abs(_area2(Q)) >= 1:
                    refine(Q, ks[i], 0)
                i = j
    # vertices: the low model's own where a piece corner is one, else new ones (rounded, shared)
    NV = list(LV)

    def vid(p):
        r = (int(round(p[0])), int(round(p[1])), int(round(p[2])))
        for k in range(len(NV)):
            if abs(NV[k][0] - r[0]) <= 1 and abs(NV[k][1] - r[1]) <= 1 and abs(NV[k][2] - r[2]) <= 1:
                return k
        NV.append(r)
        return len(NV) - 1
    f0 = floor[0]
    tail = low[f0["q"] + 16:f0["q"] + 20]          # FT3 / FT4 tail word (the low floor's first polygon)
    b0 = low[f0["q"]] & ~31
    code = 0x1B                                     # flat polygons: the low model's own flat code byte
    for P_ in LP:
        if P_["t"] == 0:
            code = low[P_["q"] + 7]
            break
    out_polys = []
    nflat = 0
    for Q, k_ in pieces:
        k = 0                                       # no collinear corners (Driver 1 culls a quad by (v0, v1, v3))
        while k < len(Q) and len(Q) > 3:
            a_, b_, c_ = Q[k - 1], Q[k], Q[(k + 1) % len(Q)]
            cr = (b_[0] - a_[0]) * (c_[2] - a_[2]) - (b_[2] - a_[2]) * (c_[0] - a_[0])
            ln = ((c_[0] - a_[0]) ** 2 + (c_[2] - a_[2]) ** 2) ** 0.5 or 1.0
            if abs(cr) / ln < 1.0:
                Q = Q[:k] + Q[k + 1:]
            else:
                k += 1
        cx = sum(v[0] for v in Q) / len(Q); cz = sum(v[2] for v in Q) / len(Q)
        textured = isinstance(k_, tuple) and k_[0] != "flat"
        ids = [vid(v) for v in Q]
        uvs = [uv_in(v[0], v[2], cx - v[0], cz - v[2], k_) if textured else (0, 0) for v in Q]
        k = 0                                       # corners that rounded onto the same vertex
        while k < len(ids) and len(ids) > 3:
            if ids[k] == ids[(k + 1) % len(ids)]:
                del ids[k]; del uvs[k]
            else:
                k += 1
        if len(set(ids)) < 3:
            continue
        if (_pnormal(NV, ids)[1] > 0) != (sign > 0):
            ids = ids[::-1]; uvs = uvs[::-1]
        if textured:
            head = bytes([k_[0], k_[1] & 255, k_[1] >> 8])
        else:
            col = (k_[1][:3] if k_ else bytes(3)) + bytes([code])   # a hole (open wheel arch): black like the near arch
        while len(ids) >= 3:                        # fan: quads (0, 1, 2, 3), the rest again from corner 0
            g = 4 if len(ids) >= 4 else 3
            vi = ids[:g]; uv = uvs[:g]
            uvb = b"".join(bytes((int(round(u)), int(round(v)))) for u, v in uv)
            if not textured:
                nflat += 1
                if g == 4:
                    out_polys.append(bytes([b0 | 1, 0, 0, 0]) + bytes(vi) + col)
                else:
                    out_polys.append(bytes([b0 | 0]) + bytes(vi) + col)
            elif g == 4:
                out_polys.append(bytes([b0 | 21]) + head + bytes(vi) + uvb + tail)
            else:
                out_polys.append(bytes([b0 | 20]) + head + bytes(vi) + bytes(1) + uvb + bytes(2) + tail)
            ids = [ids[0]] + ids[g - 1:]; uvs = [uvs[0]] + uvs[g - 1:]
    if len(NV) > MAX_NV:
        return None, "vertices %d > %d" % (len(NV), MAX_NV)
    if len(out_polys) > MAX_PIECES:
        return None, "too many floor polygons (%d)" % len(out_polys)
    h = list(struct.unpack_from(HDR, low, 0))
    nv0, vo = h[7], h[9]
    add = 8 * (len(NV) - nv0)
    first = min(p["i"] for p in floor)
    fl_i = {p["i"] for p in floor}
    body = bytearray()
    for p in LP:
        if p["i"] in fl_i:
            if p["i"] == first:
                body += b"".join(out_polys)
            continue
        body += low[p["q"]:p["q"] + p["sz"]]
    npol = len(LP) - len(floor) + len(out_polys)
    if npol > 150:
        return None, "polygons %d > 150" % npol
    h[7] = len(NV); h[8] = npol
    for k in (10, 11, 12, 13):                      # poly_block, normals, point_normals, collision_block
        if h[k] > vo:
            h[k] += add
    out = bytearray(struct.pack(HDR, *h))
    out += low[len(out):vo]
    for v in NV:
        out += struct.pack("<3hh", v[0], v[1], v[2], 0)
    out += low[vo + 8 * nv0:lpo]                    # normals / point normals (unchanged)
    assert len(out) == lpo + add
    out += body
    out += low[lend:]
    return bytes(out), "floor %d -> %d polygons (%d flat), +%d vertices (nv %d, polys %d), %d z sections" % (
        len(floor), len(out_polys), nflat, len(NV) - nv0, len(NV), npol, len(zc) - 1)


def entries(a: bytes):
    """[(entry header offset, model, (clean, damage, low) sizes, their offsets)], end of the entries"""
    mg, cnt = struct.unpack_from("<II", a, 0)
    slot = struct.unpack_from("<8i", a, 28) if mg == 0x53504332 else None
    blk = slot[7] if slot else 0
    p = 60 if slot else 28
    out = []
    for _ in range(cnt):
        h = struct.unpack_from("<8i", a, p)
        c, d, l = h[2], h[3], h[4]
        pc, pd, pl = (c + 3) & ~3, (d + 3) & ~3, (l + 3) & ~3
        q = p + 32 + 820
        out.append((p, h[0], (c, d, l), (q, q + pc, q + pc + pd)))
        p = q + pc + pd + pl + blk
    return out, p


def fix_spc(a: bytes):
    """-> (new asset bytes, [report lines])"""
    if len(a) < 28 or struct.unpack_from("<I", a, 0)[0] not in (0x53504331, 0x53504332):
        return a, ["not a specials asset"]
    ents, end = entries(a)
    if not ents:
        return a, ["no entries"]
    out = bytearray(a[:ents[0][0]])
    rep = []
    for k, (p, m, (c, d, l), (oc, od, ol)) in enumerate(ents):
        nxt = ents[k + 1][0] if k + 1 < len(ents) else end
        clean, low = a[oc:oc + c], a[ol:ol + l]
        try:
            new, note = (None, "no low model") if l < 0x24 or c < 0x24 else fix_low(clean, low)
        except Exception as ex:                     # never break a package build: keep the entry as it is
            new, note = None, "kept (%s)" % ex
        rep.append("model %d: %s" % (m, note))
        if new is None:
            out += a[p:nxt]
            continue
        hdr = bytearray(a[p:p + 32])
        struct.pack_into("<i", hdr, 16, len(new))
        out += hdr + a[p + 32:ol] + new + bytes((-len(new)) % 4) + a[ol + ((l + 3) & ~3):nxt]
    out += a[end:]
    return bytes(out), rep


def apply_file(src: str, dst: str):
    """package build (CHI_C687=1): dst = src with the low floors rebuilt; prints one line"""
    a = open(src, "rb").read()
    new, rep = fix_spc(a)
    open(dst, "wb").write(new)
    n = sum(1 for r in rep if "polygons" in r and "->" in r)
    print("C687 low floors: %s -> %s: %d of %d specials rebuilt (%d -> %d B)" % (
        os.path.basename(src), os.path.basename(dst), n, len(rep), len(a), len(new)))


if __name__ == "__main__":
    import sys
    src = open(sys.argv[1], "rb").read()
    new, rep = fix_spc(src)
    for r in rep:
        print(r)
    if len(sys.argv) > 2:
        open(sys.argv[2], "wb").write(new)
        print("%d -> %d bytes" % (len(src), len(new)))
