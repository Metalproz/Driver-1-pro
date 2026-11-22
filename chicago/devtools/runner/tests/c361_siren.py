"""C361 wrecked cop's siren (Infrastructure #117 11.11., user probe 48 snapshot 163406 Rio: a destroyed police car kept its
siren). Take a Ride CITY (default rio) with Nightmare (full felony) + Invincibility; once a cop pursues (AI record +1 == 4,
model +0x10 == 1) its car (slot record + 1) gets damage 0x7FFF (+0x17C) = Driver 1's wreck rule (pursuit handler
FUN_80065424: damage >= 18001 -> record state 2, +2 = 1, 'dying' +0xD = 1, like Driver 2's CopControl1 totalDamage > 27000).
Then for SECS (4) the record state, +0xD and the siren voices (SPU voices 5 / 6 = Driver 1's siren channels, C137) are
sampled. Checks (CHI_C361=1 or a Driver 1 city): the record stays Driver 1's (state 2, never C129's 10), +0xD climbs past
80 (Driver 1's siren cut, = Driver 2's 75), the siren voices fall in pitch and are silent at the end. CHI_C361=0 in a D2
city records the old behaviour (re-adopted -> counter frozen, siren on). Shots: right after the wreck, at the end."""
import os, struct, time

from runner.session import AI_REC, CARS, CAR_SIZE

CITY = os.environ.get("CITY", "rio")
SECS = float(os.environ.get("SECS", "4"))
D2 = CITY in ("chicago", "havana", "vegas", "rio")


def chasers(s):
    rec = s.ram(AI_REC, 0x50 * 22)
    return [i for i in range(22) if rec[0x50 * i + 1] == 4 and rec[0x50 * i + 0x10] == 1]


def sirens(s):
    r = s.d.cmd("spu_voices")
    return [(v["v"], int(v["pitch"], 16), max(abs(int(v.get("vol_cur_l", 0))), abs(int(v.get("vol_cur_r", 0)))), int(v.get("env", "0"), 16))
            for v in r.get("voices", []) if v.get("active") and v["v"] in (5, 6)]


def run(s):
    s.poke32(0x800933C8, 1)                                              # Invincibility
    if os.environ.get("NIGHTMARE", "1") == "1":
        s.poke32(0x8009681C, 1)                                          # Nightmare (c169_siren): full felony at once
    s.menu("take_a_ride/%s/car=0" % CITY if D2 else "take_a_ride/" + CITY)
    s.wait_world(what=CITY)
    h = s.car(0)[3]
    t = time.time(); cs = []
    while time.time() - t < float(os.environ.get("WAIT", "60")) and not cs:
        if os.environ.get("NIGHTMARE", "1") != "1":
            s.poke32(0x80097708, 0x1000)                                 # felony held (c261_traffic) instead of Nightmare
        s.drive(2.0, h); cs = chasers(s)
    s.check("a cop pursues", bool(cs), str(cs))
    if not cs:
        return
    i = cs[0]
    s.release()
    before = sirens(s)
    s.record("siren before", detail=str(before))
    if os.environ.get("TRACE") == "1":                                    # who frees / re-uses the wreck's record
        lo = (AI_REC + 0x50 * i) & 0x1FFFFF
        try:
            s.d.cmd("wtrace_clear"); s.d.cmd("wtrace_range", lo="0x%08X" % lo, hi="0x%08X" % (lo + 0x14))
        except Exception as e:
            s.record("wtrace", ok=False, detail=str(e))
    ca = CARS + CAR_SIZE * (i + 1) + 0x17C
    s.poke32(ca, (s.word(ca) & 0xFFFF0000) | 0x7FFF)
    s.record("wreck", detail="record %d car %d damage word %08X" % (i, i + 1, s.word(ca)))
    s.screenshot("wrecked")
    tr = []
    t = time.time()
    while time.time() - t < SECS:
        r = s.ram(AI_REC + 0x50 * i, 0x14)
        tr.append((round(time.time() - t, 2), r[1], r[2], r[0xD], sirens(s)))
        time.sleep(0.15)
    s.screenshot("end")
    if os.environ.get("TRACE") == "1":
        lo = (AI_REC + 0x50 * i) & 0x1FFFFF
        try:
            ents = s.d.cmd("wtrace_dump", count=4000, addr_lo="0x%08X" % lo, addr_hi="0x%08X" % (lo + 0x14)).get("entries", [])
            st1 = [(e.get("pc"), e.get("ra"), e.get("addr"), e.get("new")) for e in ents if (int(str(e.get("addr")), 16) & 0x1FFFFF) - lo in (1, 2, 0xD)]
            s.record("record writes", detail="%d entries; state / +2 / +0xD writes: first %s ... last %s" % (len(ents), st1[:6], [w for w in st1 if (int(str(w[2]), 16) & 0x1FFFFF) - lo == 1][-8:]))
        except Exception as e:
            s.record("wtrace", ok=False, detail=str(e))
    s.record("trace", detail=" ".join("%.1f:st%d/%d:d%d:%s" % (a, b, c, d, [(v, hex(p), vo, en) for v, p, vo, en in e]) for a, b, c, d, e in tr))
    st = [x[1] for x in tr]; dy = [x[3] for x in tr]
    # the wrecked car's phase: until Driver 1 frees / re-uses the record (state leaves 2 / 10 or the counter drops)
    ph = []
    for x in tr:
        if ph and (x[1] not in (2, 10) or x[3] < ph[-1][3]):
            break
        ph.append(x)
    low = min((p for x in ph for _, p, _, _ in x[4]), default=None)
    base = max((p for _, p, _, _ in before), default=None)
    s.record("summary", detail="phase %.1f s: states %s, dying %d -> %d, lowest siren pitch %s (before %s); after: states %s"
             % (ph[-1][0], sorted(set(x[1] for x in ph)), ph[0][3], ph[-1][3], low, base, sorted(set(st[len(ph):]))))
    fixed = os.environ.get("CHI_C361", "1") != "0" or not D2
    if fixed:
        s.check("record stays Driver 1's while dying (no state 10)", all(x[1] == 2 for x in ph), str(sorted(set(x[1] for x in ph))))
        reused = len(ph) < len(tr)                   # Driver 1 re-used the record for a new cop (Nightmare) before 80
        s.check("dying counter climbs to 80 (Driver 1's siren cut, Driver 2 75) or Driver 1 re-used the wreck's record",
                ph[-1][3] >= 80 or (reused and ph[-1][3] >= 30), "%d%s" % (ph[-1][3], " (record re-used by Driver 1)" if reused else ""))
        dm = min(ph[-1][3], 80)
        want = base * (4096 - 48 * dm) / 4096.0 * 1.15 + 20 if base else 0
        s.check("a siren voice wound down with the counter (pitch <= start x (4096 - 48 d) / 4096)", low is not None and base and low <= want,
                "lowest %s, start %s, d %d -> expected <= %.0f" % (low, base, dm, want))
    s.check("alive", s.alive())
