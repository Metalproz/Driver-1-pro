"""c667_la_airport.py - C667 (Infrastructure #227, 25.11.): Driver 1 traffic roads for LA's airport (beyond the original).

Driver 1's own LA data has no traffic at the airport: the airport block (road grid cols 611-638, rows 785-812, region 82)
has kerb cells (0x8000) but no road ids, road 243 (the spur's southbound carriageway from the highway junction 152) ends in
a dead end (ConnectIdx[1] = -1: FUN_80016F0C's junction pick fails, FUN_800154A8 refuses every spawn on it) and junction
153 (where the northbound carriageway 244 meets the highway) has all four exits flagged 'no exit' (entry flags 6), so no
car can be spawned on 244 either. Highway cars may still turn into 243 at 152 and drive to its dead end (night run).

This module adds, in Driver 1's own formats (ROADS 8 / JUNCTIONS 9 / ROADBOUNDS 16 / JUNCBOUNDS 17 + the region's
road-map cells, the same rules d1roads.py follows for the converted cities):
  7 junctions (ids 167..173)  JA 622-623 / JB 624-627 at the spur's foot, NW / NE / SW / SE ring corners, JS bottom middle
  7 roads (ids 259..265)      ring T1 / T3 (top, westbound), W (southbound), E (northbound), B1 / B2 (bottom, eastbound),
                              C (the terminal's middle road, southbound)
  243 -> JA, 244 -> JB (no dead ends), 243 / 244 one lane on their outer column (bollards on the inner lanes), junction\n  153's east exit (road 240) opened (flags 6 -> 4).
Flow: highway east -> 152 -> 243 S -> JA (right) -> T1 W -> NW (left) -> W S -> SW (left) -> B1 E -> JS (straight) -> B2 E
-> SE (left) -> E N -> NE (left) -> T3 W -> JB: right -> 244 N -> 153 (right) -> 240 E, or left -> C S -> JS (left) -> B2 ...
Every move through a junction is a 90-degree turn or an aligned straight: Driver 1's junction state drives a 'straight' along
the entry lane, so r1 / r2's C northbound into JB -> 244 (C at cols 624-625, 244 at 626-627) sent cars up the median in state 3
(road -1) for ever, JB stayed 'occupied' and T3 queued 13 cars. Driver 1's own spawn picker / AI / car budget drive it.
Road-height words (roadh) stay as they are (the block's tarmac already has road-surface bits); only the road-map ids of
region 82 change, re-encoded in place (the region keeps its block count). PS1-native: pure level data.

usage: python c667_la_airport.py IN.lev OUT.lev   (IN = Driver 1's LA.LEV or an LA-derived level, e.g. LA by day)
"""
from __future__ import annotations

import struct
import sys

from levfile import Lev
from mapinfo import MapHeader, SpoolInfo, MAP, SPOOLINFO

ROADS, JUNCS, RBOUNDS, JBOUNDS = 8, 9, 16, 17
GW = GH = 1080                    # LA road grid (ROADMAP lump 7)
BLOCK = 2048
N_ROADS0, N_JUNCS0 = 259, 167

# junction id: (name, col0, row0, w, h)
J = {167: ("JA", 622, 786, 2, 2), 168: ("JB", 624, 786, 4, 2), 169: ("NW", 612, 786, 2, 2), 170: ("NE", 636, 786, 2, 2),
     171: ("SW", 612, 810, 2, 2), 172: ("SE", 636, 810, 2, 2), 173: ("JS", 624, 810, 2, 2)}
# road id: (name, col0, row0, col1, row1 inclusive, dir 0 = z / 1 = x, LaneDirs, junction at the low end, at the high end)
# LaneDirs popcount = lanes in mode 0 (z road, northbound, high-x side) / mode 1 (x road, eastbound, high-z side)
R = {259: ("T1", 614, 786, 621, 787, 1, 0, 169, 167),
     260: ("T3", 628, 786, 635, 787, 1, 0, 168, 170),
     261: ("W", 612, 788, 613, 809, 0, 0, 169, 171),
     262: ("E", 636, 788, 637, 809, 0, 3, 170, 172),
     263: ("B1", 614, 810, 623, 811, 1, 3, 171, 173),
     264: ("B2", 626, 810, 635, 811, 1, 3, 173, 172),
     265: ("C", 624, 788, 625, 809, 0, 0, 168, 173)}
# r2 (Infrastructure #227 26.11., #228's probe-62 finding: LA night queues at the NE corner, 3 of 4 runs): with two lanes per
# one-way road Driver 1 numbers the lanes from opposite sides per mode (northbound lane 0 = east column 637, westbound lane 0 =
# south row 787) and a car keeps its lane index through a junction, so the two streams of a left turn cross inside the 2 x 2
# box (E lane 0 col 637 -> T3 row 787 across E lane 1 col 636 -> T3 row 786): cars wedged in NE (state 3, speed 0), E and T3
# queued. Every new road is now ONE lane on its right-hand side (right-hand traffic, as the spur since r1): the bounds shrink to
# that column / row, NumLanes 1; the road-map ids keep both cells (a spawn there is placed on the lane by FUN_80014FC4).
LANE = {259: 786, 260: 786, 261: 612, 262: 637, 263: 811, 264: 811, 265: 624}   # x road: row; z road: column
# r2 (2): one lane alone did not do it (night run 1: 5 cars wedged in NE, T3 / E queued): JB's left turn T3 -> C closed a cycle
# (JB -> C -> JS -> B2 -> SE -> E -> NE -> T3 -> JB) that the night traffic fills until it gridlocks. JB's south exit (C) gets
# Driver 1's own 'no exit' entry flags 6 (bit 1, FUN_80016F0C skips it; C stays in the slot for the lane tables), so the network
# is a tree draining to 244: cars spawned on C still drive it south.
NOEXIT = {(168, 2): 6}
# junction slots: 0 = north (smaller row), 1 = east, 2 = south, 3 = west -> (road, other-end junction)
SLOTS = {167: {0: (243, 152), 3: (259, 169)},
         168: {0: (244, 153), 1: (260, 170), 2: (265, 173)},
         169: {1: (259, 167), 2: (261, 171)},
         170: {3: (260, 168), 2: (262, 172)},
         171: {0: (261, 169), 1: (263, 173)},
         172: {0: (262, 170), 3: (264, 173)},
         173: {0: (265, 168), 3: (263, 171), 1: (264, 172)}}


def _lump(lev, t):
    return next(l for l in lev.inmem.lumps if l.type == t)


def _check_original(roads, juncs):
    r243 = struct.unpack_from("<3hbbhbbhh", roads, 4 + 16 * 243)
    r244 = struct.unpack_from("<3hbbhbbhh", roads, 4 + 16 * 244)
    if r243 != (243, 152, -1, 2, 0, 67, 0, 0, 622, 719) or r244 != (244, 153, -1, 2, 3, 67, 0, 0, 626, 719):
        raise SystemExit("C667: not Driver 1's LA road data (roads 243 / 244 differ): %s %s" % (r243, r244))
    if struct.unpack_from("<i", roads, 0)[0] != N_ROADS0 or struct.unpack_from("<i", juncs, 0)[0] != N_JUNCS0:
        raise SystemExit("C667: LA road / junction counts differ")


def patch(raw: bytes) -> bytes:
    lev = Lev.parse(raw)
    if not lev.d1:
        raise SystemExit("C667: expects a Driver 1 LEV")
    lr, lj, lrb, ljb = (_lump(lev, t) for t in (ROADS, JUNCS, RBOUNDS, JBOUNDS))
    _check_original(lr.data, lj.data)
    roads, juncs, rb, jb = bytearray(lr.data), bytearray(lj.data), bytearray(lrb.data), bytearray(ljb.data)
    # existing records: 243 / 244 high end -> JA / JB; 152 slot 2 / 153 slot 2 fromJunc; 153 slot 1 (road 240) exit open
    struct.pack_into("<h", roads, 4 + 16 * 243 + 4, 167)
    struct.pack_into("<h", roads, 4 + 16 * 244 + 4, 168)
    # the spur's inner lanes (243 col 623, 244 col 626) run through Driver 1's orange bollards (model 536, every ~4 cells on
    # the carriageways' centre lines, x 123800 / 129800): lane-0 cars stopped against them (r5 day: 9 cars standing on 243).
    # Both carriageways become one-lane roads on their outer column (243: col 622, 244: col 627); the road-map ids stay, a
    # spawn on an inner cell is placed on the lane by FUN_80014FC4 as for any z road.
    struct.pack_into("<b", roads, 4 + 16 * 243 + 6, 1)                 # NumLanes 2 -> 1 (LaneDirs 0: southbound)
    struct.pack_into("<bb", roads, 4 + 16 * 244 + 6, 1, 1)             # NumLanes 1, LaneDirs 1 (northbound)
    struct.pack_into("<h", roads, 4 + 16 * 244 + 12, 627)
    assert struct.unpack_from("<4i", rb, 4 + 20 * 243) == (82, 179, 83, 245) and struct.unpack_from("<4i", rb, 4 + 20 * 244) == (86, 179, 87, 245)
    struct.pack_into("<i", rb, 4 + 20 * 243 + 8, 82)                   # x2 83 -> 82
    struct.pack_into("<i", rb, 4 + 20 * 244, 87)                       # x1 86 -> 87
    for j, road, other in ((152, 243, 167), (153, 244, 168)):
        o = 4 + 44 * j + 8 + 8 * 2
        assert struct.unpack_from("<h", juncs, o + 2)[0] == road
        struct.pack_into("<h", juncs, o, other)
    o153 = 4 + 44 * 153 + 8 + 8 * 1
    assert struct.unpack_from("<2h", juncs, o153) == (154, 240) and struct.unpack_from("<h", juncs, o153 + 4)[0] == 6
    struct.pack_into("<h", juncs, o153 + 4, 4)
    # new roads + bounds
    for rid in sorted(R):
        name, c0, r0, c1, r1, d, lanes, ja, jz = R[rid]
        length = (c1 - c0 + 1) if d else (r1 - r0 + 1)
        if d:
            r0 = r1 = LANE[rid]
        else:
            c0 = c1 = LANE[rid]
        lanes = 1 if lanes else 0                                     # one lane: LaneDirs popcount 1 = mode 0 / 1, 0 = mode 2 / 3
        roads += struct.pack("<3hbbhbbhh", rid, ja, jz, 1, lanes, length, 0, 0, c0, r0)
        rb += struct.pack("<4iB3B", c0 - GW // 2, r0 - GH // 2, c1 - GW // 2, r1 - GH // 2, d, 0, 0, 0)
    for jid in sorted(J):
        name, c0, r0, w, h = J[jid]
        rec = struct.pack("<hbbhbb", jid, 0, 0x22, 0, 0, 0)
        for k in range(4):
            road, other = SLOTS[jid].get(k, (-1, -1))
            rec += struct.pack("<4h", other, road, NOEXIT.get((jid, k), 0), 0)
        juncs += rec + struct.pack("<hh", c0, r0)
        jb += struct.pack("<2i", (c0 + w // 2 - GW // 2) * 1500, (r0 + h // 2 - GH // 2) * 1500)
    struct.pack_into("<i", roads, 0, N_ROADS0 + len(R))
    struct.pack_into("<i", juncs, 0, N_JUNCS0 + len(J))
    struct.pack_into("<i", rb, 0, N_ROADS0 + len(R))
    struct.pack_into("<i", jb, 0, N_JUNCS0 + len(J))
    lr.data, lj.data, lrb.data, ljb.data = bytes(roads), bytes(juncs), bytes(rb), bytes(jb)
    lev.inmem.declared_size = None     # Driver 1's wrapper size = its body (as in every original level); the sector capacity stays
    # road-map cells of region 82 (grid cols 600-659, rows 780-839)
    hdr = MapHeader.parse(lev.loadtime.get(MAP).data)
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    rx, gr0 = 10, 780
    rz = hdr.regions_down - 1 - gr0 // 60
    reg = rz * hdr.regions_across + rx
    off = sp.region_offsets[reg]
    offset, _a, _b, _pvs, _cd0, _cd1, _cd2, _sr, _nca, nroadm, _nroadh = sp.spools[off]
    p = offset * BLOCK
    seg = lev.spooled[p: p + nroadm * BLOCK]
    cells, q = [], 0
    while len(cells) < 3600:
        n, v = struct.unpack_from("<hH", seg, q); q += 4
        cells.extend([v] * n)
    want = {}
    for jid, (_n, c0, r0, w, h) in J.items():
        for r in range(r0, r0 + h):
            for c in range(c0, c0 + w):
                want[(c, r)] = 0x4000 | jid
    for rid, (_n, c0, r0, c1, r1, *_x) in R.items():
        for r in range(r0, r1 + 1):
            for c in range(c0, c1 + 1):
                want[(c, r)] = rid
    for (c, r), v in want.items():
        i = (r - gr0) * 60 + (c - rx * 60)
        if cells[i] not in (0xFFFF, 0x8000):
            raise SystemExit("C667: cell %d,%d already holds %04x" % (c, r, cells[i]))
        cells[i] = v
    enc, i = b"", 0
    while i < 3600:
        k = i
        while k < 3600 and cells[k] == cells[i] and k - i < 32767:
            k += 1
        enc += struct.pack("<hH", k - i, cells[i]); i = k
    if len(enc) > len(seg):
        raise SystemExit("C667: region %d road map grew past its %d blocks" % (reg, nroadm))
    seg = enc + seg[len(enc):]
    lev.spooled = lev.spooled[:p] + seg + lev.spooled[p + len(seg):]
    out = lev.build()
    if len(out) != len(raw):
        raise SystemExit("C667: level size changed (%d -> %d)" % (len(raw), len(out)))
    return out


if __name__ == "__main__":
    data = patch(open(sys.argv[1], "rb").read())
    open(sys.argv[2], "wb").write(data)
    print("C667: %s -> %s (%d roads, %d junctions)" % (sys.argv[1], sys.argv[2], N_ROADS0 + len(R), N_JUNCS0 + len(J)))
