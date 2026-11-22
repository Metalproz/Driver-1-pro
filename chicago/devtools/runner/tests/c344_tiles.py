"""C344 / C346 ground-tile draw order (Infrastructure #111, user probe 48: 'tiles in driver 2 maps render over the car even though
the car drives over it' + 'tiles glitch through others in long turns / through tilted walls').

Take a Ride CITY (NIGHT=1), optional car=N (CAR), then per point: hop + pose (Session.pose: world loaded, landed), still car, one GPU
frame (psx_gpu_frame: every prim in draw order with verts / src / ot) analysed in-process by c344_cover.analyse (the player car's
prims vs every ground-tile prim drawn after them over the car's pixels). Writes points.json (one row per point / heading);
frames/<tag>.json and a screenshot only when KEEP=all or the point fails (FAILPX).
Env: CITY, NIGHT, PROBE ('d2 cities 49'), POINTS="x,z[,hdeg];..." (Driver 1 units) or POINTFILE (json [[x, z, hdeg|null], ...]),
HEADS (headings per point, default 1 = the given / 0), MAXPTS, HOPS (1), CAR (list entry, 0 = own), FAILPX (default 40),
C344_KEEP (fail|all|none), START_D2="x,z" (the level starts there: Driver 2 units), C344_PATCH=1 (test aid before the generate
window: exe group c344's words poked at the city list), C344_W="R,G,D" (gate words W1 / W2 poked after the start; the plugin's
CHI_C344 writes them once built), C344_AB=1 (every view twice: gate off, then on). points.jsonl rows: over (car px painted by
ground tiles), tile_over_obj (frame px where a ground tile paints over an earlier object prim: walls / embankments), cam (camera
words + car corners, for c344_sim.py's calibration). Read-only besides the pose / invincibility / gate words."""
import json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
import importlib.util
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 49")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
_spec2 = importlib.util.spec_from_file_location("c344_cover_mod", str(Path(__file__).with_name("c344_cover.py")))
cv = importlib.util.module_from_spec(_spec2); _spec2.loader.exec_module(cv)
TOOLS = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools"
CITY = os.environ.get("CITY", "chicago").lower()
NIGHT = os.environ.get("NIGHT") == "1"
sw.CITY, sw.NIGHT = CITY, NIGHT
_pr = json.load(open(Path(__file__).resolve().parents[4] / "probes.json", encoding="utf-8"))
_pe = _pr.get(os.environ["PROBE"]) or {}
ENV = _session.probe_env(os.environ["PROBE"])
SESSION = dict(day=os.path.basename(_pe.get("lev", "var_m49_chi_day.lev")), night=os.path.basename(_pe.get("night", "var_m49_chi_night.lev")),
               s4=True, dev_mode=True, env=ENV, copy="infra111", port=4440, build="build-wip")
if os.environ.get("START_D2"):                           # the level STARTS at this Driver 2 point (no hops to the first point)
    _sx, _sz = [int(v) for v in os.environ["START_D2"].split(",")[:2]]
    if CITY == "chicago":
        SESSION["start"] = (_sx, _sz)
    else:
        ENV["CHI_START_" + sw.CITYKEY[CITY]] = "%d,%d,0" % (_sx, _sz)
sw.SESSION = SESSION
sw.ENV = ENV
FAILPX = int(os.environ.get("FAILPX", "40"))
KEEP = os.environ.get("C344_KEEP", "fail")


def frames(s, n):
    f0 = s.word(0x800970D8); t = time.time()
    while s.word(0x800970D8) < f0 + n and time.time() - t < 10:
        time.sleep(0.005)


def points():
    if os.environ.get("POINTFILE"):
        return [tuple(p) for p in json.load(open(os.environ["POINTFILE"]))]
    pts = []
    for q in filter(None, os.environ.get("POINTS", "").split(";")):
        v = [int(t) for t in q.split(",") if t.strip()]
        pts.append((v[0], v[1], v[2] if len(v) > 2 else None))
    return pts


def c344_pokes(s):
    """test aid before the generate window: exe group c344's words poked once the city list shows (no 3D drawn then)."""
    sys.path.insert(0, str(dt.CHI))
    import exe_patches as ep
    pat = ep.c344_patches(str(Path(dt.CHI).parents[1] / "disc" / "SLUS_008.42.orig"), force=True)
    wl = s.wait_city_list

    def wait_then_patch(*a, **k):
        r = wl(*a, **k)
        for adr, _o, new, _n in pat:
            for kk, bb in enumerate(new.to_bytes(4, "little")):
                s.d.cmd("write_ram", addr="0x%08X" % (adr + kk), val=bb)
        s.record("patch", detail="(city list) c344: %d words" % len(pat))
        s.wait_city_list = wl
        return r
    s.wait_city_list = wait_then_patch


def poke_sure(s, a, v, secs=3.0):
    """write_ram is applied asynchronously (an immediate readback can still show the old bytes): poke, then wait until the
    word reads back (re-poke once a second)."""
    t0 = time.time(); last = 0
    while time.time() - t0 < secs:
        if time.time() - last > 1.0:
            for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
                s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)
            last = time.time()
        if s.word(a) == v & 0xFFFFFFFF:
            return True
        time.sleep(0.02)
    s.record("poke", ok=False, detail="%08X != %08X" % (a, v))
    return False


def set_w(s, off=False):
    """C344_W="R,G,D": the gate word WP 0x800939DC = R | G << 9 | D << 18 (zero block; until the plugin writes it); off: 0."""
    ab = os.environ.get("CHI_C344_ABFILE")
    if ab:                                                # plugin build (CHI_C344=1): the file switches WP off while it exists
        if off:
            open(ab, "w").close()
        elif os.path.exists(ab):
            os.remove(ab)
        t0 = time.time()
        while time.time() - t0 < 3.0 and (s.word(0x800939DC) != 0) == off:
            time.sleep(0.03)
        return
    v = [int(x) for x in os.environ.get("C344_W", "").split(",") if x.strip()]
    if v or off:
        wp = 0 if off else (v[0] & 0x1FF) | ((v[1] & 0x1FF) << 9) | (((v[2] if len(v) > 2 else v[0]) & 0x1FF) << 18)
        poke_sure(s, 0x800939DC, wp)


def grab(s, g, structs):
    """one GPU frame + the primitive-pointer trace of its build -> (analysis, dump) or (None, error)"""
    try:
        with g.DebugConn(port=s.port) as cn:
            dump = g.capture(cn)
    except Exception as ex:
        return None, str(ex)[:160]
    trace = []
    f1 = int(dump.get("frame") or 0)
    try:                                                  # the newest 2048 pointer writes up to the dumped frame (2-3 builds)
        trace = s.d.cmd("wtrace_dump", count=2048, frame_lo=f1 - 16, frame_hi=f1, newest=1, addr_lo="0x%08X" % structs[0],
                        addr_hi="0x%08X" % (structs[-1] + 4)).get("entries", [])
    except Exception as ex:
        s.record("trace", ok=False, detail=str(ex)[:120])
    dump["c344_trace"] = trace
    return cv.analyse_dump(dump), dump


def run(s):
    car = os.environ.get("CAR")
    if os.environ.get("C344_PATCH") == "1":
        c344_pokes(s)
    s.menu("take_a_ride/%s%s%s" % (CITY, "/night" if NIGHT else "", "/car=%s" % car if car else ""))
    s.wait_world(what="start %s" % CITY)
    s.poke32(0x8009681C, 1)                              # invincibility: no wrecks while posed
    set_w(s)
    sys.path.insert(0, str(TOOLS))
    import psx_gpu_frame as g
    fr = s.dir / "frames"; fr.mkdir(exist_ok=True)
    pts = points()[:int(os.environ.get("MAXPTS", "100000"))]
    heads = int(os.environ.get("HEADS", "1"))
    p0 = s.pos()
    if not pts:
        pts = [(p0[0], p0[2], None)]
    s.record("points", detail="%d points x %d headings, car model %d" % (len(pts), heads, s.ram(0x8009B0A4 + 0x1, 1)[0]))
    out = s.dir / "points.jsonl"
    nfail = 0
    structs = set()
    for _ in range(6):                                   # the two primitive-buffer structs (*0x80097530 alternates per frame)
        structs.add(s.word(0x80097530)); frames(s, 1)
    structs = sorted(a & 0x1FFFFFFF for a in structs)
    s.d.cmd("wtrace_range", lo="0x%08X" % structs[0], hi="0x%08X" % (structs[0] + 4))
    for a in structs[1:]:
        s.d.cmd("wtrace_add", lo="0x%08X" % a, hi="0x%08X" % (a + 4))
    s.record("structs", detail=" ".join("%08X" % a for a in structs))
    if os.environ.get("C344_WATCH") == "1":               # debug aid: who writes the gate words
        s.d.cmd("wtrace_add", lo="0x000939DC", hi="0x000939E0")
    for i, (x, z, hd) in enumerate(pts):
        for h in range(heads):
            hdeg = ((hd or 0) + 360.0 * h / heads) % 360
            tag = "p%04d_h%d" % (i, h)
            try:
                if h == 0 and os.environ.get("HOPS", "1") == "1":
                    sw.walk_to(s, x, z)
                if h == 0:
                    s.pose(x, z, math.radians(hdeg), settle=0.5)
                else:
                    pp = s.pos(); s._write_pose(pp[0], pp[1], pp[2], math.radians(hdeg)); time.sleep(1.0)
                sw.unsink(s)
                frames(s, 6)
            except _session.StepFailed as e:
                with open(out, "a") as f:
                    f.write(json.dumps(dict(i=i, h=h, x=x, z=z, fail=str(e)[:160])) + "\n")
                if s.p.poll() is not None:
                    return
                break
            pos = s.pos()
            variants = [("", None)]
            if os.environ.get("C344_AB") == "1":         # the same view with the gate words off, then on (C344_W)
                variants = [("_off", (0, 0)), ("_on", None)]
            for suf, wv in variants:
                if os.environ.get("C344_AB") == "1":
                    set_w(s, off=wv is not None)
                    frames(s, 4)
                wgate = [s.word(0x800939DC)]
                if os.environ.get("C344_WATCH") == "1":
                    ws = s.d.cmd("wtrace_dump", count=12, newest=1, addr_lo="0x000939DC", addr_hi="0x000939E0").get("entries", [])
                    s.record("watch", detail=" ".join("%s:%s pc %s ra %s f%s" % (e["addr"][-4:], e["new"], e["pc"], e["ra"], e["frame"]) for e in ws)[:900])
                r, dump = grab(s, g, structs)
                if r is None:
                    with open(out, "a") as f:
                        f.write(json.dumps(dict(i=i, h=h, x=x, z=z, frame_err=dump)) + "\n")
                    continue
                cam = dict(m=list(struct.unpack("<9h", s.ram(0x800BBE84, 18))), t=list(struct.unpack("<3i", s.ram(0x800BBE84 + 20, 12))),
                           p=list(struct.unpack("<3i", s.ram(0x8009D768, 12))), car=list(struct.unpack("<9h", s.ram(0x8009B0A4 + 4, 18))),
                           corners=[list(struct.unpack_from("<3i", s.ram(0x8009B0A4 + 0x88 + 0x10 * k, 12))) for k in range(4)])
                e = dict(i=i, h=h, tag=tag + suf, want=(x, z, hdeg), pos=list(pos), region=s.word(_session.REGION), cam=cam, w=["%08X" % v for v in wgate], **r)
                bad = r.get("over", 0) >= FAILPX
                nfail += bad
                if KEEP == "all" or (bad and KEEP == "fail"):
                    (fr / (tag + suf + ".json")).write_text(json.dumps(dump))
                    s.screenshot(tag + suf)
                with open(out, "a") as f:
                    f.write(json.dumps(e) + "\n")
                s.record("point", ok=True, detail="%s%s (%d, %d) h %.0f: car px %s over %s %s" % (
                    tag, suf, pos[0], pos[2], hdeg, r.get("car_px"), r.get("over"), r.get("top", "")[:80]))
    s._release_pose()
    s.record("summary", detail="%d failing views (>= %d px)" % (nfail, FAILPX))
