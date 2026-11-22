"""C258 (Infrastructure #67): does a wall stop the car? The level STARTS at the first spot (package start, like
c234_spots), then per spot: pose the car facing the wall face, creep into it (throttle pulses = low speed, where Driver 1's
sphere test is tightest), then a full-throttle leg from the same pose. The car's centre must stay in front of the face
(Driver 1 stops the car's nose at the box: centre ~520 short of it); a centre past the face = a collision gap.

SPOTS="city:x,z,heading,bx,bz,hx,hz,theta[;city:...]" (Driver 1 units, heading rad, 0 = +z; the wall box as Driver 1 tests
it: centre, half sizes, theta 4096 units; = the 'arg' of devtools/c258_audit.py --spots), one city per session. A run
fails when the car centre ever enters the box (Driver 1 stops the nose at it: the centre stays ~520 out). Package = PROBE env (default 'd2 cities 44') + shell CHI_* (test levels:
CHI_<CITY>_DAY=..., DAY= for Chicago). Writes push.json.
"""
import json, math, os, sys, time
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 44")
sys.path.insert(0, str(dt.CHI))
import cityprofile                                             # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
SPOTS = []
for part in filter(None, os.environ.get("SPOTS", "").split(";")):
    city, rest = part.split(":")
    v = [float(t) for t in rest.split(",")]
    SPOTS.append((city.strip().lower(), v[0], v[1], v[2], tuple(v[3:8])))
if SPOTS:
    city, x, z = SPOTS[0][:3]
    c = cityprofile.PROFILES[KEY[city]].centre_d2
    ox, oz = -round(c[0] * 1.32), -round(c[1] * 1.32)
    os.environ["CHI_START_" + KEY[city]] = "%d,%d,0" % (round((x - ox) / 1.32), round((z - oz) / 1.32))
    if city == "chicago":
        _CHI_START = (round((x - ox) / 1.32), round((z - oz) / 1.32))
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_")})
CREEP = float(os.environ.get("CREEP", "8"))
SESSION = dict(day=os.environ.get("DAY", "var_infra62_chi17_day.lev"), night=os.environ.get("NIGHTLEV", "var_infra62_chi17_night.lev"),
               s4=True, dev_mode=True, env=ENV, start=globals().get("_CHI_START"))


DIAG = os.environ.get("DIAG") == "1"
STOPIN = os.environ.get("STOPIN") == "1"   # C314 (#100): end a full leg once the centre is 50 inside the box (sweeps)


def boxes_seen(s, seen):
    """the box FUN_8003FF0C tested last (copied to 0x800B7124 x / 712C z / 7164 theta / 7168 xs / 716C zs)"""
    import struct
    x, = struct.unpack("<i", s.ram(0x800B7124, 4)); z, = struct.unpack("<i", s.ram(0x800B712C, 4))
    th, xs, zs = struct.unpack("<3i", s.ram(0x800B7164, 12))
    seen[(x, z, th, xs, zs)] = seen.get((x, z, th, xs, zs), 0) + 1


def walk_dump(s, want):
    """DIAG=2: Driver 1's 2 x 2 cell walk at the car (RAM), objects of the wanted models with their RAM model data"""
    import importlib.util, struct
    from pathlib import Path
    sp = importlib.util.spec_from_file_location("cd", str(Path(__file__).with_name("c204_colldiag.py")))
    cd = importlib.util.module_from_spec(sp); sp.loader.exec_module(cd)
    x, y, z = s.pos()
    objs = cd.walk(s, x, z, lambda *a, **k: None)
    s.record("walk", detail="%d entries at %d %d" % (len(objs), x, z))
    for o in objs:
        ox, oy, oz = struct.unpack("<3i", s.ram(o, 12)); yang = s.ram(o + 0xD, 1)[0]
        mi = struct.unpack("<H", s.ram(o + 0xE, 2))[0]
        if want and mi not in want:
            continue
        mdl = struct.unpack("<I", s.ram(0x80115600 + 4 * mi, 4))[0]
        hdr = s.ram(mdl, 36) if mdl else b""
        info = ""
        if len(hdr) == 36:
            f = struct.unpack("<3hBB4h5i", hdr)
            coll = f[-1]
            nb = struct.unpack("<i", s.ram(coll, 4))[0] if coll else -1
            bx = [struct.unpack("<10h", s.ram(coll + 4 + 20 * k, 20)) for k in range(max(0, min(nb, 8)))]
            info = "shape %04x sph %d counts %s coll %08x n %d boxes %s" % (f[0] & 0xFFFF, f[5], f[6:9], coll & 0xFFFFFFFF, nb, bx)
        s.record("obj", detail="model %d at (%d,%d,%d) yang %d ptr %08x %s" % (mi, ox, oy, oz, yang, mdl, info))


def local(s, box):
    p = s.pos()
    bx, bz, hx, hz, th = box
    a = th * 2 * math.pi / 4096
    c, sn = math.cos(a), math.sin(a)
    dx, dz = p[0] - bx, p[2] - bz
    return dx * c - dz * sn, dz * c + dx * sn, p[1]


def crossed(l0, l1, box):
    """the centre went from one side of the box's thin axis to the other within its long extent"""
    hx, hz = box[2], box[3]
    if hx <= hz:
        return l0[0] * l1[0] < 0 and abs(l0[0]) >= hx and abs(l1[0]) >= hx and abs(l1[1]) < hz
    return l0[1] * l1[1] < 0 and abs(l0[1]) >= hz and abs(l1[1]) >= hz and abs(l1[0]) < hx


def depth(s, h, box):
    """how far the car centre is inside the box (> 0 = inside: a pass-through), as c258_audit.touches()"""
    p = s.pos()
    bx, bz, hx, hz, th = box
    a = th * 2 * math.pi / 4096
    c, sn = math.cos(a), math.sin(a)
    dx, dz = p[0] - bx, p[2] - bz
    return min(hx - abs(dx * c - dz * sn), hz - abs(dz * c + dx * sn))


def run(s):
    res = []
    city0 = SPOTS[0][0]
    s.menu("take_a_ride/%s" % city0)
    s.wait_world(what="start %s" % city0)
    if os.environ.get("PPM"):                     # C314 (#100) test aid: Ping pong word (C197: also the player's in-step wall checks)
        s.poke32(0x800937F8, int(os.environ["PPM"]))
    for k, (city, x, z, h, box) in enumerate(SPOTS):
        if city != city0:
            continue
        for leg in os.environ.get("LEGS", "creep,full").split(","):
            s.pose(x, z, h)
            if os.environ.get("DIAG") == "2" and leg == "creep":
                walk_dump(s, {int(v) for v in os.environ.get("MODELS", "").split(",") if v})
            d0 = depth(s, h, box)
            deepest = d0
            l_start = local(s, box)
            ylow = s.pos()[1]
            seen = {}
            t = time.time()
            if leg == "creep":
                while time.time() - t < CREEP:
                    s.hold("cross"); time.sleep(0.12); s.release(); time.sleep(0.3)
                    deepest = max(deepest, depth(s, h, box)); ylow = min(ylow, s.pos()[1])
                    if DIAG:
                        boxes_seen(s, seen)
            else:
                s.hold("cross")
                while time.time() - t < 3.0:
                    time.sleep(0.1); deepest = max(deepest, depth(s, h, box)); ylow = min(ylow, s.pos()[1])
                    if STOPIN and deepest > 50:      # C314 (#100): stop inside the box (a pass-through may end in water)
                        s.release(); s.hold("square"); time.sleep(1.0)
                        break
                    if DIAG:
                        boxes_seen(s, seen)
                s.release()
            d1 = depth(s, h, box)
            if os.environ.get("DIAG") == "2":            # C314 (#100): the 2 x 2 walk where the car stopped too
                walk_dump(s, {int(v) for v in os.environ.get("MODELS", "").split(",") if v})
            s.screenshot("%s_%d_%s" % (city, k, leg))
            p1 = s.pos()
            through = crossed(l_start, local(s, box), box)
            r = dict(city=city, spot=k, leg=leg, start=round(d0), deepest=round(deepest), end=round(d1),
                     moved=round(d1 - d0), pos=(p1[0], p1[1], p1[2]), crossed=through, ylow=ylow)
            if DIAG:
                r["boxes"] = sorted(seen, key=lambda b: -seen[b])[:8]
            res.append(r)
            s.record("push", detail=json.dumps(r))
            s.check("%s spot %d %s: centre never inside / through the wall box" % (city, k, leg),
                    deepest < 0 and not through, "deepest %d (inside > 0, start %d), crossed %s, end %s" % (deepest, d0, through, p1))
    (s.dir / "push.json").write_text(json.dumps(res))
