"""publish_playable.py - publish the dev client (build-dev) as a self-contained folder on the
OneDrive desktop, so it syncs to the user's laptop and runs there exactly like at home:
dev mode, logs, F9 / L3+R3 snapshots, overlay, test-spot starts.

    python driver_personal/publish_playable.py            publish/update
    python driver_personal/publish_playable.py --dry-run  show how much would be copied
    pythonw driver_personal/publish_playable.py --if-changed   scheduled task: publish only when build-dev
        or the spot list changed and has been stable for 2 min; quiet otherwise; logs to WORKLOG.md

Folder contents: game exe + runtime folders, mods (Chicago package + the dev client's
features), disc image, retail BIOS, the user's settings/controls, and three launchers:
  Play Driver.bat    normal start (resets the Chicago start to downtown)
  Play at spot.bat   choose a test spot (spots.txt, precomputed here) as the Take a Ride start
  fixpaths.ps1       rewrites the absolute BIOS/disc/memcard paths to the folder's location
  warm.ps1           C391: run by every launcher first: 'Always keep on this device' + fetch online-only files once
Snapshots and logs go to <folder>/dev (dp_app_dir = exe folder) and sync back to the PC.
Saves live in <folder>/saves and are never overwritten by a publish. Dev files are not copied.
Personal use only: the disc image and BIOS are the user's own dumps.
"""
from __future__ import annotations

import datetime, json, os, shutil, stat, struct, subprocess, sys
from pathlib import Path

APP = Path(__file__).resolve().parent.parent
DEV = APP / "build-dev"
NAME = "Driver Chicago (playable)"
DEFAULT_START_D2 = (9216, 106496)          # pre-C156 start; spot_table() takes build_package's (Driver 2's Take a Drive)

RUNTIME_FILES = ["Driver_Recompiled.exe", "game.toml", "game_options.toml", "input.ini", "keybinds.ini",
                 "settings.toml", "psx_game_version.txt", "psxrecomp_exe_name-psx-runtime.txt",
                 "chi_s4.flag"]  # S4 switch (C81 era): mirror it when the source build has it
RUNTIME_DIRS = ["assets", "bios", "mods"]
# Option A (16.10.): the copies carry the ORIGINAL Driver 1 image under its own name (from the app's disc list,
# game.toml [game] discs[0]) + the patched exe; the laptop has no D:/recomps/games. The Driver 2 discs stay on the
# PC: the copies get the Chicago package already built from them, so their game.toml lists only disc 1.
sys.path.insert(0, str(APP / "driver_personal" / "chicago"))
import inputs as _inputs                                      # noqa: E402
D1_BIN = Path(_inputs.d1_image())
D1_CUE = D1_BIN.with_suffix(".cue")
DISC_SRC = [D1_BIN, D1_CUE, APP / "disc" / "SLUS_008.42", APP / "disc" / "SYSTEM.CNF"]
BIOS = APP / "psxrecomp" / "bios" / "SCPH1001.BIN"
SPOTS = APP / "driver_personal" / "chicago" / "devtools" / "spots.json"
# for a live-lookup chat on the laptop: debug client, command list, technical notes, roadmap
DEVTOOLS = [APP / "driver_personal" / "driver_dbg.py", APP / "psxrecomp" / "TCP_COMMANDS.md",
            APP / "driver_personal" / "chicago" / "NOTES.md", APP / "driver_personal" / "ROADMAP.md", SPOTS,
            APP / "driver_personal" / "chicago" / "NOTES_INDEX.md", APP / "driver_personal" / "chicago" / "NOTES_ARCHIVE.md"]
LAPTOP_CHAT = r"""# Live lookup on this PC (for a Claude chat opened in this folder)

This folder is a published copy of the user's Driver dev client (Chicago port, personal use).
The main project lives on the user's desktop PC (D:\recomps); its planning chat tracks
snapshots and logs from here (dev\dumps, dev\logs) after OneDrive syncs them.

- While the game runs, its debug server listens on 127.0.0.1:4370 (one JSON request per
  connection): `python devtools/driver_dbg.py frame | read ADDR N | watch ADDR N | snapshot`.
  Full command list: devtools/TCP_COMMANDS.md.
- Addresses, formats, known bugs and the ruled-out list: devtools/NOTES_INDEX.md (sections in NOTES.md / NOTES_ARCHIVE.md). Open issues: devtools/ROADMAP.md.
  Test spots: devtools/spots.json (Driver 2 coordinates) / spots.txt.
- F9 or L3+R3 saves a snapshot to dev/dumps/<time>/ (ram.bin, regs.json, screen.png, heartbeat.json).
  Summarize with short scripts; don't read whole dumps.
- Don't change files here except saves/ and dev/: the next publish from the PC overwrites everything else.
  Fixes are made on the desktop PC; write findings to dev/notes-from-laptop.md so the PC chats see them.
"""

FIXPATHS_PS1 = r'''# Rewrites the absolute paths in settings.toml / bios.cfg / disc.cfg to this folder.
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$fw = $here -replace '\\', '/'
Set-Content -Path (Join-Path $here 'bios.cfg') -Value "$here\bios\SCPH1001.BIN" -Encoding ascii
Set-Content -Path (Join-Path $here 'disc.cfg') -Value "$fw/disc/D1NAME.cue" -Encoding ascii
# game.toml: one disc (the original Driver 1 image here); the Driver 2 input discs stay on the PC
$gt = Join-Path $here 'game.toml'
if (Test-Path $gt) {
  $g = Get-Content $gt -Raw
  $g = $g -replace '(?m)^(disc_serials|boot_discs|prelaunch) *=.*\r?\n', ''
  $g = $g -replace '(?m)^# driver_personal \(Option A\).*\r?\n', ''
  $g = $g -replace '(?m)^discs? *=.*$', ('disc = "' + $fw + '/disc/D1NAME.cue"')
  [IO.File]::WriteAllText($gt, $g)
}
$st = Join-Path $here 'settings.toml'
if (Test-Path $st) {
  $t = Get-Content $st -Raw
  $t = $t -replace '(?m)^path = ".*SCPH1001\.BIN"', ('path = "' + $fw + '/bios/SCPH1001.BIN"')
  $t = $t -replace '(?m)^path = ".*(disc1|Wheelman)[^"]*"', ('path = "' + $fw + '/disc/D1NAME.bin"')
  $t = $t -replace '(?m)^dir(\s*)= ".*"', ('dir$1= "' + $fw + '/saves"')
  $t = $t -replace '(?m)^card1(\s*)= ".*"', ('card1$1= "' + $fw + '/saves/card1.mcd"')
  $t = $t -replace '(?m)^card2(\s*)= ".*"', ('card2$1= "' + $fw + '/saves/card2.mcd"')
  [IO.File]::WriteAllText($st, $t)
}
'''

SPOT_PS1 = r'''# Sets the Chicago start position (Take a Ride, Los Angeles = Chicago).
# Usage: spot.ps1 [name]   (no name: list the spots and ask; "default" = normal downtown start)
param([string]$name = "")
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$spots = @{}; $notes = @{}
foreach ($l in Get-Content (Join-Path $here 'spots.txt')) {
  $p = $l.Split('|')
  if ($p.Count -ge 3) { $spots[$p[0]] = $p[1]; $notes[$p[0]] = $p[2] }
}
if (-not $name) {
  $spots.Keys | Sort-Object | ForEach-Object { "{0,-14} {1}" -f $_, $notes[$_] }
  $name = Read-Host "spot name (Enter = default start)"
  if (-not $name) { $name = "default" }
}
if (-not $spots.ContainsKey($name)) { Write-Host "unknown spot: $name"; exit 1 }
$m = Join-Path $here 'mods\packages\driver.chicago\0.1.0\manifest.toml'
$lines = [IO.File]::ReadAllLines($m); $mark = $false
for ($i = 0; $i -lt $lines.Length; $i++) {
  if ($lines[$i] -like '*player start (opcode 0x13)*') { $mark = $true }
  elseif ($mark -and $lines[$i] -like 'replace = *') { $lines[$i] = 'replace = "' + $spots[$name] + '"'; $mark = $false }
}
[IO.File]::WriteAllLines($m, $lines)
# slot builds (Chicago = own city row): the start lives in chicago_slot.bin (8I 4i: LA x z, Chicago x z at +40)
$s = Join-Path $here 'mods\packages\driver.chicago\0.1.0\assets\chicago_slot.bin'
if (Test-Path $s) {
  $b = [IO.File]::ReadAllBytes($s); $v = $spots[$name].Split(' ')
  for ($k = 0; $k -lt 8; $k++) { $b[40 + $k] = [Convert]::ToByte($v[$k], 16) }
  [IO.File]::WriteAllBytes($s, $b)
  Write-Host "start set to: $name  (Take a Ride -> Chicago row)"
} else { Write-Host "start set to: $name  (Take a Ride -> Los Angeles = Chicago)" }
'''

# C391 (Infrastructure #148, 15.11.): on the laptop the game's FIRST open of a file in a OneDrive Desktop folder blocked for
# 4-31 s (Files On-Demand download and / or the virus scan of a cold file; NOTES '#147'). OneDrive's 'Always keep on this
# device' is per PC, so the publish pins the folder here (pin_folder) AND every launcher runs warm.ps1 before the game:
# it pins the folder (and the probes' shared _disc) on the playing PC, then reads once every game file OneDrive still
# keeps online-only (attribute check: cheap when everything is local). Nothing pops up; text only when it fetches.
WARM_PS1 = r"""# C391: keep this folder on this PC (OneDrive 'Always keep on this device') and fetch online-only game files once.
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$dirs = @($here)
$disc = Join-Path (Split-Path -Parent $here) '_disc'
if ((Split-Path -Leaf $here) -ne '_disc' -and (Test-Path $disc)) { $dirs += $disc }
foreach ($d in $dirs) {
  & attrib.exe +P -U "$d" 2>&1 | Out-Null
  & attrib.exe +P -U /S /D "$d\*" 2>&1 | Out-Null
}
# online-only placeholders: RECALL_ON_DATA_ACCESS 0x400000, RECALL_ON_OPEN 0x40000, OFFLINE 0x1000
$need = 0x400000 -bor 0x40000 -bor 0x1000
$game = @('mods', 'assets', 'bios', 'disc')
$files = @()
foreach ($d in $dirs) {
  $files += Get-ChildItem -LiteralPath $d -File -Force -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -in '.exe', '.toml', '.ini', '.bin', '.cue', '.42', '.cnf', '.flag' }
  $sub = if ($d -eq $here) { $game } else { @('.') }
  foreach ($s in $sub) {
    $p = Join-Path $d $s
    if ($s -ne '.' -and (Test-Path -LiteralPath $p)) { $files += Get-ChildItem -LiteralPath $p -Recurse -File -Force -ErrorAction SilentlyContinue }
  }
}
$cold = @($files | Where-Object { ([int64]$_.Attributes -band $need) -ne 0 })
if ($cold.Count -gt 0) {
  $mb = [math]::Round((($cold | Measure-Object Length -Sum).Sum) / 1MB)
  Write-Host "First start after an update: getting $($cold.Count) files ($mb MB) from OneDrive, please wait ..."
  $buf = New-Object byte[] 1048576
  foreach ($f in $cold) {
    try { $s = [IO.File]::OpenRead($f.FullName); while ($s.Read($buf, 0, $buf.Length) -gt 0) {}; $s.Close() } catch {}
  }
}
"""


def pin_folder(folder: Path, dry: bool = False) -> bool:
    """C391 (#148): mark a published folder tree 'Always keep on this device' (attrib +P -U; OneDrive then keeps every file
    local on this PC and downloads new ones at once). True when attrib accepted it. Harmless outside OneDrive."""
    if dry or not folder.is_dir():
        return False
    ok = True
    for args in (["attrib", "+P", "-U", str(folder)], ["attrib", "+P", "-U", "/S", "/D", str(folder / "*")]):
        r = subprocess.run(args, capture_output=True, text=True, **_NOWIN)
        if r.returncode != 0:
            ok = False
            print("WARNING: %s: %s" % (" ".join(args[:3]), (r.stdout + r.stderr).strip()[:200]))
    return ok


# every launcher first activates its Chicago package (dev client's or a probe's) from packages_store
USE_PKG = r'''robocopy "%~dp0packages_store\{slug}\driver.chicago" "%~dp0mods\packages\driver.chicago" /MIR /NJH /NJS /NFL /NDL /NP >nul
'''

PLAY_BAT = r'''@echo off
rem Driver with Chicago (dev client copy): normal downtown start. Dev mode: F9 snapshots -> dev\dumps
cd /d "%~dp0"
''' + USE_PKG.format(slug="dev") + r'''powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0spot.ps1" default
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0fixpaths.ps1"
if exist "%~dp0warm.ps1" powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0warm.ps1"
rem hold Tab = fast forward at 500 % (menus / loading screens)
if not defined PSX_FAST_FORWARD_SPEED set PSX_FAST_FORWARD_SPEED=5
start "" "%~dp0Driver_Recompiled.exe" --memcard-dir "%~dp0saves"
'''

SPOT_BAT_T = r'''@echo off
rem Driver with Chicago: {title}. Pick a test spot as the Take a Ride start (Los Angeles = Chicago), then play.
cd /d "%~dp0"
''' + USE_PKG + r'''powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0spot.ps1" %*
if errorlevel 1 (pause & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0fixpaths.ps1"
if exist "%~dp0warm.ps1" powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0warm.ps1"
rem hold Tab = fast forward at 500 % (menus / loading screens)
if not defined PSX_FAST_FORWARD_SPEED set PSX_FAST_FORWARD_SPEED=5
start "" "%~dp0Driver_Recompiled.exe" --memcard-dir "%~dp0saves"
'''
SPOT_BAT = SPOT_BAT_T.replace("{title}", "dev client copy").replace("{slug}", "dev")

PROBES_FILE = Path(os.environ.get("CHI_PROBES_FILE") or APP / "driver_personal" / "probes.json")   # override: tests
# R27 (user 16.10.): every probe made after these six carries all 3 discs ("discs": 3, the default); the six keep
# the old 1-disc copy (Driver 1 only) unless probes.json says otherwise.
LEGACY_ONE_DISC = {"city selector", "quay fix 2", "look test", "slopes preview", "minimap", "discs build"}
PROBE_PKG_BUILD = APP / "devtest" / "_probe_pkgs"
PROBE_ROOT_NAME = "Driver Probe Tests"   # user 2026-10-12: probes live in their own folder, never in the dev client copy

# a probe copy has its package installed directly (no packages_store)
PROBE_PLAY_BAT = PLAY_BAT.replace(USE_PKG.format(slug="dev"), "").replace("(dev client copy)", "(PROBE {name})")
PROBE_SPOT_BAT = SPOT_BAT_T.replace(USE_PKG, "")


def bat_set(k: str, v) -> str:
    """C447 (#152): one cmd `set "K=V"` line (no newline). The quotes keep & | < > ^ ( ) in V literal (unquoted, a value
    like 'a&b' ran 'b' as a command); % is doubled (a bat expands %X% even inside quotes). A '"' or a line break in V cannot
    be written safely: refused."""
    k, v = str(k), str(v)
    if any(c in k + v for c in '"\r\n') or not k or "=" in k:
        raise ValueError("run_env %r=%r cannot go into a bat set line" % (k, v))
    return 'set "%s=%s"' % (k.replace("%", "%%"), v.replace("%", "%%"))


def with_run_env(bat: str, run_env: dict) -> str:
    """probes.json "run_env" (runtime switches the game reads, e.g. CHI_C212=0): `set "K=V"` lines right after the bat's
    `cd /d` line, so a re-sync keeps them ("env" only feeds the package build)."""
    if not run_env:
        return bat
    lines = "".join(bat_set(k, v) + "\n" for k, v in sorted(run_env.items()))
    head, sep, rest = bat.partition('cd /d "%~dp0"\n')
    return head + sep + lines + rest if sep else lines + bat


PROBE_START_LINE = 'start "" "%~dp0Driver_Recompiled.exe" --memcard-dir "%~dp0saves"\n'


def extra_bat(name: str, run_env: dict, extra: dict) -> str:
    """#218 (probe 60, C653): an extra probe start bat = 'Play probe.bat' + run_env + the entry's switches. A reserved key
    "_restore" (comma list of files in the probe folder, e.g. "settings.toml,game.toml,bios.cfg") makes the bat read-only
    for the probe: the files are saved to _restore_backup before the start, the game runs with start /wait, and the saved
    files are put back after it closes (a backup left by an interrupted run is put back first, before a new one is taken)."""
    env = {k: v for k, v in extra.items() if not k.startswith("_")}
    bat = with_run_env(PROBE_PLAY_BAT.replace("{name}", name), dict(run_env, **env))
    files = [f.strip() for f in extra.get("_restore", "").split(",") if f.strip()]
    if not files:
        return bat
    assert PROBE_START_LINE in bat, "probe bat start line not found"
    for f in files:
        assert f and all(c.isalnum() or c in "_.-" for c in f), f
    bk = '"%~dp0_restore_backup\\'
    put_back = "".join('if exist %s%s" copy /y %s%s" "%%~dp0%s" >nul\n' % (bk, f, bk, f, f) for f in files)
    wrap = ("rem the files this start may change are saved here and put back when the game closes (probe stays as it was)\n"
            + put_back
            + 'if not exist "%~dp0_restore_backup" mkdir "%~dp0_restore_backup"\n'
            + "".join('if exist "%%~dp0%s" copy /y "%%~dp0%s" %s%s" >nul\n' % (f, f, bk, f) for f in files)
            + PROBE_START_LINE.replace('start ""', 'start "" /wait')
            + put_back
            + 'rmdir /s /q "%~dp0_restore_backup"\n')
    return bat.replace(PROBE_START_LINE, wrap)


# Ship of probe 44 (Infrastructure #70, 08.11.): the dev client's runtime switches (probes.json run_env of the approved probe)
# live in build-dev's launcher "Driver (dev client).bat" as `set CHI_...=...` lines (the desktop shortcut runs that bat);
# the playable copy's launchers get the same lines, so the laptop plays exactly like the dev client.
DEV_BAT = APP / "Driver (dev client).bat"


def dev_run_env() -> dict:
    """`set CHI_K=V` / `set "CHI_K=V"` (and PSX_*, C519) lines of the dev client's bat (runtime switches the game reads by getenv); {}
    without the bat. C447 (#152): the quoted form (what with_run_env writes now) is read too, %% back to %."""
    if not DEV_BAT.exists():
        return {}
    return parse_bat_sets(DEV_BAT.read_text(encoding="ascii", errors="replace"))


def parse_bat_sets(text: str) -> dict:
    """CHI_* / PSX_* switches of `set K=V` and `set "K=V"` lines (C447 #152; quoted: everything up to the last quote).
    C519 (#178): PSX_* too (runtime switches such as probe 54's PSX_C473_HOSTSTALL=1 were dropped from the playable
    launchers once a probe's run_env reached the dev client's bat). Only lines that start with `set` count, so the
    launchers' own `if not defined PSX_FAST_FORWARD_SPEED set ...` line is not a switch."""
    import re
    out = {}
    for q, k, v in re.findall(r'(?mi)^[ \t]*set[ \t]+("?)((?:CHI|PSX)_[A-Z0-9_]+)=([^\r\n]*?)[ \t]*\r?$', text):
        if q:
            if not v.endswith('"'):
                continue                                     # malformed quoted line: not a switch we wrote
            v = v[:-1].replace("%%", "%")
        out[k] = v
    return out
# the probes share one disc image in '<root>/_disc' (747 MB) instead of one per probe
PROBE_FIXPATHS_PS1 = (FIXPATHS_PS1
    .replace(r"$fw = $here -replace '\\', '/'",
             r"$fw = $here -replace '\\', '/'" + "\n" + r"$dw = (Split-Path -Parent $here) -replace '\\', '/'")
    .replace(r'"$fw/disc/D1NAME.cue"', r'"$dw/_disc/D1NAME.cue"')
    .replace(r"""('disc = "' + $fw + '/disc/D1NAME.cue"')""", r"""('disc = "' + $dw + '/_disc/D1NAME.cue"')""")
    .replace(r"""('path = "' + $fw + '/disc/D1NAME.bin"')""", r"""('path = "' + $dw + '/_disc/D1NAME.bin"')"""))
FIXPATHS_PS1 = FIXPATHS_PS1.replace("D1NAME", D1_BIN.stem)
PROBE_FIXPATHS_PS1 = PROBE_FIXPATHS_PS1.replace("D1NAME", D1_BIN.stem)
# 3-disc probes (R27): the game.toml keeps the roster (D1 + Driver 2 disc 1 + 2, all from <root>/_disc; disc_serials,
# boot_discs = 1 and require_discs = 3 are written at publish time), only the paths are rewritten here
D2_STEMS = [Path(_inputs.disc_path(k, required=False) or "missing").stem for k in ("d2_disc1", "d2_disc2")]
PROBE3_FIXPATHS_PS1 = (PROBE_FIXPATHS_PS1
    .replace(r"""  $g = $g -replace '(?m)^(disc_serials|boot_discs|prelaunch) *=.*\r?\n', ''""",
             r"""  $g = $g -replace '(?m)^prelaunch *=.*\r?\n', ''""")
    .replace(r"""  $g = $g -replace '(?m)^# driver_personal \(Option A\).*\r?\n', ''""" + "\n", "")
    .replace(r"""('disc = "' + $dw + '/_disc/%s.cue"')""" % D1_BIN.stem,
             r"""('discs = ["' + $dw + '/_disc/%s.cue", "' + $dw + '/_disc/%s.cue", "' + $dw + '/_disc/%s.cue"]')""" % (D1_BIN.stem, D2_STEMS[0], D2_STEMS[1])))
# C727 (Infrastructure #270 29.11., user probe 65: 'the probes have the optional discs, they should be ticked'): the probe
# roster also lists the optional bonus discs (Euro Demo 43, beta V4.11, Euro Demo 44) that this PC has registered; their
# images go to the shared <root>/_disc like the Driver 2 discs. fixpaths.ps1 no longer writes a fixed 3-disc line: every
# roster entry whose file name is in <root>/_disc is pointed there, any other entry (a disc the player picked in the
# launcher) stays as it is; disc_serials is left alone (written at publish time / by the launcher).
PROBE3_FIXPATHS_PS1 = PROBE3_FIXPATHS_PS1.replace(
    r"""  $g = $g -replace '(?m)^discs? *=.*$', ('discs = [""",
    r"""  $dd = Join-Path (Split-Path -Parent $here) '_disc'
  $m = [regex]::Match($g, '(?m)^discs *= *\[([^\r\n]*)\]')
  if ($m.Success) {
    $items = @([regex]::Matches($m.Groups[1].Value, '"([^"]*)"') | ForEach-Object { $_.Groups[1].Value })
    $new = @($items | ForEach-Object { $n = Split-Path -Leaf $_; if (Test-Path -LiteralPath (Join-Path $dd $n)) { "$dw/_disc/$n" } else { $_ } })
    $line = 'discs = [' + (($new | ForEach-Object { '"' + $_ + '"' }) -join ', ') + ']'
    $g = [regex]::Replace($g, '(?m)^discs *=[^\r\n]*', [Text.RegularExpressions.MatchEvaluator]{ param($x) $line })
  } else {
  $g = $g -replace '(?m)^discs? *=.*$', ('discs = [""", 1)
assert "$m = [regex]::Match" in PROBE3_FIXPATHS_PS1
PROBE3_FIXPATHS_PS1 = PROBE3_FIXPATHS_PS1.replace(
    r"""Disc 2) (v1.1).cue"]')""" if False else r"""/_disc/%s.cue"]')""" % D2_STEMS[1],
    r"""/_disc/%s.cue"]')
  }""" % D2_STEMS[1], 1)
BONUS_KEYS = ("d1demo", "d1beta411", "d1demo44")      # C727: optional bonus discs (inputs.py PROFILES, optional=True)



def seed_settings(path: Path, seed: dict) -> None:
    """#262: set [video] keys of a freshly published probe settings.toml (renderer = "vulkan": the runtime's C225S probe
    falls back to OpenGL on a PC without Vulkan; geometry_correction / perspective_texturing = PGXP). Missing keys are added
    right after the [video] header."""
    import re
    t = path.read_bytes().decode("utf-8")          # keeps the file's own line ends
    nl = "\r\n" if "\r\n" in t else "\n"
    for k, v in seed.items():
        val = ("true" if v else "false") if isinstance(v, bool) else ('"%s"' % v if isinstance(v, str) else str(v))
        t, n = re.subn(r"(?m)^(%s\s*=\s*)[^\r\n]*" % re.escape(k), lambda m: m.group(1) + val, t, count=1)
        if not n:
            t = re.sub(r"(?m)^\[video\][^\r\n]*", lambda m: m.group(0) + nl + "%s = %s" % (k, val), t, count=1)
    path.write_text(t, encoding="utf-8", newline="")
    print("settings.toml seeded: %s" % ", ".join("%s=%s" % kv for kv in seed.items()))


def all_probes() -> dict:
    """Every current probe in probes.json: name -> slug, level, build folder, description."""
    if not PROBES_FILE.exists():
        return {}
    out = {}
    for name, p in json.loads(PROBES_FILE.read_text(encoding="utf-8")).items():
        if name.startswith("_"):
            continue
        lev = APP / "driver_personal" / "chicago" / p["lev"]
        if lev.exists():
            out[name] = {"slug": "probe_" + "".join(c if c.isalnum() else "_" for c in name), "lev": lev,
                         "build": APP / p.get("build", "build-dev"), "what": p.get("what", ""),
                         "slot": bool(p.get("slot")),   # slot = Chicago as its own Take a Ride row (CHI_SLOT=1)
                         "night": APP / "driver_personal" / "chicago" / p["night"] if p.get("night") else None,   # slot: night LEV (CHI_NIGHT)
                         "menu": p.get("menu"),   # slot: "pages" = two-page Take a Ride menu (CHI_MENU_PAGES=1)
                         # #262 (Strategy 28.11.): [video] keys written into a NEW probe folder's settings.toml (an existing
                         # folder keeps the user's, C413), e.g. {"renderer": "vulkan", "geometry_correction": true}
                         "settings_seed": dict(p.get("settings_seed", {}) or {}),
                         "env": {k: str(v) for k, v in p.get("env", {}).items()},   # extra package-build switches
                         # runtime switches read by the game (e.g. CHI_C212=0): `set K=V` lines in the probe bats
                         "run_env": {k: str(v) for k, v in p.get("run_env", {}).items()},
                         # #218 (probe 60, C653): optional extra start bats in the probe folder, file name -> extra
                         # switches on top of run_env (e.g. the first-run setup guide with CHI_C653_FRESH=1); absent = none
                         "extra_bats": {str(b): {k: str(v) for k, v in (e or {}).items()}
                                        for b, e in (p.get("extra_bats") or {}).items()},
                         # R27: 3 = the copy carries and requires all 3 discs (default for new probes); 1 = Driver 1 only
                         "discs": int(p.get("discs", 1 if name in LEGACY_ONE_DISC else 3)),
                         # C402 (#133): the exe this probe was published with; sync never overwrites it with another
                         "exe_md5": str(p.get("exe_md5") or "").lower()}
    return out


MD5_CACHE = PROBE_PKG_BUILD / "md5_cache.json"   # C519 (#178): path + size + mtime_ns -> md5 (like C225S_CACHE)
_md5_mem: dict = {}


def _md5(f: Path) -> str:
    """md5 of a file, streamed in 4 MB chunks. C519 (#178): cached per path + size + mtime_ns (in memory and in MD5_CACHE,
    one entry per path), so a sync no longer hashes every 40 MB probe / build exe twice per probe."""
    import hashlib
    st = Path(f).stat()                                       # a missing file raises, as before
    key = "%s|%d|%d" % (str(Path(f).resolve()).lower(), st.st_size, st.st_mtime_ns)
    if key in _md5_mem:
        return _md5_mem[key]
    try:
        disk = json.loads(MD5_CACHE.read_text(encoding="utf-8")) if MD5_CACHE.exists() else {}
    except (OSError, ValueError):
        disk = {}
    if isinstance(disk.get(key), str) and len(disk[key]) == 32:
        _md5_mem[key] = disk[key]
        return disk[key]
    h = hashlib.md5()
    with open(f, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 22), b""):
            h.update(chunk)
    _md5_mem[key] = h.hexdigest()
    disk = {k: v for k, v in disk.items() if not k.startswith(key.split("|")[0] + "|")}   # one entry per path
    disk[key] = _md5_mem[key]
    try:
        MD5_CACHE.parent.mkdir(parents=True, exist_ok=True)
        MD5_CACHE.write_text(json.dumps(disk, indent=0, sort_keys=True), encoding="utf-8")
    except OSError:
        pass                                                  # the cache is only a speed-up
    return _md5_mem[key]


def exe_guard(name: str, p: dict, exe_dir: Path, dest: Path) -> str | None:
    """C402 (#133): None = publishing this probe is safe; else the reason it is refused (folder left untouched).
    - pinned (probes.json exe_md5, full md5 or >= 8-hex prefix): the build's exe must still be that exe;
    - not pinned: an existing folder whose exe differs from the build's is never overwritten (pin to allow)."""
    src = _md5(exe_dir / "Driver_Recompiled.exe")
    pin = p.get("exe_md5") or ""
    cur = _md5(dest / "Driver_Recompiled.exe") if (dest / "Driver_Recompiled.exe").exists() else None
    if pin and (len(pin) < 8 or not src.startswith(pin)):
        return ("REFUSED probe %r: pinned to exe %s, but %s now has %s; folder untouched (publish a new probe entry, or "
                "change its exe_md5 on purpose)" % (name, pin, exe_dir.name, src[:8]))
    if cur and cur != src and not pin:
        return ("REFUSED probe %r: its published exe %s differs from %s's %s and the entry has no exe_md5 pin; folder "
                "untouched (set \"exe_md5\": \"%s\" to replace it on purpose)" % (name, cur[:8], exe_dir.name, src[:8], src))
    return None


def package_guard(name: str, exe_dir: Path) -> str | None:
    """C447 (#152): a probe build brings ALL its mod packages itself (build-dev's are skipped when exe_dir != DEV, C225),
    so a build folder without mods/packages/driver.personal would publish a copy without driver.personal (Driver 1 Pro,
    skip intro, unlock all ...). None = fine; else the refusal (folder untouched, the run fails at the end)."""
    pkgs = exe_dir / "mods" / "packages"
    if not any(pkgs.glob("driver.personal/*/manifest.toml")):
        return ("REFUSED probe %r: build %s has no %s; folder untouched (install the mod packages into the build, e.g. "
                "copy build-dev's mods/packages without driver.chicago)" % (name, exe_dir, pkgs / "driver.personal"))
    return None


# C413 (#139): the user's own files in a probe folder. Once a probe folder exists, a publish (plain sync or --only) never
# overwrites them: they were carried from the previous probe or changed by the user (saves are guarded separately).
PROBE_USER_FILES = ("settings.toml", "input.ini", "keybinds.ini", "game_options.toml", "mods/state.toml")


PROBE_BACKUP_FILES = PROBE_USER_FILES + ("saves",)     # C447 (#152): what a leaving probe folder's backup carries


def probe_root() -> Path:
    """'<Desktop>/Driver Probe Tests' (CHI_PROBE_ROOT overrides: tests)"""
    return Path(os.environ["CHI_PROBE_ROOT"]) if os.environ.get("CHI_PROBE_ROOT") else desktop() / PROBE_ROOT_NAME


def _user_files(old: Path) -> list:
    out = []
    for rel in PROBE_BACKUP_FILES:
        src = old / rel
        out += sorted(f for f in src.rglob("*") if f.is_file()) if src.is_dir() else [src] if src.is_file() else []
    return out


def _backup_probe_user_data(old: Path) -> Path | None:
    """C402 (#133): before a retired probe folder is removed, its user data (saves, settings, controls, Mods state =
    PROBE_BACKUP_FILES) is copied to app/dev/probe_saves_backup_auto/<name>_<time> (snapshots are kept separately).
    Returns the backup folder (None: nothing to back up)."""
    bk = APP / "dev" / "probe_saves_backup_auto" / ("%s_%s" % (old.name.replace(" ", "_"),
                                                              datetime.datetime.now().strftime("%Y%m%d_%H%M%S")))
    files = _user_files(old)
    for f in files:
        (bk / f.relative_to(old)).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(f, bk / f.relative_to(old))
    if files:
        print("kept user data of %s: %d files -> %s" % (old.name, len(files), bk))
    return bk if files else None


def retire_probe_folder(old: Path) -> str | None:
    """C447 (#152): the ONE cleanup for a probe folder that leaves (publish_probes: entry no longer in probes.json;
    probes.py retire NAME). The caller has checked that its exe is not running. The user's snapshots -> app/dev/dumps/
    probe_<name>_<snap>; user data backed up (_backup_probe_user_data) and compared file by file BEFORE anything is
    removed; then the folder goes (OneDrive's empty dirs too). None = done; else why the folder was kept."""
    dumps = old / "dev" / "dumps"                            # the user's snapshots survive the probe
    for snap in (sorted(dumps.iterdir()) if dumps.exists() else []):
        keep = APP / "dev" / "dumps" / ("probe_%s_%s" % (old.name.replace(" ", "_"), snap.name))
        if snap.is_dir() and not keep.exists():
            shutil.copytree(snap, keep)
            print("kept user snapshot:", keep.name)
    bk = _backup_probe_user_data(old)
    for f in _user_files(old):                               # verify the backup before anything is removed
        b = bk / f.relative_to(old) if bk else None
        if b is None or not b.is_file() or b.read_bytes() != f.read_bytes():
            return "backup of %s incomplete (%s); folder kept" % (old.name, f)
    shutil.rmtree(old, ignore_errors=True)
    for dp, dns, fns in os.walk(old, topdown=False):         # OneDrive can leave empty dirs behind
        if not fns:
            try:
                os.rmdir(dp)
            except OSError:
                pass
    print("removed probe folder:", old, "| still there:", old.exists())
    return None


def write_probe_readme(root: Path, plist: dict) -> None:
    (root / "README.txt").write_text(
        "Probe tests: test levels / test builds that are NOT in the dev client yet. One folder per probe,\n"
        "each self-contained (own exe, own saves). Use 'Play probe at spot.bat' inside a folder.\n\n" +
        "".join("- %s: %s\n" % (n, p["what"]) for n, p in plist.items()), encoding="utf-8")


def probes() -> dict:
    return {}                                   # the dev client copy carries no probes any more (see publish_probes)


def copy_tree(src: Path, dst: Path, dry: bool) -> int:
    n = 0
    for f in src.rglob("*"):
        if f.is_file():
            n += copy_file(f, dst / f.relative_to(src), dry)
    return n


def copy_d2_discs(disc_dir: Path, dry: bool) -> int:
    """R27: both Driver 2 images (.bin + .cue, original names) into the probes' shared _disc, only when missing or
    changed (size / time); a fresh copy is checked against the known dump md5."""
    import hashlib
    n = 0
    for key in ("d2_disc1", "d2_disc2"):
        cue = Path(_inputs.disc_path(key))
        cue = cue if cue.suffix.lower() == ".cue" else cue.with_suffix(".cue")
        binf = cue.with_suffix(".bin")
        for src in (binf, cue):
            c = copy_file(src, disc_dir / src.name, dry)
            n += c
            if c and src is binf and not dry:
                h = hashlib.md5()
                with open(disc_dir / src.name, "rb") as f:
                    for chunk in iter(lambda: f.read(1 << 22), b""):
                        h.update(chunk)
                if h.hexdigest() != _inputs.PROFILES[key]["image_md5"]:
                    raise SystemExit("%s: copy differs from the known dump (md5 %s)" % (disc_dir / src.name, h.hexdigest()))
    return n


def bonus_disc_files(key: str) -> list:
    """C727: the optional bonus disc `key` registered on this PC -> [cue, every file its FILE lines name] (empty: not here)."""
    import re
    p = _inputs.disc_path(key, required=False)
    if not p:
        return []
    cue = Path(p) if Path(p).suffix.lower() == ".cue" else Path(p).with_suffix(".cue")
    if not cue.exists():
        return []
    files = [cue] + [cue.parent / n for n in re.findall(r'(?mi)^\s*FILE\s+"([^"]+)"', cue.read_text(encoding="latin-1"))]
    return files if all(f.exists() for f in files) else []


def copy_bonus_discs(disc_dir: Path, dry: bool) -> int:
    """C727: the bonus disc images this PC has registered into the probes' shared _disc (only when missing or changed;
    read-only sources in D:/recomps/games; the Driver 2 discs' rule R27). Never into a GitHub-bound path."""
    n = 0
    for key in BONUS_KEYS:
        for src in bonus_disc_files(key):
            n += copy_file(src, disc_dir / src.name, dry)
    return n


def three_disc_game_toml(path: Path) -> None:
    """R27: the copy's game.toml lists all 3 discs (paths set by fixpaths.ps1), requires them, never pre-builds.
    C727: + the optional bonus discs this PC has (copy_bonus_discs put them in _disc); never required."""
    reg = {"d1": "_disc/%s.cue" % D1_BIN.stem, "d2_disc1": "_disc/%s.cue" % D2_STEMS[0], "d2_disc2": "_disc/%s.cue" % D2_STEMS[1]}
    for key in BONUS_KEYS:
        f = bonus_disc_files(key)
        if f:
            reg[key] = "_disc/%s" % f[0].name
    _inputs.write_roster(str(path), reg)
    t = path.read_text(encoding="utf-8")
    nl = "\r\n" if "\r\n" in t else "\n"
    lines = [l for l in t.splitlines() if not l.strip().startswith(("prelaunch", "require_discs"))]
    i = next(k for k, l in enumerate(lines) if l.strip().startswith("boot_discs"))
    lines.insert(i + 1, "require_discs = 3   # R27: this copy refuses to start without all 3 discs")
    path.write_text(nl.join(lines) + nl, encoding="utf-8", newline="")


_NOWIN = {"creationflags": 0x08000000} if os.name == "nt" else {}   # CREATE_NO_WINDOW: nothing pops up (#133)


def desktop() -> Path:
    out = subprocess.run(["powershell", "-NoProfile", "-Command", "[Environment]::GetFolderPath('Desktop')"],
                         capture_output=True, text=True, **_NOWIN).stdout.strip()
    return Path(out)


def running_from(folder: Path) -> bool:
    out = subprocess.run(["powershell", "-NoProfile", "-Command",
                          "Get-CimInstance Win32_Process -Filter \"Name='Driver_Recompiled.exe'\" | "
                          "ForEach-Object { $_.ExecutablePath }"], capture_output=True, text=True, **_NOWIN).stdout
    return any(str(folder).lower() in line.lower() for line in out.splitlines())


def spot_table() -> str:
    """name|replace bytes|note per spot (Driver 1 start x, z as build_package.py writes them)."""
    sys.path.insert(0, str(APP / "driver_personal" / "chicago"))
    import worldscale
    hexb = lambda x, z: " ".join("%02x" % c for c in struct.pack("<ii", int(x), int(z)))
    # C156 (user 'd2 cities 9': Chicago day still started at the old downtown point): 'default' = the start build_package
    # writes (cityprofile.drive_start = Driver 2's Take a Drive start), not the pre-C156 constant
    import cityprofile
    start = tuple(cityprofile.drive_start(cityprofile.PROFILES["CHICAGO"])[0])
    rows = ["default|%s|normal start (Driver 2's Take a Drive)" % hexb(*worldscale.to_d1(*start))]
    for k, v in json.loads(SPOTS.read_text(encoding="utf-8")).items():
        note = " ".join(v.get("note", "").replace("|", "/").split())[:100]
        rows.append("%s|%s|%s" % (k, hexb(*worldscale.to_d1(*v["d2"])), note))
    return "\n".join(rows) + "\n"


def copy_file(src: Path, dst: Path, dry: bool) -> int:
    if dst.exists() and dst.stat().st_size == src.stat().st_size and dst.stat().st_mtime >= src.stat().st_mtime:
        return 0
    if not dry:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
    return src.stat().st_size


STAMP_NAME = ".published_from.txt"
STABLE_S = 120


def source_stamp() -> tuple[str, float]:
    """Fingerprint of what the copy depends on + the newest change time."""
    files = [DEV / "Driver_Recompiled.exe", DEV / "mods/state.toml", SPOTS, PROBES_FILE, DEV_BAT,
             *sorted((DEV / "mods/packages").rglob("manifest.toml")),
             *sorted((DEV / "mods/packages").rglob("*.lev")),
             *[p["lev"] for p in probes().values()]]
    files = [f for f in files if f.exists()]
    stamp = "\n".join("%s %d %d" % (f.relative_to(APP), f.stat().st_size, int(f.stat().st_mtime)) for f in files)
    return stamp, max(f.stat().st_mtime for f in files)


# user rule 17.10. (R30): quick-city-select is OFF in every published copy (the dev client's own state may differ)
OFF_FEATURES = ("quick-city-select",)


def prune_packages(dest: Path, src_pkgs: Path, dry: bool) -> None:
    """C225 / Q101 (Strategy 07.11.): remove package folders from a published copy's mods/packages that its source build no
    longer ships (C224 r2 cd-speed / bezel, Q101 pgxp / gpu-renderer). driver.chicago (the probe's / store package) stays.
    A state that still names a removed package is harmless (the resolver walks installed packages only)."""
    have = dest / "mods" / "packages"
    if not src_pkgs.exists() or not have.exists():
        return
    keep = {x.name for x in src_pkgs.iterdir() if x.is_dir()} | {"driver.chicago"}
    for x in have.iterdir():
        if x.is_dir() and x.name not in keep:
            print("prune package %s (not in %s)" % (x.name, src_pkgs))
            if not dry:
                def _retry(func, path, _exc):                 # OneDrive marks files read-only: clear the flag, retry once
                    os.chmod(path, stat.S_IWRITE)
                    func(path)
                try:
                    shutil.rmtree(x, onerror=_retry)
                except OSError as e:
                    print("WARNING: could not prune %s: %s" % (x, e))
                if x.exists():
                    print("WARNING: %s is still there - remove it by hand (game or OneDrive holding it?)" % x)


def force_off(state_path: Path) -> None:
    """Disable the OFF_FEATURES in a published mods/state.toml."""
    if not state_path.exists():
        return
    t = state_path.read_text(encoding="utf-8")
    for f in OFF_FEATURES:
        t = t.replace('id = "%s"\nenabled = true' % f, 'id = "%s"\nenabled = false' % f)
    t = migrate_uncap(t)
    t = migrate_c224(t, state_path.parent.parent / "settings.toml")
    t = migrate_c225s(t, state_path.parent.parent / "settings.toml", state_path.parent.parent / "Driver_Recompiled.exe")
    if t != state_path.read_text(encoding="utf-8"):     # C413: no rewrite of an unchanged (user) state
        state_path.write_text(t, encoding="utf-8")


C225S_CACHE = PROBE_PKG_BUILD / "c225s_marker_cache.json"   # C447 (#152): exe path + size + mtime -> marker found
_c225s_mem: dict = {}


def exe_has_c225s(exe: Path) -> bool:
    """True when the exe contains the string CHI_C225S (Settings' Vulkan). C447 (#152): the answer is cached per path +
    size + mtime_ns (in memory and in C225S_CACHE), so a publish no longer reads every 40 MB exe again; the scan streams
    the file in 4 MB chunks (overlap = marker length - 1) instead of reading it whole."""
    try:
        st = exe.stat()
    except OSError:
        return False
    key = "%s|%d|%d" % (str(exe.resolve()).lower(), st.st_size, st.st_mtime_ns)
    if key in _c225s_mem:
        return _c225s_mem[key]
    try:
        disk = json.loads(C225S_CACHE.read_text(encoding="utf-8")) if C225S_CACHE.exists() else {}
    except (OSError, ValueError):
        disk = {}
    if key in disk:
        _c225s_mem[key] = bool(disk[key])
        return _c225s_mem[key]
    mark, found, tail = b"CHI_C225S", False, b""
    with open(exe, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 22), b""):
            if mark in tail + chunk:
                found = True
                break
            tail = chunk[-(len(mark) - 1):]
    _c225s_mem[key] = found
    disk = {k: v for k, v in disk.items() if not k.startswith(key.split("|")[0] + "|")}   # one entry per path
    disk[key] = found
    try:
        C225S_CACHE.parent.mkdir(parents=True, exist_ok=True)
        C225S_CACHE.write_text(json.dumps(disk, indent=0, sort_keys=True), encoding="utf-8")
    except OSError:
        pass                                                  # the cache is only a speed-up
    return found


def migrate_c225s(t: str, settings: Path | None = None, exe: Path | None = None) -> str:
    """C225 / Q101 (Infrastructure #56, user 07.11.): the renderer and PGXP moved into Settings; the Mods packages
    'GPU renderer (enhanced)' (psx.enhancement.gpu-renderer) and 'PGXP Precision' (psx.enhancement.pgxp) left the build.
    An ENABLED old option moves into settings.toml [video]: GPU renderer -> renderer = "vulkan", supersampling = its scale,
    geometry_correction = perspective_texturing = its pgxp; PGXP Precision on -> both PGXP keys true. Then both packages'
    entries leave the state. Variant 'beetle' is not carried (Beetle is only reachable by --renderer vulkan-beetle now).
    Runs only when the copy's exe knows Settings' Vulkan (the string CHI_C225S in it): an older exe would refuse Vulkan from
    settings.toml and still read the Mods options. Idempotent: a migrated state has no entries left to move."""
    import re
    if exe is not None and not exe_has_c225s(exe):
        return t
    blk_re = r'(?s)\n?\[\[feature\]\]\npackage_id = "%s"\nid = "%s"\n.*?(?=\n\[\[|\Z)'
    keys = {}
    g = re.search(blk_re % (r"psx\.enhancement\.gpu-renderer", "gpu-renderer"), t)
    if g and re.search(r'(?m)^enabled\s*=\s*true', g.group(0)):
        sc = re.search(r'(?m)^scale\s*=\s*"?(\d+)"?', g.group(0))
        pg = re.search(r'(?m)^pgxp\s*=\s*"?(true|false)"?', g.group(0))
        keys["renderer"] = '"vulkan"'
        keys["supersampling"] = sc.group(1) if sc else "2"
        keys["geometry_correction"] = keys["perspective_texturing"] = pg.group(1) if pg else "false"
    p = re.search(blk_re % (r"psx\.enhancement\.pgxp", "pgxp"), t)
    if p and re.search(r'(?m)^enabled\s*=\s*true', p.group(0)):
        keys["geometry_correction"] = keys["perspective_texturing"] = "true"
    if keys and settings is not None:
        s = settings.read_text(encoding="utf-8", errors="replace") if settings.exists() else "[video]\n"
        if not re.search(r'(?m)^\[video\]', s):
            s = "[video]\n" + s
        for k, v in keys.items():
            s, n = re.subn(r'(?m)^(%s\s*=\s*).*$' % k, lambda m: m.group(1) + v, s)
            if not n:
                s = re.sub(r'(?m)^\[video\][ \t]*$', lambda m: m.group(0) + "\n%s = %s" % (k, v), s, count=1)
        settings.write_text(s, encoding="utf-8")
    t = re.sub(r'(?s)\n?\[\[(?:package|feature)\]\]\n(?:package_id = |id = )"psx\.enhancement\.(?:gpu-renderer|pgxp)"\n'
               r'.*?(?=\n\[\[|\Z)', "", t)
    return t


def migrate_c224(t: str, settings: Path | None = None) -> str:
    """C224 (Infrastructure #55, user 07.11.): Mods cleanup. Feature ids are unchanged, so an old state keeps working as is;
    this only tidies it: (1) driver.chicago model-table (the Driver 1 Pro engine, now hidden, required) is switched back on
    if a state had it off; (2) the removed driver.personal entries quick-city-select ('Start at City Select') and on-foot
    (now part of Driver 1 Pro = chicago-slot) are dropped; (3) the launcher's Settings rows Rewind buffer / interval are
    gone, so a non-default settings.toml [video] rewind_depth / rewind_interval moves into the Mods 'Rewind' options
    (depth / interval) unless the state already has them; (4) r2: CD Speed / Bezel Artwork entries are dropped (packages no
    longer in the build). chicago-slot (Driver 1 Pro) keeps whatever the state says. CLI: python publish_playable.py --migrate-state PATH."""
    import re
    t = t.replace('id = "model-table"\nenabled = false', 'id = "model-table"\nenabled = true')
    t = re.sub(r'(?s)\n\[\[feature\]\]\npackage_id = "driver\.personal"\nid = "(?:quick-city-select|on-foot)"\n.*?(?=\n\[\[|\Z)',
               "", t)
    # C224 r2 (user Q95 / Q96): CD Speed and Bezel Artwork are no longer in the build (manifest_overlay *.remove): their
    # package selections and feature entries go (an orphaned entry is ignored anyway; CD Speed = normal drive speed)
    t = re.sub(r'(?s)\n\[\[(?:package|feature)\]\]\n(?:package_id = |id = )"psx\.(?:enhancement\.cd-speed|presentation\.bezel)"\n'
               r'.*?(?=\n\[\[|\Z)', "", t)
    if settings is not None and settings.exists():
        s = settings.read_text(encoding="utf-8", errors="replace")
        vals = {}
        for key, opt, default in (("rewind_depth", "depth", 50), ("rewind_interval", "interval", 15)):
            m = re.search(r'(?m)^\s*%s\s*=\s*(\d+)' % key, s)
            if m and int(m.group(1)) != default:
                vals[opt] = m.group(1)
        blk = re.search(r'(?s)\[\[feature\]\]\npackage_id = "driver\.personal"\nid = "rewind"\n.*?(?=\n\[\[|\Z)', t)
        if vals and not (blk and re.search(r'(?m)^(depth|interval)\s*=', blk.group(0))):
            vtxt = "[feature.values]\n" + "".join('%s = "%s"\n' % kv for kv in vals.items())
            if blk:
                b = blk.group(0).rstrip("\n")
                b = b + "\n" + vtxt if "[feature.values]" not in b else b.replace("[feature.values]\n", vtxt, 1)
                t = t[:blk.start()] + b.rstrip("\n") + t[blk.end():]
            else:
                t = t.rstrip("\n") + '\n\n[[feature]]\npackage_id = "driver.personal"\nid = "rewind"\nenabled = true\n' + vtxt
    return t


def migrate_uncap(t: str) -> str:
    """Q86 A (user 03.11.): 'Uncap CPU' lost its CPU % option (on = adaptive speed). An old Mods state with the feature on and
    cpu_percent <= 100 becomes off, > 100 stays on; the stale cpu_percent value is dropped (else the plugin's fallback reading
    of it would keep a re-enabled feature off). CLI: python publish_playable.py --migrate-state PATH."""
    import re

    def fix(m):
        blk = m.group(0)
        v = re.search(r'cpu_percent\s*=\s*"?(\d+)"?', blk)
        if not v:
            return blk
        if int(v.group(1)) <= 100:
            blk = blk.replace("enabled = true", "enabled = false")
        blk = re.sub(r'(?m)^values\s*=\s*\{\s*cpu_percent\s*=\s*"?\d+"?\s*\}[ \t]*\n?', "", blk)
        blk = re.sub(r'(?m)^\[feature\.values\][ \t]*\ncpu_percent\s*=\s*"?\d+"?[ \t]*(\n|$)', "", blk)
        blk = re.sub(r'(?m)^cpu_percent\s*=\s*"?\d+"?[ \t]*(\n|$)', "", blk)
        return blk
    return re.sub(r'(?s)id = "uncap-gpu"\n.*?(?=\n\[\[|\Z)', fix, t)


def probe_package(p: dict) -> Path:
    built = PROBE_PKG_BUILD / p["slug"] / "driver.chicago" / "0.1.0"
    lev_out = built / "assets" / "chicago.lev"
    # the package's manifest carries the [[patch]] list (dirty code pages run interpreted from guest RAM), so it
    # must be rebuilt when the level, the patch list, the package builder or the probe's exe changes (C36, 21:28)
    deps = [p["lev"], p.get("night") or p["lev"], APP / "driver_personal" / "chicago" / "exe_patches.py",
            APP / "driver_personal" / "chicago" / "build_package.py", p["build"] / "Driver_Recompiled.exe"]
    newest = max(f.stat().st_mtime for f in deps if f.exists())
    # Strategy 30.10.: mtimes alone missed a probe switched to an OLDER level file; the stamp now also names every input
    # file (lev, night, file-valued env such as CHI_VEGAS_DAY) with its size and mtime, and the slot / night / menu options
    def _fid(v):
        try:
            f = Path(str(v))
            return [str(f.resolve()), f.stat().st_size, int(f.stat().st_mtime)] if f.is_file() else v
        except (OSError, ValueError):
            return v
    # C224 fix (#55, probe 44): the package's on-foot claim follows THIS build's driver.personal manifest (it ships with the
    # probe); the package lives in devtest/_probe_pkgs, where no sibling manifest exists. The manifest is part of the stamp.
    personal = Path(p["build"]) / "mods" / "packages" / "driver.personal" / "1.0.0" / "manifest.toml"
    env_stamp = json.dumps({"env": {k: _fid(v) for k, v in p.get("env", {}).items()}, "lev": _fid(p["lev"]),
                            "night": _fid(p.get("night")), "slot": p.get("slot"), "menu": p.get("menu"),
                            "personal": _fid(personal)},
                           sort_keys=True, default=str)
    stamp_file = built.parent / "probe_env.json"
    same_env = stamp_file.exists() and stamp_file.read_text(encoding="utf-8") == env_stamp
    if not lev_out.exists() or lev_out.stat().st_mtime < newest or not same_env:
        sys.path.insert(0, str(APP / "driver_personal" / "chicago" / "devtools"))
        import dt
        shutil.rmtree(built.parent, ignore_errors=True)
        old = {k: os.environ.get(k) for k in ("CHI_SLOT", "CHI_NIGHT", "CHI_MENU_PAGES", "CHI_PERSONAL_MANIFEST", *p.get("env", {}))}
        os.environ["CHI_PERSONAL_MANIFEST"] = str(personal)
        os.environ.update(p.get("env", {}))
        if p.get("slot"):
            os.environ["CHI_SLOT"] = "1"
            if p.get("night"):
                os.environ["CHI_NIGHT"] = str(p["night"])
            if p.get("menu") == "pages":
                os.environ["CHI_MENU_PAGES"] = "1"
        try:
            dt.build_package(lev=p["lev"], pkg_dir=built)
            stamp_file.write_text(env_stamp, encoding="utf-8")
        finally:
            for k, v in old.items():
                if v is None:
                    os.environ.pop(k, None)
                else:
                    os.environ[k] = v
    return built.parent


def publish_probes(dry: bool, spots_only: bool, only: str | None = None) -> None:
    """One self-contained copy per probe in '<Desktop>/Driver Probe Tests/<name>': the probe's own exe (build-dev
    or a test build, frozen at publish time) + build-dev's runtime + the probe's Chicago package + launchers.
    OneDrive syncs it to the laptop; the dev client copy is never touched. spots_only (the scheduled task): only
    refresh the spot list, so a test build that is still being worked on never reaches a published probe."""
    root = probe_root()
    plist = all_probes()
    failed = []                                             # C447 (#152): refusals that must fail the run loudly
    # C402 (#133): --only NAME publishes that one probe; every other probe folder (and package build) stays untouched
    if only is not None and only not in plist:
        raise SystemExit("--only %r: no such probe in %s (or its level is missing)" % (only, PROBES_FILE))
    work = {only: plist[only]} if only is not None else plist
    if not spots_only and any(p["discs"] == 3 for p in work.values()):
        copied3 = copy_d2_discs(root / "_disc", dry)
        copied3 += copy_bonus_discs(root / "_disc", dry)       # C727 (#270): the optional bonus discs too
        print("Driver 2 discs in %s: %.1f MB %s" % (root / "_disc", copied3 / 1e6, "to copy" if dry else "copied"))
    table = spot_table()
    pin_disc = False
    for name, p in work.items():
        dest = root / name
        if running_from(dest):
            print("probe %r is running, skipped" % name)
            if only is not None:                            # C519 (#178): --only NAME asked for exactly this probe
                failed.append("probe %r is running from %s, not published" % (name, dest))
            continue
        if spots_only:
            if dest.exists() and not dry:
                (dest / "spots.txt").write_text(table, encoding="utf-8")
            continue
        exe_dir = p["build"] if (p["build"] / "Driver_Recompiled.exe").exists() else DEV
        refused = exe_guard(name, p, exe_dir, dest) or package_guard(name, exe_dir)
        if refused:
            print(refused)
            # a broken build always fails the run; an exe_guard refusal fails it when --only NAME asked for exactly this
            # probe (C519 #178: it exited 0 with nothing published). A plain sync keeps the exe_guard refusals of older
            # pinned probes as notes (their build has moved on by design).
            if refused.startswith("REFUSED probe %r: build" % name) or only is not None:
                failed.append(refused)
            continue
        copied = 0
        existing = (dest / "Driver_Recompiled.exe").exists()      # C413: an existing probe folder keeps its user files
        keep_user = {f for f in PROBE_USER_FILES if existing and (dest / f).exists()}
        if keep_user:
            print("probe %r: user files kept: %s" % (name, ", ".join(sorted(keep_user))))
        for f in RUNTIME_FILES:
            src = exe_dir / f if (exe_dir / f).exists() else DEV / f
            if src.exists() and f not in keep_user:
                copied += copy_file(src, dest / f, dry)
        if p.get("settings_seed") and "settings.toml" not in keep_user and not dry and (dest / "settings.toml").exists():
            seed_settings(dest / "settings.toml", p["settings_seed"])
        chi_pkg = DEV / "mods" / "packages" / "driver.chicago"
        dev_pkgs = DEV / "mods" / "packages"
        for d in RUNTIME_DIRS:
            for src in (DEV / d).rglob("*"):
                # C225 / Q101 (Strategy 07.11.): a probe build brings ALL its mod packages itself; build-dev's must not
                # put back the ones the probe build leaves out (C224 r2 cd-speed / bezel, Q101 pgxp / gpu-renderer)
                if exe_dir != DEV and dev_pkgs in src.parents:
                    continue
                if src.is_file() and chi_pkg not in src.parents and src.relative_to(DEV).as_posix() not in keep_user:
                    copied += copy_file(src, dest / d / src.relative_to(DEV / d), dry)
        if exe_dir != DEV:      # the probe's build brings its own mod manifests (new features/options), not build-dev's
            pkgs = exe_dir / "mods" / "packages"
            for src in pkgs.rglob("*") if pkgs.exists() else ():
                if src.is_file() and "driver.chicago" not in src.relative_to(pkgs).parts:
                    copied += copy_file(src, dest / "mods" / "packages" / src.relative_to(pkgs), dry)
        prune_packages(dest, exe_dir / "mods" / "packages", dry)
        if not dry:
            active = dest / "mods" / "packages" / "driver.chicago"
            shutil.rmtree(active, ignore_errors=True)
            shutil.copytree(probe_package(p), active, dirs_exist_ok=True)
            st = dest / "mods" / "state.toml"
            t0 = st.read_text(encoding="utf-8")
            t = t0.replace(     # old engine test (Miami copy), never for play
                'id = "test-bigmiami"\nenabled = true', 'id = "test-bigmiami"\nenabled = false')
            if t != t0:                                     # C413: rewrite only on a change (a carried state stays as is)
                st.write_text(t, encoding="utf-8")
            force_off(st)
            if p.get("slot"):                               # Chicago in its own row: chicago-slot instead of chicago-la
                t = st.read_text(encoding="utf-8").replace(
                    'id = "chicago-la"\nenabled = true',
                    'id = "chicago-slot"\nenabled = true\n[feature.values]\ncity = "la"')
                assert 'id = "chicago-slot"' in t, "chicago-la feature block not found in state.toml"
                if t != st.read_text(encoding="utf-8"):     # C413: a carried state that has it already stays as is
                    st.write_text(t, encoding="utf-8")   # row 3 = original LA, row 5 = Chicago
        for src in DISC_SRC:
            copied += copy_file(src, root / "_disc" / src.name, dry)
        copied += copy_file(BIOS, dest / "bios" / BIOS.name, dry)
        for src in DEVTOOLS:
            copied += copy_file(src, dest / "devtools" / src.name, dry)
        if not (dest / "saves").exists():                  # own saves, started from the PC's; never copied back
            for src in (APP / "saves").glob("*.mcd"):
                copied += copy_file(src, dest / "saves" / src.name, dry)
        if not dry:
            if p["discs"] == 3:
                three_disc_game_toml(dest / "game.toml")
            (dest / "fixpaths.ps1").write_text(PROBE3_FIXPATHS_PS1 if p["discs"] == 3 else PROBE_FIXPATHS_PS1,
                                               encoding="utf-8")
            (dest / "spot.ps1").write_text(SPOT_PS1, encoding="utf-8")
            (dest / "warm.ps1").write_text(WARM_PS1, encoding="utf-8")     # C391: pin + fetch on the playing PC
            (dest / "spots.txt").write_text(table, encoding="utf-8")
            (dest / "devtools").mkdir(exist_ok=True)
            (dest / "CLAUDE.md").write_text(LAPTOP_CHAT, encoding="utf-8")
            title = "PROBE '%s' (%s)" % (name, p["what"][:80])
            (dest / "Play probe.bat").write_text(
                with_run_env(PROBE_PLAY_BAT.replace("{name}", name), p["run_env"]).replace("\n", "\r\n"),
                encoding="ascii", errors="replace")
            (dest / "Play probe at spot.bat").write_text(
                with_run_env(PROBE_SPOT_BAT.replace("{title}", title), p["run_env"]).replace("\n", "\r\n"),
                encoding="ascii", errors="replace")
            for bname, bextra in p.get("extra_bats", {}).items():    # #218: extra start bats (probes.json "extra_bats")
                assert bname.endswith(".bat") and "/" not in bname and "\\" not in bname and bname not in (
                    "Play probe.bat", "Play probe at spot.bat"), bname
                (dest / bname).write_text(extra_bat(name, p["run_env"], bextra).replace("\n", "\r\n"),
                                          encoding="ascii", errors="replace")
            exe_t = datetime.datetime.fromtimestamp((dest / "Driver_Recompiled.exe").stat().st_mtime)
            (dest / "VERSION.txt").write_text(
                "PROBE '%s' published %s\nwhat: %s\ngame exe: %s (from %s, frozen at publish time)\nlevel: %s\n\n"
                "Start: 'Play probe.bat' (downtown) or 'Play probe at spot.bat' (pick a test spot; then Take a Ride ->"
                " Los Angeles = Chicago). F9 snapshots go to dev\\dumps here. Own saves, separate from the dev client.\n"
                % (name, datetime.datetime.now().strftime("%Y-%m-%d %H:%M"), p["what"],
                   exe_t.strftime("%Y-%m-%d %H:%M"), exe_dir.name, p["lev"].name), encoding="utf-8")
        if not dry:                                         # C391 (#148): 'Always keep on this device' (this PC)
            pin_folder(dest)
            pin_disc = True                                 # C519 (#178): the shared _disc once per run, after the loop
        print("probe %r -> %s (%s exe): %.1f MB %s" % (name, dest, exe_dir.name, copied / 1e6,
                                                      "to copy" if dry else "copied"))
    if pin_disc:
        pin_folder(root / "_disc")
    if not dry and not spots_only and only is None and root.exists():
        for old in root.iterdir():                          # probes no longer in probes.json
            ver = old / "VERSION.txt"                       # C882: only folders this script published (not the user's / C879 client)
            if not ver.is_file() or not ver.read_text(encoding="utf-8", errors="replace").startswith("PROBE '"):
                continue
            if old.is_dir() and old.name not in plist and old.name != "_disc" and not running_from(old):
                why = retire_probe_folder(old)               # C447 (#152): same helper as probes.py retire (verified backup)
                print("WARNING: outdated probe folder %s: %s" % (old.name, why) if why else
                      "removed outdated probe folder: %s" % old.name)
        slugs = {p["slug"] for p in plist.values()}
        for st in (PROBE_PKG_BUILD.iterdir() if PROBE_PKG_BUILD.exists() else []):   # lean disk: stale package builds
            if st.is_dir() and st.name not in slugs:
                shutil.rmtree(st, ignore_errors=True)
                print("removed stale probe package build:", st.name)
        write_probe_readme(root, plist)
    if failed:
        raise SystemExit("probe publish FAILED for %d probe(s): %s" % (len(failed), " | ".join(failed)))


def main():
    dry = "--dry-run" in sys.argv
    auto = "--if-changed" in sys.argv
    if "--migrate-state" in sys.argv:                  # Q86: python publish_playable.py --migrate-state PATH/mods/state.toml
        st = Path(sys.argv[sys.argv.index("--migrate-state") + 1])
        old = st.read_text(encoding="utf-8")
        new = migrate_c224(migrate_uncap(old), st.parent.parent / "settings.toml")   # C224: + the Mods cleanup
        new = migrate_c225s(new, st.parent.parent / "settings.toml", st.parent.parent / "Driver_Recompiled.exe")   # Q101
        if new != old:
            st.write_text(new, encoding="utf-8")
        print("%s: %s" % (st, "migrated" if new != old else "nothing to migrate"))
        return
    if "--probes" in sys.argv:
        only = sys.argv[sys.argv.index("--only") + 1] if "--only" in sys.argv else None   # C402 (#133)
        publish_probes(dry, spots_only=False, only=only)
        return
    if auto:
        publish_probes(dry, spots_only=True)
    dest = desktop() / NAME
    if auto:
        stamp, newest = source_stamp()
        old = (dest / STAMP_NAME).read_text(encoding="utf-8") if (dest / STAMP_NAME).exists() else ""
        if stamp == old or datetime.datetime.now().timestamp() - newest < STABLE_S or running_from(dest):
            return                                          # unchanged, still being written, or in use
    if running_from(dest):
        raise SystemExit("The playable copy is running (%s). Close the game first." % dest)
    copied = 0
    for f in RUNTIME_FILES:
        if (DEV / f).exists():
            copied += copy_file(DEV / f, dest / f, dry)
    chi_pkg = DEV / "mods" / "packages" / "driver.chicago"
    for d in RUNTIME_DIRS:
        for src in (DEV / d).rglob("*"):
            if src.is_file() and chi_pkg not in src.parents:      # the Chicago package goes via packages_store
                copied += copy_file(src, dest / d / src.relative_to(DEV / d), dry)
    prune_packages(dest, DEV / "mods" / "packages", dry)      # C225 / Q101: packages build-dev no longer ships
    store = dest / "packages_store"
    copied += copy_tree(chi_pkg, store / "dev" / "driver.chicago", dry)
    plist = probes()
    for name, p in plist.items():                           # one complete package per current probe
        built = PROBE_PKG_BUILD / p["slug"] / "driver.chicago" / "0.1.0"
        lev_out = built / "assets" / "chicago.lev"
        if not dry and (not lev_out.exists() or lev_out.stat().st_mtime < p["lev"].stat().st_mtime):
            sys.path.insert(0, str(APP / "driver_personal" / "chicago" / "devtools"))
            import dt
            shutil.rmtree(built.parent, ignore_errors=True)
            dt.build_package(lev=p["lev"], pkg_dir=built)
        if built.parent.exists():
            copied += copy_tree(built.parent, store / p["slug"] / "driver.chicago", dry)
    if not dry:
        for old in store.glob("probe_*"):                   # probes no longer in probes.json
            if old.name not in {p["slug"] for p in plist.values()}:
                shutil.rmtree(old, ignore_errors=True)
        for old in dest.glob("Play probe - *.bat"):
            if old.stem[len("Play probe - "):-len(" at spot")] not in plist:
                old.unlink()
    for src in DISC_SRC:
        copied += copy_file(src, dest / "disc" / src.name, dry)
    copied += copy_file(BIOS, dest / "bios" / BIOS.name, dry)
    for src in DEVTOOLS:
        copied += copy_file(src, dest / "devtools" / src.name, dry)
    if not (dest / "saves").exists():                      # first publish only: start from the PC's saves
        for src in (APP / "saves").glob("*.mcd"):
            copied += copy_file(src, dest / "saves" / src.name, dry)
    table = spot_table()
    if not dry:
        force_off(dest / "mods" / "state.toml")
        (dest / "fixpaths.ps1").write_text(FIXPATHS_PS1, encoding="utf-8")
        (dest / "spot.ps1").write_text(SPOT_PS1, encoding="utf-8")
        (dest / "warm.ps1").write_text(WARM_PS1, encoding="utf-8")         # C391: pin + fetch on the playing PC
        (dest / "spots.txt").write_text(table, encoding="utf-8")
        (dest / "devtools").mkdir(exist_ok=True)
        (dest / "CLAUDE.md").write_text(LAPTOP_CHAT, encoding="utf-8")
        run_env = dev_run_env()                              # 44 ship (#70): the dev client's runtime switches
        (dest / "Play Driver.bat").write_text(with_run_env(PLAY_BAT, run_env).replace("\n", "\r\n"), encoding="ascii")
        (dest / "Play at spot.bat").write_text(with_run_env(SPOT_BAT, run_env).replace("\n", "\r\n"), encoding="ascii")
        for name, p in plist.items():
            bat = with_run_env(SPOT_BAT_T.replace("{title}", "PROBE '%s' (%s)" % (name, p["what"][:80]))
                               .replace("{slug}", p["slug"]), p["run_env"])
            (dest / ("Play probe - %s at spot.bat" % name)).write_text(bat.replace("\n", "\r\n"), encoding="ascii",
                                                                      errors="replace")
        # leave the dev client's package active by default
        active = dest / "mods" / "packages" / "driver.chicago"
        shutil.rmtree(active, ignore_errors=True)            # may be held by OneDrive: then overwrite in place
        shutil.copytree(store / "dev" / "driver.chicago", active, dirs_exist_ok=True)
        exe_t = datetime.datetime.fromtimestamp((DEV / "Driver_Recompiled.exe").stat().st_mtime)
        lev = DEV / "mods/packages/driver.chicago/0.1.0/assets/chicago.lev"
        lev_t = datetime.datetime.fromtimestamp(lev.stat().st_mtime).strftime("%Y-%m-%d %H:%M") if lev.exists() else "?"
        (dest / "VERSION.txt").write_text(
            "Published %s from build-dev (the dev client)\ngame exe: %s\nChicago level: %s\n\n"
            "Start: 'Play Driver.bat' (downtown) or 'Play at spot.bat' (pick a test spot; then Take a Ride -> Los Angeles = Chicago).\n"
            "Probes (test levels that are not in the dev client yet): 'Play probe - NAME at spot.bat'. Current: %s.\n"
            "Dev mode is on: F9 / L3+R3 snapshots and logs go to the dev folder here and sync back to the PC.\n"
            "Don't run it on two PCs at the same time (shared saves).\n"
            % (datetime.datetime.now().strftime("%Y-%m-%d %H:%M"), exe_t.strftime("%Y-%m-%d %H:%M"), lev_t,
               ", ".join("%s (%s)" % (n, p["what"]) for n, p in plist.items()) or "none"),
            encoding="utf-8")
        (dest / STAMP_NAME).write_text(source_stamp()[0], encoding="utf-8")
        pin_folder(dest)                                     # C391 (#148): 'Always keep on this device' (this PC)
        if auto:
            with open(APP / "driver_personal" / "WORKLOG.md", "a", encoding="utf-8") as w:
                w.write("%s | publish (auto) | playable | build-dev mirrored to the OneDrive desktop copy '%s' "
                        "(%.1f MB changed) for the laptop | publish_playable.py\n"
                        % (datetime.datetime.now().strftime("%Y-%m-%d %H:%M"), NAME, copied / 1e6))
    print("%s %s: %.1f MB %s, %d spots" % ("would update" if dry else "published to", dest, copied / 1e6,
                                          "to copy" if dry else "copied", table.count("\n") - 1))


if __name__ == "__main__":
    main()
