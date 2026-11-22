"""Design (C174, Q80 = A): a Los Angeles RAIN sky in Driver 1's SKY.BIN format. Recipe only, nothing stored (Option A):
clouds = Driver 1's San Francisco rain sky 12 (soft overcast, no skyline), rolled 96 px and graded neutral grey like NY / Miami rain;
skyline = LA's OWN skyline taken from the night sky 2 (column-wise silhouette mask), relit for daytime rain: windows off, cool
grey-brown facades, farther / lower rows hazed towards the cloud base. Appended as a NEW last sky (D1 sky 3 untouched).
    python la_rain_sky.py preview OUT.png   panorama 100 % and 47 % next to NY rain (9) and LA night (2)
    (library) la_rain_bmps() -> 12 4-bit BMPs
Enabled in the package by CHI_POLISH_SKY_LARAIN=1 (polish_sky.sky3_la_rain)."""
import sys, os, io
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "chicago"))
import numpy as np
from PIL import Image, ImageFilter
import inputs, polish_sky as P
CLOUD_SKY = 12; SKYLINE_SKY = 2; ROLL = 96
HAZE = np.array([150, 150, 148], float)       # cloud-base haze (NY rain bottom ~ 140-160 grey)

def _img(n):
    sk = P.read_skybin(open(inputs.path("d1_SKY.BIN"), "rb").read())
    im = Image.new("RGB", (256, 126))
    for i, b in enumerate(sk[n]):
        im.paste(Image.open(io.BytesIO(b)).convert("RGB"), ((i % 4) * 64, (i // 4) * 42))
    return im
def _smooth(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)

def _skyline_mask(night):
    """per column: the first row (>= 80) where the building starts; everything below is building. Buildings are dark / warm
    (b - r small or lum low), the night clouds are blue-teal."""
    a = night.astype(float); lum = a.mean(2); br = a[:, :, 2] - a[:, :, 0]
    cand = ((br < -2) | ((lum < 26) & (br < 6))) & (np.arange(126)[:, None] >= 82)   # not blue-tinted = facade / window; blue = cloud
    cand = np.asarray(Image.fromarray((cand * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(3))) > 127
    h, w = cand.shape
    top = np.full(w, 126)
    for x in range(w):
        for y in range(82, 126 - 8):
            if cand[y:y + 8, x].all():          # 6 solid rows = a building, not a speck
                top[x] = y; break
    top = np.minimum(top, 118)
    # smooth tiny spikes: a building edge needs >= 2 columns
    t2 = top.copy()
    for x in range(w):
        t2[x] = max(top[x], min(top[(x - 1) % w], top[(x + 1) % w]))
    mask = np.arange(126)[:, None] >= t2[None, :]
    return mask, t2

def la_rain_image():
    cl = np.roll(np.asarray(_img(CLOUD_SKY), float), ROLL, axis=1)
    cl = np.asarray(Image.fromarray(cl.astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7)), float)   # calmer gradient
    night = np.asarray(_img(SKYLINE_SKY))
    h, w, _ = cl.shape
    v = np.arange(h)[:, None, None]
    lum = cl.mean(2, keepdims=True)
    sky = lum * 0.82 + cl * 0.18
    sky = sky * np.array([0.97, 1.0, 1.04]) * 0.97
    hz = 0.5 * _smooth(78, 110, v)
    sky = sky * (1 - hz) + HAZE * hz
    mask, top = _skyline_mask(night)
    # clean silhouette: median of the roof profile (no single-column spikes), then rebuild the hard mask
    from numpy.lib.stride_tricks import sliding_window_view as swv
    tp = np.pad(top, 2, mode="wrap"); top = np.median(swv(tp, 5), axis=1).astype(int)
    mask = np.arange(126)[:, None] >= top[None, :]
    # facade detail from the night image: keep its structure (window grid, edges), unlit: windows become slightly lighter / darker
    # panes, no glow. detail = night luminance, denoised, normalised per image
    n = np.asarray(Image.fromarray(night).filter(ImageFilter.GaussianBlur(0.5)), float)
    nl = n.mean(2)
    win = np.clip((nl - 40) / 90.0, 0, 1)                         # lit windows / bright facade parts 0..1
    dark = np.clip(nl / 40.0, 0, 1) ** 0.5                               # deep shadow structure
    yy = np.arange(126)[:, None] - top[None, :]
    xx = np.arange(256)[None, :]
    vshade = 1.0 - 0.25 * _smooth(0, 40, yy)                      # facades darken downwards (wet, in the cloud shadow)
    edge = 1.0 + 0.10 * np.sin(xx * 0.9)                          # none: kept out; replaced by column-edge light below
    # slight light on the left edge of every tower (roof profile steps up)
    step = (np.roll(top, 1) - top) > 1
    edge = 1.0 + 0.0 * edge
    edge = np.where(step[None, :] & (yy < 60), 1.18, 1.0)
    base = np.array([74, 74, 80], float)
    gain = 0.50 + 0.45 * dark                    # shaded facade
    gain = gain + 1.1 * win                                      # unlit window panes read as lighter glass
    fac = base[None, None, :] * (gain * vshade * edge)[:, :, None]
    fac = fac * np.array([1.02, 1.0, 0.97])                        # a touch warm: LA stucco
    # roofs fade slightly into the cloud base
    hazeA = 0.22 * (1 - _smooth(0, 10, yy))
    fac = fac * (1 - hazeA[:, :, None]) + HAZE * hazeA[:, :, None]
    m = mask[:, :, None].astype(float)
    out = sky * (1 - m) + fac * m
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))

def la_rain_pieces():
    im = la_rain_image()
    return [im.crop(((i % 4) * 64, (i // 4) * 42, (i % 4) * 64 + 64, (i // 4) * 42 + 42)) for i in range(12)]
def _quant_pieces():
    """16 colours per piece chosen from the piece plus a 10 px border of its neighbours (wrapping in x), so the palettes of
    adjacent pieces agree across seams; light Floyd-Steinberg dither."""
    im = la_rain_image(); B = 10
    wide = Image.new("RGB", (256 + 2 * B, 126))
    wide.paste(im, (B, 0)); wide.paste(im.crop((256 - B, 0, 256, 126)), (0, 0)); wide.paste(im.crop((0, 0, B, 126)), (256 + B, 0))
    out = []
    for i in range(12):
        x0, y0 = (i % 4) * 64, (i // 4) * 42
        ext = wide.crop((x0, max(0, y0 - B), x0 + 64 + 2 * B, min(126, y0 + 42 + B)))
        pq = ext.quantize(colors=16, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        out.append(im.crop((x0, y0, x0 + 64, y0 + 42)).quantize(palette=pq, dither=Image.Dither.FLOYDSTEINBERG).convert("RGB"))
    return out
def la_rain_bmps():
    return [P._bmp4(p) for p in _quant_pieces()]
def _quantised():
    im = Image.new("RGB", (256, 126))
    for i, b in enumerate(la_rain_bmps()):
        im.paste(Image.open(io.BytesIO(b)).convert("RGB"), ((i % 4) * 64, (i // 4) * 42))
    return im
def preview(out):
    from PIL import ImageDraw
    new = _quantised()
    def dim(im): return Image.fromarray((np.asarray(im, float) * 0.47).astype(np.uint8))
    rows = [("LA rain (new, 4-bit) 100%", new), ("LA rain 47% (as drawn in game)", dim(new)),
            ("NY rain (9) 100%", _img(9)), ("NY rain (9) 47%", dim(_img(9))), ("LA night (2)", _img(2)), ("SF rain (12) cloud source", _img(12))]
    S = 2
    sh = Image.new("RGB", (256 * S * 2 + 30, (126 * S + 16) * 3 + 8), (30, 30, 30)); d = ImageDraw.Draw(sh)
    for i, (t, im) in enumerate(rows):
        ox, oy = 10 + (i % 2) * (256 * S + 10), 4 + (i // 2) * (126 * S + 16)
        d.text((ox, oy), t, fill=(255, 255, 0)); sh.paste(im.resize((256 * S, 126 * S), Image.NEAREST), (ox, oy + 12))
    sh.save(out)
if __name__ == "__main__":
    c = sys.argv[1] if len(sys.argv) > 1 else "preview"
    if c == "preview":
        preview(sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "previews", "out", "sky_la_rain.png"))
