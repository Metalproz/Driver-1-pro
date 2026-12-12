"""C770 (Infrastructure #308 03.12.): Tanner on foot in deep water drowns (Driver 2 mission.c tannerDeathTimer 64 -> dying ->
'You have drowned.' (CHI_C770=1, Driver 1's mission-message path) -> exit code 0x8009709C = 1 = the Game Over menu).
Take a Ride CITY; POSE=x,z,heading_deg (D1, the car on land near the water; default: the level start); TARGET=x,z (D1) or
fwd:N (N units along the pose / start heading) = where Tanner runs to (steered closed-loop: run + left / right);
INOUT=1 (default): get out, back in, out again first (in / out near the water). MODE=drown (default): stand in the water,
frame series every 0.35 s until the Game Over menu (or SECS); MODE=dry: run to TARGET (land along the edge), stand SECS: no
message / no end. C770=1 (default) / 0 = the switch. SCAN=1 (D1 cities): list sea cells (Driver 1's sea flag 0x80) next to
land around the player first (spot finding)."""
import math, os, struct, time

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
ON = os.environ.get("C770", "1") != "0"
os.environ["CHI_C770"] = "1" if ON else "0"
CITY = os.environ.get("CITY", "rio")
MODE = os.environ.get("MODE", "drown")
SECS = float(os.environ.get("SECS", "9"))
WALKSHOTS = os.environ.get("WALKSHOTS", "1") == "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC, EXIT, MSGT, MSG = 0x800970D8, 0x8009709C, 0x800C7018, 0x800C7028
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
RM_HEADER, RM_TABLES, RM_PARITY, MODEL_TABLE = 0x8009E714, 0x8009D8F4, 0x80097374, 0x80115600


def sg(v): return v - (1 << 32) if v >> 31 else v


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


def foot(s): return s.word(W_JOIN) == J_FOOT


def msg(s):
    p = s.word(MSG)
    if not p or not s.word(MSGT): return ""
    try:
        raw = s.ram(p, 40)
        return raw.split(b"\0", 1)[0].decode("latin-1")
    except Exception:
        return "?"


def d1_cell(s, x, z):
    w, h, ox, oz = (sg(v) for v in struct.unpack("<4I", s.ram(RM_HEADER, 16)))
    sx, sz = ox + x, oz - (z - 750)
    col, row = sx // 1500, sz // 1500
    if w <= 0 or h <= 0 or not (0 <= col < w) or not (0 <= row < h): return 0
    ca = (col & 0x7F) + ((col & ~0x7F) >> 4); ra = (row & 0x7F) + ((row & ~0x7F) >> 4)
    ca -= 120 if ca >= 120 else 0; ra -= 120 if ra >= 120 else 0
    q, par = 0, s.word(RM_PARITY) & 1
    if ca >= 60: ca -= 60; q = 1
    if ra >= 60:
        ra -= 60
        if not par: q += 2
    elif par: q += 2
    t = s.word(RM_TABLES + 4 * q)
    if not (0x10000 <= (t & 0x1FFFFFFF) < 0x200000): return 0
    return s.word(t + 4 * ca + 240 * ra)


def sea(s, cell):
    if not cell: return False
    m = s.word(MODEL_TABLE + ((cell >> 14) & 0xFFC))
    return bool(m) and bool(struct.unpack("<H", s.ram(m, 2))[0] & 0x80)


def scan(s):
    """bulk read of the 4 road-map quadrant tables (60 x 60 words each), Driver 1's d1_cell mapping, sea flag per type (cached)"""
    x0, _, z0, _, _ = s.car(0)
    w, h, ox, oz = (sg(v) for v in struct.unpack("<4I", s.ram(RM_HEADER, 16)))
    par = s.word(RM_PARITY) & 1
    blobs = []
    for q in range(4):
        t = s.word(RM_TABLES + 4 * q)
        blobs.append(s.ram(t, 240 * 60) if 0x10000 <= (t & 0x1FFFFFFF) < 0x200000 else None)
    flags = {}

    def cell(x, z):
        sx, sz = ox + x, oz - (z - 750)
        col, row = sx // 1500, sz // 1500
        if w <= 0 or h <= 0 or not (0 <= col < w) or not (0 <= row < h): return 0
        ca = (col & 0x7F) + ((col & ~0x7F) >> 4); ra = (row & 0x7F) + ((row & ~0x7F) >> 4)
        ca -= 120 if ca >= 120 else 0; ra -= 120 if ra >= 120 else 0
        q = 0
        if ca >= 60: ca -= 60; q = 1
        if ra >= 60:
            ra -= 60
            if not par: q += 2
        elif par: q += 2
        bl = blobs[q]
        return struct.unpack_from("<I", bl, 4 * ca + 240 * ra)[0] if bl else 0

    def is_sea(c):
        if not c: return False
        ty = (c >> 16) & 0x3FF
        if ty not in flags:
            m = s.word(MODEL_TABLE + 4 * ty) if ty < 900 else 0
            flags[ty] = bool(m) and bool(struct.unpack("<H", s.ram(m, 2))[0] & 0x80)
        return flags[ty]
    cand, nz, R = [], 0, int(os.environ.get("SCAN_R", "58"))
    for dz in range(-R, R + 1):
        for dx in range(-R, R + 1):
            x, z = x0 + dx * 1500, z0 + dz * 1500
            c = cell(x, z)
            nz += 1 if c else 0
            if not c or is_sea(c): continue
            for ex, ez in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                c2 = cell(x + ex * 1500, z + ez * 1500)
                if is_sea(c2):
                    cand.append((math.hypot(dx, dz), x, z, ex, ez, (c & 0xFFF8) - 0x10000 if c & 0x8000 else c & 0xFFF8, (c >> 16) & 0x3FF, (c2 >> 16) & 0x3FF))
                    break
    cand.sort()
    tys = {}
    for ty in sorted(flags):
        m = s.word(MODEL_TABLE + 4 * ty) if ty < 900 else 0
        tys[ty] = "%04x/%04x" % struct.unpack("<HH", s.ram(m, 4)) if m else "-"
    s.record("scan", detail="types flags0/flags2: %s" % tys)
    s.record("scan", detail="%d land cells next to the sea within %d cells (%d cells read, %d types, header %d x %d, tables %s); sea types %s" % (
        len(cand), R, nz, len(flags), w, h, [b is not None for b in blobs], sorted(t for t, f in flags.items() if f)))
    for c in cand[:12]:
        s.record("scan", detail="land (%d, %d) sea to (%d, %d): land h %d type %d, sea type %d, dist %.0f cells" % (c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[0]))
    return cand


def steer_to(s, tx, tz, limit=float(os.environ.get("STEER_SECS", "40")), near=350):
    """run (CROSS) towards (tx, tz), turning with LEFT / RIGHT by the measured heading; the turn sign is learned"""
    sgn, last, t0, still, lastd, hist, n, tw = 1, None, time.time(), 0, None, [], 0, 0.0
    while time.time() - t0 < limit:
        x, y, z, _, _ = s.car(0)
        d = math.hypot(tx - x, tz - z)
        if d < near: s.release(); return True, (x, y, z)
        if msg(s) or s.word(EXIT):                       # drowned on the way: stop running, the frame series starts
            s.release(); s.record("steer", detail="stopped: message / end at f%d (%d, %d)" % (s.word(FC), x, z)); return False, (x, y, z)
        if WALKSHOTS and time.time() - tw > 1.2:
            tw = time.time(); s.screenshot("w%02d" % n); n += 1
            s.record("w", detail="w%02d f%d pos (%d, %d, %d)" % (n - 1, s.word(FC), x, y, z))
        if last and math.hypot(x - last[0], z - last[2]) > 25:
            hd = math.atan2(x - last[0], z - last[2]); want = math.atan2(tx - x, tz - z)
            err = (want - hd + math.pi) % (2 * math.pi) - math.pi
            hist.append(abs(err))
            if len(hist) >= 4 and hist[-1] > hist[-4] + 0.3 and abs(err) > 0.6: sgn = -sgn; hist = []
            turn = None if abs(err) < 0.2 else ("right" if (err > 0) == (sgn > 0) else "left")
            s.hold(*(("cross", turn) if turn else ("cross",)))
            still = 0
        else:
            s.hold("cross")
            still += 1
            if still > 12:
                s.release(); return False, (x, y, z)
        last = (x, y, z)
        time.sleep(0.12)
    s.release()
    x, y, z, _, _ = s.car(0)
    return False, (x, y, z)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY)
    time.sleep(2.0)
    s.check_city(CITY, "level")
    if os.environ.get("POSE"):
        p = [float(v) for v in os.environ["POSE"].split(",")]
        s.pose(int(p[0]), int(p[1]), math.radians(p[2]) if len(p) > 2 else 0.0)
        time.sleep(1.0)
    x0, y0, z0, h0, _ = s.car(0)
    s.record("start", detail="car (%d, %d, %d) heading %.0f deg" % (x0, y0, z0, math.degrees(h0)))
    targets = []
    if os.environ.get("SCAN") in ("1", "auto"):
        cand = scan(s)
        if os.environ.get("SCAN") == "auto" and cand:
            c = cand[int(os.environ.get("PICK", "0"))]
            s.pose(c[1], c[2], math.atan2(c[3], c[4]) + math.pi / 2)      # the car beside the edge, its side to the sea
            time.sleep(1.0)
            x0, y0, z0, h0, _ = s.car(0)
            s.record("pose", detail="scan pick: car (%d, %d, %d), sea cell centre (%d, %d)" % (x0, y0, z0, c[1] + 1500 * c[3], c[2] + 1500 * c[4]))
            targets = [(c[1] + 1500 * c[3], c[2] + 1500 * c[4])]
    for tg in ([] if targets else os.environ.get("TARGET", "fwd:4000").split(";")):
        if tg.startswith("fwd:"):
            n = float(tg[4:]); targets.append((x0 + n * math.sin(h0), z0 + n * math.cos(h0)))
        else:
            targets.append(tuple(float(v) for v in tg.split(",")))
    for k in range(4):                                      # the posed car may still roll: retry the exit at rest
        tap(s, "up", "triangle", after=1.8)
        if foot(s): break
        time.sleep(2.0)
    s.check("got out", foot(s), "join %08x" % s.word(W_JOIN))
    if not foot(s): return                                  # never 'steer' a car (CROSS = throttle)
    if os.environ.get("INOUT", "1") == "1":
        tap(s, "triangle", after=1.8)
        s.check("back in the car near the water", not foot(s), "join %08x" % s.word(W_JOIN))
        tap(s, "up", "triangle", after=1.8)
        s.check("out again", foot(s), "join %08x" % s.word(W_JOIN))
    s.screenshot("out")
    for tx, tz in targets:
        ok, at = steer_to(s, tx, tz)
        f0 = s.word(FC)
        s.record("ran", detail="target (%d, %d) reached %s at (%d, %d, %d) frame %d" % (tx, tz, ok, at[0], at[1], at[2], f0))
        if msg(s) or s.word(EXIT): break
    s.screenshot("arrived")
    rows, k, t0, first_msg, first_end, texts = [], 0, time.time(), None, None, set()
    while time.time() - t0 < SECS:
        f = s.word(FC); m = msg(s); e = s.word(EXIT)
        x, y, z, _, _ = s.car(0)
        if m: texts.add(m)
        if m and first_msg is None: first_msg = f
        if e and first_end is None: first_end, t_end = f, time.time()
        rows.append((round(time.time() - t0, 2), f, m, e))
        s.record("t", detail="%.2f f%d pos (%d, %d, %d) msg '%s' exit %d" % (rows[-1][0], f, x, y, z, m, e))
        s.screenshot("s%02d" % k); k += 1
        if first_end is not None and time.time() - t_end > 2.5:
            break
        time.sleep(0.25)
    time.sleep(1.5)
    s.screenshot("final")
    s.record("summary", detail="first message frame %s, exit frame %s, texts %s, arrival frame %d" % (first_msg, first_end, sorted(texts), f0))
    if MODE == "dry":
        s.check("dry walk along the edge: no message, no end", first_msg is None and first_end is None, "msg %s end %s" % (first_msg, first_end))
        return
    if ON:
        s.check("message 'You have drowned.' shown", "You have drowned." in texts, str(sorted(texts)))
        s.check("game ends after the message (exit code 1)", first_end is not None and first_msg is not None and first_end > first_msg,
                "msg f%s end f%s" % (first_msg, first_end))
    else:
        s.check("switch off: no C770 message", "You have drowned." not in texts, str(sorted(texts)))
