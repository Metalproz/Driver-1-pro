"""C129 phase 2 attach debug: Take a Ride in CITY (default vegas) with CHI_C129=1 in the environment; every 2 s for SECS s
records the 22 AI records (0x80098950, 0x50 each: byte 0 car index, +1 state, +0x10 model) with their car's position and
the plugin's C129 log lines (game.log). No checks: the record values decide the attach filter."""
import os, struct, time

SESSION = dict(day="var_polish_chi9_day.lev", night="var_polish_chi9_night.lev", s4=True)
CITY = os.environ.get("CITY", "vegas")
NIGHT = os.environ.get("NIGHT") == "1"
SECS = float(os.environ.get("SECS", "20"))
REC, CARS = 0x80098950, 0x8009B0A4


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    t0 = time.time()
    while time.time() - t0 < SECS:
        raw = s.ram(REC, 0x50 * 22)
        rows = []
        for i in range(22):
            r = raw[0x50 * i: 0x50 * i + 0x50]
            car = s.ram(CARS + (r[0] + 1) * 0x18C + 0x18, 12)
            x, _y, z = struct.unpack("<3i", car)
            rows.append("%d:%d/%d/m%d(%d,%d)" % (i, r[0], r[1], r[0x10], x // 100, z // 100))
        s.record("recs", detail="fc %d " % s.word(0x800970D8) + " ".join(rows))
        time.sleep(2.0)
    log = s.copy_dir / "dev" / "logs"
    s.screenshot("end")
