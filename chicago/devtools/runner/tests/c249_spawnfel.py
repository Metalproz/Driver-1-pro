"""C248 / Q104 (Infrastructure #63 08.11., user: 'when the player SPAWNS with a car (car select, very start of the map) it
must not fill the felony bar instantly'). Package = probe env + run_env. Take a Ride CITY with car list entry CAR (a police
pack, e.g. 56 = Las Vegas police); the felony word 0x80097708, the player-cop flag 0x80096840 and the pursuit word are
polled from the world start for SECS s, then Pause -> Restart -> Yes and again. PASS = felony 0 all the time (no offence
is made: the car stands still)."""
import os, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
ENV = _session.probe_env()
ENV.setdefault("CHI_C204", "1")
ENV.setdefault("CHI_C204_TEST_BRING", "0")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "vegas")
CAR = int(os.environ.get("CAR", "56"))
SECS = float(os.environ.get("SECS", "8"))
FEL, COPF, PURS, FC = 0x80097708, 0x80096840, 0x8009770C, 0x800970D8


def series(s, secs):
    out, t0 = [], time.time()
    while time.time() - t0 < secs:
        out.append((s.word(FC), s.word(FEL), s.word(COPF), s.word(PURS)))
        time.sleep(0.1)
    return out


def summary(s, tag, ser):
    fel = [f for _, f, _, _ in ser]
    first = next(((fc, f) for fc, f, _, _ in ser if f), None)
    s.record("%s" % tag, detail="felony max %d, first non-zero %s, cop flag %s, pursuit %s, samples %d" % (
        max(fel or [0]), first, sorted({c for _, _, c, _ in ser}), sorted({p for _, _, _, p in ser}), len(ser)))
    s.check("%s: felony stays 0 (car-select car, no offence)" % tag, max(fel or [0]) == 0, str(first))


def run(s):
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR))
    s.wait_world(what=CITY)
    s.record("car 0 model / pack", detail="%d / CAR %d" % (s.ram(0x8009B0A4 + 2, 1)[0], CAR))
    summary(s, "start", series(s, SECS))
    if os.environ.get("FOOT", "1") == "1":                 # out of the own (police) car and back in: still 0
        for _ in range(4):
            s.hold("up", "triangle"); time.sleep(0.25); s.release(); time.sleep(1.5)
            if s.word(0x80023244) == 0x08008C9E:
                break
        s.record("got out", detail="felony %d" % s.word(FEL))
        s.hold("triangle"); time.sleep(0.2); s.release(); time.sleep(2.5)
        s.check("back in the own car", s.word(0x80023244) != 0x08008C9E)
        summary(s, "back in", series(s, 3))
    for b in ("start", "down", "cross", "left", "cross"):
        s.press(b, gap=0.6)
    time.sleep(1.0)
    summary(s, "restart", series(s, SECS))
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    txt = open(logs[-1], errors="replace").read() if logs else ""
    s.record("log", detail=" | ".join([l.split("driver.personal: ")[-1] for l in txt.splitlines() if "police" in l or "felony" in l.lower()][:8]))
