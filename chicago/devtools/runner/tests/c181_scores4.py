"""C181 stage 4 (Infrastructure #9 02.11.): a D2 city's Survival records into its own table (H 0x80093A00: 'C181' + Newtown,
Chicago, Havana, Las Vegas, Rio x 0x3C) and LA's Survival table (0x80086964) stays as it was. Driving Games -> Survival ->
page 2 CITY (default chicago) -> Day -> own car; the idle player gets wrecked -> game over menu: 5th row 'Enter Score' ->
'Are You Sure?' Yes -> name entry (cross x 3, then NDOWN short downs to the Delete / Accept row, right, cross) -> frontend.
Checks: swapped in during the game (SWPA), SWPA 0 afterwards, LA row unchanged, the city's table got an entry. STEPS=1:
screenshots per step."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
D2 = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
H = 0x80093A00


def table(s, t):
    return [s.word(H + 4 + 0x3C * t + 4 * k) for k in range(15)]


def survival(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(4):
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    s.press("up", gap=0.6); s.press("cross"); time.sleep(1.5)     # page 2
    for _ in range(D2[CITY]):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(2)
    s.press("cross")                                         # Day -> the car groups
    s._car_pick(0, CITY)
    s.wait_for(s.in_level, 120, "in level (survival %s)" % CITY)
    s.wait_world(what=CITY)


def run(s):
    st = os.environ.get("STEPS") == "1"
    time.sleep(2)
    la0 = [s.word(0x80086964 + 4 * k) for k in range(15)]
    s.record("before", detail="LA row %s, H magic %08X" % ([hex(x) for x in la0[:6]], s.word(H)))
    survival(s)
    s.record("game", detail="SWPF %d SWPA %d HUD best %d" % (s.word(0x800937FC), s.word(0x80093800), s.word(0x800C6FEC)))
    s.check("swapped in for the game", s.word(0x80093800) == 2 + D2[CITY])
    if os.environ.get("QUIT", "0") == "1":                   # quit through the pause menu after a few seconds (no name entry)
        time.sleep(3)
        from city_switch import quit_to_menu
        quit_to_menu(s)
        t0 = time.time()
        while time.time() - t0 < 60 and s.in_level():
            time.sleep(2)
        time.sleep(6)
        if st: s.screenshot("frontend")
    else:
        t0 = time.time()
        while time.time() - t0 < 60 and s.word(0x80096F00) == 0 and s.in_level():
            time.sleep(2)
        time.sleep(3)
        if st: s.screenshot("game_over")
        s.record("over", detail="record flag %d" % s.word(0x80096F00))
        for _ in range(4):
            s.press("down", gap=0.5)
        s.press("cross", gap=1.5)
        s.press("left", gap=0.6); s.press("cross", gap=1.0)       # Are You Sure? -> Yes
        t0 = time.time()
        while time.time() - t0 < 60 and s.in_level():
            time.sleep(2)
        time.sleep(6)
        if st: s.screenshot("name")
        if os.environ.get("NAMEPROBE") == "1":                # find the name grid's cursor words (RAM diff per tap)
            import struct as _st
            regs = [(0x801C0000, 0x13800), (0x80096000, 0xA000), (0x800C0000, 0x8000)]
            def snap():
                return {b: s.ram(b, n) for b, n in regs}
            prev = snap()
            for tap in ("right", "right", "down", "down"):
                s.press(tap, hold=0.03, gap=0.8); cur = snap(); ch = []
                for b, n in regs:
                    for o in range(0, n, 4):
                        x, y = _st.unpack_from("<i", prev[b], o)[0], _st.unpack_from("<i", cur[b], o)[0]
                        if x != y and abs(y - x) < 64: ch.append("%08X:%d->%d" % (b + o, x, y))
                s.record("probe_" + tap, detail=" ".join(ch[:40])); prev = cur
        for _ in range(3):                                       # name '!!!'
            s.press("cross", hold=0.03, gap=0.8)
        s.poke32(0x801D30D8, int(os.environ.get("ACCEPT", "0x81"), 16))   # the name grid's cursor (char; 0x80 / 0x81 = Delete / Accept)
        time.sleep(0.5)
        if st: s.screenshot("name_accept")
        s.press("cross", hold=0.03, gap=0.8)
        time.sleep(8)
        if st: s.screenshot("frontend")
    tb = table(s, 1 + D2[CITY])
    la1 = [s.word(0x80086964 + 4 * k) for k in range(15)]
    s.record("after", detail="SWPA %d, table %s, LA row same %s, magic %08X" % (s.word(0x80093800), [hex(x) for x in tb[:6]], la1 == la0, s.word(H)))
    s.check("swap back (SWPA 0)", s.word(0x80093800) == 0)
    s.check("LA's Survival table unchanged", la1 == la0)
    s.check("the city's table got an entry", tb[2] != 0, hex(tb[2]))
    s.check("alive", s.alive())
