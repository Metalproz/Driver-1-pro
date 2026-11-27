"""C694 (Infrastructure #244, 26.11.): damage zone rows for Driver 1's Interview Police Car (IVIEW.LEV lump 28 model 0).

    python c694/c694_ivcop.py            # derive + report (judgement calls), print the rows as Python
    python c694/c694_ivcop.py --check    # derived rows == polish_carpack.C694_ROWS (exit 1 otherwise)
    python c694/c694_ivcop.py --sheet OUT.png   # dent-vertex overlay: the cop's damage model vs the zone result (+ Miami's)

Retail: IVIEW ships a dented 96-vertex damage model and 7 damage twins at u + 128 (POLICE10/9/6/3/5/7/2 -> 1COP1..7COP1) but
DTI.BIN's cop row (civ row 1) is empty, so the cop never dents (FINDINGS 26.11.). Rules (user 26.11., Strategy brief), in order:
 1. vertices: the cop's own damage model is ground truth. Its damage model is translated +7.5 z as a whole (export offset: 51 of
    96 vertices differ by exactly that), so a vertex dents iff |damaged - clean - offset| > MOVED (3 units; gap 1.4 .. 10.8).
 2. polygons: only polygons whose texture has a twin may switch (POLICE4 / 8 / 1, UNDER and the flat polygons stay out).
 3. zone layout = Driver 1's Miami Police Car row (DTM.BIN civ row 1): the two meshes aligned per axis (bbox, then 10
    least-squares rounds on nearest pairs), each dent vertex takes the zone set of the nearest ZONED Miami vertex (Miami's
    overlaps kept: front 0 / 1 and rear 3 / 4 share the centre, the door corners are side + front); a twin polygon is in zone Z
    when its centre's nearest Miami polygon is in Z (Miami's layout) or all its vertices dent in Z (Miami's own rule, measured:
    every Miami zone polygon has all its vertices in that zone), and
 4. the cop's data wins: at least one of its vertices must dent in Z (no texture switch on undented metal).
"""
import os, sys, struct, collections
HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI)
MOVED = 3.0
TWINS = ("POLICE10", "POLICE9", "POLICE6", "POLICE3", "POLICE5", "POLICE7", "POLICE2")


def _verts(b):
    from models import Model
    m = Model.parse(-1, b)
    return [struct.unpack_from("<3h", b, m.vertices + 8 * i) for i in range(m.num_vertices)]


def _polys(b):
    """[(texture (page, detail) or None, vertex indices)] in model order"""
    from polish_carpack import _polys as pp, UVOFF
    out = []
    for q, t in pp(b):
        if t in (0, 8, 16, 18):
            vi = list(b[q + 1:q + 4])
        elif t in (4, 10, 20, 22):
            vi = list(b[q + 4:q + 7])
        else:
            vi = list(b[q + 4:q + 8])
        out.append(((b[q + 1], b[q + 2]) if t in UVOFF else None, vi))
    return out


def _zones(r):
    z = lambda off, n: [list(r[off + n * k: off + n * k + n].split(b"\xff")[0]) for k in range(6)]
    return z(0, 50), z(300, 70)


def load():
    import inputs, psxiso
    import polish_cars as pc
    from levfile import Lev
    from texpages import read_pages
    from polish_carpack import d1_rows_dtl
    with psxiso.Disc(inputs.disc_path("d1")) as disc:
        dts = {t: disc.get("/DRIVER/%s.BIN" % t) for t in ("DTI", "DTM")}
    out = {}
    for tag, lf, dtn in (("iv", "d1_IVIEW.lev", "DTI"), ("mi", "d1_MIAMI.lev", "DTM")):
        L = Lev.parse(inputs.read(lf))
        cm = L.loadtime.get(28).data
        e = pc._entries(cm)[0]
        c, d = pc._model_bytes(cm, e[0]), pc._model_bytes(cm, e[1])
        ti, _pages = read_pages(L)
        tn = L.loadtime.get(5).data
        nm = (lambda ti_, tn_: lambda p, k: tn_[ti_.details[p][k][1]: tn_.index(b"\0", ti_.details[p][k][1])].decode("latin-1"))(ti, tn)
        vz, pz = _zones(d1_rows_dtl(dts[dtn], False, 1))
        out[tag] = dict(V=_verts(c), VD=_verts(d), P=_polys(c), nm=nm, vz=vz, pz=pz)
    return out


def derive(D=None, log=print):
    D = D or load()
    I, M = D["iv"], D["mi"]
    nv = len(I["V"])
    assert not any(I["vz"]) and not any(I["pz"]), "DTI's cop row is no longer empty"
    disp = [tuple(b - a for a, b in zip(I["V"][i], I["VD"][i])) for i in range(nv)]
    med = tuple(sorted(d[k] for d in disp)[nv // 2] for k in range(3))
    core = [d for d in disp if all(abs(d[k] - med[k]) <= 1 for k in range(3))]
    off = tuple(sum(d[k] for d in core) / len(core) for k in range(3))
    res = [sum((disp[i][k] - off[k]) ** 2 for k in range(3)) ** .5 for i in range(nv)]
    dent = [i for i in range(nv) if res[i] > MOVED]
    log("rule 1: damage model offset %s (%d vertices = offset only); %d dent vertices (residual > %.0f; largest non-dent %.1f, "
        "smallest dent %.1f)" % (tuple(round(x, 2) for x in off), len(core), len(dent), MOVED,
                                 max(res[i] for i in range(nv) if i not in dent), min(res[i] for i in dent)))
    # alignment IVIEW -> Miami: per-axis scale + offset
    bb = lambda P: [(min(p[k] for p in P), max(p[k] for p in P)) for k in range(3)]
    bi, bm = bb(I["V"]), bb(M["V"])
    A = []
    for k in range(3):
        s = (bm[k][1] - bm[k][0]) / (bi[k][1] - bi[k][0])
        A.append((s, bm[k][0] - s * bi[k][0]))
    tf = lambda p: tuple(A[k][0] * p[k] + A[k][1] for k in range(3))
    d2 = lambda a, b: sum((a[k] - b[k]) ** 2 for k in range(3))
    nn = lambda p, pts: min(range(len(pts)), key=lambda j: (d2(p, pts[j]), j))
    for _ in range(10):
        T = [tf(p) for p in I["V"]]
        pairs = [(I["V"][i], M["V"][nn(T[i], M["V"])]) for i in range(nv)] + \
                [(I["V"][nn(M["V"][j], T)], M["V"][j]) for j in range(len(M["V"]))]
        for k in range(3):
            xs = [a[k] for a, b in pairs]; ys = [b[k] for a, b in pairs]; n = len(xs)
            mx, my = sum(xs) / n, sum(ys) / n
            s = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
            A[k] = (s, my - s * mx)
    T = [tf(p) for p in I["V"]]
    log("rule 3: alignment per axis (scale, offset) %s, mean nearest-vertex distance %.1f" % (
        [(round(s, 3), round(t)) for s, t in A], sum(d2(T[i], M["V"][nn(T[i], M["V"])]) ** .5 for i in range(nv)) / nv))
    mz = sorted(set(v for z in M["vz"] for v in z))
    vz = [[] for _ in range(6)]
    vmatch = {}
    for i in dent:
        j = mz[nn(T[i], [M["V"][v] for v in mz])]
        vmatch[i] = j
        for k in range(6):
            if j in M["vz"][k]:
                vz[k].append(i)
    vs = [set(z) for z in vz]
    cen = lambda V, vi: tuple(sum(V[i][k] for i in vi) / len(vi) for k in range(3))
    mpc = [cen(M["V"], vi) for _t, vi in M["P"]]
    pz = [[] for _ in range(6)]
    why = collections.Counter()
    for i, (tex, vi) in enumerate(I["P"]):
        j = nn(tf(cen(I["V"], vi)), mpc)
        twin = tex is not None and I["nm"](*tex) in TWINS
        for k in range(6):
            miami, allin = j in M["pz"][k], all(v in vs[k] for v in vi)
            if not (miami or allin):
                continue
            if not twin:
                why["rule 2: no twin (%s)" % (I["nm"](*tex) if tex else "flat")] += 1
                continue
            if not any(v in vs[k] for v in vi):
                why["rule 4: Miami layout but no own dent vertex in the zone"] += 1
                continue
            if allin and not miami:
                why["own: all vertices dent in the zone, Miami's nearest polygon is not in it"] += 1
            pz[k].append(i)
    for k in range(6):
        assert len(vz[k]) <= 50 and len(pz[k]) <= 70
    log("zones: vertices %s, polygons %s (Miami %s / %s)" % ([len(z) for z in vz], [len(z) for z in pz],
                                                            [len(z) for z in M["vz"]], [len(z) for z in M["pz"]]))
    for k, n in sorted(why.items()):
        log("  zone entries %-70s %d" % (k, n))
    lost = [i for i, (tex, vi) in enumerate(I["P"]) if tex and I["nm"](*tex) in TWINS and not any(i in z for z in pz)
            and any(v in dent for v in vi)]
    log("  twin polygons touching a dent vertex but in no zone (deform, art unchanged): %s" % lost)
    return dict(vz=vz, pz=pz, off=off, dent=dent, A=A, vmatch=vmatch, res=res, D=D)


def rows(vz, pz) -> bytes:
    r = bytearray(b"\xff" * 720)
    for k in range(6):
        r[50 * k: 50 * k + len(vz[k])] = bytes(vz[k])
        r[300 + 70 * k: 300 + 70 * k + len(pz[k])] = bytes(pz[k])
    return bytes(r)


def sheet(R, out):
    from PIL import Image, ImageDraw
    D = R["D"]; I, M = D["iv"], D["mi"]
    A = R["A"]; tf = lambda p: tuple(A[k][0] * p[k] + A[k][1] for k in range(3))
    COL = [(230, 60, 60), (240, 150, 40), (220, 220, 40), (60, 200, 80), (60, 160, 240), (190, 90, 230)]
    S = 0.22

    def view(dr, ox, oy, V, P, zv, zp, col, which, dents=None):
        # which: 'top' (x right, z down: front -z at the top) or 'side' (z right: front at the left, y down)
        pr = (lambda p: (ox + 50 + p[0] * S, oy + (p[2] + 620) * S)) if which == "top" else \
             (lambda p: (ox + (p[2] + 620) * S, oy + 100 + (p[1] + 200) * S))
        for i, (tex, vi) in enumerate(P):
            pts = [pr(V[v]) for v in vi]
            if i in zp:
                dr.polygon(pts, fill=tuple(c // 3 for c in col))
            dr.line(pts + pts[:1], fill=(90, 90, 90))
        for i, v in enumerate(V):
            x, y = pr(v)
            if dents is not None and i in dents:
                e = pr(tuple(a + b for a, b in zip(v, dents[i])))
                dr.line([(x, y), e], fill=(255, 255, 255))
            if i in zv:
                dr.ellipse([x - 3, y - 3, x + 3, y + 3], fill=col)
            elif dents is not None and i in dents:
                dr.ellipse([x - 3, y - 3, x + 3, y + 3], outline=(255, 0, 255))

    panel_w, panel_h = 460, 330
    img = Image.new("RGB", (panel_w * 4, 40 + panel_h * 3), (24, 24, 28))
    dr = ImageDraw.Draw(img)
    dr.text((8, 6), "C694 Interview Police Car damage zones: per zone, left = IVIEW cop (filled dots = zone dent vertices, white = "
            "its own dent vector x1, magenta ring = dent vertex outside this zone; filled polys = zone polygons), right = "
            "Miami cop's DTM row (aligned)", fill=(255, 255, 0))
    dr.text((8, 20), "top views (front at the top) | side views (front at the left). Zone names by Driver 1's DamageCar3D "
            "regions: 0 / 1 front, 2 / 5 sides, 3 / 4 rear", fill=(200, 200, 200))
    dents = {i: tuple(round(b - a - o) for a, b, o in zip(I["V"][i], I["VD"][i], R["off"])) for i in R["dent"]}
    MV = M["V"]                                   # both in Miami's frame (the cop aligned)
    IV = [tf(v) for v in I["V"]]
    for k in range(6):
        ox, oy = (k % 2) * panel_w * 2, 40 + (k // 2) * panel_h
        dr.text((ox + 6, oy + 2), "zone %d: IVIEW %d v / %d p   |   Miami %d v / %d p" % (
            k, len(R["vz"][k]), len(R["pz"][k]), len(M["vz"][k]), len(M["pz"][k])), fill=COL[k])
        for j, (V, P, zv, zp, dd) in enumerate(((IV, I["P"], set(R["vz"][k]), set(R["pz"][k]), dents),
                                                (MV, M["P"], set(M["vz"][k]), set(M["pz"][k]), None))):
            bx = ox + j * panel_w
            view(dr, bx + 10, oy + 18, V, P, zv, zp, COL[k], "top", dd)
            view(dr, bx + 130, oy + 18, V, P, zv, zp, COL[k], "side", dd)
    img.save(out)
    return out


def main():
    a = sys.argv[1:]
    R = derive()
    r = rows(R["vz"], R["pz"])
    if "--check" in a:
        import polish_carpack as pk
        ok = pk.c694_rows() == r
        print("C694_ROWS == derived:", ok)
        sys.exit(0 if ok else 1)
    if "--sheet" in a:
        print("sheet", sheet(R, a[a.index("--sheet") + 1]))
    print("C694_ROWS = {\"verts\": %s,\n             \"polys\": %s}" % (R["vz"], R["pz"]))


if __name__ == "__main__":
    main()
