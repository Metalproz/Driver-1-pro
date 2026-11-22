"""C237 (Infrastructure #60 07.11.): can the police follow the player into a section without Driver 1 roads? Take a Ride CITY
(default vegas: its start lies ~8 road-map cells from any Driver 1 road; Driver 2's straight st139 runs there), optional
POSE=x,z,heading(rad) (D1; e.g. Chicago st357's deep end 263155,-539236 / Havana st14 -291427,-222273 / Rio st140
69710,-449592, research c237), felony held high (0x80097708 = 0x1000) while the player waits WAIT s (default 40). Every 0.5 s:
each AI record 0x80098950 + 0x50 n with a cop slot (+5) and its state (+1, 4 = pursuit), the cop car's distance to the
player. Driver 2's cops (pathfind.c distance map over the drivable ground) reach the player anywhere drivable: PASS = a
pursuing cop gets within NEAR (default 3000) of the player. Driver 1's cops route over Driver 1's road map only and stop
when the player stands in a non-road cell (pursuit handler 0x80065424 case (c), research c237): expected FAIL until C237's
port lands.
Status #60 (Vegas, build-wip b1774927): phase 1 starts a pursuit (record 13 state 4), but the teleport to the spot loses
it (state 2 again, cops 17-20k away, no pursuit for 40 s): a drive-in path from the chase into the off-road section is
still needed (TODO for the C237 port)."""
import math, os, time
from runner import session as _session
ENV = _session.probe_env()
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=ENV)
CITY = os.environ.get("CITY", "vegas")
WAIT = float(os.environ.get("WAIT", "40"))
NEAR = int(os.environ.get("NEAR", "3000"))


def cops(s):
    raw = s.ram(0x80098950, 0x50 * 24)
    return [(i, raw[i * 0x50 + 5], raw[i * 0x50 + 1]) for i in range(24) if raw[i * 0x50 + 5]]


def run(s):
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(1)
    s.check_city(CITY, "level")
    if os.environ.get("POSE"):                            # the off-road spot (teleport before any chase starts)
        p = [float(v) for v in os.environ["POSE"].split(",")]
        s.pose(int(p[0]), int(p[1]), p[2] if len(p) > 2 else 0.0)
    # the chase: Nightmare (NGHT 0x800933C8 = 1, cheat 'nm') turns traffic into pursuers that run Driver 1's pursuit
    # handler (state 4) at once, so no teleport is needed after the chase started; NM=0: Driver 1's own cops (felony)
    if os.environ.get("NM", "1") == "1":
        s.poke32(0x800933C8, 1)
    px, py, pz, _, _ = s.car(0)
    s.record("player", detail="pos (%d, %d, %d)" % (px, py, pz))
    s.screenshot("start")
    t0 = time.time(); best = None; pursuit = 0; rows = []; reached = set()
    while time.time() - t0 < WAIT:
        s.poke32(0x80097708, 0x1000)
        if os.environ.get("NM", "1") == "1": s.poke32(0x800933C8, 1)
        px, py, pz, _, _ = s.car(0)
        line = []
        for i, slot, st in cops(s):
            cx, cy, cz, _, _ = s.car(i + 1)
            d = int(math.hypot(cx - px, cz - pz))
            line.append("r%d s%d st%d d%d" % (i, slot, st, d))
            if st == 4:
                pursuit += 1
                if d < NEAR: reached.add(i)
                best = d if best is None else min(best, d)
        rows.append(line)
        s.record("t", detail="%.1f %s" % (time.time() - t0, " | ".join(line) or "no cops"))
        if len(rows) % 20 == 10: s.screenshot("t%d" % len(rows))
        time.sleep(0.5)
    s.screenshot("end")
    s.check("cops pursue", pursuit > 0, "%d pursuit samples" % pursuit)
    s.check("pursuers reach the player (Driver 2 cop pathing: >= MIN distinct)", len(reached) >= int(os.environ.get("MIN", "2")),
            "%d distinct pursuers within NEAR %d, closest %s" % (len(reached), NEAR, best))
