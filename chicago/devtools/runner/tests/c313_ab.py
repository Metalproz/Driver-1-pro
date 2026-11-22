"""C313 offline: shadow visibility from the one-scene triples p<i>_<cls>.png (C313 path) / _old (Driver 1's) / _off (none).
python c313_ab.py RUN_DIR [--sheet out.png]: per point the pixels darker than the shadow-off shot by > T (8) in the car's
lower screen box (x 25..75 %, y 45..97 %): new / old count, ratio, and pixels where new is LIGHTER than old (shadow over
something that was in front). Sheet: per point old | new crops (x 2)."""
import json, sys
from pathlib import Path
import numpy as np
from PIL import Image

T = 8


def lum(p):
    return np.asarray(Image.open(p).convert("L")).astype(int)


def box(a):
    h, w = a.shape
    return a[int(h * 0.45):int(h * 0.97), int(w * 0.25):int(w * 0.75)]


def main(run, sheet=None):
    run = Path(run)
    rows, crops = [], []
    for p in sorted(run.glob("p*_*.png")):
        st = p.stem
        if st.endswith(("_old", "_off")) or not (run / (st + "_old.png")).exists():
            continue
        n, o, f = box(lum(p)), box(lum(run / (st + "_old.png"))), box(lum(run / (st + "_off.png")))
        vn, vo = int(((f - n) > T).sum()), int(((f - o) > T).sum())
        rows.append((st, vo, vn))
        print("%-16s old %5d  new %5d  (%s)" % (st, vo, vn, "%.2fx" % (vn / vo) if vo else "-"))
        if sheet:
            im = [Image.open(run / (st + s + ".png")).convert("RGB") for s in ("_old", "")]
            w, h = im[0].size
            cr = [i.crop((int(w * 0.3), int(h * 0.45), int(w * 0.7), int(h * 0.9))) for i in im]
            cr = [c.resize((c.width * 2, c.height * 2), Image.NEAREST) for c in cr]
            row = Image.new("RGB", (cr[0].width * 2 + 4, cr[0].height), (255, 0, 255))
            row.paste(cr[0], (0, 0)); row.paste(cr[1], (cr[0].width + 4, 0))
            crops.append(row)
    if sheet and crops:
        cols = 2
        W, H = crops[0].size
        s = Image.new("RGB", (W * cols + 4 * (cols - 1), (H + 4) * ((len(crops) + cols - 1) // cols)), (40, 40, 40))
        for k, c in enumerate(crops):
            s.paste(c, ((k % cols) * (W + 4), (k // cols) * (H + 4)))
        s.save(sheet)
    return rows


if __name__ == "__main__":
    a = sys.argv[1:]
    main(a[0], a[a.index("--sheet") + 1] if "--sheet" in a else None)
