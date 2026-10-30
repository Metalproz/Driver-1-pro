"""minimap_cal.py - C154 corner-minimap calibration for the Driver 2 cities (Infrastructure 30.10.).

User (probe 'd2 cities 8'): a car in the middle of the road shows beside / off the road on the corner minimap.
Measured (runner c154_minimap + devtools/mapcal.py, GPU capture of the minimap tiles): the engine draws the player at map
texel corner (col + 48, row + 48) (0x800563CC: col = x_off + z / scale, row = y_off + x / scale, C truncation), and the
shipped frames put that 1-3 map px from the road under the car (Havana +1.9..+2.5 / -0.6..-1.2 in game; offline over all
D2 road centre lines: Chicago +2.0 / -1.3, Havana +2.1 / -1.1, Las Vegas +2.7 / -2.1, Rio +0.5 / +0.8, spread +-1 px from
the truncation (sign-dependent) and the maps' own scale).

Truth = Driver 2's overlay fitted to Driver 2's road centre lines (STRAIGHTS2 / CURVES2 of the D2 LEV, `python
minimap_cal.py fit CITY`): D2 overlay pixel (continuous, pixel i spans [i, i + 1)) of D2 world (x2, z2):
    px = xo + DX0 + BX * x2 / s2,  py = yo + DY0 - BZ * z2 / s2      (overmap.c overlaidmaps (xo, yo, .., s2))
(D2's own formula is xo + 49 + x2 / s2: within ~1 px except Rio; the maps are hand-drawn, BX / BZ = their scale vs s2.)

Engine side (exe c154_patches): with MSZ != 0 (zero-block words MSZ / MBZ / MSX / MBX 0x80093760..6C, plugin from the
city's mapcal.bin) 0x800563CC computes col = x_off + (z + MBZ) / MSZ - 1024, row = y_off + (x + MBX) / MSX - 1024: per-axis
scale, a positive dividend (floor instead of truncation toward zero) and a sub-pixel offset, so the marker sits on the
nearest texel corner of the true position everywhere (+-0.5 px). MSZ = 0 (Driver 1 cities, older packages) = Driver 1.
The frame's x_off / y_off are the calibrated whole pixels (also right, to +-1 px, for an exe without c154).
PS1: pure exe + 4 data words per city (city data block)."""
from __future__ import annotations

import math
import os
import struct
import sys

# DX0, BX, DY0, BZ per city (fit 30.10., road colours: Chicago 4 / 6 / 15, Havana 0 / 6 / 7 / 11 / 15, Las Vegas 1 / 3 / 4,
# Rio 5 / 11; on-road share of the centre-line samples 0.92 / 0.99 / 0.60 / 0.47)
CAL = {"CHICAGO": (48.812, 0.99562, 48.695, 0.99460),
       "HAVANA": (49.313, 1.00143, 48.883, 1.00181),
       "VEGAS": (49.624, 0.99078, 47.837, 0.99422),
       "RIO": (47.940, 1.00153, 47.073, 1.00066)}
ROADS = {"CHICAGO": (4, 6, 15), "HAVANA": (0, 6, 7, 11, 15), "VEGAS": (1, 3, 4), "RIO": (5, 11)}
WINDOW = 48                     # the engine draws the player at texel corner (col + 48, row + 48) (measured, c154_minimap)
K = 1024                        # whole pixels added to keep the dividend positive (the exe subtracts them again)


def engine(city: str, frame, centre_d2, scale_ws: float):
    """(frame', (MSZ, MBZ, MSX, MBX)) for the CITY 3 entry: frame' = frame with the calibrated x_off / y_off."""
    from d2overlay import CITY
    xo, yo, w2, h2, _t, _d, s2 = CITY[city]
    dx0, bx, dy0, bz = CAL[city]
    ox, oz = -round(centre_d2[0] * scale_ws), -round(centre_d2[1] * scale_ws)
    words = []
    offs = []
    # column (world z): col_t = h2 - yo - DY0 - BZ * oz / (S s2) + z1 * BZ / (S s2)
    # row (world x):    row_t = xo + DX0 - BX * ox / (S s2) + x1 * BX / (S s2)
    for a0, b, o in ((h2 - yo - dy0, bz, oz), (xo + dx0, bx, ox)):
        sc = round(scale_ws * s2 / b)                 # D1 units per map pixel on this axis
        C = a0 - b * o / (scale_ws * s2) + 0.5 - WINDOW   # col / row of the texel corner nearest the true position, at 0
        whole = math.floor(C)
        offs.append(whole)
        words += [sc, round((C - whole + K) * sc)]
    f = list(frame)
    f[0], f[1] = offs[0], offs[1]
    return tuple(f), tuple(words)


def apply(city: str, frame, adir: str | None = None):
    """build_package: the calibrated frame for a D2 city's minimap; writes <adir>/mapcal.bin (MSZ, MBZ, MSX, MBX) when
    adir is given. CHI_C154=0 (or a city without a fit) = the frame as stored, no mapcal.bin."""
    import cityprofile, worldscale
    path = os.path.join(adir, "mapcal.bin") if adir else None
    if not frame or os.environ.get("CHI_C154") == "0" or city not in CAL:
        if path and os.path.exists(path):
            os.remove(path)
        return frame
    f, words = engine(city, frame, cityprofile.PROFILES[city].centre_d2, worldscale.SCALE)
    if path:
        open(path, "wb").write(struct.pack("<4i", *words))
    return f


def fit(city: str):
    """Offline: fit CAL[city] (numpy; reads the D2 LEV through inputs)."""
    os.environ["CHI_CITY"] = city
    import numpy as np
    import inputs, cityprofile as cp
    from d2overlay import Overlay
    from levfile import Lev
    ov = Overlay(inputs.path(cp.P.lev_day), city)
    lev = Lev.parse(open(inputs.path(cp.P.lev_day), "rb").read())
    L = {l.type: l.data for sec in (lev.loadtime, lev.inmem) for l in sec.lumps}
    pts = []
    for i in range(struct.unpack_from("<i", L[40], 0)[0]):
        mx, mz, length, _b, ang = struct.unpack_from("<iiHhh", L[40], 4 + 28 * i)
        a = ang * 2 * math.pi / 4096
        for t in range(-length // 2, length // 2 + 1, 128):
            pts.append((mx + math.sin(a) * t, mz + math.cos(a) * t))
    for i in range(struct.unpack_from("<i", L[41], 0)[0]):
        mx, mz, s0, e0 = struct.unpack_from("<iihh", L[41], 4 + 28 * i)
        nl, _ld, ins, _ai = struct.unpack_from("<BBbB", L[41], 4 + 28 * i + 24)
        r = ins * 1024 + (nl & 15) * 256
        for k in range(s0, (e0 if e0 >= s0 else e0 + 4096) + 1, 16):
            a = k * 2 * math.pi / 4096
            pts.append((mx + math.sin(a) * r, mz + math.cos(a) * r))
    P = np.array(pts); s = ov.scale
    img = np.frombuffer(bytes(ov.px), np.uint8).reshape(ov.h, ov.w)
    isroad = np.isin(np.arange(16), ROADS[city])
    X, Z = P[:, 0] / s, P[:, 1] / s
    mx, mz = X.mean(), Z.mean()

    def frac(a, b, c, d):
        px = np.floor(ov.xo + a + mx + (X - mx) * b).astype(int); py = np.floor(ov.yo + c - mz - (Z - mz) * d).astype(int)
        ok = (px >= 0) & (px < ov.w) & (py >= 0) & (py < ov.h)
        return isroad[img[py[ok], px[ok]]].mean()
    a, b, c, d = 49.0, 1.0, 49.0, 1.0
    A = np.arange(46, 52.01, 0.125); B = np.arange(0.985, 1.0151, 0.001)
    for _ in range(2):
        F = np.array([[frac(ai, bi, c, d) for bi in B] for ai in A]); w = np.where(F >= 0.97 * F.max(), F, 0)
        a = (w.sum(1) * A).sum() / w.sum(); b = (w.sum(0) * B).sum() / w.sum()
        F = np.array([[frac(a, b, ci, di) for di in B] for ci in A]); w = np.where(F >= 0.97 * F.max(), F, 0)
        c = (w.sum(1) * A).sum() / w.sum(); d = (w.sum(0) * B).sum() / w.sum()
    print('"%s": (%.3f, %.5f, %.3f, %.5f),   # on road %.3f' % (city, a + mx - b * mx, b, c - mz + d * mz, d, frac(a, b, c, d)))


if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    if len(sys.argv) > 2 and sys.argv[1] == "fit":
        fit(sys.argv[2].upper())
    else:                       # the engine words for each city (frame from the shipped levels' PMAP trailer)
        import cityprofile, worldscale
        FR = {"CHICAGO": (290, 141, 672, 384, 2556, 2831), "HAVANA": (128, 224, 352, 544, 2235, 2703),
              "VEGAS": (319, 29, 672, 288, 3005, 2523), "RIO": (244, 149, 576, 416, 1258, 2703)}
        for c in CAL:
            print(c, FR[c], "->", *engine(c, FR[c], cityprofile.PROFILES[c].centre_d2, worldscale.SCALE))
