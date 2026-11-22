import sys, struct
sys.path.insert(0, "lowpoly")
from inventory import *
from levfile import Lev
from textures import TexInfo
def texmap(path):
    lev = Lev.parse(open(path, "rb").read())
    ti = TexInfo.parse(bytes(lev.loadtime.get(34).data))
    names = bytes(lev.loadtime.get(5).data)
    def nm(o):
        e = names.find(b"\0", o); return names[o:e].decode("latin1")
    out = {}
    for pg, dets in enumerate(ti.details):
        for k, (i, no, x, y, w, h) in enumerate(dets):
            out[(pg, k)] = (nm(no), x, y, w, h)
    return out
if __name__ == "__main__":
    for key, e in (("d1_MIAMI",0),("d1_MIAMI",1),("d1_MIAMI",2),("d1_LA",5),("d1_LA",1),("d2_CHICAGO",1)):
        tm = texmap(LEVS[key]); d = cm.car_entries(LEVS[key])[e]
        for lab in ("clean", "low"):
            if lab not in d: continue
            V, P = cm.decode(d[lab])
            used = {}
            for p in P:
                if p["uv"]: used.setdefault((p["page"], p["id"]), []).append(p["uv"])
            print(key, e, lab)
            for k, uvs in sorted(used.items()):
                us = [u for q in uvs for u,v in q]; vs = [v for q in uvs for u,v in q]
                print("   ", k, tm.get(k), "n", len(uvs), "uv u%d-%d v%d-%d" % (min(us), max(us), min(vs), max(vs)))
