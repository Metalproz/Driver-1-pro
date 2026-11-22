import sys, collections
sys.path.insert(0, "lowpoly")
from inventory import *
def desc(b, label):
    V, P = cm.decode(b)
    pages = collections.Counter((p["page"], p["id"]) for p in P if p["uv"])
    flat = [p for p in P if not p["uv"]]
    print(label, "v", len(V), "p", len(P), "flat", len(flat), "tris", sum(1 for p in P if len(p["v"])==3), "quads", sum(1 for p in P if len(p["v"])==4))
    print("   tex (page,id):n", dict(pages))
    print("   flat colors", collections.Counter(p["color"] for p in flat).most_common(6))
    return V, P
for key, e in (("d1_MIAMI", 0), ("d1_MIAMI", 1), ("d1_LA", 5), ("d2_CHICAGO", 0), ("d2_VEGAS", 9)):
    d = cm.car_entries(LEVS[key])[e]
    print("==", key, e, {k: len(v) for k, v in d.items()})
    desc(d["clean"], " clean")
    if "low" in d:
        V, P = desc(d["low"], " low")
        print("   low verts", V[:20])
