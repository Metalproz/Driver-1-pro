"""c873_cards.py - C873 (Infrastructure #372, 13.12.): the start-point map cards (build_package CHI_C873_PKG=1, default OFF).

User 13.12.: a start-point picker like Driv3r's location select (option A): the map of the city, Left / Right = the next start
point, the player sees where the car starts. One card file per map, made on the player's PC from the player's discs
(disc-derived, never git): assets/c873/<key>.cmc, keys miami frisco la ny chicago havana vegas rio newtown arena_0..arena_11
(arena_N = C859's s_m859[N], chicago/m353/m353_maps.c). Read by chicago/c873/c873_mapcard.c.

Pictures (4-bit, the map's own 16-colour CLUT):
- Driver 1 cities: lump 24 (the pause map: 32 x 32 tiles, RNC2) of the D1 LEV; world -> map col = oc + z / 2812,
  row = orr + x / 2812 (exe table 0x8008B080 + CITY * 24, + 48; LA = #299's fit). San Francisco / LA store their map turned
  (labels sideways): the card turns SF 90 degrees clockwise (= the in-game pause map), LA 90 degrees counter-clockwise.
- Driver 2 cities: the overlay map of the D2 day LEV (d2overlay.Overlay), world through minimap_cal.CAL (the frame the engine's
  map / minimap draw the player in, C154): px = xo + DX0 + BX * x2 / s2, py = yo + DY0 - BZ * z2 / s2, x2 = D1 -> D2 units.
- Newtown (CREDITS.LEV, no lump 24): drawn from the level's road map (spooled roadm cells, 1500 units, 3 px a cell) in Driver 1's
  map style (white roads, red kerbs, green ground).
- MP arenas (C859): no picture of their own: the city's card (base) + the arena's rectangle; the plugin darkens the map round it.
Player dot (r2, user 14.12.): Driver 1's own minimap sprite, texture SUN2 (80 x 78, 4-bit, the same texels / CLUT in every D1
level; FUN_8005717C draws it subtractively under the player's white TILE_1), read from MIAMI.LEV, in every city card.

File (little endian): 'C873', u16 version 2, u16 flags (1 = arena), u16 W, H, DW, DH (dot sprite); i32 a, b, d, e (map px per D1
unit, x 2^24), i32 c, f (px, x 2^8): px = a x + b z + c, py = d x + e z + f; u16 clut[16] (0x0000 -> 0x8000: opaque black);
i32 default starts [3][x, z, rot] (Free Ride day, Free Ride night, Survival; D1 units); u16 rect[4] (arena tiles in map px,
x0 y0 x1 y1, 0 = none); u16 empty colour, u16 0; char base[16] (arena: the city card that holds the picture, else zeros) = 136
bytes; then (no base) W * H / 2 bytes map (low nibble = left texel), u16 dot clut[16], DW * DH / 2 bytes dot.
"""
from __future__ import annotations

import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
if CHI not in sys.path:
    sys.path.insert(0, CHI)

D2_SCALE = 1.32                                    # worldscale.SCALE (D1 units per D2 unit)
# Driver 1 maps: (lump-24 W, H, tiles, oc, orr, turn: 0 / "cw" / "ccw" = as the in-game pause map shows it); NOTES '#299'
# (#372: SF's pause map in game = the stored picture turned 90 degrees clockwise, labels upright; LA's labels read upright turned
# counter-clockwise)
D1 = {"miami": ("MIAMI", 384, 256, 96, 189.0, 128.0, 0),
      "frisco": ("FRISCO", 384, 416, 156, 131.0, 210.0, "cw"),
      "la": ("LA", 192, 416, 78, 180.2, 254.8, "ccw"),
      "ny": ("NEWYORK", 384, 224, 84, 174.0, 141.0, 0)}
# default starts (D1 units): Driver 1 MISSION.BLK Take a Ride / Survival starts ('0x13 x z' + '0x34 heading')
D1_DEF = {"miami": ((134000, 420739, 3072), (73440, -79248, 3966)),
          "frisco": ((-389478, 179363, -7), (252728, 183230, -1234)),
          "la": ((376863, -217530, 5), (349249, -206231, -994)),
          "ny": ((-136176, -358832, -1025), (-19732, 497829, -1484)),
          "newtown": ((18000, 7500, 0), (18000, 7500, 0))}   # Newtown: driver_chicago.c's start table (road 8), C181 Survival
D2 = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}
# C859 arenas, s_m859 order: (city, MP_349 arena / track name, tile rect in the turned MP lump grid tx0, ty0, tx1, ty1)
ARENAS = (("CHICAGO", "River North", (8, 5, 10, 7)), ("CHICAGO", "Cabrini Green", (2, 7, 4, 9)),
          ("HAVANA", "Plaza", (1, 7, 3, 9)), ("HAVANA", "Old Havana", (4, 12, 6, 14)),
          ("RIO", "Centro", (14, 6, 16, 8)), ("RIO", "Flamengo", (9, 8, 11, 10)),
          ("VEGAS", "Downtown", (15, 5, 18, 7)), ("VEGAS", "Lakes", (14, 0, 16, 2)),
          ("VEGAS", "Ghost Town", (18, 1, 20, 3)), ("VEGAS", "North Vegas", (19, 4, 20, 6)),
          ("RIO", "Mountain Track", (11, 1, 13, 3)), ("RIO", "Circuit", (4, 1, 6, 3)))


def pack4(px):
    if len(px) & 1:
        px = bytes(px) + b"\0"
    return bytes((px[i] & 15) | ((px[i + 1] & 15) << 4) for i in range(0, len(px), 2))


def write(path, w, h, px, clut, aff, defaults, rect=(0, 0, 0, 0), empty=0, flags=0, base="", dot=None):
    assert base or (w % 2 == 0 and len(px) == w * h)
    a, b, c, d, e, f = aff
    clut = [(v if v != 0 else 0x8000) for v in clut]
    dw, dh = (0, 0) if base else dot[:2]
    hd = b"C873" + struct.pack("<HHHHHH", 2, flags, w, h, dw, dh)
    hd += struct.pack("<4i", *(int(round(v * (1 << 24))) for v in (a, b, d, e)))
    hd += struct.pack("<2i", int(round(c * 256)), int(round(f * 256)))
    hd += struct.pack("<16H", *clut)
    for x, z, r in defaults:
        hd += struct.pack("<3i", x, z, r)
    hd += struct.pack("<4H", *rect) + struct.pack("<HH", empty, 0) + struct.pack("<16s", base.encode())
    assert len(hd) == 136
    blob = hd if base else hd + pack4(px) + struct.pack("<16H", *dot[2]) + pack4(dot[3])
    tmp = path + ".tmp"
    with open(tmp, "wb") as fh:
        fh.write(blob)
    os.replace(tmp, path)
    return len(blob)


def dot_sprite():
    """(w, h, clut, texels) of Driver 1's minimap player dot: texture SUN2 of MIAMI.LEV"""
    from c227_lows import d1_level
    from levfile import Lev
    from texpages import read_pages
    lev = Lev.parse(d1_level("MIAMI"))
    ti, pages = read_pages(lev)
    names = lev.loadtime.get(5).data
    for pg, dets in enumerate(ti.details):
        for k, (_i, off, x, y, w, h) in enumerate(dets):
            if pg in pages and names[off:names.index(b"\0", off)] == b"SUN2":
                t = pages[pg].texels                 # 256 x 256, 4-bit, low nibble = left
                px = bytes((t[(y + r) * 128 + (x + q) // 2] >> (4 * ((x + q) & 1))) & 15 for r in range(h) for q in range(w))
                return w, h, struct.unpack("<16H", pages[pg].cluts[k][:32]), px
    raise ValueError("MIAMI: no texture SUN2")


# ---- Driver 1 cities ----------------------------------------------------------------------------------------------
def d1_lump24(name):
    from c227_lows import d1_level
    from levfile import Lev
    lev = Lev.parse(d1_level(name))
    for sec in (lev.loadtime, lev.inmem):
        for l in sec.lumps:
            if l.type == 24:
                return bytes(l.data)
    raise ValueError("%s: no lump 24" % name)


def d1_card(key):
    from d2overlay import rnc2
    name, w, h, nt, oc, orr, turn = D1[key]
    d = d1_lump24(name)
    clut = [struct.unpack_from("<H", d, 0x148 + 2 * k)[0] for k in range(16)]
    px = bytearray(w * h)
    across = w // 32
    for t in range(nt):
        off = struct.unpack_from("<H", d, 2 * t)[0]
        if d[off:off + 3] != b"RNC":
            continue
        tile = rnc2(d[off + 18:], 512)
        tx, ty = (t % across) * 32, (t // across) * 32
        for k, b in enumerate(tile):
            y, x = divmod(2 * k, 32)
            if ty + y < h:
                px[(ty + y) * w + tx + x] = b & 15
                px[(ty + y) * w + tx + x + 1] = b >> 4
    s = 1.0 / 2812
    aff = [0.0, s, oc, s, 0.0, orr]                  # px = oc + z / 2812, py = orr + x / 2812
    a, b, c, d, e, f = aff
    if turn == "cw":                                 # old (x, y) -> new (h - 1 - y, x); u' = h - v, v' = u
        px = bytearray(px[(h - 1 - xn) * w + yn] for yn in range(w) for xn in range(h))
        aff, w, h = [-d, -e, h - f, a, b, c], h, w
    elif turn == "ccw":                              # old (x, y) -> new (y, w - 1 - x); u' = v, v' = w - u
        px = bytearray(px[xn * w + (w - 1 - yn)] for yn in range(w) for xn in range(h))
        aff, w, h = [d, e, f, -a, -b, w - c], h, w
    fr, sv = D1_DEF[key]
    empty = collections.Counter(px).most_common(1)[0][0]
    return dict(w=w, h=h, px=px, clut=clut, aff=aff, defaults=(fr, fr, sv), empty=empty)


# ---- Driver 2 cities ----------------------------------------------------------------------------------------------
def d2_frame(city):
    """(Overlay, affine D1 -> overlay px) of a Driver 2 city"""
    import inputs
    import cityprofile as cp
    import d2overlay
    from minimap_cal import CAL
    p = cp.PROFILES[city]
    ov = d2overlay.Overlay(inputs.path(p.lev_day), city)
    ox, oz = -round(p.centre_d2[0] * D2_SCALE), -round(p.centre_d2[1] * D2_SCALE)   # worldscale.OFFSET_X / _Z
    dx0, bx, dy0, bz = CAL[city]
    k = 1.0 / (D2_SCALE * ov.scale)
    # px = xo + DX0 + BX * (x - ox) / 1.32 / s2, py = yo + DY0 - BZ * (z - oz) / 1.32 / s2
    aff = [bx * k, 0.0, ov.xo + dx0 - bx * k * ox, 0.0, -bz * k, ov.yo + dy0 + bz * k * oz]
    return ov, aff, p


def to_d1(p, xz):
    return (int(round(xz[0] * D2_SCALE)) - round(p.centre_d2[0] * D2_SCALE),
            int(round(xz[1] * D2_SCALE)) - round(p.centre_d2[1] * D2_SCALE))


def d2_card(key, cache):
    import cityprofile as cp
    city = D2[key]
    ov, aff, p = d2_frame(city)
    day, night, rot = cp.C156_DRIVE[city]
    sv = cp.C181_SURVIVAL[city]
    defaults = (to_d1(p, day) + (rot,), to_d1(p, night) + (rot,), to_d1(p, sv[0]) + (sv[1],))
    px = bytearray(ov.px)
    card = dict(w=ov.w, h=ov.h, px=px, clut=list(ov.clut), aff=aff, defaults=defaults, empty=ov.dummy & 15)
    cache[city] = card
    return card


def arena_card(i, cache):
    import cityprofile as cp
    city, name, (tx0, ty0, tx1, ty1) = ARENAS[i]
    base = cache[city]
    m = cp.MP_349[city]
    hit = [a for a in tuple(m["arenas"]) + tuple(m.get("tracks", ())) if a[1] == name]
    _reg, _n, xz, rot = hit[0]
    p = cp.PROFILES[city]
    w, h = base["w"], base["h"]
    a_tiles = h // 32                                # turned grid -> D2 picture: col = ty, row = A - 1 - tx
    x0, x1 = ty0 * 32, (ty1 + 1) * 32
    y0, y1 = (a_tiles - 1 - tx1) * 32, (a_tiles - tx0) * 32
    st = to_d1(p, xz) + (rot,)
    return dict(w=w, h=h, px=None, clut=base["clut"], aff=base["aff"], defaults=(st, st, st), empty=base["empty"],
                rect=(x0, y0, x1, y1), flags=1, base=city.lower())


# ---- Newtown ------------------------------------------------------------------------------------------------------
def bgr555(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


NT_PAL = [0x8000, bgr555(248, 248, 248), bgr555(216, 40, 88), bgr555(192, 224, 160)]   # black, road, kerb, ground (D1 map colours)
NT_SCALE = 3                                       # px per road cell (1500 units)


def newtown_card():
    from c227_lows import d1_level
    from levfile import Lev
    from mapinfo import MapHeader, SpoolInfo, MAP, SPOOLINFO
    from d1cells import decode_roadm
    lev = Lev.parse(d1_level("CREDITS"))
    hdr = MapHeader.parse(lev.loadtime.get(MAP).data)
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    ra, rd = hdr.regions_across, hdr.regions_down
    cw, ch = 2 * hdr.cells_across, 2 * hdr.cells_down    # road map cells (1500 units), 60 x 60 per region, regions bottom-up
    road = bytearray(cw * ch)
    for idx, off in enumerate(sp.region_offsets):
        if off == 0xFFFF:
            continue
        o = sp.spools[off]
        p = o[0] * 2048
        ids = decode_roadm(lev.spooled[p:p + o[9] * 2048])
        rx, rz = idx % ra, rd - 1 - idx // ra
        for k, v in enumerate(ids):
            if v != 0xFFFF:
                road[(rz * 60 + k // 60) * cw + rx * 60 + k % 60] = 1
    cells = [i for i in range(cw * ch) if road[i]]
    cs, rs = [i % cw for i in cells], [i // cw for i in cells]
    m = 16                                           # margin in cells
    c0, c1 = max(0, min(cs) - m), min(cw, max(cs) + 1 + m)
    r0, r1 = max(0, min(rs) - m), min(ch, max(rs) + 1 + m)
    w, h = (c1 - c0) * NT_SCALE, (r1 - r0) * NT_SCALE
    w += w & 1
    px = bytearray([3]) * (w * h)
    for y in range(h):
        r = r0 + y // NT_SCALE
        for x in range(min(w, (c1 - c0) * NT_SCALE)):
            if road[r * cw + c0 + x // NT_SCALE]:
                px[y * w + x] = 1
    kerb = bytearray(px)
    for y in range(h):
        for x in range(w):
            if px[y * w + x] != 3:
                continue
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < h and 0 <= xx < w and px[yy * w + xx] == 1:
                        kerb[y * w + x] = 2
    s = NT_SCALE / 1500.0                            # col = (x + cw * 750 + 750) / 1500, row = (ch * 750 - z + 750) / 1500
    aff = [s, 0.0, (cw * 750 + 750) * s - c0 * NT_SCALE, 0.0, -s, (ch * 750 + 750) * s - r0 * NT_SCALE]
    fr, sv = D1_DEF["newtown"]
    return dict(w=w, h=h, px=kerb, clut=NT_PAL + [0x8000] * 12, aff=aff, defaults=(fr, fr, sv), empty=3)


# ---- driver ---------------------------------------------------------------------------------------------------------
def build(out_dir, only=None):
    os.makedirs(out_dir, exist_ok=True)
    done, cache = [], {}
    try:
        dot = dot_sprite()
    except Exception as e:                           # no dot = no cards (every map keeps its list)
        return ["FAILED: the player dot (%s)" % (str(e).strip()[-120:] or type(e).__name__)]
    jobs = list(D1) + list(D2) + ["newtown"] + ["arena_%d" % i for i in range(len(ARENAS))]
    if os.environ.get("CHI_C883") == "1":                # C883 (#372, default OFF): Newtown + Desert cards from the level geometry
        jobs += ["newtown_c883", "desert_c883"]          # (c883_cards.py; the plugin reads them only with CHI_C883=1)
    for key in jobs:
        if only and key not in only and not (key in D2 and any(o.startswith("arena_") for o in only)):
            continue
        try:
            if key in D1:
                c = d1_card(key)
            elif key in D2:
                c = d2_card(key, cache)
            elif key == "newtown":
                c = newtown_card()
            elif key.endswith("_c883"):
                import c883_cards
                c = c883_cards.card(key[:-5])
            else:
                c = arena_card(int(key.split("_")[1]), cache)
            n = write(os.path.join(out_dir, key + ".cmc"), c["w"], c["h"], c["px"], c["clut"], c["aff"], c["defaults"],
                      c.get("rect", (0, 0, 0, 0)), c["empty"], c.get("flags", 0), c.get("base", ""), dot)
            done.append("%s %dx%d %d B" % (key, c["w"], c["h"], n))
        except Exception as e:                       # one missing input = no card for that map (its list stays)
            done.append("%s FAILED (%s)" % (key, str(e).strip()[-120:] or type(e).__name__))
    return done


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "out")
    for line in build(out, set(sys.argv[2:]) or None):
        print("C873:", line)
