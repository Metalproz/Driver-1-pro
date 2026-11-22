"""Design C227: panel extraction from a high car model (components per texture + affine UV->3D fit)."""
import sys, collections
import numpy as np
sys.path.insert(0, __import__("os").path.dirname(__file__))
from packs import *

def load_high(nm):
    c = read_cpk(PACKS / (nm + ".cpk"))
    V, P = cm.decode(model_of(c["MCLN"]))
    return c, np.array(V, float), P

def components(P, idxs):
    """connected components (shared vertex index) of the polys idxs"""
    parent = {}
    def f(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]; a = parent[a]
        return a
    for i in idxs:
        vs = P[i]["v"]
        for a in vs[1:]:
            parent[f(a)] = f(vs[0])
    comp = collections.defaultdict(list)
    for i in idxs:
        comp[f(P[i]["v"][0])].append(i)
    return list(comp.values())

def fit_affine(V, P, idxs):
    """3D = A @ [u,v,1]; returns (A (3x3), rms residual)"""
    U, X = [], []
    for i in idxs:
        p = P[i]
        for k, vi in enumerate(p["v"]):
            U.append((p["uv"][k][0], p["uv"][k][1], 1.0)); X.append(V[vi])
    U = np.array(U); X = np.array(X)
    sol, *_ = np.linalg.lstsq(U, X, rcond=None)
    res = np.sqrt(((U @ sol - X) ** 2).sum(1).mean())
    return sol.T, res

if __name__ == "__main__":
    nm = sys.argv[1]
    c, V, P = load_high(nm)
    groups = collections.defaultdict(list)
    for i, p in enumerate(P):
        if p["uv"]: groups[(p["page"], p["id"])].append(i)
    for k, idxs in groups.items():
        for comp in components(P, idxs):
            A, r = fit_affine(V, P, comp)
            pts = np.array([V[v] for i in comp for v in P[i]["v"]])
            print(k, "n", len(comp), "res %.1f" % r, "ctr", pts.mean(0).round(0), "x", int(pts[:, 0].min()), int(pts[:, 0].max()))
