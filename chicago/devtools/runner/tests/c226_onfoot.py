"""C226 on foot round 4 (Infrastructure #57 07.11., user review of probe 43). Package = probe env + run_env (session.probe_env).
MODE=snd (C226a, 'a car honks and the walking sound stops'): Take a Ride CITY (default miami), get out, Tanner set down ~2600
ahead of a driving civilian (c204_traffic's test aid) so it brakes and honks, then he walks / runs back and forth for WAIT s.
Every ~frame: the SPU voices (start address in Tanner's bank = a Tanner sample, voice 4 = horn), the plugin's 'C204 snd'
lines (one per Tanner sound asked for) and the footstep frames of the animation. Checks: every footstep the plugin asked for
got a voice and that voice played from Tanner's bank; WAV of the last seconds (tap 0)."""
import glob, math, os, re, struct, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "miami")
MODE = os.environ.get("MODE", "snd")
WAIT = float(os.environ.get("WAIT", "20"))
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


def log_text(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def block_addr(s):
    for _ in range(40):
        ls = [l for l in log_text(s).splitlines() if "C204 block at" in l]
        if ls:
            return int(ls[-1].split("C204 block at ")[1].split()[0], 16)
        time.sleep(0.25)
    return None


def get_out(s):
    for _ in range(4):
        s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
        if s.word(W_JOIN) == J_FOOT:
            return True
    return False


def set_down_ahead(s, blk, dist=2600):
    for attempt in range(40):
        me = car(s, 0); raw = s.ram(REC, 22 * 0x50); best = None
        for i in range(22):
            if raw[i * 0x50 + 1] not in (2, 3, 10) or not 2 <= (raw[i * 0x50 + 0x10] & 7) <= 5:
                continue
            c = car(s, i + 1)
            d = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
            if (c["ws"] >> 12) > 40 and d < 12000 and (best is None or d < best[0]):
                best = (d, i + 1, c)
        if best:
            c = best[2]; a = c["h"] * math.pi / 2048
            tx, tz = int(c["x"] + math.sin(a) * dist), int(c["z"] + math.cos(a) * dist)
            s.poke32(blk + 60, tx & 0xFFFFFFFF); s.poke32(blk + 68, tz & 0xFFFFFFFF)
            s.record("Tanner set down in front of car %d" % best[1], detail=str(c))
            return best[1]
        frames(s, 15)
    return None


def voices(s):
    r = s.d.cmd("spu_voices")
    out = []
    for v in (r.get("voices", []) if isinstance(r, dict) else []):
        if v.get("active"):
            st = v.get("start")
            out.append((v.get("v"), int(st, 16) if isinstance(st, str) else int(st or 0)))
    return out


def run_snd(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    s.check("got out", get_out(s))
    blk = block_addr(s)
    s.record("block", detail=hex(blk or 0))
    m = re.search(r"C204 Tanner sounds (?:at|still at) SPU 0x([0-9A-F]+)", log_text(s))
    tanner_at = int(m.group(1), 16) if m else None
    target = set_down_ahead(s, blk, int(os.environ.get("DIST", "2600"))) if blk else None
    if os.environ.get("STALE") == "1":
        # what a Driver 1 AI horn leaves on its channel (tracked one-shot at its car): position pointer + volume / pitch;
        # planted on the one-shot channels 10..15 (time 0 = free): FUN_8004CA5C re-volumes such a channel every frame
        far = max(range(1, 23), key=lambda i: abs(car(s, i)["x"] - car(s, 0)["x"]) + abs(car(s, i)["z"] - car(s, 0)["z"]))
        for c_ in range(10, 16):
            chb = 0x800BD498 + 0x84 * c_
            s.poke32(chb + 0x5C, CAR0 + far * CSZ + 0xC8)
            s.poke32(chb + 0x48, 0xFFFFE0C0)                  # the horn's -8000
        s.record("stale tracking planted", detail="car %d" % far)
    s.d.cmd("spu_events_reset")
    vols = []
    t0 = time.time(); seq = [("cross", 40), ("square", 40)]; k = 0
    ev = {}

    def pull():
        r = s.d.cmd("spu_events", count=4096)
        for e in (r.get("events", []) if isinstance(r, dict) else []):
            ev[e["seq"]] = (e["seq"], e["frame"], e["kind"], e["v"], int(e["addr"], 16))
    stand = float(os.environ.get("STAND", "0"))
    while time.time() - t0 < stand:
        pull(); time.sleep(0.2)
    while time.time() - t0 < WAIT:
        b, n = seq[k % 2]; k += 1
        s.hold(b)
        f0 = s.word(FC)
        while s.word(FC) < f0 + n and time.time() - t0 < WAIT + 5:
            pull()
            r = s.d.cmd("spu_voices")
            for v in (r.get("voices", []) if isinstance(r, dict) else []):
                if 10 <= v.get("v", 0) <= 15 and tanner_at and tanner_at <= int(v["start"], 16) < tanner_at + 0x3000 and v.get("active"):
                    vols.append(int(v["vol_l"], 16))
            time.sleep(0.15)
        s.release()
    pull()
    evs = [ev[q] for q in sorted(ev)]
    import json as _json
    (s.dir / "spu_events.json").write_text(_json.dumps(evs))
    path, met = s.audio("c226a_walk", secs=6.0)
    txt = log_text(s)
    snd = [(int(a_), int(b_), int(c)) for a_, b_, c in re.findall(r"C204 snd f(\d+) s(\d+) voice (\d+)", txt)]
    (s.dir / "snd.json").write_text(_json.dumps(snd))
    s.record("tanner bank", detail=hex(tanner_at or 0))
    s.record("snd lines", detail="%d: %s" % (len(snd), snd[:30]))
    s.record("brake lines", detail=str(len([l for l in txt.splitlines() if "brakes for Tanner" in l])))
    sfx = s.ram(0x800BCA74, 16 * 32)
    hornaddr = {struct.unpack_from("<I", sfx, 16 * k_)[0]: k_ for k_ in (6, 7, 8, 24, 25, 26, 27, 28)}
    s.record("horn KEYONs (voice, entry)", detail=str([(e[1], e[3], hornaddr[e[4]]) for e in evs if e[2] == "KEYON" and e[4] in hornaddr][:30]))
    inb = lambda a_: tanner_at is not None and tanner_at <= a_ < tanner_at + 0x3000
    ton = [e for e in evs if e[2] == "KEYON" and inb(e[4])]
    cut = []
    for i, e in enumerate(evs):
        if e[2] != "KEYON" or not inb(e[4]):
            continue
        for f in evs[i + 1:]:
            if f[3] != e[3]:
                continue
            if f[2] == "END_STOP" or (f[2] == "KEYON" and inb(f[4])):
                break
            cut.append((e, f)); break
    kinds = {}
    for e, f in cut:
        key = (f[2], hex(f[4]))
        kinds[key] = kinds.get(key, 0) + 1
    s.record("voice 4 (horn) KEYONs", detail=str(len([e for e in evs if e[2] == "KEYON" and e[3] == 4])))
    s.record("non-Tanner KEYONs on Tanner voices", detail=str([(e[1], e[3], hex(e[4])) for e in evs if e[2] == "KEYON" and not inb(e[4]) and 10 <= e[3] <= 15][:20]))
    s.record("Tanner KEYONs", detail="%d, voices %s" % (len(ton), sorted({e[3] for e in ton})))
    s.record("Tanner sounds cut", detail="%d: %s" % (len(cut), kinds))
    steps = [x for x in snd if x[1] in (0, 1)]
    s.check("footsteps asked for while walking (>= 8)", len(steps) >= 8, str(len(steps)))
    s.check("every Tanner sound asked for was keyed (%d / %d; the exit's door sounds come before the event reset)" % (len(ton), len(snd)),
            len(ton) >= len(snd) - 2)
    s.check("no Tanner sound cut by another sound (%d)" % len(cut), not cut, str(cut[:6]))
    if vols:
        low = sum(1 for x in vols if x < 0x400)
        s.check("C226a: Tanner voices keep their own volume (samples < 0x400: %d of %d)" % (low, len(vols)), low <= len(vols) // 10,
                str(sorted(set(vols))[:12]))
    s.check("alive", s.alive())


PANEL_PL, PANEL_AI = 0x800B08B8, 0x800AF97A


def _take_mod():
    import importlib.util
    from pathlib import Path
    sp = importlib.util.spec_from_file_location("c204_take_mod", str(Path(__file__).with_name("c204_take.py")))
    m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
    return m


def wait_frames(s, n, tick=None):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        if tick: tick()
        time.sleep(0.005)


def ped(s, slot):
    raw = s.ram(0x800BFA7C + 0x58 * slot, 0x58)
    return dict(active=bool(struct.unpack_from("<I", raw, 0x3C)[0] & 0x10), pers=raw[0x56], pos=struct.unpack_from("<3i", raw, 0))


def run_take(s):
    """C226b (left own car's damage), C226d (taken car's damage bytes), C228 (pulled-out driver -> Driver 1 walker),
    C229 (left taken car: no lift), C226f / C227 (own car's low model at distance)"""
    tk = _take_mod()
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.5)
    st, _ = tk.get_out(s, "own car")
    s.check("got out", st["foot"] and st["rec23"] == 1, str(st))
    blk = block_addr(s)
    # --- C226b: hits on the parked own car (car 24): Driver 1 writes its hit zones +0x114; the plugin re-runs DentCar's player
    # branch -> player-coded bytes (0 / 0x40 / 0x80 / 0xC0) in its AI byte row + dented vertices
    c24 = CAR0 + 24 * CSZ
    for z, v in enumerate((3000, 0, 0, 0, 2600, 0)):
        s.poke32(c24 + 0x114 + 4 * z, v)
    wait_frames(s, 4)
    clean = s.word(0x800A1AB0); npoly = struct.unpack("<H", s.ram(clean + 0xE, 2))[0]
    src = PANEL_AI + 0x96 * 24
    if os.environ.get("CHI_C803") == "1":              # C803 (#322): car 24's bytes live in the C803 block (what its draw reads)
        ls = [l for l in log_text(s).splitlines() if "C803 block at" in l]
        if ls:
            src = int(ls[-1].split("C803 block at ")[1].split()[0], 16) + 100
    by = s.ram(src, npoly)
    vals = sorted(set(by))
    s.record("C226b car 24 damage bytes", detail="%d polys, values %s, nonzero %d" % (npoly, [hex(v) for v in vals], sum(1 for x in by if x)))
    n, dev = tk.dents(s, 24, 0)
    s.check("C226b: the left own car shows player damage (>= 10 polygons, values 0x40..0xC0) and dents (dev %d)" % dev,
            sum(1 for x in by if x) >= 10 and set(vals) <= {0, 0x40, 0x80, 0xC0} and dev > 20, str(vals))
    s.screenshot("c226b_own_damage")
    # --- take the nearest civilian (test aid '2': with its driver -> 'Hey!' + the driver runs off)
    tk.run_for(s, 1.0)
    st = tk.take(s, "car with a driver", True)
    if st["foot"]:
        s.check("took a car", False); return
    m = st["car0"]["model"]
    bad = []

    def tick():
        b = s.ram(PANEL_PL, 150)
        bad.append(sum(1 for x in b if x not in (0, 0x40, 0x80, 0xC0)))
    s.hold("cross"); wait_frames(s, 30, tick); s.release()
    s.hold("square"); wait_frames(s, 30, tick); s.release()
    s.screenshot("c226d_taken")
    s.check("C226d: the taken car's damage bytes hold only damage codes (frames with junk: %d of %d)" % (sum(1 for x in bad if x), len(bad)),
            not any(bad), str(bad[:20]))
    # --- C228: the pulled-out driver
    peds = []
    for _ in range(8):
        wait_frames(s, 15)
        peds.append([(i, p_["pers"]) for i in range(20) for p_ in [ped(s, i)] if p_["active"]])
    s.record("C228 ped slots (slot, personality) every 15 frames", detail=str(peds))
    txt = log_text(s)
    mm = re.findall(r"pulled-out driver: ped slot (\d+) now a Driver 1 walker", txt)
    if mm:
        slot = int(mm[-1]); p0 = ped(s, slot); wait_frames(s, 60); p1 = ped(s, slot)
        s.check("C228: the pulled-out driver became a Driver 1 walker (slot %d active, personality %d, walking %d)" % (
            slot, p1["pers"], abs(p1["pos"][0] - p0["pos"][0]) + abs(p1["pos"][2] - p0["pos"][2])),
            p1["active"] and p1["pers"] == 2 and p0["pos"] != p1["pos"], "%s -> %s" % (p0, p1))
    else:
        s.check("C228: handover line in the log", False, "no 'now a Driver 1 walker' line")
    # --- C229: get out of the taken car, the left car must not jump
    tk.stop(s)
    s.poke32(0x80097708, 0); s.poke32(0x8009770C, 0)        # test aid: no felony / pursuit (Driver 2's exit rule)
    wait_frames(s, 2)
    rows = [struct.unpack("<h", s.ram(0x800A0E20 + 100 * k + 66, 2))[0] for k in range(6)]
    y0 = tk.car(s, 0)["pos"][1]
    tk.tap(s, "up", "triangle", after=0.0)
    trace, k = [], None
    for _ in range(90):
        wait_frames(s, 1)
        if k is None:
            tp = tk.car(s, 0)["pos"]
            c_ = [i for i, sti, mi in tk.recs(s)[:22] if sti == 1 and mi == m and
                  math.hypot(tk.car(s, i + 1)["pos"][0] - tp[0], tk.car(s, i + 1)["pos"][2] - tp[2]) < 900]
            k = c_[0] + 1 if c_ else None
        if k is not None:
            trace.append(tk.car(s, k)["pos"][1])
    if trace:
        s.record("C229 left car y (frames after the exit)", detail="before %d, rows %s, trace %s" % (y0, rows, trace[:40]))
        s.check("C229: the left taken car (model %d, row y %d vs player %d) keeps its height (max |y - %d| = %d, range %d)" % (
            m, rows[m], rows[0], y0, max(abs(y - y0) for y in trace), max(trace) - min(trace)),
            max(abs(y - y0) for y in trace) < 12, str(trace[:12]))
    else:
        s.check("C229: left taken car found", False)
    # --- C226f / C227: the own car beyond the LOD distance (Tanner set down there, looking at it)
    lod = s.word(0x80096A48)
    low0 = s.word(0x800A11F8)
    a24 = tk.car(s, 24)["pos"]
    tdir = struct.unpack("<h", s.ram(blk + 72, 2))[0]
    tpos = tk.car(s, 0)["pos"]
    raw24 = s.ram(CAR0 + 24 * CSZ, CSZ)
    for dist in (int(lod * 1.4), 3000):
        for sign in (1, -1):                                  # the own car set down straight ahead of / behind Tanner
            h = (tdir - 2048) * math.pi / 2048
            x, z = int(tpos[0] + sign * dist * math.sin(h)), int(tpos[2] + sign * dist * math.cos(h))
            for off, v in ((0x18, x), (0x20, z), (0x24, x << 4), (0x2C, z << 4), (0xC8, x), (0xD0, z)):
                s.poke32(CAR0 + 24 * CSZ + off, v & 0xFFFFFFFF)
            wait_frames(s, 8)
            s.screenshot("c227_own_car_at_%d_%s" % (dist, "ahead" if sign > 0 else "behind"))
    s.record("C227 LOD", detail="LOD distance %d, LOWM[0] %08x" % (lod, low0))
    s.check("C227: the own car has a low model (LOWM[0] set)", low0 != 0, hex(low0))
    s.check("alive", s.alive())


def run_block(s):
    """C226c: the own car standing empty in a driving lane: Driver 1 traffic must brake for it (Driver 2 SetUpCivCollFlags)
    instead of ramming it. Test aid: car 24 set down 2600 ahead of a driving civilian on its line (position only)."""
    tk = _take_mod()
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.5)
    st, _ = tk.get_out(s, "own car")
    s.check("got out", st["foot"] and st["rec23"] == 1, str(st))
    tk.run_for(s, 1.0)
    target = None
    if os.environ.get("NOPOSE") == "1":                       # the own car where it was left; watch the real traffic
        p0 = tk.car(s, 24)["pos"]; mind = 1e9; t0 = time.time()
        while time.time() - t0 < WAIT:
            p = tk.car(s, 24)["pos"]
            for i in range(1, 23):
                if s.ram(REC + (i - 1) * 0x50 + 1, 1)[0] in (2, 3):
                    q = tk.car(s, i)["pos"]; mind = min(mind, math.hypot(q[0] - p[0], q[2] - p[2]))
            wait_frames(s, 5)
        p1 = tk.car(s, 24)["pos"]; moved = math.hypot(p1[0] - p0[0], p1[2] - p0[2])
        txt = log_text(s)
        nb = len([l for l in txt.splitlines() if "brakes for the empty car" in l])
        s.record("real traffic past the own car", detail="closest driving car %d, own car pushed %d, brake lines %d" % (mind, moved, nb))
        s.check("C226c: the own car is not rammed by traffic (pushed %d, closest %d, brake lines %d)" % (moved, mind, nb), moved < 100)
        return
    for attempt in range(40):
        me = car(s, 0); raw = s.ram(REC, 22 * 0x50); best = None
        for i in range(22):
            if raw[i * 0x50 + 1] not in (2, 3) or not 2 <= (raw[i * 0x50 + 0x10] & 7) <= 5:
                continue
            c = car(s, i + 1)
            d = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
            st_ = struct.unpack("<i", s.ram(CAR0 + (i + 1) * CSZ + 0xF4, 4))[0]
            if (c["ws"] >> 12) > 40 and abs(st_) < 30 and d < 15000 and (best is None or d < best[0]):
                best = (d, i + 1, c)
        if best:
            c = best[2]
            vx, vz = struct.unpack("<i", s.ram(CAR0 + best[1] * CSZ + 0x40, 4))[0], struct.unpack("<i", s.ram(CAR0 + best[1] * CSZ + 0x48, 4))[0]
            a = math.atan2(vx, vz)                                # along its velocity
            dd = int(os.environ.get("DIST", "2600"))
            tx, tz = int(c["x"] + math.sin(a) * dd), int(c["z"] + math.cos(a) * dd)
            c24 = CAR0 + 24 * CSZ
            raw_t = s.ram(CAR0 + best[1] * CSZ, CSZ)
            ty = struct.unpack_from("<i", raw_t, 0x1C)[0]
            for off, v in ((0x18, tx), (0x1C, ty), (0x20, tz), (0x24, tx << 4), (0x28, ty << 4), (0x2C, tz << 4), (0xC8, tx),
                           (0xCC, struct.unpack_from("<i", raw_t, 0xCC)[0]), (0xD0, tz)):
                s.poke32(c24 + off, v & 0xFFFFFFFF)
            wait_frames(s, 2)
            s.record("car 24 after the set-down", detail="%s want %d %d" % (tk.car(s, 24)["pos"], tx, tz))
            target = best[1]
            s.record("own car set down 2600 ahead of car %d" % target, detail=str(c))
            break
        wait_frames(s, 15)
    if not target:
        s.check("a driving civilian found", False); return
    p0 = tk.car(s, 24)["pos"]; mind = 1e9; trace = []
    t0 = time.time()
    while time.time() - t0 < WAIT:
        a_, b_ = tk.car(s, target)["pos"], tk.car(s, 24)["pos"]
        d = math.hypot(a_[0] - b_[0], a_[2] - b_[2]); mind = min(mind, d)
        trace.append((int(d), car(s, target)["ws"] >> 12))
        wait_frames(s, 3)
    p1 = tk.car(s, 24)["pos"]
    moved = math.hypot(p1[0] - p0[0], p1[2] - p0[2])
    txt = log_text(s)
    s.record("trace (distance, speed) every 10 frames", detail=str(trace[:60]))
    s.record("brake lines", detail=str(len([l for l in txt.splitlines() if "brakes for the empty car" in l])))
    s.screenshot("c226c_block")
    s.check("C226c: traffic car %d stopped before the empty own car (closest %d, own car pushed %d)" % (target, mind, moved),
            moved < 100 and mind > 300, str(trace[-5:]))
    s.check("alive", s.alive())


def run_engine(s):
    """C226e: a Driver 2 pack in a Driver 1 city (own engine in bank 0 slots 29 / 30): a taken traffic car must play the
    traffic car's engine (Driver 1's shared slots 1 / 2), the own car its pack engine again. CHI_C204_TEST_BRING=20."""
    tk = _take_mod()
    idx = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets" / "cars" / "index.bin"
    car_n = 0
    if idx.exists():
        b = idx.read_bytes(); n = struct.unpack_from("<I", b, 4)[0]
        for i in range(n):
            if b[8 + 84 * i + 80] == 2:
                car_n = i + 1; break
    s.record("pick", detail="list entry %d (first Driver 2 pack)" % car_n)
    s.menu("take_a_ride/%s/car=%d" % (CITY, car_n))
    s.wait_world(what=CITY); time.sleep(2.5)
    ch0 = lambda: s.word(0x800BD498 + 0x1C)
    slot = lambda k: s.word(0x800BCA74 + 16 * k)
    s.record("own car", detail="ch0 %x slot1 %x slot29 %x" % (ch0(), slot(1), slot(29)))
    s.check("C226e: the own pack car plays its own engine (slot 29)", slot(29) != 0 and ch0() == slot(29), "%x" % ch0())
    st, _ = tk.get_out(s, "own car")
    tk.run_for(s, 1.0)
    st = tk.take(s, "car with a driver", True)
    if st["foot"]:
        s.check("took a car", False); return
    s.hold("cross"); wait_frames(s, 30); s.release()
    s.audio("c226e_taken", secs=1.0)
    s.check("C226e: the taken Driver 1 car plays Driver 1's traffic engine (slot 1)", ch0() == slot(1), "ch0 %x slot1 %x slot29 %x" % (ch0(), slot(1), slot(29)))
    tk.stop(s)
    s.poke32(0x80097708, 0); s.poke32(0x8009770C, 0)
    st2, _ = tk.get_out(s, "taken car")
    tk.tap(s, "triangle", hold=0.15, after=2.5)                  # test aid '0': the own car beside Tanner
    st = tk.state(s)
    s.hold("cross"); wait_frames(s, 30); s.release()
    s.check("C226e: back in the own car: its pack engine again (slot 29)", not st["foot"] and st["car0"]["model"] == 0 and ch0() == slot(29),
            "foot %s ch0 %x slot29 %x" % (st["foot"], ch0(), slot(29)))
    s.check("alive", s.alive())


def run_iview(s):
    """C227 Interview e06 / e08 (Design's lows, CHOICE=1 / 3): the level's own car (no pack) with the choice word forced while
    the level loads (those two cars are not on the car list); LOWM[0] must be the c227 low; C170 LOW POLY (LOWP 0x800937D4)
    off / on screenshots of the player car = the low model as the game draws it."""
    import threading
    ch = int(os.environ.get("CHOICE", "1"))
    stop = []

    def poke():
        while not stop:
            try:
                if s.word(0x8009683C) != ch:
                    s.poke32(0x8009683C, ch)
            except Exception:
                pass
            time.sleep(0.01)
    th = threading.Thread(target=poke, daemon=True)
    th.start()
    try:
        s.menu("take_a_ride/interview")
    finally:
        stop.append(1); th.join(2)
    time.sleep(2.0)
    txt = log_text(s)
    m = re.findall(r"C227 level car low model \(city (\d+), choice (\d+)\): (\d+) B", txt)
    low0 = s.word(0x800A11F8)
    s.record("Interview", detail="CITY %d choice %d LOWM[0] %08x log %s" % (s.word(0x80096834), s.word(0x8009683C), low0, m[-1:] if m else None))
    s.check("C227: Interview choice %d has its low model (LOWM[0] set, c227 log line)" % ch,
            low0 != 0 and bool(m) and int(m[-1][1]) == ch, str(m[-1:]))
    s.screenshot("iview_e%02d_high" % (5 + ch))
    s.poke32(0x800937D4, 1); wait_frames(s, 20)
    s.screenshot("iview_e%02d_low" % (5 + ch))
    s.poke32(0x800937D4, 0)
    s.check("alive", s.alive())


def run_pitch(s):
    """C242: the player engine's pitch over a full-throttle run (CAR = pack stem, e.g. d1_miami_m05): voice 0 pitch register,
    channel 0 arg (+0x50) and rate (+0x44), wheel speed; samples.json + WAV. Compare cities offline (same car, same throttle)."""
    idx = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets" / "cars" / "index.bin"
    want = os.environ.get("CAR", "d1_miami_m05") + ".cpk"; car_n = 0
    b = idx.read_bytes(); n = struct.unpack_from("<I", b, 4)[0]
    for i in range(n):
        if b[8 + 84 * i: 8 + 84 * i + 32].split(b"\0")[0].decode() == want:
            car_n = i + 1; break
    s.record("pick", detail="%s = list entry %d" % (want, car_n))
    s.menu("take_a_ride/%s/car=%d" % (CITY, car_n))
    s.wait_world(what=CITY); time.sleep(2.0)
    out = []
    s.hold("cross")
    t0 = time.time()
    while time.time() - t0 < 6.0:
        r = s.d.cmd("spu_voices")
        v0 = next((v for v in r.get("voices", []) if v.get("v") == 0), {}) if isinstance(r, dict) else {}
        ws = struct.unpack("<i", s.ram(CAR0 + 0x104, 4))[0]
        arg = struct.unpack("<h", s.ram(0x800BD498 + 0x50, 2))[0]
        out.append((round(time.time() - t0, 2), ws >> 12, arg, s.word(0x800BD498 + 0x44), int(v0.get("pitch", "0x0"), 16),
                    v0.get("start")))
        time.sleep(0.08)
    s.release()
    import json as _json
    (s.dir / "pitch.json").write_text(_json.dumps(out))
    s.record("samples", detail=str(out[::8]))
    s.audio("c242_%s" % CITY, secs=3.0)
    s.check("alive", s.alive())


def run(s):
    if MODE == "pitch":
        run_pitch(s)
    elif MODE == "iview":
        run_iview(s)
    elif MODE == "engine":
        run_engine(s)
    elif MODE == "block":
        run_block(s)
    elif MODE == "snd":
        run_snd(s)
    elif MODE == "take":
        run_take(s)
