"""C311: collision boxes that stop a car ON a C277 deck (car y up = deck top + 164).
python scan_boxes.py [LEV] [--all]"""
import sys, os, math, struct, json
CHI = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/")   # C671 (#233): was this PC's absolute path (same folder)
sys.path.insert(0, CHI); sys.path.insert(0, CHI + "/devtools")
from levfile import Lev
import models as M, d1cells
# C671 (#233): C311_LEV / C311_BIN (set by c311_walls.py) = its input level and the deck table next to it; unset = as before
lev_path = sys.argv[1] if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else (os.environ.get("C311_LEV") or CHI + "/work/var_infra88_miami_decks_v3.lev")
SHOW_ALL = "--all" in sys.argv
lev = Lev.parse(open(lev_path, "rb").read())
mem, cnt = M.inmem_models(lev); area = M.area_models(lev)
names = M.model_names(lev)
def get(mid): return mem.get(mid) or area.get(mid)
def boxes_of(m):
    if m is None or not m.collision_block: return []
    n = struct.unpack_from("<i", m.data, m.collision_block)[0]
    return [struct.unpack_from("<10h", m.data, m.collision_block + 4 + 20*j) for j in range(n)] if 0 < n <= 64 else []
def model_boxes(mid):
    m = get(mid)
    if m is None: return [], None
    src = m
    if m.instance_number >= 0 and m.instance_number != mid: src = get(m.instance_number) or m
    r = None
    npn = struct.unpack_from("<h", m.data, 0x0A)[0] & 0xFFFF
    if not src.collision_block: r = "noblock"
    elif not ((m.num_vertices - 3) & 0xFFFF) < 300 or npn >= 300 or (m.num_polys & 0xFFFF) >= 300: r = "big"
    elif m.shape_flags & 0x10: r = "NOCOLLIDE"
    elif m.flags2 & 0x800: r = "nocar"
    return boxes_of(src), r
# deck quads
raw = open(os.environ.get("C311_BIN") or CHI + "/work/c277_decks_v1.bin", "rb").read()
n = struct.unpack_from("<I", raw, 4)[0]
quads = []
for i in range(n):
    r = struct.unpack_from("<14i", raw, 8 + 56*i)
    quads.append(([(r[4+2*k], r[5+2*k]) for k in range(4)], r[12]))
def site(x, z):
    if 55000 < x < 75000 and 150000 < z < 170000: return "A"
    if 55000 < x < 75000 and 245000 < z < 260000: return "B"
    if -85000 < x < -65000 and 380000 < z < 430000: return "C"
    if z < -100000: return "S"
    return "?"
def box_poly(o, b):
    typ, bx, by, bz, _f, byang, _e, xs, ys, zs = b
    a = (o.yang & 63) * 2*math.pi/64; c, s = math.cos(a), math.sin(a)
    wx = o.x + bx*c + bz*s; wz = o.z - bx*s + bz*c
    if typ == 0: hx, hz, th = xs/2, zs/2, ((o.yang + byang) & 63) * 2*math.pi/64
    elif typ == 1: hx = hz = xs/2; th = a
    else: return None
    c, s = math.cos(th), math.sin(th)
    ax, az = (c, -s), (s, c)
    pts = [(wx + sx*hx*ax[0] + sz*hz*az[0], wz + sx*hx*ax[1] + sz*hz*az[1]) for sx, sz in ((-1,-1),(1,-1),(1,1),(-1,1))]
    return pts, (wx, wz), hx, hz, th
def clip(subj, clipq):
    # Sutherland-Hodgman, clipq convex with inside test (xj-xi)*(z-zi)-(zj-zi)*(x-xi) >= 0
    out = subj
    for i in range(4):
        (x1, z1), (x2, z2) = clipq[i], clipq[(i+1) % 4]
        f = lambda p: (x2-x1)*(p[1]-z1) - (z2-z1)*(p[0]-x1)
        inp, out = out, []
        for j in range(len(inp)):
            p, q = inp[j], inp[(j+1) % len(inp)]
            fp, fq = f(p), f(q)
            if fp >= 0: out.append(p)
            if (fp >= 0) != (fq >= 0):
                t = fp / (fp - fq); out.append((p[0] + t*(q[0]-p[0]), p[1] + t*(q[1]-p[1])))
        if not out: return []
    return out
def area_of(p): return abs(sum(p[i][0]*p[(i+1)%len(p)][1] - p[(i+1)%len(p)][0]*p[i][1] for i in range(len(p)))) / 2
def depth_in(q, pts):
    # max over pts of min distance to quad edges (how far inside)
    best = 0
    for p in pts:
        d = min(abs((q[(i+1)%4][0]-q[i][0])*(p[1]-q[i][1]) - (q[(i+1)%4][1]-q[i][1])*(p[0]-q[i][0])) / math.dist(q[i], q[(i+1)%4]) for i in range(4))
        best = max(best, d)
    return best
_lev, hdr, sp, strad, regions = d1cells.extract(lev_path)
objs, refs, _ = d1cells.unique_objects(hdr, sp, strad, regions)
hits = {}
for key, o in objs.items():
    bl, reason = model_boxes(o.model)
    if not bl: continue
    for bi, b in enumerate(bl):
        g = box_poly(o, b)
        if g is None: continue
        pts, (wx, wz), hx, hz, th = g
        R = max(hx, hz) * 1.5
        for qi, (q, ytop) in enumerate(quads):
            xs = [p[0] for p in q]; zs = [p[1] for p in q]
            if wx + R < min(xs) or wx - R > max(xs) or wz + R < min(zs) or wz - R > max(zs): continue
            inter = clip(pts, q)
            if not inter or area_of(inter) < 1: continue
            cy = -ytop + 164                         # car origin y up on the deck
            ymid = -(o.y + b[2]); half = b[8] / 2      # box catches car y in [ymid-half, ymid+half]
            catches = abs(cy - ymid) <= half
            catch_lo = abs(1600 - ymid) <= half or abs(1750 - ymid) <= half or (ymid - half >= 1600 and ymid + half <= 1750)
            if not (catches or catch_lo or SHOW_ALL): continue
            h = hits.setdefault((key, bi), {"model": o.model, "name": names[o.model] if o.model < len(names) else "?",
                 "reason": reason, "obj": (o.x, o.y, o.z, o.yang), "box": b, "ycar": (round(ymid-half), round(ymid+half)),
                 "quads": [], "area": 0, "depth": 0, "sites": set(), "inter": []})
            h["quads"].append(qi); h["area"] += area_of(inter); h["depth"] = max(h["depth"], depth_in(q, inter))
            h["sites"].add(site(*q[0])); h["inter"] += inter
print("lev", os.path.basename(lev_path), "objects", len(objs), "deck quads", len(quads), "hits", len(hits))
print("%-5s %-12s %-6s %-26s %-44s %-12s %4s %7s %5s %s" % ("model", "name", "filt", "obj x,y,z,yang", "box type,x,y,z,yang,xs,ys,zs", "car y up", "nq", "len", "depth", "site"))
rows = []
for (key, bi), h in sorted(hits.items(), key=lambda kv: (sorted(kv[1]["sites"]), kv[1]["obj"][2], kv[1]["obj"][0])):
    b = h["box"]
    # overlap length along the box x axis
    th = ((h["obj"][3] + b[5]) & 63) * 2*math.pi/64 if b[0] == 0 else 0
    u = [p[0]*math.cos(th) - p[1]*math.sin(th) for p in h["inter"]]
    ln = max(u) - min(u)
    print("%-5d %-12s %-6s %-26s %-44s %-12s %4d %7.0f %5.0f %s" % (h["model"], h["name"][:12], h["reason"] or "-", "%d,%d,%d,%d" % h["obj"],
          "%d,%d,%d,%d,%d,%d,%d,%d" % (b[0], b[1], b[2], b[3], b[5], b[7], b[8], b[9]), "%d..%d" % h["ycar"], len(h["quads"]), ln, h["depth"], "".join(sorted(h["sites"]))))
    rows.append({"model": h["model"], "obj": h["obj"], "box": b, "box_index": key and bi, "key": str(key), "len": ln, "depth": h["depth"], "sites": sorted(h["sites"]), "filt": h["reason"], "quads": h["quads"]})
json.dump(rows, open(os.path.join(os.path.dirname(os.path.abspath(lev_path)) if os.environ.get("C311_LEV") else os.path.dirname(os.path.abspath(__file__)), "hits_%s.json" % os.path.basename(lev_path)), "w"), indent=0, default=str)
