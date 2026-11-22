"""C540 WAV proof (#185): M9 'Leaving Chicago' from the real menu (c383_c388's start), felony FEL (4000) held, throttle held.
Polls Driver 1's speech channel 9 (FUN_8004D968's sample word 0x800BD498 + 9 x 0x84 + 0x1C) every 0.25 s; at the first
bank-3 (police radio) start + POST s - or at TCAP s when none comes (the ON run) - the last SECS s of SPU output are saved
(radio.wav, tap 0) together with the SPU voice list. The bank-3 samples themselves are read from SPU RAM (table 0x800BD074:
addr / size / loop / rate) and decoded (PS1 ADPCM) to ref_<n>.wav for c540_corr.py. Records the trigger time and voices."""
import importlib.util, os, struct, time, wave
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "9")
_T = Path(__file__).resolve().parent
_sp = importlib.util.spec_from_file_location("c383_for_c540", _T / "c383_c388.py")
C = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(C)
UM = C.UM
SESSION = C.SESSION
FEL = int(_E.get("FEL", "4000"))
SECS = float(_E.get("SECS", "14"))
POST = float(_E.get("POST", "5"))
TCAP = float(_E.get("TCAP", "60"))
LIMIT = float(_E.get("LIMIT", "100"))
BANK3 = 0x800BCA74 + 3 * 0x200
CH9 = 0x800BD498 + 9 * 0x84 + 0x1C
F0, F1 = (0, 60, 115, 98, 122), (0, 0, -52, -55, -60)


def adpcm(raw):
    out, s1, s2 = [], 0, 0
    for b in range(0, len(raw) - 15, 16):
        sh, fl = raw[b] & 15, min(raw[b] >> 4, 4)
        for i in range(28):
            nib = (raw[b + 2 + i // 2] >> (4 * (i & 1))) & 15
            v = ((nib << 12) & 0xFFFF)
            v = (v - 0x10000 if v & 0x8000 else v) >> sh
            v += (s1 * F0[fl] + s2 * F1[fl] + 32) >> 6
            v = max(-32768, min(32767, v)); out.append(v); s2, s1 = s1, v
        if raw[b + 1] & 1:
            break
    return out


def spu_read(s, addr, n):
    data = b""
    while len(data) < n:
        r = s.d.cmd("spu_ram", addr=addr + len(data), len=min(4096, n - len(data)))
        data += bytes.fromhex(r["hex"])
    return data


def run(s):
    C.wait_control(s)
    tab = s.ram(BANK3, 32 * 16)
    ents = [struct.unpack_from("<4I", tab, 16 * i) for i in range(32)]
    b3 = {e[0]: i for i, e in enumerate(ents) if e[0] and e[1]}
    for i, (addr, size, _loop, rate) in enumerate(ents):
        if not addr or not size or size > 0x10000:
            continue
        pcm = adpcm(spu_read(s, addr, size))
        with wave.open(str(s.dir / ("ref_%02d.wav" % i)), "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate or 11025)
            w.writeframes(struct.pack("<%dh" % len(pcm), *pcm))
    s.record("refs", detail="%d bank-3 samples decoded, rates %s" % (len(b3), sorted({e[3] for e in ents if e[0]})))
    s.hold("cross")
    t0, last, trig, cap = time.time(), s.word(CH9), None, None
    starts = []
    while time.time() - t0 < LIMIT:
        UM.poke(s, C.FELONY, FEL)
        a = s.word(CH9)
        if a != last:
            last = a
            if a in b3:
                starts.append((round(time.time() - t0, 1), b3[a]))
                if trig is None:
                    trig = time.time() - t0
        due = (trig is not None and time.time() - t0 >= trig + POST) or (trig is None and time.time() - t0 >= TCAP)
        if due and cap is None:
            vo = s.d.cmd("spu_voices").get("voices", [])
            act = ["v%d %s pitch %s vol %s" % (v["v"], v.get("addr", v.get("start", "")), v.get("pitch"), max(abs(int(v.get("vol_cur_l", 0))), abs(int(v.get("vol_cur_r", 0)))))
                   for v in vo if v.get("active")]

            r = s.d.cmd("audio_stats")
            frames = int(r["taps"][0]["frames"]); n = int(SECS * 44100)
            s.d.cmd("audio_wav", path=str(s.dir / "radio.wav"), tap=0, start=str(max(0, frames - n)), count=str(n))
            f3 = int(r["taps"][min(3, len(r["taps"]) - 1)]["frames"]) if len(r["taps"]) > 3 else frames
            s.d.cmd("audio_wav", path=str(s.dir / "radio_t3.wav"), tap=3, start=str(max(0, f3 - n)), count=str(n))
            cap = time.time() - t0
            s.record("capture", detail="at %.1f s (first radio start %s), last %.0f s; active voices: %s" % (cap, trig, SECS, " | ".join(act)))
            break
        time.sleep(0.25)
    s.release()
    s.record("radio starts", detail="%d %s" % (len(starts), starts[:8]))
    s.check("captured", cap is not None)
    s.check("alive", s.alive())
