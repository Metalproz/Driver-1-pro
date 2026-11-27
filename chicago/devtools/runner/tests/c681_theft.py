"""C681 (Infrastructure #237, CHI_C681=1): a car theft the cops see raises the felony meter (user rule beyond Driver 2; built
from Driver 2's CopsCanSeePlayer + NoteFelony values). Take a Ride CITY (default miami): get out of the own car;
(B) no cop in view (CopsCanSeePlayer 0x80097704 == 0 for 20 frames, every active cop > 13000 away): Tanner runs to the nearest
standing civilian car and takes it (c204_getin's door approach) -> the plugin's C681 line says 'see 0', felony stays < 20; get out;
(A) wait for an active cop slot, Tanner set down 700 beside the next standing civilian car (test aid CHI_C347_TEST 'tanner x z
look'), that cop car held across the car, 3200 in front of Tanner, facing him (CHI_C347_TEST 'car k x z dir frames'), CopsCanSeePlayer == 1 ->
he takes the car -> 'see 1', felony >= 659 (placid NoteFelony value). C681=0: (A) leaves the felony at 0.
Screenshots: B before / after, A before (cop in front) and 3 frames after the entry."""
import importlib.util, math, os, struct, time
from pathlib import Path

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("CHI_C204_TAKE", "1")
os.environ["CHI_C681"] = os.environ.get("C681", "1")
os.environ.pop("CHI_C204_TEST_BRING", None)
import tempfile
os.environ.setdefault("CHI_C347_TEST", str(Path(tempfile.gettempdir()) / ("c681_cmd_%d.txt" % os.getpid())))
CITY = os.environ.get("CITY", "miami")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FEL, SEE, KNOWN, CAR0 = 0x80097708, 0x80097704, 0x8009770C, 0x8009B0A4
_sp = importlib.util.spec_from_file_location("c204_getin_c681", str(Path(__file__).with_name("c204_getin.py")))
gi = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(gi)


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def cops(s):
    """active cop slots: (slot, car x, car z, car heading 0..4095)"""
    base = s.word(0x800933D4)
    if base < 0x80000000:
        base = 0x800C4E38
    out = []
    for k in range(24 if base != 0x800C4E38 else 4):
        a = base + k * 0x7A8
        if s.word(a + 0x78C) and not s.word(a + 0x798):
            cp = s.word(a + 0x7A4) | 0x80000000
            raw = s.ram(cp, 0x100)
            x, _, z = struct.unpack_from("<3i", raw, 0x18)
            out.append((k, x, z, struct.unpack_from("<i", raw, 0xF8)[0] & 4095))
    return out


def tanner_at(s, x, z, look):
    p = Path(os.environ["CHI_C347_TEST"])
    p.write_text("tanner %d %d %d\n" % (x, z, look & 4095))
    t = time.time()
    while p.exists() and time.time() - t < 5:
        time.sleep(0.05)
    gi.frames(s, 3)


def log_lines(s, key):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return [l for l in open(logs[-1], errors="replace").read().splitlines() if key in l] if logs else []


def hold_car(s, k, x, z, d, n):
    p = Path(os.environ["CHI_C347_TEST"])
    p.write_text("car %d %d %d %d %d\n" % (k, x, z, d & 4095, n))
    t = time.time()
    while p.exists() and time.time() - t < 5:
        time.sleep(0.05)


def enter_civ(s, label, exclude=()):
    tried = list(exclude)
    for _ in range(4):
        b = gi.civ_target(s, exclude=tried)
        for _ in range(3):
            if b:
                break
            gi.frames(s, 60); b = gi.civ_target(s, exclude=tried)
        if not b:
            break
        k = b[1]; tried.append(k)
        if gi.goto_door(s, k, "civ car %d (%s)" % (k, label)):
            gi.frames(s, 4)
            s.check("took a car (%s)" % label, True, "car %d" % k)
            return k
    s.check("took a car (%s)" % label, False, str(gi.car(s, 0)))
    return None


def c681_see(s):
    lg = log_lines(s, "C681 f")
    if not lg:
        return None, ""
    l = lg[-1].split("driver.personal: ", 1)[-1]
    return int(l.split(" see ")[1].split()[0]), l


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.5)
    s.record("game words", detail="cops on 0x80096770 %d, scale 0x8009894C %d" % (s.word(0x80096770), s32(s.word(0x8009894C))))
    gi.get_out(s, "own car")
    gi.frames(s, 10)
    # (B) out of the cops' view: a standing civilian car with every active cop > 13000 away, Tanner set down beside it
    t0, run_ok, kb0 = time.time(), 0, None
    while time.time() - t0 < 90 and run_ok < 20:
        bb = gi.civ_target(s)
        if bb:
            c = gi.car(s, bb[1])
            if not [q for q in cops(s) if math.hypot(q[1] - c["x"], q[2] - c["z"]) < 13000]:
                side = (c["h"] + 1024) & 4095
                sx, sz = math.sin(side * math.pi / 2048), math.cos(side * math.pi / 2048)
                tanner_at(s, int(c["x"] + sx * 700), int(c["z"] + sz * 700), (side + 2048) & 4095)
                run_ok = 0
                for _ in range(20):
                    run_ok = run_ok + 1 if s.word(SEE) == 0 else 0
                    gi.frames(s, 1)
                kb0 = bb[1]
                continue
        gi.frames(s, 30)
    s.check("B: no cop sees Tanner (20 frames) beside a standing car", run_ok >= 20, "see %d car %s" % (s.word(SEE), kb0))
    s.screenshot("b_before")
    f0 = s32(s.word(FEL)); kb = kb0 if kb0 and gi.goto_door(s, kb0, "civ car %d (B, unseen)" % kb0) else None
    gi.frames(s, 4)
    s.screenshot("b_after")
    fb = s32(s.word(FEL)); see, l = c681_see(s)
    s.check("B: unseen theft: plugin saw no cop (see 0), felony stays below 20", kb and (see == 0 if os.environ["CHI_C681"] == "1" else not l) and fb < 20, "%d -> %d, log %s" % (f0, fb, l))
    gi.get_out(s, "taken car")
    gi.frames(s, 10)
    # (A) in front of a cop
    t0, cp = time.time(), None
    while time.time() - t0 < 120 and not cp:
        c = cops(s)
        if c:
            cp = c[0]
            break
        gi.frames(s, 30)
    s.check("A: an active cop slot", cp is not None)
    if not cp:
        return
    k, cx, cz, ch = cp
    base = s.word(0x800933D4)
    base = base if base >= 0x80000000 else 0x800C4E38
    copcar = ((s.word(base + k * 0x7A8 + 0x7A4) | 0x80000000) - CAR0) // 0x18C
    b = gi.civ_target(s, exclude=[kb] if kb else [])
    for _ in range(4):
        if b:
            break
        gi.frames(s, 60); b = gi.civ_target(s, exclude=[kb] if kb else [])
    s.check("A: a standing civilian car", b is not None)
    if not b:
        return
    kc = b[1]; c = gi.car(s, kc)
    side = (c["h"] + 1024) & 4095
    sx, sz = math.sin(side * math.pi / 2048), math.cos(side * math.pi / 2048)
    tx, tz = int(c["x"] + sx * 700), int(c["z"] + sz * 700)
    tanner_at(s, tx, tz, (side + 2048) & 4095)          # facing the car's door
    px, pz = int(c["x"] - sx * 2500), int(c["z"] - sz * 2500)
    hold_car(s, copcar, px, pz, side, 900)               # the cop across the car, 3200 in front of Tanner, facing him
    gi.frames(s, 6)
    seen = 0
    for _ in range(20):
        seen = seen + 1 if s.word(SEE) else seen
        gi.frames(s, 1)
    s.record("A: cop slot %d (car %d) held 3200 in front of Tanner, across the car" % (k, copcar), detail="civ car %d %s, Tanner %d %d, cop %d %d, CopsCanSeePlayer %d / 20 frames, known %d" % (kc, c, tx, tz, px, pz, seen, s32(s.word(KNOWN))))
    s.screenshot("a_before")
    f0 = s32(s.word(FEL)); ka = gi.goto_door(s, kc, "civ car %d (A, in a cop's view)" % kc); gi.frames(s, 4)
    s.check("took a car (A, in a cop's view)", bool(ka) and not gi.foot(s), str(gi.car(s, 0)))
    fa = s32(s.word(FEL)); see, l = c681_see(s)
    for n in range(3):
        s.screenshot("a_after_%d" % n); gi.frames(s, 8)
    lg = log_lines(s, "C681")
    s.record("C681 log", detail=" || ".join(l.split("driver.personal: ", 1)[-1] for l in lg[-3:]))
    if os.environ["CHI_C681"] == "1":
        s.check("A: theft in view: plugin saw the cop (see 1), felony raised to >= 659", see == 1 and fa >= 659, "seen %d / 20, felony %d -> %d, log %s" % (seen, f0, fa, l))
    else:
        s.check("A (C681 off): felony unchanged by the theft", fa < 20 and not l, "seen %d / 20, felony %d -> %d" % (seen, f0, fa))
    s.check("alive", s.alive())
