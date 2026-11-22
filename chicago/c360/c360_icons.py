"""C360 (Infrastructure #116): Driver 1's 20 Film Director icons for the Driver 2 cities (assets/c360_icons.bin).

Driver 1 keeps the icons on every city's first car-pair page (u128..255, v0..119, 32x24 each, one CLUT per icon) and finds
them by name (InitDebrisNames 0x80041E2C: ADDCAM .. RESTREP, AUTO, OK). A converted Driver 2 level has no such names, so
every icon resolved to one fallback texture (user probe 48 snapshot 162613: grey stripes). Source = Los Angeles' own page
(the level the Driver 2 slot replaces; the player's Driver 1 disc via inputs.py, built at package time, never shipped).

File: "C3I1", u16 n, u16 nclut, n x 16 B {name[8], u8 u, v, w, h, u8 clut index, u8 pad[3]}, then a 32 x 128 VRAM image (u16 per
pixel, row-major): the 4-bit texels of u128..255 x v0..127 of the page, the icons' distinct CLUTs written as 16-pixel runs into
the unused rows v120.. (2 per row: x 0 / 16 of the image). The plugin copies the image into the running D2 level's first pair
page at the same u / v (CHI_SPECIAL_FLIP keeps that rectangle empty) and writes the TEXTURE_DETAILS words.
"""
from __future__ import annotations

import struct
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

NAMES = ("ADDCAM FRAMEADV AUTO CHASEC CHOOSECA CLOCK DELCAM EDITCAM FIXEDCA INCAR LENSCHA LOOKCAR MOVECMP MOVECAM OK "
         "PAUSE PLAYCAM PLAYPAU SAVE2CA RESTREP").split()


def build(lev_bytes: bytes) -> bytes:
    import texpages
    from levfile import Lev
    from textures import TexInfo
    lev = Lev.parse(lev_bytes)
    ti, pages = texpages.read_pages(lev)
    names = lev.loadtime.get(5).data

    def nm(o):
        return names[o:names.index(b"\0", o)].decode("latin1")
    page = det = None
    for pg, _ in ti.special:                          # the first special page that carries the icons
        d = {nm(x[1]): (k, x) for k, x in enumerate(ti.details[pg])}
        if all(n in d for n in NAMES):
            page, det = pg, d
            break
    if page is None:
        raise ValueError("no special page with the director icons")
    p = pages[page]
    img = [[0] * 32 for _ in range(128)]
    for y in range(128):
        for wx in range(32):
            v = 0
            for k in range(4):
                v |= p.get(128 + 4 * wx + k, y) << (4 * k)
            img[y][wx] = v
    cl, idx, rec = [], {}, []
    for n in NAMES:
        k, (_, _, u, v, w, h) = det[n]
        if u < 128 or v + h > 120:
            raise ValueError("icon %s outside u128.. v..119" % n)
        c = p.cluts[k]
        if c not in idx:
            idx[c] = len(cl); cl.append(c)
        rec.append(struct.pack("<8s4BB3x", n.encode(), u, v, w, h, idx[c]))
    if len(cl) > 16:
        raise ValueError("%d distinct CLUTs (room for 16)" % len(cl))
    for i, c in enumerate(cl):                        # CLUT i -> image row 120 + i // 2, x (i % 2) * 16
        for e in range(16):
            img[120 + i // 2][(i % 2) * 16 + e] = struct.unpack_from("<H", c, 2 * e)[0]
    out = struct.pack("<4sHH", b"C3I1", len(rec), len(cl)) + b"".join(rec)
    out += b"".join(struct.pack("<32H", *row) for row in img)
    return out


if __name__ == "__main__":
    import inputs
    b = build(open(inputs.path("d1_LA.lev"), "rb").read())
    print(len(b), "bytes")
    if len(sys.argv) > 1:
        open(sys.argv[1], "wb").write(b)
