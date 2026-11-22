"""C268 #87 (Infrastructure #87): the bot's driver for Driver 2's timers at x1.0 - a test tool for the runner's u2_mission
bot tier, built on autopilot.Pilot (the same pad / snapshot plumbing). Pilot.race(path, goal, ...) replaces drive() /
chase() for road routes: it drives like a decent player instead of a cautious civilian.

Measured limits (Driver 1 physics, the D2 cities' cars; #81 C294 + #87 grip runs, c294_speed PADS):
- top speed ~8050 D1/s, full throttle 0 -> 3850 / 5750 / 7020 / 7870 at 2 / 4 / 6 / 10 s (a ~ (8050 - v) / 3.1);
- braking from 7600: 46 frames / 5356 D1 (~5000 D1/s^2); bot plans with A_BRAKE (default 4200) = late braking;
- full lock at ~4700 D1/s: ~4000-5000 D1/s^2 lateral for ~1 s, then the car slides / spins -> cornering speed
  sqrt(A_LAT x radius), A_LAT default 3600 (2600 before).
Speed = the curve caps of the path ahead under the braking envelope (no fixed cap below top speed).

Traffic (every live car, its velocity from the car record +0x40 / +0x48): a short look into the future instead of
fixed corridors. Candidates = the road's lanes (Driver 2's lane grid: (NumLanes & 15) lanes of 512 D2 each side of the
centre line; the route runs `right` (300 D2) right of the centre) x speed policies (go / hold / brake / hard brake). For
each, the bot's own body is moved along the path (lateral move into the lane at a limited rate) and every car is moved
at its velocity; the first time the two boxes overlap (both cars' oriented half sizes + a margin) is that candidate's
conflict time. The bot keeps its lane while 'go' is clear over the horizon (~0.6 s + v / 3000, max 3 s), else takes the
clear lane nearest to the route (right-hand lanes cost less than oncoming ones), else follows the car in its lane at
the car's speed (stop gap 900 + 0.35 s) or, for a crossing / oncoming car, the first clear braking policy. No dodge
inside a curve beyond the road width.

Steering: pure pursuit on the path + the lane offset (the offset moves at a limited lateral rate), the wanted yaw rate
2 v sin(alpha) / Ld against the measured yaw rate (digital LEFT / RIGHT; Driver 1 ramps the wheels while held)."""
import math, os, struct, time

from autopilot import Pilot, Snap, mask, wrap, CAR0, CARSZ, SNAP0

_E = os.environ
D2 = 1.32
LANE_MAX = float(_E.get("BOT_LANEMAX", "1500"))
ONCOMING = _E.get("BOT_ONCOMING", "0") == "1"
LOGN = int(_E.get("BOT_LOGN", "0"))     # overtaking through the oncoming lanes (off by default)   # lanes farther than this from the route are not used (D1)
HL, HW = 540.0, 215.0                    # a car's half length / width (D1; C150 boxes ~173..245 x 520)


def _vel(sn, k):
    o = CAR0 - SNAP0 + k * CARSZ
    vx, _vy, vz = struct.unpack_from("<3i", sn.raw, o + 0x40)
    return vx / 4096.0 * 30.0, vz / 4096.0 * 30.0


Snap.vel = _vel


def _prep(path, a_lat, a_brake, v_top, vmax):
    n = len(path)
    cum = [0.0]
    for i in range(n - 1):
        cum.append(cum[-1] + math.dist(path[i], path[i + 1]))
    W = 900.0
    curv = [0.0] * n
    for i in range(n):
        j0, j1 = i, i
        while j0 > 0 and cum[i] - cum[j0] < W:
            j0 -= 1
        while j1 < n - 1 and cum[j1] - cum[i] < W:
            j1 += 1
        if j0 < i < j1:
            a0 = math.atan2(path[i][0] - path[j0][0], path[i][1] - path[j0][1])
            a1 = math.atan2(path[j1][0] - path[i][0], path[j1][1] - path[i][1])
            curv[i] = wrap(a1 - a0) / max(cum[j1] - cum[j0], 1.0)          # signed (+ = right turn)
    cap = [min(v_top, math.sqrt(a_lat / abs(k))) if abs(k) > 1e-7 else v_top for k in curv]
    if vmax is not None:
        cap = [min(c, vm) if vm else c for c, vm in zip(cap, vmax)]
    env = list(cap)
    for i in range(n - 2, -1, -1):
        env[i] = min(env[i], math.sqrt(env[i + 1] ** 2 + 2 * a_brake * (cum[i + 1] - cum[i])))
    hd = [math.atan2(path[min(n - 1, i + 1)][0] - path[max(0, i - 1)][0], path[min(n - 1, i + 1)][1] - path[max(0, i - 1)][1]) for i in range(n)]
    return cum, curv, cap, env, hd


def _at(path, cum, hd, i0, s, start=None):
    """point + heading on the path `s` beyond index i0 (linear); start = an index known to lie at or before it"""
    n = len(path)
    t = cum[i0] + s
    i = i0 if start is None else start
    while i < n - 2 and cum[i + 1] < t:
        i += 1
    seg = cum[i + 1] - cum[i] if i + 1 < n else 1.0
    u = 0.0 if seg <= 0 else max(0.0, min(1.0, (t - cum[i]) / seg))
    a, b = path[i], path[min(n - 1, i + 1)]
    return a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, hd[i], i


def _race(self, path, goal, timeout=600.0, a_lat=None, a_brake=None, v_top=None, goal_every=12, vmax=None, lanes=None,
          right=300.0, target=None, gap=2600.0, log_every=60, offsets=None, gap_max=None, oncoming=None, vcap_fn=None):
    """drive `path` (D1 (x, z)) until goal(); lanes = per point lanes per side (autopilot.dense_route info['lanes'],
    0 = no lane changes there); target(snap) -> (x, z) = a moving car to keep `gap` behind (chases); returns (game s,
    distance, reason)"""
    a_lat = float(a_lat or _E.get("BOT_ALAT", "3600"))
    a_brake = float(a_brake or _E.get("BOT_ABRAKE", "4200"))
    v_top = float(v_top or _E.get("BOT_VTOP", "8100"))
    if any(math.dist(path[q], path[q + 1]) > 450.0 for q in range(len(path) - 1)):
        # #87: resample to <= 400 (the route index / cross-track error use path POINTS: a 5400 gap at a chase start
        # read as 'off the route' and turned the car round)
        P2, L2, V2 = [path[0]], [(lanes or [0] * len(path))[0]], [(vmax[0] if vmax else None)]
        for q in range(len(path) - 1):
            a, b = path[q], path[q + 1]
            k = max(1, int(math.ceil(math.dist(a, b) / 400.0)))
            for j in range(1, k + 1):
                P2.append((a[0] + (b[0] - a[0]) * j / k, a[1] + (b[1] - a[1]) * j / k))
                L2.append((lanes or [0] * len(path))[q + 1 if j == k else q] if lanes else 0)
                V2.append((vmax[q + 1] if j == k else vmax[q]) if vmax else None)
        path, lanes, vmax = P2, (L2 if lanes else None), (V2 if vmax else None)
    n = len(path)
    lanes = lanes or [0] * n
    if vmax is None and any(lanes):                  # off the road network (a lead-in through a yard): <= OFFROAD_V
        vmax = [float(_E.get("OFFROAD_V", "3000")) if l_ == 0 else None for l_ in lanes]
        vmax[-1] = None
    cum, curv, cap, env, hd = _prep(path, a_lat, a_brake, v_top, vmax)
    sn = self.snap()
    f_start, i, t0, dist, reason = sn.f, None, time.time(), 0.0, "timeout"
    prev, rev, stuck, pushed, lat_cmd, lane, hold = None, 0, 0, [], 0.0, 0.0, 0
    jam, ignore, best_prev, good_i = 0, 0, 0.0, 0
    best_i, best_f = -1, sn.f
    tgt_i, tgt_prev, tgt_v = [0], [None], [0.0]
    st = self.stats
    for k_ in ("lane", "follow", "brake", "yield", "stuck", "hits"):
        st.setdefault(k_, 0)
    lastv = 0.0
    while time.time() - t0 < timeout:
        sn = self.snap()
        if prev and sn.f == prev[2]:
            continue
        st["decisions"] += 1
        if st["decisions"] % goal_every == 0 and goal():
            reason = "goal"
            break
        x, _y, z, h = sn.car(0)
        vx, vz = _vel(sn, 0)
        v = math.hypot(vx, vz)
        if prev:
            df = max(1, sn.f - prev[2])
            om = wrap(h - prev[3]) * 30.0 / df
            dist += math.hypot(x - prev[0], z - prev[1])
        else:
            om = 0.0
        prev = (x, z, sn.f, h)
        # -- where on the path ----------------------------------------------------------------------------------------
        rng = range(n) if i is None else range(max(0, i - (25 if prev and best_prev > 1600.0 ** 2 else 4)), min(n, i + 50))
        best, bi = 1e18, (i or 0)
        for j in rng:
            d = (path[j][0] - x) ** 2 + (path[j][1] - z) ** 2
            if d < best:
                best, bi = d, j
        i = bi
        best_prev = best
        if i >= n - 1:
            reason = "path end"
            break
        st["max_xte"] = max(st["max_xte"], int(math.sqrt(best)))
        ph = hd[i]
        fx, fz = math.sin(ph), math.cos(ph)                 # path direction / right normal
        rx, rz = fz, -fx
        self_lat = (x - path[i][0]) * rx + (z - path[i][1]) * rz
        # -- speed from the path: the braking envelope ahead (+ the off-road caps) -----------------------------------
        vt = env[i]
        tp = target(sn) if target else None
        ahead = None
        if tp is not None:                                  # chase: keep `gap` behind the target along the path (the
            ti = tgt_i[0]                                   # stream car drives this path; it is immovable)
            bd, bj = 1e18, ti
            for j in range(max(0, ti - 3), min(n, ti + 80)):
                d = (path[j][0] - tp[0]) ** 2 + (path[j][1] - tp[1]) ** 2
                if d < bd:
                    bd, bj = d, j
            tgt_i[0] = bj
            ahead = cum[bj] - cum[i] if bd < 4000.0 ** 2 else math.hypot(tp[0] - x, tp[1] - z)
            if tgt_prev[0] is not None and sn.f > tgt_prev[0][2]:
                tv_ = math.hypot(tp[0] - tgt_prev[0][0], tp[1] - tgt_prev[0][1]) * 30.0 / (sn.f - tgt_prev[0][2])
                tgt_v[0] = 0.6 * tgt_v[0] + 0.4 * tv_
            tgt_prev[0] = (tp[0], tp[1], sn.f)
            if ahead < gap * 1.3:                           # close: its speed + the gap error (never into it)
                vt = min(vt, max(0.0, tgt_v[0] + 1.0 * (ahead - gap)))
            st["max_gap"] = max(st.get("max_gap", 0), int(ahead))
        if vcap_fn is not None:                             # #87: a mission's own pace (M3: stay with the train)
            c_ = vcap_fn(sn, x, z)
            if c_ is not None:
                vt = min(vt, c_)
        # -- traffic: candidates lane x policy, first conflict time --------------------------------------------------
        nl = lanes[i]
        H = min(3.0, 0.6 + v / 3000.0)
        cars = []
        reach = v * H + 3000.0
        for k in sn.live_cars():
            if k == getattr(self, "chase_slot", None) and tp is not None:
                continue                                    # the chased car: the gap rule above (no lane change for it)
            cx, _cy, cz, ch = sn.car(k)
            if (cx - x) ** 2 + (cz - z) ** 2 > reach * reach:
                continue
            cvx, cvz = _vel(sn, k)
            if ignore > 0:
                continue
            hx_, hz_ = math.sin(h), math.cos(h)
            if (cx - x) * hx_ + (cz - z) * hz_ < HL * 0.6:    # beside / behind us now: braking cannot help, not a
                continue                                      # forward conflict (a car against our flank froze the bot)
            cars.append((cx, cz, cvx, cvz, ch))
        if offsets is not None and not (vmax is not None and vmax[i]):
            offs = list(offsets)
        elif nl > 0:                                        # (lanes 0 = off-road legs / lead-ins: no lane changes)
            c2 = right * D2
            offs = [((256.0 + 512.0 * q) * D2 - c2) for q in range(nl)] + [(-(256.0 + 512.0 * q) * D2 - c2) for q in range(nl)]
            onc = ONCOMING if oncoming is None else oncoming
            if not onc and nl >= 1:                         # the first oncoming lane only on a long straight with no
                k_, straight_ = i, True                     # oncoming car in sight (head-on jams at junctions cost ~30 s)
                while k_ < n - 1 and cum[k_] - cum[i] < max(6000.0, v * 3.0):
                    if abs(curv[k_]) > 1.0 / 20000.0:
                        straight_ = False
                        break
                    k_ += 1
                o1 = -256.0 * D2 - c2
                if straight_ and not any((cx_ - x) * fx + (cz_ - z) * fz > -HL and (cvx_ * fx + cvz_ * fz) < -300.0
                                         and abs((cx_ - path[i][0]) * rx + (cz_ - path[i][1]) * rz - o1) < 1100.0
                                         for (cx_, cz_, cvx_, cvz_, _ch) in cars):
                    offs = [o for o in offs if o > -400.0 or abs(o - o1) < 1.0]
                    onc = True
            offs = [o for o in offs if abs(o) < LANE_MAX and (onc or o > -400.0)]   # #87: oncoming lanes: see above
            k_ = i
            while k_ < n - 1 and cum[k_] - cum[i] < max(3000.0, v * 1.5):   # no lane change into a curve
                if abs(curv[k_]) > 1.0 / 9000.0:
                    offs = [o for o in offs if abs(o - lane) < 1.0 or abs(o) < 1.0]
                    break
                k_ += 1
            if not any(abs(o) < 1.0 for o in offs):
                offs.append(0.0)
        else:
            offs = [0.0]
        if lane not in offs:
            offs.append(lane)
        lr = max(600.0, min(1700.0, v * 0.25))              # lateral move rate into a lane (D1 / s)
        DT = 0.1
        steps = int(H / DT + 0.5)

        def conflict(off, pol):
            """first time (s) the bot's body (path + lateral move to `off`, speed policy) overlaps a car; H+ = none"""
            vv, s_, l_ = v, 0.0, self_lat
            t, ii = 0.0, i
            for q in range(steps):
                t += DT
                if pol == 0:
                    vv = vv + (8050.0 - vv) / 3.1 * DT
                elif pol == 2:
                    vv = max(0.0, vv - 2500.0 * DT)
                elif pol == 3:
                    vv = max(0.0, vv - 4800.0 * DT)
                s_ += vv * DT
                if off > l_:
                    l_ = min(off, l_ + lr * DT)
                else:
                    l_ = max(off, l_ - lr * DT)
                px, pz, phh, ii = _at(path, cum, hd, i, s_, ii)
                sx, sz = math.sin(phh), math.cos(phh)
                px += sz * l_
                pz -= sx * l_
                for (cx, cz, cvx, cvz, ch) in cars:
                    dx, dz = cx + cvx * t - px, cz + cvz * t - pz
                    a = dx * sx + dz * sz
                    if abs(a) > 2600.0:
                        continue
                    b = dx * sz - dz * sx
                    dh = ch - phh
                    c_, s2 = abs(math.cos(dh)), abs(math.sin(dh))
                    if abs(a) < HL + c_ * HL + s2 * HW + 200.0 and abs(b) < HW + s2 * HL + c_ * HW + 110.0:
                        return t, (cx, cz, cvx, cvz, ch)
            return 99.0, None
        if hold > 0:
            hold -= 1
        cur_t, cur_car = conflict(lane, 0) if cars else (99.0, None)
        pick = lane

        def value(o, t_, c_):
            """what a lane is worth (D1 / s we could hold there): clear = the path's speed; a car going our way = its speed
            (we would follow it); an oncoming / crossing / standing car = 0 (minus a little for later conflicts)"""
            if t_ >= H:
                return env[i]
            cvx_, cvz_ = c_[2], c_[3]
            av = cvx_ * fx + cvz_ * fz
            if av > 0.5 * math.hypot(cvx_, cvz_) and av > 300.0:
                return min(env[i], av)
            return -1000.0 + 300.0 * t_
        if cur_t < H and len(offs) > 1:
            def cost(o):                                      # D1 / s: away from the route, into oncoming lanes, changing
                return abs(o) * 0.25 + (900.0 if o < -400.0 else 0.0) + (400.0 if o != lane else 0.0)
            here_v = value(lane, cur_t, cur_car) - cost(lane)
            best_v = here_v
            for o in offs:
                if o == lane:
                    continue
                t_, c_ = conflict(o, 0)
                if t_ < 1.0 and c_ is not None and value(o, t_, c_) <= 0:
                    continue                                  # never into a lane with something right there
                w_ = value(o, t_, c_) - cost(o)
                if w_ > best_v + 300.0:
                    best_v, pick = w_, o
        elif lane != 0.0 and hold == 0 and 0.0 in offs and cars:   # back to the route's lane when it is clear
            t_, _c = conflict(0.0, 0)
            if t_ >= H:
                pick = 0.0
        elif lane != 0.0 and not cars and hold == 0:
            pick = 0.0
        if pick != lane:
            lane, hold = pick, 20
            st["lane"] += 1
            cur_t, cur_car = conflict(lane, 0) if cars else (99.0, None)
        if lane not in offs and hold == 0:                   # the road narrowed: back to the nearest lane
            lane = min(offs, key=lambda o: abs(o - lane))
        if cur_t < H and cur_car is not None:
            cx, cz, cvx, cvz, ch = cur_car
            along_v = cvx * fx + cvz * fz                     # its speed along our path
            if along_v > 0.5 * math.hypot(cvx, cvz) and along_v > 300.0:   # a car in front going our way: follow it
                gap_ = (cx - x) * fx + (cz - z) * fz - 2 * HL - 500.0 - 0.35 * v
                vf = min(along_v + 1.0 * gap_, math.sqrt(max(0.0, along_v) ** 2 + 2 * 3000.0 * max(0.0, gap_)))
                vt = min(vt, max(0.0, vf))
                st["follow"] += 1
            elif cur_t < v / 4200.0 + 0.8:                    # crossing / oncoming / standing, near: brake as needed
                for pol, slow in ((1, None), (2, v - 600.0), (3, 0.0)):
                    t_, _c = conflict(lane, pol)
                    if t_ >= H:
                        vt = min(vt, v if slow is None else slow)
                        break
                else:
                    vt = min(vt, v - 600.0)
                st["yield"] += 1
                if v < 250.0:
                    jam += 1
                    if jam > 60:                              # standing for 2 s for a car that does not go: ignore
                        ignore, jam = 45, 0                   # traffic for 1.5 s (creep past / the stuck rules)
                        st["jam"] = st.get("jam", 0) + 1
            else:
                jam = 0
        else:
            jam = 0
        if ignore > 0:
            ignore -= 1
        # -- steering: pure pursuit on the path + lane offset ---------------------------------------------------------
        step_ = lr / 30.0 * 2
        lat_cmd = min(lane, lat_cmd + step_) if lane > lat_cmd else max(lane, lat_cmd - step_)
        slow = vmax is not None and vmax[i]
        Ld = max(700.0, v * 0.30 + 500.0) if slow else max(1100.0, v * 0.42 + 600.0)
        xte = math.sqrt(best)
        ia = i
        if xte < 500.0:
            good_i = i                                      # the last route point we were on (reachable: we came from it)
        lim = 1000.0 if slow else 1600.0
        if xte > lim:                                        # off the route (a missed turn, pushed aside): back to the
            Ld = 400.0                                      # last route point we were on (the nearest one may lie
            lane = lat_cmd = 0.0                            # behind a wall), slowly, in the route's lane
            ia = min(i, good_i + 1)
            vt = min(vt, (1200.0 if slow else 1800.0) + xte * 0.3)
            st["offroute"] = st.get("offroute", 0) + 1
        ax_, az_, ah_, _ii = _at(path, cum, hd, ia, Ld)
        ax_ += math.cos(ah_) * lat_cmd
        az_ -= math.sin(ah_) * lat_cmd
        want = math.atan2(ax_ - x, az_ - z)
        alpha = wrap(want - h)
        Lr = max(400.0, math.hypot(ax_ - x, az_ - z))
        om_want = 2.0 * max(v, 800.0) * math.sin(alpha) / Lr
        if abs(alpha) > math.pi / 2:                        # the aim point behind us (pure pursuit's sin -> 0): turn
            om_want = math.copysign(3.0, alpha)             # hard towards it, slowly
            vt = min(vt, 1500.0)
        if i > best_i:                                       # #87: no route progress for 5 s (wedged off the route among
            best_i, best_f = i, sn.f                         # cars / kerbs): back off 1.5 s, traffic ignored 2 s
        elif sn.f - best_f > 150 and rev == 0:
            rev, ignore, best_f = 45, 60, sn.f
            st["unwedge"] = st.get("unwedge", 0) + 1
        names = []
        if rev > 0:
            rev -= 1
            names = ["square", "left" if alpha > 0 else "right"]
        else:
            if v < vt - 40.0:
                names.append("cross")
            elif v > vt + 200.0:
                names.append("square")
                st["brake"] += 1
            e = om_want - om
            if abs(e) > 0.06 + 0.02 * (v / 4000.0):
                names.append("right" if e > 0 else "left")
            if v < 150 and "cross" in names:
                stuck += 1
                if stuck > 45:
                    rev, stuck = 30, 0
                    st["stuck"] += 1
            else:
                stuck = 0
            if "cross" in names:
                pushed.append((sn.f, x, z))
                while pushed and sn.f - pushed[0][0] > 75:
                    pushed.pop(0)
                if len(pushed) > 40 and sn.f - pushed[0][0] >= 70 and math.hypot(x - pushed[0][1], z - pushed[0][2]) < 400:
                    rev, stuck, pushed = 40, 0, []
                    st["stuck"] += 1
            else:
                pushed = []
        self.press(mask(*names) if names else 0xFFFF)
        if st["decisions"] <= LOGN:                          # test aid BOT_LOGN=n: the first n decisions in full
            self.log("d", "f %d i %d x %d z %d h %.0f v %.0f om %.2f alpha %.2f omw %.2f Ld %.0f aim %d %d lane %.0f vt %.0f %s" % (
                sn.f - f_start, i, x, z, math.degrees(h), v, om, alpha, om_want, Ld, ax_, az_, lane, vt, "+".join(names)))
        if lastv - v > 900.0 and st["hits"] < 15:           # a hit (test-tool log): what was around
            st["hits"] += 1
            self.log("hit", "f %d i %d v %.0f -> %.0f lane %.0f self %.0f cars %d conflict %.1f" % (
                sn.f - f_start, i, lastv, v, lane, self_lat, len(cars), cur_t))
        lastv = v
        if st["decisions"] % log_every == 0:
            self.log("race", "f %d i %d/%d v %.0f vt %.0f env %.0f lane %.0f self %.0f nl %d cars %d conflict %.1f dist %.0f%s" % (
                sn.f - f_start, i, n, v, vt, env[i], lane, self_lat, nl, len(cars), cur_t, dist,
                "" if ahead is None else " ahead %.0f target v %.0f" % (ahead, tgt_v[0])))
    self.press(0xFFFF)
    return (self.frame() - f_start) / 30.0, dist, reason


Pilot.race = _race
