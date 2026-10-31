"""C157 dev aid: a CPK1 car pack (NOTES 'C157 car pack file format') from a converted Driver 2 city level's own player
choice K plus that city's package assets. Same-city use only (polygons that reference a permanent page keep the literal
page byte, INFO flag 0x100 'literal pages'); the real packs come from Polish's pack writer.

    python carpack_dev.py LEV ASSET_DIR CHOICE OUT.cpk [--night]

ASSET_DIR = the city's asset folder of a built package (cosmetics_day.bin, car_wheels.bin, car_boxes.bin, dmg_player.bin,
dmg_levels.bin, plrshadow_day.bin, car_cbx.bin)."""
import argparse, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from levfile import Lev
from textures import TexInfo

PS = {0: 8, 1: 12, 2: 16, 3: 24, 4: 20, 5: 20, 6: 28, 7: 32, 8: 8, 9: 12, 10: 16, 11: 16, 16: 12, 17: 12, 18: 12, 19: 16,
      20: 20, 21: 20, 22: 24, 23: 24}
PAGE_A, PAGE_B = 0xFA, 0xFB


def chunk(tag, data):
    data = bytes(data)
    return tag.encode("ascii") + struct.pack("<I", len(data)) + data + b"\0" * (-len(data) % 4)


def model_blob(l28, off):
    b = 0xA0 + off
    size = struct.unpack_from("<i", l28, b)[0]
    return bytearray(l28[b:b + 4 + size])


def remap_pages(blob, pa, pb):
    """page bytes of textured polygons: pair page A / B -> 0xFA / 0xFB; returns (count A, count B, literal pages)"""
    m = memoryview(blob)[4:]
    npol = struct.unpack_from("<H", m, 0xE)[0]
    p = struct.unpack_from("<i", m, 0x14)[0]
    na = nb = 0; lit = set()
    for _ in range(npol):
        t = m[p] & 0x1F
        if t in (20, 21, 22, 23):
            pg = m[p + 1]
            if pg == pa: m[p + 1] = PAGE_A; na += 1
            elif pg == pb: m[p + 1] = PAGE_B; nb += 1
            else: lit.add(pg)
        if t not in PS:
            raise ValueError("polygon type %d" % t)
        p += PS[t]
    return na, nb, sorted(lit)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("lev"); ap.add_argument("assets"); ap.add_argument("choice", type=int); ap.add_argument("out")
    ap.add_argument("--night", action="store_true")
    a = ap.parse_args()
    lev = Lev.parse(open(a.lev, "rb").read())
    ti = TexInfo.parse(lev.loadtime.get(34).data)
    blocks, p = {}, 0
    for page, size in ti.permanent + ti.special:
        blocks[page] = bytes(lev.tpages[p:p + size]); p += (size + 2047) // 2048 * 2048
    k = a.choice
    (pa, _), (pb, _) = ti.special[2 * k], ti.special[2 * k + 1]
    l28 = lev.loadtime.get(28).data
    offs = struct.unpack_from("<3i", l28, 4 + 12 * (5 + k))
    out = []
    info = bytearray(struct.pack("<4i", 2, 0, 5 + k, 0x100)) + struct.pack("<i", -1) + b"choice %d" % k + b"\0" * 40
    lits = set()
    for tag, off in zip(("MCLN", "MDMG", "MLOW"), offs):
        if off == -1:
            continue
        blob = model_blob(l28, off)
        if tag != "MDMG":
            na, nb, lit = remap_pages(blob, pa, pb); lits.update(lit)
            print("%s: %d B, page A %d / B %d polys, literal pages %s" % (tag, len(blob), na, nb, lit))
        out.append(chunk(tag, blob))
    out.append(chunk("PGA ", blocks[pa])); out.append(chunk("PGB ", blocks[pb]))
    t = "night" if a.night else "day"
    rd = lambda n: open(os.path.join(a.assets, n), "rb").read()
    cos = rd("cosmetics_%s.bin" % t); out.append(chunk("COSR", cos[100 * k:100 * k + 100]))
    whl = struct.unpack_from("<9h", rd("car_wheels.bin")); out.append(chunk("WHEL", struct.pack("<h", whl[k])))
    box = struct.unpack_from("<12i", rd("car_boxes.bin"))
    cz = 0
    cbx = rd("car_cbx.bin")
    n = struct.unpack_from("<I", cbx, 8)[0]
    for r in range(n):
        row = struct.unpack_from("<7h", cbx, 12 + 14 * r)
        if row[0] == 1 and row[1] == k:
            cz = row[6]
    bx, bz = box[3 * k], box[3 * k + 2]
    out.append(chunk("CBOX", struct.pack("<4h", bx, bz, cz, (bx * 169 + 93) // 186)))
    pps = rd("plrshadow_%s.bin" % t)
    hdr = struct.unpack_from("<2i", pps)
    out.append(chunk("SHDW", pps[8 + 48 * k: 8 + 48 * k + 48]))
    dp = struct.unpack("<720I", rd("dmg_player.bin")[:2880])
    out.append(chunk("DMGR", struct.pack("<I", 2) + struct.pack("<75I", *dp[75 * k:75 * k + 75]) +
                     struct.pack("<105I", *dp[300 + 105 * k:300 + 105 * k + 105])))
    lv = rd("dmg_levels.bin"); nai = 5 if len(lv) == 2304 else 3
    out.append(chunk("LVLR", lv[256 * (nai + k):256 * (nai + k) + 256]))
    sfx = rd("car_sfx.bin")                                   # CSX2: count, 20-B headers, 28-B map, 16-aligned data
    if sfx[:4] == b"CSX2":
        n = struct.unpack_from("<i", sfx, 4)[0]
        hdrs = [struct.unpack_from("<5i", sfx, 8 + 20 * i) for i in range(n)]
        mp = sfx[8 + 20 * n: 8 + 20 * n + 28]
        dp, smp = 8 + 20 * n + 28, []
        for bank, kind, size, loop, rate in hdrs:
            if bank == mp[8 + k] and kind <= 2:
                smp.append(struct.pack("<4I", kind, rate, loop, size) + sfx[dp:dp + size] + b"\0" * (-size % 4))
            dp += (size + 15) & ~15
        out.append(chunk("SNDB", struct.pack("<I", len(smp)) + b"".join(smp)))
        print("SNDB: bank %d, %d samples" % (mp[8 + k], len(smp)))
    out.insert(0, chunk("INFO", info))
    data = b"CPK1" + struct.pack("<II", 1, len(out)) + b"".join(out)
    open(a.out, "wb").write(data)
    print("wrote %s: %d B, pair pages %d / %d, chunks %d, PPS header %s" % (a.out, len(data), pa, pb, len(out), hdr))


if __name__ == "__main__":
    main()
