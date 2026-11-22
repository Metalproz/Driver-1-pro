"""C180 PING PONG (Infrastructure #8 01.11.): Take a Ride CITY with PPM (0x800937F8) = PP (0 = Driver 1 baseline) and
NIGHTMARE (NM=1: every traffic car rams the player = head-on / side / cop hits) for SECS of driving; BUS=1 (D2 city) also
rams the special (bus) first. Sampled every 0.25 s for all cars in use: horizontal speed |car+0x40/48|, upward speed
-car+0x44, spin |car+0x4C..54|, height y, jumps between samples. Checks (PP > 0): cars fly apart (max speed after a hit
above the baseline), no car above / below the map (|y - ground estimate| small: y within [-YUP, YDOWN] of its start
height), no teleport-like jumps, player never stuck (moves when driving), alive."""
import math, os, struct, time

CITY = os.environ.get("CITY", "miami")
PP = int(os.environ.get("PP", "16"))   # C197: 16 = the cheat's value (C190 mask)
NM = os.environ.get("NM", "1") == "1"
BUS = os.environ.get("BUS", "0") == "1"
SECS = float(os.environ.get("SECS", "40"))
TRACE = os.environ.get("TRACE", "0") == "1"   # C182: raw dump per sample (car array, AI records, gp words) -> c182_trace.bin
JUMPK = 0.04                                  # units per second per unit of |car+0x40/48| (2x the traced median)
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
CARS, SZ = 0x8009B0A4, 0x18C


def sample(s, st):
    raw = s.ram(CARS, SZ * 25)
    recst = s.ram(0x80098950, 0x50 * 24)          # C129 phase 3: a state-10 car's jump = Driver 2's ping-out / ping-in (far)
    if st.get("tf"):   # record: float t, 25 x 0x18C car array, 25 x 0x50 AI records, 0x40 B gp words 0x80097880..
        st["tf"].write(struct.pack("<f", time.time() - st["t0"]) + raw + s.ram(0x80098950, 0x50 * 25) + s.ram(0x80097880, 0x40))
    now = time.time()
    for i in range(25):
        o = SZ * i
        x, y, z = struct.unpack_from("<3i", raw, o + 0x18)
        if not (x or z):
            st["prev"].pop(i, None); continue
        vx, vy, vz, wx, wy, wz = struct.unpack_from("<6i", raw, o + 0x40)
        hs = math.hypot(vx, vz)
        st["vmax"] = max(st["vmax"], hs); st["up"] = max(st["up"], -vy); st["w"] = max(st["w"], abs(wx), abs(wy), abs(wz))
        dmg = struct.unpack_from("<H", raw, o + 0x17C)[0]
        model = recst[0x50 * (i - 1) + 0x10] if 1 <= i <= 24 else -1
        if i in st["prev"]:
            px, pz, py, pt, phs, pvy, pdmg, pmodel = st["prev"][i]
            # C186: a slot reused between two samples (despawn + spawn, e.g. a traffic car taken as a chaser) = another
            # car: damage back to 0 or another model (trace c12: car 16 11007 away, damage 21458 -> 0, model 3 -> 2)
            reused = (pdmg > 0 and dmg == 0) or model != pmodel
            d = math.hypot(x - px, z - pz)
            # C186: samples come every ~0.33 s (not 0.25) and Nightmare chasers in pursuit + Ping pong reach |v| 1.7M: a car
            # covers ~0.021 x |v| per second (traces c12: every 6000..8200 'jump' = 0.6..0.9 of that) -> a jump is only a
            # move well beyond the car's own speed over the measured interval
            reach = JUMPK * max(hs, phs) * max(now - pt, 0.05)
            if d > 6000 and d < 15000 and d > reach and not reused and not (1 <= i <= 22 and recst[0x50 * (i - 1) + 1] == 10):   # (bigger = a despawned slot reused far away)
                st["jumps"].append((i, int(d), int(reach)))
            # same car: its height change against its last sample, beyond its own vertical speed (C186: Ping pong throws
            # cars up ~3800 and they land again: trace c12 car 2 vy 612504, 3184 -> 6706 -> 4141 = a flight, not a glitch)
            vreach = JUMPK * max(abs(vy), abs(pvy)) * max(now - pt, 0.05)
            if d < 3000 and not reused:
                if y - py > 1500 and y - py > vreach: st["falls"].append((i, py, y))
                if py - y > 1500 and py - y > vreach: st["lifts"].append((i, py, y))
                st["ylo"] = min(st["ylo"], y); st["yhi"] = max(st["yhi"], y)
        st["prev"][i] = (x, z, y, now, hs, vy, dmg, model)
        if y < st["ymin"][0]: st["ymin"] = (y, i)          # C186: y grows upward; a fall through the map ends far below
        if abs(y) > abs(st.setdefault("ext", (0, 0, 0, 0, 0))[3]):   # C182: the most extreme height and where (x, z, t)
            st["ext"] = (i, x, z, y, round(time.time(), 1))
        if abs(y) > 900:                                       # the trace of cars far off the street level
            st.setdefault("trace", {}).setdefault(i, []).append((x, z, y))


def run(s):
    s.poke32(0x800937F8, PP)
    if NM:
        s.poke32(0x800933C8, 1)
    s.poke32(0x8009681C, 1)                                 # INVINCIBILITY: the player keeps driving through the chaos
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY); time.sleep(2)
    s.record("words", detail="PPM %d NGHT %d hdr %08X" % (s.word(0x800937F8), s.word(0x800933C8), s.word(0x80097644)))
    st = dict(vmax=0, up=0, w=0, ylo=0, yhi=0, jumps=[], prev={}, y0={}, falls=[], lifts=[], t0=time.time(), ymin=(1 << 30, -1))
    ystart = s.car(0)[1]
    if TRACE:
        st["tf"] = open(os.path.join(str(s.dir), "c182_trace.bin"), "wb")
    if BUS:
        bi = s.find_model(5)
        if bi:
            bx, by, bz, bh, _ = s.car(bi)
            px, pz = bx - 4000 * math.sin(bh + 1.2), bz - 4000 * math.cos(bh + 1.2)
            s.pose(int(px), int(pz), math.atan2(bx - px, bz - pz), settle=0.3)
            s.drive(4.0, on_tick=lambda ss: sample(ss, st))
            s.record("bus", detail="special car %d hit: vmax %d up %d" % (bi, st["vmax"], st["up"]))
    t0 = time.time(); moved = 0.0; last = s.car(0)[:3]
    while time.time() - t0 < SECS:
        x, y, z, h, _ = s.car(0)
        s.drive(3.0, h + (0.6 if int(time.time()) % 2 else -0.6), on_tick=lambda ss: sample(ss, st))
        p = s.car(0)[:3]; moved += math.hypot(p[0] - last[0], p[2] - last[2]); last = p
    if st.get("tf"):
        st["tf"].close(); st["tf"] = None
    s.record("chaos", detail="PP %d: max horizontal speed %d, max upward %d, max spin %d, y range %d..%d, jumps %s, falls %s, lifts %s, player moved %d"
             % (PP, st["vmax"], st["up"], st["w"], st["ylo"], st["yhi"], st["jumps"][:6], st["falls"][:4], st["lifts"][:4], moved))
    s.screenshot("chaos")
    tr = {k: (v[0], v[-1], len(v)) for k, v in st.get("trace", {}).items()}
    s.record("extreme", detail="car/x/z/y %s; far-off traces (first, last, n) %s" % (st.get("ext"), tr))
    s.check("no car falls through / flies up (> 1500 in 0.25 s)", not st["falls"] and not st["lifts"], "%s %s" % (st["falls"][:4], st["lifts"][:4]))
    s.check("no car far below the street (start height - 5000)", st["ymin"][0] > ystart - 5000, "lowest y %d (car %d), player start y %d" % (st["ymin"][0], st["ymin"][1], ystart))
    if os.environ.get("CHI_C197_LOG") == "1":   # C197: the plugin's per-frame log replaces the sampled guesses (exact)
        import sys
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
        import c197_events
        import glob
        time.sleep(1.0)
        logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)   # the live log (as Session.stop)
        live = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
        fl = 2400 if PP & 0x20 else 1200              # C252 PING PONG ULTRA (PP 48): 2 x the sling, 2 x the in-frame bound
        ok, txt = c197_events.verdict(live, fl)
        s.check("per frame: no flight > %d in one frame," % fl + " no car below its ground or off the map (C197 log)", ok, txt)
        s.record("jumps (sampled, informational)", detail=str(st["jumps"][:6]))
    else:
        s.check("no teleport-like jumps (6000..15000 between samples, beyond the car's speed)", not st["jumps"], str(st["jumps"][:6]))
    s.check("player keeps moving", moved > 5000, "%d" % moved)
    if PP:
        s.check("high scores off", s.word(0x80096F00) == 0, "%d" % s.word(0x80096F00))
        s.check("replay header bit 11", (s.word(0x80097644) >> 11) & 1 == 1, "%08X" % s.word(0x80097644))
    s.check("alive", s.alive())
