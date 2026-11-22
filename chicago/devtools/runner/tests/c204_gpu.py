"""C204 (s) Tanner with the GPU renderer (Infrastructure #41): Take a Ride CITY (default chicago), get out, stand, turn, run;
present_shot (the composed window frame) at each pose + the drawer's 'pgxp N' count (vertex words tagged with the GTE's
precise shadow, CHI_C204_PGXP=1). Run windowed with the renderer the user plays (e.g. DT_WINDOWED=1 DT_RENDERER=vulkan
RUNNER_SETTINGS="supersampling=4" CHI_FEATURES_ON=psx.enhancement.pgxp:pgxp). PGXP=0: the drawer's tagging off (before)."""
import glob, importlib.util, os, time
from pathlib import Path

os.environ.setdefault("CHI_C204_LOG", "1")
os.environ["CHI_C204"] = "1"
os.environ["CHI_C204_PGXP"] = "0" if os.environ.get("PGXP") == "0" else "1"
CITY = os.environ.get("CITY", "chicago")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True)
FC = 0x800970D8
_spec = importlib.util.spec_from_file_location("vk", str(Path(__file__).with_name("c198_vk_smoke.py")))
_vk = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(_vk)


def frames(s, n):
    f0 = s.word(FC); t = time.time()
    while s.word(FC) < f0 + n and time.time() - t < 10:
        time.sleep(0.005)


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what=CITY); time.sleep(2.0)
    s.hold("up", "triangle"); frames(s, 3); s.release()
    frames(s, 45); _vk.present_shot(s, "1_standing")
    s.hold("right"); frames(s, 10); s.release(); frames(s, 4); _vk.present_shot(s, "2_turned")
    s.hold("cross"); frames(s, 20); _vk.present_shot(s, "3_running"); s.release()
    frames(s, 30); _vk.present_shot(s, "4_stopped")
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    txt = open(logs[-1], errors="replace").read() if logs else ""
    tags = [int(l.rsplit("pgxp ", 1)[1]) for l in txt.splitlines() if "Tanner drawn" in l and "pgxp " in l]
    s.record("pgxp tags per logged frame", detail=str(tags[-8:]))
    if os.environ.get("PGXP") != "0":
        s.check("Tanner's vertex words carry the precise shadow (pgxp > 0)", any(t > 0 for t in tags), str(tags[-8:]))
    s.check("alive", s.alive())
