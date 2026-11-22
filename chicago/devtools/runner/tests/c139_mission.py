"""C139 (Infrastructure #198 round 3): the REAL triggers of Driver 2's cop speech (no test aid). A Driver 2 mission with cops
(MISSION, default 30 = Las Vegas 'Lose the cops and get to Vasquez's base', cop_bank 3, two parked cops that wake when they see the
player) runs via Select Mission; the bot drives for SECS with a held felony (FEL). Pass (ON): at least one CopSay of a ported
trigger ('pursuit starts' / 'position known' / 'heading changed') or one of Driver 1's own trigger ids played as a Driver 2 phrase."""
import importlib.util, json, os, time
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "30"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2m_c139", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV["CHI_C139"] = _E.get("CHI_C139", "1")
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
SECS = float(_E.get("SECS", "60"))
FEL = int(_E.get("FEL", "2000"))
FELONY = 0x80097708


def lines(s, key):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if key in l]
    except OSError:
        return []


def run(s):
    UM.start(s)
    UM.wait_state(s, lambda st: st["frame"] >= 30, 90, "core frame 30")
    t0 = time.time()
    s.poke32(FELONY, FEL)

    def on_tick(st):
        if s.word(FELONY) < FEL // 2:
            s.poke32(FELONY, FEL)
        return False

    while time.time() - t0 < SECS:
        try:
            s.drive(min(10.0, SECS - (time.time() - t0)), want=s.car(0)[3], on_tick=on_tick)
        except Exception as ex:
            s.record("drive", ok=False, detail=repr(ex)); time.sleep(2)
    st = s.d.cmd("audio_stats"); fr = int(st["taps"][0]["frames"]); n = int(min(SECS, 40) * 44100)
    wav = s.dir / ("m%s_cops.wav" % _E["MISSION"])
    s.d.cmd("audio_wav", path=str(wav), tap=3, start=str(max(0, fr - n)), count=str(n))
    from runner.session import wav_metrics
    m = wav_metrics(wav) if wav.exists() else {}
    time.sleep(2.0)
    say = [l for l in lines(s, "C139 f") if "CopSay" in l]
    plays = lines(s, "radio channel 9 plays")
    st_ = lines(s, "C139 state")
    s.record("phrases", detail="%d CopSay / %d played | %s | %s" % (len(say), len(plays), (say + plays)[-6:], st_[-3:]))
    s.check("C139 M%s real triggers: Driver 2 phrases on Driver 1's radio" % _E["MISSION"], (len(plays) >= 1) == (ENV["CHI_C139"] == "1"),
            "CopSay %d played %d wav %s" % (len(say), len(plays), m))
