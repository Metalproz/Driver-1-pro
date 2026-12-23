"""C190 (user probe 25: 'not every cheat carries into the replay, e.g. Feather'): Take a Ride CITY with the cheats in
CHEATS (comma list of names below, value optional: name=value), drive DRIVE s (NM in CHEATS = chasers ram the player),
then Quick Replay and compare: every cheat word during the replay vs play, and (plugin test aid CHI_C190_FLOG) every car's
physics state at every game frame live vs replay (a cheat the replay loses, or host state not tied to the game frame =
the replay diverges).
C211: PCPROBE="pc,..." (<= 16 block leaders) records the debug server's pc_probe hit counts during play and during the replay."""
import math, os, struct, time
from runner import session

os.environ.setdefault("CHI_C190_FLOG", "1")
CITY = os.environ.get("CITY", "miami")
DRIVE = float(os.environ.get("DRIVE", "30"))
SESSION = dict(day=os.environ.get("DAY", "var_polish_chi13_day.lev"), night=os.environ.get("NIGHTLEV", "var_polish_chi13_night.lev"), s4=True)   # C234: DAY / NIGHTLEV test levels
FC = 0x800970D8
# name -> (word, value when on). The INFM word carries INFINITE MASS (0x20) and FEATHER (0x100).
WORDS = {"inv": (0x8009681C, 1), "imm": (0x80096820, 1), "rear": (0x8009D8DC, 1), "minis": (0x8009D8E0, 1),
         "stilts": (0x8009D8E4, 1), "lowg": (0x8009D8E8, 1), "anti": (0x8009D8EC, 1), "infm": (0x800933C4, 0x20),
         "feather": (0x800933C4, 0x100), "nm": (0x800933C8, 1), "spd2": (0x800933CC, 1), "hell": (0x8009342C, 1),
         "lowp": (0x800937D4, 1), "nocl": (0x800937D8, 1), "pp": (0x800937F8, 16),
         "ppu": (0x800937F8, 0x30), "spdu": (0x800933CC, 2),        # C252 PING PONG ULTRA / ULTRA SPEED
         "tank": (0x80093990, 1), "onehit": (0x80093990, 2),         # C286 TANK / ONE HIT (DMGX, exe c286)
         "highg": (0x800933CC, 4), "hand": (0x800933CC, 8),         # #191 C571 / C572 (SPD2 bits; CHI_C571 / CHI_C572 = 1)
         "chaos": (0x800933CC, 0x10), "dense": (0x800933CC, 0x20),  # #191 C569 / C573 (CHI_C569 / CHI_C573 = 1)
         "giant": (0x800933CC, 0x40), "buses": (0x800933CC, 0x80),  # #204 C627 / C628 (CHI_C627 / CHI_C628 = 1)
         "ghost": (0x800933CC, 0x100), "hjump": (0x800933CC, 0x200), "freeze": (0x800933CC, 0x400),   # #204 C629-C631
         "shjump": (0x800933CC, 0x800),                              # #207 C639 SUPER HORN JUMP (CHI_C639 = 1)
         "mirror": (0x8009D8F0, 1),                                  # #215 C642 MIRROR (Driver 1's flag; CHI_C642 = 1)
         "mega": (0x800933CC, 0xA00),                                # #225 C662 MEGA HORN JUMP (both bits; CHI_C662 + CHI_C662_MEGA)
         "wide": (0x800933CC, 0x1000),                               # #238 C685 WIDE VIEW (SHARED GATE TEST EDIT; CHI_C685 + CHI_C662)
         "gta": (0x800933CC, 0x2000)}                                # #238 C691 GTA VIEW (SHARED GATE TEST EDIT; CHI_C691 + CHI_C662)
WATCH = sorted({a for a, _ in WORDS.values()})


def _probe_dump(port):
    """C211: pc_probe_dump answers over several lines (until the closing ']}'): read them all."""
    import json as _j, socket as _s
    with _s.create_connection(("127.0.0.1", port), timeout=40) as c:
        c.sendall(b'{"id":1,"cmd":"pc_probe_dump"}' + bytes([10]))
        buf = b""
        while not buf.rstrip().endswith(b"]}"):
            k = c.recv(65536)
            if not k: break
            buf += k
    return _j.loads(buf.decode().replace(chr(10), ""))


PAUSE_CURSOR, QUICK_REPLAY_ROW = 0x80096F08, 8   # Driver 1's pause-menu cursor (rows 1,2,3,5,7,8,9: 4 / 6 are skipped)


def _vpress(s, button, hold, gap, vbl=4):
    """C442 (#151): a press the game cannot miss: held >= hold s AND >= vbl vblanks (the guest saw it), then the gap"""
    m = 0xFFFF & ~(1 << session.BTN[button])
    v0, t0 = s._vs(), time.time()
    s.d.cmd("set_input", buttons="0x%04X" % m)
    while (time.time() - t0 < hold or s._vs() - v0 < vbl) and time.time() - t0 < 10.0:
        time.sleep(0.01)
    s.d.cmd("clear_input")
    time.sleep(gap)


def quick_replay_path(s, hd):
    """pause -> Quick Replay -> 'Are You Sure?' Yes. C442 (#151, 15.11.): the old path (start, 5 x down, cross, left, cross,
    wall-clock holds) lost a press when the host stalled (c190 Chicago 14.11.: 2.4 s main-thread stall just before the pause):
    4 downs = row 7 = Film Director, whose control bar waits at frame 0 ('replay stall fc 0', reproduced with DOWNS=4).
    Now every press is held >= 4 vblanks and the cursor (0x80096F08) is read after each DOWN until it is on row 8 (a lost
    press is repeated, a doubled one undone). Test aid C442_DROP=n: the n-th DOWN is not sent (simulated lost press)."""
    drop = int(os.environ.get("C442_DROP", "0"))
    _vpress(s, "start", hd, 1.2)
    cur, sent, tries = s.word(PAUSE_CURSOR), 0, 0
    if not 0 <= cur <= 15:                            # not the pause menu's cursor (another menu): the old fixed path
        s.record("quick replay path", ok=False, detail="cursor %x not a pause row: fixed 5 downs" % cur)
        for _ in range(5): _vpress(s, "down", hd, 0.5)
    else:
        while cur != QUICK_REPLAY_ROW and tries < 16:
            tries += 1
            b = "down" if cur < QUICK_REPLAY_ROW else "up"
            sent += 1
            if b == "down" and sent == drop:
                time.sleep(hd + 0.5)                     # C442_DROP: this press is 'lost'
            else:
                _vpress(s, b, hd, 0.5)
            t0 = time.time()
            while s.word(PAUSE_CURSOR) == cur and time.time() - t0 < 1.0:
                time.sleep(0.05)
            cur = s.word(PAUSE_CURSOR)
        s.record("quick replay path", ok=cur == QUICK_REPLAY_ROW, detail="cursor %d after %d presses%s" %
                 (cur, tries, " (C442_DROP %d)" % drop if drop else ""))
    _vpress(s, "cross", hd, 1.0)
    _vpress(s, "left", hd, 0.6); _vpress(s, "cross", hd, 0.3)        # "Are You Sure?" -> Yes


def run(s):
    want = {}
    for item in [x for x in os.environ.get("CHEATS", "inv,feather").split(",") if x]:
        n, _, v = item.partition("=")
        a, dv = WORDS[n]
        want[a] = want.get(a, 0) | (int(v, 0) if v else dv)
    for a, v in want.items(): s.poke32(a, v)
    car = os.environ.get("CAR")                       # C210: CAR=N = car list row N (a pack car), default the city's own
    if os.environ.get("PATCH"):                      # #72 test aid: code words poked when the city list shows (frontend)
        wl = s.wait_city_list
        def wait_then_patch(*a, **k):
            r = wl(*a, **k)
            for aw in [q for q in os.environ["PATCH"].split("+") if ":" in q]:
                a_, w_ = aw.split(":")
                for kk, bb in enumerate(int(w_, 16).to_bytes(4, "little")):
                    s.d.cmd("write_ram", addr="0x%08X" % (int(a_, 16) + kk), val=bb)
            s.record("patch", detail="(city list) " + os.environ["PATCH"][:120]); s.wait_city_list = wl
            return r
        s.wait_city_list = wait_then_patch
    s.menu("take_a_ride/%s%s" % (CITY, "/car=%s" % car if car else "")); s.wait_world(what="start")
    for item in [x for x in os.environ.get("POKES", "").split(",") if x]:    # e.g. a Driver 1 felony: 0x80097708=0x1000
        a, _, v = item.partition("="); s.poke32(int(a, 0), int(v, 0))
    words_play = {a: s.word(a) for a in WATCH}
    probe = os.environ.get("PCPROBE")                 # C211: "pc,pc,..." (<= 16 block leaders): hit counts live vs replay
    if probe:
        s.d.cmd("pc_probe_arm", pcs=probe, n=1); f_p0 = s.word(FC)
    s.record("play words", detail=" ".join("%08X=%x" % (a, v) for a, v in words_play.items() if v))
    want_h = s.car(0)[3] + float(os.environ.get("DRIVE_TURN", "0"))   # C200: DRIVE_TURN=3.14 drives away from the start's view
    npause = int(os.environ.get("PAUSES", "0"))       # C211 #40: PAUSES=n pause menus of PAUSE_SECS each, opened while the
    t_end = time.time() + DRIVE; t_go = time.time()   # spool reads (0x800972D4) after >= 3 s of driving (the CD lock's lapse)
    while npause > 0 and time.time() < t_end - 3:
        s.drive(t_end - time.time(), want_h, on_tick=lambda q: time.time() - t_go > 3 and q.word(0x800972D4) != 0
                and q.word(0x800971F8) >= int(os.environ.get("PAUSE_MIN_LEFT", "0")))   # sectors left
        if time.time() >= t_end - 3: break
        f0 = s.word(FC); s.press("start", gap=float(os.environ.get("PAUSE_SECS", "4"))); f1 = s.word(FC)
        s.press("start", gap=0.5)
        s.record("pause", detail="frames %d -> %d during the pause (spool %x, %d sectors left)" % (f0, f1, s.word(0x800972D4), s.word(0x800971F8)))
        npause -= 1; t_go = time.time()
    nh = int(os.environ.get("HORN", "0"))            # #225 (SHARED GATE TEST EDIT, additive): HORN=n R1 taps (cross + R1 held 3 game
    if nh and time.time() < t_end:                    # frames) spread over the drive = HORN / SUPER / MEGA HORN JUMP hops in the replay
        seg = (t_end - time.time()) / (nh + 1)
        for _k in range(nh):
            s.drive(seg, want_h)
            f0 = s.word(FC); s.hold("cross", "r1"); t_h = time.time()
            while ((s.word(FC) - f0) & 0xFFFFFFFF) < 3 and time.time() - t_h < 3: time.sleep(0.005)
            s.hold("cross")
        s.record("horn taps", detail="%d taps, frame %d" % (nh, s.word(FC)))
    if time.time() < t_end: s.drive(t_end - time.time(), want_h)
    time.sleep(float(os.environ.get("STAND", "0")))   # C200: stand after a short drive (Rio's start road ends in the sea)
    f_rec = s.word(FC)
    s.record("recorded", detail="frames %d, header %08x" % (f_rec, s.word(0x80097644)))
    if probe:
        pl = _probe_dump(s.port); s.d.cmd("pc_probe_clear")
    hd = 0.25                                         # C211 #40: longer holds (0.12 s presses got lost under host load)
    quick_replay_path(s, hd)
    WX = float(os.environ.get("RUNNER_WAIT_X", "1"))   # #94: a saturated host (user's jobs) replays at ~1 fps: waits x N
    s.wait_for(lambda: s.word(FC) < 100, 40 * WX, "replay restarted")
    if probe:
        s.d.cmd("pc_probe_arm", pcs=probe, n=1); f_r0 = s.word(FC)
    seen = {a: set() for a in WATCH}
    dead = s.fast(); dead.__enter__()                 # #406 RUNNER_FAST: only waiting from here to the end of the replay
    t = time.time(); last = 0; still = 0
    while time.time() - t < (DRIVE * 3 + 30) * WX:
        f = s.word(FC)
        for a in WATCH: seen[a].add(s.word(a))
        if f == last:
            still += 1
            if still > 40 * WX:
                if last < f_rec - 30:                 # C211 #40: stalled before the end: alive or hung? (PC, spool, CD)
                    for k in range(3):
                        try: r = s.d.cmd("regs")
                        except Exception as e: r = {"err": str(e)}
                        s.record("replay stall", detail="fc %d spool %x left %d pc %s ra %s" % (s.word(FC), s.word(0x800972D4),
                                 s.word(0x800971F8), str(r.get("pc", r))[:60], str(r.get("ra", r.get("r31", "")))[:20]))
                        time.sleep(3)
                break
        else:
            still = 0; last = f
        time.sleep(0.05)
    dead.__exit__(None, None, None)
    if probe:
        pr = _probe_dump(s.port); f_r1 = s.word(FC)
        cl = {x["pc"]: x["count"] for x in pl.get("slots", [])}; cr = {x["pc"]: x["count"] for x in pr.get("slots", [])}
        s.record("pcprobe", detail="live frames %d-%d replay %d-%d | " % (f_p0, f_rec, f_r0, f_r1) +
                 " ".join("%s:%s/%s" % (k[-5:], cl.get(k), cr.get(k)) for k in cl))
    s.screenshot("replay")
    s.record("replay words", detail=" ".join("%08X=%s" % (a, sorted(hex(x) for x in v)) for a, v in seen.items() if v != {0}))
    lost = ["%08X play %x replay %s" % (a, words_play[a], sorted(hex(x) for x in seen[a])) for a in WATCH
            if seen[a] != {words_play[a]}]
    s.check("cheat words in the replay = play", not lost, "; ".join(lost) or "all equal")
    # C190: the plugin's per-frame line (CHI_C190_FLOG: frame, player x / y / z / heading, a hash of every car's physics state
    # 0x00..0x58) live vs replay; debug-socket samples cannot pin a game frame (C187), the log line is written in the emu thread
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    runs = [[]]; lastf = -1; torn = 0
    for l in open(src, errors="replace"):
        if "C190F " not in l: continue
        l = l.split("C190F ", 1)[1].split()
        if not l or not l[0][1:].isdigit(): torn += 1; continue   # #173: a line torn by another thread's print (host vblank log)
        f = int(l[0][1:])
        if f < lastf: runs.append([])
        lastf = f; runs[-1].append((f, l))
    if len(runs) < 2:
        s.check("per-frame log (CHI_C190_FLOG) has a live run and a replay", False, "%d runs in %s" % (len(runs), src)); return
    live, rep = dict(runs[-2]), dict(runs[-1])
    common = sorted(set(live) & set(rep))
    diff = [f for f in common if live[f][1:] != rep[f][1:]]
    first = diff[0] if diff else None
    det = ""
    if first is not None:
        a_, b_ = live[first], rep[first]
        det = "frame %d: player live %s replay %s, cars differing %s" % (first, a_[2:6], b_[2:6],
                                                                          [i for i in range(20) if a_[7 + i] != b_[7 + i]])
    s.record("replay vs live per frame", detail="%d common frames (live %d, replay %d), %d differ; first %s; torn C190F lines skipped %d" % (len(common), len(live), len(rep), len(diff), det, torn))
    s.check("replay bit-exact (every car's physics state at every frame)", not diff and len(common) > 0.9 * len(live), det or "%d frames" % len(common))
    s.check("replay reaches the recorded end", last >= f_rec - 30, "last %d recorded %d" % (last, f_rec))
