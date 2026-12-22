"""C306 memory-card gate (Infrastructure #95 10.11.): exe caves had been placed in libmcrd completion callbacks (MCARD's card
save / load hung at 'CHECKING MEMORY CARD', probe 46). Fresh cards in the copy. MODE=hs (default): frontend -> High Scores
(main row HSROW 7) -> Save (down, down, cross) -> SAVESEQ (name entry: Accept via the grid cursor poke, as c181_card4) ->
the card file must change; then Load (triangle, up, cross) -> LOADSEQ. MODE=replay: Take a Ride CITY, the player's car
wrecked (damage word = max) -> game-over menu row 2 'Save Replay' -> SAVESEQ -> the card file must change. NOTE (C307): the
'accept' step pokes the Hi-Scores name grid's cursor (0x801FFD0C..); in the replay save screen those words are other stack data
and the game freezes -> for MODE=replay give a SAVESEQ without 'accept' (the Accept key is not reached reliably headless yet).
CURSORPROBE=1 (MODE=replay): RAM diffs of the name grid around right / right / left presses (cursor word search).
pc_probe counts on the libmcrd callbacks are recorded (they run during every save). STEPS=1: screenshots."""
import glob, os, re, socket, time

_E = os.environ
SESSION = dict(day=_E.get("DAY", "var_m46_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m46_chi_night.lev"), s4=True)
PCS = [0x80078798, 0x800788B0, 0x800789B8, 0x80078AD0, 0x8007865C, 0x80078BD8, 0x80078F68, 0x80079170, 0x8007817C,
       0x80078468, 0x80078E4C, 0x8007932C]
SAVE = "cross wait3 left cross wait4 accept cross wait10"
# #119 C373: the check reads the card CONTENT, so the copy must start with blank cards (a file left by an earlier run would be
# rewritten with the same bytes). Before the session launches: remove the test copy's card images (devtest/<copy>/cards
# only; the game creates fresh ones). KEEPCARDS=1 keeps them.
if _E.get("KEEPCARDS") != "1":
    import sys as _sys
    _cp = _sys.argv[_sys.argv.index("--copy") + 1] if "--copy" in _sys.argv else "runner"
    _cd = os.path.join(os.path.dirname(__file__), "..", "..", "..", "..", "..", "devtest", _cp, "cards")
    if os.path.basename(os.path.dirname(os.path.abspath(_cd))) == _cp and "devtest" in os.path.abspath(_cd):
        for _c in glob.glob(os.path.join(_cd, "card*.mcd")):
            try:
                os.remove(_c)
            except OSError:
                pass
LOAD = "cross wait3 left cross wait8"


def dump(port):
    c = socket.create_connection(("127.0.0.1", port), timeout=10)
    c.sendall(b'{"id":1,"cmd":"pc_probe_dump"}' + bytes([10]))
    buf = b""
    while not buf.rstrip().endswith(b"]}") and not buf.rstrip().endswith(b"}}"):
        d = c.recv(65536)
        if not d:
            break
        buf += d
    c.close()
    return re.findall(r'"pc":"(0x[0-9A-F]+)","count":(\d+)', buf.decode(errors="replace"))


def seq(s, txt, tag, st):
    for k, b in enumerate(txt.split()):
        if b.startswith("wait"):
            time.sleep(float(b[4:])); continue
        if b == "accept":                                     # c181_card4: the save-name grid cursor = Accept (0x81)
            for a in (0x801FFD0C, 0x801FFD14, 0x801FFD5C):
                s.poke32(a, 0x81)
            time.sleep(0.3)
        else:
            s.press(b, gap=1.2)
        if st: s.screenshot("%s%02d_%s" % (tag, k, b))


def hs_accept(s, st, tries=6):
    """#373 C878 (13.12.): the hs save's name grid by closed loop instead of the 'accept' poke + one cross. Cause of the
    c306 fails on probes 74..78: MCARD's name grid (0x800EB728) ignores X on Accept until at least ONE character was typed
    (retail rule, branch 0x800EBD0C 'slti v0, s4, 0x13'; NOTES #282 C757); the old SAVE seq only worked while its
    'left cross' happened to type one. So: X once on the grid's start character (types it), then 0x801FFD14 = the selected
    character (0x21 '!' .. 0x80 Delete, 0x81 Accept; a reused stack word, reads are noisy): DOWN to the bottom row, RIGHT
    to Accept (vpress, the guest saw each press), then X, repeated until the in-memory card shows a new directory block or
    `tries` presses."""
    def mem_blocks():
        b = bytes.fromhex(s.d.cmd("card_buffer_dump", slot=0, offset=0, len=0x800).get("hex", ""))
        return sum(1 for i in range(1, 16) if len(b) >= (i + 1) * 128 and b[i * 128] in (0x51, 0x52, 0x53))
    b0, walk = mem_blocks(), []
    s.vpress("cross", hold=0.3, gap=1.0, vbl=6)              # type one character (Accept needs >= 1, retail)
    for k in range(40):
        v = s.word(0x801FFD14) & 0xFF
        walk.append("%02x" % v)
        if v == 0x81:
            break
        s.vpress("right" if v == 0x80 else "down", hold=0.3, gap=0.7, vbl=6)
    n = 0
    for n in range(1, tries + 1):
        s.vpress("cross", hold=0.3, gap=0.3, vbl=6)
        t0 = time.time()
        while time.time() - t0 < 4.0 and mem_blocks() <= b0:
            time.sleep(0.25)
        if mem_blocks() > b0:
            break
        if (s.word(0x801FFD14) & 0xFF) != 0x81:              # the press typed / moved: walk back to Accept
            for k in range(20):
                v = s.word(0x801FFD14) & 0xFF
                if v == 0x81:
                    break
                s.vpress("right" if v == 0x80 else "down", hold=0.3, gap=0.7, vbl=6)
    s.record("hs accept", detail="walk %s; cross presses %d; card blocks %d -> %d" % (" ".join(walk), n, b0, mem_blocks()))
    if st: s.screenshot("save_accepted")
    time.sleep(3)


def cards(s):
    """#119 C373: the card CONTENT, not the file's mtime (every card access touches the .mcd): per directory entry in use
    (raw 128 KB image, frames 1..15 of block 0, state 0x51 / 0x52 / 0x53) -> (file name, hash of its 8 KB block)."""
    import hashlib
    out = {}
    for c in glob.glob(str(s.copy_dir / "cards" / "card*.mcd")):
        try:
            b = open(c, "rb").read()
        except OSError:
            continue
        if len(b) != 131072:
            continue
        for i in range(1, 16):
            fr = b[i * 128:(i + 1) * 128]
            if fr[0] not in (0x51, 0x52, 0x53):
                continue
            name = fr[10:30].split(bytes(1))[0].decode("latin1")
            out["%s:%d" % (os.path.basename(c), i)] = (name, hashlib.sha1(b[i * 8192:(i + 1) * 8192]).hexdigest()[:12])
    return out


def run(s):
    st = _E.get("STEPS") == "1"
    mode = _E.get("MODE", "hs")
    if mode == "replay":
        try:
            s.menu("take_a_ride/%s" % _E.get("CITY", "miami"))
        except Exception as ex:                               # an older build's car picker (probe 45): cross through it
            s.record("menu fallback", detail=str(ex)[:120])
            for b in _E.get("PICKSEQ", "cross wait2 cross wait2 cross wait2 cross").split():
                if b.startswith("wait"):
                    time.sleep(float(b[4:]))
                else:
                    s.press(b, gap=1.0)
        s.wait_world(what="start"); time.sleep(2)
        s.poke32(0x8009B220, s.word(0x80096E7C) & 0xFFFF)   # wrecked -> game over
        time.sleep(float(_E.get("WRECKWAIT", "8")))
        if st: s.screenshot("gameover")
        before = cards(s)
        s.d.cmd("pc_probe_arm", pcs=",".join("0x%08X" % p for p in PCS), n=1)
        for b in _E.get("GOSEQ", "down down cross wait3").split():
            if b.startswith("wait"):
                time.sleep(float(b[4:]))
            else:
                s.press(b, gap=1.0)
        if st: s.screenshot("replay_card")
        if _E.get("CURSORPROBE") == "1":                      # find the name grid's cursor word (stack): right x 2 diffs
            seq(s, "cross wait3 left cross wait4", "probe", st)
            import struct as _st
            rd = lambda: _st.unpack_from("<%dH" % (0x100000), s.ram(0x80000000, 0x200000))
            a0 = rd(); s.press("right", gap=1.2); a1 = rd(); s.press("right", gap=1.2); a2 = rd(); s.press("left", gap=1.2); a3 = rd()
            hits = []
            for k in range(0x100000):
                d1 = (a1[k] - a0[k]) & 0xFFFF
                if d1 and d1 < 64 and (a2[k] - a1[k]) & 0xFFFF == d1 and (a1[k] - a3[k]) & 0xFFFF == 0 and a3[k] != a2[k]:
                    hits.append("%08X:%d>%d>%d>%d" % (0x80000000 + 2 * k, a0[k], a1[k], a2[k], a3[k]))
            s.record("cursor candidates", detail=" ".join(hits[:20]))
            return
        # #119 C373: with the dialog text back the replay save is driven like a player: card screen -> cross = name entry ->
        # down x 5 (the Delete / Accept row) -> right (Accept) -> cross -> the block list (cursor on the first, free block
        # on blank cards) -> cross = save
        seq(s, _E.get("SAVESEQ", "cross wait3 down wait1 down wait1 down wait1 down wait1 down wait1 right wait1 cross wait4 "
                                 "cross wait10"), "rsave", st)
    else:
        s.fe_settle(30)
        before = cards(s)
        s.d.cmd("pc_probe_arm", pcs=",".join("0x%08X" % p for p in PCS), n=1)
        s.main_to(int(_E.get("HSROW", "7")))
        s.press("cross", gap=1.5); s.press("down", gap=0.8); s.press("down", gap=0.8); s.press("cross", gap=3.0)
        if st: s.screenshot("save_screen")
        if _E.get("SAVESEQ"):                                 # legacy / manual sequences
            seq(s, _E["SAVESEQ"], "save", st)
        else:                                                 # C878: card screen -> name grid, then the closed loop
            seq(s, "cross wait3 left cross wait4", "save", st)
            hs_accept(s, st)
    time.sleep(2)
    s.record("pc_probe", detail=str(dump(s.port)))
    after = cards(s)
    changed = sorted("%s %s" % (c, after[c][0]) for c in after if before.get(c) != after[c])   # new or rewritten blocks
    s.record("cards", detail="changed %s (before %d blocks in use, after %d)" % (changed, len(before), len(after)))
    s.screenshot("saved")
    s.check("card written (%s)" % mode, bool(changed), str(changed))
    if mode == "hs" and _E.get("LOADTOO", "1") == "1":
        s.press("triangle", gap=1.5); s.press("up", gap=0.8); s.press("cross", gap=3.0)
        if st: s.screenshot("load_screen")
        seq(s, _E.get("LOADSEQ", LOAD), "load", st)
        s.screenshot("loaded")
    s.check("alive", s.alive())
