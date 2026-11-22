"""C165 turning per car (Infrastructure #6 31.10.): Take a Ride CITY (default chicago), CAR=N (car list entry, 0 = own car).
Throttle ACCEL s straight, then throttle + RIGHT (or LEFT=1) for TURN s. Records speed (car +0x108) and the heading change per
0.1 s, the yaw rate over the turn (deg / s), the turn radius estimate, steer word +0xF4, front / rear slip (+0x10C / +0x110).
TWST words recorded. Shots: before the turn, after."""
import math, os, struct, time

from runner.session import CARS, BTN

CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "0"))
ACCEL = float(os.environ.get("ACCEL", "3"))
TURN = float(os.environ.get("TURN", "3"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def sample(s):
    raw = s.ram(CARS, 0x120)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    fx, fz = struct.unpack_from("<h", raw, 8)[0], struct.unpack_from("<h", raw, 20)[0]
    steer, = struct.unpack_from("<i", raw, 0xF4)
    spd, = struct.unpack_from("<i", raw, 0x108)
    fv, rv = struct.unpack_from("<2i", raw, 0x10C)
    return x, z, math.atan2(fx, fz), steer, spd, fv, rv


def run(s):
    if CITY in ("chicago", "havana", "vegas", "rio"):
        s.menu("take_a_ride/%s/car=%d" % (CITY, CAR))
    else:
        s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY)
    s.record("twst", detail=" ".join("%08X" % s.word(0x800937B0 + 4 * i) for i in range(8)))
    h0 = s.car(0)[3]
    s.drive(ACCEL, h0)
    s.screenshot("before")
    m = 0xFFFF & ~(1 << BTN["cross"]) & ~(1 << BTN["left" if os.environ.get("LEFT") == "1" else "right"])
    tr = []
    t = time.time()
    while time.time() - t < TURN:
        s.d.cmd("set_input", buttons="0x%04X" % m)
        tr.append((time.time() - t,) + sample(s))
        time.sleep(0.1)
    s.release()
    s.screenshot("after")
    yaw = 0.0
    for a, b in zip(tr, tr[1:]):
        yaw += (b[3] - a[3] + math.pi) % (2 * math.pi) - math.pi
    dt = tr[-1][0] - tr[0][0]
    dist = sum(math.hypot(b[1] - a[1], b[2] - a[2]) for a, b in zip(tr, tr[1:]))
    rate = math.degrees(abs(yaw)) / dt if dt else 0
    radius = dist / abs(yaw) if abs(yaw) > 1e-3 else float("inf")
    s.record("turn", detail="speed at turn-in %d, end %d; yaw %.0f deg in %.1f s = %.0f deg/s; path %d -> radius %.0f; steer max %d; slip max %d / %d" % (
        tr[0][5], tr[-1][5], math.degrees(abs(yaw)), dt, rate, dist, radius, max(abs(p[4]) for p in tr),
        max(abs(p[6]) for p in tr), max(abs(p[7]) for p in tr)))
    def yaw_at(T):
        y = 0.0
        for a, b in zip(tr, tr[1:]):
            if b[0] > T: break
            y += (b[3] - a[3] + math.pi) % (2 * math.pi) - math.pi
        return math.degrees(abs(y))
    s.record("yaw", detail="after 0.5 s %.0f deg, 1.0 s %.0f deg, 1.5 s %.0f deg; speeds %s" % (
        yaw_at(0.5), yaw_at(1.0), yaw_at(1.5), [p[5] for p in tr[::3]]))
    s.check("turns", math.degrees(abs(yaw)) >= 20, "%.0f deg" % math.degrees(abs(yaw)))
