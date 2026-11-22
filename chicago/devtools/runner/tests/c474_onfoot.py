"""C474 (Infrastructure #169 17.11.): on foot after a real police chase in Take a Ride CITY (default vegas). Package = probe
env + run_env, CHI_C204=1. Steps: (1) the player waits with felony held 0x1000 until Driver 1's own cops pursue (a record in
pursuit state 4 with a cop slot within NEAR (default 4000) of the player, 0x8009770C > 0) for CHASE_S s (default 6); (2) 'lost': the car is posed (up to 6 hops) onto the traffic
car's spot farthest from every cop and >= LOSE_D (default 12000 D1) from every pursuer (a road), the runner waits for 0x8009770C < 1 (Driver 2's
TannerStuckInCar lets him out only then); felony stays (Driver 1 never lowers it); (3) out (UP + TRIANGLE at rest);
(4) on foot ONFOOT s (default 40): every TRY s TRIANGLE with the test aid CHI_C204_TEST_BRING '0' (the own car set down
beside Tanner on each press) - PASS = back in a car within ONFOOT s. Records per 0.5 s the state-4 records (cop slot,
distance to Tanner) and 0x8009770C. CHI_C474_LOG=1 adds the plugin's diagnosis lines. Player car repaired every poll
(C204 refuses every exit at max damage). Silent / headless like every runner test."""
import math, os, time
from runner import session as _session

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ.setdefault("CHI_C474_LOG", "1")
ENV = _session.probe_env()
ENV.setdefault("CHI_C204", "1")
ENV["CHI_C204_TEST_BRING"] = "0" * 40
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "vegas")
CHASE_S = float(os.environ.get("CHASE_S", "6"))
LOSE_D = int(os.environ.get("LOSE_D", "12000"))
NEAR = int(os.environ.get("NEAR", "4000"))
ONFOOT = float(os.environ.get("ONFOOT", "40"))
TRY = float(os.environ.get("TRY", "3"))
FC, FELONY, PURSUIT, W_JOIN, J_FOOT = 0x800970D8, 0x80097708, 0x8009770C, 0x80023244, 0x08008C9E
CAR0, REC = 0x8009B0A4, 0x80098950


def s32(v):
    return v - (1 << 32) if v >> 31 else v


def foot(s):
    return s.word(W_JOIN) == J_FOOT


def repair(s):
    w = s.word(CAR0 + 0x17C)
    if w & 0xFFFF:
        for k, b in enumerate((0, 0)):
            s.d.cmd("write_ram", addr="0x%08X" % (CAR0 + 0x17C + k), val=b)


def recs(s):
    raw = s.ram(REC, 22 * 0x50)
    return [(i, raw[i * 0x50 + 1], raw[i * 0x50 + 5], raw[i * 0x50 + 0x10] & 7) for i in range(22)]


def pursuers(s):
    px, _, pz, _, _ = s.car(0)
    out = []
    for i, st, slot, m in recs(s):
        if st == 4:
            x, _, z, _, _ = s.car(i + 1)
            out.append((i, slot, m, int(math.hypot(x - px, z - pz))))
    return out


def tap(s, *b, after=1.0, frames=3):
    bits = {"up": 0x1000, "triangle": 0x10}
    want = sum(bits.get(x, 0) for x in b)
    s.hold(*b)
    t = time.time()
    while (s.word(0x8009705C) & want) != want and time.time() - t < 3.0:
        time.sleep(0.005)
    f0 = s.word(FC)
    while s.word(FC) < f0 + frames - 1 and time.time() - t < 3.0:
        time.sleep(0.005)
    s.release(); time.sleep(after)


def stop(s, secs=6.0):
    t = time.time()
    ws = lambda: s32(s.word(CAR0 + 0x104))
    while abs(ws()) > 8192 and time.time() - t < secs:
        s.hold("square" if ws() > 0 else "cross"); time.sleep(0.04); s.release(); time.sleep(0.03)
    time.sleep(0.3)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2)
    s.check_city(CITY, "level")
    # (1) a real pursuit by Driver 1's cops
    t0 = time.time(); since = None; p = []
    while time.time() - t0 < 150:
        s.poke32(FELONY, 0x1000) if s.word(FELONY) != 0x1000 else None
        repair(s)
        p = [c for c in pursuers(s) if c[1]]
        if any(c[3] < NEAR for c in p) and 0 < s32(s.word(PURSUIT)):
            since = since or time.time()
            if time.time() - since >= CHASE_S:
                break
        else:
            since = None
        time.sleep(0.25)
    s.record("chase", detail="pursuers %s known %d felony %d after %.0f s" % (p, s32(s.word(PURSUIT)), s.word(FELONY), time.time() - t0))
    if not s.check("Driver 1's cops pursue (state 4 + cop slot, position known)", since is not None, str(p)):
        return
    # (2) lost: posed onto a traffic car's spot far from every pursuer, until the position is unknown
    lost = False
    for attempt in range(6):
        cops = [(s.car(i + 1)[0], s.car(i + 1)[2]) for i, st, slot, m in recs(s) if st == 4 or slot]
        best = None
        for i, st, slot, m in recs(s):
            if st not in (2, 3, 10) or slot or m == 1:
                continue
            x, y, z, h, _ = s.car(i + 1)
            d = min((math.hypot(x - cx, z - cz) for cx, cz in cops), default=1e9)
            if d >= LOSE_D and (best is None or d > best[0]):    # farthest from every cop: repeated hops move away
                best = (d, x, y, z, h, i)
        if best is None:
            px, py, pz, h, _ = s.car(0)
            best = (0, px + LOSE_D * (1 if attempt % 2 else -1), py, pz + LOSE_D * (1 if attempt % 4 < 2 else -1), h, -1)
        d, x, y, z, h, i = best
        s.pose(int(x), int(z), h, y=y)
        stop(s)
        s.record("lose", detail="try %d: posed at traffic car %d's spot, %d from the nearest pursuer" % (attempt, i, d))
        t1 = time.time(); t_lost = None
        while time.time() - t1 < 25:
            repair(s)
            if s32(s.word(PURSUIT)) < 1:
                t_lost = t_lost or time.time()
                if time.time() - t_lost >= 0.3:
                    lost = True; break
            else:
                t_lost = None
            time.sleep(0.05)
        if not lost:
            continue
        for _ in range(8):
            stop(s)
            s.wait_for(lambda: s32(s.word(PURSUIT)) < 1, 4, "pursuit 0 before the exit tap", fail=False, poll=0.03)
            tap(s, "up", "triangle", after=1.2)
            if foot(s):
                break
        if foot(s):
            break
        lost = False
    s.record("out", detail="foot %s pursuers %s known %d felony %d" % (foot(s), pursuers(s), s32(s.word(PURSUIT)), s.word(FELONY)))
    if not s.check("out of the car after losing the cops", foot(s)):
        return
    # (4) on foot: TRIANGLE every TRY s (own car brought beside him each press)
    t0 = time.time(); nt = t0 + 1.5; inside = None; samples = []; leftover = 0
    while time.time() - t0 < ONFOOT:
        p = pursuers(s); k = s32(s.word(PURSUIT))
        samples.append((round(time.time() - t0, 1), k, p))
        if p:
            leftover += 1
        if time.time() >= nt:
            tap(s, "triangle", after=2.0)
            nt = time.time() + TRY
            if not foot(s):
                inside = time.time() - t0; break
        time.sleep(0.5)
    for row in samples[::4]:
        s.record("on foot", detail="t %.1f known %d state4 %s" % row)
    s.record("leftover", detail="%d of %d samples with a record in state 4" % (leftover, len(samples)))
    s.check("back in a car within %.0f s on foot" % ONFOOT, inside is not None,
            "in after %.1f s" % inside if inside is not None else "still on foot: known %d state4 %s" % (s32(s.word(PURSUIT)), pursuers(s)))
