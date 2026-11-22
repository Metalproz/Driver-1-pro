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
    try:
        lev = Lev.parse(open(W + f, "rb").read())
        ms, _ = models.inmem_models(lev)
        try: ms.update(models.area_models(lev))
        except Exception as e: print(f, "areas:", e)
    except Exception as e:
        print(f, "fail", e); continue
    gaps = collections.Counter(); ntall = 0
    for m in ms.values():
        v = verts(m)
        if not v: continue
        ys = sorted({p[1] for p in v})
        if ys[-1] - ys[0] < 1500: continue
        ntall += 1
        for a, b in zip(ys, ys[1:]):
            g = b - a
            if 250 <= g <= 1200: gaps[g // 10 * 10] += 1
    top = gaps.most_common(6)
    print("%-16s models %4d tall %4d  gap modes (10-unit bins): %s" % (f, len(ms), ntall, top))
