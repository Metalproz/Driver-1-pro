"""C557 r3 (Infrastructure #188, 20.11.): wall edges of Rio's lowered mountain hole.

Driver 1's road map has no walls: a car on the C557 floor (2703 under the street) that reaches a cell 2700 higher is put
on top of it at once (a visible jump; Strategy: 'no visible rescue jumps'). This tool reads a level converted with
CHI_C486=1 CHI_C557=1, takes every cell reachable from the hole floor with height steps <= STEP (the area a car can drive
in down there) and lists each edge to a neighbour more than STEP higher. convert.py (CHI_C557_WALL) places an invisible
collision slab (model C557WALL) on the floor side of every such edge, so the car bumps there like at a building.

    python c557_walls.py LEVEL [OUT.json] [STEP]      (default OUT = work/c557_walls_rio.json, STEP 400)
Exit search: with STEP <= 600 no street-level cell outside the hole is reachable (the only 650-unit chain ends at a
steep D2 rock face where the car tips over: no climbable exit; a ramp would go beyond Driver 2 = user decision)."""
from __future__ import annotations

import io
import json
import os
import sys
import contextlib


def main():
    lev_path = sys.argv[1]
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "work", "c557_walls_rio.json")
    step = int(sys.argv[3]) if len(sys.argv) > 3 else 400
    os.environ["CHI_CITY"] = "RIO"
    os.environ.setdefault("CHI_INPUTS", "disc")
    os.environ.setdefault("CHI_D2_LEV", "day")
    os.chdir(here)
    sys.path.insert(0, here)
    with contextlib.redirect_stdout(io.StringIO()):
        import convert as cv
        import worldscale as ws
        from d1cells import extract
        kinds = cv.sea_kinds(ws.CELLS_ACROSS, ws.CELLS_DOWN)
    _, hdr, _, _, regs = extract(lev_path)
    rz_n = hdr.regions_down
    val = {}
    for r in regs:
        for i in range(min(3600, len(r.road_values))):
            val[(r.rx * 60 + i % 60, (rz_n - 1 - r.rz) * 60 + i // 60)] = r.road_values[i]
    walls(val, kinds, cv, ws, step, os.path.basename(lev_path), out)


def walls(val, kinds, cv, ws, step, level, out):
    """The wall list from road-map values {(col, row): u32} (C673: also called by convert.py's CHI_C557_LIST mode with its
    in-memory road map, the same cells / values a converted level stores)."""
    def up(k):
        v = val.get(k)
        if v is None:
            return None
        h = v & 0xFFF8
        return -(h - 0x10000 if h & 0x8000 else h)
    ins = {k for k, v in kinds.items() if v == "inside"}
    holes = [c for c in cv._comps4(ins) if len(c) >= cv.C486_MIN and all((up(k) or 0) < -cv.C557_Y // 2 for k in c)] \
        if cv.C557_Y else []
    if not cv.C557_Y:
        holes = [c for c in cv._comps4(ins) if len(c) >= cv.C486_MIN and all((up(k) or 0) < -1350 for k in c)]
    floor = {k for c in holes for k in c}
    n4 = lambda c: ((c[0] + 1, c[1]), (c[0] - 1, c[1]), (c[0], c[1] + 1), (c[0], c[1] - 1))
    seen, todo = set(floor), list(floor)
    while todo:
        c = todo.pop()
        for n in n4(c):
            if n not in seen and up(n) is not None and abs(up(n) - up(c)) <= step:
                seen.add(n)
                todo.append(n)
    hx, hz = ws.CELLS_ACROSS // 2 * 3000, ws.CELLS_DOWN // 2 * 3000
    exits = [k for k in seen if k not in floor and abs(up(k)) < 300 and kinds.get(k) is None]
    edges = []
    for c in sorted(seen):
        for n in n4(c):
            if n not in seen and up(n) is not None and up(n) - up(c) > step:
                edges.append({"x": c[0] * 1500 - hx, "z": hz - c[1] * 1500, "y": up(c), "dx": n[0] - c[0],
                              "dz": c[1] - n[1], "step": up(n) - up(c)})
    json.dump({"step": step, "level": level, "floor": len(floor), "reach": len(seen),
               "exits": len(exits), "edges": edges}, open(out, "w"), indent=0)
    print("C557 walls: %d hole floor cells, %d reachable cells, %d street-level exits, %d wall edges -> %s"
          % (len(floor), len(seen), len(exits), len(edges), out))


if __name__ == "__main__":
    main()
