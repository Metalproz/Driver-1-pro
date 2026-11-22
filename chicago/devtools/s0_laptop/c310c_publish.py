"""C310 measurement 3 (Infrastructure #148, 15.11.; = #124's c310b_publish.py + the #147 lessons): publish
'<Desktop>/Driver S0 pacing 3 (C310)' (run 2's folder stays; Strategy removes it). Rows: s0_c310c.ps1 (pin + disc pre-read +
local copy in %LOCALAPPDATA%, oc_host seeded at 200 / 100, one retry per failed row, results copied back).
Contents = probe PROBE (package env, levels, run_env -> s0_env.txt) on its pinned exe (probes.json exe_md5; build-test =
954aed48 has CHI_C310_OC + PSX_C412_HOSTGAP), the user's settings.toml + mods/state.toml + oc_host files of that probe folder
(read only), 'S0 measure.bat' + s0_c310c.ps1. Discs: not copied; fixpaths points at $env:S0_DISC_ROOT (set by the script =
'<Desktop>/Driver Probe Tests', where _disc already is). Never touches the probe folders, saves or the playable copy.
Usage: python c310c_publish.py [--build build-test] [--probe 'd2 cities 52'] [--dest DIR] [--dry-run]"""
import argparse, json, os, shutil, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parents[3]
sys.path.insert(0, str(APP / "driver_personal"))
import publish_playable as pp  # noqa: E402

NAME = "Driver S0 pacing 3 (C310)"
PROBE = "d2 cities 52"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="build-test")
    ap.add_argument("--probe", default=PROBE)
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--dest", help="publish here instead of <Desktop>/%s (desktop test of the script)" % NAME)
    a = ap.parse_args()
    desk = pp.desktop()
    user_probe = desk / pp.PROBE_ROOT_NAME / a.probe
    final = Path(a.dest) if a.dest else desk / NAME
    if pp.running_from(final):
        raise SystemExit("a game runs from %s; not publishing" % final)
    p = dict(pp.all_probes()[a.probe])
    p["build"] = APP / a.build
    p["slug"] = "s0_c310c"
    p["what"] = "C310 laptop measurement 3 (S0 measure.bat)"
    stage_root = Path(tempfile.mkdtemp(prefix="c310c_stage_"))
    pkg_root = APP / "devtest" / "_probe_pkgs_infra148"          # own package dir: publish_probes prunes its parent
    pkg_root.mkdir(parents=True, exist_ok=True)
    pp.all_probes = lambda: {NAME: p}
    pp.copy_d2_discs = lambda disc_dir, dry: 0                  # discs: the laptop's Driver Probe Tests/_disc
    pp.DISC_SRC = []
    pp.PROBE_PKG_BUILD = pkg_root
    os.environ["CHI_PROBE_ROOT"] = str(stage_root)
    (stage_root / NAME / "saves").mkdir(parents=True)            # exists -> the publish copies no PC saves in
    try:
        pp.publish_probes(a.dry_run, False)
        if a.dry_run:
            return
        stage = stage_root / NAME
        if not (stage / "Driver_Recompiled.exe").exists():
            raise SystemExit("publish refused (see above): no exe staged")
        for f in ("Play probe.bat", "Play probe at spot.bat", "spot.ps1", "spots.txt", "warm.ps1"):
            (stage / f).unlink(missing_ok=True)
        shutil.rmtree(stage / "saves", ignore_errors=True)       # (empty; the S0 uses s0_saves)
        fx = stage / "fixpaths.ps1"
        t = fx.read_text(encoding="utf-8")
        old = r"$dw = (Split-Path -Parent $here) -replace '\\', '/'"
        assert old in t, "fixpaths: disc root line not found"
        # the rows run from a local copy (%LOCALAPPDATA%): the script tells fixpaths where the discs are
        fx.write_text(t.replace(old, "$dw = $(if ($env:S0_DISC_ROOT) { $env:S0_DISC_ROOT } else { Join-Path (Split-Path "
                                     "-Parent $here) '%s' }) -replace '\\\\', '/'" % pp.PROBE_ROOT_NAME), encoding="utf-8")
        for f in ("settings.toml", "mods/state.toml"):          # as the user plays (read only copy)
            src = user_probe / f
            if src.exists():
                shutil.copy2(src, stage / f)
        for src in user_probe.glob("oc_host_*.txt"):             # the Uncap memory per PC (the script seeds it per row)
            shutil.copy2(src, stage / src.name)
        (stage / "s0_env.txt").write_text("".join("%s=%s\n" % kv for kv in sorted(p.get("run_env", {}).items())),
                                          encoding="ascii")
        shutil.copy2(HERE / "s0_c310c.ps1", stage / "s0_c310c.ps1")
        (stage / "S0 measure.bat").write_text(BAT.replace("\n", "\r\n"), encoding="ascii")
        (stage / "VERSION.txt").write_text(README % (a.probe, pp._md5(stage / "Driver_Recompiled.exe")), encoding="utf-8")
        if final.exists():
            for keep in ("s0_logs", "S0 done.txt"):   # an earlier run's results stay
                if (final / keep).exists():
                    raise SystemExit("%s has results (%s): copy them to dev/user_logs first" % (final, keep))
            shutil.rmtree(final)
        shutil.move(str(stage), str(final))
        if not a.dest:
            pp.pin_folder(final)                                 # C391: keep it local on this PC too
        print("published:", final)
    finally:
        shutil.rmtree(stage_root, ignore_errors=True)


BAT = """@echo off
rem C310 laptop measurement 3 (Infrastructure #148). Close every Driver game first, then double-click this.
rem Fully automatic: it first keeps the files on this PC and copies them to a local folder (a few minutes the first time),
rem then the game opens and closes 6 times by itself (Chicago + Miami, old vs new Uncap CPU rule), drives on its own, no
rem sound, nothing to click (~20 minutes). Progress: 'S0 status.txt'; finished when 'S0 done.txt' appears here.
cd /d "%~dp0"
start "" powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0s0_c310c.ps1"
"""

README = """S0 measurement 3 (C310, Infrastructure #148, 15.11.)
Double-click 'S0 measure.bat' with no Driver game running, on battery as you normally play. Everything runs by itself and
silently (~20 minutes): first it keeps this folder and the probes' disc images on the laptop (OneDrive 'Always keep on this
device'), reads the discs once and copies this folder to a local folder (%%LOCALAPPDATA%%\\Driver S0 pacing 3), so no
OneDrive download can stall the game; then the game opens and closes 6 times, drives in Chicago and Miami, and the script
closes it again. A row that fails is repeated once by itself. Don't use the laptop meanwhile. Finished when 'S0 done.txt'
appears here; the results (s0_c310c_*.json, s0_logs) are copied back here and OneDrive brings them to the PC.
Own memory cards; your saves are not touched.
Package / levels: probe '%s'; game exe md5 %s.
"""

if __name__ == "__main__":
    main()
