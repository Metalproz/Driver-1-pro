"""C231 (user 07.11., probe 43: "while driving around with some cars, the screen shakes alot ... not every car has that
problem"): camera jitter metric per car. Take a Ride CITY with CAR=N (D2 cities: car list pick; one car per run, a sweep
= one run per car), Invincibility on, POSE="x,z,heading" optional, then DRIVE s straight (heading held) and
STAND s still. A sampler (own debug connection) reads every game frame (frame counter 0x800970D8): the camera position
0x8008A8F0, its angles 0x80096C48 (x, y, z), the player car's position (+0x18), velocity (+0x40), angular velocity
(+0x4C) and matrix row y (+4: m[1][0..2]).
Metric (per phase, consecutive frames only): cam_ang = mean |second difference| of the camera's x / y angles (4096 =
360 deg), cam_pos = mean |second difference| of the camera position minus the car's (units), body = mean |angular
velocity x / z| and tilt = mean |second difference| of m[1][0] / m[1][2] (rocking). A shaking camera shows as cam_ang /
cam_pos far above the smooth cars' values. Results in shake.json (+ one shot per car while driving)."""
import json, math, os, statistics, struct, threading, time
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "rio")
CARS = [int(c) for c in os.environ.get("CARS", os.environ.get("CAR", "0")).split(",")]
DRIVE = float(os.environ.get("DRIVE", "8"))
STAND = float(os.environ.get("STAND", "4"))
_PENV = _session.probe_env(default_newest=False) if os.environ.get("PROBE") else {}
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=_PENV)
FC, INV, CAM, ANG, CAR0 = 0x800970D8, 0x8009681C, 0x8008A8F0, 0x80096C48, 0x8009B0A4
ST = {"stop": False, "ph": "", "rows": []}


BLK0, BLKN = CAM, 0x8009B0A4 + 0x58 - 0x8008A8F0       # one read per sample: camera .. player car (+ the frame counter)


def _sampler(port):
    d = dt.Dbg(port=port)
    last = None
    while not ST["stop"]:
        try:
            raw = d.ram(BLK0, BLKN)
        except Exception:
            time.sleep(0.05); continue
        o = lambda a: a - BLK0
        f = struct.unpack_from("<I", raw, o(FC))[0]
        if f == last:
            time.sleep(0.002); continue
        last = f
        car = raw[o(CAR0):o(CAR0) + 0x58]
        ST["rows"].append({"ph": ST["ph"], "f": f, "cam": struct.unpack_from("<3i", raw, o(CAM)),
                           "ang": struct.unpack_from("<3h", raw, o(ANG)), "pos": struct.unpack_from("<3i", car, 0x18),
                           "vel": struct.unpack_from("<3i", car, 0x40), "av": struct.unpack_from("<3i", car, 0x4C),
                           "m1": struct.unpack_from("<3h", car, 4 + 6)})


def d2(seq):
    return [abs(seq[i + 1] - 2 * seq[i] + seq[i - 1]) for i in range(1, len(seq) - 1)]


def wrap(a):
    return (a + 2048) % 4096 - 2048


def metric(rows):
    # runs of consecutive frames
    runs, cur = [], []
    for r in rows:
        if cur and r["f"] != cur[-1]["f"] + 1:
            runs.append(cur); cur = []
        cur.append(r)
    runs.append(cur)
    acc = {"cam_ang": [], "cam_pos": [], "tilt": [], "body": [], "vy": []}
    for run in runs:
        if len(run) < 3:
            continue
        for k in (0, 1):
            base = run[0]["ang"][k]
            acc["cam_ang"] += d2([base + wrap(r["ang"][k] - base) for r in run])
        for k in range(3):
            acc["cam_pos"] += d2([r["cam"][k] - r["pos"][k] for r in run])
        for k in (0, 2):
            acc["tilt"] += d2([r["m1"][k] for r in run])
        acc["body"] += [abs(r["av"][0]) + abs(r["av"][2]) for r in run]
        acc["vy"] += [abs(r["vel"][1]) for r in run]
    out = {k: round(statistics.mean(v), 1) if v else None for k, v in acc.items()}
    out["frames"] = sum(len(r) for r in runs); out["runs"] = len(runs)
    out["cam_ang_p95"] = round(sorted(acc["cam_ang"])[int(0.95 * len(acc["cam_ang"]))], 1) if acc["cam_ang"] else None
    return out


PITCH = os.environ.get("PITCH") == "1"          # trace the camera pitch 0x80096C48 instead of the position
WT = ("0x00096C48", "0x00096C4A") if PITCH else ("0x0008A8F0", "0x0008A8FC")


def pitch_metric(ents):
    """final camera pitch per call (the store after the map-height clamp; 25 = unclamped): share of clamped frames and
    the frame-to-frame pitch change"""
    v = [struct.unpack("<h", struct.pack("<H", int(e["new"], 16) & 0xFFFF))[0] for e in sorted(ents, key=lambda e: e["seq"])
         if (int(e["addr"], 16) & 0x1FFFFF) == 0x96C48]
    fin = []
    for x in v:                                # each call stores 25 first, then the clamped value when it clamps
        if x == 25 or not fin:
            fin.append(x)
        else:
            fin[-1] = x
    d = [abs(b - a) for a, b in zip(fin, fin[1:])]
    return {"calls": len(fin), "clamped": sum(1 for x in fin if x != 25), "max": max(fin) if fin else None,
            "min": min(fin) if fin else None, "mean_step": round(statistics.mean(d), 2) if d else None,
            "steps_ge3": sum(1 for x in d if x >= 3)}


def cam_metric(ents):
    """camera position per game frame = the values of 0x8008A8F0 / F4 / F8 at the last store of PlaceCameraFollowCar's
    final x / z pair; jerk = |second difference| per axis (a smooth chase on a straight road: a few units)"""
    cur = {}; fr = []
    for e in ents:
        a = int(e["addr"], 16) & 0x1FFFFF; v = int(e["new"], 16); v = v - (1 << 32) if v >> 31 else v
        cur[a] = v
        if a == 0x8A8F8 and len(cur) == 3 and (e.get("pc") or "").upper() == "0X8003D454":   # the function's last store
            fr.append((cur[0x8A8F0], cur[0x8A8F4], cur[0x8A8F8], e.get("pc")))
    final_pc = "0x8003D454"
    out = {"frames": len(fr), "final_pc": final_pc}
    for k, n in enumerate("xyz"):
        j = d2([f[k] for f in fr])
        if j:
            out["jerk_" + n] = round(statistics.mean(j), 1)
            out["jerk_%s_p95" % n] = sorted(j)[int(0.95 * len(j))]
    return out


def run(s):
    res = {}
    th = threading.Thread(target=_sampler, args=(s.port,), daemon=True); th.start()
    try:
        for i, car in enumerate(CARS):
            if i:
                break                                        # one level load per run (a sweep = one run per car)
            path = "take_a_ride/%s/car=%d" % (CITY, car) if CITY in ("chicago", "havana", "vegas", "rio") else "take_a_ride/%s" % CITY
            s.menu(path); s.wait_world(what="%s car %d" % (CITY, car))
            s.poke32(INV, 1)
            if os.environ.get("REST"):                         # experiment: the player row's rest height (wheel y) raised
                w = struct.unpack("<I", s.ram(0x800A0E20 + 64, 4))[0]
                s.poke32(0x800A0E20 + 64, (w & 0xFFFF) | ((-int(os.environ["REST"])) & 0xFFFF) << 16)
            if os.environ.get("POSE"):
                x, z, h = (float(v) for v in os.environ["POSE"].split(","))
                s.pose(int(x), int(z), math.radians(h))
            time.sleep(1.0)
            h = s.car(0)[3]
            n0 = len(ST["rows"]); ST["ph"] = "drive"
            try:
                s.d.cmd("wtrace_clear"); s.d.cmd("wtrace_range", lo=WT[0], hi=WT[1])
            except Exception as e:
                s.record("wtrace", ok=False, detail=str(e))
            s.drive(DRIVE, h)
            try:
                wt = s.d.cmd("wtrace_dump", addr_lo=WT[0], addr_hi=WT[1], count=2048, newest=1)
                (s.dir / ("wtrace_%s_%d.json" % (CITY, car))).write_text(json.dumps(wt), encoding="utf-8")
                res.setdefault("wt", {})["%s/%d" % (CITY, car)] = cam_metric(wt.get("entries", [])) if not PITCH else pitch_metric(wt.get("entries", []))
            except Exception as e:
                s.record("wtrace", ok=False, detail=str(e))
            s.screenshot("drive_%s_%d" % (CITY, car))
            n1 = len(ST["rows"]); ST["ph"] = "stand"
            time.sleep(STAND)
            n2 = len(ST["rows"]); ST["ph"] = ""
            m = {"drive": metric(ST["rows"][n0:n1]), "stand": metric(ST["rows"][n1:n2]),
                 "rest": -struct.unpack("<h", s.ram(0x800A0E20 + 66, 2))[0],          # player row's wheel y = rest height
                 "cam_h": struct.unpack("<i", s.ram(0x8008A1E0, 4))[0]}
            res["%s/%d" % (CITY, car)] = m
            s.record("shake", detail="%s car %d: %s" % (CITY, car, json.dumps(m)))
    finally:
        ST["stop"] = True
        (s.dir / "shake.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
        (s.dir / "rows.json").write_text(json.dumps(ST["rows"]), encoding="utf-8")
