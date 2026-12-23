"""C909 Las Vegas city picture in Driver 1's style (Design worker, 23.12.2026). Deterministic.

    python city_vegas.py [OUT_DIR]           -> VEGAS.4bit / .clut / .png

Sources (player's Driver 2 disc only): CARS/VCARS.RAW (front-end car photographs, 4-bit through CARBACK.RAW's CLUT 0),
RENDER16.STR (Driver 2's Las Vegas film: cracked desert floor, clouds; strvid.py = the film reader), VEGAS.LEV (landmark models, rendered here by a small textured z-buffer renderer). The 'Fabulous Las Vegas' sign
follows the one in Driver 2's own film / LOADVEGA.TIM / CITY.RAW art, redrawn as clean shapes (drawn data below).
"""
import math, struct, sys, types
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
import kit, pix, strvid, inputs, psxiso, models, d2cells, texpages
from levfile import Lev
from kit import Layer, CW, CH

# ------------------------------------------------------------------ small textured renderer for Driver 2 level models
def decode_p(b, m):
    out = []; p = m.poly_block; n = len(b); b = b + bytes(32)
    for _ in range(m.num_polys):
        t = b[p] & 31; sz = models.POLY_SIZES.get(t)
        if not sz or p >= n: break
        r = b[p:p + sz]; f = None
        if t in (4, 10, 20): f = (3, 8)
        elif t in (5, 7, 11, 21): f = (4, 8)
        elif t == 22: f = (3, 12)
        elif t == 23: f = (4, 12)
        if f and max(r[4:4 + f[0]]) < m.num_vertices:
            out.append((list(r[4:4 + f[0]]), [(r[f[1] + 2 * k], r[f[1] + 1 + 2 * k]) for k in range(f[0])], r[1], r[2]))
        p += sz
    return out
class City:
    def __init__(s, name):
        p = inputs.path(name); L = Lev.parse(open(p, "rb").read())
        mem, _ = models.inmem_models(L); s.m = {**models.area_models(L), **mem}
        s.ob = list(d2cells.extract(p)[2].values()); s.xz = np.array([(o.x, o.z) for o in s.ob])
        s.pg, s.dc = {}, {}
        for k, P in texpages.read_pages(L)[1].items():
            a = np.frombuffer(bytes(P.texels), np.uint8).reshape(256, 128); q = np.zeros((256, 256), np.uint8)
            q[:, ::2] = a & 15; q[:, 1::2] = a >> 4; C = []
            for c in P.cluts:
                v = np.frombuffer(c, "<u2").astype(int)
                C.append(np.stack([((v & 31) * .3 + ((v >> 5) & 31) * .59 + ((v >> 10) & 31) * .11) * 8.2, (v != 0) * 255.], 1))
            s.pg[k] = (q, C)
    def geo(s, i):
        if i not in s.dc:
            m = s.m.get(i); s.dc[i] = None
            if m is not None and m.num_vertices:
                j = m.instance_number; src = s.m[j].data if j > 0 and j != i and j in s.m else m.data
                s.dc[i] = (np.array([struct.unpack_from("<3h", src, m.vertices + 8 * k) for k in range(m.num_vertices)], float), decode_p(m.data, m))
        return s.dc[i]
    def near(s, x, z, r, skip=()):
        return [s.ob[i] for i in np.where(np.hypot(s.xz[:, 0] - x, s.xz[:, 1] - z) < r)[0] if s.ob[i].model not in skip]
def render(C, eye, at, fov, W, H, objs, roll=0., cx=.5, cy=.5, light=None, near=60.):
    """-> grey, z, index of the object per pixel (-1 = sky). light(normal, model) -> factor"""
    eye = np.array(eye, float); f = np.array(at, float) - eye; f /= np.linalg.norm(f)
    r = np.cross(f, [0, -1., 0]); r /= np.linalg.norm(r); u = np.cross(r, f); c, s = math.cos(roll), math.sin(roll); r, u = c * r + s * u, c * u - s * r
    F = W / 2 / math.tan(math.radians(fov) / 2); col = np.zeros((H, W), np.float32); Z = np.full((H, W), np.inf); ID = np.full((H, W), -1, np.int32)
    for n, o in enumerate(objs):
        g = C.geo(o.model)
        if g is None: continue
        V, P = g; a = o.yang / 32 * math.pi; c, s = math.cos(a), math.sin(a)
        X = np.stack([V[:, 0] * c + V[:, 2] * s + o.x, V[:, 1] - o.y, -V[:, 0] * s + V[:, 2] * c + o.z], 1) - eye
        e = np.stack([X @ r, X @ u, X @ f], 1)
        if e[:, 2].max() < near: continue
        for vi, uv, pg, ci in P:
            A = np.concatenate([e[vi], np.array(uv, float)], 1)
            if (A[:, 2] < near).all() or pg not in C.pg or ci >= len(C.pg[pg][1]): continue
            if (A[:, 2] < near).any():
                out = []
                for i in range(len(A)):
                    p, q = A[i], A[(i + 1) % len(A)]
                    if p[2] >= near: out.append(p)
                    if (p[2] >= near) != (q[2] >= near): out.append(p + (near - p[2]) / (q[2] - p[2]) * (q - p))
                A = np.array(out)
                if len(A) < 3: continue
            sx = W * cx + F * A[:, 0] / A[:, 2]; sy = H * cy - F * A[:, 1] / A[:, 2]
            if sx.max() < 0 or sy.max() < 0 or sx.min() > W or sy.min() > H: continue
            tex, pal = C.pg[pg][0], C.pg[pg][1][ci]; L = 1.
            if light is not None:
                nm = np.cross(X[vi[1]] - X[vi[0]], X[vi[2]] - X[vi[0]]); nn = np.linalg.norm(nm); nm = nm / nn if nn else nm
                if nm @ X[vi[0]] > 0: nm = -nm
                L = light(nm, o.model)
            for k in range(1, len(A) - 1):
                t = [0, k, k + 1]; x, y, iz = sx[t], sy[t], 1 / A[t, 2]
                x0, x1, y0, y1 = max(0, int(x.min())), min(W - 1, int(x.max()) + 1), max(0, int(y.min())), min(H - 1, int(y.max()) + 1)
                den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
                if x0 > x1 or y0 > y1 or abs(den) < 1e-9: continue
                yy, xx = np.mgrid[y0:y1 + 1, x0:x1 + 1] + .5
                w0 = ((y[1] - y[2]) * (xx - x[2]) + (x[2] - x[1]) * (yy - y[2])) / den; w1 = ((y[2] - y[0]) * (xx - x[2]) + (x[0] - x[2]) * (yy - y[2])) / den; w2 = 1 - w0 - w1
                w = w0 * iz[0] + w1 * iz[1] + w2 * iz[2]; z = 1 / np.where(w > 0, w, 1e-12); sl = (slice(y0, y1 + 1), slice(x0, x1 + 1))
                m = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6) & (z < Z[sl])
                if not m.any(): continue
                q = A[t, 3:] * iz[:, None]
                tx = pal[tex[np.clip((w0 * q[0, 1] + w1 * q[1, 1] + w2 * q[2, 1]) * z, 0, 255).astype(int), np.clip((w0 * q[0, 0] + w1 * q[1, 0] + w2 * q[2, 0]) * z, 0, 255).astype(int)]]
                m &= tx[..., 1] > 0
                col[sl][m] = tx[..., 0][m] * L; Z[sl][m] = z[m]; ID[sl][m] = n
    return col, Z, ID

# ------------------------------------------------------------------ helpers
def d2(path):
    for k in ("d2_disc2", "d2_disc1"):
        dp = inputs.disc_path(k, required=False)
        if dp:
            with psxiso.Disc(dp) as d:
                if d.exists("DRIVER2/" + path): return d.get("DRIVER2/" + path)
    raise inputs.InputError(path + " not on a registered Driver 2 disc")
def curve(a, pts):
    x, y = zip(*pts); return np.interp(a, x, y).astype(np.float32)
def poly(pts, S=2, size=(CW, CH)):
    im = Image.new("L", (size[0] * S, size[1] * S), 0); ImageDraw.Draw(im).polygon([(x * S, y * S) for x, y in pts], fill=255)
    return pix.area(np.asarray(im, np.float32) / 255, *size)
def spline(P, n=14, closed=False):
    P = np.array(P, float); Q = np.vstack([P[-1], P, P[0], P[1]]) if closed else np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]]); out = []
    for i in range(1, len(Q) - 2):
        t = np.linspace(0, 1, n, endpoint=False)[:, None]; a, b, c, d = Q[i - 1:i + 3]
        out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    return np.vstack(out + [Q[-2][None]])
def warp(a, M): return pix.warp(a, M, CW, CH)

# ------------------------------------------------------------------ the sign
STROKES = {   # bold capitals: centre lines in a unit box (clipped to the box), 'S'/'G'/'O'/'C' as splines
    "L": [[(0, -1), (0, 1)], [(0, 1), (2, 1)]], "E": [[(0, -1), (0, 2)], [(0, 0), (2, 0)], [(0, .5), (.88, .5)], [(0, 1), (2, 1)]],
    "A": [[(-.32, 1.5), (.5, -.12), (1.32, 1.5)], [(.2, .68), (.8, .68)]], "V": [[(-.32, -.5), (.5, 1.12), (1.32, -.5)]],
    "S": ["s", (.98, .2), (.72, .0), (.28, .0), (.02, .2), (.16, .42), (.84, .56), (1., .78), (.74, 1), (.28, 1), (.0, .78)],
    "G": ["s", (.98, .24), (.74, .0), (.3, .0), (.0, .3), (.0, .7), (.3, 1), (.76, 1), (1, .82), (1, .56)], "g": [[(.52, .56), (1.5, .56)]],
    "W": [[(-.15, -.5), (.27, 1.15), (.5, .1), (.73, 1.15), (1.15, -.5)]], "O": ["c", (.5, 0), (.92, .12), (1, .5), (.92, .88), (.5, 1), (.08, .88), (0, .5), (.08, .12)],
    "C": ["s", (.98, .25), (.74, 0), (.3, 0), (0, .3), (0, .7), (.3, 1), (.74, 1), (.98, .75)], "M": [[(0, 2), (0, -1)], [(-.02, -.25), (.5, .9), (1.02, -.25)], [(1, 2), (1, -1)]],
    "N": [[(0, 2), (0, -1)], [(-.05, -.12), (1.05, 1.12)], [(1, 2), (1, -1)]], "D": [[(0, 2), (0, -1)], [(0, 0), (.45, 0), (.9, .15), (1, .5), (.9, .85), (.45, 1), (0, 1)]]}
SCRIPT = {    # 'Fabulous': (advance, strokes); x-height 1, y up = negative
    "F": (1.35, [[(1.15, -1.75), (.85, -1.1), (.6, -.35), (.25, 0), (-.1, -.12)], [(.1, -1.45), (.3, -1.8), (.9, -1.85), (1.95, -1.98)], [(.5, -.98), (1.5, -1.04)]]),
    "a": (1.1, [[(.92, -.82), (.6, -1), (.2, -.75), (.06, -.3), (.3, 0), (.65, -.3), (.95, -.95), (.86, -.2), (1.0, 0), (1.22, -.25)]]),
    "b": (1.05, [[(.0, -.3), (.42, -1.2), (.55, -1.8), (.38, -1.95), (.22, -1.4), (.14, -.4), (.36, 0), (.74, -.2), (.82, -.7), (.62, -.88), (1.1, -.82)]]),
    "u": (1.12, [[(.0, -.7), (.16, -.98), (.12, -.3), (.32, 0), (.66, -.25), (.9, -.95), (.82, -.2), (1.0, 0), (1.2, -.25)]]),
    "l": (.62, [[(.0, -.3), (.36, -1.2), (.5, -1.8), (.34, -1.95), (.18, -1.4), (.14, -.3), (.34, 0), (.68, -.3)]]),
    "o": (1.02, [[(.62, -.95), (.2, -.8), (.06, -.3), (.36, 0), (.8, -.35), (.74, -.85), (.5, -.95), (.75, -.72), (1.1, -.8)]]),
    "s": (.9, [[(.0, -.2), (.45, -1.02), (.55, -.7), (.78, -.3), (.5, 0), (.12, -.12)]])}
def strokes_mask(shape, lines, w, clip=None, S=3, cap=False):
    im = Image.new("L", (shape[1] * S, shape[0] * S), 0); d = ImageDraw.Draw(im)
    for l in lines:
        q = [(float(x) * S, float(y) * S) for x, y in l]; d.line(q, fill=255, width=int(round(w * S)), joint="curve")
        if cap or len(l) > 6:                                                            # round joints (PIL's own leave spikes)
            for x, y in (q if len(l) > 6 else (q[0], q[-1])): d.ellipse((x - w * S / 2, y - w * S / 2, x + w * S / 2, y + w * S / 2), fill=255)
    a = pix.area(np.asarray(im, np.float32) / 255, shape[1], shape[0])
    if clip: m = np.zeros(shape, np.float32); m[int(clip[1]):int(clip[3]), int(clip[0]):int(clip[2])] = 1; a = a * m
    return a
def letter(shape, ch, x, y, w, h, t):
    """bold capital in the box x, y, w, h with stroke t"""
    out = np.zeros(shape, np.float32)
    for c in (ch, "g") if ch == "G" else (ch,):
        s = STROKES[c]; f = lambda P: [(x + t / 2 + (w - t) * u, y + t / 2 + (h - t) * v) for u, v in P]
        ls = [spline(f(s[1:]), closed=s[0] == "c")] if isinstance(s[0], str) else [f(l) for l in s]
        out = np.maximum(out, strokes_mask(shape, ls, t, (x, y, x + w, y + h)))
    return out
def sign():
    """-> grey, alpha of the sign, local 1100 x 800; the panel's middle is (550, 440)"""
    H, W = 800, 1100; Y, X = np.mgrid[0:H, 0:W].astype(np.float32)
    top = spline([(62, 392), (150, 318), (330, 268), (550, 252), (770, 268), (950, 318), (1038, 392)])
    bot = spline([(1038, 392), (1066, 462), (1030, 526), (830, 606), (660, 672), (550, 752)])[1:]
    bot2 = [(1100 - x, y) for x, y in bot[::-1]][1:]
    out = [tuple(p) for p in top] + [tuple(p) for p in bot] + bot2
    P = poly(out, 2, (W, H)); D = nd.distance_transform_edt(P > .5).astype(np.float32)
    g = np.full((H, W), 250., np.float32); g -= 75 * np.clip((Y - 540) / 210, 0, 1) + 22 * np.clip(abs(X - 520) / 560 - .55, 0, 1)
    band = (D > 13) & (D < 34); g[band] = 18                                             # white edge, dark band with bulbs, white panel
    a = P.copy()
    n = 0
    path = np.array(out); path = np.vstack([path, path[:1]]); seg = np.hypot(*np.diff(path, axis=0).T); s = np.r_[0, np.cumsum(seg)]; k = int(s[-1] // 47)
    inner = types.SimpleNamespace(x=np.interp(np.arange(k) * s[-1] / k, s, path[:, 0]), y=np.interp(np.arange(k) * s[-1] / k, s, path[:, 1]))
    for x, y in zip(inner.x, inner.y):                                                  # bulbs sit in the middle of the band
        v = np.array([550 - x, 440 - y]); gx, gy = pix.grad(D[max(0, int(y) - 30):int(y) + 30, max(0, int(x) - 30):int(x) + 30])
        l = math.hypot(gx, gy) or 1; cxx, cyy = x + gx / l * 23.5, y + gy / l * 23.5
        g[(X - cxx) ** 2 + (Y - cyy) ** 2 < 8.5 ** 2] = 250
    pole = poly([(184, 100), (216, 100), (222, 320), (178, 320)], 2, (W, H)); g = g * (1 - pole) + 190 * pole; a = np.maximum(a, pole)
    # WELCOME on discs along the top edge
    for i, c in enumerate("WELCOME"):
        x = 550 + (i - 3) * 112; y = 236 + 5.2 * (i - 3) ** 2; r2 = (X - x) ** 2 + (Y - y) ** 2
        g[r2 < 64 ** 2] = 12; a[r2 < 64 ** 2] = 1; g[r2 < 52 ** 2] = 250
        bw = 62 if c in "WM" else 48; m = letter((H, W), c, x - bw / 2, y - 34, bw, 68, 15 if c in "WM" else 17); g = g * (1 - m) + 10 * m
    # LAS VEGAS / Fabulous / NEVADA
    lay = [("L", 68), ("A", 94), ("S", 82), (" ", 30), ("V", 94), ("E", 72), ("G", 87), ("A", 94), ("S", 82)]; gap = 7
    x = 550 - (sum(w for _, w in lay) + gap * 8) / 2; ink = np.zeros((H, W), np.float32)
    for c, w in lay:
        if c != " ": ink = np.maximum(ink, letter((H, W), c, x, 412, w, 126, 28))
        x += w + gap
    sh = np.zeros_like(ink); sh[5:, 6:] = ink[:-5, :-6]; g = g * (1 - .45 * sh) ; g = g * (1 - ink) + 10 * ink
    x, s, ls = 372, 46, []
    for c in "Fabulous":
        adv, st = SCRIPT[c]; ls += [spline([(x + (u - v * .18) * s, 402 + v * s * .98) for u, v in l]) if len(l) > 2 else [(x + (u - v * .18) * s, 402 + v * s * .98) for u, v in l] for l in st]; x += adv * s
    m = strokes_mask((H, W), ls, 10.5, cap=True); g = g * (1 - m) + 14 * m
    x = 550 - (6 * 32 + 5 * 17) / 2
    for c in "NEVADA": m = letter((H, W), c, x, 562, 32, 50, 10.5); g = g * (1 - m) + 12 * m; x += 49
    # the star on the left shoulder: eight points, long ones up / down / left / right
    cx0, cy0 = 200, 112; pts = []
    for i in range(16):
        r = (140 if i % 4 == 0 else 84) if i % 2 == 0 else 46; an = i * math.pi / 8; pts.append((cx0 + r * math.sin(an), cy0 - r * math.cos(an)))
    m = poly(pts, 2, (W, H)); inn = poly([(cx0 + (x - cx0) * .72, cy0 + (y - cy0) * .72) for x, y in pts], 2, (W, H))
    st = 250 - 90 * ((((np.arctan2(X - cx0, cy0 - Y) / (math.pi / 8)) % 2) > 1) & (m > .5))
    g = g * (1 - m) + st * m; a = np.maximum(a, m)
    return g, a
def place(g, a, cx, cy, scale, deg, src=(550, 440), shear=0.):
    """rotate / scale a local picture onto the canvas: src point -> (cx, cy)"""
    t = math.radians(deg); M = np.array([[scale * math.cos(t), scale * (math.sin(t) + shear)], [-scale * math.sin(t), scale * math.cos(t)]])
    M = np.c_[M, np.array([cx, cy]) - M @ np.array(src)]
    k = max(.3, .6 / scale * .8); a2 = pix.blur(a, k); g2 = pix.blur(g * a, k) / np.maximum(a2, 1e-3)
    A = warp(a2, M); G = warp(g2 * a2, M) / np.maximum(A, 1e-3); return np.clip(G, 0, 255), np.clip((A - .25) * 2, 0, 1), M

# ------------------------------------------------------------------ the cars (front-end photographs)
CAR_OUT = {1: [(5, 58), (12, 58), (30, 60), (41, 49), (54, 46), (75, 48), (110, 55), (127, 66), (141, 81), (184, 97), (220, 113), (241, 127), (244, 143), (242, 158), (220, 166), (196, 172), (140, 181), (118, 184), (90, 184), (72, 181), (64, 174), (60, 160), (11, 108), (8, 104)],
           5: [(9, 88), (22, 81), (50, 76), (110, 76), (150, 84), (172, 100), (192, 105), (238, 116), (254, 124), (255, 137), (215, 160), (163, 173), (138, 168), (134, 176), (124, 180), (108, 172), (100, 154), (60, 137), (14, 118), (9, 105)]}
def car(i):
    B, P = d2("DATA/CARS/VCARS.RAW"), np.frombuffer(d2("DATA/CARS/CARBACK.RAW")[0x58000:0x58020], "<u2").astype(int)
    a = np.frombuffer(B[i * 0x8000:(i + 1) * 0x8000], np.uint8).reshape(256, 128); q = np.zeros((256, 256), np.uint8); q[:, ::2] = a & 15; q[:, 1::2] = a >> 4
    v = ((P & 31) * .3 + (P >> 5 & 31) * .59 + (P >> 10 & 31) * .11) * 8.2; g = v[q].astype(np.float32)[:219]
    g = pix.blur(pix.zoom4(g), 3.4)                    # dither out
    g = g + 1.1 * (g - pix.blur(g, 9))
    if i == 1:                                                                                                             # lamps and grille redrawn
        Y, X = np.mgrid[0:876, 0:1024] / 4.
        el = lambda x, y, a, b: ((X - x) / a) ** 2 + ((Y - y) / b) ** 2 < 1
        box = poly([(x * 4, y * 4) for x, y in ((151, 137), (184, 135), (184, 162), (151, 165))], 2, (1024, 876)) > .5; g[box] = 5
        for x, y in ((159, 150.5), (176, 149)): g[el(x, y, 6.6, 9.5)] = 230; g[el(x + 1.2, y + 1.5, 2.6, 4)] = 110
        gr = poly([(x * 4, y * 4) for x, y in ((192, 137), (224, 134), (224, 158), (192, 162))], 2, (1024, 876)) > .5; g[gr] = 4
        t = Y + .09 * (X - 192); g[gr & (((t > 144) & (t < 146.3)) | ((t > 152) & (t < 154.3)))] = 118
    m = poly([(x * 4 + 2, y * 4 + 2) for x, y in CAR_OUT[i]], 2, (1024, 876)); return g, m

# ------------------------------------------------------------------ concepts
def hard(g, lo, hi, gam=1.): return 255 * np.clip((g - lo) / (hi - lo), 0, 1) ** gam
def scene(name, eye, at, fov, objs_at, rad, light=None, skip=(), roll=0., cx=.5, cy=.5, S=1):
    C = CITY.setdefault(name, None) or City(name); CITY[name] = C
    g, z, i = render(C, eye, at, fov, CW * S, CH * S, C.near(*objs_at, rad, skip), roll, cx, cy, light)
    if S > 1: g = pix.area(g, CW, CH); i = i[::S, ::S]; z = z[::S, ::S]
    return g, z, i
CITY = {}
def key(d, amb, k):
    d = np.array(d, float); d /= np.linalg.norm(d); return lambda n, m: amb + k * max(0., float(n @ d))
def car_layer(i, cx, cy, scale, deg, tone):
    g, m = car(i); g = curve(g, tone); g, a, _ = place(g, m, cx, cy, scale, deg, (512, 460)); return Layer(g, a, True)
CAR_TONE = [(0, 0), (40, 6), (80, 40), (125, 150), (165, 232), (200, 255)]
CASTLE = (803, 804, 806, 807, 808, 797)
def castle(ang, dist, h, look, fov, cx, cy, light, only=CASTLE):
    """Las Vegas' castle hotel alone, seen from bearing ang (45 = its front)"""
    t = math.radians(ang); C = CITY.setdefault("day", None) or City("d2_VEGAS.LEV"); CITY["day"] = C
    eye = (-77500 + dist * math.cos(t), -h, 48500 + dist * math.sin(t))
    ob = [o for o in C.near(-77500, 49500, 14000) if o.model in only]
    g, z, i = render(C, eye, (-77500, -look, 48500), fov, CW, CH, ob, 0, cx, cy, light)
    return g, i >= 0
def ground(hor, pts, v=246.):
    """dark plain with a white street"""
    Y = np.mgrid[0:CH, 0:CW][0].astype(np.float32); g = np.where(Y > hor, 14., 0.).astype(np.float32); m = poly(pts); return Layer(g * (1 - m) + v * m, Y > hor)
def posts(M):
    """the two posts under the sign, lit from the left"""
    g = np.zeros((CH, CW), np.float32); a = g.copy()
    for x in (232,):
        p, q = M @ (x, 480, 1), M @ (x + 44, 480, 1); w = 34
        for k, v in ((0, 235), (.42, 120), (.7, 20)): m = poly([(p[0] + w * k, p[1]), (p[0] + w, p[1]), (p[0] + w, 690), (p[0] + w * k, 690)]); g = g * (1 - m) + v * m; a = np.maximum(a, m)
    return Layer(g, a)
def film(n, name="DRIVER2/FMV/1/RENDER16.STR"):
    """frame of Driver 2's Las Vegas film through a red filter (blue sky -> black, clouds and desert -> white)"""
    for k in ("d2_disc2", "d2_disc1"):
        dp = inputs.disc_path(k, required=False)
        if dp:
            with psxiso.Disc(dp) as d:
                if d.exists(name): return (strvid.frame(d, "/" + name, n) @ np.array([1.25, .1, -.35])).astype(np.float32)
    raise inputs.InputError(name + " not on a registered Driver 2 disc")
def film_layer(n, src, dst, tone, yr=(0, CH)):
    """src box of the film frame -> dst box of the canvas"""
    f = film(n); f = pix.blur(f, .5); k = (dst[2] - dst[0]) / (src[2] - src[0]), (dst[3] - dst[1]) / (src[3] - src[1])
    g = pix.scale_shift(f, k[0], k[1], dst[0] - src[0] * k[0], dst[1] - src[1] * k[1], CW, CH)
    Y = np.mgrid[0:CH, 0:CW][0]; return Layer(curve(g, tone), (Y >= yr[0]) & (Y < yr[1]))
def concept_sign():
    sky = Layer(np.full((CH, CW), 8.))
    gr = film_layer(74, (0, 104, 230, 176), (40, 636, 944, 800), [(0, 0), (90, 30), (140, 170), (180, 250)], (636, CH))
    g, m = castle(76, 19000, 900, 3500, 54, .625, .70, key((.95, -.2, .25), .5, .95))
    sg, sa, M = place(*sign(), 540, 346, .84, 9); Y = np.mgrid[0:CH, 0:CW][0]
    return kit.compose([sky, gr, Layer(hard(g, 30, 215), m & (Y < 664)), posts(M), Layer(sg, sa, True),
                        car_layer(1, 440, 668, .70, 0, CAR_TONE)], "grey", (48, 176, 936, 764))
if __name__ == "__main__":
    kit.save(*concept_sign(), Path(sys.argv[1]) if len(sys.argv) > 1 else HERE, "VEGAS")
