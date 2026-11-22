"""C268 #90: Driver 2's bombs (bomberman.c / job_fx.c, chicago/u2/u2_bombs.c, CHI_U2_BOMBS=1).
MODE=throw (default, M13): the chase car (THROWS_BOMBS) drops bombs every 8..52 frames while the target runs; they bounce once
and explode (LITTLE_BANG) or blow up on a car (BIG_BANG); explosions push / damage the cars they meet (not the thrower).
Steps: the chase starts, bombs are thrown, a pad bot follows the chase car FOLLOW_S s: bombs thrown >= 3, explosions >= 1;
an explosion that hit the player's car raised its damage.
MODE=berm (M23): into the bomb car (DETONATOR), CHI_U2_TIMESCALE=0.25: the bomb countdown runs out -> BombThePlayerToHellAndBack:
the car fully damaged, 3 bombs dropped there -> their explosions; the mission fails (out of time)."""
import math, os, re, struct, time
import importlib.util
from pathlib import Path

_E = os.environ
BMODE = _E.get("BOMB_MODE", "throw")
_E.setdefault("MISSION", "23" if BMODE == "berm" else "13"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_bm", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
_sl = importlib.util.spec_from_file_location("u2_lead_bm", Path(__file__).with_name("u2_lead.py"))
LD = importlib.util.module_from_spec(_sl); _sl.loader.exec_module(LD)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV.update({k: _E[k] for k in ("CHI_U2_BOMBS",) if k in _E})   # (default ON inside CHI_U2)
if BMODE == "berm":
    ENV["CHI_U2_TIMESCALE"] = "0.25"
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)
CAR0, SZ, MAXDMG = 0x8009B0A4, 0x18C, 0x80096E7C
FOLLOW_S = float(_E.get("FOLLOW_S", "40"))


def lines(s, key):
    return [l for l in UM.u2_log(s) if key in l]


def start_fast(s):
    """the menu path without its post-load sleeps (u2_mission's chase shim): M13's chase runs from core frame 1 and is lost in
    ~4 s while the player stands"""
    import runner.session as _sm
    real = _sm.time

    class _T:
        def __getattr__(self, k):
            return getattr(real, k)

        def sleep(self, d):
            if d >= 2.5 and s.in_level():
                return
            real.sleep(d)
    _sm.time = _T(); UM.time = _T()
    try:
        UM.menu_mission(s, UM.MISSION)
    finally:
        _sm.time = real; UM.time = real
    s.wait_for(s.in_level, 120, "in level")


def run(s):
    m = UM.MISSION
    if BMODE == "berm":
        UM.start(s)
    else:
        start_fast(s)
    if BMODE == "berm":
        k = UM.getin_target(s, 0)
        s.record("in the bomb car", detail="car %d (now the player's car 0)" % k)
        # explosion vs the player's car (test aid status +0x94: a bomb on it -> BIG_BANG), driving (DamageCar: moving cars only)
        s.hold("cross"); time.sleep(1.0)
        dd0 = s.word(CAR0 + 0x17C) & 0xFFFF; n0 = len(lines(s, "hit car 0:"))
        UM.poke(s, UM.status(s)["base"] + 0x94, 1)
        s.wait_for(lambda: len(lines(s, "hit car 0:")) > n0, 5, "the explosion meets the player's car")
        s.release(); time.sleep(0.3)
        dd1 = s.word(CAR0 + 0x17C) & 0xFFFF
        hl = lines(s, "hit car 0:")[-1]
        s.check("BIG_BANG on the player's car: pushed + damaged", "type 0" in hl and dd1 > dd0, "%s; damage %d -> %d" % (hl.split("U2 ")[1], dd0, dd1))
        s.wait_for(lambda: lines(s, "blown up"), 120, "the bomb countdown runs out: BombThePlayerToHellAndBack")
        s.record("berm", detail=str(lines(s, "blown up")[:1]))
        nb = len(lines(s, "_BANG at"))
        s.wait_for(lambda: len(lines(s, "_BANG at")) >= nb + 1, 15, "the bombs explode")
        dmg, mx = s.word(CAR0 + 0x17C) & 0xFFFF, s.word(MAXDMG) & 0xFFFF
        time.sleep(2.0)
        bangs = [l.split("U2 ")[1][:60] for l in lines(s, "_BANG at")]
        s.check("M23: the bomb car fully damaged + its bombs explode", dmg >= mx and len(bangs) >= 2,
                "damage %d of %d, explosions %s" % (dmg, mx, bangs))
        st = UM.status(s)
        s.check("M23: failed (out of time)", st["state"] in (2, 4) and st["reason"] == 1, str(st))
        s.screenshot("berm")
        return
    s.wait_for(lambda: lines(s, " chase: target"), 30, "the chase starts", poll=0.05)
    cl = lines(s, " chase: target")[0]
    s.record("chase", detail=cl)
    k = int(re.search(r" car (\d+)", cl).group(1))
    UM.poke(s, 0x8009681C, 1)                        # INVINCIBILITY (test aid: the bot's crashes do not end the run)
    d0 = s.word(CAR0 + 0x17C) & 0xFFFF
    mn, mx, mean = LD.follow(s, k, FOLLOW_S) if UM.status(s)["state"] == 1 else (0, 0, 0)
    thrown, little, big = len(lines(s, "bomb thrown")), len(lines(s, "LITTLE_BANG")), len(lines(s, "BIG_BANG"))
    hits = lines(s, "hit car")
    hit0 = [l for l in hits if "hit car 0:" in l]
    d1 = s.word(CAR0 + 0x17C) & 0xFFFF
    s.record("follow", detail="dist min %.0f max %.0f mean %.0f; thrown %d little %d big %d hits %d (player %d); damage %d -> %d" %
             (mn, mx, mean, thrown, little, big, len(hits), len(hit0), d0, d1))
    s.check("M13: bombs thrown by the chase car (>= 3)", thrown >= 3, "%d" % thrown)
    s.check("M13: bombs explode (>= 1)", little + big >= 1, "little %d big %d" % (little, big))
    if hit0:
        s.record("player hit by the bot run", detail="%s; %d -> %d" % (hit0[:2], d0, d1))
    s.screenshot("bombs")
