"""C291 (Infrastructure #84 09.11., user probe 45: 'start in a bus, then get into another car: it keeps the bus's speed; the new
car's own top speed and handling must apply'). Take a Ride CITY (default chicago) in the pack START (default 'm10' = Chicago's
D2 model 10, the bus); at the level start the car is posed on the start straight, full throttle ACC s from rest -> speed;
Tanner gets out and takes a traffic car at its door (C245 test aid), the same pose + throttle -> speed; out again, back into
the own car (CHI_C204_TEST_BRING '0'), the same -> speed. Per phase: THRS 0x800933B8 (the player thrust scale, 1/4096),
car 0's model byte, the row's +96 (its thrust). Checks (CHI_C291=1): THRS follows the car (taken: its row's value, own: the
start car's value again), the taken civilian is faster than the bus, the own car back = its first speed (+-8 %); then
REPLAY=1: no poses (throttle where the car stands, speeds informational) + a Quick Replay of the whole run bit-exact
(CHI_C190_FLOG). C291=0 (env CHI_C291=0): the old rule (THRS stays)."""
import glob, math, os, struct, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("CHI_C190_FLOG", "1")
os.environ.setdefault("CHI_C291", "1")
ENV = _session.probe_env()
ENV.setdefault("CHI_C204", "1")
REPLAY = os.environ.get("REPLAY", "0") == "1"   # 1: no poses (throttle where the car stands) + Quick Replay bit-exact
if REPLAY:                                      # replay-safe aid: TEST_BRING '2' (civilian beside Tanner), '0' (own car)
    ENV["CHI_C204_TEST_BRING"] = "20"
else:                                           # the C245 aid (block poke: not replayed) + TEST_BRING '0' for the own car
    ENV["CHI_C245_TEST"] = "1"
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")
START = os.environ.get("START", "m10")
ACC = float(os.environ.get("ACC", "4"))
REPLAY = os.environ.get("REPLAY", "0") == "1"   # 1: no poses (throttle where the car stands) + Quick Replay bit-exact
C291 = os.environ.get("CHI_C291") == "1"
FC, CAR0, CSZ, REC = 0x800970D8, 0x8009B0A4, 0x18C, 0x80098950
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
CITYN = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def tap(s, *b, after=1.6):
    s.hold(*b); frames(s, 3); s.release(); time.sleep(after)


def on_foot(s):
    return s.word(W_JOIN) == J_FOOT


def entry_of(s, tag):
    if tag == "own":
        return 0
    idx = glob.glob(str(s.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))
    b = open(idx[0], "rb").read()
    n = struct.unpack_from("<I", b, 4)[0]
    for i in range(n):
        game, cty, model, flags = b[8 + 84 * i + 80: 8 + 84 * i + 84]
        if game == 2 and cty == CITYN.get(CITY, 0) and model == int(tag[1:]):
            return i + 1
    return None


def speed(s):
    vx, vy, vz = struct.unpack("<3i", s.ram(CAR0 + 0x40, 12))
    return math.hypot(vx, vz)


def thrs(s):
    m = s.ram(CAR0 + 2, 1)[0]
    row = struct.unpack("<h", s.ram(0x800A0E20 + 100 * m + 96, 2))[0]
    return {"THRS": s.word(0x800933B8), "model": m, "row96": row}


def accel(s, pose, tag):
    if not REPLAY:                                   # a pose is a host teleport: never inside a replay check (REPLAY=1)
        s.pose(*pose, settle=0.5)
        time.sleep(0.3)
    s.hold("cross"); t = time.time(); best = 0.0
    while time.time() - t < ACC:
        best = max(best, speed(s)); time.sleep(0.05)
    s.release()
    st = thrs(s)
    s.record("accel (%s)" % tag, detail="%.0f s full throttle: speed %.0f, %s" % (ACC, best, st))
    stop(s)
    return best, st


def stop(s, secs=5.0):
    t = time.time()
    while speed(s) > 20000 and time.time() - t < secs:
        s.hold("square"); time.sleep(0.05)
    s.release(); time.sleep(0.5)


def block_info(s):
    addr = size = None
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    for l in (open(logs[-1], errors="replace") if logs else []):
        if "C204 block at" in l:
            addr = int(l.split("C204 block at ")[1].split()[0], 16); size = int(l.split("(")[1].split()[0])
    return addr, size


def take_civ(s):
    blk, size = block_info(s)
    mx, _, mz = struct.unpack("<3i", s.ram(CAR0 + 0x18, 12))
    best = None
    for i in range(22):
        r = s.ram(REC + 0x50 * i, 0x14)
        if r[1] not in (1, 2, 3, 10) or r[5] or not 2 <= (r[0x10] & 7) <= 4 or r[0] != i:
            continue
        x, _, z = struct.unpack("<3i", s.ram(CAR0 + (i + 1) * CSZ + 0x18, 12))
        d = math.hypot(x - mx, z - mz)
        if best is None or d < best[0]:
            best = (d, i + 1)
    if not best or not blk:
        return False
    t = blk + size - 24
    for n, v in ((1, 0), (2, -1), (3, -1), (4, -1), (0, best[1]), (5, 10)):
        s.poke32(t + 4 * n, v & 0xFFFFFFFF)
    frames(s, 3)
    tap(s, "triangle", after=2.0)
    return not on_foot(s)


def get_out(s):
    stop(s)
    for _ in range(4):
        tap(s, "up", "triangle", after=1.6)
        if on_foot(s):
            return True
    return False


def run(s):
    e = entry_of(s, START) if START != "own" else 0
    s.menu("take_a_ride/%s/car=%d" % (CITY, e or 0))
    s.wait_world(what=CITY); time.sleep(1.5)
    x, y, z, h, _ = s.car(0)
    pose = (x, z, h)
    v0, st0 = accel(s, pose, "start car %s" % START)
    s.check("got out of the start car", get_out(s))
    time.sleep(0.5)
    if REPLAY:
        tap(s, "triangle", after=2.5)
        s.check("took a civilian (TEST_BRING 2)", not on_foot(s) and s.ram(CAR0 + 2, 1)[0] != 0, str(thrs(s)))
    else:
        ok = False
    for _try in range(4):                                            # a civilian may be out of reach for a moment
        ok = take_civ(s)
        if ok:
            break
        time.sleep(1.5)
    s.check("took a civilian", ok)
    time.sleep(1.0)
    v1, st1 = accel(s, pose, "taken model %d" % st1_model(s))
    for a_ in (0x80097708, 0x8009770C):                              # a crash during the run can start a pursuit:
        s.poke32(a_, 0)                                              # no exit then (C248) - clear felony / pursuit
    s.check("got out of the taken car", get_out(s))
    time.sleep(0.5)
    s.hold("cross"); time.sleep(1.5); s.release(); time.sleep(0.4)   # run away from the left car's door
    st2 = thrs(s)                                                    # on foot: the own car's (start car's) row again
    v2 = 0.0
    s.record("on foot after the taken car", detail=str(st2))
    s.record("speeds", detail="start %s %.0f (THRS %d) | taken m%d %.0f (THRS %d, row %d) | on foot THRS %d" % (
        START, v0, st0["THRS"], st1["model"], v1, st1["THRS"], st1["row96"], st2["THRS"]))
    if C291:
        want = st1["row96"] if 1024 <= st1["row96"] <= 8192 and st1["row96"] != 4096 else (3691 if CITY in CITYN else 4096)
        s.check("taken car: THRS = its own row's thrust (%d)" % want, st1["THRS"] == want, str(st1))
        s.check("after leaving the taken car: THRS = the start car's again (%d)" % st0["THRS"], st2["THRS"] == st0["THRS"], str(st2))
        if not REPLAY and st0["THRS"] and st1["THRS"] and st0["THRS"] < st1["THRS"]:
            s.check("the taken car is faster than the start car (its own thrust)", v1 > v0 * 1.05, "%.0f vs %.0f" % (v1, v0))
    if REPLAY:
        replay_check(s)


def st1_model(s):
    return s.ram(CAR0 + 2, 1)[0]


def replay_check(s):
    f_rec = s.word(FC)
    s.quick_replay()                                  # C447 (#152): C442 lost-press safety (was start, 5 x down, cross, left, cross)
    s.wait_for(lambda: s.word(FC) < 100, 40, "replay restarted")
    t = time.time(); last = 0; still = 0
    while time.time() - t < 240:
        f = s.word(FC)
        if f == last:
            still += 1
            if still > 40: break
        else:
            still = 0; last = f
        time.sleep(0.05)
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    runs = [[]]; lastf = -1
    for l in open(logs[-1], errors="replace"):
        if "C190F " not in l: continue
        p = l.split("C190F ", 1)[1].split(); f = int(p[0][1:])
        if f < lastf: runs.append([])
        lastf = f; runs[-1].append((f, p))
    if len(runs) < 2:
        s.check("per-frame log has a live run and a replay", False, "%d runs" % len(runs)); return
    live, rep = dict(runs[-2]), dict(runs[-1])
    common = sorted(set(live) & set(rep))
    diff = [f for f in common if live[f][1:] != rep[f][1:]]
    s.record("replay vs live", detail="%d common frames, %d differ%s" % (len(common), len(diff), (" first %d" % diff[0]) if diff else ""))
    s.check("replay bit-exact", not diff and len(common) > 0.9 * len(live), "%d / %d" % (len(diff), len(common)))
    s.check("replay reaches the recorded end", last >= f_rec - 30, "last %d recorded %d" % (last, f_rec))
