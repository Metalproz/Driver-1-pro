"""C176 / C177 picked car's own horn + damage rule in a Driver 1 city (Infrastructure #8 01.11.): Take a Ride CITY (miami /
frisco / la / ny / newtown) with car list row CAR. Driver 2 pack: its horn in bank 0 slot 27, R1 (held) -> channel 4 plays
slot 27 (Driver 1's R1 call: entry 8 with the player's position pointer), Driver 2's damage rule words (RULEB 0, LTAB = the
block, PDMG 1). Driver 1 pack: R1 = Driver 1's horn s8, Driver 1 rule words (LTAB 0). Demo Buick (flags 0x40): its own
engine (slot 29) on voice 0. Then a few seconds of driving into things (screenshot of the dents)."""
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c166_pack_sweep import chunks

CITY = os.environ.get("CITY", "miami")
CAR = int(os.environ.get("CAR", "45"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
SFX_TAB, CH0 = 0x800BCA74, 0x800BD498
D2 = CITY in ("chicago", "havana", "vegas", "rio")           # Driver 2 city: RULEB 1 (AI rows too), engines by sfx_v2


def ent(s, k):
    return [s.word(SFX_TAB + 16 * k + 4 * i) for i in range(4)]


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    f = b[8 + 84 * (CAR - 1): 40 + 84 * (CAR - 1)].split(b"\0")[0].decode()
    pk = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())
    game, _, _, flags = struct.unpack_from("<4i", pk["INFO"], 0)
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    e8, e27, e29 = ent(s, 8), ent(s, 27), ent(s, 29)
    words = [s.word(a) for a in (0x80093380, 0x80093398, 0x8009339C)]
    s.record("tables", detail="%s game %d flags %X: s8 %s, s27 %s, s29 %s, PDMG/RULEB/LTAB %s, voice0 %05X"
             % (f, game, flags, ["%X" % x for x in e8], ["%X" % x for x in e27], ["%X" % x for x in e29],
                ["%X" % x for x in words], s.word(CH0 + 0x1C)))
    seen = []
    s.hold("r1")
    for _ in range(12):
        time.sleep(0.1)
        seen.append((s.word(CH0 + 0x84 * 4 + 0x1C), s.word(CH0 + 0x84 * 4 + 0x5C) | 0x80000000))
    s.release()
    s.record("horn", detail="channel 4 (attr, pos) while R1: %s" % sorted(set("%05X/%08X" % x for x in seen)))
    own_horn = game == 2 and not (flags & 1)
    if own_horn:
        s.check("pack horn in slot 27", e27[0] and e27[3] == 8000 and e27[0] != e8[0], str(e27))
        s.check("R1 plays the pack horn", any(a == e27[0] for a, p in seen), "")
    else:
        s.check("R1 plays Driver 1's horn (cop: the siren, no horn)", any(a == e8[0] for a, p in seen) if not flags & 1
                else not any(a == e8[0] for a, p in seen), "")
    if game == 2:
        s.check("Driver 2 damage rule words", words[0] == 1 and words[1] == (1 if D2 else 0) and words[2] >= 0x9F000000, str(words))
    else:
        s.check("no Driver 2 rule table", words[1] == 0 and words[2] == 0, str(words))
    if (game == 2 or flags & 0x40) and not D2:
        s.check("own engine on voice 0 (slot 29)", e29[0] and s.word(CH0 + 0x1C) == e29[0], "%05X vs %05X" % (s.word(CH0 + 0x1C), e29[0]))
    import math
    for k in range(3):                                      # side + rear hits into the buildings (dents in view)
        x, y, z, h, _ = s.car(0)
        s.pose(int(x), int(z), h + (math.pi / 2 if k < 2 else math.pi), settle=0.5)
        if k < 2:
            s.drive(3.0)
        else:
            s.hold("square"); time.sleep(2.5); s.release()
    s.record("damage", detail="player damage %d" % s.car(0)[4])
    s.screenshot("dents")
