"""C227 (Infrastructure #57 07.11., user review of probe 43: 'make sure every car in the game has a low poly version').

Design (design/LOWPOLY_RULES.md, design/lowpoly/make_lowpoly.py --slim) gives every Driver 1 player car pack without one an
MLOW chunk (pack page bytes 0xFA / 0xFB, the pack's texture ids / UVs). Two more places need a low model:
  1. Driver 1's own levels with NO car pack picked (the level's own choice 0..4 = lump 28 entry 5 + choice): LOWM[0] is 0
     there (Driver 1 data has no player low model), so the car Tanner leaves (car 24, model 0) vanished beyond the LOD
     distance. -> assets/c227_lows.bin: per (CITY, choice) the pack's MLOW moved onto the LEVEL's own pages / texture ids /
     UVs (transfer(): the pack's MCLN and the level's clean model are the same polygons in the same order, only page /
     texture bytes and some UVs differ; the per-texture page / id / UV offset comes from that correspondence).
  2. Packs without MLOW whose body equals a pack with one (the Euro Demo 43 Buick = Miami m05): add_low().
Driver 1 levels read from the player's Driver 1 disc (inputs.py; CREDITS / TRAIN straight from the registered image).
Disc-derived output: package / setup cache only (never in git).

    python c227_lows.py PACKDIR [OUT.bin]      # build (and check) the level lows from a pack dir with MLOW chunks
"""
import os, statistics, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

PS = [8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24] + [0] * 8
TEXT = {4, 5, 9, 10, 11, 17, 20, 21, 22, 23}
UVS = {4: (8, 3), 5: (8, 4), 20: (8, 3), 21: (8, 4), 22: (12, 3), 23: (12, 4)}   # POLYFT3 / FT4 / GT3 / GT4 (d2_types.h)
# Driver 1 levels: (pack city name, level file, CITY index 0x80096834, number of player choices)
LEVELS = [("miami", "MIAMI", 0, 4), ("frisco", "FRISCO", 1, 4), ("interview", "IVIEW", 2, 4), ("la", "LA", 3, 4),
          ("ny", "NEWYORK", 5, 5), ("desert", "TRAIN", 6, 4), ("newtown", "CREDITS", 7, 4)]
DONORS = {"d1demo_miami_buick": "d1_miami_m05"}          # pack without MLOW -> pack with the same body
MAGIC = b"C27L"
EXTRA = os.path.join(HERE, "work", "design_src", "lowpoly", "interview", "c227_iview_lows.bin")


# Interview's e06 / e08 reference texture pages the level does not hold (Design: 62 / 63 / 74 / 75): the far draw
# (FUN_8002E230, world handlers) takes tpage / CLUT words of an absent page -> transparent texels, the low drew as two wheel
# plates (in game 07.11.), while the near model shows a dark untextured body. Textured polygons on those pages become flat
# dark triangles (type 0, the low models' own flat type) = the high model's look.
ABSENT_PAGES = {2: {62, 63, 74, 75}}
FLAT_RGB = (18, 18, 22)
# C651 (Infrastructure #217, 24.11.): model quads are in ring order (0,1,2)+(0,2,3) (fit_model, Driver 1's own data); the
# (1,3,2) split above made the second triangle a bowtie -> holes in Interview e06 / e08's flattened lows (coverage 0.51 /
# 0.57). CHI_C651_FLAT=1 (package build): ring-order split. Default OFF.
C651_FLAT = os.environ.get("CHI_C651_FLAT", "0") == "1"


def flatten(m, absent):
    """MODEL blob with textured polygons on `absent` pages as flat type-0 triangles (polygons are the blob's last part)"""
    offs = poly_offsets(m); start = offs[0] if offs else len(m)
    if struct.unpack_from("<i", m, 0x14)[0] != start:
        return m
    out = []
    for q in offs:
        t = m[q] & 31; sz = PS[t] or 4
        if t in UVS and m[q + 1] in absent:
            v = m[q + 4:q + 4 + UVS[t][1]]
            tris = [(v[0], v[1], v[2])] + ([((v[0], v[2], v[3]) if C651_FLAT else (v[1], v[3], v[2]))] if len(v) == 4 else [])
            out += [bytes([0, a, b, c]) + bytes(FLAT_RGB) + b"\x10" for a, b, c in tris]
        else:
            out.append(m[q:q + sz])
    b = bytearray(m[:start] + b"".join(out))
    struct.pack_into("<H", b, 0xE, len(out))
    return bytes(b)


def read_fragment(path):
    """rows (city, choice, MODEL) of a C27L file; [] when missing / not one"""
    try:
        b = open(path, "rb").read()
    except OSError:
        return []
    if b[:4] != MAGIC:
        return []
    out, o = [], 8
    for _ in range(struct.unpack_from("<I", b, 4)[0]):
        if o + 8 > len(b):
            break
        cid, ch, _p, sz = struct.unpack_from("<BBHI", b, o)
        out.append((cid, ch, b[o + 8:o + 8 + sz])); o += 8 + sz + (-sz % 4)
    return out


def chunks(pk):
    assert pk[:4] == b"CPK1"
    n = struct.unpack_from("<I", pk, 8)[0]; p = 12; out = []
    for _ in range(n):
        tag = pk[p:p + 4]; sz = struct.unpack_from("<I", pk, p + 4)[0]
        out.append((tag, pk[p + 8:p + 8 + sz])); p += 8 + sz + (-sz % 4)
    return out


def build_cpk(ver_hdr, ch):
    out = [ver_hdr[:8], struct.pack("<I", len(ch))]
    for tag, d in ch:
        out += [tag, struct.pack("<I", len(d)), d, b"\0" * (-len(d) % 4)]
    return b"".join(out)


def model_of(chunk):
    if not chunk or len(chunk) < 8:
        return None
    return chunk[4:4 + struct.unpack_from("<i", chunk, 0)[0]]


def poly_offsets(m):
    off = struct.unpack_from("<i", m, 0x14)[0]; n = struct.unpack_from("<H", m, 0xE)[0]; q = off; out = []
    for _ in range(n):
        t = m[q] & 31; out.append(q); q += PS[t] or 4
    return out


def tex_map(src_clean, dst_clean):
    """(page, tex) of src -> (page, tex, du, dv) of dst from the polygon correspondence; None if not the same polygons"""
    a, b = poly_offsets(src_clean), poly_offsets(dst_clean)
    if len(a) != len(b):
        return tex_map_by_verts(src_clean, dst_clean, a, b)
    pairs, dl = {}, {}
    for qa, qb in zip(a, b):
        ta, tb = src_clean[qa] & 31, dst_clean[qb] & 31
        if ta != tb:
            return None
        if ta not in TEXT:
            continue
        k, v = (src_clean[qa + 1], src_clean[qa + 2]), (dst_clean[qb + 1], dst_clean[qb + 2])
        if pairs.setdefault(k, v) != v:
            return None
        if ta in UVS:
            o, n = UVS[ta]
            for j in range(n):
                dl.setdefault(k, []).append((dst_clean[qb + o + 2 * j] - src_clean[qa + o + 2 * j],
                                             dst_clean[qb + o + 2 * j + 1] - src_clean[qa + o + 2 * j + 1]))
    out = {}
    for k, v in pairs.items():
        d = dl.get(k) or [(0, 0)]
        out[k] = (v[0], v[1], int(statistics.median(x[0] for x in d)), int(statistics.median(x[1] for x in d)))
    return out


def _vuv(m, q):
    """{vertex index: (u, v)} of a textured polygon with UVs"""
    t = m[q] & 31
    if t not in UVS:
        return {}
    o, n = UVS[t]
    return {m[q + 4 + j]: (m[q + o + 2 * j], m[q + o + 2 * j + 1]) for j in range(n)}


def tex_map_by_verts(src_clean, dst_clean, a, b):
    """same body (same vertex list) but other polygons (the Euro Demo 43 Buick merges triangle pairs into quads): match
    every textured src polygon with the dst polygon sharing >= 3 of its vertices"""
    if struct.unpack_from("<H", src_clean, 0xC)[0] != struct.unpack_from("<H", dst_clean, 0xC)[0]:
        return None
    dst = [(q, _vuv(dst_clean, q)) for q in b if (dst_clean[q] & 31) in UVS]
    pairs, dl = {}, {}
    for qa in a:
        if (src_clean[qa] & 31) not in TEXT:
            continue
        sv = _vuv(src_clean, qa)
        if not sv:
            continue
        best = max(dst, key=lambda d: len(set(d[1]) & set(sv)), default=None)
        if not best or len(set(best[1]) & set(sv)) < 3:
            return None
        qb = best[0]
        k, v = (src_clean[qa + 1], src_clean[qa + 2]), (dst_clean[qb + 1], dst_clean[qb + 2])
        pairs.setdefault(k, {}).setdefault(v, 0)
        pairs[k][v] += 1
        for vi in set(best[1]) & set(sv):
            dl.setdefault((k, v), []).append((best[1][vi][0] - sv[vi][0], best[1][vi][1] - sv[vi][1]))
    out = {}
    for k, vs in pairs.items():
        v = max(vs, key=vs.get)                          # the dst texture most of k's polygons landed on
        d = dl.get((k, v)) or [(0, 0)]
        out[k] = (v[0], v[1], int(statistics.median(x[0] for x in d)), int(statistics.median(x[1] for x in d)))
    return out


def transfer(src_clean, src_low, dst_clean):
    """src_low (a MODEL blob made for src_clean's textures) re-pointed at dst_clean's pages / ids / UVs; None = no match"""
    mp = tex_map(src_clean, dst_clean)
    if mp is None:
        return None
    low = bytearray(src_low)
    for q in poly_offsets(src_low):
        t = low[q] & 31
        if t not in TEXT:
            continue
        k = (low[q + 1], low[q + 2])
        if k not in mp:
            return None
        pg, tx, du, dv = mp[k]
        low[q + 1], low[q + 2] = pg, tx
        if t in UVS:
            o, n = UVS[t]
            for j in range(n):
                low[q + o + 2 * j] = max(0, min(255, low[q + o + 2 * j] + du))
                low[q + o + 2 * j + 1] = max(0, min(255, low[q + o + 2 * j + 1] + dv))
    return bytes(low)


def add_low(pk, donor):
    """pack bytes with an MLOW chunk taken from donor (same body) when pk has none; pk unchanged otherwise / no match"""
    ch = chunks(pk)
    if any(t == b"MLOW" and len(d) > 8 for t, d in ch):
        return pk
    dc = dict(chunks(donor))
    sc, sl, dcl = model_of(dc.get(b"MCLN")), model_of(dc.get(b"MLOW")), model_of(dict(ch).get(b"MCLN"))
    if not (sc and sl and dcl):
        return pk
    low = transfer(sc, sl, dcl)
    if low is None:
        return pk
    ch = [c for c in ch if c[0] != b"MLOW"]
    k = [t for t, _ in ch].index(b"MDMG") + 1 if any(t == b"MDMG" for t, _ in ch) else len(ch)
    ch.insert(k, (b"MLOW", struct.pack("<i", len(low)) + low))
    return build_cpk(pk, ch)


def d1_level(name):
    import inputs
    key = "d1_%s.lev" % name
    if key in inputs.INPUTS:
        return inputs.read(key)
    import psxiso                                        # CREDITS / TRAIN: not in INPUTS (no converter use)
    with psxiso.Disc(inputs.disc_path("d1")) as d:
        return d.get("DRIVER/LEVELS/%s.LEV" % name)


def lump28(lev_bytes):
    from levfile import Lev
    cm = bytes(Lev.parse(lev_bytes).loadtime.get(28).data)
    base, out = 4 + 13 * 12, {}
    for i in range(13):
        offs = struct.unpack_from("<3i", cm, 4 + 12 * i)
        out[i] = [None if o == -1 else cm[base + o + 4: base + o + 4 + struct.unpack_from("<i", cm, base + o)[0]] for o in offs]
    return out


def level_lows(packdir, log=print):
    """assets/c227_lows.bin: 'C27L', u32 n, n x {u8 city, u8 choice, u16 0, u32 size, MODEL blob (lump-28 layout, the level's
    own page / texture ids), pad 4}; only choices whose level entry has no low model"""
    rows = []
    for city, lev, cid, nch in LEVELS:
        try:
            l28 = lump28(d1_level(lev))
        except Exception as e:                           # no disc / file: that city keeps Driver 1's (no low)
            log("C227: %s level not read (%s)" % (lev, e)); continue
        for ch in range(nch):
            clean, _dmg, low = l28.get(5 + ch, [None, None, None])
            if not clean or low:
                continue
            # the city's own pack first, then any Driver 1 pack with the same body (Interview / Desert reuse other cities' cars)
            own = os.path.join(packdir, "d1_%s_m%02d.cpk" % (city, 5 + ch))
            cands = ([own] if os.path.exists(own) else []) + sorted(
                os.path.join(packdir, f) for f in os.listdir(packdir) if f.startswith("d1_") and f.endswith(".cpk") and not f.endswith("_x.cpk"))
            m = None
            for pf in cands:
                dc = dict(chunks(open(pf, "rb").read()))
                sc, sl = model_of(dc.get(b"MCLN")), model_of(dc.get(b"MLOW"))
                if sc and sl:
                    m = transfer(sc, sl, clean)
                if m is not None:
                    break
            if m is None:
                log("C227: %s choice %d: no pack with this body and a low model" % (lev, ch)); continue
            rows.append((cid, ch, m))
    # Design's extra lows for level cars no pack has (Interview e06 / e08: design/lowpoly/make_interview.py, a ready
    # C27L fragment on the level's own pages): only for (city, choice) pairs still empty; no file (another machine) = skip
    for cid, ch, m in read_fragment(EXTRA):
        if not any(r[0] == cid and r[1] == ch for r in rows):
            rows.append((cid, ch, m))
    rows = [(cid, ch, flatten(m, ABSENT_PAGES[cid]) if cid in ABSENT_PAGES else m) for cid, ch, m in rows]
    out = [MAGIC, struct.pack("<I", len(rows))]
    for cid, ch, m in rows:
        out += [struct.pack("<BBHI", cid, ch, 0, len(m)), m, b"\0" * (-len(m) % 4)]
    log("C227: %d Driver 1 level-car low models" % len(rows))
    return b"".join(out), rows


if __name__ == "__main__":
    data, rows = level_lows(sys.argv[1])
    for cid, ch, m in rows:
        print("  city %d choice %d: %d verts %d polys %d B" % (cid, ch, struct.unpack_from("<H", m, 0xC)[0],
                                                               struct.unpack_from("<H", m, 0xE)[0], len(m)))
    if len(sys.argv) > 2:
        open(sys.argv[2], "wb").write(data)
