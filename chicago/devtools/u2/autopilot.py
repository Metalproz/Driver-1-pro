"""C268 U1 (Infrastructure #76): a pad-only autopilot for the u2_mission bot tier (runner, windowed copy).

No pose, no test aid: every action is a pad press decided once per game frame from RAM reads (positions, headings, the
mission status block). Run it windowed (DT_WINDOWED=1): the game then runs at its own pace and one decision lands in
every frame; a headless copy runs ~4x real time and the reads lag the game.

Driver 2 sources it follows (REDRIVER2 src_rebuild/Game/C):
- route: the city's own road network (STRAIGHTS2 / CURVES2 / JUNCTIONS2) as in u2/route.py (Dijkstra over the road
  elements, the graph D2's cops path-find on); curves are walked on their arc (DRIVER2_CURVE Midx / Midz = the circle centre,
  inside * 1024 = the inner radius, (NumLanes & 15) * 2 lanes of 512, start / end angles; dr2roads GetLaneByPositionOnRoad),
  on the right half of the road;
- steering: civ_ai.c CivSteerAngle - aim at the point CivFindPointOnPath gives at station + speed x checkFrames (20) +
  the body length, angle error clamped to maxSteer (512 = 45 deg); the digital pad then follows the error (yaw-rate
  damped: Driver 1 ramps its wheels while a direction is held);
- speed: CivAccel / CivAccelTrafficRules - slow for the curve ahead and brake behind a car in the lane (brakeLength).
D1 world = D2 x 1.32 (the d2sf transform; the runner converts the D2 path with its d2_to_d1)."""
import math, os, struct, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
CAR0, CARSZ, REC = 0x8009B0A4, 0x18C, 0x80098950
FC = 0x800970D8
BIT = {"select": 0, "l3": 1, "r3": 2, "start": 3, "up": 4, "right": 5, "down": 6, "left": 7,     # the debug server's
       "l2": 8, "r2": 9, "l1": 10, "r1": 11, "triangle": 12, "circle": 13, "cross": 14, "square": 15}  # set_input bits (dt.BTN)


def mask(*names):
    m = 0xFFFF
    for n in names:
        m &= ~(1 << BIT[n])
    return m


def wrap(a):
    return (a + math.pi) % (2 * math.pi) - math.pi


# ---- route (Driver 2 units) ------------------------------------------------------------------------------------------
def dense_route(city, a, b, right=300.0, step=400.0, smooth=6, via=(), start_node=None, info=None, fix_lead=None):
    """the road route a -> b as a dense polyline on the right half of the road (D2 units). `via` = off-network lead-in
    points driven straight before the road route starts (a mission start inside a courtyard: the road element nearest
    the start may not be reachable from it; M1: u2/m1_lead.json). #78: `start_node` = the road element the off-road
    planner (u2/offroad.py) joins; then the lead-in is kept as planned (resampled, not smoothed or shifted: it threads
    alleys / gates) and info['n_lead'] = its point count (the pilot drives those slowly)"""
    lead = [tuple(a)] + [tuple(v) for v in via]
    if fix_lead is None:                             # #87: the via lead-in (lanes 0) is not smoothed / shifted when the
        fix_lead = info is not None                  # caller asks for lane info (racer.py); #76's drive() keeps its shape
    raw_lead = start_node is not None
    a = lead[-1]
    import route as rt
    st, cu, ju = rt.load(city)
    import struct as _s, inputs, cityprofile as cp
    from levfile import Lev
    lev = Lev.parse(open(inputs.path(cp.P.lev_day), "rb").read())
    L = {l.type: l.data for sec in (lev.loadtime, lev.inmem) for l in sec.lumps}
    for i, c in enumerate(cu):                       # DRIVER2_CURVE: Midx, Midz, start, end, Connect[4], gradient,
        mx, mz, s0, s1 = _s.unpack_from("<iihh", L[41], 4 + 28 * i)   # height, NumLanes, LaneDirs, inside, AILanes
        nl, _ld, ins = _s.unpack_from("<BBB", L[41], 4 + 28 * i + 24)
        r = ins * 1024 + (nl & 15) * 512             # the road's centre radius (width = (nl & 15) * 2 lanes of 512)
        c.update(start=s0 & 4095, end=s1 & 4095, r=r, nl=nl & 15)
        am = c["start"] + (((c["end"] - c["start"]) & 4095) / 2.0)
        c["arcmid"] = (mx + r * math.sin(2 * math.pi * am / 4096), mz + r * math.cos(2 * math.pi * am / 4096))
    pos, adj = rt.build(st, cu, ju)
    for i, c in enumerate(cu):                       # the graph's curve node on the road, not at the circle centre
        pos[("c", i)] = c["arcmid"]
    near = lambda p: min((n for n in pos if n[0] == "s"), key=lambda n: (pos[n][0] - p[0]) ** 2 + (pos[n][1] - p[1]) ** 2)
    if os.environ.get("U2_BLOCKED_BRIDGES"):         # #79: a straight dropped for a raised bridge: join the network at the
        comp, best_c = set(), set()                  # (in the largest connected part: a cut-off stub is no start)
        for n0 in adj:
            if n0 in comp:
                continue
            c_, q_ = {n0}, [n0]
            while q_:
                for m_ in adj.get(q_.pop(), ()):
                    if m_ not in c_:
                        c_.add(m_); q_.append(m_)
            comp |= c_
            if len(c_) > len(best_c):
                best_c = c_

        def near(p):                                 # nearest END of a straight still in the graph (along the old one)
            cand = [(min((e[0] - p[0]) ** 2 + (e[1] - p[1]) ** 2 for e in st[n[1]]["ends"]), n) for n in pos if n[0] == "s" and n in best_c]
            ok_ = [c_ for c_ in cand if not rt.crosses(p, min(st[c_[1][1]]["ends"], key=lambda e: (e[0] - p[0]) ** 2 + (e[1] - p[1]) ** 2))]
            return min(ok_ or cand)[1]                   # (not over the raised bridge to get there)
    import heapq
    s0, s1 = (start_node if start_node is not None else near(a)), near(b)
    dist, prev, q = {s0: 0.0}, {}, [(0.0, s0)]
    while q:
        d, n = heapq.heappop(q)
        if n == s1:
            break
        if d > dist.get(n, 1e18):
            continue
        for m in adj.get(n, ()):
            if m not in pos:
                continue
            nd = d + math.hypot(pos[m][0] - pos[n][0], pos[m][1] - pos[n][1])
            if nd < dist.get(m, 1e18):
                dist[m] = nd; prev[m] = n; heapq.heappush(q, (nd, m))
    path, n = [s1], s1
    while n != s0:
        n = prev[n]; path.append(n)
    path.reverse()
    pts, cur = ([tuple(a)] if raw_lead else list(lead)), tuple(a)
    pw = [0] * len(pts)                              # #87: lanes per side of the road element each point lies on
    for i_, s_ in enumerate(st):                     # (DRIVER2_STRAIGHT NumLanes & 15; dr2roads.h ROAD_LANES_COUNT)
        s_["nl"] = L[40][4 + 28 * i_ + 22] & 15
    for pi_, n in enumerate(path):
        if n[0] == "s":
            e0, e1 = st[n[1]]["ends"]
            nxt = pos.get(path[pi_ + 1]) if pi_ + 1 < len(path) else b
            if math.dist(e0, nxt) < math.dist(e1, nxt):         # leave by the end facing the next element
                e0, e1 = e1, e0
            add = [e1] if pi_ == 0 else [e0, e1]; cur = e1     # the first straight: joined mid-way
            pts += add; pw += [st[n[1]]["nl"]] * len(add)
        elif n[0] == "c":
            c = cu[n[1]]
            pa = lambda ang: (c["mid"][0] + c["r"] * math.sin(2 * math.pi * ang / 4096), c["mid"][1] + c["r"] * math.cos(2 * math.pi * ang / 4096))
            sa, ea = c["start"], c["start"] + ((c["end"] - c["start"]) & 4095)
            if math.dist(pa(sa), cur) > math.dist(pa(ea), cur):
                sa, ea = ea, sa
            k = max(2, int(abs(ea - sa) / 64))
            arc = [pa(sa + (ea - sa) * j / k) for j in range(k + 1)]
            pts += arc; cur = arc[-1]; pw += [c.get("nl", 1)] * len(arc)
        else:
            pts.append(pos[n]); cur = pos[n]; pw.append(-1)   # a junction: the lanes of its neighbours (below)
    pts.append(tuple(b)); pw.append(pw[-1] if pw else 0)
    if raw_lead and len(pw) > 1:                     # the planner's road entry lies on the first element: its lanes
        pw[0] = max(pw[1], 0)
    for i_ in range(len(pw)):
        if pw[i_] < 0:
            nb = [pw[j_] for j_ in (i_ - 1, i_ + 1) if 0 <= j_ < len(pw) and pw[j_] > 0]
            pw[i_] = max(nb) if nb else 1
    # resample every `step`, then shift each point `right` to the right of the travel direction
    out, ow = [pts[0]], [pw[0]]
    for p, w_, wp_ in zip(pts[1:], pw[1:], pw[:-1]):
        q0 = out[-1]
        d = math.dist(q0, p)
        while d > step:
            q0 = (q0[0] + (p[0] - q0[0]) * step / d, q0[1] + (p[1] - q0[1]) * step / d)
            out.append(q0); ow.append(min(w_, wp_)); d = math.dist(q0, p)   # between two elements: the narrower
    out.append(pts[-1]); ow.append(pw[-1])
    for _ in range(smooth):                          # junction corners / centre detours rounded (moving average)
        out = [out[0]] + [((out[i - 1][0] + 2 * out[i][0] + out[i + 1][0]) / 4, (out[i - 1][1] + 2 * out[i][1] + out[i + 1][1]) / 4)
                          if ow[i] or not fix_lead else out[i] for i in range(1, len(out) - 1)] + [out[-1]]   # #87: lead-in kept
    sh = []
    for i, p in enumerate(out):
        p0, p1 = out[max(0, i - 1)], out[min(len(out) - 1, i + 1)]
        dx, dz = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(dx, dz) or 1.0
        off = right if 2 < i < len(out) - 3 and (ow[i] or not fix_lead) else 0.0
        sh.append((p[0] + dz / n * off, p[1] - dx / n * off))   # right of (dx, dz) when heading = atan2(x, z)
    if raw_lead:
        lp = [lead[0]]
        for p in lead[1:]:
            q0 = lp[-1]
            d = math.dist(q0, p)
            k = max(1, int(math.ceil(d / step)))
            lp += [(q0[0] + (p[0] - q0[0]) * j / k, q0[1] + (p[1] - q0[1]) * j / k) for j in range(1, k + 1)]
        sh = lp[:-1] + sh
        ow = [0] * (len(lp) - 1) + ow
        if info is not None:
            info["n_lead"] = len(lp) - 1
    if info is not None:
        info["lanes"] = ow                           # #87: per point (racer.py lane offsets; 0 = off-road / lead-in)
        info["right"] = right
    length = sum(math.dist(sh[i], sh[i + 1]) for i in range(len(sh) - 1))
    return sh, length


# ---- the pilot (Driver 1 units) --------------------------------------------------------------------------------------
SNAP0 = FC                                   # one debug-server read per decision: frame counter .. the 23 cars
SNAPN = CAR0 + 23 * CARSZ - FC               # (each call costs ~1 vblank: ~16 ms, the reads must be few)


class Snap:
    def __init__(self, raw):
        self.raw = raw
        self.f = struct.unpack_from("<I", raw, 0)[0]

    def car(self, k):
        o = CAR0 - SNAP0 + k * CARSZ
        x, y, z = struct.unpack_from("<3i", self.raw, o + 0x18)
        fx, fz = struct.unpack_from("<h", self.raw, o + 8)[0], struct.unpack_from("<h", self.raw, o + 20)[0]
        return x, y, z, math.atan2(fx, fz)

    def live_cars(self):
        o = REC - SNAP0
        out = []
        for r in range(22):
            if self.raw[o + 0x50 * r + 1]:
                k = self.raw[o + 0x50 * r] + 1
                if 1 <= k <= 22:
                    out.append(k)
        return out


class Pilot:
    def __init__(self, s, log=None):
        self.s, self.log = s, log or (lambda *a: None)
        self.last_mask = None
        self.stats = dict(decisions=0, brake=0, stuck=0, follow=0, max_xte=0)

    def press(self, m):
        if m != self.last_mask:
            self.s.d.cmd("set_input", buttons="0x%04X" % m)
            self.last_mask = m

    def release(self):
        self.s.d.cmd("clear_input"); self.last_mask = None

    def snap(self):
        return Snap(self.s.ram(SNAP0, SNAPN))

    def frame(self):
        return self.s.word(FC)

    def car(self, k=0):
        raw = self.s.ram(CAR0 + k * CARSZ, 0x24)
        x, y, z = struct.unpack_from("<3i", raw, 0x18)
        fx, fz = struct.unpack_from("<h", raw, 8)[0], struct.unpack_from("<h", raw, 20)[0]
        return x, y, z, math.atan2(fx, fz)

    def tap(self, names, frames):
        """exactly `frames` game frames held (frame-counted, as u2_mission.tap2)"""
        f0 = self.frame()
        self.press(mask(*names))
        t = time.time()
        while self.frame() < f0 + frames and time.time() - t < 3.0:
            pass
        self.press(0xFFFF)

    # -- on foot -------------------------------------------------------------------------------------------------------
    def walk_to(self, target_fn, stop=45, timeout=40.0):
        """run (CROSS + UP) towards target_fn(snap) (x, z), turning with LEFT / RIGHT by the movement direction (RIGHT turns
        clockwise = the heading atan2(x, z) grows); walk (UP) the last 400; stop within `stop`"""
        t0, last, hdg, still, lf, detour, dside = time.time(), None, None, 0, -1, 0, 1
        while time.time() - t0 < timeout:
            sn = self.snap()
            if sn.f == lf:
                continue
            lf = sn.f
            target = target_fn(sn)
            x, _y, z, _h = sn.car(0)
            d = math.hypot(target[0] - x, target[1] - z)
            if d < stop:
                self.press(0xFFFF)
                return True, d
            if last is not None and math.hypot(x - last[0], z - last[1]) > 4:
                hdg = math.atan2(x - last[0], z - last[1]); still = 0
            else:
                still += 1
            last = (x, z)
            want = math.atan2(target[0] - x, target[1] - z)
            names = ["up"] if d < 400 else ["up", "cross"]
            if hdg is not None:
                err = wrap(want - hdg)
                if abs(err) > 0.10:
                    names.append("right" if err > 0 else "left")
            if still > 20 and detour == 0:                       # blocked (a car / wall): run sideways for a moment,
                detour, dside = 30, -dside                      # the other side each time
            if detour > 0:
                detour -= 1
                names = ["up", "cross", "left" if dside < 0 else "right"] if detour > 18 else ["up", "cross"]
                still = 0
            self.press(mask(*names))
        self.press(0xFFFF)
        x, _y, z, _h = self.car(0)
        return False, -1

    def door_point(self, sn, k, hw, hl, side):
        """Driver 2's driver-door window of car k (tanner.c door_hit: |dx| hw - 96 .. hw + 120, dz half_l - 480 ..
        half_l - 200, Driver 2 units x 1.32; C272 MINIS: the offsets / 4): beside the front door on `side` (+1 / -1)"""
        cx, _cy, cz, ch = sn.car(k)
        c, sn_ = math.cos(ch), math.sin(ch)
        lat = side * (hw + 95)                                   # Tanner's stand-off: hw + his 79 half box
        lon = hl - (449 if hw > 100 else 112)
        return cx + lat * c + lon * sn_, cz - lat * sn_ + lon * c

    def box(self, k):
        """car k's half width / length as C204 sees it (C150 CBXT 0x80093770 per resident model, the special SPBX / SPBZ,
        else PBX / PBZ 0x80093384 / 88; C252 MINIS scales all of them / 4)"""
        m = self.s.ram(CAR0 + k * CARSZ + 2, 1)[0] & 7
        if 1 <= m <= 4:
            w, l = struct.unpack("<hh", self.s.ram(0x80093770 + 8 * m, 4))
        elif m == 5:
            w, l = self.s.word(0x800933AC), self.s.word(0x800933B0) & 0xFFFF
        else:
            w, l = self.s.word(0x80093384), self.s.word(0x80093388)
        mini = self.s.word(0x8009D8E0) != 0
        if not (4 < w < 600):
            w = 47 if mini else 186
        if not (10 < l < 2000):
            l = 130 if mini else 520
        return w, l

    def get_in(self, k, tries=4, first_side=None):
        """run to car k's door (the side nearer Tanner first, then the other) and press TRIANGLE (C204's enter rules)"""
        hw, hl = self.box(k)
        sn = self.snap()
        tx, _ty, tz, _th = sn.car(0)
        cx, _cy, cz, ch = sn.car(k)
        near = 1 if (tx - cx) * math.cos(ch) - (tz - cz) * math.sin(ch) >= 0 else -1
        if first_side in (1, -1):                                # #87: a lead file's known free side (M7: a wall at -1)
            near = first_side
        self.log("door", "car %d box %d x %d, Tanner on side %+d" % (k, hw, hl, near))
        for t in range(tries):
            side = near if t % 2 == 0 else -near
            tgt = lambda sn: self.door_point(sn, k, hw, hl, side)
            ok, d = self.walk_to(tgt, timeout=float(os.environ.get("BOT_WALK_S", "14")))   # #87: was 40 s (a blocked side
            for _ in range(2):                                                                # cost the mission's time)                                   # Tanner coasts a few frames: settle, then re-approach
                time.sleep(0.25)
                sn = self.snap()
                tx_, tz_ = tgt(sn)
                x_, _y, z_, _h = sn.car(0)
                d = math.hypot(tx_ - x_, tz_ - z_)
                if d <= 35:
                    break
                ok, d = self.walk_to(tgt, stop=20, timeout=8.0)
            self.log("walk", "car %d door side %+d: reached %s (%.0f off)" % (k, side, ok, d))
            self.tap(["triangle"], 3)
            t1 = time.time()
            while time.time() - t1 < 4.0:
                if self.in_car():
                    return True
                time.sleep(0.05)
        return False

    def in_car(self):
        raise NotImplementedError   # set by the caller (status block ptype == 1)

    # -- driving -------------------------------------------------------------------------------------------------------
    def drive(self, path, goal, timeout=600.0, a_lat=2600.0, a_brake=2400.0, v_top=6500.0, body=1040.0, goal_every=12,
              vmax=None):
        """follow `path` (D1 (x, z) points) until goal() is true; returns (game seconds, distance, reason).
        #78: vmax = per-point speed caps (None = v_top): the off-road lead-in (alleys, gates) is driven at <= its cap
        with a short look-ahead (700 instead of 1400: the aim point must not cut a wall corner)"""
        n = len(path)
        cum = [0.0]
        for i in range(n - 1):
            cum.append(cum[-1] + math.dist(path[i], path[i + 1]))
        curv = [0.0] * n                                         # curvature from the turn over +-W
        W = 900.0
        for i in range(n):
            j0, j1 = i, i
            while j0 > 0 and cum[i] - cum[j0] < W:
                j0 -= 1
            while j1 < n - 1 and cum[j1] - cum[i] < W:
                j1 += 1
            if j0 < i < j1:
                a0 = math.atan2(path[i][0] - path[j0][0], path[i][1] - path[j0][1])
                a1 = math.atan2(path[j1][0] - path[i][0], path[j1][1] - path[i][1])
                curv[i] = abs(wrap(a1 - a0)) / max(cum[j1] - cum[j0], 1.0)
        vcap = [min(v_top, math.sqrt(a_lat / k)) if k > 1e-7 else v_top for k in curv]
        if vmax is not None:
            vcap = [min(c, vm if vm else v_top) for c, vm in zip(vcap, vmax)]
        for i in range(n - 2, -1, -1):                          # braking envelope backwards
            vcap[i] = min(vcap[i], math.sqrt(vcap[i + 1] ** 2 + 2 * a_brake * (cum[i + 1] - cum[i])))
        sn = self.snap()
        f_start, i, t0, dist, rev, stuck, prev, reason = sn.f, 0, time.time(), 0.0, 0, 0, None, "timeout"
        oprev, shift, hold, blocked = {}, 0.0, 0, 0
        pushed = []                                              # #77: (frame, x, z) while the throttle is pressed
        while time.time() - t0 < timeout:
            sn = self.snap()
            if prev and sn.f == prev[2]:
                continue
            self.stats["decisions"] += 1
            if self.stats["decisions"] % goal_every == 0 and goal():
                reason = "goal"; break
            x, _y, z, h = sn.car(0)
            if prev:
                df = max(1, sn.f - prev[2])
                step = math.hypot(x - prev[0], z - prev[1])
                v = step * 30.0 / df
                om = wrap(h - prev[3]) * 30.0 / df
                dist += step
            else:
                v, om = 0.0, 0.0
            prev = (x, z, sn.f, h)
            best, bi = 1e18, i
            for j in (range(n) if prev is None else range(max(0, i - 5), min(n, i + 40))):   # first decision: whole path
                d = (path[j][0] - x) ** 2 + (path[j][1] - z) ** 2
                if d < best:
                    best, bi = d, j
            i = bi
            xte = math.sqrt(best)
            self.stats["max_xte"] = max(self.stats["max_xte"], int(xte))
            if i >= n - 1:
                reason = "path end"; break
            slow = vmax is not None and vmax[i] and vmax[i] < v_top
            look = max(700.0, v / 30.0 * 10 + body * 0.5) if slow else max(1400.0, v / 30.0 * 20 + body)   # CivSteerAngle
            j = i
            while j < n - 1 and cum[j] - cum[i] < look:
                j += 1
            # the path's right normal here; our own lateral offset from it
            pa, pb = path[i], path[min(n - 1, i + 1)]
            tdx, tdz = pb[0] - pa[0], pb[1] - pa[1]
            tn = math.hypot(tdx, tdz) or 1.0
            rnx, rnz = tdz / tn, -tdx / tn
            self_lat = (x - pa[0]) * rnx + (z - pa[1]) * rnz
            tx, tz = path[j][0] + rnx * shift, path[j][1] + rnz * shift   # the lane we drive in (shift: overtaking)
            want = math.atan2(tx - x, tz - z)
            err = max(-math.pi / 4, min(math.pi / 4, wrap(want - h)))   # maxSteer 512
            vt = vcap[i]                                         # CivAccel: the curve / braking envelope ahead
            # CivAccelTrafficRules / brakeLength: the live cars ahead, per lateral corridor (our heading frame)
            fx, fz = math.sin(h), math.cos(h)
            reach = max(1600.0, v * 1.4)
            cars = []
            for k in sn.live_cars():
                cx, _cy, cz, _ch = sn.car(k)
                rx, rz = cx - x, cz - z
                along, lat = rx * fx + rz * fz, rx * fz - rz * fx
                pv = oprev.get(k); oprev[k] = (cx, cz, sn.f)
                ospd = ((cx - pv[0]) * fx + (cz - pv[1]) * fz) * 30.0 / max(1, sn.f - pv[2]) if pv and sn.f > pv[2] else 0.0
                cars.append((along, lat, ospd))

            def corridor(c0, extra=0.0, back=-400.0):          # nearest car in the corridor centred c0 (car frame)
                best_ = None
                for along, lat, ospd in cars:
                    lim = reach + extra + (max(0.0, -ospd) * 1.5)   # oncoming: the closing speed counts
                    if back < along < lim and abs(lat - c0) < (300 if slow else 520) and (best_ is None or along < best_[0]):
                        best_ = (along, ospd)
                return best_
            ob = corridor(0.0, back=0.0)                         # the car in front (one beside / behind does not count)
            # overtaking: a slower car ahead in our lane -> the free neighbour lane (+-900 off the path), then back;
            # stuck behind a standing car for 2 s (parked in the lane, a queue): the side whose nearest car is farthest
            if hold > 0:
                hold -= 1
            blocked = blocked + 1 if ob is not None and v < 250 else 0
            if slow:                                             # #78: no lane changes in an alley / gate
                shift = 0.0
            elif ob is not None and ob[1] < 0.8 * min(vcap[i], v_top) and ob[0] < max(2600.0, v * 0.9) and hold == 0:
                cands = [c_ for c_ in sorted((shift - 900.0, shift + 900.0, -900.0, 900.0), key=abs) if abs(c_) <= 1300 and c_ != shift]
                pick = next((c_ for c_ in cands if corridor(c_ - self_lat, extra=1500.0) is None), None)
                if pick is None and blocked > 60:
                    pick = max(cands, key=lambda c_: (corridor(c_ - self_lat, back=-200.0) or (1e9, 0))[0])
                    blocked = 0
                if pick is not None:
                    shift, hold = pick, 45
                    self.stats["overtake"] = self.stats.get("overtake", 0) + 1
            elif shift != 0.0 and hold == 0 and corridor(-self_lat, extra=600.0) is None:
                shift, hold = 0.0, 30                            # back into the lane
            if ob is not None and ob[0] > 0:                    # follow: stop 1000 behind it at the follow braking rate
                gap = ob[0] - 1000.0
                vt = min(vt, max(0.0, ob[1] + 1.2 * gap), math.sqrt(max(0.0, ob[1]) ** 2 + 2 * 1800.0 * max(0.0, gap)))
                self.stats["follow"] += 1
            names = []
            if rev > 0:
                rev -= 1
                names = ["square", "left" if err > 0 else "right"]   # reversing: the wheels act the other way
            else:
                if v < vt:
                    names.append("cross")
                elif v > vt + 250:
                    names.append("square"); self.stats["brake"] += 1
                e2 = err - 0.12 * om                             # yaw-rate damping (Driver 1 ramps its wheels)
                if abs(e2) > 0.035:
                    names.append("right" if e2 > 0 else "left")
                if v < 150 and "cross" in names:
                    stuck += 1
                    if stuck > 45:
                        rev, stuck = 30, 0
                        self.stats["stuck"] += 1
                else:
                    stuck = 0
                # #77: pushing into a wall while bouncing (v jitters above 150, the counter above never fills): under
                # 400 of progress in 75 frames of throttle = stuck too (M7: the parked car faces the compound wall)
                if "cross" in names and not rev:
                    pushed.append((sn.f, x, z))
                    while pushed and sn.f - pushed[0][0] > 75:
                        pushed.pop(0)
                    if len(pushed) > 40 and sn.f - pushed[0][0] >= 70 and math.hypot(x - pushed[0][1], z - pushed[0][2]) < 400:
                        rev, stuck, pushed = 40, 0, []
                        self.stats["stuck"] += 1
                else:
                    pushed = []
            self.press(mask(*names) if names else 0xFFFF)
            if self.stats["decisions"] % 60 == 0:
                self.log("drive", "f %d i %d/%d v %.0f vt %.0f err %+.2f xte %.0f dist %.0f shift %.0f%s" % (
                    sn.f - f_start, i, n, v, vt, err, xte, dist, shift, " car ahead %.0f" % ob[0] if ob else ""))
        self.press(0xFFFF)
        return (self.frame() - f_start) / 30.0, dist, reason
