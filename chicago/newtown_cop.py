"""newtown_cop.py - C181 stage 3 (Infrastructure #9 02.11.): Newtown's police car for Driver 1's Survival on Newtown.

Newtown (CREDITS.LEV) has no police model (lump 28 entry 0 = a 25-vertex placeholder box); the user wants Driver 1 Miami's
police car (model 0 of d1_MIAMI.lev) there, only in Newtown Survival. Its textures (Miami pages 3 / 4) are repacked into one
256 x 128 4-bit block for Newtown's free tpage slot (VRAM x 896, y 256; scratch c181n/cop_plan.py, lev-analyst 02.11.):
the textures in DentCar zones at full size with their damage copy exactly +128 in u (Driver 1's AI damage rule), the rest
at full or half size; the underside -> Newtown's own UNDER (page 6, same rect as Miami's). The polygons get page byte 127
(an index Newtown never uses: the plugin sets tpage 0x80086F30[127] and the CLUT words 0x80087030[127 * 32 + k]) and
texture k = the CLUT of PLAN row k. Inputs: the Driver 1 disc (d1_MIAMI.lev, CREDITS.LEV, DTM.BIN) - output only into the
package / work dir (disc-derived, never in git).

Output 'NCP1' + chunks (polish_carpack.chunk): MCLN / MDMG / MLOW (int size + model), TEXL (64 x 128 VRAM words = 16384 B,
rows of 128 B), CLUT (k x 32 B), COSR (Miami's cop cosmetics row, 100 B), DMGR (u32 0 + its AI zone rows: 75 verts + 105
polys words, DTM row 1), INFO (u32 page 127, CLUT count, VRAM x, y, CLUT x, y).

Usage: python newtown_cop.py OUT.bin
"""
from __future__ import annotations

import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

PAGE = 127
VRAM_X, VRAM_Y, CLUT_X, CLUT_Y = 896, 256, 896, 384
#  name    Miami page det  src (x, y, w, h)        dst (x, y, w, h)     twin (u + 128 damage copy)
PLAN = [("COP2", 3, 14, (64, 123, 64, 59), (0, 0, 64, 59), 1),
        ("COP1", 4, 18, (0, 64, 64, 32), (0, 59, 64, 32), 1),
        ("COP6", 4, 20, (0, 96, 64, 32), (0, 91, 64, 32), 1),
        ("COP3", 4, 16, (64, 32, 64, 32), (64, 0, 64, 32), 1),
        ("COP7", 4, 21, (64, 96, 64, 32), (64, 32, 64, 32), 1),
        ("COP8", 4, 22, (4, 128, 60, 32), (68, 64, 60, 32), 1),
        ("COP9", 4, 30, (96, 0, 96, 32), (64, 96, 48, 16), 0),
        ("COP5", 4, 23, (65, 129, 61, 31), (64, 112, 31, 16), 0),
        ("POL1", 4, 6, (176, 181, 64, 16), (96, 112, 32, 8), 0),
        ("POLICE", 4, 1, (128, 176, 48, 15), (96, 120, 24, 8), 0),
        ("COPA", 4, 28, (56, 216, 64, 32), (192, 96, 64, 32), 0),
        ("COP4", 4, 29, (120, 217, 64, 7), (0, 123, 64, 5), 0)]


def scaled(page, src, dst):
    """rows of 4-bit indices: src rect of `page` resampled (nearest) to the dst size"""
    sx, sy, sw, sh = src
    _, _, dw, dh = dst
    return [bytes(page.get(sx + i * sw // dw, sy + j * sh // dh) for i in range(dw)) for j in range(dh)]


def build(out_path):
    import polish_carpack as pk, polish_cars as pc, polish_cosmetics as cos
    from levfile import Lev
    from texpages import read_pages, Page
    levs, dtl = pk.d1_sources()
    lev = Lev.parse(levs["miami"])
    ti, pages = read_pages(lev)
    nlev = Lev.parse(levs["newtown"])
    nti, _ = read_pages(nlev)
    names = lambda L: L.loadtime.get(5).data
    nm = lambda L, t, p, d: names(L)[t.details[p][d][1]: names(L).index(b"\0", t.details[p][d][1])].decode("latin-1")
    under_m = next(((p, d) for p, dl in enumerate(ti.details) for d, e in enumerate(dl) if nm(lev, ti, p, d) == "UNDER"), None)
    under_n = next(((p, d) for p, dl in enumerate(nti.details) for d, e in enumerate(dl) if nm(nlev, nti, p, d) == "UNDER"), None)
    rect = lambda t, pd: tuple(t.details[pd[0]][pd[1]][2:6])
    print("UNDER Miami %s %s, Newtown %s %s" % (under_m, rect(ti, under_m), under_n, rect(nti, under_n)))
    if rect(ti, under_m) != rect(nti, under_n):
        raise SystemExit("UNDER rects differ: Miami %s, Newtown %s" % (rect(ti, under_m), rect(nti, under_n)))
    # the block (one Page: rows 0..127 used)
    blk = Page([], bytearray(128 * 256))
    cluts = []
    remap = {}
    for k, (name, p, d, src, dst, twin) in enumerate(PLAN):
        if nm(lev, ti, p, d) != name:
            raise SystemExit("Miami page %d detail %d is %s, expected %s" % (p, d, nm(lev, ti, p, d), name))
        blk.blit(dst[0], dst[1], scaled(pages[p], src, dst))
        if twin:
            blk.blit(dst[0] + 128, dst[1], scaled(pages[p], (src[0] + 128, src[1], src[2], src[3]), dst))
        cluts.append(bytes(pages[p].cluts[d]))
        remap[(p, d)] = (PAGE, k, dst[0], dst[1], src[0], src[1], src[2], src[3], dst[2], dst[3])
    remap[under_m] = (under_n[0], under_n[1]) + rect(ti, under_m)[:2] + rect(ti, under_m)[:2] + rect(ti, under_m)[2:] + rect(ti, under_m)[2:]
    cm = lev.loadtime.get(28).data
    e = pc._entries(cm)[0]
    blobs = [pc._model_bytes(cm, e[k]) if e[k] != -1 else None for k in range(3)]
    refs = set()
    for b in blobs:
        if b:
            refs |= pk.texrefs(b)
    for r in sorted(refs):                       # page-only polygons (type 17 low ones) / anything not planned: CLUT 0
        if r not in remap:
            print("texture %s (%s) not planned -> page %d texture 0" % (r, nm(lev, ti, *r) if r[0] < len(ti.details) and r[1] < len(ti.details[r[0]]) else "?", PAGE))
            remap[r] = (PAGE, 0, 0, 0, 0, 0, 256, 256, 256, 256)
    models = [pk.remap_polys(b, remap) if b else b"" for b in blobs]
    rows = cos.exe_rows(pk.D1_LEVELS[0][4])
    cosr = rows[5 + 0]
    dmgr = struct.pack("<I", 0) + pk.d1_rows_dtl(dtl["miami"], False, 1)
    info = struct.pack("<6I", PAGE, len(cluts), VRAM_X, VRAM_Y, CLUT_X, CLUT_Y)
    texl = bytes(blk.texels[:128 * 128])
    out = [pk.chunk("INFO", info)]
    for tag, m in zip(("MCLN", "MDMG", "MLOW"), models):
        if m:
            out.append(pk.chunk(tag, struct.pack("<i", len(m)) + m))
    out += [pk.chunk("TEXL", texl), pk.chunk("CLUT", b"".join(cluts)), pk.chunk("COSR", cosr), pk.chunk("DMGR", dmgr)]
    data = b"NCP1" + struct.pack("<II", 1, len(out)) + b"".join(out)
    open(out_path, "wb").write(data)
    print("Newtown cop -> %s (%d B): %d textures, models %s, COSR %d B, DMGR %d B" % (
        out_path, len(data), len(cluts), [len(m) for m in models], len(cosr), len(dmgr)))
    if os.environ.get("NCP_SHEET"):              # preview of the block with each texture's own CLUT (no damage copies)
        from PIL import Image
        img = Image.new("RGB", (256, 128))
        owner = {}
        for k, (name, p, d, src, dst, twin) in enumerate(PLAN):
            for x0 in ((dst[0], dst[0] + 128) if twin else (dst[0],)):
                for j in range(dst[3]):
                    for i in range(dst[2]):
                        owner[(x0 + i, dst[1] + j)] = k
        for (x, y), k in owner.items():
            c = struct.unpack_from("<H", cluts[k], 2 * blk.get(x, y))[0]
            img.putpixel((x, y), ((c & 31) << 3, ((c >> 5) & 31) << 3, ((c >> 10) & 31) << 3))
        img.resize((512, 256)).save(os.environ["NCP_SHEET"])


if __name__ == "__main__":
    build(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "work", "nt_cop_1.bin"))
