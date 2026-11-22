"""C139 (Infrastructure #198 round 3, user probe 56 F24): Driver 2's cop phrases per city on Driver 1's police radio (CHI_C139,
package asset u2_copspeech.bin built with CHI_C139=1). Take a Ride CITY (chicago|havana|vegas|rio, NIGHT=1), a held felony
(FEL, 0x800) starts the chase while the bot drives; the plugin log gives the phrases (CopSay(n) -> Driver 1 radio id, 'radio
channel 9 plays id .. = Driver 2 phrase ..') and the SPU event ring + a WAV (tap 3 = the SPU voices) are the sound proof.
SAY = the test aid CHI_C139_SAY (CopSay phrases / -Driver 1 trigger ids every 150 frames: cops rarely see the bot in Take a Ride).
Check: ON = at least one Driver 2 phrase played on channel 9 (and the level line names the city's lumps); OFF = none."""
import json, os, time

CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT") == "1"
SECS = float(os.environ.get("SECS", "45"))
FEL = int(os.environ.get("FEL", str(0x800)))
FELONY = 0x80097708
from runner import session as _session
ENV = _session.probe_env()
ENV["CHI_C139"] = os.environ.get("CHI_C139", "1")
ENV["CHI_U2_LOG"] = "1"
ENV["CHI_C139_SAY"] = os.environ.get("SAY", "9,10,-10,-7,-8,15,6,11")   # test aid: Driver 2's CopSay calls / Driver 1's trigger ids (negative)
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"), s4=True, env=ENV)
TAG = "%s_%s" % (CITY, "night" if NIGHT else "day")


def glog(s, key):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1") if key in l]
    except OSError:
        return []


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY)
    time.sleep(2)
    s.record("level", detail=" | ".join(glog(s, "C139 city")[-1:] + glog(s, "C139 cop speech asset")[-1:]))
    t0 = time.time()
    s.poke32(FELONY, FEL)

    def on_tick(st):
        if s.word(FELONY) < FEL // 2:
            s.poke32(FELONY, FEL)
        return False

    while time.time() - t0 < SECS:
        s.drive(min(10.0, SECS - (time.time() - t0)), want=s.car(0)[3], on_tick=on_tick)
    s.screenshot(TAG + "_chase")
    ev = s.d.cmd("spu_events", count=4096)
    (s.dir / ("%s_spu_events.json" % TAG)).write_text(json.dumps(ev))
    st = s.d.cmd("audio_stats"); fr = int(st["taps"][0]["frames"]); n = int(min(SECS, 40) * 44100)
    wav = s.dir / ("%s_cops.wav" % TAG)
    s.d.cmd("audio_wav", path=str(wav), tap=3, start=str(max(0, fr - n)), count=str(n))
    from runner.session import wav_metrics
    m = wav_metrics(wav) if wav.exists() else {}
    s.poke32(FELONY, 0)
    time.sleep(3.0)
    say, plays = glog(s, "C139 f"), glog(s, "radio channel 9 plays")
    s.record("phrases", detail="%d CopSay / %d played | %s" % (len([l for l in say if "CopSay" in l]), len(plays), (say + plays)[-6:]))
    on = ENV["CHI_C139"] == "1"
    s.check("C139 %s: Driver 2 cop phrases on Driver 1's radio channel 9" % TAG, (len(plays) >= 1) == on,
            "played %d, wav %s" % (len(plays), m))
