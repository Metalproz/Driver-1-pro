"""C695 (Infrastructure #245, 26.11., user): the player's cheat selection stays on into every mission start (Driver 1 + Driver 2
story, Select Mission D1 + D2 picks), no cheat is active during the main-menu attract demos, and the selection is back after the
demo (button press or its end). CHEATS (default GIANT,MIRROR,ALL BUSES,INVINCIBILITY) are chosen in the Cheats screen like a
player (u2/finish.select_cheats); a RAM-write trace covers the 16 cheat words (guest writes: pc / ra); the plugin's test aid
CHI_C695_LOG=1 prints the words at every parse / restore. MODE (one session each):
  d1story  Undercover > New Game (Driver 1): the interview (CITY 2, mission 0xAE)
  d2story  Undercover > New Game (Driver 2): Driver 2 mission 1 (Chicago)
  smd1     Undercover > Select Mission > Driver 1 Missions > The Bank Job (Miami); then pause > Quit: the menu keeps the selection
  smd2     Undercover > Select Mission > Driver 2 Missions > Train pursuit (D2 mission 3)
  demo     idle main menu -> attract demo (DEMOS starts, default 2): words during the demo (all 0 wanted) + frames, the 1st ended by
           a button press, the 2nd runs to its end; the selection back on the menu after each
Per mission: 3 frames ~1 s apart + the words (every chosen cheat on). Works with CHI_C695 off too (= today's behaviour: checks
report, EXPECT_OFF=1 turns the 'back after' / 'off during' checks into records).
Run: bash devtest/infra245/run.sh c695_keep MODE=d1story I245_NEW=CHI_C695=1"""
import importlib.util, os, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
_E = os.environ
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
_spec = importlib.util.spec_from_file_location("c288m695", str(Path(__file__).with_name("c288_menu.py")))
C = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(C)
U = C.U
_fs = importlib.util.spec_from_file_location("fin695", str(Path(__file__).resolve().parents[2] / "u2" / "finish.py"))
F = importlib.util.module_from_spec(_fs); _fs.loader.exec_module(F)
from runner.session import probe_env  # noqa: E402

MODE = _E.get("MODE", "d1story")
ENV = probe_env()
ENV.update({"CHI_C695_LOG": "1", "CHI_U2_LOG": "1"})
SESSION = dict(day=_E.get("DAY", "var_m61_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m61_chi_night.lev"), s4=True, env=ENV)
CHEATS = [c.strip() for c in _E.get("CHEATS", "GIANT,MIRROR,ALL BUSES,INVINCIBILITY").split(",") if c.strip()]
SOFT = _E.get("EXPECT_OFF") == "1"
W16 = [0x8009681C, 0x80096820, 0x8009D8DC, 0x8009D8E0, 0x8009D8E4, 0x8009D8E8, 0x8009D8EC, 0x800933C4, 0x800933C8, 0x800933CC,
       0x8009342C, 0x800937D4, 0x800937D8, 0x800937F8, 0x80093990, 0x8009D8F0]
N16 = ["INV", "IMM", "REAR", "MINIS", "STILTS", "LOWG", "ANTI", "INFM", "NGHT", "SPD2", "HELL", "LOWP", "NOCL", "PPM", "DMGX", "MIRR"]
WORD = {"GIANT": (0x800933CC, 0x40), "ALL BUSES": (0x800933CC, 0x80), "MIRROR": (0x8009D8F0, 1), "INVINCIBILITY": (0x8009681C, 1),
        "IMMUNITY": (0x80096820, 1), "WIDE VIEW": (0x800933CC, 0x1000), "GTA VIEW": (0x800933CC, 0x2000), "MINIS": (0x8009D8E0, 1),
        "SUPER SPEED": (0x800933CC, 1), "NIGHTMARE": (0x800933C8, 1), "HELL": (0x8009342C, 1), "INFINITE MASS": (0x800933C4, 0x20)}
RANGES = [(0x8009681C, 0x80096824), (0x8009D8DC, 0x8009D8F4), (0x800933C4, 0x800933D0), (0x8009342C, 0x80093430),
          (0x800937D4, 0x800937DC), (0x800937F8, 0x800937FC), (0x80093990, 0x80093994)]
DEMOW, FC, CH_SCREEN, IDLE = 0x80096844, 0x800970D8, 0x801CDE5C, 0x801CDE68
SEL = []


def words(s):
    return [s.word(a) for a in W16]


def fmt(ws):
    return " ".join("%s=%X" % (n, w) for n, w in zip(N16, ws) if w) or "all 0"


def trace_arm(s):
    s.d.cmd("wtrace_clear")
    for lo, hi in RANGES:
        s.d.cmd("wtrace_arm", lo="0x%08X" % lo, hi="0x%08X" % hi)


def trace_dump(s, tag):
    try:
        ents = s.d.cmd("wtrace_dump", count=4000, addr_lo="0x%08X" % 0x80093300, addr_hi="0x%08X" % 0x8009D900).get("entries", [])
    except Exception as e:                                # noqa: BLE001
        s.record("writes " + tag, detail="wtrace_dump: %s" % e); return []
    hits = []
    for e in ents:
        a = (int(e["addr"], 16) if isinstance(e["addr"], str) else e["addr"]) | 0x80000000
        if any(lo <= a < hi for lo, hi in RANGES):
            hits.append("%08X %s->%s pc %s ra %s f %s" % (a, e.get("old"), e.get("new"), e.get("pc"), e.get("ra"), e.get("frame")))
    s.record("guest writes " + tag, detail="%d: %s" % (len(hits), hits[:30]))
    s.d.cmd("wtrace_clear")
    return hits


def chosen_on(s, where):
    ws = words(s)
    bad = [n for n in CHEATS if n in WORD and (s.word(WORD[n][0]) & WORD[n][1]) != WORD[n][1]]
    (s.record if SOFT and where != "main menu after the Cheats screen" else s.check)("chosen cheats on: %s" % where, not bad,
        "off: %s | words %s" % (bad, fmt(ws)))
    return ws


def unpause(s):
    """the FMV-skip START presses can leave the pause menu up: START again until the game frame counter moves"""
    for _ in range(3):
        a = s.word(FC); time.sleep(0.6)
        if s.word(FC) != a:
            return
        s.press("start", gap=1.0)


def series(s, tag):
    unpause(s)
    for i in range(3):
        ws = words(s)
        s.screenshot("%s_f%d" % (tag, i + 1))
        s.record("%s frame %d words" % (tag, i + 1), detail="fc %d: %s" % (s.word(FC), fmt(ws)))
        time.sleep(1.0)
    chosen_on(s, tag)


def car_list_pass(s):
    """C561 (probe env): a Select Mission row opens the car list -> the mission's own car (cross, cross)"""
    t0 = time.time()
    while time.time() - t0 < 25 and not s.in_level():
        if s.word(CH_SCREEN) == 6 and s.in_frontend() is not None and not s.in_level():
            time.sleep(1.5)
            s.fe_press("cross", gap=1.0); s.fe_press("cross")
            s.record("C561 car list", detail="the mission's own car")
            return
        time.sleep(0.3)


def run_d1story(s):
    C.to_undercover(s)
    C.uc_to(s, "New Game (Driver 1)")
    s.fe_press("cross")
    t = time.time()
    while time.time() - t < 150 and not (s.word(C.CITY) == 2 and s.word(C.MISSION) == 0xAE and s.in_level()):
        time.sleep(6); s.press("start", gap=0.5)
    s.check("Driver 1 story: the interview (CITY 2, mission 0xAE)", s.word(C.CITY) == 2 and s.word(C.MISSION) == 0xAE,
            "CITY %d mission %#x" % (s.word(C.CITY), s.word(C.MISSION)))
    time.sleep(3)
    series(s, "d1story")


def run_d2story(s):
    try:
        C.save_file(s).unlink()
    except OSError:
        pass
    C.to_undercover(s)
    C.uc_to(s, "New Game (Driver 2)")
    s.fe_press("cross")
    s.wait_for(lambda: s.in_level(), 150, "in level")
    U.wait_state(s, lambda st: st["mission"] == 1 and st["state"] == 1 and st["frame"] > 5, 120, "Driver 2 mission 1 running")
    time.sleep(3)
    series(s, "d2story")


def run_sm(s, d1):
    C.sm_open(s)
    if d1:
        C.page_turn(s, 0, "Driver 1 Missions")
        s.cursor_to(0, "The Bank Job")
    else:
        C.page_turn(s, 1, "Driver 2 Missions")
        s.cursor_to(2, "Train pursuit")
    s.fe_press("cross"); time.sleep(2)
    car_list_pass(s)
    s.wait_for(lambda: s.in_level() and not s.in_frontend(), 150, "in level")
    if d1:
        time.sleep(5)
        s.check("Driver 1 pick: mission 1 in Miami", s.word(C.MISSION) == 1 and s.word(C.CITY) == 0,
                "MISSION %d CITY %d" % (s.word(C.MISSION), s.word(C.CITY)))
        series(s, "smd1")
        # what a saved replay's header unpack does to the words (load block 0x80024868 / C190UN / the host syncs): other cheats
        # than the menu's. Test aid FOREIGN=1 (default): INVINCIBILITY off, GIANT + ALL BUSES off, MIRROR off, NIGHTMARE on, right
        # before the Quit; the menu must show the player's selection again (C695), not these (today).
        if _E.get("FOREIGN", "1") == "1":
            s.poke32(0x8009681C, 0); s.poke32(0x800933CC, s.word(0x800933CC) & ~0xC0); s.poke32(0x8009D8F0, 0)
            s.poke32(0x800933C8, 1)
            time.sleep(0.5)
            s.record("foreign words written in the mission (as a saved replay's unpack)", detail=fmt(words(s)))
        import city_switch
        city_switch.quit_to_menu(s)
        C.to_main(s)
        time.sleep(1.0)
        ws = words(s)
        s.record("menu after quitting the mission", detail=fmt(ws))
        (s.record if SOFT else s.check)("menu after quitting the D1 mission = the selection", ws == SEL[0],
                                        "now %s | chosen %s" % (fmt(ws), fmt(SEL[0])))
    else:
        U.wait_state(s, lambda st: st["mission"] == 3 and st["state"] == 1 and st["frame"] > 5, 120, "Driver 2 mission 3 running")
        time.sleep(3)
        series(s, "smd2")


def run_demo(s):
    n = int(_E.get("DEMOS", "2"))
    sel = words(s)
    for k in range(n):
        C.to_main(s)
        s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)   # idle 1488 of 1500
        s.wait_for(lambda: s.word(DEMOW) == 1, 60, "demo %d started" % (k + 1))
        s.wait_for(lambda: s.word(FC) < 40, 60, "demo %d frame counter reset" % (k + 1), poll=0.05, fail=False)
        s.wait_for(lambda: 60 < s.word(FC) < 600, 60, "demo %d running 60 frames" % (k + 1), fail=False)
        offs = []
        for i in range(3):
            ws = words(s)
            offs.append(ws)
            s.screenshot("demo%d_f%d" % (k + 1, i + 1))
            s.record("demo %d frame %d words" % (k + 1, i + 1), detail="fc %d: %s" % (s.word(FC), fmt(ws)))
            time.sleep(1.0)
        on = [fmt(w) for w in offs if any(w)]
        (s.record if SOFT else s.check)("demo %d: every cheat word 0 during the demo" % (k + 1), not on, "; ".join(on)[:300])
        if k == 0:
            s.press("start", gap=1.0)                      # the player presses a button: the demo ends
        s.wait_for(lambda: s.word(DEMOW) == 0, 300, "demo %d ended" % (k + 1), poll=0.5)
        C.to_main(s)
        time.sleep(1.0)
        ws = words(s)
        s.record("menu after demo %d (%s)" % (k + 1, "button" if k == 0 else "its end"), detail=fmt(ws))
        (s.record if SOFT else s.check)("selection back after demo %d" % (k + 1), ws == sel, "now %s | chosen %s" % (fmt(ws), fmt(sel)))
        s.screenshot("menu_after_demo%d" % (k + 1))


def run(s):
    C.to_main(s)
    F.select_cheats(s, CHEATS)
    C.to_main(s)
    time.sleep(1.0)
    ws = chosen_on(s, "main menu after the Cheats screen")
    SEL[:] = [ws]
    s.record("selection", detail=fmt(ws))
    trace_arm(s)
    {"d1story": run_d1story, "d2story": run_d2story, "smd1": lambda s: run_sm(s, True), "smd2": lambda s: run_sm(s, False),
     "demo": run_demo}[MODE](s)
    trace_dump(s, MODE)
    s.check("alive", s.alive(), "")
