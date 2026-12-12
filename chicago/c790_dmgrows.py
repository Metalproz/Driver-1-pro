"""c790_dmgrows.py - C790 (Infrastructure #309, 03.12.): player damage rows checked against the converted car pages.

Cause (user snapshot 20261203-234102, probe 70, Rio M37, the city's own car): the converter's player rows (polish_cars.
level_rows) assume every player car's textures sit on a Driver 2 page kept whole, so they write Driver 2's kind as it is
(X = L ^ 1: lights X 0 = +64 at damage level 1, +128 at level 2). Las Vegas and Rio give player choice 0 Driver 2 model 1
(the civilian model, cityprofile d1_from_d2 {5: 1}); its textures are repacked onto the permanent car pages with only the
+128 twin (polish_cars.attach_twins / pack_twins, pixels only). At +64 a light polygon samples the NEIGHBOUR texture
through its own CLUT = the garbled rear / front light panels; windows / roof at +128 land on other textures as well.

Fix (CHI_C790=1, package time, default OFF): for every player row (choices 0..3) each textured polygon's reachable damage
stages are sampled on the converted page (the polygon's own CLUT, as the GPU draws it) and on Driver 2's page (texture
found by name, UVs mapped through the texture rects); a stage whose texels differ from Driver 2's is dropped:
  X 0 (lights): +64 differs, +128 matches -> X 1 (clean at level 1, the +128 twin at level 2 = the AI rows' rule);
                both differ -> X 3 (no shift);
  X 1 (body):   +128 differs -> X 3.
A stage equal to Driver 2's is kept even where Driver 2's u wraps past 255 (whole special pages wrap identically). The
remaining X 1 drops are UNDER (Driver 2 page 1 u 176: its own +128 wraps onto a neighbour) and model 1's windows / roof
(u 192, same wrap): Driver 2 shows a neighbour texture there too; ours showed a different one, now the clean texture. AI rows are untouched (they already use
attach_twins' TWINNED registry). PS1-native: a data table (assets dmg_levels.bin rows), no engine change.

    python c790_dmgrows.py CITY CONV.lev IN.lvl.bin OUT.lvl.bin     (CITY = CHICAGO / HAVANA / VEGAS / RIO; night by name)
"""
import collections
import os
import struct
import sys

UVOFF = {4: (8, 3), 10: (8, 3), 20: (8, 3), 5: (8, 4), 11: (8, 4), 21: (8, 4), 22: (12, 3), 23: (12, 4)}
_W = [(0.6, 0.2, 0.2), (0.2, 0.6, 0.2), (0.2, 0.2, 0.6), (1 / 3, 1 / 3, 1 / 3),
      (0.45, 0.45, 0.1), (0.1, 0.45, 0.45), (0.45, 0.1, 0.45)]
STAGES = {0: (64, 128), 1: (128,), 2: (64,), 3: ()}


def enabled():
    return os.environ.get("CHI_C790", "") == "1"


def _polys(blob):
    from models import Model, POLY_SIZES
    m = Model.parse(-1, blob)
    q, out = m.poly_block, []
    for _ in range(m.num_polys):
        t = blob[q] & 31
        if t in UVOFF:
            off, n = UVOFF[t]
            out.append((blob[q + 1], blob[q + 2], [(blob[q + off + 2 * k], blob[q + off + 2 * k + 1]) for k in range(n)]))
        else:
            out.append(None)
        q += POLY_SIZES[t]
    return out


def _samples(uv):
    tris = [(0, 1, 2)] + ([(1, 3, 2)] if len(uv) == 4 else [])
    return [(uv[a][0] * wa + uv[b][0] * wb + uv[c][0] * wc, uv[a][1] * wa + uv[b][1] * wb + uv[c][1] * wc)
            for a, b, c in tris for wa, wb, wc in _W]


def fix_rows(lvl: bytes, conv, d2):
    """lvl = <lev>.lvl.bin bytes (7 or 9 rows of 256); conv / d2 = levfile.Lev of the converted level and of its Driver 2
    source (same time of day). Returns (new bytes, {choice: Counter of changes}, [(choice, poly, X, new X, texture)])."""
    import polish_cars
    from texpages import read_pages
    nai = 5 if len(lvl) == 2304 else (3 if len(lvl) == 1792 else 0)
    if not nai:
        return lvl, {}, []
    cti, ctp = read_pages(conv)
    dti, dtp = read_pages(d2)
    cn, dn = conv.loadtime.get(5).data, d2.loadtime.get(5).data
    name = lambda b, o: b[o: b.index(b"\0", o)]
    byname = collections.defaultdict(list)
    for p, dets in enumerate(dti.details):
        if p in dtp:
            for k, e in enumerate(dets):
                byname[name(dn, e[1])].append((p, k))

    def rgb(tp, page, tex, x, y):
        pg = tp.get(page)
        if pg is None or tex >= len(pg.cluts):
            return None
        c = struct.unpack_from("<H", pg.cluts[tex], 2 * pg.get(int(x) & 255, int(y) & 255))[0]
        return (c & 31, (c >> 5) & 31, (c >> 10) & 31, c == 0)

    def score(cp, ct, dpk, du, pts):
        ce = cti.details[cp][ct]
        dp, dk = dpk
        de = dti.details[dp][dk]
        sx, sy = (de[4] or 256) / (ce[4] or 256), (de[5] or 256) / (ce[5] or 256)
        tot = 0
        for u, v in pts:
            a = rgb(ctp, cp, ct, u + du, v)
            b = rgb(dtp, dp, dk, de[2] + (u - ce[2]) * sx + du, de[3] + (v - ce[3]) * sy)
            if a is None or b is None:
                return 99.0
            tot += sum(abs(x - y) for x, y in zip(a[:3], b[:3])) + (8 if a[3] != b[3] else 0)
        return tot / max(len(pts), 1)

    cm = conv.loadtime.get(28).data
    ents = polish_cars._entries(cm)
    out = bytearray(lvl)
    stats, changes = {}, []
    for c in range(4):
        slot, rown = 5 + c, nai + c
        if polish_cars.slot_map().get(slot) is None or ents[slot][0] == -1:
            continue
        st = collections.Counter()
        for i, pl in enumerate(_polys(polish_cars._model_bytes(cm, ents[slot][0]))[:256]):
            X = out[256 * rown + i] & 3
            if pl is None or pl[0] == 0xFF or X == 3 or pl[0] >= len(cti.details) or pl[1] >= len(cti.details[pl[0]]):
                continue
            cand = byname.get(name(cn, cti.details[pl[0]][pl[1]][1]), [])
            if not cand:
                st["no Driver 2 texture"] += 1
                continue
            pts = _samples(pl[2])
            best = min(cand, key=lambda d: score(pl[0], pl[1], d, 0, pts))
            base = score(pl[0], pl[1], best, 0, pts)
            ok = {du: score(pl[0], pl[1], best, du, pts) <= max(3 * base, 6.0) for du in STAGES[X]}
            nx = X
            if X == 0 and not ok[64]:
                nx = 1 if ok[128] else 3
            elif X == 1 and not ok[128]:
                nx = 3
            elif X == 2 and not ok[64]:
                nx = 3
            if nx != X:
                out[256 * rown + i] = (out[256 * rown + i] & ~3) | nx
                st["X%d->X%d" % (X, nx)] += 1
                changes.append((c, i, X, nx, name(cn, cti.details[pl[0]][pl[1]][1]).decode("latin-1")))
        stats[c] = st
    return bytes(out), stats, changes


def apply_file(lvl_in: str, lvl_out: str, conv_path: str, d2_path: str, log=print):
    from levfile import Lev
    raw = open(lvl_in, "rb").read()
    new, stats, _ = fix_rows(raw, Lev.parse(open(conv_path, "rb").read()), Lev.parse(open(d2_path, "rb").read()))
    tmp = lvl_out + ".tmp"
    open(tmp, "wb").write(new)
    os.replace(tmp, lvl_out)
    log("C790 player damage rows (%s): %s" % (os.path.basename(conv_path),
        {c: dict(s) for c, s in stats.items() if s} or "no change"))
    return stats


def d2_source(conv_path: str) -> str:
    """The Driver 2 level a converted level came from (city = CHI_CITY; night when the file name says so)."""
    import cityprofile, inputs
    P = cityprofile.P
    night = "night" in os.path.basename(conv_path).lower()
    return inputs.path(P.lev_night if night and P.lev_night else P.lev_day)


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    os.environ["CHI_CITY"] = sys.argv[1].upper()
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, here)
    os.chdir(here)
    apply_file(sys.argv[3], sys.argv[4], sys.argv[2], d2_source(sys.argv[2]))
