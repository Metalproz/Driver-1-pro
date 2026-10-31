"""C159 box trace: which half sizes the car-car box builder (FUN_80067C9C + c42e tail -> BOXCAVE 0x80052704 -> CBOX
0x8008A5E4) actually writes into the collision records (+0x40 half x, +0x44 half z) in game. CITY (havana), NIGHT.
Finds the builder's stack frame from the RAM write trace (pc inside 0x80067C9C..0x80067E54), then traces only its two
records (sp + 0x10 / + 0x90, 0x80 B each) while driving into traffic and prints the (pc, value) counts of the +0x40 / +0x44
writes."""
import collections, os, time

CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "0") == "1"
SECS = float(os.environ.get("SECS", "6"))
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)
H = lambda v: int(v, 0) if isinstance(v, str) else v


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(1)
    h = s.car(0)[3]
    d = s.d
    sp = None
    pcs = collections.Counter()
    for lo in range(0x801F8000, 0x80200000, 0x400):
        d.cmd("wtrace_arm", lo="0x%08X" % lo, hi="0x%08X" % (lo + 0x400))
        s.drive(0.8, h)
        for e in d.cmd("wtrace_dump", count=2048, addr_lo="0x%08X" % lo, addr_hi="0x%08X" % (lo + 0x400)).get("entries", []):
            pcs[H(e["pc"]) & 0xFFFFF000] += 1
            if 0x80067C9C <= H(e["pc"]) < 0x80067E58 or 0x80052704 <= H(e["pc"]) < 0x80052788:
                sp = H(e["sp"]); break
        if sp:
            break
    s.record("pc pages", detail=str([("%08X" % a, n) for a, n in pcs.most_common(15)]))
    s.record("builder sp", detail="%s" % (hex(sp) if sp else None))
    if not sp:
        s.check("builder frame found", False); return
    lo, hi = (sp + 0x10) & 0x1FFFFF, (sp + 0x110) & 0x1FFFFF
    d.cmd("wtrace_arm", lo="0x%08X" % lo, hi="0x%08X" % hi)
    s.drive(SECS, h)
    ents = d.cmd("wtrace_dump", count=20000, addr_lo="0x%08X" % lo, addr_hi="0x%08X" % hi).get("entries", [])
    c = collections.Counter()
    for e in ents:
        off = (H(e["addr"]) - lo) % 0x80
        if off in (0x40, 0x44):
            c[("%08X" % H(e["pc"]), "+%X" % off, H(e["new"]))] += 1
    s.record("box writes", detail="%d entries; %s" % (len(ents), sorted(c.items(), key=lambda kv: -kv[1])[:30]))
    s.check("alive", s.alive())
