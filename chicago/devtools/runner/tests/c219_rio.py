"""C219 (Infrastructure #51 07.11.): Take a Ride CITY (default rio) engine voice under throttle + start heading. Records every
0.25 s while the throttle is held (SECS, default 5): player x / z / heading, wheel speed, drowning timer 0x800970DC (100 =
dry), SPU voices 0 (engine) / 1 (idle) volume + pitch, and Driver 1's channel 0 / 1 records (0x800BD498 + 0x84 ch). Checks:
the engine voice is audible while the car is dry and moving, and the car is still dry after SECS (the start does not face the
sea). Package = PROBE / newest probes.json entry env + run_env (session.probe_env). TURN=1: hold right for the first 1.5 s."""
import os, time, struct, math
from runner import session as _session
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=ENV)
CITY = os.environ.get("CITY", "rio")
SECS = float(os.environ.get("SECS", "5"))
CH = 0x800BD498


def _n(x):
    if x is None: return 0
    v = int(x, 0) if isinstance(x, str) else int(x)
    return v - 0x10000 if v >= 0x8000 else v


def voices(s):
    r = s.d.cmd("spu_voices")
    return {v.get("v"): v for v in (r.get("voices", []) if isinstance(r, dict) else [])}


def loud(v):
    if not v or not v.get("active"): return 0
    return min(abs(_n(v.get("env"))), max(abs(_n(v.get("vol_l"))), abs(_n(v.get("vol_r")))))


def sgn(v): return v - (1 << 32) if v >> 31 else v


def run(s):
    s.menu("take_a_ride/%s/car=%d" % (CITY, int(os.environ.get("CAR", "0"))))
    s.wait_world(what="start %s" % CITY); time.sleep(2)
    s.check_city(CITY, "level")
    x0, y0, z0, h0, _ = s.car(0)
    s.record("start", detail="pos (%d, %d, %d) heading %.0f deg, +0xF8 %d" % (x0, y0, z0, math.degrees(h0), sgn(s.word(0x8009B0A4 + 0xF8))))
    s.record("ch0 standing", detail=s.ram(CH, 0x84).hex())
    s.record("ch1 standing", detail=s.ram(CH + 0x84, 0x84).hex())
    s.screenshot("start")
    m = 0xFFFF & ~(1 << 14)
    t0 = time.time(); best = 0; rows = []
    while time.time() - t0 < SECS:
        mm = m
        if os.environ.get("TURN") == "1" and time.time() - t0 < 1.5: mm &= ~(1 << _session.BTN["right"])
        s.d.cmd("set_input", buttons="0x%04X" % mm)
        x, y, z, h, _ = s.car(0); ws = sgn(s.word(0x8009B0A4 + 0x104)); dr = sgn(s.word(0x800970DC))
        vs = voices(s); v0, v1 = vs.get(0, {}), vs.get(1, {})
        c0 = s.ram(CH, 0x84)
        rows.append((round(time.time() - t0, 2), x, z, ws, dr, loud(v0), v0.get("pitch"), loud(v1), v1.get("pitch")))
        s.record("t", detail="%.2f pos (%d, %d) ws %d drown %d | v0 %s p %s | v1 %s p %s | ch0 %s" % (
            rows[-1][0], x, z, ws, dr, loud(v0), v0.get("pitch"), loud(v1), v1.get("pitch"), c0[:0x50].hex()))
        if dr >= 100 and abs(ws) > 20000: best = max(best, loud(v0))
        time.sleep(0.2)
    _p, met = s.audio("%s_throttle" % CITY, secs=1.5, tap=0)
    s.release()
    s.screenshot("after")
    dr = sgn(s.word(0x800970DC))
    s.check("engine voice audible while dry + moving", best > 0, "max loud %d, wav %s" % (best, met))
    s.check("still dry after %.0f s throttle" % SECS, dr >= 100, "drown timer %d, pos %s" % (dr, s.car(0)[:3]))
