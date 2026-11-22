"""C268 U2 (Infrastructure #78): off-road start planner for the mission autopilot (test tool, offline, Driver 2 units).

    python offroad.py CITY X0 Z0 X1 Z1 [--r 200] [--win 16000]   (prints the lead-in + the road entry)

A mission car / Tanner can start where no Driver 2 road element is reachable in a straight line (M7: inside Caine's
compound; M1: a courtyard). Driver 2's own answer for "how do I get from here to there off the road network" is
pathfind.c (the cops' map): WunCell marks a 256 grid blocked where CellAtPositionEmpty(pos at MapHeight + 32, 128) is
false (objcoll.c CellEmpty: every collision box of every cell object, grown by (size + 10) / 2 + radius, kept only when
|ypos| < ysize / 2 at that height), then a distance field is grown from the target. Same here, offline:
- obstacles = the city's D2 LEV cell objects as our converter keeps them (d2cells.extract with the setup RECIPE's
  CHI_C234_LEVEL100: the level-100 gates / detonator are not in our levels), boxes by D2's CellEmpty test (height + grown
  box) on a 128 grid (D2 uses 256 for cops; a car start in an alley needs the finer one), radius = the car's half width;
  sea / water planes (d2surface: types 6 / 9) blocked;
- costs: an 8-neighbour Dijkstra (fast marching's grid cousin) from the start inside a +-win window; every free grid cell
  within a lane of a D2 straight / curve centre line is a road entry; its total = grid distance + the road route from that
  element to the goal (Dijkstra over STRAIGHTS2 / CURVES2 / JUNCTIONS2 from the goal, as route.py); the best entry wins;
  a goal inside the window reachable off-road is taken directly when shorter;
- the grid path is shortened by line-of-sight on the same grid (string pulling) -> a few `via` points for
  autopilot.dense_route, which then joins the chosen element (start_node) instead of the straight nearest by midpoint.
The obstacle list is cached (chicago/work/u2_obst_<city>.pkl, git-ignored: derived from the user's disc)."""
import heapq, math, os, pickle, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, CHI)
sys.path.insert(0, HERE)
G = 128                       # grid step (D2 units)


def _models(lev):
    from mapinfo import SpoolInfo, SPOOLINFO, MODELS
    from models import Model
    raw = lev.inmem.get(MODELS).data
    count = struct.unpack_from("<i", raw, 0)[0]
    p, mem = 4, {}
    for i in range(count):
        size = struct.unpack_from("<i", raw, p)[0]; p += 4
        if size > 0:
            mem[i] = Model.parse(i, raw[p: p + size]); p += size
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    for area in sp.areas:
        _g, model_off, _m, _a, model_size = area[:5]
        if model_size == 0 or (model_off + model_size) * 2048 > len(lev.spooled):
            continue
        blk = lev.spooled[model_off * 2048: (model_off + model_size) * 2048]
        tail = blk[(model_size - 1) * 2048:]
        n = struct.unpack_from("<H", tail, 0)[0]
        if n > 1500 or 2 + 2 * n > len(tail):
            continue
        q = 0
        try:
            for mid in struct.unpack_from("<%dH" % n, tail, 2):
                size = struct.unpack_from("<i", blk, q)[0]; q += 4
                if size > 0:
                    mem.setdefault(mid, Model.parse(mid, blk[q: q + size])); q += size
        except struct.error:
            continue
    return mem


def obstacles(city):
    """[(x, z, yang, model)] + {model: [boxes]} for the city's day level (cached)"""
    cache = os.path.join(CHI, "work", "u2_obst_%s.pkl" % city.lower())
    if os.path.exists(cache):
        return pickle.load(open(cache, "rb"))
    os.environ["CHI_CITY"] = city.upper()
    os.environ["CHI_C234_LEVEL100"] = "1"                 # the setup RECIPE: gates / detonator dropped
    import importlib, inputs, cityprofile as cp, d2cells
    importlib.reload(d2cells)
    from levfile import Lev
    path = inputs.path(cp.P.lev_day)
    _hdr, _sp, objs, _refs = d2cells.extract(path)
    lev = Lev.parse(open(path, "rb").read())
    mem = _models(lev)
    boxes = {}
    for o in objs.values():
        if o.model in boxes:
            continue
        m = mem.get(o.model)
        if m is None:
            boxes[o.model] = []; continue
        src = mem.get(m.instance_number, m) if m.instance_number >= 0 else m
        # CellEmpty: collision_block > 0 and not MODEL_FLAG_CHAIR / SMASHABLE (mdl.h flags2 0x200 / 0x800: crates,
        # bins, cones are driven through; Driver 1 skips flags2 0x800 boxes for cars too)
        if not src.collision_block or (m.flags2 & 0xA00) or src.collision_block + 4 > len(src.data):
            boxes[o.model] = []; continue
        n = struct.unpack_from("<i", src.data, src.collision_block)[0]
        bl = []
        for j in range(max(0, min(n, 64))):
            o_ = src.collision_block + 4 + 20 * j
            if o_ + 20 <= len(src.data):
                bl.append(struct.unpack_from("<10h", src.data, o_))
        boxes[o.model] = (bl, m.bounding_sphere)
    out = ([(o.x, o.y, o.z, o.yang, o.model) for o in objs.values() if boxes.get(o.model)], boxes)
    os.makedirs(os.path.dirname(cache), exist_ok=True)
    pickle.dump(out, open(cache, "wb"))
    return out


class Planner:
    def __init__(self, city, radius=200):
        self.city, self.radius = city, radius
        self.objs, self.boxes = obstacles(city)
        # every collision box in world space (CellEmpty's matrixtable[-yang & 63] offset, theta = (yang + box yang) * 64),
        # bucketed over every 1024 cell its grown footprint touches (big walls reach far beyond their object's cell)
        self.bucket = {}
        for (ox, oy, oz, yang, mid) in self.objs:
            bl, _sph = self.boxes[mid]
            a0 = (-yang & 63) * 2 * math.pi / 64
            c0, s0 = math.cos(a0), math.sin(a0)
            for (_typ, px, py, pz, _fl, byang, _e, xs, ys, zs) in bl:
                wx, wz = ox + px * c0 - pz * s0, oz + px * s0 + pz * c0
                th = ((yang + byang) * 64) * 2 * math.pi / 4096
                cs, sn = math.cos(th), math.sin(th)
                hx, hz = (xs + 10) / 2.0 + radius, (zs + 10) / 2.0 + radius
                box = (wx, wz, cs, sn, hx, hz, oy + py, ys / 2.0)
                ext = int(math.hypot(hx, hz)) + 1
                for bx in range((int(wx) - ext) >> 10, ((int(wx) + ext) >> 10) + 1):
                    for bz in range((int(wz) - ext) >> 10, ((int(wz) + ext) >> 10) + 1):
                        self.bucket.setdefault((bx, bz), []).append(box)
        self.extra = []
        os.environ["CHI_CITY"] = city.upper()
        import inputs, cityprofile as cp
        from d2surface import Surface
        self.surf = Surface(inputs.path(cp.P.lev_day))
        self._blk = {}

    def add_box(self, x, z, rot, hw, hl):
        """an extra obstacle (a mission car standing there: D2 rotation 0..4095, half width / length), any height"""
        th = rot * 2 * math.pi / 4096
        box = (x, z, math.cos(th), math.sin(th), hw + self.radius, hl + self.radius, 0.0, 1e9)
        ext = int(math.hypot(box[4], box[5])) + 1
        for bx in range((int(x) - ext) >> 10, ((int(x) + ext) >> 10) + 1):
            for bz in range((int(z) - ext) >> 10, ((int(z) + ext) >> 10) + 1):
                self.bucket.setdefault((bx, bz), []).append(box)
        self._blk = {}

    def ground(self, x, z):
        lv = self.surf.levels(int(x), int(z))
        lv = [l for l in lv if l[1] not in (6, 9)] or lv
        h, t = min(lv, key=lambda l: abs(l[0]))      # the street level (bridges / El decks above it)
        return h, t

    def blocked(self, x, z):
        """D2 CellEmpty at (x, MapHeight + 32, z) with the planner's radius (True = no room for the car)"""
        k = (x, z)
        if k in self._blk:
            return self._blk[k]
        h, t = self.ground(x, z)
        res = t in (6, 9)
        if not res:
            vy = h + 32
            for (wx, wz, cs, sn, hx, hz, yc, yh) in self.bucket.get((x >> 10, z >> 10), ()):
                if yh > abs(vy + yc):
                    xd, zd = wx - x, wz - z
                    if abs(xd * cs - zd * sn) < hx and abs(zd * cs + xd * sn) < hz:
                        res = True
                        break
        self._blk[k] = res
        return res

    # ---- road graph (as autopilot.dense_route) ----------------------------------------------------------------------
    def roads(self):
        import route as rt
        st, cu, ju = rt.load(self.city)
        pos, adj = rt.build(st, cu, ju)
        return st, cu, ju, pos, adj

    def plan(self, a, b, win=16000, near=None, direct_only=False):
        """-> dict(via=[(x, z)..] (start .. road entry), node=road element, cost, direct=bool)"""
        st, cu, ju, pos, adj = self.roads()
        # road distance from every element to the goal (from the element nearest the goal by segment distance)
        def seg_d(p, s):
            (x0, z0), (x1, z1) = s["ends"]
            dx, dz = x1 - x0, z1 - z0
            L = dx * dx + dz * dz or 1.0
            u = max(0.0, min(1.0, ((p[0] - x0) * dx + (p[1] - z0) * dz) / L))
            return math.hypot(p[0] - x0 - u * dx, p[1] - z0 - u * dz), u
        gnode = min((("s", i) for i in range(len(st))), key=lambda n: seg_d(b, st[n[1]])[0])
        rd, q = {gnode: seg_d(b, st[gnode[1]])[0]}, [(0.0, gnode)]
        while q:
            d, n = heapq.heappop(q)
            if d > rd.get(n, 1e18):
                continue
            for m in adj.get(n, ()):
                if m in pos:
                    nd = d + math.dist(pos[m], pos[n])
                    if nd < rd.get(m, 1e18):
                        rd[m] = nd; heapq.heappush(q, (nd, m))
        # road entry cells: straights inside the window, cells within 600 of the centre line
        ax, az = int(a[0]) // G * G, int(a[1]) // G * G
        entry = {}
        for i, s in enumerate(st):
            n = ("s", i)
            if n not in rd or direct_only:
                continue
            (x0, z0), (x1, z1) = s["ends"]
            if min(abs(x0 - ax), abs(x1 - ax)) > win + 30000 and abs(s["mid"][0] - ax) > win + 30000:
                continue
            L = math.hypot(x1 - x0, z1 - z0)
            for k in range(int(L // G) + 1):
                u = k * G / L if L else 0
                px, pz = x0 + (x1 - x0) * u, z0 + (z1 - z0) * u
                if abs(px - ax) > win or abs(pz - az) > win:
                    continue
                cell = (int(px) // G * G, int(pz) // G * G)
                # cost from here along the road: the element's node distance (+ the way to its middle)
                c = rd[n] + math.dist((px, pz), s["mid"]) * 0.5
                if c < entry.get(cell, (1e18,))[0]:
                    entry[cell] = (c, n)
        # grid Dijkstra from the start
        start = (ax, az)
        dist, prev, q = {start: 0.0}, {}, [(0.0, start)]
        best = (1e18, None)
        bcell = (int(b[0]) // G * G, int(b[1]) // G * G)
        nb = [(dx * G, dz * G, math.hypot(dx, dz) * G) for dx in (-1, 0, 1) for dz in (-1, 0, 1) if dx or dz]
        free0 = 6                                   # the start cell (the car itself / a wall it touches) may be "blocked"
        while q:
            d, c = heapq.heappop(q)
            if d > dist.get(c, 1e18) or d >= best[0]:
                continue
            if c in entry and d + entry[c][0] < best[0]:
                best = (d + entry[c][0], c)
            if c == bcell and d < best[0]:
                best = (d, c)
            for dx, dz, w in nb:
                m = (c[0] + dx, c[1] + dz)
                if abs(m[0] - ax) > win or abs(m[1] - az) > win:
                    continue
                if self.blocked(m[0] + G // 2, m[1] + G // 2) and math.dist(m, start) > free0 * G:
                    continue
                if dx and dz and (self.blocked(c[0] + dx + G // 2, c[1] + G // 2) or self.blocked(c[0] + G // 2, c[1] + dz + G // 2)) \
                        and math.dist(m, start) > free0 * G:
                    continue
                nd = d + w * (1.0 if near is None or not near.blocked(m[0] + G // 2, m[1] + G // 2) else 1.6)
                if nd < dist.get(m, 1e18):
                    dist[m] = nd; prev[m] = c; heapq.heappush(q, (nd, m))
        if best[1] is None:
            return None
        cell = best[1]
        path = [cell]
        while path[-1] != start:
            path.append(prev[path[-1]])
        path.reverse()
        pts = [(c[0] + G / 2, c[1] + G / 2) for c in path]
        pts[0] = tuple(a)
        # string pulling on the grid (line of sight = every 64 along the segment free)
        def los(p, r):
            n_ = int(math.dist(p, r) // 64) + 1
            for k in range(1, n_):
                x_ = p[0] + (r[0] - p[0]) * k / n_; z_ = p[1] + (r[1] - p[1]) * k / n_
                if math.dist((x_, z_), a) > free0 * G and (los_pl or self).blocked(int(x_) // G * G + G // 2, int(z_) // G * G + G // 2):
                    return False
            return True
        los_pl = None if near is None else self.los_pl
        out, i = [pts[0]], 0
        while i < len(pts) - 1:
            j = len(pts) - 1
            while j > i + 1 and not los(pts[i], pts[j]):
                j -= 1
            out.append(pts[j]); i = j
        direct = cell == bcell
        node = None if direct else entry[cell][1]
        return dict(via=out, node=node, cost=best[0], grid=dist.get(cell), direct=direct,
                    cells=len(dist))


def grid_path(city, a, b, cars=(), log=print, boxes=(), wins=(16000, 48000)):
    """#78: an off-road leg a -> b (both off the road network or near it: M7's stop-cops zone behind a wall): the grid path
    only (no road entries), same radii / costs as lead_in -> via points after a (ending at b) or [].
    #87: boxes = extra obstacles (x, z, rot, half width, half length) (Driver 2's M7 multicar LORRY trucks: 210 x 1270),
    wins = the search windows round a (a long leg through streets: 96000)"""
    global G
    G = 64
    for r in (170, 140):
        pl, near, los_pl = Planner(city, r), Planner(city, r + 150), Planner(city, r + 60)
        for p_ in (pl, near, los_pl):
            for (x, z, rot) in cars:
                p_.add_box(x, z, rot, 160, 450)
            for (x, z, rot, hw, hl) in boxes:
                p_.add_box(x, z, rot, hw, hl)
        pl.los_pl = los_pl
        for win in wins:
            p = pl.plan(a, b, win, near=near, direct_only=True)
            if p is not None:
                log("offroad grid leg: r %d win %d: %d via points, grid %.0f" % (r, win, len(p["via"]) - 1, p["grid"] or 0))
                return [tuple(v) for v in p["via"][1:]] + [tuple(b)]
    return []


def lead_in(city, a, b, cars=(), log=print, boxes=(), wins=(16000, 48000, 96000)):
    """the planner's answer for the autopilot: (via points after a, the road element to join or None, cost). Car radius
    170 (the car's half width 141 + a margin; the D2 cops' map uses 128 on a 256 grid), cells within 320 of a wall cost
    x1.6 (stay in the middle of an alley), string pulling at 230 (the straight legs keep ~90 from the walls); windows
    16k / 48k / 96k round the start (Caine's compound is ~77k long); `cars` = mission cars standing there (x, z, rot)."""
    global G
    G = 64
    for r in (170, 140):
        pl, near, los_pl = Planner(city, r), Planner(city, r + 150), Planner(city, r + 60)
        for p_ in (pl, near, los_pl):
            for (x, z, rot) in cars:
                p_.add_box(x, z, rot, 160, 450)
            for (x, z, rot, hw, hl) in boxes:
                p_.add_box(x, z, rot, hw, hl)
        pl.los_pl = los_pl
        for win in wins:
            p = pl.plan(a, b, win, near=near)
            if p is not None:
                log("offroad: r %d win %d: %d via points, grid %.0f, road entry %s, cost %.0f, %d cells"
                    % (r, win, len(p["via"]) - 1, p["grid"] or 0, p["node"], p["cost"], p["cells"]))
                return [tuple(v) for v in p["via"][1:]], p["node"], p["cost"]
    return [], None, None


if __name__ == "__main__":
    import argparse, time
    ap = argparse.ArgumentParser()
    ap.add_argument("city"); ap.add_argument("x0", type=int); ap.add_argument("z0", type=int)
    ap.add_argument("x1", type=int); ap.add_argument("z1", type=int)
    ap.add_argument("--r", type=int, default=200); ap.add_argument("--win", type=int, default=16000)
    a_ = ap.parse_args()
    t = time.time()
    pl = Planner(a_.city, a_.r)
    t1 = time.time()
    p = pl.plan((a_.x0, a_.z0), (a_.x1, a_.z1), a_.win)
    print("obstacles %d objects (%.1f s), plan %.1f s" % (len(pl.objs), t1 - t, time.time() - t1))
    if p is None:
        print("no off-road way to a road element in the window")
    else:
        print("cost %.0f (grid %.0f), node %s, direct %s, cells %d" % (p["cost"], p["grid"] or -1, p["node"], p["direct"], p["cells"]))
        print("via", [(int(x), int(z)) for x, z in p["via"]])
