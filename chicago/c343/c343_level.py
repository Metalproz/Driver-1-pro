"""C343 (Infrastructure #110, 11.11.; user probe 48 155354 / 155503): the Pro Miami decks level v4 -> v5.
python c343_level.py [IN.lev] [OUT.lev]   (default work/var_infra100_miami_decks_v4.lev -> work/var_infra110_miami_decks_v5.lev)
1. LOWDETAILTABLE (lump 21 = two u16 tables of model-count entries: high-detail id, low-detail id; OpenDriver2Tools
   LoadLowDetailTableLump). C311's v4 raised the model count 653 -> 661 without growing it, so Driver 1 read the second
   table 8 entries late (models 23 / 56 / 57 / 58 / 192 got other models' low-detail ids, 31 / 64 / 65 / 66 / 200 lost theirs)
   and the last ids past the lump (= the rainbow polygons / stray building pieces). Fix: both tables get 661 entries:
   653..657 (v3's renamed deck copies) 0xFFFF, 658 / 659 / 660 = the entries of 66 / 550 / 322 (same look as the originals).
2. MODELNAMES: 8 empty names more, so all 661 names lie inside the lump (Driver 1's by-name lookup walks model-count names).
3. Ramp model 78 (6 placements = the ramps from the street up to the overpass decks; Pro level only): parapet boxes along both
   road edges (inner faces at model z +-1500 = the parapets' inner faces, 200 thick, the whole length, car y -300..2400), so
   a car on the ramp cannot leave it sideways and the solid embankment stops street cars (classic Driver 1 drives through it).
The ground answer for the ramp (sloped) is the deck table (c343_ramps.py, exe c277 v3)."""
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI)
from levfile import Lev, SECTOR, align
from mapinfo import MODELS, MODELNAMES

LOWDETAIL = 21
RAMP = 78
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(CHI, "work", "var_infra100_miami_decks_v4.lev")
dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(CHI, "work", "var_infra110_miami_decks_v5.lev")
COPIES = {658: 66, 659: 550, 660: 322}
BOX_T, BOX_Y0, BOX_Y1 = 200, -300, 2400          # thickness; car y (up) span of the ramp parapet boxes
RAMP_X0, RAMP_X1, ROAD_W = -7536, 7500, 1500

raw = open(src, "rb").read()
lev = Lev.parse(raw)
mraw = lev.inmem.get(MODELS).data
cnt = struct.unpack_from("<i", mraw, 0)[0]

# 1. LOWDETAILTABLE
ll = lev.inmem.get(LOWDETAIL)
n0 = len(ll.data) // 4
t1 = list(struct.unpack_from("<%dH" % n0, ll.data, 0)); t2 = list(struct.unpack_from("<%dH" % n0, ll.data, 2 * n0))
assert n0 <= cnt, (n0, cnt)
for i in range(n0, cnt):
    s = COPIES.get(i)
    t1.append(t1[s] if s is not None else 0xFFFF); t2.append(t2[s] if s is not None else 0xFFFF)
ll.data = struct.pack("<%dH" % (2 * cnt), *(t1 + t2))
print("LOWDETAILTABLE %d -> %d entries per table; 658..660 = %s" % (n0, cnt, [(t1[i], t2[i]) for i in (658, 659, 660)]))

# 2. MODELNAMES
nl = lev.loadtime.get(MODELNAMES)
have = nl.data.count(b"\0")
if have < cnt:
    nl.data = nl.data + b"\0" * (cnt - have)
print("MODELNAMES %d -> %d names" % (have, nl.data.count(b"\0")))

# 3. ramp model 78: parapet boxes
p, parts = 4, []
for i in range(cnt):
    size = struct.unpack_from("<i", mraw, p)[0]
    parts.append([size, bytearray(mraw[p + 4: p + 4 + max(size, 0)])]); p += 4 + max(size, 0)
tail = mraw[p:]
size, d = parts[RAMP]
inst, = struct.unpack_from("<h", d, 4)
cb, = struct.unpack_from("<i", d, 0x20)
assert inst in (-1, RAMP) and cb == 0, (inst, cb)
print("model 78: %d B, shape %#x, flags2 %#x" % (size, struct.unpack_from("<H", d, 0)[0], struct.unpack_from("<H", d, 2)[0]))
d += b"\0" * (align(len(d), 4) - len(d))
cb = len(d)
ys = BOX_Y1 - BOX_Y0
by = -(BOX_Y0 + BOX_Y1) // 2
xs = RAMP_X1 - RAMP_X0
bx = (RAMP_X0 + RAMP_X1) // 2
boxes = [(0, bx, by, -(ROAD_W + BOX_T // 2), 0, 0, 0, xs, ys, BOX_T),
         (0, bx, by, ROAD_W + BOX_T // 2, 0, 32, 0, xs, ys, BOX_T)]
d += struct.pack("<i", len(boxes)) + b"".join(struct.pack("<10h", *b) for b in boxes)
struct.pack_into("<i", d, 0x20, cb)
parts[RAMP] = [len(d), d]
print("model 78: collision block at +%d, boxes %s" % (cb, boxes))
lev.inmem.get(MODELS).data = struct.pack("<i", cnt) + b"".join(struct.pack("<i", s) + bytes(b) for s, b in parts) + tail

# assemble (sections keep their capacities; LOADTIME / tpages / spooled offsets unchanged)
lt = lev.loadtime.build(keep_declared=False)
im = lev.inmem.build(keep_declared=False)
lt_off, lt_sz, tp_off, tp_sz, im_off, im_sz, sp_off, sp_sz = struct.unpack_from("<8I", raw, 8)
assert len(lt) <= lt_sz and len(im) <= im_sz, (len(lt), lt_sz, len(im), im_sz)
out = bytearray(raw)
out[lt_off: lt_off + lt_sz] = lt + bytes(lt_sz - len(lt))
out[im_off: im_off + im_sz] = im + bytes(im_sz - len(im))
open(dst, "wb").write(bytes(out))
print("wrote %s (%d B = input size); LOADTIME body %d / %d, INMEMORY body %d / %d" % (dst, len(out), len(lt), lt_sz, len(im), im_sz))
