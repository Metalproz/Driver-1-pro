"""C225 (Infrastructure #56): renderer A/B bench, one launch = one renderer over several savestate spots.
PHASE=states: Take a Ride CITY[/night] + Invincibility + Nightmare, drive DRIVE s, save -> OUT_STATE (one spot per launch).
PHASE=bench (default): STATES="name=path.pst,..." are copied into slots 1..n; per spot: load, WARM s, then
  (a) paced SECS s: host_prof (emulation-thread split per vblank, process CPU, GPU worker) + game FPS (frame counter);
  (b) MODE=both|nopace: unpaced SECS s (debug c225_bench nopace=1, every vblank still presented): game FPS = throughput,
      host_prof c225 vblank-interval stats (avg / worst 1 % -> 1 % low FPS).
Same state + same fixed guest speed (CHI_UNCAP_FIXED + RUNNER_UNCAP) = the same guest work in every run, so the
renderers compare on equal work. Renderer from CHI_FEATURES_ON (psx.enhancement.gpu-renderer:gpu-renderer:...).
Needs a runtime with the c225_bench command (Infrastructure #56). Result: c225.json in the run dir."""
import json, os, shutil, time
from pathlib import Path
from runner import session as _session
dt = _session.dt

_PRS = json.load(open(Path(__file__).resolve().parents[4] / "probes.json", encoding="utf-8-sig"))   # #332: probe 43 retired -> newest entry
_PR = _PRS.get(os.environ.get("PROBE", "d2 cities 43")) or [v for v in _PRS.values() if isinstance(v, dict) and v.get("lev")][-1]
SESSION = dict(day=Path(_PR["lev"]).name, night=Path(_PR["night"]).name, s4=True,   # the probe's package + run env
               dev_mode=os.environ.get("DEV", "0") == "1", env={**_PR.get("env", {}), **_PR.get("run_env", {})})
INV, NGHT, FC = 0x8009681C, 0x800933C8, 0x800970D8
WARM = float(os.environ.get("WARM", "4"))
SECS = float(os.environ.get("SECS", "15"))
MODE = os.environ.get("MODE", "both")


def _states(s):
    s.menu("take_a_ride/%s%s" % (os.environ["CITY"], "/night" if os.environ.get("NIGHT") == "1" else ""))
    s.wait_world(what="start")
    s.poke32(INV, 1); s.poke32(NGHT, 1)
    s.drive(float(os.environ.get("DRIVE", "12")), s.car(0)[3] + float(os.environ.get("DRIVE_TURN", "0")))   # Rio: 3.14 (start faces the sea)
    s.d.cmd("clear_input"); s.d.cmd("set_input", buttons="0xFFFF")
    time.sleep(1.0)
    cards = s.copy_dir / "cards" / "scph1001"
    s.d.cmd("savestate", op="save", slot=7); time.sleep(3.0)
    got = sorted(cards.glob("*_slot07.pst"), key=os.path.getmtime)
    s.check("saved", bool(got), str(got[-1].name) if got else "no state")
    if got:
        shutil.copy2(got[-1], os.environ["OUT_STATE"])


def _window(s, nopace):
    s.d.cmd("c225_bench", nopace=1 if nopace else 0)
    time.sleep(1.0 if nopace else 0.5)
    f0 = s.d.word(FC); t0 = time.time()
    s.d.cmd("host_prof", reset=1)
    time.sleep(SECS)
    hp = s.d.cmd("host_prof").get("host_prof") or {}
    f1 = s.d.word(FC); t1 = time.time()
    s.d.cmd("c225_bench", nopace=0)
    try:                                                   # renderer per-frame counters (last 120 presents)
        vk = s.d.cmd("vk_perf", count=120).get("vk_perf") or {}
        rows = vk.get("frames") if isinstance(vk, dict) else vk
        if rows:
            keys = [k for k, v in rows[0].items() if isinstance(v, (int, float))]
            hp["vk_avg"] = {k: round(sum(r.get(k, 0) for r in rows) / len(rows), 2) for k in keys}
    except Exception as e:
        hp["vk_avg"] = {"error": str(e)[:80]}
    hp["game_frames"] = (f1 - f0) & 0xFFFFFFFF
    hp["game_fps"] = hp["game_frames"] / max(0.001, t1 - t0)
    return hp


def _row(hp):
    vb = hp.get("vblanks") or 1
    c = hp.get("c225") or {}
    fps = hp.get("game_fps", 0.0)
    avg, w1 = c.get("vb_ms_avg") or 0, c.get("vb_ms_worst1") or 0
    work = (hp.get("wall_ms", 0) - hp.get("pace_ms", 0)) / vb
    return dict(fps=round(fps, 2), low1=round(fps * avg / w1, 2) if w1 else 0.0, vb_ms=round(avg, 3),
                work_ms=round(work, 3), guest_ms=round(hp.get("guest_ms", 0) / vb, 3),
                gpu_ms=round(hp.get("gpu_cmd_ms", 0) / vb, 3), present_ms=round(hp.get("present_ms", 0) / vb, 3),
                ring_ms=round(hp.get("disp_ring_ms", 0) / vb, 3), busy_pct=round(100.0 * hp.get("thread_cpu_ms", 0) / max(1.0, hp.get("wall_ms", 1)), 1),
                proc_cores=round(hp.get("process_cpu_ms", 0) / max(1.0, hp.get("wall_ms", 1)), 3),
                worker_ms=round(((hp.get("gpu_worker") or {}).get("busy_ms") or 0) / vb, 3), vblanks=vb)


def run(s):
    if os.environ.get("PHASE") == "states":
        return _states(s)
    cards = s.copy_dir / "cards" / "scph1001"
    cards.mkdir(parents=True, exist_ok=True)
    spots = [kv.split("=", 1) for kv in os.environ["STATES"].split(",") if kv]
    for old in cards.glob("*.pst"):
        old.unlink()
    pre = os.environ.get("STATE_PREFIX", "state_000738F8")   # the runtime's savestate name for this disc
    for k, (name, path) in enumerate(spots, 1):
        shutil.copy2(Path(path), cards / ("%s_slot%02d.pst" % (pre, k)))
    s.d.cmd("clear_input"); s.d.cmd("set_input", buttons="0xFFFF")
    res = {"renderer": os.environ.get("CHI_FEATURES_ON", ""), "spots": {}}
    import sys as _sys
    _sys.path.insert(0, str(Path(__file__).resolve().parent))
    from city_switch import quit_to_menu, menu_again
    prev = None
    for k, (name, _p) in enumerate(spots, 1):
        # the level must be running first: a state loaded from the title hangs (host plugin state of the city)
        city, night = name.split("_")[0], name.endswith("_night")
        if prev is None:
            s.menu("take_a_ride/%s%s" % (city, "/night" if night else ""))
        else:
            quit_to_menu(s)
            if night:
                os.environ["WX2"] = "1"
            else:
                os.environ.pop("WX2", None)
            menu_again(s, prev, city)
        s.wait_world(what="start %s" % name)
        prev = city
        r = s.d.cmd("savestate", op="load", slot=k)
        s.record("load", ok=bool(r.get("ok")), detail="%s %s" % (name, str(r)[:80]))
        s.check("%s state loaded" % name, bool(r.get("ok")), str(r)[:120])
        time.sleep(WARM)
        if os.environ.get("SHOT", "1") == "1":
            tag = "%s_%s" % (name, os.environ.get("SHOT_TAG") or ("ours" if "variant=ours" in res["renderer"] else "beetle"))
            s.screenshot(tag)
            try:                                               # the composed window frame (what the player sees)
                s.d.cmd("present_shot", path=str(s.dir / ("%s_present.png" % tag))); time.sleep(0.5)
            except Exception:
                pass
        out = {}
        if MODE in ("both", "paced"):
            hp = _window(s, False); out["paced"] = _row(hp); out["paced_raw"] = hp
        if MODE in ("both", "nopace"):
            r2 = s.d.cmd("savestate", op="load", slot=k)       # same guest work for the unpaced window
            time.sleep(WARM)
            hp = _window(s, True); out["nopace"] = _row(hp); out["nopace_raw"] = hp
        res["spots"][name] = out
        s.record("spot", detail="%s paced %s | nopace %s" % (name, json.dumps(out.get("paced")), json.dumps(out.get("nopace"))))
    (s.dir / "c225.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    s.check("alive", s.alive())
