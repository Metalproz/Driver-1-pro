"""C268 #87: a chase mission's start, frame exact: MISSION (default 2) through u2_mission's start (MENU=0), full throttle
(CROSS) from the level start, no steering, for SECS game seconds: per sample the game frame, the player car's speed (car
record +0x40 / +0x48), THRS 0x800933B8, the car's thrust word +0xF0, wheel spin, the chase stream car's distance.
Answers: does our player car accelerate like Driver 2's at a chase start (the band / THRS), how far is the chase car."""
import math, os, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "2"); _E.setdefault("MENU", "0"); _E.setdefault("MODE", "bot")
_sp = importlib.util.spec_from_file_location("u2_mission_spd", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
SECS = float(_E.get("SECS", "8"))
CAR0, FC = 0x8009B0A4, 0x800970D8


def run(s):
    UM.RACE = True
    st = UM.start(s)                                    # (holds CROSS from the level start for chase missions)
    s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << 14)))
    f0 = s.word(FC); rows = []
    t0 = time.time()
    while True:
        f = s.word(FC)
        raw = s.ram(CAR0, 0x110)
        x, _y, z = struct.unpack_from("<3i", raw, 0x18)
        vx, _vy, vz = struct.unpack_from("<3i", raw, 0x40)
        thrust, = struct.unpack_from("<i", raw, 0xF0)
        thrs = s.word(0x800933B8)
        cs = UM.chase_status(s)
        d = -1
        if cs["slot"]:
            o = CAR0 + cs["slot"] * 0x18C
            cx, cz = struct.unpack("<i", s.ram(o + 0x18, 4))[0], struct.unpack("<i", s.ram(o + 0x20, 4))[0]
            d = int(math.hypot(cx - x, cz - z))
        for tag in (45, 60, 72):
            if f - f0 >= tag and not any(r_[0] >= tag for r_ in rows):
                s.screenshot("spd_f%d" % tag); s.record("pos f%d" % tag, detail="%d %d" % (x, z))
        rows.append((f - f0, round(math.hypot(vx, vz) / 4096 * 30), thrust, thrs, d, (UM.status(s) or {}).get("frame", -1)))
        if f - f0 >= SECS * 30 or time.time() - t0 > SECS * 4 + 20:
            break
    s.release()
    s.record("trace", rows=rows[::3])
    for t in (1, 2, 3, 4, 6, 8):
        r = min(rows, key=lambda r_: abs(r_[0] - t * 30))
        s.record("at %d s" % t, detail="frame %d speed %d D1/s thrust %d THRS %d chase car %d D1 away, core frame %d" % r)
    s.check("alive", s.alive())
