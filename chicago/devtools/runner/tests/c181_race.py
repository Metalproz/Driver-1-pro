"""C181 stage 2 (Infrastructure #8 01.11.): Driving Games -> RACE (0 Pursuit, 1 Getaway, 2 Cross Town Checkpoint, 3 Trail
Blazer) -> list row ROW (Miami 1 / 2, SF 1 / 2, LA 1 / 2, NY 1 / 2; Getaway: one per city) -> the weather screen (row WX)
-> the car groups -> car CAR (0 = own). Checks: the race's own mission + type (the screen must not change them), night flag
for a night weather (not LA), the pack is the player's car. BACK=1 first backs out of the weather screen once (triangle)
and checks the race list is usable again."""
import os, time

RACE = int(os.environ.get("RACE", "0"))
ROW = int(os.environ.get("ROW", "0"))
WX = int(os.environ.get("WX", "0"))
CAR = int(os.environ.get("CAR", "45"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
TYPE = {0: 0x14, 1: 0x15, 2: 0x12, 3: 0x11}
BASE = {0: 0x6E, 1: 0x46, 2: 0x50, 3: 0x5A}
CITY = ["miami", "frisco", "la", "ny"]


def enter(s):
    s.press("cross"); time.sleep(2)                          # the row -> the weather screen (RCAVE)


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(RACE):
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    for _ in range(ROW):
        s.press("down", gap=0.6)
    enter(s)
    s.record("screen", detail="screen %d type %#x row %d" % (s.word(0x801CDE5C), s.word(0x800967F4), s.word(0x801CE3BC)))
    if os.environ.get("BACK") == "1":
        s.screenshot("weather_screen")
        s.press("triangle"); time.sleep(2.5)
        s.screenshot("after_back")
        s.record("back", detail="screen %d, in level %s" % (s.word(0x801CDE5C), s.in_level()))
        enter(s)
    for _ in range(WX):
        s.press("down", gap=0.5)
    s.press("cross")
    city = CITY[ROW if RACE == 1 else ROW // 2]
    s._car_pick(CAR, city)
    s.wait_for(s.in_level, 120, "in level (race %d row %d)" % (RACE, ROW))
    s.wait_world(what="race"); time.sleep(4)
    m, t, nf, c0 = s.word(0x80096808), s.word(0x800967F4), s.word(0x80096850), s.word(0x800A1AB0)
    s.record("game", detail="mission %#x type %#x CITY %d night %d model0 %08X" % (m, t, s.word(0x80096834), nf, c0))
    s.check("the race's own mission / type", m == BASE[RACE] + ROW and t == TYPE[RACE], "%#x %#x" % (m, t))
    if city != "la":
        s.check("night flag = the weather", nf == (1 if WX in (1, 2) else 0) or WX >= 3, "%d" % nf)
    s.check("car: pack or own", (c0 >= 0x9F000000) == (CAR != 0), "%08X" % c0)
    s.screenshot("race")
    s.check("alive", s.alive())
