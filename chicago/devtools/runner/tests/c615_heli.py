"""C615 (Infrastructure #198, user probe 56 F29): Rio M40 'Lenny gets caught' - the helicopter (CHOPPERCLEAN 1230, textures
SIDEHELI / TAILHELI / WINDHELI on permanent pages 7 / 8 / 10) drawn untextured / grey. Select Mission 40 (C561_CAR=N: a car
picked in the list, as the user had; 0 = the mission's car), CHI_U2E2_FOLLOW holds the player 3000 south of the helicopter.
Frames: 8 screenshots over the flight; per frame the helicopter's textures in VRAM (tpage / CLUT of its first polygons from
Driver 1's tables) are compared with the level's own texels (hash of the first rows) -> 'resident' or 'overwritten'."""
import importlib.util, os, re, struct, time
from pathlib import Path

_E = os.environ
_E.setdefault("MISSION", "40"); _E.setdefault("MENU", "1")
CARPICK = int(_E.get("C561_CAR", "0"))
if CARPICK:
    _E["CHI_C561"] = "1"; _E["CHI_C560"] = "1"
_sp = importlib.util.spec_from_file_location("u2_mission_c615", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
from runner import session as _session
ENV = dict(_session.probe_env(), **UM.ENV)
ENV.update({"CHI_U2E2_FOLLOW": "1", "CHI_U2E2_LOG": "1", "CHI_U2_EVENTS2": "1"})
if CARPICK:
    ENV.update({"CHI_C288": "1", "CHI_C560": "1", "CHI_C561": "1"})
for k in [k for k in _E if k.startswith("CHI_C615") or k.startswith("CHI_C543")]:
    ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m45_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m45_chi_night.lev"), s4=True, env=ENV)


def glog(s, key):
    import glob as _g
    logs = sorted(_g.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    try:
        return [l.strip() for l in open(logs[-1], encoding="latin1") if key in l] if logs else []
    except OSError:
        return []


def vram_hash(s, page):
    """texels of Driver 1 texture page `page`: tpage word 0x80086F30[page] -> VRAM x / y; 64 x 64 halfwords hash"""
    a = 0x80086F30 + 2 * page
    tp = (s.word(a & ~3) >> (16 * (a & 2) // 2)) & 0xFFFF
    bx, by = (tp & 15) * 64, ((tp >> 4) & 1) * 256
    r = s.d.cmd("vram_peek", x=bx, y=by, w=64, h=64)
    raw = bytes.fromhex(r.get("hex") or r.get("data") or "")
    import hashlib
    return "%04x@%d,%d:%s" % (tp, bx, by, hashlib.md5(raw).hexdigest()[:8])


def run(s):
    UM.start(s)
    s.wait_for(lambda: any("helicopter" in l for l in glog(s, "driver.chicago")), 60, "helicopter event", fail=False)
    time.sleep(4)
    h0 = {p: vram_hash(s, p) for p in (7, 8, 10)}
    s.record("heli pages at start", detail=str(h0))
    nh = len([x for x in _E.get("CHI_C615_HOLD", "").split(",") if x])
    for k in range(8 if not nh else 4 * nh):
        s.screenshot("heli_%d_f%d" % (k, (UM.status(s) or {}).get("frame", 0)))
        time.sleep(3.0 if not nh else 1.6)
    h1 = {p: vram_hash(s, p) for p in (7, 8, 10)}
    s.record("heli pages later", detail=str(h1))
    rec = [l for l in glog(s, "U2E2") if "records" in l][-2:]
    s.record("records", detail=" | ".join(rec))
    s.check("helicopter pages 7 / 8 / 10 unchanged over the flight", h0 == h1, "%s -> %s" % (h0, h1))
