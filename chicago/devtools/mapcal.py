"""C154 minimap calibration analysis (Infrastructure 30.10.).

analyse(w, CITY, (DX, DY)) for one runner measurement (runner test c154_minimap, minimap_<k>.json):
- The minimap tiles are FT4 quads (tpage 12, u 128..255 / v 0..127 = the 4 x 4 slot ring). Each vertex's (u, v) -> slot
  (table 0x8008B140: u base = halfword * 4, v base) -> ring position (0x800BEEAC[a * 4 + b] = slot of tile
  (col >> 5) + a, (row >> 5) + b) -> map texel coordinate (U = column, V = row, corner convention). An affine fit
  map -> screen over all vertices (u == 255 / v == 127 ends skipped: Driver 1 clamps them) gives the transform.
- The player marker = the small textured sprite at the window centre; its centre -> map coordinate by the inverse.
- Truth: the road-fitted D2 overlay position of the car (chicago/minimap_cal.py CAL, NOTES C154): D2 pixel
  px = xo + DX0 + BX * x2 / s2, py = yo + DY0 - BZ * z2 / s2 (continuous, pixel i spans [i, i + 1)); our bitmap is D2's
  turned: row = px, column = h - py.
Returns {"err": distance in map px, "text": ...}."""
from __future__ import annotations

import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

D2MAP = {"CHICAGO": (197, 318, 384, 672, 2145), "HAVANA": (229, 85, 544, 352, 2048),
         "VEGAS": (68, 457, 288, 672, 1911), "RIO": (159, 207, 416, 576, 2048)}
CENTRE = {"CHICAGO": (-119488, 65984), "HAVANA": (-11158, -90171), "VEGAS": (-74208, 380413), "RIO": (-21067, -62344)}
SCALE = 1.32


def truth(city, x1, z1, fit=None):
    """fit None = minimap_cal.CAL (per-axis offset + scale), else a plain (DX, DY) offset"""
    import minimap_cal
    xo, yo, w, h, s2 = D2MAP[city]
    ox, oz = -round(CENTRE[city][0] * SCALE), -round(CENTRE[city][1] * SCALE)
    x2, z2 = (x1 - ox) / SCALE, (z1 - oz) / SCALE
    dx0, bx, dy0, bz = minimap_cal.CAL[city] if fit is None else (fit[0], 1.0, fit[1], 1.0)
    return h - (yo + dy0 - bz * z2 / s2), xo + dx0 + bx * x2 / s2          # (column U, row V)


def _solve(rows, rhs):
    """least squares for 3 unknowns (a, b, c): rhs = a*U + b*V + c"""
    import numpy as np
    A = np.array(rows, float); y = np.array(rhs, float)
    sol, res, *_ = np.linalg.lstsq(A, y, rcond=None)
    return sol, A @ sol - y


def analyse(w, city, fit=None):
    import numpy as np
    slots = [(w["slots"][2 * k] * 4, w["slots"][2 * k + 1]) for k in range(16)]
    ring = w["ring"]
    c0, r0 = w["col"] >> 5, w["row"] >> 5
    tiles = [p for p in w["prims"] if p["textured"] and p["tpage"] == 12 and len(p["verts"]) == 4]
    best = None
    for oa in (-1, 0, 1):                     # ring origin vs (col >> 5, row >> 5): pick the consistent one
        for ob in (-1, 0, 1):
            A, X, Y = [], [], []
            for p in tiles:
                cu = sum(u for u, v in p["uvs"]) / 4; cv = sum(v for u, v in p["uvs"]) / 4
                k = next((k for k, (ub, vb) in enumerate(slots) if ub <= cu < ub + 32 and vb <= cv < vb + 32), None)
                if k is None or k not in ring:
                    continue
                pos = ring.index(k); a, b = pos // 4, pos % 4
                ub, vb = slots[k]
                for (u, v), (sx, sy) in zip(p["uvs"], p["verts"]):
                    if u == 255 or v == 127:
                        continue
                    U = (c0 + a + oa) * 32 + (u - ub); V = (r0 + b + ob) * 32 + (v - vb)
                    A.append((U, V, 1)); X.append(sx); Y.append(sy)
            if len(A) < 6:
                continue
            sx_, rx = _solve(A, X); sy_, ry = _solve(A, Y)
            # the window centre must map near (col + 48, row + 48)
            M = np.array([[sx_[0], sx_[1]], [sy_[0], sy_[1]]])
            UV = np.linalg.solve(M, np.array([448 - sx_[2], 190 - sy_[2]]))
            near = abs(UV[0] - (w["col"] + 48)) + abs(UV[1] - (w["row"] + 48))
            score = float(np.abs(rx).max() + np.abs(ry).max()) + (0 if near < 8 else 1000)
            if best is None or score < best[0]:
                best = (score, sx_, sy_, rx, ry, (oa, ob), len(A))
    if best is None:
        return {"err": 99.0, "text": "no minimap tiles in the capture"}
    score, sx_, sy_, rx, ry, org, n = best
    M = np.array([[sx_[0], sx_[1]], [sy_[0], sy_[1]]]); T = np.array([sx_[2], sy_[2]])
    marks = [p for p in w["prims"] if p["textured"] and p["tpage"] != 12 and len(p["verts"]) == 4
             and max(v[0] for v in p["verts"]) - min(v[0] for v in p["verts"]) <= 12
             and abs(sum(v[0] for v in p["verts"]) / 4 - 448) < 8 and abs(sum(v[1] for v in p["verts"]) / 4 - 190) < 8]
    if marks:
        mk = marks[-1]
        scr = np.array([(min(v[0] for v in mk["verts"]) + max(v[0] for v in mk["verts"])) / 2,
                        (min(v[1] for v in mk["verts"]) + max(v[1] for v in mk["verts"])) / 2])
    else:
        scr = np.array([448.0, 190.0])
    UVm = np.linalg.solve(M, scr - T)
    tU, tV = truth(city, w["x"], w["z"], fit)
    e = (UVm[0] - tU, UVm[1] - tV)
    err = max(abs(e[0]), abs(e[1]))           # per axis: the engine works in whole texels (+-0.5) + GTE rounding
    txt = ("marker screen (%.1f, %.1f) -> map U %.2f V %.2f (engine col+48 %d, row+48 %d); truth U %.2f V %.2f; "
           "error dU %+.2f dV %+.2f (max %.2f px; fit residual max %.2f, %d vertices, ring origin %s)" % (
               scr[0], scr[1], UVm[0], UVm[1], w["col"] + 48, w["row"] + 48, tU, tV, e[0], e[1], err,
               score, n, org))
    ts = M @ np.array([tU, tV]) + T                  # where the true position is on screen (native px)
    return {"err": err, "dU": e[0], "dV": e[1], "U": UVm[0], "V": UVm[1], "text": txt,
            "marker_screen": [float(scr[0]), float(scr[1])], "truth_screen": [float(ts[0]), float(ts[1])]}


def sheet(runs, out_png, zoom=2):
    """Contact sheet of the supersampled minimap crops: green cross = the road-fitted true position, red dot = the
    player marker centre (both mapped through the measured tile transform)."""
    import json, glob
    from PIL import Image, ImageDraw
    tiles = []
    for d in runs:
        for f in sorted(glob.glob(os.path.join(d, "minimap_*.json"))):
            w = json.load(open(f))
            if not w.get("prims") or not w.get("hires") or not os.path.exists(w["hires"]["path"]):
                continue
            city = {1: "CHICAGO", 2: "CHICAGO", 3: "HAVANA", 4: "HAVANA", 6: "VEGAS", 7: "VEGAS", 8: "RIO", 9: "RIO"}.get(w["var"])
            if not city:
                continue
            r = analyse(w, city)
            im = Image.open(w["hires"]["path"]).convert("RGB")
            # the minimap frame (F4 border 400..496 x 160..220 native, dark blue) located in the (possibly letterboxed,
            # stretched) image -> native -> image mapping
            import numpy as np
            a = np.asarray(im).astype(int)
            blue = (a[:, :, 2] > 100) & (a[:, :, 0] < 60) & (a[:, :, 1] < 60)
            ys, xs = np.nonzero(blue)
            if len(xs) < 20:
                continue
            x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
            sx, sy = (x1 - x0) / 96.0, (y1 - y0) / 60.0
            to_img = lambda p: (x0 + (p[0] - 400) * sx, y0 + (p[1] - 160) * sy)
            m = int(8 * sx)
            box = [max(0, x0 - m), max(0, y0 - m), min(im.width, x1 + m), min(im.height, y1 + m)]
            out_w = 360
            fz = out_w / (box[2] - box[0])
            cr = im.crop(box).resize((out_w, int((box[3] - box[1]) * fz)), Image.NEAREST)
            dr = ImageDraw.Draw(cr)
            f2 = lambda p: ((to_img(p)[0] - box[0]) * fz, (to_img(p)[1] - box[1]) * fz)
            tx, ty = f2(r["truth_screen"]); mx, my = f2(r["marker_screen"])
            dr.line([tx - 10, ty, tx + 10, ty], fill=(0, 255, 0), width=2); dr.line([tx, ty - 10, tx, ty + 10], fill=(0, 255, 0), width=2)
            dr.ellipse([mx - 3, my - 3, mx + 3, my + 3], outline=(255, 0, 0), width=2)
            dr.text((4, 4), "%s %s %s  dU %+.2f dV %+.2f" % (city, "night" if w["var"] in (2, 4, 7, 9) else "day",
                                                          os.path.basename(f)[8:-5], r["dU"], r["dV"]), fill=(255, 255, 0))
            tiles.append(cr)
    if not tiles:
        return None
    cols = 4
    tw, th = max(t.size[0] for t in tiles), max(t.size[1] for t in tiles)
    sh = Image.new("RGB", (cols * (tw + 6), ((len(tiles) + cols - 1) // cols) * (th + 6)), "white")
    for i, t in enumerate(tiles):
        sh.paste(t, ((i % cols) * (tw + 6), (i // cols) * (th + 6)))
    sh.save(out_png)
    return out_png


if __name__ == "__main__":       # python mapcal.py CITY cal|DX,DY minimap_0.json [...]  |  python mapcal.py sheet OUT.png RUNDIR...
    import json
    if sys.argv[1] == "sheet":
        print(sheet(sys.argv[3:], sys.argv[2])); raise SystemExit
    city, fit = sys.argv[1].upper(), (None if sys.argv[2] == "cal" else tuple(float(v) for v in sys.argv[2].split(",")))
    for f in sys.argv[3:]:
        print(os.path.basename(f), analyse(json.load(open(f)), city, fit)["text"])
