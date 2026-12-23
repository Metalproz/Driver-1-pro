"""Rio sources + painting helpers (player's Driver 2 disc only)."""
import sys, math, struct
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import kit
from kit import Layer, compose, CW, CH
import inputs, psxiso, strvid
_d = None
def disc():
    global _d
    if _d is None: _d = psxiso.Disc(inputs.disc_path("d2_disc2"))
    return _d
def video(n, path="DRIVER2/FMV/2/RENDER27.STR"): return strvid.frame(disc(), path, n)
def grey(a): return a @ np.array([.3, .59, .11])
def car(k, sig=.75):
    """Driver 2's own Rio car picture k (car select, 256 x 219, 4 bit, dithered) -> grey, dither removed"""
    a = np.frombuffer(disc().get("DRIVER2/DATA/CARS/RCARS.RAW")[k * 32768:(k + 1) * 32768], np.uint8).reshape(256, 128)[:219]
    c = np.frombuffer(disc().get("DRIVER2/DATA/CARS/CARBACK.RAW")[11 * 32768:11 * 32768 + 32], "<u2").astype(float).astype(int)
    pal = .3 * ((c & 31) << 3) + .59 * (((c >> 5) & 31) << 3) + .11 * (((c >> 10) & 31) << 3)
    q = np.empty((219, 256), int); q[:, 0::2], q[:, 1::2] = a & 15, a >> 4
    g = pal[q]; s = nd.gaussian_filter(g, sig); m = nd.median_filter(s, 3); return m + .9 * (m - nd.gaussian_filter(m, 1.6))
def sky(): 
    import polish_sky; polish_sky.RAW = str(inputs.path("d2_SKY3.RAW")); return grey(np.asarray(polish_sky._panorama(0).convert("RGB"), float))
def poly(pts, shape, S=4):
    im = Image.new("L", (shape[1] * S, shape[0] * S), 0); ImageDraw.Draw(im).polygon([(x * S, y * S) for x, y in pts], fill=255)
    return np.asarray(im.resize((shape[1], shape[0]), Image.BOX), float) / 255
def curve(pts, n=12):
    """closed Catmull-Rom through pts"""
    P = np.array(pts, float); o = []
    for i in range(len(P)):
        a, b, c, d = P[i - 1], P[i], P[(i + 1) % len(P)], P[(i + 2) % len(P)]
        for t in np.linspace(0, 1, n, endpoint=False): o.append(tuple(.5 * (2*b + (c-a)*t + (2*a-5*b+4*c-d)*t*t + (3*b-a-3*c+d)*t**3)))
    return o
def put(a, src, dst, scale, rot=0., sy=None, flip=False, fill=0.):
    """place grey a on the canvas: point src lands on dst, scale (x, y), rot in degrees (counter clockwise)"""
    sx = scale; sy = sy or scale; t = math.radians(rot); c, s = math.cos(t), math.sin(t); f = -1 if flip else 1
    # canvas -> source
    M = np.array([[c / sx * f, -s / sx * f], [s / sy, c / sy]]); d = np.array(dst, float); o = np.array(src, float) - M @ d
    im = Image.fromarray(np.asarray(a, np.float32))
    pad = 1; b = np.pad(np.asarray(a, np.float32), pad, constant_values=fill) if fill is not None else np.pad(np.asarray(a, np.float32), pad, mode="edge")
    return np.asarray(Image.fromarray(b).transform((CW, CH), Image.AFFINE, (M[0, 0], M[0, 1], o[0] + pad, M[1, 0], M[1, 1], o[1] + pad), Image.BICUBIC, fillcolor=fill or 0))
def tone(g, lo, hi, gam=1.): return 255 * np.clip((g - lo) / (hi - lo), 0, 1) ** gam
def hard(a, lo=.35, hi=.65): return np.clip((a - lo) / (hi - lo), 0, 1)
def usm(g, s, k): return g + k * (g - nd.gaussian_filter(g, s))
def statue_mask(rgb):
    k = nd.gaussian_filter(rgb[..., 0] - rgb[..., 2], .8); m = np.clip((k + 6) / 16, 0, 1)
    b = m > .5; lab, n = nd.label(b); b = lab == 1 + int(np.argmax(nd.sum(b, lab, range(1, n + 1)))); b = nd.binary_fill_holes(b)
    return m * nd.binary_dilation(b, iterations=2) * 1. + 0 * m if 0 else np.maximum(m * nd.binary_dilation(b, iterations=1), nd.binary_erosion(b, iterations=2))
Y, X = np.mgrid[0:CH, 0:CW].astype(np.float32)
CAR0 = [(26,58),(36,42),(60,39),(118,41),(136,62),(160,62),(190,67),(218,77),(238,92),(243,104),(243,120),(240,131),(230,143),(214,154),(197,163),(180,171),(152,176),(121,172),(120,183),(104,190),(90,188),(84,176),(82,160),(81,137),(68,138),(42,115),(36,113),(22,118),(14,106),(16,92),(20,78)]
CAR1 = [(34,66),(44,63),(68,64),(80,64),(132,67),(148,84),(170,88),(200,96),(230,110),(243,116),(245,128),(243,143),(228,160),(196,174),(166,187),(138,172),(136,190),(124,197),(104,197),(94,180),(92,157),(84,157),(48,132),(34,130),(22,126),(16,112),(18,98),(24,88)]
