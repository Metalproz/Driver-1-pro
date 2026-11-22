"""C181 stage 4 memcard (Infrastructure #9 02.11.): after a D2 Survival score (c181_scores4 flow), High Scores -> Save
Hi-Scores (slot 1, first block) writes H ('C181' + tables + sum) behind Driver 1's 0x5E4 bytes (data 0x5E4..0x718); the
card file on disk is checked; then H is wiped in RAM and Load Hi-Scores brings it back. SAVESEQ / LOADSEQ = presses on the
card screen (default 'cross wait3 left cross wait6'); STEPS=1: screenshots."""
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import c181_scores4 as S

SESSION = S.SESSION
H = 0x80093A00


def seq(s, txt, tag, st):
    for k, b in enumerate(txt.split()):
        if b.startswith("wait"):
            time.sleep(float(b[4:])); continue
        if b.startswith("t:"):                                # frame-counted tap (name grids)
            s.tap(b[2:], gap=0.6)
        elif b == "accept":                                  # the save-name grid's cursor (MCARD, on the stack: char code;
            for a in (0x801FFD0C, 0x801FFD14, 0x801FFD5C):    # 0x81 = Accept), found by the CARDPROBE RAM diff
                s.poke32(a, 0x81)
            time.sleep(0.3)
        elif b.startswith("z:"):                              # set + clear at once (the shortest press the debug port gives)
            s.tap(b[2:], frames=0, gap=0.6)
        else:
            s.press(b, gap=1.2)
        if st: s.screenshot("%s%02d_%s" % (tag, k, b.replace(":", "_")))


def card_tail(s):
    for c in sorted(glob.glob(str(s.copy_dir / "cards" / "card1.mcd"))):
        d = open(c, "rb").read()
        for i in range(1, 16):
            if struct.unpack_from("<I", d, 0x80 * i)[0] & 0xF0 != 0x50:
                continue
            blk = d[0x2000 * i: 0x2000 * (i + 1)]
            if b"SCORES" in blk[4:0x44].replace(b"\x00", b""):
                pass
            data = blk[0x200:]
            title = blk[4:0x44]
            return title, data[0x5E4:0x5E4 + 0x134]
    return None, None


def run(s):
    st = os.environ.get("STEPS") == "1"
    os.environ.setdefault("QUIT", "0")
    S.run(s)                                                  # a Chicago Survival score into H
    h0 = s.ram(H, 0x134)
    s.press("triangle", gap=1.5); s.press("triangle", gap=1.5)
    if st: s.screenshot("carousel")
    for _ in range(int(os.environ.get("HSRIGHT", "3"))):     # from Driving Games (4) to High Scores (7)
        s.press("right", gap=0.8)
    if st: s.screenshot("carousel_hs")
    s.press("cross", gap=1.5); s.press("down", gap=0.8); s.press("down", gap=0.8); s.press("cross", gap=2.0)
    if st: s.screenshot("save_screen")
    if os.environ.get("LOADONLY") == "1":                     # the copy's card already holds a tail-less (old) SCORES file
        s.press("triangle", gap=1.5)
        s.press("up", gap=0.8); s.press("cross", gap=2.0)
        seq(s, os.environ.get("LOADSEQ", "cross wait3 left cross wait8"), "load", st)
        h1 = s.ram(H, 0x134)
        s.record("load", detail="H %s .. chicago %s" % (h1[:8].hex(), h1[4 + 0x3C: 4 + 0x48].hex()))
        s.check("old save: new tables empty, magic set", h1[:4] == b"C181" and h1[4:0x130] == bytes(0x12C), h1[:8].hex())
        s.check("alive", s.alive())
        return
    if os.environ.get("CARDPROBE") == "1":                    # find the save-name grid's cursor (RAM diff per tap)
        s.press("cross", gap=2.0)
        regs = [(0x800E6600, 0xC488), (0x80096000, 0xA000), (0x801F0000, 0x10000), (0x800F2A88, 0x20000)]
        snap = lambda: {b: s.ram(b, n) for b, n in regs}
        prev = snap()
        for tap in ("right", "right", "down"):
            s.tap(tap, frames=0, gap=0.8); cur = snap(); ch = []
            for b, n in regs:
                for o in range(0, n, 4):
                    x, y = struct.unpack_from("<i", prev[b], o)[0], struct.unpack_from("<i", cur[b], o)[0]
                    if x != y and abs(y - x) < 200: ch.append("%08X:%d->%d" % (b + o, x, y))
            s.record("probe_" + tap, detail=" ".join(ch[:40])); prev = cur
        return
    seq(s, os.environ.get("SAVESEQ", "cross wait3 z:cross accept cross wait4 cross wait8"), "save", st)
    title, tail = card_tail(s)
    s.record("card", detail="title %r tail magic %r" % (title[:24] if title else None, tail[:4] if tail else None))
    ok_sum = tail is not None and struct.unpack_from("<I", tail, 0x130)[0] == sum(tail[4:0x130])
    s.check("card tail = H (magic + tables) with a valid sum", tail is not None and tail[:0x130] == h0[:0x130] and ok_sum,
            "%d B" % (len(tail) if tail else 0))
    old = os.environ.get("OLDCARD") == "1"
    if old:                                                   # an old save: no tail magic (the card file on disk edited)
        c = str(s.copy_dir / "cards" / "card1.mcd"); d = bytearray(open(c, "rb").read())
        for i in range(1, 16):
            if struct.unpack_from("<I", d, 0x80 * i)[0] & 0xF0 == 0x50:
                d[0x2000 * i + 0x200 + 0x5E4: 0x2000 * i + 0x200 + 0x5E8] = b"XXXX"
        open(c, "wb").write(d)
    for k in range(0, 0x134, 4):                              # wipe H, then Load Hi-Scores
        s.poke32(H + k, 0)
    seq(s, "triangle wait2", "back", st)
    s.press("up", gap=0.8); s.press("cross", gap=2.0)          # Load Hi-Scores (the cursor is on Save after the save)
    if st: s.screenshot("load_screen")
    seq(s, os.environ.get("LOADSEQ", "cross wait3 left cross wait8"), "load", st)
    h1 = s.ram(H, 0x134)
    s.record("load", detail="H magic %08X, same as before %s" % (struct.unpack_from("<I", h1, 0)[0], h1 == h0))
    if old:
        s.check("old save: new tables empty, magic set", h1[:4] == b"C181" and h1[4:0x130] == bytes(0x12C), h1[:8].hex())
    else:
        s.check("Load Hi-Scores restores H", h1 == tail)
    s.check("alive", s.alive())
