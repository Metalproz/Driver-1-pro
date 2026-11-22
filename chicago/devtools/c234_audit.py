"""c234_audit.py - offline completeness audit of a converted Driver 2 city against its Driver 2 original (C234, #59).

    python c234_audit.py CITY CONVERTED.lev [--d2 day|night|PATH] [--json OUT.json] [--top N]

CITY = CHICAGO | HAVANA | VEGAS | RIO (sets CHI_CITY before the converter modules load: worldscale placement).
Checks, each with world coordinates (Driver 1 units, also Driver 2's) of the worst places:
  A placements: every object of Driver 2's default cell lists (REDRIVER2 GetFirstPackedCop level -1: the lists drawn in
    play; typed 0x4000 lists = event-camera only) must exist in the converted cells with the same model at the scaled
    position (+-4 units). Missing ones are listed by model kind (tile / sprite / model) and clustered by region.
  B model data: every placed model id must have data in memory (MODELS lump) or in at least one area; polygon count
    vs Driver 2 (de-instanced / regrouped models keep their polygons; 0 = drawn as nothing).
  C area coverage: per region and possible loaded area (spool record), the models listed in the cells of each cell's
    Driver 1 PVS window (decoded from the level) must be resident or in that area (else Driver 1 draws the empty model).
  D frame budget: per camera cell, ground tiles and polygons inside its PVS window vs the exe's per-frame caps
    (tile list 640, tile bytes 0x12000, object bytes 0x16800): an estimate of where tiles / objects get cut.
Prints a compact summary; --json writes every finding.
"""
from __future__ import annotations

import argparse, collections, json, math, os, struct, sys
from pathlib import Path

ap = argparse.ArgumentParser()
ap.add_argument("city")
ap.add_argument("lev")
ap.add_argument("--d2", default="day")
ap.add_argument("--json")
ap.add_argument("--top", type=int, default=12)
ap.add_argument("--xd", action="store_true", help="Extra-draw level (27 x 27 PVS window)")
ap.add_argument("--skip", default="", help="comma list of parts to skip: A,B,C,D")
a = ap.parse_args()
os.environ["CHI_CITY"] = a.city.upper()
if a.xd:
    os.environ["CHI_POLISH_XDRAW"] = "1"
CHI = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CHI))
import inputs                                              # noqa: E402
import worldscale as ws                                    # noqa: E402
from cityprofile import P                                  # noqa: E402
from levfile import Lev                                    # noqa: E402
from mapinfo import MapHeader, SpoolInfo, MAP, SPOOLINFO, MODELS, MODELNAMES   # noqa: E402
from models import Model, model_names                      # noqa: E402
import d1cells                                             # noqa: E402
from d2cells import unpack_cell_pointers, unpack_object    # noqa: E402

SKIP = set(filter(None, a.skip.upper().split(",")))
BLOCK = 2048
CELL1 = 3000
TILE_FLAGS = 0x0400 | 0x2000
SPRITE = 0x4000


def d2_default_objects(path):
    """Driver 2 objects drawn in play: per cell, the default list only (level -1); typed lists marked separately."""
    lev = Lev.parse(open(path, "rb").read())
    hdr = MapHeader.parse(lev.loadtime.get(MAP).data)
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    mapdata = lev.loadtime.get(MAP).data
    nstrad = hdr.num_straddlers
    sraw = mapdata[48: 48 + 8 * nstrad]
    rs = hdr.region_size
    dflt, typed = {}, {}
    for idx, off in enumerate(sp.region_offsets):
        if off == 0xFFFF:
            continue
        rx, rz = idx % hdr.regions_across, idx // hdr.regions_across
        barrel = (rx & 1) + (rz & 1) * 2
        offset, _ca, _cb, pvs, cd0, cd1, cd2, *_ = sp.spools[off]
        base = offset * BLOCK
        ptrs = unpack_cell_pointers(lev.spooled[base: base + cd1 * BLOCK], rs * rs)
        cells = lev.spooled[base + cd1 * BLOCK: base + (cd1 + cd0) * BLOCK]
        objs = lev.spooled[base + (cd1 + cd0) * BLOCK: base + (cd1 + cd0 + cd2) * BLOCK]
        obase = sum(sp.cell_objects[:barrel])
        num = lambda i: struct.unpack_from("<H", cells, 2 * i)[0]
        for c, ptr in enumerate(ptrs):
            if ptr == 0xFFFF:
                continue
            cx, cz = rx * rs + c % rs, rz * rs + c // rs
            nx = (cx - hdr.cells_across // 2) * hdr.cell_size
            nz = (cz - hdr.cells_down // 2) * hdr.cell_size
            i, kind = ptr, "d"
            while True:
                n = num(i)
                if n & 0x4000:
                    kind = "t"
                    if n & 0x8000:
                        break
                    i += 1
                    continue
                k = n & 0x3FFF
                if k < nstrad:
                    key, raw, ro = ("s", k), sraw, 8 * k
                else:
                    key, raw, ro = (idx, k), objs, 8 * (k - obase - nstrad)
                if ro + 8 <= len(raw):
                    v, py = struct.unpack_from("<H", raw, ro + 6)[0], struct.unpack_from("<H", raw, ro + 2)[0]
                    if not (v == 0xFFFF and (py & 1)):
                        o = unpack_object(raw, ro, nx, nz)
                        (dflt if kind == "d" else typed).setdefault(key, o)
                if n & 0x8000:
                    break
                i += 1
    typed_only = {k: o for k, o in typed.items() if k not in dflt}
    return lev, hdr, dflt, typed_only


def all_models(lev, d1):
    raw = lev.inmem.get(MODELS).data
    count = struct.unpack_from("<i", raw, 0)[0]
    p, mem = 4, {}
    for i in range(count):
        size = struct.unpack_from("<i", raw, p)[0]; p += 4
        if size > 0:
            mem[i] = Model.parse(i, raw[p: p + size]); p += size
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    area_ids, area_m = {}, {}
    for ai, area in enumerate(sp.areas):
        gfx_off, model_off, _mus, _amb, model_size = area[:5]
        if model_size == 0 or (model_off + model_size) * BLOCK > len(lev.spooled):
            continue
        blk = lev.spooled[model_off * BLOCK: (model_off + model_size) * BLOCK]
        tail = blk[(model_size - 1) * BLOCK:]
        n = struct.unpack_from("<H", tail, 0)[0]
        if n > 1500 or 2 + 2 * n > len(tail):
            continue
        ids = struct.unpack_from("<%dH" % n, tail, 2)
        q, got = 0, set()
        try:
            for mid in ids:
                size = struct.unpack_from("<i", blk, q)[0]; q += 4
                if size > 0:
                    area_m.setdefault(mid, Model.parse(mid, blk[q: q + size])); q += size
                got.add(mid)
        except struct.error:
            continue
        area_ids[ai] = got
    return count, mem, area_ids, area_m, sp


def polys_of(mid, mem, area_m):
    m = mem.get(mid) or area_m.get(mid)
    if m is None:
        return None
    if m.num_polys == 0 and m.instance_number >= 0 and m.instance_number != mid:
        s = mem.get(m.instance_number) or area_m.get(m.instance_number)
        return s.num_polys if s else None
    return m.num_polys


def flags_of(mid, mem, area_m):
    m = mem.get(mid) or area_m.get(mid)
    return m.shape_flags if m else 0


def kind_of(fl):
    return "sprite" if fl & SPRITE else "tile" if fl & TILE_FLAGS else "model"


def decode_pvs(blob, cell, window, entries):
    """Driver 1 PVS (pvs.py / decoder 0x8003A270): visible window offsets (dx, dz) for one cell of a region."""
    off = struct.unpack_from("<I", blob, 4 * cell)[0]
    c = window // 2
    if off == 0:
        return [(x - c, z - c) for z in range(window) for x in range(window)]
    bits, p = [], off
    need = window * window
    while len(bits) < need and p < len(blob):
        r = blob[p]; p += 1
        bits += [1] * (8 * r)
        if len(bits) >= need or p >= len(blob):
            break
        n = blob[p]; p += 1
        for b in blob[p: p + n]:
            bits += [(b >> k) & 1 for k in range(8)]
        p += n
    return [(i % window - c, i // window - c) for i in range(min(need, len(bits))) if bits[i]]


def main():
    city = a.city.upper()
    d2path = inputs.path(P.lev_day) if a.d2 == "day" else inputs.path(P.lev_night) if a.d2 == "night" else a.d2
    d2lev, h2, d2o, d2t = d2_default_objects(d2path)
    c2count, mem2, _a2, area2, _sp2 = all_models(d2lev, False)
    names2 = model_names(d2lev)
    lev, h1, sp1, strad, regions = d1cells.extract(a.lev)
    objs1, refs1, _fl = d1cells.unique_objects(h1, sp1, strad, regions)
    count1, mem1, area_ids1, area1, _ = all_models(lev, True)
    names1 = model_names(lev)
    half_x, half_z = h1.cells_across // 2 * CELL1, h1.cells_down // 2 * CELL1
    out = {"city": city, "lev": a.lev, "d2": d2path}
    print("%s: D2 default objects %d (+%d in event-only lists), D1 objects %d, D1 models %d (mem %d, area %d), areas %d"
          % (city, len(d2o), len(d2t), len(objs1), count1, len(mem1), len(area1), len(area_ids1)))

    # ---------------- A placements
    idx1 = collections.defaultdict(list)
    for k, o in objs1.items():
        idx1[(o.x // 64, o.z // 64)].append(o)
    water_idx = None
    if getattr(P, "water_relocate", False):
        water_idx = len([n for n in names2])          # relocated slot = first index after Driver 2's models (approx.)
    missing, moved = [], []
    for k, o in d2o.items():
        x, z = ws.to_d1(o.x, o.z)
        y = ws.s(o.y)
        best = None
        for gx in (x // 64 - 1, x // 64, x // 64 + 1):
            for gz in (z // 64 - 1, z // 64, z // 64 + 1):
                for q in idx1.get((gx, gz), ()):
                    if abs(q.x - x) <= 4 and abs(q.z - z) <= 4:
                        if q.model == o.model or (water_idx and o.model == P.water_model):
                            best = q; break
                        best = best or ("other", q.model)
        if isinstance(best, tuple) or best is None:
            fl = flags_of(o.model, mem2, area2)
            missing.append(dict(model=o.model, name=names2[o.model] if o.model < len(names2) else "?", kind=kind_of(fl),
                                d2=(o.x, o.y, o.z), d1=(x, y, z), other=best[1] if best else None,
                                cell=((x + half_x) // CELL1, (z + half_z) // CELL1)))
    kinds = collections.Counter(m["kind"] for m in missing)
    print("A placements: missing %d of %d (%s)" % (len(missing), len(d2o), ", ".join("%s %d" % kv for kv in kinds.items())))
    by_model = collections.Counter((m["name"], m["kind"]) for m in missing)
    print("   by model:", ", ".join("%s/%s %d" % (n, k, c) for (n, k), c in by_model.most_common(a.top)))
    by_reg = collections.Counter((m["cell"][0] // 30, m["cell"][1] // 30) for m in missing)
    print("   by region (rx,rz):", ", ".join("%s %d" % (r, c) for r, c in by_reg.most_common(a.top)))
    out["missing"] = missing

    # ---------------- B model data
    placed1 = collections.Counter(o.model for o in objs1.values())
    nodata, fewer, empty = [], [], []
    for mid, n in placed1.items():
        p1 = polys_of(mid, mem1, area1)
        if p1 is None:
            nodata.append((mid, names1[mid] if mid < len(names1) else "?", n)); continue
        if mid < c2count:
            p2 = polys_of(mid, mem2, area2)
            if p2 and p1 == 0:
                empty.append((mid, names1[mid], n, p2))
            elif p2 and p1 < p2:
                fewer.append((mid, names1[mid], n, p1, p2))
    print("B models: placed ids %d; no data anywhere %d %s; empty (0 polys, D2 has some) %d %s; fewer polys %d %s"
          % (len(placed1), len(nodata), nodata[:a.top], len(empty), empty[:a.top], len(fewer),
             sorted(fewer, key=lambda f: -(f[4] - f[3]) * f[2])[:a.top]))
    out["nodata"], out["empty"], out["fewer"] = nodata, empty, fewer

    if "C" in SKIP and "D" in SKIP:
        finish(out); return
    # ---------------- C / D per region: PVS windows, areas, budgets
    import pvs as _pvs
    window, entries = _pvs.WINDOW, _pvs.ENTRIES
    cell_models = collections.defaultdict(set)
    cell_tiles = collections.Counter()
    cell_polys = collections.Counter()
    for k, o in objs1.items():
        fl = flags_of(o.model, mem1, area1)
        np_ = polys_of(o.model, mem1, area1) or 0
        for c in refs1[k]:
            cell_models[c].add(o.model)
            if fl & TILE_FLAGS:
                cell_tiles[c] += 1
            cell_polys[c] += np_
    resident = set(mem1)
    miss_c = collections.defaultdict(lambda: collections.Counter())
    border_c = collections.Counter()
    budget = []
    spdata = lev.inmem.get(SPOOLINFO).data
    for reg in regions:
        off = sp1.region_offsets[reg.index]
        rec = sp1.spools[off]
        offset, ca0, ca1, pvs_sz, cd0, cd1, cd2, super_region, nca, roadm, roadh = rec
        areas = [super_region] if super_region != 0xFF else sorted({b & 0x3F for b in (ca0, ca1)[:max(1, nca)]})
        p = offset * BLOCK + (roadm + roadh + cd1 + cd0 + cd2) * BLOCK
        blob = lev.spooled[p: p + pvs_sz * BLOCK]
        if len(blob) < 3600:
            continue
        for c in range(900):
            cx, cz = reg.rx * 30 + c % 30, reg.rz * 30 + c // 30
            vis = decode_pvs(blob, c, window, entries)
            seen, tiles, polys = set(), 0, 0
            for dx, dz in vis:
                q = (cx + dx, cz + dz)
                seen |= cell_models.get(q, set())
                tiles += cell_tiles.get(q, 0)
                polys += cell_polys.get(q, 0)
            if cell_models.get((cx, cz)) or tiles:
                budget.append(((cx, cz), tiles, polys, len(vis)))
            need = seen - resident
            if not need:
                continue
            for ar in areas:
                have = area_ids1.get(ar, set())
                for mid in need - have:
                    miss_c[(reg.rx, reg.rz, ar)][mid] += 1
            if len(areas) > 1:
                inter = set.intersection(*[area_ids1.get(ar, set()) for ar in areas])
                if need - inter:
                    border_c[(reg.rx, reg.rz)] += 1
    nreg_bad = sorted(miss_c.items(), key=lambda kv: -sum(kv[1].values()))
    print("C areas: (region, area) pairs with models missing from the area: %d" % len(nreg_bad))
    for (rx, rz, ar), cnt in nreg_bad[:a.top]:
        print("   region %d,%d area %d: %d models, e.g. %s" % (rx, rz, ar, len(cnt),
              ", ".join("%s(%d cells)" % (names1[m] if m < len(names1) else m, n) for m, n in cnt.most_common(4))))
    out["area_missing"] = {"%d,%d,%d" % k: dict(v) for k, v in miss_c.items()}
    # budget: tiles inside the window; the frustum sees roughly a quarter of the window
    if budget:
        ts = sorted(b[1] for b in budget)
        ps = sorted(b[2] for b in budget)
        q = lambda v, f: v[min(len(v) - 1, int(len(v) * f))]
        print("D budget: tiles in PVS window median %d p90 %d max %d; polys median %d p90 %d max %d (cells %d)"
              % (q(ts, .5), q(ts, .9), ts[-1], q(ps, .5), q(ps, .9), ps[-1], len(budget)))
        over = [b for b in budget if b[1] / 4.0 > 640]
        print("   cells whose window tiles / 4 > 640 (tile list cap): %d; worst: %s" % (len(over), ", ".join(
            "cell %s tiles %d polys %d" % (b[0], b[1], b[2]) for b in sorted(budget, key=lambda b: -b[1])[:6])))
        out["budget_worst"] = sorted(budget, key=lambda b: -b[1])[:200]
    finish(out)


def finish(out):
    if a.json:
        Path(a.json).write_text(json.dumps(out, default=list), encoding="utf-8")
        print("json:", a.json)


main()
