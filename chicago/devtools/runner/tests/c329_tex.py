"""C329 / C334 (#106): upper-storey texture quality at a few spots, A/B between levels. CITY (chicago|havana|vegas|rio),
SPOTS="name:x,z;name:x,z" (Driver 2 units; the level STARTS at the first, the others are posed to), HEADS="0,90,180,270"
(degrees; chase camera), LEV=<work level> (the city's day level; default the probe's). Screenshots <name>_h<deg>.png after
the world is drawn. Package = PROBE env + shell CHI_* (CHI_XD_LEVELS=0 for levels without an _xd pair)."""
import math, os, time
from runner import session as _session

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
SCALE = 1.32                                  # worldscale.SCALE (D2 -> D1)
CITY = os.environ.get("CITY", "chicago").lower()
SPOTS = [(s.split(":")[0], tuple(int(t) for t in s.split(":")[1].split(",")[:2]))
         for s in os.environ.get("SPOTS", "grant:6905,-222241").split(";")]
HEADS = [int(h) for h in os.environ.get("HEADS", "0,90,180,270").split(",")]
X, Z = SPOTS[0][1]
os.environ.setdefault("PROBE", "d2 cities 49")
os.environ.setdefault("CHI_XD_LEVELS", "0")
if CITY != "chicago":
    os.environ["CHI_START_" + KEY[CITY]] = "%d,%d,0" % (X, Z)
    if os.environ.get("LEV"):
        os.environ["CHI_%s_DAY" % KEY[CITY]] = os.path.join(str(_session.WORK), os.environ["LEV"])
ENV = _session.probe_env()
DAY = os.environ.get("LEV", "var_m49_chi_day.lev") if CITY == "chicago" else "var_m49_chi_day.lev"
SESSION = dict(day=DAY, night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"), s4=True, dev_mode=False, env=ENV,
               start=(X, Z) if CITY == "chicago" else None)


def present_shot(s, name):
    p = s.dir / ("%s_present.png" % name)
    try:
        seq0 = int(s.d.cmd("present_shot_seq").get("seq", 0))
        s.d.cmd("present_shot", path=str(p))
        t0 = time.time()
        while time.time() - t0 < 5 and int(s.d.cmd("present_shot_seq").get("seq", 0)) == seq0:
            time.sleep(0.1)
    except Exception as e:
        s.record("present_shot", ok=False, detail=str(e)[:160]); return None
    s.record("present_shot", ok=p.exists(), detail=p.name)
    return p


def run(s):
    if os.environ.get("MENU_SHOT") == "1":       # C334: a static frame (main menu) for renderer A/B between builds
        s.fe_settle()
        time.sleep(2.0)
        s.screenshot("menu")
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if os.environ.get("NIGHT") == "1" else ""))
    s.wait_world(what="%s start" % CITY)
    time.sleep(float(os.environ.get("SETTLE", "2")))
    x0, y0, z0 = s.pos()
    ox, oz = x0 - round(X * SCALE), z0 - round(Z * SCALE)      # this city's D2 -> D1 offset, from the start point
    s.record("start", detail="D1 %d %d %d area %d" % (x0, y0, z0, s.word(0x800972C0)))
    for name, (dx, dz) in SPOTS:
        x, z = round(dx * SCALE) + ox, round(dz * SCALE) + oz
        for h in HEADS:
            s.pose(x, z, math.radians(h), y=y0 if (x, z) == (x0, z0) else None, settle=1.0)
            time.sleep(float(os.environ.get("SHOT_WAIT", "1.5")))
            s.screenshot("%s_h%03d" % (name, h))
            if os.environ.get("PRESENT") == "1":    # C334: the composed frame at the internal resolution (GL / Vulkan)
                present_shot(s, "%s_h%03d" % (name, h))
            if os.environ.get("PERF") == "1":       # C334: real-time speed (VBlanks per wall second) + game FPS
                v0, t0 = s.word(0x80095250), time.time()
                fps, _pk = s.perf(float(os.environ.get("PERF_S", "8")))
                rt = ((s.word(0x80095250) - v0) & 0xFFFFFFFF) / max(0.001, time.time() - t0) / 59.94 * 100.0
                s.record("perf", detail="%s_h%03d fps %.1f realtime %.1f %%" % (name, h, fps, rt), fps=fps, rt=rt)
