"""c260_amap.py - C260 offline stall map (Infrastructure #68, 08.11.): simulates Driver 1's area-switch rule
(exe_patches AREA_SWITCH_CODE = convert.loadable_areas fire()) from the Take a Ride start over every reachable street
cell of a converted D2 city (polish_areas.reachability) and marks the cells where a switch fires while the car is
already inside the spool-sync wait guard of the firing entry's edge (FUN_80032F98: 6 cells) = an unavoidable wait at
any CD speed ("edge stall"). Run from driver_personal/chicago:
    CHI_CITY=CHICAGO python devtools/c260_amap.py work/LEVEL.lev [--png map.png] [--cross crossings.json]
--cross writes the drivable crossings (straight street approach) for runner c260_cross. --pred N tries a
predictive-switch rule (an experiment: it ping-pongs, not adopted).
"""
import sys, os, collections, argparse
sys.path.insert(0, os.getcwd())
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np
from levfile import Lev
from mapinfo import SpoolInfo, SPOOLINFO, MapHeader, MAP
import polish_areas, worldscale as ws, inputs

ap = argparse.ArgumentParser()
ap.add_argument("lev"); ap.add_argument("--pred", type=int, default=0); ap.add_argument("--png")
ap.add_argument("--cross"); ap.add_argument("--hold", type=int, default=1)
a = ap.parse_args()
lev = Lev.parse(open(a.lev, "rb").read())
h = MapHeader.parse(lev.loadtime.get(MAP).data); sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
RC = h.region_size; RX, RZ = h.cells_across // RC, h.cells_down // RC
NX, NZ = h.cells_across, h.cells_down
half_x, half_z = NX * h.cell_size // 2, NZ * h.cell_size // 2
ent = {}
for i, o in enumerate(sp.region_offsets):
    if o == 0xFFFF:
        continue
    t = sp.spools[o]
    ent[(i % RX, i // RX)] = [(t[1] & 63, t[1] >> 6), (t[2] & 63, t[2] >> 6)]

reach, X0, Z0 = polish_areas.reachability(inputs.d2_lev())
jj, ii = np.nonzero(reach)
R = polish_areas.RES
x1 = np.rint((X0 + ii * R + R // 2) * ws.SCALE).astype(np.int64) + ws.OFFSET_X
z1 = np.rint((Z0 + jj * R + R // 2) * ws.SCALE).astype(np.int64) + ws.OFFSET_Z
cx = (x1 + half_x) // h.cell_size; cz = (z1 + half_z) // h.cell_size
ok = (cx >= 0) & (cx < NX) & (cz >= 0) & (cz < NZ)
cells = set(zip(cx[ok].tolist(), cz[ok].tolist()))
LO, HI = 13, RC - 13


def fire_normal(c, loaded):
    reg = (c[0] // RC, c[1] // RC); ix, iz = c[0] % RC, c[1] % RC
    e = ent.get(reg)
    if not e:
        return loaded, None
    for area, d in e:
        if area == loaded:
            continue
        if (d == 0 and iz > HI) or (d == 1 and ix > HI) or (d == 2 and iz < LO) or (d == 3 and ix < LO):
            return area, d
    if loaded not in (e[0][0], e[1][0]):
        return e[1][0], e[1][1]
    return loaded, None


EDGES = [(1, 0, 1), (-1, 0, 3), (0, 1, 0), (0, -1, 2)]   # step, dir of the edge in this region (0 +z,1 +x,2 -z,3 -x)
OPP = {0: 2, 1: 3, 2: 0, 3: 1}


def edge_dist(c, d):
    ix, iz = c[0] % RC, c[1] % RC
    return {0: RC - 1 - iz, 1: RC - 1 - ix, 2: iz, 3: ix}[d]


def pred(c, loaded):
    """P rule: within P cells of an edge whose neighbour region would switch on entry (an entry pointing back at that
    edge, area X != loaded) and X is one of this region's entries -> X (or hold X when loaded)."""
    reg = (c[0] // RC, c[1] // RC)
    e = ent.get(reg)
    if not e:
        return None
    best = None
    for dx, dz, d in EDGES:
        dist = edge_dist(c, d)
        if dist >= a.pred:
            continue
        n = (reg[0] + dx, reg[1] + dz)
        en = ent.get(n)
        if not en:
            continue
        # the cell just across the edge at the same lateral position
        ix, iz = c[0], c[1]
        nc = {0: (ix, (reg[1] + 1) * RC), 1: ((reg[0] + 1) * RC, iz), 2: (ix, reg[1] * RC - 1), 3: (reg[0] * RC - 1, iz)}[d]
        X, dd = fire_normal(nc, loaded)
        if X == loaded:
            # hold only when the neighbour wants what is loaded and would switch otherwise
            continue
        if not guard(nc, dd):
            continue
        if X not in (e[0][0], e[1][0]):
            continue
        if best is None or dist < best[0]:
            best = (dist, X, d)
    return best


def fire(c, loaded):
    if a.pred:
        p = pred(c, loaded)
        if p:
            if p[1] != loaded:
                return p[1], p[2]
            if a.hold:
                return loaded, None
    return fire_normal(c, loaded)


def guard(c, d):
    ix, iz = c[0] % RC, c[1] % RC
    return {0: iz > 24, 1: ix > 24, 2: iz < 6, 3: ix < 6}[d]


# start: every reachable cell with its region's own area (like convert.loadable_areas, all cells seeded)
seen = set(); todo = []
from cityprofile import P
sx, sz = P.start_d2
sx1 = round(sx * ws.SCALE) + ws.OFFSET_X; sz1 = round(sz * ws.SCALE) + ws.OFFSET_Z
c0 = ((sx1 + half_x) // h.cell_size, (sz1 + half_z) // h.cell_size)
if c0 not in cells:
    c0 = min(cells, key=lambda c: abs(c[0] - c0[0]) + abs(c[1] - c0[1]))
e0 = ent[(c0[0] // RC, c0[1] // RC)]
for ar in set(x for x, _ in e0):
    s = (c0, ar); seen.add(s); todo.append(s)
KIND=collections.Counter(); CROSS=[]; stall_cells = collections.Counter(); switch_n = 0; stall_trans = 0; bg_trans = 0
while todo:
    c, loaded = todo.pop()
    for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        n = (c[0] + dx, c[1] + dz)
        if n not in cells:
            continue
        new, d = fire(n, loaded)
        if new != loaded:
            switch_n += 1
            if guard(n, d):
                stall_trans += 1; stall_cells[n] += 1; CROSS.append((c, n, loaded, new, d))
                rc=(c[0]//RC,c[1]//RC); rn=(n[0]//RC,n[1]//RC)
                e=ent[rn]
                own = loaded not in (e[0][0],e[1][0]) and not any(ar==new and ar!=loaded and dd==d for ar,dd in e[:1])
                kind = ('cross' if rc!=rn else 'inside') + ('/own' if loaded not in (e[0][0],e[1][0]) else '/entry')
                if rc!=rn:
                    step=(rn[0]-rc[0],rn[1]-rc[1]); cross_dir={(1,0):3,(-1,0):1,(0,1):2,(0,-1):0}[step]
                    kind += '/back' if d==cross_dir else '/other'
                KIND[kind]+=1
            else:
                bg_trans += 1
        s = (n, new)
        if s not in seen:
            seen.add(s); todo.append(s)
regs = collections.Counter((c[0] // RC, c[1] // RC) for c in stall_cells)
print("%s pred=%d reach_cells=%d switch_transitions=%d edge_stall_transitions=%d background=%d stall_cells=%d regions=%d"
      % (os.path.basename(a.lev), a.pred, len(cells), switch_n, stall_trans, bg_trans, len(stall_cells), len(regs)))
print(dict(KIND))
if a.png:
    from PIL import Image
    im = Image.new("RGB", (NX, NZ), (0, 0, 0)); px = im.load()
    for c in cells:
        px[c[0], NZ - 1 - c[1]] = (90, 90, 90)
    for i in range(0, NX, RC):
        for z in range(NZ):
            px[i, z] = (40, 40, 80)
    for j in range(0, NZ, RC):
        for x in range(NX):
            px[x, NZ - 1 - j] = (40, 40, 80)
    for c in stall_cells:
        px[c[0], NZ - 1 - c[1]] = (255, 40, 40)
    im.save(a.png)

if a.cross:
    import json
    out, used = [], set()
    for c, n, loaded, new, d in CROSS:
        rc, rn = (c[0] // RC, c[1] // RC), (n[0] // RC, n[1] // RC)
        if rc == rn:
            continue
        step = (n[0] - c[0], n[1] - c[1])
        key = (rc, rn, (n[0] // 4) if step[0] == 0 else (n[1] // 4))
        if key in used:
            continue
        # straight approach along reachable D2 pixels (RES units): lateral offsets inside the crossing cell,
        # the longest straight run of reachable pixels through the edge (>= 8 cells back, >= 4 cells on)
        import math
        best = None
        cs = h.cell_size
        stp = R * ws.SCALE                                   # D1 units per pixel
        lat_axis = 0 if step[0] == 0 else 1                  # 0: lateral = x (moving along z)
        edge = (n[0] if step[0] else n[1]) * cs + (0 if (step[0] + step[1]) > 0 else cs) - (half_x if step[0] else half_z)
        lo_l = (c[lat_axis] * cs) - (half_x if lat_axis == 0 else half_z)
        for kk in range(1, 9):
            lat = lo_l + cs * kk / 9.0
            def ok(along):
                x, z = (lat, along) if lat_axis == 0 else (along, lat)
                ii_ = int(((x - ws.OFFSET_X) / ws.SCALE - X0) // R); jj_ = int(((z - ws.OFFSET_Z) / ws.SCALE - Z0) // R)
                return 0 <= jj_ < reach.shape[0] and 0 <= ii_ < reach.shape[1] and bool(reach[jj_, ii_])
            sgn = step[0] + step[1]
            b = 0
            while b * stp < 20 * cs and ok(edge - sgn * (b + 1) * stp):
                b += 1
            f = 0
            while f * stp < 6 * cs and ok(edge + sgn * (f + 1) * stp):
                f += 1
            if b * stp >= 8 * cs and f * stp >= 4 * cs:
                cand = (b * stp, lat, f * stp)
                if best is None or cand[0] > best[0]:
                    best = cand
        if not best:
            continue
        used.add(key)
        sgn = step[0] + step[1]
        back_u = min(best[0], 14 * cs) - stp
        along_s, along_c = edge - sgn * back_u, edge + sgn * cs / 2
        def w2(along):
            return (best[1], along) if lat_axis == 0 else (along, best[1])
        hd = math.atan2(step[0], step[1])
        out.append({"from_reg": rc[0] + rc[1] * RX, "to_reg": rn[0] + rn[1] * RX, "start": w2(along_s), "cross": w2(along_c),
                    "heading": hd, "back": int(back_u), "loaded": loaded, "new": new, "dir": d})
    json.dump(out, open(a.cross, "w"), indent=0)
    print("crossings with a straight approach:", len(out), "of", len(CROSS))
