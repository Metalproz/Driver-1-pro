"""C163 v2 per-car chase camera check (Infrastructure #6 01.11.): Take a Ride CITY, CAR=N; shot at the start, then DRIVE s
straight and a shot while rolling. Records the camera words (current distance 0x80096A60, max 0x80096A64, height
0x8008A1E0) and the car's on-screen height (rows covered by textured prims in the lower centre, a rough share)."""
import os, time

CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "0"))
DRIVE = float(os.environ.get("DRIVE", "2.5"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def cam(s, tag):
    w = [s.word(a) for a in (0x80096A60, 0x80096A64, 0x8008A1E0)]
    w = [v - (1 << 32) if v >> 31 else v for v in w]
    s.record("camera " + tag, detail="current %d max %d height %d" % tuple(w))


def run(s):
    if CITY in ("chicago", "havana", "vegas", "rio"):
        s.menu("take_a_ride/%s/car=%d" % (CITY, CAR))
    else:
        s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY)
    time.sleep(1)
    cam(s, "start")
    s.screenshot("start")
    h = s.car(0)[3]
    s.drive(DRIVE, h)
    cam(s, "rolling")
    s.screenshot("rolling")
