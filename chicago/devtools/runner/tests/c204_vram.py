"""C204 1c VRAM survey (Infrastructure #28): Take a Ride CITY (NIGHT=1: night), drive DRIVE s in legs with VRAM samples
(1024 x 512 16-bit words, SAMPLES of them) -> vram_<i>.npy in the run dir; offline: a 32 x 64 halfword block + 2 CLUT rows
that stay unused (uniform) in every city / time of day = Driver 2 Tanner's texture spot (analysis script: NOTES C204 1c)."""
import os, time
import numpy as np

CITY = os.environ.get("CITY", "miami")
NIGHT = os.environ.get("NIGHT") == "1"
DRIVE = float(os.environ.get("DRIVE", "30"))
SAMPLES = int(os.environ.get("SAMPLES", "4"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)


def vram(s):
    out = np.zeros((512, 1024), dtype=np.uint16)
    for y in range(0, 512, 128):
        for x in range(0, 1024, 128):
            h = s.d.cmd("vram_peek", x=x, y=y, w=128, h=128)["hex"]
            out[y:y + 128, x:x + 128] = np.frombuffer(bytes.fromhex(h), dtype="<u2").reshape(128, 128)
    return out


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY); time.sleep(3)
    h = s.car(0)[3]
    for i in range(SAMPLES):
        np.save(str(s.dir / ("vram_%d.npy" % i)), vram(s))
        if i < SAMPLES - 1:
            s.drive(DRIVE / max(1, SAMPLES - 1), h + 0.6 * i)
    s.screenshot("end")
    s.check("alive", s.alive())
