"""C215 (user probe 42: 'Nightmare New York: felony / damage bars gone, cars with wrong sprites'; #44's scratch test, made a
runner test by Infrastructure #50 07.11.): Take a Ride CITY (default ny) with weather row WX (default 2 = Rain = NY's night
level, whose minimap data lies over the FRONTEND overlay's words), car CAR (default 66), Nightmare on before the level (NM=1).
FIRST=city: play that city first (drive, on foot + back with FOOT=1), quit to the menu from the pause menu, then CITY: the
second level must really start (gInFrontend 1 -> 0) and be CITY (CITY word + variant) - #49's regression: after a Chicago
quit the menu ignored up / down and restarted Chicago. Checks: the felony / damage bar structs active (0x800BE9B0 /
0x800BE9D8 = 1), the Day/Night word 0x801D2DBC holds level data (not the menu's 1 written into it), no patched text word on
stock bytes. Env: session.probe_env (PROBE / newest probe, RUN_ENV replaces its run_env, shell CHI_* win).
NOEXE=1: end-user layout (game.toml exe -> missing file)."""
import os, re, struct, time
# #353 (C842): with CHI_353_MP=1 + packaged MP sets the D2 page has "Driver 2 MP maps" before "Driver 1 cities"
D1ROW = 5 if os.environ.get("CHI_353_MP") == "1" and any(os.environ.get("CHI_%sMP_DAY" % k) for k in ("CHI", "HAV", "VEG", "RIO")) else 4
from runner import session as _session
dt = _session.dt

ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=ENV)
CITY = os.environ.get("CITY", "ny"); CAR = int(os.environ.get("CAR", "66")); NM = os.environ.get("NM", "1") == "1"
WX = os.environ.get("WX", "2"); FIRST = os.environ.get("FIRST", "")
D2 = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}; D1 = {"miami": 0, "frisco": 1, "la": 2, "ny": 3}
_orig = dt.launch
def _launch(name, port, timeout=90):
    if os.environ.get("NOEXE") == "1":
        g = dt.TEST / name / "game.toml"; t = g.read_text(encoding="utf-8")
        g.write_text(re.sub(r'(?m)^exe = .*$', 'exe = "nodisc_c215/SLUS_008.42"', t), encoding="utf-8")
    return _orig(name, port, timeout)
dt.launch = _launch
_DP = _session.HERE.parents[2]
INC = open(_DP / "chicago" / "c209" / "c209_textref.inc").read()
TAB = [(int(a, 16), int(w, 16)) for a, w in re.findall(r"\{\s*0x([0-9A-Fa-f]+)u?\s*,\s*0x([0-9A-Fa-f]+)u?\s*\}", INC)]
STOCK = open(_DP.parent / "disc" / "SLUS_008.42.orig", "rb").read()
HAZ = set()
def hazard(s, tag):
    raw = s.ram(0x80010000, 0x87000)
    for a, w in TAB:
        a &= 0x1FFFFFFF
        if a >= 0x97000: continue
        r = struct.unpack_from("<I", raw, a - 0x10000)[0]
        if r != w and r == struct.unpack_from("<I", STOCK, a - 0x10000 + 0x800)[0] and a not in HAZ:
            HAZ.add(a); s.record("hazard", ok=False, detail="%s %06X patched %08X ram %08X == stock" % (tag, a, w, r))
def hud(s, tag):
    fel, dmg = s.ram(0x800BE9B0, 1)[0], s.ram(0x800BE9D8, 1)[0]
    s.record("hud", detail="%s felony active %d damage active %d | %s" % (tag, fel, dmg, s.ram(0x800BE990, 0x30).hex()))
    return fel, dmg
def quit_to_menu(s):
    s.press("start", gap=1.5)
    for _ in range(7): s.press("down", gap=0.4)
    s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
    s.wait_for(s.in_frontend, 30, "back in the frontend (gInFrontend)"); time.sleep(4)
def menu_again(s, first, city, car):
    s.fe_press("triangle"); time.sleep(2)
    s.fe_press("cross"); time.sleep(1.5)
    on2 = first in D2
    if (city in D2) != on2:
        for _ in range(D1ROW if on2 else 7): s.fe_press("down", gap=0.6)
        s.fe_press("cross", gap=1.5)
    rows = D2 if city in D2 else D1
    for _ in range(rows[city]): s.fe_press("down", gap=0.6)
    s.fe_press("cross"); time.sleep(3)
    for _ in range(int(WX or 0)): s.fe_press("down", gap=0.5)
    s.fe_press("cross")
    s._car_pick(car, city)
    s.wait_game_start("%s after %s" % (city, first))
def run(s):
    if FIRST:
        s.menu("take_a_ride/" + FIRST); s.wait_world(what="first"); s.check_city(FIRST, "first level")
        s.drive(6.0, s.car(0)[3])
        if os.environ.get("FOOT", "1") == "1":
            s.press("triangle", gap=3.0); s.press("triangle", gap=4.0)
        quit_to_menu(s)
        if NM: s.poke32(0x800933C8, 1)
        menu_again(s, FIRST, CITY, CAR)
    else:
        if NM: s.poke32(0x800933C8, 1)
        s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/wx=" + WX if WX else "", CAR))
    s.wait_world(what="start")
    s.check_city(CITY, "after %s" % FIRST if FIRST else "")
    hazard(s, "start"); s.screenshot("start"); hud(s, "start")
    for k in range(4):
        s.drive(8.0, s.car(0)[3]); hazard(s, "drive%d" % k)
    s.screenshot("driven"); fel, dmg = hud(s, "driven")
    mp, dn = s.word(0x800975F8), s.word(0x801D2DBC)
    s.record("state", detail="city %d variant %d nm %d mapdata %08x dn word %08x" % (*s.level_city(), s.word(0x800933C8), mp, dn))
    s.check("hud bars intact", fel == 1 and dmg == 1, "felony active %d damage active %d" % (fel, dmg))
    if mp & 0xFFFFFF == 0x1D2778:                     # NY Rain / night: the C174 Day/Night word lies inside the map data
        s.check("Day/Night word 0x801D2DBC holds level data", dn != 1, "%08x (CHI_C215=0: 1 = the menu's write)" % dn)
    s.check("no patched text word on stock bytes", not HAZ, "%d words" % len(HAZ))
