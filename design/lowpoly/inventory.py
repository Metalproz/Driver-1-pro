"""Design C227: per-level car model inventory (clean / damage / low: bytes, verts, polys, tex polys, bbox)."""
import sys, struct
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parents[1] / "previews"))
sys.path.insert(0, str(Path(__file__).parents[2] / "chicago"))
import car_model as cm
CACHE = Path(__file__).parents[3] / "setup_cache" / "inputs"
LEVS = {}
for n in ("MIAMI", "FRISCO", "LA", "NEWYORK", "IVIEW", "FLAT"):
    LEVS["d1_" + n] = CACHE / "d1_usa_v11" / ("d1_%s.lev" % n)
for n in ("CHICAGO", "HAVANA", "VEGAS", "RIO"):
    LEVS["d2_" + n] = CACHE / "d2_usa_v11" / ("d2_%s.LEV" % n)

def stats(b):
    V, P = cm.decode(b)
    xs = [v[0] for v in V]; ys = [v[1] for v in V]; zs = [v[2] for v in V]
    tex = sum(1 for p in P if p["uv"])
    quads = sum(1 for p in P if len(p["v"]) == 4)
    return dict(nv=len(V), np=len(P), tex=tex, quads=quads, bb=(min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)))

if __name__ == "__main__":
    for key, path in LEVS.items():
        if not path.exists(): print(key, "missing"); continue
        try:
            ents = cm.car_entries(path)
        except Exception as e:
            print(key, "ERR", e); continue
        print("==", key)
        for i, d in ents.items():
            c = stats(d["clean"])
            l = stats(d["low"]) if "low" in d else None
            print(" m%02d clean v%3d p%3d (tex %3d q%3d) bb L%d W%d H%d | low %s" % (
                i, c["nv"], c["np"], c["tex"], c["quads"], c["bb"][5]-c["bb"][4], c["bb"][1]-c["bb"][0], c["bb"][3]-c["bb"][2],
                ("v%3d p%3d (tex %3d q%3d) bb L%d W%d H%d" % (l["nv"], l["np"], l["tex"], l["quads"], l["bb"][5]-l["bb"][4], l["bb"][1]-l["bb"][0], l["bb"][3]-l["bb"][2])) if l else "NONE"))
