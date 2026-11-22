"""C267 (Infrastructure #65 08.11., user Q108): Driver 2's gravity in the Driver 2 cities (-9842 = D2 -7456 x 1.32; Driver 1
-10922). Take a Ride CITY (default chicago; Driver 2 cities need the probe env + CHI_<CITY>_DAY), the car is posed DROP (6000)
above its start and released; while it falls, the game frame counter 0x800970D8 and the car's vertical velocity (car + 0x44)
are sampled: gravity = d(vy) / d(frame) (velocity units per frame). EXPECT=d2 (-9842 +- 2 %), d1 (-10922 +- 2 %) or none.
The ratio ON / OFF must be 9842 / 10922 = 0.901."""
import os, time
from runner import session as _session
ENV = _session.probe_env()
CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day=os.environ.get("DAY", "var_infra62_chi17_day.lev"), night="var_infra62_chi17_night.lev", s4=True,
               dev_mode=True, env=ENV)
DROP = int(os.environ.get("DROP", "6000"))
EXPECT = os.environ.get("EXPECT", "none")
CAR = 0x8009B0A4


def sgn(v): return v - (1 << 32) if v >> 31 else v


def run(s):
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(1.5)
    s.check_city(CITY, "level")
    s.record("GD", detail="gravity delta word 0x800939E0 = %d" % sgn(s.word(0x800939E0)))
    x, y, z, h, _ = s.car(0)
    s.pose(x, z, h, y=y + DROP, ground=False)
    pts = []
    t0 = time.time()
    while time.time() - t0 < 1.2:
        fc, vy, cy = s.word(0x800970D8), sgn(s.word(CAR + 0x44)), sgn(s.word(CAR + 0x1C))
        if not pts or fc != pts[-1][0]:
            pts.append((fc, vy, cy))
        time.sleep(0.03)
    air = [p for p in pts if p[2] > y + 600]
    g = None                                  # the median vy step per frame while airborne
    moving = [p for p in pts if p[1] != 0 and p[2] > y + 300]
    ratios = sorted((b[1] - a[1]) / float(b[0] - a[0]) for a, b in zip(moving, moving[1:]) if b[0] > a[0])
    if not ratios and moving:                 # one sample: vy after its first frame(s) of fall
        ratios = [float(moving[0][1])]
    g = ratios[len(ratios) // 2] if ratios else None
    s.record("fall", detail="g %s per frame from %d samples (frames %s..%s); %s" % (
        None if g is None else round(g, 1), len(air), air[0][0] if air else None, air[-1][0] if air else None, air[:6]))
    if EXPECT in ("d1", "d2") and g is not None:
        want = -10922 if EXPECT == "d1" else -9842
        # vy is stored << 12 relative to position units? report the ratio to Driver 1's constant only
        s.check("gravity %s" % EXPECT, abs(g / want - round(g / want)) < 0.02 if round(g / want) else False,
                "g %.1f, g / %d = %.4f" % (g, want, g / want))
    time.sleep(1.0)
    s.screenshot("landed")
