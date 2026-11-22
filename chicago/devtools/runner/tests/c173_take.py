"""#173 C509 proof (Infrastructure #173 18.11.): the chase camera of a car TAKEN on foot (C204), the probe-54 snapshot-41 case.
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
    i = cd.pick(s, "civ", set())
    if i is None or not blk or not size:
        s.check("a civilian to take", False, "none"); return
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
    t = blk + size - 24
    for n, v in ((1, 0), (2, model), (3, -1), (4, -1), (0, i + 1), (5, 10)):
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
