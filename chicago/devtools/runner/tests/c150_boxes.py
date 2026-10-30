"""C150 per-model car-car boxes: Take a Ride in CITY (default havana; miami = Driver 1 check), NIGHT=1 for night. After WAIT s:
the CBXT table (0x80093770: 6 x {half x, half z, centre z, 0} int16) against the package's car_cbx(_night).bin rows, the
model byte (car + 2) of every active car, then DRIVE s straight on (crashes into traffic / walls) and alive. Checks: D2
city -> entries 1-4 = the rows' (half x, half z, cz) and entry 0 cz = the chosen player's row; Driver 1 city -> all zero."""
import os, struct, time

SESSION = dict(day="var_polish_chi8_day.lev", night="var_polish_chi8_night.lev", s4=True)
CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT") == "1"
WAIT = float(os.environ.get("WAIT", "8"))
DRIVE = float(os.environ.get("DRIVE", "15"))
DIRS = {"chicago": "", "havana": "havana", "vegas": "vegas", "rio": "rio"}
CARS, CAR_SIZE = 0x8009B0A4, 0x18C


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(WAIT)
    t = struct.unpack("<24h", s.ram(0x80093770, 48))
    s.record("cbxt", detail=" ".join("%d:(%d,%d,%d)" % (k, t[4 * k], t[4 * k + 1], t[4 * k + 2]) for k in range(6)))
    models = []
    for i in range(20):
        raw = s.ram(CARS + i * CAR_SIZE, 0x24)
        x, z = struct.unpack_from("<i", raw, 0x18)[0], struct.unpack_from("<i", raw, 0x20)[0]
        if (x, z) != (0, 0):
            models.append((i, raw[2]))
    s.record("models", detail=str(models))
    if CITY in DIRS:
        a = s.copy_dir / "mods" / "packages" / "driver.chicago" / "0.1.0" / "assets" / DIRS[CITY]
        f = a / "car_cbx_night.bin" if NIGHT and (a / "car_cbx_night.bin").exists() else a / "car_cbx.bin"
        d = f.read_bytes()
        n = struct.unpack_from("<i", d, 8)[0]
        rows = [struct.unpack_from("<7h", d, 12 + 14 * k) for k in range(n)]
        want = [0] * 24
        choice = s.word(0x8009683C) & 3
        for r in rows:
            if r[0] == 1 and r[1] == choice:
                want[2] = r[6]
            if r[0] == 0 and 1 <= r[1] <= 4:
                want[4 * r[1]: 4 * r[1] + 3] = [r[3], r[4], r[6]]
        s.check("CBXT = %s rows" % f.name, list(t) == want, "got %s want %s" % (list(t), want))
    else:
        s.check("Driver 1 city: CBXT all zero", not any(t), str(t))
    p0 = s.pos()
    s.drive(DRIVE)
    p1 = s.pos()
    s.check("drives and alive", s.alive() and abs(p1[0] - p0[0]) + abs(p1[2] - p0[2]) > 1000, "moved %d" % (abs(p1[0] - p0[0]) + abs(p1[2] - p0[2])))
    s.screenshot("after_drive")
