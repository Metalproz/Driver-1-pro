"""C384 (Infrastructure #113 12.11., user probe 48): the on-foot camera on train-station stairs (M3's end, walkable El
stations in free ride). MODE=m3 (default): Driver 2 mission 3 (probe env + U2 test aid), the M3 point targets are read
and the car is posed near target TGT (default 3) and Tanner gets out; MODE=ride: Take a Ride CITY, the car posed at
POSE=x,z,deg (D1 units) and Tanner gets out. Then Tanner walks (UP held, ~3.5 s with the walk autopilot steering to
GOAL=x,z or the M3 target) and the camera is sampled every game frame: camera position (0x8008A8F0), yaw (0x80096A58),
current distance (0x80096A60), Tanner (car 0). Metrics: per-frame camera jerk (2nd difference of the camera position
relative to Tanner's), yaw steps, distance pumping (count of in / out reversals), the distance minimum, the camera
height above Tanner range. Screenshots every 0.4 s (VK=1: present_shots). Writes cam.json."""
import importlib.util, json, math, os, struct, time
from pathlib import Path
from runner import session as _session

MODE = os.environ.get("MODE", "m3")
_s = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_s); _s.loader.exec_module(U)
ENV = _session.probe_env(os.environ.get("PROBE", "d2 cities 49"))
ENV.update({"CHI_C204": "1", "CHI_C204_LOG": "1", "CHI_C384_LOG": "1"})
if MODE == "m3":
    ENV.update({"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C288": "1"})
    os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
    os.environ["MISSION"] = "3"; U.MISSION = 3
if os.environ.get("PADS"):                                    # scripted on-foot pads (frames after the aid set Tanner)
    ENV["CHI_C384_PADS"] = os.environ["PADS"]
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_")})
AIDFILE = Path(os.environ.get("TEMP", ".")) / ("c384_aid_%d.txt" % os.getpid())
ENV["CHI_C347_TEST"] = str(AIDFILE)
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")
TGT = int(os.environ.get("TGT", "3"))
WALK = float(os.environ.get("WALK", "4.0"))
VK = os.environ.get("VK") == "1"
FC, CAR0 = 0x800970D8, 0x8009B0A4
CAM_POS, CAM_YAW, CAM_CURD, CAM_H = 0x8008A8F0, 0x80096A58, 0x80096A60, 0x8008A1E0
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def frames(s, n, cap=20):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < cap:
        time.sleep(0.003)


def sample(s):
    c = struct.unpack("<3i", s.ram(CAM_POS, 12))
    r = s.ram(CAR0 + 0x18, 12)
    t = struct.unpack("<3i", r)
    return dict(f=s.word(FC), cam=c, yaw=s.word(CAM_YAW) & 4095, d=s32(s.word(CAM_CURD)), t=t,
                h=s32(s.word(CAR0 + 0xF8)) & 4095)


def tap(s, *b, n=4):
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b); t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3:
        time.sleep(0.005)
    frames(s, n); s.release()


def walk(s, goal, secs, tag):
    """UP held (Driver 2: walk; CROSS = run if RUN=1); steer toward goal; sample every game frame"""
    rows, shots, t0, last_f = [], 0, time.time(), -1
    run = os.environ.get("RUN") == "1"
    while time.time() - t0 < secs:
        p = sample(s)
        if p["f"] != last_f:
            rows.append(p); last_f = p["f"]
        btn = [] if os.environ.get("PADS") else ["up"] + (["cross"] if run else [])
        if goal and math.hypot(goal[0][0] - p["t"][0], goal[0][1] - p["t"][2]) < 200 and len(goal) > 1:
            goal = goal[1:]
        if goal and len(rows) > 6:
            g = goal[0]
            want = math.atan2(g[0] - p["t"][0], g[1] - p["t"][2])
            q = rows[-6]["t"]
            mv = (p["t"][0] - q[0], p["t"][2] - q[2])
            have = math.atan2(mv[0], mv[1]) if math.hypot(*mv) > 8 else want   # the way he actually moves
            err = (want - have + math.pi) % (2 * math.pi) - math.pi
            if len(goal) == 1 and math.hypot(g[0] - p["t"][0], g[1] - p["t"][2]) < 250:
                s.release(); break
            if abs(err) > 0.2:
                btn.append("right" if err > 0 else "left")
        if btn:
            s.hold(*btn)
        if (time.time() - t0) // 0.4 >= shots:
            s.screenshot("%s_%02d" % (tag, shots)); shots += 1
            if VK and shots % 3 == 1:
                vk.present_shot(s, "%s_%02d" % (tag, shots))
        time.sleep(0.004)
    s.release()
    return rows


def log_lines(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read().splitlines() if logs else []


def metrics(rows):
    out = dict(n=len(rows))
    if len(rows) < 5:
        return out
    rel = [(r["cam"][0] - r["t"][0], r["cam"][1] + r["t"][1], r["cam"][2] - r["t"][2]) for r in rows]   # cam y is down
    jerk = []
    for i in range(2, len(rel)):
        jerk.append(math.sqrt(sum((rel[i][k] - 2 * rel[i - 1][k] + rel[i - 2][k]) ** 2 for k in range(3))))
    ys = [((rows[i]["yaw"] - rows[i - 1]["yaw"] + 2048) % 4096) - 2048 for i in range(1, len(rows))]
    ds = [r["d"] for r in rows]
    rev, sign = 0, 0
    for i in range(1, len(ds)):
        sg = (ds[i] > ds[i - 1]) - (ds[i] < ds[i - 1])
        if sg and sign and sg != sign:
            rev += 1
        if sg:
            sign = sg
    hy = [-(r["cam"][1]) - r["t"][1] for r in rows]                       # camera height above Tanner (up)
    jerk.sort()
    out.update(jerk_p95=round(jerk[int(len(jerk) * 0.95)], 1), jerk_max=round(jerk[-1], 1),
               yaw_step_max=max(abs(y) for y in ys), dist_min=min(ds), dist_max=max(ds), dist_reversals=rev,
               cam_h_min=min(hy), cam_h_max=max(hy), climb=rows[-1]["t"][1] - rows[0]["t"][1],
               y_range=(min(r["t"][1] for r in rows), max(r["t"][1] for r in rows)),
               yaw_rev=sum(1 for i in range(2, len(ys)) if ys[i] * ys[i - 1] < 0 and abs(ys[i]) > 8))
    return out


vk = None
_h = importlib.util.spec_from_file_location("c348h", str(Path(__file__).with_name("c348_tanner.py")))
H = None


def stair_plan():
    """STAIR=x0,x1,z0,z1,risedeg (D2, tools/stairs.py): bottom / top (D2), the walk direction, the pads (up, turn, down)"""
    x0, x1, z0, z1, rd = (float(v) for v in os.environ["STAIR"].split(","))
    ux, uz = math.sin(math.radians(rd)), math.cos(math.radians(rd))
    cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
    half = abs((x1 - x0) / 2 * ux) + abs((z1 - z0) / 2 * uz) + 128
    bot = (cx - ux * (half + float(os.environ.get("BOTM", "120"))), cz - uz * (half + float(os.environ.get("BOTM", "120"))))
    top = (cx + ux * (half + 600), cz + uz * (half + 600))
    up = int((2 * half + 850) * 1.32 / 52) + 10
    pads = "10:1000;%d:9000;%d:1000;%d:0" % (up, up + 32, 2 * up + 32)
    look = int(round(math.degrees(math.atan2(ux, uz)) * 4096 / 360)) & 4095
    return bot, top, look, pads, (ux, uz)


if MODE == "stair" and "STAIR" in os.environ:
    _pl = stair_plan()
    if os.environ.get("SPADS"):                               # C398: own pads (e.g. climb, turn in place, walk sideways)
        _pl = _pl[:3] + (os.environ["SPADS"],) + _pl[4:]
    os.environ["PADS"] = _pl[3]
    ENV["CHI_C384_PADS"] = _pl[3]
    WALK = (int(_pl[3].split(";")[-1].split(":")[0]) + 30) / 30.0 + 2


def run(s):
    global vk
    if VK:
        spec = importlib.util.spec_from_file_location("vk", str(Path(__file__).with_name("c198_vk_smoke.py")))
        vk = importlib.util.module_from_spec(spec); spec.loader.exec_module(vk)
    goal = None
    if MODE == "m3":
        U.start(s)
        U.wait_state(s, lambda st: st["frame"] >= 5, 150, "core frame 5")
        st = U.status(s)
        tg = []
        for i in range(4):
            t = U.target(s, st, i)
            tg.append(t)
            s.record("target %d" % i, detail="%s d1 %s" % (list(t[:8]), U.d2_to_d1(s, t[3], t[4])))
        gx, gz = U.d2_to_d1(s, tg[TGT][3], tg[TGT][4])
        goal = [(gx, gz)]
        off = int(os.environ.get("OFF", "2500"))
        ang = math.radians(float(os.environ.get("APPROACH", "0")))
        s.pose(int(gx - off * math.sin(ang)), int(gz - off * math.cos(ang)), ang)
    elif MODE == "stair":                                     # a stair of tools/stairs.py: up, turn round, down
        global H
        os.environ["CITY"] = CITY
        H = importlib.util.module_from_spec(_h); _h.loader.exec_module(H)
        bot, top, look, pads, u = stair_plan()
        s.menu("take_a_ride/%s" % CITY)
        s.wait_world(what=CITY); time.sleep(1.0)
        bx, bz = H.d1(*bot)
        H.hop(s, bx - 900, bz - 900)
        s.pose(int(bx - u[0] * 900 + u[1] * 700), int(bz - u[1] * 900 - u[0] * 700), math.radians(look * 360 / 4096))
        os.environ["TANNER"] = "%d,%d,%d" % (bx, bz, look)
        s.record("stair", detail="D2 bottom %s top %s, D1 bottom %d %d look %d pads %s" % (bot, top, bx, bz, look, pads))
    else:
        s.menu("take_a_ride/%s" % CITY)
        s.wait_world(what=CITY); time.sleep(1.0)
        px, pz, deg = (float(v) for v in os.environ["POSE"].split(","))
        s.pose(int(px), int(pz), math.radians(deg))
        if os.environ.get("GOAL"):                            # GOAL=x,z[;x,z...] waypoints
            goal = [tuple(float(v) for v in w.split(",")) for w in os.environ["GOAL"].split(";")]
    U.poke(s, 0x80097708, 0); U.poke(s, 0x8009770C, 0)
    tap(s, "up", "triangle")
    frames(s, 70)
    if os.environ.get("TANNER"):                              # TANNER=x,z,look: set on foot there (C347 / C384 test aid)
        tx, tz, tl = (int(float(v)) for v in os.environ["TANNER"].split(","))
        AIDFILE.write_text("tanner %d %d %d" % (tx, tz, tl)); frames(s, 20)
        AIDFILE.write_text("tanner %d %d %d" % (tx, tz, tl)); frames(s, 30)
    s.record("on foot", ok=s.word(W_JOIN) == J_FOOT, detail="tanner %s" % (sample(s)["t"],))
    if os.environ.get("BOXES"):                               # list the scenery boxes near x,z (C347 aid)
        bx, bz = (int(float(v)) for v in os.environ["BOXES"].split(","))
        nb = len(log_lines(s)); AIDFILE.write_text("%d %d" % (bx, bz)); frames(s, 30)
        bl = [l.split("personal: ")[-1] for l in log_lines(s)[nb:] if "C347 wall box" in l]
        (s.dir / "boxes.txt").write_text(chr(10).join(bl))
        s.record("boxes", detail="%d boxes listed" % len(bl))
    n0 = len(log_lines(s))
    rows = walk(s, goal, WALK, "walk")
    lr = []                                                   # the plugin's per-frame log (CHI_C384_LOG)
    for l in log_lines(s)[n0:]:
        if " C384 f" in l and " T " in l:
            f = l.split(" C384 f")[1].split()
            lr.append(dict(f=int(f[0]), t=(int(f[2]), int(f[3]), int(f[4])), cam=(int(f[7]), int(f[8]), int(f[9])),
                           yaw=int(f[11]), d=int(f[13]), h=int(f[5])))
    if len(lr) > 10:
        rows = lr
    m = metrics(rows)
    (s.dir / "cam.json").write_text(json.dumps(dict(goal=goal, rows=rows, metrics=m)))
    s.record("metrics", detail=str(m))
    s.check("alive", s.alive())
