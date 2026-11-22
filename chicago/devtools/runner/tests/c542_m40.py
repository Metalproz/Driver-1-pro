"""C542 / C543 (#185, user probe 55, the last mission M40, Rio, Lenny's helicopter): Driver 1's minimap pointer FUN_80055CA0
aims at the copy 0x800BE9B4 / BC that FUN_8006A318 takes from the nearest marker only when the nearest entry changes; the
helicopter target's marker moves. MISSION (40) as c489_arrow (CHI_U2E2_FOLLOW holds the car 3000 south of the helicopter);
after WAIT s, SHOTS screenshots every SHOTDT s, each with: the marker vectors, the pointer copy and its distance to the
nearest marker, the pointer word 0x800975EC, and the live AI cars (record state / model / palette, car model byte) for C543.
Check (C542, when CHI_C542=1 is in the run env): the pointer copy stays within 2000 of the marker in every frame after WAIT."""
import importlib.util, math, os, time
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "40"); _E.setdefault("MENU", "1")
_T = Path(__file__).resolve().parent
_sp = importlib.util.spec_from_file_location("u2_mission_c542", _T / "u2_mission.py")
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
if _E["MISSION"] == "40":
    ENV.update({"CHI_U2E2_FOLLOW": "1", "CHI_U2_EVENTS2": "1"})
for k, v in _E.items():
    if k.startswith(("CHI_", "PSX_")):
        ENV[k] = v
SESSION = dict(day=_E.get("U2_DAY", "var_m55_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m55_chi_night.lev"), s4=True, env=ENV)
TAB = 0x800C7034
RECS, CARS = 0x800C4D10, 0x8009B0A4     # (records: see c204 / u2 code: 22 x 0x?? - read via the session helpers below)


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
        if v >> 24 in (0x80, 0x9F):
            out.append((e, fl, sg(s.word(v)), sg(s.word(v + 8))))
    return out


def run(s):
    UM.start(s)
    time.sleep(float(_E.get("WAIT", "8")))
    worst = 0
    for k in range(int(_E.get("SHOTS", "6"))):
        s.screenshot("m40_%02d" % k)
        x, y, z, h, _ = s.car(0)
        mk = markers(s)
        px, pz = sg(s.word(0x800BE9B4)), sg(s.word(0x800BE9BC))
        d = min((math.hypot(px - mx, pz - mz) for _e, _f, mx, mz in mk), default=-1)
        worst = max(worst, d)
        cars = []
        for i in range(1, 22):
            c = CARS + 0x18C * i
            m = s.ram(c, 4)
            if m[0]:
                cars.append("%d:%02x/%d" % (i, m[0], m[2]))
        s.record("m40_%02d" % k, detail="player (%d, %d) | markers %s | pointer (%d, %d) d %d word %d set %d | cars %s" % (
            x, z, mk, px, pz, d, s.word(0x800975EC), s.word(0x800975DC), " ".join(cars)))
        time.sleep(float(_E.get("SHOTDT", "1.5")))
    if _E.get("CHI_C542") == "1":
        s.check("C542: minimap pointer copy follows the moving target (worst %d)" % worst, 0 <= worst < 2000)
    s.check("alive", s.alive())
