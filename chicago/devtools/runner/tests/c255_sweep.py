"""C255 (Infrastructure #66, user 08.11. probe 44: "keep checking for spots on the entire map on every driver 2 map for holes ...
including visual bugs (the player can see through the bridge)"): random-spot search over a Driver 2 city.

Like c234_sweep (magenta background clear: every magenta pixel = nothing drawn there), but the points are N RANDOM road tiles
(SEED) spread over the whole city (a random GRID square that has road tiles, then a random road tile in it), visited in a
nearest-neighbour walk in HOPS (Driver 1 loads regions only for short moves). Per point HEADINGS shots; every shot is kept as a
256 x 120 thumbnail (sheet material) and the full shot only when it is flagged. A 'search' = one point; its verdict in
sweep.json: lo / hi magenta px per heading (below / above the middle row, HUD strip excluded).
Env: CITY, NIGHT, N (20), SEED (1), GRID (12000), HEADINGS (4), PROBE ('d2 cities 44'), DAY / NIGHTLEV (Chicago levels),
PATCH="addr:word+..." code pokes written at the title (before any tile is drawn; test aid for exe-block experiments; PATCH_AT=list:
when the city list shows instead, #72),
DATA="addr:word+..." words written after the level start (e.g. the C255 bias table), FLAG_LO (150) / FLAG_HI (600) px, POINTS="x,z;x,z" (fixed points instead), BURN=secs (burnout + turn shots first: skid marks / shadow vs ground).
#71: EMPTY_LO (15000): a point whose every heading has more magenta below the middle = an EMPTY WORLD (the hops left the
regions unloaded; once it happens every later point stays empty, Las Vegas 08.11.) -> the level restarts (quit to the menu,
Take a Ride again) and the point is searched once more from the start; the first try stays in sweep.json as 'empty_first'.
"""
import importlib.util, json, math, os, random, struct, sys, time
from pathlib import Path
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 44")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
ENV = sw.ENV
CITY, NIGHT = sw.CITY, sw.NIGHT
N = int(os.environ.get("N", "20"))
SEED = int(os.environ.get("SEED", "1"))
GRID = int(os.environ.get("GRID", "12000"))
HEADINGS = int(os.environ.get("HEADINGS", "4"))
FLAG_LO, FLAG_HI = int(os.environ.get("FLAG_LO", "150")), int(os.environ.get("FLAG_HI", "600"))
EMPTY_LO = int(os.environ.get("EMPTY_LO", "15000"))
SESSION = sw.SESSION


def road_tiles(lev):
    sys.path.insert(0, str(dt.CHI))
    old = sw.GRID
    sw.GRID = 1                                         # every road tile is its own 'square' -> all of them
    try:
        pts = sw.grid_points(lev)
    finally:
        sw.GRID = old
    return pts


def pick(pts):
    rnd = random.Random(SEED)
    squares = {}
    for x, z in pts:
        squares.setdefault((x // GRID, z // GRID), []).append((x, z))
    keys = sorted(squares)
    out = []
    while len(out) < N and keys:
        k = rnd.choice(keys)
        out.append(rnd.choice(squares[k]))
    return out


def order(start, pts):
    left, cur, out = list(pts), start, []
    while left:
        j = min(range(len(left)), key=lambda i: (left[i][0] - cur[0]) ** 2 + (left[i][1] - cur[1]) ** 2)
        cur = left.pop(j); out.append(cur)
    return out


def pokes(s, spec):
    for aw in [q for q in (spec or "").split("+") if ":" in q]:
        a_, w_ = aw.split(":")
        for kk, bb in enumerate(int(w_, 16).to_bytes(4, "little")):
            s.d.cmd("write_ram", addr="0x%08X" % (int(a_, 16) + kk), val=bb)


def prim_peak(s, secs=0.4):
    """peak bytes in the current primitive buffer (0x80097530: +0 write pointer, +8 start) over a short window."""
    t_end, peak = time.time() + secs, 0
    while time.time() < t_end:
        b = s.word(0x80097530) & 0x1FFFFF | 0x80000000
        cur, start = s.word(b) & 0x1FFFFF, s.word(b + 8) & 0x1FFFFF
        if 0 <= cur - start < 0x100000:
            peak = max(peak, cur - start)
    return peak


def run(s):
    from PIL import Image
    if os.environ.get("PATCH_AT") == "list" and os.environ.get("PATCH"):
        # #72: poke the code words once the city list shows (frontend: no 3D drawn). At the title Driver 1's attract demo can
        # draw ground tiles while a hot word is half written (pokes are byte-wise): a torn 'addiu sp' broke the menus.
        wl = s.wait_city_list
        def wait_then_patch(*a, **k):
            r = wl(*a, **k)
            pokes(s, os.environ.get("PATCH")); s.record("patch", detail="(city list) " + os.environ["PATCH"][:200])
            s.wait_city_list = wl
            return r
        s.wait_city_list = wait_then_patch
    else:
        pokes(s, os.environ.get("PATCH"))
        if os.environ.get("PATCH"):
            s.record("patch", detail=os.environ["PATCH"][:200])
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what="start")
    pokes(s, os.environ.get("DATA"))
    if os.environ.get("BURN"):                           # skid marks + car shadow vs the ground (tile bias check)
        time.sleep(2.0)
        s.hold("cross", "square"); time.sleep(float(os.environ["BURN"]))
        s.hold("cross", "left"); time.sleep(1.2)
        s.release(); time.sleep(0.6)
        s.screenshot("burn")
        s.hold("triangle"); time.sleep(0.3); s.release(); time.sleep(1.0)
        s.screenshot("burn_b")
    sw.set_magenta(s)
    s.poke32(0x8009681C, 1)                              # invincibility: no wrecks while posed
    # #71: POINTS also in Driver 1 cities; LEV=<level file> picks the road tiles from any Driver 1-format level
    # (e.g. work/d1_MIAMI.lev for a Driver 1 city baseline)
    lev = None if os.environ.get("POINTS") else (os.environ.get("LEV") or sw.level_path())
    p0 = s.pos()
    if os.environ.get("POINTS"):                          # "x,z;x,z" Driver 1 units instead of random points
        pts = [tuple(int(v) for v in q.split(",")) for q in os.environ["POINTS"].split(";") if q]
    else:
        pts = order((p0[0], p0[2]), pick(road_tiles(lev)))
    s.record("points", detail="%d random points (seed %d, grid %d) from %s" % (len(pts), SEED, GRID, lev))
    thumbs = s.dir / "thumbs"; thumbs.mkdir(exist_ok=True)
    res = []
    def restart():
        sys.path.insert(0, str(Path(__file__).parent))
        from city_switch import quit_to_menu, menu_again
        quit_to_menu(s)
        menu_again(s, CITY, CITY)
        s.wait_world(what="restart")
        sw.set_magenta(s)
        s.poke32(0x8009681C, 1)
        pokes(s, os.environ.get("DATA"))
    queue = list(enumerate(pts))
    empty_first = {}
    while queue:
        i, (x, z) = queue.pop(0)
        try:
            sw.walk_to(s, x, z)
            s.pose(x, z, 0.0, settle=0.5)
            sw.unsink(s)
        except _session.StepFailed as e:
            res.append(dict(i=i, x=x, z=z, fail=str(e)[:120]))
            if s.p.poll() is not None:
                break
            continue
        pos = s.pos()
        shots = []
        for h in range(HEADINGS):
            hd = 2 * math.pi * h / HEADINGS
            if h:
                s._write_pose(pos[0], pos[1], pos[2], hd)
                time.sleep(0.9)
                s._release_pose()
            sw.unsink(s); sw.ensure_magenta(s); time.sleep(0.25)
            path = s.dir / ("p%03d_h%d.png" % (i, h))
            s.d.shot(str(path))
            lo, hi, _ = sw.magenta(path)
            prim = prim_peak(s)
            Image.open(path).convert("RGB").resize((256, 120)).save(thumbs / ("p%03d_h%d.png" % (i, h)))
            if lo <= FLAG_LO and hi <= FLAG_HI:
                os.remove(path)
            shots.append(dict(h=h, lo=lo, hi=hi, prim=prim))
        if not NIGHT and all(q["lo"] > EMPTY_LO for q in shots) and i not in empty_first:   # #71: empty world -> restart (day only: menu_again picks Day)
            empty_first[i] = shots
            s.record("empty", ok=True, detail="point %d (%d, %d): empty world, level restart" % (i, x, z))
            restart()
            queue.insert(0, (i, (x, z)))
            continue
        res.append(dict(i=i, x=pos[0], y=pos[1], z=pos[2], region=s.word(_session.REGION), area=s.word(_session.AREA),
                        shots=shots, flag=any(q["lo"] > FLAG_LO or q["hi"] > FLAG_HI for q in shots),
                        **({"empty_first": empty_first[i]} if i in empty_first else {})))
        (s.dir / "sweep.json").write_text(json.dumps(dict(city=CITY, night=NIGHT, seed=SEED, res=res)))
        if s.p.poll() is not None:
            break
    (s.dir / "sweep.json").write_text(json.dumps(dict(city=CITY, night=NIGHT, seed=SEED, res=res)))
    done = [r for r in res if "shots" in r]
    s.record("summary", detail="%d points, %d searched, %d pose fails, %d flagged (lo > %d or hi > %d)"
             % (len(pts), len(done), len(res) - len(done), sum(r["flag"] for r in done), FLAG_LO, FLAG_HI))
