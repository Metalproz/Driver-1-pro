"""C225 (Infrastructure #56): interleaved renderer A/B bench (Vulkan ours vs Vulkan Beetle) on fixed savestates.
  python c225_abrun.py states                 # once: one savestate per spot (Take a Ride + Nightmare + drive)
  python c225_abrun.py bench [--pairs 3] [--dev 1] [--build build-wip] [--tag NAME] [--mode both]
  python c225_abrun.py table RESULT.json [RESULT2.json]
Runs A,B / B,A ... (one launch per renderer per pair, all spots inside each launch: runner test c225_ab) and refuses to
measure while any Driver_Recompiled.exe runs outside devtest/infra56* (waits up to --wait minutes, then stops).
Settings as the user plays (probe 43): Mods 'GPU renderer (enhanced)' 4x + PGXP, Extra draw, Uncap (fixed CPU %),
Nightmare, windowed, normal priority; DEV=1 adds dev mode + dev tools (the user's probe setup), DEV=0 = distribution."""
import argparse, json, os, statistics, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parents[2]
STATES = APP / "devtest" / "infra56_states"
OUT = APP / "devtest" / "_out" / "c225"
SPOTS = [("chicago", "chicago", 0), ("ny", "ny", 0), ("miami", "miami", 0), ("rio", "rio", 0), ("vegas", "vegas", 0),
         ("ny_night", "ny", 1)]
RENDERERS = {"ours": "ours", "beetle": "beetle"}


def foreign_games():
    ps = ("Get-CimInstance Win32_Process -Filter \"Name='Driver_Recompiled.exe'\" | "
          "ForEach-Object { $_.ProcessId.ToString() + '|' + $_.ExecutablePath }")
    out = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True).stdout
    bad = []
    for line in out.splitlines():
        if "|" not in line:
            continue
        pid, path = line.split("|", 1)
        if "\\devtest\\infra56_run\\" not in path.replace("/", "\\"):   # only the bench copy itself may run
            bad.append("%s %s" % (pid, path))
    return bad


def wait_quiet(minutes):
    if minutes < 0:                       # pipeline validation only: numbers are not perf results
        return True
    t0 = time.time()
    while True:
        bad = foreign_games()
        if not bad:
            return True
        if time.time() - t0 > minutes * 60:
            print("not quiet (gave up):", bad); return False
        print("waiting, other games running:", bad); time.sleep(30)


def runner(env_extra, build, port, copy):
    env = dict(os.environ, DT_WINDOWED="1", DT_NORMAL_PRIORITY="1", RUNNER_XDRAW="1", RUNNER_UNCAP="300",
               CHI_UNCAP_FIXED="300", **env_extra)
    t0 = time.time()
    p = subprocess.run([sys.executable, "-m", "runner", "run", "c225_ab", "--port", str(port), "--copy", copy,
                        "--build", build], cwd=HERE, env=env, capture_output=True, text=True)
    runs = sorted((APP / "devtest" / "_out" / "runner").glob("*-c225_ab*"), key=os.path.getmtime)
    run = runs[-1] if runs and os.path.getmtime(runs[-1]) > t0 else None
    tail = (p.stdout + p.stderr).strip().splitlines()[-3:]
    return run, tail


def features(variant, dev):
    f = "psx.enhancement.gpu-renderer:gpu-renderer:scale=4|pgxp=true|variant=%s" % variant
    return f + (",driver.personal:dev-tools" if dev else "")


def cmd_states(a):
    STATES.mkdir(parents=True, exist_ok=True)
    for name, city, night in SPOTS:
        dst = STATES / ("%s_slot07.pst" % name)
        if dst.exists():
            continue
        run, tail = runner({"PHASE": "states", "CITY": city, "NIGHT": str(night), "OUT_STATE": str(dst),
                            "DRIVE_TURN": "3.14" if city == "rio" else "0",
                            "CHI_FEATURES_ON": features("beetle", 0)}, a.build, a.port, a.copy)
        print(name, "ok" if dst.exists() else "FAILED", run, tail)


def cmd_bench(a):
    OUT.mkdir(parents=True, exist_ok=True)
    st = ",".join("%s=%s" % (n, STATES / ("%s_slot07.pst" % n)) for n, _c, _x in SPOTS
                  if (STATES / ("%s_slot07.pst" % n)).exists() and (not a.spots or n in a.spots.split(",")))
    res = {"build": a.build, "dev": a.dev, "mode": a.mode, "secs": a.secs, "runs": []}
    out = OUT / ("%s_%s.json" % (time.strftime("%Y%m%d-%H%M%S"), a.tag))
    sets = []                                   # --set "name:variant:K=V;K=V,name2:variant2:" (default ours / beetle)
    for item in (a.set.split(",") if a.set else ["ours:ours:" + a.ours_env, "beetle:beetle:"]):
        nm, var, envs = (item.split(":", 2) + ["", ""])[:3]
        sets.append((nm, var, dict(kv.split("=", 1) for kv in envs.split(";") if kv)))
    res["sets"] = [[n, v, e] for n, v, e in sets]
    for i in range(a.pairs):
        k = i % len(sets)                       # rotate the start (A B C, B C A, ...) and reverse every other round
        order = sets[k:] + sets[:k]
        if i % 2:
            order = order[::-1]
        for nm, var, envs in order:
            r = nm
            if not wait_quiet(a.wait):
                res["aborted"] = "not quiet"; out.write_text(json.dumps(res, indent=1)); return
            env = {"STATES": st, "CHI_FEATURES_ON": features(var, a.dev), "DEV": "1" if a.dev else "0",
                   "SECS": str(a.secs), "MODE": a.mode, "SHOT_TAG": nm}
            env.update(dict(kv.split("=", 1) for kv in a.env.split(";") if kv) if a.env else {})
            env.update(envs)
            run, tail = runner(env, a.build, a.port, a.copy)
            j = run and (run / "c225.json")
            data = json.loads(j.read_text()) if j and j.exists() else None
            if data:
                for sp in data["spots"].values():
                    sp.pop("paced_raw", None); sp.pop("nopace_raw", None)
            res["runs"].append({"pair": i, "renderer": r, "run": str(run), "data": data, "tail": tail if not data else None})
            print(i, r, run, "ok" if data else tail)
            out.write_text(json.dumps(res, indent=1))
    print("result", out)
    table([out])


def table(paths):
    for p in paths:
        res = json.loads(Path(p).read_text())
        print("\n== %s (dev %s, mode %s)" % (Path(p).name, res.get("dev"), res.get("mode")))
        agg = {}
        for run in res["runs"]:
            if not run["data"]:
                continue
            for spot, d in run["data"]["spots"].items():
                for mode in ("paced", "nopace"):
                    if mode in d:
                        agg.setdefault((spot, mode, run["renderer"]), []).append(d[mode])
        names = [x[0] for x in res.get("sets", [["ours"], ["beetle"]])]
        keys = ["fps", "low1", "work_ms", "guest_ms", "gpu_ms", "present_ms", "ring_ms", "worker_ms", "proc_cores"]
        tot = {}
        for mode in ("nopace", "paced"):
            print("-- %s: spot | renderer | n | %s" % (mode, " | ".join(keys)))
            for spot in sorted({k[0] for k in agg}):
                for r in names:
                    rows = agg.get((spot, mode, r))
                    if not rows:
                        continue
                    m = {k: statistics.mean(x[k] for x in rows) for k in keys}
                    tot.setdefault((mode, r), []).append(m)
                    print("%s | %s | %d | %s" % (spot, r, len(rows), " | ".join("%.3f" % m[k] for k in keys)))
            for r in names:
                if (mode, r) in tot:
                    ms = tot[(mode, r)]
                    print("ALL | %s | %d spots | %s" % (r, len(ms), " | ".join("%.3f" % statistics.mean(x[k] for x in ms) for k in keys)))
            for r in names:
                if r == "beetle" or (mode, r) not in tot or (mode, "beetle") not in tot:
                    continue
                o = statistics.mean(x["fps"] for x in tot[(mode, r)]); b = statistics.mean(x["fps"] for x in tot[(mode, "beetle")])
                lo = statistics.mean(x["low1"] for x in tot[(mode, r)]); lb = statistics.mean(x["low1"] for x in tot[(mode, "beetle")])
                wo = statistics.mean(x["work_ms"] for x in tot[(mode, r)]); wb = statistics.mean(x["work_ms"] for x in tot[(mode, "beetle")])
                print("%s: %s/beetle avg FPS %+.2f %%, 1%% low %+.2f %%, work/vblank %+.2f %%" % (
                    mode, r, 100 * (o / b - 1) if b else 0, 100 * (lo / lb - 1) if lb else 0, 100 * (wo / wb - 1) if wb else 0))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd"); ap.add_argument("files", nargs="*")
    ap.add_argument("--pairs", type=int, default=3); ap.add_argument("--dev", type=int, default=1)
    ap.add_argument("--build", default="build-wip"); ap.add_argument("--port", type=int, default=4463)
    ap.add_argument("--copy", default="infra56_run"); ap.add_argument("--tag", default="ab")
    ap.add_argument("--mode", default="both"); ap.add_argument("--secs", type=float, default=15)
    ap.add_argument("--wait", type=float, default=20); ap.add_argument("--spots", default="")
    ap.add_argument("--env", default=""); ap.add_argument("--ours-env", default=""); ap.add_argument("--set", default="")
    a = ap.parse_args()
    if a.cmd == "states":
        cmd_states(a)
    elif a.cmd == "bench":
        cmd_bench(a)
    elif a.cmd == "table":
        table(a.files)


if __name__ == "__main__":
    main()
