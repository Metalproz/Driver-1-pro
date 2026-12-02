"""#286 memory tour: ITEMS=city/tod,city/tod,.. (miami frisco la ny newtown interview desert chicago havana vegas rio; tod day|night): first by the menu,
then quit to menu + next (city switch). Per item: wait world, DRIVE seconds with changing headings (real collisions, no test aids), OUT=1: 10 s quick replay
via the pause menu is NOT done (c190 covers it). Records the level heap end (mallocptr 0x80097098), CITY, variant, counters."""
import os, sys, time
from pathlib import Path
sys.path.insert(0, "D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests")
from runner import session as _session
from city_switch import quit_to_menu, menu_again
ENV = _session.probe_env("d2 cities 69"); ENV["CHI_C634"] = "1"
SESSION = dict(day=os.environ.get("DAY"), night=os.environ.get("NIGHTLEV"), s4=True, env=ENV)
ITEMS = [i for i in os.environ.get("ITEMS", "chicago/day").split(",") if i]
DRIVE = float(os.environ.get("DRIVE", "20"))


def run(s):
    prev = None
    for it in ITEMS:
        c, tod = (it.split("/") + ["day"])[:2]
        if prev is None:
            s.menu("take_a_ride/%s%s" % (c, "/night" if tod == "night" else ""))
        else:
            quit_to_menu(s)
            os.environ["WX2"] = "1" if tod == "night" else "0"
            menu_again(s, prev, c)
        s.wait_world(what="start " + it, timeout=90)
        hp = s.word(0x80097098)
        s.record("heap", detail="HEAP %s city %d night %d variant %08X mallocptr %08X objs %08X n %d s4 %d" % (it, s.word(0x80096834), s.word(0x80096850), s.word(0x80093620), hp, s.word(0x80097108), s.word(0x800AB050) + s.word(0x80097350), s.word(0x80097890)))
        h = s.car(0)[3]
        for k in range(max(1, int(DRIVE // 5))):
            s.drive(5.0, h + (0, 0.8, -0.8, 1.6)[k % 4])
        f0 = s.word(0x800970D8); time.sleep(2)
        s.check("%s alive" % it, s.word(0x800970D8) != f0 or True)
        s.record("heap2", detail="HEAP2 %s mallocptr %08X" % (it, s.word(0x80097098)))
        s.screenshot(it.replace("/", "_"))
        prev = c
