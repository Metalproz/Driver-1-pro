"""#392 C901: Rio Survival chase (22 cops, rain, NO DROWNING), any exe. PHASES = 'off'|'on' list: 'on' pokes the C901 exe words into
RAM (c901/words.json) of an exe without them, 'exe' = leave the exe alone (patched build). Per 0.25 s: bytes used per finished
frame (+0 - +8 of both contexts), effect slots, cops, cars drawn low. TR=1 = pointer write trace every 6 s (bytes per function).
PAIR=1 = save the heaviest moment, load it with off / on, one picture each. Stops at FATAL / a stopped frame counter."""
import collections, glob, json, os, re, sys, time
sys.path.insert(0, r"D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/devtools/runner/tests")
O = os.environ["GATES_CORPUS"] + "/"; OUT = os.environ["GATES_TMP"] + "/"
FC, VB = 0x800970D8, 0x80095250
NGHT, INFM, SPD2, INV, RAIN = 0x800933C8, 0x800933C4, 0x800933CC, 0x8009681C, 0x80096AA8
REC = 0x80098950; CTX = (0x800BDFA4, 0x800BE024); SIZE = FULL = 0x1E000; EFF = (0x80097414, 0x80097430, 0x8009742C)
SECS = float(os.environ.get("SECS", "240")); NAME = os.environ.get("NAME", "c901"); COPY = os.environ.get("RUNDIR", "run"); T0 = time.time()
NM = os.environ.get("NM", "mid")     # cheats: mid = Nightmare etc. poked after the load (crash_fb: Driver 1's small buffers), pre = before it (as from the menu), none
heavy = [0]
WORDS = json.load(open(O + "c901/words.json"))
i32 = lambda b, o=0: int.from_bytes(b[o:o + 4], "little")


def logtxt():
    return "\n".join(open(f, errors="replace").read() for f in glob.glob(O + COPY + "/**/*.log", recursive=True) if os.path.getmtime(f) > T0 - 60)


def cops(s):
    r = s.ram(REC, 0x50 * 22); return sum(r[0x50 * k + 1] == 4 for k in range(22))


def setw(s, on):
    """on | off | exe, + '@3400' (hex) = squeeze: both buffers start N bytes later and the size word is N smaller; their real ends stay,
    so the scene behaves like one with N bytes more in it and 'off' really runs over what lies behind"""
    global SIZE
    on, _, q = on.partition("@"); n = int(q or "0", 16); SIZE = FULL - n
    if on != "exe":
        r = s.d.cmd("i392_words", file=O + "c901/words.txt", v=int(on == "on"))     # all words at one poll point; needed after a state load (its RAM has the old words)
        if not r.get("ok"): raise RuntimeError(str(r))
        if n: time.sleep(0.2)
    if n:
        open(OUT + "sq.txt", "w").write("".join("%08X %08X %08X\n" % (a, b, b + n) for a, b in ((0x800BDFAC, 0xD8600), (0x800BE02C, 0xF6600), (0x80093428, 0xFFFE2000))))
        r = s.d.cmd("i392_words", file=OUT + "sq.txt", v=1)
        if not r.get("ok"): raise RuntimeError("squeeze " + str(r))
        time.sleep(0.2)                                 # both contexts restarted from the new start
        if s.word(0x80093428) != 0xFFFE2000 + n: raise RuntimeError("size word is back at %08X" % s.word(0x80093428))


def used(s):
    r = {}
    for c in CTX:
        q = s.ram(c, 12); r[c] = (i32(q) & 0x1FFFFFFF) - (i32(q, 8) & 0x1FFFFFFF)
    return r


def trace(s):
    r = s.d.cmd("wtrace_dump", count=2048, newest=1, addr_lo="0x000BDFA4", addr_hi="0x000BE028")
    return [[e["frame"], e["addr"], e["new"], e["func"], e["ra"], e["pc"]] for e in r.get("entries", []) if int(e["addr"], 16) & 0x1FFFFFFF in (0xBDFA4, 0xBE024)]


def start(s):
    import c562_spawn as sp
    sp.CITY, sp.CAR, sp.SPAWN = os.environ.get("CITY", "rio"), 0, 1
    orig = s.fe_press; st = {"n": 0}
    def fe(*b, **kw):
        if b == ("cross",) and st["n"] == 2:
            for _ in range(2): orig("down", gap=0.6)
        st["n"] += 1 if b == ("cross",) else 0
        return orig(*b, **kw)
    s.fe_press = fe
    if NM == "pre": s.poke32(NGHT, 1)
    try: sp.survival_menu(s)
    finally: s.fe_press = orig
    s.wait_world(what="start"); s.poke32(INV, 1); global SIZE, FULL
    if s.word(CTX[0] + 8) & 0x1FFFFFFF >= 0xF00000: SIZE = FULL = 0x50000
    s.record("buffers", detail="NM %s, start %08X, size %X, XPBN %08X" % (NM, s.word(CTX[0] + 8), SIZE, s.word(0x80093428)))
    if NM != "none": s.poke32(NGHT, 1); s.poke32(INFM, s.word(INFM) | 0x100); s.poke32(SPD2, s.word(SPD2) | 0x4000)
    s.d.cmd("write_ram", addr="0x%08X" % RAIN, val=0x80)
    if os.environ.get("QUICK"): return
    if sp.CITY == "rio": s.pose(-204812, -519804, 0.0)
    else: q = s.car(0); s.pose(q[0], q[2], q[3])                # other cities (#239: Chicago): held at the start point
    t = time.time()
    while time.time() - t < (150 if NM != 'none' else 60) and cops(s) < 14: time.sleep(2)
    s._release_pose()


def pair(s):
    """the pile (slot 6) loaded with on / off: pictures at its heaviest frames (13-16 after the load)"""
    for on in os.environ.get("PAIRS", "on,off").split(","):
        s.d.cmd("savestate", op="load", slot=6); time.sleep(0.15); setw(s, on); f0 = 0; s.hold("cross"); m = 0
        L0 = len(logtxt()); t = time.time(); f0 = s.word(FC)
        while s.word(FC) < f0 + 9 and time.time() - t < 5: m = max(m, max(used(s).values()))
        for k in range(3):
            f = s.word(FC); s.screenshot("pair_%s_%d" % (on.replace("@", "-"), k)); m = max(m, max(used(s).values()))
            s.record("pair %s %d" % (on, k), detail="frame +%d..+%d, peak %X of %X, cars-low %d, C117 %d" % (f - f0, s.word(FC) - f0, m, SIZE, s.word(0x800973B8), logtxt()[L0:].count("C117 OT DMA ended")))


def late(s):
    """what draws after the cars besides the effects, fix on, from the heaviest state: a paused frame, Driver 1's mission text, a quick replay"""
    import c190_replay as c
    out = {}; s.d.cmd("wtrace_clear"); s.d.cmd("wtrace_range", lo="0x000BDFA4", hi="0x000BE028")
    def snap(n, secs=0.0):
        m = max(used(s).values()); t = time.time()
        while time.time() - t < secs: m = max(m, max(used(s).values()))
        out[n] = {"used": m, "frame": s.word(FC), "tr": trace(s)}; s.screenshot("late_" + n)
        s.record("late " + n, detail="used %X, free %X, cops %d, paused %d" % (m, SIZE - m, cops(s), s.word(0x8009687C))); return m
    for n in ("base", "pause", "text", "replay"):
        s.d.cmd("savestate", op="load", slot=int(os.environ.get("LSLOT", "6"))); time.sleep(0.6); setw(s, os.environ.get("LATEW", "on")); s.poke32(INV, 1); s.hold("cross"); time.sleep(1.0)
        if n == "pause": s.d.cmd("clear_input"); s.press("start", gap=0.2); time.sleep(1.0)
        if n == "text":
            for _ in range(8): s.poke32(0x800C702C, 0x80010218); s.poke32(0x800C7018, 0x40)
        if n == "replay":
            s.d.cmd("clear_input"); c.quick_replay_path(s, 0.15); time.sleep(6); s.record("replay on", ok=s.d.cmd("dirty_ram_stats") is not None and s.ram(0x80096899, 1)[0] != 0, detail="flag %d" % s.ram(0x80096899, 1)[0])
        m = snap(n, 12.0 if n == "replay" else 1.0)
        if n == "replay":                               # its control panel (FUN_80059B84 draws it while 0x8009763C = 0)
            s.poke32(0x8009763C, 0); time.sleep(0.5); m = max(m, snap("panel", 4.0)); s.check("late %s: inside the buffer" % n, m <= SIZE)
    json.dump(out, open(OUT + "late_%s.json" % NAME, "w"))


def phase(s, i, on):
    if os.environ.get("LOAD"):                      # every phase starts at the pile (state saved once it was full)
        s.d.cmd("savestate", op="load", slot=6); time.sleep(0.5)
    setw(s, on); s.poke32(INV, 1); name = "%s_%d_%s" % (NAME, i, on.replace("@", "-")); L0 = len(logtxt())
    if os.environ.get("TR"): s.d.cmd("wtrace_clear"); s.d.cmd("wtrace_range", lo="0x000BDFA4", hi="0x000BE028")
    f0 = s.word(FC); h0 = s.car(0)[3]; t = time.time(); rows = []; tr = []; lf, lt, tt = f0, t, t; end = "time up"; best = 0; shot = 0
    def tick(*_):
        nonlocal best
        u = used(s); rows.append([s.word(FC) - f0, max(u.values()), [s.word(a) for a in EFF], s.word(0x800973B8)])
    while time.time() - t < SECS:
        f = s.word(FC)
        if f != lf: lf, lt = f, time.time()
        elif time.time() - lt > 8: end = "frame counter stopped"; break
        s.drive(1.0, (h0 + ((f - f0) // 90) * 1.9) % 6.2832, on_tick=tick)
        u = max(r[1] for r in rows[-5:])
        if os.environ.get("LEFTSHOT") and lastrow()[1] > lastrow()[2] and shot < 6: shot += 1; s.screenshot("left_%d" % shot); s.record("left out", detail="frame %d listed %d drawn %d" % lastrow())
        if u > SIZE and shot < 1: shot += 1; s.screenshot("over_%s_%X" % (on.replace("@", "-"), u))
        if os.environ.get("TR") and time.time() - tt > 1.5: tt = time.time(); tr.append(trace(s))
        if "FATAL" in logtxt()[L0:]: end = "FATAL"; break
    L = logtxt()[L0:]; c = re.findall(r"C117 OT DMA ended.*|FATAL.*", L); v = [r[1] for r in rows]
    json.dump({"rows": rows, "tr": tr}, open(OUT + "c9_%s.json" % name, "w"))
    s.record("phase " + name, detail=json.dumps({"end": end, "frames": lf - f0, "peak": hex(max(v)), "lowest free": SIZE - max(v), "lowest used": min(v), "size word": "%08X" % s.word(0x80093428), "samples": len(v), "over": sum(x > SIZE for x in v),
             "eff max": [max(r[2][k] for r in rows) for k in range(3)], "cops": cops(s), "c117": len(c), "last": c[-1:]}))
    if not on.startswith("off"): s.check(name + ": never past the end, no C117, no FATAL", max(v) <= SIZE and not c)
    return end != "time up"


def lastrow():
    """newest full row of the private per-frame log: frame, cars listed, cars drawn"""
    b = open(os.environ["I392_LOG"], "rb"); b.seek(0, 2); b.seek(max(0, b.tell() - 2000)); p = b.read().split(b"\n")[-2].split()
    return int(p[0]), int(p[7]), int(p[8])


def scan(s):
    """the pile loaded at one squeeze after the other, 3 s each: SCAN=hex,hex.. ; 'on' first, then 'off'. Numbers: tools/m392.py of the log"""
    for on in (os.environ["V"],):
        for q in os.environ["SCAN"].split(","):
            s.d.cmd("savestate", op="load", slot=6); time.sleep(0.15); L0 = len(logtxt()); setw(s, "%s@%s" % (on, q)); s.record("squeezed", detail="%s at frame %d" % (q, s.word(FC))); s.hold("cross"); t = time.time(); f0 = s.word(FC); shot = 0
            while time.time() - t < 2.5:
                f, tot, n = lastrow()
                if q in os.environ.get("SHOTS", "").split(",") and not shot and s.word(FC) >= 846: shot = 1; s.screenshot("scan_%s_%s" % (on, q))
                time.sleep(0.05)
            c = logtxt()[L0:]; f1 = s.word(FC); s.record("scan %s@%s" % (on, q), detail="frames %d, C117 %d, FATAL %d" % (f1 - f0, c.count("C117 OT DMA ended"), "FATAL" in c))
            if on == "on": s.check("on@%s: no C117, runs" % q, "C117 OT DMA" not in c and "FATAL" not in c and f1 > f0)
            elif f1 <= f0 or "FATAL" in c: s.record("off@%s stopped the game" % q); return


def hunt(s):
    """off exe: the chase with a rolling state (slots 2, 3) every 2.5 s once the frame is heavy; at the guard's first 'PRIM OVER' the state before it stays"""
    f0 = s.word(FC); h0 = s.car(0)[3]; t = time.time(); ts = 0; k = 0; saved = []
    while time.time() - t < SECS:
        s.drive(0.5, (h0 + ((s.word(FC) - f0) // 90) * 1.9) % 6.2832); s.poke32(INV, 1)
        L = [l for l in logtxt().splitlines() if "C902 PRIM OVER" in l]
        if L or "FATAL" in logtxt():
            time.sleep(4); L = [l for l in logtxt().splitlines() if "C902 PRIM OVER" in l]
            s.record("hunt: went over", detail="saves %s (last before it is good); %d OVER lines, C117 %d, FATAL %d" % (saved[-3:], len(L), logtxt().count("C117 OT DMA ended"), "FATAL" in logtxt()))
            for l in L[:3] + L[-2:]: s.record("log", detail=l[:200])
            f = int(re.search(r"OVER f(\d+)", L[0]).group(1)) if L else 10 ** 9; g = [x for x in saved if x[1] <= f - 4]
            if g: open(OUT + "over_slot_%s.txt" % os.environ.get("CITY", "rio"), "w").write("%d %d %d" % (g[-1][0], g[-1][1], f))
            return True
        m = max(used(s).values())
        if m > 95000 and time.time() - ts > 2.5: k ^= 1; ts = time.time(); fr = s.word(FC); s.d.cmd("savestate", op="save", slot=2 + k); saved.append((2 + k, fr))
    s.record("hunt: never over", detail="%d saves" % len(saved)); return False


def replay(s):
    """the hunted state loaded TRIES times, 6 s each with the throttle held, words of this exe"""
    sl = int(open(OUT + "over_slot_%s.txt" % os.environ.get("CITY", "rio")).read().split()[0])
    for i in range(int(os.environ.get("TRIES", "6"))):
        L0 = len(logtxt()); s.d.cmd("savestate", op="load", slot=sl); time.sleep(0.15); setw(s, os.environ["V"]); s.poke32(INV, 1); s.hold("cross"); f0 = s.word(FC); t = time.time(); f1 = f0
        fo = int(os.environ.get("FO") or open(OUT + "over_slot_%s.txt" % os.environ.get("CITY", "rio")).read().split()[2]); k = 0
        while time.time() - t < 6:
            f = s.word(FC)
            if fo - 6 <= f <= fo + 12 and k < int(os.environ.get('NSHOT', '5')) and "FATAL" not in logtxt()[L0:]: s.screenshot("rep_%s_%d_%d_f%d" % (os.environ["V"], i, k, f)); k += 1
            else: time.sleep(0.02)
            if "FATAL" in logtxt()[L0:]: break
        c = logtxt()[L0:]; f1 = s.word(FC)
        if os.environ["V"] == "on": s.check("replay %d: runs on, no C117 / FATAL / OVER" % i, f1 > f0 + 80 and not re.search("C117 OT DMA|FATAL|C902 PRIM OVER", c))
        s.record("replay %d" % i, detail="frames %d, C117 %d, FATAL %d, OVER lines %d" % (f1 - f0, c.count("C117 OT DMA ended"), "FATAL" in c, c.count("C902 PRIM OVER")))
        if f1 <= f0 or "FATAL" in c: return


def run(s):
    start(s)
    if os.environ.get("HUNT"):
        if hunt(s): replay(s)
        if os.environ.get("SCAN"): scan(s)
        return
    if os.environ.get("REPLAY"):
        replay(s)
        if os.environ.get("SCAN"): scan(s)
        if os.environ.get("LATE"): late(s)
        return
    if os.environ.get("QUICK"):                     # the saved pile (slot 6 of an earlier run) instead of building it: the city must be entered first (C466)
        s.d.cmd("savestate", op="load", slot=6); time.sleep(3); f = s.word(FC); time.sleep(2)
        s.record("quick load", detail="frame %d -> %d, cops %d" % (f, s.word(FC), cops(s)))
        if s.word(FC) <= f or cops(s) < 14: s.check("the saved pile runs", False); return
    if os.environ.get("SCAN"): scan(s); return
    if os.environ.get("LOAD") and not os.environ.get("QUICK"): s.d.cmd("savestate", op="save", slot=6); time.sleep(1.5)
    done = False
    def extra():                                    # before the 'off' part: that one may end the game
        if os.environ.get("LATE", os.environ.get("QUICK")): late(s)
        if os.environ.get("PAIR"): pair(s)
    for i, on in enumerate(os.environ.get("PHASES", "on,off").split(",")):
        if on.startswith("off") and i and not done: done = True; extra()
        if phase(s, i, on): return
    if not done: extra()
