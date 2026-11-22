"""C276 (Infrastructure #82, 09.11., user probe 45): a traffic car blocked by Tanner on foot honks, in every city (Driver 2
civ_ai.c SetUpCivCollFlags: the car's look-ahead box touches Tanner's 60 x 60 collider while it is not THRUST_STOP -> a horn,
at most two cars at a time, a car again only after its horn ended + Random2 % 30 frames; carPauseCnt makes it wait).
CITY Take a Ride (any of the 8), the probe package (PROBE, default 'd2 cities 45') + CHI_C204=1 (on foot). Tanner gets out
(UP + TRIANGLE), is set down 2600 ahead of the nearest driving traffic car on its line (the C204 block's t.x / t.z, as
c204_traffic), then stands WAIT s (default 20) while the SPU's voice-4 key-ons (the horn voice of the plugin's traffic horn
step) whose sample is one of the bank's horn slots (SFX 6 / 7 / 8 / 24..28) are counted and tap 3 (SPU voices) is captured to a WAV
(internal capture, the game stays muted). PASS: a car stopped in front of Tanner (none drove through him) and >= 1 horn
key-on while he blocked it (+ the WAV louder than the quiet window before)."""
import math, os, struct, time
from runner import session as _session

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("PROBE", "d2 cities 45")
ENV = _session.probe_env()
ENV["CHI_C204"] = "1"
SESSION = dict(day=os.path.basename(ENV.get("CHI_DAY_LEV", "var_m45_chi_day.lev")), night="var_m45_chi_night.lev",
               s4=True, dev_mode=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")
WAIT = float(os.environ.get("WAIT", "20"))
FC, CAR0, CSZ, REC, SFX = 0x800970D8, 0x8009B0A4, 0x18C, 0x80098950, 0x800BCA74
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def log_text(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def car(s, i):
    raw = s.ram(CAR0 + i * CSZ, 0x110)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    return dict(x=x, z=z, h=struct.unpack_from("<i", raw, 0xF8)[0] & 4095, ws=struct.unpack_from("<i", raw, 0x104)[0], model=raw[2])


def horn_slots(s):
    raw = s.ram(SFX, 16 * 32)
    return {struct.unpack_from("<I", raw, 16 * k)[0] for k in (6, 7, 8, 24, 25, 26, 27, 28)} - {0}


def keyons(s, acc):
    r = s.d.cmd("spu_events", count=4096)
    for e in (r.get("events", []) if isinstance(r, dict) else []):
        if e.get("v") == 4 and e.get("kind") == "KEYON":
            acc[e["seq"]] = int(e["addr"], 16)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    for _ in range(4):
        s.hold("up", "triangle"); frames(s, 3); s.release(); frames(s, 40)
        if s.word(W_JOIN) == J_FOOT:
            break
    s.check("got out", s.word(W_JOIN) == J_FOOT)
    blk = None
    for _ in range(40):
        ls = [l for l in log_text(s).splitlines() if "C204 block at" in l]
        if ls:
            blk = int(ls[-1].split("C204 block at ")[1].split()[0], 16); break
        time.sleep(0.25)
    horns = horn_slots(s)
    s.record("horn slots", detail=" ".join("%05X" % a for a in sorted(horns)))
    _, quiet = s.audio("quiet", secs=3.0, tap=3)
    target = None
    for attempt in range(40):
        me = car(s, 0); raw = s.ram(REC, 22 * 0x50); best = None
        for i in range(22):
            if raw[i * 0x50 + 1] not in (2, 3, 10) or not 2 <= (raw[i * 0x50 + 0x10] & 7) <= 5 or raw[i * 0x50 + 5]:
                continue
            c = car(s, i + 1)
            d = math.hypot(c["x"] - me["x"], c["z"] - me["z"])
            if (c["ws"] >> 12) > 40 and d < 15000 and (best is None or d < best[0]):
                best = (d, i + 1, c)
        if best and blk:
            c = best[2]; a = c["h"] * math.pi / 2048
            tx, tz = int(c["x"] + math.sin(a) * 2600), int(c["z"] + math.cos(a) * 2600)
            s.poke32(blk + 60, tx & 0xFFFFFFFF); s.poke32(blk + 68, tz & 0xFFFFFFFF)
            s.record("Tanner set down in front of car %d" % best[1], detail="car %s -> tanner %d %d" % (c, tx, tz))
            target = best[1]
            break
        frames(s, 15)
    s.check("a driving car to block", target is not None)
    if target is None:
        return
    s.d.cmd("spu_events_reset")
    acc, trace, t0 = {}, [], time.time()
    a0 = int(s.d.cmd("audio_stats")["taps"][0]["frames"])
    while time.time() - t0 < WAIT:
        keyons(s, acc)
        me, c = car(s, 0), car(s, target)
        trace.append((round(time.time() - t0, 1), int(math.hypot(c["x"] - me["x"], c["z"] - me["z"])), c["ws"] >> 12))
        time.sleep(0.1)
    keyons(s, acc)
    n = int((time.time() - t0) * 44100)
    path = s.dir / "blocking.wav"
    s.d.cmd("audio_wav", path=str(path), tap=3, start=str(a0), count=str(n))
    m = _session.wav_metrics(path) if path.exists() else {}
    s.screenshot("blocking")
    hk = [a for _, a in sorted(acc.items()) if a in horns]
    s.record("trace (t, dist, speed)", detail=str(trace[::10]))
    s.record("voice-4 key-ons", detail="%d (horn samples %d): %s" % (len(acc), len(hk), " ".join("%05X" % a for a in hk[:12])))
    s.record("audio", detail="quiet %s | blocking %s" % (quiet, m))
    mind = min(d for _, d, _ in trace)
    stopped = any(d < 2000 and abs(v) <= 1 for _, d, v in trace)
    s.check("no car drove through Tanner (closest %d)" % mind, mind > 250)
    s.check("the car stopped in front of Tanner", stopped, str(trace[-3:]))
    s.check("it honked (horn key-ons on voice 4: %d)" % len(hk), len(hk) >= 1)
    s.record("audible", ok=m.get("peak", 0) > quiet.get("peak", 0), detail="blocking peak %s vs quiet peak %s" % (m.get("peak"), quiet.get("peak")))
    s.check("alive", s.alive())
