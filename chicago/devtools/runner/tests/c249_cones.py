"""C249 (Infrastructure #65 08.11.): cones / small objects knocked over like Driver 2 (smashable objects, flags2 0x800).
User probe 44 snapshot Chicago 133237: a row of CONE1_TASTIC at Driver 2 z -227869 (D1 -387886), x -19972 .. -16172 (D2).
The level STARTS beside the row (CHI_START), the car is posed west of it heading east and drives through it at full
throttle. Every 0.1 s: car x, speed; screenshots while passing (shots show the cones flying = Driver 1's / Driver 2's
damaged-object animation, debris, sound). Env: CITY (default chicago), SPOT=x,z,heading (D1 pose) to test other objects,
START=x,z (D2 level start), SECS (default 3). Reports the D1 smash-table model indices (0x8008AE90 + 20 k + 16) and how
many objects the car hit (SmashablesHit-like counter: the smashed-object ring's active flags)."""
import os, time
from runner import session as _session
ENV = _session.probe_env()
CITY = os.environ.get("CITY", "chicago")
ST = [float(v) for v in os.environ.get("START", "-23500,-227869").split(",")]
SESSION = dict(day="var_infra62_chi17_day.lev", night="var_infra62_chi17_night.lev", s4=True, dev_mode=True, env=ENV,
               start=(int(ST[0]), int(ST[1])))
SPOT = [float(v) for v in os.environ.get("SPOT", "127300,-387886,1.5708").split(",")]
SECS = float(os.environ.get("SECS", "3"))


def sgn(v): return v - (1 << 32) if v >> 31 else v


def run(s):
    s.menu("take_a_ride/%s/car=0" % CITY)
    s.wait_world(what="start %s" % CITY); time.sleep(1)
    s.check_city(CITY, "level")
    tab = []
    for k in range(32):
        nm = s.word(0x8008AE90 + 20 * k)
        if nm == 0: break
        tab.append(s.word(0x8008AE90 + 20 * k + 16))
    s.record("smash table", detail="model indices %s" % tab)
    for pk in filter(None, os.environ.get("POKES", "").split(",")):   # test aid: code words (a written code page runs interpreted)
        a, v = (int(t, 16) for t in pk.split(":"))
        s.record("poke", detail="%08X: %08X -> %08X" % (a, s.word(a), v))
        s.poke32(a, v)
    s.pose(int(SPOT[0]), int(SPOT[1]), SPOT[2])
    time.sleep(0.5)
    s.screenshot("before")
    m = 0xFFFF & ~(1 << 14)
    t0 = time.time(); n = 0
    while time.time() - t0 < SECS:
        s.d.cmd("set_input", buttons="0x%04X" % m)
        x, y, z, h, dmg = s.car(0)
        ring = []
        for k in range(8):                      # Driver 1's smashed-object ring 0x800B7F3C (stride 0x18): cell object, y, spin
            ob = s.word(0x800B7F3C + 0x18 * k)
            if ob:
                ya = (ob & 0x1FFFFFFF) | (0x80000000 if (ob & 0x1FFFFFFF) < 0x200000 else 0)
                ring.append((k, hex(ob), sgn(s.word(ya + 4)), s.word(0x800B7F40 + 0x18 * k) & 0xFF))
        s.record("t", detail="%.2f pos (%d, %d, %d) dmg %d hits %d ring %s" % (time.time() - t0, x, y, z, dmg, s.word(0x8009745C), ring))
        if ring and n < 12:
            s.screenshot("fly%d" % n); n += 1
        time.sleep(0.08)
    s.release()
    time.sleep(1.0)
    s.screenshot("after")
