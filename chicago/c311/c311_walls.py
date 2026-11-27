"""C311 prototype: low-wall copies of KERB3 66 / IROADB 550 / BARRIER 322 as new resident ids, deck-site objects retargeted.
python c311_proto.py IN.lev OUT.lev  (default: v3 -> devtest/infra100/c311/var_c311_proto.lev)"""
import sys, io, contextlib, struct, os
HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE).replace("\\", "/")   # C671 (#233): chicago/ next to this folder (was this PC's absolute path, same folder)
src = sys.argv[1] if len(sys.argv) > 1 else CHI + "/work/var_infra88_miami_decks_v3.lev"
dst = sys.argv[2] if len(sys.argv) > 2 else CHI + "/work/var_infra100_miami_decks_v4.lev"
sys.path.insert(0, HERE); sys.argv = [sys.argv[0], src]
# C671 (#233): scan_boxes (imported by instances, which clears argv) reads src and the deck table next to it
os.environ["C311_LEV"] = src
if os.path.exists(os.path.join(os.path.dirname(os.path.abspath(src)), "c277_decks_v1.bin")):
    os.environ["C311_BIN"] = os.path.join(os.path.dirname(os.path.abspath(src)), "c277_decks_v1.bin")
with contextlib.redirect_stdout(io.StringIO()):
    import instances as I
S = I.S
sys.path.insert(0, CHI)
from levfile import Lev, SECTOR, align
from mapinfo import MODELS, MODELNAMES
NEW = {66: 658, 550: 659, 322: 660}             # ids >= v3's dummies 653..657
TOP = 1100                                       # new box top, car y up (deck car >= ~1626; street <= ~200)
raw = open(src, "rb").read()
lev = Lev.parse(raw)
mraw = lev.inmem.get(MODELS).data
cnt = struct.unpack_from("<i", mraw, 0)[0]
p, parts, bodies = 4, [], {}
for i in range(cnt):
    size = struct.unpack_from("<i", mraw, p)[0]
    bodies[i] = mraw[p + 4: p + 4 + max(size, 0)]; parts.append(mraw[p: p + 4 + max(size, 0)]); p += 4 + max(size, 0)
tail = mraw[p:]
def lowered(mid):
    d = bytearray(bodies[mid])
    cb = struct.unpack_from("<i", d, 0x20)[0]
    inst = struct.unpack_from("<h", d, 4)[0]
    if inst >= 0 and inst != mid:                  # instance: point it at the new source
        struct.pack_into("<h", d, 4, NEW[inst]); return bytes(d), None
    n = struct.unpack_from("<i", d, cb)[0]
    out = []
    for j in range(n):
        o = cb + 4 + 20 * j
        b = list(struct.unpack_from("<10h", d, o))
        lo = -b[2] - b[8] // 2                     # car-y bottom, kept exactly
        ys = TOP - lo; ys += ys & 1
        b[8], b[2] = ys, -(lo + ys // 2)
        struct.pack_into("<10h", d, o, *b); out.append((lo, -b[2] + b[8] // 2, b))
    return bytes(d), out
extra = {}
for old, new in NEW.items():
    extra[new], info = lowered(old)
    print("model %d -> %d (%d B): %s" % (old, new, len(extra[new]), info))
ncnt = max(NEW.values()) + 1
for i in range(cnt, ncnt):
    parts.append(struct.pack("<i", len(extra[i])) + extra[i] if i in extra else struct.pack("<i", 0))
lev.inmem.get(MODELS).data = struct.pack("<i", ncnt) + b"".join(parts) + tail
# MODELNAMES: Driver 1 by-name lookup (FUN_800396A8) walks model-count names; v3 ends with ~30 NULs (= empty names)
# so the 8 new ids stay inside the lump: checked, not changed
nl = lev.loadtime.get(MODELNAMES)
nnames = nl.data.rstrip(b"\0").count(b"\0") + 1
print("MODELNAMES: %d names, %d bytes, model count %d" % (nnames, len(nl.data), ncnt))
# retarget the selected object records (spooled region data, u16 type at +14)
want = {(o.x, o.y, o.z, o.yang, o.model) for _s, key, o, bi, d in I.sel}
sp = bytearray(lev.spooled); n = 0
for reg in S.regions:
    off = S.sp.spools[S.sp.region_offsets[reg.index]]
    base = off[0] * 2048 + (off[9] + off[10] + off[5] + off[4]) * 2048
    for i, (x, y, z, pad, yang, typ) in enumerate(reg.objects):
        if (x, y, z, yang, typ) in want:
            assert struct.unpack_from("<iiiBBH", sp, base + 16 * i) == (x, y, z, pad, yang, typ)
            struct.pack_into("<H", sp, base + 16 * i + 14, NEW[typ]); n += 1
lev.spooled = bytes(sp)
print("retargeted records:", n)
body = lev.inmem.build(keep_declared=False)
cap = max(lev.sizes["inmem"], align(len(body), SECTOR))
im = body + bytes(cap - len(body))
head = bytearray(raw[:SECTOR])
lt_off, lt_sz, tp_off, tp_sz, im_off, im_sz, sp_off, sp_sz = struct.unpack_from("<8I", raw, 8)
struct.pack_into("<8I", head, 8, lt_off, lt_sz, tp_off, tp_sz, im_off, cap, im_off + cap, len(lev.spooled))
out = bytes(head) + lev.sizes["loadtime_raw"] + lev.tpages + im + lev.spooled
open(dst, "wb").write(out)
print("wrote", dst, len(out), "input", len(raw), "INMEMORY", im_sz, "->", cap, "(body %d)" % len(body))
