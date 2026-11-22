"""C613 / C611 (Infrastructure #198, user probe 56 F27 / F25): a Driver 2 mission lost by a wrecked car shows ONE message (the
mission's 'You wrecked your vehicle.'), not Driver 1's own 'You`ve wrecked your car!' on top. MISSION=n (a car start; default 3
'Train pursuit'); C611=1|0 (CHI_C611). The player's car damage is set to Driver 1's maximum (test aid, a write) -> Driver 1's
wreck + the core's death message -> 3 screenshots of the message, Driver 1's HUD table entry 0x15 / block words, the end."""
import importlib.util, os, time
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "3"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c611", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_C611"] = _E.get("C611", "1")
D2W = _E.get("C613D2", "0") == "1"                   # C613D2 (#198): Driver 2's wreck rule
ENV["CHI_C613D2"] = "1" if D2W else "0"
STUCK = _E.get("STUCK", "0") == "1"                  # the wreck with the doors locked (D2 TannerStuckInCar)
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)


def run(s):
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 60, 60, "core frame 60")
    if UM.status(s)["ptype"] != 1:
        UM.getin_target(s, 0)
    time.sleep(1.0)
    n0 = len(UM.messages(s))
    a = 0x8009B0A4 + 0x17C
    w = s.word(a)
    s.poke32(a, (w & 0xFFFF0000) | (s.word(0x80096E7C) & 0xFFFF))
    if D2W:
        t0 = time.time()
        while time.time() - t0 < 4.0:
            if STUCK:                                 # (test aid: status +0xC8 = 0x5A = TannerStuckInCar true, e.g. the doors locked)
                s.poke32(UM.status(s)["base"] + 0xC8, 0x5A)
            time.sleep(0.03)
        st = UM.status(s); msgs = UM.messages(s)[n0:]
        if not STUCK:
            s.check("C613D2: a wreck without a pursuit / lock does not end the mission (D2 HandleGameOver)", st["state"] == 1 and not any("wreck" in m.lower() for m in msgs),
                    "%s msgs %s" % (st, msgs))
            s.screenshot("d2wreck_car")
            for _ in range(3):
                UM.tap2(s, ["up", "triangle"], 3, gap=2.0)
                if s.wait_for(lambda: UM.status(s)["ptype"] == 2, 6, "out of the wrecked car", fail=False): break
            s.check("C613D2: Tanner gets out of the wrecked car", UM.status(s)["ptype"] == 2 and UM.status(s)["state"] == 1, str(UM.status(s)))
            for n in range(3):
                time.sleep(0.4); s.screenshot("d2wreck_out_%d" % n)
            return
        s.check("C613D2 + doors locked (TannerStuckInCar): the wreck kills -> 'You wrecked your vehicle.'", any("wreck" in m.lower() for m in msgs), "%s msgs %s" % (st, msgs))
        UM.wait_state(s, lambda st: st["state"] in (2, 4), 30, "mission failed")
        s.screenshot("d2wreck_stuck")
        return
    s.wait_for(lambda: any("wreck" in m.lower() for m in UM.messages(s)[n0:]), 15, "the core's wreck message", fail=False)
    shots = []
    for n in range(3):
        time.sleep(0.3); s.screenshot("wreck_msg_%d" % n)
    tab = [s.word(0x8008BD5C + 16 * 0x15), s.word(0x8008BD5C + 16 * 0x15 + 4)]
    d1m = [s.word(0x800C7008), s.word(0x800C7018), s.word(0x800C7028)]
    msgs = UM.messages(s)[n0:]
    s.record("state", detail="D1 table 0x15 %s, D1 block +0x104 / +0x114 / +0x124 %s, core msgs %s" % ([hex(x) for x in tab], [hex(x) for x in d1m], msgs))
    s.check("the core shows Driver 2's wreck message", any("wreck" in m.lower() for m in msgs), str(msgs))
    s.check("Driver 1's own 'You`ve wrecked your car!' %s" % ("off (one message)" if ENV["CHI_C611"] == "1" else "on (C611 off)"),
            (tab == [0, 0]) == (ENV["CHI_C611"] == "1"), str([hex(x) for x in tab]))
    UM.wait_state(s, lambda st: st["state"] in (2, 4), 30, "mission failed")
    s.check("the mission fails (Driver 2: wrecked)", UM.status(s)["state"] in (2, 4), str(UM.status(s)))
