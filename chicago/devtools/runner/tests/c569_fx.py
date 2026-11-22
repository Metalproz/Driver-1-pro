"""C569-C573 cheats in action (Infrastructure #191 20.11.): Take a Ride CITY (default chicago), the cheat bits of SPD2 0x800933CC
poked live (0x04 HIGH GRAVITY, 0x08 HANDLING, 0x10 CHAOS, 0x20 DENSE TRAFFIC; the runtime switches CHI_C569..C573 = 1 come with
the session env). MODE:
  gravity  - the car dropped DROP (6000) above the start, vy per game frame sampled while airborne (like c267_gravity) with the
             bit off and on: ratio on / off must be 1.5 (+-3 %); GD word 0x800939E0 recorded.
  handling - from the start: SECS_A straight, then full right + throttle SECS_T; per game frame the player's speed and velocity
             heading -> mean lateral acceleration (|v x dv| / |v|) over the turn, bit off / on (REPS each, the car posed back
             to the start between runs). Pass: on / off >= 1.2 (grip x 1.5 where the turn is grip-limited).
  chaos    - CHI_C569_LOG=1 lines 'C569 f.. chaos car ..' over SECS (20) with the player parked: one fling per PERIOD frames,
             flung cars' speed / height sampled (none below the road by > 2500 or off the map); SHOTS frames of the flung car
             (CHI_C569_NEAR=1 for the proof: the nearest candidate).
  dense    - SECS (60) of driving along the start heading with the bit off, then on: live AI records (state != 0) sampled every
             0.5 s; mean / max off vs on recorded (check: on mean > off mean in a Driver 2 city)."""
import glob, math, os, time
from pathlib import Path
from PIL import Image
from runner import session as _session

_E = os.environ
MODE = _E.get("MODE", "gravity")
CITY = _E.get("CITY", "chicago")
CAR = int(_E.get("CAR", "0"))
ENV = dict(_session.probe_env(), **{"CHI_C569": "1", "CHI_C570": "1", "CHI_C571": "1", "CHI_C572": "1", "CHI_C573": "1",
                                       "CHI_C569_LOG": "1"})
SESSION = dict(day=_E.get("DAY", "var_m55_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m55_chi_night.lev"), s4=True,
               dev_mode=True, env=ENV)
SPD2, CARS, REC = 0x800933CC, 0x8009B0A4, 0x80098950
D2 = CITY in ("chicago", "havana", "vegas", "rio")


def sgn(v): return v - (1 << 32) if v >> 31 else v


def setbits(s, b):
    s.poke32(SPD2, (s.word(SPD2) & ~0x3C) | b)
    time.sleep(0.3)


def fall(s, x, y, z, h, drop):
    s.pose(x, z, h, y=y + drop, ground=False)
    pts, t0 = [], time.time()
    while time.time() - t0 < 1.2:
        fc, vy, cy = s.word(0x800970D8), sgn(s.word(CARS + 0x44)), sgn(s.word(CARS + 0x1C))
        if not pts or fc != pts[-1][0]:
            pts.append((fc, vy, cy))
        time.sleep(0.02)
    mv = [p for p in pts if p[1] != 0 and p[2] > y + 300]
    r = sorted((b[1] - a[1]) / float(b[0] - a[0]) for a, b in zip(mv, mv[1:]) if b[0] > a[0])
    time.sleep(1.5)
    return (r[len(r) // 2] if r else None), len(mv)


def run_gravity(s):
    x, y, z, h, _ = s.car(0)
    drop = int(_E.get("DROP", "6000"))
    res = {}
    for name, b in (("off", 0), ("high", 4), ("off2", 0), ("high2", 4)):
        setbits(s, b)
        g, n = fall(s, x, y, z, h, drop)
        res[name] = g
        s.record("fall %s" % name, detail="GD %d, g %s per frame (%d samples)" % (sgn(s.word(0x800939E0)), g, n))
    for a, b in (("off", "high"), ("off2", "high2")):
        if res[a] and res[b]:
            s.check("HIGH GRAVITY = 1.5 x gravity (%s / %s)" % (b, a), abs(res[b] / res[a] - 1.5) < 0.045, "%.4f" % (res[b] / res[a]))
    if _E.get("SHOTS") == "1":                               # proof frames: the same drop off / high
        for name, b in (("off", 0), ("high", 4)):
            setbits(s, b)
            s.pose(x, z, h, y=y + drop, ground=False)
            for k in range(4):
                s.screenshot("drop_%s_%d" % (name, k)); time.sleep(0.12)
            time.sleep(1.5)
    setbits(s, 0)
    s.screenshot("landed")


def turn(s, x, y, z, h, a_s, t_s):
    s.pose(x, z, h, y=y)
    s.drive(a_s, h)
    s.hold("cross", "right")
    smp, t0 = [], time.time()
    while time.time() - t0 < t_s:
        fc = s.word(0x800970D8)
        raw = s.ram(CARS + 0x18, 0x34)
        vx, vz = sgn(int.from_bytes(raw[0x28:0x2C], "little")), sgn(int.from_bytes(raw[0x30:0x34], "little"))
        if not smp or fc != smp[-1][0]:
            smp.append((fc, vx, vz))
        time.sleep(0.01)
    s.release()
    acc = []
    for a, b in zip(smp, smp[1:]):
        df = b[0] - a[0]
        if df <= 0: continue
        sp = math.hypot(a[1], a[2])
        if sp < 2000: continue
        cr = (a[1] * b[2] - a[2] * b[1]) / sp            # |v x v'| / |v| = the velocity change across the direction
        acc.append(abs(cr) / sp / df)
    acc = acc[len(acc) // 3:]                            # the steady part of the turn
    dmg = s.car(0)[4]
    return (sum(acc) / len(acc) if acc else 0.0), len(acc), dmg


def run_handling(s):
    x, y, z, h, _ = s.car(0)
    a_s, t_s, reps = float(_E.get("SECS_A", "2.0")), float(_E.get("SECS_T", "2.5")), int(_E.get("REPS", "2"))
    out = {"off": [], "on": []}
    for k in range(reps):
        for name, b in (("off", 0), ("on", 8)):
            setbits(s, b)
            w, n, dmg = turn(s, x, y, z, h, a_s, t_s)
            out[name].append(w)
            s.record("turn %s %d" % (name, k), detail="turn rate %.5f rad / frame (%d samples), damage %d" % (w, n, dmg))
            if k == 0: s.screenshot("turn_%s" % name)
    off = sum(out["off"]) / len(out["off"]); on = sum(out["on"]) / len(out["on"])
    s.check("HANDLING: turn rate on / off >= 1.2", off > 0 and on / off >= 1.2, "off %.5f on %.5f ratio %.3f" % (off, on, on / off if off else 0))
    setbits(s, 0)


def slide(s, x, y, z, h, v, shots=None):
    """posed at rest, then a sideways velocity v poked: how far the car slides sideways until it stops (tyre grip; the
    distance ~ v^2 / 2a, so grip x 1.5 -> distance / 1.5); host sampling cannot catch per-frame decelerations reliably"""
    s.pose(x, z, h, y=y)
    time.sleep(0.5)
    x0, _y0, z0, _h0, _d = s.car(0)
    rx, rz = math.cos(h), -math.sin(h)
    s.poke32(CARS + 0x40, int(rx * v)); s.poke32(CARS + 0x48, int(rz * v))
    if shots:
        for k, dt in enumerate((0.2, 0.4, 0.8)):
            time.sleep(dt); s.screenshot("%s_%d" % (shots, k))
        time.sleep(1.1)
    else:
        time.sleep(2.5)
    x1, _y1, z1, _h1, _d1 = s.car(0)
    return (x1 - x0) * rx + (z1 - z0) * rz, 1


def run_slide(s):
    x, y, z, h, _ = s.car(0)
    s.record("player car", detail="id %d controlType +0x12E %d, StepOneCar 0x8001E300 %08X" % (s.ram(CARS, 1)[0], s.ram(CARS + 0x12E, 1)[0], s.word(0x8001E300 + 8)))
    v, reps = int(_E.get("V", "0x60000"), 0), int(_E.get("REPS", "3"))
    out = {"off": [], "on": []}
    for k in range(reps):
        for name, b in (("off", 0), ("on", 8)):
            setbits(s, b)
            g, n = slide(s, x, y, z, h, v, ("slide_%s" % name) if k == 0 and _E.get("SHOTS") == "1" else None)
            s.record("block word", detail="0x8001E308 = %08X" % s.word(0x8001E308))
            out[name].append(g)
            s.record("slide %s %d" % (name, k), detail="slid %.0f sideways" % g)
    off = sorted(out["off"])[len(out["off"]) // 2]; on = sorted(out["on"])[len(out["on"]) // 2]
    s.check("HANDLING: sideways slide off / on = 1.5 (+-15 %) (grip x 1.5)", on > 0 and abs(off / on - 1.5) < 0.225,
            "off %.0f on %.0f ratio %.3f" % (off, on, off / on if on else 0))
    setbits(s, 0)


def log_lines(s, key):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    return [l for l in open(logs[-1], errors="replace") if key in l] if logs else []


def near_front(ss):
    x, y, z, h, _ = ss.car(0)
    best = 1e9
    for i in range(1, 23):
        cx, cy, cz, _h, _d = ss.car(i)
        if not (cx or cz): continue
        dx, dz = cx - x, cz - z
        d = math.hypot(dx, dz)
        if d < best and dx * math.sin(h) + dz * math.cos(h) > 800: best = d
    return best


def run_chaos(s):
    secs = float(_E.get("SECS", "20"))
    if _E.get("CHI_C569_NEAR") == "1":                     # proof shots: drive until a car is close in front, then stop
        t1 = time.time()                                     # stand; wait for a car close in front (oncoming traffic)
        while near_front(s) > float(_E.get("NEAR_D", "1800")) and time.time() - t1 < float(_E.get("FIND_S", "60")):
            time.sleep(0.1)
        s.record("car in front", detail="%.0f" % near_front(s))
    n0 = len(log_lines(s, "chaos car"))
    setbits(s, 0x10)
    if _E.get("CHI_C569_NEAR") == "1":
        t1 = time.time()
        while len(log_lines(s, "chaos car")) <= n0 and time.time() - t1 < 4: time.sleep(0.02)
        burst = []
        for k in range(int(_E.get("BURST", "6"))):
            burst.append(s.screenshot("fling_%d" % k)); time.sleep(float(_E.get("BURST_GAP", "0.2")))
        ims = [Image.open(p) for p in burst]
        sh = Image.new("RGB", (ims[0].width * len(ims), ims[0].height))
        for k, im in enumerate(ims): sh.paste(im, (k * ims[0].width, 0))
        sh.save(str(s.dir / "fling_sheet.png"))
    t0, shots, worst, f0 = time.time(), [], 0, s.word(0x800970D8)
    nshot = int(_E.get("SHOTS", "4"))
    while time.time() - t0 < secs:
        ls = log_lines(s, "chaos car")[n0:]
        if ls and len(shots) < nshot and len(ls) >= 2:
            shots.append(s.screenshot("chaos_%d" % len(shots)))
            time.sleep(0.15)
        for i in range(1, 23):
            x, y, z, _h, _d = s.car(i)
            if x or z:
                worst = max(worst, y)
        time.sleep(0.25)
    setbits(s, 0)
    f1 = s.word(0x800970D8)
    ls = log_lines(s, "chaos car")[n0:]
    s.record("flings", detail="%d in %d game frames: %s" % (len(ls), f1 - f0, " | ".join(l.strip()[15:110] for l in ls[:6])))
    per = int(_E.get("PERIOD", "30"))
    s.check("one fling per %d game frames" % per, abs(len(ls) - (f1 - f0) // per) <= 2, "%d vs %d" % (len(ls), (f1 - f0) // per))
    s.check("the player's car never flung", not any("chaos car 0 " in l for l in ls), "")
    s.record("lowest car y (positive = down)", detail="%d" % worst)
    if shots:
        ims = [Image.open(p) for p in shots]
        sh = Image.new("RGB", (ims[0].width * len(ims), ims[0].height))
        for k, im in enumerate(ims): sh.paste(im, (k * ims[0].width, 0))
        sh.save(str(s.dir / "chaos_sheet.png"))


def live(s):
    raw = s.ram(REC, 0x50 * 22)
    return sum(1 for i in range(22) if raw[0x50 * i + 1])


def run_dense(s):
    secs = float(_E.get("SECS", "60"))
    x, y, z, h, _ = s.car(0)
    h += float(_E.get("HEAD", "0"))                        # Rio: the start heading drives into the sea (HEAD=3.14 = turn round)
    res = {}
    for name, b in (("off", 0), ("on", 0x20)):
        s.pose(x, z, h, y=y)
        setbits(s, b)
        n, t0 = [], time.time()
        def tick(ss):
            n.append(live(ss)); return False
        s.poke32(0x8009681C, 1)                              # INVINCIBILITY: a blind drive wrecked the car (Game Over froze traffic)
        if _E.get("DRIVE", "1") == "1":
            s.drive(secs, h, on_tick=tick)
        else:                                                # standing: Driver 2's ping-in / ping-out round the player
            t1 = time.time()
            while time.time() - t1 < secs:
                tick(s); time.sleep(0.25)
        s.record("frames", detail="game frame %d" % s.word(0x800970D8))
        res[name] = n
        s.record("words %s" % name, detail="SPD2 %08X demo %08X hdr %08X" % (s.word(SPD2), s.word(0x80096844), s.word(0x80097644)))
        s.record("live %s" % name, detail="mean %.1f max %d min %d (%d samples)" % (sum(n) / len(n), max(n), min(n), len(n)))
        s.screenshot("dense_%s" % name)
    setbits(s, 0)
    mo, mn = sum(res["off"]) / len(res["off"]), sum(res["on"]) / len(res["on"])
    if D2:
        s.check("DENSE TRAFFIC: more live cars (%s)" % CITY, mn > mo * 1.2, "off %.1f on %.1f" % (mo, mn))
    s.check("alive after the DENSE drive", s.alive())


def run(s):
    if D2:
        s.menu("take_a_ride/%s%s/car=%d" % (CITY, "/night" if _E.get("NIGHT") == "1" else "", CAR))
    else:
        s.menu("take_a_ride/" + CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(1.5)
    {"gravity": run_gravity, "handling": run_handling, "slide": run_slide, "chaos": run_chaos, "dense": run_dense}[MODE](s)
