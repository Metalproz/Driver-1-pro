"""C357 (Infrastructure #121): Driver 2's story FMVs at a ladder place, measured (C355's c351_end MODE=ladder + evidence).
POS=p (ladder step; test aid CHI_U2_TEST_LADDER), EXPECT="r r .." (the renders), RECAP=1 (a loaded game: the recap first).
Records the emulated duration of the batch (vblanks between the plugin's 'C355 FMV batch' and "Driver 1's disc mounted
again" lines) against the renders' STR lengths on the player's D2 discs (sectors / 150 per s, CHI_U2 double speed), a screenshot
every ~8 s (the picture must change: MDEC frames), the SPU output level in the same moments (the movie's XA sound), then the
next mission running (or the frontend after the credits, POS 64)."""
import os, re, time, json
import importlib.util
from pathlib import Path

_E = os.environ
_E["MODE"] = "ladder"
_sp = importlib.util.spec_from_file_location("c351_c357f", Path(__file__).with_name("c351_end.py"))
C = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(C)
UM = C.UM
ENV, SESSION = C.ENV, C.SESSION
# RENDERn.STR lengths in seconds (sectors / 150; the player's D2 discs, read by #121 11.11.)
STR_S = {1: 157.1, 2: 66.1, 3: 82.5, 4: 35.1, 5: 50.1, 6: 81.6, 7: 50.0, 8: 34.8, 9: 83.2, 10: 74.1, 11: 40.6, 12: 25.7, 13: 80.3,
         14: 92.2, 15: 50.6, 16: 78.6, 17: 56.9, 18: 19.1, 19: 95.4, 20: 57.4, 21: 70.0, 22: 83.4, 23: 33.9, 24: 52.7, 25: 36.6,
         26: 34.6, 27: 48.4, 28: 190.0, 97: 99.5, 98: 120.9}


def img_stats(p):
    from PIL import Image, ImageStat
    im = Image.open(p).convert("L").resize((160, 120))
    st = ImageStat.Stat(im)
    return round(st.mean[0], 1), round(st.stddev[0], 1), im


def run(s):
    C.start_story(s)
    t0 = time.time()
    vb_a = vb_b = None
    shots, levels, prev, changes = [], [], None, 0
    batch = None
    while time.time() - t0 < float(_E.get("FMVSECS", "900")):
        log = [l for l in C.all_log(s) if "C351" in l or "C355" in l]
        if vb_a is None and any("C355 FMV batch" in l for l in log):
            vb_a = s.d.frame(); batch = [l for l in log if "C355 FMV batch" in l][-1]
            s.record("batch starts", detail="vb %d: %s" % (vb_a, batch[batch.find("C355"):][:150]))
            t_last = 0
        if vb_a is not None and vb_b is None:
            if any("Driver 1's disc mounted again" in l for l in log):
                vb_b = s.d.frame(); s.record("batch ends", detail="vb %d" % vb_b)
            elif time.time() - t_last > 3:
                t_last = time.time()
                p = s.screenshot("fmv_%03d" % len(shots))
                mean, sd, im = img_stats(p)
                if prev is not None:
                    from PIL import ImageChops, ImageStat
                    if ImageStat.Stat(ImageChops.difference(prev, im)).mean[0] > 3:
                        changes += 1
                prev = im
                shots.append((mean, sd))
                try:
                    st = s.d.cmd("audio_stats"); n = int(st["taps"][0]["frames"])
                    w = s.dir / "a.wav"
                    s.d.cmd("audio_wav", path=str(w), tap=0, start=str(n - 44100), count="44100")
                    from runner.session import wav_metrics
                    levels.append((wav_metrics(w) or {}).get("rms", 0)); w.unlink()
                except Exception as e:
                    levels.append(-1)
        if vb_b is not None or any("C351 ladder: done" in l for l in log) and vb_a is None:
            break
        time.sleep(0.5)
    want = [int(x) for x in _E.get("EXPECT", "").split() if x.isdigit()]
    exp = float(_E["EXP_S"]) if _E.get("EXP_S") else sum(STR_S.get(r, 0) for r in want)   # (a recap: RecapFrameLength / 30)
    secs = (vb_b - vb_a) / 59.94 if vb_a and vb_b else 0
    log = [l for l in C.all_log(s) if "C351" in l or "C355" in l or "FATAL" in l]
    ran = [int(m.group(1)) for l in log for m in [re.search(r"the batch ran (\d+) vblanks", l)] if m]
    if ran:                                          # (the plugin's own count: the runner sees the start lines late)
        secs = ran[-1] / 59.94
    for l in log[-6:]:
        s.record("log", detail=l[-170:])
    s.check("FMV batch %s" % _E.get("EXPECT", ""), batch is not None and ("FMV batch " + _E.get("EXPECT", "").strip()) in batch, batch or "-")
    s.check("Driver 1's disc again", vb_b is not None, "")
    s.check("emulated movie time ~ the STR lengths", exp == 0 or 0.8 * exp <= secs <= 1.25 * exp + 10,
            "%.1f s for %.1f s of STR (%s)" % (secs, exp, want))
    lit = sum(1 for m, sd in shots if m > 12 and sd > 6)
    s.check("movie pictures (not black, changing)", len(shots) >= 2 and lit >= len(shots) // 2 and changes >= max(1, len(shots) // 2),
            "%d shots, %d lit, %d changed: %s" % (len(shots), lit, changes, shots[:8]))
    s.check("movie sound (SPU out)", sum(1 for x in levels if x > 300) >= max(1, len(levels) // 2), str(levels[:12]))
    (s.dir / "fmv.json").write_text(json.dumps(dict(pos=_E.get("POS"), expect=want, secs=secs, exp=exp, shots=shots, levels=levels,
                                                     changes=changes, batch=batch)), encoding="utf-8")
    log = [l for l in C.all_log(s) if "C351 ladder:" in l]
    if any("C351 ladder: mission" in l for l in log):
        m = int([l for l in log if "C351 ladder: mission" in l][-1].split("mission ")[-1].rstrip(")"))
        UM.wait_state(s, lambda st: st["mission"] == m and st["state"] >= 1 and st["frame"] > 5, 300, "M%d running after the FMVs" % m)
        time.sleep(2)
        s.screenshot("after_m%d" % m)
    else:
        s.wait_for(lambda: s.in_frontend(), 300, "the frontend after the credits")
        time.sleep(2)
        s.screenshot("frontend_after")
