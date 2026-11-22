"""Design C227: generate a low-poly car model (lump-28 blob, pack page bytes) from a pack's clean model.

Rules (design/LOWPOLY_RULES.md): one textured quad per texture panel (whole-texture, corners = the high model's own vertices at
the panel's UV corners), underside = one quad, four black wheel stubs hanging below the sills (the far-car branch draws no
wheels), ~50-70 polygons, ~50-70 vertices, same page / CLUT indices as the high model."""
import sys, os, struct, math, collections
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from packs import *
from panels import components, fit_affine, load_high
from models import Model, POLY_SIZES, HDR
import outline as ol

UNDER_NAMES = None

def wheel_centres(cpk):
    """D1 convention: x = +-(|vx| - 25), z = -vz, y = (-vy - 1) - 73, radius WHEL"""
    w = struct.unpack_from("<16h", cpk["COSR"], 64)
    R = struct.unpack("<h", cpk["WHEL"][:2])[0]
    out = []
    for k in range(4):
        vx, vy, vz = w[4 * k:4 * k + 3]
        out.append((math.copysign(abs(vx) - 25, -vx), (-vy - 1) - 73, -vz, R))
    return out

def poly_normal(V, idx):
    a, b, c = V[idx[0]], V[idx[1]], V[idx[2]]
    return np.cross(b - a, c - a)

def panels(V, P, far=30, under_ids=()):
    """list of dict(page,id,ring=[(vertex index or xyz tuple, (u,v))x4], tail=byte)"""
    groups = collections.defaultdict(list)
    for i, p in enumerate(P):
        if p["uv"]: groups[(p["page"], p["id"])].append(i)
    out = []
    for key, idxs in sorted(groups.items()):
        for comp in components(P, idxs):
            uvv = [(P[i]["uv"][j], P[i]["v"][j]) for i in comp for j in range(len(P[i]["v"]))]
            us = [u for (u, v), _ in uvv]; vs = [v for (u, v), _ in uvv]
            u0, u1, v0, v1 = min(us), max(us), min(vs), max(vs)
            A, res = fit_affine(V, P, comp)
            ring = []
            for cu, cv in ((u0, v0), (u1, v0), (u1, v1), (u0, v1)):
                d, vi, uv = min(((abs(u - cu) + abs(v - cv)), vi, (u, v)) for (u, v), vi in uvv)
                if d <= far:
                    ring.append((vi, uv))                      # the nearest real vertex, with its own UV
                else:
                    ring.append((tuple(np.round(A @ np.array([cu, cv, 1.0])).astype(int)), (cu, cv)))
            # normal of the high polygons (consistent winding convention)
            n = sum((poly_normal(V, P[i]["v"]) for i in comp), np.zeros(3))
            out.append(dict(key=key, comp=comp, ring=ring, normal=n, res=res, npoly=len(comp)))
    return out


HULL_D = 8
DEV_MAX = 70
MIN_AREA = 1200.0     # 3D area (units^2) below which a texture patch is left out (a badge, a lamp)

def _panel(V, P, key, comp, near, snap, min_area, ratio, dev_max):
    area = 0.0
    for i in comp:
        v = P[i]["v"]
        for k in range(1, len(v) - 1):
            area += 0.5 * np.linalg.norm(np.cross(V[v[k]] - V[v[0]], V[v[k + 1]] - V[v[0]]))
    if area < min_area: return None
    uvv = [(P[i]["uv"][j], P[i]["v"][j]) for i in comp for j in range(len(P[i]["v"]))]
    us = [u for (u, v), _ in uvv]; vs = [v for (u, v), _ in uvv]
    u0, u1, v0, v1 = min(us), max(us), min(vs), max(vs)
    A, res = fit_affine(V, P, comp)
    ring, dmax = [], 0
    cverts = sorted({v for i in comp for v in P[i]["v"]})
    lo3 = np.min([V[v] for v in cverts], 0); hi3 = np.max([V[v] for v in cverts], 0)
    for cu, cv in ((u0, v0), (u1, v0), (u1, v1), (u0, v1)):
        d, vi, uv = min(((abs(u - cu) + abs(v - cv)), vi, (u, v)) for (u, v), vi in uvv)
        dmax = max(dmax, d)
        if d <= near: ring.append((vi, uv))
        else:   # the corner of the texture rectangle is not covered: extrapolate (affine fit), clamp to the panel's box, snap to a vertex
            e = np.clip(A @ np.array([cu, cv, 1.0]), lo3 - 10, hi3 + 10)
            dd, vv = min((np.linalg.norm(V[v] - e), v) for v in cverts)
            ring.append((vv, (cu, cv)) if dd < snap else (tuple(np.round(e).astype(int)), (cu, cv)))
    n = sum((poly_normal(V, P[i]["v"]) for i in comp), np.zeros(3))
    pts = [np.array(V[r] if isinstance(r, (int, np.integer)) else r, float) for r, _ in ring]
    qa = sum(0.5 * np.linalg.norm(np.cross(pts[k] - pts[0], pts[k + 1] - pts[0])) for k in range(1, len(pts) - 1))
    why = "" if ratio[0] <= qa / area <= ratio[1] else "area %.2f" % (qa / area)
    nq = np.cross(pts[2] - pts[0], pts[3] - pts[1]); nl = np.linalg.norm(nq) or 1.0
    dev = max(abs((V[v] - pts[0]) @ nq) / nl for (_, v) in uvv)
    if not why and dev > dev_max: why = "bent %.0f" % dev
    return dict(key=key, corners=ring, normal=n, npoly=len(comp), area=area, qa=qa, why=why, comp=comp, dev=dev, dmax=dmax)

def _split_normals(V, P, comp, cos_t=0.8):
    """region growing over polygons sharing a vertex, by face normal (planar-ish regions)"""
    nrm = {}
    for i in comp:
        n = poly_normal(V, P[i]["v"]); l = np.linalg.norm(n); nrm[i] = n / l if l else n
    left = set(comp); regions = []
    while left:
        seed = max(left, key=lambda i: np.linalg.norm(poly_normal(V, P[i]["v"])))
        reg, stack = {seed}, [seed]; left.discard(seed)
        while stack:
            cur = stack.pop()
            for o in list(left):
                if set(P[o]["v"]) & set(P[cur]["v"]) and nrm[o] @ nrm[seed] > cos_t:
                    reg.add(o); left.discard(o); stack.append(o)
        regions.append(sorted(reg))
    return regions

def panels2(V, P, near=20, snap=70, min_area=MIN_AREA, ratio=(0.5, 1.6), dev_max=DEV_MAX, depth=1):
    """list of dict(key, corners, normal, ...): one quad per texture panel (connected set of polygons of one texture): the four
    corners of its UV bounding box are the high model's own vertices nearest to them in UV (with their own UVs). A panel that is
    bent (vertices far from the quad's plane) or whose quad misses its area is split into planar regions (face normals) first."""
    groups = collections.defaultdict(list)
    for i, p in enumerate(P):
        if p["uv"]: groups[(p["page"], p["id"])].append(i)
    out = []
    def go(key, comp, d):
        pn = _panel(V, P, key, comp, near, snap, min_area, ratio, dev_max)
        if pn is None: return
        if pn["why"] and d > 0 and len(comp) >= 4:
            regs = _split_normals(V, P, comp)
            if len(regs) > 1:
                for r in regs: go(key, r, d - 1)
                return
        out.append(pn)
    for key, idxs in sorted(groups.items()):
        for comp in components(P, idxs): go(key, comp, depth)
    return out


class VTab:
    def __init__(self, V):
        self.V, self.pts, self.map = V, [], {}
    def add(self, ref):
        pos = tuple(int(x) for x in (self.V[ref] if isinstance(ref, (int, np.integer)) else ref))
        if pos not in self.map:
            self.map[pos] = len(self.pts); self.pts.append(pos)
        return self.map[pos]

def build(nm, under_page=None, wheels=True, keep_bad=(), slim=False):
    c, V, P = load_high(nm)
    vt = VTab(V)
    polys = []   # dict(kind 'tex'|'flat', v=[idx], uv=[..], page,id, tail)
    # template tails from the high model's polygons (last byte of the record)
    skipped = []
    for pn in panels2(V, P):
        if pn["why"] and pn["key"] not in keep_bad:
            skipped.append((pn["key"], pn["why"], len(pn["comp"])))
            for i in pn["comp"]:                          # not a clean rectangle / too bent: keep the high polygons of the patch
                q = P[i]
                polys.append(dict(kind="tex", v=[vt.add(r) for r in q["v"]], uv=list(q["uv"]), page=q["page"], id=q["id"], npoly=1, res=0))
            continue
        ring = pn["corners"]
        pts = [np.array(V[r] if isinstance(r, (int, np.integer)) else r, float) for r, _ in ring]
        keep = []
        for k in range(len(ring)):
            if all(np.linalg.norm(pts[k] - pts[j]) > 6 for j in keep): keep.append(k)
        if len(keep) < 3: continue
        pts = [pts[k] for k in keep]; uvs = [ring[k][1] for k in keep]; refs = [ring[k][0] for k in keep]
        n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        if np.linalg.norm(n) < 1e-6: continue
        if n @ pn["normal"] < 0:
            refs.reverse(); uvs.reverse()
        if len(refs) <= 4:
            pieces = [list(range(len(refs)))]
        else:                                              # fan of triangles
            pieces = [[0, k, k + 1] for k in range(1, len(refs) - 1)]
        for pc in pieces:
            polys.append(dict(kind="tex", v=[vt.add(refs[k]) for k in pc], uv=[uvs[k] for k in pc], page=pn["key"][0], id=pn["key"][1], npoly=pn["npoly"], res=0))
    build.skipped = skipped
    nbody = len(polys)
    if wheels:
        for (xc, yc, zc, R) in wheel_centres(read_cpk(PACKS / (nm + ".cpk"))):
            sg = math.copysign(1, xc)
            xo, xi = xc + sg * 24, xc - sg * 24                # outer / inner face (tyre half width ~25)
            ring = [(zc - 0.5 * R, yc + 0.98 * R), (zc + 0.5 * R, yc + 0.98 * R), (zc + R, yc), (zc + 0.5 * R, yc - 0.98 * R),
                    (zc - 0.5 * R, yc - 0.98 * R), (zc - R, yc)]     # hexagon seen from the side (z, y)
            def pt(x, y, z): return vt.add((round(x), round(y), round(z)))
            O = [pt(xo, y, z) for z, y in ring]; I = [pt(xi, y, z) for z, y in ring]
            cen = np.array([xc, yc, zc])
            def add(q):
                a_, b_, c_ = (np.array(vt.pts[i], float) for i in q[:3])
                n = np.cross(b_ - a_, c_ - a_); cq = np.mean([vt.pts[i] for i in q], 0)
                if n @ (cq - cen) < 0: q = q[::-1]
                for k in range(1, len(q) - 1): polys.append(dict(kind="flat", v=[q[0], q[k], q[k + 1]]))
            if slim:                                                     # <= 50 polygons native row: trapezoid + bottom tread only
                O4 = [O[0], O[1], pt(xo, yc - 0.2 * R, zc + R), pt(xo, yc - 0.2 * R, zc - R)]
                add(O4); add([I[0], I[1], O[1], O[0]]); continue
            add([O[0], O[1], O[2], O[3], O[4], O[5]])                   # outer face (fan of 4 triangles)
            add([I[0], I[1], O[1], O[0]])                                # tread: bottom
            add([I[1], I[2], O[2], O[1]])                                # tread: front slant
            add([I[5], I[0], O[0], O[5]])                                # tread: rear slant
    used = sorted({i for q in polys for i in q["v"]})        # drop vertices no polygon uses
    rm = {o: n for n, o in enumerate(used)}
    for q in polys: q["v"] = [rm[i] for i in q["v"]]
    vt.pts = [vt.pts[i] for i in used]
    return vt, polys, nbody


def tail_for(nrm, d1_style=True):
    ax = int(np.argmax(np.abs(nrm)))
    if ax == 0: return 0x11 if nrm[0] > 0 else 0x01
    return 0xB8 if nrm[2] >= 0 else 0xA8          # retail Driver 1 low-model convention (Miami m01 / m00 low)

def write_blob(vt, polys, hdr_from=None):
    """lump-28 MODEL blob: 36 B header | 8 B vertices | 8 B per-polygon normals | (no point normals) | polygon records"""
    pts = np.array(vt.pts, float)
    nv, npoly = len(pts), len(polys)
    recs, norms = [], []
    for p in polys:
        v = p["v"]
        n = np.cross(pts[v[1]] - pts[v[0]], pts[v[2]] - pts[v[0]]); l = np.linalg.norm(n)
        nn = n / l if l > 0 else np.array([0, 0, 1.0])
        norms.append(struct.pack("<4h", *[int(round(x * 4096)) for x in nn], int(round(nn @ pts[v[0]]))))
        if p["kind"] == "tex":
            tl = tail_for(nn)
            if len(v) == 4:
                uv = b"".join(bytes(u) for u in p["uv"])
                recs.append(bytes([21, p["page"], p["id"], 0]) + bytes(v) + uv + bytes([0, 7, 0, tl]))
            else:
                uv = b"".join(bytes(u) for u in p["uv"])
                recs.append(bytes([20, p["page"], p["id"], 0]) + bytes(v) + b"\0" + uv + b"\0\0" + bytes([0, 7, 0, tl]))
                recs[-1] = recs[-1][:7] + b"\0" + recs[-1][8:]
        else:
            recs.append(bytes([0, v[0], v[1], v[2], 0, 0, 0, 0x10]))
    for r in recs[:0]: pass
    ns = np.array(vt.pts, float)
    bs = int(math.ceil(np.sqrt((ns ** 2).sum(1)).max()))
    off_v = 36; off_n = off_v + 8 * nv; off_p = off_n + 8 * npoly
    hdr = struct.pack(HDR, -32767, 0, 0, 0, 0, bs, 0, nv, npoly, off_v, off_p, off_n, off_p, 0)
    body = b"".join(struct.pack("<3hh", *[int(x) for x in p_], 0) for p_ in vt.pts) + b"".join(norms) + b"".join(recs)
    return hdr + body
