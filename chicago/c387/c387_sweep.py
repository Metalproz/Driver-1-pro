"""C387 (Infrastructure #110 12.11.): offline sweep of every Driver 2 city for drivable-floor answers that are not Driver 2's floor.
    python c387_sweep.py [CITY ...]   (chicago havana vegas rio; inputs from the player's Driver 2 discs via inputs.py)
For every road cell (Driver 2 surface >= 32: roads, junctions, bridges) on a STEP grid it takes Driver 2's own plane at the point
(level picked by the point's height, sdGetCell's rule) and computes what the C37 hook answers for the player car (driver_chicago.c
d2sf_entry_inner: triangle-kernel smoothing over +-R / +-R/2 with the centre plane's 'extension' for samples > 120 off, plus the +32
finite differences for the normal) twice: as built (the extension re-evaluated with the plane's region-local coordinates) and with
C387 (the plane continued from the query point). Reports per city: samples, samples whose answer is > TOL (64 D2) off Driver 2's
height or whose normal is off by > 10 deg, worst cases; and Driver 2's own height steps (> STEPH between samples 32 apart on one
road plane level) = D2 data, informative."""
import math, os, struct, sys, collections
HERE = os.path.dirname(os.path.abspath(__file__)); CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI)
import inputs
from d2surface import Surface, sbits
LEVS = {"chicago": "d2_CHICAGO.LEV", "havana": "d2_HAVANA.LEV", "vegas": "d2_VEGAS.LEV", "rio": "d2_RIO.LEV"}
STEP, R, TOL = int(os.environ.get("STEP", "128")), 512, int(os.environ.get("TOL", "64"))


def plane_at(s, x, z, vy):
    """d2sf_cell (driver_chicago.c) in python: the plane for (x, z) at query height vy (y up)."""
    buf = s._buffer(x, z)
    if buf is None or struct.unpack_from("<h", buf, 0)[0] != 2:
        return None
    lo = struct.unpack_from("<h", buf, 4)[0] & 0xFFFF
    cx, cz = (x - 512) & 1023, (z - 512) & 1023
    e = struct.unpack_from("<h", buf, 8 + 2 * ((((x - 512) >> 10) & 63) + (((z - 512) >> 10) & 63) * 64))[0]
    if e == -1:
        return None
    inlist, sp = False, 0
    if (e & 0x6000) == 0x2000:
        sp = lo + 2 * (e & 0x1FFF)
        for _ in range(16):
            thr = struct.unpack_from("<h", buf, sp)[0]
            if -256 - vy > thr:
                sp += 4
                if struct.unpack_from("<h", buf, sp)[0] == -0x8000:
                    break
            else:
                break
        sp += 2; inlist = True
        e = struct.unpack_from("<h", buf, sp)[0]
    for _ in range(8):
        if not e & 0x4000:
            break
        r, _p = s._bsp(buf, e & 0x3FFF, cx, cz)
        if r == 0x7FFF:
            if not inlist:
                return None
            sp += 4; e = struct.unpack_from("<h", buf, sp)[0]; continue
        e = r
    if e < 0:
        return None
    return s._plane(buf, e)


def h_from(s, pl, x0, z0, x, z, fixed):
    surf, a, b, c, d = pl
    if fixed and (surf & 0xE000) == 0x4000 and b == 0 and s.curves and not ((d >> 1 ^ d) & 0x40000000):
        k = (surf & 0x1FFF) - 32                          # a curve: its angle continued from the query point (no wrap)
        if 0 <= k < len(s.curves):
            from d2surface import ratan2
            mx, mz, gradient, hh = s.curves[k]
            a0, a1 = ratan2(mz - z0, mx - x0), ratan2(mz - z, mx - x)
            da = ((a1 - a0 + 2048) & 0xFFF) - 2048
            return s.height(pl, x0, z0) + (gradient * da) // 4096
    if not fixed or ((d >> 1 ^ d) & 0x40000000) or ((surf & 0xE000) == 0x4000 and b == 0) or not b or b == 0x4000:
        return s.height(pl, x, z)
    lx = a * (((x0 - 512) & 0xFFFF) + 512 + (x - x0)); ly = c * (((z0 - 512) & 0xFFFF) + 512 + (z - z0))
    return -d - int((lx + ly) / b)


def answer(s, pl, x, z, vy, fixed):
    """(T0, gx, gz) as d2sf_entry_inner computes them for the player (smoothing on)."""
    h0 = s.height(pl, x, z)
    gx0 = (h_from(s, pl, x, z, x + 32, z, fixed) - h0) / 32.0; gz0 = (h_from(s, pl, x, z, x, z + 32, fixed) - h0) / 32.0
    sd = ((1, 0), (-1, 0), (0, 1), (0, -1))
    npl = [plane_at(s, x + dx * R, z + dz * R, vy) for dx, dz in sd]
    if all(q == pl for q in npl):
        return h0, gx0, gz0
    hk, hh = [0] * 4, [0] * 4
    for pas, rr, arr in ((0, R, hk), (1, R // 2, hh)):
        for k, (dx, dz) in enumerate(sd):
            qx, qz = x + dx * rr, z + dz * rr
            q = npl[k] if pas == 0 else plane_at(s, qx, qz, vy)
            ext = h_from(s, pl, x, z, qx, qz, fixed)
            hq = s.height(q, qx, qz) if q else ext
            arr[k] = ext if abs(hq - ext) > 120 else hq
    T0 = (6 * h0 + 2 * sum(hh) + sum(hk)) / 18.0
    gx = 0.5 * (hh[0] - hh[1]) / R + 0.5 * (hk[0] - hk[1]) / (2 * R)
    gz = 0.5 * (hh[2] - hh[3]) / R + 0.5 * (hk[2] - hk[3]) / (2 * R)
    return T0, gx, gz


def sweep(city):
    s = Surface(inputs.path(LEVS[city]))
    xs = sorted({(rx * 65536) - s.half_x + 512 for rz_rx in s.regions for rx in [rz_rx % s.across]})
    zs_all = sorted({(rz_rx // s.across) * 65536 - s.half_z + 512 for rz_rx in s.regions})
    n = 0; bad = {False: [], True: []}; steps = 0
    for key in s.regions:
        rx, rz = key % s.across, key // s.across
        x0, z0 = rx * 65536 - s.half_x + 512, rz * 65536 - s.half_z + 512
        for zz in range(z0, z0 + 65536, STEP):
            for xx in range(x0, x0 + 65536, STEP):
                levels = s.levels(xx, zz)
                if not levels:
                    continue
                for (htop, typ) in levels:
                    if typ < 32 or typ & 0x8000:
                        continue
                    pl = plane_at(s, xx, zz, htop + 40)
                    if pl is None or pl[0] < 32:
                        continue
                    h0 = s.height(pl, xx, zz)
                    if abs(h0 - htop) > 2:
                        continue
                    n += 1
                    for fixed in (False, True):
                        T0, gx, gz = answer(s, pl, xx, zz, htop + 40, fixed)
                        g0x = (h_from(s, pl, xx, zz, xx + 32, zz, True) - h0) / 32.0
                        g0z = (h_from(s, pl, xx, zz, xx, zz + 32, True) - h0) / 32.0
                        dang = abs(math.degrees(math.atan(math.hypot(gx, gz))) - math.degrees(math.atan(math.hypot(g0x, g0z))))
                        if abs(T0 - h0) > TOL or dang > 10:
                            bad[fixed].append((round(T0 - h0), round(dang), xx, zz, htop))
                    h1 = s.height(pl, xx + 32, zz)
                    if (xx - 512) & 0xFFFF < 65536 - 64 and abs(h1 - h0) > int(os.environ.get("STEPH", "120")):
                        steps += 1
    return n, bad, steps


if __name__ == "__main__":
    for city in (sys.argv[1:] or list(LEVS)):
        n, bad, steps = sweep(city)
        for fixed in (False, True):
            b = bad[fixed]
            worst = sorted(b, key=lambda t: -abs(t[0]))[:5]
            print("%-8s %s: %d road samples, %d off Driver 2 (> %d D2 or > 10 deg), worst %s" % (
                city, "C387" if fixed else "as built", n, len(b), TOL, worst))
        print("%-8s Driver 2's own steps > %s within one road plane: %d" % (city, os.environ.get("STEPH", "120"), steps), flush=True)
