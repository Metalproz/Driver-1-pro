"""C268 #87: a skipped in-game cutscene's standing cars (CHI_U2_CUTCARS=1) - M6 'Chase the intruder'.
Driver 2's intro (CUT6 sub 0) leaves Tanner's own car (model 1) and a model 4 standing beside him (flags 2 = kept after
ReleaseInGameCutscene); the chase starts at once. Test aid CHI_U2_TEST=1: Tanner is set at the model-1 car's door (no
walk), TRIANGLE = C204's real entry rule; then full throttle for 2.5 s: the car drives, D2's chase rubber band (THRS) is on,
the mission still runs."""
import math, os, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "6"); _E.setdefault("MENU", "0")
_sp = importlib.util.spec_from_file_location("u2_mission_cc", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_U2_CUTCARS"] = _E.get("CHI_U2_CUTCARS", "1")
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
CAR0, CARSZ = 0x8009B0A4, 0x18C


def run(s):
    UM.BOT, UM.RACE = True, True                     # start()'s fast path (the chase runs from core frame 1); test aid kept
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 3, 15, "core frame 3")
    st = UM.status(s)
    cars = []
    for i in range(1, 6):                            # (the mission's own targets + the kept cars: a few reads only)
        t = UM.target(s, st, i)
        if t[0] == 2 and t[6] > 0:
            cars.append((i, t[6], t[7], t[3], t[4]))
    s.record("car targets", detail=str(cars))
    mine = [c for c in cars if c[2] == 1]
    s.check("the intro's standing cars exist (Tanner's model 1 car among them)", len(cars) >= 3 and bool(mine), str(cars))
    if not mine:
        return
    k = mine[0][1]
    base = st["base"]                                # to_door without its 3 s wait (the chase runs from core frame 1)
    UM.poke(s, base + 0xE4, 260); UM.poke(s, base + 0xE0, k)
    s.wait_for(lambda: s.word(base + 0xE0) == 0, 5, "Tanner at car %d's door" % k)
    s.press("triangle", gap=0.2)
    s.record("in", detail="core frame %d" % UM.status(s)["frame"])
    UM.wait_state(s, lambda st: st["ptype"] == 1, 15, "Tanner in his car")
    cs = UM.chase_status(s)
    s.check("in the car, the chase stream running", UM.status(s)["ptype"] == 1 and cs["cs"] == 1, "%s %s" % (UM.status(s), cs))
    s.hold("cross")                                  # drive off in it (posing behind the stream car took longer than
    time.sleep(2.5)                                  # Driver 2's 15900 lets a standing Tanner keep: ~6 s)
    vx, _vy, vz = struct.unpack("<3i", s.ram(CAR0 + 0x40, 12))
    v = math.hypot(vx, vz) / 4096 * 30
    s.release()
    st = UM.status(s)
    s.check("in Tanner's car: the chase band is on, the mission runs", st["ptype"] == 1 and st["state"] == 1 and s.word(0x800933B8) > 3691,
            "speed %.0f D1/s, THRS %d, %s, chase %s" % (v, s.word(0x800933B8), st, UM.chase_status(s)))
    s.screenshot("chase")
