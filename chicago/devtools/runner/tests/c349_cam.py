"""C349 (Infrastructure #114): the camera after a played Driver 2 cutscene (CHI_U2_CUTPLAY=1).

MISSION=n (default 1). The intro cutscene plays (the mission's own start), then the player gets control:
- in a car: the camera must be Driver 1's follow camera on car 0 again (mode 0x80096897 = 0, target 0x80096888 = 0) with
  the fixed-camera tracking word back (0x800239B4) and the camera near the car;
- on foot (M1 / M6 / M21 / M33 ...): Tanner is put at the first car target's door (test aid +0xE0, C204's own enter rule)
  and gets in: the camera must then be Driver 2's lastCarCameraView (0 = the follow camera; pedest.c SetupGetOutCar /
  players.c ChangePedPlayerToCar), never the cutscene's fixed camera (mode 5).
Samples the camera for ~3 s after control and after entering the car. Never writes mission state (the door aid only moves
Tanner, as every u2 test). Env: probe-49 package + run_env, CHI_U2_TEST=1."""
import os, time, math, struct
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "1"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c349", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(_E.get("PROBE", "d2 cities 49")), **UM.ENV)
ENV["CHI_U2_CUTPLAY"] = _E.get("CHI_U2_CUTPLAY", "1")
for k in [k for k in _E if k.startswith("CHI_")]:
    ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)

CAM_MODE, CAM_FOLLOW, CAM_INCAR, CAM_POS, W_TRK, W_TRK_ORIG = 0x80096897, 0x80096888, 0x8009688C, 0x8008A8F0, 0x800239B4, None
CAR0 = UM.CAR0


def cam(s):
    m = s.word(CAM_MODE & ~3) >> ((CAM_MODE & 3) * 8) & 0xFF
    x, y, z = (UM.s32(s.word(CAM_POS + o)) for o in (0, 4, 8))
    cx, cz = UM.s32(s.word(CAR0 + 0x18)), UM.s32(s.word(CAR0 + 0x20))
    return dict(mode=m, follow=s.word(CAM_FOLLOW), incar=s.word(CAM_INCAR), trk=s.word(W_TRK), dist=int(math.hypot(x - cx, z - cz)),
                ptype=(UM.status(s) or {}).get("ptype"))


def sample(s, what, secs=3.0):
    out = []
    t = time.time()
    while time.time() - t < secs:
        out.append(cam(s)); time.sleep(0.25)
    modes = sorted({c["mode"] for c in out})
    s.record("camera " + what, detail="modes %s follow %s trk %s dist %d..%d ptype %s" % (
        modes, sorted({c["follow"] for c in out}), sorted({"%08x" % c["trk"] for c in out}),
        min(c["dist"] for c in out), max(c["dist"] for c in out), sorted({c["ptype"] for c in out})))
    return out


def run(s):
    st = UM.start(s)
    s.wait_for(lambda: any("cutscene" in l and "starts" in l for l in UM.u2_log(s)), 30, "the intro cutscene starts", fail=False)
    s.wait_for(lambda: any("released" in l for l in UM.u2_log(s)), 180, "the intro ends (released)")
    trk0 = s.word(W_TRK)
    time.sleep(1.0)
    after = sample(s, "after the intro")
    st = UM.status(s)
    s.check("tracking code word restored", all(c["trk"] != 0 for c in after), "%08x" % trk0)
    if st["ptype"] == 2:                                  # on foot: Tanner's camera (C204), then into a car
        s.check("on foot: no cutscene camera", all(c["mode"] != 5 for c in after), str(sorted({c["mode"] for c in after})))
        k = 0
        gi = [x[1] for x in UM.LOGIC.get(int(_E["MISSION"]), []) if x[0] == "getin"]   # (the logic tier's own car target first)
        if gi:
            UM.wait_state(s, lambda st: UM.target(s, st, gi[0])[6] > 0, 30, "car target %d" % gi[0])
            k = UM.target(s, UM.status(s), gi[0])[6]
        for i in ([] if k else range(8)):
            t = UM.target(s, st, i)
            if t[0] == 2 and t[6] > 0:
                k = t[6]; break
        s.check("a car target exists", k > 0, "car %d" % k)
        if k:
            UM.poke(s, UM.status(s)["base"] + 0xE4, 260)        # (the door aid, with a longer wait than to_door's 5 s)
            UM.poke(s, UM.status(s)["base"] + 0xE0, k)
            s.wait_for(lambda: s.word(UM.status(s)["base"] + 0xE0) == 0, 30, "Tanner at car %d's door" % k)
            time.sleep(0.3)
            s.press("triangle", gap=3.0)
            s.wait_for(lambda: (UM.status(s) or {}).get("ptype") == 1, 15, "in the car")
            time.sleep(1.5)                               # the get-in door camera ends (C204 / D2 ChangePedPlayerToCar)
            inc = sample(s, "in the car")
            s.screenshot("in_car")
            s.check("in the car: follow camera on car 0 (D2 lastCarCameraView 0)",
                    all(c["mode"] == 0 and c["follow"] == 0 for c in inc), str([(c["mode"], c["follow"]) for c in inc[:4]]))
            s.check("in the car: camera near the car", max(c["dist"] for c in inc) < 4000, "max %d" % max(c["dist"] for c in inc))
    else:
        s.screenshot("in_car")
        s.check("in the car: follow camera on car 0", all(c["mode"] in (0, 2) for c in after), str(sorted({c["mode"] for c in after})))
        s.check("camera near the car", max(c["dist"] for c in after) < 4000, "max %d" % max(c["dist"] for c in after))
    for l in all_log(s):
        if ("cutscene" in l and ("starts" in l or "released" in l)) or "on-foot start" in l or "C349" in l:
            s.record("log", detail=l[-170:])


def all_log(s):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1")]
    except OSError:
        return []
