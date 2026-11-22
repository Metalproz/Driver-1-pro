"""probes.py - keep the user's probe shortcuts in sync with probes.json.

    python driver_personal/probes.py sync     desktop: create "Driver (probe - NAME)" for every probe in
                                              probes.json, remove every other "Driver (probe - *)" shortcut
    python driver_personal/probes.py sync --only NAME
                                              publish only probe NAME; every other probe folder stays untouched
    python driver_personal/probes.py pin NAME record NAME's build exe md5 as "exe_md5" in probes.json
    python driver_personal/probes.py retire NAME
                                              retire ONE probe (C413): back up its snapshots / saves / settings /
                                              Mods state, remove its folder + bat, entry -> runner/retired_probes.json
    python driver_personal/probes.py list     show the current probes
    python driver_personal/probes.py verify NAME
                                              read-only staging check of NAME (#202): files, exe pin, run_env names in
                                              the exe, no test aids, quick-city-select off; exit 0 = PASS

C402 (#133, 13.11.): a probe folder is never overwritten with a different exe. "exe_md5" in a probes.json entry pins the
exe it was published with: if its build now has another exe, sync refuses that probe (folder untouched). Without a pin,
an existing folder whose exe differs from the build's is refused too. A folder whose entry was removed is deleted, but
its saves / settings / Mods state are copied to app/dev/probe_saves_backup_auto first (snapshots to app/dev/dumps).
C413 (#139, 14.11.): a publish never overwrites the user files of an EXISTING probe folder (settings.toml, input.ini,
keybinds.ini, game_options.toml, mods/state.toml; saves were already guarded): they stay as carried / as the user left them.

A probe = the dev client's exe + a test level, started at a chosen spot (spotplay.py --lev).
The laptop copy gets the same probes from publish_playable.py (it reads probes.json too).
Optional "build": run that build's exe instead (e.g. "build-test" for an exe/plugin fix not yet
in build-dev); desktop only, the laptop copy mirrors build-dev and skips such probes.
"""
from __future__ import annotations

import json, os, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parent
CHI = HERE / "chicago"
PROBES = Path(os.environ.get("CHI_PROBES_FILE") or HERE / "probes.json")   # override: tests (C402)
PREFIX = "Driver (probe - "


def _pp():
    """publish_playable (shared helpers: bat_set, retire_probe_folder, write_probe_readme), imported on first use"""
    if str(HERE) not in sys.path:
        sys.path.insert(0, str(HERE))
    import publish_playable
    return publish_playable

BAT = ('@echo off\r\nrem PROBE "{name}": {what}\r\nrem = {exe} exe + {lev}. Separate test copy; the dev client is untouched.\r\n'
       'cd /d "%~dp0driver_personal\\chicago\\devtools"\r\n{env}'
       'if "%~1"=="" (python spotplay.py --lev {lev}) else (python spotplay.py %1 --lev {lev})\r\npause\r\n')


def load() -> dict:
    data = json.loads(PROBES.read_text(encoding="utf-8"))
    return {k: v for k, v in data.items() if not k.startswith("_")}


def desktop() -> Path:
    """C519 (#178): publish_playable's (CREATE_NO_WINDOW: no console pops up), not a second copy without it"""
    return _pp().desktop()


def make_lnk(lnk: Path, target: Path):
    ps = ("$ws = New-Object -ComObject WScript.Shell; $l = $ws.CreateShortcut('%s'); $l.TargetPath = '%s'; "
          "$l.WorkingDirectory = '%s'; $l.IconLocation = '%s,0'; $l.Save()"
          % (lnk, target, APP, APP / "build-dev" / "Driver_Recompiled.exe"))
    subprocess.run(["powershell", "-NoProfile", "-Command", ps], check=True, **_pp()._NOWIN)   # C519: no console


def sync(only: str | None = None):
    probes, desk = load(), desktop()
    want = {PREFIX + name + ")" for name in probes}
    if only is not None and only not in probes:
        raise SystemExit("sync --only %r: no such probe in %s" % (only, PROBES))
    for name, p in probes.items():
        if only is not None and name != only:
            continue
        if not (CHI / p["lev"]).exists():
            print("MISSING level for probe %r: %s (skipped)" % (name, p["lev"]))
            continue
        build = p.get("build", "build-dev")
        if not (APP / build / "Driver_Recompiled.exe").exists():
            print("MISSING exe for probe %r: %s (skipped)" % (name, build))
            continue
        env = "" if build == "build-dev" else _pp().bat_set("CHI_TEST_BUILD", build) + "\r\n"
        # runtime switches; C447 (#152): `set "K=V"` lines (values with & | > ^ survive)
        env += "".join(_pp().bat_set(k, v) + "\r\n" for k, v in sorted(p.get("run_env", {}).items()))
        bat = APP / (PREFIX + name + ").bat")
        bat.write_text(BAT.format(name=name, what=p.get("what", ""), lev=p["lev"], exe=build, env=env),
                       encoding="ascii", newline="")
        print("probe ok:", name, "->", p["lev"], "" if build == "build-dev" else "(%s exe)" % build)
    for f in (list(APP.glob(PREFIX + "*).bat")) + list(desk.glob(PREFIX + "*).lnk")) if only is None else []):
        if f.stem not in want or f.suffix == ".lnk":    # the desktop gets the "Driver Probe Tests" folder instead
            f.unlink()
            print("removed:", f.name)
    # user 2026-10-12: every probe as a self-contained copy in <Desktop>/Driver Probe Tests (OneDrive -> laptop)
    subprocess.run([sys.executable, str(HERE / "publish_playable.py"), "--probes"] + (["--only", only] if only else []),
                   check=True)


RETIRED = Path(os.environ.get("CHI_RETIRED_FILE") or CHI / "devtools" / "runner" / "retired_probes.json")   # override: tests


def retire(name: str):
    """C413 (#139, from #136's retire49.py): retire ONE probe without touching any other probe folder (a plain sync would
    re-publish the others). Refused while its exe runs. Steps: the user's snapshots -> app/dev/dumps, saves / settings /
    controls / Mods state -> app/dev/probe_saves_backup_auto (checked) -> folder + 'Driver (probe - NAME).bat' removed ->
    the probes.json entry moves to runner/retired_probes.json (probe_env(NAME) keeps working) -> folder README rewritten ->
    its stale package build removed."""
    import collections, shutil
    pp = _pp()
    d = json.loads(PROBES.read_text(encoding="utf-8"), object_pairs_hook=collections.OrderedDict)
    if name not in d:
        raise SystemExit("retire: no probe %r in %s" % (name, PROBES))
    root = pp.probe_root()
    old = root / name
    if old.exists() and pp.running_from(old):
        raise SystemExit("retire: probe %r is running from %s; nothing changed" % (name, old))
    if old.exists():                                        # C447 (#152): the one cleanup helper (as publish_probes)
        why = pp.retire_probe_folder(old)
        if why:
            raise SystemExit("retire: %s" % why)
    bat = APP / (PREFIX + name + ").bat")
    if bat.exists():
        bat.unlink()
        print("removed:", bat.name)
    e = d.pop(name)
    r = json.loads(RETIRED.read_text(encoding="utf-8"), object_pairs_hook=collections.OrderedDict) if RETIRED.exists() \
        else collections.OrderedDict()
    r[name] = e
    with open(RETIRED, "w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(r, indent=2, ensure_ascii=False) + "\n")
    with open(PROBES, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(json.dumps(d, indent=2, ensure_ascii=False) + "\n")
    print("entry %r moved to %s" % (name, RETIRED.name))
    if root.exists():
        pp.write_probe_readme(root, pp.all_probes())
    pk = pp.PROBE_PKG_BUILD / ("probe_" + "".join(c if c.isalnum() else "_" for c in name))
    if pk.exists():
        shutil.rmtree(pk, ignore_errors=True)
        print("removed stale probe package build:", pk.name, "| still there:", pk.exists())


def pin(name: str):
    """C402: store the md5 of NAME's build exe as its exe_md5 (do this when the probe is published)."""
    import collections
    d = json.loads(PROBES.read_text(encoding="utf-8"), object_pairs_hook=collections.OrderedDict)
    if name not in d:
        raise SystemExit("pin: no probe %r in %s" % (name, PROBES))
    exe = APP / d[name].get("build", "build-dev") / "Driver_Recompiled.exe"
    d[name]["exe_md5"] = _pp()._md5(exe)                   # C519 (#178): streamed + cached, the same helper as exe_guard
    with open(PROBES, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(json.dumps(d, indent=2, ensure_ascii=False) + "\n")
    print("pinned %r: exe_md5 %s (%s)" % (name, d[name]["exe_md5"], exe))


TEST_AIDS = ("CHI_C595_SHOVE", "CHI_C507U_F", "CHI_C139_SAY", "CHI_C590_MAXQ", "CHI_C590AMB_CAM", "CHI_C621_SNDLOG", "CHI_C621_CAM",
             "CHI_U2_TEST", "CHI_C548_NCW", "CHI_C601_DEBUG", "CHI_C615_HOLD", "CHI_C507_TEST", "CHI_C347_TEST")


def verify(name: str) -> bool:
    """#202 (probe 57): read-only staging check of ONE entry before a sync: level / night / file-valued env paths exist,
    the build exe exists and equals the exe_md5 pin, every run_env name is a string in that exe (a typo = a silent no-op),
    every env (package) name is read somewhere in driver_personal (python or C), no test aids / *_M margins / *_LOG, and the
    build's personal manifest offers no 'quick-city-select' that is on by default. Prints each finding; True = PASS."""
    import re
    d = load()
    if name not in d:
        raise SystemExit("verify: no probe %r in %s" % (name, PROBES))
    p, bad = d[name], []
    for k in ("lev", "night"):
        if p.get(k) and not (CHI / p[k]).exists():
            bad.append("%s missing: %s" % (k, p[k]))
    exe = APP / p.get("build", "build-dev") / "Driver_Recompiled.exe"
    if not exe.exists():
        bad.append("build exe missing: %s" % exe)
    else:
        md = _pp()._md5(exe)
        if p.get("exe_md5") != md:
            bad.append("exe_md5 pin %s != build exe %s (run: probes.py pin %r)" % (p.get("exe_md5"), md, name))
        blob = exe.read_bytes()
        miss = [k for k in p.get("run_env", {}) if (k.encode() + b"\0") not in blob]
        if miss:
            bad.append("run_env names not in the exe: %s" % miss)
    src = "".join(f.read_text(encoding="utf-8", errors="replace") for pat in ("**/*.py", "**/*.c", "**/*.cpp", "**/*.h")
                  for f in HERE.glob(pat) if "devtools" not in f.parts and "graphify-out" not in f.parts)
    miss = [k for k in p.get("env", {}) if ('"%s"' % k) not in src]
    if miss:
        bad.append("env names read nowhere in driver_personal: %s" % miss)
    for k, v in p.get("env", {}).items():
        if isinstance(v, str) and re.match(r"^[A-Za-z]:[/\\]", v) and not Path(v).exists():
            bad.append("env %s path missing: %s" % (k, v))
    allk = list(p.get("env", {})) + list(p.get("run_env", {}))
    aids = [k for k in allk if k in TEST_AIDS or k.endswith(("_M", "_LOG"))]
    if aids:
        bad.append("test aids in the entry: %s" % aids)
    pm = APP / p.get("build", "build-dev") / "mods" / "packages" / "driver.personal" / "1.0.0" / "manifest.toml"
    if pm.exists() and re.search(r'id = "quick-city-select"[^\[]*default_enabled = true', pm.read_text(encoding="utf-8")):
        bad.append("quick-city-select is on by default in %s" % pm)
    print("verify %r: lev %s, build %s, env %d, run_env %d" % (name, p.get("lev"), p.get("build", "build-dev"),
                                                             len(p.get("env", {})), len(p.get("run_env", {}))))
    for b in bad:
        print("  FAIL", b)
    print("PASS" if not bad else "FAIL (%d)" % len(bad))
    return not bad


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "list"
    if cmd == "verify":
        sys.exit(0 if verify(sys.argv[2]) else 1)
    if cmd == "sync":
        sync(sys.argv[sys.argv.index("--only") + 1] if "--only" in sys.argv else None)
    elif cmd == "pin":
        pin(sys.argv[2])
    elif cmd == "retire":
        retire(sys.argv[2])
    else:
        for name, p in load().items():
            print("%-14s %s%s  (%s)" % (name, p["lev"], " [%s]" % p["build"] if "build" in p else "", p.get("what", "")))
