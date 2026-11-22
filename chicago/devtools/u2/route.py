"""C268 U1 (Infrastructure #75): a road route between two Driver 2 points for the mission bot (runner u2_mission MODE=bot).

python route.py CITY X0 Z0 X1 Z1 [OUT.json]   (Driver 2 units; prints length + waypoint count)

Graph = Driver 2's own road network of the city's D2 LEV (STRAIGHTS2 lump 40, CURVES2 41, JUNCTIONS2_NEW 43; dr2types.h
DRIVER2_STRAIGHT / CURVE / JUNCTION; ids: straight n, curve 0x4000 | n, junction 0x2000 | n as REDRIVER2 dr2roads.h).
Nodes = road elements (a junction sits at the mean of the road ends that meet it), edges = ConnectIdx / ExitIdx, weight =
centre distance; Dijkstra from the element nearest the start to the one nearest the goal. Waypoints = the straights'
ends in travel order + curve / junction centres. Reads the player's disc through inputs.py (nothing is written to git)."""
import os, heapq, json, math, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", ".."))


def load(city):
    os.environ["CHI_CITY"] = city.upper()
    import inputs, cityprofile as cp
    from levfile import Lev
    lev = Lev.parse(open(inputs.path(cp.P.lev_day), "rb").read())
    L = {l.type: l.data for sec in (lev.loadtime, lev.inmem) for l in sec.lumps}
    st = []
    n = struct.unpack_from("<i", L[40], 0)[0]
    for i in range(n):
        mx, mz, ln, _b, ang, c0, c1, c2, c3 = struct.unpack_from("<iiHhh4h", L[40], 4 + 28 * i)
        a = 2 * math.pi * ang / 4096.0
        dx, dz = math.sin(a) * ln / 2.0, math.cos(a) * ln / 2.0
        st.append(dict(mid=(mx, mz), ends=((mx - dx, mz - dz), (mx + dx, mz + dz)), con=(c0, c1, c2, c3)))
    cu = []
    n = struct.unpack_from("<i", L[41], 0)[0]
    for i in range(n):
        mx, mz, _s, _e, c0, c1, c2, c3 = struct.unpack_from("<iihh4h", L[41], 4 + 28 * i)
        cu.append(dict(mid=(mx, mz), con=(c0, c1, c2, c3)))
    ju = []
    n = struct.unpack_from("<i", L[43], 0)[0]
    for i in range(n):
        e = struct.unpack_from("<4h", L[43], 4 + 12 * i)
        ju.append(dict(con=e))
    return st, cu, ju


def node_of(rid):
    if rid < 0:
        return None
    if rid & 0x4000:
        return ("c", rid & 0x1FFF)
    if rid & 0x2000:
        return ("j", rid & 0x1FFF)
    return ("s", rid)


def build(st, cu, ju):
    pos, adj = {}, {}
    for i, s in enumerate(st):
        pos[("s", i)] = s["mid"]
    for i, c in enumerate(cu):
        pos[("c", i)] = c["mid"]
    jacc = {}
    for kind, arr in (("s", st), ("c", cu)):
        for i, r in enumerate(arr):
            for rid in r["con"]:
                n = node_of(rid)
                if n is None:
                    continue
                adj.setdefault((kind, i), set()).add(n)
                adj.setdefault(n, set()).add((kind, i))
                if n[0] == "j":
                    jacc.setdefault(n, []).append(r["mid"] if kind == "c" else min(r["ends"], key=lambda e: 0))
    for i, j in enumerate(ju):
        for rid in j["con"]:
            n = node_of(rid)
            if n is not None:
                adj.setdefault(("j", i), set()).add(n)
                adj.setdefault(n, set()).add(("j", i))
    # junction centres: the nearest end of each connected straight / the curve centres
    for i in range(len(ju)):
        pts = []
        for n in adj.get(("j", i), ()):
            if n[0] == "s" and n[1] < len(st):
                pts.append(st[n[1]]["ends"])
            elif n[0] == "c" and n[1] < len(cu):
                pts.append((cu[n[1]]["mid"],))
        if not pts:
            continue
        cx = sum(p[0][0] for p in pts) / len(pts); cz = sum(p[0][1] for p in pts) / len(pts)
        best = []
        for p in pts:                                  # pick per road the end nearest the rough centre
            best.append(min(p, key=lambda e: (e[0] - cx) ** 2 + (e[1] - cz) ** 2))
        pos[("j", i)] = (sum(b[0] for b in best) / len(best), sum(b[1] for b in best) / len(best))
    # #79: Chicago lifting bridges a mission holds UP (event.c TriggerEvent 2 / 3: bridges 1..5 in M7 - "This way is
    # blocked, find another route."): env U2_BLOCKED_BRIDGES="1,2,.." drops every road element whose line crosses
    # such a bridge's leaves (LiftingBridges p0..p2 along the axis, +-4000 across each crossing; D2 units)
    bl = [int(v) for v in os.environ.get("U2_BLOCKED_BRIDGES", "").split(",") if v.strip()]
    if bl:
        hit = crosses
        drop = {("s", i) for i, s_ in enumerate(st) if hit(*s_["ends"])}
        drop |= {n for n, p in pos.items() if n[0] != "s" and hit(p, p)}
        for n in drop:
            for m in adj.pop(n, ()):
                adj.get(m, set()).discard(n)
    return pos, adj


def crosses(a, b):
    """#79: the line a -> b runs over a bridge in U2_BLOCKED_BRIDGES (its leaves' span, +-4000 across each crossing)"""
    bl = [int(v) for v in os.environ.get("U2_BLOCKED_BRIDGES", "").split(",") if v.strip()]
    boxes = []
    for n in bl:
        p0, _p1, p2, ax = BRIDGES[n]
        for c in CROSS[n]:
            boxes.append((min(p0, p2), max(p0, p2), c - 4000, c + 4000) if ax else (c - 4000, c + 4000, min(p0, p2), max(p0, p2)))
    for k in range(33):
        x = a[0] + (b[0] - a[0]) * k / 32.0; z = a[1] + (b[1] - a[1]) * k / 32.0
        for (x0, x1, z0, z1) in boxes:
            if x0 <= x <= x1 and z0 <= z <= z1:
                return True
    return False


BRIDGES = [(-182784, -175616, -168448, 1), (-312832, -305664, -298496, 1), (-311808, -304640, -297472, 1),
           (-256512, -249344, -242176, 1), (-262656, -255488, -248320, 1), (170496, 177664, 184832, 0),
           (-12800, -5632, 1536, 0), (-6656, 512, 7680, 0)]
CROSS = [(-227328, -162304, -141824, -121344, -100864, -80384, -59904), (324096,), (247296,), (247296,), (324096,),
         (-271360,), (-162304, -102912, -82432, -61952, -39936), (4137, 27648, 128000)]


def route(city, a, b):
    st, cu, ju = load(city)
    pos, adj = build(st, cu, ju)
    near = lambda p: min((n for n in pos if n[0] == "s"), key=lambda n: (pos[n][0] - p[0]) ** 2 + (pos[n][1] - p[1]) ** 2)
    s0, s1 = near(a), near(b)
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
    if s1 not in dist:
        raise SystemExit("no route")
    path, n = [s1], s1
    while n != s0:
        n = prev[n]; path.append(n)
    path.reverse()
    wps, cur = [a], a
    for n in path:
        if n[0] == "s":
            e0, e1 = st[n[1]]["ends"]
            if (e0[0] - cur[0]) ** 2 + (e0[1] - cur[1]) ** 2 > (e1[0] - cur[0]) ** 2 + (e1[1] - cur[1]) ** 2:
                e0, e1 = e1, e0
            wps += [e0, e1]; cur = e1
        else:
            wps.append(pos[n]); cur = pos[n]
    wps.append(b)
    length = sum(math.hypot(wps[i + 1][0] - wps[i][0], wps[i + 1][1] - wps[i][1]) for i in range(len(wps) - 1))
    return [(int(x), int(z)) for x, z in wps], length


if __name__ == "__main__":
    city = sys.argv[1]
    x0, z0, x1, z1 = (int(v) for v in sys.argv[2:6])
    wps, length = route(city, (x0, z0), (x1, z1))
    print("route %s: %d waypoints, %.0f D2 units (straight line %.0f)" % (city, len(wps), length, math.hypot(x1 - x0, z1 - z0)))
    if len(sys.argv) > 6:
        json.dump({"city": city, "waypoints": wps, "length": length}, open(sys.argv[6], "w"))
