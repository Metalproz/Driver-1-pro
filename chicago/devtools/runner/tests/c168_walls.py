"""C168 per-model car-vs-building box (Infrastructure #6 01.11.; exe c168 SBOX): Take a Ride CITY (default chicago), CAR=N,
drive DRIVE s; samples the scenery test's box words (0x800B70C4 + 0x44 half z / + 0x48 half x: the last car tested) and the
CBXT / SPBX tables. Driver 2 city: the AI boxes take CBXT / SPBX values (several distinct pairs, the special's long box);
Driver 1 city: only Driver 1's 169 / 138 x 520 (+ the player's)."""
import os, struct, time
from collections import Counter

CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "0"))
DRIVE = float(os.environ.get("DRIVE", "10"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    d2 = CITY in ("chicago", "havana", "vegas", "rio")
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR) if d2 else "take_a_ride/" + CITY)
    s.wait_world(what=CITY)
    cbxt = struct.unpack("<24h", s.ram(0x80093770, 48))
    spb = (s.word(0x800933AC), s.word(0x800933B0) & 0xFFFF)
    s.record("tables", detail="CBXT %s SPBX/Z %s PBS %d PBZ %d" % ([cbxt[4 * m: 4 * m + 3] for m in range(6)], spb,
                                                                   s.word(0x8009338C) & 0xFFFF, s.word(0x80093388)))
    seen = Counter()
    h = s.car(0)[3]
    t = time.time()

    def tick(_s):
        raw = s.ram(0x800B7108, 8)
        z, x = struct.unpack("<2i", raw)
        seen[(x, z)] += 1
        return False
    while time.time() - t < DRIVE:
        s.drive(1.0, h, on_tick=tick)
    s.record("boxes", detail=" ".join("%dx%d:%d" % (x, z, n) for (x, z), n in seen.most_common(12)))
    d1 = {(169, 520), (138, 520), (5, 800)}           # (5, 800): Driver 1 own second scenery path
    other = [k for k in seen if k not in d1]
    if d2:
        s.check("AI boxes from CBXT / SPBX seen", len(other) >= 1, str(other))
    else:
        s.check("Driver 1 boxes only (AI)", all(k in d1 or k[0] in (186,) for k in seen), str(dict(seen)))
