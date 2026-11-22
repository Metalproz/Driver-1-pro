"""C561 r2 (Infrastructure #198, user probe 56 F22): the car picked in Select Mission must be the player's car in EVERY mission.
KIND=d1|d2, MISSION=n (Driver 1 mission number / Driver 2 mission number), CAR = runner car entry (index row + 1; 53 = the
1966 GM TDH 5303 bus, the user's probe-56 pick). Select Mission -> the mission row -> the car list -> CAR -> in level.
Checks: the mission runs; the picked car's pack is the player's car = car 0 draws model 0 and model 0 is the pack's
(model table 0x800A1AB0[0] in pack memory 0x9Fxxxxxx); a Driver 2 on-foot start: the mission's own car (C561R target) is
the pack car (model 0) where it stands, Tanner gets in (door aid) -> car 0 = the pack. Screenshots in the car."""
import importlib.util, os, re, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
_E = os.environ
KIND = _E.get("KIND", "d1")
MIS = int(_E.get("MISSION", "44"))
CAR = int(_E.get("CAR", "53"))
if KIND == "d2":
    _E["MISSION"] = str(MIS); _E.setdefault("MENU", "1"); _E["C561_CAR"] = str(CAR); _E["CHI_C561"] = "1"; _E["CHI_C560"] = "1"
_spec = importlib.util.spec_from_file_location("c288m_any", str(Path(__file__).with_name("c288_menu.py")))
C = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(C)
_s2 = importlib.util.spec_from_file_location("u2m_any", str(Path(__file__).with_name("u2_mission.py")))
UM = importlib.util.module_from_spec(_s2); _s2.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV.update({"CHI_C288": "1", "CHI_C560": "1", "CHI_C561": "1"})
C347 = _E.get("C347_FILE", r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra198/c347_cmd_c561.txt")   # C204 test aid (tanner x z look)
ENV["CHI_C347_TEST"] = C347; _E["CHI_C347_TEST"] = C347
for k in ("CHI_C561R",):
    if k in _E: ENV[k] = _E[k]
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
CAR0, SZ = 0x8009B0A4, 0x18C
# u2_plugin.c s_c288_d1m order (number, city 0 Miami 1 SF 2 LA 3 NY); 8 rows a page + 'More missions' / 'Back'
D1 = [(1, 0), (2, 0), (4, 0), (55, 0), (56, 0), (3, 0), (5, 0), (53, 0), (6, 0), (7, 0), (54, 0), (8, 0), (10, 0), (9, 0), (11, 0),
      (12, 0), (13, 0), (14, 1), (15, 1), (57, 1), (16, 1), (58, 1), (17, 1), (18, 1), (20, 1), (19, 1), (21, 1), (22, 1), (59, 1),
      (60, 1), (23, 1), (24, 1), (25, 1), (26, 2), (28, 2), (27, 2), (29, 2), (30, 2), (62, 2), (31, 2), (32, 2), (33, 2), (34, 3),
      (63, 3), (64, 3), (36, 3), (35, 3), (37, 3), (38, 3), (40, 3), (39, 3), (41, 3), (43, 3), (42, 3), (44, 3)]


def d1_pages():
    pages, i = [], 0
    while i < len(D1):
        j = i
        while j < len(D1) and D1[j][1] == D1[i][1]:
            j += 1
        for k in range(i, j, 8):
            pages.append([n for n, _ in D1[k:min(j, k + 8)]])
        i = j
    return pages


def car0_state(s):
    m = s.ram(CAR0 + 2, 1)[0]
    tab = s.word(0x800A1AB0 + 4 * m)
    t0 = s.word(0x800A1AB0)
    return dict(model=m, ptr=tab, ptr0=t0, pack=(tab >> 24) == 0x9F)


def log_lines(s):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return open(src, encoding="latin1").read().splitlines()
    except OSError:
        return []


def run(s):
    if KIND == "d1":
        C.sm_open(s)
        C.page_turn(s, 0, "Driver 1 Missions")
        pages = d1_pages()
        pi = next(p for p, pg in enumerate(pages) if MIS in pg)
        for k in range(pi):
            C.page_turn(s, len(pages[k]), "More missions")
        s.cursor_to(pages[pi].index(MIS), "mission %d" % MIS)
        s.screenshot("mission_row")
        s.fe_press("cross"); time.sleep(2)
        opened = s.wait_for(lambda: s.word(0x801CDE5C) == 6 and not s.in_level(), 20, "car groups", fail=False)
        time.sleep(1.5)
        s.check("the mission row opens the car list", opened, "screen %d" % s.word(0x801CDE5C))
        s._car_pick_raw(CAR, None, s.car_groups(None))
        s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level")
        time.sleep(5)
        s.check("Driver 1 mission %d runs" % MIS, s.word(0x80096808) == MIS, "MISSION %d CITY %d" % (s.word(0x80096808), s.word(0x80096834)))
    else:
        UM.start(s)
        UM.wait_state(s, lambda st: st["frame"] >= 30, 60, "core frame 30")
        st = UM.status(s)
        s.check("Driver 2 mission %d runs" % MIS, st and st["mission"] == MIS, str(st and st["mission"]))
        if st["ptype"] != 1:                         # on-foot start: the mission's own car
            lg = log_lines(s)
            own = [l for l in lg if "C561R" in l and "own car" in l]
            s.record("own car", detail=" | ".join(x.split("driver.chicago: ")[-1] for x in own[-2:]))
            ti = int(re.search(r"target (\d+)", own[-1]).group(1)) if own else 0
            k = UM.target(s, UM.status(s), ti)[6]
            if k > 0:
                mk = s.ram(CAR0 + SZ * k + 2, 1)[0]
                s.check("on-foot start: the mission's own car (target %d, car %d) is the picked car (model 0)" % (ti, k), mk == 0, "model %d" % mk)
                if k == 24:                          # the own parked car: Tanner set at its left door (C347 aid), TRIANGLE
                    import math
                    for side, fwd in ((1, 60), (-1, 60), (1, 660), (-1, 660)):   # (a bus: C245's door window at the front)
                        cx, cz = UM.s32(s.word(CAR0 + SZ * 24 + 0x18)), UM.s32(s.word(CAR0 + SZ * 24 + 0x20))
                        a = (s.word(CAR0 + SZ * 24 + 0xF8) & 4095) * 2 * math.pi / 4096
                        dx, dz = int(side * 300 * math.cos(a) + fwd * math.sin(a)), int(-side * 300 * math.sin(a) + fwd * math.cos(a))
                        p = Path(C347); t = str(p) + ".t"
                        open(t, "w").write("tanner %d %d %d" % (cx + dx, cz + dz, 0)); os.replace(t, p)
                        time.sleep(1.5)
                        s.press("triangle", gap=3.0)
                        if s.wait_for(lambda: (UM.status(s) or {}).get("ptype") == 1, 8, "into the own car 24", fail=False):
                            break
                else:
                    UM.getin_target(s, ti)
            else:
                s.check("on-foot start: the mission's own car exists", False, "target %d slot %d" % (ti, k))
        time.sleep(2)
    c0 = car0_state(s)
    lg = log_lines(s)
    loads = [l for l in lg if re.search(r"C157 car -?\d+ '", l) or "pack models in" in l or "C354" in l or "C561" in l]
    s.record("log", detail=" | ".join(x.split("driver.chicago: ")[-1][:100] for x in loads[-5:]))
    incar = KIND == "d1" or (UM.status(s) or {}).get("ptype") == 1
    s.check("the picked car (CAR %d) is the player's car: in a car, car 0 model 0 from pack memory" % CAR, incar and c0["model"] == 0 and c0["pack"],
            "%s in car %s" % (c0, incar))
    s.screenshot("in_car")
    s.drive(3)
    s.screenshot("in_car_drive")
