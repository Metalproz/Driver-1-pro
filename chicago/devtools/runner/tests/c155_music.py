"""C155 D2 music playback check: Take a Ride in CITY (default havana), NIGHT=1 for night; after WAIT s in the level:
the SPU reverb-on voice mask (spu_status eon: Driver 2 plays music dry on voices 16-23), the bank base addresses
(0x800BD484, banks 0-4), bank 2's (music) and bank 3's first table entries (0x800BCA74 + bank x 0x200, 16 B each: addr,
size, ..), whether bank 3's entries 0-2 point into the music block (the 35-sample Havana night song spills 32-34 there),
and the player engine slot addresses (bank 0 entries 1 / 2). Records an audio capture (AUDIO s). Checks: music voices dry
(eon bits 16-23 clear) when DRY=1; bank 3 entries 0-2 outside the music block."""
import json, os, struct, time

SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT") == "1"
WAIT = float(os.environ.get("WAIT", "8"))
TAB, BASE = 0x800BCA74, 0x800BD484


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(WAIT)
    st = s.d.cmd("spu_status")
    eon = int(st.get("eon", "0"), 16)
    bases = list(struct.unpack("<5I", s.ram(BASE, 20)))
    ent = lambda b, k: struct.unpack_from("<4I", s.ram(TAB + 0x200 * b + 16 * k, 16))
    b2 = [ent(2, k) for k in range(32)]
    b3 = [ent(3, k) for k in range(4)]
    b0 = [ent(0, k) for k in range(3)]
    n2 = sum(1 for e in b2 if e[0])
    m_lo, m_hi = bases[2], bases[3]
    spill = [k for k in range(3) if m_lo <= b3[k][0] < m_hi]
    mus_end = max((e[0] + e[1] for e in b2 if e[0] and e[1]), default=0)
    out = {"eon": hex(eon), "reverb_on": st.get("reverb_on"), "bases": [hex(v) for v in bases],
           "bank2": [[hex(v) for v in e[:2]] for e in b2], "bank3": [[hex(v) for v in e[:2]] for e in b3],
           "bank0": [[hex(v) for v in e[:2]] for e in b0], "spill": spill, "music_end_32": hex(mus_end)}
    (s.dir / "music.json").write_text(json.dumps(out, indent=1))
    s.record("spu", detail="eon %s reverb_on %s; bases %s; bank 2 entries %d, end(32) %#x; bank 3 e0-2 %s; player engine %s / idle %s" % (
        hex(eon), st.get("reverb_on"), out["bases"], n2, mus_end, out["bank3"][:3], out["bank0"][1], out["bank0"][2]))
    if float(os.environ.get("AUDIO", "0")) > 0:
        s.audio("music", secs=float(os.environ["AUDIO"]))
    if os.environ.get("DRY") == "1":
        s.check("music voices 16-23 dry", not (eon >> 16) & 0xFF, hex(eon))
    s.check("bank 3 entries 0-2 not in the music block", not spill, "spill %s" % spill)
