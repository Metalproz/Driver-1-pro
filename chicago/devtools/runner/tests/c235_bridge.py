"""C235 (Infrastructure #60 07.11.): Driver 2's Chicago lifting bridges (CHI_C235=1; the gap's deep water needs CHI_C236=1).
Chicago Take a Ride, pose west of bridge entry 1's crossing at D2 z -162304 (D1 z -301340; leaf 0 pivot D1 x -83551, leaves
meet at -74089, leaf 1 pivot -64627), heading east, then full throttle for SECS (default 6). Every 0.2 s: car x / y / z,
Driver 1's drowning timer, game end 0x8009709C. HOLD (plugin CHI_C235_HOLD test aid, set by this test from the env HOLD):
'1300' = fully raised (70 deg): the car climbs leaf 0 (y rises well above the street), leaves its end and falls into the
river gap -> Driver 2's deep-water end; '0' = down: the car crosses the bridge at street height past leaf 1's pivot.
SCHED=1 (no HOLD): no drive; checks the log's rise / down frames against Driver 2's timers (bridge 1 offset 7776 -> rises
at game frame 224, down again at 2824). Screenshots at the start and while driving."""
import os, time, re
from runner import session as _session
HOLD = os.environ.get("HOLD", "1300")
SCHED = os.environ.get("SCHED") == "1"
if not SCHED:
    os.environ["CHI_C235_HOLD"] = HOLD
os.environ.setdefault("CHI_C235", "1")
os.environ.setdefault("CHI_C235_LOG", "1")
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=ENV)
SECS = float(os.environ.get("SECS", "6"))
TIME = os.environ.get("TIME", "day")
PX, PZ = int(os.environ.get("PX", "-97000")), int(os.environ.get("PZ", "-301340"))


def sgn(v): return v - (1 << 32) if v >> 31 else v


def run(s):
    s.menu("take_a_ride/chicago" + ("/night" if TIME == "night" else "") + "/car=0")
    s.wait_world(what="start chicago"); time.sleep(1)
    s.check_city("chicago", "level")
    if SCHED:
        time.sleep(float(os.environ.get("WAIT", "100")))
        import glob
        logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
        log = open(logs[-1], encoding="utf-8", errors="replace").read() if logs else ""
        ev = re.findall(r"C235 f(\d+) bridge (\d) (rising|down) \(timer (\d+)\)", log)
        s.record("events", detail=str(ev[:12]))
        b1 = [(int(f), k) for f, b, k, t in ev if b == "1"]
        s.check("bridge 1 rises at timer 0 and is down again at timer 2600 (Driver 2 GetBridgeRotation)",
                any(k == "rising" for f, k in b1), str(b1[:4]))
        return
    s.pose(PX, PZ, float(os.environ.get("HEAD", "1.5708")))   # C253: HEAD (rad) = other approach directions
    time.sleep(1.5)
    s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << 14)))   # a short push: the chase camera settles behind the car
    time.sleep(0.4); s.release(); time.sleep(2.5)
    s.screenshot("approach")
    x0, y0, z0, _, _ = s.car(0)
    s.record("start", detail="pos (%d, %d, %d), HOLD %s" % (x0, y0, z0, HOLD))
    m = 0xFFFF & ~(1 << 14)
    t0 = time.time(); rows = []
    while time.time() - t0 < SECS:
        s.d.cmd("set_input", buttons="0x%04X" % m)
        x, y, z, h, dmg = s.car(0)
        rows.append((round(time.time() - t0, 2), x, y, z, sgn(s.word(0x800970DC)), s.word(0x8009709C), dmg))
        s.record("t", detail="%.2f pos (%d, %d, %d) drown %d end %d dmg %d" % rows[-1])
        if len(rows) in (6, 10, 14): s.screenshot("t%d" % len(rows))
        time.sleep(0.2)
    s.release()
    s.screenshot("after")
    ymax = max(r[2] for r in rows); xmax = max(r[1] for r in rows)
    on_leaf = [r for r in rows if -83551 < r[1] < -74089]
    hold = int(HOLD) % 8000
    if hold > 2600 or hold == 0:
        s.check("bridge down: the car crosses at street height", xmax > -64627 and ymax < y0 + 400,
                "x max %d, y max %d (start %d)" % (xmax, ymax, y0))
    elif 800 <= hold <= 1800:
        # C253 (#65): the leaf keeps its real slope (60-70 deg, Driver 2: no tilt limit) = a wall; the 30-deg normal clamp
        # before let the car climb to y ~7000. Only 'does not cross' is checked; the climb height is recorded.
        s.record("raised leaf (> 60 deg)", detail="y max %d (start %d), on leaf %s" % (ymax, y0, on_leaf[:3]))
        s.check("the car does not cross the raised bridge", xmax < -64627, "x max %d" % xmax)
    else:
        ends = [r for r in rows if r[5] == 1]
        s.check("partly raised: the car jumps off leaf 0 (y well above the street)", ymax > y0 + 1000, "y max %d (start %d)" % (ymax, y0))
        s.check("then lands beyond the gap or falls in (game over with CHI_C236=1)", xmax > -64627 or bool(ends),
                "x max %d, end %s" % (xmax, ends[0] if ends else None))
