"""C677 / C680 (Infrastructure #236): Tanner close-up turnaround + night pedestrians in / out of the car.
Take a Ride CITY (NIGHT=1: night), shots in the car (peds), get out, camera pulled in (test aid: the follow camera's
distance / height words 0x80096A64 / 0x80096A60 / 0x8008A1E0 written by the test, CAMD / CAMH), then back view, look left /
right / back (L2 / R2 / L2+R2), a walk burst and a run burst; back into the car (TRIANGLE) and a last in-car shot.
Each shot: native screenshot + (DT_RENDERER=vulkan*) the presented frame. Records the model colour word 0x800971A0 at the
ped-draw time is not readable from here, so the C204 log line ('Tanner drawn ... ') and C680's log (CHI_C680_LOG=1) are used."""
import glob, importlib.util, os, time
from pathlib import Path

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
GPU = bool(os.environ.get("DT_RENDERER", "").startswith("vulkan"))
CAMD = int(os.environ.get("CAMD", "520"))
CAMH = int(os.environ.get("CAMH", "-230"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
_spec = importlib.util.spec_from_file_location("vk", str(Path(__file__).with_name("c198_vk_smoke.py")))
_vk = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(_vk)


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.005)


def shot(s, name):
    s.screenshot(name)
    if GPU:
        _vk.present_shot(s, name)


def cam(s):
    s.poke32(0x80096A64, CAMD & 0xFFFFFFFF); s.poke32(0x80096A60, CAMD & 0xFFFFFFFF)
    s.poke32(0x8008A1E0, CAMH & 0xFFFFFFFF)


PEDS, CAR0, CAMPOS = 0x800BFA7C, 0x8009B0A4, 0x8008A8F0
PEDPOS = ((900, 150), (900, -150), (-450, 260), (250, -260))   # (ahead of car 0 / Tanner, to the side)


def ped_here(s, ahead=700, side=0):
    """C680 proof aid: the nearest live Driver 1 ped slot (flags +0x3C & 0x10) is moved ahead of car 0 / Tanner (away from
    the camera) so the in-car and on-foot shots show a pedestrian at the same place."""
    import math, struct
    cx, cy, cz = struct.unpack_from("<3i", s.ram(CAR0, 0x30), 0x18)
    kx, ky, kz = struct.unpack_from("<3i", s.ram(CAMPOS, 12), 0)
    dx, dz = cx - kx, cz - kz
    d = math.hypot(dx, dz) or 1.0
    best = None
    for i in range(20):
        raw = s.ram(PEDS + 0x58 * i, 0x58)
        if struct.unpack_from("<I", raw, 0x3C)[0] & 0x10:
            px, py, pz = struct.unpack_from("<3i", raw, 0)
            dd = math.hypot(px - cx, pz - cz)
            if best is None or dd < best[0]:
                best = (dd, i, py)
    if best is None:
        s.record("ped_here", ok=False, detail="no live ped slot"); return
    i = best[1]
    nx, nz = int(cx + dx / d * ahead - dz / d * side), int(cz + dz / d * ahead + dx / d * side)
    s.poke32(PEDS + 0x58 * i, nx & 0xFFFFFFFF); s.poke32(PEDS + 0x58 * i + 8, nz & 0xFFFFFFFF)
    s.record("ped_here", detail="slot %d moved %d -> (%d, %d), ped y %d car y %d" % (i, int(best[0]), nx, nz, best[2], cy))


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY); time.sleep(2.0)
    shot(s, "0_incar")
    if os.environ.get("PED", "1") == "1":
        for k, (ah, sd) in enumerate(PEDPOS):
            ped_here(s, ah, sd); frames(s, 2); shot(s, "0_incar_ped%d" % k); frames(s, 20)
    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 70); shot(s, "1_out_far")
    if os.environ.get("PED", "1") == "1":
        for k, (ah, sd) in enumerate(PEDPOS):
            ped_here(s, ah, sd); frames(s, 2); shot(s, "1_out_ped%d" % k); frames(s, 20)
    if os.environ.get("CLOSE", "1") == "1":
        cam(s); frames(s, 40)
    shot(s, "2_back")
    for name, btns in (("3_look_l2", ("l2",)), ("4_look_r2", ("r2",)), ("5_look_back", ("l2", "r2"))):
        s.hold(*btns); frames(s, 25); shot(s, name); s.release(); frames(s, 10)
    s.hold("square"); frames(s, 8)
    for k in range(3):
        shot(s, "6_walkback_%d" % k); frames(s, 5)
    s.release(); frames(s, 10)
    s.hold("right"); frames(s, 10); s.release(); frames(s, 3); shot(s, "7_turned")
    s.hold("cross"); frames(s, 12)
    for k in range(3):
        shot(s, "8_run_%d" % k); frames(s, 4)
    s.release(); frames(s, 30)
    s.hold("triangle"); frames(s, 3); s.release(); frames(s, 150); shot(s, "9_backin")
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(logs[-1], errors="replace").read() if logs else ""
    for key in ("Tanner drawn", "C680"):
        ls = [l.split("driver.personal: ", 1)[-1][:200] for l in txt.splitlines() if key in l]
        s.record(key, detail=" || ".join(ls[-4:]))
    s.check("alive", s.alive())
