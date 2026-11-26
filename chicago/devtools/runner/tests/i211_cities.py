"""#211 (copy of c198_vk_smoke with the probe-58 env + I211_ENV="K=V,.." and var_m57 levels): C198 S1 renderer smoke: Take a Ride in each of CITIES (default all 8 + newtown; NIGHT=1 = night), per city: native
screenshot (guest VRAM) + present_shot (the composed window frame: works on GL and, since C198, Vulkan), a short drive,
the backend's per-frame stats (vk_perf / frame_perf), alive. Renderer: DT_RENDERER=vulkan|opengl (CLI) or the Mods option
(CHI_FEATURES_ON=psx.enhancement.gpu-renderer:gpu-renderer:scale=2|pgxp=false), scale via RUNNER_SETTINGS supersampling=N.
Needs DT_WINDOWED=1 for present_shot. COMPARE=<run dir> = per-city mean |diff| of the native shots against that run's."""
import json, os, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from city_switch import quit_to_menu, menu_again  # noqa: E402
from runner.session import image_diff  # noqa: E402

from runner import session as _session
_ENV = _session.probe_env("d2 cities 58")
for _kv in os.environ.get("I211_ENV", "").split(","):
    if "=" in _kv:
        _k, _v = _kv.split("=", 1); _ENV[_k] = _v
SESSION = dict(day="var_m57_chi_day.lev", night="var_m57_chi_night.lev", s4=True, env=_ENV, dev_mode=True,
               copy="infra211a", port=4465, build="build-test")
ALL = ["miami", "frisco", "la", "ny", "newtown", "chicago", "havana", "vegas", "rio"]


def present_shot(s, name):
    p = s.dir / ("%s_present.png" % name)
    try:
        seq0 = int(s.d.cmd("present_shot_seq").get("seq", 0))
        r = s.d.cmd("present_shot", path=str(p))
    except Exception as e:
        s.record("present_shot", ok=False, detail=str(e)[:160]); return None
    t0 = time.time()
    while time.time() - t0 < 5 and int(s.d.cmd("present_shot_seq").get("seq", 0)) == seq0:
        time.sleep(0.1)
    ok = p.exists() and p.stat().st_size > 0
    s.record("present_shot", ok=ok, detail="%s %s" % (p.name, r))
    return p if ok else None


def stats(s):
    out = {}
    try:
        vk = s.d.cmd("vk_perf", count=120)
        rows = vk.get("vk_perf") if isinstance(vk.get("vk_perf"), list) else []
        if rows:
            out["vk"] = {k: round(sum(r.get(k, 0) for r in rows) / len(rows), 1)
                         for k in ("wait_us", "present_us", "submit", "sync", "pack", "tex", "oneshot", "beetle", "bt_us")}
    except Exception:
        pass
    try:
        fp = s.d.cmd("frame_perf")
        if "all" in fp:
            out["gl"] = fp["all"]
    except Exception:
        pass
    return out


def run(s):
    cities = [c for c in os.environ.get("CITIES", ",".join(ALL)).split(",") if c]
    night = os.environ.get("NIGHT") == "1"
    cmp_dir = os.environ.get("COMPARE")
    res, prev = {}, None
    for c in cities:
        if prev is None:
            s.menu("take_a_ride/%s%s" % (c, "/night" if night else ""))
        else:
            quit_to_menu(s)
            if night:
                os.environ["WX2"] = "1"            # menu_again's Day / Night row: one down = Night
            menu_again(s, prev, c)
        s.wait_world(what="start %s" % c)
        time.sleep(3)
        tag = "%s%s" % (c, "_night" if night else "")
        s.screenshot(tag)
        pp = present_shot(s, tag)
        f0 = s.word(0x800970D8)
        s.drive(4.0, s.car(0)[3])
        f1 = s.word(0x800970D8)
        st = stats(s)
        r = {"frames_4s": (f1 - f0) & 0xFFFFFFFF, "present_shot": bool(pp), **st}
        if cmp_dir:
            other = Path(cmp_dir) / ("%s.png" % tag)
            if other.exists():
                r["diff_vs_compare"] = round(image_diff(s.dir / ("%s.png" % tag), other), 2)
        res[tag] = r
        s.record("city", detail="%s %s" % (tag, json.dumps(r)[:600]))
        s.check("%s alive" % tag, s.alive())
        s.check("%s frames advance" % tag, r["frames_4s"] > 30, str(r["frames_4s"]))
        prev = c
    (s.dir / "smoke.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
