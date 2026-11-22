"""C268 #87 round 4: a mid-mission cutscene that leaves the player elsewhere (CHI_U2_CUTSTART, default ON). MISSION=21
(default) / 25 / 33: into the mission's car T0 (test aid CHI_U2_TEST: Tanner at the door), M25's action point T3 posed onto,
then posed just outside the cutscene's point target and driven in with 4-frame throttle taps -> the script's PlayCutscene(1):
Driver 2 sets the player's car down where the & 4 stream ends (cutscene.c ReleaseInGameCutscene; PingOutAllCivCarsAndCopCars
first) -> the car must be there at the move and still within 600 two seconds later. M33: blocked - our core sets the limo
(car target type 2 = Driver 2's PingInCivCar(666), a driving civilian) down on the player's car."""
import math, os, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "21"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_mc", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
if "CHI_U2_CUTSTART" in _E:                          # default ON inside CHI_U2 since #87 round 4
    ENV["CHI_U2_CUTSTART"] = _E["CHI_U2_CUTSTART"]
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
CAR0 = 0x8009B0A4
# mission: (car target to take, point targets: M25's T3 = the action point (1 s), then the one that starts the cutscene)
SPOT = {21: (0, [1]), 25: (0, [3, 7]), 33: (0, [3])}


def run(s):
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 5, 15, "core frame 5")
    car_t, pt = SPOT[UM.MISSION]
    UM.wait_state(s, lambda st: UM.target(s, st, car_t)[6] > 0, 20, "T%d created" % car_t)
    k = UM.target(s, UM.status(s), car_t)[6]
    time.sleep(2.0)
    if UM.MISSION == 33:                             # the limo: pinged in, stopped by the siren, taken (runner u2_limo)
        _lp = importlib.util.spec_from_file_location("u2_limo_mc", Path(__file__).with_name("u2_limo.py"))
        LM = importlib.util.module_from_spec(_lp); _lp.loader.exec_module(LM)
        LM.stop_and_take(s, check_off=False)
    elif UM.status(s)["ptype"] == 1 and not any("target done %d" % car_t in l for l in UM.u2_log(s)):
        UM.tap2(s, ("up", "triangle"), 4)            # in Driver 1's own car, not the target car: out first
        UM.wait_state(s, lambda st: st["ptype"] == 2, 10, "on foot")
    if UM.status(s)["ptype"] == 2:
        UM.to_door(s, k)
        UM.wait_state(s, lambda st: st["ptype"] == 1, 15, "in the car")
    time.sleep(1.0); s.record("in", detail=str(UM.status(s)))
    for pt in pt[:-1]:
        t = UM.target(s, UM.status(s), pt)
        s.pose(*UM.d2_to_d1(s, t[3], t[4]), 0)
        s.wait_for(lambda: any("target done %d" % pt in l for l in UM.u2_log(s)), 15, "T%d done" % pt)
    pt = SPOT[UM.MISSION][1][-1]
    t = UM.target(s, UM.status(s), pt)
    x, z = UM.d2_to_d1(s, t[3], t[4])
    # the pose tool holds the car while the world loads (and re-poses it): the cutscene's move would be overwritten. Posed
    # just outside the trigger radius, facing the point, then driven in (pad)
    st0 = UM.status(s)                               # from where the player comes (his car, D2), r + 300 out
    dx, dz, dl = 1.0, 0.0, 1.0                       # along D2 x only: the in-between writes stay outside the radius
    xo, zo = UM.d2_to_d1(s, t[3] + int(dx / dl * (t[5] + 300)), t[4] + int(dz / dl * (t[5] + 300)))
    UM.poke(s, 0x8009681C, 1)                        # INVINCIBILITY (a wall on the way must not wreck the car)
    h = math.atan2(x - xo, z - zo)
    s.pose(xo, zo, h)
    n0 = len(UM.u2_log(s))
    seen = lambda s_: any("player car set where the cutscene leaves it" in l for l in UM.u2_log(s_)[n0:])
    # one hop of the car's position inside the radius (no hold: the pose tool would keep the car at its spot; byte writes
    # would race the cutscene's move); the ground there is the pose spot's (500 short)
    xi, zi = UM.d2_to_d1(s, t[3] + int(dx / dl * (t[5] - 200)), t[4] + int(dz / dl * (t[5] - 200)))
    base = UM.status(s)["base"]                      # test aid (CHI_U2_TEST): the plugin hops the car at a frame's entry
    UM.poke(s, base + 0xB0, xi); UM.poke(s, base + 0xB4, zi); UM.poke(s, base + 0xB8, 1)
    s.wait_for(lambda: seen(s), 20, "the cutscene's move")
    st1 = UM.status(s)                               # right after (the pad was held up to one 0.25 s tick past the move)
    s.record("at the move", detail=str(st1))
    p0 = struct.unpack("<3i", s.ram(CAR0 + 0x18, 12))
    near = []
    for k in range(1, 24):                           # the cars around the spot (D1 units, state of the traffic record)
        q = struct.unpack("<3i", s.ram(CAR0 + 0x18C * k + 0x18, 12))
        d = math.hypot(q[0] - p0[0], q[2] - p0[2])
        if d < 3000:
            tg = [i for i in range(16) if UM.target(s, UM.status(s), i)[0] == 2 and UM.target(s, UM.status(s), i)[6] == k]
            near.append((k, int(d), s.ram(0x80098950 + 0x50 * (k - 1) + 1, 1)[0], s.word(CAR0 + 0x18C * k + 0xF8) & 4095, "T%s" % tg))
    s.record("near", detail="car0 %s heading %d: %s" % (p0, s.word(CAR0 + 0xF8) & 4095, near))
    for _ in range(8):                               # the car after the move: position, velocity words, drive word
        w = struct.unpack("<24i", s.ram(CAR0 + 0x18, 96))
        s.record("car", detail="frame %s pos %s vel %s ang %s f0 %08x" % (s.d.frame(), w[0:3], w[10:13], w[13:16], s.word(CAR0 + 0xF0) & 0xFFFFFFFF))
        time.sleep(0.25)
    s.wait_for(lambda: any("player car set where the cutscene leaves it" in l for l in UM.u2_log(s)[n0:]), 30, "the cutscene's player move")
    lines = [l for l in UM.u2_log(s)[n0:] if "cutscene" in l]
    time.sleep(2.0)
    st = UM.status(s)
    s.record("after", detail="%s | %s" % (st, lines[-3:]))
    import re
    m = re.search(r"D2 \((-?\d+), (-?\d+)\)", next((l for l in lines if "player car set" in l), ""))
    ok = bool(m) and math.hypot(st1["px"] - int(m.group(1)), st1["pz"] - int(m.group(2))) < 600 \
        and math.hypot(st["px"] - st1["px"], st["pz"] - st1["pz"]) < 600
    s.check("the player's car stands where the cutscene leaves it", ok and st["state"] == 1, "at the move %s, 2 s later %s, want %s" % ((st1["px"], st1["pz"]), (st["px"], st["pz"]), m.groups() if m else None))
    s.screenshot("after_cutscene")
