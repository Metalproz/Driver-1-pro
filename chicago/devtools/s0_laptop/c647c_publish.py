"""C647 S0c laptop measurement (Infrastructure #258, 28.11.; = #220's c647_publish.py --s0b): stage or publish
'<Desktop>/Driver S0c (C647)'. A SMALL package: the game files AND the exe come from the laptop's own copy of the probe
(Driver Probe Tests/<probe>, read only, exe md5 checked by the script; probe 62 = build-test 79cd63c1, which already has
host_prof / c225 / gpu_worker / PSX_C647_VKLOG / PSX_C647_NOBLOCK), so this folder holds only s0c_c647.ps1 + s0c_watch.ps1,
the probe's fixpaths.ps1 (disc root from S0_DISC_ROOT), s0_env.txt (the probe's run_env + EXTRA), s0c_probe.txt,
'START HERE - S0c measure.bat', VERSION.txt. Discs: the laptop's Driver Probe Tests/_disc. Never touches the probe
folders, saves, build-dev / build-release or the playable copy.
Usage: python c647c_publish.py [--probe 'd2 cities 62'] [--dest DIR] [--dry-run]   (no --dest = <Desktop>/Driver S0c (C647))"""
import argparse, re, shutil, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parents[3]
sys.path.insert(0, str(APP / "driver_personal"))
import publish_playable as pp  # noqa: E402

NAME = "Driver S0c (C647)"
PROBE = "d2 cities 62"
USER_PROBE = "d2 cities 61"   # the probe-62 folder holds DEFAULT settings / Mods (opengl, no Uncap / Extra draw / hires); 61 = the user's
EXTRA = {"PSX_C645_HIRES": "1", "CHI_C646": "1"}   # as S0b (both already in the probe-62 run_env)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--probe", default=PROBE)
    ap.add_argument("--user-probe", default=USER_PROBE, help="probe folder whose settings.toml / mods/state.toml / oc_host files "
                    "(the user's own settings, as S0b had them in probe 60) go into the package, paths removed")
    ap.add_argument("--dest", help="publish here instead of <Desktop>/%s (desktop test)" % NAME)
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()
    desk = pp.desktop()
    pdir = desk / pp.PROBE_ROOT_NAME / a.probe
    entry = pp.all_probes()[a.probe]
    pmd5 = pp._md5(pdir / "Driver_Recompiled.exe")
    if entry.get("exe_md5") and pmd5 != entry["exe_md5"]:
        raise SystemExit("probe folder exe %s != probes.json %s" % (pmd5, entry["exe_md5"]))
    final = Path(a.dest) if a.dest else desk / NAME
    if pp.running_from(final):
        raise SystemExit("a game runs from %s; not publishing" % final)
    if final.exists():
        for keep in ("s0_logs", "S0 done.txt"):
            if (final / keep).exists():
                raise SystemExit("%s has results (%s): copy them first" % (final, keep))
    stage = Path(tempfile.mkdtemp(prefix="c647c_stage_")) / NAME
    stage.mkdir(parents=True)
    try:
        for f in ("s0c_c647.ps1", "s0c_watch.ps1"):
            shutil.copy2(HERE / f, stage / f)
        fx = (pdir / "fixpaths.ps1").read_text(encoding="utf-8")
        old = r"$dw = (Split-Path -Parent $here) -replace '\\', '/'"
        assert old in fx, "fixpaths: disc root line not found"
        (stage / "fixpaths.ps1").write_text(fx.replace(old, "$dw = $(if ($env:S0_DISC_ROOT) { $env:S0_DISC_ROOT } else { Join-Path (Split-Path "
                                                        "-Parent $here) '%s' }) -replace '\\\\', '/'" % pp.PROBE_ROOT_NAME), encoding="utf-8")
        renv = dict(entry.get("run_env", {}))
        renv.update(EXTRA)
        for k, v in renv.items():   # no PC paths / names in the package
            assert not any(s in str(v) for s in (":/", ":\\", "Users", "recomps")), (k, v)
        (stage / "s0_env.txt").write_text("".join("%s=%s\n" % kv for kv in sorted(renv.items())), encoding="ascii")
        # the user's settings (as played; S0b had them in its probe folder): paths -> placeholders that the package's
        # fixpaths.ps1 rewrites to the laptop's local copy; no controller id, no names
        udir = desk / pp.PROBE_ROOT_NAME / a.user_probe
        st = (udir / "settings.toml").read_text(encoding="utf-8")
        st = re.sub(r'[A-Za-z]:/[^"\n]*?/%s/' % re.escape(pp.PROBE_ROOT_NAME), "X:/%s/" % pp.PROBE_ROOT_NAME, st)
        st = re.sub(r'(?m)^p1_device\s*=.*\n', "", st)
        (stage / "settings.toml").write_text(st, encoding="utf-8")
        (stage / "mods").mkdir()
        shutil.copy2(udir / "mods" / "state.toml", stage / "mods" / "state.toml")
        for src in udir.glob("oc_host_*.txt"):
            if re.fullmatch(r"oc_host_[0-9a-f]{8}\.txt", src.name):   # hashed names only (C632), never a PC-named file
                shutil.copy2(src, stage / src.name)
        for p_ in stage.rglob("*"):
            if p_.is_file():
                txt = p_.read_bytes().decode("utf-8", "replace")
                assert "Users/" not in txt and "Users\\" not in txt and ":/recomps" not in txt.lower(), p_
        (stage / "s0c_probe.txt").write_text("%s\n%s\n" % (a.probe, pmd5), encoding="ascii")
        (stage / "START HERE - S0c measure.bat").write_text(BAT.replace("\n", "\r\n"), encoding="ascii")
        (stage / "VERSION.txt").write_text(README % (a.probe, pmd5, a.user_probe), encoding="utf-8")
        if a.dry_run:
            print("dry run: staged", stage, sorted(p.name for p in stage.iterdir()))
            return
        if final.exists():
            shutil.rmtree(final)
        shutil.move(str(stage), str(final))
        if not a.dest:
            pp.pin_folder(final)
        print("s0c published:", final, "probe exe", pmd5, "run_env", len(renv))
    finally:
        shutil.rmtree(stage.parent, ignore_errors=True)


BAT = """@echo off
title Driver S0c measurement (C647) - please don't close this window
rem C647 laptop measurement (Infrastructure #258). Close every Driver game first, plug in the charger, then double-click this.
rem Fully automatic: the game opens and closes 15 times by itself and drives on its own (no sound). Rows 10-12 limit the
rem game to 2 cores and the processor to 50 % (restored after each row). At the end this window says DONE.
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0s0c_c647.ps1"
echo.
pause
"""

README = """S0c laptop measurement (C647, Infrastructure #258, 28.11.)
Double-click 'START HERE - S0c measure.bat' with no Driver game running and the charger plugged in, then leave the laptop
alone. It is silent; this window shows the progress and says DONE at the end. If the charger is not plugged in, the
window asks for it and waits a few minutes, then starts anyway.
It uses the probe files you already have (Driver Probe Tests\\%s), copies them to a local folder on this laptop and runs
the game 15 times: 3 x Chicago as you play, with the non-blocking present fix, on the Intel graphics, Havana police
chases, Max Quality, three rows as a ~2015 laptop (2 cores, processor limited to 50 %% for that row only, then restored),
and 3 more Havana police chases. Before and during every row it also records what else the laptop is doing (charger,
battery, power mode, processor speed, the busiest background programs such as OneDrive, Windows Update or the virus
scanner). A row that looks disturbed is run once more by itself. Nothing on the laptop is changed except the processor
limit during rows 11 and 12, which is always put back.
Results: s0c_c647_*.json + s0_logs in this folder (OneDrive brings them to the PC).
Own memory cards; your saves and the probe folder are not touched.
Probe exe md5 %s; settings and Mods as in your %s folder (Vulkan 2x).
"""

if __name__ == "__main__":
    main()
