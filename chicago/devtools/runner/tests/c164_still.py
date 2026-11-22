"""C164 big vehicles at standstill (Infrastructure #6 31.10.; user 'd2 cities 12': bus burns out, micro-moves, vibrates with no
input). Take a Ride CITY (default chicago), NIGHT=1, CAR=N (car list entry, 0 = own car), IDLE s (default 10) with no input
after SETTLE s. Samples every 0.1 s: position, the rotation matrix (pitch / roll terms m[1][0..2] of car +4), the front / rear
wheel slip speeds (car +0x10C / +0x110 = StepOneCar's max wheel slide speed, the tyre-smoke source) and wheel speed +0x104.
Checks: horizontal drift <= 8, y swing <= 6, matrix jitter (max frame-to-frame change of m[1][*]) <= 16, slip speeds small
(<= 2000; Driver 1 cars idle at ~0). TWST words (0x800937B0, exe c165) recorded. Shot: end."""
import math, os, struct, time

from runner.session import CARS, CAR_SIZE

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT", "0") == "1"
CAR = int(os.environ.get("CAR", "0"))
IDLE = float(os.environ.get("IDLE", "10"))
SETTLE = float(os.environ.get("SETTLE", "3"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    if CITY in ("chicago", "havana", "vegas", "rio"):
        s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if NIGHT else "", CAR))
    else:
        s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY)
    s.release()
    time.sleep(SETTLE)
    tw = [s.word(0x800937B0 + 4 * i) for i in range(8)]
    s.record("twst", detail=" ".join("%08X" % w for w in tw))
    samples = []; nears = []
    t = time.time()
    while time.time() - t < IDLE:
        raw = s.ram(CARS, 0x120)
        m = struct.unpack_from("<9h", raw, 4)
        x, y, z = struct.unpack_from("<3i", raw, 0x18)
        fv, rv = struct.unpack_from("<2i", raw, 0x10C)
        ws = struct.unpack_from("<i", raw, 0x104)[0]
        av = struct.unpack_from("<6i", raw, 0x58)
        near = 1 << 30
        allc = s.ram(CARS + CAR_SIZE, CAR_SIZE * 24)
        for i in range(24):
            ax, az = struct.unpack_from("<i", allc, CAR_SIZE * i + 0xC8)[0], struct.unpack_from("<i", allc, CAR_SIZE * i + 0xD0)[0]
            if ax or az:
                near = min(near, int(math.hypot(ax - x, az - z)))
        nears.append(near)
        samples.append((x, y, z, m, fv, rv, ws, av))
        time.sleep(0.1)
    xs = [p[0] for p in samples]; ys = [p[1] for p in samples]; zs = [p[2] for p in samples]
    drift = math.hypot(xs[-1] - xs[0], zs[-1] - zs[0])
    yswing = max(ys) - min(ys)
    jit = 0
    for a, b in zip(samples, samples[1:]):
        jit = max(jit, max(abs(a[3][k] - b[3][k]) for k in (3, 4, 5)))
    slip = max(max(abs(p[4]), abs(p[5])) for p in samples)
    wsm = max(abs(p[6]) for p in samples)
    import statistics as st
    avs = [[p[7][k] for p in samples] for k in range(6)]
    s.record("car +0x58..0x6C", detail=" ".join("%d..%d sd %.0f" % (min(a), max(a), st.pstdev(a)) for a in avs))
    s.record("trace", detail=" ".join("(%d,%d,%d|%d,%d,%d)" % (p[0] - xs[0], p[1], p[2] - zs[0], p[3][3], p[3][4], p[3][5]) for p in samples[::6]))
    moved_at = next((k for k in range(1, len(samples)) if math.hypot(samples[k][0] - xs[0], samples[k][2] - zs[0]) > 4), None)
    s.record("traffic", detail="nearest AI car min %d; first move at sample %s (nearest then %s)" % (
        min(nears), moved_at, nears[moved_at] if moved_at is not None else "-"))
    s.record("idle", detail="%d samples: drift %.0f, y %d..%d (swing %d), matrix jitter %d, slip max %d, wheel speed max %d, m11 %d" % (
        len(samples), drift, min(ys), max(ys), yswing, jit, slip, wsm, samples[-1][3][4]))
    s.check("no drift", drift <= 8, "%.0f" % drift)
    s.check("no bounce", yswing <= 6, str(yswing))
    s.check("no vibration", jit <= 16, str(jit))
    s.check("no wheelspin", slip <= 2000, str(slip))
    s.screenshot("end")
