"""Design C227: side-by-side high | low sheets (software renderer of previews/render_cars.py). Wheels: high gets the same wheel
cylinders render_cars uses (the engine draws wheels separately), low none (the far-car branch draws none)."""
import sys, os
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "previews"))
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "chicago"))
import render_cars as rc
from inventory import LEVS, cm, CACHE
rc.W, rc.H = 280, 150

def lcf_path(key):
    return CACHE / "d2_usa_v11" / (key.split("_")[1] + ".LCF").replace("d2_", "d2_") if False else CACHE / "d2_usa_v11" / ("d2_%s.LCF" % key.split("_")[1])

def wheels(key, e, clean):
    game = key[:2]
    class R: pass
    root = CACHE / "d2_usa_v11"
    if game == "d2":
        import struct
        d = lcf_path(key).read_bytes()
        o = struct.unpack_from("<13i", d, 0)[e]
        wd = [struct.unpack_from("<4h", d, o + 72 + 8 * i)[:3] for i in range(4)]
        size = struct.unpack_from("<6h", d, o + 104)[5]
        cog = struct.unpack_from("<4h", d, o + 104 + 12 + 96 + 8)[:3]
        r = size / 2.0 * 1.18
        return [((abs(w[0] - cog[0]) + r * 0.30) * (1 if w[0] > 0 else -1), w[1] - cog[1] - 9, w[2] - cog[2], r, r * 0.46) for w in wd]
    V = np.array(cm.decode(clean)[0], np.float64)
    xmax, ymax = V[:, 0].max(), V[:, 1].max(); zlen = (V[:, 2].max() - V[:, 2].min()) / 2; r = 50.0; zc = (V[:, 2].max() + V[:, 2].min()) / 2
    return [(sx * (xmax - r * .05), ymax - r * 1.18, zc + sz * zlen * .56, r, r * .42) for sx in (-1, 1) for sz in (-1, 1)]

def tile(blob, tex, wh, yaw, pitch):
    img, info = rc.render(blob, tex, yaw=yaw, pitch=pitch, wheels=wh)
    return rc.compose(img, info)

def sheet(rows, out, views=((90, 4), (38, 16))):
    """rows = [(label, tex, high_blob, low_blob, wheels)] -> one image: per row high views | low views"""
    w, h = rc.W, rc.H
    cols = len(views) * 2
    img = Image.new("RGB", (cols * w + 8 * (cols + 1), len(rows) * (h + 22) + 8), (40, 42, 50))
    d = ImageDraw.Draw(img)
    for r, (lab, tex, hi, lo, wh) in enumerate(rows):
        y = 8 + r * (h + 22)
        d.text((10, y), lab, fill=(235, 235, 235))
        for k, (yaw, pit) in enumerate(views):
            img.paste(tile(hi, tex, wh, yaw, pit), (8 + k * (w + 8), y + 14))
            if lo:
                img.paste(tile(lo, tex, None, yaw, pit), (8 + (len(views) + k) * (w + 8), y + 14))
    img.save(out); return out

if __name__ == "__main__":
    picks = [a.split(":") for a in sys.argv[2:]]   # key:entry
    cache = {}
    rows = []
    for key, e in picks:
        e = int(e)
        if key not in cache:
            cache[key] = (rc.Tex(LEVS[key]), cm.car_entries(LEVS[key]))
        tex, ents = cache[key]
        d = ents[e]
        rows.append(("%s m%02d  high %s | low %s" % (key, e, "", "" ), tex, d["clean"], d.get("low"), wheels(key, e, d["clean"])))
    print(sheet(rows, sys.argv[1]))
