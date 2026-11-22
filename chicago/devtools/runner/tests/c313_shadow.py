"""C313 car shadow survey (Infrastructure #101, user probe 46 review 10.11.: 'the shadow of the cars seems weird under it. it
doesn't fully or properly render in. make sure it works in every area and the shadow doesn't hide under the ground').

Take a Ride CITY (NIGHT=1), then per point: hop + pose (Session.pose: world loaded, landed), still car, one screenshot and one
GPU frame (psx_gpu_frame: every prim in draw order with verts / tpage / clut / src / ot). Driver 1's car shadow = the static
PolyFT4 at 0x800A216C + buffer x 1000 + car x 0x28 (FUN_8002ADEC; Driver 1's SF-hill path FUN_8002A808 splits it into 8
pieces in the primitive buffer). Analysis (offline, c313_cover.py): the shadow's pixels, which later prims paint over them.
Writes shadow.json (point, pose, corners, SHD, shadow prim words) + frames/<tag>.json.
Env: CITY (chicago), NIGHT, PROBE ('d2 cities 46'), POINTS="x,z,hdeg;..." (Driver 1 units) or AUTO=N road tiles of the
level by height class (ground / raised / sunken, SEED), MAXPTS, HOPS (1: walk_to hops between points), SHOTONLY=1 (no GPU
frame). Read-only besides the pose / invincibility words."""
import json, math, os, random, struct, sys, time
from pathlib import Path
from runner import session as _session
import importlib.util
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 46")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
TOOLS = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"
CITY = os.environ.get("CITY", "chicago").lower()
NIGHT = os.environ.get("NIGHT") == "1"
sw.CITY, sw.NIGHT = CITY, NIGHT
_pr = json.load(open(Path(__file__).resolve().parents[4] / "probes.json", encoding="utf-8"))
_pe = _pr.get(os.environ["PROBE"]) or {}
ENV = _session.probe_env(os.environ["PROBE"])
SESSION = dict(day=os.path.basename(_pe.get("lev", "var_m46_chi_day.lev")), night=os.path.basename(_pe.get("night", "var_m46_chi_night.lev")),
               s4=True, dev_mode=True, env=ENV)
sw.SESSION = SESSION
sw.ENV = ENV
P0 = 0x8009B0A4


def auto_points(n, seed):
    """road-flag (0x2000) objects of the level, split by height (object y DOWN: raised < -300, sunken > 300), n spread over
    the classes (raised / sunken first: bridges, decks, trenches, ramps), random within a class"""
    sys.path.insert(0, str(dt.CHI))
    import d1cells
    lev = sw.level_path()
    levo, hdr, sp, strad, regions = d1cells.extract(lev)
    objs, refs, _ = d1cells.unique_objects(hdr, sp, strad, regions)
    old = sw.GRID; sw.GRID = 1
    try:
        road = set(sw.grid_points(lev))
    finally:
        sw.GRID = old
    cls = {"raised": [], "sunken": [], "ground": []}
    for o in objs.values():
        if (o.x, o.z) not in road:
            continue
        y = getattr(o, "y", 0)
        cls["raised" if y < -300 else "sunken" if y > 300 else "ground"].append((o.x, o.z, -y))
    rnd = random.Random(seed)
    out, k = [], 0
    order = ["raised", "ground", "sunken"]
    while len(out) < n and any(cls.values()):
        c = order[k % 3]; k += 1
        if cls[c]:
            x, z, y = cls[c].pop(rnd.randrange(len(cls[c])))
            out.append((x, z, rnd.choice((0, 90, 180, 270)), c, y))
    if os.environ.get("NN", "1") == "1":                 # nearest-neighbour walk from the level start (fewer hops)
        cur, left, o2 = START_XZ[0], list(out), []
        while left:
            j = min(range(len(left)), key=lambda q: (left[q][0] - cur[0]) ** 2 + (left[q][1] - cur[1]) ** 2)
            cur = left.pop(j)[:2]; o2.append(next(p for p in out if p[:2] == cur))
        out = o2
    return out


START_XZ = [(0, 0)]


def frames(s, n):
    f0 = s.word(0x800970D8); t = time.time()
    while s.word(0x800970D8) < f0 + n and time.time() - t < 10:
        time.sleep(0.005)


def shadow_words(s):
    out = {}
    for b in (0, 1):
        a = 0x800A216C + 1000 * b
        out["buf%d" % b] = ["%08X" % w for w in struct.unpack("<10I", s.ram(a, 40))]
    return out


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what="start %s" % CITY)
    s.poke32(0x8009681C, 1)                              # invincibility: no wrecks while posed
    p0 = s.pos()
    if os.environ.get("POINTS"):
        pts = []
        for q in os.environ["POINTS"].split(";"):
            v = [int(t) for t in q.split(",") if t.strip()]
            pts.append((v[0], v[1], v[2] if len(v) > 2 else 0, "given", None))
    elif os.environ.get("AUTO"):
        START_XZ[0] = (p0[0], p0[2])
        pts = auto_points(int(os.environ["AUTO"]), int(os.environ.get("SEED", "1")))
    else:
        pts = [(p0[0], p0[2], None, "start", None)]
    if os.environ.get("START") == "1" and pts and pts[0][3] != "start":   # the level start first (no pose)
        pts = [(p0[0], p0[2], None, "start", None)] + pts
    pts = pts[:int(os.environ.get("MAXPTS", "1000"))]
    s.record("points", detail="%d points: %s" % (len(pts), ", ".join(p[3] for p in pts)[:200]))
    sys.path.insert(0, str(TOOLS))
    import psx_gpu_frame as g
    fr = s.dir / "frames"; fr.mkdir(exist_ok=True)
    res = []
    for i, (x, z, hd, c, ly) in enumerate(pts):
        try:
            if hd is not None:
                if os.environ.get("HOPS", "1") == "1":
                    sw.walk_to(s, x, z)
                s.pose(x, z, math.radians(hd), settle=0.5)
                sw.unsink(s)
            time.sleep(1.5)
        except _session.StepFailed as e:
            res.append(dict(i=i, x=x, z=z, cls=c, fail=str(e)[:160]))
            if s.p.poll() is not None:
                break
            continue
        tag = "p%02d_%s" % (i, c)
        sw.unsink(s)
        ab, off = os.environ.get("CHI_C313_ABFILE"), os.environ.get("CHI_C313_OFFFILE")
        if ab and off:                                   # one scene: C313 path / Driver 1's path / no shadow (aids, 8-vblank poll)
            for f in (ab, off):
                if os.path.exists(f): os.remove(f)
            frames(s, 16); s.screenshot(tag)
            open(ab, "w").close(); frames(s, 16); s.screenshot(tag + "_old")
            open(off, "w").close(); frames(s, 16); s.screenshot(tag + "_off")
            for f in (ab, off):
                os.remove(f)
            frames(s, 16)
        else:
            s.screenshot(tag)
        car = s.ram(P0, 0x18C)
        corners = [list(struct.unpack_from("<3i", car, 0x88 + 0x10 * k)) for k in range(4)]
        shd = [s.word(0x80093480 + 4 * k) for k in range(4)]
        e = dict(i=i, tag=tag, cls=c, lev_y=ly, want=(x, z, hd), pos=list(s.pos()), corners=corners, shd=["%08X" % w for w in shd],
                 prim=shadow_words(s), region=s.word(_session.REGION), area=s.word(_session.AREA),
                 tb=["%08X" % s.word(0x800939D0 + 4 * k) for k in range(2)], c313=["%08X" % s.word(a) for a in (0x8002B064, 0x8002B090)],
                 c320=list(s.ram(0x800BC7AC, 256)).count(23))
        if os.environ.get("SHOTONLY") != "1":
            try:
                with g.DebugConn(port=s.port) as cn:
                    dump = g.capture(cn)
                (fr / (tag + ".json")).write_text(json.dumps(dump))
                e["frame"] = dump.get("frame")
            except Exception as ex:
                e["frame_err"] = str(ex)[:160]
        res.append(e)
        s.record("point", detail="%s (%d, %d) y %d %s" % (tag, e["pos"][0], e["pos"][2], e["pos"][1], c))
    (s.dir / "shadow.json").write_text(json.dumps(res, indent=1))
