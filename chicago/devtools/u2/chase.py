"""C268 #79 (Infrastructure #79): the pad-only bot for chase missions and traffic (a test tool for the runner's u2_mission
bot tier, built on autopilot.Pilot: the same pad / snapshot plumbing and CivSteerAngle-style steering).

Pilot.chase(target, goal, trail0=None, vmax=None, ...): follow a path until goal(). The path is `trail0` (a fixed D1
route, e.g. Driver 2's road route of a point mission) and/or the trail of a moving target (target(snap) -> (x, z) in D1 or
None, appended as it moves: the chase stream car drives Driver 2's roads, so its trail is drivable).
- steering: CivSteerAngle - aim at the path point `look` ahead (+ the lane offset), yaw-rate damped digital pad;
- speed: the path's curvature cap under a braking envelope; a moving target is followed at `gap` (its speed + the gap
  error: no ramming, Driver 2's chase car is immovable); per-point caps `vmax` (off-road lead-ins);
- traffic (#79 task 2, CivAccelTrafficRules + a lane choice): every live car is put into path coordinates (distance
  along the path ahead, signed offset from it); lanes are offsets -1300..+1300 from the path; each lane's free distance =
  the nearest car whose body overlaps it (closing speed counted for oncoming cars); the bot keeps its lane unless another
  is clearly freer and the way across is clear, and brakes so it stops 900 short of the nearest car in the lane it is in
  (moving cars: their speed + the gap). Stuck (no progress under throttle): reverse with the wheels turned away.
Not tuned to one run: the rules are geometric (body widths, braking distances), the same for every mission."""
import math, time

from autopilot import Pilot, mask, wrap

LANES = (-1300.0, -900.0, -450.0, 0.0, 450.0, 900.0, 1300.0)
HALF_W = 360.0                       # half a car width + margin (D1)


def _path_frame(trail, cum, i, x, z):
    """(origin, unit direction, right normal) of the path near index i"""
    n = len(trail)
    a, b = trail[max(0, min(i, n - 2))], trail[max(1, min(i + 1, n - 1))]
    dx, dz = b[0] - a[0], b[1] - a[1]
    ln = math.hypot(dx, dz) or 1.0
    ux, uz = dx / ln, dz / ln
    return a, (ux, uz), (uz, -ux)


# -- #79 local planner (dynamic-window style): which steering arc stays clear longest -------------------------------------
ARCS = (-1.6, -1.0, -0.5, -0.2, 0.0, 0.2, 0.5, 1.0, 1.6)   # yaw rates (rad / s; + = right)
HORIZON, DT = 1.5, 0.1


def _arcs(self, x, z, h, v, movers, aim, t_static=HORIZON):
    """for each yaw rate: (seconds until the predicted body hits a moving car or a static box, heading error to the aim
    at the end); movers = [(x, z, vx, vz)] (D1 per s); static boxes = Driver 2's collision boxes (offroad.Planner, the
    city's objects as our levels keep them) through self.d1_to_d2 when set"""
    P, conv = getattr(self, "planner", None), getattr(self, "d1_to_d2", None)
    out = []
    vv = max(v, 300.0)
    for om in ARCS:
        px, pz, ph, hit = x, z, h, HORIZON
        t = 0.0
        while t < HORIZON - 1e-6:
            t += DT
            ph += om * DT
            px += math.sin(ph) * vv * DT
            pz += math.cos(ph) * vv * DT
            sh_, ch_ = math.sin(ph), math.cos(ph)
            for (cx, cz, cvx, cvz) in movers:                  # the other body in our predicted frame: 2 half
                qx, qz = cx + cvx * t - px, cz + cvz * t - pz   # widths + margin across, a car length along
                if abs(qx * sh_ + qz * ch_) < 1000.0 and abs(qx * ch_ - qz * sh_) < 430.0:
                    hit = t - DT
                    break
            if hit < HORIZON:
                break
            if P is not None and conv is not None and t <= t_static + 1e-6:
                x2, z2 = conv(px, pz)
                if P.blocked(int(x2) // 64 * 64, int(z2) // 64 * 64):
                    hit = t - DT
                    break
        ah = math.atan2(aim[0] - px, aim[1] - pz)
        out.append((om, hit, abs(wrap(ah - ph))))
    return out


def _chase(self, target, goal, timeout=600.0, gap=2600.0, a_lat=2600.0, v_top=6500.0, body=1040.0, goal_every=12,
           trail0=None, vmax=None, slow_lanes=False, use_dwa=True):
    trail, cum, caps = [], [], []
    for p in (trail0 or []):
        if trail:
            cum.append(cum[-1] + math.dist(trail[-1], p))
        else:
            cum.append(0.0)
        trail.append(tuple(p))
    caps = list(vmax) if vmax else [None] * len(trail)
    sn = self.snap()
    f_start, i, t0, dist, rev, stuck, prev, reason = sn.f, 0, time.time(), 0.0, 0, 0, None, "timeout"
    oprev, shift, hold, tprev, pushed, tv, first = {}, 0.0, 0, None, [], 0.0, True
    mv_prev = {}
    while time.time() - t0 < timeout:
        sn = self.snap()
        if prev and sn.f == prev[2]:
            continue
        self.stats["decisions"] += 1
        if self.stats["decisions"] % goal_every == 0 and goal():
            reason = "goal"
            break
        x, _y, z, h = sn.car(0)
        tp = target(sn) if target else None
        if tp is not None and (not trail or math.dist(trail[-1], tp) > 150.0):
            if not trail:
                trail.append((x, z)); cum.append(0.0); caps.append(None)   # from where we are to the target
            cum.append(cum[-1] + math.dist(trail[-1], tp)); trail.append(tp); caps.append(None)
        if prev:
            df = max(1, sn.f - prev[2])
            step = math.hypot(x - prev[0], z - prev[1])
            v = step * 30.0 / df
            om = wrap(h - prev[3]) * 30.0 / df
            dist += step
        else:
            v, om = 0.0, 0.0
        prev = (x, z, sn.f, h)
        if tp is not None and tprev is not None and sn.f > tprev[2]:
            tv = 0.8 * tv + 0.2 * math.hypot(tp[0] - tprev[0], tp[1] - tprev[1]) * 30.0 / (sn.f - tprev[2])
        if tp is not None:
            tprev = (tp[0], tp[1], sn.f)
        n = len(trail)
        if n < 2:
            self.press(0xFFFF)
            continue
        best, bi = 1e18, i
        for j in (range(n) if first else range(max(0, i - 3), min(n, i + 60))):
            d = (trail[j][0] - x) ** 2 + (trail[j][1] - z) ** 2
            if d < best:
                best, bi = d, j
        first = False
        i = bi
        self.stats["max_xte"] = max(self.stats["max_xte"], int(math.sqrt(best)))
        if target is None and i >= n - 1:
            reason = "path end"
            break
        ahead = cum[-1] - cum[i] + (math.dist(trail[-1], tp) if tp else 0.0)   # path distance to the target / the end
        slow = caps[i] is not None and caps[i] < v_top
        look = max(700.0, v / 30.0 * 10 + body * 0.5) if slow else max(1000.0, v / 30.0 * 12 + body * 0.5)
        j = i
        while j < n - 1 and cum[j] - cum[i] < look:
            j += 1
        org, (ux, uz), (rx_, rz_) = _path_frame(trail, cum, i, x, z)
        self_lat = (x - org[0]) * rx_ + (z - org[1]) * rz_
        # -- the path's speed caps ahead (curvature, per-point caps), braking envelope -------------------------------
        vt = v_top
        k = i
        while k < n - 1 and cum[k] - cum[i] < max(2500.0, v * 1.5):
            if caps[k] is not None:
                vt = min(vt, math.sqrt(caps[k] ** 2 + 2 * 2400.0 * (cum[k] - cum[i])))
            k0, k1 = k, k
            while k0 > 0 and cum[k] - cum[k0] < 900.0:
                k0 -= 1
            while k1 < n - 1 and cum[k1] - cum[k] < 900.0:
                k1 += 1
            if k0 < k < k1:
                a0 = math.atan2(trail[k][0] - trail[k0][0], trail[k][1] - trail[k0][1])
                a1 = math.atan2(trail[k1][0] - trail[k][0], trail[k1][1] - trail[k][1])
                cv = abs(wrap(a1 - a0)) / max(cum[k1] - cum[k0], 1.0)
                if cv > 1e-7:
                    vt = min(vt, math.sqrt(a_lat / cv + 2 * 2400.0 * (cum[k] - cum[i])))
            k += 1
        vt_curve = vt
        if tp is not None and ahead < gap:                        # a moving target: its speed + the gap error
            vt = min(vt, max(0.0, tv + 1.2 * (ahead - gap * 0.7)))
        elif tp is None and ahead < 3000:                          # the end of a fixed path: arrive slowly
            vt = min(vt, max(1500.0, ahead))
        # -- traffic in path coordinates -------------------------------------------------------------------------------
        tk = getattr(self, "chase_slot", None)
        cars = []
        for kk in sn.live_cars():
            if kk == tk:
                continue                                          # the chased car: the gap rule above
            cx, _cy, cz, _ch = sn.car(kk)
            along, lat = (cx - org[0]) * ux + (cz - org[1]) * uz, (cx - org[0]) * rx_ + (cz - org[1]) * rz_
            along -= (x - org[0]) * ux + (z - org[1]) * uz         # from us
            pv = oprev.get(kk)
            oprev[kk] = (cx, cz, sn.f)
            ospd = ((cx - pv[0]) * ux + (cz - pv[1]) * uz) * 30.0 / max(1, sn.f - pv[2]) if pv and sn.f > pv[2] else 0.0
            # near cars in our own heading frame (a curved path skews the path frame): whichever puts it nearer the lane
            hx, hz = math.sin(h), math.cos(h)
            a2, l2 = (cx - x) * hx + (cz - z) * hz, (cx - x) * hz - (cz - z) * hx
            if 0.0 < a2 < 2500.0 and abs(l2 - (self_lat_prev if False else 0.0)) < abs(lat - shift) and abs(l2) < 900.0:
                along, lat = a2, shift + l2
            if -600.0 < along < max(3000.0, v * 2.5) and abs(lat) < 2200.0:
                cars.append((along, lat, ospd))
        lanes = (0.0,) if (slow or slow_lanes) else LANES

        def free(c0, back=-250.0):
            """distance to the nearest car overlapping lane c0 (body width both sides) and its speed along the path"""
            best_ = (1e9, v_top)
            for along, lat, ospd in cars:
                if along > back and abs(lat - c0) < 2 * HALF_W + 120.0:
                    eff = along - max(0.0, -ospd) * 0.8                # oncoming: the closing distance shrinks
                    if eff < best_[0]:
                        best_ = (eff, ospd)
            return best_
        cur = free(shift)
        if hold > 0:
            hold -= 1
        # a lane change only for a car in the way within ~2.5 s, on a straight bit of path (none in curves)
        blocked = getattr(self, "_blocked", 0)
        blocked = blocked + 1 if cur[0] < 1800.0 and v < 600.0 else 0
        self._blocked = blocked
        straight = vt_curve >= min(v_top, 7000.0) * 0.9 or blocked > 45   # (a standing car for 1.5 s: around it anyway)
        if len(lanes) > 1 and hold == 0 and shift != 0.0 and (cur[0] > max(3000.0, v * 2.0) or not straight):
            if all(not (-500.0 < along < 900.0 and min(self_lat, 0.0) - 2 * HALF_W < lat < max(self_lat, 0.0) + 2 * HALF_W) for along, lat, _o in cars):
                shift, hold = 0.0, 30                             # back onto the path line
        if len(lanes) > 1 and hold == 0 and straight and cur[0] < max(2500.0, v * 2.5) and cur[1] < max(v, 1200.0) - 400.0:
            def score(c0):
                d_, o_ = free(c0)
                s_ = min(d_, 4000.0) + (o_ if d_ < 4000.0 else 0.0) * 0.5 - 0.35 * abs(c0) - (0.0 if c0 == shift else 600.0)
                return s_
            pick = max(lanes, key=score)
            if pick != shift and score(pick) > score(shift) + 400.0:
                lo, hi = sorted((self_lat, pick))
                across = all(not (-500.0 < along < 900.0 and lo - 2 * HALF_W < lat < hi + 2 * HALF_W) for along, lat, _o in cars)
                if across:
                    shift, hold = pick, 30
                    self.stats["lane"] = self.stats.get("lane", 0) + 1
        # stop 900 short of the nearest car in the lane we are in (moving: its speed + the gap)
        here = free(self_lat)
        for d_, o_ in (cur, here):
            if d_ < 1e8:
                g2 = d_ - 900.0
                vt = min(vt, max(0.0, max(0.0, o_) + 1.2 * g2), math.sqrt(max(0.0, o_) ** 2 + 2 * 2000.0 * max(0.0, g2)))
                if g2 < 600.0:
                    self.stats["follow"] += 1
        aim = trail[j]
        ax, az = aim[0] + rx_ * shift, aim[1] + rz_ * shift
        want = math.atan2(ax - x, az - z)
        err = max(-math.pi / 4, min(math.pi / 4, wrap(want - h)))
        # the local planner: if the arc towards the aim runs into a car / a wall within ~1 s, take the clearest arc that
        # still heads for the aim (cars predicted at their speed; the chased car itself is immovable: avoided too)
        movers = []
        for kk in sn.live_cars():
            cx, _cy, cz, _ch = sn.car(kk)
            if (cx - x) ** 2 + (cz - z) ** 2 > 9000.0 ** 2:
                continue
            pv = mv_prev.get(kk)
            mv_prev[kk] = (cx, cz, sn.f)
            cvx = (cx - pv[0]) * 30.0 / max(1, sn.f - pv[2]) if pv and sn.f > pv[2] else 0.0
            cvz = (cz - pv[1]) * 30.0 / max(1, sn.f - pv[2]) if pv and sn.f > pv[2] else 0.0
            movers.append((cx, cz, cvx, cvz))
        danger = min(HORIZON, 0.35 + v / 2400.0)                     # the time it takes to stop (+ a reaction margin)
        arcs = _arcs(self, x, z, h, v, movers, (ax, az), t_static=min(danger, (look + 600.0) / max(v, 300.0))) if use_dwa else [(0.0, HORIZON, 0.0)]
        straight_arc = min(arcs, key=lambda a_: a_[2])               # the arc that heads for the aim best
        dwa_om = None
        if straight_arc[1] < danger - 1e-6:                          # it hits something before we could stop: dodge
            ok = [a_ for a_ in arcs if a_[1] >= danger - 1e-6]
            if ok:
                dwa_om = min(ok, key=lambda a_: a_[2])[0]
                self.stats["dodge"] = self.stats.get("dodge", 0) + 1
            else:                                                    # nothing clear: brake on the best arc
                dwa_om = max(arcs, key=lambda a_: (a_[1], -a_[2]))[0]
                vt = min(vt, v * 0.4)
                self.stats["brakes_dwa"] = self.stats.get("brakes_dwa", 0) + 1
        jam = getattr(self, "_jam", 0)                             # a car on us / right in front while we stand
        jam = jam + 1 if v < 300.0 and min(cur[0], here[0]) < 900.0 else 0
        self._jam = jam
        if (blocked > 90 or jam > 20) and rev == 0:                # back off (wheels away from it), then around
            rev, self._blocked, self._jam = 25, 0, 0
            self.stats["backoff"] = self.stats.get("backoff", 0) + 1
        names = []
        if rev > 0:
            rev -= 1
            names = ["square", "left" if err > 0 else "right"]
        else:
            if v < vt:
                names.append("cross")
            elif v > vt + 250:
                names.append("square")
                self.stats["brake"] += 1
            if dwa_om is not None:                                    # steer for the picked yaw rate
                if dwa_om > om + 0.15:
                    names.append("right")
                elif dwa_om < om - 0.15:
                    names.append("left")
            else:
                e2 = err - 0.12 * om
                if abs(e2) > 0.035:
                    names.append("right" if e2 > 0 else "left")
            if v < 150 and "cross" in names:
                stuck += 1
                if stuck > 45:
                    rev, stuck = 30, 0
                    self.stats["stuck"] += 1
            else:
                stuck = 0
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
        lv = getattr(self, "_lastv", v)
        if lv - v > 700.0 and self.stats.get("hits", 0) < 12:     # a hit: what was around (test-tool log)
            self.stats["hits"] = self.stats.get("hits", 0) + 1
            near = sorted(((round(a_), round(l_), round(o_)) for a_, l_, o_ in cars), key=lambda c_: abs(c_[0]) + abs(c_[1]))[:4]
            self.log("hit", "f %d v %.0f -> %.0f lane %.0f self %.0f vt %.0f cars (along, lat, speed) %s" % (sn.f - f_start, lv, v, shift, self_lat, vt, near))
        self._lastv = v
        if tp is not None:
            self.stats["max_gap"] = max(self.stats.get("max_gap", 0), int(ahead))
        if self.stats["decisions"] % 60 == 0:
            self.log("chase", "f %d path %d/%d v %.0f vt %.0f target v %.0f ahead %.0f err %+.2f lane %.0f (self %.0f) free %.0f" % (
                sn.f - f_start, i, n, v, vt, tv, ahead, err, shift, self_lat, min(cur[0], here[0], 99999)))
    self.press(0xFFFF)
    return (self.frame() - f_start) / 30.0, dist, reason


Pilot.chase = _chase


# -- #87: the chase stream's whole route, known in advance (as a player who knows the route) ---------------------------
def chase_trails(mission, city="chicago", subs=range(2, 15), every=4):
    """{sub: [(x, z) D2 every `every` frames]} of the mission's random chase streams (cutscene.c TriggerChase: gRandomChase
    = 2..14) from the offline sim (chicago/u2/out/u2_simtest.exe = the plugin's u2_carsim.c, bit-exact to REDRIVER2 for
    12 / 13 M2 chases, #79). The in-game stream car runs the same code, so its route is this one."""
    import os, re, subprocess
    u2 = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "u2"))
    exe = os.path.join(u2, "out", "u2_simtest.exe")
    work = os.path.normpath(os.path.join(u2, "..", "work"))
    disc = os.path.normpath(os.path.join(u2, "..", "..", "..", "disc", "SLUS_008.42.orig"))
    out = {}
    for sub in subs:
        try:
            o = subprocess.run([exe, disc, work, city, str(mission), str(sub), "-trace", str(every)], capture_output=True,
                               text=True, timeout=60).stdout
        except Exception:
            continue
        pts = [(int(m.group(1)), int(m.group(2))) for m in re.finditer(r"^f\s*\d+ \(\s*(-?\d+),\s*-?\d+,\s*(-?\d+)\)", o, re.M)]
        if len(pts) > 10:
            out[sub] = pts
    return out
