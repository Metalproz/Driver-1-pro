"""C617 / C614 (Infrastructure #198 round 2, user probe 56 F31 / F28): Driver 2's bomb-mission sounds (mc_snd.c DoMissionSound).
MODE=m23 (CHI_C617): into the bomb car (target 0, door aid), 7 s of the timer -> the countdown beeps (log lines + WAV, tap 3 =
the SPU voices). MODE=m30 (CHI_C614): the three detonators planted by the event aid (status +0xF8 = TriggerEvent + 1: 1, 2, 3)
-> plant sounds + ticks (log + WAV); CHI_U2_TIMESCALE=0.25 lets the bomb timer run out -> the detonation camera
(VegasCameraHack[3], pads off) as a frame series (test aid: the bomb timer's end with 3 detonators, status +0xF8 = 0xB0000083). ON / OFF = CHI_C617 / CHI_C614 from the shell (default here: 1)."""
import importlib.util, os, time
from pathlib import Path
_E = os.environ
MODE = _E.get("MODE", "m23")
_E.setdefault("MISSION", "23" if MODE == "m23" else "30")   # (MODE m23 / m30 / m30ok); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2m_c617", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_C617"] = _E.get("CHI_C617", "1"); ENV["CHI_C614"] = _E.get("CHI_C614", "1")
if MODE == "m30ok":
    ENV["CHI_U2_TIMESCALE"] = _E.get("CHI_U2_TIMESCALE", "0.5"); _E["CHI_U2_TIMESCALE"] = ENV["CHI_U2_TIMESCALE"]   # the real timer ends sooner
C347 = r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra198/c347_cmd_c617.txt"
ENV["CHI_C347_TEST"] = C347; _E["CHI_C347_TEST"] = C347
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)


def lines(s, key):
    return [l for l in UM.u2_log(s) if key in l]


def run(s):
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 30, 90, "core frame 30")
    if MODE == "m23":
        if UM.status(s)["ptype"] != 1:
            UM.getin_target(s, 0)
        time.sleep(1.0)
        n0 = len(lines(s, "countdown beep"))
        path, m = s.audio("m23_beeps", secs=7.0, tap=3)
        import json as _json
        ev = s.d.cmd("spu_events", count=4096)
        (s.dir / "m23_spu_events.json").write_text(_json.dumps(ev))      # SPU proof: KEYON per voice / address
        s.wait_for(lambda: len(lines(s, "countdown beep")) - n0 >= 5, 15, "beep log lines (the log flushes late)", fail=False)
        n = len(lines(s, "countdown beep")) - n0
        s.record("beeps", detail="%d beeps in 7 s: %s" % (n, lines(s, "countdown beep")[-3:]))
        s.check("M23: the bomb car beeps every second (D2 mc_snd.c case 23)", (n >= 5) == (ENV["CHI_C617"] == "1"), "%d beeps, wav %s" % (n, m))
        return
    base = UM.status(s)["base"]
    qx, qz = UM.d2_to_d1(s, -13000, 840600)              # Tanner at the yard (C347 aid: tanner x z look): the 3D sounds are near
    p = Path(C347); t = str(p) + ".t"
    open(t, "w").write("tanner %d %d %d" % (qx, qz, 0)); os.replace(t, p)
    time.sleep(2.0)
    try:
        s.wait_world(what="the yard", timeout=30)
    except Exception as ex:
        s.record("wait", ok=False, detail=repr(ex))
    for ev in (1, 2, 3):                                  # TriggerEvent(1..3): the detonators planted
        UM.poke(s, base + 0xF8, ev + 1)
        s.wait_for(lambda: s.word(UM.status(s)["base"] + 0xF8) == 0, 5, "TriggerEvent %d" % ev, fail=False)
        time.sleep(1.2)
    path, m = s.audio("m30_ticks", secs=6.0, tap=3)
    import json as _json
    (s.dir / "m30_spu_events.json").write_text(_json.dumps(s.d.cmd("spu_events", count=4096)))
    s.wait_for(lambda: len(lines(s, "C4 planted")) >= 3 and len(lines(s, "C4 tick")) >= 3, 20, "plant / tick log lines", fail=False)
    pl, tk = lines(s, "C4 planted"), lines(s, "C4 tick")
    s.record("sounds", detail="planted %d ticks %d | %s" % (len(pl), len(tk), (pl + tk)[-4:]))
    s.check("M30: plant sounds x3 + ticks (D2 mc_snd.c case 30)", (len(pl) >= 3 and len(tk) >= 3) == (ENV["CHI_C614"] == "1"), "planted %d ticks %d wav %s" % (len(pl), len(tk), m))
    if MODE == "m30ok":                                   # #198 r3: the success path - Tanner clear of the blast (> 3000 D2 from
        cx, cz = UM.d2_to_d1(s, int(_E.get("CLEARX", "-4000")), int(_E.get("CLEARZ", "840600")))   # detonator 2), then the timer's end
        open(t, "w").write("tanner %d %d %d" % (cx, cz, 0)); os.replace(t, p)
        s.wait_for(lambda: not p.exists(), 30, "Tanner moved clear (C347 aid read)", fail=False)
        time.sleep(1.5)
        s.screenshot("m30ok_clear")
        # the REAL bomb timer (CHI_U2_TIMESCALE, set below for m30ok) runs out: the core's DetonatorTimer path (restart 3 s,
        # complete on out), not the visual-only aid
        s.wait_for(lambda: bool(lines(s, "detonation")), 150, "the bomb timer's end (detonation)", fail=False)
    else:
        UM.poke(s, UM.status(s)["base"] + 0xF8, 0xB0000083)  # test aid: the bomb timer ran out with 3 detonators (core TriggerEvent 0x103)
    if MODE == "m30ok":
        t0 = time.time()
        for n in range(14):
            s.screenshot("m30ok_det_%02d" % n); time.sleep(0.45)
        st = s.d.cmd("audio_stats"); fr = int(st["taps"][0]["frames"]); secs = time.time() - t0 + 1.0
        wav = s.dir / "m30ok_blast.wav"
        s.d.cmd("audio_wav", path=str(wav), tap=3, start=str(max(0, fr - int(secs * 44100))), count=str(int(secs * 44100)))
        from runner.session import wav_metrics
        m = wav_metrics(wav) if wav.exists() else {}
        s.record("blast wav", detail="%s %s" % (wav.name, m))
        UM.wait_state(s, lambda st: st["state"] in (2, 3, 4, 5), 30, "mission over")
        st = UM.status(s)
        for n in range(3):
            s.screenshot("m30ok_end_%d" % n); time.sleep(1.0)
        dl = lines(s, "detonation"); kill = lines(s, "HEY_MOMMA")
        s.check("M30 success: detonation camera, no kill, mission complete", bool(dl) and not kill and st["state"] in (3, 5),
                "state %s det %s kill %s wav %s" % (st["state"], dl[-1:], kill[-1:], m))
        return
    ok = s.wait_for(lambda: bool(lines(s, "C614") and lines(s, "detonation")), 30, "detonation", fail=False)
    path, m = s.audio("m30_det", secs=2.5, tap=3)            # #198 r3: the detonation's sound first (the end menu stops the SPU)
    for n in range(4):
        s.screenshot("m30_det_%d" % n); time.sleep(0.5)
    import json as _json
    (s.dir / "m30_det_spu_events.json").write_text(_json.dumps(s.d.cmd("spu_events", count=4096)))
    s.check("M30: the detonation camera (SetSpecialCamera SET, VegasCameraHack[3])", ok == (ENV["CHI_C614"] == "1"), str(lines(s, "detonation")[-1:]))
