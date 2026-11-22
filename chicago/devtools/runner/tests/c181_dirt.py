"""C181 rest (Infrastructure #9 01.11.): Driving Games -> Dirt Track (race type 5) -> TT=1 Time Trial (else Practice) ->
track ROW (0..3) -> the weather screen (Day only: opens straight on the car groups) -> car CAR (0 = own). Checks: Dirt
Track's own mission + type, CITY 6, the pack is the player's car. BACK=1: first back out of the car groups + Day screen
(triangle x 2) and check the track list stays (not the race type list), then enter again. STEPS=1: screenshots per step."""
import os, time

ROW = int(os.environ.get("ROW", "0"))
TT = int(os.environ.get("TT", "0"))
CAR = int(os.environ.get("CAR", "45"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    st = os.environ.get("STEPS") == "1"
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(5):
        s.press("down", gap=0.5)
    if st: s.screenshot("race_types")
    s.press("cross"); time.sleep(2)
    if st: s.screenshot("after_dirt")
    for _ in range(TT):
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    if st: s.screenshot("track_list")
    for _ in range(ROW):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(2.5)
    s.record("screen", detail="screen %d type %#x row %d TT %d" % (s.word(0x801CDE5C), s.word(0x800967F4), s.word(0x801CE3BC), s.word(0x800967D4)))
    s.screenshot("weather_or_groups")
    b = s.word(0x800939F4) == 0x42313243                  # C213B ('C21B', #45): Back from the groups -> the track list at once
    if os.environ.get("BACK") == "1":
        s.press("triangle"); time.sleep(1.5)
        s.screenshot("back1")
        if not b:
            s.press("triangle")
        time.sleep(2.5)
        s.screenshot("after_back")
        s.record("back", detail="screen %d, cursor %d, in level %s" % (s.word(0x801CDE5C), s.word(0x801CE3BC), s.in_level()))
        s.check("back-out stays on the track list", s.word(0x801CE3BC) == ROW and not s.in_level())
        s.press("cross"); time.sleep(2.5)
    time.sleep(1.0)
    if b:                                                  # C213B: groups in Driver 1's order, cursor on the top one
        s._car_pick(CAR, "desert")
    elif CAR == 0:
        s.press("cross")                                   # the cursor starts on the Desert group, own car first
    else:
        groups = s.car_groups("desert")
        g0 = next((k for k, (g, c, l) in enumerate(groups) if 0 in l), 0)
        gk, pos = g0, 0
        for k, (g, c, l) in enumerate(groups):
            if CAR in l:
                gk, pos = k, l.index(CAR); break
        for _ in range((gk - g0) % len(groups)):
            s.press("down", gap=0.5)
        s.press("cross", gap=1.0)
        for _ in range(pos // 10):
            s.press("right", gap=0.6)
        for _ in range(pos % 10):
            s.press("down", gap=0.5)
    if st: s.screenshot("car_list")
    if not b:
        s.press("cross")
    s.wait_for(s.in_level, 120, "in level (dirt track %d)" % ROW)
    s.wait_world(what="dirt"); time.sleep(4)
    m, t, c0 = s.word(0x80096808), s.word(0x800967F4), s.word(0x800A1AB0)
    s.record("game", detail="mission %#x type %#x CITY %d model0 %08X" % (m, t, s.word(0x80096834), c0))
    s.check("Dirt Track's own mission / type", m - ROW in (0x97, 0x9B) and t == 0x16, "%#x %#x" % (m, t))
    s.check("CITY 6", s.word(0x80096834) == 6)
    s.check("car: pack or own", (c0 >= 0x9F000000) == (CAR != 0), "%08X" % c0)
    s.drive(4)
    s.screenshot("dirt")
    s.check("alive", s.alive())
