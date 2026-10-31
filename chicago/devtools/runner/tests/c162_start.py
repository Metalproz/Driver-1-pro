"""C162 start / restart height (Infrastructure #5 31.10.): Take a Ride CITY, CAR=N (car list entry). Polls the player's y from
the menu confirm on (every ~50 ms) until the world runs, then 3 s more; then Pause -> Restart -> Yes and the same again.
Driver 1's first start branch (FUN_800148C4 at 0x80014A1C) puts the player at MapHeight + 164 whatever the car; the restart
(FUN_80020A64) uses the player's cosmetics row. Check: after the first non-zero y the car moves <= 40 (no drop from 164 for a
low car, no pop up for a bus). Records the y series heads."""
import os, struct, time

from runner.session import CARS, CAR_SIZE

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT", "0") == "1"
CAR = int(os.environ.get("CAR", "0"))
SESSION = dict(day="var_polish_chi12_day.lev", night="var_polish_chi12_night.lev", s4=True)


def series(s, secs):
    ys, t0 = [], time.time()
    while time.time() - t0 < secs:
        y = struct.unpack_from("<i", s.ram(CARS + 0x1C, 4), 0)[0]
        if y or ys:
            ys.append(y)
        time.sleep(0.04)
    return ys


def run(s):
    s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if NIGHT else "", CAR))
    ys = series(s, 25.0) if not s.in_level() else []
    s.wait_world(what=CITY)
    ys += series(s, 3.0)
    ys = [y for y in ys if y]
    s.record("start y", detail="first %s ... last %s (n %d)" % (ys[:8], ys[-3:], len(ys)))
    if ys:
        s.check("start: no drop / pop after placement", max(ys) - min(ys) <= 40, "y %d..%d" % (min(ys), max(ys)))
    s.drive(4, s.car(0)[3])
    for b in ("start", "down", "cross", "left", "cross"):
        s.press(b, gap=0.6)
    ys2 = series(s, 6.0)
    ys2 = [y for y in ys2 if y]
    s.record("restart y", detail="first %s ... last %s (n %d)" % (ys2[:8], ys2[-3:], len(ys2)))
    tail = ys2[len(ys2) // 3:]
    if tail:
        s.check("restart: no drop / pop", max(tail) - min(tail) <= 40, "y %d..%d" % (min(tail), max(tail)))
    s.check("alive", s.alive())
