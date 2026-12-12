"""C795 (Infrastructure #312, user probe 70 snap 20261203-235633): Driver 2's M35 ship-detonator sounds (REDRIVER2 mc_snd.c
DoMissionSound case 35: plant sound GetMissionSound(34) at Q[i - 1] per TriggerEvent(1..3), then per planted bomb the tick
GetMissionSound(20) at Q[i] when count - (300 + 500 i) is a whole timer second, pitch 4096 - count / 750).
The REAL mission chain (u2_events2 boat_m35's poses): mission car T1, posed on the idle ship (T0 -> TriggerEvent 0, the ship
sails), out of the car, Tanner at T4 / T5 / T6 (the script plants detonators 1..3 -> TriggerEvent 1..3), frame per plant;
SPU events polled the whole time (KEYON per voice / address), one long WAV (tap 3 = SPU voices; PSX_C772=0 keeps the long
window) from just before the first plant to TICKS s after the last; then ESCAPE (default 1): Tanner at T7 -> complete.
ON / OFF = CHI_C795 from the shell (default 1); CHI_C617 from the probe env."""
import importlib.util, json, os, re, time
from pathlib import Path

_E = os.environ
os.environ.setdefault("MISSION", "35")
os.environ.setdefault("EVENT", "boat")
_sp = importlib.util.spec_from_file_location("e2_c795", Path(__file__).with_name("u2_events2.py"))
E2 = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(E2)
U = E2.U
from runner import session as _session
ENV = dict(_session.probe_env(), **U.ENV)
ENV.update({"CHI_U2E2_LOG": "1", "CHI_U2_TEST": "1", "PSX_C772": _E.get("PSX_C772", "0")})
ENV["CHI_C795"] = _E.get("CHI_C795", "1")
SESSION = dict(day=_E.get("DAY", "var_p70_chi_day.lev"), night=_E.get("NIGHTLEV", "var_p70_chi_night.lev"), s4=True, env=ENV)
TICKS = float(_E.get("TICKS", "8"))
ON = ENV["CHI_C795"] == "1" and ENV.get("CHI_C617") == "1"


class Spu:
    """accumulates the SPU event ring (KEYON only) between polls, by seq"""
    def __init__(self, s):
        self.s, self.seen, self.keyon = s, set(), []

    def poll(self):
        try:
            d = self.s.d.cmd("spu_events", count=4096)
        except Exception:
            return
        for e in d.get("events", []) or []:
            if e.get("kind") == "KEYON" and e.get("seq") not in self.seen:
                self.seen.add(e["seq"]); self.keyon.append(e)


def lines(s, key):
    return [l for l in E2.e2_log(s) if key in l]


def wait_poll(s, spu, pred, timeout, what):
    t = time.time()
    while time.time() - t < timeout:
        spu.poll()
        if pred():
            return True
        time.sleep(0.25)
    s.record("wait", ok=False, detail="timeout: " + what)
    return False


def plant(s, spu, k, n, first=False):
    """C530 (#183): a detonator target needs TRIANGLE (SetupPressButton -> TannerActionHappening) while Tanner stands in it;
    the target rides the sailing ship (OffsetTarget), so Tanner is set down at its CURRENT point and presses at once"""
    for tr in range(5):
        if first and tr == 0:
            E2.tanner_at(s, k, 0, world=True)             # (out of the car if still in it; the deck's world loaded)
        n0 = len(E2.e2_log(s))
        U.poke(s, U.status(s)["base"] + E2.STATUS_F8, 0xA5000000 | 0xF0 | k)
        s.wait_for(lambda: any("Tanner at target %d" % k in l for l in E2.e2_log(s)[n0:]), 10, "Tanner at target %d" % k, fail=False)
        s.press("triangle", gap=0.2)
        if wait_poll(s, spu, lambda: U.status(s)["done"] & (1 << k) or U.status(s)["state"] != 1, 4, "T%d (detonator %d) done, try %d" % (k, n + 1, tr)):
            s.record("plant", detail="T%d done after %d tries" % (k, tr + 1))
            return True
    return False


def run(s):
    U.start(s)
    spu = Spu(s)
    U.getin_target(s, 1)                                  # the mission's car (T1) at the start
    x, z = E2.d1(3, 200384, 386424)                       # on the idle ship's deck, inside T0: the ship sails
    s.pose(x, z, 0.0)
    U.wait_state(s, lambda st: st["done"] & 1, 20, "T0 (on the ship) reached")
    time.sleep(3.0)
    U.tap2(s, ("up", "triangle"), 4); time.sleep(2.5)
    s.record("exit", detail="player type %s after TRIANGLE (tanner_at gets out at T4 if still in the car)" % U.status(s)["ptype"])
    fr0 = int(s.d.cmd("audio_stats")["taps"][0]["frames"]); t0 = time.time()
    plants = []
    for n, k in enumerate((4, 5, 6)):
        plant(s, spu, k, n, first=(k == 4))
        st = U.status(s)
        png = s.screenshot("c795_plant%d" % (n + 1))      # the planting moment (detonator n + 1 just set)
        plants.append(dict(det=n + 1, target=k, frame=st["frame"], timer=st["timer"], msg=st["msg"], png=str(png)))
        wait_poll(s, spu, lambda n=n: len(lines(s, "ship bomb planted")) >= n + 1 or not ON, 4, "plant log %d" % (n + 1))
        time.sleep(1.2); spu.poll()
    s.record("plants", detail=json.dumps(plants))
    t1 = time.time()
    while time.time() - t1 < TICKS:                       # the ticks of the 3 planted bombs
        spu.poll(); time.sleep(0.25)
    fr1 = int(s.d.cmd("audio_stats")["taps"][0]["frames"])
    wav = s.dir / "c795_plant_ticks.wav"
    r = s.d.cmd("audio_wav", path=str(wav), tap=3, start=str(max(0, fr0 - 44100)), count=str(fr1 - fr0 + 44100))
    from runner.session import wav_metrics
    m = wav_metrics(wav) if wav.exists() else {}
    s.record("wav", ok=bool(r.get("ok")) and wav.exists(), detail="%s %.1f s %s" % (wav.name, (fr1 - fr0) / 44100.0 + 1, m))
    pl, tk = lines(s, "ship bomb planted"), lines(s, "ship bomb tick")
    addrs = set(re.findall(r"SPU (0x[0-9A-F]+)", " ".join(pl + tk)))
    mine = [e for e in spu.keyon if int(e.get("addr", "0"), 16) in {int(a, 16) for a in addrs}]
    (s.dir / "c795_spu_keyon.json").write_text(json.dumps(dict(addrs=sorted(addrs), keyon=mine, all_keyon=len(spu.keyon))))
    pitches = [int(m_.group(1)) for m_ in (re.search(r"pitch (\d+)", l) for l in tk) if m_]
    s.record("sounds", detail="planted %d ticks %d keyon(ours) %d | pitches %s | %s" % (len(pl), len(tk), len(mine), pitches[:30], (pl + tk[-2:])))
    rising = len(pitches) >= 6 and pitches[-1] > pitches[0]
    s.check("M35: plant sound x3 + ticks with rising pitch (D2 mc_snd.c case 35)",
            (len(pl) == 3 and len(tk) >= 6 and rising and len(mine) >= 6) == ON,
            "on %s planted %d ticks %d rising %s keyon %d wav %s" % (ON, len(pl), len(tk), rising, len(mine), m))
    if _E.get("ESCAPE", "1") == "1":                      # off the ship to T7 before the blast -> complete
        E2.tanner_at(s, 7, 0, world=False)
        U.wait_state(s, lambda st: st["state"] in (3, 5), 40, "complete at T7")
        s.screenshot("c795_complete")
        s.check("M35 escaped: complete", U.status(s)["state"] in (3, 5), str(U.status(s)))
