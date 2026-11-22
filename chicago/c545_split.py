"""c545_split.py - C545 (Infrastructure #186, 20.11.; user probe 55 'tiles / sprites stretch across the screen').

Driver 1's world renderer (0x800307FC) projects a model's vertices into a screen-point cache in the scratchpad at
0x1F8001F0 + 4 x index (transform loop 0x80030A1C / 0x80031050..0x800310B4; the plain handlers 0x80030380..0x800305A0 read
it back with 'add sX, sX, v1; lw sX, 0x1f0(sX)'). The scratchpad is 1 KB, so only indices 0..131 fit: index 132 and up
lands past 0x1F800400 (the recomp reads 0 there = a corner at the screen origin, the PS1 would raise a bus error). Driver 1's
own models stay below that (Miami's largest has < 128 vertices); Driver 2 draws per polygon (REDRIVER2 draw.c
PlotBuildingModel / PlotBuildingModelSubdivNxN: gte_ldv3 + rtpt per polygon, no cache), so its models may be bigger. In the four
Driver 2 cities one placed world model passes the limit: Las Vegas 878 (200 vertices; the long red-roofed building of the
user's snapshots 67 / 68: its roof / wall quads stretched to the top-left corner). (Chicago's LORRY, 144 vertices, is drawn
by the EVENT drawer, whose limit is 127: exe group C545E.)

CHI_C545_SPLIT=1 (converter, default OFF): every placed world model whose polygons reference a vertex >= C545_VLIM (132) is
cut into two models of the same polygon count and group table: part A (the original index) keeps the polygons of a spatial
half (greedy along the axis that needs the fewest parts) with only their vertices, part B (appended in-memory model, every
placement of A gets a twin cell object) the rest; each part's foreign polygons are collapsed to vertex 0 (zero area, nothing
drawn), so the group planes / sort groups and collision (A only) stay Driver 1's. Level data only (PS1-native).
"""
from __future__ import annotations

import os
import struct

from models import Model, POLY_SIZES

ON = os.environ.get("CHI_C545_SPLIT", "0") == "1"
VLIM = int(os.environ.get("CHI_C545_VLIM", "132") or 132)
# vertex index bytes of a converted (Driver 1) polygon: flat triangle 8 = bytes 1..3 (handler 0x80030380 reads word 0),
# flat quad 9 = bytes 4..7 (0x800303E8 reads word 1), textured 10 / 11 = bytes 4..6 / 4..7
VIDX = {8: (1, 3), 9: (4, 4), 10: (4, 3), 11: (4, 4)}
EVENT_NAMES = {"LORRY", "ELTRAIN", "TRAIN", "DETONATOR", "CHOPPERCLEAN", "CHOPPERDAM", "FRAME", "HUB", "CAR", "FERRY",
               "BOAT01"}


def _polys(m: Model):
    out, q = [], m.poly_block
    for _ in range(m.num_polys):
        t = m.data[q] & 31
        size = POLY_SIZES.get(t)
        if not size or q + size > len(m.data):
            return None
        out.append((q, t))
        q += size
    return out


def _idx(data, q, t):
    o, n = VIDX[t]
    return list(data[q + o: q + o + n])


VIDX_D2 = {**VIDX, 20: (4, 3), 21: (4, 4)}   # planning on Driver 2's own models (gouraud types before SHRINK)


def needs_split(m: Model, table=VIDX) -> bool:
    if m.num_polys == 0 or m.instance_number >= 0 or m.shape_flags & 0x2480 or m.shape_flags & 0x4000:
        return False                        # tiles (0x0400 / 0x2000 / 0x80), sprites (0x4000), instances: other paths
    ps = _polys(m)
    if not ps or any(t not in table for _q, t in ps):
        return False
    mx = max(max(m.data[q + table[t][0]: q + table[t][0] + table[t][1]]) for q, t in ps)
    return mx >= VLIM or m.num_vertices > VLIM


def plan(models: dict, placed: set, names: list) -> list:
    """D2 (unconverted) models -> sorted ids to split (placed, not event-drawn, not instanced by another model)."""
    inst_src = {m.instance_number for m in models.values() if m.instance_number >= 0}
    out = []
    for i in sorted(placed):
        m = models.get(i)
        if m is None or i in inst_src or (i < len(names) and names[i] in EVENT_NAMES):
            continue
        if needs_split(m, VIDX_D2):
            out.append(i)
    return out


def _verts(m: Model):
    return [struct.unpack_from("<4h", m.data, m.vertices + 8 * k) for k in range(m.num_vertices)]


def partition(m: Model):
    """-> (set of polygon numbers of part A, set of part B) or None: greedy along x / y / z, the first axis giving two
    parts of <= VLIM vertices each."""
    ps = _polys(m)
    vs = _verts(m)
    idx = [_idx(m.data, q, t) for q, t in ps]
    for ax in (0, 2, 1):
        order = sorted(range(len(ps)), key=lambda k: sum(vs[i][ax] for i in idx[k] if i < len(vs)) / len(idx[k]))
        a, cur = [], set()
        for k in order:
            if len(cur | set(idx[k])) > VLIM:
                break
            a.append(k)
            cur |= set(idx[k])
        b = [k for k in order if k not in set(a)]
        if len({i for k in b for i in idx[k]}) <= VLIM:
            return set(a), set(b)
    return None


def _part(m: Model, keep: set, collision: bool) -> bytes:
    """the model with only the polygons in `keep` drawn (others collapsed to vertex 0) and only their vertices."""
    ps = _polys(m)
    used = sorted({i for k in keep for i in _idx(m.data, *ps[k])})
    remap = {old: new for new, old in enumerate(used)}
    data = bytearray(m.data)
    for k, (q, t) in enumerate(ps):
        o, n = VIDX[t]
        new = [remap[i] for i in data[q + o: q + o + n]] if k in keep else [0] * n
        data[q + o: q + o + n] = bytes(new)
    vblock = b"".join(m.data[m.vertices + 8 * i: m.vertices + 8 * i + 8] for i in used)
    v_end = m.vertices + 8 * m.num_vertices
    delta = len(vblock) - 8 * m.num_vertices
    out = bytearray(data[:m.vertices]) + vblock + data[v_end:]
    for f in (0x10, 0x14, 0x18, 0x1C, 0x20):          # vertices, poly_block, normals, point_normals, collision_block
        off = struct.unpack_from("<i", out, f)[0]
        if off >= v_end:
            struct.pack_into("<i", out, f, off + delta)
    struct.pack_into("<h", out, 0x0C, len(used))
    out[6] = min(255, len(used))                        # tri_verts: every vertex (near objects transform these)
    if not collision:
        struct.pack_into("<i", out, 0x20, 0)
    return bytes(out)


def split(data: bytes):
    """converted model bytes -> (part A bytes, part B bytes) or None."""
    m = Model.parse(-1, data)
    if not needs_split(m):
        return None
    pr = partition(m)
    if pr is None:
        return None
    a, b = pr
    return _part(m, a, True), _part(m, b, False)

