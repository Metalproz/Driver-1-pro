"""C256 S2 survey (Infrastructure #71 08.11.): VRAM use in a Driver 2 city (probe env PROBE, default 'd2 cities 44').
Take a Ride CITY (NIGHT=1 night), SAMPLES VRAM dumps (1024 x 512 words, vram_<i>.npy) between DRIVE-second legs, plus the
texture tables at each sample: tpage slot table 0x80086F30 (256 B), CLUT table 0x80087030 (1 KB), slot->page 0x800BE4F8 (16 B),
area CLUT row bases 0x800BE1BC (64 B), CLUT allocator 0x80097550 (8 B), current area 0x800972C0 -> tables_<i>.bin.
Offline: which VRAM rows / columns are used by what (free strips for an extra area page, S2)."""
import os, time
import numpy as np
from runner import session as _session

CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
DRIVE = float(os.environ.get("DRIVE", "20"))
SAMPLES = int(os.environ.get("SAMPLES", "3"))
os.environ.setdefault("PROBE", "d2 cities 44")
ENV = _session.probe_env()
SESSION = dict(day=os.environ.get("DAY", "var_infra59_chi16_day.lev"), night=os.environ.get("NIGHTLEV", "var_infra59_chi16_night.lev"),
               s4=True, dev_mode=True, env=ENV)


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
        tab = (s.ram(0x80086F30, 256) + s.ram(0x80087030, 1024) + s.ram(0x800BE4F8, 16) + s.ram(0x800BE1BC, 64)
               + s.ram(0x80097550, 8) + s.ram(0x800972C0, 4))
        open(str(s.dir / ("tables_%d.bin" % i)), "wb").write(tab)
        s.record("sample", detail="area %d" % s.word(0x800972C0))
        if i < SAMPLES - 1:
            s.drive(DRIVE, h + 0.7 * i)
    s.check("alive", s.alive())
