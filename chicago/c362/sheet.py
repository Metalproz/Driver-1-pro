"""C362 / C363 contact sheets (Infrastructure #117): rows of labelled crops.

    python c362/sheet.py OUT.png "LABEL|path.png|x0,y0,x1,y1" ... ["--row"] ...

Each argument is one tile (crop box optional: whole image scaled); "--row" starts a new row. Tiles are scaled to TILE_H
(env, default 220) height. Never opened on screen."""
from __future__ import annotations
import os, sys
from PIL import Image, ImageDraw

H = int(os.environ.get("TILE_H", "220"))


def tile(spec):
    lab, path, *box = spec.split("|")
    im = Image.open(path).convert("RGB")
    k = 1.0
    if im.size == (512, 240):                   # Driver 1's native frame shown at 4:3 (pixels 1.6 x as tall as wide)
        im = im.resize((512, 384)); k = 1.6
    if box and box[0]:
        b = [int(v) for v in box[0].split(",")]
        im = im.crop((b[0], int(b[1] * k), b[2], int(b[3] * k)))
    w = max(1, int(im.width * H / im.height))
    im = im.resize((w, H))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, min(w, 8 + 7 * len(lab)), 14), fill=(0, 0, 0))
    d.text((3, 1), lab, fill=(255, 255, 0))
    return im


def main(out, specs):
    rows, cur = [], []
    for s in specs:
        if s == "--row":
            if cur:
                rows.append(cur); cur = []
            continue
        cur.append(tile(s))
    if cur:
        rows.append(cur)
    W = max(sum(t.width for t in r) + 4 * (len(r) - 1) for r in rows)
    sheet = Image.new("RGB", (W, len(rows) * (H + 4)), (16, 16, 16))
    y = 0
    for r in rows:
        x = 0
        for t in r:
            sheet.paste(t, (x, y)); x += t.width + 4
        y += H + 4
    sheet.save(out)
    print(out, sheet.size)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
