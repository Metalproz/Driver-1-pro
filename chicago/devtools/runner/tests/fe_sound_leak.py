"""d2 cities 14 bug (user 01.11.): sounds in the city select after a Los Angeles level. Take a Ride Chicago with car CAR (a
Driver 1 pack) -> quit -> Los Angeles (day) -> quit -> the city list's page 2 (cursor on Chicago): the CITY word is still 3
there, so 'a Driver 2 city runs' was true in the menu. Checks: no R36 car-sound placement logged and voices 0 / 1 (player
engine / idle) not playing while the menu is up."""
import glob, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from city_switch import quit_to_menu

CAR = int(os.environ.get("CAR", "2"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def voices(s):
    r = s.d.cmd("spu_voices")
    return [(v.get("v"), v.get("start")) for v in (r.get("voices", []) if isinstance(r, dict) else []) if v.get("active")]


def run(s):
    s.menu("take_a_ride/chicago/car=%d" % CAR); s.wait_world(what="chicago"); time.sleep(3)
    quit_to_menu(s)
    s.press("triangle"); time.sleep(2); s.press("cross"); time.sleep(1.5)     # Take a Ride list (page 2, Chicago)
    for _ in range(4): s.press("down", gap=0.6)
    s.press("cross", gap=1.5)                                                  # page 1
    for _ in range(2): s.press("down", gap=0.6)
    s.press("cross"); time.sleep(3); s.press("cross")                          # Los Angeles -> Day
    s.wait_for(s.in_level, 120, "LA"); time.sleep(5)
    s.record("la", detail="city %d" % s.word(0x80096834))
    quit_to_menu(s)
    mark = len(log_text(s))
    s.press("triangle"); time.sleep(2); s.press("cross"); time.sleep(1.5)     # Take a Ride list (page 1, LA)
    for _ in range(7): s.press("down", gap=0.6)
    s.press("cross", gap=1.5)                                                  # page 2: cursor on Chicago
    seen = set()
    for _ in range(40):
        for v in voices(s): seen.add(v)
        time.sleep(0.15)
    after = log_text(s)[mark:]
    s.screenshot("menu")
    s.record("menu", detail="CITY word %d, active voices %s" % (s.word(0x80096834), sorted(seen)[:12]))
    s.check("no car sound placed in the menu", "R36 player car sound" not in after and "R36 player engine" not in after,
            [l for l in after.splitlines() if "R36" in l][:3])
    s.check("no engine / idle voice in the menu", not any(v in (0, 1) for v, _a in seen), str(sorted(seen)))
