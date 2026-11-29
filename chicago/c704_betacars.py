"""c704_betacars.py - C704 (Infrastructure #253, 27.11.): the DRIVER 1 BETA CARS car-select group.

User 27.11. (devtest/_strategy/brief_beta.md): every beta car in one group of the free ride / survival car select (C172), each
labelled with its source. The cars come from the player's OWN optional beta discs (C702: V4.11 beta, Euro Demo 44; Euro Demo 43
= C173's polish_d1demo Buick) and are built at Prepare into the setup cache; nothing beta-derived is shipped or committed.

    python c704_betacars.py build [OUTDIR]      build the packs of every present beta disc (default: the setup cache)
    python c704_betacars.py status              which cars would be listed / greyed

Package switch CHI_C704=1 (default OFF; the new discs also need CHI_C702=1, beta_discs.py): build_package lists CARS as index
rows game 1, city 7 (the plugin's group "DRIVER 1 BETA CARS"), flags 0x40 (optional disc: greyed + "<car>: <disc> missing!"
when the pack is absent), and moves C173's Euro Demo 43 Buick into the group as "Beta Buick (Euro Demo 43)".

Conversion (old Driver 1 LEV layout, decoder generalised from polish_d1demo / devtest beta_carsel oldlev_tex.py):
  - V4.11 lump-28 cars + MODELS OLD_CIV1/2CLEAN (page byte +1 / detail +2 like retail), Euro Demo 44 lump-28 cars (u16 global
    texture id at +2 -> (page, detail) by TEXINF; +3 = 0).
  - Every model -> retail player layout (header 36 | verts | per-poly normals | point normals | polys; flags2 12, instance 0):
    flat types 16 / 17 (OLD_CIV2) -> 0 / 1 (FUN_8003BDC8 builds only 0, 1, 20-23: 16 / 17 would be holes), textured polygons
    whose texture is not in the LEV -> flat; GT3 / GT4 of a model without point normals (V4.11 Newtown) get per-vertex normals
    (face-normal average, retail sign) and normal index = vertex index.
  - NB the dark triangle holes of the research sheet c704_cars.png were its renderer (quads split (0,1,2)+(1,3,2) instead of
    Driver's fan (0,1,2)+(0,2,3), REDRIVER2 cars.c; FT3 / FT4 UVs read at +12 instead of +8): no polygon is missing.
  - Textures: B = the page with most polygons verbatim (<= 31 CLUTs), A = the rest by polish_carpack.page_a_general (D1 rules);
    LVLR 0 (+64 per stage) only for B textures whose name ends in DM0 (stage columns), else 3.
  - Damage: the car's own damage vertices (lump-28 entry 1); OLD_CIV1 / 2 have none -> displacement transfer from the nearest
    retail donor (nearest vertex after bounding-box normalisation, scaled). DMGR zones: V4.11's own DTM / DTN player row where
    the car is a V4.11 player choice (Miami m07 = row 2, New York m05 = row 0; layout 4 player + 4 civ rows), else transferred
    from the donor's retail rows (vertex zone by nearest donor vertex; polygon in a zone when all its vertices are).
  - COSR: V4.11's own exe row (file 417728, retail 100-B rows, blocks Miami, Frisco, IVIEW, LA, NY, Newtown x 8) for V4.11 cars;
    Euro Demo 44 / OLD_CIV rows borrowed from the donor's retail row, light / wheel x and z scaled to the body's box (wheel y =
    ride height kept: -165 like every Driver 1 car). WHEL 73, CBOX / SHDW / HNDL = Driver 1's values, SNDB = Driver 1's (the
    package adds SND2 like every Driver 1 pack). INFO {1, 7, index, flags, -1}.
PS1 path (M8): a pack is one more CD file like every car pack (host plugin today); the conversion runs at install.
"""
from __future__ import annotations

import hashlib
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

V411_COS = 417728                         # V4.11 DRIVER.EXE file offset of the cosmetics table (retail layout, 100-B rows)
V411_BLOCK = {"MIAMI": 0, "FRISCO": 1, "IVIEW": 2, "LA": 3, "NEWYORK": 4, "CREDITS": 5}
SHA1 = {
    ("d1beta411", "/DRIVER/LEVELS/MIAMI.LEV"): "f0013b959d31e4f23b992e78036e3ffea116cdd4",
    ("d1beta411", "/DRIVER/LEVELS/NEWYORK.LEV"): "18d16fefcc01d51ac780be67e690328fe9c04402",
    ("d1beta411", "/DRIVER/LEVELS/CREDITS.LEV"): "4076405ba25ab81054cc3f39b72e47c0fdca090d",
    ("d1beta411", "/DRIVER/DRIVER.EXE"): "9e54b5be65b26c5cf9bbc3a57f1e9d181fccd1fd",
    ("d1beta411", "/DRIVER/DTM.BIN"): "64d2e0fbc6f85f5f2160058fb9c96a196d20bab5",
    ("d1beta411", "/DRIVER/DTN.BIN"): "b3f471627e73ea693ded514d65dd1ced568dfd5c",
    ("d1demo44", "/DRIVER/LEVELS/DEMO.LEV"): "c679052be96b1dc7bc50e71a96c41a39a581e010",
}
DISC_NAME = {"d1beta411": "V4.11 beta", "d1demo": "Euro Demo 43", "d1demo44": "Euro Demo 44"}
BUICK = dict(stem="d1demo_miami_buick", disc="d1demo", label="Beta Buick (Euro Demo 43)")   # C173's pack (polish_d1demo)
# menu order = this list; src ('car', lump-28 entry) or ('model', MODELS name); cos = ('v411', LEV block, row) or None (donor's)
CARS = [
    dict(stem="beta_v411_ny_m05", disc="d1beta411", lev="/DRIVER/LEVELS/NEWYORK.LEV", src=("car", 5), tex="pd",
         label="Beta Cutlass (V4.11 New York)", cos=("NEWYORK", 0), dt=("/DRIVER/DTN.BIN", 0)),
    dict(stem="beta_d44_m06", disc="d1demo44", lev="/DRIVER/LEVELS/DEMO.LEV", src=("car", 6), tex="gid",
         label="Beta Cutlass (Euro Demo 44)", cos=None, dt=None),
    dict(stem="beta_d44_m07", disc="d1demo44", lev="/DRIVER/LEVELS/DEMO.LEV", src=("car", 7), tex="gid",
         label="Beta Sedan (Euro Demo 44)", cos=None, dt=None),
    dict(stem="beta_d44_m08", disc="d1demo44", lev="/DRIVER/LEVELS/DEMO.LEV", src=("car", 8), tex="gid",
         label="Beta Coupe (Euro Demo 44)", cos=None, dt=None),
    dict(stem="beta_v411_miami_m07", disc="d1beta411", lev="/DRIVER/LEVELS/MIAMI.LEV", src=("car", 7), tex="pd",
         label="Beta Sedan (V4.11 Miami)", cos=("MIAMI", 2), dt=("/DRIVER/DTM.BIN", 2)),
    dict(stem="beta_v411_newtown_m01", disc="d1beta411", lev="/DRIVER/LEVELS/CREDITS.LEV", src=("car", 1), tex="pd",
         label="Beta Hatch (V4.11 Newtown)", cos=("CREDITS", 6), dt=None),
    dict(stem="beta_v411_newtown_m02", disc="d1beta411", lev="/DRIVER/LEVELS/CREDITS.LEV", src=("car", 2), tex="pd",
         label="Beta Sedan (V4.11 Newtown)", cos=("CREDITS", 7), dt=None),
    dict(stem="beta_v411_ny_civ1", disc="d1beta411", lev="/DRIVER/LEVELS/NEWYORK.LEV", src=("model", "OLD_CIV1CLEAN"), tex="pd",
         label="Beta Civilian 1 (V4.11 New York)", cos=None, dt=None),
    dict(stem="beta_v411_ny_civ2", disc="d1beta411", lev="/DRIVER/LEVELS/NEWYORK.LEV", src=("model", "OLD_CIV2CLEAN"), tex="pd",
         label="Beta Civilian 2 (V4.11 New York)", cos=None, dt=None),
]
VI = {0: (1, 3), 1: (4, 4), 16: (1, 3), 17: (4, 4), 20: (4, 3), 21: (4, 4), 22: (4, 3), 23: (4, 4)}
TEX_T = {20: 8, 21: 8, 22: 12, 23: 12}                  # textured type -> UV offset
NIDX = {22: 8, 23: 8}                                    # gouraud types: normal indices at +8
COLOUR = {20: 16, 21: 16, 22: 20, 23: 20}
PADS = {20: (3, 7, 14, 15), 21: (3,), 22: (3, 7, 11, 18, 19), 23: (3,)}
FLAG_OPTIONAL = 0x40


class SourceError(Exception):
    pass


# ---- old LEV decoder (plain lump chain ending at type 255; TEXTURES lump 0 with the compressed pages + TEXINF) -------------
class OldLev:
    def __init__(self, data: bytes):
        from texpages import decode_compressed
        self._dec = decode_compressed
        p, L = 0, {}
        while p + 8 <= len(data):
            t, n = struct.unpack_from("<II", data, p)
            if t == 255 or n > len(data):
                break
            L.setdefault(t, data[p + 8:p + 8 + n])
            p = (p + 8 + n + 3) & ~3
        self.L = L
        tx = L[0]
        n = struct.unpack_from("<i", tx, 0)[0]
        self.tx, self.n = tx, n
        self.tpos = [struct.unpack_from("<II", tx, 8 + 8 * i) for i in range(n + 1)]
        q, det = 8 + 8 * (n + 1), []
        for _ in range(n):
            nd = struct.unpack_from("<i", tx, q)[0]
            det.append([struct.unpack_from("<HH4B", tx, q + 4 + 8 * k) for k in range(nd)])
            q += 4 + 8 * nd
        self.details = det
        self.tn = L[5]
        self.by_pid = {(pg, e[0]): k for pg, dl in enumerate(det) for k, e in enumerate(dl)}
        self.by_id = {}
        for pg, dl in enumerate(det):
            for k, e in enumerate(dl):
                self.by_id.setdefault(e[0], (pg, k))
        names = [s.decode("latin-1").strip() for s in L[12].split(b"\0")]
        raw = L[1]
        cnt, q, self.models = struct.unpack_from("<i", raw, 0)[0], 4, {}
        for i in range(cnt):
            sz = struct.unpack_from("<i", raw, q)[0]
            q += 4
            if sz > 0:
                self.models.setdefault(names[i] if i < len(names) else "", raw[q:q + sz])
                q += sz
        self._pages = {}

        class _Pages(dict):
            def __missing__(s, pg):
                s[pg] = decode_compressed(tx[8 + self.tpos[pg][1]:])[0]
                return s[pg]
        self.pages = _Pages()
        self.ti = type("TI", (), {})()
        self.ti.details, self.ti.permanent = det, []

    def tname(self, pg, d):
        o = self.details[pg][d][1]
        return self.tn[o:self.tn.index(b"\0", o)].decode("latin-1")

    def car(self, i):
        raw = self.L[28]
        e = struct.unpack_from("<3i", raw, 4 + 12 * i)
        base, out = 4 + 12 * 13, []
        for off in e:
            if off == -1:
                out.append(None)
                continue
            sz = struct.unpack_from("<i", raw, base + off)[0]
            out.append(raw[base + off + 4:base + off + 4 + sz])
        return out


# ---- model helpers -----------------------------------------------------------------------------------------------------
def _hdr(m):
    from models import Model
    return Model.parse(-1, m)


def verts(m):
    mm = _hdr(m)
    return [struct.unpack_from("<3h", m, mm.vertices + 8 * k) for k in range(mm.num_vertices)]


def poly_recs(m):
    from models import POLY_SIZES
    mm = _hdr(m)
    q, out = mm.poly_block, []
    for _ in range(mm.num_polys):
        t = m[q] & 31
        out.append((t, bytes(m[q:q + POLY_SIZES[t]])))
        q += POLY_SIZES[t]
    return out


def poly_vidx(t, r):
    o, n = VI.get(t, (1, 3))
    return list(r[o:o + n])


def _cross(a, b, c):
    u = [b[k] - a[k] for k in range(3)]
    v = [c[k] - a[k] for k in range(3)]
    return [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]


def face_normal(vs):
    cr = _cross(*vs[:3])
    ln = math.sqrt(sum(x * x for x in cr)) or 1.0
    n = [int(round(x / ln * 4096)) for x in cr]
    cen = [sum(p[k] for p in vs) / len(vs) for k in range(3)]
    return n + [int(round(sum(n[k] * cen[k] for k in range(3)) / 4096))]


def vertex_normals(V, polys, sign):
    """per-vertex unit normals x 4096 (sum of the adjacent face normals, area-weighted; sign = retail point-normal convention)"""
    acc = [[0.0, 0.0, 0.0] for _ in V]
    for t, r in polys:
        idx = poly_vidx(t, r)
        tris = [(0, 1, 2)] if len(idx) == 3 else [(0, 1, 2), (0, 2, 3)]
        for a, b, c in tris:
            cr = _cross(V[idx[a]], V[idx[b]], V[idx[c]])
            for i in (idx[a], idx[b], idx[c]):
                for k in range(3):
                    acc[i][k] += cr[k]
    out = []
    for a in acc:
        ln = math.sqrt(sum(x * x for x in a)) or 1.0
        out.append([int(round(sign * x / ln * 4096)) for x in a])
    return out


def point_normal_sign():
    """+1 / -1: retail Driver 1 point normals vs the face-normal sum (Miami m05, the player car with the most GT3)"""
    import inputs
    import polish_cars as pc
    from levfile import Lev
    cm = Lev.parse(inputs.read("d1_MIAMI.lev")).loadtime.get(28).data
    m = pc._model_bytes(cm, pc._entries(cm)[5][0])
    mm = _hdr(m)
    V = verts(m)
    P = poly_recs(m)
    pn = [struct.unpack_from("<3h", m, mm.point_normals + 8 * k) for k in range(struct.unpack_from("<h", m, 10)[0])]
    vn = vertex_normals(V, P, 1)
    s = 0
    for t, r in P:
        if t in NIDX:
            for vi, ni in zip(poly_vidx(t, r), r[NIDX[t]:NIDX[t] + len(poly_vidx(t, r))]):
                if ni < len(pn):
                    s += sum(vn[vi][k] * pn[ni][k] for k in range(3)) > 0 and 1 or -1
    return 1 if s >= 0 else -1


def normalize(m: bytes, ol: OldLev, tex: str, pn_sign: int):
    """beta model -> retail player-car layout. Returns (blob, report dict)."""
    mm = _hdr(m)
    V = verts(m)
    npn = struct.unpack_from("<h", m, 10)[0]
    rep = dict(flat16=0, untex=0, pnorm=False)
    out = []
    for t, r in poly_recs(m):
        b = bytearray(r)
        if t == 16:                                    # flat F3 (verts +1..3, colour +8) -> type 0 (8 B: verts +1..3, colour +4)
            b = bytearray([0, r[1], r[2], r[3]]) + r[8:12]
            t = 0
            rep["flat16"] += 1
        elif t == 17:                                  # flat F4 (page +1 / detail +2, verts +4..7, colour +8) -> type 1
            b[0], b[1], b[2], b[3] = (r[0] & ~31) | 1, 0, 0, 0
            t = 1
            rep["flat16"] += 1
        elif t in TEX_T:
            pg, d = b[1], b[2]
            if tex == "gid":
                gid = struct.unpack_from("<H", b, 2)[0]
                d = ol.by_pid.get((b[1], gid))
                if d is None and gid in ol.by_id and ol.by_id[gid][0] == b[1]:
                    d = ol.by_id[gid][1]
            ok = d is not None and pg < ol.n and d < len(ol.details[pg]) and d < len(ol.pages[pg].cluts)
            if not ok:                                 # no such texture in the LEV: a flat polygon (drawn dark by the builder)
                idx = poly_vidx(t, r)
                b = bytearray([0] + idx + [0x30, 0x30, 0x30, 0x20]) if len(idx) == 3 else \
                    bytearray([1, 0, 0, 0] + idx + [0x30, 0x30, 0x30, 0x28])
                t = b[0]
                rep["untex"] += 1
            else:
                b[2], b[3] = d, 0
                for k in PADS.get(t, ()):
                    if k != 3:
                        b[k] = 0
        out.append((t, bytes(b)))
    gour = any(t in NIDX for t, _ in out)
    pnb = m[mm.point_normals:mm.point_normals + 8 * npn] if npn > 0 else b""
    if gour and npn <= 0:                              # V4.11 Newtown: GT3 without point normals -> per-vertex normals
        vn = vertex_normals(V, out, pn_sign)
        pnb = b"".join(struct.pack("<4h", x, y, z, 0) for x, y, z in vn)
        npn = len(V)
        o2 = []
        for t, r in out:
            if t in NIDX:
                b = bytearray(r)
                idx = poly_vidx(t, r)
                b[NIDX[t]:NIDX[t] + len(idx)] = bytes(idx)
                r = bytes(b)
            o2.append((t, r))
        out = o2
        rep["pnorm"] = True
    elif gour:
        bad = [r for t, r in out if t in NIDX and max(r[NIDX[t]:NIDX[t] + len(poly_vidx(t, r))]) >= npn]
        if bad:
            raise SourceError("%d polygons index point normals >= %d" % (len(bad), npn))
    polyn = b"".join(struct.pack("<4h", *face_normal([V[i] for i in poly_vidx(t, r)])) for t, r in out)
    nv = len(V)
    o_v, o_n = 36, 36 + 8 * nv
    o_pn = o_n + len(polyn)
    o_p = o_pn + len(pnb)
    hdr = struct.pack("<3hBB4h5i", struct.unpack_from("<h", m, 0)[0], 12, 0, 0, 0, mm.bounding_sphere, npn, nv, len(out),
                      o_v, o_p, o_n, o_pn, 0)
    blob = hdr + m[mm.vertices:mm.vertices + 8 * nv] + polyn + pnb + b"".join(r for _t, r in out)
    return blob, rep


def damage_blob(dverts, clean: bytes) -> bytes:
    """retail damage blob: clean header shape (bounding sphere of the damage set, no polygons / point normals) + the vertices
    (= polish_d1demo.convert_damage)."""
    c = _hdr(clean)
    nv = len(dverts)
    bs = max(1, int(math.sqrt(max(x * x + y * y + z * z for x, y, z in dverts))))
    hdr = struct.pack("<3hBB4h5i", -32767, 12, 0, 0, 0, min(bs, 32767), 0, nv, c.num_polys, 36, c.point_normals, 36 + 8 * nv,
                      c.point_normals, 0)
    return hdr + b"".join(struct.pack("<4h", x, y, z, 0) for x, y, z in dverts)


# ---- donors (retail Driver 1 player cars with their own damage + zones + cosmetics) ------------------------------------
_DONORS = None


def donors():
    """[(name, clean verts, damage verts, vertex zones, polygon vertex sets, cos row)] of the retail player cars Miami / San
    Francisco / Los Angeles / New York m05..m08 (DTx player rows, exe rows base + k)."""
    global _DONORS
    if _DONORS is None:
        import inputs
        import psxiso
        import polish_cars as pc
        import polish_carpack as pk
        import polish_cosmetics as pcos
        from levfile import Lev
        out = []
        with psxiso.Disc(inputs.disc_path("d1")) as disc:
            dts = {t: disc.get("/DRIVER/" + pk.D1_DT[t]) for t in ("miami", "frisco", "la", "ny")}
        for tag, _nt, _cid, src, base in pk.D1_LEVELS:
            if tag not in dts:
                continue
            cm = Lev.parse(inputs.read(src)).loadtime.get(28).data
            rows = pcos.exe_rows(base)
            ents = pc._entries(cm)
            for k in range(4):
                e = ents[5 + k]
                if e[0] == -1 or e[1] == -1:
                    continue
                cl, dm = pc._model_bytes(cm, e[0]), pc._model_bytes(cm, e[1])
                V, D = verts(cl), verts(dm)
                if len(V) != len(D):
                    continue
                row = pk.d1_rows_dtl(dts[tag], True, k)
                out.append(("%s m%02d" % (tag, 5 + k), V, D, _zones(row[:300], 50), [set(poly_vidx(t, r)) for t, r in poly_recs(cl)],
                            rows[k]))
        _DONORS = out
    return _DONORS


def _zones(row, w):
    out = []
    for z in range(6):
        lst = []
        for x in row[w * z:w * z + w]:
            if x == 255:
                break
            lst.append(x)
        out.append(lst)
    return out


def _pack_zones(lists, w):
    out = b""
    for lst in lists:
        lst = sorted(set(lst))[:w - 1]
        out += bytes(lst + [255]).ljust(w, b"\0")
    return out


def bbox(V):
    return [(min(p[k] for p in V), max(p[k] for p in V)) for k in range(3)]


def _norm(V, bb):
    return [tuple((p[k] - (bb[k][0] + bb[k][1]) / 2) / max(1, (bb[k][1] - bb[k][0]) / 2) for k in range(3)) for p in V]


def pick_donor(V):
    bb = bbox(V)
    dims = [bb[k][1] - bb[k][0] for k in range(3)]
    best = None
    for d in donors():
        db = bbox(d[1])
        dd = [db[k][1] - db[k][0] for k in range(3)]
        err = sum(abs(math.log(dims[k] / dd[k])) for k in range(3))
        if best is None or err < best[0]:
            best = (err, d)
    return best[1]


def transfer(V, donor):
    """nearest donor vertex (bounding-box normalised) for every vertex -> (damage vertices, vertex zone lists)"""
    name, DV, DD, dz, _dp, _row = donor
    bb, db = bbox(V), bbox(DV)
    nv, nd = _norm(V, bb), _norm(DV, db)
    sc = [(bb[k][1] - bb[k][0]) / max(1, db[k][1] - db[k][0]) for k in range(3)]
    near = []
    for p in nv:
        j = min(range(len(nd)), key=lambda j: sum((p[k] - nd[j][k]) ** 2 for k in range(3)))
        near.append(j)
    dmg = [tuple(int(round(V[i][k] + (DD[j][k] - DV[j][k]) * sc[k])) for k in range(3)) for i, j in enumerate(near)]
    zv = []
    for z in range(6):
        s = set(dz[z])
        zv.append([i for i, j in enumerate(near) if j in s])
    return dmg, zv, near


def poly_zones(polys, zv):
    out = []
    for z in range(6):
        s = set(zv[z])
        out.append([i for i, (t, r) in enumerate(polys) if i < 255 and set(poly_vidx(t, r)) <= s][:69])
    return out


def scale_row(row: bytes, V, donor_V) -> bytes:
    """a donor's 100-B cosmetics row fitted to this body: x / z of the 8 points and the 4 wheels x the box ratio (y kept)."""
    bb, db = bbox(V), bbox(donor_V)
    sx = (bb[0][1] - bb[0][0]) / max(1, db[0][1] - db[0][0])
    sz = (bb[2][1] - bb[2][0]) / max(1, db[2][1] - db[2][0])
    cx, cz = (bb[0][0] + bb[0][1]) / 2 - (db[0][0] + db[0][1]) / 2 * sx, (bb[2][0] + bb[2][1]) / 2 - (db[2][0] + db[2][1]) / 2 * sz
    b = bytearray(row)
    for i in range(12):
        x, y, z = struct.unpack_from("<3h", row, 8 * i)
        struct.pack_into("<3h", b, 8 * i, int(round(x * sx + cx)), y, int(round(z * sz + cz)))
    return bytes(b)


def place_under(items, ol, pa, pb, remap_b, remap_a):
    """UNDER (the underside) without touching A's top half (flag 16 = Driver 2-city targets only): a copy shrunk down to 4 x 4
    (nearest) into empty texels of A's bottom half, else of B, outside every rectangle the car uses (B textures named *DM0 with
    their three stage columns u + 64 / 128 / 192). Returns (pa, pb, remap entries) - empty when nothing fits."""
    import polish_carpack as pk
    from texpages import Page
    used = {pk.PAGE_A: set(), pk.PAGE_B: set()}

    def mark(pg, x, y, w, h):
        for j in range(max(0, y), min(256, y + h)):
            for i in range(max(0, x), min(256, x + w)):
                used[pg].add((i, j))
    for (p, d), r in list(remap_b.items()) + list(remap_a.items()):
        pg, _c, nx, ny, _ox, _oy, _ow, _oh, nw, nh = r
        mark(pg, nx, ny, nw, nh)
        if pg == pk.PAGE_B and ol.tname(p, d).endswith("DM0"):
            for k in (64, 128, 192):
                mark(pg, nx + k, ny, nw, nh)
    out = {}
    pages = {pk.PAGE_A: Page(list(pa.cluts), bytearray(pa.texels)), pk.PAGE_B: Page(list(pb.cluts), bytearray(pb.texels))}
    for p, d in items:
        x, y, w, h = ol.details[p][d][2], ol.details[p][d][3], ol.details[p][d][4] or 256, ol.details[p][d][5] or 256
        spot = None
        for s in range(5):
            nw, nh = max(4, w >> s), max(4, h >> s)
            for pgb, y0 in ((pk.PAGE_A, 128), (pk.PAGE_B, 0)):
                pg = pages[pgb]
                if len(pg.cluts) >= 31:
                    continue
                for ny in range(y0, 257 - nh, 2):
                    for nx in range(0, 257 - nw, 2):
                        if all((i, j) not in used[pgb] and not pg.get(i, j) for j in range(ny, ny + nh) for i in range(nx, nx + nw)):
                            spot = (pgb, nx, ny, nw, nh)
                            break
                    if spot:
                        break
                if spot:
                    break
            if spot:
                break
        if not spot:
            return pa, pb, {}
        pgb, nx, ny, nw, nh = spot
        pg = pages[pgb]
        src = ol.pages[p].rect(x, y, w, h)
        pg.blit(nx, ny, [bytes(src[j * h // nh][i * w // nw] for i in range(nw)) for j in range(nh)])
        mark(pgb, nx, ny, nw, nh)
        out[(p, d)] = (pgb, len(pg.cluts), nx, ny, x, y, w, h, nw, nh)
        pg.cluts.append(ol.pages[p].cluts[d])
    return pages[pk.PAGE_A], pages[pk.PAGE_B], out


# ---- one car -------------------------------------------------------------------------------------------------------------
def read_files(disc_key: str, img: str, paths):
    import psxiso
    out = {}
    try:
        with psxiso.Disc(img) as disc:
            for p in paths:
                out[p] = disc.get(p)
    except (OSError, ValueError, KeyError, FileNotFoundError) as e:
        raise SourceError("cannot read %s: %s" % (img, e))
    for p, data in out.items():
        want = SHA1.get((disc_key, p))
        if want and hashlib.sha1(data).hexdigest() != want:
            raise SourceError("%s sha1 %s, expected %s (another dump?)" % (p, hashlib.sha1(data).hexdigest(), want))
    return out


def build_car(spec: dict, files: dict, index: int, pn_sign: int, report=None) -> bytes:
    import polish_carpack as pk
    from texpages import Page, encode_compressed
    ol = OldLev(files[spec["lev"]])
    if spec["src"][0] == "car":
        clean_src, dmg_src, _low = ol.car(spec["src"][1])
    else:
        clean_src = ol.models.get(spec["src"][1])
        dmg_src = ol.models.get(spec["src"][1].replace("CLEAN", "DAM"))
    if not clean_src:
        raise SourceError("%s: no model %s" % (spec["stem"], spec["src"]))
    clean, rep = normalize(clean_src, ol, spec["tex"], pn_sign)
    V = verts(clean)
    P = poly_recs(clean)
    if len(V) > 128 or len(P) > 260:
        raise SourceError("%s: %d v / %d p over the player budget" % (spec["stem"], len(V), len(P)))
    donor = pick_donor(V)
    tdmg, tzv, _near = transfer(V, donor)
    D = verts(dmg_src) if dmg_src else None
    if D is not None and len(D) != len(V):
        D = None
    dmg_from = "own" if D is not None else "donor " + donor[0]
    mdmg = damage_blob(D if D is not None else tdmg, clean)

    # damage zones: V4.11's own player row when the car is a V4.11 player choice, else transferred from the donor
    zv, pz, zone_from = None, None, "donor " + donor[0]
    if spec.get("dt") and spec["dt"][0] in files:
        dt = files[spec["dt"][0]]
        k = spec["dt"][1]
        v = 4 + 300 * k
        p = 4 + 2400 + 420 * k                     # V4.11 layout: 4 player + 4 civ vertex rows, then 4 + 4 polygon rows
        zv2, pz2 = _zones(dt[v:v + 300], 50), _zones(dt[p:p + 420], 70)
        if all(i < len(V) for z in zv2 for i in z) and all(i < len(P) for z in pz2 for i in z) and sum(map(len, zv2)) > 30:
            zv, pz, zone_from = zv2, pz2, "V4.11 %s row %d" % (spec["dt"][0].split("/")[-1], k)
    if zv is None:
        zv = tzv
        pz = poly_zones(P, zv)
    dmgr = struct.pack("<I", 0) + _pack_zones(zv, 50) + _pack_zones(pz, 70)

    # textures (polish_carpack D1 rules: B = the main page verbatim, A = the rest)
    cnt = {}
    refs = pk.texrefs(clean, cnt)
    main = max({p for p, _d in refs}, key=lambda p: cnt.get(p, 0))
    remap, a_items = {}, []
    for p, d in sorted(refs):
        x, y, w, h = ol.details[p][d][2], ol.details[p][d][3], ol.details[p][d][4] or 256, ol.details[p][d][5] or 256
        if p == main and d < 31:
            remap[(p, d)] = (pk.PAGE_B, d, x, y, x, y, w, h, w, h)
        else:
            a_items.append((p, d))
    src_b = ol.pages[main]
    pb = Page(list(src_b.cluts[:31]), bytearray(src_b.texels))
    under = [it for it in a_items if ol.tname(*it) == "UNDER"]
    a_items = [it for it in a_items if it not in under]
    pa, pb, ra, ainfo = pk.page_a_general(a_items, ol.pages, ol.ti, pb, ol.details[main], lambda p, d: False)
    if under:                                          # the underside: a small copy in empty texels outside the used rects
        pa, pb, r_u = place_under(under, ol, pa, pb, remap, ra)
        ra.update(r_u)
        if not r_u:
            pa, pb, ra2, ainfo2 = pk.page_a_general(a_items + under, ol.pages, ol.ti, Page(list(src_b.cluts[:31]),
                                                    bytearray(src_b.texels)), ol.details[main], lambda p, d: False)
            ra, ainfo = ra2, ainfo2
    if ainfo["left"]:
        raise SourceError("%s: textures without room: %s" % (spec["stem"], [ol.tname(*it) for it in ainfo["left"]]))
    remap.update(ra)
    tops = sorted({ol.tname(*k) for k, r in ra.items() if r[0] == pk.PAGE_A and r[3] < 128})
    mcln = pk.remap_polys(clean, remap)
    staged = {(pk.PAGE_B, d) for (p, d), r in remap.items() if r[0] == pk.PAGE_B and p == main and ol.tname(p, d).endswith("DM0")}
    lvlr = bytearray(256)
    for i, (q, ty) in enumerate(pk._polys(mcln)):
        if i < 256 and ty in pk.TEXTURED and (mcln[q + 1], mcln[q + 2]) not in staged:
            lvlr[i] = 3

    # cosmetics: V4.11's own row, else the donor's fitted to the body
    if spec.get("cos"):
        exe = files["/DRIVER/DRIVER.EXE"]
        o = V411_COS + (V411_BLOCK[spec["cos"][0]] * 8 + spec["cos"][1]) * 100
        cosr, cos_from = exe[o:o + 100], "V4.11 %s row %d" % spec["cos"]
    else:
        cosr, cos_from = scale_row(donor[5], V, donor[1]), "donor %s fitted" % donor[0]
    sx, sz = pk.D1_CAR["shadow"]
    shdw = struct.pack("<i", -1) + b"".join(struct.pack("<2i", a, b) for a, b in ((sx, sz), (-sx, sz), (sx, -sz), (-sx, -sz))) + \
        struct.pack("<3i", sx, sz, 4096)
    cbox = struct.pack("<5h", pk.D1_CAR["box_x"], pk.D1_CAR["box_z"], 0, pk.D1_CAR["wall_x"], pk.D1_CAR["box_y"])
    flags = 16 if ainfo["top"] else 0
    info = struct.pack("<5i", 1, 7, index, flags, -1) + pk.font_safe(spec["label"]).encode("latin-1")[:47].ljust(48, b"\0")
    ch = [pk.chunk("INFO", info), pk.chunk("MCLN", struct.pack("<i", len(mcln)) + mcln),
          pk.chunk("MDMG", struct.pack("<i", len(mdmg)) + mdmg),
          pk.chunk("PGA ", encode_compressed(pa)), pk.chunk("PGB ", encode_compressed(pb)), pk.chunk("COSR", cosr),
          pk.chunk("WHEL", struct.pack("<h", pk.D1_CAR["wheel"])), pk.chunk("CBOX", cbox), pk.chunk("SHDW", shdw),
          pk.chunk("DMGR", dmgr), pk.chunk("LVLR", bytes(lvlr)), pk.chunk("SNDB", pk.d1_sndb()),
          pk.chunk("HNDL", struct.pack("<2h", 224, 1120))]
    data = b"CPK1" + struct.pack("<II", 1, len(ch)) + b"".join(ch)
    import polish_d1demo
    bad = polish_d1demo.check(data)
    if bad:
        raise SourceError("%s: pack check failed: %s" % (spec["stem"], bad))
    if report is not None:
        report.append("%s: %d B '%s' | %d v / %d p (types 16/17 %d, untextured %d, point normals %s) | B page %d (%d CLUTs) A %s"
                      " (%d CLUTs, top %s) | damage %s, zones %s (%s) | cos %s wheels %s | LVLR staged %d" % (
                          spec["stem"], len(data), spec["label"], len(V), len(P), rep["flat16"], rep["untex"],
                          "made" if rep["pnorm"] else "own", main, len(pb.cluts), ainfo["mode"].strip(), len(pa.cluts),
                          "%s %s" % (ainfo["top"], tops) if tops else ainfo["top"], dmg_from, [len(z) for z in zv], zone_from, cos_from,
                          [struct.unpack_from("<3h", cosr, 64 + 8 * i) for i in range(4)], 256 - lvlr.count(3)))
    return data


def build_disc(disc_key: str, img: str, outdir: str, report=None) -> dict:
    """build every car of one disc into outdir; returns {stem: path} (cars that failed are logged and left out)."""
    import polish_carpack as pk
    import psxiso
    import inputs
    specs = [(i, s) for i, s in enumerate(CARS) if s["disc"] == disc_key]
    paths = sorted({s["lev"] for _i, s in specs} | {s["dt"][0] for _i, s in specs if s.get("dt")} |
                   ({"/DRIVER/DRIVER.EXE"} if any(s.get("cos") for _i, s in specs) else set()))
    files = read_files(disc_key, img, paths)
    with psxiso.Disc(inputs.disc_path("d1")) as disc:      # Driver 1's shared engine / horn for the SNDB (as polish_d1demo)
        pk.D1_VOICES = disc.get("/DRIVER/SOUND/VOICES.BLK")
    sign = point_normal_sign()
    os.makedirs(outdir, exist_ok=True)
    out = {}
    for i, s in specs:
        try:
            data = build_car(s, files, i + 1, sign, report)
        except (SourceError, ValueError, AssertionError) as e:
            print("C704: %s not built: %s" % (s["stem"], e))
            continue
        p = os.path.join(outdir, s["stem"] + ".cpk")
        with open(p, "wb") as f:
            f.write(data)
        out[s["stem"]] = p
    return out


def tool_md5() -> str:
    h = hashlib.md5()
    for f in ("c704_betacars.py", "polish_carpack.py", "polish_d1demo.py", "texpages.py"):
        h.update(open(os.path.join(HERE, f), "rb").read())
    return h.hexdigest()[:12]


def outputs() -> dict:
    """{stem: pack path or None} for every C704 car (Prepare: built once per disc into the setup cache; None = disc missing)."""
    import beta_discs
    res = {s["stem"]: None for s in CARS}
    for key in ("d1beta411", "d1demo44"):
        if not any(s["disc"] == key for s in CARS) or not beta_discs.present(key):
            continue
        img = beta_discs.image(key)
        out = beta_discs.cache_dir(key, img, "c704|" + tool_md5())
        want = [s["stem"] for s in CARS if s["disc"] == key]
        stamp = os.path.join(out, "c704.done")
        if not os.path.isfile(stamp):
            got = build_disc(key, img, out)
            open(stamp, "w").write("\n".join(sorted(got)))
            print("C704: %s -> %s (%d / %d cars)" % (DISC_NAME[key], out, len(got), len(want)))
        for st in want:
            p = os.path.join(out, st + ".cpk")
            res[st] = p if os.path.isfile(p) else None
    return res


def rows(demo_car):
    """build_package rows: [((1, 7, k, 0), pack path or None, stem, label)] - the Euro Demo 43 Buick first, then CARS."""
    got = outputs()
    out = [((1, 7, 0, 0), demo_car, BUICK["stem"], BUICK["label"])]
    for i, s in enumerate(CARS):
        out.append(((1, 7, i + 1, 0), got[s["stem"]], s["stem"], s["label"]))
    return out


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "status"
    if cmd == "build":
        import beta_discs
        outdir = sys.argv[2] if len(sys.argv) > 2 else None
        rep = []
        for key in ("d1beta411", "d1demo44"):
            if not beta_discs.present(key):
                print("C704: %s absent" % DISC_NAME[key])
                continue
            img = beta_discs.image(key)
            od = outdir or beta_discs.cache_dir(key, img, "c704|" + tool_md5())
            got = build_disc(key, img, od, rep)
            print("C704: %s -> %s (%d cars)" % (DISC_NAME[key], od, len(got)))
        print("\n".join(rep))
    else:
        for st, p in outputs().items():
            print("%-24s %s" % (st, p or "missing"))


if __name__ == "__main__":
    main()
