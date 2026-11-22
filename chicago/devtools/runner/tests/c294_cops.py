"""C294 (Infrastructure #81 09.11.): cop speed in a Driver 2 city. Take a Ride CITY (default chicago), felony held at FEL
(default 0x1000, 0x80097708) so Driver 1's director sends cops; the player stands (or drives with DRIVE=s: cross held, NOCLIP
on) for WAIT s (default 60). Every sample: each AI record (0x80098950 + 0x50 n) in the pursuit state 4 with a cop slot (+5):
its car's speed (+0x108, units / frame), thrust (+0xF0), the slot record's desired speed ([0x800933D8] + slot x 0x7A8, +0x24)
and the distance to the player. Records the cop words (gCopMaxPowerScale 0x80097700, gCopDesiredSpeedScale 0x80097740, auto
limits 0x800C4C7C / 80), Driver 1's speed tables 0x8008BBD8 / E4, the max / p95 cop speed, max desired, max |thrust|, the
closest approach and how long a cop stayed within NEAR (default 1500). Compare CHI_C294=0 / 1 (expected x 0.924 on speed,
desired and thrust). EXPECT_TABLE=1 checks the tables (C294 on: Driver 2's x 1.32 = 268 277 286 / 314 351 388)."""
import math, os, struct, time
from runner import session as _session

_E = os.environ
CITY = _E.get("CITY", "chicago")
WAIT = float(_E.get("WAIT", "60"))
DRIVE = float(_E.get("DRIVE", "0"))
FEL = int(_E.get("FEL", "0x1000"), 0)
NEAR = int(_E.get("NEAR", "1500"))
ENV = _session.probe_env()
SESSION = dict(day=_E.get("DAY", "var_m45_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m45_chi_night.lev"), s4=True, env=ENV)
REC, CARB, CARSZ, SLOT, SLOTSZ = 0x80098950, 0x8009B230, 0x18C, 0x800C4690, 0x7A8
FELW, FC = 0x80097708, 0x800970D8


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def words(s):
    w = {k: s32(s.word(a)) for k, a in (("power", 0x80097700), ("speed", 0x80097740), ("autoP", 0x800C4C7C),
                                        ("autoS", 0x800C4C80), ("cutoff", 0x800C4C94), ("diff", 0x80096870))}
    w["tables"] = [s32(s.word(0x8008BBD8 + 4 * i)) for i in range(6)]
    return w


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what="start"); time.sleep(1)
    s.check_city(CITY, "level")
    w0 = words(s)
    s.record("cop words at start", detail=str(w0))
    if DRIVE:
        s.poke32(0x800937D8, 1)                      # NOCLIP: the player's straight drive passes the buildings
    samples, near_f, best_d = [], 0, 1 << 30
    t0 = time.time(); f0 = s.word(FC)
    driving = False
    while time.time() - t0 < WAIT:
        if s.word(FELW) != FEL:                      # quiet poke (no step line per sample)
            for k in range(4):
                s.d.cmd("write_ram", addr="0x%08X" % (FELW + k), val=(FEL >> (8 * k)) & 0xFF)
        raw = s.ram(REC, 0x50 * 22)
        slotb = s.word(0x800933D8) or SLOT          # the slot table pointer (relocated by the exe patches)
        px, _, pz = s.pos()
        f = s.word(FC)
        for i in range(22):
            st, slot = raw[i * 0x50 + 1], raw[i * 0x50 + 5]
            if st != 4 or not slot:
                continue
            sr = slotb + SLOTSZ * slot
            ca = s.word(sr + 0x7A4)
            c = s.ram(ca if ca >> 24 == 0x80 else CARB + CARSZ * i, 0x110)
            x, _, z = struct.unpack_from("<3i", c, 0x18)
            thrust, = struct.unpack_from("<i", c, 0xF0)
            spd, = struct.unpack_from("<i", c, 0x108)
            des = s32(s.word(sr + 0x24))
            d = math.hypot(x - px, z - pz)
            samples.append((f, i, spd, thrust, des, d))
            best_d = min(best_d, d)
        if any(q[5] < NEAR for q in samples[-3:]):
            near_f += 1
        if DRIVE and samples and not driving:
            s.hold("cross"); driving = True
        if DRIVE and driving and time.time() - t0 > DRIVE + WAIT / 2:
            s.release()
        time.sleep(0.05)
    s.release()
    w1 = words(s)
    if not samples:
        s.check("a cop pursued", False, "no pursuit in %.0f s (words %s)" % (WAIT, w1))
        return
    sp = sorted(q[2] for q in samples)
    p95 = sp[int(len(sp) * 0.95) - 1]
    s.record("cops", detail="%d samples, %d cops; speed max %d p95 %d units/frame (= %d / %d per s); desired max %d; |thrust| max %d; "
             "closest %.0f; near(<%d) samples %d; words end %s" % (len(samples), len({q[1] for q in samples}), sp[-1], p95, sp[-1] * 30,
             p95 * 30, max(q[4] for q in samples), max(abs(q[3]) for q in samples), best_d, NEAR, near_f, w1),
             samples=samples[::2], words=w1, vmax=sp[-1], p95=p95, dmax=max(q[4] for q in samples),
             tmax=max(abs(q[3]) for q in samples))
    s.check("a cop pursued", True, "%d samples" % len(samples))
    if _E.get("EXPECT_TABLE"):
        want = [268, 277, 286, 314, 351, 388] if _E["EXPECT_TABLE"] == "1" else [290, 300, 310, 340, 380, 420]
        s.check("speed tables %s" % want, w1["tables"] == want, str(w1["tables"]))
    s.check("alive", s.alive())
