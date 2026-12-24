"""make_release.py - C670 (Infrastructure #232): build the two GitHub Release assets of Driver 1 Pro.

    python make_release.py --shell BUILD_SHELL_DIR --repo REPO_DIR [--out DIR] [--version V] [--worktree]

  BUILD_SHELL_DIR  a launcher-shell build (backend.py build-shell: Driver_Recompiled.exe + assets/, configured with
                   PSXRECOMP_FORCE_SETUP_HOST=ON = no game code, no BIOS code; checked)
  REPO_DIR         the repository to ship (normally the CLEAN publish copy publish/Driver-1-pro, so the privacy scrub
                   applies); its committed HEAD is exported (--worktree: tracked + untracked-not-ignored files instead)

Writes OUT/Driver 1 Pro Installer.zip ('Install Driver 1 Pro.bat' + setup/) and OUT/Driver 1 Pro Portable.zip
('Driver 1 Pro/'), plus OUT/release_manifest.json (sha256 + size of both). Refuses game data (disc images, levels,
audio, images of the games, BIOS dumps, generated C), personal strings and a shell that holds game code.
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
APP_NAME = "Driver 1 Pro"
FORBIDDEN_EXT = {".lev", ".bin", ".cue", ".iso", ".chd", ".pbp", ".ecm", ".img", ".mcd", ".wav", ".xa", ".str", ".vab",
                 ".tim", ".raw", ".orig", ".npy", ".png", ".jpg", ".jpeg", ".exe", ".dll", ".lib", ".cpk", ".tpk", ".pkl"}
# the personal-string pattern lives OUTSIDE the repository (publish/build_clean.sh's PAT); --private-re FILE or the
# environment variable D1P_PRIVATE_RE. Without it the check is skipped with a warning (the clean publish copy is scrubbed).
PRIVATE = None

NOTICE = """Driver 1 Pro - what is in this download
========================================

Driver 1 Pro is an unofficial, non-commercial fan project. Driver and Driver 2 are by Reflections Interactive; this
project is not affiliated with or endorsed by the rights holders.

NO GAME FILES are included or downloaded. The game is built on your PC from YOUR OWN disc images (Driver, and for the
Driver 2 cities both Driver 2 discs). Use your own console's BIOS or the included free OpenBIOS.

What this download contains
- 'Driver 1 Pro.exe': the Driver 1 Pro launcher (setup guide, settings, mods). It contains NO game code. It is built
  from the psxrecomp framework (runtime + recomp-ui launcher) with Driver 1 Pro's changes.
- driver_personal/: Driver 1 Pro's source code, scripts and tools (GNU GPL v3, see LICENSE.txt), including
  driver_personal/install/kit: Driver 1 Pro's changes to the psxrecomp framework (PolyForm Noncommercial 1.0.0).
- assets/: launcher fonts and icons (Lato, Noto Sans Symbols 2, OpenMoji: open font / art licences, see the
  psxrecomp / recomp-ui projects).

Licences
- Driver 1 Pro's own code: GNU General Public License v3 (LICENSE.txt).
- psxrecomp (the recompiler / runtime framework, and therefore the launcher exe): PolyForm Noncommercial License 1.0.0
  (LICENSE-psxrecomp.txt). NON-COMMERCIAL USE ONLY. Required notice: "Copyright psxrecomp contributors" - see
  https://polyformproject.org/licenses/noncommercial/1.0.0
- recomp-ui (launcher UI): MIT. Beetle PSX HW renderer parts: MIT / ISC. Vulkan headers: Apache-2.0 OR MIT.

Downloaded on your PC during setup (official sources, pinned versions, checked with SHA-256)
- Python 3.13 (python.org) + NumPy, Pillow, SciPy (pypi.org)
- Driver Recompiled 0.3.6 (github.com/alexbeavs-ps1-ports/driver-recomp)
- the build tools cmake-clang-v1 1.0.14 (github.com/RetroPortingToolKit/RetroPorting-Toolchains)

Credits: driver-recomp, psxrecomp, recomp-ui, REDRIVER2 / OpenDriver2 (Driver 2 reverse engineering), Beetle PSX.
Source code: https://github.com/Metalproz/Driver-1-pro
"""

README = """Driver 1 Pro
============

INSTALLER: double-click 'Install Driver 1 Pro.bat' and follow the setup window.
PORTABLE: unzip anywhere and start 'Driver 1 Pro.exe' in the 'Driver 1 Pro' folder.

On the first start the launcher's setup guide gets the free tools (internet, about 290 MB), asks for your disc images
(Driver; both Driver 2 discs for the four Driver 2 cities) and builds the game once. Then press PLAY.

Windows may show "Windows protected your PC" (the files are not code-signed): click "More info", then "Run anyway".
Remove: the installer adds 'Uninstall Driver 1 Pro' (Start menu / Windows Apps); the portable folder can simply be
deleted. Help and source: https://github.com/Metalproz/Driver-1-pro
"""


def sha256_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


# ---------------------------------------------------------------------------------------------------------- C711 Quiver
# C711 (Infrastructure #261, 28.11.): the Quiver Launcher asset. Quiver installs AND updates an app by extracting the
# release zip into the same folder (one wrapper folder is hoisted; files of the zip overwrite, nothing is deleted;
# Quiver adds version.txt / installed-build.txt / .quiver-version). So the zip must never carry a file the player's copy
# changes: no game.toml (disc roster), no bios.cfg (BIOS pick), no settings / saves / Mods state, and no VERSION.txt
# (= Quiver's version.txt on Windows). The shell seeds game.toml / bios.cfg when missing (main.cpp C711) and the
# backend removes files an earlier release shipped but this one does not (driver1pro_files.txt, prune_shipped).
QUIVER_TOP = APP_NAME                                  # one wrapper folder: Quiver hoists it; a manual unzip gets a folder
QUIVER_NEVER = {"game.toml", "bios.cfg", "settings.toml", "game_options.toml", "input.ini", "keybinds.ini",
                "version.txt", "installed-build.txt", "selected_executable.txt", "lastplayed.txt", ".quiver-version"}

QUIVER_README = """Driver 1 Pro
============

Start 'Driver 1 Pro.exe'. On the first start the setup guide gets the free tools (internet, about 290 MB), asks for your
disc images (Driver; both Driver 2 discs for the four Driver 2 cities) and builds the game once. Then press PLAY.

Updates (Quiver Launcher or a new download unzipped over this folder) keep your saves, settings, Mods choices, disc
setup and the game built from your discs; the launcher rebuilds only what the update changed.
Help and source: https://github.com/Metalproz/Driver-1-pro
"""


# ------------------------------------------------------------------------------------------------- C762 one-exe layout
# C762 (Infrastructure #293, user 02.12.: 'the most confusing thing is the folder after unzipping'): the main download
# holds ONE program at the top (install/stub/d1p_start.c, compiled here) + a very short README.txt; everything else is in
# 'Driver 1 Pro files/' = the update-safe C711 content (no player files: unzipping a newer version over it keeps saves,
# settings, disc setup and the built game) + driver1pro_defaults.env, so the launcher shell itself runs with the shipped
# switches (#290: before, only ROOT/game had them). The launcher is unchanged: it finds everything next to itself.
C762_SUB = "Driver 1 Pro files"
C762_README = """Driver 1 Pro - first start
==========================

1. Start "Driver 1 Pro.exe" (next to this file). Keep the folder "Driver 1 Pro files" next to it.
   Unzip into a short folder (path up to about 100 characters), not into Program Files.

2. If Windows says "Windows protected your PC": click "More info", then "Run anyway".
   (Driver 1 Pro is a free fan project; its files are not code-signed.)

3. You need copies (disc images, .cue + .bin) of your own discs: Driver (USA) and both
   Driver 2 (USA) discs. No game files are included or downloaded.

4. The first start builds the game from your discs, once (about an hour).
   It needs the internet once, for about 290 MB of free tools.

Your saves (memory cards) are in the "saves" folder inside "Driver 1 Pro files"; if you
unzipped this over an older Driver 1 Pro folder, they stay in that folder's own "saves".
To update later, unzip a newer version over this folder: saves and settings are kept.
Help: https://github.com/Metalproz/Driver-1-pro
"""


def c762_asset_name(version: str) -> str:
    return "Driver-1-Pro-%s.zip" % version.lstrip("v")


def build_stub(cc: str, src: bytes, out_dir: str) -> bytes:
    """compile install/stub/d1p_start.c with the pinned build tools' clang (llvm-mingw): a small GUI program, no console"""
    work = os.path.join(out_dir, "_stub")
    os.makedirs(work, exist_ok=True)
    c = os.path.join(work, "d1p_start.c")
    exe = os.path.join(work, "Driver 1 Pro.exe")
    open(c, "wb").write(src)
    subprocess.run([cc, "-O2", "-municode", "-mwindows", "-static", "-s", c, "-o", exe], check=True)
    b = open(exe, "rb").read()
    shutil.rmtree(work, ignore_errors=True)
    return b


def c762_entries(app, version: str, stub: bytes, defaults_env: bytes):
    inner = [(r[len(QUIVER_TOP) + 1:], d) for r, d in quiver_entries(app, version)]
    inner = [(r, d) for r, d in inner if r not in ("README.txt", "driver1pro_files.txt")]
    inner.append(("driver1pro_defaults.env", defaults_env))
    lst = "".join("%s  %s\r\n" % (sha256_bytes(d), r) for r, d in sorted(inner))
    inner.append(("driver1pro_files.txt", lst.encode()))
    out = [("Driver 1 Pro.exe", stub), ("README.txt", C762_README.replace("\n", "\r\n").encode())]
    return out + [(C762_SUB + "/" + r, d) for r, d in inner]


def quiver_asset_name(version: str) -> str:
    return "Driver-1-Pro-%s-windows-x64.zip" % version.lstrip("v")


def quiver_entries(app, version: str, defaults_env: bytes = None):
    """[(zip path, bytes)]: the portable app files minus every player-owned name, plus driver1pro_release.txt (the
    version the backend / shell compare) and driver1pro_files.txt (sha256 + path of every shipped file).
    C823 (#336): defaults_env (CHI_C823=1) = install/defaults.env as driver1pro_defaults.env, so the launcher shell of a
    Quiver / one-folder install runs with the shipped switches (C762 guide, C762_FIX disc checks) like the main zip.
    C817 (#337, C823 merged): main() always passes it now - the Quiver asset's shell (main.cpp C670 reads the file next to
    'Driver 1 Pro.exe') otherwise ran without CHI_C762 / CHI_C762_FIX / CHI_C773; c762_entries adds its own copy."""
    out = []
    for rel, data in app:
        base = rel.rsplit("/", 1)[-1].lower()
        if "/" not in rel and base in QUIVER_NEVER:
            continue
        if rel == "README.txt":
            data = QUIVER_README.replace("\n", "\r\n").encode()
        out.append((rel, data))
    out.append(("driver1pro_release.txt", version.encode() + b"\r\n"))
    if defaults_env is not None:
        out.append(("driver1pro_defaults.env", defaults_env))
    names = {r.lower() for r, _ in out}
    clash = sorted(n for n in names if "/" not in n and n in QUIVER_NEVER)
    if clash:
        raise SystemExit("refused: the Quiver asset would overwrite player files %s" % clash)
    lst = "".join("%s  %s\r\n" % (sha256_bytes(d), r) for r, d in sorted(out))
    out.append(("driver1pro_files.txt", lst.encode()))
    return [(QUIVER_TOP + "/" + r, d) for r, d in out]


# #391 24.12.: our work diary and the open questions are no use to a player and name private things (test server, folders)
WORK_DOCS = ("WORKLOG.md", "OPEN_FOR_USER.md", "ROADMAP.md", "design/WORKLOG.md")


def repo_files(repo: str, worktree: bool):
    """[(relpath, bytes)] of the repository snapshot."""
    if worktree:
        out = subprocess.run(["git", "-C", repo, "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
                             capture_output=True, check=True).stdout.decode("utf-8")
        files = []
        for rel in sorted(set(out.split("\0")) - {""}):
            p = os.path.join(repo, rel)
            if os.path.isfile(p) and "__pycache__" not in rel:
                files.append((rel, open(p, "rb").read()))
        return files
    data = subprocess.run(["git", "-C", repo, "archive", "--format=zip", "HEAD"], capture_output=True, check=True).stdout
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        return [(n, z.read(n)) for n in sorted(z.namelist()) if not n.endswith("/")]


def kit_gate(blob: dict, upstream: str, tree: str, build_dir: str, vulkan_sdk: str) -> list:
    """#391 (review #402): the shipped kit must be the live tree's (make_kit.py --check), not just match its own overlay.json"""
    sys.path.insert(0, HERE)
    import make_kit   # noqa: E402
    kit = {r[len("install/kit/"):]: b for r, b in blob.items() if r.startswith("install/kit/")}
    return make_kit.stale_against(kit, upstream, tree, build_dir, vulkan_sdk)


def game_code_hits(files) -> list:
    """#391: compiled game code (e.g. devtest/infra392/land/c895_var.c) under any name"""
    sys.path.insert(0, HERE)
    from make_kit import is_game_code   # noqa: E402
    return [r for r, b in files if is_game_code(r, b)]


def release_gates(blob: dict) -> list:
    """#337 (C815): the release content must be ONE approved probe, consistent, with no test aid. Returns problems."""
    bad = []
    sys.path.insert(0, HERE)
    from gen_defaults import never_ship_hits   # noqa: E402  (NEVER list + NEVER_RE)
    env = blob.get("install/defaults.env", b"").decode("utf-8", "replace")
    keys = [ln.split("=", 1)[0].strip() for ln in env.splitlines() if "=" in ln and not ln.lstrip().startswith("#")]
    if not keys:
        bad.append("install/defaults.env is empty")
    hits = never_ship_hits(keys)
    if hits:
        bad.append("install/defaults.env holds test aids: %s" % ", ".join(hits))
    if any(not (k.startswith("CHI_") or k.startswith("PSX_")) for k in keys):
        bad.append("install/defaults.env holds foreign keys")
    m = re.search(r"probes\.json '([^']+)' run_env", env)
    probe = (blob.get("install/recipe.txt", b"").decode("utf-8", "replace").strip())
    if not m or m.group(1) != probe:
        bad.append("defaults.env is from probe %r but recipe.txt names %r" % (m.group(1) if m else None, probe))
    rj = "chicago/recipes/%s.json" % re.sub(r"[^a-z0-9]+", "_", probe.lower()).strip("_")
    if probe and rj not in blob:
        bad.append("recipe.txt names %r but the snapshot lacks %s" % (probe, rj))
    elif probe:
        rec = json.loads(blob[rj].decode("utf-8"))
        if rec.get("probe") != probe:
            bad.append("%s is the recipe of %r" % (rj, rec.get("probe")))
    xe = blob.get("install/exe_env.txt", b"").decode("utf-8", "replace")
    if probe and ("'%s'" % probe) not in xe:
        bad.append("install/exe_env.txt is not written for %r" % probe)
    try:
        man = json.loads(blob["install/kit/overlay.json"].decode("utf-8"))["files"]
    except (KeyError, ValueError) as e:
        man = {}
        bad.append("kit/overlay.json unreadable: %s" % e)
    for rel, rec in man.items():
        b = blob.get("install/kit/overlay/" + rel)
        if b is None:
            bad.append("kit file missing: %s" % rel)
        elif sha256_bytes(b) != rec["sha256"]:
            bad.append("kit file differs from overlay.json: %s" % rel)
    extra = [r for r in blob if r.startswith("install/kit/overlay/") and r[len("install/kit/overlay/"):] not in man]
    if extra:
        bad.append("kit files not in overlay.json: %s" % extra[:5])
    cm = blob.get("install/kit/overlay/CMakeLists.txt", b"")
    if b"PSX_C781_HOOKS=1" not in cm:
        bad.append("kit CMakeLists.txt lacks add_compile_definitions(PSX_C781_HOOKS=1) (C781 hooks)")
    if b"PSX_C809_PGXP_INLINE=1" not in blob.get("install/backend.py", b""):
        bad.append("backend.py does not build with -DPSX_C809_PGXP_INLINE=1 (probe-75 exe flags)")
    return bad


# C854 (#366): a dev-PC path in a config the player's setup / build / game reads breaks every other PC (v0.4.0 RC: the MP
# levels' recipe env CHI_GAME_TOML=D:/recomps/... -> no discs registered -> the build stopped at part 13 of 24). Every
# shipped config-like file (.json .txt .env .toml .cfg .ini) is scanned line by line for a drive-letter path, 'recomps' or
# a user-profile path. PATH_GATE_IGNORE = dev-only files the player's PC never reads for a path (listed, not refused).
PATH_RE = re.compile(rb"(?<![A-Za-z])[A-Za-z]:[/\\]|recomps|[/\\]users[/\\]|appdata[/\\]|onedrive", re.I)
CONFIG_EXT = (".json", ".txt", ".env", ".toml", ".cfg", ".ini")
PATH_GATE_IGNORE = (
    "driver_personal/probes.json",                  # dev probe list (recipe.py gen, probes.py): never read on a player's PC
    "driver_personal/chicago/devtools/",            # dev / test tools; u2/status.json: build_package reads only the state
                                                    # marks, the hits are in free-text run notes
    "driver_personal/design/",                      # Design's work notes
    "driver_personal/chicago/c251/last_run.txt",    # an old tool's output log
)


def path_gate(entries) -> tuple:
    """[(path, bytes)] (app paths, or zip paths holding 'driver_personal/') -> (refused lines, ignored lines)"""
    bad, ign = [], []
    for rel, data in entries:
        if not rel.lower().endswith(CONFIG_EXT):
            continue
        i = rel.find("driver_personal/")
        key = rel[i:] if i >= 0 else rel
        for n, ln in enumerate(data.splitlines(), 1):
            if PATH_RE.search(ln):
                (ign if key.startswith(PATH_GATE_IGNORE) else bad).append(
                    "%s:%d: %s" % (rel, n, ln.strip()[:140].decode("utf-8", "replace")))
    return bad, ign


def check_shell(shell_dir: str) -> bytes:
    exe = os.path.join(shell_dir, "Driver_Recompiled.exe")
    cache = os.path.join(shell_dir, "CMakeCache.txt")
    if not os.path.isfile(exe) or not os.path.isfile(cache):
        raise SystemExit("no shell build in %s" % shell_dir)
    c = open(cache, encoding="utf-8", errors="replace").read()
    if "PSXRECOMP_FORCE_SETUP_HOST:BOOL=ON" not in c:
        raise SystemExit("the shell build is not a setup host (PSXRECOMP_FORCE_SETUP_HOST=ON): it may hold game code")
    b = open(exe, "rb").read()
    for marker in (b"SLUS_008.42_full", b"SCPH1001_full"):
        if marker in b:
            raise SystemExit("the shell exe holds generated code (%r)" % marker)
    return b


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--shell", required=True)
    ap.add_argument("--repo", required=True)
    ap.add_argument("--out", default=".")
    ap.add_argument("--version", default="")
    ap.add_argument("--worktree", action="store_true")
    ap.add_argument("--private-re", help="file holding the personal-string regex (one line), see PRIVATE above")
    ap.add_argument("--quiver", action="store_true", help="C711: write only the Quiver Launcher asset "
                    "Driver-1-Pro-<version>-windows-x64.zip (update-safe layout, see quiver_entries)")
    ap.add_argument("--layout", choices=["classic", "c762"], default="classic",
                    help="c762 (#293): Driver-1-Pro-<version>.zip = one program + README.txt on top, the rest in "
                         "'Driver 1 Pro files/'; plus the Quiver asset; the Installer zip only with --installer")
    ap.add_argument("--cc", help="--layout c762: the clang.exe of the pinned build tools (compiles the top program)")
    ap.add_argument("--installer", action="store_true", help="--layout c762: also write the Installer zip")
    ap.add_argument("--kit-upstream", required=True, help="unzipped Driver-Recomp-0.3.6-windows-x64.zip: the kit is compared "
                    "with the live tree (make_kit.py --check) and a stale kit is refused")
    ap.add_argument("--kit-tree", default=os.path.abspath(os.path.join(HERE, "..", "..")), help="the dev tree (default: this one)")
    ap.add_argument("--kit-build-dir", default="build-wip", help="dev build dir holding the compiled shaders, as for make_kit.py")
    ap.add_argument("--vulkan-sdk", default=os.environ.get("VULKAN_SDK", ""))
    a = ap.parse_args()
    if a.layout == "c762" and (not a.cc or not re.fullmatch(r"v?\d+\.\d+\.\d+([.-][0-9A-Za-z.]+)?", a.version or "")):
        raise SystemExit("--layout c762 needs --cc CLANG and --version like 0.3.0")
    if a.quiver and not re.fullmatch(r"v?\d+\.\d+\.\d+([.-][0-9A-Za-z.]+)?", a.version or ""):
        raise SystemExit("--quiver needs --version like 0.2.0 (the GitHub release tag without spaces)")
    pat = os.environ.get("D1P_PRIVATE_RE", "")
    if a.private_re:
        pat = open(a.private_re, encoding="utf-8").read().strip()
    private = re.compile(pat.encode(), re.I) if pat else None
    if not private:
        print("WARNING: no personal-string check (--private-re / D1P_PRIVATE_RE); use the scrubbed publish copy")
    shell = check_shell(a.shell)
    files = [(r, b) for r, b in repo_files(a.repo, a.worktree) if r not in WORK_DOCS]
    bad = [r for r, _ in files if os.path.splitext(r)[1].lower() in FORBIDDEN_EXT or "generated/" in r or "/work/" in r]
    priv = [r for r, b in files if private and (private.search(b) or private.search(r.encode()))]
    if bad or priv:
        raise SystemExit("refused: game-data-like files %s / personal strings in %s" % (bad[:8], priv[:8]))
    code = game_code_hits(files)
    if code:
        raise SystemExit("refused: compiled game code in %s" % code[:8])
    names = {r for r, _ in files}
    for need in ("install/backend.py", "install/bootstrap.ps1", "install/pins.json", "install/kit/overlay.json",
                 "install/setup/install.ps1", "install/setup/uninstall.ps1", "LICENSE", "install/defaults.env",
                 "install/recipe.txt", "install/exe_env.txt", "install/py_compat/cv2.py", "chicago/heapcheck.py", "chicago/c910_strips.py",
                 "chicago/c911_sea.py", "chicago/c911/c911_sea.c", "design/previews/c909/make_c909.py") + (
                 ("install/stub/d1p_start.c",) if a.layout == "c762" else ()):
        if need not in names:
            raise SystemExit("the repository snapshot lacks %s" % need)
    gates = release_gates(dict(files)) + kit_gate(dict(files), a.kit_upstream, a.kit_tree, a.kit_build_dir, a.vulkan_sdk)
    if gates:
        raise SystemExit("refused (#337 release gates):\n  " + "\n  ".join(gates))
    version = a.version or subprocess.run(["git", "-C", a.repo, "rev-parse", "--short", "HEAD"], capture_output=True,
                                          text=True).stdout.strip() + ("+wt" if a.worktree else "")
    blob = dict(files)
    tmpl = blob["install/kit/overlay/game.toml"]
    psx_lic = blob.get("runtime_patches/LICENSE-psxrecomp.txt")
    app = [  # (path inside the app folder, bytes)
        (APP_NAME + ".exe", shell),
        ("game.toml", tmpl),
        ("bios.cfg", b""),                     # empty = the free OpenBIOS (and no search for a BIOS outside the folder)
        ("driver1pro_install.txt", b"Driver 1 Pro install marker (C670): the launcher finds its tools next to it. "
                                   b"Do not delete.\r\n"),
        ("VERSION.txt", version.encode() + b"\r\n"),
        ("LICENSE.txt", blob["LICENSE"]),
        ("NOTICE.txt", NOTICE.replace("\n", "\r\n").encode()),
        ("README.txt", README.replace("\n", "\r\n").encode()),
    ]
    if psx_lic:
        app.append(("LICENSE-psxrecomp.txt", psx_lic))
    adir = os.path.join(a.shell, "assets")
    for d, _dirs, fs in os.walk(adir):
        for f in sorted(fs):
            p = os.path.join(d, f)
            app.append(("assets/" + os.path.relpath(p, adir).replace("\\", "/"), open(p, "rb").read()))
    app += [("driver_personal/" + r, b) for r, b in files]
    bad_paths, ign_paths = path_gate(app)                                             # C854 (#366)
    print("path gate: %d dev-only lines ignored in %d files" % (len(ign_paths), len({x.split(":")[0] for x in ign_paths})))
    if bad_paths:
        raise SystemExit("refused (C854 path gate: dev-PC paths in shipped configs):\n  " + "\n  ".join(bad_paths))
    os.makedirs(a.out, exist_ok=True)
    st = {"version": version, "assets": {}}

    def write_zip(name, entries):
        path = os.path.join(a.out, name)
        tmp = path + ".tmp"
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for rel, data in entries:
                zi = zipfile.ZipInfo(rel, date_time=(2026, 1, 1, 0, 0, 0))
                zi.compress_type = zipfile.ZIP_DEFLATED
                zi.external_attr = 0o644 << 16
                z.writestr(zi, data)
        os.replace(tmp, path)
        b = open(path, "rb").read()
        st["assets"][name] = {"sha256": sha256_bytes(b), "size": len(b), "files": len(entries)}
        print("%s: %d files, %.1f MB, sha256 %s" % (name, len(entries), len(b) / 1e6, sha256_bytes(b)[:16]))

    if a.layout == "c762":
        stub = build_stub(a.cc, blob["install/stub/d1p_start.c"], a.out)
        write_zip(c762_asset_name(version), c762_entries(app, version, stub, blob["install/defaults.env"]))
        write_zip(quiver_asset_name(version), quiver_entries(app, version, blob["install/defaults.env"]))   # C817 / C823
        if not a.installer:
            open(os.path.join(a.out, "release_manifest.json"), "w", encoding="utf-8").write(json.dumps(st, indent=1) + "\n")
            return 0
    if a.quiver:
        write_zip(quiver_asset_name(version), quiver_entries(app, version, blob["install/defaults.env"]))   # C817 / C823
        open(os.path.join(a.out, "release_manifest.json"), "w", encoding="utf-8").write(json.dumps(st, indent=1) + "\n")
        return 0
    inst = [("Install Driver 1 Pro.bat", blob["install/setup/Install Driver 1 Pro.bat"]),
            ("README.txt", README.replace("\n", "\r\n").encode())]
    for f in ("install.ps1", "uninstall.ps1", "Uninstall Driver 1 Pro.bat"):
        inst.append(("setup/" + f, blob["install/setup/" + f]))
    inst += [("setup/app/" + r, b) for r, b in app]
    write_zip(APP_NAME + " Installer.zip", inst)
    write_zip(APP_NAME + " Portable.zip", [(APP_NAME + "/" + r, b) for r, b in app])
    open(os.path.join(a.out, "release_manifest.json"), "w", encoding="utf-8").write(json.dumps(st, indent=1) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
