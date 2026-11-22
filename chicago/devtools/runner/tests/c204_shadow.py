"""C204 (t) Driver 2's TannerShadow (Infrastructure #48): Take a Ride CITY (NIGHT=1: night), get out, stand, then turn
Tanner in 4 steps; per pose a native screenshot (software VRAM) and, with a GPU renderer (DT_RENDERER=vulkan /
vulkan-beetle, DT_WINDOWED=1), the presented frame; the shadow's band area in VRAM (x 256..319, y 240..253) is read once;
checks the drawer's 'shadow N (bands b ...)' log (N > 0 = the shadow primitives were emitted). SHADOW=0: same inputs with
CHI_C204_SHADOW=0 (reference shots without the shadow)."""
import glob, importlib.util, os, time
from pathlib import Path

os.environ["CHI_C204"] = "1"
os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204_SHADOW"] = "0" if os.environ.get("SHADOW") == "0" else "1"
CITY = os.environ.get("CITY", "chicago")
NIGHT = os.environ.get("NIGHT") == "1"
GPU = bool(os.environ.get("DT_RENDERER", "").startswith("vulkan"))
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


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else ""))
    s.wait_world(what=CITY); time.sleep(2.0)
    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 60); shot(s, "1_standing")
    h = s.d.cmd("vram_peek", x=256, y=240, w=64, h=14)["hex"]
    nz = sum(1 for i in range(0, len(h), 4) if h[i:i + 4] != "0000")
    s.record("band area 64 x 14 non-zero words", detail=str(nz))
    for k in range(3):
        s.hold("right"); frames(s, 12); s.release(); frames(s, 8); shot(s, "%d_turn%d" % (k + 2, k + 1))
    s.hold("cross"); frames(s, 20); s.release(); frames(s, 10); shot(s, "5_ran")
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(logs[-1], errors="replace").read() if logs else ""
    lines = [l for l in txt.splitlines() if "Tanner drawn" in l and " shadow " in l]
    vals = [int(l.split(" shadow ")[1].split()[0]) for l in lines]
    s.record("shadow primitives per logged frame", detail=str(vals[-8:]))
    s.record("carshad", detail=next((l.split("C204 ", 1)[1] for l in txt.splitlines() if "CARSHAD" in l), "-"))
    if os.environ.get("SHADOW") == "0":
        s.check("no shadow drawn (switch off)", all(v == -2 for v in vals), str(vals[-4:]))
    else:
        s.check("shadow drawn (primitives > 0)", any(v > 0 for v in vals), str(vals[-8:]))
        s.check("band area holds the silhouette", nz > 0, str(nz))
        s.check("band area free at the level start", "C204 shadow: VRAM" not in txt)
    s.check("alive", s.alive())
