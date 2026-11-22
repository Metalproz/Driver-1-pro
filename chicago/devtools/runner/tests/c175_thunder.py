"""C175 thunder (Infrastructure #7 01.11.): Take a Ride CITY with Rain (weather row 2), standing SECS s: the thunder sample
in bank 0 entry 31 (log 'C175 thunder sample'), lightning bursts (0x80096AAC < 0) and SPU key-ons at the thunder's address
(spu_events). WX=0 (Day): no thunder key-on, entry 31 untouched by the plugin."""
import glob, os, struct, time
CITY = os.environ.get("CITY", "miami")
WX = int(os.environ.get("WX", "2"))
SECS = float(os.environ.get("SECS", "40"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
TAB31 = 0x800BCA74 + 16 * 31


def run(s):
    d2 = CITY in ("chicago", "havana", "vegas", "rio")
    s.menu("take_a_ride/%s/wx=%d" % (CITY, WX) + ("/car=0" if d2 else "")); s.wait_world(what=CITY); time.sleep(3)
    addr = s.word(TAB31)
    s.d.cmd("spu_events_reset")
    bursts, hits, t = 0, 0, time.time()
    prev = 0
    while time.time() - t < SECS:
        lc = s.word(0x80096AAC); lc = lc - (1 << 32) if lc >> 31 else lc
        if lc < 0 and prev >= 0: bursts += 1
        prev = lc
        r = s.d.cmd("spu_events", count=4096)
        for e in r.get("events", []):
            a = e.get("addr"); a = int(a, 16) if isinstance(a, str) else a
            if e.get("kind") == "KEYON" and addr and a == addr: hits += 1
        s.d.cmd("spu_events_reset")
        time.sleep(0.25)
    s.record("thunder", detail="entry 31 %05X / %d B, lightning bursts %d, thunder key-ons %d" % (addr, s.word(TAB31 + 4), bursts, hits))
    if WX == 2:
        s.check("thunder after lightning", addr and (hits >= 1 or bursts == 0), "bursts %d key-ons %d" % (bursts, hits))
    else:
        s.check("no thunder without rain", hits == 0, "key-ons %d" % hits)
    s.check("alive", s.alive())
