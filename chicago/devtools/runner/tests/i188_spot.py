"""#188 (copy of i170_spot, probe-55 env, infra188a / 4467). Was #170 (C476 / C486 / C498 / C499 / C506 / C514, 18.11.): water / terrain spots in a Driver 2 city. Take a Ride CITY
(rio | chicago | havana | vegas, TOD day | night), then for each POSES entry "x,z,heading_deg[,y][,secs]" (D1, ';'-separated):
pose there (held until the world is drawn), screenshot, then throttle for secs (default 0 = still shots only) with 3
screenshots and a log of position / Driver 1 drowning words / game-over word every 0.25 s. Drowning words are reset
between spots (unsink). Checks only record; the verdict per spot is read from the log + shots (sheet170)."""
import os, time, math
from runner import session as _session
ENV = _session.probe_env("d2 cities 55")
SESSION = dict(day="var_m55_chi_day.lev", night="var_m55_chi_night.lev", s4=True, dev_mode=True, env=ENV,
               copy="infra188a", port=4467, build="devtest/infra188/bt55")
if os.environ.get("START"):           # D2 x,z: the level STARTS there (package start; region / area loaded like a level start)
    SESSION["start"] = tuple(int(v) for v in os.environ["START"].split(","))
CITY = os.environ.get("CITY", "rio")
TOD = os.environ.get("TOD", "day")
POSES = [p for p in os.environ.get("POSES", "").split(";") if p.strip()]
CAR = 0x8009B0A4


def sgn(v): return v - (1 << 32) if v >> 31 else v


def run(s):
    s.menu("take_a_ride/%s%s/car=0" % (CITY, "/night" if TOD == "night" else ""))
    s.wait_world(what="start %s" % CITY); time.sleep(2)
    s.check_city(CITY, "level")
    for k, p in enumerate(POSES):
        v = [float(a) for a in p.split(",")]
        x, z, hd = int(v[0]), int(v[1]), math.radians(v[2])
        y = int(v[3]) if len(v) > 3 and v[3] != 0 else None
        secs = v[4] if len(v) > 4 else 0.0
        s.unsink()
        if secs < 0:                      # held view: the car stays at (x, y, z) while the shot is taken (over water / in the air)
            s._write_pose(x, y if y is not None else 2000, z, hd); time.sleep(1.0)
            s.wait_world(what="held %d %d" % (x, z)); time.sleep(1.0)
            s.screenshot("p%d_0" % k); s.record("held%d" % k, detail="%d %s %d hdg %.0f" % (x, y, z, v[2]))
            s._release_pose(); time.sleep(0.5); s.unsink()
            continue
        try:
            s.pose(x, z, hd, y=y, ground=y is None)
        except Exception as e:
            s.record("pose_fail", ok=False, detail="%d: %s" % (k, e)); continue
        time.sleep(float(os.environ.get("SETTLE", "1.0")))
        x1, y1, z1, h1, d1 = s.car(0)
        s.record("spot%d" % k, detail="pos (%d, %d, %d) hdg %.0f drown %d/%d end %d" % (
            x1, y1, z1, math.degrees(h1), sgn(s.word(0x80097004)), sgn(s.word(0x800970DC)), s.word(0x8009709C)))
        s.screenshot("p%d_0" % k)
        if secs > 0:
            m = 0xFFFF & ~(1 << 14)
            t0 = time.time(); n = 0; shots = 0
            while time.time() - t0 < secs:
                s.d.cmd("set_input", buttons="0x%04X" % m)
                x, y_, z, h, _ = s.car(0)
                dc, dr, end = sgn(s.word(0x80097004)), sgn(s.word(0x800970DC)), s.word(0x8009709C)
                s.record("t%d" % k, detail="%.2f pos (%d, %d, %d) drown %d/%d end %d dmg %d" % (
                    time.time() - t0, x, y_, z, dc, dr, end, s.word(CAR + 0x17C) & 0xFFFF))
                n += 1
                if n % max(1, int(secs * 4 / 3)) == 0 and shots < 3:
                    shots += 1; s.screenshot("p%d_d%d" % (k, shots))
                if end:
                    break
                time.sleep(0.25)
            s.release()
            s.screenshot("p%d_end" % k)
            if s.word(0x8009709C):
                s.record("gameover", ok=False, detail="spot %d ended the game" % k)
                break
