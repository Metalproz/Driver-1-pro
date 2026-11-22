"""d2 cities 14 bug #2 (user 01.11.: 'in Los Angeles I can't pick day / night anymore'; log: the LA row loaded the Interview,
mission 0xAE level 2). Take a Ride FIRST (default miami) with weather row WX1 (default 3 = Dawn) -> quit -> Take a Ride Los
Angeles: screenshot of the Day / Night screen, then row WXLA (default 0 = Day). Checks: the weather screen is up with LA's rows
(6), the level is Los Angeles (CITY 3, no 0xAE routing in the log)."""
import glob, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from city_switch import quit_to_menu

FIRST = os.environ.get("FIRST", "miami")
WX1 = int(os.environ.get("WX1", "3"))
WXLA = int(os.environ.get("WXLA", "0"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    s.menu("take_a_ride/%s/wx=%d" % (FIRST, WX1) + ("/car=0" if FIRST in ("chicago", "havana", "vegas", "rio") else "")); s.wait_world(what=FIRST); time.sleep(3)
    quit_to_menu(s)
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    mark = len(open(logs[-1], errors="replace").read())
    s.press("triangle"); time.sleep(2); s.press("cross"); time.sleep(1.5)     # Take a Ride list (page 1, cursor row 0)
    if FIRST in ("chicago", "havana", "vegas", "rio"):                         # the list reopens on page 2: turn it
        for _ in range(4): s.press("down", gap=0.6)
        s.press("cross", gap=1.5)
    for _ in range(2): s.press("down", gap=0.6)                                # Los Angeles
    s.press("cross"); time.sleep(3)
    s.screenshot("la_screen")
    scr, dc = s.word(0x801CDE5C), s.word(0x801D2DC0)
    for _ in range(WXLA): s.press("down", gap=0.5)
    s.record("screen", detail="screen %d cursor %d (before moves)" % (scr, dc))
    s.press("cross")
    s.wait_for(s.in_level, 120, "LA"); time.sleep(3)
    lg = open(logs[-1], errors="replace").read()[mark:]
    lines = [l for l in lg.splitlines() if "Los Angeles" in l or "0xAE" in l or "C174" in l or "level variant" in l]
    s.record("log", detail=str(lines[:6]))
    s.check("weather screen up for LA", scr == 6 and any("Los Angeles" in l for l in lines), "screen %d %s" % (scr, lines[:2]))
    s.check("Los Angeles loaded", s.word(0x80096834) == 3 and "0xAE" not in lg, "CITY %d %s" % (s.word(0x80096834), lines[:3]))
    s.screenshot("la_level")
