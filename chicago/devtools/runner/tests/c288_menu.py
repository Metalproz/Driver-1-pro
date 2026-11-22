"""C287 / C288 (Infrastructure #86, user 09.11.): the Undercover screen with both stories, Select Mission, the PRO stamp.

Package = probe 45's env + CHI_U2=1; runtime CHI_U2=1, CHI_C288=1, CHI_C287=1 (both default off until this passes);
Mods > Unlock All > Select Mission ticked (RUNNER_SELECT_MISSION=1, set here). MODE = one of (default fresh), one session each:
  fresh   fresh boot: main menu = Driver 1's ring (Undercover -> right = Car Chases, no 'Undercover (Driver 2)' row), the
          PRO stamp in the framebuffer (its ink texels in its colours), main-menu screenshot (the user's proof); Undercover
          screen: 5 rows with the new labels, the cursor walks them (Load Saved Game (Driver 2) grey = skipped without a save)
  d1new   New Game (Driver 1) -> Driver 1's story starts (the interview: CITY 2, mission 0xAE), as undercover_interview
  d2new   New Game (Driver 2) -> Driver 2's mission 1 runs (status block), the story flag + CHI_U2_TEST_WIN: M1 complete ->
          the save says 2 -> mission 2 loads and runs (full level load, no menu)
  load    a save 'U2SAVE1 9 0' (Leaving Chicago, Chicago night rain) -> Load Saved Game (Driver 2) -> mission 9 runs; complete ->
          mission 10 is Havana (another level): back to the menus, save 10; Load Saved Game (Driver 2) -> M10 in Havana by day
  sm      Select Mission: Driver 1 Missions -> Miami 'The Bank Job' (mission 1: MISSION 1, CITY 0 Miami) -> quit; Driver 2
          Missions -> Chicago 'Train pursuit' (D2 mission 3 runs)
  prooff  Driver 1 Pro off (chicago-slot feature off): Driver 1's own Undercover screen words, no stamp drawn
  proof   only the main-menu screenshot with the stamp (for Strategy)
Run: MODE=d2new python -m runner run c288_menu --build build-wip --copy infra86a --port 4420 (devtools)."""
import importlib.util, os, struct, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
_E = os.environ
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
from runner.session import probe_env, StepFailed  # noqa: E402

ENV = probe_env("d2 cities 45")
ENV.update({"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_C288": "1", "CHI_C287": "1", "CHI_C204": "1"})
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
MODE = _E.get("MODE", "fresh")
ENV["CHI_U2_C351"] = _E.get("CHI_U2_C351", "0")             # #114: #86's own flow (no end menu, host-file Load row); C351's = c351_end
if MODE in ("d2new", "load"):
    ENV["CHI_U2_TEST_WIN"] = _E.get("WIN", "150")          # test aid: a mission completes at core frame 150 (story flow)
if MODE == "prooff":
    os.environ["CHI_FEATURES_OFF"] = "driver.chicago:chicago-slot"

UC_PL, UC_CUR, CH_SCREEN, MAIN_CUR, CAPTION = 0x801CE9E8, 0x801CEA38, 0x801CDE5C, 0x801CDE60, 0x801CDC8C
CITY, MISSION, IN_FRONTEND = 0x80096834, 0x80096808, 0x800967C8
LABELS = ["New Game (Driver 1)", "New Game (Driver 2)", "Load Saved Game (Driver 1)", "Load Saved Game (Driver 2)", "Select Mission"]
STAMP_X, STAMP_Y = 216, 48


def cstr(s, a):
    if a < 0x200000:
        a |= 0x80000000
    return s.ram(a, 40).split(b"\0")[0].decode("latin-1")


def uc_list(s):
    """[(label, font word, colour)] of the Undercover screen's list (through the pointer word that replaced it)"""
    lst, out = s.word(UC_PL), []
    if lst >> 24 not in (0x80, 0x9F):
        return out
    for r in range(8):
        e = struct.unpack("<4I", s.ram(lst + 16 * r, 16))
        if e[0] == 0xFFFFFFFF:
            break
        out.append((cstr(s, e[2]), e[1], e[3]))
    return out


def no_demo(s):
    """test aid: the main menu's idle counter (0x801CDE68, attract demo at 1500) back to 0 (a headless copy runs ~4x)"""
    s.d.cmd("write_ram", addr="0x801CDE68", val=0); s.d.cmd("write_ram", addr="0x801CDE69", val=0)


def demo_running(s):
    """the idle attract demo plays a level from the main menu (gInFrontend stays 1): the game frame counter moves"""
    a = s.word(0x800970D8); time.sleep(0.3)
    return s.word(0x800970D8) != a


def menu_loop_runs(s):
    """the main-menu loop's idle counter (0x801CDE68) moves (not the loading screen, which keeps screen word 1)"""
    a = s.word(0x801CDE68); time.sleep(0.4)
    return s.word(0x801CDE68) != a


def to_main(s):
    """title / attract demo -> the main menu (gInFrontend 1, screen 1, no demo); the idle attract demo starts after ~1500
    menu frames (fast headless copies: seconds), so every caller checks soon after this"""
    for _ in range(8):
        if demo_running(s):
            s.press("start", gap=2.0)
            continue
        if s.word(IN_FRONTEND) == 1 and s.word(CH_SCREEN) == 1 and s.word(MAIN_CUR) < 9:
            break
        s.press("triangle", gap=2.0)
    no_demo(s)
    s.fe_settle()
    s.wait_for(lambda: s.word(IN_FRONTEND) == 1 and s.word(CH_SCREEN) == 1 and s.word(MAIN_CUR) < 9 and not demo_running(s)
               and menu_loop_runs(s), 60, "main menu (its loop running)")
    no_demo(s)


def to_undercover(s):
    if s.word(MAIN_CUR) != 0:
        s.main_to(0)
    s.fe_press("cross"); time.sleep(1.5)
    s.wait_for(lambda: s.word(CH_SCREEN) == 6, 20, "Undercover screen")
    s.wait_for(lambda: len(uc_list(s)) >= 4, 10, "our Undercover rows")


def uc_to(s, label):
    """cursor to the row with this label (reads the cursor after each DOWN)"""
    for _ in range(12):
        lab = [x[0] for x in uc_list(s)]
        cur = s.word(UC_CUR)
        if cur < len(lab) and lab[cur] == label:
            return
        s.fe_press("down", gap=0.4)
    raise StepFailed("Undercover: row %r not reached (cursor %d, rows %s)" % (label, s.word(UC_CUR), [x[0] for x in uc_list(s)]))


def stamp_ok(s):
    no_demo(s)
    return _stamp_ok(s)


def _stamp_ok(s):
    """the stamp's ink in the framebuffer: VRAM rows at (216.., 48..) hold the CLUT's reds at the texture's ink texels"""
    h = s.d.cmd("vram_peek", x=STAMP_X, y=STAMP_Y, w=104, h=107)["hex"]
    px = struct.unpack(">%dH" % (104 * 107), bytes.fromhex(h))
    reds = {0x0C72, 0x0C97, 0x14DA}
    n = sum(1 for p in px if (p & 0x7FFF) in reds)
    return n, n > 1500


def save_file(s):
    return s.copy_dir / "cards" / "driver2_story.sav"


def run_fresh(s, proof_only=False):
    try:
        save_file(s).unlink()                            # a fresh install: no Driver 2 story save
    except OSError:
        pass
    to_main(s)
    s.wait_for(lambda: stamp_ok(s)[1], 8, "PRO stamp drawn", fail=False, poll=0.1)
    n, ok = stamp_ok(s)
    s.screenshot("main_menu_stamp")
    s.check("C287 PRO stamp on the main menu", ok, "%d stamp-red pixels in its rectangle" % n)
    if proof_only:
        return
    s.check("main menu: cursor on Undercover, its caption", s.word(MAIN_CUR) == 0 and cstr(s, s.word(CAPTION)) == "Undercover",
            "cursor %d caption %r" % (s.word(MAIN_CUR), cstr(s, s.word(CAPTION))))
    s.fe_press("right"); time.sleep(0.8)
    c1, cap1 = s.word(MAIN_CUR), cstr(s, s.word(CAPTION))
    s.fe_press("left"); time.sleep(0.8)
    s.check("Q113: no 'Undercover (Driver 2)' row (Undercover -> right = Car Chases)", c1 == 1 and "Driver 2" not in cap1,
            "cursor %d caption %r" % (c1, cap1))
    s.check("main menu's row table is Driver 1's (no relocation)", s.word(0x801C0B3C) == 0x2484DDDC and s.word(0x801C0B40) == 0x24050008,
            "%08x %08x" % (s.word(0x801C0B3C), s.word(0x801C0B40)))
    to_undercover(s)
    time.sleep(1.0)
    n2, ok2 = stamp_ok(s)
    s.check("C287 stamp on the Undercover screen too (same picture)", ok2, "%d stamp-red pixels" % n2)
    rows = uc_list(s)
    s.screenshot("undercover")
    s.check("C288 Undercover rows = the new labels", [r[0] for r in rows] == LABELS, str([r[0] for r in rows]))
    grey = [r[0] for r in rows if r[2] != 0xFFFFFFFF]
    s.check("Load Saved Game (Driver 2) grey without a save", grey == ["Load Saved Game (Driver 2)"], str(grey))
    seen = [s.word(UC_CUR)]
    for _ in range(5):
        s.fe_press("down", gap=0.4); seen.append(s.word(UC_CUR))
    s.check("cursor walks the rows, skipping the grey one", seen[:5] == [0, 1, 2, 4, 0], str(seen))
    hl = [r[1] & 0xFF for r in uc_list(s)]
    s.check("highlight follows the cursor", hl[s.word(UC_CUR)] == 1 and sum(hl) == 1, str(hl))
    s.fe_press("triangle", gap=0.5)
    s.wait_for(lambda: s.word(CH_SCREEN) == 1, 20, "back on the main menu")
    s.wait_for(lambda: stamp_ok(s)[1], 8, "PRO stamp back on the main menu", fail=False, poll=0.1)
    s.check("C287 stamp back on the main menu", stamp_ok(s)[1], "%d" % stamp_ok(s)[0])


def run_d1new(s):
    to_main(s); to_undercover(s)
    uc_to(s, "New Game (Driver 1)")
    s.fe_press("cross")
    t = time.time()
    while time.time() - t < 150 and not (s.word(CITY) == 2 and s.word(MISSION) == 0xAE and not s.in_frontend()):
        time.sleep(6); s.press("start", gap=0.5)           # the intro FMV: start skips it
    s.check("New Game (Driver 1) = Driver 1's story (interview: CITY 2, mission 0xAE)", s.word(CITY) == 2 and s.word(MISSION) == 0xAE,
            "CITY %d mission %#x" % (s.word(CITY), s.word(MISSION)))
    time.sleep(3)
    s.screenshot("d1_new_game")
    st = U.status(s)
    s.check("no Driver 2 mission in Driver 1's story", st is None or st["state"] == 0, str(st and st["mission"]))


def run_d2new(s):
    try:
        save_file(s).unlink()
    except OSError:
        pass
    to_main(s); to_undercover(s)
    uc_to(s, "New Game (Driver 2)")
    s.fe_press("cross")
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level")
    U.wait_state(s, lambda st: st["mission"] == 1 and st["state"] == 1 and st["frame"] > 5, 90, "Driver 2 mission 1 running")
    s.check_city("chicago", "M1")
    time.sleep(2)
    s.screenshot("d2_m1")
    # the story goes on: CHI_U2_TEST_WIN completes M1 -> save 2 -> mission 2 loads without the menu
    U.wait_state(s, lambda st: st["mission"] == 2 and st["state"] == 1 and st["frame"] > 5, 150, "story: mission 2 running after M1")
    txt = save_file(s).read_text() if save_file(s).exists() else ""
    s.check("save written: next mission 2", txt.split()[:2] == ["U2SAVE1", "2"], repr(txt))
    s.check("no frontend between the missions", not s.in_frontend(), "gInFrontend %d" % s.word(IN_FRONTEND))
    s.screenshot("d2_m2")


def run_load(s):
    to_main(s)
    save_file(s).parent.mkdir(parents=True, exist_ok=True)
    save_file(s).write_text("U2SAVE1 9 0\n")
    to_undercover(s)
    grey = [r[0] for r in uc_list(s) if r[2] != 0xFFFFFFFF]
    s.check("Load Saved Game (Driver 2) enabled with a save", not grey, str(grey))
    uc_to(s, "Load Saved Game (Driver 2)")
    s.fe_press("cross")
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level")
    U.wait_state(s, lambda st: st["mission"] == 9 and st["state"] == 1 and st["frame"] > 5, 90, "saved mission 9 running")
    s.check_city("chicago", "M9")
    s.check("M9 = the night level", s.level_city()[1] == 2, "variant %d" % s.level_city()[1])
    # M9 complete -> M10 is Havana (another level): back to the menus with the save at 10, then Load Saved Game (Driver 2)
    s.wait_for(lambda: s.in_frontend(), 150, "back in the menus after M9 (next mission in another city)")
    txt = save_file(s).read_text() if save_file(s).exists() else ""
    s.check("save: next mission 10", txt.split()[:2] == ["U2SAVE1", "10"], repr(txt))
    to_main(s); to_undercover(s)
    uc_to(s, "Load Saved Game (Driver 2)")
    s.fe_press("cross")
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level (M10)")
    U.wait_state(s, lambda st: st["mission"] == 10 and st["state"] == 1 and st["frame"] > 5, 120, "mission 10 (Havana) running")
    s.check_city("havana", "M10 from the save")
    s.check("M10 = Havana's day level", s.level_city()[1] == 3, "variant %d" % s.level_city()[1])
    time.sleep(2)
    s.screenshot("d2_m10_havana")


def sm_open(s):
    to_main(s); to_undercover(s)
    uc_to(s, "Select Mission")
    s.fe_press("cross"); time.sleep(1.5)
    s.wait_city_list()
    s.check("Select Mission opens its page", cstr(s, s.word(U.PAGE_TITLE)) == "Select Mission", cstr(s, s.word(U.PAGE_TITLE)))


def page_turn(s, row, what):
    s.cursor_to(row, what)
    title = s.word(U.PAGE_TITLE)
    s.fe_press("cross", gap=1.0)
    t0 = time.time()
    while time.time() - t0 < 10 and s.word(U.PAGE_TITLE) == title:
        time.sleep(0.2)


def run_sm(s):
    import city_switch
    sm_open(s)
    s.screenshot("sm_root")
    page_turn(s, 0, "Driver 1 Missions")
    s.check("Driver 1 Missions: Miami's first page", cstr(s, s.word(U.PAGE_TITLE)) == "Miami (Driver 1)", cstr(s, s.word(U.PAGE_TITLE)))
    s.screenshot("sm_d1_miami")
    s.cursor_to(0, "The Bank Job")
    s.fe_press("cross"); time.sleep(3)
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level (D1 mission 1)")
    time.sleep(4)
    s.check("Driver 1 pick: mission 1 in Miami (MISSION 1, CITY 0)", s.word(MISSION) == 1 and s.word(CITY) == 0,
            "MISSION %d CITY %d" % (s.word(MISSION), s.word(CITY)))
    s.screenshot("sm_d1_bank_job")
    city_switch.quit_to_menu(s)
    sm_open(s)
    page_turn(s, 1, "Driver 2 Missions")
    s.check("Driver 2 Missions: Chicago's page", cstr(s, s.word(U.PAGE_TITLE)).startswith("Chicago"), cstr(s, s.word(U.PAGE_TITLE)))
    s.cursor_to(2, "Train pursuit")
    s.fe_press("cross"); time.sleep(3)
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level (D2 mission 3)")
    U.wait_state(s, lambda st: st["mission"] == 3 and st["state"] == 1 and st["frame"] > 5, 90, "Driver 2 mission 3 running")
    st = U.status(s)
    s.check("Driver 2 pick: mission 3 runs", st and st["mission"] == 3, str(st and st["mission"]))
    s.screenshot("sm_d2_m3")


def run_prooff(s):
    to_main(s)
    time.sleep(3)
    n, ok = stamp_ok(s)
    s.screenshot("main_menu_pro_off")
    s.check("Pro off: no stamp", not ok, "%d" % n)
    s.fe_press("cross"); time.sleep(1.5)
    s.wait_for(lambda: s.word(CH_SCREEN) == 6, 20, "Undercover screen")
    w = [s.word(a) for a in (0x801C6DF4, 0x801C6E1C, 0x801CE9E8, 0x801CE9F0)]
    s.check("Pro off: Driver 1's own Undercover screen words", w == [0x2624EA18, 0x2605E9E8, 0x00C80140, 0x001C0700], " ".join("%08x" % x for x in w))
    s.screenshot("undercover_pro_off")


def run(s):
    mode = MODE
    {"fresh": run_fresh, "d1new": run_d1new, "d2new": run_d2new, "load": run_load, "sm": run_sm, "prooff": run_prooff,
     "proof": lambda s: run_fresh(s, True)}[mode](s)
