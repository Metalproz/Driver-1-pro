"""C159 idle / exhaust smoke look (user 'd2 cities 9': puffs from the exhaust while standing / idling at the wrong place):
Take a Ride CITY (default havana), NIGHT; shots while parked (idle0..2), while revving in place (handbrake + throttle:
rev0..2) and after a short drive + stop (stop0..1). Records the player's damage zones and speed per shot."""
import os, struct, time

CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "0") == "1"
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)


def info(s):
    raw = s.ram(0x8009B0A4, 0x180)
    zones = struct.unpack_from("<6i", raw, 0x114)
    return "speed %d zones %s" % (struct.unpack_from("<i", raw, 0x108)[0], list(zones))


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    for k in range(3):
        time.sleep(1.0); s.screenshot("idle%d" % k); s.record("idle%d" % k, detail=info(s))
    s.hold("cross", "r2")
    for k in range(3):
        time.sleep(0.7); s.screenshot("rev%d" % k); s.record("rev%d" % k, detail=info(s))
    s.release()
    s.hold("cross"); time.sleep(1.5); s.release()
    s.hold("square"); time.sleep(1.2); s.release()
    for k in range(2):
        time.sleep(0.8); s.screenshot("stop%d" % k); s.record("stop%d" % k, detail=info(s))
    s.check("alive", s.alive())
