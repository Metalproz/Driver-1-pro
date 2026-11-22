"""C251: which pack does a snapshot's player drive, and its wheel state.  python c251/snap.py DUMPDIR [PACKDIR]"""
import glob
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import table as T  # noqa: E402
import c210_scale as cs  # noqa: E402

dump = sys.argv[1]
packdir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(HERE), "work", "polish_carpacks_10")
ram = open(os.path.join(dump, "ram.bin"), "rb").read()
rd = lambda a, fmt: struct.unpack_from(fmt, ram, (a & 0x1FFFFF))
COS, CAR = 0x800A0E20, 0x8009B0A4
row0 = ram[COS & 0x1FFFFF:(COS & 0x1FFFFF) + 100]
print("city word 0x800978A0 =", rd(0x800978A0, "<I")[0], " choice 0x8009683C =", rd(0x8009683C, "<I")[0] & 3,
      " WDY 0x80093748 =", rd(0x80093748, "<i")[0], " WHEEL_RIM =", rd(0x80093394, "<i")[0])
print("COS row0 wheels:", T.wheel_rows(row0), "tail", struct.unpack_from("<2h", row0, 96))
for k in range(6):
    car = CAR + k * 0x18C
    pos = rd(car + 0x18, "<3i")
    sus = [ram[(car + 0x78 + 4 * i) & 0x1FFFFF] for i in range(4)]
    print("car %d: model byte (+2) %d, pos %s, m11 %d, susp %s" % (k, ram[(car + 2) & 0x1FFFFF], pos, rd(car + 0xC, "<h")[0], sus))
hits = []
for fn in sorted(glob.glob(os.path.join(packdir, "*.cpk"))) + ([T.demo_pack()] if T.demo_pack() else []):
    pk = open(fn, "rb").read()
    c = T.chunks(pk)
    game = struct.unpack_from("<i", c["INFO"], 0)[0]
    for var, cc in (("plain", c), ("twin", T.chunks(cs.scale_cpk(pk, cs.factor(game))))):
        if cc["COSR"][:0x60] == row0[:0x60]:
            hits.append((os.path.basename(fn), var, c["INFO"][20:68].split(b"\0")[0].decode("latin-1"),
                         struct.unpack_from("<h", cc["WHEL"], 0)[0]))
        elif cc["COSR"][0x40:0x60] == row0[0x40:0x60]:
            hits.append((os.path.basename(fn), var + " (wheels only)", "", struct.unpack_from("<h", cc["WHEL"], 0)[0]))
print("pack matches:", hits)
