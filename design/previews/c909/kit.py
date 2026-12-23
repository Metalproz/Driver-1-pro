"""C909 shared style kit for the city pictures (Strategy 23.12.; gold line = Driver 1's measured width: 2 px at the sides, 4 px below).

Canvas = 1024 x 912 (8 x 4 per final pixel, final 128 x 228). A menu pixel is 1.96x as WIDE as tall on a 4:3 screen, so the
canvas is what the player really sees: draw natural proportions on it. INNER = the window of the frame, canvas pixels.
  layers: list of Layer(rgb HxWx3 or grey HxW float/uint8, alpha HxW 0..1, out=False). out=True: the layer may leave the window
  (landmark, car); the gold line follows its shape there, as in Driver 1's palm, tower, crown and car.
  compose(layers, ramp='grey'|'sepia', window=(x0,y0,x1,y1)) -> idx 228x128 uint8, palette of 16; save(...) = .4bit + .clut + .png
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
HERE = Path(__file__).resolve().parent
PREV = HERE.parent                                                                       # design/previews
for p in (PREV, PREV.parent.parent / "chicago"): sys.path.insert(0, str(p))
W, H, SX, SY = 128, 228, 8, 4
CW, CH = W * SX, H * SY
WINDOW = (32, 104, 992, 772)                       # = Miami's window; NY starts at y ~230, SF at ~170. Each picture may move it
GREY = [248, 224, 200, 176, 152, 128, 104, 80, 56, 32, 16]
SEPIA = [(248, 248, 248), (240, 224, 208), (216, 200, 184), (192, 168, 144), (160, 136, 112), (136, 112, 88), (112, 88, 64), (88, 64, 40),
         (64, 40, 24), (40, 24, 16), (16, 16, 16)]
class Layer:
    def __init__(s, pic, alpha=None, out=False):
        a = np.asarray(pic, np.float32)
        s.g = a @ np.array([.30, .59, .11], np.float32) if a.ndim == 3 else a
        s.a = np.ones(s.g.shape, np.float32) if alpha is None else np.asarray(alpha, np.float32)
        s.out = out
        assert s.g.shape == (CH, CW) and s.a.shape == (CH, CW), "layers are full canvas, 912 x 1024"
def _rr(box, r):
    im = Image.new("L", (CW, CH), 0); ImageDraw.Draw(im).rounded_rectangle(box, r, fill=255); return np.asarray(im) > 127
def _ring(m, rx, ry):
    y, x = np.mgrid[-ry:ry + 1, -rx:rx + 1]; return nd.binary_dilation(m, structure=(x / (rx + .5)) ** 2 + (y / (ry + .5)) ** 2 <= 1)
def compose(layers, ramp="grey", window=WINDOW, radius=70, levels=None):
    """levels: grey cut points (10 ascending values) for a harder / softer posterisation; default even steps"""
    win = _rr(window, radius); g = np.full((CH, CW), 248., np.float32); union = win.astype(np.float32)
    for L in layers:
        a = L.a if L.out else L.a * win
        g = g * (1 - a) + L.g * a
        if L.out: union = np.maximum(union, a)
    # premultiplied area average down to 128 x 228
    box = lambda v: v.reshape(H, SY, W, SX).mean((1, 3))
    cov = box(union); fg = box(g * union) / np.maximum(cov, 1e-3)
    m = nd.binary_opening(cov > .5, iterations=1) | nd.binary_opening(cov > .5, np.ones((2, 1))) | nd.binary_opening(cov > .5, np.ones((1, 2)))
    lab, n = nd.label(m); 
    if n > 1:
        big = 1 + int(np.argmax(nd.sum(m, lab, range(1, n + 1)))); m = lab == big          # nothing floats outside the outline
    m = nd.binary_fill_holes(m)
    cuts = np.asarray(levels if levels is not None else [24, 44, 68, 92, 116, 140, 164, 188, 212, 236], np.float32)
    idx = (11 - np.digitize(fg, cuts)).astype(np.uint8)                                      # 1 = white .. 11 = black
    gold = _ring(m, 2, 4) & ~m; rim = _ring(m | gold, 1, 1) & ~m & ~gold
    out = np.zeros((H, W), np.uint8); out[m] = idx[m]; out[gold] = 13; out[rim] = 14
    if (cov > .5)[:7].any() or (cov > .5)[-7:].any() or (cov > .5)[:, :4].any() or (cov > .5)[:, -4:].any(): print("WARNING: too close to the edge, the gold line gets cut")
    pal = [(0, 0, 0)] + ([(v,) * 3 for v in GREY] if ramp == "grey" else SEPIA) + [(216, 160, 8), (208, 152, 0), (144, 120, 72) , (240, 208, 96)]
    return out, pal
def view(idx, pal, k=2):
    """as on a 4:3 screen, k px per row"""
    rgb = np.dstack([np.array(pal, np.uint8)[idx], (idx != 0).astype(np.uint8) * 255])
    return Image.fromarray(rgb, "RGBA").resize((int(W * 1.96 * k), idx.shape[0] * k), Image.NEAREST)
def d1():
    import make_c206 as m
    pages, clt = m.d1_files(); return {n: m.d1_pic(pages, clt, *v) for n, v in m.D1_PICS.items()}
def sheet(rows, path, k=2):
    """rows of [(name, idx, pal)]; the menu's dark grey behind"""
    cw, rh = int(W * 1.96 * k) + 16, 232 * k + 30
    im = Image.new("RGB", (cw * max(map(len, rows)) + 16, rh * len(rows)), (70, 70, 74)); dr = ImageDraw.Draw(im)
    for r, row in enumerate(rows):
        for c, (n, i, p) in enumerate(row):
            v = view(i, p, k); im.paste(v, (16 + c * cw, r * rh + 22), v); dr.text((16 + c * cw, r * rh + 6), n, fill=(255, 255, 255))
    im.save(path)
def save(idx, pal, outdir, name):
    o = Path(outdir); o.mkdir(parents=True, exist_ok=True); assert idx.shape == (H, W) and idx.max() < 16
    (o / (name + ".4bit")).write_bytes((idx[:, 0::2] | idx[:, 1::2] << 4).tobytes())
    c = np.array([(r >> 3) | (g >> 3) << 5 | (b >> 3) << 10 for r, g, b in pal], "<u2"); c[1:][c[1:] == 0] = 0x8000
    (o / (name + ".clut")).write_bytes(c.tobytes()); view(idx, pal, 3).save(o / (name + ".png"))
