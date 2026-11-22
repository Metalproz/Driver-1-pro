"""Design C227 follow-up: slim lows for Interview (IVIEW) level cars e06 / e08 (the level's own models, pages 62/63/74/75 are not
stored in the level: textures unknown, so panels are normal regions of the clean model, UVs / page / id copied from the high polys).
    python design/lowpoly/make_interview.py  -> chicago/work/design_src/lowpoly/interview/c227_iview_lows.bin (+ per-car .mlow.bin)
c227_lows.bin row format: 'C27L', u32 n, n x {u8 city (IVIEW = 2), u8 choice (e - 5), u16 0, u32 size, MODEL blob, pad 4}"""
import sys, os, struct, collections, math
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from inventory import LEVS, cm
import lowgen as lg
import outline as ol

def regions(V, P, idxs, cos_t=0.85):
    out = []
    for comp in lg.components(P, idxs):
        out += lg._split_normals(V, P, comp, cos_t)
    return out

SY = [1]; YB = [0.0]

def wells(V, P):
    fl = [i for i, p in enumerate(P) if not p["uv"]]
    cs = []
    for comp in lg.components(P, fl):
        pts = np.array([V[v] for i in comp for v in P[i]["v"]])
        if len(comp) >= 3 and abs(pts[:, 1]).max() > 80 and abs(pts[:, 0]).max() > 120:
            cs.append(pts)
    return cs

def region_panel(V, P, key, r):
    """planar hull of a normal region: corners = region vertices (own UV), reduced to <= 4"""
    uvof = {}
    for i in r:
        for k, v in enumerate(P[i]["v"]): uvof.setdefault(v, P[i]["uv"][k])
    vs = sorted(uvof); X = np.array([V[v] for v in vs])
    if len(vs) < 3: return None
    c = X.mean(0); u_, s_, vt_ = np.linalg.svd(X - c); a, b = vt_[0], vt_[1]
    pts2 = [((x - c) @ a, (x - c) @ b, v) for x, v in zip(X, vs)]
    H = ol.reduce_hull(pts2, maxn=4, loss=0.0)
    n = sum((lg.poly_normal(V, P[i]["v"]) for i in r), np.zeros(3))
    area = sum(0.5 * np.linalg.norm(np.cross(V[P[i]["v"][k]] - V[P[i]["v"][0]], V[P[i]["v"][k + 1]] - V[P[i]["v"][0]])) for i in r for k in range(1, len(P[i]["v"]) - 1))
    if area < 900: return None
    return dict(key=key, corners=[(h[2], uvof[h[2]]) for h in H], normal=n)

def build(V, P, slim=True, N=6):
    """lofted shell (Driver 1's own low style): N stations along z, ring = sill / shoulder / roof; page / id / UV of every ring vertex
    from the nearest vertex of the high model (the car's own texture references; the level does not store those pages)"""
    vt = lg.VTab(V); polys = []
    un = np.array([V[v] for i, p in enumerate(P) if p['uv'] and (p['page'], p['id']) == (1, 8) for v in p['v']])
    sy = 1 if un[:, 1].mean() > V[:, 1].mean() else -1                  # +1: down is +y (underside is the lowest part)
    SY[0] = sy; YB[0] = un[:, 1].mean()
    body = [i for i, p in enumerate(P) if p["uv"] and (p["page"], p["id"]) != (1, 8)]
    bv = sorted({v for i in body for v in P[i]["v"]})
    X = np.array([V[v] for v in bv]); owner = {}
    for i in body:
        for k, v in enumerate(P[i]["v"]): owner.setdefault(v, (P[i]["page"], P[i]["id"], P[i]["uv"][k]))
    XA = np.array(V); z0, z1 = X[:, 2].min(), X[:, 2].max()
    ybot = (X[:, 1] * sy).max() * sy if False else sy * (X[:, 1] * sy).max()
    rings = []
    for z in np.linspace(z0 + 8, z1 - 8, N + 1):
        m = np.abs(XA[:, 2] - z) < (z1 - z0) / N * 1.1
        loc = XA[m]
        wx = np.abs(loc[:, 0]).max()
        yr = sy * np.percentile(loc[:, 1] * sy, 4)                        # roof / highest point (robust)
        yb = sy * ((loc[:, 1] * sy).max() - 25)
        ys = yb + (yr - yb) * 0.45                                        # belt line
        wr = 0.78 * wx
        rings.append([(-wx, yb, z), (-wx, ys, z), (-wr, yr, z), (wr, yr, z), (wx, ys, z), (wx, yb, z)])
    def tex(pt):
        d, v = min((np.linalg.norm(X[k] - pt), bv[k]) for k in range(len(bv)))
        return owner[v]
    for r0, r1 in zip(rings[:-1], rings[1:]):
        for k in range(5):
            q = [r0[k], r0[k + 1], r1[k + 1], r1[k]]
            cen = np.mean(q, 0)
            tx = [tex(np.array(pt)) for pt in q]
            pg, idd = collections.Counter((t[0], t[1]) for t in tx).most_common(1)[0][0]
            uvs = [t[2] for t in tx]
            ids = [vt.add(tuple(round(c) for c in pt)) for pt in q]
            n = np.cross(np.array(q[1]) - q[0], np.array(q[2]) - q[0])
            ctr = np.array([0, np.mean([pt[1] for pt in q]), cen[2]]); out = (cen - np.array([0, sy * 0 + (ybot * 0), cen[2]]))
            mid = np.array([0, (rings[0][1][1] + rings[0][2][1]) / 2, cen[2]])
            if n @ (cen - mid) * (1 if True else -1) > 0: ids = ids[::-1]; uvs = uvs[::-1]
            polys.append(dict(kind="tex", v=ids, uv=uvs, page=pg, id=idd))
    for pt in [rings[0], rings[-1]]:                                     # end caps
        pass
    # underside
    ids = [vt.add(tuple(round(c) for c in p_)) for p_ in (rings[0][0], rings[0][5], rings[-1][5], rings[-1][0])]
    polys.append(dict(kind="tex", v=ids, uv=[(97, 41), (157, 41), (157, 101), (97, 101)], page=1, id=8))
    nb = len(polys)
    R = 73
    for pts in wells(V, P):
        sg = math.copysign(1, pts[:, 0].mean()); xo = sg * (abs(pts[:, 0]).max() - 2); xi = xo - sg * 48
        zc = (pts[:, 2].min() + pts[:, 2].max()) / 2; sy = SY[0]; yc = YB[0] - sy * 31
        cen = np.array([(xo + xi) / 2, yc, zc])
        def pt(x, y, z): return vt.add((round(x), round(y), round(z)))
        O = [pt(xo, yc + sy * .98 * R, zc - .5 * R), pt(xo, yc + sy * .98 * R, zc + .5 * R), pt(xo, yc - sy * .2 * R, zc + R), pt(xo, yc - sy * .2 * R, zc - R)]
        I = [pt(xi, yc + sy * .98 * R, zc - .5 * R), pt(xi, yc + sy * .98 * R, zc + .5 * R)]
        for q in ([O[0], O[1], O[2], O[3]], [I[0], I[1], O[1], O[0]]):
            a_, b_, c_ = (np.array(vt.pts[i], float) for i in q[:3])
            if np.cross(b_ - a_, c_ - a_) @ (np.mean([vt.pts[i] for i in q], 0) - cen) < 0: q = q[::-1]
            for k in range(1, len(q) - 1): polys.append(dict(kind="flat", v=[q[0], q[k], q[k + 1]]))
    used = sorted({i for q in polys for i in q["v"]}); rm = {o: n for n, o in enumerate(used)}
    for q in polys: q["v"] = [rm[i] for i in q["v"]]
    vt.pts = [vt.pts[i] for i in used]
    return vt, polys, nb

if __name__ == "__main__":
    from pathlib import Path
    out = Path(__file__).parents[2] / "chicago" / "work" / "design_src" / "lowpoly" / "interview"; out.mkdir(parents=True, exist_ok=True)
    ents = cm.car_entries(LEVS["d1_IVIEW"]); rows = []
    for e in (6, 8):
        V, P = cm.decode(ents[e]["clean"]); V = np.array(V, float)
        vt, polys, nb = build(V, P); blob = lg.write_blob(vt, polys)
        cm.decode(blob); open(out / ("iview_e%02d.mlow.bin" % e), "wb").write(struct.pack("<i", len(blob)) + blob)
        rows.append((2, e - 5, blob)); print("e%02d" % e, "v", len(vt.pts), "p", len(polys), "panels", nb, len(blob), "B")
    data = [b"C27L", struct.pack("<I", len(rows))]
    for cid, ch, m in rows: data += [struct.pack("<BBHI", cid, ch, 0, len(m)), m, b"\0" * (-len(m) % 4)]
    open(out / "c227_iview_lows.bin", "wb").write(b"".join(data)); print("wrote", out)
