"""C429 / C432 / C420 / C438 (Infrastructure #143 helper, 14.11.): user camera views in Chicago, held chase camera.
POSEFILE = JSON list of {"tag", "x", "z", "h" (deg, car heading, 0 = +z), "cam" (chase distance), "y" (optional),
"snapcam" (optional: the user's camera, logged for comparison)}, Driver 1 units (devtest/infra143/vis/mkposes_r2.py writes
the user's snapshots as car heading = camera -> car bearing + chase distance = the snapshot's camera distance).
Per pose: the car is held, the chase distance words CAMMAX / CAMD are re-poked every 0.15 s for SETTLE s (the camera collider
otherwise pulls it in / out), then <tag>.png + <tag>.cam.json (real camera 0x8008A8F0, matrix 0x800BBE84, car; GP0=1: the
frame's polygons as c408_ramps). MODE=free (default): Take a Ride Chicago (TOD). MODE=m7: Driver 2 mission 7 (IMMUNITY +
INVINCIBILITY, into car target 8 as c316_m7), then the same poses (the mission's trucks / vans / bridges active).
LEVSET=prefix -> work/<prefix>chi_{day,night}.lev (free ride; MODE=m7 uses U2_DAY / U2_NIGHT). RUNNER_XDRAW=1 = Extra draw.
Offline judgement: sheets (devtest/infra143/vis) - the test itself checks only 'alive' and valid frames."""
import json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 52")
sys.path.insert(0, str(Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"))
sys.path.insert(0, str(dt.CHI))
import cityprofile                              # noqa: E402

_E = os.environ
MODE = _E.get("MODE", "free")
CITY = _E.get("CITY", "chicago").lower()        # #149: free mode in another D2 city (havana / vegas / rio)
TOD = _E.get("TOD", "day").lower()
POSES = json.load(open(_E["POSEFILE"])) if _E.get("POSEFILE") else []
ONLY = set(_E["ONLY"].split(",")) if _E.get("ONLY") else None
if ONLY:
    POSES = [p for p in POSES if p["tag"] in ONLY or any(p["tag"].startswith(o) for o in ONLY)]
_c = cityprofile.PROFILES["CHICAGO"].centre_d2
OX, OZ = -round(_c[0] * 1.32), -round(_c[1] * 1.32)
_st = [int(v) for v in _E["START"].split(",")] if _E.get("START") else (
    [round((POSES[0]["x"] - OX) / 1.32), round((POSES[0]["z"] - OZ) / 1.32)] if POSES else [0, 0])
SETTLE = float(_E.get("SETTLE", "4"))
MOTION = int(_E.get("MOTION", "0"))             # #149: N shots while driving through each pose (0 = held camera)
MOTION_BACK = float(_E.get("MOTION_BACK", "2500"))   # start this far (D1) behind the pose along its heading
CAMMAT, CAMD, CAMMAX, REAL = 0x800BBE84, 0x80096A60, 0x80096A64, 0x8008A8F0

if MODE == "m7":
    import importlib.util
    _spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
    U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
    os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
    ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C288": "1", "CHI_U2_BRIDGES": "1"}
    ENV.update(_session.probe_env())
    SESSION = dict(day=_E.get("U2_DAY", "var_m52_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m52_chi_night.lev"), s4=True,
                   env=ENV)
else:
    ENV = _session.probe_env()
    _day, _night = "var_m52_chi_day.lev", "var_m52_chi_night.lev"
    if _E.get("LEVSET"):
        _w = dt.CHI / "work"
        _day = str(_w / ("%schi_day.lev" % _E["LEVSET"]))
        _night = str(_w / ("%schi_night.lev" % _E["LEVSET"]))
    SESSION = dict(day=_day, night=_night, s4=True, dev_mode=False, env=ENV, start=(_st[0], _st[1]))
    if CITY != "chicago":                       # #149: Havana / Vegas / Rio (CHI_<CITY>_DAY = the level), reached by pose
        SESSION["start"] = None

for _k in [k for k in _E.get("PASSENV", "").split(",") if k]:          # e.g. PASSENV=CHI_C316_DUMMY (runtime switches)
    ENV[_k] = _E[_k]

def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def wpoke(s, a, v):
    for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def enter(s):
    if MODE != "m7":
        s.menu("take_a_ride/%s%s" % (CITY, "/night" if TOD == "night" else ""))
        s.wait_world(what="start")
        s.poke32(0x8009681C, 1)                   # invincibility: no wrecks while posed
        return
    sys.path.insert(0, str(U.STATUS_JSON.parent))
    import finish as F, types
    F.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
    F.select_cheats(s, ["IMMUNITY", "INVINCIBILITY"])
    F.start(s, 7)
    U.wait_state(s, lambda st: U.target(s, st, 8)[6] > 0, 30, "car target 8 created")
    k = U.target(s, U.status(s), 8)[6]
    s.check("into car target 8 (car %d)" % k, F.getin(s, k), str(U.status(s)))


def run(s):
    enter(s)
    gp0 = _E.get("GP0") == "1"
    if gp0:
        from psx_gpu_frame import DebugConn, capture   # noqa: E402
    bad = 0
    for k, p in enumerate(POSES):
        tag = p.get("tag", "p%d" % k)
        hd = math.radians(p["h"])
        if MOTION:                                    # #149: drive through the pose (moving chase camera), a shot per tick
            bx, bz = p["x"] - MOTION_BACK * math.sin(hd), p["z"] - MOTION_BACK * math.cos(hd)
            try:
                s.pose(int(bx), int(bz), hd, y=p.get("y"), settle=0.3)
            except _session.StepFailed as e:
                s.record("skip", ok=True, detail="%s: %s" % (tag, e)); bad += 1; continue
            n = [0]
            def tick(s_, n=n, tag=tag):
                s_.d.shot(str(s_.dir / ("%s_m%02d.png" % (tag, n[0]))))
                c_ = s_.pos(); s_.record("mshot", detail="%s_m%02d car %s cam %s" % (
                    tag, n[0], c_[:3], list(struct.unpack("<3i", s_.ram(REAL, 12)))))
                n[0] += 1
                return n[0] >= MOTION
            s.drive(MOTION * 0.6, want=hd, on_tick=tick)
            if not s.alive(0.2):
                raise _session.StepFailed("game died at %s" % tag)
            continue
        try:
            s.pose(int(p["x"]), int(p["z"]), hd, y=p.get("y"), settle=0.3)
        except _session.StepFailed as e:
            s.record("skip", ok=True, detail="%s: %s" % (tag, e)); bad += 1; continue
        y = s.pos()[1]
        s._write_pose(int(p["x"]), y, int(p["z"]), hd)
        cd_ = int(p.get("cam") or 0)
        t_ = time.time()
        while time.time() - t_ < SETTLE:              # chase distance held; drowning words + damage kept full
            if cd_:
                wpoke(s, CAMMAX, cd_); wpoke(s, CAMD, cd_)
            wpoke(s, 0x80097004, 25); wpoke(s, 0x800970DC, 100); wpoke(s, 0x8009B220, 0)
            time.sleep(0.15)
        c = {}
        try:
            s.d.shot(str(s.dir / (tag + ".png")))
            c = dict(real=list(struct.unpack("<3i", s.ram(REAL, 12))), mat=list(struct.unpack("<9h", s.ram(CAMMAT, 18))),
                     dist=s32(s.word(CAMD)), car=list(s.car(0)[:4]), region=s32(s.word(dt.REGION)), snapcam=p.get("snapcam"))
            if gp0:
                gn = int(_E.get("GP0N", "0"))        # #149: GP0N=n -> the n complete vblank frames before the newest
                with DebugConn("127.0.0.1", s.port, 30.0) as conn:
                    if gn:
                        f0 = conn.ring_span()["newest"]
                        ds = [capture(conn, frame=f0 - k, count=200000, label=tag) for k in range(gn, 0, -1)]
                    else:
                        ds = [capture(conn, count=200000, label=tag)]
                keep, off = [], (0, 0)
                for d in ds:
                    for q in d["prims"]:
                        if q["kind"] == "env" and q.get("state"):
                            off = tuple(q["state"]["offset"])
                            if gn:
                                keep.append(["ENV", list(off)])
                        elif q["kind"] == "poly":
                            keep.append([q["op"], q["pc"], [[v[0] - off[0], v[1] - off[1]] for v in q["verts"]], q["uvs"],
                                         q["clut"], q["tpage"]])
                c["prims"] = keep
            (s.dir / (tag + ".cam.json")).write_text(json.dumps(c))
            for j, grp in enumerate([g for g in _E.get("POKES", "").split("|") if g]):   # #149 test aid: word pokes, shot
                for kv in grp.split(";"):
                    a_, v_ = kv.split(":")
                    wpoke(s, int(a_, 16), int(v_, 16))
                time.sleep(0.5)
                s.d.shot(str(s.dir / ("%s_poke%d.png" % (tag, j))))
        finally:
            s._release_pose()
        sc = p.get("snapcam")
        dcam = math.hypot(c["real"][0] - sc[0], c["real"][2] - sc[2]) if sc and c.get("real") else -1
        s.record("shot", detail="%s car %s cam %s (user cam %s, off %.0f) dist %s region %d" % (
            tag, c.get("car", [])[:3], c.get("real"), sc, dcam, c.get("dist"), c.get("region", -1)))
        if s.word(0x8009709C):
            raise _session.StepFailed("game over at %s" % tag)
        if not s.alive(0.2):
            raise _session.StepFailed("game died at %s" % tag)
    s.check("valid frames", bad <= max(1, len(POSES) // 10), "%d of %d skipped" % (bad, len(POSES)))
    s.check("alive", s.alive())
