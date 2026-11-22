"""#95 (C299 / C305): does a memory-card save (MCARD overlay -> libmcrd) run code in the libmcrd callbacks that exe caves
occupy? Frontend -> High Scores (main row 7) -> Save (down, down, cross) -> SAVESEQ; pc_probe counts on the callback
entries (0x800788B0 / 0x80078AD0 / 0x8007865C / 0x8007817C / 0x80078468 and the MCARD-called 0x80078798 / 0x800789B8 /
0x80078BD8 / 0x80078F68 / 0x80079170) before / after; the card file is checked for a new block. STEPS=1: screenshots."""
import glob, json, os, socket, time

SESSION = dict(day=os.environ.get("DAY", "var_m46_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m46_chi_night.lev"), s4=True)
PCS = [0x80078798, 0x800788B0, 0x800789B8, 0x80078AD0, 0x8007865C, 0x80078BD8, 0x80078F68, 0x80079170, 0x8007817C,
       0x80078468, 0x80078E4C, 0x8007932C]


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
    return buf.decode(errors="replace")


def run(s):
    st = os.environ.get("STEPS") == "1"
    s.fe_settle(30)
    cards = lambda: {c: os.path.getsize(c) for c in glob.glob(str(s.copy_dir / "cards" / "*"))}
    st_ = lambda: {c: (os.stat(c).st_mtime_ns, os.stat(c).st_size) for c in glob.glob(str(s.copy_dir / "cards" / "*"))}
    before = st_()
    s.d.cmd("pc_probe_arm", pcs=",".join("0x%08X" % p for p in PCS), n=1)
    s.main_to(int(os.environ.get("HSROW", "7")))
    if st: s.screenshot("hs_row")
    s.press("cross", gap=1.5); s.press("down", gap=0.8); s.press("down", gap=0.8); s.press("cross", gap=3.0)
    if st: s.screenshot("save_screen")
    for k, b in enumerate(os.environ.get("SAVESEQ", "cross wait3 left cross wait8").split()):
        if b.startswith("wait"):
            time.sleep(float(b[4:])); continue
        if b == "accept":                                     # c181_card4: the save-name grid's cursor = Accept (0x81)
            for a in (0x801FFD0C, 0x801FFD14, 0x801FFD5C):
                s.poke32(a, 0x81)
            time.sleep(0.3)
        else:
            s.press(b, gap=1.2)
        if st: s.screenshot("save%02d_%s" % (k, b))
    time.sleep(2)
    import re as _re
    s.record("pc_probe", detail=str(_re.findall(r'"pc":"(0x[0-9A-F]+)","count":(\d+)', dump(s.port))))
    after = st_()
    changed = [os.path.basename(c) for c in after if before.get(c) != after[c]]
    s.record("cards", detail="changed %s (files %s)" % (changed, sorted(os.path.basename(c) for c in after)))
    s.screenshot("end")
    s.check("alive", s.alive())
