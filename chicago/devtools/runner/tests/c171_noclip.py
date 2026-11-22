"""C171 NOCLIP cheat (Infrastructure #7 01.11.; exe c171 at 0x8004ADEC, word NOCL 0x800937D8): Take a Ride CITY (default
chicago), savestate at the start, then twice from that state: drive DRIVE s toward the side buildings (start heading +
TURN degrees) with NOCL 0 and with NOCL 1. Checks: with NOCL the car gets further (walls do not stop it), its y stays near
the start height (no fall through the ground), no restart / drown (damage, position jump)."""
import math, os, socket, time

CITY = os.environ.get("CITY", "chicago")
DRIVE = float(os.environ.get("DRIVE", "6"))
TURN = float(os.environ.get("TURN", "90"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
NOCL = 0x800937D8


def raw(port, line):
    c = socket.create_connection(("127.0.0.1", port), timeout=40)
    c.sendall(line.encode() + b"\n"); buf = b""
    while not buf.endswith(b"\n"):
        d = c.recv(1 << 20)
        if not d: break
        buf += d
    return buf.decode()


def leg(s, h, nocl):
    s.poke32(NOCL, nocl)
    x0, y0, z0, _, _ = s.car(0)
    ys = []
    s.drive(DRIVE, h, on_tick=lambda _s: ys.append(s.car(0)[1]) and False)
    x1, y1, z1, _, dmg = s.car(0)
    dist = math.hypot(x1 - x0, z1 - z0)
    s.record("leg nocl=%d" % nocl, detail="dist %d y %d..%d (start %d) damage %d" % (dist, min(ys or [y1]), max(ys or [y1]), y0, dmg))
    return dist, ys, y0


def run(s):
    d2 = CITY in ("chicago", "havana", "vegas", "rio")
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(1.5)
    h = s.car(0)[3] + math.radians(TURN)
    raw(s.port, '{"id":1,"cmd":"savestate","op":"save","slot":6}'); time.sleep(0.5)
    d0, ys0, _ = leg(s, h, 0)
    s.screenshot("off")
    raw(s.port, '{"id":2,"cmd":"savestate","op":"load","slot":6}'); time.sleep(1.5)
    d1, ys1, y0 = leg(s, h, 1)
    s.screenshot("on")
    s.poke32(NOCL, 0)
    s.check("NOCLIP gets further than the wall stop", d1 > d0 * 1.5 and d1 > 3000, "%d vs %d" % (d1, d0))
    s.check("stays on the ground", all(abs(y - y0) < 1500 for y in ys1), "y %d..%d start %d" % (min(ys1), max(ys1), y0))
    s.check("alive", s.alive())
