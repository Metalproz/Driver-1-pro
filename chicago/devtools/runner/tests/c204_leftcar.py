"""C204 (h) the car Tanner leaves = Driver 2's empty civilian car (Infrastructure #41; CHI_C204_LEFTCAR=1, LEFTCAR=0 = before).
Driver 2 players.c ChangeCarPlayerToPed: CIV_AI + THRUST_STOP + CTRL_EMPTY, wheel angle 0; wheelforces.c locks all four
wheels of a THRUST_STOP car; it stays in the physics and the collisions.
Take a Ride CITY (default chicago: the sloped start street where the 1a parked car crept). Steps:
  1. drive off, brake to the exit limit, get out while it still rolls: the own car (car 24) rolls out, comes to rest and
     stays there (creep over the last REST s < 25 units), it is in the active car list, all four wheels locked;
  2. test aid '1': a parked civilian set down beside Tanner, take it, pose it 1500 behind the own car and drive into it:
     the own car is solid (pushed, the centres never come closer than 600 = no pass-through);
  3. get out of the taken car: it becomes an empty car too (flag, locked wheels, rests);
  4. test aid '0': the own car beside Tanner, get back in (flag cleared, driving); the left taken car keeps its flag;
  5. Quick Replay compared frame by frame (CHI_C190_FLOG) + C204 log lines live = replay (REPLAY=0: skip)."""
import glob, math, os, struct, time

os.environ.setdefault("CHI_C190_FLOG", "1")
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
os.environ["CHI_C204_TAKE"] = "1"
LEFT = os.environ.get("LEFTCAR", "1") != "0"
os.environ["CHI_C204_LEFTCAR"] = "1" if LEFT else "0"
LK = 2 if os.environ.get("CHI_C204_LEFTHOLD", "1") != "0" else 1   # C220 (#52): locked byte 2 = empty car (flat normal / rest)
os.environ.setdefault("CHI_C204_TEST_BRING", "10")
CITY = os.environ.get("CITY", "chicago")
REPLAY = os.environ.get("REPLAY", "1") != "0"
REST = float(os.environ.get("REST", "5"))
RAM = os.environ.get("RAM", "1") != "0"          # the ram poses car 0 (a host teleport): replays differ -> RAM=0 with REPLAY=1
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CAR0, REC, CSZ = 0x8009B0A4, 0x80098950, 0x18C
ACTIVE_LIST, ACTIVE_N = 0x8009AC48, 0x80097030
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
W_LOCK = 0x8001E0C4


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def car(s, i):
    raw = s.ram(CAR0 + i * CSZ, CSZ)
    return {"pos": struct.unpack_from("<3i", raw, 0x18), "dir": struct.unpack_from("<i", raw, 0xF8)[0] & 4095,
            "ws": struct.unpack_from("<i", raw, 0x104)[0], "locked": (raw[0x79], raw[0x7D], raw[0x81], raw[0x85]),
            "ctl": raw[3], "id": raw[0], "model": raw[2]}


def in_list(s, i):
    return any(_in_list(s, i) for _ in range(6))         # the list is rebuilt every frame: a read can land mid-build


def _in_list(s, i):
    n = s.word(ACTIVE_N)
    lst = struct.unpack("<%dI" % min(n, 26), s.ram(ACTIVE_LIST, 4 * min(n, 26))) if n else ()
    return any((a & 0x1FFFFFFF) == ((CAR0 + i * CSZ) & 0x1FFFFFFF) for a in lst)


def foot(s):
    return s.word(W_JOIN) == J_FOOT


def tap(s, *b, after=1.0, frames=3):
    bits = {"up": 0x1000, "triangle": 0x10, "cross": 0x40, "square": 0x80}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3.0:
        time.sleep(0.005)
    f0 = s.word(FC)
    while s.word(FC) < f0 + frames - 1 and time.time() - t < 3.0:
        time.sleep(0.005)
    s.release(); time.sleep(after)


def stop(s, limit=9000, secs=5.0):
    t = time.time()
    while abs(s32(s.word(CAR0 + 0x104))) > limit and time.time() - t < secs:
        ws = s32(s.word(CAR0 + 0x104))
        s.hold("square" if ws > 0 else "cross"); time.sleep(0.04); s.release(); time.sleep(0.03)


def watch(s, i, secs):
    """[(t, x, z, ws)] of car i for secs (game frames advance as they do)"""
    out, t0 = [], time.time()
    while time.time() - t0 < secs:
        c = car(s, i)
        out.append((time.time() - t0, c["pos"][0], c["pos"][2], c["ws"]))
        time.sleep(0.1)
    return out


def rest_check(s, i, label):
    tr = watch(s, i, 1.5 + REST)
    x0, z0 = tr[0][1], tr[0][2]
    roll = max(math.hypot(x - x0, z - z0) for _, x, z, _ in tr)
    late = [p for p in tr if p[0] >= tr[-1][0] - REST]
    creep = math.hypot(late[-1][1] - late[0][1], late[-1][2] - late[0][2])
    c = car(s, i)
    s.record("%s after leaving" % label, detail="rolled %d, last %.0f s moved %.0f, ws %d, locked %s, ctl %d, in list %s" % (
        roll, REST, creep, c["ws"], c["locked"], c["ctl"], in_list(s, i)))
    if LEFT:
        s.check("%s: in the physics (active list), AI control, all four wheels locked" % label,
                in_list(s, i) and c["ctl"] == 0 and c["locked"] == (LK, LK, LK, LK), "list %s ctl %d locked %s" % (in_list(s, i), c["ctl"], c["locked"]))
        s.check("%s: comes to rest and does not creep (last %.0f s: %.0f < 25)" % (label, REST, creep), creep < 25, "%.0f" % creep)
    return roll, creep


def ram(s, own):
    h = own["dir"] * 2 * math.pi / 4096                 # Driver 1 forward = (sin h, cos h)
    bx, bz = own["pos"][0] - 1500 * math.sin(h), own["pos"][2] - 1500 * math.cos(h)
    s.pose(int(bx), int(bz), h, settle=1.0)            # the taken car 1500 behind the own car, same heading
    o0 = car(s, 24)["pos"]
    s.record("taken car behind", detail="own car %s, taken car %s" % (o0, car(s, 0)["pos"]))
    s.hold("cross")
    worst, t0, held = 1e9, time.time(), True
    while time.time() - t0 < 4.0:                       # closest centre distance (nose to tail contact ~ 2 half lengths)
        if held and time.time() - t0 > 1.6:
            s.release(); held = False
        a, b = car(s, 0), car(s, 24)
        worst = min(worst, math.hypot(a["pos"][0] - b["pos"][0], a["pos"][2] - b["pos"][2]))
        time.sleep(0.05)
    o1 = car(s, 24)["pos"]
    pushed = math.hypot(o1[0] - o0[0], o1[2] - o0[2])
    s.record("rammed the own car", detail="closest centre distance %.0f, own car pushed %.0f" % (worst, pushed))
    if LEFT:
        s.check("the own car is solid to the player's next car (rammed from behind: pushed > 30, centres never closer than 300)",
                worst >= 300 and pushed > 30, "closest %.0f, pushed %.0f" % (worst, pushed))
    s.screenshot("rammed")


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY)
    time.sleep(2.0)
    lock0 = s.word(W_LOCK + 0x34)
    s.record("start", detail="lock word +0x34 %08x" % lock0)
    s.check("lock words original while no car is left", lock0 == 0xA2A20085, "%08x" % lock0)
    # 1. drive off, brake to the exit limit, get out while it still rolls
    s.hold("cross"); time.sleep(0.6); s.release()
    stop(s, limit=9000)
    ws_exit = s32(s.word(CAR0 + 0x104))
    tap(s, "up", "triangle", after=0.2)
    t_exit = time.time()
    while not foot(s) and time.time() - t_exit < 3.0:
        time.sleep(0.05)
    s.check("got out of the own car", foot(s), "ws at exit %d" % ws_exit)
    s.record("own car left", detail="wheel speed at the exit request %d" % ws_exit)
    roll, creep = rest_check(s, 24, "own car (car 24)")
    s.check("lock words written while a car is left" if LEFT else "lock words untouched (LEFTCAR=0)",
            (s.word(W_LOCK + 0x34) == 0x92AF0000) == LEFT, "%08x" % s.word(W_LOCK + 0x34))
    own = car(s, 24)
    s.screenshot("own_left")
    # 2. take a parked civilian set down beside Tanner (test aid '1') and steer into the own car
    tap(s, "triangle", after=1.8)
    if foot(s):
        s.check("took the car the test aid set down", False, "still on foot"); return
    own = car(s, 24)
    if RAM:
        ram(s, own)
    stop(s, limit=9000)
    # 3. get out of the taken car: it becomes an empty car too
    tap(s, "up", "triangle", after=0.3)
    t = time.time()
    while not foot(s) and time.time() - t < 3.0:
        time.sleep(0.05)
    p0 = car(s, 0)["pos"]                               # Tanner beside the car he left
    lc = sorted((math.hypot(car(s, i)["pos"][0] - p0[0], car(s, i)["pos"][2] - p0[2]), i) for i in range(1, 23)
                if s.ram(REC + 0x50 * (i - 1), 0x2C)[1] == 1 and struct.unpack_from("<i", s.ram(REC + 0x50 * (i - 1), 0x2C), 0x28)[0] == -1)
    lc = [i for d, i in lc[:1] if d < 900]
    s.record("left the taken car", detail="parked records %s" % lc)
    if lc:
        rest_check(s, lc[-1], "left taken car (car %d)" % lc[-1])
    # 4. own car beside Tanner (test aid '0'), get back in
    tap(s, "triangle", after=2.0)
    c0 = car(s, 0)
    s.check("back in the own car (driving, model 0)", not foot(s) and c0["model"] == 0, str(c0))
    if LEFT and lc:
        c = car(s, lc[-1])
        s.check("the left taken car stays an empty car (in the list, wheels locked)", in_list(s, lc[-1]) and c["locked"] == (LK, LK, LK, LK), str(c["locked"]))
    s.hold("cross"); time.sleep(1.0); s.release(); time.sleep(0.5)
    if not REPLAY:
        return
    f_rec = s.word(FC)
    s.quick_replay()                                  # C447 (#152): C442 lost-press safety (was start, 5 x down, cross, left, cross)
    s.wait_for(lambda: s.word(FC) < 100, 40, "replay restarted")
    s.wait_for(lambda: s.word(FC) > 30, 60, "replay running")      # #52: the reload can hold FC for > 2 s (was taken for the end)
    t = time.time(); last = 0; still = 0
    while time.time() - t < 150:
        f = s.word(FC)
        if f == last:
            still += 1
            if still > 40: break
        else:
            still = 0; last = f
        time.sleep(0.05)
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    runs, lastf, c204 = [[]], -1, [[]]
    for l in open(src, errors="replace"):
        if "C204 level start" in l:
            c204.append([])
        elif "C204 f" in l and "Tanner drawn" not in l:
            c204[-1].append(l.split("C204 ", 1)[1].strip())
        if "C190F " not in l:
            continue
        parts = l.split("C190F ", 1)[1].split()
        f = int(parts[0][1:])
        if f < lastf:
            runs.append([])
        lastf = f
        runs[-1].append((f, parts[1:]))
    runs = [r for r in runs if r]
    if len(runs) < 2:
        s.check("per-frame log has a live run and a replay", False, "%d runs" % len(runs)); return
    live, rep = dict(runs[-2]), dict(runs[-1])
    common = sorted(set(live) & set(rep))
    diff = [f for f in common if live[f] != rep[f]]
    s.check("replay bit-exact (every car at every frame)", not diff and len(common) > 0.9 * len(live),
            "frame %d differs" % diff[0] if diff else "%d frames" % len(common))
    c204 = [r for r in c204 if r]
    if len(c204) >= 2:
        lv, rp = c204[-2], c204[-1]
        n = min(len(lv), len(rp))
        s.check("C204 log lines live = replay", n > 5 and lv[:n] == rp[:n],
                "live %d, replay %d; first diff %s" % (len(lv), len(rp), next((i for i in range(n) if lv[i] != rp[i]), None)))
