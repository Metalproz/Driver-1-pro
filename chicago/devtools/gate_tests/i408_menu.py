"""#408 C906: PIC=7,38: Select Mission -> D2 mission -> the car list: picture of the car it opens on. GO=1: M7 with car CAR: Tanner stays on foot
without a key for WAIT s, then TRIANGLE at the parked car."""
import glob, importlib.util, os, re, time
from pathlib import Path
E = os.environ; E["MISSION"] = E.get("MISSION", "7"); E["MENU"] = "1"
T = Path(r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests")
sp = importlib.util.spec_from_file_location("u2m408", T / "u2_mission.py"); U = importlib.util.module_from_spec(sp); sp.loader.exec_module(U)
SESSION = dict(day=E["DAY"], night=E["NIGHTLEV"], s4=True, env=dict(U.ENV))
def log(s):
    l = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime); return open(l[-1], errors="replace").read() if l else ""
def cl(s): return s.wait_for(lambda: s.word(0x801CDE5C) == 6, 15, "car list", fail=False)
def run(s):
    for n in [int(v) for v in E.get("PIC", "7,38").split(",") if v]:
        m = len(log(s)); U.menu_mission(s, n, confirm=False); s.fe_press("cross", gap=1.5); s.check("M%d: the car list comes up" % n, cl(s)); time.sleep(1.5); s.screenshot("m%d_groups" % n); s.fe_press("cross", gap=2.5); s.screenshot("m%d_cars" % n)
        s.record("M%d list" % n, detail=" | ".join(x[16:150] for x in log(s)[m:].splitlines() if "C857" in x or "C561" in x)[-900:])
        for _ in range(4): s.fe_press("triangle", gap=1.5)
    if E.get("GO") != "1": return
    n = int(E["MISSION"]); m = len(log(s)); U.menu_mission(s, n, confirm=False); s.fe_press("cross", gap=1.5); cl(s); time.sleep(1.5); s._car_pick_raw(int(E.get("CAR", "50")), None, s.car_groups(None))
    s.wait_for(s.in_level, 120, "in level"); t = time.time(); row = []
    while time.time() - t < float(E.get("WAIT", "35")):                       # gates: this wait in turbo (game time)
        try: st = U.status(s); row.append((st["frame"], st["ptype"]))
        except Exception as x: row.append(str(x)[:30])
        if len(row) in (6, 20, 34): s.screenshot("foot%d" % len(row))
        time.sleep(1.0)
    s.record("player type per second (2 = on foot, 1 = car)", detail=str(row[::3]) + " changes " + str([r for i, r in enumerate(row) if i == 0 or r[1:] != row[i - 1][1:]][:12])); q = [r[1] for r in row if isinstance(r, tuple) and r[0] > 1]      # frames 0 / 1: the level is still being set up (#413)
    s.check("M%d: Tanner stays on foot without a key" % n, q and set(q) <= {0, 2} and q[-1] == 2, str(sorted(set(q)))); s.screenshot("before_triangle")
    if E.get("TRI", "1") == "0": s.check("alive", s.alive(3.0)); return      # gates: getting in is m7func's part (here the parked car is out of reach)
    s.press("triangle", hold=0.4); ok = s.wait_for(lambda: U.status(s)["ptype"] == 1, 12, "in the car", fail=False); s.screenshot("after_triangle"); s.check("TRIANGLE: he gets in", ok, str(U.status(s)["ptype"]))
    s.record("log", detail=" | ".join(x[16:150] for x in log(s)[m:].splitlines() if "C561" in x or "C204" in x)[-900:]); s.check("alive", s.alive(3.0))
