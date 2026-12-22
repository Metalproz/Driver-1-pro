"""C869 r2 (Infrastructure #367, 14.12.): the paints the carousel offers per car (package side; disc-derived output, never git).

    python c869_paint.py CARS_DIR [OUT]     table: per pack its original paints + their source (+ writes OUT if given)

User 14.12.: only colours that already exist in the game data. So a car's paints = its textures' own CLUT (v 0) + the whole
replacement CLUTs the discs hold for exactly this car's textures (v >= 1 = lump 25 entry v - 1), nothing computed:
  - Driver 2: PALLET lump 25, 5 entries (REDRIVER2 cars.c ProcessPalletLump: civ_clut[car][tex][palette + 1]); traffic shows
    palettes 0..4, the Take a Drive car MissionHeader->playerCarColour, palette 5 is never on traffic (C833 / C834).
  - Driver 1: lump 25, 4 entries (FUN_800154A8 palette byte 1 + fc % 4; entry 3 is never on traffic).
  - V4.11 beta disc (C702 cars): its New York lump 25 for the two beta civilians (same record format as retail).
Checked and identical to the day levels, so no further paint: lump 25 of Driver 2's night, multiplayer and multiplayer night
levels, of V4.11's other levels and of Euro Demo 44. The same body in another city has its own texture page (other texels,
no palette swap) and is its own carousel car.
Left out: entries whose CLUTs differ nowhere on the car's visible texels (DUP_AREA; New York taxi), and the visibly corrupt
paints C834 already drops (c833_paint.BROKEN).
A car with one paint has no record (runtime: no hint, Up / Down does nothing).

Output assets/cars/c869_paint.bin (little endian): "C8P2", u32 version 2, u32 record count, per car:
  char stem[32] (C210 '_x' twins use their stem's record), u8 paint count n, u8 variant count V, u8 CLUT rows E, u8 0,
  u8 v[8] (the paints in list order, v[0] = 0), E x { u8 page (0 = PGA, 1 = PGB), u8 CLUT index, u16 0, V x 32-byte CLUT }.
Runtime: chicago/c869/c869_colour.c (CHI_C869, default OFF). PS1 path (M8): one more CD file next to the packs; a paint = a
CLUT copy into the pack's CD-read page block before FUN_800516E4 uploads it (pure data, as C833)."""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path[:0] = [CHI, os.path.join(CHI, "c833")]

DUP_AREA = 0.05              # two paints are one when less than this share of the car's texel area changes by more than DUP_STEP
DUP_STEP = 24.0              # RGB distance (0..441)
# beta packs (c704_betacars) whose level holds a lump 25 with entries for them: stem -> (beta disc, level)
BETA = {"beta_v411_ny_civ1": ("d1beta411", "/DRIVER/LEVELS/NEWYORK.LEV"), "beta_v411_ny_civ2": ("d1beta411", "/DRIVER/LEVELS/NEWYORK.LEV")}


def rgb(c):
    return ((c & 31) * 255.0 / 31, ((c >> 5) & 31) * 255.0 / 31, ((c >> 10) & 31) * 255.0 / 31)


def usage(pk):
    """{(page 0 = PGA / 1 = PGB, CLUT, entry): texel area} over the clean model's textured polygons (deterministic) + pages"""
    import numpy as np
    from c857_carpics import chunks, page, polys, Model
    ch = chunks(pk)
    md = ch["MCLN"][4:]
    M = Model.parse(-1, md)
    pages = {pb: page(ch[t]) for t, pb in (("PGA ", 0xFA), ("PGB ", 0xFB)) if t in ch}
    use = {}
    rng = np.random.default_rng(869)
    for vi, pb, det, uvs, ni, col in polys(md, M):
        if pb not in pages or uvs is None:
            continue
        px, cl = pages[pb]
        if det >= len(cl):
            continue
        U = np.array(uvs, float)
        for a, b, c in ([(0, 1, 2)] if len(U) == 3 else [(0, 1, 2), (0, 2, 3)]):
            e1, e2 = U[b] - U[a], U[c] - U[a]
            area = abs(e1[0] * e2[1] - e1[1] * e2[0]) / 2
            n = int(min(4000, max(12, area)))
            r = rng.random((n, 2))
            m = r.sum(1) > 1
            r[m] = 1 - r[m]
            P = U[a] + r[:, :1] * e1 + r[:, 1:] * e2
            e = px[np.clip(P[:, 1].astype(int), 0, 255), np.clip(P[:, 0].astype(int), 0, 255)]
            w = max(area, 1.0) / n
            ks, cnt = np.unique(e, return_counts=True)
            for k, nn in zip(ks, cnt):
                key = (0 if pb == 0xFA else 1, det, int(k))
                use[key] = use.get(key, 0.0) + float(nn) * w
    return pages, use


_BETA = {}


def beta_rows(stem, pk):
    """the CLUT rows of a beta pack from its own level's lump 25 (a pack CLUT = the texture with exactly that base CLUT)"""
    disc, path = BETA[stem]
    if disc not in _BETA:
        import beta_discs, psxiso
        import c704_betacars as bc
        img = beta_discs.image(disc)                     # optional disc: absent / CHI_C702 off -> no beta paints
        if not img:
            _BETA[disc] = {}
            return []
        with psxiso.Disc(img) as d:
            ol = bc.OldLev(d.get(path))
        raw, t = ol.L.get(25, b""), {}
        for i in range(struct.unpack_from("<i", raw, 0)[0] if len(raw) >= 4 else 0):
            e, tex, pg = struct.unpack_from("<3i", raw, 4 + 44 * i)
            t.setdefault((pg, tex), {})[e] = bytes(raw[16 + 44 * i: 48 + 44 * i])
        _BETA[disc] = {}
        for (pg, tex), w in sorted(t.items()):
            if all(i in w for i in range(4)) and 0 <= pg < ol.n and tex < len(ol.pages[pg].cluts):
                _BETA[disc].setdefault(bytes(ol.pages[pg].cluts[tex]), [w[i] for i in range(4)])
    from c833_paint import chunks
    ch, rows = chunks(pk), []
    for pgi, tag in ((0, "PGA "), (1, "PGB ")):
        blk = ch.get(tag)
        for k in range(max(0, min(struct.unpack_from("<i", blk, 0)[0], 32)) if blk and len(blk) >= 4 else 0):
            c = blk[4 + 32 * k: 36 + 32 * k]
            w = _BETA[disc].get(c)
            if w and any(x != c for x in w):
                rows.append((pgi, k, list(w)))
    return rows


def paints(stem, pk):
    """-> (paint list v[0] = 0, V, rows [(page 0/1, CLUT, [V CLUTs])], notes {v: why left out}, default v, hidden mask)"""
    import c833_paint as c8
    dflt = hid = 0
    if stem in BETA:
        rows, V = beta_rows(stem, pk), 4
    elif stem.split("_")[0] in ("d1", "d2") and stem.count("_") == 2:
        dflt, hid, V, rows, _st = c8.match(stem, pk)
    else:
        rows, V = [], 0
    if not rows:
        return [0], 0, [], {}, 0, 0
    pages, use = usage(pk)
    R = {(p, k): vv for p, k, vv in rows}
    tot = sum(use.values()) or 1.0

    def cols(v):
        out = []
        for (p, k, e) in use:
            c = pages[0xFA if p == 0 else 0xFB][1][k][e]
            if v and (p, k) in R:
                c = struct.unpack_from("<H", R[(p, k)][v - 1], 2 * e)[0]
            out.append(rgb(c) + (0.0 if c else 255.0,))
        return out
    C = [cols(v) for v in range(V + 1)]

    def same(a, b):
        ch = sum(w for w, x, y in zip(use.values(), C[a], C[b]) if sum((i - j) ** 2 for i, j in zip(x, y)) > DUP_STEP ** 2)
        return ch / tot < DUP_AREA
    g = stem.split("_")
    broken = c8.BROKEN.get((g[1], int(g[2][1:])), ()) if g[0] == "d1" else ()
    keep, notes = [0], {}
    for v in range(1, V + 1):
        if v in broken:
            notes[v] = "corrupt on the disc (C834)"
            continue
        d = [k for k in keep if same(k, v)]
        if d:
            notes[v] = "same look as v%d" % d[0]
        else:
            keep.append(v)
    return keep, V, rows, notes, dflt, hid


def source_name(stem, v):
    """the disc source of paint v of a car"""
    import c833_paint as c8
    if stem in BETA:
        f = "V4.11 NEWYORK.LEV"
    else:
        g, city, _m = stem.split("_")
        f = {"d1": {"newtown": "CREDITS.LEV"}, "d2": {}}[g].get(city) or (c8.D1_KEY if g == "d1" else c8.D2_KEY)[city][3:].upper()
        f = ("Driver 1 " if g == "d1" else "Driver 2 ") + f
    return f + (" texture CLUT" if v == 0 else " lump 25 entry %d" % (v - 1))


def build_blob(cars_dir, verbose=False):
    import glob
    out = []
    for f in sorted(glob.glob(os.path.join(cars_dir, "*.cpk"))):
        stem = os.path.splitext(os.path.basename(f))[0]
        if stem.endswith("_x"):
            continue
        try:
            keep, V, rows, notes, dflt, hid = paints(stem, open(f, "rb").read())
        except Exception as e:                               # never stops a package build: the car has one paint
            print("C869 %s: %s" % (stem, e))
            continue
        for v in [dflt] + [v for v in range(V + 1) if hid >> v & 1]:
            if v not in keep and len(keep) > 1:
                print("C869 %s: C833 / C834 paint %d is not in the list" % (stem, v))
        if verbose:
            print("%-22s %d paint%s: %s%s" % (stem, len(keep), "" if len(keep) == 1 else "s", ", ".join("v%d" % v for v in keep),
                                              "".join(" | v%d %s" % x for x in sorted(notes.items()))))
        if len(keep) < 2:
            continue
        b = stem.encode("ascii").ljust(32, b"\0")[:32] + bytes([len(keep), V, len(rows), 0]) + bytes(keep).ljust(8, b"\0")
        for pgi, k, vv in rows:
            b += bytes([pgi, k, 0, 0]) + b"".join(vv)
        out.append(b)
    return b"C8P2" + struct.pack("<II", 2, len(out)) + b"".join(out), len(out)


def parse(blob):
    """{stem: (paint list, V, rows)}"""
    n, p, out = struct.unpack_from("<I", blob, 8)[0], 12, {}
    for _ in range(n):
        stem = blob[p:p + 32].split(b"\0")[0].decode("ascii")
        np_, V, E = blob[p + 32: p + 35]
        keep, q, rows = list(blob[p + 36: p + 36 + np_]), p + 44, []
        for _e in range(E):
            rows.append((blob[q], blob[q + 1], [blob[q + 4 + 32 * i: q + 36 + 32 * i] for i in range(V)]))
            q += 4 + 32 * V
        out[stem] = (keep, V, rows)
        p = q
    return out


def apply(pk, rec, v):
    """the pack with paint v (the runtime's CLUT copy)"""
    if v == 0:
        return pk
    b, p = bytearray(pk), 12
    for _ in range(struct.unpack_from("<I", pk, 8)[0]):
        tag, sz = pk[p:p + 4], struct.unpack_from("<I", pk, p + 4)[0]
        for pgi, k, vv in rec[2]:
            if tag == (b"PGB " if pgi else b"PGA "):
                b[p + 12 + 32 * k: p + 44 + 32 * k] = vv[v - 1]
        p += 8 + ((sz + 3) & ~3)
    return bytes(b)


if __name__ == "__main__":
    blob, n = build_blob(sys.argv[1], verbose=True)
    print("cars with more than one paint: %d, %d bytes" % (n, len(blob)))
    if len(sys.argv) > 2:
        open(sys.argv[2], "wb").write(blob)
