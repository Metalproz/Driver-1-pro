"""backend.py - C670 (Infrastructure #232): the shared install / tools / game-build backend of Driver 1 Pro.

Used by the installer wizard, the portable launcher's "Install required tools" and the launcher's Prepare step.
Everything lives inside ROOT (the install / portable folder): delete the folder = uninstalled.

    python backend.py tools --root ROOT            fetch (pinned + SHA-256) and set up upstream driver-recomp, the build
                                                   tools and the Python packages; apply the kit (our runtime changes)
    python backend.py check --root ROOT            one JSON line: which tools are present / missing (exit 0 = all ready)
    python backend.py build-game --root ROOT --disc CUE [--bios BIN]
                                                   game build from the player's Driver disc: exe patches, generate,
                                                   compile into ROOT/game (the shell launcher then forwards there)
    python backend.py prepare --root ROOT [--check] [--recipe NAME]
                                                   the launcher's Prepare (install mode): game build when due (disc from
                                                   ROOT/game.toml, the launcher's roster; BIOS from ROOT/settings.toml) +
                                                   the Driver 2 cities (setup_chicago --auto). --check: exit 0 ready /
                                                   10 due / 20 tools missing
    python backend.py build-shell --root ROOT      the launcher shell (no game code): release builder / CI

Progress for a UI: lines "@@STEP i/N text", "@@PCT n", "@@DONE", "@@FAIL plain-language text" on stdout; everything else
is detail (also written to ROOT/install_log.txt). Re-running continues: each finished step leaves a marker in
ROOT/tools/state/ and is skipped when its inputs are unchanged.
"""
from __future__ import annotations

import argparse
import hashlib
import http.client
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
import zipfile

# C814 (#337): never write bytecode next to the shipped sources. An update unzips changed .py files with the zip's fixed date
# (make_release: 2026-01-01); a same-size edit then keeps the old .pyc's (mtime, size) stamp and Python would run the old code
# (inputs / psxiso / recipe are imported here; their children import them too). Stale caches are removed in prepare().
sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
PINS = json.load(open(os.path.join(HERE, "pins.json"), encoding="utf-8"))
KIT = os.path.join(HERE, "kit")

LOG = None
T0 = time.time()
# polite by default (a player keeps using the PC during Prepare): compile jobs = half the cores, 2..8; parallel city
# conversions (0.6-1.2 GB each) = a quarter of the cores, 1..2. D1P_JOBS / D1P_CONV_JOBS override.
CPU = os.cpu_count() or 4
JOBS = int(os.environ.get("D1P_JOBS") or max(2, min(8, CPU // 2)))
CONV_JOBS = int(os.environ.get("D1P_CONV_JOBS") or max(1, min(2, CPU // 4)))


# C774 (Infrastructure #295, optimisation; CHI_C774=1, default OFF): parallel conversions by RAM too. One city conversion
# peaks at ~2.3 GB in use / 3.5 GB committed (measured: Chicago by day, 0.3.0 kit, 03.12.); two at once on an 8 GB PC page
# to disk for the whole hour. With the switch: at most one conversion per 3 GB above a 3 GB reserve (Windows + launcher):
# <= 8 GB -> 1, 9-11 GB -> 2 (the CPU rule's cap). Same output (conversions are independent), only the order of work
# changes. D1P_CONV_JOBS still wins; D1P_TEST_RAM_GB simulates a PC's RAM (tests).
def ram_gb():
    """physical RAM in GB (Windows GlobalMemoryStatusEx), None if unknown"""
    if os.environ.get("D1P_TEST_RAM_GB"):
        return float(os.environ["D1P_TEST_RAM_GB"])
    if os.name != "nt":
        return None
    try:
        import ctypes

        class MS(ctypes.Structure):
            _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong), ("ullTotalPhys", ctypes.c_ulonglong),
                        ("ullAvailPhys", ctypes.c_ulonglong), ("ullTotalPageFile", ctypes.c_ulonglong),
                        ("ullAvailPageFile", ctypes.c_ulonglong), ("ullTotalVirtual", ctypes.c_ulonglong),
                        ("ullAvailVirtual", ctypes.c_ulonglong), ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]
        m = MS()
        m.dwLength = ctypes.sizeof(m)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)):
            return m.ullTotalPhys / 2**30
    except Exception:  # noqa: BLE001
        pass
    return None


C774_NOTE = ""
# #337 (C820 B8): ON by default since the next release (CHI_C774=0 = the CPU rule only, as before): an 8 GB laptop with 8
# threads otherwise runs 2 conversions at ~3.5 GB committed each and pages for the whole hour. Same output, only fewer at once.
if os.environ.get("CHI_C774", "1") != "0" and not os.environ.get("D1P_CONV_JOBS"):
    _g = ram_gb()
    if _g:
        _by_ram = max(1, int((_g - 3.0) // 3.0))
        C774_NOTE = "C774: %.1f GB RAM -> up to %d parallel conversion(s) by RAM, %d by CPU" % (_g, _by_ram, CONV_JOBS)
        CONV_JOBS = max(1, min(CONV_JOBS, _by_ram))


def lower_priority():
    """BELOW_NORMAL for this process; every build / conversion child inherits it (Windows)."""
    if os.name == "nt":
        try:
            import ctypes
            k = ctypes.windll.kernel32
            k.GetCurrentProcess.restype = ctypes.c_void_p
            k.SetPriorityClass.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
            k.GetPriorityClass.argtypes = [ctypes.c_void_p]
            if k.GetPriorityClass(k.GetCurrentProcess()) != 0x00000040:   # already IDLE (lower): keep it
                k.SetPriorityClass(k.GetCurrentProcess(), 0x00004000)   # BELOW_NORMAL_PRIORITY_CLASS
        except Exception:  # noqa: BLE001
            pass


# ---------------------------------------------------------------------------------------------------------- reporting
def log(msg: str):
    line = "%s | %s" % (time.strftime("%Y-%m-%d %H:%M:%S"), msg)
    if LOG:
        with open(LOG, "a", encoding="utf-8") as f:
            f.write(line + "\n")


def say(tag: str, text: str = ""):
    print(("@@%s %s" % (tag, text)).rstrip(), flush=True)
    log("%s %s" % (tag, text))


class Fail(Exception):
    """A failure with a plain-language message for the player."""


def sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def mb(n: int) -> str:
    return "%d MB" % max(1, round(n / 1e6))


# C762 (Infrastructure #293, 02.12.): honest first-setup errors. CHI_C762_FIX=1 (default OFF = the old texts): a full disk
# is reported as a full disk (errno 28 / WinError 112 / 39), not as 'check your internet connection'.
def c762_fix() -> bool:
    v = os.environ.get("CHI_C762_FIX", "")
    return bool(v) and v[0] != "0"


def disk_full(e: BaseException) -> bool:
    return isinstance(e, OSError) and (getattr(e, "errno", None) == 28 or getattr(e, "winerror", None) in (39, 112))


def disk_full_text(root: str) -> str:
    drive = os.path.splitdrive(os.path.abspath(root))[0] or root
    try:
        free = shutil.disk_usage(root).free / 1e9
    except OSError:
        free = 0.0
    if os.environ.get("D1P_TEST_DISKFULL"):   # test aid: the simulated full disk
        free = 0.2
    return ("The disk is full: drive %s has only %.1f GB free. Driver 1 Pro needs about 4 GB free while it builds. "
            "Free up some space (for example empty the Recycle Bin), then press 'Try again'. Nothing is broken: "
            "finished parts are kept." % (drive, free))


def c762_low_disk(path: str) -> bool:
    """C762: a failed child on a drive with under 1 GB free is reported as a full disk."""
    if not c762_fix():
        return False
    try:
        return shutil.disk_usage(path).free < 1e9
    except OSError:
        return False


def replace_dir(src: str, dst: str):
    """os.replace of a freshly unpacked folder. C762 (#293, measured on a fresh walk): right after unpacking 800 MB of
    build tools Windows may still hold a few of the new files (virus scan / indexer) -> WinError 5 'Access is denied'.
    With CHI_C762_FIX=1 it waits and tries again for up to 2 minutes; otherwise one try, as before."""
    if not c762_fix():
        os.replace(src, dst)
        return
    t0 = time.time()
    while True:
        try:
            os.replace(src, dst)
            return
        except PermissionError as e:
            if time.time() - t0 > 120:
                raise
            log("rename of %s refused (%s): retrying" % (os.path.basename(dst), e))
            time.sleep(2)
            if os.path.isdir(dst) and not os.listdir(dst):   # an empty leftover target blocks the rename too
                shutil.rmtree(dst, ignore_errors=True)


def c762_test_diskfull(where: str):
    """test aid D1P_TEST_DISKFULL=<step> (tools / prepare): behave as if the disk ran full there."""
    if os.environ.get("D1P_TEST_DISKFULL", "") == where:
        raise OSError(28, "No space left on device (D1P_TEST_DISKFULL)")


# ---------------------------------------------------------------------------------------------------------- downloads
# C813 (Infrastructure #331, 06.12.): Python's TLS (OpenSSL) trusts only the root certificates already in the Windows store.
# A fresh PC (or one whose browser is Chrome / Firefox, which carry their own stores) may not have GitHub's (Sectigo E46,
# ISRG Root X1) or PyPI's (GlobalSign R46) root yet: urllib then fails with CERTIFICATE_VERIFY_FAILED, which looked like
# 'check your internet connection'. Windows' own curl.exe (Schannel) fetches missing roots itself, so a failed download is
# tried once more with it (inbox since Windows 10 1803); the SHA-256 pin check below stays. CHI_C813=0 = old behaviour.
def c813_is_tls(e) -> bool:
    import ssl
    x, seen = e, 0
    while x is not None and seen < 6:
        if isinstance(x, ssl.SSLError):           # SSLCertVerificationError is a subclass
            return True
        x = getattr(x, "reason", None) if isinstance(getattr(x, "reason", None), BaseException) else (x.__cause__ or x.__context__)
        seen += 1
    return "CERTIFICATE_VERIFY_FAILED" in str(e)


def c813_curl(pin: dict, tmp: str, err) -> bool:
    if os.environ.get("CHI_C813", "1") == "0" or os.name != "nt":
        return False
    curl = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32", "curl.exe")
    if not os.path.isfile(curl):
        return False
    say("INFO", "Trying the download again with Windows' own downloader ...")
    log("C813: retry %s with curl.exe after %r" % (pin["url"], err))
    cmd = [curl, "-L", "--fail", "--silent", "--show-error", "--retry", "2", "--connect-timeout", "60",
           "-A", "Driver1Pro-installer", "-o", tmp, pin["url"]]
    try:
        r = subprocess.run(cmd, stdin=subprocess.DEVNULL, capture_output=True, text=True, errors="replace", timeout=4 * 3600,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    except (OSError, subprocess.SubprocessError) as e2:
        log("C813: curl.exe could not run: %r" % e2)
        return False
    log("C813: curl.exe exit %d %s" % (r.returncode, (r.stderr or "").strip()[-400:]))
    return r.returncode == 0 and os.path.isfile(tmp)


def c813_fail_text(pin: dict, e) -> str:
    if c813_is_tls(e):
        return ("Could not make a secure connection to %s: Windows could not check its security certificate. Please make "
                "sure the PC's date and time are correct and Windows Update has run once, then try again. (%s)"
                % (pin["source"], e))
    return ("Could not download %s from %s. Please check your internet connection and try again. (%s)"
            % (pin["what"], pin["source"], e))


FETCH_TRIES = 4                 # C820 B7 (#337): attempts per file; waits 3 / 10 / 30 s between them
FETCH_WAITS = (3, 10, 30)


def _fetch_once(pin: dict, tmp: str, size) -> None:
    """one attempt: continue tmp (.part) with an HTTP Range request when it holds data and the server answers 206,
    else start from zero. Raises OSError / http.client.HTTPException on network trouble."""
    have = os.path.getsize(tmp) if os.path.isfile(tmp) else 0
    if size and have >= size:                     # complete or overlong leftover: the hash check decides / start over
        have = 0
    hdr = {"User-Agent": "Driver1Pro-installer"}
    if have:
        hdr["Range"] = "bytes=%d-" % have
    req = urllib.request.Request(pin["url"], headers=hdr)
    last = 0
    with urllib.request.urlopen(req, timeout=60) as r:
        resumed = have and getattr(r, "status", 200) == 206
        if have and not resumed:
            log("server ignored the resume request for %s: starting over" % pin["url"])
        got = have if resumed else 0
        total = (got + int(r.headers.get("Content-Length") or 0)) if resumed else int(r.headers.get("Content-Length") or size or 0)
        with open(tmp, "ab" if resumed else "wb") as f:
            while True:
                b = r.read(1 << 20)
                if not b:
                    break
                f.write(b)
                got += len(b)
                if total and time.time() - last > 0.5:
                    say("PCT", "%d" % (100 * got // total))
                    last = time.time()
        if total and got < total:                 # the server closed early without an exception
            raise http.client.IncompleteRead(b"", total - got)


def fetch(pin: dict, dest_dir: str) -> str:
    """Download pin['url'] into dest_dir; verify SHA-256. C820 B7 (#337): up to FETCH_TRIES attempts with waits; a dropped
    connection continues the .part file (HTTP Range) instead of starting the 209 MB build tools again; a .part that fails
    the checksum after a resume is fetched once more from zero. Still failing (or a TLS certificate error at once): C813's
    curl.exe way (#331), then its plain-language text."""
    os.makedirs(dest_dir, exist_ok=True)
    name = pin.get("file") or pin["url"].rsplit("/", 1)[1]
    out = os.path.join(dest_dir, name)
    if os.path.isfile(out) and sha256(out) == pin["sha256"]:
        log("cached %s" % out)
        return out
    size = pin.get("size")
    say("INFO", "Downloading %s%s from %s ..." % (pin["what"], " (%s)" % mb(size) if size else "", pin["source"]))
    tmp = out + ".part"
    fresh_retry = True
    err = None
    tries = int(os.environ.get("D1P_FETCH_TRIES") or FETCH_TRIES)   # test aid: fewer tries
    for attempt in range(tries):
        if attempt:
            wait = FETCH_WAITS[min(attempt - 1, len(FETCH_WAITS) - 1)] if not os.environ.get("D1P_FETCH_NOWAIT") else 0
            say("INFO", "The download of %s was interrupted; trying again in %d s (attempt %d of %d) ..." % (
                pin["what"], wait, attempt + 1, tries))
            time.sleep(wait)
        try:
            _fetch_once(pin, tmp, size)
        except urllib.error.HTTPError as e:       # 4xx / 5xx: a 416 (range past the end) = start over next time
            err = e
            log("download error %s: %r" % (pin["url"], e))
            if e.code == 416 and os.path.isfile(tmp):
                os.remove(tmp)
            if 400 <= e.code < 500 and e.code not in (408, 416, 429):
                break                             # not found / forbidden: retrying will not help
            continue
        except (OSError, http.client.HTTPException) as e:
            err = e
            log("download error %s: %r" % (pin["url"], e))
            if c762_fix() and disk_full(e):
                raise Fail(disk_full_text(dest_dir))
            if c813_is_tls(e):
                break                             # a certificate problem does not go away by retrying: curl.exe below
            continue
        if sha256(tmp) == pin["sha256"]:
            os.replace(tmp, out)
            return out
        os.remove(tmp)
        err = None
        log("checksum mismatch for %s (attempt %d)" % (pin["url"], attempt + 1))
        if not fresh_retry:
            break
        fresh_retry = False
    if err is None:
        raise Fail("The download of %s was damaged or changed (checksum mismatch). Please try again later."
                   % pin["what"])
    if os.path.isfile(tmp):
        os.remove(tmp)                            # curl.exe writes the whole file
    if not c813_curl(pin, tmp, err):              # C813 (#331): second way, Windows' own TLS
        raise Fail(c813_fail_text(pin, err))
    if sha256(tmp) != pin["sha256"]:
        os.remove(tmp)
        raise Fail("The download of %s was damaged or changed (checksum mismatch). Please try again later."
                   % pin["what"])
    os.replace(tmp, out)
    return out


def unzip(zpath: str, dest: str):
    with zipfile.ZipFile(zpath) as z:
        z.extractall(dest)


# ---------------------------------------------------------------------------------------------------------- state
def state_dir(root: str) -> str:
    d = os.path.join(root, "tools", "state")
    os.makedirs(d, exist_ok=True)
    return d


def done(root: str, step: str, key: str) -> bool:
    p = os.path.join(state_dir(root), step + ".done")
    return os.path.isfile(p) and open(p, encoding="utf-8").read().strip() == key


def mark(root: str, step: str, key: str):
    open(os.path.join(state_dir(root), step + ".done"), "w", encoding="utf-8").write(key + "\n")


def kit_key() -> str:
    return hashlib.sha256(open(os.path.join(KIT, "overlay.json"), "rb").read()).hexdigest()[:16]


# ---------------------------------------------------------------------------------------------------------- tools
def py_exe(root: str) -> str:
    return os.path.join(root, "tools", "python", "python.exe")


def toolchain_dir(root: str) -> str:
    return os.path.join(root, "tools", "cmake-clang-v1")


def step_upstream(root: str, dl: str, force: bool = False):
    pin = PINS["upstream"]
    if not force and done(root, "upstream", pin["sha256"]) and \
            os.path.isfile(os.path.join(root, "psxrecomp", "psxrecomp_cli.py")):
        return
    z = fetch(pin, dl)
    say("INFO", "Unpacking Driver Recompiled 0.3.6 ...")
    tmp = os.path.join(root, "tools", "upstream.tmp")
    shutil.rmtree(tmp, ignore_errors=True)
    unzip(z, tmp)
    # upstream files go to ROOT; player files (saves, settings, game.toml roster, mods state) are never overwritten
    keep = {"game.toml", "settings.toml", "game_options.toml"}
    skip = {"Driver_Recompiled.exe"}            # upstream's own setup host: Driver 1 Pro's shell is 'Driver 1 Pro.exe'
    for d, _dirs, files in os.walk(tmp):
        for f in files:
            src = os.path.join(d, f)
            rel = os.path.relpath(src, tmp)
            dst = os.path.join(root, rel)
            if (rel in keep and os.path.exists(dst)) or rel in skip:
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
    shutil.rmtree(tmp, ignore_errors=True)
    mark(root, "upstream", pin["sha256"])
    # the kit must be re-applied over a fresh upstream copy
    p = os.path.join(state_dir(root), "kit.done")
    if os.path.exists(p):
        os.remove(p)


def step_kit(root: str, dl: str):
    """Overlay our psxrecomp / recomp-ui / project files. Refuses an upstream base it does not know."""
    key = kit_key()
    if done(root, "kit", key):
        return
    if os.path.isfile(os.path.join(state_dir(root), "kit.done")):   # update: another kit was applied before
        step_upstream(root, dl, force=True)
    say("INFO", "Adding Driver 1 Pro's changes to the game framework ...")
    m = json.load(open(os.path.join(KIT, "overlay.json"), encoding="utf-8"))
    bad = []
    for rel, rec in sorted(m["files"].items()):
        dst = os.path.join(root, rel)
        if rel == "game.toml" and os.path.exists(dst):
            continue                                          # the player's roster lives there: merged below
        if os.path.exists(dst):
            if rec["upstream_sha256"] is None:
                continue                                      # our own file (not in upstream): an older kit's copy is replaced
            have = sha256(dst)
            if have not in (rec["upstream_sha256"], rec["sha256"]):
                bad.append(rel)
                continue
        elif rec["upstream_sha256"] is not None:
            bad.append(rel + " (missing)")
            continue
    if bad:
        log("kit base mismatch: %s" % bad)
        raise Fail("Some framework files are not the expected Driver Recompiled 0.3.6 versions (%d files, e.g. %s). "
                   "Delete the folder 'psxrecomp' in the install folder and run the setup again." % (len(bad), bad[0]))
    for rel, rec in sorted(m["files"].items()):
        dst = os.path.join(root, rel)
        src = os.path.join(KIT, "overlay", rel)
        if rel == "game.toml" and os.path.exists(dst):
            merge_game_toml(src, dst)
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(src, dst)
    mark(root, "kit", key)
    invalidate_stale_game(root)


def merge_game_toml(template: str, dst: str):
    """New template + the player's own [game] discs / disc_serials lines (written by the launcher)."""
    keep = [ln for ln in open(dst, encoding="utf-8").read().splitlines(keepends=True)
            if ln.split("=", 1)[0].strip() in ("discs", "disc_serials")]
    out = []
    for ln in open(template, encoding="utf-8").read().splitlines(keepends=True):
        out.append(ln)
        if ln.split("=", 1)[0].strip() == "exe" and keep:
            out.extend(keep)
            keep = []
    tmp = dst + ".tmp"
    open(tmp, "w", encoding="utf-8", newline="").write("".join(out))
    os.replace(tmp, dst)


def step_toolchain(root: str, dl: str):
    pin = PINS["toolchain"]
    td = toolchain_dir(root)
    if done(root, "toolchain", pin["sha256"]) and os.path.isfile(os.path.join(td, "bin", "cmake.exe")):
        return
    z = fetch(pin, dl)
    say("INFO", "Unpacking the build tools (about 800 MB, this takes a few minutes) ...")
    shutil.rmtree(td, ignore_errors=True)
    unzip(z, td + ".tmp")
    replace_dir(td + ".tmp", td)
    mark(root, "toolchain", pin["sha256"])


def step_wheels(root: str, dl: str):
    key = hashlib.sha256("".join(w["sha256"] for w in PINS["wheels"]).encode()).hexdigest()[:16]
    if done(root, "wheels", key):
        return
    files = [fetch(w, os.path.join(dl, "wheels")) for w in PINS["wheels"]]
    pip = files[0]
    say("INFO", "Installing the Python packages (NumPy, Pillow, SciPy) ...")
    site = os.path.join(root, "tools", "python", "Lib", "site-packages")
    cmd = [py_exe(root), os.path.join(pip, "pip"), "install", "--no-index", "--no-deps", "--disable-pip-version-check",
           "--no-warn-script-location", "--upgrade", "--target", site] + files[1:]
    run(cmd, "installing the Python packages", cwd=root)
    mark(root, "wheels", key)


SITE_PY = (
    "import os, sys\n"
    "_a = sys.argv[0] if sys.argv else ''\n"
    "if _a == '-c':\n"
    "    sys.path.insert(0, os.getcwd())\n"
    "elif _a and _a != '-m' and os.path.isfile(_a):\n"
    "    sys.path.insert(0, os.path.dirname(os.path.abspath(_a)))\n")


def ensure_site(root: str):
    """#391: the package's menu pictures (C206) run as 'python -c' from their own folder and use a few OpenCV calls; the embedded
    Python found neither, so every player's city list kept Los Angeles' picture. Refreshed at every Prepare, because an
    update keeps the Python that is already unpacked (bootstrap.ps1 marker)."""
    site = os.path.join(root, "tools", "python", "Lib", "site-packages")
    if not os.path.isdir(site):
        return
    want = {"sitecustomize.py": SITE_PY.encode("ascii"),
            "cv2.py": open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "py_compat", "cv2.py"), "rb").read()}
    for name, data in want.items():
        p = os.path.join(site, name)
        if not os.path.isfile(p) or open(p, "rb").read() != data:
            with open(p, "wb") as fh:
                fh.write(data)
            log("python: %s refreshed" % name)


def tool_status(root: str) -> dict:
    return {
        "python": os.path.isfile(py_exe(root)),
        "packages": done(root, "wheels", hashlib.sha256("".join(w["sha256"] for w in PINS["wheels"]).encode())
                         .hexdigest()[:16]),
        "framework": done(root, "upstream", PINS["upstream"]["sha256"]),
        "kit": done(root, "kit", kit_key()),
        "build_tools": done(root, "toolchain", PINS["toolchain"]["sha256"]),
    }


# ---------------------------------------------------------------------------------------------------------- running
def clean_env(root: str) -> dict:
    """The build environment: Windows defaults + our tools only; no CHI_* / PSX_* switches leak in."""
    keep = ("SYSTEMROOT", "SYSTEMDRIVE", "WINDIR", "COMSPEC", "PATHEXT", "TEMP", "TMP", "USERPROFILE", "LOCALAPPDATA",
            "APPDATA", "HOMEDRIVE", "HOMEPATH", "NUMBER_OF_PROCESSORS", "PROCESSOR_ARCHITECTURE", "OS", "USERNAME")
    env = {k: v for k, v in os.environ.items() if k.upper() in keep}
    win = env.get("SYSTEMROOT", r"C:\Windows")
    tc = toolchain_dir(root)
    env["PATH"] = os.pathsep.join([os.path.join(root, "tools", "python"), os.path.join(tc, "bin"),
                                   os.path.join(win, "System32"), win,
                                   os.path.join(win, "System32", "WindowsPowerShell", "v1.0")])
    env["RETCOMM_TOOLCHAIN_DIR"] = tc                  # psxrecomp uses this pack; nothing goes to %LOCALAPPDATA%
    env["RETCOMM_TOOLCHAIN_CACHE"] = os.path.join(root, "tools", "cache")
    env["RETCOMM_DATA_HOME"] = os.path.join(root, "tools", "cache")
    env["CMAKE_BUILD_PARALLEL_LEVEL"] = str(JOBS)               # psxrecomp_cli rebuild: cmake --build --parallel
    env["CHI_RECIPE_JOBS"] = str(CONV_JOBS)                     # recipe.py default_jobs: parallel city conversions
    env["CCACHE_DIR"] = os.path.join(root, "tools", "ccache")   # the pack's ccache: inside ROOT, not %LOCALAPPDATA%
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    env["PYTHONUTF8"] = "1"
    return env


def run(cmd, what: str, cwd: str, env=None, root=None):
    log("run (%s): %s" % (what, subprocess.list2cmdline(cmd)))
    t = time.time()
    p = subprocess.Popen(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         text=True,
                         encoding="utf-8", errors="replace",
                         creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    tail = []
    for line in p.stdout:
        line = line.rstrip()
        log("  " + line)
        tail = (tail + [line])[-12:]
    rc = p.wait()
    log("exit %d after %.0f s (%s)" % (rc, time.time() - t, what))
    if rc:
        if c762_low_disk(cwd):                 # C762: a child that failed on a nearly full disk
            raise Fail(disk_full_text(cwd))
        raise Fail("Something went wrong while %s (error %d). The details are in install_log.txt." % (what, rc))


# ---------------------------------------------------------------------------------------------------------- game build
def extract_boot_exe(root: str, cue: str) -> str:
    """disc/SLUS_008.42.orig + SYSTEM.CNF from the player's Driver disc (no copy of the 750 MB image)."""
    sys.path.insert(0, os.path.join(root, "driver_personal", "chicago"))
    import inputs  # noqa: E402  (the same identification the launcher uses)
    import psxiso  # noqa: E402
    kind = inputs.identify(cue)
    if kind != "d1":
        raise Fail("This disc image is not Driver (USA) version 1.1 (SLUS-00842).")
    d = os.path.join(root, "disc")
    os.makedirs(d, exist_ok=True)
    for name, out in (("SLUS_008.42", "SLUS_008.42.orig"), ("SYSTEM.CNF", "SYSTEM.CNF")):
        with psxiso.Disc(cue) as disc:
            data = disc.get(name)
        tmp = os.path.join(d, out + ".tmp")
        open(tmp, "wb").write(data)
        os.replace(tmp, os.path.join(d, out))
    return os.path.join(d, "SLUS_008.42.orig")


def c810_switch(name: str) -> bool:
    """#336: a default-OFF switch NAME=1 from the environment or the shipped defaults.env (CHI_C810, CHI_C821)."""
    if os.environ.get(name) == "1":
        return True
    f = os.path.join(HERE, "defaults.env")
    return os.path.isfile(f) and any(ln.strip() == name + "=1" for ln in open(f, encoding="utf-8-sig"))


def c810_cmake(prefix: str = "") -> list:
    """C810 (#336): CHI_C810=1 -> the exe gets the UTF-8 code page manifest (runtime.cmake PSX_UTF8_ACP), so a folder with
    a non-ASCII name does not kill it at start. Default OFF = no flag, as before."""
    return [prefix + "-DPSX_UTF8_ACP=ON"] if c810_switch("CHI_C810") else []


# C832 (Infrastructure #345, user 08.12.): 'Bug report recording' (Mods feature driver.personal / dev-tools, old name
# 'Developer recording tools') starts OFF for NEW players only. The manifest default stays ON, so dev trees, probes and every
# existing install keep what they have. New player = the game's FIRST build in this folder: no game/settings.toml (the
# launcher's picks are copied there on that build, C711 writes it at the game's first start) and no game/mods/state.toml
# yet. Then game/mods/state.toml gets one explicit 'dev-tools off' entry (the runtime's ModPackageManager format 2; the Mods
# page shows it off and can switch it on). An update / rebuild of an existing copy never writes it. CHI_C832=1 (environment
# or the shipped defaults.env; default OFF in source).
C832_STATE = ('format_version = 2\n\n[[package]]\nid = "driver.personal"\n\n'
              '[[feature]]\npackage_id = "driver.personal"\nid = "dev-tools"\nenabled = false\n')


# C763 (Infrastructure #405, user 02.12.): the Mods options a new player starts with, by PC profile. The launcher decides
# the profile at the very first start (main.cpp c711_first_run_settings, c763_profile.h) and leaves it in
# ROOT/driver1pro_profile.txt; no such file (older copies, CHI_C763 off) = no options, as before. CHI_C763=1, default OFF.
C763_MODS = {"full": ("smooth-edges", "uncap-gpu", "extra-draw", "hires-tex"),   # hires-tex = 'Max Quality (PC only)'
             "normal": ("smooth-edges", "uncap-gpu"),                            # uncap-gpu = 'Steady frame rate'
             "light": ()}


def c763_mods(root: str) -> tuple:
    """C763: the driver.personal features to switch on for this new player."""
    if not c810_switch("CHI_C763"):
        return ()
    try:
        first = open(os.path.join(root, "driver1pro_profile.txt"), encoding="utf-8", errors="replace").readline()
    except OSError:
        return ()
    key, _, val = first.partition("=")
    return C763_MODS.get(val.strip(), ()) if key.strip() == "profile" else ()


def c832_new_player_mods(root: str, first_build: bool) -> bool:
    """C832: a new player's game Mods state with 'Bug report recording' off (see above). True = written."""
    on = c763_mods(root) if first_build else ()
    c832 = c810_switch("CHI_C832")
    if not first_build or not (c832 or on):
        return False
    d = os.path.join(root, GAME_DIR, "mods")
    p = os.path.join(d, "state.toml")
    if os.path.exists(p):
        return False
    os.makedirs(d, exist_ok=True)
    tmp = p + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write(C832_STATE if c832 else 'format_version = 2\n\n[[package]]\nid = "driver.personal"\n')
        for feat in on:
            f.write('\n[[feature]]\npackage_id = "driver.personal"\nid = "%s"\nenabled = true\n' % feat)
    os.replace(tmp, p)
    if c832:
        log("C832: new player: Mods 'Bug report recording' (dev-tools) starts off (%s)" % p)
    if on:
        log("C763: new player: Mods options on by PC profile: %s" % ", ".join(on))
    return True


GAME_CFLAGS = "-flto=thin -DPSX_C809_PGXP_INLINE=1 -DPSX_C348_CYCSPLIT=1"   # #365: + C348 (probe 77 / 77b exe flags, host timing
#                                                                          code layout only, guest cycles identical)
# C814 (#337): the code state the objects in a build folder were compiled from (game_code_key). ninja decides by file dates
# only, and an update's sources carry the zip's fixed old date (make_release: 2026-01-01), older than last month's objects:
# without this the "rebuilt" game links the OLD objects. A different or missing stamp next to existing objects = remove the
# build intermediates (upstream psxrecomp_cli prune_after_rebuild's list) so every file is compiled again; ccache (content
# hashes, ROOT/tools/ccache) keeps that quick for unchanged files. Settings, saves, mods, packages in the folder stay.
OBJ_STAMP = "driver1pro_objects.txt"
BUILD_INTERMEDIATES = ("CMakeFiles", ".ninja_deps", ".ninja_log", "CMakeCache.txt", "cmake_install.cmake", "build.ninja",
                       "compile_commands.json")


def wipe_stale_objects(root: str, build_dir: str, code_key):
    if not code_key or not os.path.isdir(os.path.join(build_dir, "CMakeFiles")):
        return
    sp = os.path.join(build_dir, OBJ_STAMP)
    have = open(sp, encoding="utf-8").read().strip() if os.path.isfile(sp) else ""
    if have == code_key:
        return
    log("C814: objects in %s are from code state %s, now %s: removing the build intermediates" % (
        build_dir, have or "unknown (older release)", code_key))
    for name in BUILD_INTERMEDIATES:
        p = os.path.join(build_dir, name)
        if os.path.isdir(p):
            shutil.rmtree(p)
        elif os.path.isfile(p):
            os.remove(p)
    if os.path.isfile(sp):
        os.remove(sp)


def clear_pycache(root: str) -> int:
    """C814 (#337): remove __pycache__ folders under ROOT/driver_personal (stale bytecode from an older release; this backend
    writes none since then). Returns the number removed."""
    n = 0
    for d, dirs, _fs in os.walk(os.path.join(root, "driver_personal")):
        if "__pycache__" in dirs:
            shutil.rmtree(os.path.join(d, "__pycache__"), ignore_errors=True)
            dirs.remove("__pycache__")
            n += 1
        dirs[:] = [x for x in dirs if x not in ("work", ".git")]
    return n


def build_game(root: str, cue: str, bios, build_dir: str = "game", step_of=None, code_key=None):
    env = clean_env(root)
    py = py_exe(root)
    cli = os.path.join(root, "psxrecomp", "psxrecomp_cli.py")
    steps = [
        ("Reading the game program from your Driver disc", None),
        ("Applying Driver 1 Pro's engine changes", None),
        ("Translating the game into C code (a few seconds)", None),
        ("Compiling the game (about 1 minute on a fast PC, longer on a laptop)", None),
    ]
    off, n = step_of or (0, len(steps))
    pct = {1: 1, 2: 2, 3: 3, 4: 4}            # overall % at each step start inside prepare (game 0-10 %, cities 10-100 %)

    def step(i):
        say("STEP", "%d/%d %s" % (off + i, n, steps[i - 1][0]))
        if step_of:
            say("PCT", "%d" % pct[i])

    step(1)
    extract_boot_exe(root, cue)
    step(2)
    # C762 (#293): install/exe_env.txt (KEY=VALUE lines) = the exe patch switches of the released probe that are not
    # exe_patches.py defaults (e.g. CHI_C758_EXE=1 for probe 70); no file = the defaults, as before
    xenv = dict(env)
    xfile = os.path.join(HERE, "exe_env.txt")
    if os.path.isfile(xfile):
        for line in open(xfile, encoding="utf-8-sig"):
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                xenv[k.strip()] = v.strip()
        log("exe patch switches from exe_env.txt: %s" % sorted(set(xenv) - set(env)))
    run([py, os.path.join(root, "driver_personal", "chicago", "exe_patches.py"), os.path.join(root, "disc", "SLUS_008.42.orig"),
         "--apply", os.path.join(root, "disc", "SLUS_008.42")], "applying the engine changes", cwd=root, env=xenv)
    step(3)
    g = [py, cli, "generate", "--project-root", root, "--config", os.path.join(root, "game.toml"), "--disc", cue,
         "--no-toolchain-download"]
    if bios:
        g += ["--bios", bios]
    run(g, "translating the game", cwd=root, env=env)
    step(4)
    rb = [py, cli, "rebuild", "--project-root", root, "--config", os.path.join(root, "game.toml"), "--build-dir",
          os.path.join(root, build_dir), "--target", "psx-runtime", "--exe-basename", "Driver_Recompiled", "--disc", cue,
          "--no-pgo", "--no-toolchain-download",
          "--cmake-extra=-DPSX_VK_PREBUILT_DIR=%s" % os.path.join(root, "driver_personal", "install", "kit").replace("\\", "/"),
          "--cmake-extra=-DPSX_PYTHON=%s" % py.replace("\\", "/"),
          # the dev builds' flags (build-wip / build-test: ThinLTO + lld) + C809 (#337): the probe-75 exe's inline PGXP call
          # sites (devtest/infra328/tools/mkbuild809.sh: -DPSX_C809_PGXP_INLINE=1 for every TU; inert unless PSX_C809_PGXP=1)
          "--cmake-extra=-DCMAKE_C_FLAGS=%s" % GAME_CFLAGS, "--cmake-extra=-DCMAKE_CXX_FLAGS=%s" % GAME_CFLAGS,
          "--cmake-extra=-DCMAKE_EXE_LINKER_FLAGS=-flto=thin -fuse-ld=lld"] + c810_cmake(prefix="--cmake-extra=")
    wipe_stale_objects(root, os.path.join(root, build_dir), code_key)
    run(rb, "compiling the game", cwd=root, env=env)
    if code_key:
        open(os.path.join(root, build_dir, OBJ_STAMP), "w", encoding="utf-8").write(code_key + "\n")
    # C670: the shipped default switches (= the approved probe's run_env), read by main.cpp at start
    shutil.copyfile(os.path.join(HERE, "defaults.env"), os.path.join(root, build_dir, "driver1pro_defaults.env"))
    if not step_of:
        say("DONE", "The game is built: %s" % os.path.join(root, build_dir, "Driver_Recompiled.exe"))


# ---------------------------------------------------------------------------------------------------------- prepare
GAME_DIR = "game"   # the installed game build (not the dev tree's frozen release folder name: its guards refuse it)
CODE_EXT = (".c", ".cpp", ".h", ".inl")


def game_code_key(root: str) -> str:
    """What the built game exe depends on besides the disc: the kit, our plugin sources, the exe patches, the seeds and
    recompiler hooks, the shipped defaults. A change (update) makes the game build due again."""
    h = hashlib.sha256(kit_key().encode())
    h.update(GAME_CFLAGS.encode())            # #337: the compile flags (C809 inline define) are part of the code state
    dp = os.path.join(root, "driver_personal")
    files = [os.path.join(dp, "chicago", "exe_patches.py"), os.path.join(HERE, "defaults.env"),
             os.path.join(root, "seeds", "ghidra_funcs.txt"),
             os.path.join(HERE, "exe_env.txt")]   # C762 (#293): no file = key unchanged (skipped below)
    for d, dirs, fs in os.walk(dp):
        dirs[:] = sorted(x for x in dirs if x not in ("work", "__pycache__", "out", "graphify-out", "findings", "design",
                                                       "install"))
        for f in sorted(fs):
            if f.endswith(CODE_EXT):
                files.append(os.path.join(d, f))
    for f in files:
        if os.path.isfile(f):
            h.update(os.path.relpath(f, root).replace("\\", "/").encode() + b"\0")
            h.update(open(f, "rb").read())
    gt = os.path.join(root, "game.toml")
    if os.path.isfile(gt):
        for ln in open(gt, encoding="utf-8"):
            if ln.split("=", 1)[0].strip() == "mod_function_entry_funcs":
                h.update(ln.encode())
    return h.hexdigest()[:16]


def invalidate_stale_game(root: str):
    """After an update: a game exe built from older code must not start (the shell would forward to it): it is moved
    aside, settings / saves / packages in the build folder stay, and the launcher's Prepare builds it again."""
    exe = os.path.join(root, GAME_DIR, "Driver_Recompiled.exe")
    p = os.path.join(state_dir(root), "game.done")
    if not os.path.isfile(exe) or not os.path.isfile(p):
        return
    have = open(p, encoding="utf-8").read().strip().split("|")[0]
    if have != game_code_key(root):
        os.replace(exe, exe + ".old")
        say("INFO", "The game will be built again after this update (Prepare).")


def remark_if_stale(root: str) -> bool:
    """C820 R7 (#337): ROOT/game's exe is current (game.done = game_code_key: kit, C sources, exe patches, defaults), but
    setup_chicago's binding (chicago_exe.json) also hashes the converter / package scripts. An update that changes only those
    left the binding stale -> setup_chicago --auto skipped the package ('left as is', exit 0) and prepare --check called the
    release ready: the player kept the old cities. Re-bind the current exe to today's code; the recipe stamp (which hashes the
    same scripts) then makes the cities due. True when it re-marked."""
    exe = os.path.join(root, GAME_DIR, "Driver_Recompiled.exe")
    if not os.path.isfile(exe):
        return False
    env = clean_env(root)
    env["CHI_GAME_TOML"] = os.path.join(root, "game.toml")
    chicago = os.path.join(root, "driver_personal", "chicago")
    code = ("import sys\n"
            "sys.path.insert(0, '.')   # the embedded Python (._pth) does not add the working folder\n"
            "import setup_chicago as s\n"
            "p = s.binding_problem(sys.argv[1])\n"
            "print('BOUND' if not p else 'STALE ' + p)\n")
    r = subprocess.run([py_exe(root), "-c", code, os.path.join(root, GAME_DIR)], cwd=chicago, env=env,
                       stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace",
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    out = (r.stdout or "").strip().splitlines()
    state = out[-1] if out else "error %d %s" % (r.returncode, (r.stderr or "")[-200:])
    if state == "BOUND":
        return False
    # callers only come here with game_ok (game.done = this code state): the backend built this exe, so it is the one to bind
    log("C820: re-binding the current game exe to today's code (%s)" % state)
    run([py_exe(root), os.path.join(chicago, "setup_chicago.py"), "--mark", os.path.join(root, GAME_DIR)],
        "binding the game to its cities package", cwd=chicago, env=env)
    return True


def roster_d1(root: str) -> str:
    """The Driver disc the launcher registered (ROOT/game.toml [game] discs)."""
    os.environ["CHI_GAME_TOML"] = os.path.join(root, "game.toml")
    sys.path.insert(0, os.path.join(root, "driver_personal", "chicago"))
    import inputs  # noqa: E402
    p = inputs.registry().get("d1")
    if not p or not os.path.isfile(p):
        raise Fail("Add your Driver disc first (Disc setup), then press Prepare again.")
    return p


def chosen_bios(root: str):
    """The player's own BIOS when the launcher's BIOS step picked one (C670_BIOS from the launcher, else ROOT/settings.toml
    [bios] path), else None (= the included free OpenBIOS)."""
    env = os.environ.get("C670_BIOS", "").strip()
    if env:
        return env if os.path.isfile(env) else None
    st = os.path.join(root, "settings.toml")
    if not os.path.isfile(st):
        return None
    sec = ""
    for ln in open(st, encoding="utf-8", errors="replace"):
        t = ln.strip()
        if t.startswith("["):
            sec = t
        elif sec == "[bios]" and t.split("=", 1)[0].strip() == "path":
            v = t.split("=", 1)[1].strip().strip('"')
            return v if v and os.path.isfile(v) else None
    return None


def sync_roster_back(root: str):
    """The game exe's own launcher writes ROOT/game/game.toml; keep ROOT/game.toml (the build's source) current."""
    a, b = os.path.join(root, "game.toml"), os.path.join(root, GAME_DIR, "game.toml")
    if not (os.path.isfile(a) and os.path.isfile(b) and os.path.getmtime(b) > os.path.getmtime(a)):
        return
    roster = [ln for ln in open(b, encoding="utf-8").read().splitlines(keepends=True)
              if ln.split("=", 1)[0].strip() in ("discs", "disc_serials")]
    if not roster:
        return
    out, put = [], False
    for ln in open(a, encoding="utf-8").read().splitlines(keepends=True):
        if ln.split("=", 1)[0].strip() in ("discs", "disc_serials"):
            continue
        out.append(ln)
        if ln.split("=", 1)[0].strip() == "exe" and not put:
            out.extend(roster)
            put = True
    tmp = a + ".tmp"
    open(tmp, "w", encoding="utf-8", newline="").write("".join(out))
    os.replace(tmp, a)


# typical seconds per city part when the recipe carries no measured cost (C673 fills recipe["cost"]): the reference PC,
# one conversion at a time; only used to move the bar between parts, never shown as a promise
PART_SECONDS = {"chi": 800, "rio": 1400, "hav": 700, "vegas": 400}


def city_parts(root: str, recipe):
    """[(level name, plain name, typical seconds)] in the order the recipe converts them (one at a time); [] if unknown."""
    try:
        chicago = os.path.join(root, "driver_personal", "chicago")
        if chicago not in sys.path:
            sys.path.insert(0, chicago)
        import recipe as rmod  # noqa: E402  (the installed copy's own recipe.py)
        rec = rmod.load(rmod.resolve(recipe))
        cost = rec.get("cost") or {}
        out = []
        for name, _deps in rmod._schedule(rec["levels"]):
            m = rmod.LEVEL_RE.match(name)
            city = m.group(1) if m else "chi"
            pretty = rmod.pretty(name)
            if pretty.startswith("Vegas"):
                pretty = "Las " + pretty
            out.append((name, pretty, float(cost.get(name) or PART_SECONDS.get(city, 800))))
        return out
    except Exception as e:  # noqa: BLE001  (a newer / older recipe.py: plain progress then)
        log("city part list unavailable: %r" % (e,))
        return []


def cities(root: str, check: bool, step: int, n: int, recipe) -> int:
    """setup_chicago --auto for the game build folder (the Driver 2 cities package). Progress relayed as @@ lines, plus a
    ticker every 5 s: 'part 7 of 16: Chicago by night, running for 3 min' and a percentage that moves inside the part
    (finished parts are reported by the recipe; the one in work is the next of its order)."""
    import threading
    env = clean_env(root)
    env["CHI_GAME_TOML"] = os.path.join(root, "game.toml")
    env["PYTHONUNBUFFERED"] = "1"
    if recipe:
        env["CHI_PLAYER_RECIPE"] = recipe          # C671 hook: setup_chicago's recipe = an approved probe (when it exists)
    cmd = [py_exe(root), "-u", os.path.join(root, "driver_personal", "chicago", "setup_chicago.py"), "--auto",
           "--build-dir", os.path.join(root, GAME_DIR)] + (["--check"] if check else [])
    log("run (cities%s): %s" % (" check" if check else "", subprocess.list2cmdline(cmd)))
    if C774_NOTE:
        log(C774_NOTE + " -> %d" % CONV_JOBS)
    p = subprocess.Popen(cmd, cwd=os.path.join(root, "driver_personal", "chicago"), env=env, stdin=subprocess.DEVNULL,
                         stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
                         creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    base, span = 10.0, 90.0                    # the cities take most of Prepare's time
    parts = [] if check or not recipe else city_parts(root, recipe)
    total = len(parts) or 16
    st = {"done": set(), "count": 0, "t_part": time.time(), "phase": "parts", "stop": False}
    lock = threading.Lock()

    def current():
        for name, pretty, sec in parts:
            if name not in st["done"]:
                return name, pretty, sec
        return None

    def tick():
        while not st["stop"]:
            time.sleep(5)
            with lock:
                if st["stop"] or st["phase"] != "parts":
                    continue
                cur = current()
                el = time.time() - st["t_part"]
                mins = int(el // 60)
                run = "running for %d min" % mins if mins else "just started"
                k = st["count"]
                if cur:
                    frac = min(0.95, el / max(60.0, cur[2]))
                    say("STEP", "%d/%d Driver 2 cities: part %d of %d: %s, %s" % (step, n, k + 1, total, cur[1], run))
                else:
                    frac = min(0.95, el / 900.0)
                    say("STEP", "%d/%d Driver 2 cities: part %d of %d, %s" % (step, n, min(k + 1, total), total, run))
                say("PCT", "%d" % (base + span * 0.9 * (k + frac) / total))

    th = None
    if not check and parts:   # C762 (#293): the part list for the new guide's checklist (older shells ignore @@ tags)
        say("PARTS", "|".join(pp for _n, pp, _s in parts))
    if not check:
        th = threading.Thread(target=tick, daemon=True)
        th.start()
    try:
        for line in p.stdout:
            t = line.strip()
            log("  " + t)
            if check or not t:
                continue
            with lock:
                if t.startswith("[") and "]" in t and "/" in t[:t.index("]")]:
                    try:
                        i, k = t[1:t.index("]")].split("/")
                        what = t[t.index("]") + 1:].strip()
                        if what.startswith("Vegas"):
                            what = "Las " + what
                        for name, pretty, _sec in parts:   # the recipe reports a part when it is FINISHED
                            if pretty == what and name not in st["done"]:
                                st["done"].add(name)
                                say("PARTDONE", pretty)
                                break
                        st["count"] = int(i)
                        total = max(total, int(k))
                        st["t_part"] = time.time()
                        nxt = current()
                        say("STEP", "%d/%d Driver 2 cities: %s of %s parts done%s" % (
                            step, n, i, k, ("; now %s" % nxt[1]) if nxt and int(i) < int(k) else ""))
                        say("PCT", "%d" % (base + span * 0.9 * int(i) / max(1, int(k))))
                    except ValueError:
                        pass
                elif t == "Los Angeles by day":
                    st["phase"] = "rest"
                    say("STEP", "%d/%d Preparing Los Angeles by day" % (step, n))
                    say("PCT", "%d" % (base + span * 0.9))
                elif t == "car packs":
                    st["phase"] = "rest"
                    say("STEP", "%d/%d Preparing the Driver 2 cars" % (step, n))
                    say("PCT", "%d" % (base + span * 0.94))
                elif t == "installing the package":
                    st["phase"] = "rest"
                    say("STEP", "%d/%d Installing the cities" % (step, n))
                    say("PCT", "%d" % (base + span * 0.97))
    finally:
        st["stop"] = True
    return p.wait()


def default_recipe():
    """C671: the approved probe's recipe the release ships (install/recipe.txt, one line: a recipes/*.json name),
    None = setup_chicago's own recipe."""
    p = os.path.join(HERE, "recipe.txt")
    if os.path.isfile(p):
        v = open(p, encoding="utf-8").read().strip()
        return v or None
    return None


# ---------------------------------------------------------------------------------------------------------- C711 update
# C711 (Infrastructure #261, 28.11.): a release unpacked OVER an existing folder (Quiver Launcher's update = extract and
# overwrite, never delete; also a portable re-unzip). The release zip carries ROOT/driver1pro_release.txt (its version)
# and ROOT/driver1pro_files.txt (sha256 + path of every file it ships) and never ships a player file (game.toml roster,
# bios.cfg, settings, saves, Mods state, tools/, game/ ...). Without driver1pro_release.txt (older assets, dev trees)
# nothing here runs. The shell (main.cpp C711) forwards to ROOT/game only when tools/state/release.done names this
# release, so an updated copy always passes the launcher's Prepare check first: it is quick when nothing changed
# (tools / game / cities keyed by their inputs) and rebuilds only what the update changed.
RELEASE_FILE = "driver1pro_release.txt"
FILES_FILE = "driver1pro_files.txt"


def release_stamp(root: str):
    p = os.path.join(root, RELEASE_FILE)
    if not os.path.isfile(p):
        return None
    v = open(p, encoding="utf-8", errors="replace").read().strip().splitlines()
    return v[0].strip() if v and v[0].strip() else None


def read_files_list(path: str) -> dict:
    out = {}
    if os.path.isfile(path):
        for ln in open(path, encoding="utf-8", errors="replace"):
            parts = ln.rstrip("\r\n").split("  ", 1)
            if len(parts) == 2 and len(parts[0]) == 64:
                rel = parts[1].replace("\\", "/")
                if rel and not rel.startswith("/") and ":" not in rel and ".." not in rel.split("/"):
                    out[rel] = parts[0]
    return out


def prune_shipped(root: str) -> int:
    """Files an EARLIER release shipped that this one no longer ships (an update never deletes them) are removed when
    they are still byte-equal to what was shipped (so nothing the player changed or added is touched); then this
    release's list becomes the record. First install: only the record."""
    new = read_files_list(os.path.join(root, FILES_FILE))
    if not new:
        return 0
    rec = os.path.join(state_dir(root), "shipped_files.txt")
    gone = 0
    for rel, h in read_files_list(rec).items():
        if rel in new:
            continue
        p = os.path.join(root, *rel.split("/"))
        if os.path.isfile(p) and sha256(p) == h:
            os.remove(p)
            gone += 1
            log("C711: removed %s (shipped by an earlier release, unchanged)" % rel)
    tmp = rec + ".tmp"
    shutil.copyfile(os.path.join(root, FILES_FILE), tmp)
    os.replace(tmp, rec)
    return gone


def release_tools_update(root: str):
    """The tool steps after an update: each one is skipped when its inputs are unchanged (pins / kit key); a new kit
    re-applies over a fresh upstream copy and moves a stale game exe aside (step_kit)."""
    dl = os.path.join(root, "tools", "downloads")
    step_upstream(root, dl)
    step_kit(root, dl)
    step_wheels(root, dl)
    step_toolchain(root, dl)


def prepare(root: str, check: bool, recipe, caller_dir=None, game_only: bool = False) -> int:
    """caller_dir = the --build-dir a launcher / prelaunch passes. From ROOT/game (the built game's own launcher and
    prelaunch, game.toml prelaunch) only the cities are prepared: that exe is running and is current by definition
    (after an update the shell moves a stale one aside and rebuilds it)."""
    recipe = recipe or default_recipe()
    n_pyc = clear_pycache(root)                   # C814 (#337): no stale bytecode reaches the checks / build / conversions
    if n_pyc:
        log("C814: removed %d __pycache__ folders" % n_pyc)
    cities_only = bool(caller_dir) and os.path.normcase(os.path.abspath(caller_dir)) == \
        os.path.normcase(os.path.abspath(os.path.join(root, GAME_DIR)))
    stamp = release_stamp(root)                                        # C711: None = not a C711 release folder
    update = bool(stamp) and not cities_only and not done(root, "release", stamp)
    # the tools were installed completely once (an update of an existing copy, not a first install)
    tools_once = os.path.isfile(py_exe(root)) and os.path.isfile(os.path.join(state_dir(root), "toolchain.done"))
    if update and tools_once:
        n_gone = prune_shipped(root)
        if n_gone:
            log("C711: %d files of an earlier release removed" % n_gone)
        if not check:
            if os.path.isfile(os.path.join(state_dir(root), "release.done")):   # an update, not the first Prepare
                say("STEP", "1/5 Updating the tools for Driver 1 Pro %s" % stamp)
            release_tools_update(root)
    st = tool_status(root)
    if not all(st.values()):
        if check:
            return 10 if (update and tools_once) else 20   # C711: Prepare updates the tools first
        raise Fail("The tools are not installed yet. Open the Tools step and press 'Install required tools'.")
    sync_roster_back(root)
    code = game_code_key(root)
    bios = chosen_bios(root)
    key = code + "|" + (sha256(bios)[:16] if bios else "openbios")
    exe = os.path.join(root, GAME_DIR, "Driver_Recompiled.exe")
    game_ok = cities_only or (os.path.isfile(exe) and done(root, "game", key))
    if check:
        if not game_ok:
            return 10
        if not cities_only:
            remark_if_stale(root)                 # C820 R7 (#337): else setup_chicago skips the stale package as 'ready'
        rc = 0 if cities(root, True, 5, 5, recipe) == 0 else 10
        if rc == 0 and update:
            prune_shipped(root)                # C711: also records the shipped list after a first install
            mark(root, "release", stamp)       # C711: nothing of this release needs building: the shell forwards again
            log("C711: release %s ready without a rebuild" % stamp)
        return rc
    n = 5
    if not game_ok:
        disc = roster_d1(root)
        build_game(root, disc, bios, GAME_DIR, step_of=(0, n), code_key=code)
        # bind the new exe to this code state (setup_chicago builds a package only for a marked exe)
        env = clean_env(root)
        env["CHI_GAME_TOML"] = os.path.join(root, "game.toml")
        run([py_exe(root), os.path.join(root, "driver_personal", "chicago", "setup_chicago.py"), "--mark",
             os.path.join(root, GAME_DIR)], "binding the game to its cities package",
            cwd=os.path.join(root, "driver_personal", "chicago"), env=env)
        # the player's launcher picks (BIOS, settings) carry over to the game's own folder on the first build
        src, dst = os.path.join(root, "settings.toml"), os.path.join(root, GAME_DIR, "settings.toml")
        c832_new_player_mods(root, not os.path.isfile(dst))   # C832 (#345): new players start with bug report recording off
        if os.path.isfile(src) and not os.path.isfile(dst):
            shutil.copyfile(src, dst)
            # C763 (CHI_C763_PAD): 'nobody chose player 1's device yet' (runtime c763_pad.h) goes with those settings
            p1 = "driver1pro_player1.txt"
            if c810_switch("CHI_C763_PAD") and os.path.isfile(os.path.join(root, p1)):
                shutil.copyfile(os.path.join(root, p1), os.path.join(root, GAME_DIR, p1))
        if bios:                                   # the game's remembered BIOS pick (the runtime's bios.cfg sidecar)
            open(os.path.join(root, GAME_DIR, "bios.cfg"), "w", encoding="utf-8").write(bios + "\n")
        mark(root, "game", key)
    elif not cities_only:
        remark_if_stale(root)                     # C820 R7 (#337): converter-only update -> the cities rebuild below
    if game_only:
        say("DONE", "The game is built (the Driver 2 cities are prepared separately).")
        return 0
    say("STEP", "%d/%d Preparing the Driver 2 cities from your Driver 2 discs (about an hour, once)" % (n, n))
    say("PCT", "10")
    rc = cities(root, False, n, n, recipe)
    if rc and c762_low_disk(root):
        raise Fail(disk_full_text(root))
    if rc:
        raise Fail("The Driver 2 cities could not be prepared (error %d). Driver's own cities still work. "
                   "The details are in install_log.txt." % rc)
    say("PCT", "100")
    if stamp and not cities_only:
        prune_shipped(root)                    # C711: records this release's file list (first install: nothing removed)
        mark(root, "release", stamp)           # C711: the shell forwards to ROOT/game again
    say("DONE", "Your game is ready.")
    return 0


def build_shell(root: str, build_dir: str = "build-shell"):
    """The launcher shell = this project as a setup host (no game C, no BIOS C): the C653 launcher that runs before the
    game exists. Same flags as the game build. Output ROOT/<build_dir>/Driver_Recompiled.exe (+ its assets / mods)."""
    env = clean_env(root)
    tc = os.path.join(toolchain_dir(root), "bin").replace("\\", "/")
    b = os.path.join(root, build_dir)
    kit = os.path.join(root, "driver_personal", "install", "kit").replace("\\", "/")
    say("STEP", "1/1 Building the Driver 1 Pro launcher")
    run([tc + "/cmake.exe", "-S", root, "-B", b, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
         "-DCMAKE_C_COMPILER=%s/clang.exe" % tc, "-DCMAKE_CXX_COMPILER=%s/clang++.exe" % tc,
         "-DCMAKE_MAKE_PROGRAM=%s/ninja.exe" % tc, "-DCMAKE_C_COMPILER_LAUNCHER=%s/ccache.exe" % tc,
         "-DCMAKE_CXX_COMPILER_LAUNCHER=%s/ccache.exe" % tc, "-DPSXRECOMP_FORCE_SETUP_HOST=ON",
         "-DPSX_VK_PREBUILT_DIR=" + kit, "-DPSX_PYTHON=" + py_exe(root).replace("\\", "/"),
         "-DCMAKE_C_FLAGS=" + GAME_CFLAGS, "-DCMAKE_CXX_FLAGS=" + GAME_CFLAGS,
         "-DCMAKE_EXE_LINKER_FLAGS=-flto=thin -fuse-ld=lld"] + c810_cmake(), "configuring the launcher build", cwd=root, env=env)
    run([tc + "/ninja.exe", "-j", str(JOBS), "-C", b], "building the launcher", cwd=root, env=env)
    say("DONE", "Launcher built: %s" % os.path.join(b, "Driver_Recompiled.exe"))


# ---------------------------------------------------------------------------------------------------------- main
def main() -> int:
    global LOG
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("cmd", choices=["tools", "check", "build-game", "build-shell", "prepare"])
    ap.add_argument("--root", required=True)
    ap.add_argument("--downloads", help="download cache (default ROOT/tools/downloads)")
    ap.add_argument("--disc")
    ap.add_argument("--bios")
    ap.add_argument("--build-dir", default="game", help="build-game: output folder (prepare: the launcher "
                    "passes its own exe folder, ignored)")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--game-only", action="store_true", help="prepare: game build + binding only (no cities)")
    ap.add_argument("--recipe", help="prepare: approved probe name for the cities package (C671)")
    a = ap.parse_args()
    lower_priority()
    root = os.path.abspath(a.root)
    os.makedirs(root, exist_ok=True)
    LOG = os.path.join(root, "install_log.txt")
    dl = os.path.abspath(a.downloads or os.path.join(root, "tools", "downloads"))
    log("=== backend %s (root %s)" % (a.cmd, root))
    if a.cmd != "check" and not root.isascii() and c810_switch("CHI_C821"):
        # C821 (#336): ninja, CMake's .bat steps and the psxrecomp emitters break on such paths (measured: 'cannot find
        # the path specified', 'game code is MISSING'); say so before anything is downloaded or built
        say("FAIL", "This folder's path has letters the build tools cannot handle (like \u00fc, \u00e9 or \u00f1). Move the whole "
            "Driver 1 Pro folder to a folder whose path has only English letters, for example C:\\Games\\Driver 1 Pro, "
            "then start it again.")
        return 1
    try:
        if a.cmd == "check":
            st = tool_status(root)
            print(json.dumps(st), flush=True)
            return 0 if all(st.values()) else 10
        if a.cmd == "tools":
            c762_test_diskfull("tools")
            n = 4
            say("STEP", "1/%d Getting Driver Recompiled 0.3.6 (the game framework)" % n)
            step_upstream(root, dl)
            say("STEP", "2/%d Adding Driver 1 Pro's framework changes" % n)
            step_kit(root, dl)
            say("STEP", "3/%d Getting the Python packages" % n)
            step_wheels(root, dl)
            say("STEP", "4/%d Getting the build tools" % n)
            step_toolchain(root, dl)
            say("DONE", "All tools are ready (%.0f s)." % (time.time() - T0))
            return 0
        if a.cmd == "prepare":
            if not a.check:
                c762_test_diskfull("prepare")
                ensure_site(root)
            return prepare(root, a.check, a.recipe, a.build_dir if "--build-dir" in sys.argv else None, a.game_only)
        if a.cmd == "build-shell":
            build_shell(root)
            return 0
        if a.cmd == "build-game":
            if not a.disc:
                raise Fail("No Driver disc image was given.")
            build_game(root, os.path.abspath(a.disc), os.path.abspath(a.bios) if a.bios else None, a.build_dir)
            return 0
    except Fail as e:
        say("FAIL", str(e))
        return 1
    except Exception as e:  # noqa: BLE001
        import traceback
        log(traceback.format_exc())
        if c762_fix() and disk_full(e):        # C762: a full disk anywhere (unpacking, building, converting)
            say("FAIL", disk_full_text(root))
            return 1
        say("FAIL", "An unexpected error happened (%s). The details are in install_log.txt." % type(e).__name__)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
