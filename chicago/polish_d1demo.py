"""polish_d1demo.py - C173: the yellow beta Buick of the Driver 1 December-1998 demo (Euro Demo 43) as a CPK1 car pack.

    python polish_d1demo.py ISO OUTDIR [--name d1demo_miami_buick.cpk]

ISO = the user's own "Euro Demo 43 (Europe) (Track 01).bin" (MODE2/2352, or the .cue). OPTIONAL input: the pack is built at
install time from the user's disc and never shipped. Exit 0 = built, 2 = disc missing / unreadable, 3 = a demo file's sha1
differs (other dump / disc), 4 = a conversion / pack check failed. Also needs the Driver 1 disc (inputs: d1_MIAMI.lev, DTM.BIN,
VOICES.BLK) like polish_carpack --d1.

Sources (NOTES 'C173', FINDINGS 'Driver 1 December 1998 demo'):
  - demo /DRIVER/LEVELS/MIAMI.LEV (old Driver 1 layout: plain lump chain, ends at type 255; TEXTURES lump 0 = pages + TEXINF
    with global texture ids, MODELS lump 1, TEXTURENAMES 5, MODELNAMES 12): PLAYERCAR1CLEAN / PLAYERCAR1DAM.
  - demo /DRIVER/DRIVER.EXE: cosmetics row 0 (file 0x53778, 0x104 B: 14 x {int32 x, y, z, pad} light pairs + wheels + tail).
  - retail Miami (Driver 1 disc): model m05 (the Buick Skylark, same 126 vertices) for the per-polygon normals of the shared
    polygons and the polygon damage zones; DTM.BIN player row 0 (DentCar zones); VOICES.BLK (the shared Driver 1 SNDB).
Conversion to retail's player-car format:
  - polygons: u16 global texture id at +2 -> (page, detail) by TEXINF, detail at +2, +3 = 0, pad bytes zeroed; header
    flags2 12, instance 0, tri_verts 0, zBias 0 (= retail m05); retail's per-polygon normal block added (num_polys x 8 B:
    face normal x 4096 + plane distance n.p / 4096): copied from m05 for the 169 polygons with the same vertex order,
    computed for the rest (cross(v1 - v0, v2 - v0), distance at the centroid: matches m05's own words 175 / 233, rest +-1).
    The colour word of a shared polygon is m05's; the demo's point normals and normal indices are kept (self-consistent).
  - MDMG = header + the demo's damage vertices (retail damage blobs carry no polygons). MLOW: none (the demo's
    PLAYERCAR1LOW has broken texture ids; retail Miami's Buick m05 has no low model either).
  - textures: PGB = demo page 53 (the yellow '0' body set + damage columns u+64 / 128 / 192) verbatim, CLUT = detail;
    PGA v128..255 = demo page 27's bottom half (PBK1 / PBK2 / PFR2 + DAM1-3 columns = retail's page-A layout); 0BD12 /
    0BD13 (window glass, no damage stages) and UNDER by polish_carpack.page_a_general's free-texel rules (as the retail packs).
  - COSR from the demo row (head, front / back indicator, brake, reverse, exhaust, damage smoke, fire, wheels, tail); WHEL 73,
    CBOX / SHDW / HNDL = polish_carpack's D1 values; DMGR = DTM player row 0 vertex zones (same vertices) + polygon zones
    remapped (shared polygons by vertex order, m05 triangles that split a demo quad -> that quad), rule 0; LVLR 0 (Driver 1
    player rule) / 3 for textures without stage copies; SNDB = polish_carpack.d1_sndb() (Driver 1's shared engine / horn).
  - INFO: game 1, city 0 (Miami), model 5, flags 0x40 (C173 proposal: 'optional-disc pack') | 16 if A's top was used.
"""
from __future__ import annotations

import collections
import hashlib
import math
import os
import struct
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

DEMO_LEV = ("/DRIVER/LEVELS/MIAMI.LEV", "e26039b57991ad783a371fb1332ac4b6a64442ae")
DEMO_EXE = ("/DRIVER/DRIVER.EXE", "39c202754849a6f75d4e705409042bd7a2f1f9b4")
COS_ROW = 0x53778                    # demo exe file offset of cosmetics row 0 (RAM 0x80062F78), 0x104 B
NAME = "1970 Buick Skylark (1998 demo)"
FLAG_OPTIONAL = 0x40                 # proposed INFO / index.bin flag: built from an optional disc (Euro Demo 43)
OUT_NAME = "d1demo_miami_buick.cpk"
VI = {0: (1, 3), 20: (4, 3), 21: (4, 4), 22: (4, 3), 23: (4, 4)}      # type -> (vertex index offset, count)
TEX_T = (20, 21, 22, 23)
PADS = {20: (7, 14, 15), 22: (7, 11, 18, 19)}
COLOUR = {20: 16, 21: 16, 22: 20, 23: 20}                              # offset of the 4-byte colour / code word


class DiscError(Exception):
    pass


class WrongDisc(Exception):
    pass


def lumps(d: bytes) -> dict:
    """Old Driver 1 LEV: {type: (data offset, bytes)} of the plain lump chain (ends at type 255)."""
    p, out = 0, {}
    while p + 8 <= len(d):
        t, n = struct.unpack_from("<II", d, p)
        if t == 255:
            break
        out.setdefault(t, (p + 8, d[p + 8:p + 8 + n]))
        p = (p + 8 + n + 3) & ~3
    return out


def read_demo(iso: str):
    import psxiso
    try:
        with psxiso.Disc(iso) as disc:
            lev, exe = disc.get(DEMO_LEV[0]), disc.get(DEMO_EXE[0])
    except (OSError, ValueError, KeyError, FileNotFoundError) as e:
        raise DiscError("cannot read %s: %s" % (iso, e))
    for (path, want), data in ((DEMO_LEV, lev), (DEMO_EXE, exe)):
        got = hashlib.sha1(data).hexdigest()
        if got != want:
            raise WrongDisc("%s sha1 %s, expected %s (not the Euro Demo 43 (Europe) disc?)" % (path, got, want))
    return lev, exe


def demo_level(lev: bytes):
    """(ti, pages, models by name, name(page, detail)); ti.details[p][d] = (id, name offset, x, y, w, h) like texpages."""
    from texpages import decode_compressed
    L = lumps(lev)
    tx, tn = L[0][1], L[5][1]
    n = struct.unpack_from("<i", tx, 0)[0]
    p, det = 8 + 8 * (n + 1), []
    for _ in range(n):
        nd = struct.unpack_from("<i", tx, p)[0]
        det.append([struct.unpack_from("<HH4B", tx, p + 4 + 8 * k) for k in range(nd)])
        p += 4 + 8 * nd
    tpos = [struct.unpack_from("<II", tx, 8 + 8 * i) for i in range(n + 1)]

    class Pages(dict):
        def __missing__(self, pg):
            self[pg] = decode_compressed(tx[8 + tpos[pg][1]:])[0]
            return self[pg]
    pages = Pages()
    names = [s.decode("latin-1").strip() for s in L[12][1].split(b"\0")]
    raw = L[1][1]
    cnt, q, models = struct.unpack_from("<i", raw, 0)[0], 4, {}
    for i in range(cnt):
        sz = struct.unpack_from("<i", raw, q)[0]
        q += 4
        if sz > 0:
            models.setdefault(names[i], raw[q:q + sz])
            q += sz
    ti = types.SimpleNamespace(details=det, permanent=[])
    tname = lambda pg, d: tn[det[pg][d][1]:tn.index(b"\0", det[pg][d][1])].decode("latin-1")
    return ti, pages, models, tname


def polys(data: bytes):
    """[(offset, type, record bytes)] of a model blob (no size prefix)."""
    from models import Model, POLY_SIZES
    m = Model.parse(-1, data)
    q, out = m.poly_block, []
    for _ in range(m.num_polys):
        t = data[q] & 31
        out.append((q, t, data[q:q + POLY_SIZES[t]]))
        q += POLY_SIZES[t]
    return out


def verts(data: bytes):
    from models import Model
    m = Model.parse(-1, data)
    return [struct.unpack_from("<3h", data, m.vertices + 8 * k) for k in range(m.num_vertices)]


def face_normal(vs):
    a, b, c = vs[0], vs[1], vs[2]
    u = [b[k] - a[k] for k in range(3)]
    v = [c[k] - a[k] for k in range(3)]
    cr = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    ln = math.sqrt(sum(x * x for x in cr)) or 1.0
    n = [int(round(x / ln * 4096)) for x in cr]
    cen = [sum(p[k] for p in vs) / len(vs) for k in range(3)]
    return n + [int(round(sum(n[k] * cen[k] for k in range(3)) / 4096))]


def convert_clean(clean: bytes, ti, ret: bytes):
    """Demo PLAYERCAR1CLEAN -> retail layout (header 36 | verts | poly normals | point normals | polys).
    Returns (model blob, demo poly index -> retail m05 poly index (same vertex order), demo-only -> m05 indices it covers)."""
    from models import Model
    m, mr = Model.parse(-1, clean), Model.parse(-1, ret)
    npn = struct.unpack_from("<h", clean, 10)[0]
    vb = verts(clean)
    assert vb == verts(ret), "demo Buick vertices differ from retail Miami m05"
    pd, pr = polys(clean), polys(ret)
    rnorm = ret[mr.normals:mr.point_normals]
    key = lambda t, r: (t, bytes(r[VI[t][0]:VI[t][0] + VI[t][1]]))
    ridx = {key(t, r): j for j, (_q, t, r) in enumerate(pr)}
    shared = {i: ridx[key(t, r)] for i, (_q, t, r) in enumerate(pd) if key(t, r) in ridx}
    vset = lambda t, r: set(r[VI[t][0]:VI[t][0] + VI[t][1]])
    rest_r = [j for j in range(len(pr)) if j not in shared.values()]
    cover = collections.defaultdict(list)
    for i, (_q, t, r) in enumerate(pd):
        if i not in shared:
            cover[i] = [j for j in rest_r if vset(pr[j][1], pr[j][2]) <= vset(t, r)]
    by_id = {}
    for pg, dl in enumerate(ti.details):
        for d, e in enumerate(dl):
            by_id[(pg, e[0])] = d
    out_p, out_n = bytearray(), bytearray()
    for i, (_q, t, r) in enumerate(pd):
        b = bytearray(r)
        if t in TEX_T:
            tid = struct.unpack_from("<H", b, 2)[0]
            d = by_id.get((b[1], tid))
            if d is None:
                raise ValueError("poly %d: texture id %d not on page %d" % (i, tid, b[1]))
            b[2], b[3] = d, 0
            for k in PADS.get(t, ()):
                b[k] = 0
            if i in shared:
                o = COLOUR[t]
                b[o:o + 4] = pr[shared[i]][2][o:o + 4]
        out_p += b
        if i in shared:
            out_n += rnorm[8 * shared[i]:8 * shared[i] + 8]
        else:
            o, n = VI[t]
            out_n += struct.pack("<4h", *face_normal([vb[k] for k in b[o:o + n]]))
    nv = m.num_vertices
    o_v, o_n = 36, 36 + 8 * nv
    o_pn = o_n + len(out_n)
    o_p = o_pn + 8 * npn
    hdr = struct.pack("<3hBB4h5i", struct.unpack_from("<h", clean, 0)[0], 12, 0, 0, 0, m.bounding_sphere, npn, nv, m.num_polys,
                      o_v, o_p, o_n, o_pn, 0)
    blob = hdr + clean[m.vertices:m.vertices + 8 * nv] + bytes(out_n) + clean[m.point_normals:m.point_normals + 8 * npn] + bytes(out_p)
    return blob, shared, cover


def convert_damage(dmg: bytes, clean_blob: bytes) -> bytes:
    """Retail damage blob = the clean header (bounding sphere of the damage model, no point normals) + the damage vertices."""
    from models import Model
    m, c = Model.parse(-1, dmg), Model.parse(-1, clean_blob)
    nv = m.num_vertices
    hdr = struct.pack("<3hBB4h5i", -32767, 12, 0, 0, 0, m.bounding_sphere, 0, nv, c.num_polys,
                      36, c.point_normals, 36 + 8 * nv, c.point_normals, 0)
    return hdr + dmg[m.vertices:m.vertices + 8 * nv]


def cos_row(exe: bytes, template: bytes) -> bytes:
    """Demo row 0 (14 x {int32 x, y, z, pad}: head L/R, front ind L/R, back ind L/R, brake L/R, reverse, -, -, exhaust,
    damage smoke, fire; +0xE0 wheels 4 x {3 h, pad}; +0x100 tail) -> retail's 100-B row (8 SVECTOR + 4 wheels + tail)."""
    r = exe[COS_ROW:COS_ROW + 0x104]
    v = [struct.unpack_from("<3i", r, 16 * i) for i in range(14)]
    pts = [v[1], v[3], v[5], v[7], v[8], v[11], v[12], v[13]]
    out = b"".join(struct.pack("<4h", x, y, z, 0) for x, y, z in pts)
    out += b"".join(struct.pack("<3hh", *struct.unpack_from("<3h", r, 0xE0 + 8 * i), 0) for i in range(4))
    out += r[0x100:0x104]
    assert len(out) == len(template) == 100
    return out


def zones(row: bytes, w: int):
    out = []
    for z in range(6):
        lst = []
        for x in row[w * z:w * z + w]:
            if x == 255:
                break
            lst.append(x)
        out.append(lst)
    return out


def pack_zones(lists, w: int) -> bytes:
    out = b""
    for lst in lists:
        if len(lst) >= w:
            raise ValueError("damage zone with %d entries (max %d)" % (len(lst), w - 1))
        out += bytes(lst + [255]).ljust(w, b"\0")
    return out


def check(data: bytes) -> list:
    """Offline checks as for the other packs: page bytes 0xFA / 0xFB only, CLUT index < the page's CLUT count, page blocks
    < 40960, models < 32 KB, clean <= 128 v / 260 p, PGA texels only in v128..255 unless flag 16, zones / LVLR sizes."""
    import polish_carpack as pk
    from models import Model
    from texpages import decode_compressed
    n = struct.unpack_from("<I", data, 8)[0]
    q, ch = 12, {}
    for _ in range(n):
        t, s = data[q:q + 4].decode(), struct.unpack_from("<I", data, q + 4)[0]
        ch[t] = data[q + 8:q + 8 + s]
        q += 8 + s + (-s % 4)
    bad = []
    flags = struct.unpack_from("<i", ch["INFO"], 12)[0]
    pa, pb = decode_compressed(ch["PGA "])[0], decode_compressed(ch["PGB "])[0]
    for tag in ("PGA ", "PGB "):
        if len(ch[tag]) >= 40960:
            bad.append("%s %d B" % (tag, len(ch[tag])))
    if len(pa.cluts) > 32 or len(pb.cluts) > 32:
        bad.append("CLUTs A %d B %d" % (len(pa.cluts), len(pb.cluts)))
    if not flags & 16 and any(pa.texels[:128 * 128]):
        bad.append("PGA top half used without flag 16")
    for tag in ("MCLN", "MDMG", "MLOW"):
        if tag not in ch:
            continue
        blob = ch[tag][4:]
        if len(blob) >= 32768 or struct.unpack_from("<i", ch[tag], 0)[0] != len(blob):
            bad.append("%s size" % tag)
        m = Model.parse(-1, blob)
        if tag == "MCLN" and (m.num_vertices > 128 or m.num_polys > 260):
            bad.append("MCLN %d v / %d p" % (m.num_vertices, m.num_polys))
        if tag == "MDMG":
            continue
        for q2, t in pk._polys(blob):
            if t in pk.TEXTURED and blob[q2 + 1] != 0xFF:
                pg = {0xFA: pa, 0xFB: pb}.get(blob[q2 + 1])
                if pg is None:
                    bad.append("%s poly @%d page byte %d" % (tag, q2, blob[q2 + 1]))
                elif blob[q2 + 2] >= len(pg.cluts) or blob[q2 + 3] != 0:
                    bad.append("%s poly @%d CLUT %d / %d" % (tag, q2, blob[q2 + 2], len(pg.cluts)))
    if len(ch["DMGR"]) != 724 or len(ch["LVLR"]) != 256 or len(ch["COSR"]) != 100:
        bad.append("DMGR / LVLR / COSR size")
    return bad


# C176 (Polish 01.11., user rule 'a car's own engine / horn if the data has one, else its city's player car'): the demo has its
# own engine. Its level-start channel function 0x8001E480 (= retail FUN_8004C438) starts ch 0 = SOUND.SBK s1 (retail: ch 0 =
# VOICES lump 0 s1, the engine), ch 2 = s6 (= retail s3, the same sound re-encoded, retail ch 3), ch 3 / 4 = s7 (= retail siren
# s4, byte-identical, retail ch 5 / 6); no separate idle loop, no pad-driven horn call found -> horn = Miami's player horn (s8).
# CHI_POLISH_DEMO_SND=1: SNDB = demo s1 as engine and idle (11025 Hz, 2,112 B) + retail s8 horn; default = the D1 SNDB.
DEMO_SND = os.environ.get("CHI_POLISH_DEMO_SND", "") == "1"
DEMO_SBK = ("/DRIVER/SOUND/SOUND.SBK", "4b26d9c72544d41067323f6368933f8f089d2219")


def demo_sndb(iso: str) -> bytes:
    import psxiso
    import polish_carpack as pk
    with psxiso.Disc(iso) as disc:
        sbk = disc.get(DEMO_SBK[0])
    if hashlib.sha1(sbk).hexdigest() != DEMO_SBK[1]:
        raise WrongDisc("%s sha1 mismatch" % DEMO_SBK[0])
    n = struct.unpack_from("<I", sbk, 0)[0]
    o, size, loop, rate = struct.unpack_from("<4I", sbk, 4 + 16 * 1)
    eng = sbk[4 + 16 * n + o: 4 + 16 * n + o + size]
    horn = [c for c in _sndb_samples(pk.d1_sndb()) if c[0] == 2][0]
    smp = [(0, rate, loop, eng), (1, rate, loop, eng), horn]
    return struct.pack("<I", 3) + b"".join(struct.pack("<4I", k, r, l, len(d)) + d + bytes(-len(d) % 4) for k, r, l, d in smp)


def _sndb_samples(c: bytes):
    n, p, out = struct.unpack_from("<I", c, 0)[0], 4, []
    for _ in range(n):
        k, r, l, sz = struct.unpack_from("<4I", c, p)
        out.append((k, r, l, c[p + 16:p + 16 + sz]))
        p += 16 + sz + (-sz % 4)
    return out


def build(iso: str, outdir: str, name: str = OUT_NAME) -> str:
    import inputs
    import psxiso
    import polish_carpack as pk
    import polish_cars as pc
    import polish_cosmetics as pcos
    from levfile import Lev
    from models import Model
    from texpages import Page, encode_compressed
    lev, exe = read_demo(iso)
    ti, pages, models, tname = demo_level(lev)
    rl = Lev.parse(inputs.read("d1_MIAMI.lev"))
    cm = rl.loadtime.get(28).data
    e5 = pc._entries(cm)[5]
    ret = pc._model_bytes(cm, e5[0])
    with psxiso.Disc(inputs.disc_path("d1")) as disc:
        dtm = disc.get("/DRIVER/DTM.BIN")
        pk.D1_VOICES = disc.get("/DRIVER/SOUND/VOICES.BLK")
    clean, shared, cover = convert_clean(models["PLAYERCAR1CLEAN"], ti, ret)
    mdmg_raw = convert_damage(models["PLAYERCAR1DAM"], clean)

    # textures: B = the page with most polygons (demo 53), A = the rest by polish_carpack's D1 rules
    cnt = {}
    refs = pk.texrefs(clean, cnt)
    main = max({p for p, _d in refs}, key=lambda p: cnt.get(p, 0))
    remap, a_items = {}, []
    for p, d in sorted(refs):
        x, y, w, h = ti.details[p][d][2], ti.details[p][d][3], ti.details[p][d][4] or 256, ti.details[p][d][5] or 256
        if p == main and d < 31:
            remap[(p, d)] = (pk.PAGE_B, d, x, y, x, y, w, h, w, h)
        else:
            a_items.append((p, d))
    src_b = pages[main]
    pb = Page(list(src_b.cluts[:31]), bytearray(src_b.texels))
    pa, pb, ra, ainfo = pk.page_a_general(a_items, pages, ti, pb, ti.details[main], lambda p, d: False)
    if ainfo["left"]:
        raise ValueError("textures without room: %s" % [tname(*it) for it in ainfo["left"]])
    remap.update(ra)
    mcln = pk.remap_polys(clean, remap)

    # damage zones: DTM player row 0 (Miami choice 0 = m05); polygon zones -> demo indices
    row = pk.d1_rows_dtl(dtm, True, 0)
    pz = zones(row[300:], 70)
    r2d = {j: i for i, j in shared.items()}
    new = []
    for lst in pz:
        s = set()
        for j in lst:
            if j in r2d:
                s.add(r2d[j])
            else:
                s.update(i for i, js in cover.items() if j in js)
        new.append(sorted(s))
    dmgr = struct.pack("<I", 0) + row[:300] + pack_zones(new, 70)

    # LVLR: 0 = Driver 1's player rule (+64 per stage) where the texture has its stage columns in the pack, else 3
    staged = {(r[0], r[1]) for k, r in remap.items() if (r[0] == pk.PAGE_B and k[0] == main) or k in ainfo["twinned"]}
    lvlr = bytearray(256)
    for i, (q, ty) in enumerate(pk._polys(mcln)):
        if i < 256 and ty in pk.TEXTURED and (mcln[q + 1], mcln[q + 2]) not in staged:
            lvlr[i] = 3

    template = pcos.exe_rows(0x00)[0]                     # retail Miami choice 0 (the Buick) row: layout reference
    cosr = cos_row(exe, template)
    sx, sz = pk.D1_CAR["shadow"]
    shdw = struct.pack("<i", -1) + b"".join(struct.pack("<2i", a, b) for a, b in ((sx, sz), (-sx, sz), (sx, -sz), (-sx, -sz))) + \
        struct.pack("<3i", sx, sz, 4096)
    cbox = struct.pack("<5h", pk.D1_CAR["box_x"], pk.D1_CAR["box_z"], 0, pk.D1_CAR["wall_x"], pk.D1_CAR["box_y"])
    flags = FLAG_OPTIONAL | (16 if ainfo["top"] else 0)
    info = struct.pack("<5i", 1, 0, 5, flags, -1) + pk.font_safe(NAME).encode("latin-1")[:47].ljust(48, b"\0")
    ch = [pk.chunk("INFO", info), pk.chunk("MCLN", struct.pack("<i", len(mcln)) + mcln),
          pk.chunk("MDMG", struct.pack("<i", len(mdmg_raw)) + mdmg_raw),
          pk.chunk("PGA ", encode_compressed(pa)), pk.chunk("PGB ", encode_compressed(pb)), pk.chunk("COSR", cosr),
          pk.chunk("WHEL", struct.pack("<h", pk.D1_CAR["wheel"])), pk.chunk("CBOX", cbox), pk.chunk("SHDW", shdw),
          pk.chunk("DMGR", dmgr), pk.chunk("LVLR", bytes(lvlr)), pk.chunk("SNDB", demo_sndb(iso) if DEMO_SND else pk.d1_sndb()),
          pk.chunk("HNDL", struct.pack("<2h", 224, 1120))]
    data = b"CPK1" + struct.pack("<II", 1, len(ch)) + b"".join(ch)
    bad = check(data)
    if bad:
        raise AssertionError("pack check failed: %s" % bad)
    os.makedirs(outdir, exist_ok=True)
    out = os.path.join(outdir, name)
    with open(out, "wb") as f:
        f.write(data)
    mm = Model.parse(-1, mcln)
    print("%s: %d B, '%s' flags 0x%x | B = demo page %d (%d CLUTs) | A = %s (%d CLUTs, top %s) | %d v / %d p (%d shared with "
          "m05), normals %d copied | zones %s | LVLR 3 x %d | COSR head %s wheels %s" % (
              out, len(data), NAME, flags, main, len(pb.cluts), ainfo["mode"].strip(), len(pa.cluts), ainfo["top"],
              mm.num_vertices, mm.num_polys, len(shared), len(shared), [len(z) for z in new], lvlr.count(3),
              struct.unpack_from("<3h", cosr, 0), struct.unpack_from("<3h", cosr, 64)))
    return out


# ---- Q81 = A (user 01.11.): the demo's night-rain sky for Miami Rain ------------------------------------------------------
# /DRIVER/DATA/NRAINSKY/SKY{1..4}{A,B,C}.BMP = 12 Driver 1 sky pieces (64 x 42, 4-bit; the B row is 64 x 41: Driver 1's LoadSky
# 0x8004ED34 takes each BMP's own height (+0x16) for the upload, the band stacking and the UV table 0x800BDE40, so it is kept as
# is). Retail SKY.BIN order: piece i = SKY<i % 4 + 1><'ABC'[i // 4]>, each BMP padded to 4 bytes. Not in retail (retail
# dropped the night-rain sky: Miami rain = sky 6 by day and night). Output = a one-sky SKY.BIN (polish_sky.read_skybin format)
# that the install step appends to the package SKY.BIN; its dome fill colour = the zenith (polish_sky.fill_table rule).
NRAIN_DIR = "/DRIVER/DATA/NRAINSKY"
NRAIN_SHA1 = "111267483bfd274275d141eb7b1872fc17157755"      # the 12 BMPs concatenated in piece order (17,416 B)
SKY_NAME = "d1demo_miami_nrain.sky"
FIX_TILE = True                                              # Q82 A: SKY3A palette fix (--original-sky: off)
RAIN_MUL = 0x3C / 0x80                                       # Driver 1's rain sky multiplier (FUN_8004F200 0x8004F330)


def nrain_pieces(iso: str) -> list:
    import psxiso
    try:
        with psxiso.Disc(iso) as disc:
            raw = [disc.get("%s/SKY%d%s.BMP" % (NRAIN_DIR, i % 4 + 1, "ABC"[i // 4])) for i in range(12)]
    except (OSError, ValueError, KeyError, FileNotFoundError) as e:
        raise DiscError("cannot read %s: %s" % (iso, e))
    got = hashlib.sha1(b"".join(raw)).hexdigest()
    if got != NRAIN_SHA1:
        raise WrongDisc("%s sha1 %s, expected %s" % (NRAIN_DIR, got, NRAIN_SHA1))
    pieces = [b + bytes(-len(b) % 4) for b in raw]
    if FIX_TILE:
        pieces, f = fix_dark_tile(pieces)
        print("NRAINSKY: SKY3A palette x (%.2f, %.2f, %.2f) (Q82 A; --original-sky keeps the demo's)" % tuple(f))
    return pieces


def fix_dark_tile(pieces: list, k: int = 2) -> tuple:
    """Q82 A (user 01.11.): SKY3A (piece 2, top band u 128..191) is about half as bright as its neighbours in the demo's art.
    Palette only (texels unchanged): its 16 colours x a per-channel factor = the neighbours' seam texels (piece 1's right
    column, piece 3's left column, the B row's top rows under it) / its own seam texels. Returns (pieces, factors)."""
    pano = sky_panorama(pieces)
    x0 = 64 * (k % 4)
    pairs = [((x0 - 2, x0), (x0, x0 + 2), (0, 42)), ((x0 + 64, x0 + 66), (x0 + 62, x0 + 64), (0, 42))]
    nb, own = [0, 0, 0], [0, 0, 0]
    for (nxa, nxb), (oxa, oxb), (ya, yb) in pairs:
        for y in range(ya, yb):
            for xn, xo in zip(range(nxa, nxb), range(oxa, oxb)):
                for c in range(3):
                    nb[c] += pano.getpixel((xn, y))[c]
                    own[c] += pano.getpixel((xo, y))[c]
    for x in range(x0, x0 + 64):
        for yn, yo in ((42, 41), (43, 40)):
            for c in range(3):
                nb[c] += pano.getpixel((x, yn))[c]
                own[c] += pano.getpixel((x, yo))[c]
    f = [nb[c] / max(1, own[c]) for c in range(3)]
    b = bytearray(pieces[k])
    for i in range(16):                                  # BMP palette at 54: b, g, r, 0
        for j, c in enumerate((2, 1, 0)):
            b[54 + 4 * i + j] = min(255, int(round(b[54 + 4 * i + j] * f[c])))
    out = list(pieces)
    out[k] = bytes(b)
    return out, f


def sky_panorama(pieces: list, mul: float = 1.0):
    """256 x (sum of the band heights) RGB panorama, bands stacked by each BMP's own height (as LoadSky), x mul."""
    import io
    from PIL import Image
    ims = [Image.open(io.BytesIO(b)).convert("RGB") for b in pieces]
    hs = [ims[4 * r].size[1] for r in range(3)]
    pano = Image.new("RGB", (256, sum(hs)))
    for i, im in enumerate(ims):
        pano.paste(im, ((i % 4) * 64, sum(hs[:i // 4])))
    if mul != 1.0:
        pano = pano.point(lambda c: int(c * mul))
    return pano


def build_sky(iso: str, outdir: str, name: str = SKY_NAME):
    import polish_sky
    pieces = nrain_pieces(iso)
    data = polish_sky.write_skybin([pieces])
    assert polish_sky.read_skybin(data) == [pieces]
    fill = polish_sky.fill_table(polish_sky.write_skybin([pieces] * (polish_sky.NSKY + 1)))[-4:]
    os.makedirs(outdir, exist_ok=True)
    out = os.path.join(outdir, name)
    with open(out, "wb") as f:
        f.write(data)
    print("%s: %d B, one sky (12 BMPs, band heights %s), fill colour %s" % (
        out, len(data), [struct.unpack_from("<i", p, 22)[0] for p in pieces[::4]], tuple(fill[:3])))
    return out, fill


def preview(iso: str, png: str):
    """Q81 preview: NRAINSKY vs retail Miami rain sky 6, both at Driver 1's rain brightness (x 0x3C / 0x80 = 47 %)."""
    import inputs
    import polish_sky
    from PIL import Image, ImageDraw
    a = sky_panorama(nrain_pieces(iso), RAIN_MUL)
    b = sky_panorama(polish_sky.read_skybin(inputs.read("d1_SKY.BIN"))[6], RAIN_MUL)
    W = Image.new("RGB", (2 * 512 + 24, 252 + 20), (32, 32, 32))
    W.paste(a.resize((512, 2 * a.size[1]), Image.NEAREST), (0, 20))
    W.paste(b.resize((512, 2 * b.size[1]), Image.NEAREST), (512 + 24, 20))
    d = ImageDraw.Draw(W)
    d.text((4, 4), "Euro Demo 43 NRAINSKY (Miami night rain), 47 %", fill=(255, 255, 0))
    d.text((512 + 28, 4), "retail Miami rain = sky 6, 47 %", fill=(255, 255, 0))
    os.makedirs(os.path.dirname(os.path.abspath(png)), exist_ok=True)
    W.save(png)
    print("preview -> %s" % png)


def main():
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("iso", help="Euro Demo 43 (Europe) (Track 01).bin or .cue")
    ap.add_argument("outdir")
    ap.add_argument("--name", default=OUT_NAME)
    ap.add_argument("--sky-name", default=SKY_NAME)
    ap.add_argument("--what", default="car,sky", help="car, sky or both (default)")
    ap.add_argument("--original-sky", action="store_true", help="keep the demo's dark SKY3A tile (Q82: fixed by default)")
    ap.add_argument("--preview", help="Q81 preview PNG (NRAINSKY vs retail sky 6 at 47 %%), then exit")
    a = ap.parse_args()
    global FIX_TILE
    FIX_TILE = not a.original_sky
    try:
        if a.preview:
            preview(a.iso, a.preview)
            return
        if "car" in a.what:
            build(a.iso, a.outdir, a.name)
        if "sky" in a.what:
            build_sky(a.iso, a.outdir, a.sky_name)
    except DiscError as e:
        print("C173: Euro Demo 43 missing: %s" % e)
        sys.exit(2)
    except WrongDisc as e:
        print("C173: %s" % e)
        sys.exit(3)
    except (AssertionError, ValueError) as e:
        print("C173: %s" % e)
        sys.exit(4)


if __name__ == "__main__":
    main()
