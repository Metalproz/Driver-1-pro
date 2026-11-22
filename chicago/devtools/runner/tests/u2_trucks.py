"""C268 #87: Driver 2's M7 multicar trucks (event.c MultiCarEvent: LORRY events T10 at bridge 5's north end, T11 at the
compound's east road) in our Chicago. MISSION 7 through u2_mission's start (MENU=0 path by default here), test aid: into
the mission car T8, then pose beside each truck group and read Driver 1's model table entry of LORRY (D2 id 1196, area
spooled in our levels), the EventCop list 0x800A7ABC / count 0x800971D0 and a screenshot.
CHI_U2_BRIDGES=1 in the env shows the trucks (u2_trucks.c) when the plugin carries them."""
import math, os, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "7")
_E.setdefault("MENU", "0")
_sp = importlib.util.spec_from_file_location("u2_mission_trucks", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
for k in ("CHI_U2_BRIDGES", "CHI_U2_TRUCKS"):
    if _E.get(k):
        ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
MT, LORRY = 0x80115600, 1196
SPOTS = {"T10": ((-270086, 191647), (-270400, 196500), 2048), "T11": ((-266920, 248285), (-262500, 247000), 3072)}


def model_info(s):
    p = s.word(MT + 4 * LORRY)
    if not (0x80010000 <= p < 0x80200000 or 0x00010000 <= p < 0x00200000):
        return "ptr %08x (not a model)" % p
    raw = s.ram(p | 0x80000000, 0x24)
    sph, = struct.unpack_from("<i", raw, 8)
    npn, nv, npoly = struct.unpack_from("<hhh", raw, 0xA)
    coll, = struct.unpack_from("<i", raw, 0x20)
    return "ptr %08x sphere %d npn %d nv %d npoly %d coll %#x" % (p, sph, npn, nv, npoly, coll)


def run(s):
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 5, 15, "core frame 5")
    st = UM.status(s)
    t8 = UM.target(s, st, 8)
    UM.wait_state(s, lambda st: UM.target(s, st, 8)[6] > 0, 20, "T8 created")
    UM.to_door(s, UM.target(s, UM.status(s), 8)[6])
    UM.wait_state(s, lambda st: st["ptype"] == 1, 15, "in the car")
    s.record("lorry at start", detail=model_info(s))
    for name, (tp, cam, hd) in SPOTS.items():
        x, z = UM.d2_to_d1(s, *cam)
        tx, tz = UM.d2_to_d1(s, *tp)
        h = math.atan2(tx - x, tz - z)
        s.pose(x, z, h)
        time.sleep(2.0)
        n = s.word(0x800971D0)
        cops = [struct.unpack("<3iBBH", s.ram(0x800A7ABC + 16 * k, 16)) for k in range(min(n, 8))]
        s.record("lorry %s" % name, detail="%s; eventcops %d %s; car at %s" % (model_info(s), n, cops, s.pos()))
        s.screenshot("trucks_%s" % name)
        if name == "T10":                            # drive into the trucks: Driver 2's wall across bridge 5's north end
            s.hold("cross"); time.sleep(5.0); s.release()
            p1 = s.pos()
            past = (p1[2] - tz) * (z - tz) < 0       # crossed the trucks' line
            s.record("ram T10", detail="car at %s, trucks' line z %d, start z %d, damage %d" % (p1, tz, z, s.word(0x8009B0A4 + 0x17C) & 0xFFFF))
            s.screenshot("trucks_T10_ram")
            if _E.get("CHI_U2_BRIDGES") == "1":
                s.check("the trucks stop the car (EventCop collision)", not past, "car %s line z %d" % (p1, tz))
    s.check("alive", s.alive())
