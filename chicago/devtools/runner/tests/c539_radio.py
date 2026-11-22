"""C539 / C540 (#185, user probe 55): a Driver 2 gang mission (D2 residentModels[3] != 0; default MISSION 9 'Leaving Chicago')
from the real menu (c383_c388's start), the player drives with a held felony FEL (4000) for SECS (70): samples every 0.5 s
- roadblock cars = Driver 1 records in state 9 (C239's Driver 2 roadblocks; Driver 2 main.c makes none in such a mission),
- police radio = SPU voice 9 (Driver 1's speech channel, FUN_8004CF50) playing a bank-3 sample (table 0x800BD074: police
  radio, VOICES lump 1; Driver 2 gamesnd.c gDoCopSpeech = 0 in missions 7 / 9 / 11 / 20 / 26 / 31 / 33 / 40).
EXPECT=d2 checks both are absent (CHI_C539=1 + CHI_C540=1 in the run env); otherwise only recorded."""
import importlib.util, os, time
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "9")
_T = Path(__file__).resolve().parent
_sp = importlib.util.spec_from_file_location("c383_for_c539", _T / "c383_c388.py")
C = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(C)
UM = C.UM
SESSION = C.SESSION
SECS = float(_E.get("SECS", "70"))
FEL = int(_E.get("FEL", "4000"))
BANK3 = 0x800BCA74 + 3 * 0x200


def run(s):
    C.wait_control(s)
    tab = s.ram(BANK3, 32 * 16)
    b3 = {int.from_bytes(tab[16 * i:16 * i + 4], "little") for i in range(32)}
    b3 = {a for a in b3 if a}
    s.record("bank 3", detail="%d sample addresses, rates %s" % (len(b3), [int.from_bytes(tab[16 * i + 12:16 * i + 16], "little") for i in range(8)]))
    s.hold("cross")
    t0, rb_max, radio, shot = time.time(), 0, 0, 0
    last9 = s.word(0x800BD498 + 9 * 0x84 + 0x1C); starts = []
    while time.time() - t0 < SECS:
        if FEL > 0:
            UM.poke(s, C.FELONY, FEL)
        rr = C.recs(s, 60000)
        rb = [r for r in rr if r["st"] == 9]
        rb_max = max(rb_max, len(rb))
        ch9 = s.word(0x800BD498 + 9 * 0x84 + 0x1C)               # FUN_8004D968's last sample address on channel 9
        q = s.word(0x800BC9BC)                                    # speech queue count
        if ch9 != last9:
            starts.append(ch9); last9 = ch9
        v9 = C.voices(s, want=(9,)).get(9)
        a9 = None
        if v9:
            try:
                a9 = int(str(v9[2]), 16) if isinstance(v9[2], str) else int(v9[2])
            except ValueError:
                a9 = None
        hit = (a9 is not None and any(abs(a9 * (8 if a9 < 0x10000 else 1) - a) < 0x40 or abs(a9 - a) < 0x40 for a in b3))             or (bool(starts) and starts[-1] in b3 and ch9 == starts[-1] and q >= 0)
        radio += 1 if hit else 0
        if rb or hit:
            s.record("sample", detail="t %.1f roadblock cars %d voice9 %s radio %d" % (time.time() - t0, len(rb), v9, hit))
        if shot < 3 and time.time() - t0 > 15 + 15 * shot:                # fixed times (A/B frames), roadblock or not
            s.screenshot("t%02d_rb%d" % (15 + 15 * shot, len(rb))); shot += 1
        time.sleep(0.5)
    s.release()
    l539 = C.logl(s, "C539")
    l540 = C.logl(s, "C540 U2")
    radio_starts = [a for a in starts if a in b3]
    s.record("summary", detail="roadblock cars max %d, radio samples %d, channel-9 bank-3 starts %d (%s), C540 lines %d" % (
        rb_max, radio, len(radio_starts), ["%x" % a for a in radio_starts[:6]], len(l540)))
    if _E.get("EXPECT") == "d2":
        s.check("C539: no Driver 1 roadblock cars in a gang mission", rb_max == 0, "max %d" % rb_max)
        s.check("C540: no police radio started on channel 9", not radio_starts, "%d starts" % len(radio_starts))
        s.check("C540: bank 3 muted (log)", bool(l540))
    s.check("alive", s.alive())
