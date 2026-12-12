"""c786_floor.py - C786 (Infrastructure #304, 03.12., user probe 70 snapshot 20261203-230706): no pedestrian on water.

Driver 2's pedestrian rule (REDRIVER2 pedest.c IsPavement: GetSurfaceIndex == -20 (surface 12) && RoadInCell != 0, used by
PingInPedestrians and CivPedWalk's look-ahead) reads only the coarse surface planes. Where the sea meets a promenade the
pavement plane can run past the drawn floor: Havana's Malecon pavement cell (z 61952..62976) is ONE surface-12 plane up to
the water, but its floor (PATH1, model 454) is the 261-unit strip at the road and the sea wall (model 866) stands behind
it; the last ~520 units are open sea in the picture. Driver 2 lets its peds walk there too (same data, same rule); the
user's probe-70 snapshot showed two such walkers 'on the sea' beside the wall.

This module finds, for every Driver 2 1024-cell that holds pavement and lies next to water (sea / surface 6 / 9 within one
cell), the 64-unit sub-points that are pavement on Driver 2's surface but have NO near-horizontal model polygon (the drawn
floor) within C786_TOL of that pavement height. Package asset c786_nofloor.bin (package CHI_C786=1):
    "C786", u32 n, n x { i16 cell_x, i16 cell_z (= D2 coordinate >> 10), u8 bits[32] (16 x 16 sub-points, row = z) }
sorted by (cell_z, cell_x). The plugin (CHI_C786=1, runtime) treats those points as not pavement in C274's tile fill and
ping-in, and pings out a walker standing on one (the IsPavement(.., pPed) -> flags 1 -> DestroyPedestrian path).

    python c786_floor.py CITY [--out FILE] [--sheet PNG]     (CITY = chicago / havana / vegas / rio; stats + optional asset)
"""
from __future__ import annotations

import math
import os
import struct
import sys
from collections import defaultdict

C786_TOL = 120          # D2 units between the pavement plane and a drawn floor polygon
QUAD = {1, 5, 7, 9, 11, 17, 19, 21, 23}
TRI4 = {4, 10, 20, 22}
TRI1 = {0, 8, 16, 18}
WATER = (6, 9)


def _floor_polys(m, allm, POLY_SIZES, minny=0.8):
    """the model's near-horizontal polygons (|n.y| >= minny), model space (y down)"""
    src = m
    if m.instance_number >= 0 and m.instance_number != m.index and m.instance_number in allm:
        src = allm[m.instance_number]
    try:
        vs = [struct.unpack_from("<3h", src.data, src.vertices + 8 * i) for i in range(src.num_vertices)]
    except struct.error:
        return []
    out, p = [], src.poly_block
    for _ in range(src.num_polys):
        if p >= len(src.data):
            break
        t = src.data[p] & 31
        size = POLY_SIZES.get(t)
        if not size:
            break
        if t in QUAD:
            idx = list(src.data[p + 4: p + 8])
        elif t in TRI4:
            idx = list(src.data[p + 4: p + 7])
        elif t in TRI1:
            idx = list(src.data[p + 1: p + 4])
        else:
            idx = []
        p += size
        if len(idx) == 4 and idx[2] == idx[3]:
            idx = idx[:3]
        if len(idx) < 3 or any(i >= len(vs) for i in idx):
            continue
        P = [vs[i] for i in idx]
        ax, ay, az = (P[1][k] - P[0][k] for k in range(3))
        bx, by, bz = (P[2][k] - P[0][k] for k in range(3))
        nx, ny, nz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
        nn = math.sqrt(nx * nx + ny * ny + nz * nz)
        if nn == 0 or abs(ny) / nn < minny:
            continue
        out.append(P)
    return out


def _hull(pts):
    cx = sum(p[0] for p in pts) / len(pts)
    cz = sum(p[1] for p in pts) / len(pts)
    return sorted(pts, key=lambda p: math.atan2(p[1] - cz, p[0] - cx))


def _inside(H, x, z):
    sg = 0
    for i in range(len(H)):
        x0, z0 = H[i]
        x1, z1 = H[(i + 1) % len(H)]
        cr = (x1 - x0) * (z - z0) - (z1 - z0) * (x - x0)
        if abs(cr) < 1e-6:
            continue
        if sg == 0:
            sg = 1 if cr > 0 else -1
        elif (cr > 0) != (sg > 0):
            return False
    return True


class Floors:
    def __init__(self, path: str):
        import d2cells
        import d2surface
        import models
        from levfile import Lev
        lev = Lev.parse(open(path, "rb").read())
        im, _ = models.inmem_models(lev)
        am = models.area_models(lev)
        self.allm = dict(am)
        self.allm.update(im)
        self.POLY_SIZES = models.POLY_SIZES
        _hdr, _sp, objects, _refs = d2cells.extract(path)
        self.grid = defaultdict(list)
        for o in objects.values():
            m = self.allm.get(o.model)
            if m is None:
                continue
            r = max(64, m.bounding_sphere or 1024)
            for gx in range((o.x - r) >> 10, ((o.x + r) >> 10) + 1):
                for gz in range((o.z - r) >> 10, ((o.z + r) >> 10) + 1):
                    self.grid[(gx, gz)].append(o)
        self.S = d2surface.Surface(path)
        self._fl = {}
        # Driver 2's sea tiles (shape flags 0x80 | 0x0400: Rio 51 / 777 / 783, Vegas 539) are water, not a floor
        self.sea_models = {i for i, m in self.allm.items() if m.shape_flags & 0x80 and m.shape_flags & 0x0400}
        self.sea_cells = set()
        for o in objects.values():
            if o.model in self.sea_models:
                r = max(64, self.allm[o.model].bounding_sphere or 1024)
                for gx in range((o.x - r) >> 10, ((o.x + r) >> 10) + 1):
                    for gz in range((o.z - r) >> 10, ((o.z + r) >> 10) + 1):
                        self.sea_cells.add((gx, gz))
        import cityprofile
        import d2overlay
        self.ov = d2overlay.Overlay(path)
        self.map_water = tuple(cityprofile.P.map_water)

    def _model_floors(self, mi):
        if mi not in self._fl:
            self._fl[mi] = [] if mi in self.sea_models else _floor_polys(self.allm[mi], self.allm, self.POLY_SIZES)
        return self._fl[mi]

    def cell_floors(self, gx, gz):
        """world floor polygons touching the 1024-cell: [(hull_xz, mean_up)]"""
        out = []
        for o in self.grid.get((gx, gz), ()):
            a = o.yang * 2 * math.pi / 64
            c, s = math.cos(a), math.sin(a)
            for P in self._model_floors(o.model):
                W = [(o.x + c * x + s * z, -(o.y + y), o.z - s * x + c * z) for x, y, z in P]
                xs = [w[0] for w in W]
                zs = [w[2] for w in W]
                if max(xs) < gx * 1024 or min(xs) > gx * 1024 + 1024 or max(zs) < gz * 1024 or min(zs) > gz * 1024 + 1024:
                    continue
                out.append((_hull([(w[0], w[2]) for w in W]), sum(w[1] for w in W) / len(W),
                            (min(xs), max(xs), min(zs), max(zs))))
        return out

    def covered_cell(self, gx, gz):
        """analysis only (runner census): 32-byte mask of sub-points under a drawn polygon more than 40 above the highest
        pavement level there (roofs / wall tops: the point is inside a building or wall, not over open water)"""
        polys = []
        for o in self.grid.get((gx, gz), ()):
            if o.model in self.sea_models:
                continue
            if ("all", o.model) not in self._fl:
                self._fl[("all", o.model)] = _floor_polys(self.allm[o.model], self.allm, self.POLY_SIZES, 0.05)
            a = o.yang * 2 * math.pi / 64
            c, s = math.cos(a), math.sin(a)
            for P in self._fl[("all", o.model)]:
                W = [(o.x + c * x + s * z, -(o.y + y), o.z - s * x + c * z) for x, y, z in P]
                polys.append((_hull([(w[0], w[2]) for w in W]), max(w[1] for w in W),
                              (min(w[0] for w in W), max(w[0] for w in W), min(w[2] for w in W), max(w[2] for w in W))))
        bits = bytearray(32)
        for row in range(16):
            z = gz * 1024 + row * 64 + 32
            for col in range(16):
                x = gx * 1024 + col * 64 + 32
                pl = self.pave_levels(x, z)
                top = max(pl) if pl else 0
                for H, up, bb in polys:
                    if up > top + 40 and bb[0] <= x <= bb[1] and bb[2] <= z <= bb[3] and _inside(H, x, z):
                        i = row * 16 + col
                        bits[i >> 3] |= 1 << (i & 7)
                        break
        return bytes(bits)

    def pave_levels(self, x, z):
        return [h for h, t in self.S.levels(x, z) if t == 12]

    def nofloor_cell(self, gx, gz, fl=None):
        """32-byte mask: bit (row * 16 + col) = sub-point (gx*1024 + col*64 + 32, gz*1024 + row*64 + 32) is pavement without
        a floor; also returns (pavement points, no-floor points)"""
        if fl is None:
            fl = self.cell_floors(gx, gz)
        bits = bytearray(32)
        npav = nno = 0
        for row in range(16):
            z = gz * 1024 + row * 64 + 32
            for col in range(16):
                x = gx * 1024 + col * 64 + 32
                pl = self.pave_levels(x, z)
                if not pl:
                    continue
                npav += 1
                ok = False
                for H, up, bb in fl:
                    if bb[0] <= x <= bb[1] and bb[2] <= z <= bb[3] and any(abs(up - h) <= C786_TOL for h in pl) and _inside(H, x, z):
                        ok = True
                        break
                if not ok:
                    i = row * 16 + col
                    bits[i >> 3] |= 1 << (i & 7)
                    nno += 1
        return bytes(bits), npav, nno

    def near_water(self, gx, gz):
        """the 1024-cell lies next to real water: Driver 2's overhead map (the converter's sea_kinds source: palette
        cityprofile.map_water, ~2048 units a pixel) within one pixel of the cell, or a Driver 2 sea tile in the 3 x 3 cells"""
        if any((gx + dx, gz + dz) in self.sea_cells for dx in (-1, 0, 1) for dz in (-1, 0, 1)):
            return True
        cx, cz, r = gx * 1024 + 512, gz * 1024 + 512, self.ov.scale
        return any(self.ov.at(cx + ox, cz + oz) in self.map_water for ox in (-r, 0, r) for oz in (-r, 0, r))

    def candidates(self):
        """1024-cells with pavement (8 x 8 samples) next to real water"""
        out = []
        for (gx, gz) in sorted(self.grid.keys(), key=lambda c: (c[1], c[0])):
            if not self.near_water(gx, gz):
                continue
            if any(t == 12 for k in range(64) for _h, t in self.S.levels(gx * 1024 + (k % 8) * 128 + 64, gz * 1024 + (k // 8) * 128 + 64)):
                out.append((gx, gz))
        return out


def build(path: str, out: str | None = None, log=print):
    F = Floors(path)
    cells = F.candidates()
    recs = []
    tp = tn = 0
    for gx, gz in cells:
        bits, npav, nno = F.nofloor_cell(gx, gz)
        tp += npav
        tn += nno
        if nno:
            recs.append((gz, gx, bits))
    recs.sort()
    blob = b"C786" + struct.pack("<I", len(recs)) + b"".join(struct.pack("<hh", gx, gz) + bits for gz, gx, bits in recs)
    if out:
        open(out, "wb").write(blob)
    log("c786: %d pavement cells next to water, pavement sub-points %d, without a floor %d (%.1f %%), %d cells in the asset%s" % (
        len(cells), tp, tn, 100.0 * tn / max(1, tp), len(recs), (" -> %s (%d B)" % (out, len(blob))) if out else ""))
    return blob, F, recs


def main(argv):
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("city")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    os.environ["CHI_CITY"] = {"vegas": "VEGAS", "lasvegas": "VEGAS"}.get(a.city.lower(), a.city.upper())
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import cityprofile
    import inputs
    build(inputs.path(cityprofile.P.lev_day), a.out)


if __name__ == "__main__":
    main(sys.argv[1:])
