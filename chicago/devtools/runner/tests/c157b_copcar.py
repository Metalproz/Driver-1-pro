"""C157b police pack as the player's car (Infrastructure #7 01.11.; exe c157b + plugin COPF / COPP): Take a Ride CITY
(default chicago) with car list row CAR (default 1 = Miami Police Car). Checks: COPF / Driver 1's player-cop flag
0x80096840 set, COPP (the pack's own light bar) set; R1 toggles the siren word 0x80097080 (no horn) and voice 4 plays the
siren entry 4 while it is on; screenshots with the siren off / on (light bar). CAR of a non-police pack: all words 0."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c137_sounds import table

CITY = os.environ.get("CITY", "chicago")
CAR = int(os.environ.get("CAR", "1"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
COPF, COPP, FLAG, SIREN = 0x800937DC, 0x800937E0, 0x80096840, 0x80097080


def voice4(s, n=10):
    st = set()
    for _ in range(n):
        r = s.d.cmd("spu_voices")
        for v in r.get("voices", []) if isinstance(r, dict) else []:
            if v.get("v") == 4 and v.get("active") and v.get("start"):
                st.add(int(v["start"], 16))
        time.sleep(0.1)
    return st


def run(s):
    s.menu("take_a_ride/%s/car=%d" % (CITY, CAR)); s.wait_world(what=CITY); time.sleep(2)
    w = dict(copf=s.word(COPF), flag=s.word(FLAG), copp=s.word(COPP), siren=s.word(SIREN))
    s.record("words", detail=" ".join("%s %08X" % kv for kv in w.items()))
    police = os.environ.get("POLICE", "1") == "1"
    if not police:
        s.check("non-police pack: Driver 1 words", w["copf"] == 0 and w["flag"] == 0 and w["copp"] == 0, str(w))
        return
    s.check("player cop flag set", w["copf"] == 1 and w["flag"] == 1 and w["copp"] != 0, str(w))
    s.screenshot("siren_off")
    s.press("r1", gap=0.6)
    on = s.word(SIREN)
    t = table(s)
    v4 = voice4(s)
    s.screenshot("siren_on")
    s.record("siren", detail="0x80097080 %d, voice 4 starts %s, entry 4 %05X" % (on, sorted("%05X" % a for a in v4), t[4][0]))
    s.check("R1 toggles the siren", on != 0, "%d" % on)
    s.check("voice 4 plays the siren entry", t[4][0] in v4, "%s vs %05X" % (sorted("%05X" % a for a in v4), t[4][0]))
    s.press("r1", gap=0.6)
    s.check("R1 again: siren off", s.word(SIREN) == 0, "%d" % s.word(SIREN))
    s.check("alive", s.alive())
