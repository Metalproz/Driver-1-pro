"""C319 (Infrastructure #102, 10.11., user probe 46): Driver 2's mission music (CHI_C319=1, chicago/u2/u2_music.c).

MISSIONS=1,2,... (default a sample of every city: day / night / rain / dawn / dusk missions and the chase-start ones), WATCH=s
(seconds of game per mission, default 4), PURSUIT=n (one mission where a pursuit is forced and the cops lose the player
afterwards; default the first normal-music mission of the list, 0 = none).
Per mission through the real menu (u2_sweep's way, one session, probe package PROBE default 'd2 cities 46' + CHI_U2): the
song Driver 1 loaded (0x80097298) = Driver 2's musicType for the mission (main.c GameInit: city + mission parity -> our
music.bin slot = the city's song_base + (n & 1)), the XM running, copmusic (0x80096C70) and the song position: missions 2 3 6
11 13 14 19 26 28 34 38 at the chase cue (FunkUpDaBGMTunez(1)), the others at the normal part with copmusic held (2); WAV
(tap 0) of WATCH s. Pursuit: felony 0x400 + player_position_known 2 -> chase cue (copmusic 1); then the cops 'lose' him
(player_position_known 0, felony kept, OutOfSightCount 250 -> Driver 1's detection counts on to 256) -> back to position 0..,
copmusic 2. CHI_C319=0: control (the old Take a Ride song rule). Writes the per-mission facts to the report."""
import importlib.util, os, struct, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))

_E = os.environ
_E.setdefault("PROBE", "d2 cities 46")
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)
_sw = importlib.util.spec_from_file_location("u2s", str(Path(__file__).with_name("u2_sweep.py")))
SW = importlib.util.module_from_spec(_sw); _sw.loader.exec_module(SW)
from runner import session as _session
MISSIONS = [int(x) for x in _E.get("MISSIONS", "").split(",") if x.strip()] or [1, 2, 9, 16, 11, 21, 26, 32, 34, 39]
WATCH = float(_E.get("WATCH", "4"))
ENV = dict(_session.probe_env(), **{"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_C204": "1", "CHI_C288": "1", "CHI_U2_TEST": "1"})
ON = ENV.get("CHI_C319", "1") != "0"                     # build default ON since #102's second window
ENV.setdefault("CHI_C319_LOG", "1")                 # the plugin logs the music voices over the first 300 mission frames
SESSION = dict(day=os.path.basename(ENV.get("CHI_DAY_LEV", "var_m46_chi_day.lev")), night="var_m46_chi_night.lev", s4=True,
               dev_mode=True, env=ENV)
CHASE_START = {2, 3, 6, 11, 13, 14, 19, 26, 28, 34, 38}
SONG_BASE = {0: 8, 1: 10, 2: 12, 3: 14}
D2SONG = {8: 2, 9: 6, 10: 1, 11: 5, 12: 3, 13: 0, 14: 4, 15: 7}
COPMUSIC, SONG, FELONY, PPK, OOS = 0x80096C70, 0x80097298, 0x80097708, 0x8009770C, 0x80097744
PURSUIT = int(_E.get("PURSUIT", "16"))                 # a mission with cops (copMax 2) and a long timer


def music(s):
    sid, idx = s.word(0x80096C88), s.word(SONG)
    tab = s.word(0x8004CF84) & 0xFFFF, s.word(0x8004CF88) & 0xFFFF
    base = ((tab[0] << 16) + (tab[1] - 0x10000 if tab[1] & 0x8000 else tab[1])) & 0xFFFFFFFF
    cue = s.word(base + 4 * idx) & 0xFFFF if idx < 64 else -1
    song = s.word(0x800C7888 + 4 * sid) if sid < 32 else 0
    song = song | 0x80000000 if 0 < song < 0x200000 else song
    pos = s.word(song + 0x1C) & 0xFFFF if song >> 24 == 0x80 else -1
    return dict(song=idx, cue=cue, pos=pos, copmusic=s.word(COPMUSIC), xm=sid)


def at_cue(m):
    return m["cue"] > 0 and m["cue"] <= m["pos"] <= m["cue"] + 6


def frames(s, n):
    f0 = s.word(0x800970D8); t = time.time()
    while s.word(0x800970D8) < f0 + n and time.time() - t < 30:
        time.sleep(0.005)


def one(s, n):
    U.menu_mission(s, n)
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 120, "in level (M%d)" % n)
    U.wait_state(s, lambda st: st["mission"] == n and st["frame"] > 5, 120, "mission %d running" % n)
    a0 = int(s.d.cmd("audio_stats")["taps"][0]["frames"])
    st = U.status(s)
    h = SW.header(s, st)
    city = h[2]
    want = SONG_BASE[city] + (n & 1)
    frames(s, 20)
    m = music(s)
    s.record("M%d music" % n, detail="city %d time %d weather %d: %s (Driver 2 song %s)" % (city, h[3], h[4], m, D2SONG.get(m["song"])))
    if ON:
        s.check("M%d song = Driver 2's musicType (slot %d = D2 song %d)" % (n, want, D2SONG[want]), m["song"] == want, str(m))
        s.check("M%d XM running" % n, m["xm"] < 16 and m["pos"] >= 0, str(m))
        if n in CHASE_START:
            s.check("M%d starts with the chase music (copmusic 1, at the cue)" % n, m["copmusic"] == 1 and at_cue(m), str(m))
        else:
            s.check("M%d starts with the normal music (copmusic held 2, before the cue)" % n,
                    m["copmusic"] == 2 and (m["cue"] <= 0 or m["pos"] < m["cue"]), str(m))
    # the music from the mission's start (a chase mission with an idle player is lost by Driver 2 within ~4 s of game time,
    # then the end screen pauses the sound as Driver 2's EnablePause / PauseSound)
    time.sleep(1.0)
    path = s.dir / ("m%02d_music.wav" % n)
    s.d.cmd("audio_wav", path=str(path), tap=0, start=str(a0), count=str(int(44100 * min(WATCH, 1.5))))
    wm = _session.wav_metrics(path) if path.exists() else {}
    st2 = U.status(s) or {}
    s.record("M%d music WAV" % n, detail="%s %s; mission state %s frame %s" % (path.name, wm, st2.get("state"), st2.get("frame")))
    # headless copies run several times faster than real time: a chase mission can be over (end screen = PauseSound) before
    # this capture; then the plugin's log of the music voices' volume (CHI_C319_LOG) over the first 120 frames decides
    import re
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    txt = open(logs[-1], encoding="latin1").read() if logs else ""
    seg = txt[txt.rfind("U2 mission %d starts" % n):]
    vs = [(int(f), int(v)) for f, v in re.findall(r"C319 log f(\d+) .*? voices (\d+)", seg) if int(f) <= 120]
    s.record("M%d music voices (frame, sum of vol L of voices 16-23)" % n, detail=str(vs))
    ended = st2.get("state", 1) != 1
    s.check("M%d music plays from the start (%s)" % (n, "voices log" if ended else "WAV"),
            (sum(1 for _, v in vs if v > 500) >= max(1, len(vs) - 1)) if ended else wm.get("rms", 0) > 50, "%s %s" % (wm, vs[:6]))
    if n == PURSUIT and ON:
        if _E.get("INV") == "1":                           # #105 test aid: the chasing cops must not wreck the car (Game Over
            s.poke32(0x8009681C, 1)                        # ends the mission before the 'cops lost' step on a fast headless copy)
        b0 = music(s)
        t = time.time()                                    # a real pursuit: felony held high until the cops see him
        while time.time() - t < 8 and s.word(COPMUSIC) != 1:
            if s.word(FELONY) < 0x800:
                s.poke32(FELONY, 0x800)
            time.sleep(0.1)
        f1 = music(s)
        s.record("M%d felony 0x800, cops not seeing him" % n, detail="%s (ppk %d)" % (f1, s.word(PPK)))
        if s.word(PPK) in (0, 0xFFFFFFFF):
            s.check("M%d felony alone keeps the normal music (Driver 2: pursuit needs the cops' sight)" % n, f1["copmusic"] == 2, str(f1))
        t = time.time()                                    # the cops see him (player_position_known 2, poked)
        while time.time() - t < 10 and s.word(COPMUSIC) != 1:
            s.poke32(PPK, 2); s.poke32(FELONY, 0x800); time.sleep(0.002)
        frames(s, 30)
        a = music(s)
        s.record("M%d pursuit" % n, detail=str(a))
        s.check("M%d pursuit -> chase music (copmusic 1, at the cue)" % n, a["copmusic"] == 1 and at_cue(a), str(a))
        s.audio("m%02d_chase" % n, secs=2.0, tap=0)
        t = time.time()                                    # the cops lose him: the player hops far away (U2 test aid)
        base = (U.status(s) or {}).get("base")
        x0, z0 = s.word(0x8009B0A4 + 0x18), s.word(0x8009B0A4 + 0x20)
        hops = 0
        while time.time() - t < 40 and s.word(COPMUSIC) == 1:
            if base and s.word(base + 0xB8) == 0 and hops < 3:
                k = hops + 1
                s.poke32(base + 0xB0, (x0 + 30000 * k * (1 if k % 2 else -1)) & 0xFFFFFFFF); s.poke32(base + 0xB4, z0)
                s.poke32(base + 0xB8, 1); hops += 1
            time.sleep(1.5)
        s.record("M%d hops" % n, detail="%d (ppk %d, OutOfSightCount %d)" % (hops, s.word(PPK), s.word(OOS)))
        frames(s, 10)
        b = music(s)
        s.record("M%d cops lost" % n, detail="%s (OutOfSightCount %d)" % (b, s.word(OOS)))
        s.check("M%d cops lost -> normal music (copmusic 2, position back before the cue)" % n,
                b["copmusic"] == 2 and 0 <= b["pos"] < max(1, b["cue"]), str(b))
        s.audio("m%02d_lost" % n, secs=2.0, tap=0)
    s.screenshot("m%02d" % n)
    return m


def run(s):
    for n in MISSIONS:
        try:
            one(s, n)
        except Exception as e:
            s.check("M%d (no step failed)" % n, False, "%s: %s" % (type(e).__name__, e))
            s.screenshot("m%02d_error" % n)
        SW.back_to_menu(s)
    log = [l for l in U.u2_log(s)]
    import glob
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(logs[-1], encoding="latin1").read() if logs else ""
    c319 = [l.strip() for l in txt.splitlines() if "C319" in l]
    s.record("C319 log", detail=" | ".join(c319[:40]))
    s.check("alive", s.alive())
