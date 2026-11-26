"""C643 / C644 (Infrastructure #209, user probe-58 feedback 23.11.): police audio in a Driver 2 city. Take a Ride CITY (NIGHT=1),
phase 1 = every Driver 1 police-radio trigger id (IDS, default 0..10 = the 11 samples of Driver 1's bank 3 = VOICES lump 1, the ids its
felony / pursuit / chatter code pushes) queued one by one into Driver 1's speech queue 0x800BC9BC (the runner writes the queue
words, no game code changed); phase 2 = SECS of a real chase (felony FEL held, bot driving) with the real triggers. Every SPU
KEYON (voice, start address, pitch) is collected from the spu_events ring; at the end the bank-3 table, the bank-0 siren entry
and the SPU RAM of the radio block / siren area are saved for tools/an643.py (devtest/infra209), plus one WAV (tap 3) per phase.
Check: ON (CHI_C643=1) = every channel-9 start is a C139 slot start at a Driver 2 rate (5000 / 6000 Hz -> pitch 0x1D0 / 0x22D) and
no Driver 1 radio address / rate is used; OFF = report only (the probe-58 state)."""
import json, os, time

CITY = os.environ.get("CITY", "rio")
NIGHT = os.environ.get("NIGHT") == "1"
SECS = float(os.environ.get("SECS", "60"))
FEL = int(os.environ.get("FEL", str(0x800)))
IDS = [int(x) for x in os.environ.get("IDS", "0,1,2,3,4,5,6,7,8,9,10").split(",") if x != ""]
FELONY, QUEUE, CH9 = 0x80097708, 0x800BC9BC, 0x800BD498 + 0x84 * 9
BANK3 = 0x800BD074
from runner import session as _session
ENV = _session.probe_env()
ENV["CHI_U2_LOG"] = "1"
SESSION = dict(day=os.environ.get("DAY", "var_m57_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m57_chi_night.lev"), s4=True, env=ENV)
TAG = "%s_%s" % (CITY, "night" if NIGHT else "day")


def glog(s, key):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if key in l]
    except OSError:
        return []


class Ev:
    def __init__(s_, s):
        s_.s, s_.seen, s_.keyons = s, 0, []
        st = s.d.cmd("spu_events", count=1)
        ev = st.get("events") or []
        s_.seen = int(ev[-1]["seq"]) if ev else 0

    def poll(s_, phase):
        r = s_.s.d.cmd("spu_events", count=4096)
        for e in r.get("events") or []:
            q = int(e["seq"])
            if q <= s_.seen:
                continue
            if e["kind"] == "KEYON":
                s_.keyons.append(dict(phase=phase, frame=e["frame"], v=e["v"], addr=e["addr"], pitch=e["pitch"]))
        evs = r.get("events") or []
        if evs:
            s_.seen = max(s_.seen, int(evs[-1]["seq"]))


def wav(s, name, secs):
    st = s.d.cmd("audio_stats"); fr = int(st["taps"][0]["frames"]); n = int(min(secs, 90) * 44100)
    p = s.dir / ("%s_%s.wav" % (TAG, name))
    s.d.cmd("audio_wav", path=str(p), tap=3, start=str(max(0, fr - n)), count=str(n))
    return p


PHASES = os.environ.get("PHASES", "ids,chase").split(",")   # ids | chase | restart (pause -> Restart: Driver 1 reloads the level)


def run(s):
    s.menu("take_a_ride/%s%s%s" % (CITY, "/night" if NIGHT else "", "/spawn=" + os.environ["SPAWN"] if os.environ.get("SPAWN") else ""))
    s.wait_world(what=CITY)
    time.sleep(3)
    rl = int(ENV.get("CHI_C643_RELOAD", "0") or 0)       # test aid: Driver 1's bank-3 load replayed at frame rl (the user's order)
    t0 = time.time()
    while rl and s.word(0x800970D8) < rl + 30 and time.time() - t0 < 60:
        time.sleep(0.5)
    s.record("level", detail=" | ".join(glog(s, "C139 city")[-1:] + glog(s, "C643")[-3:]))
    ev = Ev(s)
    tab0 = s.ram(BANK3, 0x200)
    (s.dir / ("%s_bank3_start.bin" % TAG)).write_bytes(tab0)
    pushes, wavs, nres, sirens = [], [], 0, []
    for ph in PHASES:
        tag = ph + ("_r%d" % nres if nres else "")
        if ph == "restart":
            nres += 1
            for b in ("start", "down", "cross", "left", "cross"):
                s.press(b, gap=0.8)
            s.wait_world(what="restart"); time.sleep(3)
            s.record("restart", detail=" | ".join(glog(s, "C139")[-4:] + glog(s, "C643")[-3:]))
            (s.dir / ("%s_bank3_restart%d.bin" % (TAG, nres))).write_bytes(s.ram(BANK3, 0x200))
            continue
        if ph == "ids":
            t_ph1 = time.time()
            s.poke32(FELONY, FEL)
            for i in IDS:                               # Driver 1's trigger ids one by one
                t0 = time.time()
                while time.time() - t0 < 6 and (s.word(QUEUE) != 0 or (s.ram(CH9 + 0x42, 2)[0] | s.ram(CH9 + 0x42, 2)[1])):
                    ev.poll(tag); time.sleep(0.25)
                s.d.cmd("write_ram", addr="0x%08X" % (QUEUE + 4), val=i & 0xFF)
                for k in range(1, 4):
                    s.d.cmd("write_ram", addr="0x%08X" % (QUEUE + 4 + k), val=0)
                s.d.cmd("write_ram", addr="0x%08X" % QUEUE, val=1)
                s.record("queue", detail="Driver 1 radio id %d queued" % i)
                pushes.append((tag, i, time.time()))
                t1 = time.time()
                while time.time() - t1 < 4.0:
                    ev.poll("%s:id%d" % (tag, i)); time.sleep(0.25)
            w = wav(s, tag, time.time() - t_ph1 + 1); wavs.append((w.name, time.time(), time.time() - t_ph1 + 1))
            continue
        t0 = time.time()                                # chase: the real triggers
        s.poke32(FELONY, FEL)

        def on_tick(st):
            if s.word(FELONY) < FEL // 2:
                s.poke32(FELONY, FEL)
            ev.poll(tag)
            if len(sirens) < 400:                       # the siren loops (channels 5 / 6: keyed once, then pitch / volume moved)
                try:
                    vs = s.d.cmd("spu_voices").get("voices") or []
                    for v in vs:
                        if v.get("v") in (5, 6) and (v.get("vol_cur_l") or v.get("vol_cur_r")):
                            sirens.append(dict(phase=tag, v=v["v"], start=v.get("start"), pitch=v.get("pitch"), vol=(v.get("vol_cur_l"), v.get("vol_cur_r"))))
                except Exception:
                    pass
            return False

        while time.time() - t0 < SECS:
            try:
                s.drive(min(10.0, SECS - (time.time() - t0)), want=s.car(0)[3], on_tick=on_tick)
            except Exception as ex:
                s.record("drive", ok=False, detail=repr(ex)); time.sleep(2)
        ev.poll(tag)
        w = wav(s, tag, SECS + 2); wavs.append((w.name, time.time(), SECS + 2))
    w1 = w2 = w
    s.screenshot(TAG + "_chase")
    tab = s.ram(BANK3, 0x200)
    (s.dir / ("%s_bank3_end.bin" % TAG)).write_bytes(tab)
    (s.dir / ("%s_bank0.bin" % TAG)).write_bytes(s.ram(0x800BCA74, 0x200))
    spu = bytearray()
    for a in range(0x42410, 0x52410, 4096):
        spu += bytes.fromhex(s.d.cmd("spu_ram", addr=a, len=4096)["hex"])
    (s.dir / ("%s_spu_radio.bin" % TAG)).write_bytes(bytes(spu))
    sir = bytearray()
    for a in range(0x1C000, 0x24000, 4096):
        sir += bytes.fromhex(s.d.cmd("spu_ram", addr=a, len=4096)["hex"])
    (s.dir / ("%s_spu_1C000.bin" % TAG)).write_bytes(bytes(sir))
    (s.dir / ("%s_keyons.json" % TAG)).write_text(json.dumps(dict(keyons=ev.keyons, pushes=pushes, wavs=wavs, sirens=sirens)))
    s.poke32(FELONY, 0)
    time.sleep(2.0)
    k9 = [k for k in ev.keyons if k["v"] == 9]
    d1addr = {0x42410 + o for o in (0x0, 0x1A60, 0x2270, 0x2D10, 0x3A30, 0x4540, 0x7090, 0x92F0, 0xBB20, 0xCAF0, 0xDE50)}
    bad = [k for k in k9 if int(k["pitch"], 16) not in (0x1D0, 0x22D) or (int(k["addr"], 16) in d1addr and int(k["addr"], 16) != 0x42410)]
    say = glog(s, "C139 f")
    s.record("keyons", detail="ch9 %d (bad %d): %s | sirens %s | log %s" % (
        len(k9), len(bad), [(k["phase"], k["addr"], k["pitch"]) for k in k9][:40],
        sorted({(str(k["start"]), str(k["pitch"])) for k in sirens})[:6], say[-8:]))
    on = ENV.get("CHI_C643") == "1"
    if CITY in ("miami", "frisco", "la", "ny"):          # Driver 1 cities: Driver 1's radio untouched (its own addresses at 11025 Hz)
        d1 = [k for k in k9 if int(k["addr"], 16) in d1addr and int(k["pitch"], 16) == 0x400]
        s.check("C643 %s: Driver 1 city keeps Driver 1's radio" % TAG, len(k9) > 0 and len(d1) == len(k9), "ch9 %d, Driver 1 entries %d" % (len(k9), len(d1)))
        return
    s.check("C643 %s: every channel-9 start = a Driver 2 phrase at its own rate (no Driver 1 radio)" % TAG,
            (len(bad) == 0 and len(k9) > 0) if on else True, "ch9 %d bad %d wav %s / %s" % (len(k9), len(bad), w1.name, w2.name))
