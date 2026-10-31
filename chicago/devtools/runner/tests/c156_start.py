"""C156 Take a Ride start = Driver 2's Take a Drive start (point + heading) in every D2 city, day and night.
CITY (chicago / havana / vegas / rio), NIGHT=1 for night. Reads the package's sidecar (start words 10-11 day, 55-56 night,
54 heading), then in game the parsed script heading 0x800C7030 and the player car (+0xC8 / +0xD0 position, +0xF8 heading)
right after the level starts and again after 3 s standing. Checks: position within 600 units of the sidecar start for the
running time of day, heading == the sidecar heading (Driver 1's own start code, no turn needed; C156 rewrites the script's
'0x34 5' operand), unchanged after 3 s."""
import os, struct, time

SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT") == "1"
CAR = 0x8009B0A4
DIRS = {"chicago": None, "havana": "havana", "vegas": "vegas", "rio": "rio"}


def run(s):
    a = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets"
    f = a / "chicago_slot.bin" if DIRS[CITY] is None else a / DIRS[CITY] / "slot.bin"
    w = struct.unpack("<%di" % (f.stat().st_size // 4), f.read_bytes())
    want = (w[55], w[56]) if NIGHT and len(w) >= 57 else (w[10], w[11])
    rot = w[54] if len(w) >= 55 else None
    s.record("sidecar", detail="%s: %d words, day (%d, %d), night %s, heading %s" % (
        f.name, len(w), w[10], w[11], (w[55], w[56]) if len(w) >= 57 else "-", rot))
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    rd = lambda: (struct.unpack_from("<i", s.ram(CAR + 0xC8, 4))[0], struct.unpack_from("<i", s.ram(CAR + 0xD0, 4))[0],
                  struct.unpack_from("<i", s.ram(CAR + 0xF8, 4))[0] & 4095)
    x, z, h = rd()
    parsed = s.word(0x800C7030)
    s.record("start", detail="car (%d, %d) heading %d, parsed script heading %d, frame %d" % (x, z, h, parsed, s.word(0x800970D8)))
    s.screenshot("start")
    time.sleep(3.0)
    x2, z2, h2 = rd()
    s.record("after_3s", detail="car (%d, %d) heading %d" % (x2, z2, h2))
    s.check("start position = D2's (%s)" % ("night" if NIGHT else "day"), abs(x - want[0]) < 600 and abs(z - want[1]) < 600,
            "car (%d, %d) want (%d, %d)" % (x, z, want[0], want[1]))
    if rot is not None:
        # C159: since the player has its D2 car-car box, passing traffic can hit the parked car at the Havana start; a car
        # pushed > 200 in the 3 s is a collision, not a start heading fault (the heading at the start sample still counts)
        pushed = abs(x2 - x) + abs(z2 - z) > 200
        s.check("start heading = D2's %d" % rot, h == rot & 4095 and (h2 == rot & 4095 or pushed),
                "heading %d -> %d%s" % (h, h2, " (pushed by traffic)" if pushed else ""))
        s.check("script heading rewritten", parsed == rot & 4095, "0x800C7030 = %d" % parsed)
