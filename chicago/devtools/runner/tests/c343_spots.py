"""C342 / C343 (Infrastructure #110, 11.11.; user probe 48 snapshots 155249 / 155354 / 155503, Pro Take a Ride Miami): walk
(hops held 2500 up, c234_sweep.walk_to) to each spot, pose the car on the ground facing HDG, let the chase camera settle,
then per spot: the normal frame (s<k>.png), optionally a magenta-clear frame (MAG=1: s<k>m.png + px above / below the middle)
and a GP0 frame dump (GPU=1: s<k>.gpu.json via psxrecomp/tools/psx_gpu_frame) + camera / car words (spots.json).
Env: CITY (miami), NIGHT=1, SPOTS "x,z,hdg_deg[,y][;...]" (Driver 1 units, heading = atan2(dx, dz)), SETTLE (3 s),
RUNNER_XDRAW=1 (Extra draw), PROBE (probe env, default 'd2 cities 49'); A/B via shell CHI_* (CHI_C277=0 = classic Miami)."""
import importlib.util, json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 49")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)

CITY = os.environ.get("CITY", "miami").lower()
NIGHT = os.environ.get("NIGHT") == "1"
SPOTS = [tuple(float(v) for v in q.split(",")) for q in os.environ.get(
    "SPOTS", "4804,443929,110;-58508,421164,-107;-86327,439915,168").split(";") if q.strip()]
SETTLE = float(os.environ.get("SETTLE", "3"))
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"),
               s4=True, dev_mode=True, env=_session.probe_env())
CAM, RCAM = 0x8009D768, 0x8008A8F0


def gpu_dump(s, path):
    tools = dt.APP / "psxrecomp" / "tools"
    if str(tools) not in sys.path:
        sys.path.insert(0, str(tools))
    import psx_gpu_frame as pg
    with pg.DebugConn(port=s.port) as c:
        d = pg.capture(c)
    pg.save_dump(d, str(path))
    return d["frame"], len(d["prims"])


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what="start")
    s.poke32(0x8009681C, 1)                               # invincibility: no wrecks while posed
    out = []
    for k, sp in enumerate(SPOTS):
        x, z, h = int(sp[0]), int(sp[1]), math.radians(sp[2])
        y = int(sp[3]) if len(sp) > 3 else None
        sw.walk_to(s, x, z)
        area_ok = True
        try:
            s.pose(x, z, h, y=y if y is not None else 2500, settle=1.5)
        except _session.StepFailed:                       # Miami: an area the teleport cannot force (c277_decks' note);
            area_ok = False                               # same teleports in A and B -> same state, comparable
            s._release_pose(); time.sleep(1.5)
            s._write_pose(x, s.pos()[1], z, h); time.sleep(1.0); s.wait_world(what="re-pose"); s._release_pose()
        s.unsink()
        time.sleep(SETTLE)
        sw.unsink(s)
        rec = dict(k=k, spot=sp, area_ok=area_ok, pos=s.pos(), cam=struct.unpack("<3i", s.ram(CAM, 12)), rcam=struct.unpack("<3i", s.ram(RCAM, 12)),
                   region=s.word(_session.REGION), area=s.word(_session.AREA), deck="%08x" % s.word(0x800939EC),
                   xtb=(s.word(0x80093410), s.word(0x80093414)), xr=s.word(0x80093404))
        if os.environ.get("NOCARS") == "1":              # A/B aid: car draw list limit 0 (exe c300's XCAR = 27000 ^ 0; Extra draw OFF,
            s.poke32(0x800939C8, 27000); time.sleep(0.5)  # else the plugin rewrites it): no car / shadow drawn
        s.screenshot("s%02d" % k)
        if os.environ.get("NOCARS") == "1":
            s.poke32(0x800939C8, 0)
        if os.environ.get("GPU") == "1":
            rec["gpu"] = gpu_dump(s, s.dir / ("s%02d.gpu.json" % k))
        if os.environ.get("MAG") == "1":
            old = [s.word(e + 0x18) for e in sw.DRAWENV]
            for e in sw.DRAWENV:
                s.poke32(e + 0x18, sw.MAGENTA_WORD)
            time.sleep(0.4)
            p = s.dir / ("s%02dm.png" % k)
            s.d.shot(str(p))
            below, above, tot = sw.magenta(p)
            rec["magenta"] = dict(above=above, below=below)
            for e, v in zip(sw.DRAWENV, old):
                s.poke32(e + 0x18, v)
        out.append(rec)
        s.record("spot", detail=json.dumps(rec))
    (s.dir / "spots.json").write_text(json.dumps(out, indent=1))
