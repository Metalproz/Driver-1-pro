"""C647 laptop stutter measurement (Infrastructure #211, 23.11.; = #148's c310c_publish.py): stage or
publish '<Desktop>/Driver S0 stutter (C647)'. Rows: s0_c647.ps1 (pin + disc pre-read + local copy in %LOCALAPPDATA%, Uncap
memory seeded 200, one retry per failed row, results copied back). Contents = probe PROBE's package (env, levels, run_env ->
s0_env.txt) on #211's private build exe (probe-58 code + default-OFF C647 switches), the user's settings.toml +
mods/state.toml + oc_host files of that probe folder (read only), 'S0 measure.bat' + s0_c647.ps1. Discs: not copied.
Never touches the probe folders, saves or the playable copy.
Usage: python c647_publish.py [--build devtest/infra211/build] [--probe 'd2 cities 58'] [--dest DIR] [--dry-run]"""
import argparse, json, os, shutil, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parents[3]
sys.path.insert(0, str(APP / "driver_personal"))
import publish_playable as pp  # noqa: E402

NAME = "Driver S0 stutter (C647)"
PROBE = "d2 cities 58"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="devtest/infra211/build")   # #211 private build (probe-58 code + C647 switches, default OFF)
    ap.add_argument("--probe", default=PROBE)
    ap.add_argument("--user-probe", help="#214: the published probe folder whose settings / Mods state / oc_host files are copied "
                                         "(default = --probe; probe 59 staged but not published -> 'd2 cities 58')")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--dest", help="publish here instead of <Desktop>/%s (desktop test of the script)" % NAME)
    ap.add_argument("--s0b", action="store_true", help="#220: the small S0b stall-diagnosis package instead (see s0b_main)")
    a = ap.parse_args()
    if a.s0b:
        return s0b_main(a)
    desk = pp.desktop()
    user_probe = desk / pp.PROBE_ROOT_NAME / (a.user_probe or a.probe)
    final = Path(a.dest) if a.dest else desk / NAME
    if pp.running_from(final):
        raise SystemExit("a game runs from %s; not publishing" % final)
    p = dict(pp.all_probes()[a.probe])
    p["build"] = APP / a.build
    p["exe_md5"] = pp._md5(APP / a.build / "Driver_Recompiled.exe")   # #211: pin = the private build exe
    p["slug"] = "s0_c647"
    p["what"] = "C647 laptop stutter measurement (S0 measure.bat)"
    stage_root = Path(tempfile.mkdtemp(prefix="c647_stage_"))
    pkg_root = APP / "devtest" / "_probe_pkgs_infra211"          # own package dir: publish_probes prunes its parent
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
        renv = dict(p.get("run_env", {}))
        renv.update({"PSX_C645_HIRES": "1", "CHI_C646": "1"})   # Strategy 23.11.: probe-59 env for the laptop run (#210)
        (stage / "s0_env.txt").write_text("".join("%s=%s\n" % kv for kv in sorted(renv.items())),
                                          encoding="ascii")
        shutil.copy2(HERE / "s0_c647.ps1", stage / "s0_c647.ps1")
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


# ---- #220 S0b (C647 stall diagnosis): a SMALL package. The game files come from the laptop's own copy of the probe
# (Driver Probe Tests/<probe>, read only, exe md5 checked); this folder holds only the #220 exe (= the probe's build-test +
# default-OFF C647 diagnostics / NOBLOCK), s0b_c647.ps1 + s0b_watch.ps1, the S0 fixpaths.ps1, s0_env.txt (the probe's
# run_env), s0b_probe.txt, 'S0b measure.bat', VERSION.txt. Usage: python c647_publish.py --s0b [--build devtest/infra220/build]
# [--probe 'd2 cities 60'] [--dest DIR] (no --dest = <Desktop>/Driver S0b stutter (C647): only on Strategy's go).
NAME_B = "Driver S0b (C647)"


def s0b_main(a):
    build = APP / (a.build if a.build != "devtest/infra211/build" else "devtest/infra220/build")
    probe = a.probe if a.probe != PROBE else "d2 cities 60"
    desk = pp.desktop()
    pdir = desk / pp.PROBE_ROOT_NAME / probe
    entry = pp.all_probes()[probe]
    pexe = pdir / "Driver_Recompiled.exe"
    pmd5 = pp._md5(pexe)
    if entry.get("exe_md5") and pmd5 != entry["exe_md5"]:
        raise SystemExit("probe folder exe %s != probes.json %s" % (pmd5, entry["exe_md5"]))
    final = Path(a.dest) if a.dest else desk / NAME_B
    if pp.running_from(final):
        raise SystemExit("a game runs from %s; not publishing" % final)
    if final.exists():
        for keep in ("s0_logs", "S0 done.txt"):
            if (final / keep).exists():
                raise SystemExit("%s has results (%s): copy them first" % (final, keep))
    stage = Path(tempfile.mkdtemp(prefix="c647b_stage_")) / NAME_B
    stage.mkdir(parents=True)
    try:
        shutil.copy2(build / "Driver_Recompiled.exe", stage / "Driver_Recompiled.exe")
        for f in ("s0b_c647.ps1", "s0b_watch.ps1"):
            shutil.copy2(HERE / f, stage / f)
        fx = (pdir / "fixpaths.ps1").read_text(encoding="utf-8")
        old = r"$dw = (Split-Path -Parent $here) -replace '\\', '/'"
        assert old in fx, "fixpaths: disc root line not found"
        (stage / "fixpaths.ps1").write_text(fx.replace(old, "$dw = $(if ($env:S0_DISC_ROOT) { $env:S0_DISC_ROOT } else { Join-Path (Split-Path "
                                                        "-Parent $here) '%s' }) -replace '\\\\', '/'" % pp.PROBE_ROOT_NAME), encoding="utf-8")
        renv = dict(entry.get("run_env", {}))
        renv.update({"PSX_C645_HIRES": "1", "CHI_C646": "1"})
        (stage / "s0_env.txt").write_text("".join("%s=%s\n" % kv for kv in sorted(renv.items())), encoding="ascii")
        (stage / "s0b_probe.txt").write_text("%s\n%s\n" % (probe, pmd5), encoding="ascii")
        (stage / "START HERE - S0b measure.bat").write_text(BAT_B.replace("\n", "\r\n"), encoding="ascii")
        emd5 = pp._md5(stage / "Driver_Recompiled.exe")
        (stage / "VERSION.txt").write_text(README_B % (probe, pmd5, emd5), encoding="utf-8")
        if a.dry_run:
            print("dry run: staged", stage, sorted(p.name for p in stage.iterdir()))
            return
        if final.exists():
            shutil.rmtree(final)
        shutil.move(str(stage), str(final))
        if not a.dest:
            pp.pin_folder(final)
        print("s0b staged:", final, "exe", emd5)
    finally:
        shutil.rmtree(stage.parent, ignore_errors=True)


BAT_B = """@echo off
title Driver S0b stall diagnosis (C647) - please don't close this window
rem C647 stall diagnosis (Infrastructure #220). Close every Driver game first, plug in the charger, then double-click this.
rem Fully automatic (~45 minutes): the game opens and closes 14 times by itself and drives on its own (no sound). Rows 10-12
rem limit the game to 2 cores and the processor to 50 % (restored after each row); in the last 2 rows the script switches the
rem screen off for about a minute and back on. At the end this window says DONE.
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0s0b_c647.ps1"
echo.
pause
"""

README_B = """S0b stall diagnosis (C647, Infrastructure #220, 25.11.)
Double-click 'START HERE - S0b measure.bat' with no Driver game running and the charger plugged in, then leave the laptop alone (~45 minutes,
silent; this window shows the progress and says DONE at the end). It uses the probe files you already have
(Driver Probe Tests\\%s), copies them to a local folder and runs the game 14 times: 3 x as you play, with a fix, on the Intel
graphics, Havana police chases, Max Quality, three rows as a ~2015 laptop (2 cores, processor limited to 50 %% for that row only,
then restored), and twice with the screen switched OFF by the script (it comes back on by itself after about a minute;
moving the mouse also brings it back). It also records the graphics card's clocks / temperature once per second and the
Windows system events of the last measurement (25.11.). Results: s0b_c647_*.json + s0_logs (OneDrive brings them to the PC).
Own memory cards; your saves and the probe folder are not touched.
Probe exe md5 %s; test exe md5 %s.
"""


BAT = """@echo off
title Driver S0 stutter measurement (C647) - please don't close this window
rem C647 stutter measurement (Infrastructure #211 / #214). Close every Driver game first, plug in the charger, then double-click this.
rem Fully automatic (~25 minutes): it keeps the files on this PC, copies them to a local folder, then the game opens and closes 8 times
rem by itself and drives on its own (no sound). This window stays open and shows the progress; at the end it says DONE.
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0s0_c647.ps1"
echo.
pause
"""

README = """S0 stutter measurement (C647, Infrastructure #211, 23.11.)
Double-click 'S0 measure.bat' with no Driver game running, charger plugged in (as you played probe 58). Everything runs by itself and
silently (~25 minutes; this window stays open and shows the progress, at the end it says DONE): first it keeps this folder and the probes' disc images on the laptop (OneDrive 'Always keep on this
device'), reads the discs once and copies this folder to a local folder (%%LOCALAPPDATA%%\\Driver S0 stutter (C647)), so no
OneDrive download can stall the game; then the game opens and closes 8 times (as you play vs with the #211 fixes), drives in Chicago and Miami, opens the Rio map, and the script
closes it again. A row that fails is repeated once by itself. Don't use the laptop meanwhile. Finished when 'S0 done.txt'
appears here; the results (s0_c647_*.json, s0_logs) are copied back here and OneDrive brings them to the PC.
Own memory cards; your saves are not touched.
Package / levels: probe '%s'; game exe md5 %s.
"""

if __name__ == "__main__":
    main()
