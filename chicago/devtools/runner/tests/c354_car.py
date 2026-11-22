"""C354 (Infrastructure #115): the player's start car of a D2 mission = Driver 2's MS_MISSION playerCarModel + playerCarColour
(mission.c LoadMission -> PlayerStartInfo[0], players.c InitPlayer: the resident model with its civilian palette). MISSION=n
(default 2), CHI_C354=1 (the switch; 0 = the old C157 pack / base paint), probe-49 env with the intro played (CHI_U2_CUTPLAY 1).
Checks: (1) the plugin's 'C354 start car' line names the mission's model / palette (or says the pack stays: base palette /
no civilian slot); (2) after the intro, car 0's model byte = the expected resident; (3) getting out (TRIANGLE) leaves a
parked car with that model + palette byte (Driver 2: the player's car stays as an empty civilian car). Screenshots: the car
after the intro (start), the left car (left)."""
import os, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "2"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c354", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_U2_CUTPLAY"] = _E.get("CHI_U2_CUTPLAY", "1")
for k in list(_E):
    if k.startswith("CHI_U2_") or k.startswith("CHI_C35") or k.startswith("CHI_C37"):
        ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)
CAR0, CARSZ, REC = 0x8009B0A4, 0x18C, 0x80098950


def run(s):
    UM.menu_mission(s, UM.MISSION, confirm=False)
    for _ in range(3):
        s.fe_press("cross", gap=0.2)
        if s.wait_for(lambda: s.word(0x801CDE5C) != 2 or s.in_level(), 8, "mission row confirmed", poll=0.05, fail=False):
            break
    t0 = time.time()
    st = None
    while time.time() - t0 < 120:                       # the intro over (status +0xA8 state 0) and the core running
        try:
            st = UM.status(s)
        except Exception:
            st = None
        if st and st["mission"] == UM.MISSION and st["frame"] >= 2 and (s.word(st["base"] + 0xA8) & 0xFF) == 0:
            break
        time.sleep(0.05)
    lines = [l for l in UM.u2_log(s) if "C354 start car" in l]
    s.record("C354 line", detail=lines[-1][-200:] if lines else "none")
    want = None
    if lines and "car 0 set" in lines[-1]:
        want = int(lines[-1].split("-> resident ")[1].split()[0])
        pal = int(lines[-1].split("palette byte ")[1].split(":")[0])
    expect_set = _E.get("EXPECT", "set")
    s.check("C354 start car %s" % expect_set, (want is not None) == (expect_set == "set"), lines[-1][-200:] if lines else "no line")
    m0 = s.ram(CAR0 + 2, 1)[0]
    s.screenshot("start")
    if want is not None:
        s.check("car 0 = resident model %d after the intro" % want, m0 == want, "car 0 model byte %d" % m0)
    else:
        s.record("car 0 model byte", detail=str(m0))
    if _E.get("GETOUT", "1") == "1" and st and st["ptype"] == 1:
        s.hold("square"); time.sleep(2.0); s.release()   # at rest first (the intro hands the car over moving)
        for _ in range(3):
            UM.tap2(s, ("up", "triangle"), 4)
            if s.wait_for(lambda: UM.status(s)["ptype"] == 2, 4, "on foot", fail=False):
                break
        time.sleep(1.5)
        recs = s.ram(REC, 0x50 * 22)
        px, pz = struct.unpack("<i", s.ram(CAR0 + 0x18, 4))[0], struct.unpack("<i", s.ram(CAR0 + 0x20, 4))[0]
        best = None
        for k in range(1, 23):
            if recs[0x50 * (k - 1) + 1] == 0:
                continue
            x, z = struct.unpack("<i", s.ram(CAR0 + CARSZ * k + 0x18, 4))[0], struct.unpack("<i", s.ram(CAR0 + CARSZ * k + 0x20, 4))[0]
            d = abs(x - px) + abs(z - pz)
            if best is None or d < best[0]:
                best = (d, k, recs[0x50 * (k - 1) + 0x10], recs[0x50 * (k - 1) + 0x11])
        s.screenshot("left")
        s.record("nearest car after getting out", detail=str(best))
        if want is not None:
            s.check("the left car keeps model %d / palette %d" % (want, pal), best is not None and best[0] < 1500 and best[2] == want and best[3] == pal,
                    str(best))
