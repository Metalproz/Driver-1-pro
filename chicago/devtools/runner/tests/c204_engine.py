"""C204 (e) engine after getting out (Infrastructure #30): Take a Ride CITY, in the car at rest (engine idles), get out,
stand, get back in. Records the SPU voices 0 (engine) / 1 (idle) at each step (spu_voices) and checks Driver 2's rule: silent from getting out until 10 frames after getting back in, playing again afterwards.
Also takes the door-camera screenshots (Driver 2 view 5 while getting out / in)."""
import json, os, time

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.01)


def voices(s, tag):
    r = s.d.cmd("spu_voices")
    vs = {v.get("v"): v for v in (r.get("voices", []) if isinstance(r, dict) else [])}
    out = {k: {kk: vv for kk, vv in vs[k].items() if kk in ("active", "vol_l", "vol_r", "vl", "vr", "env", "adsr_vol", "pitch", "start")}
           for k in (0, 1) if k in vs}
    s.record("voices " + tag, detail=json.dumps(out)[:400], v=out)
    return vs


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(3.0)
    v = voices(s, "in car")
    s.record("voice keys", detail=str(sorted(v.get(0, {}).keys())))
    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 5); s.screenshot("2_getting_out_doorcam")
    w_idle = s.word(0x8004D05C); w_revs = s.word(0x8004D080)
    frames(s, 30)
    s.screenshot("3_out")
    w_idle2 = s.word(0x8004D05C); w_revs2 = s.word(0x8004D080)
    vf = voices(s, "on foot")
    s.hold("triangle"); frames(s, 3); s.release()
    frames(s, 6); s.screenshot("5_getting_in_doorcam")
    frames(s, 14)
    w_idle3 = s.word(0x8004D05C)
    frames(s, 20)
    w_idle4 = s.word(0x8004D05C); w_revs4 = s.word(0x8004D080)
    vb = voices(s, "back in")
    s.screenshot("7_back_in")
    s.record("words", detail="exit start idle %08x revs %08x | on foot %08x %08x | just in %08x | later %08x %08x" % (
        w_idle, w_revs, w_idle2, w_revs2, w_idle3, w_idle4, w_revs4))
    s.check("idle muted at the exit start (Driver 2 MakeTheCarShutUp)", w_idle == 0x2407D8F0)
    s.check("both muted on foot", w_idle2 == 0x2407D8F0 and w_revs2 == 0x2407D8F0)
    s.check("engine back after getting in (original words)", w_idle4 == 0x24E7D120 and w_revs4 == 0x24E7F830)
    vol = lambda vs, ch: int(str(vs.get(ch, {}).get("vol_l", "0")), 0) + int(str(vs.get(ch, {}).get("vol_r", "0")), 0)
    s.check("engine voices 0 / 1 silent on foot", vol(vf, 0) == 0 and vol(vf, 1) == 0, "in car idle %d" % vol(v, 1))
    s.check("idle voice playing again after getting in", vol(vb, 1) > 0 and vol(v, 1) > 0, "back %d" % vol(vb, 1))
    s.check("alive", s.alive())
