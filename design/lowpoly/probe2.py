import sys, collections, numpy as np
sys.path.insert(0, "lowpoly")
from inventory import *
# vertex subset analysis
for key in ("d2_CHICAGO","d2_VEGAS","d1_MIAMI","d1_LA"):
    ents = cm.car_entries(LEVS[key])
    for e, d in ents.items():
        if "low" not in d: continue
        Vh, Ph = cm.decode(d["clean"]); Vl, Pl = cm.decode(d["low"])
        H = np.array(Vh, float); L = np.array(Vl, float)
        dist = np.sqrt(((L[:, None, :] - H[None]) ** 2).sum(2)).min(1)
        exact = (dist == 0).mean(); near = (dist < 12).mean()
        # flat polys
        fh = sum(1 for p in Ph if not p["uv"]); fl = sum(1 for p in Pl if not p["uv"])
        mid = lambda V: (V[:,1].min()+V[:,1].max())/2
        print(key, "m%02d" % e, "lowV exact-in-high %.2f  within12 %.2f  mean %.1f | ymin/ymax high %d/%d low %d/%d | flat h%d l%d" % (exact, near, dist.mean(), H[:,1].min(), H[:,1].max(), L[:,1].min(), L[:,1].max(), fh, fl))
