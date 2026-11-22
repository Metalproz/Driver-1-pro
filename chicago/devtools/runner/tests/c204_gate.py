"""C204 on-foot gate (Infrastructure #32, user rule 06.11.): with the option on (CHI_C204=1, CHI_C204_TAKE=1) getting out
(UP + TRIANGLE held while stopped) works only in Take a Ride; Driver 1 missions, every Driving Game, Survival in a Driver 2
city, Training and the Interview car park refuse it. MODE picks the game mode (one per launch):
  ride:CITY                 Take a Ride (allowed)
  undercover                Undercover new game (first mission = the Interview car park 0xAE)
  race:N:ROW                Driving Games race N (0 Pursuit, 1 Getaway, 2 Cross Town Checkpoint, 3 Trail Blazer), list row
  survival:CITY             Driving Games Survival (miami / frisco / la / ny / chicago ...)
  dirt                      Driving Games Dirt Track (practice, track 0)
  training                  main menu Training (third entry)
Entry navigation reuses the c181_* tests (own car, CAR=0). Check: the mission number, then the exit request: on foot
(code word 0x80023244) only where allowed."""
import importlib, os, sys, time

MODE = os.environ.get("MODE", "ride:miami")
os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_TAKE", "1")
os.environ.setdefault("CHI_C204_LOG", "1")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
W_JOIN, J_FOOT = 0x80023244, 0x08008C9E
CAR0 = 0x8009B0A4
ALLOWED = (0x78, 0x7E)


def _mod(name, **env):
    for k, v in env.items():
        os.environ[k] = str(v)
    sys.path.insert(0, os.path.dirname(__file__))
    return importlib.reload(importlib.import_module(name))


def wheel_speed(s):
    v = s.word(CAR0 + 0x104)
    return v - (1 << 32) if v >> 31 else v


def enter(s):
    kind, *a = MODE.split(":")
    if kind == "ride":
        s.menu("take_a_ride/%s" % a[0]); s.wait_world(what=a[0]); time.sleep(2)
    elif kind == "undercover":
        s.menu("undercover/new_game"); s.wait_for(s.in_level, 120, "in level"); time.sleep(6)
    elif kind == "race":
        _mod("c181_race", RACE=a[0], ROW=a[1] if len(a) > 1 else 0, WX=0, CAR=0).run(s)
    elif kind == "survival":
        _mod("c181_survival", CITY=a[0], WX=0, CAR=0).run(s)
    elif kind == "dirt":
        _mod("c181_dirt", ROW=0, TT=0, CAR=0).run(s)
    elif kind == "training":
        s.press("triangle"); time.sleep(2)
        for b in ["right"] * 2:
            s.press(b, gap=0.6)
        s.screenshot("menu_training")
        s.press("cross", gap=2.0)
        for _ in range(4):                                # any follow-up screen (city / confirm): confirm
            if s.in_level(): break
            s.screenshot("training_step"); s.press("cross", gap=3.0)
        s.wait_for(s.in_level, 120, "in level (training)"); time.sleep(6)
    else:
        raise ValueError(MODE)


def run(s):
    enter(s)
    m = s.word(0x80096808)
    want = ALLOWED[0] <= m <= ALLOWED[1]
    s.record("mode", detail="%s: mission %#x type %#x CITY %d -> exit %s" % (MODE, m, s.word(0x800967F4), s.word(0x80096834),
                                                                             "allowed" if want else "refused"))
    t = time.time()                                       # stand still (Driving Games may start rolling / chased)
    while abs(wheel_speed(s)) > 2000 and time.time() - t < 6:
        s.hold("square"); time.sleep(0.05); s.release(); time.sleep(0.05)
    s.hold("up", "triangle")                          # a few game frames (held longer = TRIANGLE on foot = back in)
    t = time.time()
    while (s.word(0x8009705C) & 0x1010) != 0x1010 and time.time() - t < 3.0:
        time.sleep(0.005)
    f0 = s.word(0x800970D8)
    while s.word(0x800970D8) < f0 + 2 and time.time() - t < 3.0:
        time.sleep(0.005)
    s.release(); time.sleep(1.5)
    foot = s.word(W_JOIN) == J_FOOT
    s.screenshot("after_exit_request")
    exp_ok = MODE.split(":")[0] == "ride"
    s.check("mission %#x is %s by the gate (Take a Ride only)" % (m, "allowed" if want else "refused"), want == exp_ok, "%#x" % m)
    s.check("UP + TRIANGLE: %s" % ("got out" if exp_ok else "stays in the car"), foot == exp_ok,
            "on foot %s, speed %d, felony %d" % (foot, wheel_speed(s), s.word(0x80097708)))
