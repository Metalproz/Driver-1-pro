"""C252 ULTRA SPEED (Infrastructure #64 08.11.): SPD2 0x800933CC = 1 SUPER SPEED (thrust word THRS 0x800933B8 = 2 x base),
2 ULTRA SPEED (4 x base). Take a Ride CITY (default miami): THRS for 0 / 1 / 2, then a straight-line drive of SECS (default 6)
per value from the same posed start (pose x / z / heading of the level start), best speed in units / s."""
import math, os, time

_E = os.environ
SESSION = dict(day=_E.get("DAY44", "var_infra59_chi16_day.lev"), night=_E.get("NIGHT44", "var_infra59_chi16_night.lev"), s4=True)
SPD2, THRS = 0x800933CC, 0x800933B8


def best(s, secs):
    t = time.time(); last = s.pos(); lt = t; vmax = 0
    s.hold("cross")
    while time.time() - t < secs:
        time.sleep(0.1)
        p = s.pos(); now = time.time()
        vmax = max(vmax, math.hypot(p[0] - last[0], p[2] - last[2]) / (now - lt)); last, lt = p, now
    s.release()
    return vmax


def run(s):
    s.menu("take_a_ride/%s" % _E.get("CITY", "miami")); s.wait_world(what="start")
    x, y, z, h, _m = s.car(0)
    th = {}
    sp = {}
    for v in (0, 1, 2):
        s.poke32(SPD2, v); time.sleep(0.5); th[v] = s.word(THRS)
        s.pose(x, z, h); time.sleep(1.0)
        sp[v] = best(s, float(_E.get("SECS", "6")))
    s.poke32(SPD2, 0)
    s.record("speeds", detail="THRS %s, best units/s %s" % (th, {k: round(v) for k, v in sp.items()}))
    base = th[0] or 4096
    s.check("THRS: SUPER 2 x, ULTRA 4 x the base", th[1] == 2 * base and th[2] == 4 * base, "%s" % th)
    s.check("ULTRA faster than SUPER faster than normal", sp[2] > sp[1] > sp[0], "%s" % sp)
    s.check("alive", s.alive())
