"""gates: leave a Free Ride and start another one (or Survival in Rio) in the same process, in turbo, every cursor read back (the old way, runner
tests/city_switch.py, presses blind at normal speed: ~50 s; here ~12 s). Only for tests that do not judge the menus themselves."""
import os, time
D2 = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}; D1 = {"miami": 0, "frisco": 1, "la": 2, "ny": 3}
SCREEN, TITLE, FRONT, EXIT = 0x801CDE5C, 0x9F0821D8, 0x800967C8, 10          # EXIT: row 9 is Show Map
D1ROW = 5 if os.environ.get("CHI_353_MP") == "1" and any(os.environ.get("CHI_%sMP_DAY" % k) for k in ("CHI", "HAV", "VEG", "RIO")) else 4   # as city_switch.py: "Driver 2 MP maps" sits before it
def quit(s):
    s.release(); s.vpress("start", 0.25, 1.2); cur = s.word(s.PAUSE_CURSOR); n = 0
    while cur != EXIT and n < 16:
        n += 1; s.vpress("down" if cur < EXIT else "up", 0.25, 0.4); t = time.time()
        while s.word(s.PAUSE_CURSOR) == cur and time.time() - t < 1.0: time.sleep(0.05)
        cur = s.word(s.PAUSE_CURSOR)
    s.record("pause menu", ok=cur == EXIT, detail="row %d after %d presses" % (cur, n)); s.vpress("cross", 0.25, 1.0); s.vpress("left", 0.25, 0.5); s.vpress("cross", 0.25, 1.0)
    s.wait_for(lambda: s.word(FRONT) != 0, 40, "frontend"); time.sleep(4); s.fe_settle()
    for _ in range(8):
        if s.word(SCREEN) == 1: break
        s.fe_press("triangle", gap=1.0)
def page2(s, prev):
    """the list reopens on the page played last: turn to Driver 2's cities if that was page 1"""
    if prev in D2: return
    s.cursor_to(7, "Driver 2 cities"); t0 = s.word(TITLE); s.fe_press("cross", gap=1.0); t = time.time()
    while time.time() - t < 10 and s.word(TITLE) == t0: time.sleep(0.2)
def switch(s, prev, city, car=0):
    with s.fast():
        quit(s)
        if city == "arena":
            s.main_to(4); s.fe_press("cross"); time.sleep(1.5)
            for _ in range(4): s.vpress("down", 0.12, 0.5)
            s.fe_press("cross"); time.sleep(2); s.wait_city_list(); page2(s, prev); s.cursor_to(3, "rio"); name = "rio"
        else:
            s.main_to(5); s.fe_press("cross"); time.sleep(1.5); s.wait_city_list(); name = city
            if city in D2: page2(s, prev); s.cursor_to(D2[city], city)
            else:
                if prev in D2:
                    s.cursor_to(D1ROW, "Driver 1 cities"); t0 = s.word(TITLE); s.fe_press("cross", gap=1.0)
                    s.wait_for(lambda: s.word(TITLE) != t0, 10, "page of the Driver 1 cities")
                s.cursor_to(D1[city], city)
        s.fe_press("cross"); time.sleep(3); s.fe_press("cross"); s.spawn = 1; s._car_pick(car, name)
        s.wait_for(lambda: s.word(FRONT) == 0, 60, "game start (%s)" % city); s.wait_for(s.in_level, 60, "in level (%s, after %s)" % (city, prev)); time.sleep(3)
    s.check_city("rio" if city == "arena" else city, "after %s" % prev)
