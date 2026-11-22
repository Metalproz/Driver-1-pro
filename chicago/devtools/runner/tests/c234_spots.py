"""C234 (Infrastructure #59): hole check at chosen spots WITHOUT teleports - the level STARTS there (package start,
cityprofile CHI_START_<CITY>), so regions, cells, areas and textures are loaded the way a level start loads them (the
c234_sweep teleport hops can leave stale region slots: whole ground missing, a test artefact).

SPOTS="city:x,z[,x,z...];city:x,z" (Driver 1 units, one spot per city: the package has one start per city), HEADINGS (4).
Per city: Take a Ride, world loaded, magenta background clear (c234_sweep.set_magenta), the car turned in place to each
heading (pose at its own position), one screenshot each, magenta pixels below / above the middle row. Writes spots.json.
Package = PROBE env (default 'd2 cities 43') + shell CHI_* (e.g. CHI_RIO_DAY=<test level>, DAY=<Chicago day level>).
"""
import importlib.util, json, math, os, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 43")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
import sys
sys.path.insert(0, str(dt.CHI))
import cityprofile                                             # noqa: E402

KEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
SPOTS = []
for part in filter(None, os.environ.get("SPOTS", "").split(";")):
    city, xz = part.split(":")
    v = [int(t) for t in xz.split(",")]
    SPOTS.append((city.strip().lower(), v[0], v[1]))
for city, x, z in SPOTS:                                       # Driver 1 -> Driver 2 units (worldscale.to_d2 per city)
    c = cityprofile.PROFILES[KEY[city]].centre_d2
    ox, oz = -round(c[0] * 1.32), -round(c[1] * 1.32)
    os.environ["CHI_START_" + KEY[city]] = "%d,%d,0" % (round((x - ox) / 1.32), round((z - oz) / 1.32))
    if city == "chicago":                                      # Chicago: the Session's package start (dt.prepare CHI_START)
        _CHI_START = (round((x - ox) / 1.32), round((z - oz) / 1.32))
ENV = _session.probe_env()
ENV.update({k: v for k, v in os.environ.items() if k.startswith("CHI_START")})
HEADINGS = int(os.environ.get("HEADINGS", "4"))
SESSION = dict(day=os.environ.get("DAY", "var_polish_chi13_day.lev"), night=os.environ.get("NIGHTLEV", "var_polish_chi13_night.lev"),
               s4=True, dev_mode=True, env=ENV, start=globals().get("_CHI_START"))


def run(s):
    res = []
    for k, (city, x, z) in enumerate(SPOTS[:1]):              # one city per session (one package start)
        s.menu("take_a_ride/%s" % city)
        s.wait_world(what="start %s" % city)
        s.poke32(0x8009681C, 1)
        sw.set_magenta(s)
        p = s.pos()
        tags = [("base", "")] + [tuple(kv.split("=", 1)) for kv in os.environ.get("POKES", "").split(";") if kv]   # test aid
        runs = [(tag, spec, h, l) for tag, spec in tags for l in [int(v) for v in os.environ.get("LIFTS", "0").split(",")]
                for h in range(HEADINGS)]
        done_tags = set()
        for tag, spec, h, lift in runs:
            if tag not in done_tags:
                done_tags.add(tag)
                for aw in [q for q in spec.split("+") if ":" in q]:
                    a_, w_ = aw.split(":")
                    for kk, bb in enumerate(int(w_, 16).to_bytes(4, "little")):
                        s.d.cmd("write_ram", addr="0x%08X" % (int(a_, 16) + kk), val=bb)
            s._write_pose(p[0], p[1] + lift, p[2], 2 * math.pi * h / HEADINGS)
            time.sleep(1.5)
            sw.unsink(s); sw.ensure_magenta(s); time.sleep(0.3)
            path = s.screenshot("%s_%s_h%d%s" % (city, tag, h, "_l%d" % lift if lift else ""))
            lo, hi, _ = sw.magenta(path)
            if os.environ.get("RAMDUMP") == "1":          # #72: main RAM after the shot (offline ray cast of the holes)
                Path(str(path)).with_suffix(".ram").write_bytes(s.ram(0x80000000, 0x200000))
                try:                                       # cell objects (S4: mod memory 0x9F002000, 512 KB)
                    Path(str(path)).with_suffix(".cell").write_bytes(s.ram(0x9F002000, 0x80000))
                except Exception as e_:
                    s.record("cell dump", ok=False, detail=str(e_)[:120])
            if os.environ.get("CAPTURE") == "1":          # #72: GP0 stream of this frame (psxrecomp tools/gpu_frame_capture.py)
                import subprocess
                tools = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"
                subprocess.run([sys.executable, str(tools / "gpu_frame_capture.py"), "--port", str(s.port), "--tag",
                                Path(str(path)).stem, "--out", str(s.dir / "frames"), "--no-shot", "--frames", "2"], timeout=300)
            res.append(dict(city=city, x=p[0], z=p[2], want=(x, z), h=h, lift=lift, tag=tag, lo=lo, hi=hi, region=s.word(_session.REGION),
                            area=s.word(_session.AREA)))
            s.record("spot", detail="%s %s (%d, %d) h%d lift %d: magenta %d / %d" % (city, tag, p[0], p[2], h, lift, lo, hi))
        s._release_pose()
    (s.dir / "spots.json").write_text(json.dumps(res))
