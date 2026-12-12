"""C647 / C809 S0f laptop measurement for probe 76 (Infrastructure #346, 08.12.; = #329's s0e_publish.py): stage or publish
'<Desktop>/Driver S0f (probe 76)'. A SMALL package: the game files AND the exe come from the laptop's own copy of the probe
(Driver Probe Tests/<probe>, read only, exe md5 checked by the script at the start), so this folder holds only s0f_measure.ps1 +
s0f_watch.ps1, a probe fixpaths.ps1 (disc root from S0_DISC_ROOT), s0_env.txt (the probe's run_env as is), s0f_probe.txt,
the user's settings.toml + mods/state.toml + hashed oc_host files from the folder he last played on the laptop (default
'd2 cities 73', = S0e: Vulkan 4x, FXAA, nearest, 1280, Uncap + Extra draw + Max Quality), 'START HERE - S0f measure.bat',
VERSION.txt. The probe entry comes from probes.json ('d2 cities 76', exe f7765db1). Never touches the probe folders, saves, the
dev / release builds, the playable copy or other S0 folders (S0e stays as it is).
Usage: python s0f_publish.py [--probe 'd2 cities 76'] [--entry JSON] [--user-probe 'd2 cities 73'] [--dest DIR] [--dry-run]"""
import argparse, re, shutil, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parents[3]
sys.path.insert(0, str(APP / "driver_personal"))
import publish_playable as pp  # noqa: E402

NAME = "Driver S0f (probe 76)"
PROBE = "d2 cities 76"
ENTRY = APP / "devtest" / "infra339" / "probe76.json"
FIXPATHS_FROM = "d2 cities 75"   # a published probe folder whose fixpaths.ps1 is used while the probe-76 folder does not exist yet
USER_PROBE = "d2 cities 73"
ROWS, SECS, WARM = 8, 60, 10


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--probe", default=PROBE)
    ap.add_argument("--user-probe", default=USER_PROBE)
    ap.add_argument("--entry", default=str(ENTRY), help="probe entry JSON when probes.json has no such probe yet")
    ap.add_argument("--dest", help="publish here instead of <Desktop>/%s (desktop test)" % NAME)
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()
    desk = pp.desktop()
    pdir = desk / pp.PROBE_ROOT_NAME / a.probe
    import json
    entry = pp.all_probes().get(a.probe)
    src = "probes.json"
    if entry is None:
        entry, src = json.loads(Path(a.entry).read_text(encoding="utf-8-sig")), a.entry
    if not entry.get("exe_md5"):
        raise SystemExit("probe entry (%s) has no exe_md5 pin" % src)
    if (pdir / "Driver_Recompiled.exe").exists():
        pmd5 = pp._md5(pdir / "Driver_Recompiled.exe")
        if pmd5 != entry["exe_md5"]:
            raise SystemExit("probe folder exe %s != entry (%s) %s" % (pmd5, src, entry["exe_md5"]))
        fxdir = pdir
    else:
        pmd5 = entry["exe_md5"]
        fxdir = desk / pp.PROBE_ROOT_NAME / FIXPATHS_FROM
        print("note: %s is not published yet; the laptop checks its exe against the pin %s at the start" % (pdir, pmd5))
    final = Path(a.dest) if a.dest else desk / NAME
    if pp.running_from(final):
        raise SystemExit("a game runs from %s; not publishing" % final)
    if final.exists():
        for keep in ("s0_logs", "S0 done.txt"):
            if (final / keep).exists():
                raise SystemExit("%s has results (%s): copy them first" % (final, keep))
    stage = Path(tempfile.mkdtemp(prefix="s0f_stage_")) / NAME
    stage.mkdir(parents=True)
    try:
        for f in ("s0f_measure.ps1", "s0f_watch.ps1"):
            shutil.copy2(HERE / f, stage / f)
        fx = (fxdir / "fixpaths.ps1").read_text(encoding="utf-8")
        old = r"$dw = (Split-Path -Parent $here) -replace '\\', '/'"
        assert old in fx, "fixpaths: disc root line not found"
        (stage / "fixpaths.ps1").write_text(fx.replace(old, "$dw = $(if ($env:S0_DISC_ROOT) { $env:S0_DISC_ROOT } else { Join-Path (Split-Path "
                                                        "-Parent $here) '%s' }) -replace '\\\\', '/'" % pp.PROBE_ROOT_NAME)
                                            # newer fixpaths (game.toml discs list) look for _disc beside the folder: use the disc root
                                            .replace("$dd = Join-Path (Split-Path -Parent $here) '_disc'", "$dd = Join-Path $dw '_disc'"),
                                            encoding="utf-8")
        assert "$dd = Join-Path $dw '_disc'" in (stage / "fixpaths.ps1").read_text(encoding="utf-8"), "fixpaths: _disc line not found"
        renv = dict(entry.get("run_env", {}))
        for k, v in renv.items():   # no PC paths / names in the package
            assert not any(s in str(v) for s in (":/", ":\\", "Users", "recomps")), (k, v)
        (stage / "s0_env.txt").write_text("".join("%s=%s\n" % kv for kv in sorted(renv.items())), encoding="ascii")
        udir = desk / pp.PROBE_ROOT_NAME / a.user_probe
        st = (udir / "settings.toml").read_text(encoding="utf-8")
        st = re.sub(r'[A-Za-z]:/[^"\n]*?/%s/' % re.escape(pp.PROBE_ROOT_NAME), "X:/%s/" % pp.PROBE_ROOT_NAME, st)
        st = re.sub(r'(?m)^p1_device\s*=.*\n', "", st)
        for key in ("renderer", "supersampling", "antialiasing", "texture_filtering", "window_width"):
            assert re.search(r"(?m)^%s\s*=" % key, st), "user settings.toml lacks " + key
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
        (stage / "s0f_probe.txt").write_text("%s\n%s\n" % (a.probe, pmd5), encoding="ascii")
        (stage / "START HERE - S0f measure.bat").write_text(BAT.replace("\n", "\r\n"), encoding="ascii")
        vals = dict(re.findall(r'(?m)^(renderer|supersampling|antialiasing)\s*=\s*"?([^"\n]*?)"?\s*$', st))
        (stage / "VERSION.txt").write_text(README % dict(probe=a.probe, md5=pmd5, user=a.user_probe, rows=ROWS, secs=SECS,
                                                         r=vals.get("renderer"), ss=vals.get("supersampling"),
                                                         aa=vals.get("antialiasing")), encoding="utf-8")
        if a.dry_run:
            print("dry run: staged", stage, sorted(p.name for p in stage.iterdir()))
            return
        if final.exists():
            shutil.rmtree(final)
        shutil.move(str(stage), str(final))
        if not a.dest:
            pp.pin_folder(final)
        print("s0f published:", final, "probe exe", pmd5, "run_env", len(renv), "user settings", vals)
    finally:
        shutil.rmtree(stage.parent, ignore_errors=True)


BAT = """@echo off
title Driver S0f measurement (probe 76) - please don't close this window
rem Laptop measurement for probe 76 (Infrastructure #346). Close every Driver game, plug in the charger, double-click this.
rem Fully automatic: 8 rows x 60 s of measuring. The game opens and closes by itself, goes through the menus and drives on
rem its own (no sound). At the end this window says DONE; the results stay in this folder.
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0s0f_measure.ps1"
echo.
pause
"""

README = """S0f laptop measurement (probe 76, Infrastructure #346, 08.12.)
What to do: make sure 'Driver Probe Tests\\%(probe)s' has finished syncing, plug in the charger, close every Driver game,
double-click 'START HERE - S0f measure.bat', leave the laptop alone until the window says DONE. Nothing to click in between;
it is silent. Without the charger the window asks for it and waits a few minutes, then starts anyway.
If you can, start it at the laptop itself and close Chrome Remote Desktop meanwhile: in S0e the remote session used 2-3
processor cores and made every row count as 'disturbed' (each was run twice).
It uses the probe files you already have (Driver Probe Tests\\%(probe)s), copies them to a local folder on this laptop and
runs the game %(rows)d times (%(rows)d rows x %(secs)d s of measuring) with your own settings as you played on this laptop
(%(r)s, supersampling %(ss)s, FXAA %(aa)s, Uncap, Extra draw, Max Quality; from your '%(user)s' folder, as in S0e):
  1     Havana police chase with everything of probe 76
  2     the same chase without the new speed-up of probe 76 (rewritten city code at full speed)
  3-6   the same chase with one older part switched off each time: the text table speed-up, the PGXP speed-up,
        the road-line fix, the far-car picture fix
  7     Chicago day drive
  8     the Havana chase once more (to see how much the numbers wander by themselves)
Before and during every row it also records what else the laptop is doing (charger, battery, power mode, processor speed,
busy background programs). A row that looks disturbed is run once more by itself.
Results: 'S0f results <time>.txt' (table) + s0f_*.json + s0_logs in this folder; leave them here, OneDrive brings them to
the PC. Own memory cards; your saves and the probe folders are not touched; nothing is downloaded or installed.
Probe exe md5 %(md5)s.
"""

if __name__ == "__main__":
    main()
