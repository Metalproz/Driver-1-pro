"""C191 horn timing (Polish 02.11.; user 'd2 cities 25': some Driver 2 horns sound glitchy in Driver 1 maps). Take a Ride CITY
with car list row CAR, R1 held HOLD s: voice 4's key-ons / end events (spu_events: frame, address, pitch) vs the pack's own
horn (SNDB kind 2: size, rate -> length in game frames). Phase A = as built (Driver 1 re-keys its horn every 11 game frames,
counter 0x80096FE4; the plugin retargets voice 4 onto the pack horn in the next vblank). Phase B = the proposed fix emulated
from the test: right after each Driver 1 re-key the counter is set to the pack horn's own length (Driver 2's DealWithHorn
restarts the horn only when its voice is off). WAV of both phases (tap 3 = SPU voices)."""
import glob, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c166_pack_sweep import chunks

CITY = os.environ.get("CITY", "miami")
CAR = int(os.environ.get("CAR", "45"))
HOLD = float(os.environ.get("HOLD", "4"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
SFX_TAB, HCNT, FRAME = 0x800BCA74, 0x80096FE4, 0x800970D8


def horn_of(pk):
    snd = pk.get("SNDB", b"")
    if not snd:
        return None
    k, q = struct.unpack_from("<I", snd, 0)[0], 4
    for _ in range(k):
        kind, rt, lp, z = struct.unpack_from("<4I", snd, q)
        if kind == 2:
            s = snd[q + 16: q + 16 + z]
            end = next((i for i in range(len(s) // 16) if s[16 * i + 1] & 1), len(s) // 16 - 1)
            return dict(size=z, rate=rt, loop=lp, blocks=end + 1, head=s[:256], data=s)
        q += 16 + ((z + 3) & ~3)
    return None


def events(s, acc):
    r = s.d.cmd("spu_events", count=4096)
    for e in (r.get("events", []) if isinstance(r, dict) else []):
        if e.get("v") == 4:
            acc[e["seq"]] = dict(e, addr=int(e["addr"], 16), pitch=int(e["pitch"], 16))


def phase(s, tag, horn, fix_frames):
    s.d.cmd("spu_events_reset")
    f0 = s.word(FRAME)
    s.hold("r1")
    t_end, last, writes, acc, tq = time.time() + HOLD, None, 0, {}, 0.0
    while time.time() < t_end:
        if time.time() - tq > 0.05:
            events(s, acc); tq = time.time()
        if fix_frames:
            c = s.word(HCNT)
            if c and c <= 11 and (not last or c > last):    # Driver 1 just re-keyed (counter jumped to 11)
                s.d.cmd("write_ram", addr="0x%08X" % HCNT, val=max(1, fix_frames - (11 - c)) & 0xFF)
                writes += 1
                c = s.word(HCNT)
            last = c
        else:
            time.sleep(0.02)
    s.release()
    f1 = s.word(FRAME)
    events(s, acc)
    ev = [acc[k] for k in sorted(acc)]
    time.sleep(0.6)
    try:                                                   # the whole hold + 0.6 s (WAV for listening)
        st = s.d.cmd("audio_stats"); fr = int(st["taps"][0]["frames"]); n = int((HOLD + 1.0) * 44100)
        p = s.dir / ("horn_%s.wav" % tag)
        s.d.cmd("audio_wav", path=str(p), tap=3, start=str(max(0, fr - n)), count=str(n))
        from runner.session import wav_metrics
        s.record("audio", detail="%s %s" % (p.name, wav_metrics(p) if p.exists() else "missing"))
    except Exception as e:
        s.record("audio", detail="no capture: %s" % e)
    kon = [e for e in ev if e["kind"] == "KEYON"]
    ends = [e for e in ev if e["kind"] in ("END_STOP", "END_LOOP")]
    want = horn.get("at") or None
    on_own = [e for e in kon if want and e["addr"] == want]
    on_other = [e for e in kon if not (want and e["addr"] == want)]
    gaps = [b["frame"] - a["frame"] for a, b in zip(on_own, on_own[1:])]
    pitches = sorted({"%04X" % e["pitch"] for e in on_own})
    if on_own:
        e = on_own[0]
        s.record("keyon", detail="%s own-horn key-on: adsr %s / %s, vol %s / %s" % (tag, e["adsr_lo"], e["adsr_hi"], e["vol_l"], e["vol_r"]))
    s.record("phase", detail="%s: game frames %d, voice 4 key-ons %d (own horn %d, other %s), own-horn gaps (vblanks) %s, "
             "key-on pitches %s, end events %d, counter writes %d" % (
                 tag, f1 - f0, len(kon), len(on_own), ["%05X" % a for a in sorted({e["addr"] for e in on_other})], gaps[:12], pitches, len(ends), writes),
             kon=[(e["frame"], "%05X" % e["addr"], "%04X" % e["pitch"]) for e in kon[:40]], ends=[(e["frame"], e["kind"], "%05X" % e["addr"]) for e in ends[:40]])
    return kon, on_own, on_other, gaps, pitches


def run(s):
    idx = glob.glob(str(s.copy_dir / "**" / "assets" / "cars" / "index.bin"), recursive=True)[0]
    b = open(idx, "rb").read()
    f = b[8 + 84 * (CAR - 1): 40 + 84 * (CAR - 1)].split(b"\0")[0].decode()
    pk = chunks(open(os.path.join(os.path.dirname(idx), f), "rb").read())
    game, _c, _m, flags = struct.unpack_from("<4i", pk["INFO"], 0)
    horn = horn_of(pk) if game == 2 else None
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(3)
    if not horn:
        s.record("car", ok=False, detail="%s: no Driver 2 horn (game %d flags %X)" % (f, game, flags)); return
    sec = horn["blocks"] * 28 / horn["rate"]
    frames = int(sec * 30 + 0.999) + 1                     # game frames (30 Hz) + Driver 2's stop / start frame
    pitch = horn["rate"] * 4096 // 44100
    # where the plugin put the pack horn: slot 27 (D1 city) / the pick's bank horn (D2 city) = the address whose bytes match
    at = 0
    for slot in (27, 25, 24, 26, 28):
        a = s.word(SFX_TAB + 16 * slot)
        if a:
            r = s.d.cmd("spu_ram", addr=a, len=256)
            if isinstance(r, dict) and bytes.fromhex(r.get("hex", ""))[:len(horn["head"])] == horn["head"]:
                at = a; break
    horn["at"] = at
    if at:                                                 # the whole sample in SPU RAM (C191: 'loads completely')
        got = b""
        for o in range(0, horn["size"], 4096):             # spu_ram returns at most 4096 B per call
            r = s.d.cmd("spu_ram", addr=at + o, len=min(4096, horn["size"] - o))
            got += bytes.fromhex(r.get("hex", "")) if isinstance(r, dict) else b""
        s.check("horn bytes complete in SPU RAM (%d B)" % horn["size"], got == horn["data"],
                "first diff at %s" % next((i for i, (x, y) in enumerate(zip(got, horn["data"])) if x != y), len(got)))
    s.record("car", detail="%s game %d: horn %d B @%d Hz, %d blocks to the end flag = %.3f s = %d game frames, want pitch 0x%04X, "
             "at SPU %05X" % (f, game, horn["size"], horn["rate"], horn["blocks"], sec, frames, pitch, at))
    kon, own, other, gaps, pitches = phase(s, "asbuilt", horn, 0)
    s.check("as built: voice 4 plays the own horn", bool(own), "")
    s.record("asbuilt", detail="re-key every %s vblanks (horn %.0f vblanks), foreign key-ons %d, wrong-pitch key-ons %d" % (
        sorted(set(gaps)), sec * 60, len(other), sum(1 for e in own if e["pitch"] != pitch)))
    time.sleep(1.0)
    kon, own, other, gaps, pitches = phase(s, "fixed", horn, frames)
    s.record("fixed", detail="re-key every %s vblanks (horn %.0f vblanks), foreign key-ons %d" % (sorted(set(gaps)), sec * 60, len(other)))
