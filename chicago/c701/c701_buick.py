"""C701 (Infrastructure #251, 27.11.): the old Miami Buick of IVIEW.LEV's MODELS lump (PLAYER1CLEANOLD 15 / PLAYER1DAMOLD 16,
127 v / 224 p, FINDINGS 'Driver 1 betas: car select') as a Driver 1 car pack d1_interview_m09 (IVIEW lump 28 entry 9 is empty).
Pack build switch CHI_C701_BUICK=1 (polish_carpack.build_d1, default OFF = packs byte-identical).

Measured (offline, IVIEW.LEV + MIAMI.LEV of the user's disc):
- the body has Miami m05's size (x +-202, y +-121, z +-553 vs +-202 / +-122 / +-554) and is centred like the final cars;
- its polygons name IVIEW pages 53 / 27 (the 'C' paint set = Miami's Buick, which IVIEW also ships for its own m05) mostly at
  detail 0 (beta texturing), UNDER (1, 8), and two older window details (1, 14) / (30, 5) whose UVs sit in a 64 x 32 box at
  (80, 192..226) = the final template's CWIN_DM0 (53, 24: 0, 225) / CSWN_DM0 (53, 25: 64, 225);
- retexture: pages 53 / 27 -> the 'C' detail whose rectangle holds the UVs (polish_carpack.retexture, as the m06 / m08 beta
  cars), the window details moved onto CWIN / CSWN, 4 polygons with a bad ref (0, 132) stay as polish_carpack packs bad refs;
- cosmetics = Miami's Buick player row (exe table base 0x00 row 0): same body size, Driver 1's own lights / wheel positions;
- damage rows = Miami m05's DTM player row 0 moved onto this mesh: every Miami zone vertex -> the nearest Buick vertex, every
  Miami zone polygon -> the nearest Buick polygon (centres) with the same texture detail (zone polygons switch DM stages);
- PLAYER1DAMOLD = the damaged shape (vertex positions only; its polygons are never drawn: no texture refs packed).
PS1-native: pack data only (the plugin's pack path; M8: packs as CD files)."""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

CLEAN, DAMAGED = "PLAYER1CLEANOLD", "PLAYER1DAMOLD"
NAME = "1970 Buick Skylark (old beta)"
WIN = {(1, 14): (53, 24, -80, 33), (30, 5): (53, 25, -16, 30)}   # old window detail -> (page, detail, du, dv)


def _verts(b):
    from models import Model
    m = Model.parse(-1, b)
    return [struct.unpack_from("<3h", b, m.vertices + 8 * i) for i in range(m.num_vertices)]


def _poly_list(b):
    """[(key (page, detail) or None, vertex indices)] in model order (c694_ivcop's reader)"""
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), "c694"))
    import c694_ivcop
    return c694_ivcop._polys(b)


def models(lev, ti, tname):
    """(clean, damaged) retextured MODEL blobs from the IVIEW level, or (None, None) when the names are missing"""
    import models as md, polish_carpack as pp
    names = md.model_names(lev)
    M, _ = md.inmem_models(lev)
    if CLEAN not in names or DAMAGED not in names:
        return None, None
    clean, dmg = M[names.index(CLEAN)].data, M[names.index(DAMAGED)].data
    b = bytearray(clean)
    for q, t in pp._polys(clean):                        # the old window details -> CWIN / CSWN, UVs moved by the rect offset
        if t not in pp.UVOFF or (b[q + 1], b[q + 2]) not in WIN:
            continue
        off, n = pp.UVOFF[t]
        pg, dt, du, dv = WIN[(b[q + 1], b[q + 2])]
        b[q + 1], b[q + 2] = pg, dt
        for k in range(n):
            b[q + off + 2 * k] = max(0, min(255, b[q + off + 2 * k] + du))
            b[q + off + 2 * k + 1] = max(0, min(255, b[q + off + 2 * k + 1] + dv))
    uf = next(((p, d, e[2], e[3]) for p, dl in enumerate(ti.details) for d, e in enumerate(dl) if tname(p, d) == "UNDER"), None)
    clean = pp.retexture(bytes(b), {53: 53, 27: 27}, ti, uf, uf)
    return clean, dmg


def rows(clean, miami_clean, miami_rows):
    """Miami m05's DentCar row (d1_rows_dtl layout, 720 B) moved onto the old Buick's mesh"""
    vb, vm = _verts(clean), _verts(miami_clean)
    pb, pm = _poly_list(clean), _poly_list(miami_clean)
    cen = lambda vs, ix: tuple(sum(vs[i][k] for i in ix) / len(ix) for k in range(3))
    cb = [cen(vb, ix) for _, ix in pb]
    d2 = lambda a, c: sum((a[k] - c[k]) ** 2 for k in range(3))
    out = bytearray(b"\xff" * 720)
    for z in range(6):
        vz = [v for v in miami_rows[50 * z: 50 * z + 50].split(b"\xff")[0]]
        got = []
        for v in vz:
            j = min(range(len(vb)), key=lambda i: d2(vb[i], vm[v]))
            if j not in got:
                got.append(j)
        out[50 * z: 50 * z + min(50, len(got))] = bytes(got[:50])
        pz = [p for p in miami_rows[300 + 70 * z: 370 + 70 * z].split(b"\xff")[0]]
        gp = []
        for p in pz:
            if p >= len(pm):
                continue
            key, c = pm[p][0], cen(vm, pm[p][1])
            cand = [i for i in range(len(pb)) if pb[i][0] == key] or list(range(len(pb)))
            j = min(cand, key=lambda i: d2(cb[i], c))
            if j < 255 and j not in gp:
                gp.append(j)
        out[300 + 70 * z: 300 + 70 * z + min(70, len(gp))] = bytes(gp[:70])
    return bytes(out)
