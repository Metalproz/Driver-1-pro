"""C159 exhaust puff position (user Q75: Driver 1's idle exhaust puff, FUN_800467DC from cosmetics slot 5, must come from
the rear of every car): Take a Ride CITY (default chicago), NIGHT, CHOICE (poked choice not supported: Take a Ride = 0;
CAR=N with a CHI_CARPACKS package picks a car pack). Parked, then light throttle bursts; the smoke particle records
(0x800B92A0 + 0x50 i, 80 slots: x, y, z first; FUN_80047A90) that appear within 1500 of the player are taken at their first
sample and turned into the car frame (Driver 1 models face -z: the rear is +z). Check: median puff z >= REAR (0.55) x the
model's rear extent and |x| <= its half width. Records the cosmetics slot 5 point of COS row 0."""
import math, os, statistics, struct, time

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT", "0") == "1"
CAR = os.environ.get("CAR")
REAR = float(os.environ.get("REAR", "0.55"))
SECS = float(os.environ.get("SECS", "10"))
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)
PART, NPART = 0x800B92A0, 80


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def run(s):
    path = "take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "") + ("/car=%s" % CAR if CAR else "")
    s.menu(path); s.wait_world(what=CITY)
    time.sleep(1)
    fix = lambda w: w if w >= 0x9F000000 else w | 0x80000000
    mp = fix(s.word(0x800A1AB0)); nv = s.word(mp + 0xC) & 0xFFFF; vp = fix(s.word(mp + 0x10))
    raw = s.ram(vp, 8 * nv)
    xs = [struct.unpack_from("<h", raw, 8 * i)[0] for i in range(nv)]; zs = [struct.unpack_from("<h", raw, 8 * i + 4)[0] for i in range(nv)]
    cos = s.ram(0x800A0E20, 100)
    slot5 = struct.unpack_from("<3h", cos, 0x28)
    s.record("model", detail="x %d..%d z %d..%d slot5 %s" % (min(xs), max(xs), min(zs), max(zs), slot5))
    seen, puffs = {}, []
    from runner.session import BTN
    t0 = time.time(); k = 0
    while time.time() - t0 < SECS:
        k += 1
        if k % 40 < 6:   # short throttle taps (the car barely moves; Driver 1 puffs on revs / idle)
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BTN["cross"])))   # throttle only (no wheelspin smoke)
        else:
            s.d.cmd("set_input", buttons="0xFFFF")
        car = s.ram(0x8009B0A4, 0x24)
        px, py, pz = struct.unpack_from("<3i", car, 0x18)
        m00, m02, m20, m22 = (s16(struct.unpack_from("<H", car, o)[0]) for o in (4, 8, 0x10, 0x14))
        pr = s.ram(PART, 0x50 * NPART)
        for i in range(NPART):
            x, y, z = struct.unpack_from("<3i", pr, 0x50 * i)
            key = (i, x, z)
            if i in seen and abs(seen[i][0] - x) + abs(seen[i][1] - z) < 400:
                seen[i] = (x, z); continue
            seen[i] = (x, z)
            dx, dz = x - px, z - pz
            if abs(dx) + abs(dz) > 1500 or (x, y, z) == (0, 0, 0):
                continue
            # world -> car frame with the transpose of the car matrix (model x = column 0, model z = column 2)
            # (sign checked on Miami by Polish 31.10.: Driver 1's own rear puffs came out at -z with the plain transpose,
            # so the model's rear (+z) is the negated value)
            lx = (m00 * dx + m20 * dz) / 4096.0; lz = -(m02 * dx + m22 * dz) / 4096.0
            puffs.append((round(lx), round(lz)))
        time.sleep(0.03)
    s.release()
    s.record("puffs", detail="%d new particles near the car; first: %s" % (len(puffs), puffs[:12]))
    s.check("puffs seen", len(puffs) >= 3, str(len(puffs)))
    # only the exhaust's own column (|x| near slot 5's x): other particles (night sparks, skid smoke) do not count
    ex = [p for p in puffs if abs(abs(p[0]) - abs(slot5[0])) < 60]
    s.record("exhaust column", detail="%d of %d particles at |x| ~ %d" % (len(ex), len(puffs), abs(slot5[0])))
    if len(ex) >= 3:
        puffs = ex
    if len(puffs) >= 3:
        mz = statistics.median(p[1] for p in puffs); mx = statistics.median(abs(p[0]) for p in puffs)
        s.record("median", detail="x %d z %d (rear extent %d, half width %d)" % (mx, mz, max(zs), max(abs(min(xs)), max(xs))))
        s.check("puffs at the rear", mz >= REAR * max(zs) and mx <= max(abs(min(xs)), max(xs)), "z %d vs %d" % (mz, max(zs)))
    s.check("alive", s.alive())
