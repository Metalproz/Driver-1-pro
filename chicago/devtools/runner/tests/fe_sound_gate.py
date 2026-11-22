"""d2 cities 14 menu sound leak, deterministic (Infrastructure #7 01.11.): Take a Ride Chicago (car CAR) -> quit -> the city
list's page 2 (CITY word 3, Chicago hovered); then bank 0's table gets Driver 1's fresh-load signature (entries 1 / 2 = 57744 /
15440 B at base + 0x3710, as after a Driver 1 ride) while the menu is up. Before the fix the car-sound vblank took that for a
level load and rewrote bank 0 (civilian engines / horns / siren) under the frontend. Check: no R36 / C137 writes in the menu."""
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from city_switch import quit_to_menu

CAR = int(os.environ.get("CAR", "46"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
TAB, BASE = 0x800BCA74, 0x800BD484


def run(s):
    s.menu("take_a_ride/chicago/car=%d" % CAR); s.wait_world(what="chicago"); time.sleep(4)
    quit_to_menu(s)
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    mark = len(open(logs[-1], errors="replace").read())
    s.press("triangle"); time.sleep(2); s.press("cross"); time.sleep(3)      # Take a Ride list, page 2 (Chicago)
    base0 = s.word(BASE)
    a1 = base0 + 0x3710
    for k, (a, n) in enumerate(((a1, 57744), (a1 + 57744, 15440))):
        s.poke32(TAB + 16 * (k + 1), a); s.poke32(TAB + 16 * (k + 1) + 4, n)
    time.sleep(4)
    menu_log = open(logs[-1], errors="replace").read()[mark:]
    r36 = [l for l in menu_log.splitlines() if "R36" in l or "C137" in l]
    s.record("menu", detail="CITY %d, table 1 %08X / %d, log %s" % (s.word(0x80096834), s.word(TAB + 16), s.word(TAB + 20), r36[:3]))
    s.check("no car-sound writes while in the menu", not r36, str(r36[:3]))
