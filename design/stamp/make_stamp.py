"""Design C287: original PRO rubber-stamp candidates over the real main-menu screenshot (menu_title_src.png, 320x470 raw; a menu
pixel is 1.96x wider than tall on a 4:3 screen). Letters are own polygons (no font, no logo copied). Output: design/out/stamp/."""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
SS = 6
AR = 1.96


def glyph(ch, w=62, style="block"):
    S = SS
    im = Image.new("L", (int(130 * S), int(100 * S)), 0)
    d = ImageDraw.Draw(im)
    f = lambda v: v * S
    st = 24
    if ch in "PR":
        d.rounded_rectangle((0, 0, f(w), f(66)), f(18 if style != "stencil" else 4), fill=255)
        d.rectangle((0, f(40), f(st + 4), f(100)), fill=255)
        d.rounded_rectangle((f(st), f(st * 0.9), f(w - st), f(66 - st * 0.9)), f(6), fill=0)
        if ch == "R":
            d.polygon([(f(st + 4), f(58)), (f(st + 30), f(58)), (f(w + 4), f(100)), (f(w - 26), f(100))], fill=255)
    if ch == "O":
        d.rounded_rectangle((0, 0, f(w + 6), f(100)), f(24 if style != "stencil" else 6), fill=255)
        d.rounded_rectangle((f(st), f(st), f(w + 6 - st), f(100 - st)), f(8), fill=0)
    if style == "stencil":
        if ch in "PR":
            d.rectangle((f(st), f(14), f(st + 7), f(22)), fill=0)
            d.rectangle((f(st + 2), f(38), f(w), f(44)), fill=0)
        if ch == "O":
            d.rectangle((0, f(46), f(st), f(54)), fill=0)
            d.rectangle((f(w + 6 - st), f(46), f(w + 6), f(54)), fill=0)
    return im


def word(text="PRO", style="block", k=0.22, gap=12):
    ims = [glyph(c, style=style) for c in text]
    W = (int(115 * SS) + gap * SS) * len(text)
    out = Image.new("L", (W + int(60 * SS), 100 * SS), 0)
    x = 0
    for g in ims:
        out.paste(g, (x, 0), g)
        x += int(115 * SS) + gap * SS
    a = out.transform(out.size, Image.AFFINE, (1, k, -k * 100 * SS, 0, 1, 0), Image.BICUBIC)
    return a.crop(a.getbbox())


def noise(shape, scale, seed):
    r = np.random.default_rng(seed)
    n = r.random((shape[0] // scale + 2, shape[1] // scale + 2)).astype(np.float32)
    im = Image.fromarray((n * 255).astype(np.uint8)).resize((shape[1], shape[0]), Image.BICUBIC)
    return np.asarray(im, np.float32) / 255


def stamp(variant):
    if variant == "A":     # evidence stamp: heavy italic PRO in a double-line rounded frame
        w = word("PRO", "block", 0.2)
        pad = 22 * SS
        mw, mh = w.width + 2 * pad, w.height + 2 * pad
        m = Image.new("L", (mw + 8 * SS, mh + 8 * SS), 0)
        d = ImageDraw.Draw(m)
        o = 4 * SS
        d.rounded_rectangle((o, o, o + mw, o + mh), 14 * SS, outline=255, width=6 * SS)
        d.rounded_rectangle((o + 11 * SS, o + 11 * SS, o + mw - 11 * SS, o + mh - 11 * SS), 8 * SS, outline=255, width=2 * SS)
        m.paste(w, (o + pad, o + pad), w)
    elif variant == "B":   # 70s cop-film title slab: slanted bars above and below, wide italic block letters
        w = word("PRO", "block", 0.3, gap=20)
        pad = 16 * SS
        mw, mh = w.width + 2 * pad, w.height + 70 * SS
        m = Image.new("L", (mw, mh), 0)
        d = ImageDraw.Draw(m)
        d.polygon([(10 * SS, 6 * SS), (mw, 6 * SS), (mw - 10 * SS, 20 * SS), (0, 20 * SS)], fill=255)
        d.polygon([(0, mh - 20 * SS), (mw - 10 * SS, mh - 20 * SS), (mw, mh - 6 * SS), (10 * SS, mh - 6 * SS)], fill=255)
        m.paste(w, (pad, 35 * SS), w)
    else:                  # C: oval evidence seal, stencil letters, double ring
        w = word("PRO", "stencil", 0.12, gap=10)
        R = int(w.width * 0.58)
        m = Image.new("L", (2 * R + 20 * SS, int((2 * R + 20 * SS) * 0.78)), 0)
        d = ImageDraw.Draw(m)
        cx, cy = m.width // 2, m.height // 2
        d.ellipse((4 * SS, 4 * SS, m.width - 4 * SS, m.height - 4 * SS), outline=255, width=7 * SS)
        d.ellipse((18 * SS, 18 * SS, m.width - 18 * SS, m.height - 18 * SS), outline=255, width=2 * SS)
        s = 1.0
        w2 = w.resize((int(w.width * s), int(w.height * s)), Image.LANCZOS)
        m.paste(w2, (cx - w2.width // 2, cy - w2.height // 2), w2)
    return m


def inkify(m, seed):
    h, w = m.height, m.width
    b = np.asarray(m.filter(ImageFilter.GaussianBlur(1.0 * SS)), np.float32) / 255
    n1 = noise((h, w), 3 * SS, seed)
    n2 = noise((h, w), 9 * SS, seed + 1)
    ink = ((b + (n1 - 0.5) * 0.55) > 0.5).astype(np.float32)
    press = 0.78 + 0.35 * n2 + 0.1 * (n1 - .5)
    speck = (noise((h, w), 2 * SS, seed + 5) > 0.83) & (noise((h, w), 12 * SS, seed + 6) > 0.5)
    ink[speck] = 0
    ink *= (press > 0.62)
    return np.clip(press, 0, 1.2) * ink


def make(variant, tilt, seed, target_w=200):
    dens = inkify(stamp(variant), seed)
    cov = Image.fromarray((np.clip(dens, 0, 1) * 255).astype(np.uint8)).rotate(tilt, Image.BICUBIC, expand=True)
    s = target_w / cov.width
    sq = cov.resize((target_w, round(cov.height * s)), Image.LANCZOS)
    raw = sq.resize((round(sq.width / AR), sq.height), Image.LANCZOS)
    return np.asarray(raw, np.float32) / 255


def reds():
    return np.array([(150, 24, 24), (186, 34, 30), (214, 52, 40)], np.uint8)


def quantise(cov):
    out = np.zeros(cov.shape, np.uint8)
    out[cov > 0.30] = 1
    out[cov > 0.60] = 2
    out[cov > 0.88] = 3
    return out


def composite(bg, idx, pos):
    a = np.asarray(bg, np.float32).copy()
    pal = reds().astype(np.float32)
    h, w = idx.shape
    x0, y0 = pos
    reg = a[y0:y0 + h, x0:x0 + w]
    m = idx > 0
    col = pal[np.clip(idx - 1, 0, 2)]
    reg[m] = (0.82 * col + 0.18 * reg * (col / 255))[m]
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


if __name__ == "__main__":
    bg = Image.open("menu_title_src.png").convert("RGB")
    cands = [("A", -7, 11, (216, 292)), ("B", 5, 23, (214, 300)), ("C", -9, 31, (216, 280))]
    sheet = Image.new("RGB", (3 * 650 + 10, 470 + 40), (30, 30, 34))
    for k, (v, tilt, seed, pos) in enumerate(cands):
        idx = quantise(make(v, tilt, seed))
        h, w = idx.shape
        pos = (min(pos[0], 320 - w - 4), pos[1])
        comp = composite(bg, idx, pos)
        comp.save("../out/stamp/C287_stamp_%s_raw320x470.png" % v)
        wide = comp.resize((640, 470), Image.NEAREST)
        wide.save("../out/stamp/C287_stamp_%s_as_4x3.png" % v)
        sheet.paste(wide, (10 + k * 650, 20))
        pw = (w + 3) // 4 * 4
        tex = np.zeros((h, pw), np.uint8)
        tex[:, :w] = idx
        p = Image.fromarray(tex, "P")
        p.putpalette([0, 0, 0] + list(reds().flatten()) + [0] * 36)
        p.save("../out/stamp/C287_stamp_%s_texture_4bit.png" % v, transparency=0)
        print("cand %s: %dx%d texels = %d B at 4-bit (+32 B CLUT), at x,y %s" % (v, pw, h, pw * h // 2, pos))
    sheet.save("../out/stamp/C287_stamp_candidates_sheet.png")
