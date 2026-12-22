"""c857_carpics.py - C857 (Infrastructure #367, 12.12.): car select carousel pictures, rendered from the car packs.

    python c857_carpics.py CARSDIR OUTDIR [--only STEM,..] [--w 176 --h 104] [--sheet out.png]

One picture per car pack CARSDIR/<stem>.cpk (assets/cars of the package; the packs are built from the player's own discs
at Prepare, so the pictures are too: nothing disc-derived is shipped or committed, the release carries only this file).
Writes OUTDIR/<stem>.pic ("C857", u16 w, h, 256, ys = 2 screen lines per row on the 448-line frontend, 256 x u16 CLUT,
w * h indices) and OUTDIR/index.txt (stem w h bytes).

Look (NOTES 'C857 car carousel'): Driver 1 PC's own car pictures (FRONTEND.TSD pcar1..18, 128 x 85, 8-bit) are pre-rendered
three-quarter views: nose to the lower left, the grille and the near side visible, camera about 20-25 degrees above, the
body filling the width, plain background. Here: the pack's clean model (MCLN) with its own pages (PGA / PGB, Driver 1 CLUT
per detail; UNDER = a dark grey, the target level's page is unknown here), Driver 1's four wheels (COSR wheel x / z, WHEL
radius) as dark tyres with grey hubs, one key light from above + front, a small ambient; 4 x 4 supersampled, then 240
car colours + a soft ground shadow (15 semi-transparent levels) + colour 0 = transparent (PS1 texel 0x0000), so the menu
background shows around the car (our own look; Driver 1 PC puts its cars on a black box).

File <stem>.pic: "C857", u16 w, u16 h, u16 colours (256), u16 ys (2), 256 x u16 CLUT (PS1 15-bit, entry 0 = 0x0000 transparent,
1..240 the car, 241..255 the soft ground shadow = STP bit + the amount the PS1 subtractive blend takes off the background),
w * h bytes (8-bit indices, row-major) = a PS1 8-bit texture + CLUT (VRAM w / 2 halfwords x h).
"""
from __future__ import annotations

import math
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from models import Model, POLY_SIZES          # noqa: E402
from texpages import unpack_texels            # noqa: E402

W, H, SS = 176, 104, 4
AZ, EL, FOV = 52.0, 21.0, 30.0                # camera: degrees from the nose axis, above the horizon, vertical field of view
EDGE_BG = (150, 146, 140)
SHADOW_SOFT = 0.50                            # ground shadow blur margin, x the body width
SHADOW_MAX = 72                               # strongest shadow: the background minus 72 / 255 (PS1 subtractive blend), times the core 0.8
SHADOW_LEVELS = 15                            # CLUT entries 241..255 = shadow levels 1..15 (STP bit set), 1..240 = the car


def chunks(b: bytes) -> dict:
    n = struct.unpack_from("<I", b, 8)[0]
    p, out = 12, {}
    for _ in range(n):
        t = b[p:p + 4].decode("ascii")
        sz = struct.unpack_from("<I", b, p + 4)[0]
        out[t] = b[p + 8:p + 8 + sz]
        p += 8 + ((sz + 3) & ~3)
    return out


def page(block: bytes):
    """PGA / PGB block -> (texels 256 x 256 uint8 0..15, cluts [n][16] RGB + transparent mask)"""
    n = struct.unpack_from("<i", block, 0)[0]
    cl = []
    for k in range(n):
        c = struct.unpack_from("<16H", block, 4 + 32 * k)
        cl.append(c)
    tex, _ = unpack_texels(block, 4 + 32 * n)
    t = np.frombuffer(bytes(tex), dtype=np.uint8).reshape(256, 128)
    px = np.empty((256, 256), dtype=np.uint8)
    px[:, 0::2] = t & 15
    px[:, 1::2] = t >> 4
    return px, cl


def c15(c: int):
    return ((c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31)


def polys(md: bytes, M: Model):
    """yield (vidx[3|4], page byte, detail, uvs or None, nidx or None, rgb)"""
    q = M.poly_block
    for _ in range(M.num_polys):
        t = md[q] & 31
        r = md[q:q + POLY_SIZES[t]]
        q += POLY_SIZES[t]
        if t in (0, 16, 18):                                    # flat triangles (colour after the indices)
            yield list(r[1:4]), 0xFF, 0, None, None, tuple(r[4:7]) if t == 0 else tuple(r[8:11]) if len(r) >= 11 else (128, 128, 128)
        elif t in (1, 17):
            yield list(r[4:8]), 0xFF, 0, None, None, tuple(r[8:11])
        elif t == 19:
            yield list(r[4:8]), 0xFF, 0, None, None, tuple(r[12:15])
        elif t in (20, 21):
            n = 3 if t == 20 else 4
            yield list(r[4:4 + n]), r[1], r[2], [(r[8 + 2 * k], r[9 + 2 * k]) for k in range(n)], None, tuple(r[16:19])
        elif t in (22, 23):
            n = 3 if t == 22 else 4
            yield list(r[4:4 + n]), r[1], r[2], [(r[12 + 2 * k], r[13 + 2 * k]) for k in range(n)], list(r[8:8 + n]), tuple(r[20:23])


def wheel_tris(cx, cy, cz, R, width, side, seg=20):
    """a tyre (cylinder along x) + hub disc on the outer face: [(3 points, normals, rgb)]"""
    out = []
    x0, x1 = cx - width / 2, cx + width / 2
    xo = x1 if side > 0 else x0
    ring = [(math.cos(2 * math.pi * k / seg), math.sin(2 * math.pi * k / seg)) for k in range(seg)]
    tyre, hub, rim = (34, 34, 36), (150, 150, 155), (95, 95, 100)
    for k in range(seg):
        (c0, s0), (c1, s1) = ring[k], ring[(k + 1) % seg]
        a = (x0, cy + R * s0, cz + R * c0); b = (x1, cy + R * s0, cz + R * c0)
        c = (x1, cy + R * s1, cz + R * c1); d = (x0, cy + R * s1, cz + R * c1)
        n0 = (0, s0, c0); n1 = (0, s1, c1)
        out.append(((a, b, c), (n0, n0, n1), tyre))
        out.append(((a, c, d), (n0, n1, n1), tyre))
        for rr, col in ((1.0, tyre), (0.62, rim), (0.45, hub)):
            p = (xo, cy, cz)
            e = (xo, cy + R * rr * s0, cz + R * rr * c0); f = (xo, cy + R * rr * s1, cz + R * rr * c1)
            nn = (side, 0, 0)
            out.append(((p, e, f), (nn, nn, nn), col))
            xo += 0.6 * side                                    # the inner rings sit a hair outside (no z fight)
        xo = x1 if side > 0 else x0
    return out


class Raster:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.z = np.full((h, w), np.inf)
        self.rgb = np.zeros((h, w, 3))
        self.cov = np.zeros((h, w), dtype=bool)

    def tri(self, P, shade_fn):
        """P: 3 x (sx, sy, depth); shade_fn(b0, b1, b2) -> (rgb N x 3, opaque mask N)"""
        (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = P
        minx, maxx = max(int(math.floor(min(x0, x1, x2))), 0), min(int(math.ceil(max(x0, x1, x2))), self.w - 1)
        miny, maxy = max(int(math.floor(min(y0, y1, y2))), 0), min(int(math.ceil(max(y0, y1, y2))), self.h - 1)
        if minx > maxx or miny > maxy:
            return
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9:
            return
        ys, xs = np.mgrid[miny:maxy + 1, minx:maxx + 1]
        px, py = xs + 0.5, ys + 0.5
        b0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area
        b1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area
        b2 = 1.0 - b0 - b1
        m = (b0 >= -1e-6) & (b1 >= -1e-6) & (b2 >= -1e-6)
        if not m.any():
            return
        # perspective-correct weights (depth = view distance)
        w0, w1, w2 = b0 / z0, b1 / z1, b2 / z2
        ws = w0 + w1 + w2
        depth = 1.0 / ws
        yy, xx = ys[m], xs[m]
        d = depth[m]
        closer = d < self.z[yy, xx]
        if not closer.any():
            return
        c0, c1, c2 = (w0 / ws)[m][closer], (w1 / ws)[m][closer], (w2 / ws)[m][closer]
        rgb, ok = shade_fn(c0, c1, c2)
        yy, xx, d = yy[closer][ok], xx[closer][ok], d[closer][ok]
        self.z[yy, xx] = d
        self.rgb[yy, xx] = rgb[ok]
        self.cov[yy, xx] = True


def render(cpk: bytes, w=W, h=H):
    ch = chunks(cpk)
    md = ch["MCLN"][4:]
    M = Model.parse(-1, md)
    V = np.array([struct.unpack_from("<3h", md, M.vertices + 8 * k) for k in range(M.num_vertices)], dtype=float)
    npn = struct.unpack_from("<h", md, 10)[0]
    PN = np.array([struct.unpack_from("<3h", md, M.point_normals + 8 * k) for k in range(npn)], dtype=float) / 4096.0 if npn else None
    pages = {}
    for tag, pb in (("PGA ", 0xFA), ("PGB ", 0xFB)):
        if tag in ch:
            pages[pb] = page(ch[tag])
    cos = struct.unpack_from("<50h", ch["COSR"])
    R = struct.unpack("<h", ch["WHEL"][:2])[0]
    # world: X = x, Y = -y (up), Z = z (nose at -z)
    Vw = V * np.array([1.0, -1.0, 1.0])
    lo, hi = Vw.min(0), Vw.max(0)
    wheels = []
    ground = lo[1] - 0.18 * R                                   # tyres reach a little below the body's lowest point
    for k in range(4):
        wx, _wy, wz = cos[32 + 4 * k:35 + 4 * k]
        wheels += wheel_tris(wx, ground + R, wz, R, 0.62 * R, 1 if wx > 0 else -1)
    # camera: nose (-z) to the lower left; az from the nose axis, el above the horizon
    a, e = math.radians(AZ), math.radians(EL)
    cen = (lo + hi) / 2.0
    dirc = np.array([math.sin(a) * math.cos(e), math.sin(e), -math.cos(a) * math.cos(e)])
    def basis(sx):
        dc = dirc * np.array([sx, 1, 1])
        fwd = -dc / np.linalg.norm(dc)
        right = np.cross(fwd, np.array([0.0, 1.0, 0.0])); right /= np.linalg.norm(right)
        up = np.cross(right, fwd)
        return dc, fwd, right, up
    dc, fwd, right, up = basis(1.0)
    if np.dot(np.array([0, 0, lo[2]]) - np.array([0, 0, hi[2]]), right) > 0:   # nose must be on the left
        dc, fwd, right, up = basis(-1.0)
    W4, H4 = w * SS, h * SS
    f = (H4 / 2) / math.tan(math.radians(FOV) / 2)
    corners = np.array([[x, y, z] for x in (lo[0] - 10, hi[0] + 10) for y in (ground, hi[1]) for z in (lo[2], hi[2])])
    # the soft ground shadow's footprint (body box on the ground + a blur margin) is part of the fit, so it is not cut
    sw = SHADOW_SOFT * (hi[0] - lo[0])
    corners = np.vstack([corners, [[x, ground, z] for x in (lo[0] - 0.6 * sw, hi[0] + 0.6 * sw) for z in (lo[2] - 0.4 * sw, hi[2] + 0.4 * sw)]])
    dist = 1.0
    for _ in range(40):                                         # fit: the car fills 92 % of the width / 86 % of the height
        cam = cen + dc * (np.linalg.norm(hi - lo) * dist)
        rel = corners - cam
        zc = rel @ fwd
        sx, sy = (rel @ right) / zc * f, (rel @ up) / zc * f
        spanx, spany = sx.max() - sx.min(), sy.max() - sy.min()
        s = max(spanx / (0.92 * W4), spany / (0.86 * H4))
        dist *= s ** 0.7
        if abs(s - 1) < 0.002:
            break
    offx, offy = -(sx.max() + sx.min()) / 2, -(sy.max() + sy.min()) / 2
    def proj(p):
        rel = np.asarray(p, dtype=float) - cam
        zc = rel @ fwd
        return ((rel @ right) / zc * f + offx + W4 / 2, H4 / 2 - ((rel @ up) / zc * f + offy), zc)
    L = np.array([0.35, 0.85, -0.40]); L /= np.linalg.norm(L)    # key light: above, a bit to the front
    Lc = L.copy()
    def light(n):
        n = n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
        lam = np.clip(n @ Lc, 0, 1)
        view = -fwd
        hv = (Lc + view); hv /= np.linalg.norm(hv)
        spec = np.clip(n @ hv, 0, 1) ** 24
        return 0.42 + 0.78 * lam, 0.35 * spec
    ras = Raster(W4, H4)
    for vi, pb, det, uvs, ni, col in polys(md, M):
        if max(vi) >= len(V):
            continue
        P = Vw[vi]
        fn = np.cross(P[1] - P[0], P[2] - P[0])
        if np.linalg.norm(fn) < 1e-9 and len(vi) == 4:
            fn = np.cross(P[2] - P[0], P[3] - P[0])
        if np.dot(fn, cam - P[0]) < 0:
            fn = -fn                                            # light the side that faces the camera
        tri_ix = [(0, 1, 2)] if len(vi) == 3 else [(0, 1, 2), (0, 2, 3)]
        if len(vi) == 4 and vi[2] == vi[3]:
            tri_ix = [(0, 1, 2)]
        tex = None
        if pb in pages and uvs is not None:
            px, cl = pages[pb]
            if det < len(cl):
                tex = (px, cl[det])
        under = pb == 0xFC
        for (i0, i1, i2) in tri_ix:
            Q = [proj(P[i]) for i in (i0, i1, i2)]
            if min(q[2] for q in Q) <= 1:
                continue
            if ni is not None and PN is not None and max(ni) < len(PN):
                N3 = np.array([PN[ni[i]] for i in (i0, i1, i2)]) * np.array([1.0, -1.0, 1.0])
                for k in range(3):
                    if np.dot(N3[k], fn) < 0:
                        N3[k] = -N3[k]
            else:
                N3 = np.array([fn, fn, fn])
            U = np.array([uvs[i] for i in (i0, i1, i2)], dtype=float) if uvs is not None else None
            colv = np.array(col if len(col) == 3 else (128, 128, 128), dtype=float)
            def shade(b0, b1, b2, N3=N3, U=U, tex=tex, under=under, colv=colv):
                n = b0[:, None] * N3[0] + b1[:, None] * N3[1] + b2[:, None] * N3[2]
                diff, spec = light(n)
                ok = np.ones(len(b0), dtype=bool)
                if tex is not None:
                    px, clut = tex
                    u = np.clip((b0 * U[0, 0] + b1 * U[1, 0] + b2 * U[2, 0]).astype(int), 0, 255)
                    v = np.clip((b0 * U[0, 1] + b1 * U[1, 1] + b2 * U[2, 1]).astype(int), 0, 255)
                    ci = px[v, u]
                    cw = np.array(clut, dtype=np.int64)[ci]
                    ok = cw != 0
                    base = np.stack([(cw & 31) * 255 / 31, ((cw >> 5) & 31) * 255 / 31, ((cw >> 10) & 31) * 255 / 31], -1)
                elif under:
                    base = np.tile(np.array([48.0, 48.0, 50.0]), (len(b0), 1))
                else:
                    base = np.tile(colv * (255.0 / max(colv.max(), 128.0)), (len(b0), 1))
                rgb = base * diff[:, None] + 255.0 * spec[:, None]
                return np.clip(rgb, 0, 255), ok
            ras.tri(Q, shade)
    for (pts, nrm, col) in wheels:
        Q = [proj(p) for p in pts]
        if min(q[2] for q in Q) <= 1:
            continue
        N3 = np.array(nrm, dtype=float)
        colv = np.array(col, dtype=float)
        def shade_w(b0, b1, b2, N3=N3, colv=colv):
            n = b0[:, None] * N3[0] + b1[:, None] * N3[1] + b2[:, None] * N3[2]
            diff, spec = light(n)
            return np.clip(colv * diff[:, None] + 120.0 * spec[:, None], 0, 255), np.ones(len(b0), dtype=bool)
        ras.tri(Q, shade_w)
    # downsample: coverage = alpha; colour = mean of covered samples
    cov = ras.cov.reshape(h, SS, w, SS).astype(float)
    alpha = cov.mean(axis=(1, 3))
    rgbsum = (ras.rgb * ras.cov[..., None]).reshape(h, SS, w, SS, 3).sum(axis=(1, 3))
    n = np.maximum(cov.sum(axis=(1, 3)), 1)[..., None]
    rgb = rgbsum / n
    # soft ground shadow (outside the car only): each pixel's view ray hits the ground plane; density falls off with the
    # distance from the body's footprint (a rounded box a bit inside the body), faded at the picture border
    ys, xs = np.mgrid[0:h, 0:w]
    X4, Y4 = (xs + 0.5) * SS, (ys + 0.5) * SS
    ra, rb = (X4 - offx - W4 / 2) / f, (H4 / 2 - Y4 - offy) / f
    D = fwd[None, None, :] + ra[..., None] * right[None, None, :] + rb[..., None] * up[None, None, :]
    dy = np.where(D[..., 1] < -1e-6, D[..., 1], -1e-6)
    t = (ground - cam[1]) / dy
    gx, gz = cam[0] + t * D[..., 0], cam[2] + t * D[..., 2]
    cx, cz = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
    hx, hz = 0.22 * (hi[0] - lo[0]), 0.34 * (hi[2] - lo[2])
    ex, ez = np.maximum(np.abs(gx - cx) - hx, 0), np.maximum(np.abs(gz - cz) - hz, 0)
    sd = np.sqrt(ex * ex + ez * ez)
    dens = 0.8 * np.clip(1.0 - sd / (1.25 * sw), 0, 1) ** 1.8
    dens *= np.where(D[..., 1] < -1e-6, 1.0, 0.0)
    border = np.minimum(np.minimum(xs + 0.5, w - 0.5 - xs), np.minimum(ys + 0.5, h - 0.5 - ys))
    dens *= np.clip(border / 6.0, 0, 1)
    opaque = alpha >= 0.5
    # the car's edge pixels blend toward the background darkened by the shadow under them (clean edges on the map)
    edge_bg = np.array(EDGE_BG)[None, None, :] * (1 - SHADOW_MAX / 255.0 * dens[..., None])
    rgb = rgb * alpha[..., None] + edge_bg * (1 - alpha[..., None])
    dens[opaque] = 0
    return rgb, opaque, dens


NCAR = 255 - SHADOW_LEVELS                    # car colours (CLUT 1..NCAR)


def to_pic(rgb, opaque, shadow=None) -> bytes:
    """NCAR colours from the car's own pixels only (a key colour in the palette would be merged with the paint), Floyd-Steinberg
    dithered; the shadow = CLUT NCAR+1..255 (STP bit + the amount the PS1's subtractive blend takes off the background); the
    rest = colour 0 (transparent)"""
    from PIL import Image
    h, w = opaque.shape
    px = np.clip(rgb, 0, 255).astype(np.uint8)
    car = px[opaque].reshape(1, -1, 3)
    if car.shape[1] == 0:
        car = np.zeros((1, 1, 3), np.uint8)
    palimg = Image.fromarray(car, "RGB").quantize(colors=NCAR, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    full = px.copy()
    full[~opaque] = EDGE_BG
    idx = np.array(Image.fromarray(full, "RGB").quantize(palette=palimg, dither=Image.Dither.FLOYDSTEINBERG))
    pal = np.array(palimg.getpalette()[:3 * NCAR], dtype=int).reshape(-1, 3)
    clut = [0] * 256
    for k in range(min(NCAR, len(pal))):
        r, g, b = pal[k]
        c = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
        clut[k + 1] = c if c else 0x0421                       # 0x0000 = transparent on a PS1: opaque black is 0x0421
    for L in range(1, SHADOW_LEVELS + 1):                       # semi-transparent texels: background - this colour
        a = max(1, int(round(L / SHADOW_LEVELS * SHADOW_MAX / 8.0)))
        clut[NCAR + L] = 0x8000 | a | (a << 5) | (a << 10)
    out = (np.minimum(idx, NCAR - 1) + 1).astype(np.uint8)
    out[~opaque] = 0
    if shadow is not None:
        lv = np.clip(np.round(shadow * SHADOW_LEVELS), 0, SHADOW_LEVELS).astype(int)
        sm = (~opaque) & (lv > 0)
        out[sm] = (NCAR + lv[sm]).astype(np.uint8)
    return b"C857" + struct.pack("<4H", w, h, 256, 2) + struct.pack("<256H", *clut) + out.tobytes()


def pic_over(pic: bytes, bg):
    """the picture as the game draws it over bg (h x w x 3 uint8): opaque texels replace, STP texels subtract (mode 2)"""
    w, h = struct.unpack_from("<2H", pic, 4)
    clut = np.array(struct.unpack_from("<256H", pic, 12), dtype=np.int64)
    px = np.frombuffer(pic[12 + 512:12 + 512 + w * h], dtype=np.uint8).reshape(h, w)
    lut = np.array([c15(int(c) & 0x7FFF) for c in clut], dtype=np.int64)
    cw = clut[px]
    out = bg.astype(np.int64).copy()
    op = (cw != 0) & ((cw & 0x8000) == 0)
    st = (cw & 0x8000) != 0
    out[op] = lut[px][op]
    out[st] = np.clip(out[st] - lut[px][st], 0, 255)
    return out.astype(np.uint8)


# ---------------------------------------------------------------------------------------------------------------------------
# C868 (Infrastructure #367, 13.12., user probe 78: 'the tyres look poorly added in ... not correctly positioned'; package
# CHI_C868_PICS=1, default OFF; the C857 path above stays byte-identical). Same format / size / cache / VRAM.
# Wheels = the game's own: Driver 1's CLEANWHEEL model + its texture from the map's level (Driver 1 DrawCarWheels 0x8003B208 /
# DrawWheelObject 0x8003B748 = REDRIVER2 cars.c DrawCarWheels / DrawWheelObject): 24 vertices, hub 0-7 and tread 16-23 at +-R
# (the plugin's per-car wheel size, the pack's WHEL), rim 8-15 = a square turned 45 deg with half diagonal R x 101 / 73,
# x +-25; every polygon takes the FIRST polygon's page / CLUT with its own UVs (vertex i <-> uv i), the last two polygons
# and every back face drawn black (texture modulated by 0), the rest at the scene intensity (x 1.0). Centre in the car frame
# (wheelnum 0 / 1 front, wheelnum & 2 = the other side): x = (wheelnum & 2 ? -25 : 25) - disp.vx, z = -disp.vz, y = road -
# R (the tyre on the road: Driver 1's -(susp + 50) - disp.vy at rest, + C144's WDY = 73 - R in the Driver 2 cities). Road =
# the ride height StepOneCar gives the body: model y = -disp.vy - 1. The map whose level gives the wheel: the car's carousel
# city (Driver 1 maps their own; Driver 2 cities / Newtown = Los Angeles, convert.py appends LA's engine models; the beta
# cars = Miami). Picture: rendered at C868_SS x, Lanczos down, key + fill + ambient light, a per-picture palette, ordered
# (Bayer 4 x 4) dither only where the nearest colour is off, the soft ground shadow under the real tyre footprint.
C868_SS = 6
C868_WHEEL_LEV = {(1, 0): "MIAMI", (1, 1): "FRISCO", (1, 2): "LA", (1, 3): "NEWYORK", (1, 4): "CREDITS", (1, 5): "IVIEW", (1, 7): "MIAMI"}
C868_BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], dtype=float) / 16.0 - 0.47


def c868_wheel(lev_bytes: bytes) -> dict:
    """a Driver 1 level's CLEANWHEEL: vertices, polygons (vidx, uvs), the first polygon's page as RGBA (CLUT applied)"""
    from levfile import Lev
    from models import model_names, inmem_models, area_models
    from texpages import read_pages
    lev = Lev.parse(lev_bytes)
    names = model_names(lev)
    mem, _ = inmem_models(lev)
    m = {**area_models(lev), **mem}[names.index("CLEANWHEEL")]
    d = m.data
    verts = [struct.unpack_from("<3h", d, m.vertices + 8 * k) for k in range(m.num_vertices)]
    pl, q = [], m.poly_block
    for _ in range(m.num_polys):
        t = d[q] & 31
        r = d[q:q + POLY_SIZES[t]]
        q += POLY_SIZES[t]
        pl.append((list(r[4:8]), [(r[8 + 2 * k], r[9 + 2 * k]) for k in range(4)], r[1], r[2]))
    _ti, pages = read_pages(lev)
    pg, det = pl[0][2], pl[0][3]
    P = pages[pg]
    cl = struct.unpack("<16H", P.cluts[det])
    tex = np.zeros((256, 256, 4), dtype=float)
    for y in range(256):
        for x in range(256):
            cw = cl[P.get(x, y)]
            if cw:
                tex[y, x] = ((cw & 31) * 255 / 31, ((cw >> 5) & 31) * 255 / 31, ((cw >> 10) & 31) * 255 / 31, 1.0)
    return {"verts": verts, "polys": [(v, uv) for v, uv, _p, _d in pl], "tex": tex}


def c868_wheels() -> dict:
    """{lev tag: wheel} from the player's Driver 1 levels (inputs.py; package step only)"""
    import inputs
    out = {tag: c868_wheel(inputs.read("d1_%s.lev" % tag)) for tag in sorted(set(C868_WHEEL_LEV.values()) - {"CREDITS"})}
    try:                                                         # Newtown = CREDITS.LEV on the Driver 1 disc (polish_carpack)
        import psxiso
        with psxiso.Disc(inputs.disc_path("d1")) as disc:
            out["CREDITS"] = c868_wheel(disc.get("/DRIVER/LEVELS/CREDITS.LEV"))
    except Exception as ex:
        print("c868: Newtown wheel from LA (%s)" % ex)
        out["CREDITS"] = out["LA"]
    return out


def render868(cpk: bytes, wheel: dict, w=W, h=H):
    """C868 picture (C869: called once per paint with the paint's CLUTs in the pack)"""
    ch = chunks(cpk)
    md = ch["MCLN"][4:]
    M = Model.parse(-1, md)
    V = np.array([struct.unpack_from("<3h", md, M.vertices + 8 * k) for k in range(M.num_vertices)], dtype=float)
    npn = struct.unpack_from("<h", md, 10)[0]
    PN = np.array([struct.unpack_from("<3h", md, M.point_normals + 8 * k) for k in range(npn)], dtype=float) / 4096.0 if npn else None
    pages = {}
    for tag, pb in (("PGA ", 0xFA), ("PGB ", 0xFB)):
        if tag in ch:
            pages[pb] = page(ch[tag])
    cos = struct.unpack_from("<50h", ch["COSR"])
    R = float(struct.unpack("<h", ch["WHEL"][:2])[0])
    disp = [cos[32 + 4 * k:35 + 4 * k] for k in range(4)]
    road_m = -float(np.mean([d[1] for d in disp])) - 1.0          # model y (down) of the road under the body
    Vw = V * np.array([1.0, -1.0, 1.0])                         # world: X = x, Y = -y (up), Z = z (nose at -z)
    ground = -road_m
    # the four wheels in world coordinates: [(polys [(3D quad, uvs, black?)], centre, outward x sign)]
    wv0 = [np.array(v, dtype=float) for v in wheel["verts"]]
    rim = R * 101.0 / 73.0
    wverts = []
    for i, (x, y, z) in enumerate(wv0):
        if 8 <= i <= 15:
            y, z = {8: (rim, 0), 15: (rim, 0), 9: (0, rim), 14: (0, rim), 10: (-rim, 0), 13: (-rim, 0), 11: (0, -rim), 12: (0, -rim)}[i]
        else:
            y, z = y * R / 73.0, z * R / 73.0
        wverts.append((x, y, z))
    wheels = []
    for k, (vx, vy, vz) in enumerate(disp):
        cxm, czm = (25.0 if not k & 2 else -25.0) - vx, -float(vz)
        cym = (-vy - 1.0) - R
        pts = [np.array([cxm + x, -(cym + y), czm + z]) for x, y, z in wverts]
        wheels.append((pts, np.array([cxm, -cym, czm])))
    lo, hi = Vw.min(0), Vw.max(0)
    wx = [c[0] for _p, c in wheels]
    wz = [c[2] for _p, c in wheels]
    a, e = math.radians(AZ), math.radians(EL)
    cen = (lo + hi) / 2.0
    cen[1] = (hi[1] + ground) / 2.0
    dirc = np.array([math.sin(a) * math.cos(e), math.sin(e), -math.cos(a) * math.cos(e)])
    def basis(sx):
        dc = dirc * np.array([sx, 1, 1])
        fwd = -dc / np.linalg.norm(dc)
        right = np.cross(fwd, np.array([0.0, 1.0, 0.0])); right /= np.linalg.norm(right)
        up = np.cross(right, fwd)
        return dc, fwd, right, up
    dc, fwd, right, up = basis(1.0)
    if np.dot(np.array([0, 0, lo[2]]) - np.array([0, 0, hi[2]]), right) > 0:   # nose must be on the left
        dc, fwd, right, up = basis(-1.0)
    SS6 = C868_SS
    W6, H6 = w * SS6, h * SS6
    f = (H6 / 2) / math.tan(math.radians(FOV) / 2)
    # shadow footprint = the tyres' rectangle on the road (+ a blur margin), part of the fit
    fx0, fx1 = min(wx) - 25.0, max(wx) + 25.0
    fz0, fz1 = min(wz) - R, max(wz) + R
    sw = SHADOW_SOFT * (fx1 - fx0)
    corners = [[x, y, z] for x in (lo[0], hi[0]) for y in (ground, hi[1]) for z in (lo[2], hi[2])]
    corners += [[x, ground, z] for x in (fx0 - 0.5 * sw, fx1 + 0.5 * sw) for z in (fz0 - 0.35 * sw, fz1 + 0.35 * sw)]
    corners = np.array(corners)
    dist = 1.0
    for _ in range(40):
        cam = cen + dc * (np.linalg.norm(hi - lo) * dist)
        rel = corners - cam
        zc = rel @ fwd
        sx, sy = (rel @ right) / zc * f, (rel @ up) / zc * f
        s = max((sx.max() - sx.min()) / (0.92 * W6), (sy.max() - sy.min()) / (0.86 * H6))
        dist *= s ** 0.7
        if abs(s - 1) < 0.002:
            break
    offx, offy = -(sx.max() + sx.min()) / 2, -(sy.max() + sy.min()) / 2
    def proj(p):
        rel = np.asarray(p, dtype=float) - cam
        zc = rel @ fwd
        return ((rel @ right) / zc * f + offx + W6 / 2, H6 / 2 - ((rel @ up) / zc * f + offy), zc)
    KEY = np.array([0.30, 0.85, -0.42]); KEY /= np.linalg.norm(KEY)          # soft key: above, a bit to the front
    FILL = np.array([-0.75, 0.35, -0.55]); FILL /= np.linalg.norm(FILL)    # fill from the camera's side, low
    view = -fwd
    hv = KEY + view; hv /= np.linalg.norm(hv)
    def light(n):
        n = n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
        k = np.clip((n @ KEY) * 0.5 + 0.5, 0, 1) ** 1.6                 # wrapped (soft) key
        fl = np.clip(n @ FILL, 0, 1)
        sky = np.clip(n[..., 1], 0, 1)
        spec = np.clip(n @ hv, 0, 1) ** 18
        return 0.30 + 0.62 * k + 0.20 * fl + 0.08 * sky, 0.22 * spec
    ras = Raster(W6, H6)
    for vi, pb, det, uvs, ni, col in polys(md, M):
        if max(vi) >= len(V):
            continue
        P = Vw[vi]
        fn = np.cross(P[1] - P[0], P[2] - P[0])
        if np.linalg.norm(fn) < 1e-9 and len(vi) == 4:
            fn = np.cross(P[2] - P[0], P[3] - P[0])
        if np.dot(fn, cam - P[0]) < 0:
            fn = -fn
        tri_ix = [(0, 1, 2)] if len(vi) == 3 else [(0, 1, 2), (0, 2, 3)]
        if len(vi) == 4 and vi[2] == vi[3]:
            tri_ix = [(0, 1, 2)]
        tex = None
        if pb in pages and uvs is not None:
            px, cl = pages[pb]
            if det < len(cl):
                tex = (px, cl[det])
        under = pb == 0xFC
        for (i0, i1, i2) in tri_ix:
            Q = [proj(P[i]) for i in (i0, i1, i2)]
            if min(q[2] for q in Q) <= 1:
                continue
            if ni is not None and PN is not None and max(ni) < len(PN):
                N3 = np.array([PN[ni[i]] for i in (i0, i1, i2)]) * np.array([1.0, -1.0, 1.0])
                for kk in range(3):
                    if np.dot(N3[kk], fn) < 0:
                        N3[kk] = -N3[kk]
            else:
                N3 = np.array([fn, fn, fn])
            U = np.array([uvs[i] for i in (i0, i1, i2)], dtype=float) if uvs is not None else None
            colv = np.array(col if len(col) == 3 else (128, 128, 128), dtype=float)
            def shade(b0, b1, b2, N3=N3, U=U, tex=tex, under=under, colv=colv, pb=pb, det=det):
                n = b0[:, None] * N3[0] + b1[:, None] * N3[1] + b2[:, None] * N3[2]
                diff, spec = light(n)
                ok = np.ones(len(b0), dtype=bool)
                if tex is not None:
                    px, clut = tex
                    u = np.clip((b0 * U[0, 0] + b1 * U[1, 0] + b2 * U[2, 0]).astype(int), 0, 255)
                    v = np.clip((b0 * U[0, 1] + b1 * U[1, 1] + b2 * U[2, 1]).astype(int), 0, 255)
                    ix = px[v, u]
                    cw = np.array(clut, dtype=np.int64)[ix]
                    ok = cw != 0
                    base = np.stack([(cw & 31) * 255 / 31, ((cw >> 5) & 31) * 255 / 31, ((cw >> 10) & 31) * 255 / 31], -1)
                elif under:
                    base = np.tile(np.array([48.0, 48.0, 50.0]), (len(b0), 1))
                else:
                    base = np.tile(colv * (255.0 / max(colv.max(), 128.0)), (len(b0), 1))
                return np.clip(base * diff[:, None] + 255.0 * spec[:, None], 0, 255), ok
            ras.tri(Q, shade)
    tex = wheel["tex"]
    for pts, c in wheels:
        for pi, (vidx, uvs) in enumerate(wheel["polys"]):
            P4 = [pts[i] for i in vidx]
            fc = sum(P4) / 4.0
            out = fc - c                                         # outward = away from the wheel centre (x for the faces)
            if abs(out[0]) > 1e-3 and abs(fc[0] - c[0]) > 1.0 and pi < 4:
                out = np.array([out[0], 0.0, 0.0])
            black = pi >= len(wheel["polys"]) - 2 or np.dot(out, cam - fc) < 0
            for (i0, i1, i2) in ((0, 1, 2), (0, 2, 3)):
                Q = [proj(P4[i]) for i in (i0, i1, i2)]
                if min(q[2] for q in Q) <= 1:
                    continue
                Q = [(qx, qy, qz + 0.02 * pi) for qx, qy, qz in Q]   # Driver 1's order: earlier polygons win ties
                U = np.array([uvs[i] for i in (i0, i1, i2)], dtype=float)
                def shade_w(b0, b1, b2, U=U, black=black):
                    u = np.clip((b0 * U[0, 0] + b1 * U[1, 0] + b2 * U[2, 0]).astype(int), 0, 255)
                    v = np.clip((b0 * U[0, 1] + b1 * U[1, 1] + b2 * U[2, 1]).astype(int), 0, 255)
                    t = tex[v, u]
                    return (np.zeros((len(b0), 3)) if black else t[:, :3]), t[:, 3] > 0
                ras.tri(Q, shade_w)
    # Lanczos down (premultiplied), coverage = alpha
    from PIL import Image
    covf = ras.cov.astype(np.float32)
    def down(a):
        return np.array(Image.fromarray(a.astype(np.float32), "F").resize((w, h), Image.LANCZOS), dtype=float)
    alpha = np.clip(down(covf), 0, 1)
    rgb = np.stack([down(ras.rgb[..., c] * covf) for c in range(3)], -1)
    rgb = np.clip(rgb / np.maximum(alpha, 1e-6)[..., None], 0, 255)
    # soft ground shadow under the tyres: the footprint rectangle (soft) + a darker contact patch under each tyre
    ys, xs = np.mgrid[0:h, 0:w]
    X6, Y6 = (xs + 0.5) * SS6, (ys + 0.5) * SS6
    ra, rb = (X6 - offx - W6 / 2) / f, (H6 / 2 - Y6 - offy) / f
    D = fwd[None, None, :] + ra[..., None] * right[None, None, :] + rb[..., None] * up[None, None, :]
    dy = np.where(D[..., 1] < -1e-6, D[..., 1], -1e-6)
    t = (ground - cam[1]) / dy
    gx, gz = cam[0] + t * D[..., 0], cam[2] + t * D[..., 2]
    cx, cz = (fx0 + fx1) / 2, (fz0 + fz1) / 2
    hx, hz = 0.30 * (fx1 - fx0), 0.38 * (fz1 - fz0)
    ex, ez = np.maximum(np.abs(gx - cx) - hx, 0), np.maximum(np.abs(gz - cz) - hz, 0)
    dens = 0.62 * np.clip(1.0 - np.sqrt(ex * ex + ez * ez) / (1.1 * sw), 0, 1) ** 1.7
    for x0, z0 in zip(wx, wz):                                   # contact patches (tyre width 50, a little along z)
        dd = np.sqrt(((gx - x0) / 40.0) ** 2 + ((gz - z0) / (0.75 * R)) ** 2)
        dens = np.maximum(dens, 0.95 * np.clip(1.0 - dd, 0, 1) ** 1.3)
    dens *= np.where(D[..., 1] < -1e-6, 1.0, 0.0)
    border = np.minimum(np.minimum(xs + 0.5, w - 0.5 - xs), np.minimum(ys + 0.5, h - 0.5 - ys))
    dens *= np.clip(border / 6.0, 0, 1)
    opaque = alpha >= 0.5
    edge_bg = np.array(EDGE_BG)[None, None, :] * (1 - SHADOW_MAX / 255.0 * dens[..., None])
    rgb = rgb * alpha[..., None] + edge_bg * (1 - alpha[..., None])
    dens[opaque] = 0
    return rgb, opaque, dens


def to_pic868(rgb, opaque, shadow) -> bytes:
    """as to_pic, but a per-picture median-cut palette from the car pixels and ORDERED dither (Bayer 4 x 4) only on pixels
    whose nearest palette colour is off by more than a few levels (smooth gradients); exact colours stay clean"""
    from PIL import Image
    h, w = opaque.shape
    px = np.clip(rgb, 0, 255)
    car = px[opaque].astype(np.uint8).reshape(1, -1, 3)
    if car.shape[1] == 0:
        car = np.zeros((1, 1, 3), np.uint8)
    palimg = Image.fromarray(car, "RGB").quantize(colors=NCAR, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = np.array(palimg.getpalette()[:3 * NCAR], dtype=float).reshape(-1, 3)
    full = px.copy()
    full[~opaque] = EDGE_BG
    def nearest(img):
        return np.array(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB").quantize(palette=palimg, dither=Image.Dither.NONE))
    q0 = nearest(full)
    err = np.abs(full - pal[np.minimum(q0, len(pal) - 1)]).mean(-1)
    bay = np.tile(C868_BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w]
    q1 = nearest(full + bay[..., None] * 10.0)
    idx = np.where(err > 3.0, q1, q0)
    clut = [0] * 256
    for k in range(min(NCAR, len(pal))):
        r, g, b = (int(c) for c in pal[k])
        c = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
        clut[k + 1] = c if c else 0x0421
    for L in range(1, SHADOW_LEVELS + 1):
        a = max(1, int(round(L / SHADOW_LEVELS * SHADOW_MAX / 8.0)))
        clut[NCAR + L] = 0x8000 | a | (a << 5) | (a << 10)
    out = (np.minimum(idx, NCAR - 1) + 1).astype(np.uint8)
    out[~opaque] = 0
    lv = np.clip(np.round(shadow * SHADOW_LEVELS), 0, SHADOW_LEVELS).astype(int)
    sm = (~opaque) & (lv > 0)
    out[sm] = (NCAR + lv[sm]).astype(np.uint8)
    return b"C857" + struct.pack("<4H", w, h, 256, 2) + struct.pack("<256H", *clut) + out.tobytes()


# ---- C869 r2 (#367, 14.12.): one CLUT set per original paint (package CHI_C869_PAL=1 with CHI_C868_PICS=1; default OFF) ----
# A car with more than one disc paint (c869_paint.paints) is rendered once per paint. The pixels that differ between the paints
# share the CLUT range [first, first + count); one picture texture, per paint its own colours for that range, in a block after
# the pixels: "C8P2", u8 first, u8 count, u8 paints n, u8 0, n x count x u16 RGB555 (set 0 = the stored CLUT = the car as
# built). The runtime (c869_colour.c) copies a set into the CLUT (512 B upload, same texture and VRAM); C857 readers ignore it.
C869_KMIN, C869_KMAX, C869_MINPIX = 32, 200, 40


def c869_kmeans(X, k, it=14, seed=869):
    rng = np.random.default_rng(seed)
    C = X[rng.choice(len(X), size=k, replace=len(X) < k)].copy()
    x2 = (X * X).sum(1)[:, None]
    def near(C):
        return (x2 - 2.0 * X @ C.T + (C * C).sum(1)[None, :]).argmin(1)
    for _ in range(it):
        a = near(C)
        for j in range(k):
            m = a == j
            if m.any():
                C[j] = X[m].mean(0)
    return near(C)


def to_pic869(rgbs, opaque, shadow) -> bytes:
    """to_pic868 for a car with paints (rgbs[0] = as built, then one render per paint): the pixels whose colour differs between
    the paints get their own CLUT range (k-means over all paints at once), the rest a median-cut range as in C868"""
    from PIL import Image
    h, w = opaque.shape
    rgb = rgbs[0]
    pm = opaque & (np.max([np.abs(np.clip(x, 0, 255) - np.clip(rgb, 0, 255)).max(-1) for x in rgbs[1:]], axis=0) > 4.0)
    npnt, ncar = int(pm.sum()), int(opaque.sum())
    if npnt < C869_MINPIX:                                      # too few for a range of their own: ordinary pixels
        pm[:] = False
        npnt = 0
    k2 = min(npnt, max(C869_KMIN, min(C869_KMAX, int(round(NCAR * npnt / max(ncar, 1)))))) if npnt else 0
    k1 = NCAR - k2
    px = np.clip(rgb, 0, 255)
    other = opaque & ~pm
    car = px[other].astype(np.uint8).reshape(1, -1, 3)
    if car.shape[1] == 0:
        car = np.zeros((1, 1, 3), np.uint8)
    palimg = Image.fromarray(car, "RGB").quantize(colors=k1, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = np.array(palimg.getpalette()[:3 * k1], dtype=float).reshape(-1, 3)
    full = px.copy()
    full[~other] = EDGE_BG
    def nearest(img):
        return np.array(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB").quantize(palette=palimg, dither=Image.Dither.NONE))
    q0 = nearest(full)
    err = np.abs(full - pal[np.minimum(q0, len(pal) - 1)]).mean(-1)
    bay = np.tile(C868_BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w]
    q1 = nearest(full + bay[..., None] * 10.0)
    idx = np.minimum(np.where(err > 3.0, q1, q0), k1 - 1) + 1
    clut = [0] * 256
    for k in range(min(k1, len(pal))):
        r, g, b = (int(c) for c in pal[k])
        c = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
        clut[k + 1] = c if c else 0x0421
    block = b""
    if k2:
        X = np.concatenate([np.clip(x[pm], 0, 255) / 255.0 for x in rgbs], 1)
        lab = c869_kmeans(X, k2)
        first = k1 + 1
        sets = [[0x0421] * k2 for _x in rgbs]
        for j in range(k2):
            m = lab == j
            if not m.any():
                continue
            for n, x in enumerate(rgbs):
                r, g, b = (int(round(c)) for c in np.clip(x[pm][m], 0, 255).mean(0))
                c = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
                sets[n][j] = c if c else 0x0421
        clut[first:first + k2] = sets[0]
        pidx = np.zeros((h, w), dtype=np.int64)
        pidx[pm] = first + lab
        idx = np.where(pm, pidx, idx)
        block = b"C8P2" + struct.pack("<4B", first, k2, len(rgbs), 0) + b"".join(struct.pack("<%dH" % k2, *q) for q in sets)
    for L in range(1, SHADOW_LEVELS + 1):
        a = max(1, int(round(L / SHADOW_LEVELS * SHADOW_MAX / 8.0)))
        clut[NCAR + L] = 0x8000 | a | (a << 5) | (a << 10)
    out = idx.astype(np.uint8)
    out[~opaque] = 0
    lv = np.clip(np.round(shadow * SHADOW_LEVELS), 0, SHADOW_LEVELS).astype(int)
    sm = (~opaque) & (lv > 0)
    out[sm] = (NCAR + lv[sm]).astype(np.uint8)
    return b"C857" + struct.pack("<4H", w, h, 256, 2) + struct.pack("<256H", *clut) + out.tobytes() + block


def c869_pic_paint(pic: bytes, j) -> bytes:
    """the picture with paint set j (= the runtime's CLUT copy; 0 = the stored CLUT)"""
    w, h = struct.unpack_from("<2H", pic, 4)
    o = 12 + 512 + w * h
    if pic[o:o + 4] != b"C8P2" or j >= pic[o + 6]:
        return pic
    first, cnt = pic[o + 4], pic[o + 5]
    a = 12 + 2 * first
    return pic[:a] + pic[o + 8 + 2 * cnt * j: o + 8 + 2 * cnt * (j + 1)] + pic[a + 2 * cnt:]


def c868_groups(cars: str) -> dict:
    """{pack stem: (game, city)} from assets/cars/index.bin (CIX1 rows of 84 B)"""
    out = {}
    p = os.path.join(cars, "index.bin")
    if os.path.exists(p):
        raw = open(p, "rb").read()
        for i in range(struct.unpack_from("<I", raw, 4)[0]):
            o = 8 + 84 * i
            f = raw[o:o + 32].split(b"\0")[0].decode("latin-1")
            out[f.rsplit(".", 1)[0]] = (raw[o + 80], raw[o + 81])
    return out


def main(argv):
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("cars"); ap.add_argument("out")
    ap.add_argument("--only", default=""); ap.add_argument("--w", type=int, default=W); ap.add_argument("--h", type=int, default=H)
    ap.add_argument("--sheet", default="")
    ap.add_argument("--c868", action="store_true", help="C868 pictures (the game's wheels; reads the Driver 1 levels)")
    a = ap.parse_args(argv)
    a.c868 = a.c868 or os.environ.get("CHI_C868_PICS") == "1"   # package switch (build_package's CHI_C857_PICS call)
    if a.c868:
        wheels, grp = c868_wheels(), c868_groups(a.cars)
    c869 = None
    if a.c868 and os.environ.get("CHI_C869_PAL") == "1":       # C869 (#367, package, default OFF): colour table + paint layers
        sys.path.insert(0, os.path.join(HERE, "c869"))
        import c869_paint
        blob, ncp = c869_paint.build_blob(a.cars)
        open(os.path.join(a.cars, "c869_paint.bin"), "wb").write(blob)
        print("C869: %d cars with more than one disc paint, %d bytes" % (ncp, len(blob)))
        c869 = c869_paint.parse(blob)
    os.makedirs(a.out, exist_ok=True)
    stems = sorted(f[:-4] for f in os.listdir(a.cars) if f.endswith(".cpk") and not f.endswith("_x.cpk"))
    if a.only:
        want = set(a.only.split(","))
        stems = [s for s in stems if s in want]
    rows, shots = [], []
    for s in stems:
        try:
            if a.c868:
                gc = grp.get(s, (2, 0))
                wl = wheels[C868_WHEEL_LEV.get(gc, "LA")]
                pk = open(os.path.join(a.cars, s + ".cpk"), "rb").read()
                rgb, op, sh = render868(pk, wl, a.w, a.h)
                rec = c869.get(s) if c869 else None
                if rec:                                         # C869: + one render per further paint
                    rgbs = [rgb] + [render868(c869_paint.apply(pk, rec, v), wl, a.w, a.h)[0] for v in rec[0][1:]]
            else:
                rgb, op, sh = render(open(os.path.join(a.cars, s + ".cpk"), "rb").read(), a.w, a.h)
        except Exception as ex:                                 # a pack that does not render: no picture (name only in game)
            print("c857: %s: no picture (%s)" % (s, ex))
            continue
        pic = (to_pic869(rgbs, op, sh) if rec else to_pic868(rgb, op, sh)) if a.c868 else to_pic(rgb, op, sh)
        open(os.path.join(a.out, s + ".pic"), "wb").write(pic)
        rows.append("%s %d %d %d" % (s, a.w, a.h, len(pic)))
        shots.append((s, pic))
    open(os.path.join(a.out, "index.txt"), "w", encoding="ascii", newline="\n").write("\n".join(rows) + "\n")
    print("c857: %d pictures, %d bytes each (%d x %d 8-bit + CLUT)" % (len(rows), 12 + 512 + a.w * a.h, a.w, a.h))
    if a.sheet and shots:
        from PIL import Image, ImageDraw
        cols = 6
        sh = Image.new("RGB", (cols * (a.w + 6), ((len(shots) + cols - 1) // cols) * (a.h + 16)), (150, 146, 140))
        dr = ImageDraw.Draw(sh)
        for k, (s, pic) in enumerate(shots):
            bg = pic_over(pic, np.zeros((a.h, a.w, 3), np.uint8) + np.array((150, 146, 140), np.uint8))
            x, y = (k % cols) * (a.w + 6), (k // cols) * (a.h + 16)
            sh.paste(Image.fromarray(bg), (x, y))
            dr.text((x + 2, y + a.h + 2), s, fill=(0, 0, 0))
        sh.save(a.sheet)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
