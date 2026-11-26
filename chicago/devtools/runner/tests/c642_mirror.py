"""C642 MIRROR (Infrastructure #215, 24.11.): Take a Ride CITY (NIGHT=1) with Driver 1's mirror flag 0x8009D8F0 set in the
frontend (MIRROR=1, default; MIRROR=0 = the same run without it = the OFF reference). Needs CHI_C642=1 (the code words).
Sequence: start shot 'a'; POSES='x,z,deg;...' (optional) -> a shot per pose ('p<k>'); steering from standing: cross + LEFT
held STEER s, 3 shots ('c1'..'c3', motion proof) and the car's first clear heading change; drive DRIVE s -> 'b'; then (MIRROR=1)
live toggles at the same spot: 'off' (MIRR 0), 'on' (MIRR 1), 'both' (+ ANTIPODEAN), back; MAP=1: pause -> Show Map ->
'map' shot (+ 'map_off' with MIRR 0) -> resume. Records: the code-word groups' state (cull / input / map) at every shot.
Checks (MIRROR=1): every group on; LEFT turns the car the other physical way than without the cheat (heading delta sign
opposite to LEFTSIGN, measured OFF = the sign Driver 1 gives LEFT) = to the screen left; groups back after MIRR 0."""
import math, os, struct, time

CITY = os.environ.get("CITY", "miami")
NIGHT = os.environ.get("NIGHT", "0") == "1"
MIRROR = os.environ.get("MIRROR", "1") == "1"
DRIVE = float(os.environ.get("DRIVE", "2.5"))
STEER = float(os.environ.get("STEER", "1.2"))
MAP = os.environ.get("MAP", "0") == "1"
LOOK = os.environ.get("LOOK", "0") == "1"
INTERP = os.environ.get("INTERP", "1") == "1"
HDRLOAD = os.environ.get("HDRLOAD", "0") == "1"
POSES = [tuple(float(v) for v in p.split(",")) for p in os.environ.get("POSES", "").split(";") if p]
LEFTSIGN = int(os.environ.get("LEFTSIGN", "0"))      # sign of the heading change Driver 1 gives LEFT (0 = only record)
SESSION = dict(day=os.environ.get("DAY", "var_m57_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m57_chi_night.lev"), s4=True)
MIRR, ANTI = 0x8009D8F0, 0x8009D8EC
GROUPS = {"cull": (0x8007B208, 0x00000000, 0x00021023), "input": (0x800237D8, 0x3C030009, 0x97830DBC),
          "map": (0x80053A98, 0x00451023, 0x00A21023)}
FMAP = (0x80057B58, 0x0C01D18A, 0x0C007FE0)       # full-map DrawPrim call -> the mirror wrapper (only while the map is open)


def groups(s):
    out = {}
    for k, (a, o, n) in GROUPS.items():
        w = s.word(a)
        out[k] = "on" if w == n else "off" if w == o else "%08X" % w
    return out


def heading(s):
    return s.car(0)[3]


def shot(s, name):
    s.screenshot(name)
    fm = s.word(FMAP[0])
    s.record("state " + name, detail="mirr %d anti %d groups %s full-map %s pos %s" % (
        s.word(MIRR), s.word(ANTI), groups(s), "on" if fm == FMAP[2] else "off" if fm == FMAP[1] else "%08X" % fm, s.pos()))


def run(s):
    if HDRLOAD:                                     # a saved replay's header (bit 31) written by 'the game' = the flag follows
        h = s.word(0x80097644)
        s.poke32(0x80097644, h | 0x80000000); time.sleep(0.6)
        s.check("header bit 31 written -> MIRROR on (saved replay load)", s.word(MIRR) == 1, "mirr %d hdr %08X" % (s.word(MIRR), s.word(0x80097644)))
        s.poke32(0x80097644, s.word(0x80097644) & 0x7FFFFFFF); time.sleep(0.6)
        s.check("header bit 31 cleared -> MIRROR off", s.word(MIRR) == 0, "mirr %d hdr %08X" % (s.word(MIRR), s.word(0x80097644)))
    if MIRROR:
        s.poke32(MIRR, 1)                           # the frontend: the words are written before the level's main loop starts
        time.sleep(0.5)
        s.record("frontend", detail="groups %s hdr %08X" % (groups(s), s.word(0x80097644)))
    if CITY in ("chicago", "havana", "vegas", "rio"):
        s.menu("take_a_ride/%s%s/car=0" % (CITY, "/night" if NIGHT else ""))
    else:
        s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY)
    s.release()
    time.sleep(2.0)
    shot(s, "a")
    if MIRROR:
        g = groups(s)
        s.check("code words on in the level", g == {"cull": "on", "input": "on", "map": "on"}, "%s" % g)
        s.check("replay header bit 31", (s.word(0x80097644) >> 31) == 1, "%08X" % s.word(0x80097644))
    for k, p in enumerate(POSES):
        s.pose(int(p[0]), int(p[1]), math.radians(p[2]))
        time.sleep(1.0)
        shot(s, "p%d" % k)
    h0 = heading(s)
    s.hold("cross", "left")
    hs, t0, k = [], time.time(), 0
    while time.time() - t0 < STEER:                 # the first clear turn decides (a long hold can spin the car)
        hs.append((h1 := heading(s)))
        if k < 3 and time.time() - t0 > STEER * (k + 1) / 3.5:
            s.screenshot("c%d" % (k + 1)); k += 1
        time.sleep(0.05)
    s.release()
    first = next((((h - h0 + math.pi) % (2 * math.pi) - math.pi) for h in hs if abs((h - h0 + math.pi) % (2 * math.pi) - math.pi) > 0.15), 0.0)
    dh = (h1 - h0 + math.pi) % (2 * math.pi) - math.pi
    sign = 1 if first > 0 else -1
    s.record("steer", detail="LEFT held %.1f s: heading %.3f -> %.3f (first clear turn %+.3f rad, end %+.3f, sign %+d)" % (STEER, h0, h1, first, dh, sign))
    if LEFTSIGN:
        want = -LEFTSIGN if MIRROR else LEFTSIGN
        s.check("LEFT turns to the screen left", sign == want and abs(first) > 0.1, "first %+.3f, Driver 1's LEFT sign %+d" % (first, LEFTSIGN))
    if INTERP:                                      # interpreted (dirty-RAM) guest instructions per game frame while driving
        try:
            d0 = s.d.cmd("dirty_ram_stats"); f0 = s.word(0x800970D8)
            s.drive(DRIVE)
            d1 = s.d.cmd("dirty_ram_stats"); fr = max(1, (s.word(0x800970D8) - f0) & 0xFFFFFFFF)
            pa = {e["pc"]: e.get("insns", 0) for e in d0.get("per_pc", [])}
            top = sorted(((e.get("insns", 0) - pa.get(e["pc"], 0), e["pc"]) for e in d1.get("per_pc", [])), reverse=True)[:8]
            s.record("interp", detail="%d game frames: %d interpreted insns / frame; top %s" % (
                fr, (d1["insns_run"] - d0["insns_run"]) // fr, [[pc, n // fr] for n, pc in top if n > 0]))
        except Exception as ex:
            s.record("interp", ok=False, detail=str(ex)[:120]); s.drive(DRIVE)
    else:
        s.drive(DRIVE)
    shot(s, "b")
    if LOOK:                                        # look L2 / R2 (swapped with MIRROR: ON 'look_l2' = mirror of OFF 'look_r2')
        s.release(); time.sleep(1.5)
        for b in ("l2", "r2"):
            s.hold(b); time.sleep(0.8); s.screenshot("look_" + b); s.release(); time.sleep(0.6)
    time.sleep(1.5)
    if MIRROR:
        s.poke32(MIRR, 0); time.sleep(0.6); shot(s, "off")
        g = groups(s)
        s.check("code words back to Driver 1 with MIRR 0", g == {"cull": "off", "input": "off", "map": "off"}, "%s" % g)
        s.poke32(MIRR, 1); time.sleep(0.6); shot(s, "on")
        s.poke32(ANTI, 1); time.sleep(0.6); shot(s, "both")
        g = groups(s)
        s.check("MIRROR + ANTIPODEAN: cull on, input / map off", g == {"cull": "on", "input": "off", "map": "off"}, "%s" % g)
        s.poke32(ANTI, 0); time.sleep(0.6)
    if MAP:
        s.vpress("start", 0.25, 1.2)
        cur, tries = s.word(s.PAUSE_CURSOR), 0
        while cur != 9 and tries < 16 and 0 <= cur <= 15:
            tries += 1
            s.vpress("down" if cur < 9 else "up", 0.25, 0.4)
            cur = s.word(s.PAUSE_CURSOR)
        s.vpress("cross", 0.25, 1.5)
        shot(s, "map")
        if MIRROR:
            s.check("full-map wrapper in while the map is open", s.word(FMAP[0]) == FMAP[2], "%08X" % s.word(FMAP[0]))
        if CITY in ("chicago", "havana", "vegas", "rio"):
            for b in ("left", "up"):                  # pan (C565 in the Driver 2 cities): mirrored pan = full frames
                s.vpress(b, 0.6, 0.8)
            shot(s, "map_pan")
        if MIRROR:
            s.poke32(MIRR, 0); time.sleep(0.8); shot(s, "map_off"); s.poke32(MIRR, 1); time.sleep(0.5)
        s.vpress("cross", 0.25, 1.0)
        if MIRROR:
            s.check("full-map words back after the map", s.word(FMAP[0]) == FMAP[1] and s.word(0x8001FF80) == 0x001410C2,
                    "%08X %08X" % (s.word(FMAP[0]), s.word(0x8001FF80)))
        s.vpress("start", 0.25, 1.0)
        time.sleep(1.0)
        shot(s, "resumed")
