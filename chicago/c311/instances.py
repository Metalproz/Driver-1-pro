"""C311: offending instances (KERB3 66 / IROADB 550 / BARRIER 322) per deck site, margin test, straddlers, free ids."""
import os, sys, math, struct, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = [sys.argv[0]]
import io, contextlib
with contextlib.redirect_stdout(io.StringIO()):
    import scan_boxes as S
OFF = (66, 550, 322)
def dist_poly(a, b):
    # min distance between two convex polygons (0 if intersect)
    if S.clip(a, b): return 0.0
    def seg(p, q, r):
        dx, dz = q[0]-p[0], q[1]-p[1]; t = max(0, min(1, ((r[0]-p[0])*dx + (r[1]-p[1])*dz) / (dx*dx+dz*dz)))
        return math.dist(r, (p[0]+t*dx, p[1]+t*dz))
    return min(min(seg(a[i], a[(i+1)%4], r) for i in range(4) for r in b), min(seg(b[i], b[(i+1)%4], r) for i in range(4) for r in a))
tot = collections.Counter(o.model for o in S.objs.values())
print("instances in Miami: KERB3 66 = %d, IROADB 550 = %d, BARRIER 322 = %d" % (tot[66], tot[550], tot[322]))
sel = []
for key, o in S.objs.items():
    if o.model not in OFF: continue
    bl, _ = S.model_boxes(o.model)
    for bi, b in enumerate(bl):
        pts = S.box_poly(o, b)[0]
        d = min((dist_poly(pts, q), S.site(*q[0])) for q, yt in S.quads if abs(q[0][0]-o.x) < 9000 and abs(q[0][1]-o.z) < 9000) if any(abs(q[0][0]-o.x) < 9000 and abs(q[0][1]-o.z) < 9000 for q, yt in S.quads) else (1e9, "-")
        if d[0] <= 600: sel.append((d[1], key, o, bi, d[0]))
print("instances with a box within 600 of a deck quad (0 = overlaps):")
by = collections.defaultdict(list)
for s_, key, o, bi, d in sorted(sel, key=lambda t: (t[0], t[2].z, t[2].x)):
    by[s_].append("%d@(%d,%d,y%d)%s%s" % (o.model, o.x, o.z, o.yang, "" if d == 0 else "~%d" % d, "*S" if key[0] == "s" else ""))
for s_, l in by.items(): print(" site", s_, len(l), ":", " ".join(l))
print("straddlers among them:", sum(1 for t in sel if t[1][0] == "s"), " cells per object:", collections.Counter(len(S.refs[t[1]]) for t in sel))
# pack slots
raw = S.lev.inmem.get(S.M.MODELS).data
cnt = struct.unpack_from("<i", raw, 0)[0]
used_objs = set(tot)
area_ids = set(S.area)
empty = [i for i in range(cnt) if i not in S.mem and i not in area_ids and i not in used_objs]
print("pack count", cnt, "resident", len(S.mem), "empty unused slots", len(empty), "first", empty[:12])
for mid in OFF:
    m = S.get(mid); print("model", mid, S.names[mid], "size", len(m.data), "inst", m.instance_number, "shape %#x flags2 %#x sphere %d" % (m.shape_flags, m.flags2, m.bounding_sphere), "boxes", S.model_boxes(mid)[0], "inmem" if mid in S.mem else "area")
    if m.instance_number in (-1, mid):
        vs = [struct.unpack_from("<3h", m.data, m.vertices + 8*i) for i in range(m.num_vertices)]
        print("   verts x %d..%d y %d..%d z %d..%d" % tuple(f(v[k] for v in vs) for k in range(3) for f in (min, max)))
# who else is an instance of 66 / 322
print("instances of 66/322 in pack+area:", sorted((i, S.get(i).instance_number) for i in set(S.mem) | area_ids if S.get(i) and S.get(i).instance_number in (66, 322) and i not in (66, 322)))
