"""C247 (Infrastructure #63 08.11., user probe 44: 'in Rio the car honks don't work: held the horn, it played once, spamming it
afterwards doesn't play; some cars didn't honk'). Package = probe env + run_env. Take a Ride CITY (default rio):
phase own: R1 held HOLD s, then TAPS short presses; then Tanner gets out and takes a traffic car at its door (C245 test aid,
CHI_C245_TEST=1) and the same presses run in the taken car (phase taken). Per phase: voice 4 key-ons (frame, SPU address,
pitch) and end events (spu_events), the bank 0 horn slots 8 / 24..28, the WAV (tap 3 = SPU voices) and per press the
peak level of the WAV window after it (silent press = a press without a horn)."""
import math, os, struct, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
ENV = _session.probe_env()
ENV.setdefault("CHI_C204", "1")
ENV["CHI_C245_TEST"] = "1"
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "rio")
HOLD = float(os.environ.get("HOLD", "3"))
TAPS = int(os.environ.get("TAPS", "6"))
PHASES = os.environ.get("PHASES", "own,taken").split(",")
FC, CAR0, CSZ, REC, SFX = 0x800970D8, 0x8009B0A4, 0x18C, 0x80098950, 0x800BCA74
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def log_text(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def on_foot(s):
    return s.word(W_JOIN) == J_FOOT


def tap(s, *b, after=1.6):
    s.hold(*b); frames(s, 3); s.release(); time.sleep(after)


def get_out(s):
    for _ in range(4):
        tap(s, "up", "triangle", after=1.2)
        if on_foot(s):
            return True
    return False


def events(s, acc):
    r = s.d.cmd("spu_events", count=4096)
    for e in (r.get("events", []) if isinstance(r, dict) else []):
        if e.get("v") == 4:
            acc[e["seq"]] = dict(e, addr=int(e["addr"], 16), pitch=int(e["pitch"], 16))


def slots(s):
    raw = s.ram(SFX, 16 * 32)
    return {k: "%05X" % struct.unpack_from("<I", raw, 16 * k)[0] for k in (8, 24, 25, 26, 27, 28)}


def audio_frames(s):
    st = s.d.cmd("audio_stats")
    return int(st["taps"][0]["frames"])


def v4(s):
    r = s.d.cmd("spu_voices")
    for v in (r.get("voices", []) if isinstance(r, dict) else []):
        if v.get("v") == 4:
            return v
    return {}


def peak(path, t0, t1):
    import wave, array
    w = wave.open(str(path)); n = w.getnframes(); ch = w.getnchannels(); rate = w.getframerate()
    a = array.array("h", w.readframes(n))
    i0, i1 = int(t0 * rate) * ch, int(t1 * rate) * ch
    seg = a[max(0, i0):max(0, min(len(a), i1))]
    return max((abs(x) for x in seg), default=0)


def phase(s, tag):
    s.d.cmd("spu_events_reset")
    acc = {}
    st0 = audio_frames(s); t0 = time.time()
    marks = []
    horns = {int(v, 16) for k, v in slots(s).items() if int(v, 16)}
    seen = {}
    trace = []

    def poll(m):
        if os.environ.get("TRACE") == "1":
            raw = s.ram(0x80097080, 4); cnt = s.ram(0x80096FE4, 4); pad = s.ram(0x8009705C, 4)
            trace.append((s.word(FC), m, struct.unpack("<I", raw)[0], struct.unpack("<I", cnt)[0], "%04X" % (struct.unpack("<I", pad)[0] & 0xFFFF)))
        v = v4(s)
        st = v.get("start"); a = int(st, 16) if isinstance(st, str) else int(st or 0)
        if v.get("active") and a in horns:
            seen.setdefault(m, []).append(("%05X" % a, v.get("vol_l"), v.get("env", v.get("adsr_vol"))))
    s.hold("r1"); marks.append(("hold", time.time() - t0))
    te = time.time() + HOLD
    while time.time() < te:
        events(s, acc); poll("hold"); time.sleep(0.04)
    s.release(); time.sleep(0.8)
    events(s, acc)
    hold_kon = [acc[q] for q in sorted(acc) if acc[q]["kind"] == "KEYON"]
    f_taps = s.word(FC)
    s.d.cmd("spu_events_reset"); acc_t = {}
    per_press = []
    for k in range(TAPS):
        m = "tap%d" % k
        marks.append((m, time.time() - t0))
        s.hold("r1")
        tw = time.time()
        while not (s.word(0x8009705C) & 0x08) and time.time() - tw < 3.0:
            time.sleep(0.005)
        dense = []
        f0 = s.word(FC)
        while s.word(FC) < f0 + 4:
            if os.environ.get("TRACE") == "2":
                dense.append((s.word(FC), s.word(0x80097080), s.word(0x80096FE4), "%05X" % s.word(0x800BD498 + 0x84 * 4 + 0x1C), s.word(0x8009705C) & 0xFFFF))
        s.release()
        if dense:
            trace.append((m, sorted(set(dense))))
        tt = time.time() + 0.7
        while time.time() < tt:
            events(s, acc_t); poll(m); time.sleep(0.04)
        events(s, acc_t)
        per_press.append([e for e in acc_t.values() if e["kind"] == "KEYON"])
        acc.update({("t", k, q): v for q, v in acc_t.items()})
        s.d.cmd("spu_events_reset"); acc_t = {}
    if trace:
        s.record("trace (%s)" % tag, detail=str([t for t in trace if len(t) == 2 or t[1] != "hold"][:120]))
    s.record("voice 4 horn polls (%s)" % tag, detail=str({m: (len(v), v[:3]) for m, v in seen.items()}))
    sl = slots(s)
    pha = int(sl[27], 16) or int(sl[25], 16) or int(sl[8], 16)      # Driver 1 cities: the player's horn = entry 8
    hk = sorted({e["frame"] for e in hold_kon if e["addr"] == pha})
    heard = [any(e["addr"] == pha for e in pp) for pp in per_press]
    s.record("horn %05X key-ons (%s)" % (pha, tag), detail="hold %d %s / presses with a key-on %s" % (len(hk), hk[:12], heard))
    s.check("%s: the hold plays the horn (and restarts it after its end)" % tag, len(hk) >= 2, str(len(hk)))
    s.check("%s: every one of %d presses starts the horn" % (tag, TAPS), all(heard) and len(heard) == TAPS, str(heard))
    time.sleep(0.5); events(s, acc)
    secs = time.time() - t0
    p = s.dir / ("c247_%s.wav" % tag)
    try:
        st1 = audio_frames(s); n = st1 - st0
        s.d.cmd("audio_wav", path=str(p), tap=3, start=str(st0), count=str(n))
        rate = n / secs if secs else 44100
        pk = [(m, peak(p, t, t + (HOLD if m == "hold" else 0.6))) for m, t in marks]
        s.record("press peaks (%s)" % tag, detail=str(pk))
    except Exception as e:
        s.record("audio", ok=False, detail="no capture: %s" % e)
    ev = sorted(acc.values(), key=lambda e: (e["frame"], e["seq"]))
    kon = [e for e in ev if e["kind"] == "KEYON"]
    s.record("voice 4 (%s)" % tag, detail="key-ons %d: %s" % (len(kon), [(e["frame"], "%05X" % e["addr"], "%04X" % e["pitch"]) for e in kon[:40]]))
    s.record("ends (%s)" % tag, detail=str([(e["frame"], e["kind"], "%05X" % e["addr"]) for e in ev if e["kind"] != "KEYON"][:40]))
    s.record("slots (%s)" % tag, detail=str(slots(s)))
    ch4 = s.ram(0x800BD498 + 0x84 * 4, 0x84)
    s.record("channel 4 (%s)" % tag, detail="addr %05X time %d track %08X" % (struct.unpack_from("<I", ch4, 0x1C)[0],
             struct.unpack_from("<h", ch4, 0x42)[0], struct.unpack_from("<I", ch4, 0x5C)[0]))


def block_info(s):
    addr = size = None
    for l in log_text(s).splitlines():
        if "C204 block at" in l:
            addr = int(l.split("C204 block at ")[1].split()[0], 16); size = int(l.split("(")[1].split()[0])
    return addr, size


def take_civ(s):
    blk, size = block_info(s)
    me = s.ram(CAR0 + 0x18, 12); mx, _, mz = struct.unpack("<3i", me)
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
    tm = int(os.environ.get("TAKE_MODEL", "-1"))
    for n, v in ((1, 0), (2, tm), (3, -1), (4, -1), (0, best[1]), (5, 10)):
        s.poke32(t + 4 * n, v & 0xFFFFFFFF)
    frames(s, 3)
    tap(s, "triangle", after=2.0)
    return not on_foot(s)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.5)
    s.record("slots (start)", detail=str(slots(s)))
    for ph in PHASES:
        if ph == "own":
            phase(s, "own")
            continue
        tm = ph.split(":")[1] if ":" in ph else os.environ.get("TAKE_MODEL", "-1")
        os.environ["TAKE_MODEL"] = tm
        s.check("got out (%s)" % ph, get_out(s))
        time.sleep(0.5)
        s.check("took a car (%s)" % ph, take_civ(s))
        time.sleep(1.0)
        m = s.ram(CAR0 + 2, 1)[0]
        s.record("car 0 model (%s)" % ph, detail=str(m))
        phase(s, "taken m%d" % m)
