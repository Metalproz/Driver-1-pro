"""C204 (g)/(i) (Infrastructure #37, CHI_C204_TRAFFIC=1): traffic and Tanner on foot, Driver 2's SetUpCivCollFlags /
CivControl rule. Take a Ride CITY (default chicago): get out, step into the driving lane and stand there WAIT seconds
(default 25): cars coming up brake and stop in front of him (no car drives through him), a car that was still driving
honks (horn to Tanner); then he steps to the door of the nearest stopped car and presses TRIANGLE: the car waits
(carPauseCnt 100 frames) so he gets in. Checks from RAM (cars stopped near Tanner) + the C204 / C129 log lines."""
import math, os, struct, time

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("CHI_C204_TAKE", "1")
os.environ.setdefault("CHI_C204_TRAFFIC", "1")
os.environ.pop("CHI_C204_TEST_BRING", None)
CITY = os.environ.get("CITY", "chicago")
WAIT = float(os.environ.get("WAIT", "25"))
SIDE = os.environ.get("SIDE", "right")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC, CAR0, CSZ, REC = 0x800970D8, 0x8009B0A4, 0x18C, 0x80098950
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def car(s, i):
    raw = s.ram(CAR0 + i * CSZ, 0x110)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    return dict(x=x, z=z, h=struct.unpack_from("<i", raw, 0xF8)[0] & 4095, ws=struct.unpack_from("<i", raw, 0x104)[0], model=raw[2])


def near_cars(s, r=1500):
    me = car(s, 0); out = []
    raw = s.ram(REC, 22 * 0x50)
    for i in range(22):
        if raw[i * 0x50 + 1] not in (2, 3, 10):
            continue
        c = car(s, i + 1)
        d = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
        if d < r:
            out.append((i + 1, int(d), c["ws"] >> 12, raw[i * 0x50 + 1]))
    return out


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
    s.check("got out", s.word(W_JOIN) == J_FOOT)
    # into the lane: turn across the street and step a few metres
    s.hold(SIDE); frames(s, 16); s.release()
    s.hold("cross"); frames(s, int(os.environ.get("STEP", "22"))); s.release(); frames(s, 4)
    s.hold("left" if SIDE == "right" else "right"); frames(s, 16); s.release()
    target = None
    if os.environ.get("MODE", "teleport") == "teleport":
        # test aid: Tanner set down ~2600 ahead of the nearest driving civilian car, on its line (the block's t.x / t.z;
        # the block address comes from the plugin log line 'C204 block'), then he stands still
        blk = None
        for _ in range(40):
            logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
            txt = open(logs[-1], errors="replace").read() if logs else ""
            ls = [l for l in txt.splitlines() if "C204 block at" in l]
            if ls:
                blk = int(ls[-1].split("C204 block at ")[1].split()[0], 16); break
            time.sleep(0.25)
        s.record("block", detail=hex(blk or 0))
        for attempt in range(30):
            me = car(s, 0); raw = s.ram(REC, 22 * 0x50); best = None
            for i in range(22):
                if raw[i * 0x50 + 1] not in (2, 3, 10) or not 2 <= (raw[i * 0x50 + 0x10] & 7) <= 5:
                    continue
                c = car(s, i + 1)
                d = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
                if (c["ws"] >> 12) > 40 and d < 12000 and (best is None or d < best[0]):
                    best = (d, i + 1, c)
            if best and blk:
                c = best[2]; a = c["h"] * math.pi / 2048
                tx, tz = int(c["x"] + math.sin(a) * 2600), int(c["z"] + math.cos(a) * 2600)
                s.poke32(blk + 60, tx & 0xFFFFFFFF); s.poke32(blk + 68, tz & 0xFFFFFFFF)
                s.record("Tanner set down in front of car %d" % best[1], detail="car %s -> tanner %d %d" % (c, tx, tz))
                target = best[1]
                break
            frames(s, 15)
    t0 = time.time(); seen = {}; trace = []; ttrace = []
    while time.time() - t0 < WAIT:
        for k, d, sp, st in near_cars(s):
            trace.append((s.word(FC), k, d, sp))
            m = seen.setdefault(k, [d, 99, st])
            m[0] = min(m[0], d)
            if d < 1500 and abs(sp) <= 1:
                m[1] = min(m[1], d)
        if target:
            me, c = car(s, 0), car(s, target)
            ttrace.append((int(math.hypot(c["x"] - me["x"], c["z"] - me["z"])), c["ws"] >> 12, s.ram(REC + 0x50 * (target - 1) + 1, 1)[0]))
        frames(s, 15)
    s.record("target trace (dist, speed, state)", detail=str(ttrace))
    s.screenshot("1_blocking")
    s.record("cars near Tanner", detail=str({k: v for k, v in seen.items()}))
    stopped = [k for k, v in seen.items() if v[1] < 99]
    s.record("stopped in front of Tanner", detail=str(stopped))
    s.record("trace (frame, car, dist, speed)", detail=str([t for t in trace if t[2] < 1600][:80]))
    log = open(sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)[-1], errors="replace").read() \
        if (s.copy_dir / "dev" / "logs").exists() else ""
    brakes = [l.split("C204 ", 1)[1] for l in log.splitlines() if "brakes for Tanner" in l]
    s.record("brake log", detail="%d: %s" % (len(brakes), brakes[:6]))
    s.check("no car drove through Tanner (min distance %s)" % min([v[0] for v in seen.values()] or [9999]),
            all(v[0] > 150 for v in seen.values()))
    stopped_now = [k for k, d, sp, st in near_cars(s, 2500) if abs(sp) <= 2]
    if stopped_now and os.environ.get("GETIN", "1") == "1":
        import importlib.util
        from pathlib import Path
        sp_ = importlib.util.spec_from_file_location("c204_getin_mod", str(Path(__file__).with_name("c204_getin.py")))
        gi = importlib.util.module_from_spec(sp_); sp_.loader.exec_module(gi)
        k = stopped_now[0]
        ok = gi.goto_door(s, k, "stopped car %d" % k, secs=20.0)
        s.screenshot("2_getin")
        s.check("got into the car that stopped for Tanner (car %d)" % k, ok and s.word(W_JOIN) != J_FOOT, str(car(s, 0)))
    s.check("alive", s.alive())
