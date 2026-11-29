"""C712 (Infrastructure #262 28.11., user probe 62: no cars render, traffic + own car, also on foot): fresh-level car
visibility. Take a Ride CITY (default miami), own car. DrawCar FUN_8003A698 writes the car's draw matrix 0x800AF6A0 + 32 x car
only AFTER its cull call passes, so a nonzero matrix = the car was drawn. The test also ZEROES the whole table (cars 1..24) and
waits: every car near the camera must get its matrix back (C678 r2 read this stale table: zero = 'camera inside' = culled for
good). Checks in the car, then on foot (car 24 = the parked own car). 3 shots each. Package / env = the copy as it is (--reuse
of a probe-exact copy) + PROBE / probes.json env (session.probe_env) unless RUNNER_NO_PROBE_ENV=1.
#268 (28.11., probe 64 OpenGL 'FAIL 3/4'): the >= 1 rule failed whenever the only near car was BEHIND the camera (Miami OpenGL:
car 20, 8737 away, 163 deg off the view axis) or hidden on purpose by C678 (camera inside its box: car 22 parked beside the
on-foot camera). The check now counts only cars IN FRONT: inside the view cone (view axis = camera -> car 0, NOTES #154; half
angle atan(200 / scr_z) - 5 deg) and not inside C678's box (the same test as driver_gameplay.c c678_hide with the C712 record
matrix and CHI_C678_BX / BZ / BYD / BYU). Every such car must be drawn again from the zeroed table; car 24 on foot as before.
The census (dx / dz / angle, F front / E edge / B behind / H C678 box) is recorded 4 times per phase."""
import importlib.util, math, os, struct, time
from pathlib import Path
from runner import session as _session
ENV = {} if os.environ.get("RUNNER_NO_PROBE_ENV") == "1" else _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "miami")
NEAR = int(os.environ.get("NEAR", "9000"))
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)
CB, CSZ, MAT, CAM = 0x8009B0A4, 0x18C, 0x800AF6A0, 0x8008A8F0
_C720 = {}


def c678_inside(s, k, cam):
    """driver_gameplay.c c678_hide with C712: camera inside car k's box in car space (only when C678 is on)."""
    if os.environ.get("CHI_C678") != "1":
        return None
    if os.environ.get("CHI_C720") == "1":        # #270 C720: the car's real body box (c720_near.inside_body)
        if "c7" not in _C720:
            sp = importlib.util.spec_from_file_location("c720_near_mod", Path(__file__).with_name("c720_near.py"))
            _C720["c7"] = importlib.util.module_from_spec(sp); sp.loader.exec_module(_C720["c7"])
        ins, l, _box = _C720["c7"].inside_body(s, k)
        return l if ins else None
    cb = CB + CSZ * k
    w = list(struct.unpack("<5I", s.ram(cb + 4, 20)))
    w[0] ^= 0xFFFFFFFF; w[1] ^= 0xFFFF; w[3] ^= 0xFFFFFFFF; w[4] ^= 0xFFFF
    mm = []
    for i in range(9):
        v = (w[i >> 1] >> (16 * (i & 1))) & 0xFFFF
        mm.append(v - 0x10000 if v & 0x8000 else v)
    if not any(mm):
        return None
    if struct.unpack("<I", s.ram(0x8009D8E0, 4))[0]:
        mm = [m >> 2 for m in mm]
    x, y, z = struct.unpack("<3i", s.ram(cb + 0xC8, 12))
    v = (cam[0] - x, cam[1] + y, cam[2] - z)
    l = [sum(mm[3 * i + j] * v[i] for i in range(3)) >> 12 for j in range(3)]
    e = lambda n, d: int(os.environ.get(n) or d)
    bx, bz, byd, byu = e("CHI_C678_BX", 450), e("CHI_C678_BZ", 800), e("CHI_C678_BYD", 300), e("CHI_C678_BYU", 1100)
    return l if (-bx < l[0] < bx and -bz < l[2] < bz and -byu < l[1] < byd) else None


def census(s, view=None):
    """#268: view = camera -> player car 0 (the real view direction, NOTES #154; camera yaw is not); per near car: dot / angle off
    the view axis vs the half angle atan(200 / scr_z 0x800970E4). F = in front inside the cone (margin 5 deg), E = edge, B = behind."""
    cam = struct.unpack("<3i", s.ram(CAM, 12))
    c0 = struct.unpack("<3i", s.ram(CB + 0xC8, 12))
    if view is None:
        view = (c0[0] - cam[0], c0[2] - cam[2])
    vl = math.hypot(*view) or 1.0
    scrz = struct.unpack("<h", s.ram(0x800970E4, 2))[0] or 256
    half = math.degrees(math.atan(200.0 / scrz))
    mats = s.ram(MAT, 32 * 25)
    near = drawn = front = fdrawn = 0; rows = []; fmiss = []
    for k in range(1, 25):
        x, y, z = struct.unpack("<3i", s.ram(CB + CSZ * k + 0xC8, 12))
        if (x, z) == (0, 0) or z == 107500 and x == 0:
            continue
        d = math.hypot(x - cam[0], z - cam[2])
        if d > NEAR:
            continue
        near += 1
        m = any(mats[32 * k: 32 * k + 18])
        drawn += m
        dx, dz = x - cam[0], z - cam[2]
        cosang = (dx * view[0] + dz * view[1]) / (vl * (d or 1.0))
        ang = math.degrees(math.acos(max(-1.0, min(1.0, cosang))))
        cls = "B" if cosang <= 0 else ("F" if ang < half - 5 else "E")
        if c678_inside(s, k, cam):
            cls = "H"
        if cls == "F":
            front += 1; fdrawn += m
            if not m:
                fmiss.append(k)
        rows.append("%d:%d%s%s(dx %d dz %d off %.0f)" % (k, d, "" if m else "!", cls, dx, dz, ang))
    ang3 = struct.unpack("<3h", s.ram(0x80096C48, 6))
    info = " ".join(rows) + " | cam %s car0 %s view (%d,%d) half %.1f scrz %d camang %s" % (cam, c0, view[0], view[1], half, scrz, ang3)
    return near, drawn, info, front, fdrawn, fmiss


def phase(s, label):
    s.poke32(0x800973B4, 0)
    for k in range(1, 25):                       # fresh-level state: no car has a draw matrix yet
        for i in range(8):
            s.poke32(MAT + 32 * k + 4 * i, 0)
    gi.frames(s, 30)
    near, drawn, rows, front, fdrawn, fmiss = census(s)
    s.record("%s census" % label, detail="near %d drawn %d front %d front-drawn %d [%s] (! = never drawn)" % (near, drawn, front, fdrawn, rows))
    s.check("%s: every near car IN FRONT of the camera (view cone, not inside C678's box) is drawn again from a zeroed table"
            % label, not fmiss, "front %d drawn %d missed %s (near %d drawn %d)" % (front, fdrawn, fmiss, near, drawn))
    for i in range(3):
        s.screenshot("%s_%d" % (label, i + 1)); gi.frames(s, 20)
        n2, d2, r2, f2, fd2, fm2 = census(s)
        s.record("%s census +%d" % (label, 20 * (i + 1)), detail="near %d drawn %d front %d front-drawn %d missed %s [%s]" % (n2, d2, f2, fd2, fm2, r2))
    return near, drawn


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY); time.sleep(4)
    phase(s, "in_car")
    gi.get_out(s, "own car")
    gi.frames(s, 30)
    near, drawn = phase(s, "on_foot")
    m24 = any(s.ram(MAT + 32 * 24, 18))
    s.check("on foot: the parked own car (24) is drawn", m24, "")
