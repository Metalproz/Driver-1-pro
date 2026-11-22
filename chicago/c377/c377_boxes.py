"""C377 (Infrastructure #110 12.11.): the Pro Miami decks' parapet boxes were 200 thick (c277_decks.py BOX_T): a car pushed at
speed penetrates more than half of that and Driver 1's push-out takes the shorter way = OUT through the wall (runner c377_parapet:
creeping, the box holds at lateral ~1470; at speed 17 / 22 deck sides let the car through and it dropped to the street). Driver 1's
own walls are 588 (KERB3) / 601 (BARRIER) thick. This grows every parapet box OUTWARD (inner face unchanged): deck models 72-75 / 79
(315 = instance of 79) to DECK_T (1000; the box only covers car y 1400..2400, the street below is untouched) and the ramp model 78
to RAMP_T (500 = the parapet's own width 1500..2000; its box reaches down to car y -300).
    python c377_boxes.py [IN.lev] [OUT.lev]   (default v5 -> work/var_infra110_miami_decks_v6.lev)
Pairs: two parapet boxes (ysize 1000 or 2700) on one axis (box yangs equal mod 32) are the two sides of a road piece; outward = from
the pair's midpoint to the box, along the box's local z (model = (c lx + s lz, -s lx + c lz), angle = box yang x 2 pi / 64)."""
import math, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI)
from levfile import Lev
from mapinfo import MODELS
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(CHI, "work", "var_infra110_miami_decks_v5.lev")
dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(CHI, "work", "var_infra110_miami_decks_v6.lev")
DECK_T, RAMP_T = int(os.environ.get("C377_DECK_T", "1000")), int(os.environ.get("C377_RAMP_T", "500"))
TARGET = {72: DECK_T, 73: DECK_T, 74: DECK_T, 75: DECK_T, 79: DECK_T, 78: RAMP_T}
raw = open(src, "rb").read()
lev = Lev.parse(raw)
mraw = bytearray(lev.inmem.get(MODELS).data)
cnt = struct.unpack_from("<i", mraw, 0)[0]
p, offs = 4, {}
for i in range(cnt):
    size = struct.unpack_from("<i", mraw, p)[0]
    offs[i] = p + 4; p += 4 + max(size, 0)
changed = 0
for mid, T in TARGET.items():
    base = offs[mid]
    cb = struct.unpack_from("<i", mraw, base + 0x20)[0]
    n = struct.unpack_from("<i", mraw, base + cb)[0]
    boxes = [list(struct.unpack_from("<10h", mraw, base + cb + 4 + 20 * j)) for j in range(n)]
    par = [j for j, b in enumerate(boxes) if b[0] == 0 and b[8] in (1000, 2700) and b[9] == 200]
    for j in par:
        b = boxes[j]
        mates = [k for k in par if k != j and (boxes[k][5] - b[5]) % 32 == 0]
        k = min(mates, key=lambda k: math.hypot(boxes[k][1] - b[1], boxes[k][3] - b[3]))
        m = boxes[k]
        a = (b[5] & 63) * 2 * math.pi / 64
        nz = (math.sin(a), math.cos(a))                          # box local z in model space
        mx, mz = (b[1] + m[1]) / 2, (b[3] + m[3]) / 2
        sgn = 1 if (b[1] - mx) * nz[0] + (b[3] - mz) * nz[1] > 0 else -1
        sh = (T - b[9]) / 2
        nb = list(b); nb[1] = round(b[1] + sgn * nz[0] * sh); nb[3] = round(b[3] + sgn * nz[1] * sh); nb[9] = T
        struct.pack_into("<10h", mraw, base + cb + 4 + 20 * j, *nb)
        changed += 1
        print("model %d box %d: %s -> %s" % (mid, j, b, nb))
lev.inmem.get(MODELS).data = bytes(mraw)
im = lev.inmem.build(keep_declared=False)
lt_off, lt_sz, tp_off, tp_sz, im_off, im_sz, sp_off, sp_sz = struct.unpack_from("<8I", raw, 8)
assert len(im) <= im_sz
out = bytearray(raw); out[im_off: im_off + im_sz] = im + bytes(im_sz - len(im))
open(dst, "wb").write(bytes(out))
print("%d parapet boxes thickened -> %s" % (changed, dst))
