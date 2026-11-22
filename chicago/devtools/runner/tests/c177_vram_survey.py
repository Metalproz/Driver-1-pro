"""C177 survey (Infrastructure #7 01.11.): Take a Ride CITY (D1 city; LA = night, LADAY=1 = LA by day), drive DRIVE s in
legs with VRAM samples (1024 x 512 16-bit words via vram_peek, SAMPLES of them) + Driver 1's texture page slot table
(0x80086F30, 256 B) + the CLUT table (0x80087030, 1 KB) + SPU bank bases / ends. Writes vram_<i>.npy, tables.bin, spu.json
into the run dir for offline analysis (free 4-bit page areas for a car pack: 1.5 pages)."""
import json, os, struct, time
import numpy as np

CITY = os.environ.get("CITY", "miami")
DRIVE = float(os.environ.get("DRIVE", "40"))
SAMPLES = int(os.environ.get("SAMPLES", "5"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def vram(s):
    out = np.zeros((512, 1024), dtype=np.uint16)
    for y in range(0, 512, 128):
        for x in range(0, 1024, 128):
            h = s.d.cmd("vram_peek", x=x, y=y, w=128, h=128)["hex"]
            out[y:y + 128, x:x + 128] = np.frombuffer(bytes.fromhex(h), dtype="<u2").reshape(128, 128)
    return out


def run(s):
    s.menu("take_a_ride/%s" % CITY + ("/wx=0" if os.environ.get("LADAY") == "1" else ""))
    s.wait_world(what=CITY); time.sleep(3)
    h = s.car(0)[3]
    for i in range(SAMPLES):
        np.save(str(s.dir / ("vram_%d.npy" % i)), vram(s))
        if i < SAMPLES - 1:
            s.drive(DRIVE / max(1, SAMPLES - 1), h + 0.6 * i)
    open(str(s.dir / "tables.bin"), "wb").write(s.ram(0x80086F30, 256) + s.ram(0x80087030, 1024))
    tab = s.ram(0x800BCA74, 0x200 * 5)
    banks = {b: [struct.unpack_from("<4I", tab, 0x200 * b + 16 * k) for k in range(32)] for b in range(5)}
    base = struct.unpack_from("<8I", s.ram(0x800BD484, 32))
    ends = {b: max([a + z for a, z, _l, _r in banks[b] if a and z and a < 0x80000] or [0]) for b in range(5)}
    json.dump({"base": base, "ends": ends}, open(str(s.dir / "spu.json"), "w"))
    s.record("spu", detail="bank bases %s ends %s" % ([hex(b) for b in base[:5]], {b: hex(e) for b, e in ends.items()}))
    s.check("alive", s.alive())
