"""Design C227: panel outlines. A panel = patch of polygons of one texture connected through shared (vertex, uv) corners; its boundary
loop is simplified (Douglas-Peucker in 3D) to a few corners, triangulated in UV space (ear clipping), quad when 4 convex corners."""
import collections, math
import numpy as np

def patches(P, idxs):
    parent = {}
    def f(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]; a = parent[a]
        return a
    for i in idxs:
        p = P[i]; nodes = [(p["v"][k], p["uv"][k]) for k in range(len(p["v"]))]
        for n in nodes[1:]:
            parent[f(n)] = f(nodes[0])
    comp = collections.defaultdict(list)
    for i in idxs:
        p = P[i]; comp[f((p["v"][0], p["uv"][0]))].append(i)
    return list(comp.values())

def boundary_loops(P, comp):
    cnt = collections.Counter(); direct = {}
    for i in comp:
        p = P[i]; n = len(p["v"])
        nodes = [(p["v"][k], p["uv"][k]) for k in range(n)]
        for k in range(n):
            a, b = nodes[k], nodes[(k + 1) % n]
            e = frozenset((a, b)); cnt[e] += 1; direct.setdefault(e, []).append((a, b))
    nxt = collections.defaultdict(list)
    for e, c in cnt.items():
        if c == 1:
            a, b = direct[e][0]; nxt[a].append(b)
    loops, used = [], set()
    for start in list(nxt):
        if start in used: continue
        loop, cur, guard = [start], start, 0
        while guard < 10000:
            guard += 1
            used.add(cur)
            cand = [n for n in nxt.get(cur, []) if n not in used or n == start]
            if not cand: break
            cur = cand[0]
            if cur == start: break
            loop.append(cur)
        if len(loop) >= 3: loops.append(loop)
    return loops

def area2(poly):
    return 0.5 * sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))

def dp_closed(pts3, tol, maxn):
    """simplify closed polyline (list of np arrays): returns kept indices"""
    n = len(pts3)
    if n <= 3: return list(range(n))
    # start at the point farthest from point 0, split into two open chains
    d = [np.linalg.norm(p - pts3[0]) for p in pts3]
    j = int(np.argmax(d))
    def seg(i0, i1):
        keep = {i0, i1}
        def rec(a, b):
            idx = list(range(a + 1, b)) if a < b else []
            if not idx: return
            pa, pb = pts3[a % n], pts3[b % n]
            ab = pb - pa; L = np.linalg.norm(ab) or 1.0
            best, bi = -1, None
            for i in idx:
                dd = np.linalg.norm(np.cross(pts3[i % n] - pa, ab)) / L
                if dd > best: best, bi = dd, i
            if best > tol:
                keep.add(bi); rec(a, bi); rec(bi, b)
        rec(i0, i1); return keep
    k = seg(0, j) | seg(j, n)
    return sorted(i % n for i in k)

def simplify(loop_pts, tol0=4.0, maxn=6):
    tol = tol0
    while True:
        keep = dp_closed(loop_pts, tol, maxn)
        if len(keep) <= maxn or tol > 400: return keep
        tol *= 1.4

def ear_clip(uv):
    n = len(uv); idx = list(range(n))
    if area2(uv) < 0: idx.reverse()
    tris = []
    def inside(p, a, b, c):
        def s(p1, p2, p3): return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])
        d1, d2, d3 = s(p, a, b), s(p, b, c), s(p, c, a)
        return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))
    guard = 0
    while len(idx) > 3 and guard < 100:
        guard += 1
        for k in range(len(idx)):
            a, b, c = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            ua, ub, uc = uv[a], uv[b], uv[c]
            if (ub[0] - ua[0]) * (uc[1] - ua[1]) - (ub[1] - ua[1]) * (uc[0] - ua[0]) <= 0: continue
            if any(inside(uv[o], ua, ub, uc) for o in idx if o not in (a, b, c)): continue
            tris.append((a, b, c)); idx.pop(k); break
        else:
            break
    if len(idx) == 3: tris.append(tuple(idx))
    return tris

def is_convex(uv):
    n = len(uv); s = 0
    for i in range(n):
        a, b, c = uv[i], uv[(i + 1) % n], uv[(i + 2) % n]
        cr = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
        if cr != 0:
            if s and (cr > 0) != (s > 0): return False
            s = cr
    return True


def hull(pts):
    """convex hull (monotone chain) of [(x, y, payload)] -> ccw list"""
    P = sorted(set((p[0], p[1], p[2]) for p in pts), key=lambda t: (t[0], t[1]))
    if len(P) <= 2: return P
    def cr(o, a, b): return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo = []
    for p in P:
        while len(lo) >= 2 and cr(lo[-2], lo[-1], p) <= 0: lo.pop()
        lo.append(p)
    up = []
    for p in reversed(P):
        while len(up) >= 2 and cr(up[-2], up[-1], p) <= 0: up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]

def reduce_hull(H, maxn=6, loss=0.02):
    """drop the hull corner whose removal loses least area, while > maxn corners or loss < loss * area"""
    H = list(H)
    def area(h): return abs(area2([(p[0], p[1]) for p in h]))
    A0 = area(H) or 1.0
    while len(H) > 3:
        best, bi = None, None
        for i in range(len(H)):
            a, b, c = H[i - 1], H[i], H[(i + 1) % len(H)]
            t = abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2
            if best is None or t < best: best, bi = t, i
        if len(H) <= maxn and best / A0 > loss: break
        H.pop(bi)
    return H
