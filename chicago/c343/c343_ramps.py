"""C343 (Infrastructure #110, 11.11.; user probe 48 155503: "the bridge seems drivable now, good, but the one that leads from the
water up does not: the player needs to drive up the bridge smoothly"): the 6 ramps (model 78: x -7500..7500, road |z| <= 1500,
road top 0 / 250 / 750 / 1250 / 1496 up at x -7500 / -3750 / 0 / 3750 / 7500, solid embankment) that lead from the street up to
C277's decks were never in the deck table (#85 / #88 looked for flat tops only).
    python c343_ramps.py [LEV] [IN.bin] [OUT.bin]   (default the v5 Pro level, work/c277_decks_v1.bin -> work/c343_decks_v2.bin)
Appends 3 sloped quads per ramp (the road top's planes: [-7500, -3750] 250 / 3750, [-3750, 3750] 1000 / 7500, [3750, 7500 + 24]
246 / 3750; the top end grows 24 into the deck) to the deck table, same 56-byte records {minx, maxx, minz, maxz, x0 z0 .. x3 z3,
ytop, K}: corners ordered c0 = (xa, -W), c1 = (xb, -W), c2 = (xb, +W), c3 = (xa, +W) in model space (W = 1524), so edge 3 is the
LOW edge and exe c277 v3's edge-3 cross product = |e3| x (distance from the low edge); ytop = -(height at the low edge) (y down
like the decks); K = slope x 2^32 / |e3| (flat decks: 0): height = top + hi32(cross3 x K)."""
import json, math, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI); sys.path.insert(0, os.path.join(CHI, "devtools"))
import d1cells

lev_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(CHI, "work", "var_infra110_miami_decks_v5.lev")
src_bin = sys.argv[2] if len(sys.argv) > 2 else os.path.join(CHI, "work", "c277_decks_v1.bin")
dst_bin = sys.argv[3] if len(sys.argv) > 3 else os.path.join(CHI, "work", "c343_decks_v2.bin")
RAMP = 78
W = int(os.environ.get("C377_RAMP_W", "1524"))          # C377: 1900 = under the (thick) parapet boxes, wheels pressed there keep ground
SEGS = [(-7500, -3750, 0, 250), (-3750, 3750, 250, 1250), (3750, 7524, 1250, 1250 + 246 * 3774 / 3750)]

_l, hdr, sp, strad, regions = d1cells.extract(lev_path)
objs, refs, _ = d1cells.unique_objects(hdr, sp, strad, regions)
ramps = sorted({(o.x, o.y, o.z, o.yang) for o in objs.values() if o.model == RAMP})
recs, info = [], []
for (ox, oy, oz, yang) in ramps:
    a = (yang & 63) * 2 * math.pi / 64
    c, s = math.cos(a), math.sin(a)
    world = lambda mx, mz: (round(ox + c * mx + s * mz), round(oz - s * mx + c * mz))
    for xa, xb, ha, hb in SEGS:
        cs = [world(xa, -W), world(xb, -W), world(xb, W), world(xa, W)]
        for i in range(4):                                  # inside test of every edge at the centre
            (x1, z1), (x2, z2) = cs[i], cs[(i + 1) % 4]
            mx, mz = world((xa + xb) / 2, 0)
            assert (x2 - x1) * (mz - z1) - (z2 - z1) * (mx - x1) > 0
        e3 = math.dist(cs[3], cs[0])
        slope = (hb - ha) / (xb - xa)
        K = round(slope * 2 ** 32 / e3)
        xs, zs = [p[0] for p in cs], [p[1] for p in cs]
        recs.append((min(xs), max(xs), min(zs), max(zs), *[v for p in cs for v in p], -round(ha), K))
        info.append(dict(obj=(ox, oz, yang), seg=(xa, xb), h=(ha, round(hb, 1)), K=K, corners=cs))
raw = open(src_bin, "rb").read()
assert raw[:4] == b"C277"
n = struct.unpack_from("<I", raw, 4)[0]
old = [struct.unpack_from("<14i", raw, 8 + 56 * i) for i in range(n)]
assert all(q[13] == 0 for q in old)
# C377 (#110): the flat deck quads end at the parapet's inner line (+-2000); a car pressed against a parapet has its outer
# wheels past that line -> street answers -> it sank through the deck to the street (runner c377_parapet: every piece). Each
# flat quad grows by GROW on every edge (under the parapet / the box: no wheel gets further; joints overlap their neighbours at
# the same height; the ramps come first in the table and keep their own answer where they overlap a deck end).
GROW = int(os.environ.get("C377_GROW", "0"))
def grow(q, d):
    cs = [(q[4 + 2 * k], q[5 + 2 * k]) for k in range(4)]
    lines = []
    for k in range(4):
        (x0, z0), (x1, z1) = cs[k], cs[(k + 1) % 4]
        ex, ez = x1 - x0, z1 - z0; L = math.hypot(ex, ez)
        nx, nz = ez / L, -ex / L                              # outward: inside has (ex*(z-z0) - ez*(x-x0)) >= 0
        lines.append(((x0 + nx * d, z0 + nz * d), (ex, ez)))
    out = []
    for k in range(4):                                        # corner k = edge k-1 x edge k
        (p1, d1), (p2, d2) = lines[k - 1], lines[k]
        den = d1[0] * d2[1] - d1[1] * d2[0]
        t = ((p2[0] - p1[0]) * d2[1] - (p2[1] - p1[1]) * d2[0]) / den
        out.append((round(p1[0] + t * d1[0]), round(p1[1] + t * d1[1])))
    xs, zs = [c[0] for c in out], [c[1] for c in out]
    return (min(xs), max(xs), min(zs), max(zs), *[v for c in out for v in c], q[12], q[13])
if GROW:
    old = [grow(q, GROW) for q in old]
allq = recs + old                                           # ramps first (exe c277 v3 checks only them below y 1000)
open(dst_bin, "wb").write(b"C277" + struct.pack("<I", len(allq)) + b"".join(struct.pack("<14i", *q) for q in allq))
json.dump(dict(ramps=len(ramps), ramp_quads=len(recs), decks=n, quads=info), open(dst_bin[:-4] + ".json", "w"), indent=0)
print("%d ramps -> %d sloped quads + %d deck quads = %d -> %s" % (len(ramps), len(recs), n, len(allq), dst_bin))
for r in info[:3]: print(" ", r)
