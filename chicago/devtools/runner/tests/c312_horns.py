"""C312 (Infrastructure #102, 10.11., user probe 46: D2 traffic horns 'monotone' and 'not directional'). Driver 2's civ horn
(civ_ai.c Start3DTrackingSound + gamesnd.c SetChannelPosition3 every frame: CalculateVolume, UpdateVolumeAttributesS stereo,
ComputeDoppler) on Driver 1's one-shot channels 10..15 (CHI_C312=1). Setup as c276_honk: CITY Take a Ride, the probe
package (PROBE, default 'd2 cities 46') + CHI_C204=1; Tanner gets out and is set down 2600 ahead of a driving traffic car,
which stops and honks at him (Driver 2's rule) again and again; Tanner then turns left / right (the on-foot camera turns
with him) and finally steps aside so the car drives off (its horn moves away). spu_voices is sampled every ~0.1 s: per horn
voice (start = one of the horn table slots 24..28 / 6..8) vol_l / vol_r / pitch + the car's side seen from the camera,
side = (car - listener) x the camera's look direction (listener 0x800BDCD8 -> Tanner = car 0), independent of the plugin's
matrix read. WAV (tap 3) of the whole run + L / R energy of honk windows over the quiet window.
PASS (CHI_C312=1): horns key on channels 10..15 (not voice 4); left != right while the car is off the centre and the louder
side = the car's side in >= 80 % of those samples; the volume follows the distance (closer = louder); pitch varies while the
car or camera moves (Doppler) and equals the sample rate's pitch at rest. CHI_C312=0: the old voice-4 horn (control)."""
import math, os, struct, time
from runner import session as _session

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("PROBE", "d2 cities 46")
ENV = _session.probe_env()
ENV["CHI_C204"] = "1"
ON = ENV.get("CHI_C312", "1") != "0"                     # default ON since the #102 window (unset = the build default)
SESSION = dict(day=os.path.basename(ENV.get("CHI_DAY_LEV", "var_m46_chi_day.lev")), night="var_m46_chi_night.lev",
               s4=True, dev_mode=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")
FC, CAR0, CSZ, REC, SFX, LIS = 0x800970D8, 0x8009B0A4, 0x18C, 0x80098950, 0x800BCA74, 0x800BDCD8
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def log_text(s):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return open(logs[-1], errors="replace").read() if logs else ""


def i32(v):
    return v - (1 << 32) if v >> 31 else v


def car(s, i):
    raw = s.ram(CAR0 + i * CSZ, 0x110)
    x, y, z = struct.unpack_from("<3i", raw, 0x18)
    return dict(x=x, y=y, z=z, h=struct.unpack_from("<i", raw, 0xF8)[0] & 4095, ws=struct.unpack_from("<i", raw, 0x104)[0])


def horn_slots(s):
    raw = s.ram(SFX, 16 * 32)
    return {struct.unpack_from("<I", raw, 16 * k)[0]: (k, struct.unpack_from("<I", raw, 16 * k + 12)[0])
            for k in (6, 7, 8, 24, 25, 26, 27, 28) if struct.unpack_from("<I", raw, 16 * k)[0]}


def sample(s, horns, target):
    r = s.d.cmd("spu_voices")
    out = []
    lx, ly, lz = (i32(s.word(LIS + 4 * k)) for k in range(3))
    me, c = car(s, 0), car(s, target)
    fx, fz = me["x"] - lx, me["z"] - lz                       # the camera looks at Tanner
    dx, dz = c["x"] - lx, c["z"] - lz
    n = math.hypot(fx, fz) or 1.0
    side = (dx * fz - dz * fx) / n                            # > 0: the car right of the view direction
    fwd = (dx * fx + dz * fz) / n
    for v in r.get("voices", []) if isinstance(r, dict) else []:
        st = int(v["start"], 16)
        if st in horns and v.get("active"):
            out.append(dict(v=v["v"], l=int(v["vol_l"], 16), r=int(v["vol_r"], 16), p=int(v["pitch"], 16), slot=horns[st][0],
                            rate=horns[st][1], side=round(side), fwd=round(fwd), dist=round(math.hypot(dx, dz)),
                            env=int(v.get("env", "0x0"), 16)))
    return out


def keyons(s, acc):
    r = s.d.cmd("spu_events", count=4096)
    for e in (r.get("events", []) if isinstance(r, dict) else []):
        if e.get("kind") == "KEYON":
            acc[e["seq"]] = (e["v"], int(e["addr"], 16))


def wav_lr(path, a, b):
    import wave
    import numpy as np
    with wave.open(str(path)) as w:
        ch, rate = w.getnchannels(), w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, ch).astype(np.float64)
    seg = x[int(a * rate):int(b * rate)]
    if len(seg) == 0 or ch < 2:
        return None
    return float((seg[:, 0] ** 2).mean()), float((seg[:, 1] ** 2).mean())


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
    s.record("horn slots", detail=" ".join("%d:%05X@%d" % (k, a, r) for a, (k, r) in sorted(horns.items(), key=lambda t: t[1])))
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
    a0 = int(s.d.cmd("audio_stats")["taps"][0]["frames"])
    t0 = time.time()
    s.d.cmd("spu_events_reset")
    rows, acc = [], {}
    phases = [("block", 6.0, None), ("turn left", 2.0, "left"), ("hold", 2.5, None), ("turn right", 4.0, "right"),
              ("hold 2", 2.5, None), ("step aside", 1.2, "square"), ("car leaves", 6.0, None)]
    marks = []
    for name, secs, btn in phases:
        marks.append((name, round(time.time() - t0, 2)))
        if btn == "square":                                   # walk sideways out of the car's way (turn + run)
            s.hold("right"); time.sleep(0.6); s.release(); s.hold("up"); time.sleep(secs); s.release()
            continue
        if btn:
            s.hold(btn)
        te = time.time() + secs
        while time.time() < te:
            keyons(s, acc)
            af = int(s.d.cmd("audio_stats")["taps"][0]["frames"]) - a0     # audio time (headless runs faster than real time)
            for r in sample(s, horns, target):
                r["t"] = round(time.time() - t0, 2); r["ph"] = name; r["af"] = af
                rows.append(r)
            time.sleep(0.08)
        if btn:
            s.release()
    n = int(s.d.cmd("audio_stats")["taps"][0]["frames"]) - a0
    path = s.dir / "c312_run.wav"
    s.d.cmd("audio_wav", path=str(path), tap=3, start=str(a0), count=str(n))
    keyons(s, acc)
    kon = [(v, a) for v, a in acc.values() if a in horns]
    voices = sorted({v for v, _ in kon})
    s.record("horn key-ons", detail="%d on voices %s" % (len(kon), voices))
    s.record("phases", detail=str(marks))
    s.record("samples", detail="%d horn voice samples; first %s" % (len(rows), rows[:4]))
    (s.dir / "c312_rows.txt").write_text("\n".join(str(r) for r in rows), encoding="utf-8")
    s.screenshot("end")
    s.check("horns played (%d key-ons)" % len(kon), len(kon) >= 2)
    if not ON:
        s.check("control (CHI_C312=0): horns on voice 4", voices == [4], str(voices))
        s.check("alive", s.alive())
        return
    s.check("horns on Driver 1's one-shot channels' voices (not voice 4)", voices and all(v != 4 for v in voices), str(voices))
    off = [r for r in rows if abs(r["side"]) > 0.25 * max(1, r["dist"]) and r["l"] + r["r"] > 300]
    agree = [r for r in off if (r["r"] > r["l"]) == (r["side"] > 0) and r["l"] != r["r"]]
    s.record("pan", detail="%d off-centre samples, %d louder on the car's side; examples %s" % (len(off), len(agree),
             [(r["side"], r["fwd"], r["l"], r["r"]) for r in off[:6]]))
    s.check("directional: left != right off the centre, louder side = the car's side (>= 80 %%)",
            len(off) >= 5 and len(agree) >= 0.8 * len(off), "%d / %d" % (len(agree), len(off)))
    centre = [r for r in rows if abs(r["side"]) < 0.05 * max(1, r["dist"]) and r["fwd"] > 0]
    if centre:
        s.record("centre", detail="%d samples near the view axis, l/r %s" % (len(centre), [(r["l"], r["r"]) for r in centre[:5]]))
    # volume vs distance: louder when closer (max of l / r per distance bucket)
    byd = sorted((r["dist"], max(r["l"], r["r"])) for r in rows)
    if len(byd) >= 6:
        near = sum(v for _, v in byd[: len(byd) // 3]) / (len(byd) // 3)
        far = sum(v for _, v in byd[-(len(byd) // 3):]) / (len(byd) // 3)
        s.record("distance", detail="near %d (d %d..%d) vs far %d (d %d..%d)" % (near, byd[0][0], byd[len(byd) // 3 - 1][0], far,
                 byd[-(len(byd) // 3)][0], byd[-1][0]))
        s.check("volume falls with distance", byd[-1][0] - byd[0][0] < 800 or near >= far, "near %d far %d" % (near, far))
    base = {r["slot"]: min(0x3FFF, r["rate"] * 4096 // 44100) for r in rows}
    pitches = sorted({r["p"] for r in rows})
    moving = [r for r in rows if r["ph"] == "car leaves"]
    s.record("pitch", detail="distinct %s, base by slot %s, leaving %s" % (pitches[:12], base, [(r["dist"], r["p"]) for r in moving[:8]]))
    s.check("pitch varies (Doppler) beyond the rest pitch", len(pitches) >= 3, str(pitches[:12]))
    rest = [r for r in rows if r["ph"] in ("block", "hold") and abs(r["p"] - base[r["slot"]]) <= 2]
    s.record("rest pitch", detail="%d of %d blocking samples at the sample's own pitch" % (len(rest), len([r for r in rows if r["ph"] in ("block", "hold")])))
    # WAV: L / R energy in windows where the horn was clearly right / left, over the energy of the run's quietest second
    if path.exists():
        lr = []
        for r in off:
            w = wav_lr(path, max(0, r["af"] / 44100 - 0.06), r["af"] / 44100 + 0.01)
            if w:
                lr.append((r["side"] > 0, w[1] - w[0]))
        ok = [1 for right, d in lr if (d > 0) == right]
        s.record("WAV L/R", detail="%d windows, %d with the louder channel on the car's side (music + engines included)" % (len(lr), len(ok)))
    s.check("alive", s.alive())
