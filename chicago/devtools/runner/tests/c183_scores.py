"""C183 (Infrastructure #9 02.11.): the exe caves C167 / C168 / C170 left Driver 1's Survival / Trail Blazer score tables
(0x800868EC.. / 0x800869DC..) for 0x8007B638... Checks at the frontend: the moved MSNDC cave word is there, the score area
0x800868EC..0x80086BC0 is clean after boot (no code), and the plugin's card sanitizer clears a score entry that holds an old
cave word (as a Hi-Scores file saved by probes 14-19 would bring back) while a normal-looking entry stays bit-exact."""
import time

SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def run(s):
    time.sleep(3)
    s.check("C167 cave moved (0x8007B638 = addiu sp, -24)", s.word(0x8007B638) == 0x27BDFFE8, "%08X" % s.word(0x8007B638))
    nz = [hex(a) for a in range(0x800868EC, 0x80086BC0, 4) if s.word(a)]
    s.record("area", detail="nonzero words in the score area after boot: %d %s" % (len(nz), nz[:6]))
    s.check("score area clean after boot", not nz)
    # an old-cave entry (Survival Miami entry 1 = 0x800868F8..0x80086903: word 0x80086900 = old MSNDC 'addiu sp, -24')
    s.poke32(0x800868F8, 0x11223344); s.poke32(0x800868FC, 0x55667788); s.poke32(0x80086900, 0x27BDFFE8)
    # a normal entry (Survival SF entry 0 = 0x80086928..0x80086933) with arbitrary non-cave values
    s.poke32(0x80086928, 4321); s.poke32(0x8008692C, 0x4D4F4E41); s.poke32(0x80086930, 0x00000045)
    time.sleep(1.0)
    a = [s.word(0x800868F8 + 4 * k) for k in range(3)]
    b = [s.word(0x80086928 + 4 * k) for k in range(3)]
    s.record("sanitize", detail="cave entry %s, normal entry %s" % ([hex(x) for x in a], [hex(x) for x in b]))
    s.check("old-cave entry cleared", a == [0, 0, 0])
    s.check("normal entry untouched", b == [4321, 0x4D4F4E41, 0x45])
    for k in range(3):
        s.poke32(0x80086928 + 4 * k, 0)
    s.check("alive", s.alive())
