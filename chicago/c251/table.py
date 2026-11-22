"""C251 (Infrastructure #64 analyst, 08.11.): wheel position / size / ride height of every car pack vs its original game.

    python c251/table.py [PACKDIR] [--check] [--tol 2] [--tsv OUT.tsv] [--wc 70|73] [--twinfix] [--wdy70]

--wdy70: evaluate the proposed plugin rule WDY = 70 - R for every Driver 2 car (pack INFO game 2), Driver 1 cars unchanged.

PACKDIR default work/polish_carpacks_10 (+ the Euro demo Buick from setup_cache/d1demo/* if present). Writes the full TSV
(default c251/c251_table.tsv) and prints only rows with a mismatch > tol. --check: exit 1 if any visual mismatch.
--wc: the engine's drawn wheel-centre height constant used for OUR side (70 = Driver 1's real rest, see below; 73 = what
C144's WDY = 73 - R assumes) -- lets you test a WDY fix. --twinfix: evaluate twins with the proposed c210_scale x fix.

All values in Driver 1 units, heights above the road, x / z in the car origin frame (Driver 1 draw convention).
Engine model (static, from the decomps; see the report):
  Driver 1 (StepOneCar 0x8001D6E4): compression c = ground - wheelPos.y + 20 (clamp 0..60), spring 230 c - 100 c_old, gravity
    -10922 -> rest c = 10922 / 520 = 21.0 for every car -> physics origin rests at -wheelDisp.vy - 1 above the road;
    DrawCarWheels 0x8003B208: centre y = -(c + 50) - vy (+ WDY, exe c144) -> centre (c + 49) - WDY = 70 - WDY above the road;
    x = +-25 - vx (wheels 0/1 +), z = -vz. Plugin wheels_entry: WDY = 73 - R (R != 73), 0 for R = 73.
  Driver 2 (REDRIVER2 wheelforces.c / cars.c): c = ground - wheelPos.y + 14, gravity -7456 -> rest c = 14.34 -> origin
    -vy - 0.34 above the road, wheel centre (-wheelSize - vy - c + 14) = exactly wheelSize above the road;
    x = +-17 - vx, z = -(vz + dz) (FixCarCos dz), body at origin + cog (cog.vz - dz).
  Original D2 x 1.32; Driver 1 tyre radius 73 (its wheel models' tread), drawn centre 70 (tyre 3 into the road in Driver 1 too).
"""
from __future__ import annotations

import glob
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI)

S = 1.32                     # D2 -> D1 world scale (polish_cars.SCALE)
F_TWIN = 1.11                # c210_scale.F
D1_C = 10922 / 520.0         # Driver 1 rest compression (21.004)
D2_C = 7456 / 520.0          # Driver 2 rest compression (14.338)
D1_R = 73                    # Driver 1 tyre radius
D2_CITY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}


def chunks(pk: bytes) -> dict:
    n, p, out = struct.unpack_from("<I", pk, 8)[0], 12, {}
    for _ in range(n):
        tag, sz = pk[p:p + 4].decode("latin-1"), struct.unpack_from("<I", pk, p + 4)[0]
        out[tag] = pk[p + 8:p + 8 + sz]
        p += 8 + ((sz + 3) & ~3)
    return out


def verts(model: bytes):
    nv, vo = struct.unpack_from("<h", model, 12)[0], struct.unpack_from("<i", model, 16)[0]
    return [struct.unpack_from("<3h", model, vo + 8 * i) for i in range(nv) if vo + 8 * i + 6 <= len(model)]


def pack_model(c: dict, tag="MCLN"):
    d = c[tag]
    n = struct.unpack_from("<i", d, 0)[0]
    return verts(d[4:4 + n])


def ext(vs):
    return (min(v[0] for v in vs), max(v[0] for v in vs), min(v[1] for v in vs), max(v[1] for v in vs),
            min(v[2] for v in vs), max(v[2] for v in vs))


def wheel_rows(cosr: bytes):
    return [struct.unpack_from("<3h", cosr, 0x40 + 8 * k) for k in range(4)]


def ours(c: dict, wc_const: float, wdy_rule=True, wdy70=False):
    """geometry the engine draws from a pack (own-game map or, for a twin, the other map: same rules)."""
    R = struct.unpack_from("<h", c["WHEL"], 0)[0]
    wdy = (73 - R) if (wdy_rule and R != 73) else 0
    if wdy70 and struct.unpack_from("<i", c["INFO"], 0)[0] == 2:
        wdy = 70 - R
    w = wheel_rows(c["COSR"])
    e = ext(pack_model(c))
    out = []
    for i, (vx, vy, vz) in enumerate(w):
        sg = 1 if i < 2 else -1
        H = -vy - 1 + (D1_C - 21)                          # origin above road
        out.append(dict(x=sg * 25 - vx, z=-vz, R=R, Wc=(wc_const if wc_const else D1_C + 49) - wdy, H=H,
                        B=H - e[3], T=H - e[2]))
    return out, e


def orig_d2(d2m: dict, body_v, f=1.0):
    """Driver 2's rest geometry x 1.32 (x f)."""
    k = S * f
    cog = d2m["cog"]                                         # cog z already - dz (polish_cosmetics.d2_models)
    e = ext(body_v)
    out = []
    for i, (vx, vy, vz, _p) in enumerate(d2m["wheels"]):
        sg = 1 if i < 2 else -1
        H = -vy - (D2_C - 14)
        out.append(dict(x=k * (sg * 17 - vx), z=-k * (vz + d2m["fix_dz"]), R=k * d2m["wheelSize"], Wc=k * d2m["wheelSize"],
                        H=k * H, B=k * (H - cog[1] - e[3]), T=k * (H - cog[1] - e[2])))
    bext = (k * (cog[0] + e[0]), k * (cog[0] + e[1]), None, None, k * (cog[2] + e[4]), k * (cog[2] + e[5]))
    return out, bext


def orig_d1(row: bytes, body_v, f=1.0, wc_const=None):
    e = ext(body_v)
    out = []
    for i, (vx, vy, vz) in enumerate(wheel_rows(row)):
        sg = 1 if i < 2 else -1
        H = -vy - 1 + (D1_C - 21)
        out.append(dict(x=f * (sg * 25 - vx), z=-f * vz, R=f * D1_R, Wc=f * (D1_C + 49), H=f * H, B=f * (H - e[3]),
                        T=f * (H - e[2])))
    return out, (f * e[0], f * e[1], None, None, f * e[4], f * e[5])


def twin_fixed(pk: bytes, f: float) -> bytes:
    """c210_scale.scale_cpk with the proposed wheel-x fix: x' = f x + sg 25 (1 - f) (Driver 1 draws +-25 - vx)."""
    import c210_scale as cs
    x = bytearray(cs.scale_cpk(pk, f))
    c0 = chunks(pk)
    w0 = wheel_rows(c0["COSR"])
    # locate COSR in the scaled pack
    n, p = struct.unpack_from("<I", x, 8)[0], 12
    for _ in range(n):
        tag, sz = bytes(x[p:p + 4]), struct.unpack_from("<I", x, p + 4)[0]
        if tag == b"COSR":
            for k in range(4):
                sg = 1 if k < 2 else -1
                struct.pack_into("<h", x, p + 8 + 0x40 + 8 * k, int(round(f * w0[k][0] + sg * 25 * (1 - f))))
        p += 8 + ((sz + 3) & ~3)
    return bytes(x)


# ---------------------------------------------------------------- sources
_D2 = {}


def d2_city(city: str):
    if city not in _D2:
        import inputs, polish_cosmetics as cos, polish_cars as pc
        from levfile import Lev
        C = D2_CITY[city]
        lcf = inputs.read("d2_%s.LCF" % C)
        cm = Lev.parse(inputs.read("d2_%s.LEV" % C)).loadtime.get(28).data
        _D2[city] = (cos.d2_models(lcf), cm, pc._entries(cm))
    return _D2[city]


_D1 = {}


def d1_city(tag: str):
    if not _D1:
        import polish_carpack as pcp
        levs, _dtl = pcp.d1_sources()
        for t, ntag, cid, src, base in pcp.D1_LEVELS:
            _D1[t] = (levs[t], base)
    import polish_cosmetics as cos, polish_cars as pc
    from levfile import Lev
    if len(_D1[tag]) == 2:
        lev, base = _D1[tag]
        cm = Lev.parse(lev).loadtime.get(28).data
        _D1[tag] = (lev, base, cm, pc._entries(cm), cos.exe_rows(base))
    return _D1[tag]


def demo_pack():
    import inputs
    fs = sorted(glob.glob(os.path.join(inputs.CACHE, "d1demo", "*", "d1demo_miami_buick.cpk")), key=os.path.getmtime)
    return fs[-1] if fs else None


# ---------------------------------------------------------------- main
FIELDS = ("x", "z", "R", "Wc", "H", "B", "T")
VISUAL = ("x", "z", "R", "Wc", "B", "T")
KNOWN = {"d1_interview_m07": "C173 beta body lowered 188 on purpose (polish_carpack D1_RETEX, IV7)"}   # not counted by --check            # H (physics origin) differs by design for Driver 2 cars (C231)


def compare(o, t):
    """per wheel row: max abs diff per field over the two sides; rows front = wheels 0/2, rear = 1/3."""
    res = {}
    for row, idx in (("F", (0, 2)), ("R", (1, 3))):
        d = {}
        for fld in FIELDS:
            d[fld] = max((t[i][fld] - o[i][fld] for i in idx), key=abs)
        res[row] = d
    return res


def main():
    args = sys.argv[1:]
    check = "--check" in args
    tol = float(args[args.index("--tol") + 1]) if "--tol" in args else 2.0
    tsv = args[args.index("--tsv") + 1] if "--tsv" in args else os.path.join(HERE, "c251_table.tsv")
    wc = float(args[args.index("--wc") + 1]) if "--wc" in args else None
    twinfix = "--twinfix" in args
    wdy70 = "--wdy70" in args
    pos = [a for i, a in enumerate(args) if not a.startswith("--") and (i == 0 or args[i - 1] not in ("--tol", "--tsv", "--wc"))]
    packdir = pos[0] if pos else os.path.join(CHI, "work", "polish_carpacks_10")
    files = sorted(glob.glob(os.path.join(packdir, "*.cpk")))
    files = [f for f in files if not f.endswith("_x.cpk")]
    dp = demo_pack()
    if dp:
        files.append(dp)
    import c210_scale as cs
    lines = ["pack\tname\tvariant\trow\t" + "\t".join("%s_orig\t%s_ours\t%s_d" % (k, k, k) for k in FIELDS) + "\tnote"]
    bad, notes_all, body = [], [], []
    for fn in files:
        stem = os.path.basename(fn)[:-4]
        pk = open(fn, "rb").read()
        c = chunks(pk)
        game, city_id, model = struct.unpack_from("<3i", c["INFO"], 0)
        name = c["INFO"][20:68].split(b"\0")[0].decode("latin-1")
        note = ""
        if stem.startswith("d2_"):
            city = stem.split("_")[1]
            d2, cm, ents = d2_city(city)
            import polish_cars as pc
            bv = verts(pc._model_bytes(cm, ents[model][0]))
            orig = lambda f=1.0: orig_d2(d2[model], bv, f)
            vys = {w[1] for w in d2[model]["wheels"]}
            if len(vys) > 1:
                note += "D2 wheel vy differ %s; " % sorted(vys)
        else:
            if stem.startswith("d1demo"):
                tag, m = "demo", model
                bv = pack_model(c)                     # the demo's own body (converted 1:1)
                row = c["COSR"]
                note += "demo: original = pack data under retail-D1 rules (demo engine not checked); "
            else:
                tag, m = stem.split("_")[1], int(stem.rsplit("_m", 1)[1])
                lev, base, cm, ents, rows = d1_city(tag)
                import polish_cars as pc
                bv = verts(pc._model_bytes(cm, ents[m][0]))
                row = rows[m - 5] if m >= 5 else rows[5 + m]
                if c["COSR"][:0x60] != row[:0x60]:
                    note += "COSR != exe row base %#x + %d; " % (base, (m - 5) if m >= 5 else 5 + m)
            orig = lambda f=1.0, row=row, bv=bv: orig_d1(row, bv, f)
        for variant in ("own", "twin"):
            if variant == "own":
                cc, f = c, 1.0
            else:
                f = cs.factor(2 if stem.startswith("d2_") else 1)
                cc = chunks(twin_fixed(pk, f) if twinfix else cs.scale_cpk(pk, f))
            t, te = ours(cc, wc, True, wdy70)
            o, oe = orig(f)
            cmp_ = compare(o, t)
            # body extents x / z (fit / cog shift check)
            dx = max(abs(te[0] - oe[0]), abs(te[1] - oe[1]))
            dz = max(abs(te[4] - oe[4]), abs(te[5] - oe[5]))
            vnote = note + ("body ext dx %.1f dz %.1f; " % (dx, dz) if max(dx, dz) > tol else "")
            if variant == "own":
                body.append((stem, dx, dz))
            for row_ in ("F", "R"):
                d = cmp_[row_]
                oi = 0 if row_ == "F" else 1
                cells = []
                for k in FIELDS:
                    cells.append("%.1f\t%.1f\t%+.1f" % (o[oi][k], t[oi][k], d[k]))
                lines.append("%s\t%s\t%s\t%s\t%s\t%s" % (stem, name, variant, row_, "\t".join(cells), vnote))
                mis = {k: d[k] for k in VISUAL if abs(d[k]) > tol}
                if mis or max(dx, dz) > tol:
                    bad.append((stem, name[:22], variant, row_, mis, o[oi], t[oi], d, vnote))
    open(tsv, "w", encoding="utf-8").write("\n".join(lines) + "\n")
    # ---- summary
    print("packs %d (+demo %s), rows %d, wc=%s, twinfix=%s, wdy70=%s, tol %.1f -> TSV %s" % (
        len(files) - (1 if dp else 0), bool(dp), len(lines) - 1, wc or "70 (D1 rest)", twinfix, wdy70, tol, tsv))
    from collections import Counter
    cnt = Counter()
    for b in bad:
        for k in b[4]:
            cnt[(b[0][:2], b[2], k)] += 1
    print("mismatch counts (game, variant, field): %s" % dict(sorted(cnt.items())))
    for b in bad:
        stem, name, variant, row_, mis, o, t, d, vn = b
        print("%-20s %-22s %-4s %s %s | R %.0f/%.0f Wc %.1f/%.1f B %.1f/%.1f H %.1f/%.1f %s" % (
            stem, name, variant, row_, " ".join("%s%+.1f" % kv for kv in mis.items()), o["R"], t["R"], o["Wc"], t["Wc"],
            o["B"], t["B"], o["H"], t["H"], vn))
    hard = [b for b in bad if b[0] not in KNOWN]
    print("--check: %d mismatching rows (%d known/intentional: %s)" % (len(hard), len(bad) - len(hard), sorted({b[0] for b in bad if b[0] in KNOWN})))
    if check and hard:
        sys.exit(1)


if __name__ == "__main__":
    main()
