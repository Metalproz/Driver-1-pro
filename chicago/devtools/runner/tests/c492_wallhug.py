"""C492 (Infrastructure #171 18.11., user probe 54 snaps 171346 / 171731 / 171733: "sliding along a wall stops the car dead at
the small gaps between connected wall segments along bends"): hug a bending wall at speed and watch whether the car slides past
the joint or stops.
POSEFILE = JSON list from devtest/infra171/mkposes.py: tag, x / z (D2 start), h (D2 level, up-positive), t (unit dir along the
first wall toward the joint), n (unit, the side the car is on = the side the wall turns to), t2 (unit dir along the next wall),
jp (D2 joint point). CITY (chicago), SPEEDS ("10000,6000": start speed kick, D1 units / s), SECS (3.5), AIM (deg the car aims
into the wall while it hugs it, 8), REPS (1), LOGC421=1 counts C421 push lines per run (CHI_C421_LOG=1), LOGC492=1 counts
C492 lines (CHI_C492_LOG).
Per run: samples (frame, x, y, z); s = progress along the wall line (D1, 0 = joint); v_pre = median speed for s in
[-2000, -500]; v_min = least speed for s in [-400, 1500] (the joint zone); 'stop' = v_min < STOPF (0.35) x v_pre or the car
never gets 1500 past the joint. Writes c492.json; fails when any valid run stops."""
import json, math, os, sys, time
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 54")
sys.path.insert(0, str(dt.CHI))
import cityprofile                              # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
CITY = os.environ.get("CITY", "chicago").lower()
POSES = json.load(open(os.environ["POSEFILE"]))
if os.environ.get("ONLY"):
    keep = set(os.environ["ONLY"].split(","))
    POSES = [p for p in POSES if p["tag"] in keep]
SPEEDS = [float(v) for v in os.environ.get("SPEEDS", "10000,6000").split(",")]
SECS = float(os.environ.get("SECS", "3.5"))
AIM = math.radians(float(os.environ.get("AIM", "8")))
ANGIN = math.radians(float(os.environ.get("ANGIN", "6")))   # start heading: this far into the wall (contact before the joint)
STEER = os.environ.get("STEER", "0") == "1"                  # 1 = aim AIM deg into the wall while hugging (poll-latency control)
STOPF = float(os.environ.get("STOPF", "0.35"))
REPS = int(os.environ.get("REPS", "1"))
SERIES = os.environ.get("SERIES") == "1"   # proof frames at s = -1200 / 0 / 900 / 1800 (D1) around the joint
SERIES_END = False
_c = cityprofile.PROFILES[KEY[CITY]].centre_d2
OX, OZ = -round(_c[0] * 1.32), -round(_c[1] * 1.32)


def to_d1(x2, z2):
    return round(x2 * 1.32 + OX), round(z2 * 1.32 + OZ)


if os.environ.get("LOGC421") == "1":
    os.environ["CHI_C421_LOG"] = "1"
if os.environ.get("LOGC492"):
    os.environ["CHI_C492_LOG"] = os.environ["LOGC492"]
if CITY != "chicago":
    os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,0" % (POSES[0]["x"], POSES[0]["z"])
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START") or k.startswith("CHI_C421") or k.startswith("CHI_C492")})
SESSION = dict(day=os.environ.get("DAY", "var_m53b_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m53b_chi_night.lev"),
               s4=True, dev_mode=True, env=ENV, start=(POSES[0]["x"], POSES[0]["z"]) if CITY == "chicago" else None)
CAR = 0x8009B0A4


def logfile(s):
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return logs[-1] if logs else str(s.copy_dir / "run.log")   # dev mode sends stdout to dev/logs


def logpos(s):
    try:
        return os.path.getsize(logfile(s))
    except Exception:
        return 0


def loglines(s, p0, key):
    try:
        with open(logfile(s), "rb") as f:
            f.seek(p0)
            return [l for l in f.read().decode("utf-8", "replace").splitlines() if key in l]
    except Exception:
        return []


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what="start")
    s.poke32(0x8009681C, 1)                       # invincibility: no wrecks
    res = []
    for p in POSES:
        t, n, t2 = p["t"], p["n"], p["t2"]
        jx, jz = to_d1(*p["jp"])
        w = (-n[0], -n[1])                        # toward the wall
        for v0 in SPEEDS:
            for rep in range(REPS):
                if s.word(0x80096878) or s.word(0x8009709C):  # control off / game over (a car that fell into the water)
                    res.append(dict(tag=p["tag"], v0=v0, skip="session broken (control off / game over)")); continue
                x1, z1 = to_d1(p["x"], p["z"])
                h0 = (t[0] * math.cos(ANGIN) + w[0] * math.sin(ANGIN), t[1] * math.cos(ANGIN) + w[1] * math.sin(ANGIN))
                hd = math.atan2(h0[0], h0[1])
                yl = round(p["h"] * 1.32)
                try:
                    s.pose(int(x1), int(z1), hd, y=yl + 450, settle=0.5)
                except _session.StepFailed as e:
                    res.append(dict(tag=p["tag"], v0=v0, skip="pose: %s" % str(e)[:60])); continue
                y0 = s.pos()[1]
                if abs(y0 - (yl + 164)) > 400:
                    res.append(dict(tag=p["tag"], v0=v0, skip="landed at %d, level %d" % (y0, yl))); continue
                s.poke32(0x80097708, 0)
                s.poke32(CAR + 0x17C, s.word(CAR + 0x17C) & 0xFFFF0000)
                s.poke32(CAR + 0x40, int(v0 * 4096 / 30 * h0[0]) & 0xFFFFFFFF)
                s.poke32(CAR + 0x48, int(v0 * 4096 / 30 * h0[1]) & 0xFFFFFFFF)
                lp = logpos(s)
                rows, t0, last = [], time.time(), None
                shots_left = [-1200, 0, 900, 1800] if SERIES else []
                while time.time() - t0 < SECS:
                    f = s.d.frame() or 0
                    x, y, z = s.pos()
                    vx, _vy, vz = (int.from_bytes(s.ram(CAR + 0x40 + 4 * k, 4), "little", signed=True) for k in range(3))
                    nc = 99999
                    if len(rows) % 2 == 0:                # nearest other car (traffic contact = no wall verdict)
                        blk = s.ram(CAR, 0x18C * 20)
                        for i in range(1, 20):
                            ox, _oy, oz = (int.from_bytes(blk[0x18C * i + 0x18 + 4 * k: 0x18C * i + 0x1C + 4 * k], "little", signed=True) for k in range(3))
                            if ox or oz:
                                nc = min(nc, round(math.hypot(ox - x, oz - z)))
                    rows.append((f, x, y, z, round(math.hypot(vx, vz) * 30 / 4096), nc))
                    sa = (x - jx) * t[0] + (z - jz) * t[1]
                    d = t if sa < 0 else t2            # the wall line the car is on
                    aim = (d[0] * math.cos(AIM) + w[0] * math.sin(AIM), d[1] * math.cos(AIM) + w[1] * math.sin(AIM))
                    m = 0xFFFF & ~(1 << _session.BTN["cross"])
                    if STEER:
                        mm = s.ram(CAR + 8, 14)               # m02 / m22: the car's forward (x, z)
                        mv = (int.from_bytes(mm[0:2], "little", signed=True), int.from_bytes(mm[12:14], "little", signed=True))
                        # heading error (x right, z forward): > 0 = the aim lies to the right of the motion
                        err = math.atan2(mv[1] * aim[0] - mv[0] * aim[1], mv[0] * aim[0] + mv[1] * aim[1])
                        if abs(err) > math.radians(3):
                            m &= ~(1 << _session.BTN["right" if err > 0 else "left"])
                    last = rows[-1]
                    s.d.cmd("set_input", buttons="0x%04X" % m)
                    if SERIES:                            # proof frames: the car passing the joint (s = progress, D1)
                        sp_ = sa if sa < 0 else (x - jx) * t2[0] + (z - jz) * t2[1]
                        while shots_left and sp_ >= shots_left[0]:
                            s.screenshot("ser_%s_v%d_%d_s%+d" % (p["tag"], v0, rep, shots_left.pop(0)))
                        if not shots_left and time.time() - t0 > 1.0 and SERIES_END:
                            pass
                    if len(rows) % 4 == 0:
                        s.unsink()
                s.release()
                pl = []
                for (f1, xb, _yb, zb, vb, _nc) in rows:
                    sa = (xb - jx) * t[0] + (zb - jz) * t[1]
                    sp = sa if sa < 0 else (xb - jx) * t2[0] + (zb - jz) * t2[1]
                    pl.append((f1, sp, vb))
                pre = sorted(v for f, sp, v in pl if -2000 <= sp <= -500)
                zone = [(v, f, sp) for f, sp, v in pl if -400 <= sp <= 1500]
                if not pre:                              # few samples before the joint (fast car): the fastest one before it
                    pre = sorted(v for f, sp, v in pl if sp < -300)[-1:]
                v_pre = pre[len(pre) // 2] if pre else 0
                v_min = min(zone)[0] if zone else 0
                reach = max((sp for f, sp, v in pl), default=-99999)
                ok = bool(pre) and v_min >= STOPF * v_pre and reach >= 1500
                near_car = min(r_[5] for r_ in rows)          # < 900: another car touched / blocked the run
                if min(r_[2] for r_ in rows) < yl + 164 - 500:   # fell off the level (water / ramp): no wall verdict
                    res.append(dict(tag=p["tag"], v0=v0, rep=rep, skip="fell off the level (y %d)" % min(r_[2] for r_ in rows)))
                    s.record("run", ok=True, detail="%s v%d #%d: SKIP fell off the level" % (p["tag"], v0, rep))
                    continue
                traffic = (not ok) and near_car < 900
                c421 = len(loglines(s, lp, "C421P"))
                c492 = len(loglines(s, lp, "C492"))
                r = dict(tag=p["tag"], ang=p.get("ang"), gap=p.get("gap"), v0=v0, rep=rep, v_pre=round(v_pre), v_min=round(v_min),
                         f_min=min(zone)[1] if zone else None, s_min=round(min(zone)[2]) if zone else None, reach=round(reach),
                         drop=round(1 - v_min / v_pre, 2) if v_pre else None, c421=c421, c492=c492, ok=ok, n=len(rows),
                         near_car=near_car, traffic=traffic)
                if not ok:
                    r["rows"] = rows
                res.append(r)
                (s.dir / "c492.json").write_text(json.dumps(res))
                s.record("run", ok=ok or traffic, detail="%s a%s gap %s v%d #%d: %s v_pre %d v_min %d (drop %s at s %s) reach %d near car %d c421 %d c492 %d (%d samples)" % (
                    p["tag"], p.get("ang"), p.get("gap"), v0, rep, "PASS" if ok else ("TRAFFIC" if traffic else "STOP"), v_pre, v_min, r["drop"], r["s_min"], reach,
                    near_car, c421, c492, len(rows)))
                if os.environ.get("SHOTS") == "1" or (not ok and os.environ.get("SHOTS", "1") == "1"):
                    s.screenshot("%s_%s_v%d_%d" % ("ok" if ok else "stop", p["tag"], v0, rep))

    (s.dir / "c492.json").write_text(json.dumps(res))
    done = [r for r in res if "skip" not in r and not r.get("traffic")]
    s.check("runs", len(done) >= max(1, len(res) // 2), "%d of %d runs done (%d skipped)" % (len(done), len(res), len(res) - len(done)))
    s.check("slides along every bend (no stop at a joint)", all(r["ok"] for r in done),
            "%d of %d runs stopped: %s" % (sum(not r["ok"] for r in done), len(done), [(r["tag"], r["v0"], r["drop"]) for r in done if not r["ok"]][:12]))
    s.check("alive", s.alive())
