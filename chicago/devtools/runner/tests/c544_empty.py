"""C544 (#185): Driver 1's CheckLoadAreaData (0x80033F9C) reads spoolinfo_offsets[current_region] without Driver 2's
'== 0xffff -> return' guard (REDRIVER2 spool.c CheckLoadAreaData). In a region without data (offset 0xFFFF) it takes a record
from RegionSpoolInfo + 0xFFFF: area byte 0xFF & 0x3F = 63 -> AreaData[63] (NY has 5) -> one area spool of ~217 sectors into
model_spool_buffer runs over all 4 region slots -> the next draw's PVS decode (FUN_8003A270) runs away -> IRQ chain node
0x800CFFCC overwritten -> FAIL-FAST (user probe-55 013950-hoststall, NY region 39, Rio bus pack car 52).
Take a Ride CITY (ny) CAR=N (52), then the car is set down at X, Z (default the user's -88162, -453992 = NY region 39) by
writing the player's position words for HOLD s; then WATCH s with the area word, IRQ node and alive checked; PTS="x,z;x,z" = several spots in turn.
CHI_C544_POKE=1 (test aid): the runner writes C544's six exe words (exe_patches.c544_code) into RAM first (interpreted page)."""
import os, struct, sys, time

CITY = os.environ.get("CITY", "ny")
CAR = int(os.environ.get("CAR", "52"))
X = int(os.environ.get("X", "-88162"))
Z = int(os.environ.get("Z", "-453992"))
Y = int(os.environ.get("Y", "-400"))
HOLD = float(os.environ.get("HOLD", "2"))
WATCH = float(os.environ.get("WATCH", "20"))
SESSION = dict(s4=True)

POS, FPOS, LINV, ANGV = 0x8009B0BC, 0x8009B0C8, 0x8009B0E4, 0x8009B0F0
AREA, REGION, ALF = 0x800972C0, 0x8009732C, 0x800969E8


def sg(v):
    return v - (1 << 32) if v >> 31 else v


def put_pos(s, x, y, z):
    for i, v in enumerate((x, y, z)):
        s.poke32(FPOS + 4 * i, (v << 4) & 0xFFFFFFFF)
        s.poke32(POS + 4 * i, v & 0xFFFFFFFF)
        s.poke32(LINV + 4 * i, 0)
        s.poke32(ANGV + 4 * i, 0)


def run(s):
    if os.environ.get("CHI_C544_POKE") == "1":
        sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", ".."))
        import exe_patches
        for pc, _old, new, _n in exe_patches.c544_code_words():
            s.poke32(pc, new)
        s.record("C544 words poked", detail=str(len(exe_patches.c544_code_words())))
    wx = os.environ.get("WX")
    s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/wx=%s" % wx if wx else "", CAR))
    s.wait_world(what=CITY)
    if os.environ.get("CHI_C544_POKE") == "1":           # (the level load may have restored the exe words)
        import exe_patches
        for pc, _old, new, _n in exe_patches.c544_code_words():
            s.poke32(pc, new)
    node0 = struct.unpack("<3I", s.ram(0x800CFFCC, 12))
    s.record("start", detail="area %d region %d node %08X/%08X/%08X" % (sg(s.word(AREA)), sg(s.word(REGION)), *node0))
    pts = [tuple(int(v) for v in p.split(",")) for p in os.environ.get("PTS", "%d,%d" % (X, Z)).split(";") if p]
    seen = set()
    ok = True
    for px, pz in pts:
        if ok:
            ok = visit(s, px, pz, node0, seen)
    s.check("area word stays a real area (< 32)", all(a < 32 for a, _r in seen), str(sorted(seen)))
    s.check("IRQ node intact + alive", ok and s.alive())


def visit(s, px, pz, node0, seen):
    t0 = time.time()
    while time.time() - t0 < HOLD:
        put_pos(s, px, Y, pz)
        time.sleep(0.05)
    s.record("set down at %d,%d" % (px, pz))
    t0 = time.time()
    ok = True
    while time.time() - t0 < WATCH:
        try:
            a, r, f = sg(s.word(AREA)), sg(s.word(REGION)), s.word(ALF)
            node = struct.unpack("<3I", s.ram(0x800CFFCC, 12))
        except Exception as e:                           # the game died (FAIL-FAST) -> TCP gone
            s.record("read failed", ok=False, detail=str(e)[:200]); ok = False; break
        if (a, r) not in seen:
            seen.add((a, r)); s.record("area %d region %d flag %d" % (a, r, f), detail="node %08X/%08X/%08X" % node)
        if node != node0:
            s.record("IRQ node changed", ok=False, detail="%s" % (node,)); ok = False; break
        time.sleep(0.25)
    return ok
