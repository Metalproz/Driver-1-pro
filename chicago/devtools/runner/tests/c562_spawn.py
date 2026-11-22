"""C562 (Infrastructure #189, 20.11.): the start-point screen after the car (CHI_C562=1, + CHI_C560=1 for the car list).
MODE=ride (Free Ride = Take a Ride, default) or surv (Driving Games > Survival); CITY (miami, frisco, la, ny, chicago, havana,
vegas, rio, desert); SPAWN = row 1..4 (1 = Default Spawn); CAR = runner car entry (0 = the map's own car).
Checks: the game log names the chosen point (rows 2-4) and the car stands within 700 of it at the start (heading within 300 of
the table's), lands (y settles, no fall: y change < 300 over 2 s), traffic appears (AI records in use within 25 s, cops in
Survival), then drives 5 s with the throttle: still dry (drowning timer 0x800970DC = 100), no game end, moved. Screenshots
'start' (after the landing) and 'drive'."""
import math, os, re, time

CITY = os.environ.get("CITY", "chicago")
SPAWN = int(os.environ.get("SPAWN", "2"))
MODE = os.environ.get("MODE", "ride")
CAR = int(os.environ.get("CAR", "0"))
SESSION = dict(day="var_m55_chi_day.lev", night="var_m55_chi_night.lev", s4=True,
               env={"CHI_C560": "1", "CHI_C562": "1"})
AI_REC = 0x80098950
D2 = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
ROW = {"miami": 0, "frisco": 1, "la": 2, "ny": 3, "newtown": 4}


def log_text(s):
    """the running copy's log (dev mode: dev/logs/*.log, else run.log), as u2_mission.u2_log"""
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return open(src, encoding="latin1").read()
    except OSError:
        return ""


def ai_counts(s):
    n = cops = 0
    for r in range(20):
        rec = s.ram(AI_REC + 0x50 * r, 0x14)
        if rec[1]:
            n += 1
            if rec[0x10] == 1:
                cops += 1
    return n, cops


def survival_menu(s):
    """Driving Games > Survival > CITY (page 2 for the Driver 2 cities) -> weather Day -> car -> start point"""
    s.press("triangle"); time.sleep(2)
    for b in ["right"] * 4 + ["cross"]:
        s.press(b)
    time.sleep(1.5)
    for _ in range(4):
        s.press("down", gap=0.5)
    s.press("cross"); time.sleep(2)
    s.wait_city_list()
    if CITY in D2:
        s.cursor_to(7, "Driver 2 cities")
        title = s.word(0x9F0821D8)
        s.fe_press("cross", gap=1.0); time.sleep(1)
        t0 = time.time()
        while time.time() - t0 < 10 and s.word(0x9F0821D8) == title:
            time.sleep(0.2)
        s.cursor_to(D2[CITY], CITY)
    else:
        s.cursor_to(ROW[CITY], CITY)
    s.fe_press("cross"); time.sleep(3)
    if CITY != "newtown":                                 # Newtown opens straight on the car groups (C177)
        s.fe_press("cross")                               # Day
    s.spawn = SPAWN
    s._car_pick(CAR, CITY)
    s.wait_for(s.in_level, 120, "in level (Survival %s)" % CITY, poll=0.05)
    s.first = s.car(0)                                    # Survival: the cop rams at once, so the start is read here


def run(s):
    if MODE == "surv":
        survival_menu(s)
    else:
        s.menu("take_a_ride/%s/car=%d/spawn=%d" % (CITY, CAR, SPAWN))
    s.wait_world(what="start")
    lg = log_text(s)
    m = re.findall(r"C562 '([^']+)' start \((-?\d+), (-?\d+)\) heading (-?\d+).*?\(start (\d), cop (\d)", lg)
    sel = re.findall(r"C562 start point (\d) \(([^)]+)\) map (-?\d+) (\w+)", lg)
    s.record("menu choice", ok=bool(sel), detail=str(sel[-1:]))
    s.check("the menu offered the start-point screen (row %d chosen)" % SPAWN, bool(sel) and int(sel[-1][0]) == SPAWN, str(sel[-1:]))
    x, y, z, hd, dmg = s.car(0)
    if MODE == "surv":
        x, y, z, hd, dmg = s.first
    if SPAWN > 1:
        s.check("start written into the script", bool(m) and m[-1][4] == "1" and (MODE != "surv" or m[-1][5] == "1"), str(m[-1:]))
        if m:
            name, tx, tz, tr = m[-1][0], int(m[-1][1]), int(m[-1][2]), int(m[-1][3])
            d = math.hypot(x - tx, z - tz)
            want = (tr & 4095) * 2 * math.pi / 4096
            dh = abs((hd - want + math.pi) % (2 * math.pi) - math.pi) * 4096 / (2 * math.pi)
            s.check("car at '%s'" % name, d < (700 if MODE != "surv" else 1500), "car (%d, %d) vs (%d, %d): %.0f away" % (x, z, tx, tz, d))
            s.check("heading of '%s'" % name, dh < 300 or d >= 700, "car %.0f vs %d (diff %.0f units of 4096)" % (
                hd * 4096 / (2 * math.pi) % 4096, tr & 4095, dh))
    else:
        s.check("default start untouched (no C562 rewrite)", not m, str(m[-1:]))
    s.record("start pose", detail="(%d, %d, %d) heading %.0f" % (x, y, z, hd * 4096 / (2 * math.pi) % 4096))
    time.sleep(2.0)
    x2, y2, z2, _h, _d = s.car(0)
    if MODE != "surv":                                    # (Survival: the pursuing cop pushes the car at once)
        s.check("landed (no fall)", abs(y2 - y) < 300 and math.hypot(x2 - x, z2 - z) < 400, "y %d -> %d, moved %.0f" % (y, y2, math.hypot(x2 - x, z2 - z)))
    else:                                                 # (the car is pushed over SF's hills: y follows the road)
        s.record("Survival start", detail="first sample (%d, %d, %d), 2 s later (%d, %d, %d)" % (x, y, z, x2, y2, z2))
    s.screenshot("start")
    t0, best = time.time(), (0, 0)
    while time.time() - t0 < 25:
        n, c = ai_counts(s)
        best = (max(best[0], n), max(best[1], c))
        if best[0] >= 2 and (MODE != "surv" or best[1] >= 1):
            break
        time.sleep(0.5)
    s.check("traffic spawns", best[0] >= 2 or CITY == "desert", "AI records in use %d (cops %d)" % best)
    if MODE == "surv":
        s.check("Survival cops chase", best[1] >= 1, "cops %d" % best[1])
    p0 = s.car(0)
    s.drive(5)                                            # straight on full throttle: a long run ends in a wall (wreck)
    p1 = s.car(0)
    dry, end = s.word(0x800970DC), s.word(0x8009709C)
    s.check("still dry after driving", dry == 100, "drown timer %d" % dry)
    s.check("game still running (or ended by a wreck, not water)", (s.in_level() and end == 0) or (dry == 100 and p1[4] >= 20000),
            "end word %d, damage %d" % (end, p1[4]))
    s.check("drove away", MODE == "surv" or math.hypot(p1[0] - p0[0], p1[2] - p0[2]) > 2000, "%.0f units in 5 s" % math.hypot(p1[0] - p0[0], p1[2] - p0[2]))
    s.record("after drive", detail="(%d, %d, %d) dmg %d; AI %d cops %d" % (p1[0], p1[1], p1[2], p1[4], *ai_counts(s)))
    s.screenshot("drive")
