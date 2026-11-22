"""C343 (#110): what the Pro Miami level (v5) changes against Driver 1's MIAMI.LEV, by data class.
python c343_diff.py [PRO.lev]   (default work/var_infra110_miami_decks_v5.lev; the original from the disc via inputs.py)"""
import os, struct, sys, collections
HERE = os.path.dirname(os.path.abspath(__file__)); CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI); sys.path.insert(0, os.path.join(CHI, "devtools"))
import inputs, d1cells
import models as M
from levfile import Lev
pro = sys.argv[1] if len(sys.argv) > 1 else os.path.join(CHI, "work", "var_infra110_miami_decks_v5.lev")
org = inputs.path("d1_MIAMI.lev")
A, B = Lev.parse(open(org, "rb").read()), Lev.parse(open(pro, "rb").read())
print("tpages identical:", A.tpages == B.tpages)
for sec in ("loadtime", "inmem"):
    la, lb = getattr(A, sec), getattr(B, sec)
    for x, y in zip(la.lumps, lb.lumps):
        if x.data != y.data:
            print("  %s lump %-14s differs (%d -> %d B)" % (sec, x.name, len(x.data), len(y.data)))
ma, ca = M.inmem_models(A); mb, cb = M.inmem_models(B)
aa, ab = M.area_models(A), M.area_models(B)
diff = collections.defaultdict(list)
for mid in range(max(ca, cb)):
    x = ma.get(mid) or aa.get(mid); y = mb.get(mid) or ab.get(mid)
    if x is None and y is None: continue
    if x is None: diff["new"].append(mid); continue
    if y is None: diff["gone"].append(mid); continue
    if x.data == y.data: continue
    # visual part = everything before the collision block (header flags, vertices, normals, polys)
    def vis(m):
        cbk = struct.unpack_from("<i", m.data, 0x20)[0]
        return bytes(m.data[:0x20]) + bytes(m.data[0x24: cbk if cbk else len(m.data)])
    diff["visual" if vis(x) != vis(y) else "collision only"].append(mid)
for k, v in diff.items(): print("models %s: %s" % (k, v))
la_ = A.inmem.get(21).data; lb_ = B.inmem.get(21).data
na, nb = len(la_) // 4, len(lb_) // 4
ta = struct.unpack_from("<%dH" % (2 * na), la_); tb = struct.unpack_from("<%dH" % (2 * nb), lb_)
same = all(ta[i] == tb[i] and ta[na + i] == tb[nb + i] for i in range(na))
print("LOWDETAILTABLE: %d -> %d entries per table, first %d identical: %s; new: %s" % (na, nb, na, same, [(i, tb[i], tb[nb + i]) for i in range(na, nb)]))
def objs(path):
    _l, hdr, sp, strad, regions = d1cells.extract(path)
    o, refs, _ = d1cells.unique_objects(hdr, sp, strad, regions)
    return collections.Counter((q.x, q.y, q.z, q.yang, q.model) for q in o.values())
oa, ob = objs(org), objs(pro)
only_a, only_b = oa - ob, ob - oa
print("object placements: %d / %d; only original %d, only Pro %d" % (sum(oa.values()), sum(ob.values()), sum(only_a.values()), sum(only_b.values())))
ma_ = collections.Counter((k[0], k[1], k[2], k[3]) for k in only_a.elements()); mb_ = collections.Counter((k[0], k[1], k[2], k[3]) for k in only_b.elements())
print("  same positions, other type:", sum((ma_ & mb_).values()), "types", collections.Counter((a[4], b[4]) for a in only_a for b in only_b if a[:4] == b[:4]))
def vis(m):
    cbk = struct.unpack_from("<i", m.data, 0x20)[0]
    return bytes(m.data[:0x20]) + bytes(m.data[0x24: cbk if cbk else len(m.data)])
for new, old in ((658, 66), (659, 550), (660, 322)):
    print("model %d vs %d: visual part identical %s, collision differs %s" % (new, old, vis(mb[new]) == vis(mb[old]), mb[new].data != mb[old].data))
print("spooled section identical apart from the 89 object types:", len(A.spooled) == len(B.spooled),
      sum(1 for i in range(0, len(A.spooled), 2) if A.spooled[i:i + 2] != B.spooled[i:i + 2]), "differing u16 words")
