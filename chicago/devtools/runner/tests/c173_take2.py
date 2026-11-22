"""#173 C509 proof v2 (c173_take2: prefers a REAL record of the wanted model, waits up to WAIT s; the model override of
C245's test aid only as a fallback - an overridden civilian drew a garbled dark body). Was: (Infrastructure #173 18.11.): the chase camera of a car TAKEN on foot (C204), the probe-54 snapshot-41 case.
Take a Ride CITY (default vegas); get out; a civilian is set down beside Tanner at its driver door through C245's test aid
(CHI_C245_TEST, c245_door's t245 words), optionally turned into MODEL: 'spc' = the special (model 5: Las Vegas ambulance) or
'bz=N' = the resident model 1..4 whose CBXT half length is N (e.g. Chicago Tradesman 467); TRIANGLE -> in. Then the camera words
(0x80096A60 / 64, 0x8008A1E0) + screenshot 'taken' at rest and 'rolling' after DRIVE s of throttle.
Run with CHI_C478 / CHI_C509 on or off for before / after."""
import importlib.util, os, struct, time
from pathlib import Path
_spec = importlib.util.spec_from_file_location("c245_door_mod", str(Path(__file__).with_name("c245_door.py")))
cd = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(cd)
SESSION = cd.SESSION
CITY = os.environ.get("CITY", "vegas")
MODEL = os.environ.get("MODEL", "spc")
DRIVE = float(os.environ.get("DRIVE", "1.5"))


def cam(s, tag):
    w = [s.word(a) for a in (0x80096A60, 0x80096A64, 0x8008A1E0)]
    w = [v - (1 << 32) if v >> 31 else v for v in w]
    s.record("camera " + tag, detail="current %d max %d height %d" % tuple(w))


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.0)
    s.check("got out", cd.get_out(s))
    blk = cd.block_addr(s); size = cd.block_size(s)
    model = 5
    if MODEL.startswith("bz="):
        want = int(MODEL[3:]); model = -1
        for m in range(1, 5):
            hz = cd.s16(s.word(cd.CBXT + 8 * m) >> 16)
            s.record("CBXT model %d" % m, detail="half z %d" % hz)
            if hz == want:
                model = m
        if model < 0:
            s.check("resident model with half length %d" % want, False, "not resident"); return
    if not blk or not size:
        s.check("C204 block", False, "none"); return
    me = cd.car(s, 0); i = None; t0 = time.time()
    while i is None and time.time() - t0 < float(os.environ.get("WAIT", "90")):
        best = None
        for r_ in range(22):
            r = cd.rec(s, r_)
            if r["st"] and r["id"] == r_ and r["model"] == model and r["st"] in (1, 2, 3, 10) and not r["slot"]:
                c = cd.car(s, r_ + 1); d = abs(c["x"] - me["x"]) + abs(c["z"] - me["z"])
                if best is None or d < best[0]:
                    best = (d, r_)
        i = best[1] if best else None
        if i is None:
            time.sleep(1.0)
    real = i is not None
    if not real:
        i = cd.pick(s, "civ", set())
    if i is None:
        s.check("a car to take", False, "none"); return
    s.record("car to take", detail="record %d model %d (%s)" % (i, cd.rec(s, i)["model"], "real" if real else "OVERRIDDEN civilian"))
    t = blk + size - 24
    for n, v in ((1, 0), (2, -1 if real else model), (3, -1), (4, -1), (0, i + 1), (5, 10)):
        s.poke32(t + 4 * n, v & 0xFFFFFFFF)
    cd.frames(s, 3)
    cd.tap(s, "triangle", after=0.1); cd.frames(s, 6); time.sleep(3.0)
    got = not cd.on_foot(s)
    s.check("taken (car 0 model %d)" % cd.car(s, 0)["model"], got, "in" if got else "on foot")
    if not got:
        return
    time.sleep(1.5)
    cam(s, "taken")
    s.screenshot("taken")
    h = s.car(0)[3]
    s.drive(DRIVE, h)
    cam(s, "rolling")
    s.screenshot("rolling")
