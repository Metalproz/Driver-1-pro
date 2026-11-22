"""Design C227: statistics of the existing high/low pairs in the 74 packs (pack units, x1.32 for Driver 2)."""
import sys, glob, os, collections, json
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from packs import *
def S(b):
    V, P = cm.decode(b); V = np.array(V, float)
    tex = collections.Counter((p["page"], p["id"]) for p in P if p["uv"])
    return dict(nv=len(V), np=len(P), quads=sum(1 for p in P if len(p["v"]) == 4), tex=tex, ntex=len(tex),
                flat=sum(1 for p in P if not p["uv"]), lo=V.min(0), hi=V.max(0), P=P, V=V)
rows = []
for f in sorted(glob.glob(str(PACKS / "*.cpk"))):
    nm = os.path.basename(f)[:-4]; c = read_cpk(f)
    if "MLOW" not in c or len(c["MLOW"]) <= 8: continue
    h, l = S(model_of(c["MCLN"])), S(model_of(c["MLOW"]))
    ext = lambda s: s["hi"] - s["lo"]
    eh, el = ext(h), ext(l)
    # polygon counts as "entries" (textured quad = 1, flat quad = 2, tri = 1)
    ent = lambda s: sum((2 if (not p["uv"] and len(p["v"]) == 4) else 1) for p in s["P"])
    # share of low texture ids that occur in the high model
    shared = sum(1 for t in l["tex"] if t in h["tex"]) / max(1, l["ntex"])
    # wheel stubs: flat (untextured) polys in low
    rows.append(dict(nm=nm, game=nm[:2], kind=("cop" if nm.endswith("m00") else "civ" if int(nm[-2:]) < 5 else "special"),
                     hv=h["nv"], hp=h["np"], lv=l["nv"], lp=l["np"], pr=l["np"] / h["np"], vr=l["nv"] / h["nv"],
                     lq=l["quads"], lflat=l["flat"], hflat=h["flat"], ltex=l["ntex"], htex=h["ntex"], shared=shared,
                     L=el[2] / eh[2], W=el[0] / eh[0], H=el[1] / eh[1], dymax=(l["hi"][1] - h["hi"][1]), dymin=(l["lo"][1] - h["lo"][1]),
                     ent_l=ent(l), ent_h=ent(h)))
def agg(sel, label):
    r = [x for x in rows if sel(x)]
    if not r: return
    m = lambda k: np.mean([x[k] for x in r])
    print("%-22s n=%2d  verts %3.0f -> %3.0f (%.2f)  polys %3.0f -> %3.0f (%.2f)  quads %.0f  flat %.0f  tex %.1f -> %.1f  shared %.2f  L %.2f W %.2f H %.2f  dy- %+.0f dy+ %+.0f" % (
        label, len(r), m("hv"), m("lv"), m("vr"), m("hp"), m("lp"), m("pr"), m("lq"), m("lflat"), m("htex"), m("ltex"), m("shared"), m("L"), m("W"), m("H"), m("dymin"), m("dymax")))
agg(lambda x: x["game"] == "d1" and x["kind"] == "cop", "D1 cop (low v36 p50)")
agg(lambda x: x["game"] == "d1" and x["kind"] == "civ", "D1 traffic (generic)")
agg(lambda x: x["game"] == "d1", "D1 all with low")
agg(lambda x: x["game"] == "d2" and x["kind"] == "cop", "D2 cop")
agg(lambda x: x["game"] == "d2" and x["kind"] == "civ", "D2 civilians")
agg(lambda x: x["game"] == "d2" and x["kind"] == "special", "D2 specials (8-12)")
agg(lambda x: x["game"] == "d2", "D2 all")
json.dump(rows, open(os.path.join(os.path.dirname(__file__), "pairstats.json"), "w"), indent=1, default=float)
print("D2 per-car ranges: polys %d-%d, verts %d-%d, poly ratio %.2f-%.2f" % (min(x["lp"] for x in rows if x["game"]=="d2"), max(x["lp"] for x in rows if x["game"]=="d2"), min(x["lv"] for x in rows if x["game"]=="d2"), max(x["lv"] for x in rows if x["game"]=="d2"), min(x["pr"] for x in rows if x["game"]=="d2"), max(x["pr"] for x in rows if x["game"]=="d2")))
