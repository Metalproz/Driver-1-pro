"""C313 offline: which prims paint over the player's car shadow. python c313_cover.py RUN_DIR [--detail TAG]
Per frame (frames/<tag>.json from c313_shadow): the car-0 shadow = PolyFT4 with src 0x0A216C / 0x0A2554 (Driver 1's static
prim, FUN_8002ADEC; SF-hill pieces are not looked for). Its pixels (draw offset + area) are the mask; every later opaque
poly / rect that overlaps it is counted by group (tpage, clut, semi). Car-0 prims = the polys drawn between the shadow and the
first later prim whose src leaves the car's block (heuristic: the car's own prims are allocated consecutively after the shadow
call). Output: shadow px, px covered by 'car' (its own body: legit) and by 'world' (ground / objects: the C313 bug)."""
import json, sys
from pathlib import Path
from PIL import Image, ImageDraw
import numpy as np

SH = {0x0A2170, 0x0A2558}                       # prim address + 4 (the ring records the first GP0 word)


def tri_mask(verts, off, area, w=1024, h=512):
    im = Image.new("1", (w, h), 0)
    d = ImageDraw.Draw(im)
    v = [(x, y) for x, y in verts]          # the decoder's verts already carry the draw offset
    if len(v) == 4:
        d.polygon([v[0], v[1], v[2]], fill=1); d.polygon([v[1], v[3], v[2]], fill=1)
    elif len(v) == 3:
        d.polygon(v, fill=1)
    m = np.asarray(im, dtype=bool).copy()
    x0, y0, x1, y1 = area
    clip = np.zeros_like(m); clip[y0:y1 + 1, x0:x1 + 1] = True
    return m & clip


def rect_mask(p, off, area):
    m = np.zeros((512, 1024), bool)
    if not p.get("verts"):
        return m
    x, y = p["verts"][0]; w, h = (p.get("size") or [1, 1])
    x0, y0, x1, y1 = area
    xa, ya = max(x, x0), max(y, y0)
    m[ya:min(y + h, y1 + 1), xa:min(x + w, x1 + 1)] = True
    return m


def analyse(frame, detail=False):
    d = json.loads(Path(frame).read_text())
    prims = d["prims"]
    si = [k for k, p in enumerate(prims) if p["kind"] == "poly" and int(p["src"], 16) & 0x1FFFFF in SH]
    if not si:
        return dict(frame=Path(frame).stem, shadow=None)
    k0 = si[-1]
    sp = prims[k0]
    M = tri_mask(sp["verts"], sp["state"]["offset"], sp["state"]["area"])
    tot = int(M.sum())
    cov = np.zeros_like(M)
    groups = {}
    for k in range(k0 + 1, len(prims)):
        p = prims[k]
        if p["kind"] not in ("poly", "rect") or not p.get("verts"):
            continue
        m = (tri_mask(p["verts"], p["state"]["offset"], p["state"]["area"]) if p["kind"] == "poly"
             else rect_mask(p, p["state"]["offset"], p["state"]["area"])) & M
        n = int(m.sum())
        if not n:
            continue
        new = int((m & ~cov).sum())
        cov |= m
        key = (p.get("tpage"), p.get("clut"), bool(p.get("semi")))
        g = groups.setdefault(key, dict(n=0, new=0, prims=0, ot=[], src=[], k=[]))
        g["n"] += n; g["new"] += new; g["prims"] += 1; g["ot"].append(p.get("ot")); g["src"].append(int(p["src"], 16) & 0x1FFFFF); g["k"].append(k)
    out = dict(frame=Path(frame).stem, shadow_ot=sp.get("ot"), shadow_src="%06X" % (int(sp["src"], 16) & 0x1FFFFF), tot=tot,
               covered=int(cov.sum()), groups=[])
    for key, g in sorted(groups.items(), key=lambda kv: -kv[1]["new"]):
        out["groups"].append(dict(tpage=key[0], clut=key[1], semi=key[2], new=g["new"], prims=g["prims"], ot=(min(g["ot"]), max(g["ot"])),
                                  src=("%06X" % min(g["src"]), "%06X" % max(g["src"])), k=(min(g["k"]) - k0, max(g["k"]) - k0)))
    return out


if __name__ == "__main__":
    run = Path(sys.argv[1])
    for f in sorted((run / "frames").glob("*.json")):
        r = analyse(f)
        if r.get("shadow") is None and "tot" not in r:
            print(r["frame"], "no car-0 shadow prim"); continue
        print("%s shadow ot %s src %s px %d covered %d (%.0f%%)" % (r["frame"], r["shadow_ot"], r["shadow_src"], r["tot"], r["covered"],
                                                               100.0 * r["covered"] / max(1, r["tot"])))
        for g in r["groups"][:6]:
            print("   tpage %s clut %s semi %d: %5d px  %3d prims  ot %s  src %s  k %s" % (g["tpage"], g["clut"], g["semi"], g["new"],
                                                                                         g["prims"], g["ot"], g["src"], g["k"]))
