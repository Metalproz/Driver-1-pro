"""C268 #87 round 5: M33 (Caine's Cash) - the limo = mission.c MRCreateCar car target type 2 -> civ_ai.c PingInCivCar(666): a
DRIVING civilian on lane 1 near the player (C129 core), which pulls over when the player in his police car sounds the siren
within 4000 (CreateNewNode: makeLimoPullOver -> CIV_AI_CTRL_STOP_AT_NODE). Steps: the limo pings in and drives; the siren
starts off (D2), the player's car posed beside it (test aid): the limo drives on; R1 (the horn = the siren toggle, word
0x80097080) -> the limo pulls over and stops; Tanner gets out and in (test aid CHI_U2_TEST: Tanner at its door) -> target 0 done (Steal)."""
import math, os, re, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "33"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_li", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
CAR0, COPMODE, SIREN = 0x8009B0A4, 0x80096840, 0x80097080


def carpos(s, k):
    return struct.unpack("<3i", s.ram(CAR0 + 0x18C * k + 0x18, 12))


def run(s):
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 5, 15, "core frame 5")
    stop_and_take(s)
    st = UM.status(s)
    s.check("M33: the limo stopped by the siren and taken", st["state"] == 1, str(st))
    s.screenshot("in_the_limo")


def stop_and_take(s, check_off=True):
    """the limo pings in and drives, the siren stops it, Tanner takes it (also used by u2_midcut MISSION=33)"""
    s.wait_for(lambda: any("limo pinged in" in l for l in UM.u2_log(s)), 30, "the limo pings in")
    line = next(l for l in UM.u2_log(s) if "limo pinged in" in l)
    s.record("ping-in", detail=line)
    k = int(re.search(r"car (\d+)", line.split("PingInCivCar(666)):")[1]).group(1))
    s.record("cop mode", detail="0x80096840 = %d, siren word %d" % (s.word(COPMODE), s.word(SIREN)))
    p0 = carpos(s, k); time.sleep(1.5); p1 = carpos(s, k)
    moved = math.hypot(p1[0] - p0[0], p1[2] - p0[2])
    s.check("the limo drives (a driving civilian, not parked)", moved > 200, "car %d moved %.0f in 1.5 s" % (k, moved))
    UM.poke(s, 0x8009681C, 1)                        # INVINCIBILITY (test aid: contacts)
    s.check("D2: the player-cop siren starts off (main.c / players.c horn.on = 0)", s.word(SIREN) == 0,
            "siren word %d (Driver 1 keys it on at the level start)" % s.word(SIREN))

    def beside():                                    # the player's car beside the limo (D1 units; Driver 2's check: |dx| <
        q = carpos(s, k); hd = s.word(CAR0 + 0x18C * k + 0xF8) & 4095   # 4000 D2 with dz taken from y - its own quirk)
        a = hd * 2 * math.pi / 4096
        s.pose(q[0] - 1800 * math.sin(a) + 900 * math.cos(a), q[2] - 1800 * math.cos(a) - 900 * math.sin(a), a, settle=0.5)
    if check_off:                                    # (u2_midcut M33 skips it: the mission's 120 s run on in a fast copy)
        beside(); time.sleep(3.0)
        po = [l for l in UM.u2_log(s) if "limo pull-over 1" in l]
        s.check("siren off: the limo drives on beside the player", not po and s.word(SIREN) == 0, "%s siren %d" % (po[:1], s.word(SIREN)))
    beside()
    s.press("r1"); time.sleep(0.5)                   # the horn button toggles the siren (handling.c ProcessCarPad: ^= 8)
    s.record("siren", detail="cop mode %d siren %d" % (s.word(COPMODE), s.word(SIREN)))
    s.wait_for(lambda: any("limo pull-over 1" in l for l in UM.u2_log(s)), 20, "the limo pulls over")
    def stopped():
        a_ = carpos(s, k); time.sleep(0.4); b_ = carpos(s, k)
        return math.hypot(b_[0] - a_[0], b_[2] - a_[2]) < 20
    s.wait_for(stopped, 30, "the limo stands")
    s.record("limo stopped", detail="at %s" % (carpos(s, k),))
    UM.tap2(s, ("up", "triangle"), 4)
    UM.wait_state(s, lambda st: st["ptype"] == 2, 10, "Tanner on foot")
    UM.to_door(s, k)
    UM.wait_state(s, lambda st: st["ptype"] == 1, 15, "Tanner in a car")
    s.wait_for(lambda: any("target done 0" in l for l in UM.u2_log(s)), 10, "target 0 (steal the limo) done")
    return k
