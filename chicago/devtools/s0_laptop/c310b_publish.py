"""C310 measurement 2 (Infrastructure #124, 12.11.; = #104's c310_publish.py): publish as its own OneDrive folder
'<Desktop>/Driver S0 pacing 2 (C310)' next to run 1's folder (which keeps its results). Rows: s0_c310b.ps1 (old vs new
Uncap ceiling rule CHI_C310_OC). Original text:
'<Desktop>/Driver S0 pacing (C310)' (NOT inside 'Driver Probe Tests': a probe publish prunes folders that are not in
probes.json). Contents = probe 'd2 cities 46' (package env, levels, run_env) on a private build that has the C310 runtime
switches (default off = the old pacer), the user's settings.toml + mods/state.toml copied from the probe-46 folder (read
only: 'as you play'), 'S0 measure.bat' + s0_c310.ps1. The discs are NOT copied: fixpaths points at
'<Desktop>/Driver Probe Tests/_disc' (already on the laptop). Never touches the probe folders, saves or the playable copy.
Usage: python c310_publish.py [--build build-infra104] [--dry-run]"""
import argparse, os, shutil, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parents[3]
sys.path.insert(0, str(APP / "driver_personal"))
import publish_playable as pp  # noqa: E402

NAME = "Driver S0 pacing 2 (C310)"
PROBE = "d2 cities 49"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="build-infra124")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--dest", help="publish here instead of <Desktop>/%s (desktop test of the script)" % NAME)
    a = ap.parse_args()
    desk = pp.desktop()
    user_probe = desk / pp.PROBE_ROOT_NAME / PROBE
    final = Path(a.dest) if a.dest else desk / NAME
    if pp.running_from(final):
        raise SystemExit("a game runs from %s; not publishing" % final)
    p = dict(pp.all_probes()[PROBE])
    p["build"] = APP / a.build
    p["slug"] = "s0_c310b"
    p["what"] = "C310 laptop measurement 2 (S0 measure.bat)"
    stage_root = Path(tempfile.mkdtemp(prefix="c310_stage_"))
    pkg_root = APP / "devtest" / "_probe_pkgs_infra124"          # own package dir: publish_probes prunes its parent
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
        for f in ("Play probe.bat", "Play probe at spot.bat", "spot.ps1", "spots.txt"):
            (stage / f).unlink(missing_ok=True)
        shutil.rmtree(stage / "saves", ignore_errors=True)       # (empty; the S0 uses s0_saves)
        fx = stage / "fixpaths.ps1"
        t = fx.read_text(encoding="utf-8")
        old = r"$dw = (Split-Path -Parent $here) -replace '\\', '/'"
        assert old in t, "fixpaths: disc root line not found"
        disc_root = ("'%s'" % (desk / pp.PROBE_ROOT_NAME)) if a.dest else \
            "(Join-Path (Split-Path -Parent $here) '%s')" % pp.PROBE_ROOT_NAME   # laptop: <Desktop>/Driver Probe Tests/_disc
        fx.write_text(t.replace(old, "$dw = " + disc_root + r" -replace '\\', '/'"), encoding="utf-8")
        for f in ("settings.toml", "mods/state.toml"):          # as the user plays (read only copy)
            src = user_probe / f
            if src.exists():
                shutil.copy2(src, stage / f)
        for src in user_probe.glob("oc_host_*.txt"):             # the Uncap CPU memory per PC (C189): start where play is
            shutil.copy2(src, stage / src.name)
        shutil.copy2(HERE / "s0_c310b.ps1", stage / "s0_c310b.ps1")
        (stage / "S0 measure.bat").write_text(BAT.replace("\n", "\r\n"), encoding="ascii")
        (stage / "VERSION.txt").write_text(README, encoding="utf-8")
        if final.exists():
            for keep in ("s0_logs", "S0 done.txt"):   # an earlier run's results stay
                if (final / keep).exists():
                    raise SystemExit("%s has results (%s): copy them to dev/user_logs first" % (final, keep))
            shutil.rmtree(final)
        shutil.move(str(stage), str(final))
        print("published:", final)
    finally:
        shutil.rmtree(stage_root, ignore_errors=True)


BAT = """@echo off
rem C310 laptop measurement 2 (Infrastructure #124). Close every Driver game first, then double-click this.
rem Fully automatic: the game opens and closes 6 times by itself (Chicago + Miami, old vs new Uncap CPU rule), drives on its
rem own, no sound, nothing to click (~16 minutes). Progress: 'S0 status.txt'; finished when 'S0 done.txt' appears here.
cd /d "%~dp0"
start "" powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0s0_c310b.ps1"
"""

README = """S0 measurement 2 (C310, Infrastructure #124, 12.11.)
Double-click 'S0 measure.bat' with no Driver game running, on battery as you normally play. Everything runs by itself
and silently (~16 minutes): the game opens and closes 6 times, drives in Chicago and Miami, and the script closes it
again. Don't use the laptop meanwhile. Finished when 'S0 done.txt' appears here; OneDrive brings the results
(s0_c310b_*.json, s0_logs) back to the PC. Own memory cards (s0_saves); your saves are not touched.
If asked for a second run plugged in: plug in, wait until 'S0 done.txt' of the first run exists, double-click again
(each run keeps its own result files).
"""

if __name__ == "__main__":
    main()
