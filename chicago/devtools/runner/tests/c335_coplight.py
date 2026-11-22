"""C335 Driver 2's cop light bar per city (Infrastructure #103 11.11.): Take a Ride CITY (default havana) with Nightmare (full
felony) + Invincibility; once a cop chases (AI record +0x10 == 1), screenshots while it is near, and the code words of
FUN_80046000 that C335 switches (expect Havana / Rio: 0x80046098 = 0x24130000, Chicago: 0x80046158 = 0, Las Vegas and any
Driver 1 city: Driver 1's words). Env passes through (CHI_C335=1 on, unset = Driver 1's bar)."""
import os, time

from runner.session import AI_REC, probe_env

CITY = os.environ.get("CITY", "havana")
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"),
               night=os.environ.get("NIGHTLEV", "var_m49_chi_night.lev"), s4=True,
               env=probe_env(os.environ.get("C335_PROBE", "d2 cities 49")))
WORDS = (0x800460B0, 0x80046120, 0x800461E0, 0x80046158, 0x80046098, 0x800460DC, 0x80046198)


def cops(s):
    rec = s.ram(AI_REC, 0x50 * 22)
    return [i for i in range(22) if rec[0x50 * i + 1] and rec[0x50 * i + 0x10] == 1]


def run(s):
    s.poke32(0x8009681C, 1); s.poke32(0x800933C8, 1)
    s.menu("take_a_ride/%s/car=0" % CITY if CITY in ("chicago", "havana", "vegas", "rio") else "take_a_ride/" + CITY)
    s.wait_world(what=CITY)
    h = s.car(0)[3]
    t = time.time(); cs = []
    while time.time() - t < 40 and not cs:
        s.drive(2.0, h); cs = cops(s)
    s.check("a cop chases", bool(cs), str(cs))
    s.record("code words", detail=" ".join("%08X=%08X" % (a, s.word(a)) for a in WORDS))
    for k in range(4):
        time.sleep(1.0)
        s.screenshot("cop_%d" % k)
