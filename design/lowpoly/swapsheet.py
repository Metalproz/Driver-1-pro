"""Design C227: high vs low at the distance the game swaps them (Driver 1 far-car distance 10000 units; Driver 2's 5500 x 1.32 =
7260; projection ~260 px per 1 unit/unit at 320 px width), drawn at true pixel size and enlarged 5x (nearest).
usage: swapsheet.py OUT.png name[:mine|:orig] ...   (default 10000; env SWAP_DIST)"""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from PIL import Image, ImageDraw
import numpy as np
from packtex import *
import lowgen, render_cars as rc
rc.W, rc.H = 320, 200
DIST = float(os.environ.get("SWAP_DIST", "10000")); FOC = 260.0; UP = 4

def small(blob, tex, wh, yaw, pit):
    img, info = rc.render(blob, tex, yaw=yaw, pitch=pit, wheels=wh)
    sx, sy, X, s, nb = info
    a = img[..., 3] > 0
    ys, xs = np.where(a)
    crop = Image.fromarray(img[ys.min():ys.max() + 1, xs.min():xs.max() + 1].astype(np.uint8), "RGBA")
    f = (FOC / DIST) / (s / rc.SS) / rc.SS * rc.SS     # s is px per unit at the SS-times canvas
    f = (FOC / DIST) / s
    w, h = max(2, round(crop.width * f)), max(2, round(crop.height * f))
    # emulate point-sampled texturing of a PS1 at this size: box filter is a fair stand-in
    sm = crop.resize((w, h), Image.Resampling.BOX)
    bg = Image.new("RGB", (w + 8, h + 8), (150, 154, 160)); bg.paste(sm, (4, 4), sm)
    return bg.resize((bg.width * UP, bg.height * UP), Image.Resampling.NEAREST)

def main(out, items):
    cells = []
    for it in items:
        nm, which = (it.split(":") + ["mine"])[:2]
        c = read_cpk(PACKS / (nm + ".cpk")); tex = PackTex(c)
        hi = model_of(c["MCLN"])
        if which == "orig": lo = model_of(c["MLOW"])
        else:
            vt, polys, _ = lowgen.build(nm); lo = lowgen.write_blob(vt, polys)
        wh = [(x, y, z, R, R * .35) for x, y, z, R in lowgen.wheel_centres(c)]
        pair = []
        for yaw, pit in ((38, 14), (90, 4)):
            pair += [small(hi, tex, wh, yaw, pit), small(lo, tex, None, yaw, pit)]
        cells.append((nm, which, pair))
    cw = max(sum(i.width for i in pair) + 10 * 3 for _, _, pair in cells); ch = max(max(i.height for i in pair) for _, _, pair in cells) + 22
    cols = 2
    rows = (len(cells) + cols - 1) // cols
    img = Image.new("RGB", (cols * cw, rows * ch), (40, 42, 50)); d = ImageDraw.Draw(img)
    for k, (nm, which, pair) in enumerate(cells):
        x0, y0 = (k % cols) * cw, (k // cols) * ch
        d.text((x0 + 6, y0 + 4), "%s [%s]   high | low (3/4)    high | low (side)   at %d units" % (nm, which, DIST), fill=(235, 235, 235))
        x = x0 + 6
        for i in pair:
            img.paste(i, (x, y0 + 20)); x += i.width + 10
    img.save(out); print(out, img.size)

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
