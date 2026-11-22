"""C236 (Infrastructure #60 07.11.): Driver 2's water in the Driver 2 cities (CHI_C236=1). Take a Ride CITY (default rio:
the start reaches Driver 2's shallow sea strip after ~1.7 s at full throttle, C219), throttle held for SECS (default 8);
every 0.2 s: player x / y / z, wheel speed (+0x104), total damage (+0x17C, max 0x80096E7C), Driver 1's drowning timer
0x800970DC (100 = dry), the engine voice (SPU voice 0). EXPECT=d2 (default): Driver 2's rule = no Driver 1 drowning (timer
stays 100), the car slows in the water (drag -75 x v per wheel), takes MaxPlayerDamage / 80 per frame with 4 wheels in and
ends wrecked (damage = max), the engine voice keeps playing in the water. EXPECT=d1: Driver 1's drowning (timer < 100).
EXPECT=deep: a deep-water end (Driver 2's gDieWithFade 16 frames after the fall -> Driver 1's game over 0x8009709C = 1).
POSE=x,z[,heading] (D1, optional): teleport there first (e.g. Chicago's river edge)."""
import os, time, math
from runner import session as _session
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=ENV)
CITY = os.environ.get("CITY", "rio")
SECS = float(os.environ.get("SECS", "8"))
EXPECT = os.environ.get("EXPECT", "d2")
CAR = 0x8009B0A4


def _n(x):
    if x is None: return 0
    v = int(x, 0) if isinstance(x, str) else int(x)
    return v - 0x10000 if v >= 0x8000 else v


def sgn(v): return v - (1 << 32) if v >> 31 else v


def loud0(s):
    r = s.d.cmd("spu_voices")
    for v in (r.get("voices", []) if isinstance(r, dict) else []):
        if v.get("v") == 0:
            if not v.get("active"): return 0
            return min(abs(_n(v.get("env"))), max(abs(_n(v.get("vol_l"))), abs(_n(v.get("vol_r")))))
    return 0


def run(s):
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(2)
    s.check_city(CITY, "level")
    if os.environ.get("POSE"):
        p = [float(v) for v in os.environ["POSE"].split(",")]  # x, z (D1), heading (radians, east = pi/2)
        s.pose(int(p[0]), int(p[1]), p[2] if len(p) > 2 else 0.0, y=int(p[3]) if len(p) > 3 else None, ground=len(p) <= 3)
        time.sleep(1)
    mx = s.word(0x80096E7C)
    x0, y0, z0, h0, _ = s.car(0)
    s.record("start", detail="pos (%d, %d, %d) heading %.0f deg, max damage %d" % (x0, y0, z0, math.degrees(h0), mx))
    s.screenshot("start")
    m = 0xFFFF & ~(1 << 14)
    t0 = time.time(); rows = []
    while time.time() - t0 < SECS:
        s.d.cmd("set_input", buttons="0x%04X" % m)
        x, y, z, h, _ = s.car(0)
        ws = sgn(s.word(CAR + 0x104)); dr = sgn(s.word(0x800970DC)); dmg = s.word(CAR + 0x17C) & 0xFFFF
        lv = loud0(s); end = s.word(0x8009709C)
        rows.append(dict(t=round(time.time() - t0, 2), x=x, y=y, z=z, ws=ws, dr=dr, dmg=dmg, v0=lv, end=end))
        s.record("t", detail="%.2f pos (%d, %d, %d) ws %d drown %d dmg %d v0 %d end %d" % (rows[-1]["t"], x, y, z, ws, dr, dmg, lv, end))
        if len(rows) in (8, 16, 24): s.screenshot("t%d" % len(rows))
        time.sleep(0.2)
    s.release()
    s.screenshot("after")
    drown = [r for r in rows if r["dr"] < 100]
    wet = [r for r in rows if r["dmg"] > rows[0]["dmg"] + 200]
    if EXPECT == "d1":
        s.check("Driver 1 drowning (timer < 100)", bool(drown), "first %s" % (drown[0] if drown else None))
        return
    if EXPECT == "sink":
        # C253 (#65): deep water = the car lands ON the water (Driver 1's sea ground, not D2's sea plane 2703 below) and
        # Driver 1's own drowning runs (countdown, 100-frame sequence: timer 0x800970DC falls below 100), then the end
        ends = [r for r in rows if r["end"] == 1]
        if not ends:                                       # keep watching (the sequence takes ~4 s after the landing)
            for k in range(40):
                x, y, z, h, _ = s.car(0)
                r = dict(t=round(time.time() - t0, 2), x=x, y=y, z=z, ws=0, dr=sgn(s.word(0x800970DC)), dmg=s.word(CAR + 0x17C) & 0xFFFF, v0=0,
                         end=s.word(0x8009709C))
                rows.append(r); s.record("t", detail="%.2f pos (%d, %d, %d) drown %d dmg %d end %d" % (r["t"], x, y, z, r["dr"], r["dmg"], r["end"]))
                if r["end"]: break
                time.sleep(0.25)
            ends = [r for r in rows if r["end"] == 1]
        wet = [r for r in rows if r["dr"] < 100]
        low = min(r["y"] for r in rows)
        s.check("deep water: the car lands on the water (lowest y >= sea - 300) and Driver 1's drowning runs (timer < 100) to the end",
                bool(ends) and bool(wet) and low > -1084 - 300 and ends[0]["dmg"] < mx,
                "lowest y %d, first drowning %s, end %s" % (low, wet[0] if wet else None, ends[0] if ends else None))
        s.screenshot("end")
        return
    if EXPECT == "deep":
        ends = [r for r in rows if r["end"] == 1]
        s.check("deep water: Driver 2's death fade -> game over (0x8009709C = 1) after the fall, not wrecked",
                bool(ends) and ends[0]["y"] < -1288 and ends[0]["dmg"] < mx and not drown,
                "first end %s, Driver 1 drowning %s" % (ends[0] if ends else None, drown[0] if drown else None))
        return
    s.check("no Driver 1 drowning", not drown, "first %s" % (drown[0] if drown else None))
    s.check("water damage up to wrecked", rows[-1]["dmg"] >= mx, "damage %d / %d, first wet %s" % (rows[-1]["dmg"], mx, wet[0] if wet else None))
    if wet:
        i = rows.index(wet[0])
        # (#65: the wheel speed spikes when the wheels spin free in the water - judge the body's ground speed instead)
        def spd(a, b):
            ra, rb = rows[max(0, min(a, len(rows) - 1))], rows[max(0, min(b, len(rows) - 1))]
            dt_ = max(0.05, rb["t"] - ra["t"])
            return math.hypot(rb["x"] - ra["x"], rb["z"] - ra["z"]) / dt_
        before, after = spd(i - 2, i), spd(i + 3, i + 5)
        s.check("car slows in the water", after < before, "ground speed %d -> %d units/s" % (before, after))
        s.check("engine voice keeps playing in the water", any(r["v0"] > 0 for r in rows[i:]),
                "max v0 in water %d" % max(r["v0"] for r in rows[i:]))
