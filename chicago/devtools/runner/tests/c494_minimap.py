"""C494 / C510 (Infrastructure #172, 18.11.): the corner minimap in Take a Ride CITY at POSE='x,z,dir;...' (Driver 1 units, car
dir 0..4095), held there: a screenshot per pose ('pose<i>') + the minimap words (MZ zoom 0x80093610, CITY 3 compass vector
0x8008B248, frame fill byte 0x8008B0D9) and the GP0 count. SPIN=n: n more shots per pose with the car turned by 512 each
(rotation / edge fill)."""
import os, time

CITY = os.environ.get("CITY", "vegas")
POSES = [tuple(int(v) for v in p.split(",")) for p in os.environ.get("POSE", "6950,781047,0").split(";") if p]
SPIN = int(os.environ.get("SPIN", "0"))
SESSION = dict(day="var_polish_cheats6_day.lev", night="var_polish_cheats6_night.lev", s4=True)


def words(s):
    return "MZ %d N3 (%d, %d) fill %02x frame %s" % (s.word(0x80093610), s.word(0x8008B248), s.word(0x8008B24C),
                                                       s.word(0x8008B0D8) >> 8 & 0xFF,
                                                       [s.word(0x8008B0C8 + 4 * k) for k in range(6)])


RESYNC = os.environ.get("RESYNC", "1") == "1"


def short(s, button, vbl=2):
    from runner import session as _s
    v0 = s.word(0x80095250)
    s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << _s.BTN[button])))
    t0 = time.time()
    while (s.word(0x80095250) - v0) & 0xFFFFFFFF < vbl and time.time() - t0 < 2:
        time.sleep(0.005)
    s.d.cmd("clear_input")


def resync(s):
    s.vpress("start", 0.25, 1.2)
    row, tries, cur = 9, 0, s.word(s.PAUSE_CURSOR)
    while cur != row and tries < 16 and 0 <= cur <= 15:
        tries += 1
        s.vpress("down" if cur < row else "up", 0.25, 0.5)
        t0 = time.time()
        while s.word(s.PAUSE_CURSOR) == cur and time.time() - t0 < 1.0:
            time.sleep(0.05)
        cur = s.word(s.PAUSE_CURSOR)
    s.vpress("cross", 0.25, 1.0)
    t0 = time.time()
    while s.word(0x800967E8) == 0 and time.time() - t0 < 5:      # the map is open
        time.sleep(0.1)
    time.sleep(1.0)
    s.vpress("start", 0.25, 1.5)                          # closes the map (any non-d-pad key); the held start then resumes
    if s.word(0x800967E8):
        s.vpress("start", 0.25, 1.5)
    s.record("resync", detail="map open / closed (cursor %d), map flag %d" % (cur, s.word(0x800967E8)))


def run(s):
    s.menu("take_a_ride/" + CITY); s.wait_world(what=CITY)
    time.sleep(2)
    for i, (x, z, d) in enumerate(POSES):
        for k in range(SPIN + 1):
            s.pose(x, z, ((d + 512 * k) & 4095) * 6.283185307 / 4096, settle=2.5)
            if k == 0 and RESYNC:                         # the minimap ring only shifts one tile per crossing: after a
                resync(s)                                 # teleport open / close the map (the full map ends with the ring init)
            s.screenshot("pose%d_%d" % (i, k))
            s.record("pose%d_%d" % (i, k), detail=words(s))
