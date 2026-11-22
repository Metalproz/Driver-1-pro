"""c259_water.py - where do our water tiles lie, and which ones nobody can see (C259, Infrastructure #67).

    python c259_water.py CITY [--lev CONVERTED.lev] [--json OUT.json]

Runs the converter's own water rules (convert.sea_kinds / water_cells, cached inputs; CHI_CITY = CITY) and classifies
every water tile (one per 3000 cell):
  origin  wet    = one of its four 1500 road cells is real water (Driver 2's overhead map: lake / river / sea)
          close  = land gap of up to WATER_CLOSE cells between two wet cells (meant for bridges)
          basin  = C75 basin hole (+ its 1-cell ring)
  cover   open   = some road cell has no Driver 2 ground above the water (water / void / exposed hole, or ground lower
                   than the water): the tile can show
          covered= every road cell has a Driver 2 surface above the water level (street, quay, building floor)
  reach   shore  = an 8-neighbour cell has open water (seen from the water side, e.g. under a bridge or a quay edge)
          inland = no open water next to it
covered + inland = hidden (nothing can ever see it): the C259 removal set. covered + shore = kept unless the cell is
not a bridge (CHI_C259 rules in convert.py). Also counts the WATER_MODEL objects of --lev and their cell entries.
"""
from __future__ import annotations

import argparse, collections, json, os, sys
from pathlib import Path

ap = argparse.ArgumentParser()
ap.add_argument("city")
ap.add_argument("--lev")
ap.add_argument("--json")
a = ap.parse_args()
os.environ["CHI_CITY"] = a.city.upper()
CHI = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CHI))
os.chdir(CHI)
import convert as cv                                   # noqa: E402
import worldscale as ws                                # noqa: E402


def d2_water_rc(across, down):
    """1500 road cells (col, row) under Driver 2's own WATER geometry: models with the water shape flag 0x80 or a
    water texture (city water_tex names + SEA), footprint = the model's vertex box turned by the object's yang."""
    import math, struct, d2cells
    from levfile import Lev
    from models import inmem_models, area_models
    from texrepack import model_texrefs
    from textures import TexInfo
    _, _, objects, _ = d2cells.extract(cv.D2_LEV)
    d2 = Lev.parse(open(cv.D2_LEV, "rb").read())
    mem, _ = inmem_models(d2); allm = {**area_models(d2), **mem}
    ti2 = TexInfo.parse(d2.loadtime.get(34).data); nm2 = d2.loadtime.get(5).data
    def tn(p, k):
        try:
            no = ti2.details[p][k][1]; return nm2[no:nm2.index(b"\0", no)].decode("latin-1").upper()
        except Exception:
            return ""
    words = tuple(cv.WATER_TEX) + ("SEA",)
    wet, box = {}, {}
    half_x, half_z = across // 2 * cv.CELL, down // 2 * cv.CELL
    out = collections.Counter()
    nobj = collections.Counter()
    for o in objects.values():
        m = allm.get(o.model)
        if m is None:
            continue
        if o.model not in wet:
            src = allm.get(m.instance_number, m) if m.instance_number >= 0 and m.instance_number != o.model else m
            w = bool(m.shape_flags & 0x80) or any(any(x in tn(*r) for x in words) for r in model_texrefs(m, allm))
            wet[o.model] = w
            if w:
                try:
                    vs = [struct.unpack_from("<3h", src.data, src.vertices + 8 * i) for i in range(src.num_vertices)]
                    box[o.model] = (min(v[0] for v in vs), max(v[0] for v in vs), min(v[2] for v in vs), max(v[2] for v in vs))
                except (struct.error, ValueError):
                    wet[o.model] = False
        if not wet[o.model]:
            continue
        nobj[o.model] += 1
        x0, x1, z0, z1 = box[o.model]
        a = o.yang * 2 * math.pi / 64
        c, s_ = math.cos(a), math.sin(a)
        pts = [(o.x + x * c + z * s_, o.z - x * s_ + z * c) for x in (x0, x1) for z in (z0, z1)]
        d1 = [ws.to_d1(int(px), int(pz)) for px, pz in pts]
        xa, xb = min(p[0] for p in d1), max(p[0] for p in d1)
        za, zb = min(p[1] for p in d1), max(p[1] for p in d1)
        for col in range(int((xa + half_x + 750) // 1500), int((xb + half_x + 750) // 1500) + 1):
            for row in range(int((half_z - zb + 750) // 1500), int((half_z - za + 750) // 1500) + 1):
                out[(col, row)] += 1
    print("   Driver 2 water geometry: %d models, %d objects, %d road cells" % (len(nobj), sum(nobj.values()), len(out)))
    return set(out)


def main():
    across, down = ws.CELLS_ACROSS, ws.CELLS_DOWN
    rows = down // cv.REGION_CELLS * 60
    world = dict(across=across, down=down, rx_n=across // cv.REGION_CELLS, rz_n=down // cv.REGION_CELLS)
    kinds = cv.sea_kinds(across, down)
    grid = cv.road_levels(world)
    wc = set(cv.water_cells(across, down))
    wh = cv.water_heights(across, down)
    basin = set(cv.BASIN_CELLS)
    exposed = cv.exposed_inside_cells(kinds, across, down) if cv.INSIDE_BASIN else set()
    rc = lambda cx, cz: [(2 * cx + i, rows - 1 - (2 * cz + j)) for i in (0, 1) for j in (0, 1)]

    def wy_of(cx, cz):
        if (cx, cz) in basin:
            return cv.BASIN_Y
        near = [wh[k] for k in rc(cx, cz) if k in wh]
        return max(near) if near else cv.WATER_Y

    def open_rc(c, wy):
        k = kinds.get(c)
        if k in ("water", "void") or c in exposed:
            return True
        lv = [h for h, t in grid.get(c, []) if t not in (6, 9)]
        return not lv or max(lv) >= wy          # heights are 'down from street': ground at or below the water

    wet = {c for c in wc if any(kinds.get(r) == "water" for r in rc(*c))}
    opens = {c for c in wc if any(open_rc(r, wy_of(*c)) for r in rc(*c))}
    d2w = d2_water_rc(across, down)
    d2wet = {c for c in wc if any(r in d2w for r in rc(*c))}
    d2near = {c for c in wc if any(r in d2w for dx in (-1, 0, 1) for dz in (-1, 0, 1) for r in rc(c[0] + dx, c[1] + dz))}
    cats = collections.Counter()
    tiles = {}
    for c in wc:
        origin = "wet" if c in wet else "basin" if c in basin else "close"
        cover = "open" if c in opens else "covered"
        shore = any((c[0] + dx, c[1] + dz) in opens for dx in (-1, 0, 1) for dz in (-1, 0, 1) if dx or dz)
        reach = "shore" if shore else "inland"
        d2 = "d2water" if c in d2wet else "d2near" if c in d2near else "nod2"
        tiles[c] = (origin, cover, reach, d2)
        cats[(origin, cover, reach, d2)] += 1
    hidden = [c for c, t in tiles.items() if t[1] == "covered" and t[2] == "inland"]
    print("%s: water tiles %d (wet %d, close %d, basin %d); open %d; covered+shore %d; covered+inland (hidden) %d"
          % (a.city.upper(), len(wc), len(wet), sum(1 for t in tiles.values() if t[0] == "close"),
             sum(1 for t in tiles.values() if t[0] == "basin"), len(opens),
             sum(1 for t in tiles.values() if t[1] == "covered" and t[2] == "shore"), len(hidden)))
    for k, v in sorted(cats.items(), key=lambda kv: -kv[1]):
        print("   %-36s %d" % ("/".join(k), v))
    half_x, half_z = across // 2 * cv.CELL, down // 2 * cv.CELL
    pts = lambda cs: [((cx * cv.CELL + 1500 - half_x), (cz * cv.CELL + 1500 - half_z)) for cx, cz in cs]
    # clusters of hidden tiles (4-neighbour components), biggest first
    comp, seen = [], set()
    hs = set(hidden)
    for c in hidden:
        if c in seen:
            continue
        st, cc = [c], []
        seen.add(c)
        while st:
            k = st.pop(); cc.append(k)
            for d in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (k[0] + d[0], k[1] + d[1])
                if n in hs and n not in seen:
                    seen.add(n); st.append(n)
        comp.append(cc)
    comp.sort(key=len, reverse=True)
    print("   hidden clusters %d, largest: %s" % (len(comp), ", ".join(
        "%d @ D1 %s" % (len(cc), pts([cc[0]])[0]) for cc in comp[:8])))
    out = dict(city=a.city.upper(), tiles=len(wc), cats={"/".join(k): v for k, v in cats.items()},
               hidden=pts(hidden), clusters=[pts(cc) for cc in comp[:40]],
               shore_covered=pts([c for c, t in tiles.items() if t[1] == "covered" and t[2] == "shore"]),
               per_tile={"%d,%d" % c: t for c, t in tiles.items()})
    if a.lev:
        import d1cells
        lev, h, sp, st_, regs = d1cells.extract(a.lev)
        objs, refs, _ = d1cells.unique_objects(h, sp, st_, regs)
        w = [k for k, o in objs.items() if o.model == cv.WATER_MODEL]
        print("   level %s: water objects %d, their cell entries %d (of %d entries)"
              % (os.path.basename(a.lev), len(w), sum(len(refs[k]) for k in w), sum(len(r) for r in refs.values())))
        out["level_water_objects"] = len(w)
    if a.json:
        Path(a.json).write_text(json.dumps(out), encoding="utf-8")


main()
