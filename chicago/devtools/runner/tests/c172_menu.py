"""C172 grouped car select (Infrastructure #6 01.11.): Take a Ride CITY (default chicago) -> Day/Night -> cross = screen 1 (the
car groups by city, cursor on the running city's group) -> cross = screen 2 (that group's cars) -> triangle = screen 1 ->
triangle = Day/Night -> triangle = the city list. Checks the screen / cursor words at each step, a key-on (menu sound) for
every screen turn, and that the game never started. Shots: groups, cars (own group), cars (Miami group), back steps.
PICK=1: then enters every group and starts the first car of the LAST group (game starts)."""
import os, time

CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
DN_CURSOR, CH_SCREEN, TRI = 0x801D2DC0, 0x801CDE5C, 0x801C2778


def keys(s):
    r = s.d.cmd("spu_events", count=4096)
    # C213B (#45): a forward step plays only Driver 1's select click (0x016F0), a back / move step the move sound (0x01010)
    return sum(1 for e in r.get("events", []) if e.get("kind") == "KEYON" and e.get("addr") in ("0x01010", "0x016F0"))


def step(s, btn, name, gap=1.2):
    s.d.cmd("spu_events_reset")
    s.press(btn, gap=gap)
    k = keys(s)
    s.record(name, detail="cursor %d screen %d triangle word %08X menu key-ons %d" % (
        s.word(DN_CURSOR), s.word(CH_SCREEN), s.word(TRI), k))
    return k


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 5 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    d2rows = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
    for _ in range(7):
        s.press("down", gap=0.6)
    s.press("cross", gap=1.0); time.sleep(1)
    for _ in range(d2rows[CITY]):
        s.press("down", gap=0.8)
    s.press("cross"); time.sleep(3)
    s.screenshot("daynight")
    groups = s.car_groups(CITY)
    own = next((k for k, g in enumerate(groups) if 0 in g[2]), -1)
    b = s.word(0x800939F4) == 0x42313243                       # C213B ('C21B'): the cursor starts on the top group (Miami)
    k1 = step(s, "cross", "to groups")
    s.check("screen 1 cursor on the %s group" % ("top" if b else "city's own"), s.word(DN_CURSOR) == (0 if b else own),
            "cursor %d, own group %d" % (s.word(DN_CURSOR), own))
    if b:
        for _ in range(own):
            s.press("down", gap=0.5)
    s.screenshot("groups")
    k2 = step(s, "cross", "to own cars")
    s.screenshot("cars_own")
    k3 = step(s, "triangle", "back to groups")
    s.check("triangle on screen 2 keeps the menu", not s.in_level() and s.word(CH_SCREEN) == 6, str(s.word(CH_SCREEN)))
    for _ in range(own):
        s.press("up", gap=0.5)
    step(s, "cross", "to Miami cars")
    s.screenshot("cars_miami")
    step(s, "triangle", "back to groups 2")
    k4 = step(s, "triangle", "back to day night")
    s.screenshot("daynight_back")
    s.check("screen sounds", min(k1, k2, k3, k4) >= 1, "key-ons %s" % [k1, k2, k3, k4])
    if os.environ.get("PICK") == "1":
        s.press("cross", gap=1.0)
        for g in range(len(groups)):
            s.press("cross", gap=1.0); s.screenshot("group%02d" % g)
            s.press("triangle", gap=1.0); s.press("down", gap=0.5)
        s.press("up", gap=0.5); s.press("cross", gap=1.0); s.press("cross")
        s.wait_for(s.in_level, 120, "in level")
        s.check("last group's first car started", s.in_level())
        return
    step(s, "triangle", "back to city list", gap=2.0)
    s.screenshot("citylist_back")
    s.check("triangle on Day/Night leaves to the city list", s.word(CH_SCREEN) != 6 or s.word(TRI) == 0x30820010, "screen %d word %08X" % (
        s.word(CH_SCREEN), s.word(TRI)))
    s.check("triangle word restored", s.word(TRI) == 0x30820010, "%08X" % s.word(TRI))
