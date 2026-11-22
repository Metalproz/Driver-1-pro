"""C501 (Design 18.11.): LA day revamp, an overlay on the v15 level. Enabled only by CHI_C501_LADAY=1 in polish_laday
(`CHI_C501_LADAY=1 python polish_laday.py OUT.lev`); default OFF, the v15 level and classic LA are untouched.
Recipes (textures of the v15 level in, new indices + CLUT out; same rectangles, nothing is moved):
  unsign   donor facades that carry PHARMACY / LIQUOR text (SM2-01 u51, LA6): the text band is flattened (tall walls showed
           the text repeated as horizontal stripes)
  smooth   dithered / blotchy repaints (SS2-11C, SS2-30, DT53, SS10 ...): 3x3 median, lit-window blobs -> one dark glass tone
  base     DT2-12 (u35, black base courses of towers): night texture was kept, now a granite course (CLUT only)
  prop     dark props (traffic light, bench, bin, phone, meter, barrel, barrier, signs): CLUT lift, Driver 1 day look
  sign     neon / glow signs and fluorescent strips: unlit by day (CLUT only)
  grass    GRASS02 (u90) lifted to a sunny green (CLUT only)
"""
import os, struct, sys
import numpy as np
from PIL import Image, ImageFilter

def rgb(w): return ((w & 31) << 3, (w >> 5 & 31) << 3, (w >> 10 & 31) << 3)
def word(c):
    w = (min(31, max(0, int(c[0])) >> 3)) | (min(31, max(0, int(c[1])) >> 3) << 5) | (min(31, max(0, int(c[2])) >> 3) << 10)
    return w or 0x0421
def lum(c): return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]

def clut_map(clut, fn):
    return [0 if w == 0 else word(fn(np.array(rgb(w), float))) for w in clut]

def prop_fn(c):
    l = lum(c); y = float(np.interp(l, [0, 30, 80, 160, 255], [48, 88, 128, 190, 255]))
    return np.clip(y + (c - l) * 0.8 + np.array([3, 2, -3]), 0, 255)
def base_fn(c):
    l = lum(c); y = float(np.interp(l, [0, 20, 40, 80, 255], [62, 86, 106, 140, 255]))
    return np.clip(y + (c - l) * 0.5 + np.array([-2, 0, 6]), 0, 255)
def sign_fn(c):
    l = lum(c); sat = (c.max() - c.min()) / max(c.max(), 1)
    if l < 60: y = float(np.interp(l, [0, 60], [40, 72])); return np.clip(y + (c - l) * 0.5, 0, 255)
    g = c * 0.92; l2 = lum(g); return np.clip(l2 + (g - l2) * (0.6 if sat > 0.5 else 0.85), 0, 255)
def grass_fn(c):
    l = lum(c); y = float(np.interp(l, [0, 20, 40, 70, 140], [26, 58, 86, 118, 175]))
    return np.clip(y + (c - l) * 1.5 + np.array([6, 6, -8]), 0, 255)

ROAD = ("PATHC", "ROAD2A", "NEWROAD3", "NEWROAD4", "ROAD01A", "DT3-11B")
def road_fn(c):
    l = lum(c) * 1.28
    return np.clip(np.array([l, l, l * 0.99]) + (c - lum(c)) * 0.25, 0, 235)

PROP = ("TLIGHTS", "BENCH02", "BIN", "PHONE", "PHONE2", "P-METER", "BARREL4", "BARRIE~1", "SIGNNOE", "8BIT004", "8BIT014", "LAXA", "LASEA")
SIGN = ("SM01B", "SMSIGN3", "BILLBO~1", "BILLBO~2", "DT12", "DT2-26", "DT2-30B", "SM18C", "WINDOW1")
LAXDAY = ("LAXB1", "LAXC", "LAXD", "LAXE", "LAXA1")
UNSIGN = ("SM2-01", "LA6")
SMOOTH = ("SS2-11C", "SS2-30", "DT53", "SS10", "MANN01", "MANN02", "CHINO06B", "SS2-15", "SS2-03")   # painted signs / posters (SS13, SS21, SS38, SS09B, SS2-32) stay as in v15

def quantize(a, opaque):
    h, w, _ = a.shape
    q = Image.fromarray(a.astype(np.uint8)).quantize(colors=15, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = (q.getpalette() + [0] * 45)[:45]; qi = np.array(q) + 1
    qi[~opaque] = 0
    clut = [0] + [word(pal[3 * i: 3 * i + 3]) for i in range(15)]
    return qi.astype(np.uint8), struct.pack("<16H", *clut)

def unsign(a, opaque):
    a = a.copy(); h, w, _ = a.shape; y0 = int(h * 0.70)
    for y in range(y0, h):
        src = np.concatenate([a[y, : max(2, w // 10)], a[y, -max(2, w // 20):]]); a[y, :] = np.median(src, axis=0)
    return a

def smooth(a, opaque, glass=True, gauss=False):
    im = Image.fromarray(a.astype(np.uint8)).filter(ImageFilter.MedianFilter(3)).filter(ImageFilter.MedianFilter(3))
    b = np.array(im).astype(float)
    if gauss:
        b = np.array(Image.fromarray(b.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.6))).astype(float)
    if glass:
        l = b @ [.299, .587, .114]; m = (b[..., 2] - b[..., 0] > 14) & (l > 105)
        b[m] = b[m] * 0.35 + np.array([84, 94, 108]) * 0.65
    return b

def calm_glass(a):
    """DT53 (u10, tower facade at s11 / s03): one stone tone + an even grid of dark glass windows (Driver 1 tower style)"""
    h, w, _ = a.shape; wc = np.median(a.reshape(-1, 3), axis=0) * 0.97
    b = np.zeros_like(a, dtype=float); b[:] = wc
    for r in range(h // 16):
        for c in range(w // 16):
            y0, x0 = r * 16 + 4, c * 16 + 3
            for yy in range(y0, y0 + 9):
                f = (yy - y0) / 8.0
                b[yy, x0:x0 + 10] = np.array([86, 92, 102.]) * (1 - f) + np.array([112, 118, 126.]) * f
            b[y0 + 9, x0 - 1:x0 + 11] = wc * 1.12                  # sill
    return b

def flatten(a):
    """remove the vertical light/dark gradient of a repaint (a tall wall repeats the texture: no bands)"""
    b = a.astype(float); rows = b.mean(axis=1, keepdims=True); tone = b.mean(axis=(0, 1), keepdims=True)
    return np.clip(b - rows + tone, 0, 255)

def curtain(w, h):
    """DT45 (u9, curtain-wall of a bank tower): clean glass curtain wall, pale mullions, two-tone glass (day look, no donor stripes)"""
    a = np.zeros((h, w, 3), float); a[:] = (202, 205, 207)
    cols = max(4, w // 16); cw = w / cols
    for c in range(cols):
        x0, x1 = int(c * cw) + 2, int((c + 1) * cw) - 1
        for y in range(h):
            f = (y % (h // 2)) / (h // 2)                      # two floors per tile
            if (y % (h // 2)) < 3: continue                  # spandrel line
            g = np.array([66, 88, 116]) * (1 - f) + np.array([104, 128, 152]) * f
            a[y, x0:x1] = g + (c % 3 - 1) * 4
    return a

WALL = np.array([100, 92, 86.])

def wall_lift(clut, idx, name, w_=64):
    """Design's v11 repaint left the plain wall entry of ~25 building textures at (96, 88, 80..88) = lum 89 (dark plum once the
    engine's away-facing plane 0x40 halves it, GPU-capture proof in the hand-back); Driver 1's day walls sit near lum 170-190."""
    if w_ < 64 or not name.startswith(("SS", "SM", "DT", "ROD", "FOOD", "NEW0")) or name.startswith(("DT3-11", "DT2-35", "SS2-50")):
        return list(clut)
    cnt = np.bincount(idx.ravel(), minlength=16) / idx.size; out = list(clut)
    for e, w in enumerate(clut):
        if w == 0 or cnt[e] < 0.2: continue
        c = np.array(rgb(w), float)
        if np.all(np.abs(c - WALL) <= 18) and abs(c[0] - c[2]) <= 22:
            l = lum(c) * 1.6; out[e] = word(np.clip(np.array([l * 1.03, l * 1.0, l * 0.94]), 0, 200))
    return out

STONE = ("SS2-65", "DT3-06B", "DT2-24", "ROD2-13", "ROD2-31B")
def stone_fn(c):
    l = lum(c); l = float(np.interp(l, [0, 80, 255], [95, 140, 205]))
    return np.array([l * 1.03, l, l * 0.93])

def entries(level_path):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    """[(page, k, x, y, w, h, idx|None, clut bytes, name, kind)] on top of the level at level_path."""
    import polish_laday as L
    from levfile import Lev
    tx = L.textures(Lev.parse(open(level_path, "rb").read()))[1]
    out = []
    for name, pg, k, x, y, w, h, oclut, idx in tx:
        clut = oclut
        n = name.upper(); clut = wall_lift(list(clut), idx, n, w)
        lifted = clut != list(oclut)
        if n in ("DT2-12", "SM15B"): out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *clut_map(clut, base_fn)), name, "c501")); continue
        if n in LAXDAY:
            import la_day_repaint as R
            out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *[int(c) for c in R.day_clut(clut, name, idx)]), name, "c501")); continue
        if n.rstrip("0123456789") in ROAD or n in ROAD:
            out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *clut_map(clut, road_fn)), name, "c501")); continue
        if n in STONE:
            out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *clut_map(clut, stone_fn)), name, "c501")); continue
        if n == "GRASS02": out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *clut_map(clut, grass_fn)), name, "c501")); continue
        if n in PROP: out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *clut_map(clut, prop_fn)), name, "c501")); continue
        if n in SIGN: out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *clut_map(clut, sign_fn)), name, "c501")); continue
        if lifted and n not in PROP + SIGN + SMOOTH + UNSIGN + ("DT2-12", "SM15B", "GRASS02", "DT45"):
            out.append((pg, k, x, y, w, h, None, struct.pack("<16H", *clut), name, "c501")); continue
        if n == "DT45":
            opaque = np.ones((h, w), bool); qi, cb = quantize(curtain(w, h), opaque)
            out.append((pg, k, x, y, w, h, qi, cb, name, "c501")); continue
        if n in UNSIGN or n in SMOOTH:
            pal = np.array([rgb(c) for c in clut], float); a = pal[idx]; opaque = np.array([c != 0 for c in clut])[idx]
            a = unsign(a, opaque) * 0.8 if n in UNSIGN else smooth(a, opaque, glass=n not in ("SS2-03", "SS38"), gauss=n in ("SS2-11C", "SS2-30", "SS2-15"))
            if n == "SS2-11C": a = flatten(a)
            if n == "DT53": a = calm_glass(a)
            qi, cb = quantize(a, opaque)
            out.append((pg, k, x, y, w, h, qi, cb, name, "c501"))
    return out
