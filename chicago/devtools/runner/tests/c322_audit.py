"""C322 (Infrastructure #107): Driver 2 fidelity drive audit, our side. One city + time of day per session; per spot of
devtest/c322/spots.json (Driver 2 units + D2 direction, 0 = +z): hop + pose there (Session.pose: world loaded, area ensured),
still shot <city>_<name>_<tod>_still.png, then hold throttle only (no steering, = REDRIVER2's R2_ACCEL reference of
devtest/c322/r2drive.py) for DRIVEF vblanks (480) sampling the car (pos, damage, drowning) and an end shot; the car is held at the spot
for the still shot and released right before the drive.
The level STARTS at the first spot (package start). Env: CITY, NIGHT=1, NAMES=a,b (subset, in this order), DRIVE (6 s),
MAGENTA=1 (background clear magenta: undrawn pixels counted), PROBE (default 'd2 cities 49'), DAY / NIGHTLEV (Chicago).
Writes audit.json. Reference pairs: devtest/c322/r2/<city>_<name>_<tod>_{still,end}.png + _trace.json."""
import importlib.util, json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 49")
sys.path.insert(0, str(dt.CHI))
import cityprofile                                             # noqa: E402
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
CITY = os.environ.get("CITY", "chicago").lower()
NIGHT = os.environ.get("NIGHT") == "1"
TOD = "night" if NIGHT else "day"
ALL = json.load(open(dt.TEST / "c322" / "spots.json"))[CITY]
_want = [n for n in os.environ.get("NAMES", "").split(",") if n]
SPOTS = [s for n in _want for s in ALL if s["name"] == n] if _want else ALL
_c = cityprofile.PROFILES[KEY[CITY]].centre_d2
OX, OZ = -round(_c[0] * 1.32), -round(_c[1] * 1.32)


def d1(x, z):
    return round(x * 1.32) + OX, round(z * 1.32) + OZ


_s0 = SPOTS[0]
if CITY != "chicago":
    os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,%d" % (_s0["x"], _s0["z"], _s0["dir"])
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START")})
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"),
               s4=True, dev_mode=False, env=ENV, start=(_s0["x"], _s0["z"]) if CITY == "chicago" else None)
DRIVE = float(os.environ.get("DRIVE", "6"))
STEP = int(os.environ.get("HOPSTEP", "40000"))
DAMAGE, PAUSE = 0x8009B220, 0x800967E8


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def car_state(s):
    x, y, z = s.pos()
    return x, y, z, s.word(DAMAGE) & 0xFFFF, s.word(0x80097004), s.word(0x800970DC)


def hop(s, x, z):
    """hold the car along the line in STEP hops (above any water), each hop's regions loaded (C234 walk_to)."""
    p = s.pos()
    n = int(max(abs(x - p[0]), abs(z - p[2])) // STEP)
    hy = max(p[1], 2500)
    for j in range(1, n + 1):
        s._write_pose(p[0] + (x - p[0]) * j // (n + 1), hy, p[2] + (z - p[2]) * j // (n + 1), 0.0)
        time.sleep(0.8)
        s.wait_world(stable_s=1.0, what="hop %d/%d" % (j, n))
        sw.unsink(s)


def drive_straight(s, secs):
    """throttle only until DRIVEF frames (vblanks, 60 / s; 480 = REDRIVER2's 240 game frames = 8 s) have passed (wall cap
    secs x 10); 3 debug calls per sample (car record, drowning word, frame)."""
    rows, t = [], time.time()
    f0 = s.d.frame() or 0
    want = int(os.environ.get("DRIVEF", "480"))
    m = 0xFFFF & ~(1 << dt.BTN["cross"])
    s.d.cmd("set_input", buttons="0x%04X" % m)
    turn = int(os.environ.get("TURN", "0"))                   # C332 grip test: TURN=N = hold right too from N vblanks on
    while time.time() - t < secs * 10:
        if turn and (s.d.frame() or 0) - f0 >= turn and not m & 0x8000_0000:
            m = (m & ~(1 << dt.BTN["right"])) | 0x8000_0000
            s.d.cmd("set_input", buttons="0x%04X" % (m & 0xFFFF))
        x, y, z, _h, dmg = s.car(0)
        f = s.d.frame() or 0
        dc = s.word(0x80097004)
        rows.append([round(time.time() - t, 2), x, y, z, dmg, dc, 0, f - f0])
        if dc != 25:                                          # drowning started: recorded, then reset (no Game Over)
            sw.unsink(s)
        if f - f0 >= want:
            break
        time.sleep(0.1)
    s.release()
    return rows


def zero_vel(s):
    """player car linear velocity +0x40 / +0x44 / +0x48 and spin +0x4C..+0x54 (NOTES: +0x40 / +0x48 velocity, +0x50 yaw spin)"""
    for off in range(0x40, 0x58, 4):
        for k in range(4):
            s.d.cmd("write_ram", addr="0x%08X" % (_session.CARS + off + k), val=0)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what="%s start" % CITY)
    s.poke32(0x8009681C, 1)                                   # invincibility (test aid): no wreck ends the session
    if os.environ.get("MAGENTA", "1") == "1":
        sw.set_magenta(s)
    res = []
    for k, sp in enumerate(SPOTS):
        if s.word(PAUSE):                                     # pause / game-over menu up: try to resume once, else stop
            s.press("start", gap=1.0)
            if s.word(PAUSE):
                s.record("menu up", ok=False, detail="pause / game-over menu before %s: session ends" % sp["name"])
                break
        x, z = d1(sp["x"], sp["z"])
        head = sp["dir"] * 2 * math.pi / 4096
        tag = "%s_%s_%s" % (CITY, sp["name"], TOD)
        r = dict(name=sp["name"], cat=sp["cat"], d2=(sp["x"], sp["z"], sp["dir"]), d1=(x, z))
        try:
            if k:
                hop(s, x, z)
            # pose height = the spot's Driver 2 ground (spots.json 'surface' '..., y N') + 150: a drop from the hop height
            # lands on whatever surface is highest there (roofs / upper planes), not the street the reference stands on
            import re as _re
            _m = _re.search(r"y (-?\d+)", sp.get("surface", ""))
            gy = round(int(_m.group(1)) * 1.32) + 150 if _m else 300
            zero_vel(s)                                       # the car is held: the pose keeps its old velocity, which
            s.pose(x, z, head, y=gy, settle=1.5)               # session.pose's 1.5 s ground check would roll on (~850)
            zero_vel(s)
            sw.unsink(s)
            s.d.cmd("set_input", buttons="0xFFFF")
            # hold the car at the exact spot (landed height) for the still shot and release right before the drive: a
            # released car moved ~850 back during a settle at 5 / 14 Havana spots (cause unknown, analyst4)
            hy = s.pos()[1]
            s._write_pose(x, hy if abs(hy - gy) < 300 else gy, z, head)    # a mid-air / bounced read: the spot's ground
            time.sleep(float(os.environ.get("SETTLE", "2.5")))
            if os.environ.get("MAGENTA", "1") == "1":
                sw.ensure_magenta(s)
            p = s.screenshot(tag + "_still")
            r["mag_still"] = sw.magenta(p)[:2]
            r["pose"] = list(s.pos())
            r["region"] = s.word(_session.REGION)
            zero_vel(s)
            s._release_pose()
            r["drive"] = drive_straight(s, DRIVE)
            p = s.screenshot(tag + "_end")
            r["mag_end"] = sw.magenta(p)[:2]
            sw.unsink(s)
            s.poke32(DAMAGE, 0)
        except Exception as e:                                # a failed pose / load: record, go on
            r["error"] = "%s: %s" % (type(e).__name__, str(e)[:200])
            s.release()
            try:
                s._release_pose()
            except Exception:
                pass
        s.record("spot", ok="error" not in r, detail="%s %s" % (tag, r.get("error", "mag %s" % (r.get("mag_still"),))))
        res.append(r)
        (s.dir / "audit.json").write_text(json.dumps(res))
