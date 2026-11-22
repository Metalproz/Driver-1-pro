"""C561 (Infrastructure #189, 20.11.): Select Mission lets the player choose any car (CHI_C561=1, CHI_C560=1 for the list).
Undercover > Select Mission (Mods > Unlock All > Select Mission, RUNNER_SELECT_MISSION=1) -> MODE d1: Driver 1 Missions ->
Miami 'The Bank Job' (mission 1), d2: Driver 2 Missions -> Chicago 'Train pursuit' (D2 mission 3). The mission row opens the
car groups (screen 6) with the cursor on the mission's own car; CAR = runner entry (index row + 1; 0 = keep the mission's
car with cross, cross). Checks: the car screen came up, the game runs the right mission (D1: MISSION 1 / CITY 0; D2: U2
status mission 3), the picked car is the player's (log 'C157 car N'; D1 map + pack: model 0 in pack memory), screenshot."""
import importlib.util, os, re, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
_E = os.environ
_spec = importlib.util.spec_from_file_location("c288m", str(Path(__file__).with_name("c288_menu.py")))
C = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(C)
U = C.U
MODE = _E.get("MODE", "d1")
CAR = int(_E.get("CAR", "45"))
ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_C288": "1", "CHI_C204": "1", "CHI_C560": "1", "CHI_C561": "1"}
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
SESSION = dict(day="var_m55_chi_day.lev", night="var_m55_chi_night.lev", s4=True, env=ENV)


def log_lines(s):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return open(src, encoding="latin1").read().splitlines()
    except OSError:
        return []


def run(s):
    C.sm_open(s)
    if MODE == "d1":
        C.page_turn(s, 0, "Driver 1 Missions")
        s.cursor_to(0, "The Bank Job")
    else:
        C.page_turn(s, 1, "Driver 2 Missions")
        s.cursor_to(2, "Train pursuit")
    s.screenshot("mission_row")
    s.fe_press("cross"); time.sleep(2)
    opened = s.wait_for(lambda: s.word(0x801CDE5C) == 6 and not s.in_level(), 20, "car groups", fail=False)
    time.sleep(1.5)
    s.check("C561: the mission row opens the car list", opened and not s.in_level(), "screen %d" % s.word(0x801CDE5C))
    s.screenshot("car_groups")
    g0 = s.word(0x801D2DC0)
    s.record("groups cursor", detail="row %d (the mission car's group)" % g0)
    if CAR:
        s._car_pick_raw(CAR, None, s.car_groups(None))
    else:
        s.fe_press("cross", gap=1.0); s.screenshot("car_list"); s.fe_press("cross")
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level")
    time.sleep(5)
    lg = log_lines(s)
    pick = [l for l in lg if "C157 car select" in l or "C157 car " in l or "C561" in l]
    s.record("log", detail=" | ".join(x.split("driver.chicago: ")[-1] for x in pick[-4:]))
    s.check("C561 confirm remapped to the mission", any("C561 Select Mission confirmed" in l for l in lg), "")
    if MODE == "d1":
        s.check("Driver 1 mission 1 in Miami (MISSION 1, CITY 0)", s.word(0x80096808) == 1 and s.word(0x80096834) == 0,
                "MISSION %d CITY %d" % (s.word(0x80096808), s.word(0x80096834)))
        c0 = s.word(0x800A1AB0)
        s.check("player car: %s" % ("the picked pack (model in pack memory)" if CAR else "the mission's own car"),
                (c0 >= 0x9F000000) == (CAR != 0), "%08X" % c0)
    else:
        U.wait_state(s, lambda st: st["mission"] == 3 and st["state"] == 1 and st["frame"] > 5, 90, "Driver 2 mission 3 running")
        st = U.status(s)
        s.check("Driver 2 mission 3 runs", st and st["mission"] == 3, str(st and st["mission"]))
    if CAR:
        loads = [l for l in lg if re.search(r"C157 car -?\d+ '", l) or "C157 the city's own car" in l]
        s.check("the picked car is the last car loaded (log 'C157 car %d')" % (CAR - 1), bool(loads) and ("C157 car %d '" % (CAR - 1)) in loads[-1],
                (loads[-1].split("driver.chicago: ")[-1][:120] if loads else "none"))
    time.sleep(2)
    s.screenshot("in_mission")
    s.drive(4)
    s.screenshot("in_mission_drive")
