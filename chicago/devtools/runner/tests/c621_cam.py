"""C621 camera checkup (#197 round 5): a Driver 2 demo's recorded in-car view that rides ANOTHER car (track view 2 + camera car
slot != the player: 401 slot 4 f788-896, 403 slot 1 = the ambulance f771-1595). At each HOLDS frame: screenshot, the camera
position vs every car's position (which car the camera sits in), Driver 1's view byte 0x80096897 and hidden-car word 0x8009688C.
DEMO=3 HOLDS=790,1000 (CHI_C621_CAM=0 / 1 for the A/B)."""
import os, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env, CARS, CAR_SIZE  # noqa: E402
from c622_menu import clog, menu_loop  # noqa: E402

HERE = Path(__file__).resolve()
DEMO = int(os.environ.get("DEMO", "3"))
HOLDS = os.environ.get("HOLDS", "790,1000")
ENV = probe_env(os.environ.get("PROBE", "d2 cities 55"))
ENV.update({"CHI_C309": "1", "CHI_C309_DIR": str(HERE.parents[3] / "work" / "c309"), "CHI_C309_FORCE": str(DEMO),
            "CHI_C309_HOLD": HOLDS, "CHI_C309_HOLDF": "60", "CHI_C309_LOG": "1"})
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"), s4=True, env=ENV)


def run(s):
    import struct
    menu_loop(s, 120)
    s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)
    s.wait_for(lambda: s.word(0x80096844) == 1, 30, "demo started")
    want = [int(x) for x in HOLDS.split(",")]
    got = set(); t0 = time.time()
    while time.time() - t0 < 400 and len(got) < len(want) and s.word(0x80096844) == 1:
        for l in clog(s, "driver.chicago: C309 HOLD f"):
            if "done" in l: continue
            n = int(l.split("HOLD f")[1].split()[0])
            if n in want and n not in got:
                got.add(n); time.sleep(0.4)
                cam = struct.unpack("<3i", s.ram(0x8008A8F0, 12))
                raw = s.ram(CARS, CAR_SIZE * 24)
                near = []
                for k in range(24):
                    x, y, z = struct.unpack_from("<3i", raw, CAR_SIZE * k + 0x18)
                    d = ((x - cam[0]) ** 2 + (z - cam[2]) ** 2) ** 0.5
                    if d < 1500: near.append("car %d d %.0f model %d" % (k, d, raw[CAR_SIZE * k + 2]))
                s.record("hold f%d" % n, detail="cam %s view %d hidden-car word %d | %s" % (cam, s.ram(0x80096897, 1)[0], s.word(0x8009688C), "; ".join(near)))
                s.screenshot("cam_f%04d" % n)
        time.sleep(0.1)
    s.check("C621 cam holds reached", got == set(want), str(sorted(got)))
