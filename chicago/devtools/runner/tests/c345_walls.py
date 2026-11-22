"""C345 (Infrastructure #112 11.11.): walls in front of the camera, pose sweep. CITY Take a Ride, POSEFILE = JSON list of
{"tag", "x", "z", "h" (deg, car heading, 0 = +z), "cam" (chase camera distance, optional), "nobox" ([model ids] whose
collision box count is set to 0 while posed = the camera can reach the far side of their walls), "y" (optional)}, Driver 1
units, sorted by place (the generator, devtest/infra112/gen.py). Per pose: the car is held, camera words set, after SETTLE s
the real camera (0x8008A8F0) + matrix (0x800BBE84) + the frame's GP0 stream (world polygons only, compact) go to
<tag>.json; SHOTS=1 also saves <tag>.png. Analysis offline: devtest/infra112/detect.py RUN_DIR LEV.
START = "d2x,d2z" (default: the first pose's place converted back), PROBE (default 'd2 cities 49'), DAY / NIGHTLEV."""
import json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 49")
sys.path.insert(0, str(Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"))
sys.path.insert(0, str(dt.CHI))
from psx_gpu_frame import DebugConn, capture   # noqa: E402
import cityprofile                              # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
CITY = os.environ.get("CITY", "chicago").lower()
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
_lv = {"chicago": "chi", "havana": "hav", "vegas": "vegas", "rio": "rio"}[CITY]
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"),
               s4=True, dev_mode=False, env=ENV, start=(_st[0], _st[1]) if CITY == "chicago" else None)
SETTLE = float(os.environ.get("SETTLE", "1.2"))
CAMMAT, CAMD, CAMMAX, REAL = 0x800BBE84, 0x80096A60, 0x80096A64, 0x8008A8F0
MODEL_TABLE = 0x80115600
FAST = os.environ.get("FAST", "1") == "1"
CAMDEF = int(os.environ.get("CAMDEF", "1600"))     # chase distance set at every pose (collision pulls it in at once)


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def cam(s):
    return dict(real=list(struct.unpack("<3i", s.ram(REAL, 12))), mat=list(struct.unpack("<9h", s.ram(CAMMAT, 18))),
                dist=s32(s.word(CAMD)), car=list(s.car(0)[:4]), frame=s.d.frame())


def wpoke(s, a, v):
    for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def boxes_off(s, mids):
    """collision block count -> 0 for these models (returns the restore list)."""
    out = []
    for mid in mids:
        mp = s.word(MODEL_TABLE + 4 * mid)
        if not (0x80000000 <= mp < 0x80200000):
            continue
        cb = s.word(mp + 0x20)
        if 0x80000000 <= cb < 0x80200000:
            n = s.word(cb)
            if 0 < n < 64:
                wpoke(s, cb, 0); out.append((cb, n))
    return out


def grab(s, tag, shots):
    if shots:
        s.d.shot(str(s.dir / (tag + ".png")))
    c = cam(s)
    with DebugConn("127.0.0.1", s.port, 30.0) as conn:
        d = capture(conn, count=200000, label=tag)
    c2 = cam(s)
    keep, off = [], (0, 0)
    for p in d["prims"]:                      # vertices relative to the draw offset (double buffer at y 0 / 256)
        if p["kind"] == "env" and p.get("state"):
            off = tuple(p["state"]["offset"])
        elif p["kind"] == "poly":
            keep.append([p["op"], p["pc"], [[v[0] - off[0], v[1] - off[1]] for v in p["verts"]], p["uvs"], p["clut"], p["tpage"]])
    (s.dir / (tag + ".json")).write_text(json.dumps(dict(frame=d["frame"], cam=c, cam2=c2, prims=keep)))
    return c, len(keep)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start")
    s.poke32(0x8009681C, 1)                       # invincibility (C217's INV): no wrecks while posed
    shots = os.environ.get("SHOTS") == "1"
    donetags = set()
    for d_ in filter(None, os.environ.get("SKIPDIRS", "").split(";")):   # resume: tags already grabbed (valid) elsewhere
        donetags |= {Path(f).stem for f in Path(d_).glob("*.json") if not f.stem.endswith(".bad")}
        donetags |= {f.stem[:-9] for f in Path(d_).glob("*.gameover.json")}
    done = 0
    t0 = time.time()
    for k, p in enumerate(POSES):
        tag = p.get("tag", "p%d" % k)
        if (s.dir / (tag + ".json")).exists() or tag in donetags:
            continue
        hd = math.radians(p["h"])
        try:
            if FAST and "y" in p and abs(p["x"] - s.pos()[0]) < 30000 and abs(p["z"] - s.pos()[2]) < 30000:
                # #112: held pose at the generator's height (object base + rest height), short world wait
                s._write_pose(int(p["x"]), int(p["y"]), int(p["z"]), hd)
                time.sleep(0.3)
                s.wait_world(stable_s=0.6, what="fast pose %s" % tag)
                s.ensure_area()
                y = int(p["y"])
            else:
                s.pose(int(p["x"]), int(p["z"]), hd, y=p.get("y"), settle=0.2)
                y = s.pos()[1]
        except _session.StepFailed as e:
            s.record("skip", ok=True, detail="%s: %s" % (tag, e)); continue
        s._write_pose(int(p["x"]), y, int(p["z"]), hd)
        restore = boxes_off(s, p.get("nobox", []))
        for a_, v_ in ((0x80097004, 25), (0x800970DC, 100), (0x8009B220, 0)):   # drowning words, damage
            wpoke(s, a_, v_)
        cd_ = int(p.get("cam") or CAMDEF)
        if cd_:
            wpoke(s, CAMMAX, cd_); wpoke(s, CAMD, cd_)
        t_ = time.time()
        while time.time() - t_ < SETTLE:                  # keep Driver 1's drowning countdown full (posed over water)
            wpoke(s, 0x80097004, 25); wpoke(s, 0x800970DC, 100); wpoke(s, 0x8009B220, 0)
            time.sleep(0.15)
        try:
            c, n = grab(s, tag, shots)
        finally:
            for a, v in restore:
                wpoke(s, a, v)
            s._release_pose()
        if math.hypot(c["real"][0] - c["car"][0], c["real"][2] - c["car"][2]) > 2600:   # camera not at the car: invalid
            (s.dir / (tag + ".json")).rename(s.dir / (tag + ".bad.json"))
            s.record("invalid", ok=True, detail="%s: camera %s car %s" % (tag, c["real"], c["car"][:3]))
        if s.word(0x8009709C) or s.word(0x800967E8):           # game over / pause menu: stop (resume with SKIPDIRS)
            (s.dir / (tag + ".gameover.json")).write_text("{}")   # never retried
            s.record("gameover", ok=True, detail=tag)
            if not s.word(0x8009709C):
                raise _session.StepFailed("pause menu at %s (resume with SKIPDIRS)" % tag)
            for b_ in ("down", "down", "down", "cross"):        # Game Over menu: Film Director, Quick Replay, Save Replay, Play Again
                s.press(b_, gap=0.6)
            try:
                s.wait_for(lambda: not s.word(0x8009709C) and not s.word(0x800967E8), 40, "play again")
                s.wait_world(what="restart after %s" % tag)
            except _session.StepFailed:
                raise _session.StepFailed("game over at %s, Play Again failed (resume with SKIPDIRS)" % tag)
            s.poke32(0x8009681C, 1)
        done += 1
        if done % 20 == 0 or done < 3:
            s.record("grab", detail="%s %d/%d (%.0fs) cam %s dist %d polys %d" % (tag, k + 1, len(POSES), time.time() - t0,
                                                                              c["real"], c["dist"], n))
        if not s.alive(0.2):
            raise _session.StepFailed("game died at %s" % tag)
    wpoke(s, CAMMAX, 1600)
    s.check("alive", s.alive())
