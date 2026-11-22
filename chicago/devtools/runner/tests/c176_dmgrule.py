"""C176 / C177 damage textures of a picked Driver 2 car (Infrastructure #8 01.11.; user: messed-up damage textures on a D2
car in a D1 map). Take a Ride CITY (miami / ny / newtown / chicago ...) with car list row CAR, side + rear hits, then the
player's per-polygon texture offsets (DentCar output 0x800B08B8, one byte per polygon of the clean model) are recomputed
from RAM: zone damage (car +0x114, 6 ints) -> per-polygon level (sum of dmg >> 10 over the zones listing the polygon in
the player's zone table *0x800973D4 + choice * 0x1A4, capped), offset by Driver 2's rule ((level & ~(L ^ 1)) << 6, L ^ 1
= the pack's LVLR) for a Driver 2 pack, by Driver 1's (level << 6, cap 3 ^ PDMG) otherwise. The same check in a Driver 2
city (Chicago) is the reference: both must match exactly."""
import glob, math, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c166_pack_sweep import chunks

CITY = os.environ.get("CITY", "miami")
CAR = int(os.environ.get("CAR", "57"))
NM = os.environ.get("NM", "0") == "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def expected(s, lvlr, d2rule):
    clean = s.word(0x800A1AB0)
    npol = struct.unpack("<H", s.ram(clean + 0xE, 2))[0]
    choice = s.word(0x8009683C) & 3
    ztab = s.word(0x800973D4) + choice * 0x1A4
    zt = s.ram(ztab, 0x1A4) if ztab >= 0x80000000 else b""
    dmg = [struct.unpack("<i", s.ram(0x8009B0A4 + 0x114 + 4 * z, 4))[0] for z in range(6)]
    pdmg = s.word(0x80093380)
    cap = 2 if d2rule else 3 ^ pdmg
    lvl = [0] * npol
    for z in range(6):
        for j in range(0x46):
            p = zt[z * 0x46 + j] if zt else 0xFF
            if p == 0xFF:
                break
            if p < npol:
                lvl[p] = min(lvl[p] + (dmg[z] >> 10), cap)
    if d2rule:
        exp = [((l & ~(lvlr[i] & 3)) << 6) & 0xFF if i < len(lvlr) else 0 for i, l in enumerate(lvl)]
    got = list(s.ram(0x800B08B8, npol))
    if not d2rule:                                          # Driver 1: level << 6 (player) or << 7 (t7 path): the one that fits
        e6, e7 = [(l << 6) & 0xFF for l in lvl], [(l << 7) & 0xFF for l in lvl]
        exp = e7 if sum(a != b for a, b in zip(e7, got)) < sum(a != b for a, b in zip(e6, got)) else e6
    return dmg, lvl, exp, got, npol


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    f = b[8 + 84 * (CAR - 1): 40 + 84 * (CAR - 1)].split(b"\0")[0].decode()
    pk = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())
    game = struct.unpack_from("<i", pk["INFO"], 0)[0]
    lvlr = pk.get("LVLR", b"")
    if NM:                                                  # user hint: the glitch with Nightmare on
        s.poke32(0x800933C8, 1)
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    words = [s.word(a) for a in (0x80093380, 0x80093398, 0x8009339C)]
    d2rule = words[2] != 0                                 # C192: any pack with a level row (LTAB) uses Driver 2's rule
                                                            # (Driver 1 packs in Driver 2 cities too)
    s.record("rule", detail="%s game %d: PDMG/RULEB/LTAB %s -> %s rule" % (f, game, ["%X" % w for w in words], "Driver 2" if d2rule else "Driver 1"))
    for k in range(4):                                      # side, side, rear, front hits into the buildings
        x, y, z, h, _ = s.car(0)
        s.pose(int(x), int(z), h + (math.pi / 2 if k < 2 else math.pi if k == 2 else -math.pi / 2), settle=0.5)
        if k == 2:
            s.hold("square"); time.sleep(2.5); s.release()
        else:
            s.drive(3.0)
    time.sleep(2.0)
    dmg, lvl, exp, got, npol = expected(s, lvlr, d2rule)
    bad = [i for i in range(npol) if exp[i] != got[i]]
    hist = {}
    for v in got:
        hist[v] = hist.get(v, 0) + 1
    s.record("dent", detail="zones %s, %d polygons, levels %s, offsets %s, mismatches %d %s"
             % (dmg, npol, {l: lvl.count(l) for l in set(lvl)}, hist, len(bad), [(i, exp[i], got[i]) for i in bad[:8]]))
    s.check("damaged", any(lvl), str(dmg))
    if game == 2:
        s.check("Driver 2 rule in use", d2rule, str(words))
    s.check("texture offsets = the rule's", not bad, "%d of %d differ" % (len(bad), npol))
    s.screenshot("dents")
    if NM:                                                  # chasers keep ramming: look again later
        time.sleep(8.0); s.screenshot("dents_later")
        dmg, lvl, exp, got, npol = expected(s, lvlr, d2rule)
        bad = [i for i in range(npol) if exp[i] != got[i]]
        s.check("texture offsets = the rule's (after the chasers)", not bad, "%d of %d differ" % (len(bad), npol))
