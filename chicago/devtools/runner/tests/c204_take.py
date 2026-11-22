"""C204 stage 1b (Infrastructure #32): getting into any car (CHI_C204_TAKE=1) in Take a Ride CITY (default miami).
Get out of the own car, run, TRIANGLE: the test aid CHI_C204_TEST_BRING sets the nearest traffic car down beside Tanner
('2' = it keeps its driver: Driver 2's 'Hey!' + the driver walking off), Tanner takes it; drive, get out (it stays parked
in a traffic record); run, take a second car ('1' = parked / empty: no 'Hey!'); get out; bring the own car ('0') and get
back in. Checks per step: code words (DrawCar geometry = taken model, back to Driver 1's), car 0's model byte, the taken
record left traffic / the left car parked, felony 0 in a taken civilian car. Then (REPLAY=1) a Quick Replay compared
frame by frame (CHI_C190_FLOG) + the C204 log lines live = replay. TAKE=0: the same presses with CHI_C204_TAKE=0 (1a:
only the own car is enterable; the aid still sets cars down, nothing is taken)."""
import glob, math, os, re, struct, time

os.environ.setdefault("CHI_C190_FLOG", "1")
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
TAKE = os.environ.get("TAKE", "1") != "0"
os.environ["CHI_C204_TAKE"] = "1" if TAKE else "0"
os.environ.setdefault("CHI_C204_TEST_BRING", "210" if TAKE else "20")
CITY = os.environ.get("CITY", "miami")
REPLAY = os.environ.get("REPLAY", "1") != "0"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CAR0, REC = 0x8009B0A4, 0x80098950
W_JOIN, J_FOOT, J_ORIG = 0x80023244, 0x08008C9E, 0x0C007FC9
W_GEOM, G_ORIG = 0x8003A970, 0x02809821


def car(s, i):
    raw = s.ram(CAR0 + i * 0x18C, 0x30)
    return {"model": raw[2], "pos": struct.unpack_from("<3i", raw, 0x18)}


def recs(s):
    raw = s.ram(REC, 24 * 0x50)
    return [(i, raw[i * 0x50 + 1], raw[i * 0x50 + 0x10] & 7) for i in range(24)]


def dents(s, k, m):
    """max |dent vertex - clean model vertex| of car k drawn as model m (spikes = wrong model's vertices)"""
    mdl = s.word(0x800A1AB0 + 4 * m)
    n = struct.unpack("<H", s.ram(mdl + 0xC, 2))[0]
    vp = s.word(mdl + 0x10)
    clean = s.ram(vp, 8 * n)
    dent = s.ram(0x800B09BC + 0x400 * k, 8 * n)
    dev = 0
    for i in range(n):
        a = struct.unpack_from("<3h", clean, 8 * i); b = struct.unpack_from("<3h", dent, 8 * i)
        dev = max(dev, max(abs(a[j] - b[j]) for j in range(3)))
    return n, dev


SFX = 0x800BCA74
D2 = CITY in ("chicago", "havana", "vegas", "rio")


def sfx(s, slot):
    return s.word(SFX + 16 * slot)


def state(s):
    g = s.word(W_GEOM)
    return {"foot": s.word(W_JOIN) == J_FOOT, "geom": g, "taken_m": (g & 0xFFFF) if g >> 16 == 0x2413 else 0,
            "car0": car(s, 0), "felony": s.word(0x80097708), "rec23": recs(s)[23][1],
            "damage": struct.unpack("<h", s.ram(CAR0 + 0x17C, 2))[0]}


def tap(s, *b, hold=0.25, after=1.0, frames=3):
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


def wheel_speed(s):
    v = s.word(CAR0 + 0x104)
    return v - (1 << 32) if v >> 31 else v


def stop(s, limit=9000, secs=5.0):
    """brake (handbrake = TRIANGLE would be 'get in' on foot; in the car SQUARE brakes / reverses) until nearly still"""
    t = time.time()
    while abs(wheel_speed(s)) > limit and time.time() - t < secs:
        s.hold("square" if wheel_speed(s) > 0 else "cross"); time.sleep(0.04); s.release(); time.sleep(0.03)
    time.sleep(0.3)


def get_out(s, label):
    stop(s)
    p0 = car(s, 0)["pos"]
    tap(s, "up", "triangle", after=1.6)
    st = state(s)
    s.record("got out (%s)" % label, detail=str(st))
    return st, p0


def run_for(s, secs):
    s.hold("cross"); time.sleep(secs); s.release(); time.sleep(0.4)


def take(s, label, want_hey):
    r0 = {i: (st, m) for i, st, m in recs(s)}
    tap(s, "triangle", hold=0.15, after=1.6)
    st = state(s)
    s.record("TRIANGLE (%s)" % label, detail=str(st))
    if not TAKE:
        s.check("option off: no traffic car taken (%s)" % label, st["foot"] and st["geom"] == G_ORIG, str(st))
        return st
    m = st["car0"]["model"]
    p = st["car0"]["pos"]
    dup = [i for i, sti, mi in recs(s)[:22] if sti and math.hypot(car(s, i + 1)["pos"][0] - p[0], car(s, i + 1)["pos"][2] - p[2]) < 300]
    s.check("took a traffic car (%s): driving, DrawCar geometry = its model %d, no traffic twin left at its place" % (label, m),
            not st["foot"] and st["taken_m"] == m and 2 <= m <= 5 and not dup, "%s twins %s" % (st, dup))
    if 2 <= m <= 5:
        n, dev = dents(s, 0, m)
        s.check("car 0's vertices = model %d's (%d vertices, max deviation %d)" % (m, n, dev), n > 0 and dev < 400, str(dev))
    s.check("felony 0 in the taken civilian car (%s)" % label, st["felony"] == 0, str(st["felony"]))
    if D2:
        civ = {sfx(s, k): k for k in (20, 16, 18, 22)}
        s.check("engine voice on the model's resident sample (slot 1 = civilian slot %s)" % civ.get(sfx(s, 1)),
                sfx(s, 1) in civ and sfx(s, 2) == sfx(s, civ[sfx(s, 1)] + 1), "%x" % sfx(s, 1))
    s.screenshot("taken_%s" % label)
    return st


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY)
    time.sleep(2.0)
    s.record("start", detail=str(state(s)))
    own_sfx = (sfx(s, 1), sfx(s, 2), sfx(s, 27))
    st, _ = get_out(s, "own car")
    s.check("got out of the own car (parked in record 23)", st["foot"] and st["rec23"] == 1, str(st))
    run_for(s, 1.5)
    st = take(s, "car with a driver", True)
    if TAKE and not st["foot"]:
        p0 = st["car0"]["pos"]
        s.hold("cross"); time.sleep(0.8); s.release(); time.sleep(0.3)
        s.screenshot("driving_taken")
        n, dev = dents(s, 0, st["car0"]["model"])
        s.record("after driving", detail="damage %d, vertices %d max deviation %d" % (
            struct.unpack("<h", s.ram(CAR0 + 0x17C, 2))[0], n, dev))
        s.check("dents stay on the taken model (max deviation %d < 400)" % dev, dev < 400, str(dev))
        stop(s)
        s.record("before getting out", detail="felony %d speed %d" % (s.word(0x80097708), s.word(CAR0 + 0x104)))
        p1 = car(s, 0)["pos"]
        d = math.hypot(p1[0] - p0[0], p1[2] - p0[2])
        s.check("drives the taken car (moved > 800)", d > 800, "moved %d" % d)
        m = st["car0"]["model"]
        st2, pl = get_out(s, "taken car")
        tp = st2["car0"]["pos"]                                     # Tanner beside the car he left
        parked = [i for i, sti, mi in recs(s)[:22] if sti == 1 and mi == m and
                  math.hypot(car(s, i + 1)["pos"][0] - tp[0], car(s, i + 1)["pos"][2] - tp[2]) < 900]
        near = sorted((math.hypot(car(s, i + 1)["pos"][0] - tp[0], car(s, i + 1)["pos"][2] - tp[2]), i, sti, mi) for i, sti, mi in recs(s)[:22] if sti)
        s.record("records near Tanner", detail=str([(int(d), i, sti, mi) for d, i, sti, mi in near[:4]]))
        s.check("got out: the taken car stays parked (traffic record, state 1, model %d), words back" % m,
                st2["foot"] and parked and st2["geom"] == G_ORIG and st2["car0"]["model"] == 0, "%s parked %s" % (st2, parked))
        run_for(s, 1.0)
        st = take(s, "parked car", False)
        if not st["foot"]:
            st2, _ = get_out(s, "second taken car")
            s.check("got out of the second taken car", st2["foot"] and st2["geom"] == G_ORIG, str(st2))
    # the own car (test aid '0' sets it down beside Tanner), get back in
    tap(s, "triangle", hold=0.15, after=1.6)
    st = state(s)
    s.record("TRIANGLE (own car)", detail=str(st))
    s.check("back in the own car (model 0, Driver 1's words, own engine / horn samples)", not st["foot"] and st["geom"] == G_ORIG and
            st["car0"]["model"] == 0 and st["rec23"] == 0 and (sfx(s, 1), sfx(s, 2), sfx(s, 27)) == own_sfx, str(st))
    s.screenshot("own_car")
    s.hold("cross"); time.sleep(1.5); s.release(); time.sleep(0.5)
    if not REPLAY:
        return
    f_rec = s.word(FC)
    s.quick_replay()                                  # C447 (#152): C442 lost-press safety (was start, 5 x down, cross, left, cross)
    s.wait_for(lambda: s.word(FC) < 100, 40, "replay restarted")
    t = time.time(); last = 0; still = 0
    while time.time() - t < 120:
        f = s.word(FC)
        if f == last:
            still += 1
            if still > 40: break
        else:
            still = 0; last = f
        time.sleep(0.05)
    s.screenshot("replay_end")
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    runs = [[]]; lastf = -1
    c204 = [[]]
    for l in open(src, errors="replace"):
        if "C204 level start" in l:
            c204.append([])
        elif "C204 f" in l and "Tanner drawn" not in l and " PEDLOG " not in l:
            # #83: Driver 1's pedestrians are not part of its replay determinism (a Restart / Quick Replay keeps the ped flag
            # 0x800970D0, so the replay's peds tick from frame 0, a fresh start's from frame 1; no car code reads peds): the
            # Driver 1 ped SLOT the pulled-out driver gets can differ, his walk does not
            c204[-1].append(re.sub(r"ped slot \d+", "ped slot *", l.split("C204 ", 1)[1].strip()))
        if "C190F " not in l: continue
        p = l.split("C190F ", 1)[1].split(); f = int(p[0][1:])
        if f < lastf: runs.append([])
        lastf = f; runs[-1].append((f, p))
    if len(runs) < 2:
        s.check("per-frame log has a live run and a replay", False, "%d runs" % len(runs)); return
    live, rep = dict(runs[-2]), dict(runs[-1])
    common = sorted(set(live) & set(rep))
    diff = [f for f in common if live[f][1:] != rep[f][1:]]
    det = ""
    if diff:
        a_, b_ = live[diff[0]], rep[diff[0]]
        det = "frame %d: player live %s replay %s" % (diff[0], a_[2:6], b_[2:6])
    s.record("replay vs live per frame", detail="%d common, %d differ %s" % (len(common), len(diff), det))
    s.check("replay bit-exact (every car at every frame)", not diff and len(common) > 0.9 * len(live), det or "%d frames" % len(common))
    s.check("replay reaches the recorded end", last >= f_rec - 30, "last %d recorded %d" % (last, f_rec))
    lv, rp = (c204[-2], c204[-1]) if len(c204) >= 3 else ([], [])
    n = min(len(lv), len(rp))
    s.check("C204 log lines live = replay", n > 5 and lv[:n] == rp[:n], "live %d lines, replay %d; first diff %s" % (
        len(lv), len(rp), next(((a, b) for a, b in zip(lv, rp) if a != b), None)))
    takes = [l for l in lv if " took car " in l]
    s.record("takes (live)", detail=" | ".join(takes))
