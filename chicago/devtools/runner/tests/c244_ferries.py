"""C244 (Infrastructure #93 10.11.): Havana's two extra FERRY stand-ins (level-100 mission props, the ends of ferry 2 at D2
(315750, 130740) / (315723, 135960)) are out of free roam with CHI_C244=1 (draw + collision: their cell-list entries are
unlinked; Driver 2 draws level-100 sub-lists only for event cameras, cell.c GetFirstPackedCop). Take a Ride Havana starts
on land south of ferry 2 (package start CHI_START_HAVANA, D2 units), facing north. Checks: the cell lists of the loaded
regions hold no FERRY (model 1476) object near the two placements (C244 on) / hold them (EXPECT=listed, C244 off), the
game stays alive. Screenshot 'ahead' looks at the placements. START=x,z overrides the start (D2)."""
import os, time, struct, math
from runner import session as _session
os.environ.setdefault("CHI_C244_LOG", "1")
_st = os.environ.get("START", "315750,126000")
os.environ["CHI_START_HAVANA"] = _st + ",0"
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_")})
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, dev_mode=True, env=ENV)
EXPECT = os.environ.get("EXPECT", "hidden")
FERRY = 1476


def sg(v): return v - (1 << 32) if v >> 31 else v


def ferry_listings(s):
    """every listing of a FERRY object in the 4 loaded region slots: [(slot, cell, x, y, z)]"""
    N, heads, lst, objs = s.word(0x8009733C), s.word(0x800970E0), s.word(0x800970D4), s.word(0x80097108)
    if not (0 < N <= 64) or not heads or not lst or not objs:
        return None
    hr = s.ram(heads, 2 * 4 * N * N)
    hs = struct.unpack("<%dH" % (4 * N * N), hr)
    used = [h for h in hs if h != 0xFFFF]
    if not used:
        return []
    lr = s.ram(lst, 4 * 0x4000)
    out, ocache = [], {}
    for c, h in enumerate(hs):
        k, g = h, 0
        while k != 0xFFFF and g < 0x400 and 4 * k + 4 <= len(lr):
            o, nx = struct.unpack_from("<HH", lr, 4 * k)
            if o not in ocache:
                ocache[o] = struct.unpack("<4i", s.ram(objs + 16 * o, 16))
            ob = ocache[o]
            if ((ob[3] >> 16) & 0xFFFF) == FERRY:
                out.append((c // (N * N), c % (N * N), ob[0], ob[1], ob[2]))
            k, g = nx, g + 1
    return out


def run(s):
    s.menu("take_a_ride/havana/car=0")
    s.wait_world(what="start havana"); time.sleep(2.0)
    s.check_city("havana", "level")
    x, y, z, h, _ = s.car(0)
    s.record("start", detail="car D1 (%d, %d, %d) heading %.0f deg, drown %d" % (x, y, z, math.degrees(h), sg(s.word(0x80097004))))
    fl = ferry_listings(s)
    s.record("ferry listings", detail=str(fl))
    near = [f for f in (fl or []) if abs(f[2] - x) < 30000 and abs(f[4] - z) < 30000]
    if EXPECT == "listed":
        s.check("C244 off: the ferry-2 stand-ins are listed (drawn)", len(near) >= 1, str(near))
    else:
        s.check("C244 on: no FERRY stand-in listed near the start", fl is not None and len(near) == 0, str(near))
    s.screenshot("ahead")
    s.drive(4.0, h)
    time.sleep(1.0)
    fl2 = ferry_listings(s)
    near2 = [f for f in (fl2 or []) if abs(f[2] - x) < 30000 and abs(f[4] - z) < 30000]
    s.record("after drive", detail="car %s listings near %s" % (s.pos(), near2))
    if EXPECT != "listed":
        s.check("C244 on: still none after driving", len(near2) == 0, str(near2))
    s.screenshot("driven")
    s.check("alive", s.alive(), "")
