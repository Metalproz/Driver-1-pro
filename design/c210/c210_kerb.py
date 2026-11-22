import sys, struct, collections
sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago")
from levfile import Lev
import models
W = r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/work/"
def verts(m):
    d = m.data; out = []
    for i in range(m.num_vertices):
        o = m.vertices + 8*i
        if o + 6 > len(d): break
        out.append(struct.unpack_from("<3h", d, o))
    return out
for f in ["d1_MIAMI.lev", "d1_FRISCO.lev", "d1_LA.lev", "d1_NEWYORK.lev", "d2_CHICAGO.LEV"]:
    lev = Lev.parse(open(W + f, "rb").read())
    ms, _ = models.inmem_models(lev); ms.update(models.area_models(lev))
    names = models.model_names(lev)
    c = collections.Counter(); widths = collections.Counter()
    for i, m in ms.items():
        v = verts(m)
        if len(v) < 4: continue
        ys = sorted({p[1] for p in v})
        h = ys[-1] - ys[0]
        span = max(max(p[0] for p in v)-min(p[0] for p in v), max(p[2] for p in v)-min(p[2] for p in v))
        if 5 <= h <= 150 and span >= 1000 and len(ys) <= 4:
            c[h // 5 * 5] += 1
    print("%-16s flat-tile y-range modes: %s" % (f, c.most_common(6)))
