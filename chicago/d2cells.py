"""d2cells.py — extract every placed object (cell object) from a Driver 2 LEV.

Follows OpenDriver2Tools CDriver2LevelRegion::LoadRegionData / StartIterator /
GetNextPackedCop / UnpackCellObject. Returns unique objects with world
position, Y angle (0..63) and model index, plus which cells listed them.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass

from levfile import Lev
from mapinfo import MapHeader, SpoolInfo, MAP, SPOOLINFO

BLOCK = 2048


@dataclass
class CellObject:
    x: int
    y: int
    z: int
    yang: int      # 0..63 (64 steps per turn)
    model: int


def unpack_cell_pointers(src: bytes, cells: int) -> list[int]:
    packtype = struct.unpack_from("<i", src, 4)[0]
    data = memoryview(src)[8:]
    words = lambda i: struct.unpack_from("<H", data, 2 * i)[0]
    out = []
    if packtype == 0:
        return [0xFFFF] * cells
    if packtype == 1:
        return [words(i) for i in range(cells)]
    if packtype == 2:
        k = 0
        pcode = words(k); k += 1
        bit = 0x8000
        for _ in range(cells):
            if pcode & bit:
                out.append(words(k)); k += 1
            else:
                out.append(0xFFFF)
            bit >>= 1
            if bit == 0:
                bit = 0x8000
                pcode = words(k); k += 1
        return out
    raise ValueError("bad cell pointer pack type %d" % packtype)


def unpack_object(raw: bytes, off: int, near_x: int, near_z: int) -> CellObject:
    px, py, pz, value = struct.unpack_from("<4H", raw, off)
    x = near_x + struct.unpack("<h", struct.pack("<H", (px - near_x) & 0xFFFF))[0]
    z = near_z + struct.unpack("<h", struct.pack("<H", (pz - near_z) & 0xFFFF))[0]
    y = struct.unpack("<h", struct.pack("<H", py))[0] >> 1
    return CellObject(x, y, z, value & 0x3F, (value >> 6) | ((py & 1) << 10))


# C234 / C235 (Infrastructure #59, 07.11., Strategy via #60): Driver 2 draws a cell's typed sub-lists (0x4000 | level
# headers) only from an event camera (REDRIVER2 cell.c GetFirstPackedCop, level -1 in play). Level 100 holds mission
# props and the static stand-ins of Driver 2's EVENT objects (event.c SetUpEvents draws the Ferris wheel, Havana ferry /
# lift, Las Vegas monorail / trains, Rio ferry as moving events in free roam too). CHI_C234_LEVEL100=1 drops the level-100
# objects Driver 2 never shows in free roam and that block roads: the gates (Chicago 68 GATE across every lifting bridge,
# Las Vegas GATE01, Rio GATE01 / GATE03) and Rio's DETONATOR. The event stand-ins (Ferris wheel CAR / FRAME / HUB, FERRY,
# LIFT, MONORAIL, doors, LORRY) stay: removing them would remove things Driver 2 shows (animated). =all drops every
# level-100 object. Default off (extraction unchanged). Levels 0..15 always stay (Chicago's bridge leaves, C235).
import os as _os
_L100 = _os.environ.get("CHI_C234_LEVEL100", "0")
DROP_LEVELS = {100} if _L100 in ("1", "all") else set()
DROP_NAMES = None if _L100 == "all" else {b"GATE", b"GATE01", b"GATE02", b"GATE03", b"DETONATOR"}
# C268 #89 r3: CHI_U2_KEEPDET=1 keeps the level-100 DETONATOR placements (Rio: the 3 on M35's boat) so the model data stays
# in the level (Driver 2 finds it by name for its mission events); the plugin never draws those stand-ins (c240_xform hides
# DETONATOR in Rio; they have no collision boxes). Default off.
if DROP_NAMES is not None and _os.environ.get("CHI_U2_KEEPDET", "0") == "1":
    DROP_NAMES = DROP_NAMES - {b"DETONATOR"}


# C529 (Infrastructure #183, 20.11.): CHI_C529_LEV=1 keeps the level-100 stand-ins of Driver 2's Take a Ride secret-car gates that
# C234's name list drops: event.c vegasDoor[4] 'GATE01' (123936, 4928) and rioDoor[4] 'GATE03' (-40432, 383328). They are
# FixedEvent doors (InitDoor: drawn + EventCop-collided from the level start, opened only by the secret-car switch), not the
# never-shown props C234 aimed at; every other dropped placement stays dropped (Rio's race-track GATE01 pair (-274016, -322432 /
# -321408) = rioDoor[2] / [3], the 68 Chicago bridge GATEs, Rio's DETONATORs). Driver 2's level has no stand-in for rioDoor[5]
# (the gate's second leaf, GATE03 at (-39424, 383328), closed rotation 0): with the switch a copy of the GATE03 placement is
# added there (yang 0, its own cell). The plugin (CHI_C529, chicago/c528/c528_secret.c) turns them. Default off.
_C529_LEV = _os.environ.get("CHI_C529_LEV", "0") == "1"
_C529_KEEP = {(b"GATE01", 123936, 4928), (b"GATE03", -40432, 383328)}
_C529_CLONE = {(b"GATE03", -40432, 383328): (-39424, 383328, 0)}
# C529 r3 (Infrastructure #202, 22.11., Strategy 21.11. 'GATE03-copy removal OK for probe 57'): the level-100 GATE04 at
# (-39424, 383328) IS rioDoor[5]'s leaf (#183 r3, c528_secret.c turns it); the copy above stood shut in the opening and the
# plugin moves it off the map at run time. CHI_C529_NOCLONE=1 stops adding it (the plugin's 300-unit check then finds nothing).
if _os.environ.get("CHI_C529_NOCLONE", "0") == "1":
    _C529_CLONE = {}
# C587 (Infrastructure #195, 20.11.): CHI_C587_LEV=1 also keeps Rio's race-track gates = event.c rioDoor[2] / [3] 'GATE01' at
# (-274016, -321408) yang 48 / (-274016, -322432) yang 16 (FixedEvent Y doors, closed 3072 / 1024: drawn + EventCop-collided from
# the level start in Driver 2, opened once by the Take a Ride switch T5 = TriggerEvent(4)); the plugin (CHI_C587,
# chicago/c587/c587_interact.c) turns them. Default off.
_C587_LEV = _os.environ.get("CHI_C587_LEV", "0") == "1"
_C587_KEEP = {(b"GATE01", -274016, -321408), (b"GATE01", -274016, -322432)}
_C529_KEEP = (_C529_KEEP if _C529_LEV else set()) | (_C587_KEEP if _C587_LEV else set())


def extract(path: str):
    lev = Lev.parse(open(path, "rb").read())
    if lev.d1:
        raise ValueError("expects a Driver 2 LEV")
    hdr = MapHeader.parse(lev.loadtime.get(MAP).data)
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    mapdata = lev.loadtime.get(MAP).data
    nstrad = hdr.num_straddlers
    straddlers_raw = mapdata[48: 48 + 8 * nstrad]   # PACKED_CELL_OBJECT[] after header+count

    objects: dict[tuple, CellObject] = {}
    dropped: set = set()
    if DROP_LEVELS:
        from mapinfo import MODELNAMES
        _names = lev.loadtime.get(MODELNAMES).data.split(b"\0")

        def _model_name(raw, roff):
            v, py = struct.unpack_from("<H", raw, roff + 6)[0], struct.unpack_from("<H", raw, roff + 2)[0]
            m = (v >> 6) | ((py & 1) << 10)
            return _names[m] if m < len(_names) else b""
    refs: dict[tuple, list] = {}
    c529_add: dict = {}
    rs = hdr.region_size
    spooled = lev.spooled
    for idx, off in enumerate(sp.region_offsets):
        if off == 0xFFFF:
            continue
        rx, rz = idx % hdr.regions_across, idx // hdr.regions_across
        barrel = (rx & 1) + (rz & 1) * 2
        offset, _ca, _cb, pvs, cd0, cd1, cd2, *_ = sp.spools[off]
        base = offset * BLOCK
        ptrs_raw = spooled[base: base + cd1 * BLOCK]
        cells_raw = spooled[base + cd1 * BLOCK: base + (cd1 + cd0) * BLOCK]
        objs_raw = spooled[base + (cd1 + cd0) * BLOCK: base + (cd1 + cd0 + cd2) * BLOCK]
        ptrs = unpack_cell_pointers(ptrs_raw, rs * rs)
        add = sp.cell_objects[barrel] if False else None  # see object_base below
        object_base = sum(sp.cell_objects[:barrel])  # m_cell_objects_add[barrel]

        def cell_num(i):
            return struct.unpack_from("<H", cells_raw, 2 * i)[0]

        for c, ptr in enumerate(ptrs):
            if ptr == 0xFFFF:
                continue
            level = -1
            cx = rx * rs + c % rs
            cz = rz * rs + c // rs
            near_x = (cx - hdr.cells_across // 2) * hdr.cell_size
            near_z = (cz - hdr.cells_down // 2) * hdr.cell_size
            i = ptr
            first = True
            while True:
                num = cell_num(i)
                if not first:
                    pass
                if num & 0x4000:          # typed sub-list marker: skip to its start
                    level = num & 0x3FFF
                    i += 1
                    num = cell_num(i)
                n = num & 0x3FFF
                if n < nstrad:
                    key = ("s", n)
                    raw, roff = straddlers_raw, 8 * n
                else:
                    key = (idx, n)
                    raw, roff = objs_raw, 8 * (n - object_base - nstrad)
                value, py = struct.unpack_from("<H", raw, roff + 6)[0], struct.unpack_from("<H", raw, roff + 2)[0]
                if DROP_LEVELS and level in DROP_LEVELS and (DROP_NAMES is None or _model_name(raw, roff) in DROP_NAMES) and not (
                        (_C529_LEV or _C587_LEV) and _c529_keep(_model_name(raw, roff), unpack_object(raw, roff, near_x, near_z), key, c529_add,
                                                 hdr, cx, cz)):
                    dropped.add(key)
                elif not (value == 0xFFFF and (py & 1)):
                    if key not in objects:
                        objects[key] = unpack_object(raw, roff, near_x, near_z)
                    refs.setdefault(key, []).append((cx, cz))
                if num & 0x8000:
                    break
                i += 1
                first = False
    for k, o in c529_add.items():                     # C529: the added second leaf (rioDoor[5])
        objects[k] = o
        cs = hdr.cell_size
        refs[k] = [(o.x // cs + hdr.cells_across // 2, o.z // cs + hdr.cells_down // 2)]
        print("C529 added the stand-in model %d at (%d, %d) yang %d, cell %s" % (o.model, o.x, o.z, o.yang, refs[k][0]))
    if dropped:
        print("C234 dropped Driver 2 sub-list objects (levels %s): %d (%d also in a drawn list, kept)"
              % (sorted(DROP_LEVELS), len(dropped - set(objects)), len(dropped & set(objects))))
    return hdr, sp, objects, refs


def _c529_keep(name, o, key, add, hdr, cx, cz) -> bool:
    """C529: 1 = this level-100 placement is a kept secret-car gate (also records the second leaf's copy)"""
    if (name, o.x, o.z) not in _C529_KEEP:
        return False
    c = _C529_CLONE.get((name, o.x, o.z))
    if c and ("c529", c[0], c[1]) not in add:
        add[("c529", c[0], c[1])] = CellObject(c[0], o.y, c[1], c[2], o.model)
    print("C529 kept the level-100 stand-in %s at (%d, %d) yang %d (cell %d %d)" % (name.decode(), o.x, o.z, o.yang, cx, cz))
    return True


if __name__ == "__main__":
    import sys, collections
    hdr, sp, objects, refs = extract(sys.argv[1])
    print("unique objects:", len(objects), " header num_cell_objects:", hdr.num_cell_objects,
          " straddlers:", sum(1 for k in objects if k[0] == "s"), "/", hdr.num_straddlers)
    xs = [o.x for o in objects.values()]; zs = [o.z for o in objects.values()]; ys = [o.y for o in objects.values()]
    print("x %d..%d  z %d..%d  y %d..%d" % (min(xs), max(xs), min(zs), max(zs), min(ys), max(ys)))
    per = collections.Counter(len(v) for v in refs.values())
    print("cells per object:", sorted(per.items())[:10])
    models = collections.Counter(o.model for o in objects.values())
    print("distinct models placed:", len(models), " max model index:", max(models))


# C604 (Infrastructure #201, 22.11.): Driver 2's typed sub-list level of every placed object that is NOT in a cell's default list
# (REDRIVER2 cell.c GetFirstPackedCop: level -1 = default list only; main.c Havana3DOcclusion draws Havana's secret base = levels
# 9..15 by camera position). extract() flattens the sub-lists; this returns {(x, y, z, model): level} for sub-list-only objects.
def sublist_levels(path: str) -> dict:
    lev = Lev.parse(open(path, "rb").read())
    hdr = MapHeader.parse(lev.loadtime.get(MAP).data)
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    mapdata = lev.loadtime.get(MAP).data
    nstrad = hdr.num_straddlers
    straddlers_raw = mapdata[48: 48 + 8 * nstrad]
    rs = hdr.region_size
    lv: dict = {}
    for idx, off in enumerate(sp.region_offsets):
        if off == 0xFFFF:
            continue
        rx, rz = idx % hdr.regions_across, idx // hdr.regions_across
        barrel = (rx & 1) + (rz & 1) * 2
        offset, _ca, _cb, _pvs, cd0, cd1, cd2, *_ = sp.spools[off]
        base = offset * BLOCK
        ptrs = unpack_cell_pointers(lev.spooled[base: base + cd1 * BLOCK], rs * rs)
        cells_raw = lev.spooled[base + cd1 * BLOCK: base + (cd1 + cd0) * BLOCK]
        objs_raw = lev.spooled[base + (cd1 + cd0) * BLOCK: base + (cd1 + cd0 + cd2) * BLOCK]
        object_base = sum(sp.cell_objects[:barrel])
        for c, ptr in enumerate(ptrs):
            if ptr == 0xFFFF:
                continue
            level = -1
            cx, cz = rx * rs + c % rs, rz * rs + c // rs
            near_x = (cx - hdr.cells_across // 2) * hdr.cell_size
            near_z = (cz - hdr.cells_down // 2) * hdr.cell_size
            i = ptr
            while True:
                num = struct.unpack_from("<H", cells_raw, 2 * i)[0]
                if num & 0x4000:
                    level = num & 0x3FFF
                    i += 1
                    num = struct.unpack_from("<H", cells_raw, 2 * i)[0]
                n = num & 0x3FFF
                if n < nstrad:
                    raw, roff = straddlers_raw, 8 * n
                else:
                    raw, roff = objs_raw, 8 * (n - object_base - nstrad)
                value, py = struct.unpack_from("<H", raw, roff + 6)[0], struct.unpack_from("<H", raw, roff + 2)[0]
                if not (value == 0xFFFF and (py & 1)):
                    o = unpack_object(raw, roff, near_x, near_z)
                    k = (o.x, o.y, o.z, o.model)
                    if level == -1:
                        lv[k] = -1
                    elif lv.get(k, level) != -1:
                        lv[k] = level
                if num & 0x8000:
                    break
                i += 1
    return {k: v for k, v in lv.items() if v != -1}
