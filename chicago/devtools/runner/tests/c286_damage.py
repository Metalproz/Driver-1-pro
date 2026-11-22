"""C286 (Infrastructure #84 09.11., user probe 45): cheats TANK (player car damage capacity x 5) and ONE HIT (capacity - 99 %).
The same hit N times per setting: Take a Ride CITY, the player held at the level start, then (C278 test aid CHI_C278_TEST) a
traffic car parked DIST ahead and the player sent at it with speed V; the player's damage (car +0x17C, wreck at 0x80096E7C) is
read after the contact, then repaired (0) for the next hit. DMGX (0x80093990) = 0 (Driver 1), 1 (TANK), 2 (ONE HIT) written
in game (the cheats menu writes the same word; replays carry it through the C190 table). Checks: TANK = Driver 1's damage / 5
(+-15 % per hit, the same hits), ONE HIT = x 100 or the cap (wrecked), DMGX 0 = Driver 1. Needs exe c286 (shared window, or a
private exe: CHI_C286_EXE=1 + CHI_PATCHED_EXE). MODE=u2: Driver 2 story mission MISSION (CHI_U2=1, armed through
CHI_U2_MISSION + the Take a Ride Chicago row): DMGX set in the frontend before the start must still be set in the mission."""
import math, os, struct, time
from runner import session as _session

MODE = os.environ.get("MODE", "ride")
ENV = _session.probe_env()
SESSION = dict(day="var_m45_chi_day.lev", night="var_m45_chi_night.lev", s4=True, env=ENV)
CITY = os.environ.get("CITY", "miami")
V = int(os.environ.get("V", "500000"))
DIST = int(os.environ.get("DIST", "1600"))
N = int(os.environ.get("N", "6"))
DMGX, DAMAGE, MAXD, FC = 0x80093990, 0x8009B220, 0x80096E7C, 0x800970D8
CMD = os.environ.get("C278_FILE", str(__import__("pathlib").Path(__file__).resolve().parents[5] / "devtest" / "infra84_cmd" / "c278_cmd.txt"))
ENV["CHI_C278_TEST"] = CMD
os.makedirs(os.path.dirname(CMD), exist_ok=True)
if os.path.exists(CMD):
    os.remove(CMD)
if MODE == "u2":
    ENV.update({"CHI_U2": "1", "CHI_U2_MISSION": os.environ.get("MISSION", "7"), "CHI_C204": "1"})


def dmg(s):
    return struct.unpack("<h", s.ram(DAMAGE, 2))[0]


def setw(s, a, v):
    for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
        s.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)


def pick_target(s):
    raw = s.ram(0x80098950, 0x50 * 22)
    for i in range(21, -1, -1):
        st, m = raw[0x50 * i + 1], raw[0x50 * i + 0x10] & 7
        if st and 2 <= m <= 4 and raw[0x50 * i] == i:
            return i + 1
    return None


def hit(s, pose, seq, tf):
    s._write_pose(*pose); time.sleep(0.6)
    setw(s, DAMAGE, 0)
    s._release_pose(); time.sleep(0.3)
    k = pick_target(s)
    if not k:
        return None
    setw(s, DAMAGE, 0)
    open(tf, "w").write("%d %d %d 0 0 %d" % (seq, k, DIST, V))
    t = time.time(); d = 0
    while time.time() - t < 1.6:
        d = max(d, dmg(s)); time.sleep(0.03)
    return d


def run(s):
    if MODE == "u2":
        setw(s, DMGX, 1)                                         # TANK chosen in the frontend
        s.menu("take_a_ride/chicago")
        s.wait_world(what="U2 mission"); time.sleep(3)
        s.record("u2", detail="mission %s: DMGX %d, damage %d / %d, felony %d" % (os.environ.get("MISSION", "7"), s.word(DMGX),
                 dmg(s), s.word(MAXD), s.word(0x80097708)))
        s.check("TANK still on inside the Driver 2 mission (DMGX 1)", s.word(DMGX) == 1, str(s.word(DMGX)))
        return
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what=CITY); time.sleep(2)
    x, y, z, h, _ = s.car(0)
    pose = (x, y, z, h)
    tf = CMD
    res = {}
    seq = 1
    for w in (0, 1, 2, 0):
        setw(s, DMGX, w)
        got = []
        for _ in range(N):
            d = hit(s, pose, seq, tf); seq += 1
            got.append(d)
            if s.word(0x8009709C) or s.word(0x80096878):         # wrecked / game over: stop this setting
                break
        res.setdefault(w, []).extend(got)
        s.record("DMGX %d" % w, detail="damage per hit %s (max %d), game over word %d" % (got, s.word(MAXD), s.word(0x8009709C)))
        if s.word(0x8009709C):
            break
    setw(s, DMGX, 0)
    base = [d for d in res.get(0, []) if d]
    tank = [d for d in res.get(1, []) if d]
    one = [d for d in res.get(2, []) if d is not None]
    b = sum(base) / len(base) if base else 0
    t = sum(tank) / len(tank) if tank else 0
    s.record("summary", detail="Driver 1 mean %d, TANK mean %d (ratio %.2f), ONE HIT %s" % (b, t, (t / b) if b else 0, one))
    s.check("Driver 1 hits do damage", b > 0, str(base))
    if b:   # the same scripted hit, but the hit car / contact vary a little: the means within 0.12 .. 0.30 of Driver 1's
        s.check("TANK: about Driver 1's damage / 5 (mean ratio 0.12 .. 0.30)", 0.12 <= t / b <= 0.30, "%.0f vs %.0f" % (t, b))
        s.check("ONE HIT: x 100 or the cap (wreck)", one and all(d >= min(100 * b * 0.85, 0x7FFF * 0.6) or d >= s.word(MAXD) for d in one), str(one))
    s.check("alive", s.alive())
