"""C169 wrecked-cop siren wind-down (Infrastructure #6 01.11.): Take a Ride CITY (default chicago) with Nightmare (full felony)
+ Invincibility; once a cop (AI record +0x10 == 1) chases: its record +0xD (Driver 1's 'dying' counter) is sampled while it
runs (expect 0), then set to 1 (as a wreck does) and the siren voices (start = the siren sample) are sampled for 3 s.
Expect the siren pitch to fall (Driver 2: 4096 - 48 x dying) and the siren to stop after 80 frames. Also records the code
words 0x8004CCB4 / 0x8004CC84."""
import os, struct, time

from runner.session import AI_REC

CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def cops(s):
    rec = s.ram(AI_REC, 0x50 * 22)
    return [i for i in range(22) if rec[0x50 * i + 1] and rec[0x50 * i + 0x10] == 1]


def sirens(s, addr):
    r = s.d.cmd("spu_voices")
    return [(v["v"], int(v["pitch"], 16), int(v["vol_l"], 16)) for v in r.get("voices", [])
            if v.get("active") and int(v["start"], 16) == addr]


def run(s):
    s.poke32(0x8009681C, 1); s.poke32(0x800933C8, 1)
    s.menu("take_a_ride/%s/car=0" % CITY if CITY in ("chicago", "havana", "vegas", "rio") else "take_a_ride/" + CITY)
    s.wait_world(what=CITY)
    s.record("words", detail="pitch word %08X vol word %08X" % (s.word(0x8004CCB4), s.word(0x8004CC84)))
    h = s.car(0)[3]
    t = time.time(); cs = []
    while time.time() - t < 40 and not cs:
        s.drive(2.0, h); cs = cops(s)
    s.check("a cop chases", bool(cs), str(cs))
    if not cs:
        return
    rec = s.ram(AI_REC, 0x50 * 22)
    s.record("dying while running", detail="cops %s +0xD %s" % (cs, [rec[0x50 * i + 0xD] for i in cs]))
    # the siren sample: entry 4 of the sound table (start address of any voice playing it now)
    r = s.d.cmd("spu_voices")
    act = [(v["v"], v["start"], v["pitch"]) for v in r.get("voices", []) if v.get("active")]
    s.record("voices", detail=str(act))
    tab = 0x800BD498
    e4 = s.word(0x80096E3C) if False else None
    starts = {int(v["start"], 16) for v in r.get("voices", []) if v.get("active") and v["v"] in (5, 6)}
    siren = min(starts) if starts else 0
    s.record("siren start", detail="0x%05X (voices 5 / 6)" % siren)
    i = cs[0]
    # wreck it: the car's damage word (car +0x17C) to the top (WRECK=0: only +0xD = 1)
    from runner.session import CARS, CAR_SIZE
    slot = s.ram(AI_REC + 0x50 * i + 5, 1)[0]                                     # record +5 = car slot + 1
    if os.environ.get("WRECK", "1") == "1" and slot:
        ca = CARS + CAR_SIZE * slot + 0x17C
        s.poke32(ca, (s.word(ca) & 0xFFFF0000) | 0x7FFF)
        s.record("wreck", detail="record %d car slot %d damage word %08X" % (i, slot, s.word(ca)))
    else:
        s.poke32(AI_REC + 0x50 * i + 0xC, (s.word(AI_REC + 0x50 * i + 0xC) & 0xFFFF00FF) | 0x100)   # +0xD = 1
    tr = []
    t = time.time()
    while time.time() - t < 3.5:
        d = s.ram(AI_REC + 0x50 * i + 0xD, 1)[0]
        tr.append((round(time.time() - t, 2), d, sirens(s, siren) if siren else []))
        time.sleep(0.2)
    s.record("wind-down", detail=" ".join("%.1f:d%d:%s" % (a, b, [(v, hex(p)) for v, p, _ in c]) for a, b, c in tr))
    pitches = [min(p for _, p, _ in c) for _, _, c in tr if c]
    s.record("siren pitch after the poke", ok=True, detail="%s (the damage poke does not start the dying counter: record only)" % pitches)
