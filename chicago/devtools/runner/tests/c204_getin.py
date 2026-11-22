"""C204 (j) (Infrastructure #37): getting into cars like a player, WITHOUT the test aid CHI_C204_TEST_BRING. Take a Ride
CITY (default chicago): get out of the own car, walk away, then for each TARGET (own = the parked own car, civ = the nearest
civilian car that stands still: parked / stopped) Tanner turns and runs to the car's door side with the pad (LEFT / RIGHT /
CROSS) and presses TRIANGLE. Checks: he gets in (car 0 is a car again, model = the car's). TARGETS (default "own,civ,own"):
after 'civ' he gets out again before the next target. REPLAY=1: Quick Replay frame compare (CHI_C190_FLOG)."""
import math, os, struct, time

os.environ.setdefault("CHI_C190_FLOG", "1")
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_TAKE", "1")
os.environ.pop("CHI_C204_TEST_BRING", None)
CITY = os.environ.get("CITY", "chicago")
TARGETS = os.environ.get("TARGETS", "own,civ,own").split(",")
APPROACH = os.environ.get("APPROACH", "touch")
REPLAY = os.environ.get("REPLAY", "0") == "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC, PAD = 0x800970D8, 0x8009705C
CAR0, CSZ, REC = 0x8009B0A4, 0x18C, 0x80098950
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def car(s, i):
    raw = s.ram(CAR0 + i * CSZ, 0x110)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    return dict(model=raw[2], x=x, y=y, z=z, h=struct.unpack_from("<i", raw, 0xF8)[0] & 4095,
                ws=struct.unpack_from("<i", raw, 0x104)[0])


def foot(s):
    return s.word(W_JOIN) == J_FOOT


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.005)


def tap(s, *b, n=3, after=40):
    s.hold(*b); frames(s, n); s.release(); frames(s, after)


def stop(s):
    t = time.time()
    while abs(car(s, 0)["ws"]) > 9000 and time.time() - t < 5:
        s.hold("square" if car(s, 0)["ws"] > 0 else "cross"); frames(s, 2); s.release(); frames(s, 1)
    frames(s, 10)


def get_out(s, label):
    stop(s)
    tap(s, "up", "triangle", n=3, after=40)
    for _ in range(4):                                # #51: Havana's start rolls back on its slope: stop + try again
        if foot(s):                                   # (#53: up to 4 times; the start's pursuit flag refuses the first ~2 s)
            break
        stop(s); tap(s, "up", "triangle", n=3, after=40)
    s.check("got out (%s)" % label, foot(s), str(car(s, 0)))


def civ_target(s, exclude=()):
    """the nearest standing civilian car (record state 1 / 2 / 3 / 10, model 2..5, no siren slot). #50: only a car that
    did not move over ~1 s (two samples 30 frames apart, wheel speed 0 both times): a car at a red light that is about to
    drive off is no target (#49: Tanner chased one for 45 s)."""
    def cands():
        me = car(s, 0); raw = s.ram(REC, 22 * 0x50); out = {}
        for r in range(22):
            st, m, sl = raw[r * 0x50 + 1], raw[r * 0x50 + 0x10] & 7, raw[r * 0x50 + 5]
            # #51: model 5 (the special) is entered only at its door zone (Driver 2 FindPointOfCollision), not by range: skip it
            if st not in (1, 2, 3, 10) or not 2 <= m <= 4 or sl or r + 1 in exclude:
                continue
            c = car(s, r + 1)
            if abs(c["ws"]) > 3000 or math.hypot(c["x"] - me["x"], c["z"] - me["z"]) > 12000:   # #51: no 20000-away targets
                continue
            out[r + 1] = (math.hypot(c["x"] - me["x"], c["z"] - me["z"]), st, c["x"], c["z"], c["ws"])
        return out
    a = cands(); frames(s, 30); b = cands(); best = None
    for k, (d, st, x, z, ws) in b.items():
        if k not in a or math.hypot(x - a[k][2], z - a[k][3]) > 20 or ws or a[k][4]:
            continue
        if best is None or d < best[0]:
            best = (d, k, st)
    return best


def entry_range(s, k):
    """#51: the plugin's entry range for car k = 2 x its box half width (driver_chicago.c chi_c210_car_box: the player's PBX
    for model 0 / the own car, CBXT 0x80093770 + 8 m for models 1-4, the special's 0x800933AC; else 186)"""
    m = s.ram(CAR0 + k * CSZ + 2, 1)[0]
    if k == 24 or m == 0: w = s32(s.word(0x80093384))
    elif m <= 4: w = struct.unpack("<h", s.ram(0x80093770 + 8 * m, 2))[0]
    elif m == 5: w = s32(s.word(0x800933AC))
    else: w = 0
    return 2 * (w if 40 < w < 600 else 186)


def goto_door(s, k, label, secs=45.0):
    """run Tanner to the side of car k (the side nearer to him), then TRIANGLE; returns True when he got in"""
    # #41 (06.11.): Driver 2's door range is 2 x colBox.vx from the CENTRE (TannerCanEnterCar), so only the middle of the side
    # works (as in Driver 2). Two phases: a staging point 650 out from the middle of the nearer side, then straight in
    # (perpendicular) until the push stops him. Before, the walk aimed at the door point from anywhere and stopped at a
    # corner (along +-250..320 from the middle) or before touching: TRIANGLE then was out of range in Driver 2 too.
    t0 = time.time(); last = None; hist = []; phase = 0; g = None; c0 = car(s, k); t1 = None; running = False; restage = 0
    while time.time() - t0 < secs:
        if not foot(s):
            s.release()                                    # #53: TRIANGLE / the run may still be held
            return True
        c, me = car(s, k), car(s, 0)
        if math.hypot(c["x"] - c0["x"], c["z"] - c0["z"]) > 300:     # #50: the target drove off: a runner limit, pick another
            s.release(); s.record("target car %d drove off" % k, detail=str(c))
            return None
        side = (c["h"] + 1024) & 4095                       # perpendicular to the car
        sx, sz = math.sin(side * math.pi / 2048), math.cos(side * math.pi / 2048)
        if g is None:
            # #53: a side whose door another car blocks (Havana's start: the special waits alongside the own car, gap ~11:
            # Tanner never reaches that door, as in Driver 2) is not chosen while the other side is free
            others = [car(s, j) for j in range(1, 25) if j != k and (j == 24 or s.ram(REC + (j - 1) * 0x50 + 1, 1)[0])]
            def blocked(gg):
                px, pz = c["x"] + sx * 330 * gg, c["z"] + sz * 330 * gg
                return any(math.hypot(o["x"] - px, o["z"] - pz) < 260 for o in others if o["x"] or o["z"])
            g = min((1, -1), key=lambda gg: (blocked(gg), math.hypot(c["x"] + sx * 650 * gg - me["x"], c["z"] + sz * 650 * gg - me["z"])))
        off = 650 if phase == 0 else (400 if APPROACH == "near" else 150)   # 'touch': run into the door (the push stops him)
        tx, tz = c["x"] + sx * off * g, c["z"] + sz * off * g
        dx, dz = tx - me["x"], tz - me["z"]
        dist = math.hypot(dx, dz)
        if phase == 0:
            if dist < 90:
                # #51: 'continue' - before, the phase-0 distance (< 90 to the staging point) fell through into phase 1's
                # 'dist < 60' test and TRIANGLE came 650-830 out (#49 / #50's 520-655 'pushed to a stop' = this)
                phase = 1; s.release(); frames(s, 2); continue
            else:
                want = math.atan2(dx, dz) * 2048 / math.pi
                diff = ((want - me["h"] + 2048) % 4096) - 2048
                s.hold(("right" if diff > 0 else "left") if abs(diff) > 200 or dist < 250 and abs(diff) > 90 else "cross")
                frames(s, 1); last = (dist, diff)
                continue
        centre = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
        if t1 is None: t1 = time.time()
        # #51: a player presses TRIANGLE once he stands at the door: inside the game's own entry range (2 x the car's box half
        # width, the plugin's chi_c210_car_box tables) -> TRIANGLE; fallbacks: no progress over 20 RUNNING frames (turning in
        # place is not a stall: before, the turn at the staging point read as 'stalled' and TRIANGLE came 520-694 out with
        # Tanner facing away = #49 / #50's '350-655 from the centre'), or 8 s in the approach
        rng = entry_range(s, k)
        if running: hist.append(centre)
        stalled = len(hist) > 20 and centre < 700 and hist[-20] - centre < 15
        # #53: the margin left for the run-out scales with the window between the side contact (half width + 79, Tanner's
        # 60 x 60 box) and the range (2 x half width): Havana's Mini (124: contact ~203, range 248) never got 40 inside
        margin = min(40, max(10, (rng // 2 - 79) // 2))
        inr = centre < rng - margin
        if inr or dist < 60 or stalled or time.time() - t1 > 8.0:
            if not inr: s.release(); frames(s, 4)                     # #51: in range -> TRIANGLE at once (4 frames of run-out slid him out)
            if not inr and restage < 2:      # #51: pushed along to the car's end (out of Driver 2's range there):
                restage += 1; phase = 0; hist.clear(); t1 = None   # back to the staging point, as a player would step back
                s.record("re-stage at car %d" % k, detail="dist to centre %d, range %d" % (centre, rng))
                continue
            if not inr:
                # #53 (door overshoot: #52 saw TRIANGLE 388-488 out, range 340): after the re-stages, a last straight run at the
                # car's centre (the push stops him at the box) for up to 3 s, TRIANGLE as soon as he is inside the range
                t2 = time.time()
                while time.time() - t2 < 3.0:
                    me = car(s, 0); centre = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
                    if centre < rng - margin:
                        inr = True; break
                    want = math.atan2(c["x"] - me["x"], c["z"] - me["z"]) * 2048 / math.pi
                    diff = ((want - me["h"] + 2048) % 4096) - 2048
                    s.hold(("right" if diff > 0 else "left") if abs(diff) > 150 else "cross", "triangle"); frames(s, 1)
                    if not foot(s):
                        s.release(); return True
                if not inr: s.release(); frames(s, 4)
            me = car(s, 0); centre = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
            ca, sa = math.cos(c["h"] * math.pi / 2048), math.sin(c["h"] * math.pi / 2048)
            rx, rz = me["x"] - c["x"], me["z"] - c["z"]      # Tanner in the car's frame (along = its heading)
            why = "in range" if inr else "stalled" if stalled else "at the point" if dist < 60 else "8 s"
            s.record("at the door of car %d (%s)" % (k, label), detail="%s: dist to centre %d, range %d (along %d, out %d) tanner %s car %s" % (
                why, centre, rng, rx * sa + rz * ca, rx * ca - rz * sa, me, c))
            if inr: tap(s, "cross", "triangle", n=4, after=50)   # #51: still running: no slide out of the window first
            else: tap(s, "triangle", n=4, after=50)
            if not foot(s):
                return True
            s.record("TRIANGLE did nothing", ok=False, detail="tanner %s car %s" % (car(s, 0), car(s, k)))
            return False
        want = math.atan2(dx, dz) * 2048 / math.pi
        diff = ((want - me["h"] + 2048) % 4096) - 2048
        running = not (abs(diff) > 200 or dist < 250 and abs(diff) > 90)
        # #53 (door overshoot): the game takes TRIANGLE while it is HELD (tanner.c: tpad & ACTION every frame), so near the car
        # it is held with the run / turn: Tanner gets in at the first frame he is inside the range, not a few polls later
        # (TRIANGLE came 388-488 out: the run carried him on / along the box while the press was on its way)
        tri = ("triangle",) if centre < rng + 200 else ()
        if not running:
            hist.clear()
            s.hold("right" if diff > 0 else "left", *tri); frames(s, 1)
        else:
            s.hold("cross", *tri); frames(s, 1)
        last = (dist, diff, centre)
    s.release()
    s.record("did not reach car %d (%s)" % (k, label), ok=False, detail=str(last))
    return False


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2.0)
    get_out(s, "own car")
    s.hold("cross"); frames(s, 40); s.release(); frames(s, 10)
    s.hold("right"); frames(s, 20); s.release(); s.hold("cross"); frames(s, 25); s.release(); frames(s, 10)
    for n, tg in enumerate(TARGETS):
        if not foot(s):
            get_out(s, "before %s" % tg)
            s.hold("cross"); frames(s, 30); s.release(); frames(s, 10)
        if tg == "own":
            k = 24; info = "own parked car 24"
        else:
            b = civ_target(s)
            for _ in range(3):                           # #51: wait for a standing car instead of failing at once
                if b: break
                frames(s, 60); b = civ_target(s)
            if not b:
                s.record("no standing civilian car near", ok=False); continue
            k = b[1]; info = "civ car %d (record state %d, %d away)" % (k, b[2], b[0])
        s.record("target %s" % info)
        ok = goto_door(s, k, info); tried = [k]
        while ok is None and tg != "own" and len(tried) < 4:   # #50: the car drove off -> the next standing one
            b = civ_target(s, exclude=tried)
            if not b:
                break
            k = b[1]; tried.append(k); info = "civ car %d (record state %d, %d away)" % (k, b[2], b[0])
            s.record("target %s" % info)
            ok = goto_door(s, k, info)
        s.screenshot("%d_%s" % (n, tg))
        s.check("got into %s" % info, ok and not foot(s), str(car(s, 0)))
        frames(s, 30)
    if REPLAY:
        s.record("replay check not built in this test")
    s.check("alive", s.alive())
