"""C599 / C608 (Infrastructure #199 21.11., user probe 56 F10 / F20). Take a Ride CITY (default chicago):
- C608: poke the own car's damage to DMG (default 9000, under half the bar; the poke's own C581 key-on is let pass), get out,
  walk away, get back into the own car (c204_getin goto_door 24). Check: no C581 'crash keyed' line between Tanner's
  'getting into car' line and 60 frames after he sits in the car (CHI_C608=1); with C608 off one is expected.
- C599 (PARKED=1): then up to TRIES standing Driver 2-driven cars (record state 10) are entered one after another; the log's
  'C599 car k civ c thrust t ctrl s -> driver pulled out / no driver' line per entry. Check: every entered car with thrust 3 +
  ctrl 5 (Driver 2 PARKED) got no driver (CHI_C599=1), every other one is reported.
Log lines from the copy's newest dev/logs/*.log (CHI_C204_LOG=1, CHI_C581_LOG=1)."""
import glob, importlib.util, math, os, re, time
from pathlib import Path
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("CHI_C581_LOG", "1")
os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_TAKE", "1")
TESTF = os.environ.get("C507_TESTF", r"D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra199/c507test.txt")
os.environ.setdefault("CHI_C507_TEST", TESTF)
os.environ.setdefault("CHI_C284_LOG", "1")        # 'C284 stand ... ctrl 5' = a parked Driver 2 car exists     # C507 test aid: the next Driver 2 PARKED car is set where the test asks
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "chicago")
DMG = int(os.environ.get("DMG", "9000"))
PARKED = os.environ.get("PARKED", "1") == "1"
TRIES = int(os.environ.get("TRIES", "3"))
_spec = importlib.util.spec_from_file_location("c204_getin_mod", Path(__file__).with_name("c204_getin.py"))
gi = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(gi)


def log_text(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs else str(s.copy_dir / "run.log")
    return open(src, encoding="utf-8", errors="replace").read()


def walk_off(s):
    s.hold("cross"); gi.frames(s, 40); s.release(); gi.frames(s, 10)
    s.hold("right"); gi.frames(s, 20); s.release(); s.hold("cross"); gi.frames(s, 25); s.release(); gi.frames(s, 10)


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY); time.sleep(2.0)
    gi.stop(s)
    for k, b in enumerate((DMG & 0xFFFF).to_bytes(2, "little")):
        s.d.cmd("write_ram", addr="0x%08X" % (0x8009B220 + k), val=b)
    gi.frames(s, 60)
    s.record("damage poked", detail="car 0 damage %d" % (s.word(0x8009B220) & 0xFFFF))
    au = os.environ.get("AUDIO") == "1"
    if au:                                             # C608 WAV: music volume 0 (pause row 3, #193's c58x2 sequence)
        s.press("start", gap=1.2)
        for _ in range(3): s.press("down", gap=0.35)
        for _ in range(14): s.press("left", gap=0.15)
        for _ in range(3): s.press("up", gap=0.35)
        s.press("cross", gap=1.5)
    gi.get_out(s, "own car"); walk_off(s)
    n0 = len(log_text(s))
    s0 = s.word(0x800BCA74)                            # bank 0 s0 = Driver 1's crash sample (SFX_TAB)
    if au:
        s.d.cmd("spu_events_reset")
        a0 = int(s.d.cmd("audio_stats")["taps"][0]["frames"])   # the WAV starts here: the whole walk to the door + the get-in
        g0 = s.word(0x800970D8)
    ok = gi.goto_door(s, 24, "own car 24 (damaged)")
    gi.frames(s, 45)
    if au:
        a1 = int(s.d.cmd("audio_stats")["taps"][0]["frames"])
        wp = s.dir / "getin.wav"
        s.d.cmd("audio_wav", path=str(wp), tap=0, start=str(a0), count=str(a1 - a0))
        from runner.session import wav_metrics
        g1 = s.word(0x800970D8)
        s.record("audio", detail="%s %.1f s, game frames %d..%d %s" % (wp.name, (a1 - a0) / 44100.0, g0, g1, wav_metrics(wp) if wp.exists() else "missing"))
        r = s.d.cmd("spu_events", count=8192)
        ev = [e for e in (r.get("events", []) if isinstance(r, dict) else []) if e.get("kind") == "KEYON"]
        cr = [e for e in ev if int(str(e.get("addr", "0")), 0) == s0]
        s.record("SPU key-ons during the get-in", detail="%d key-ons, crash sample (0x%05X) key-ons: %s" % (len(ev), s0, cr[:4]))
        if os.environ.get("CHI_C608") == "1":
            s.check("no crash-sample key-on at the get-in (SPU)", not cr, str(cr[:2]))
    gi.frames(s, 45)
    txt = log_text(s)[n0:]
    keyed = re.findall(r"C581 f(\d+) vb \d+ crash keyed \(damage \+(\d+)", txt)
    resync = re.findall(r"C608 f\d+ player change[^\n]*", txt)
    gin = re.findall(r"C204 f(\d+) getting into car 24", txt)
    s.record("get-in", detail="got in %s, getting-in line %s, crash key-ons %s, C608 %s" % (ok, gin, keyed, resync[:3]))
    s.check("got back into the damaged own car", bool(ok) and not gi.foot(s), str(gi.car(s, 0)))
    if os.environ.get("CHI_C608") == "1":
        s.check("no crash sound on getting into the damaged car (C608)", not keyed, str(keyed))
    else:
        s.record("C608 off: crash key-ons on the get-in", ok=True, detail=str(keyed))
    if not PARKED:
        return
    seen = []; tried = [24]
    for n in range(TRIES):
        gi.get_out(s, "before parked try %d" % n); walk_off(s)
        b = None
        own = s.car(24); ahead = 900 + 500 * n
        spot = (int(own[0] + ahead * math.sin(own[3])), int(own[2] + ahead * math.cos(own[3])))
        # a Driver 2 PARKED car (C129 ctrl 5) must exist first (#175's i175 slope test: C284 stand lines), then the C507 test
        # aid sets the next one ahead of the own car (atomic trigger file) and its log line names the car
        s.wait_for(lambda: " ctrl 5 " in log_text(s)[-200000:], 90, "a parked Driver 2 car", fail=False)
        n1 = len(log_text(s))
        open(TESTF + ".t", "w").write("%d %d %d 60" % (spot[0], spot[1], int(math.degrees(own[3]) / 360 * 4096) & 4095))
        os.replace(TESTF + ".t", TESTF)
        t0 = time.time()
        while time.time() - t0 < 20 and not b:
            time.sleep(0.5)
            m = re.findall(r"C507 test: parked car (\d+) set", log_text(s)[n1:])
            if m and int(m[-1]) not in tried:
                b = (0, int(m[-1]), 10)
        gi.frames(s, 30)
        open(TESTF + ".t", "w").write("release"); os.replace(TESTF + ".t", TESTF); gi.frames(s, 10)
        s.record("parked car brought (try %d)" % n, ok=b is not None, detail="spot %s -> %s" % (spot, b))
        if not b:
            s.record("no standing Driver 2-driven car near (try %d)" % n); continue
        k = b[1]; tried.append(k)
        n1 = len(log_text(s))
        ok = gi.goto_door(s, k, "car %d (state %d)" % (k, b[2]))
        gi.frames(s, 30)
        m = re.findall(r"C599 f\d+ car %d civ (-?\d+) thrust (-?\d+) ctrl (-?\d+) -> ([a-z ]+)" % k, log_text(s)[n1:])
        s.record("entered car %d" % k, detail="got in %s, %s" % (ok, m))
        if m:
            seen.append((k,) + m[-1])
    s.record("C599 entries", detail=str(seen))
    parked = [e for e in seen if e[2] == "3" and e[3] == "5"]
    if os.environ.get("CHI_C599") == "1":
        s.check("Driver 2 PARKED cars had no driver (C599)", all(e[4].strip() == "no driver" for e in parked), str(parked))
    s.check("alive", s.alive())
