"""C344 / C346: who paints over the player's car - from one GPU frame + the primitive-pointer write trace (c344_tiles).

Attribution (exact, no heuristics): the runner traces every write of the primitive-buffer pointer (struct *0x80097530 +0, i.e.
0x800BDFA4 / 0x800BE024). Each write [old, new) belongs to its writer pc:
  0x80027574 tile loop (one write per tile; ra = band: 0x80027554 / 0x80027568 mid, 0x800274B0 / 0x800274D4 far),
  0x8002830C near-tile emitter (FUN_80027E08, one write per piece), other writes inside 0x80026000..0x8002A000 = tile code,
  0x8002D678 objects (one batch), 0x8002A82C shadow (s1 = car struct), 0x8003A67C car body (follows its shadow),
  0x8003B984 wheels (s4 = car struct); everything else = 'other'. A prim's class = the interval holding its src address.
The player = car struct 0x0009B0A4: its body + wheels form the car mask, its shadow the shadow mask.
Per frame: paint every prim in draw order into an owner buffer (bbox-limited); 'over' = car pixels whose final owner is a
ground-tile prim (C344); 'over_obj' = car pixels finally owned by objects; 'shadow_over' = shadow pixels finally owned by tiles."""
import json, sys
from collections import Counter, defaultdict
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

PLAYER = 0x0009B0A4
TILE_BAND = {"0x80027554": "mid", "0x80027568": "mid20", "0x800274B0": "far", "0x800274D4": "far20"}


def intervals(trace, srcs):
    """the pointer chain of the build that drew the dump's prims -> [(lo, hi, cls, info)]. Chains = runs of writes per struct
    whose old == the previous new; the build that drew this frame is the chain whose boundaries hit the most prim starts
    (a prim's src = its address + 4)."""
    tr = {e["seq"]: e for e in trace}
    tr = [tr[k] for k in sorted(tr)]
    sset = set(srcs)
    chains = []
    cur = {}
    for e in tr:
        o, n = int(e["old"], 16) & 0x1FFFFF, int(e["new"], 16) & 0x1FFFFF
        c = cur.get(e["addr"])
        if c is None or o != c[-1][1]:
            c = []
            chains.append(c)
            cur[e["addr"]] = c
        c.append((o, n, e))
    best, bs = [], -1
    for c in chains:
        sc = sum(1 for o, n, _e in c if o + 4 in sset)
        if sc > bs:
            best, bs = c, sc
    out = []
    car = None
    for o, n, e in best:
        pcv = (int(e["pc"], 16) & 0x1FFFFFFF) | 0x80000000      # interpreted (poked) code reports KUSEG pcs
        pc, ra = "0x%08X" % pcv, "0x%08X" % ((int(e["ra"], 16) & 0x1FFFFFFF) | 0x80000000)
        if pc == "0x80027574":
            cls, info = "tile", TILE_BAND.get(ra, ra)
        elif pc == "0x8002830C" or 0x80026000 <= pcv < 0x8002A000:
            cls, info = "tile", "near"
        elif pc == "0x8002D678":
            cls, info = "obj", ""
        elif pc == "0x8002A82C":
            car = int(e["s1"], 16) & 0x1FFFFF
            cls, info = ("pshadow" if car == PLAYER else "shadow"), "%X" % car
        elif pc == "0x8003A67C":
            cls, info = ("pcar" if car == PLAYER else "car"), "%X" % (car or 0)
        elif pc == "0x8003B984":
            w = int(e["s4"], 16) & 0x1FFFFF
            cls, info = ("pcar" if w == PLAYER else "car"), "%X" % w
        else:
            cls, info = "other", pc
        out.append((o, n, cls, info))
    return out


def classify(prims, iv):
    los = np.array([a for a, _b, _c, _i in iv]) if iv else np.zeros(0)
    res = []
    for p in prims:
        s = int(p.get("src", "0"), 16) & 0x1FFFFF
        j = int(np.searchsorted(los, s, side="right")) - 1 if len(los) else -1
        if j >= 0 and iv[j][0] <= s < iv[j][1]:
            res.append((iv[j][2], iv[j][3]))
        else:
            res.append(("unk", ""))
    return res


def poly_mask(verts, box):
    x0, y0, x1, y1 = box
    im = Image.new("1", (x1 - x0 + 1, y1 - y0 + 1), 0)
    d = ImageDraw.Draw(im)
    v = [(x - x0, y - y0) for x, y in verts]
    if len(v) == 4:
        d.polygon([v[0], v[1], v[2]], fill=1); d.polygon([v[1], v[3], v[2]], fill=1)
    elif len(v) == 3:
        d.polygon(v, fill=1)
    return np.asarray(im, dtype=bool)


def frame_overlaps(prims, cl, area):
    """C346 metric over the whole frame: pixels whose final owner is a ground-tile prim drawn over an earlier OBJECT prim
    (walls / embankments / kerb models painted over by ground), and the reverse (object over tile = normal)."""
    x0, y0, x1, y1 = area
    W, Hh = x1 - x0 + 1, y1 - y0 + 1
    last = np.zeros((Hh, W), np.int8)                  # 0 none, 1 tile, 2 obj, 3 other
    tob = np.zeros((Hh, W), bool)                      # an object was painted here before
    for p, (c, _i) in zip(prims, cl):
        if p.get("kind") != "poly" or not p.get("verts") or p.get("semi") or p.get("ot", 0) < 64:
            continue
        v = p["verts"]
        if max(x for x, _ in v) - min(x for x, _ in v) > 1023 or max(y for _, y in v) - min(y for _, y in v) > 511:
            continue
        m = poly_mask(v, (x0, y0, x1, y1))
        k = 1 if c == "tile" else 2 if c == "obj" else 3
        if k == 2:
            tob |= m
        elif k == 1:
            pass
        else:
            tob &= ~m
        last[m] = k
    return int(((last == 1) & tob).sum())


def analyse_dump(dump, detail=False):
    prims = dump.get("prims") or []
    srcs = [int(p["src"], 16) & 0x1FFFFF for p in prims if p.get("kind") == "poly"]
    if not srcs:
        return dict(err="no polys", over=0)
    iv = intervals(dump.get("c344_trace") or [], srcs)
    cl = classify(prims, iv)
    cnt = Counter(c for (c, _i), p in zip(cl, prims) if p.get("kind") == "poly")
    # the car's screen box
    cv = [p["verts"] for p, (c, _i) in zip(prims, cl) if c == "pcar" and p.get("kind") == "poly" and p.get("verts") and p.get("ot", 0) >= 64]
    if not cv:
        return dict(err="no player car prims", over=0, classes=dict(cnt), iv=len(iv))
    xs = [x for v in cv for x, _y in v]; ys = [y for v in cv for _x, y in v]
    area = prims[[k for k, p in enumerate(prims) if p.get("kind") == "poly"][0]]["state"]["area"]
    box = (max(min(xs), area[0]), max(min(ys), area[1]), min(max(xs), area[2]), min(max(ys), area[3]))
    if box[2] < box[0] or box[3] < box[1]:
        return dict(err="car off screen", over=0, classes=dict(cnt))
    H, W = box[3] - box[1] + 1, box[2] - box[0] + 1
    owner = np.full((H, W), -1, dtype=np.int32)
    carpx = np.zeros((H, W), bool)
    shpx = np.zeros((H, W), bool)
    for k, (p, (c, _i)) in enumerate(zip(prims, cl)):
        if p.get("kind") not in ("poly",) or not p.get("verts") or p.get("semi"):
            continue
        v = p["verts"]
        if max(x for x, _ in v) < box[0] or min(x for x, _ in v) > box[2] or max(y for _, y in v) < box[1] or min(y for _, y in v) > box[3]:
            continue
        if max(x for x, _ in v) - min(x for x, _ in v) > 1023 or max(y for _, y in v) - min(y for _, y in v) > 511:
            continue                                  # the GPU rejects it
        m = poly_mask(v, box)
        owner[m] = k
        if c == "pcar" and p.get("ot", 0) >= 64:      # ot rank < 64: the separate HUD / first chain (stale src overlap)
            carpx |= m
        elif c == "pshadow":
            shpx |= m
    fin = Counter()
    tiles_over = defaultdict(int)
    for k in np.unique(owner[carpx]):
        if k < 0:
            continue
        n = int(((owner == k) & carpx).sum())
        c, i = cl[k]
        fin[c] += n
        if c == "tile":
            tiles_over[(i, prims[k].get("ot"), prims[k].get("tpage"), int(prims[k]["src"], 16) & 0x1FFFFF)] += n
    shover = Counter()
    for k in np.unique(owner[shpx]):
        if k >= 0:
            shover[cl[k][0]] += int(((owner == k) & shpx).sum())
    car_ot = [p.get("ot") for p, (c, _i) in zip(prims, cl) if c == "pcar" and p.get("kind") == "poly" and p.get("ot", 0) >= 64]
    top = sorted(tiles_over.items(), key=lambda kv: -kv[1])[:4]
    try:
        t_o = frame_overlaps(prims, cl, area)
    except Exception:
        t_o = -1
    r = dict(car_px=int(carpx.sum()), over=fin.get("tile", 0), over_obj=fin.get("obj", 0), over_car=fin.get("car", 0),
             visible=fin.get("pcar", 0), shadow_px=int(shpx.sum()), shadow_over=shover.get("tile", 0),
             car_ot=[min(car_ot), max(car_ot)], classes=dict(cnt), box=list(box), fin=dict(fin), tile_over_obj=t_o,
             top=" ".join("%s ot%s tp%s @%X:%d" % (i, o, t, s, n) for (i, o, t, s), n in top),
             tiles_over=[[i, o, t, "%X" % s, n] for (i, o, t, s), n in top])
    return r


if __name__ == "__main__":
    for f in sys.argv[1:]:
        r = analyse_dump(json.loads(Path(f).read_text()))
        print(Path(f).stem, json.dumps({k: v for k, v in r.items() if k != "tiles_over"}))
