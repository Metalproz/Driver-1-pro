"""C234 (Infrastructure #59, user 07.11. probe 43: "make sure there are no holes in the map ... it should already all exist in
Driver 2"): teleport sweep over a Driver 2 city with a hole detector.

Take a Ride CITY (chicago | havana | vegas | rio; NIGHT=1 night), then both DRAWENVs get a MAGENTA background clear
(isbg byte 2 so the C134 / C142 plugin code leaves it alone; test copies only): Driver 1 never clears the frame, so every
magenta pixel afterwards is a spot nothing was drawn on (hole in ground / road / building / sky). Points = one road tile
(shape flag 0x2000) per GRID x GRID square (default 36000 D1 units) of the converted level, visited in a serpentine;
per point the car is posed (Session.pose: world loaded + area ensured, landed on the ground) and HEADINGS screenshots
(default 4: N / E / S / W) are scanned: magenta pixels below / above the screen's middle row (HUD rows excluded).
Writes sweep.json (per shot: point, heading, region, area, low / high magenta counts) + keeps the KEEP worst PNGs.
Env: GRID, HEADINGS, MAXPTS (cap), START (skip the first N points), POINTS=file.json ([[x, z], ...] D1, replaces the
grid), PROBE (default 'd2 cities 43'), LIMITS=xobj,xtile (hex; test aid: raise the exe's per-frame object / tile byte
limits XOBJ 0x80093418 / XTILE 0x8009341C), NOPOSE_FAIL=1 keeps going after a failed pose (default on).
"""
import json, math, os, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 43")
ENV = _session.probe_env()
CITY = os.environ.get("CITY", "havana").lower()
NIGHT = os.environ.get("NIGHT") == "1"
GRID = int(os.environ.get("GRID", "36000"))
HEADINGS = int(os.environ.get("HEADINGS", "4"))
MAXPTS = int(os.environ.get("MAXPTS", "100000"))
START = int(os.environ.get("START", "0"))
KEEP = int(os.environ.get("KEEP", "16"))
SESSION = dict(day=os.environ.get("DAY", "var_polish_chi13_day.lev"), night=os.environ.get("NIGHTLEV", "var_polish_chi13_night.lev"),
               s4=True, dev_mode=True, env=ENV)
DRAWENV = (0x800BDFB4, 0x800BE034)
MAGENTA_WORD = 0xFF00FF02                      # isbg 2 | r 255 | g 0 | b 255
CITYKEY = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}


def level_path():
    k = CITYKEY[CITY]
    if CITY == "chicago":
        return ENV.get("CHI_NIGHT") if NIGHT and ENV.get("CHI_NIGHT") else str(_session.WORK / SESSION[("night" if NIGHT else "day")])
    return ENV["CHI_%s_%s" % (k, "NIGHT" if NIGHT else "DAY")]


def grid_points(lev):
    sys.path.insert(0, str(dt.CHI))
    import d1cells
    from models import Model
    from mapinfo import MODELS, SPOOLINFO, SpoolInfo
    levo, hdr, sp, strad, regions = d1cells.extract(lev)
    objs, refs, _ = d1cells.unique_objects(hdr, sp, strad, regions)
    raw = levo.inmem.get(MODELS).data
    flags = {}
    cnt = struct.unpack_from("<i", raw, 0)[0]; p = 4
    for i in range(cnt):
        n = struct.unpack_from("<i", raw, p)[0]; p += 4
        if n > 0:
            flags[i] = struct.unpack_from("<H", raw, p)[0]; p += n
    for area in sp.areas:
        mo, ms = area[1], area[4]
        if not ms:
            continue
        blk = levo.spooled[mo * 2048:(mo + ms) * 2048]
        tail = blk[(ms - 1) * 2048:]
        k = struct.unpack_from("<H", tail, 0)[0]
        if k > 1500 or 2 + 2 * k > len(tail):
            continue
        q = 0
        try:
            for mid in struct.unpack_from("<%dH" % k, tail, 2):
                n = struct.unpack_from("<i", blk, q)[0]; q += 4
                if n > 0:
                    flags.setdefault(mid, struct.unpack_from("<H", blk, q)[0]); q += n
        except struct.error:
            pass
    cells = {}
    for o in objs.values():
        if flags.get(o.model, 0) & 0x2000:
            g = (o.x // GRID, o.z // GRID)
            cx, cz = g[0] * GRID + GRID // 2, g[1] * GRID + GRID // 2
            d = (o.x - cx) ** 2 + (o.z - cz) ** 2
            if g not in cells or d < cells[g][0]:
                cells[g] = (d, o.x, o.z)
    rows = sorted({g[1] for g in cells})
    out = []
    for k, r in enumerate(rows):
        row = sorted((g for g in cells if g[1] == r), key=lambda g: g[0], reverse=bool(k & 1))
        out += [(cells[g][1], cells[g][2]) for g in row]
    return out


def set_magenta(s):
    if os.environ.get("NOMAGENTA") == "1":          # #93 (C271): the normal in-game frame (no clear, as Driver 2)
        return
    for env in DRAWENV:
        for k, b in enumerate(MAGENTA_WORD.to_bytes(4, "little")):
            s.d.cmd("write_ram", addr="0x%08X" % (env + 0x18 + k), val=b)


def magenta(path):
    import numpy as np
    from PIL import Image
    im = np.asarray(Image.open(path).convert("RGB")).astype(int)
    h = im.shape[0]
    m = (im[:, :, 0] >= 230) & (im[:, :, 1] <= 24) & (im[:, :, 2] >= 230)
    m[int(h * 0.88):, :] = False                # HUD strip at the bottom
    mid = h // 2
    return int(m[mid:].sum()), int(m[:mid].sum()), im.shape[1] * im.shape[0]


STEP = int(os.environ.get("STEP", "15000"))
HOP_Y = int(os.environ.get("HOP_Y", "2500"))


def unsink(s):
    """Driver 1's drowning (FUN_8003A698): countdown 0x80097004 (25) then timer 0x800970DC (100) -> Game Over; reset both
    so a posed car that touches water never ends the level (a Game Over menu would cover every later screenshot)."""
    for a, v in ((0x80097004, 25), (0x800970DC, 100)):
        for k, b in enumerate(struct.pack("<I", v)):
            s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def walk_to(s, x, z):
    """C234: Driver 1 loads regions only for neighbouring moves; a teleport further than about one region leaves the
    target's regions unloaded (empty world, no CD reads; Havana 07.11.). Hold the car along the line in STEP hops and let
    each hop's regions load (wait_world) before the final pose."""
    p = s.pos()
    n = int(max(abs(x - p[0]), abs(z - p[2])) // STEP)
    hy = max(p[1], HOP_Y)                         # held above any water: the drowning check never starts on the way
    for j in range(1, n + 1):
        s._write_pose(p[0] + (x - p[0]) * j // (n + 1), hy, p[2] + (z - p[2]) * j // (n + 1), 0.0)
        time.sleep(1.0)
        s.wait_world(stable_s=1.5, what="hop %d/%d" % (j, n))


def ensure_magenta(s):
    if any(s.word(e + 0x18) != MAGENTA_WORD for e in DRAWENV):
        set_magenta(s)
        time.sleep(0.3)


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what="start")
    set_magenta(s)
    s.poke32(0x8009681C, 1)                    # invincibility (C217's INV): no wrecks while posed
    if os.environ.get("LIMITS"):
        xo, xt = (int(v, 16) for v in os.environ["LIMITS"].split(","))
        s.poke32(0x80093418, xo); s.poke32(0x8009341C, xt)
        s.record("limits", detail="XOBJ %#x XTILE %#x" % (xo, xt))
    if os.environ.get("POINTS"):
        pts = [tuple(p) for p in json.load(open(os.environ["POINTS"]))]
    else:
        pts = grid_points(level_path())
    pts = pts[START:START + MAXPTS]
    s.record("points", detail="%d points (grid %d) from %s" % (len(pts), GRID, level_path()))
    res, keep = [], []
    t0 = time.time()
    for i, (x, z) in enumerate(pts):
        (s.dir / "current.txt").write_text(str(i + START))
        try:
            walk_to(s, x, z)
            s.pose(x, z, 0.0, settle=0.5)
            unsink(s)
        except _session.StepFailed as e:
            res.append(dict(i=i + START, x=x, z=z, fail=str(e)[:120]))
            if s.p.poll() is not None:
                break
            continue
        pos = s.pos()
        for h in range(HEADINGS):
            hd = 2 * math.pi * h / HEADINGS
            if h:
                s._write_pose(pos[0], pos[1], pos[2], hd)
                time.sleep(0.9)
                s._release_pose()
            unsink(s)
            ensure_magenta(s)
            time.sleep(0.25)
            path = s.dir / ("p%04d_h%d.png" % (i + START, h))
            s.d.shot(str(path))
            lo, hi, tot = magenta(path)
            r = dict(i=i + START, x=pos[0], y=pos[1], z=pos[2], h=h, lo=lo, hi=hi, region=s.word(_session.REGION),
                     area=s.word(_session.AREA))
            res.append(r)
            keep.append((lo + hi // 4, str(path)))
            keep.sort(reverse=True)
            for _, pth in keep[KEEP:]:
                try:
                    os.remove(pth)
                except OSError:
                    pass
            keep = keep[:KEEP]
        (s.dir / "sweep.json").write_text(json.dumps(dict(city=CITY, night=NIGHT, grid=GRID, res=res)))
        if i % 10 == 0:
            if not s.quiet and i % 50 == 0:
                print("  c234 %s: %d/%d points, %.0fs" % (CITY, i, len(pts), time.time() - t0), flush=True)
        if s.p.poll() is not None:
            break
    (s.dir / "sweep.json").write_text(json.dumps(dict(city=CITY, night=NIGHT, grid=GRID, res=res)))
    shots = [r for r in res if "lo" in r]
    bad = [r for r in shots if r["lo"] > 50]
    s.record("summary", detail="%d points, %d shots, %d pose fails, %d shots with > 50 magenta px below the middle"
             % (len(pts), len(shots), sum(1 for r in res if "fail" in r), len(bad)))
