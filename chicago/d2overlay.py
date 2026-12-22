"""d2overlay.py - Driver 2's overhead map (LUMP_OVERLAYMAP 24) as a pixel grid.

REDRIVER2 overmap.c: the lump starts with u16 offsets of 32x32 4-bit tiles
(RNC method 2 packed, rnc_2.c), the 16-colour CLUT sits at +512. Tiles run
12 across (width / 32). Pixel (px, py) <-> Driver 2 world:
x = (px - x_offset - 48) * scale, z = (y_offset + 48 - py) * scale.

    m = Overlay(inputs.path("d2_CHICAGO.LEV"))   # inputs.py: from the player's Driver 2 disc
    m.at(x, z) -> palette index; m.rgb(index) -> (r, g, b)
"""
from __future__ import annotations

import struct

from levfile import Lev

OVERLAYMAP = 24
# x_offset, y_offset, width, height, toptile, dummy, scale (overmap.c overlaidmaps)
# REDRIVER2 overmap.c overlaidmaps[GameLevel]: x_offset, y_offset, width, height, toptile, dummy, scale
CITY = {"CHICAGO": (197, 318, 384, 672, 252, 0x99, 2145), "HAVANA": (229, 85, 544, 352, 187, 0x88, 2048),
        "VEGAS": (68, 457, 288, 672, 189, 0xBB, 1911), "RIO": (159, 207, 416, 576, 252, 0x44, 2048)}
WINDOW = 48     # pixels: the offsets are for the drawn window, not the bitmap (fitted on the roads)


def rnc2(src: bytes, size: int) -> bytes:
    """RNC method 2 unpack (rnc_2.c); src starts after the 18-byte header."""
    out = bytearray()
    p = 0
    bits = 0

    def byte():
        nonlocal p
        b = src[p] if p < len(src) else 0
        p += 1
        return b

    def get(n):
        nonlocal bits
        v = 0
        for _ in range(n):
            nb = 1 if bits & 0x80 else 0
            bits = (bits << 1) & 0xFF
            if not bits:
                bits = byte()
                nb = 1 if bits & 0x80 else 0
                bits = ((bits << 1) & 0xFF) | 1
            v = (v << 1) + nb
        return v

    def offset():
        v = 0
        if get(1):
            v = get(1)
            if get(1):
                v = v * 2 + 4 + get(1)
                if not get(1):
                    v = v * 2 + get(1)
            elif v == 0:
                v = get(1) + 2
        return (v << 8) + byte() + 1

    get(2)
    while len(out) < size and p < len(src):
        if not get(1):
            out.append(byte())
            continue
        length = 2
        if not get(1):
            length = 4 + get(1)
            if get(1):
                length = (length - 1) * 2 + get(1)
                if length == 9:
                    length = (get(4) + 3) * 4
                    for _ in range(length):
                        out.append(byte())
                    continue
            off = offset()
        else:
            if get(1):
                if get(1):
                    length = byte() + 8
                    if length == 8:
                        if not get(1):
                            break
                        continue
                else:
                    length = 3
                off = offset()
            else:
                off = byte() + 1
        for _ in range(length):
            out.append(out[-off] if off <= len(out) else 0)
    return bytes(out[:size])


class Overlay:
    def __init__(self, path: str, city: str = None):
        city = city or __import__("cityprofile").P.name     # M3: the profile's city
        lev = Lev.parse(open(path, "rb").read())
        data = None
        for sec in (lev.loadtime, lev.inmem):
            try:
                data = sec.get(OVERLAYMAP).data
                break
            except Exception:
                pass
        self.xo, self.yo, self.w, self.h, self.tiles, self.dummy, self.scale = CITY[city]
        self.clut = [struct.unpack_from("<H", data, 512 + 2 * k)[0] for k in range(16)]
        across = self.w // 32
        self.px = bytearray([self.dummy & 15]) * (self.w * self.h)
        for t in range(self.tiles):
            off = struct.unpack_from("<H", data, 2 * t)[0]
            if data[off: off + 3] != b"RNC":
                continue
            tile = rnc2(data[off + 18:], 512)
            tx, ty = (t % across) * 32, (t // across) * 32
            for k, b in enumerate(tile):
                y, x = divmod(2 * k, 32)
                if ty + y < self.h:
                    self.px[(ty + y) * self.w + tx + x] = b & 15
                    self.px[(ty + y) * self.w + tx + x + 1] = b >> 4

    def rgb(self, i):
        c = self.clut[i]
        return ((c & 31) << 3, ((c >> 5) & 31) << 3, ((c >> 10) & 31) << 3)

    def at(self, x: int, z: int) -> int:
        px, py = self.xo + WINDOW + x // self.scale, self.yo + WINDOW - z // self.scale
        if 0 <= px < self.w and 0 <= py < self.h:
            return self.px[py * self.w + px]
        return self.dummy & 15


# C890 (#360, user 16.12., snap 'd2 cities 80' 20261216-172335 Rio Flamengo: the minimap dot sits beside the road line):
# Driver 2's REG pictures are drawn off the real roads by up to 0.75 cell (under overmap.c WorldToMultiplayerMap only
# 67 % of Flamengo's / 52 % of Plaza's / 62 % of Lakes' road points fall on a road cell; Driver 2 itself draws its dot
# truncated, one cell or more off there). Per arena (city, MissionHeader region) the registration that puts the road
# straights (lump 40, every 512) closest to the road-cell centres, in cells (dc, dr), 1/8 steps (devtest/infra373/c890/
# fit2.py; Cabrini Green / Lakes / Ghost Town from the engine-frame fit fit3.py = the painted minimap pixels). The tracks
# (Mountain Track, Circuit: no road records) r2: the red line cells centred on Driver 2's own track surface (d2surface top
# level: concrete / sand; fit6.py, cell centres on the surface 39 -> 70 % / 56 -> 86 %). Used only with CHI_C890=1 on top
# of CHI_C856=1.
C890_SHIFT = {("RIO", 203): (-0.25, -0.25), ("RIO", 135): (-0.125, -0.625),
              ("CHICAGO", 198): (-0.125, -0.125), ("CHICAGO", 104): (0.125, 0.1875),
              ("HAVANA", 55): (0.25, -0.75), ("HAVANA", 108): (-0.25, -0.25),
              ("VEGAS", 882): (0.125, -0.25), ("VEGAS", 845): (0.75, -0.1875),
              ("VEGAS", 977): (0.25, -0.25),   # Ghost Town (942) r2: out (its driven route got worse in game)
              ("RIO", 156): (0.75, 0.125), ("RIO", 58): (0.375, -0.75)}


def mp_regs(ov: "Overlay", d2_path: str) -> "Overlay":
    """#349 MAPS (CHI_349_MP=1 only, minimap / pause map): Driver 2's multiplayer map = one 64 x 64 4-bit picture per arena
    (MAPS/REG<region>.<city>, REDRIVER2 overmap.c InitMultiplayerMap; same CLUT as the level's overlay), 1 pixel per cell:
    WorldToMultiplayerMap col = (x - x0(R)) / 2048, row = 32 - (z - z0(R)) / 2048 (R = MissionHeader.region; the picture covers
    regions R, R + 1, R - ra, R - ra + 1). Every arena of the level is painted at its place into ov's frame (same offsets /
    scale, so the minimap / pause map keep the story city's calibrated frame); everything else = ov's empty colour."""
    import inputs
    from cityprofile import P, MP_349
    from mapinfo import MapHeader, MAP
    h = MapHeader.parse(Lev.parse(open(d2_path, "rb").read()).loadtime.get(MAP).data)
    ra, gid = h.regions_across, {"CHICAGO": 0, "HAVANA": 1, "VEGAS": 2, "RIO": 3}[P.name]
    m = MP_349[P.name]
    regs, rids = [], []
    for reg, _name, _xz, _rot in tuple(m["arenas"]) + tuple(m.get("tracks", ())):
        raw = inputs.read("d2_REG%d.%d" % (reg, gid))
        x0 = ((reg % ra) * 32 - h.cells_across // 2) * 2048
        z0 = ((reg // ra) * 32 - h.cells_down // 2) * 2048
        regs.append((x0, z0, raw)); rids.append(reg)
    px = bytearray([ov.dummy & 15]) * (ov.w * ov.h)
    # #360 C856 (CHI_C856=1, converter, default OFF): the engine draws the player through the C154 road-fitted frame
    # (minimap_cal.CAL: px = xo + DX0 + BX * x2 / s2, py = yo + DY0 - BZ * z2 / s2, fitted on the story overlay), not
    # REDRIVER2's nominal xo + 48 + x2 / s2 this paint used: the arenas sat 0.5-2.8 map px off (Vegas up to +2.6 / +2.8,
    # Havana +1.5 / +1.2, Rio -1.0 rows). With the switch each pixel takes the world position of the calibrated frame.
    cal = None
    if __import__("os").environ.get("CHI_C856") == "1":
        from minimap_cal import CAL
        cal = CAL.get(P.name)
    c890 = cal is not None and __import__("os").environ.get("CHI_C890") == "1"   # C890 (#360): see C890_SHIFT
    math = __import__("math")
    for py in range(ov.h):
        for qx in range(ov.w):
            x, z = (qx - ov.xo - WINDOW) * ov.scale + ov.scale // 2, (ov.yo + WINDOW - py) * ov.scale - ov.scale // 2
            if cal:
                x = int((qx + 0.5 - ov.xo - cal[0]) * ov.scale / cal[1])
                z = int((ov.yo + cal[2] - py - 0.5) * ov.scale / cal[3])
            for (x0, z0, raw), reg in zip(regs, rids):
                c, r = (x - x0) // 2048, 32 - (z - z0) // 2048
                if cal:                              # C856: overmap.c's C division (truncation toward zero)
                    c, r = int((x - x0) / 2048), 32 - int((z - z0) / 2048)
                if c890 and (P.name, reg) in C890_SHIFT:   # C890: the picture registered on the real roads
                    dc, dr = C890_SHIFT[(P.name, reg)]
                    c, r = math.floor((x - x0) / 2048 + dc), math.floor(32 - (z - z0) / 2048 + dr)
                if 0 <= c < 64 and 0 <= r < 64:
                    b = raw[r * 32 + c // 2]
                    px[py * ov.w + qx] = (b >> 4) if c & 1 else (b & 15)
                    break
    ov.px = px
    return ov
