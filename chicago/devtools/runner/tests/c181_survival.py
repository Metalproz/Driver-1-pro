"""C181 stage 1 (Infrastructure #8 01.11.): Driving Games -> Survival -> CITY (miami / frisco / la / ny) -> the weather screen
(row WX: 0 Day, 1 Night, 2 Rain ...) -> the car groups -> car CAR (0 = own). Checks: game type 0x13, the Survival mission of
the map (0x64 + map), the city list greys Newtown / Interview / Desert (drawn style 3) in Survival, the night flag for a night
weather, the picked pack is the player's car (model 0 in pack memory) or Driver 1's own car, felony / cops start (Survival's
chase). Screenshot."""
import os, struct, time

CITY = os.environ.get("CITY", "miami")
WX = int(os.environ.get("WX", "0"))
CAR = int(os.environ.get("CAR", "45"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
ROW = {"miami": 0, "frisco": 1, "la": 2, "ny": 3}
MISSION = {"miami": 0x64, "frisco": 0x65, "la": 0x66, "ny": 0x67}
D2 = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}     # C181 stage 3 (Infrastructure #9): page 2 rows, LA's 0x66
for _c in D2: MISSION[_c] = 0x66


def run(s):
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:                    # Driving Games
        s.press(b)
    time.sleep(1.5)
    for _ in range(4):                                      # Pursuit, Getaway, CTC, Trail Blazer, Survival
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    lst = 0x9F082110 + 0xC0                                 # MENU_LIST (build_package)
    styles = [s.word(lst + 16 * (r + 1) + 4) & 0xFF for r in range(8)]
    tints = [s.word(lst + 16 * (r + 1) + 12) for r in range(8)]
    s.record("list", detail="type %#x, row styles %s, tints %s" % (s.word(0x800967F4), styles, ["%X" % t for t in tints]))
    nt = os.environ.get("CHI_C181_NT", "1") != "0"         # C181 Newtown Survival (police): default on since 'd2 cities 21'
    # #233 (probe 62, 27.11.): since C293 (09.11.) a grey row keeps the normal font (style 0 / 1) and is dimmed by its tint word
    # (+12, CHI_C293_TINT, default 0x606060) instead of style 3 (small font); a row is grey in either form
    grey = [st == 3 or t != 0xFFFFFFFF for st, t in zip(styles, tints)]   # normal rows: tint FFFFFFFF (c293 run 10.11.)
    s.check("Survival: %sInterview / Desert grey" % ("" if nt else "Newtown / "), grey[5:7] == [True, True] and (not grey[4]) == bool(nt),
            "styles %s tints %s" % (styles, ["%X" % t for t in tints]))
    if CITY in D2:                                          # page 2: up = the "Driver 2 cities" row (wraps), cross
        s.press("up", gap=0.6); s.press("cross"); time.sleep(1.5)
        styles2 = [s.word(lst + 16 * (r + 1) + 4) & 0xFF for r in range(5)]
        s.record("page2", detail="row styles %s" % styles2)
        for _ in range(D2[CITY]):
            s.press("down", gap=0.6)
    for _ in range(ROW.get(CITY, 0)):
        s.press("down", gap=0.6)
    s.press("cross"); time.sleep(2)
    for _ in range(WX):
        s.press("down", gap=0.5)
    s.press("cross")                                        # weather -> the car groups
    car = CAR
    if car and not any(car in lst for _g, _c, lst in s.car_groups(CITY)):    # C186: CAR = this city's own-car row (45 =
        car = next(e for _g, _c, lst in s.car_groups(CITY) for e in lst if e)  # Chicago m12), not listed there: first pack car
        s.record("car", detail="CAR %d is %s's own car row (not listed) -> entry %d" % (CAR, CITY, car))
    s._car_pick(car, CITY)
    s.wait_for(s.in_level, 120, "in level (survival %s)" % CITY)
    p0 = s.pos()
    s.wait_world(what=CITY); time.sleep(4)
    m, t, nf = s.word(0x80096808), s.word(0x800967F4), s.word(0x80096850)
    c0 = s.word(0x800A1AB0)
    s.record("game", detail="mission %#x type %#x CITY %d night flag %d model0 %08X felony %#x" % (m, t, s.word(0x80096834), nf, c0, s.word(0x80097708)))
    s.check("Survival mission of the map", m == MISSION[CITY] and t == 0x13, "%#x %#x" % (m, t))
    if CITY != "la" and CITY not in D2:                    # D2 / LA: the own night level, no flag
        s.check("night flag = the weather", nf == (1 if WX in (1, 2) else 0) or WX >= 3, "%d" % nf)
    s.check("car: pack (model in pack memory) or own", (c0 >= 0x9F000000) == (car != 0), "%08X" % c0)
    if CITY in D2:                                          # Driver 2's Survival start (survival.bin) and the cop
        import glob as _g
        sb = open(_g.glob(str(s.copy_dir / "mods/packages/driver.chicago/*/assets/survival.bin"))[0], "rb").read()
        row = struct.unpack_from("<7i", sb, 4 + 28 * D2[CITY])
        p = p0
        s.record("start", detail="player (%d, %d), D2 Survival start (%d, %d), cop point (%d, %d)" % (p[0], p[2], row[1], row[2], row[4], row[5]))
        s.check("player at D2's Survival start", abs(p[0] - row[1]) < 3000 and abs(p[2] - row[2]) < 3000, "%d %d" % (p[0], p[2]))
    s.screenshot("survival")
    time.sleep(6); s.screenshot("survival_later")
    if CITY in D2:                                          # idle player: wrecked by the cops -> game over menu, no score
        time.sleep(10); s.screenshot("game_over")
        s.record("score", detail="record flag %d, no-score byte %d" % (s.word(0x80096F00), s.word(0x800C71E8) & 0xFF))
        if s.word(0x8007B8F8) != 0x3C088009:                    # stage 4 (exe c181s4) gives the map its own table
            s.check("no score entry for a D2 Survival (stage 4)", s.word(0x80096F00) == 0)
    s.check("alive", s.alive())
