"""C204 round 3 after probe 42 (Infrastructure #43): n (lights after getting out), o (cop sight after a felony reset),
q (Tanner's sounds on their own channel), r (handbrake state on exit), p (car looks after swaps).
MODE=exit (default): Take a Ride CITY (chicago) at night with the car-list police car (CAR=1), siren on (R1), roll, hold the
  handbrake (TRIANGLE) and get out while still rolling (UP + TRIANGLE). Checks during / after the get-out animation: car 0's
  pose (= the car during the animation with CHI_C204_EXIT=1), siren word, player-cop flag, car 0's skid state, the skid
  voice; screenshots anim / out / away; then the own car back (test aid '0'): flag + siren toggle back.
MODE=cops: felony forced high for a while (Driver 1 widens the cop sight data), then get out: sight data back to Driver 1's
  low values (Driver 2 UpdateCopSightData) with CHI_C204_COPS=1.
MODE=sounds: get out, run past traffic, take a car with a driver ('Hey!'): every Tanner sound logged by the plugin is
  sampled on its voice a few frames later (still playing our sample = not stolen).
MODE=swaps: own -> civ (driver) -> civ (parked) -> own, screenshots after each swap and of traffic (contact sheet)."""
import glob, os, re, struct, time

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
for k in ("CHI_C204_TAKE", "CHI_C204_SND", "CHI_C204_TRAFFIC", "CHI_C204_CARFELONY"):
    os.environ.setdefault(k, "1")
MODE = os.environ.get("MODE", "exit")
CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT", "1" if MODE == "exit" else "0") == "1"
CAR = int(os.environ.get("CAR", "1" if MODE == "exit" else "0"))
if MODE == "exit":
    os.environ.setdefault("CHI_C204_TEST_BRING", "0")
elif MODE in ("sounds", "cam"):
    os.environ.setdefault("CHI_C204_TEST_BRING", "2")
elif MODE == "swaps":
    os.environ.setdefault("CHI_C204_TEST_BRING", "210")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
CAR0, CSZ = 0x8009B0A4, 0x18C
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
SIREN, COPFLAG, FELONY, SIGHT = 0x80097080, 0x80096840, 0x80097708, 0x80097758


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 15:
        time.sleep(0.005)


def car(s, i):
    raw = s.ram(CAR0 + i * CSZ, CSZ)
    return {"pos": struct.unpack_from("<3i", raw, 0x18), "ws": struct.unpack_from("<i", raw, 0x104)[0],
            "wheels": raw[0x78:0x88].hex(), "hb": struct.unpack_from("<i", raw, 0xFC)[0],
            "spin": struct.unpack_from("<i", raw, 0x100)[0], "slip": struct.unpack_from("<2i", raw, 0x10C)}


def voices(s):
    r = s.d.cmd("spu_voices")
    return r.get("voices", []) if isinstance(r, dict) else []


def foot(s):
    return s.word(W_JOIN) == J_FOOT


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return open(logs[-1] if logs else str(s.copy_dir / "run.log"), errors="replace").read()


def tap(s, *b, n=3):
    s.hold(*b); frames(s, n); s.release(); frames(s, 1)


def mode_exit(s):
    s.check("player cop flag set (police car)", s.word(COPFLAG) != 0, "%d" % s.word(COPFLAG))
    tap(s, "r1"); frames(s, 10)
    s.record("siren on", detail="0x80097080 %d" % s.word(SIREN))
    s.hold("cross"); frames(s, 45)
    s.hold("triangle"); t = time.time()
    while abs(s32(s.word(CAR0 + 0x104))) > 9000 and time.time() - t < 6:
        time.sleep(0.01)
    s.record("rolling with the handbrake", detail=str(car(s, 0)))
    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 4)
    c0, c24 = car(s, 0), car(s, 24)
    s.record("during the get-out animation", detail="car0 %s car24 %s siren %d flag %d" % (c0["pos"], c24["pos"], s.word(SIREN), s.word(COPFLAG)))
    s.screenshot("anim")
    s.release(); frames(s, 30)
    c0 = car(s, 0)
    v = {x.get("v"): x for x in voices(s) if x.get("v") in (3, 4)}
    s.record("out", detail="foot %s car0 %s siren %d flag %d voices %s" % (foot(s), c0, s.word(SIREN), s.word(COPFLAG), v))
    s.screenshot("out")
    s.check("on foot", foot(s))
    s.check("siren word off after getting out", s.word(SIREN) == 0, "%d" % s.word(SIREN))
    s.check("player-cop flag off on foot", s.word(COPFLAG) == 0, "%d" % s.word(COPFLAG))
    s.check("car 0 (Tanner) has no skid / handbrake state", c0["hb"] == 0 and c0["spin"] == 0 and set(c0["wheels"]) <= set("0"),
            str(c0))
    s.hold("cross"); frames(s, 30); s.release(); frames(s, 10)
    s.screenshot("away")
    s.record("away", detail="car0 %s car24 %s voices %s" % (car(s, 0)["pos"], car(s, 24), {x.get("v"): x for x in voices(s) if x.get("v") in (3, 4)}))
    tap(s, "triangle", n=4); frames(s, 60)                  # test aid '0': the own car beside Tanner, get in
    s.record("back in", detail="foot %s flag %d siren %d" % (foot(s), s.word(COPFLAG), s.word(SIREN)))
    s.check("back in the own police car: flag back, siren off", not foot(s) and s.word(COPFLAG) != 0 and s.word(SIREN) == 0)
    frames(s, 15); tap(s, "r1"); frames(s, 8)
    on = s.word(SIREN)
    v4 = [x for x in voices(s) if x.get("v") == 4]
    s.record("R1 again", detail="siren %d voice4 %s" % (on, v4))
    s.check("R1 toggles the siren again", on != 0, "%d" % on)
    tap(s, "r1")


def mode_cops(s):
    s.poke32(FELONY, 0x900)
    frames(s, 20)
    big = struct.unpack("<3h", s.ram(SIGHT, 6))
    s.record("felony high", detail="sight %s felony %d pursuit %d" % (big, s.word(FELONY), s32(s.word(0x8009770C))))
    s.poke32(FELONY, 0x200)
    frames(s, 10)
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
    low = struct.unpack("<3h", s.ram(SIGHT, 6))
    s.record("on foot", detail="foot %s sight %s felony %d" % (foot(s), low, s.word(FELONY)))
    s.check("on foot", foot(s))
    s.check("cop sight back to Driver 1's low values (4000, 12500, 512)", low == (4000, 12500, 512), str(low))


def mode_sounds(s):
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 30)
    samples = []
    for k in range(6):                                       # run, sample voices every 4 frames
        s.hold("cross"); frames(s, 4); samples.append((s.word(FC), voices(s)))
    s.release(); frames(s, 10)
    tap(s, "triangle", n=4)
    for k in range(10):
        frames(s, 3); samples.append((s.word(FC), voices(s)))
    frames(s, 40)
    txt = log_text(s)
    plays = [(f, sn, v, "") for f, sn, v in re.findall(r"C204 snd f(\d+) s(\d) voice (\d+)", txt)]
    s.record("plays", detail=str(plays[:30]))
    heard = 0
    for f, sn, v, a in plays:
        ok = any(int(x.get("v", -1)) == int(v) and x.get("active") for fc, vs in samples if 0 <= fc - int(f) <= 6 for x in vs)
        heard += ok
    s.record("voices sample", detail=str([(fc, [(x.get("v"), x.get("start"), x.get("active")) for x in vs if x.get("active")]) for fc, vs in samples[:3]]))
    s.record("heard", detail="%d of %d plays still on their voice in a sample 0..6 frames later" % (heard, len(plays)))
    s.check("Tanner sounds played (log)", len(plays) >= 3, str(len(plays)))
    s.check("'Hey!' played", any(sn == "5" for _, sn, _, _ in plays))


def stop(s, limit=6000, secs=6.0):
    t = time.time()
    while abs(s32(s.word(CAR0 + 0x104))) > limit and time.time() - t < secs:
        s.hold("square" if s32(s.word(CAR0 + 0x104)) > 0 else "cross"); frames(s, 2); s.release(); frames(s, 1)
    frames(s, 10)


def mode_swaps(s):
    shots = []
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
    s.hold("cross"); frames(s, 25); s.release(); frames(s, 5)
    for label in ("civ_driver", "civ_parked", "own"):
        tap(s, "triangle", n=4); frames(s, 60)
        s.record("in %s" % label, detail="foot %s model %d" % (foot(s), s.ram(CAR0 + 2, 1)[0]))
        s.hold("cross"); frames(s, 40); s.release(); frames(s, 20)
        s.screenshot("drive_%s" % label); shots.append(label)
        stop(s)
        if label != "own":
            s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
            s.screenshot("left_%s" % label)
            s.hold("cross"); frames(s, 25); s.release(); frames(s, 5)
    s.check("swapped", not foot(s))


def mode_cam(s):
    """the taken car in every camera view (Select cycles 0 -> 2 -> 1): the scenery / cars must keep their own palettes"""
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
    s.hold("cross"); frames(s, 25); s.release(); frames(s, 5)
    tap(s, "triangle", n=4); frames(s, 60)
    s.check("in a taken car", not foot(s) and s.ram(CAR0 + 2, 1)[0] != 0, "model %d" % s.ram(CAR0 + 2, 1)[0])
    for k in range(3):
        s.hold("cross"); frames(s, 20); s.release(); frames(s, 5)
        s.screenshot("view%d_%d" % (k, s.ram(0x80096897, 1)[0]))
        s.record("view %d" % k, detail="camera mode %d palette word %d" % (s.ram(0x80096897, 1)[0], s.word(0x80096990)))
        tap(s, "select", n=3); frames(s, 20)


def mode_park(s):
    """(u) the own car left in the lane; Driver 2-driven traffic (C129) must brake / go round instead of ramming it"""
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
    s.hold("left"); frames(s, 12); s.hold("cross"); frames(s, 30); s.release(); frames(s, 5)
    # test aid: the own car set down 2600 ahead of the nearest Driver 2-driven car (record state 10), in its lane
    best = None
    me = car(s, 0)["pos"]
    for i in range(1, 23):
        if s.ram(0x80098950 + (i - 1) * 0x50 + 1, 1)[0] != 10:
            continue
        raw = s.ram(CAR0 + i * CSZ, CSZ)
        q = struct.unpack_from("<3i", raw, 0x18)
        d = (q[0] - me[0]) ** 2 + (q[2] - me[2]) ** 2
        if best is None or d < best[0]:
            best = (d, i, raw)
    if best:
        _, i, raw = best
        q = struct.unpack_from("<3i", raw, 0x18)
        h = struct.unpack_from("<i", raw, 0xF8)[0] & 4095
        import math
        a = h * 2 * math.pi / 4096
        x, z = int(q[0] + 2600 * math.sin(a)), int(q[2] + 2600 * math.cos(a))
        b = CAR0 + 24 * CSZ
        for off, v in ((0x18, x), (0x1C, q[1]), (0x20, z), (0x24, x << 4), (0x28, q[1] << 4), (0x2C, z << 4), (0xC8, x),
                       (0xCC, struct.unpack_from("<i", raw, 0xCC)[0]), (0xD0, z)):
            s.poke32(b + off, v)
        s.record("own car set down", detail="2600 ahead of traffic car %d (heading %d)" % (i, h))
    frames(s, 5)
    p0 = car(s, 24)["pos"]
    near, moved, hits = 1 << 30, 0, 0
    for k in range(int(os.environ.get("SAMPLES", "120"))):
        frames(s, 10)
        p = car(s, 24)["pos"]
        d = max(abs(p[0] - p0[0]), abs(p[2] - p0[2]))
        moved = max(moved, d)
        raw = s.ram(CAR0, 23 * CSZ)
        for i in range(1, 23):
            st = s.ram(0x80098950 + (i - 1) * 0x50 + 1, 1)[0]
            if not st:
                continue
            q = struct.unpack_from("<3i", raw, i * CSZ + 0x18)
            dd = int(((q[0] - p[0]) ** 2 + (q[2] - p[2]) ** 2) ** 0.5)
            if dd < near:
                near = dd
            if dd < 450:
                hits += 1
    s.record("own parked car vs traffic", detail="closest traffic centre %d, own car pushed %d, samples < 450: %d" % (near, moved, hits))
    s.check("traffic never rams the own parked car (pushed < 60)", moved < 60, "pushed %d closest %d" % (moved, near))


def run(s):
    path = "take_a_ride/%s" % CITY + ("/night" if NIGHT else "") + ("/car=%d" % CAR if CAR else "")
    s.menu(path); s.wait_world(what=CITY); time.sleep(2.0)
    {"exit": mode_exit, "cops": mode_cops, "sounds": mode_sounds, "swaps": mode_swaps, "cam": mode_cam, "park": mode_park}[MODE](s)
    txt = log_text(s)
    for pat in ("C204 f\\d+ getting out[^\\n]*", "C204 f\\d+ exit request[^\\n]*", "C204[^\\n]*(lights|siren|cop sight|snd)[^\\n]*"):
        m = re.findall(pat, txt)
        if m:
            s.record("log %s" % pat[:20], detail=" | ".join(x if isinstance(x, str) else str(x) for x in m[:4]))
    s.check("alive", s.alive())
