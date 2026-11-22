"""C336 Driver 2's traffic-light cycle (Infrastructure #103 11.11.): Take a Ride CITY (default chicago); samples Driver 1's
light words NS 0x80097054 / WE 0x80097050 with the frame counter 0x800970D8 for ~20 s and checks them against Driver 2's
TrafficLightCycle (512 frames: phase 0 red 256, green 150, amber 50, red 56; phase 1 shifted by 256) as Driver 1 values
(3 green, 4 amber, 1 red). With CHI_C336 unset: records Driver 1's own cycle (no check)."""
import os, time

from runner.session import probe_env

CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"),
               s4=True, env=probe_env(os.environ.get("C336_PROBE", "d2 cities 49")))


def d2(exit, t):
    c = t & 511
    if exit == 0:
        if c < 256: return 1
        c -= 256
    elif c > 255: return 1
    return 3 if c < 150 else (1 if c >= 200 else 4)


def run(s):
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what=CITY)
    on = os.environ.get("CHI_C336") == "1"
    bad, n, seen = 0, 0, set()
    t0 = time.time()
    while time.time() - t0 < 20:
        fc, ns, we = s.word(0x800970D8), s.word(0x80097054), s.word(0x80097050)
        fc2 = s.word(0x800970D8)
        if 0 <= fc2 - fc <= 2:                         # a near-consistent sample (at most 2 frames in between)
            n += 1; seen.add((ns, we))
            if on and all((ns, we) != (d2(0, f), d2(1, f)) for f in range(fc - 1, fc2 + 2)):
                bad += 1
        time.sleep(0.05)
    s.record("states seen", detail="%d samples, (NS, WE) %s" % (n, sorted(seen)))
    if on:
        s.check("Driver 2's cycle", n > 50 and bad == 0 and len(seen) >= 3, "%d of %d samples off" % (bad, n))
    s.screenshot("street")
