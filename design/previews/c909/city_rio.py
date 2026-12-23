"""C909 Rio de Janeiro, winner "ARMS": the statue of Driver 2's own Rio film, Sugarloaf, city, white Rio car. Deterministic.
Inputs: Driver 2 disc 2 only (RENDER27.STR frames, RCARS / CARBACK.RAW, SKY3.RAW). python city_rio.py [OUT_DIR]"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from riolib import *
B4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 15. - .5
def dith(g, amp): return g + amp * np.tile(B4, (57, 32)).repeat(4, 0).repeat(8, 1)
def ramp(a, b): return np.clip((Y - a) / (b - a), 0, 1)
def rock(pts, srcx, dst, sx=3.2, sy=5.6, light=.45, lo=45, hi=175):
    """a mountain cut out by hand, filled with the rock of Driver 2's Rio panorama, lit from the left"""
    m = poly(curve(pts), (CH, CW), 1); r = tone(usm(put(sky(), (srcx, 140), dst, sx, 0, sy=sy, fill=None), 7, 1.6), lo, hi)
    x0, x1 = min(p[0] for p in pts), max(p[0] for p in pts)
    return Layer(np.clip(r * np.clip(1.25 - (X - x0) / (x1 - x0) * 1.3, .12, 1.2) * light * 2, 8, 255), m)
def statue(n, dst, sc, rot):
    v = video(n); g = grey(v); m = statue_mask(v); ys, xs = np.nonzero(m > .5); y0 = ys.min(); cx = int(xs[ys < y0 + 25].mean()); src = (cx, y0)
    g = nd.gaussian_filter(g * m, .5) / np.maximum(nd.gaussian_filter(m, .5), .05)            # no sky light in the cut edge
    g = np.vstack([g, np.repeat(g[-3:-2], 40, 0)]); m = np.vstack([m, np.repeat(m[-3:-2], 40, 0)])
    yy, xx = np.mgrid[0:g.shape[0], 0:g.shape[1]]
    hd = np.clip((y0 + 53 + np.clip(xx - cx - 8, 0, 99) * .25 - yy) / 3, 0, 1) * np.clip((34 - abs(xx - cx - 2)) / 4, 0, 1)
    g = g * (1 - .42 * hd * np.clip((y0 + 13 - .12 * (xx - cx) - yy) / 4, 0, 1) * (.8 + .4 * np.sin(xx * 1.9 + yy * .5)))   # the sunlit crown gets hair again
    band = np.clip(1 - abs(yy - (y0 + 9)) / 5, 0, 1) * hd; g = g + band * np.clip(125 - g, 0, 70) * .9                      # fringe shadow opened: hair, not a band
    G = put(g, src, dst, sc, rot); h = put(hd, src, dst, sc, rot)                              # head and robe get their own exposure
    return tone(usm(usm(G, 10, .9), 3, .5), 60, 200, 1.1) * (1 - h) + tone(usm(usm(G, 9, .35), 3, .7), 42, 165) * h, hard(put(m, src, dst, sc, rot), .5, .75)
def carlayer(k, pts, dst, sc, rot=0):
    c = car(k); p = dict(src=(130, 110), dst=dst, scale=sc, rot=rot); return Layer(tone(put(c, **p), 20, 200), hard(put(poly(pts, c.shape), **p)), True)
def picture(hx=324, hy=60, sc=4.0, rot=7, carat=(652, 692), carsc=2.35):
    hz = ramp(330, 570)
    s = nd.gaussian_filter(put(sky(), (170, 20), (500, 200), 3.4, fill=None), 1); s = np.clip(tone(s, 120, 240) * .5 + 36, 25, 150) * (1 - hz) + 255 * hz
    L = [Layer(dith(s, 20)),
         rock([(560, 640), (610, 560), (655, 520), (690, 448), (735, 402), (785, 395), (825, 435), (855, 515), (910, 565), (1010, 592), (1010, 700), (560, 700)], 190, (740, 520)),
         rock([(-20, 480), (60, 462), (120, 470), (190, 500), (260, 560), (300, 700), (260, 800), (-20, 800)], 110, (120, 575), light=.34)]
    city = tone(put(usm(grey(video(1)), 1.6, 1.4), (110, 66), (740, 642), 4.6, 0, fill=None), 95, 215, 1.3)
    L += [Layer(city, hard(Y - (578 + 10 * np.sin(X / 50)), 0, 3) * (X > 420)), Layer(X * 0 + 16, (Y > 706 - .05 * X + 8 * np.sin(X / 37)) * 1.)]
    S, M = statue(806, (hx, hy), sc, rot)
    sh = hard(nd.gaussian_filter(poly([(395, 900), (395, 640), (430, 560), (520, 520), (700, 520), (700, 900)], (CH, CW), 1), 14), 0, 1)
    S = S * (1 - .75 * sh)                                                                     # the car's shade on the robe
    L += [Layer(S, M), Layer(S, M * ((Y < 300) | (X > 820)), True), carlayer(0, CAR0, carat, carsc)]
    return compose(L, "grey", window=(32, 196, 945, 768))
if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "out"
    kit.save(*picture(), out, "RIO")
