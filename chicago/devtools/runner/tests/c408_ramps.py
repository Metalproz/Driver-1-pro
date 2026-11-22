"""C408 (Infrastructure #138 14.11.): see-through ramps / ground (Driver 2 zBias floors), pose sweep with screenshots.
CITY Take a Ride (TOD=night: the night row), POSEFILE = JSON list of {"tag", "x", "z", "h" (deg, car heading, 0 = +z),
"cam" (chase distance, optional), "y" (optional)}, Driver 1 units. Per pose: the car is held, after SETTLE s a screenshot
<tag>.png (+ GP0=1: the frame's world polygons <tag>.json, as c345_walls) and the camera / car words <tag>.cam.json.
Levels: the probe env (PROBE, default 'd2 cities 50'); LEVSET=prefix (e.g. var_i138b_) = work/<prefix><city>_{day,night}.lev
for CITY (the probe's CHI_XD_LEVELS takes the _xd_ pair; RUNNER_XDRAW=1 = Extra draw distance on, as the user plays).
Offline judgement: devtest/infra138/sheet.py (A/B contact sheets) - the test itself checks only 'alive' and valid frames."""
import json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 50")
sys.path.insert(0, str(Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"))
sys.path.insert(0, str(dt.CHI))
import cityprofile                              # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
CITY = os.environ.get("CITY", "vegas").lower()
TOD = os.environ.get("TOD", "day").lower()
POSES = json.load(open(os.environ["POSEFILE"])) if os.environ.get("POSEFILE") else []
_c = cityprofile.PROFILES[KEY[CITY]].centre_d2
OX, OZ = -round(_c[0] * 1.32), -round(_c[1] * 1.32)
if os.environ.get("START"):
    _st = [int(v) for v in os.environ["START"].split(",")]
elif POSES:
    _st = [round((POSES[0]["x"] - OX) / 1.32), round((POSES[0]["z"] - OZ) / 1.32)]
else:
    _st = [0, 0]
if CITY != "chicago":
    os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,0" % (_st[0], _st[1])
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START")})
_day, _night = "var_m49_chi_day.lev", "var_m49_chi_night.lev"
SHORT = {"chicago": "chi", "havana": "hav", "vegas": "vegas", "rio": "rio"}
if os.environ.get("LEVSET"):                    # e.g. var_i138b_ -> work/var_i138b_<city>_{day,night}.lev (+ _xd_ pair)
    _w = dt.CHI / "work"
    _dl = str(_w / ("%s%s_day.lev" % (os.environ["LEVSET"], SHORT[CITY])))
    _nl = str(_w / ("%s%s_night.lev" % (os.environ["LEVSET"], SHORT[CITY])))
    if CITY == "chicago":
        _day, _night = _dl, _nl
    else:
        ENV["CHI_%s_DAY" % KEY[CITY]], ENV["CHI_%s_NIGHT" % KEY[CITY]] = _dl, _nl
SESSION = dict(day=_day, night=_night, s4=True, dev_mode=False, env=ENV,
               start=(_st[0], _st[1]) if CITY == "chicago" else None)
SETTLE = float(os.environ.get("SETTLE", "1.5"))
CAMMAT, CAMD, CAMMAX, REAL = 0x800BBE84, 0x80096A60, 0x80096A64, 0x8008A8F0
CAMDEF = int(os.environ.get("CAMDEF", "0"))     # 0 = leave the game's chase distance


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def wpoke(s, a, v):
    for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if TOD == "night" else ""))
    s.wait_world(what="start")
    s.poke32(0x8009681C, 1)                       # invincibility: no wrecks while posed
    gp0 = os.environ.get("GP0") == "1"
    if gp0:
        from psx_gpu_frame import DebugConn, capture   # noqa: E402
    bad = 0
    for k, p in enumerate(POSES):
        tag = p.get("tag", "p%d" % k)
        hd = math.radians(p["h"])
        try:
            s.pose(int(p["x"]), int(p["z"]), hd, y=p.get("y"), settle=0.3)
        except _session.StepFailed as e:
            s.record("skip", ok=True, detail="%s: %s" % (tag, e)); bad += 1; continue
        y = s.pos()[1]
        s._write_pose(int(p["x"]), y, int(p["z"]), hd)
        cd_ = int(p.get("cam") or CAMDEF)
        if cd_:
            wpoke(s, CAMMAX, cd_); wpoke(s, CAMD, cd_)
        t_ = time.time()
        while time.time() - t_ < SETTLE:              # drowning words + damage kept full while held
            wpoke(s, 0x80097004, 25); wpoke(s, 0x800970DC, 100); wpoke(s, 0x8009B220, 0)
            time.sleep(0.15)
        try:
            s.d.shot(str(s.dir / (tag + ".png")))
            c = dict(real=list(struct.unpack("<3i", s.ram(REAL, 12))), mat=list(struct.unpack("<9h", s.ram(CAMMAT, 18))),
                     dist=s32(s.word(CAMD)), car=list(s.car(0)[:4]), region=s32(s.word(dt.REGION)))
            if gp0:
                with DebugConn("127.0.0.1", s.port, 30.0) as conn:
                    d = capture(conn, count=200000, label=tag)
                keep, off = [], (0, 0)
                for q in d["prims"]:
                    if q["kind"] == "env" and q.get("state"):
                        off = tuple(q["state"]["offset"])
                    elif q["kind"] == "poly":
                        keep.append([q["op"], q["pc"], [[v[0] - off[0], v[1] - off[1]] for v in q["verts"]], q["uvs"],
                                     q["clut"], q["tpage"]])
                c["prims"] = keep
            (s.dir / (tag + ".cam.json")).write_text(json.dumps(c))
        finally:
            s._release_pose()
        if math.hypot(c["real"][0] - c["car"][0], c["real"][2] - c["car"][2]) > 2600:
            s.record("invalid", ok=True, detail="%s: camera %s car %s" % (tag, c["real"], c["car"][:3])); bad += 1
        else:
            s.record("shot", detail="%s car %s cam %s region %d" % (tag, c["car"][:3], c["real"], c["region"]))
        if s.word(0x8009709C):
            raise _session.StepFailed("game over at %s" % tag)
        if not s.alive(0.2):
            raise _session.StepFailed("game died at %s" % tag)
    s.check("valid frames", bad <= max(1, len(POSES) // 10), "%d of %d skipped / invalid" % (bad, len(POSES)))
    s.check("alive", s.alive())
