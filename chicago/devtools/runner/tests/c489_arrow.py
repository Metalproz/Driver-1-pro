"""C489 (Infrastructure #172, 19.11.): the red mission arrow's ground triangle in Driver 2 missions. MISSION=40 (default: Rio, Lenny's
helicopter, CHI_U2E2_FOLLOW holds the car 3000 south of it = #175's i175 MODE=m40 setup) or another mission number; SHOTS frames
every SHOTDT s after WAIT s, each with Driver 1's marker table 0x800C7034 (6 x 0x2C: +0xC flags, +0x10 -> vector (x, y, z),
+0x20 / 24 / 28 offsets) and the player's position recorded."""
import importlib.util, os, time
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "40"); _E.setdefault("MENU", "1")
_T = Path(__file__).resolve().parent
_sp = importlib.util.spec_from_file_location("u2_mission_c489", _T / "u2_mission.py")
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
if _E["MISSION"] == "40":
    ENV.update({"CHI_U2E2_FOLLOW": "1", "CHI_U2_EVENTS2": "1"})
for k, v in _E.items():
    if k.startswith(("CHI_", "PSX_")):
        ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m53b_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m53b_chi_night.lev"), s4=True, env=ENV)
TAB = 0x800C7034


def sg(v):
    return v - (1 << 32) if v >> 31 else v


def markers(s):
    out = []
    for e in range(6):
        a = TAB + 0x2C * e
        fl = s.word(a + 0xC)
        if not fl:
            continue
        v = s.word(a + 0x10)
        vec = (sg(s.word(v)), sg(s.word(v + 4)), sg(s.word(v + 8))) if v >> 24 == 0x80 else None
        out.append("e%d fl %x vec %s off %d/%d/%d" % (e, fl, vec, sg(s.word(a + 0x20)), sg(s.word(a + 0x24)), sg(s.word(a + 0x28))))
    return out


def run(s):
    UM.start(s)
    time.sleep(float(_E.get("WAIT", "8")))
    for k in range(int(_E.get("SHOTS", "6"))):
        s.screenshot("arrow_%02d" % k)
        x, y, z, h, _ = s.car(0)
        s.record("arrow_%02d" % k, detail="player (%d, %d, %d) | %s" % (x, y, z, " ; ".join(markers(s))))
        time.sleep(float(_E.get("SHOTDT", "1.5")))
