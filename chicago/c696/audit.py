"""C696 (Infrastructure #246, 27.11.; user: 'burnout trails must fit the tyre positions, never too wide or too thin'):
offline audit of the tyre-track (skid / burnout trail) placement for every car the player can drive (+ the car-23 opponent).

    python c696/audit.py [TAG=m61] [OUT=dir]   -> OUT/c696_audit.csv + c696_audit.md (+ a short summary on stdout)

Driver 1's rule (exe, Ghidra): FUN_800299B8 (GetTyreTrackPositions) puts the two tracks of a car at the row's
  A = (wheel 0 x, -wheel 1 z), B = (wheel 2 x + 25, -wheel 3 z)       (car 'where' frame, forward = -z)
row = SKC 0x800937A4 for the player (C149; classic Driver 1: row 1 = model 1's wheels, a Driver 1 quirk), car_cosmetics[model]
for car 23. FUN_80029C00 (AddTyreTrack) lays a 40-wide strip from the track point to ONE side: p1 = old + 40 u, p2 = old,
p3 = new + 40 u, p4 = new, u = (vz, -vx) / |v| of the track point's motion -> driving forward the strip lies on the -x side of
the point, reversing on the +x side (runner dump 20261101-061040-c149_skids: newest record p1 - p2 = (-39, -4) local).
Driver 1 draws a wheel (DrawCarWheels 0x8003B208) at x = +-25 - vx in the body frame -> tyre centre = |vx| - 25 from the
middle, width 2 hw: hw 25 (Driver 1 wheel model, tread +24 / -25), 22 for a Driver 2 car with CHI_C424 (17 x 1.32).
Driver 2 (REDRIVER2 shadow.c GetTyreTrackPositions / AddTyreTrack): the REAR wheels' wheelDisp x -+ 17 = the tyre centre,
strip centred on it, half-width FixHalfRound(35 x sin, 13) = 17.5 vs the 17 tyre (ratio 35 / 34).
Modes: MINIS (C252 / C305: SKC copy x / 4, wheel 2 x - 19, strip 10, all cars drawn x 1/4), GIANT (C627: row 0 x 1.5 by the
C251 rule, SKC copy wheel 2 x + 12, strip 60, tyre hw x 1.5; own car only).
Errors: 'out' = strip centre minus tyre centre, positive = towards the outside of the car; fwd / rev = driving forward /
reversing; z = track z minus the rear tyre's z; width = strip width / tyre width.
After = CHI_C696=1 (chicago/c696/c696_tracks.c): track point = rear tyre centre (rear wheel x -+ 25, x f), strip centred,
half-width round(hw x 35 / 34) (Driver 2's ratio), for every non-classic car; classic Driver 1 cars only with CHI_C696_D1=1.
"""
from __future__ import annotations
import csv, glob, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI); sys.path.insert(0, os.path.join(CHI, "c362"))
APP = os.path.dirname(os.path.dirname(CHI))
EXE = os.path.join(APP, "disc", "SLUS_008.42.orig")
D1_BASE = {"miami": 0, "frisco": 8, "interview": 0x10, "la": 0x18, "ny": 0x20, "newtown": 0x28}
D1_MAPS = ["miami", "frisco", "la", "ny"]
D2_TAG = {"chicago": "chi", "havana": "hav", "vegas": "vegas", "rio": "rio"}
F_TWIN = 1.11


def wheels(row: bytes):
    return [struct.unpack_from("<3h", row, 64 + 8 * i) for i in range(4)]


def d1_rows():
    b = open(EXE, "rb").read()
    t = struct.unpack_from("<I", b, 0x18)[0]
    o = (0x800853D8 & 0x1FFFFFFF) - t + 0x800
    return {c: [b[o + 100 * (base + k): o + 100 * (base + k) + 100] for k in range(8)] for c, base in D1_BASE.items()}


def cpk_chunks(pk: bytes):
    n, p = struct.unpack_from("<I", pk, 8)[0], 12
    out = {}
    for _ in range(n):
        tag, sz = pk[p:p + 4].decode("ascii"), struct.unpack_from("<I", pk, p + 4)[0]
        out[tag] = pk[p + 8:p + 8 + sz]
        p += 8 + ((sz + 3) & ~3)
    return out


def twin_row(row: bytes, f: float) -> bytes:
    import c210_scale
    return c210_scale._cosr(row, f)


def x15(v):                                     # c627_x15
    return (v * 3 + 1) // 2 if v >= 0 else -((-v * 3 + 1) // 2)


def giant_row(row: bytes) -> bytes:             # c627 C6W rules on wheels 8..11 (x: WXF / WXR, z x 1.5)
    b = bytearray(row)
    for k in range(4):
        x, y, z = struct.unpack_from("<3h", b, 64 + 8 * k)
        xs = round(x * 1.5 - 12.5) if k < 2 else round(x * 1.5 + 12.5)
        struct.pack_into("<3h", b, 64 + 8 * k, xs, -x15(-y - 1) - 1, x15(z))
    return bytes(b)


def tdiv(a, b):                                 # C integer division
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b > 0) else -q


def measure(T: bytes, R: bytes, hw: float, mode: str = "normal"):
    """current placement: T = row the exe reads for the tracks, R = the car's own row, hw = tyre half-width (unscaled)"""
    tw, rw = wheels(T), wheels(R)
    if mode == "minis":
        PA, PB = tdiv(tw[0][0], 4), tdiv(tw[2][0], 4) - 19 + 25
        zA, zB = -tdiv(tw[1][2], 4), -tdiv(tw[3][2], 4)
        w, f = 10.0, 0.25
    elif mode == "giant":                       # T = copy of the scaled row 0 + 12 on wheel 2 x
        PA, PB = tw[0][0], tw[2][0] + 12 + 25
        zA, zB = -tw[1][2], -tw[3][2]
        w, f = 60.0, 1.0
    else:
        PA, PB = tw[0][0], tw[2][0] + 25
        zA, zB = -tw[1][2], -tw[3][2]
        w, f = 40.0, 1.0
    cR, cL = f * (rw[1][0] - 25), f * (rw[3][0] + 25)        # rear tyre centres (+x side, -x side)
    zR, zL = -f * rw[1][2], -f * rw[3][2]
    h = hw * f
    return dict(A_fwd=(PA - w / 2) - cR, B_fwd=cL - (PB - w / 2), A_rev=(PA + w / 2) - cR, B_rev=cL - (PB + w / 2),
                z=max(abs(zA - zR), abs(zB - zL)), width=w / (2 * h), strip=w, tyre=2 * h)


def after(R: bytes, hw: float, mode: str):
    f = 0.25 if mode == "minis" else 1.0
    h = hw * f
    s = max(1, round(h * 35 / 34))
    rw = wheels(R)
    # c696_tracks.c rounds the scaled centre to an integer world offset; report that rounding as the residual
    cR, cL = f * (rw[1][0] - 25), f * (rw[3][0] + 25)
    eR, eL = round(cR) - cR, cL - round(cL)
    return dict(A_fwd=eR, B_fwd=eL, A_rev=eR, B_rev=eL, z=max(abs(round(f * rw[1][2]) - f * rw[1][2]),
                abs(round(f * rw[3][2]) - f * rw[3][2])), width=2 * s / (2 * h), strip=2 * s, tyre=2 * h)


ROWS = []


def add(car, where, role, T, R, hw, classic, modes=("normal", "minis", "giant")):
    for mode in modes:
        if mode == "giant" and not role.startswith("player"):
            continue                                      # GIANT = the own car only
        if mode == "giant":
            Rg = giant_row(R)
            Tg = Rg                                       # c627: SKC -> copy of the scaled row 0 (also in Driver 1 maps)
            cur, hwm = measure(Tg, Rg, x15(int(hw)), "giant"), x15(int(hw))
            aft = after(Rg, hwm, "giant")
        else:
            cur, aft = measure(T, R, hw, mode), after(R, hw, mode)
        managed = (not classic) or mode != "normal"
        ROWS.append(dict(car=car, where=where, role=role, mode=mode, classic=int(classic), hw=hw,
                         **{"cur_" + k: round(v, 2) for k, v in cur.items()},
                         **{"new_" + k: round(v, 2) for k, v in (aft if managed else cur).items()}))


def main():
    tag = next((a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("TAG=")), "m61")
    out = next((a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("OUT=")), os.path.join(APP, "devtest", "infra246"))
    os.makedirs(out, exist_ok=True)
    d1 = d1_rows()
    # 1. classic Driver 1 cars in their own map: player choice rows 0..4 (tracks from row 1 = model 1 = base + 5), AI models 1..3
    for c in D1_MAPS:
        rows = d1[c]
        for k in range(5):
            add("D1 %s choice %d" % (c, k), c, "player", rows[5], rows[k], 25, True)
            add("D1 %s choice %d (C696_D1 row fix)" % (c, k), c, "player-d1fix", rows[k], rows[k], 25, False, ("normal",))
        for m in range(1, 4):
            add("D1 %s model %d" % (c, m), c, "ai/taken", rows[4 + m], rows[4 + m], 25, True, ("normal", "minis"))
    # 2. Driver 2 cities: player choices 0..3, residents 1..5 (incl. the default special), every special of the level
    import audit as c362
    for city, ct in D2_TAG.items():
        for tod in ("day", "night"):
            lev = os.path.join(CHI, "work", "var_%s_%s_%s.lev" % (tag, ct, tod))
            if not os.path.exists(lev + ".cos.bin"):
                continue
            cos = open(lev + ".cos.bin", "rb").read()
            for k in range(4):
                add("%s %s choice %d" % (city, tod, k), city, "player", cos[100 * k:100 * k + 100], cos[100 * k:100 * k + 100], 22, False)
            for m in range(1, 6):
                r = cos[100 * (4 + m):100 * (5 + m)]
                add("%s %s model %d" % (city, tod, m), city, "ai/taken", r, r, 22, False, ("normal", "minis"))
            for m, sp in sorted(c362.specials(lev + ".spc.bin").items()):
                add("%s %s special m%d (bus / truck / van; ALL BUSES pick)" % (city, tod, m), city, "ai/taken", sp["cos"],
                    sp["cos"], 22, False, ("normal", "minis"))
    # 3. car packs (C157) in both games' maps: Driver 2 packs x 1.11 twins in Driver 1 maps, Driver 1 packs x 0.9 in Driver 2
    #    maps; a Driver 1 pack in a Driver 1 map (no twin) keeps SKC = row 1 = the map's model 1 -> worst of the 4 maps
    src = os.environ.get("CHI_CARPACKS", os.path.join(CHI, "work", "var_infra217_carpacks"))
    for f in sorted(glob.glob(os.path.join(src, "*.cpk"))):
        stem = os.path.splitext(os.path.basename(f))[0]
        if stem in ("d1_interview_m06", "d1_interview_m08"):
            continue
        ch = cpk_chunks(open(f, "rb").read())
        R = ch["COSR"]
        if stem.startswith("d2_"):
            add("pack %s (Driver 2 maps)" % stem, "D2 maps", "player", R, R, 22, False)
            Rt = twin_row(R, F_TWIN)
            add("pack %s twin x1.11 (Driver 1 maps)" % stem, "D1 maps", "player", Rt, Rt, 22, False)
        else:
            Rt = twin_row(R, 1 / F_TWIN)
            add("pack %s twin x0.9 (Driver 2 maps)" % stem, "D2 maps", "player", Rt, Rt, 25, False)
            worst = None
            for c in D1_MAPS:
                cur = measure(d1[c][5], R, 25)
                if worst is None or abs(cur["z"]) + abs(cur["B_fwd"]) > abs(worst[1]["z"]) + abs(worst[1]["B_fwd"]):
                    worst = (c, cur)
            add("pack %s (Driver 1 maps; tracks from %s model 1)" % (stem, worst[0]), "D1 maps", "player", d1[worst[0]][5], R, 25, False)
    keys = list(ROWS[0].keys())
    with open(os.path.join(out, "c696_audit.csv"), "w", newline="", encoding="utf-8") as fh:
        wr = csv.DictWriter(fh, keys); wr.writeheader(); wr.writerows(ROWS)
    with open(os.path.join(out, "c696_audit.md"), "w", encoding="utf-8") as fh:
        fh.write("# C696 tyre-track audit (%d rows; units = Driver 1 world units, car frame)\n\n" % len(ROWS))
        fh.write("out = strip centre - rear tyre centre, + = outside the car; fwd / rev = forward / reverse; z = track z - tyre z; "
                 "width = strip / tyre. 'now' = probe-61 engine, 'C696' = CHI_C696=1 (classic Driver 1 rows unchanged unless "
                 "CHI_C696_D1=1, see the 'C696_D1 row fix' rows).\n\n")
        fh.write("| car | mode | tyre | now A fwd | now B fwd | now A rev | now B rev | now z | now width | C696 A/B | C696 z | C696 width |\n|---|---|---|---|---|---|---|---|---|---|---|---|\n")
        for r in ROWS:
            fh.write("| %s | %s | %g | %+.1f | %+.1f | %+.1f | %+.1f | %.0f | %.2f | %+.1f / %+.1f | %.1f | %.2f |\n" % (
                r["car"], r["mode"], r["cur_tyre"], r["cur_A_fwd"], r["cur_B_fwd"], r["cur_A_rev"], r["cur_B_rev"], r["cur_z"],
                r["cur_width"], r["new_A_fwd"], r["new_B_fwd"], r["new_z"], r["new_width"]))
    # summary
    def worst(key, sel):
        rs = [r for r in ROWS if sel(r)]
        return max(rs, key=lambda r: abs(r[key])) if rs else None
    for label, sel in (("classic D1 normal", lambda r: r["classic"] and r["mode"] == "normal"),
                       ("non-classic normal", lambda r: not r["classic"] and r["mode"] == "normal" and r["role"] != "player-d1fix"),
                       ("MINIS", lambda r: r["mode"] == "minis"), ("GIANT", lambda r: r["mode"] == "giant")):
        rs = [r for r in ROWS if sel(r)]
        if not rs:
            continue
        print("%-20s n=%3d  now: |A fwd| max %5.1f  |B fwd| max %5.1f  |A rev| max %5.1f  |z| max %4.0f  width %.2f..%.2f"
              "  | C696: |err| max %4.1f  z %3.1f  width %.2f..%.2f" % (
                  label, len(rs), max(abs(r["cur_A_fwd"]) for r in rs), max(abs(r["cur_B_fwd"]) for r in rs),
                  max(abs(r["cur_A_rev"]) for r in rs), max(r["cur_z"] for r in rs),
                  min(r["cur_width"] for r in rs), max(r["cur_width"] for r in rs),
                  max(max(abs(r["new_A_fwd"]), abs(r["new_B_fwd"])) for r in rs), max(r["new_z"] for r in rs),
                  min(r["new_width"] for r in rs), max(r["new_width"] for r in rs)))
    print("rows", len(ROWS), "->", out)


if __name__ == "__main__":
    main()
