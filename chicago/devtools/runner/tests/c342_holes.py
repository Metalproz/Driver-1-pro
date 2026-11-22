"""C342 (Infrastructure #110 11.11., user probe 48 Miami 155249: "there is a hole in the distance ... make sure there are no holes
rendering in while driving around"): drive routes in a city and measure, per sample, the pixels nothing but the sky dome draws.
#96's c300_cars counted magenta (nothing drawn at all); in Driver 1 the sky dome's lower band (to ~6 degrees below the horizon)
covers undrawn ground, so the band between the far street end and the far buildings is dome, not magenta. Here every sample
takes a frame with the dome off (plugin test aid CHI_C342_NOSKYFILE: DrawSkyDome returns while that file exists) and a magenta
frame clear, and casts each magenta pixel's view ray (camera 0x8008A8F0 / matrix 0x800BBE84, H 256, OFX / OFY 256 / 120) onto
the ground plane under the car: a HOLE pixel meets the ground inside the draw range (0.9 x window radius XR x 3000), i.e. there
should be ground (or something on it) - beyond that range the dome's band is the horizon (Driver 1 and Driver 2 alike). Pixels
nearer than NEAR (3000) are counted apart (the known near-tile wedges beside / under the car, C255 / C241 class).
Points: c234_sweep's road grid of the level (GRID, START, MAXPTS), heading per point cycles 0 / 90 / 180 / 270 deg (+ HOFS);
at each point DRIVE s holding the heading (reverse when stuck), a sample every EVERY s. Env: CITY (miami frisco la ny chicago
havana vegas rio), NIGHT=1, RUNNER_XDRAW=1, KEEP (worst shots kept, 12), PROBE (default 'd2 cities 49'), LEV (level for the grid
if not the city's own). Writes holes.json (+ worst nosky / normal shot pairs), summary record."""
import importlib.util, json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 49")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)

CITY = os.environ.get("CITY", "miami").lower()
NIGHT = os.environ.get("NIGHT") == "1"
GRID = int(os.environ.get("GRID", "30000"))
START, MAXPTS = int(os.environ.get("START", "0")), int(os.environ.get("MAXPTS", "12"))
DRIVE, EVERY = float(os.environ.get("DRIVE", "6")), float(os.environ.get("EVERY", "1.0"))
NEAR, KEEP = int(os.environ.get("NEAR", "3000")), int(os.environ.get("KEEP", "12"))
HOFS = float(os.environ.get("HOFS", "0"))
SKYFILE = dt.TEST / "infra110_nosky.flag"
ENV = _session.probe_env()
ENV["CHI_C342_NOSKYFILE"] = str(SKYFILE)
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"),
               s4=True, dev_mode=True, env=ENV)
D1 = {"miami": "d1_MIAMI.lev", "frisco": "d1_FRISCO.lev", "la": "d1_LA.lev", "ny": "d1_NEWYORK.lev"}
CAM, MAT, XR = 0x8008A8F0, 0x800BBE84, 0x80093404


def level_path():
    if os.environ.get("LEV"):
        return os.environ["LEV"]
    if CITY in D1:
        if CITY == "miami" and ENV.get("CHI_C277_LEV"):
            return ENV["CHI_C277_LEV"]
        if CITY == "la" and ENV.get("CHI_LA_DAY_LEV"):
            return ENV["CHI_LA_DAY_LEV"]
        sys.path.insert(0, str(dt.CHI))
        import inputs
        return inputs.path(D1[CITY])
    if CITY == "chicago":
        return str(_session.WORK / SESSION["night" if NIGHT else "day"])
    sw.CITY = CITY; sw.NIGHT = NIGHT; sw.ENV = ENV
    return sw.level_path()


def grid(lev):
    """c234_sweep's road grid; a level whose area model blocks it cannot parse (Frisco) -> the in-memory road models only."""
    try:
        return sw.grid_points(lev)
    except struct.error:
        sys.path.insert(0, str(dt.CHI))
        import d1cells
        from mapinfo import MODELS
        levo, hdr, sp, strad, regions = d1cells.extract(lev)
        objs, refs, _ = d1cells.unique_objects(hdr, sp, strad, regions)
        raw = levo.inmem.get(MODELS).data
        flags, cnt, p = {}, struct.unpack_from("<i", raw, 0)[0], 4
        for i in range(cnt):
            n = struct.unpack_from("<i", raw, p)[0]; p += 4
            if n > 0:
                flags[i] = struct.unpack_from("<H", raw, p)[0]; p += n
        cells = {}
        for o in objs.values():
            if flags.get(o.model, 0) & 0x2000:
                g = (o.x // GRID, o.z // GRID)
                cells.setdefault(g, (o.x, o.z))
        return [cells[g] for g in sorted(cells, key=lambda g: (g[1], g[0]))]


def holes(path, cam, m, ground_y, xr):
    """(hole px, near px, total magenta px, max hole distance) of a nosky magenta shot."""
    import numpy as np
    from PIL import Image
    im = np.asarray(Image.open(path).convert("RGB")).astype(int)
    h, w = im.shape[:2]
    mg = (im[:, :, 0] >= 230) & (im[:, :, 1] <= 24) & (im[:, :, 2] >= 230)
    mg[int(h * 0.88):, :] = False                         # HUD strip
    vs, us = np.nonzero(mg)
    if not len(vs):
        return 0, 0, 0, 0, None, 0
    sx, sy = us * (512.0 / w), vs * (240.0 / h)
    M = np.array(m, dtype=float).reshape(3, 3) / 4096.0
    Mi = np.linalg.inv(M)
    dc = np.stack([(sx - 256.0) / 256.0, (sy - 120.0) / 256.0, np.ones_like(sx)])
    wd = Mi @ dc                                          # world ray (y down)
    down = wd[1] > 1e-6
    rng = 0.9 * xr * 3000
    hole = down
    for gy in {ground_y, 0}:                              # the ground under the car AND street level (a car on a raised road /
        dy = gy - cam[1]                                  # deck sees the far street, not its deck plane): a hole in both
        t = np.where(down, dy / np.where(down, wd[1], 1.0), np.inf)
        d_ = t * np.hypot(wd[0], wd[2])
        if gy == ground_y:
            dist = d_
        hole = hole & (d_ >= NEAR) & (d_ < rng)
    near = down & (dist < NEAR)
    hm = np.zeros(mg.shape, bool); hm[vs[hole], us[hole]] = True    # region px: >= 3 hole neighbours in 3 x 3 (no 1-px cracks)
    nb = sum(np.roll(np.roll(hm, dy_, 0), dx_, 1) for dy_ in (-1, 0, 1) for dx_ in (-1, 0, 1)) - hm
    reg = int((hm & (nb >= 3)).sum())
    ov = None
    if hole.any() or near.any():                          # overlay: holes red, near px yellow
        ov = im.copy().astype("uint8")
        ov[vs[hole], us[hole]] = (255, 0, 0); ov[vs[near], us[near]] = (255, 255, 0)
    return int(hole.sum()), int(near.sum()), int(len(vs)), (int(dist[hole].max()) if hole.any() else 0), ov, reg


def _unlink(f):
    for _ in range(100):                                  # the plugin's fopen can hold it for a moment (WinError 32)
        try:
            f.unlink(missing_ok=True); return
        except PermissionError:
            time.sleep(0.02)
    f.unlink(missing_ok=True)


def sample(s, name):
    cam = struct.unpack("<3i", s.ram(CAM, 12)); m = struct.unpack("<9h", s.ram(MAT, 18))
    p = s.pos()
    old = [s.word(e + 0x18) for e in sw.DRAWENV]
    SKYFILE.write_text("1")
    for e in sw.DRAWENV:
        s.poke32(e + 0x18, sw.MAGENTA_WORD)
    time.sleep(0.2)
    path = s.dir / ("%s_n.png" % name)
    s.d.shot(str(path))
    _unlink(SKYFILE)
    for e, v in zip(sw.DRAWENV, old):
        s.poke32(e + 0x18, v)
    time.sleep(0.15)
    norm = s.dir / ("%s.png" % name)
    s.d.shot(str(norm))
    ground = -(p[1] - 164)                                # car y (up) -> the ground under it, GTE y (down)
    xr = s.word(XR)
    hp, npx, tot, md, ov, reg = holes(path, cam, m, ground, xr)
    if ov is not None:
        from PIL import Image
        Image.fromarray(ov).save(str(path).replace("_n.png", "_h.png"))   # holes red / near px yellow
    return dict(name=name, pos=p, cam=cam, m=m, xr=xr, xtb2=s.word(0x80093414), hole=hp, region=reg, near=npx, magenta=tot, maxd=md), path, norm


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what="start")
    s.poke32(0x8009681C, 1)                               # invincibility
    _unlink(SKYFILE)
    sw.GRID = GRID
    pts = grid(level_path()) if not os.environ.get("POINTS") else [tuple(int(v) for v in q.split(",")) for q in os.environ["POINTS"].split(";")]
    if not os.environ.get("POINTS") and len(pts) > MAXPTS:          # spread MAXPTS points over the whole grid
        st = len(pts) / MAXPTS
        pts = [pts[int(START + j * st) % len(pts)] for j in range(MAXPTS)]
    s.record("points", detail="%d points (grid %d) from %s" % (len(pts), GRID, level_path()))
    res, keep = [], []
    sw.GRID = GRID
    for i, pt in enumerate(pts):
        x, z = pt[0], pt[1]
        hd = math.radians((90 * (i + START) + HOFS) % 360 if len(pt) < 3 else pt[2])
        try:
            sw.walk_to(s, x, z)
            s.pose(x, z, hd, y=2500, settle=0.5)
            sw.unsink(s)
        except _session.StepFailed as e:
            res.append(dict(i=i + START, x=x, z=z, fail=str(e)[:120]))
            if s.p.poll() is not None:
                break
            continue
        t0, k, nxt = time.time(), 0, 0.0
        last, stuck, rev = s.pos(), 0, 0
        while time.time() - t0 < DRIVE:
            q = s.pos(); mvx, mvz = q[0] - last[0], q[2] - last[2]; spd = math.hypot(mvx, mvz); last = q
            stuck = stuck + 1 if spd < 30 else 0
            mask = 0xFFFF & ~(1 << _session.BTN["cross"])
            if rev:
                mask = 0xFFFF & ~(1 << _session.BTN["square"]); rev -= 1
            elif stuck > 8:
                rev = 6; stuck = 0
            elif spd > 40:                                # hold the heading (session.drive's rule)
                err = (math.atan2(mvx, mvz) - hd + math.pi) % (2 * math.pi) - math.pi
                if abs(err) > math.radians(8):
                    mask &= ~(1 << _session.BTN["left" if err > 0 else "right"])
            s.d.cmd("set_input", buttons="0x%04X" % mask)
            if time.time() - t0 >= nxt:
                s.release()
                sw.unsink(s)
                r, pth, nrm = sample(s, "p%03d_%02d" % (i + START, k))
                r.update(i=i + START, k=k, hdg=round(math.degrees(hd)))
                res.append(r)
                keep.append((r["region"], str(pth), str(nrm)))
                keep.sort(reverse=True)
                for _, a, b in keep[KEEP:]:
                    for f in (a, b, a.replace("_n.png", "_h.png")):
                        try:
                            os.remove(f)
                        except OSError:
                            pass
                keep = keep[:KEEP]
                k += 1; nxt += EVERY
            time.sleep(0.2)
        s.release()
        (s.dir / "holes.json").write_text(json.dumps(dict(city=CITY, night=NIGHT, res=res)))
        if s.p.poll() is not None:
            break
    _unlink(SKYFILE)
    (s.dir / "holes.json").write_text(json.dumps(dict(city=CITY, night=NIGHT, res=res)))
    smp = [r for r in res if "hole" in r]
    bad = [r for r in smp if r["region"] > 0]
    s.record("summary", detail="%s%s: %d points, %d samples, %d with hole regions (max %d px), hole px incl. cracks max %d (dist max %d), near px max %d; worst %s" % (
        CITY, " night" if NIGHT else "", len(pts), len(smp), len(bad), max([r["region"] for r in smp] or [0]),
        max([r["hole"] for r in smp] or [0]), max([r["maxd"] for r in smp] or [0]), max([r["near"] for r in smp] or [0]),
        [(r["name"], r["region"]) for r in sorted(bad, key=lambda r: -r["region"])[:5]]))
