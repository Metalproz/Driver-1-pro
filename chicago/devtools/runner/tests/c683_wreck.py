"""C683 (Infrastructure #237, CHI_C683=1): a wrecked car without a chase is no game over (Driver 2 HandleGameOver +
TannerStuckInCar; the message phase is the user's rule). Take a Ride CITY (default miami). The own car's damage word is set
to Driver 1's maximum (test aid, as c611_wreck / flip_wreck do).
MODE=free (default): sample Driver 1's wreck words (block +0x104 state, +0x110 countdown, lock 0x80096878, end 0x8009709C)
for 12 s; screenshots of the message (3) and after it (1); then Tanner gets out (3 shots), takes a parked civilian car
(runs to its door like a player, c204_getin), drives it, gets out, runs back into the wrecked own car: no message, no game over,
it does not drive. Checks: no game over, the message state lasted ~C683_MSG frames, exit / new car / re-entry work.
MODE=chase: a real pursuit first (felony 0x1000, the player set in front of a patrol cop as cops_d1 does, until a record is in
state 4 with the position known), then the wreck -> Driver 1's game over as before (end word 1 within 6 s). C683=0: Driver 1 (game over) in both modes."""
import importlib.util, os, struct, time
from pathlib import Path

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("CHI_C204_TAKE", "1")
os.environ["CHI_C683"] = os.environ.get("C683", "1")
os.environ.pop("CHI_C204_TEST_BRING", None)
CITY = os.environ.get("CITY", "miami")
MODE = os.environ.get("MODE", "free")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
CAR0, MAXD, FC = 0x8009B0A4, 0x80096E7C, 0x800970D8
ST, CNT, LOCK, END, FEL, OOS = 0x800C7008, 0x800C7014, 0x80096878, 0x8009709C, 0x80097708, 0x80097744
_sp = importlib.util.spec_from_file_location("c204_getin_c683", str(Path(__file__).with_name("c204_getin.py")))
gi = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(gi)


def dmg(s):
    return s.word(CAR0 + 0x17C) & 0xFFFF


def words(s):
    return dict(f=s.word(FC), st=s.word(ST), cnt=s.word(CNT), lock=s.word(LOCK), end=s.word(END), dmg=dmg(s),
                mx=s.word(MAXD) & 0xFFFF)


def log_lines(s, key):
    logs = sorted((s.copy_dir / "dev" / "logs").glob("*.log"), key=os.path.getmtime)
    return [l.split("driver.personal: ", 1)[-1] for l in open(logs[-1], errors="replace").read().splitlines() if key in l] if logs else []


def enter_civ(s):
    """c204_getin's way: the nearest standing civilian car, Tanner runs to its door and presses TRIANGLE"""
    tried = []
    for _ in range(4):
        b = gi.civ_target(s, exclude=tried)
        for _ in range(3):
            if b:
                break
            gi.frames(s, 60); b = gi.civ_target(s, exclude=tried)
        if not b:
            return None
        k = b[1]; tried.append(k)
        if gi.goto_door(s, k, "civ car %d" % k):
            return k
    return None


def chase(s):
    s.poke32(FEL, 0x1000)


def real_chase(s):
    """cops_d1's way: felony high, the player set 2500 in front of a patrol cop until a record pursues (state 4) and the
    cops know the position (0x8009770C >= 1) on 10 polls in a row"""
    import math
    t0, run_ok = time.time(), 0
    while time.time() - t0 < 90 and run_ok < 10:
        chase(s)
        raw = s.ram(0x80098950, 0x50 * 22)
        pur = [i for i in range(22) if raw[i * 0x50 + 1] == 4]
        known = s.word(0x8009770C); known = known - (1 << 32) if known >> 31 else known
        run_ok = run_ok + 1 if pur and known >= 1 else 0
        if not pur:
            cops = [i for i in range(22) if raw[i * 0x50 + 5]]
            if cops and run_ok == 0 and int(time.time() - t0) % 6 == 0:
                cx, cy, cz, ch, _ = s.car(cops[0] + 1)
                s.pose(int(cx + math.sin(ch) * 2500), int(cz + math.cos(ch) * 2500), ch, settle=0.3, ground=False)
        time.sleep(0.3)
    s.record("pursuit", detail="pursuers %s, known %d, %.0f s" % (pur, known, time.time() - t0))
    return run_ok >= 10


def wreck(s):
    w = s.word(CAR0 + 0x17C)
    if os.environ.get("ZONES", "1") == "1":            # r3: the front damage zones of a real head-on wreck (smoke)
        for z in (0x114, 0x118):
            s.poke32(CAR0 + z, 0xFFF)
    s.poke32(CAR0 + 0x17C, (w & 0xFFFF0000) | (s.word(MAXD) & 0xFFFF))


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(3.0)
    s.record("before", detail=str(words(s)))
    if MODE == "chase":
        s.check("a real pursuit (record state 4, position known)", real_chase(s))
    wreck(s)
    t0, trace, shots, ff0, burns = time.time(), [], 0, None, 0
    while time.time() - t0 < (6.0 if MODE == "chase" else 12.0):
        if MODE == "chase":
            chase(s)
        w = words(s); trace.append(w)
        if w["st"] == 0xFF0 and ff0 is None:
            ff0 = w["f"]
        if w["st"] == 0xFF0 and shots < 3 and time.time() - t0 > 0.3 + 0.6 * shots:
            s.screenshot("msg_%d" % shots); shots += 1
        if MODE == "free" and w["st"] != 0xFF0 and ff0 is not None and burns < 5 and time.time() - t0 > 3.5 + 2.0 * burns:
            s.screenshot("burn_%d" % burns); burns += 1      # r3: the wreck burns on after the message (Driver 2)
        if w["end"]:
            break
        time.sleep(0.1)
    s.screenshot("after_wreck")
    end = any(w["end"] for w in trace)
    ff = [w["f"] for w in trace if w["st"] == 0xFF0]
    s.record("trace", detail=" ".join("%d:%x/%d/%d/%d/%d" % (w["f"], w["st"], w["cnt"], w["lock"], w["end"], w["dmg"]) for w in trace[::3]))
    s.record("C683 log", detail=" || ".join(log_lines(s, "C683")[-4:]))
    if MODE == "chase" or os.environ["CHI_C683"] != "1":
        s.check("%s: Driver 1's game over" % ("chase" if MODE == "chase" else "C683 off"), end,
                "message frames %s..%s" % (ff[:1], ff[-1:]))
        return
    s.check("no game over 12 s after the wreck", not end and s.word(END) == 0, str(words(s)))
    s.check("damage word stays at max after the message (flames: Driver 1 = Driver 2 AddFlamingEngine at max)", trace[-1]["dmg"] >= trace[-1]["mx"], str(trace[-1]))
    s.check("the wrecked message state ran and ended (frames %s..%s = %d)" % (ff[:1], ff[-1:], (ff[-1] - ff[0]) if ff else 0),
            bool(ff) and 60 <= ff[-1] - ff[0] <= 140 and trace[-1]["st"] != 0xFF0, str(trace[-1]))
    gi.get_out(s, "the wrecked own car")
    for n in range(3):
        gi.frames(s, 10); s.screenshot("out_%d" % n)
    s.hold("cross"); gi.frames(s, 30); s.release(); gi.frames(s, 6)
    k = enter_civ(s)
    s.check("took another car (car %s)" % k, k is not None and not gi.foot(s), str(gi.car(s, 0)))
    s.hold("cross"); gi.frames(s, 45)
    ws = gi.car(s, 0)["ws"]; s.release()
    s.screenshot("new_car")
    s.check("the new car drives (wheel speed %d), no game over" % ws, abs(ws) > 20000 and s.word(END) == 0, str(words(s)))
    gi.get_out(s, "the new car")
    gi.frames(s, 10)
    gi.goto_door(s, 24, "the wrecked own car", secs=60.0)
    s.check("back in the wrecked own car", not gi.foot(s) and dmg(s) >= (s.word(MAXD) & 0xFFFF) - 1, str(words(s)))
    for n in range(2):
        gi.frames(s, 30); s.screenshot("back_burn_%d" % n)
    s.hold("cross"); gi.frames(s, 45)
    ws = gi.car(s, 0)["ws"]; w = words(s); s.release()
    s.screenshot("back_in_wreck")
    s.check("wrecked car: no message, no game over, it does not drive (wheel speed %d)" % ws,
            w["st"] != 0xFF0 and w["end"] == 0 and abs(ws) < 8000, str(w))
    gi.frames(s, 60)
    s.check("no game over at the end", s.word(END) == 0 and s.alive(), str(words(s)))
