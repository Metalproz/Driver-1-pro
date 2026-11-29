"""reapply_after_update.py - Infrastructure #260 (28.11.): put the development tree back after Quiver re-extracted an
upstream driver-recomp release zip over it (it happened on 28.11. 15:09: v0.3.8 over our v0.3.6 + kit tree).

What a re-extract does: every file of the new zip is written into the app folder (same names = overwritten, new names =
added, mtime = the zip entry's date), plus Quiver's own markers (installed-build.txt, version.txt). Nothing is deleted.
Our own files that are not in the zip (driver_personal/, build-*/, generated/, disc/, saves/, launcher_c653* ...) stay.

Steps (each one prints a short summary; full lists go to --out):
  1. inventory  files outside driver_personal/ devtest/ build*/ generated/ saves/ dev/ disc/ that carry the re-extract
                mark (created after the cutoff, or mtime = the zip stamp found on those new files) -> per file: the
                pre-update source = install/kit/overlay (our whole-file framework changes), else the pinned upstream
                zip (pins.json 'upstream', sha-checked), else 'new file of the newer release' (-> quarantine).
  2. restore    writes those sources back (tmp + os.replace; the overwritten copies are kept under OUT/post_update/),
                moves the new-release-only files to OUT/quarantine/, removes the empty folders the zip created,
                rebuilds game.toml (kit template + dev prelaunch + the disc roster from build-test / build-wip
                game.toml, else `inputs.py register` with the images listed in disc.cfg).
                Quiver's markers (installed-build.txt, version.txt, LastPlayed.txt, quiver-launch.log) are left alone.
  3. prove      (--prove) scratch generate (OUT/gen) == generated/ byte for byte, then a scratch cmake + ninja -j4
                build (OUT/build, configured like build-wip) with 0 errors; prints the exe md5. Heavy steps go through
                devtest/_strategy/slot.py when it exists (IDLE priority, shared caps).

Never writes to build-dev/, build-release/, saves/, dev/, the disc images or anything outside the app folder (every
write goes through _guard). Run with Quiver closed or at least without starting the game from it meanwhile.

    python driver_personal/install/reapply_after_update.py [--dry-run] [--prove] [--out DIR] [--cutoff "YYYY-MM-DD HH:MM"]
"""
from __future__ import annotations

import argparse
import collections
import datetime
import hashlib
import json
import os
import shutil
import subprocess
import sys
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.abspath(os.path.join(HERE, "..", ".."))
KIT = os.path.join(HERE, "kit")
PINS = os.path.join(HERE, "pins.json")
EXCL_TOP = {"driver_personal", "devtest", "generated", "saves", "dev", "disc", ".git", "setup_cache", "tools"}
FORBIDDEN = ("build-dev", "build-release", "saves", "dev")
QUIVER_MARKERS = {"installed-build.txt", "version.txt", "LastPlayed.txt", "quiver-launch.log", "psx_last_run_report.json"}
DEV_PRELAUNCH = ('prelaunch = "python driver_personal/chicago/setup_chicago.py --auto"   '
                 '# driver_personal (Option A r3): builds Chicago from the D2 discs when due')
TOOLCHAIN = os.path.expanduser(r"~/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin")


def _guard(path: str) -> str:
    p = os.path.abspath(path)
    rel = os.path.relpath(p, APP)
    if rel.startswith(".."):
        raise SystemExit("refusing to write outside the app folder: %s" % p)
    top = rel.replace("\\", "/").split("/")[0]
    if top in FORBIDDEN:
        raise SystemExit("refusing to write into %s/ (build-dev / build-release / saves / dev are never touched)" % top)
    return p


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha_file(p: str) -> str:
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def upstream_zip(out: str) -> zipfile.ZipFile:
    pin = json.load(open(PINS, encoding="utf-8"))["upstream"]
    name = pin["url"].rsplit("/", 1)[1]
    for cand in (os.path.join(APP, "devtest", "infra232", "dl", "upstream", name),
                 os.path.join(APP, "tools", "downloads", name), os.path.join(out, name)):
        if os.path.exists(cand) and sha_file(cand) == pin["sha256"]:
            return zipfile.ZipFile(cand)
    dst = os.path.join(out, name)
    print("downloading the pinned upstream zip (%s) ..." % pin["what"])
    urllib.request.urlretrieve(pin["url"], dst + ".part")
    if sha_file(dst + ".part") != pin["sha256"]:
        raise SystemExit("upstream zip hash mismatch - refusing to use it")
    os.replace(dst + ".part", dst)
    return zipfile.ZipFile(dst)


def walk_tree(skip: str = ""):
    skip = os.path.normcase(os.path.abspath(skip)) if skip else ""
    for d, dirs, files in os.walk(APP):
        if skip and (os.path.normcase(d) + os.sep).startswith(skip + os.sep):
            dirs[:] = []
            continue
        rel_d = os.path.relpath(d, APP)
        if rel_d == ".":
            dirs[:] = [x for x in dirs if x not in EXCL_TOP and not x.startswith("build")]
        dirs[:] = [x for x in dirs if x not in (".git", "__pycache__")]
        for f in files:
            p = os.path.join(d, f)
            yield os.path.relpath(p, APP).replace("\\", "/"), os.stat(p)


def find_cutoff(arg: str | None) -> float:
    if arg:
        fmt = "%Y-%m-%d %H:%M:%S" if arg.count(":") == 2 else "%Y-%m-%d %H:%M"
        return datetime.datetime.strptime(arg, fmt).timestamp()
    ib = os.path.join(APP, "installed-build.txt")
    if not os.path.exists(ib):
        raise SystemExit("no installed-build.txt: pass --cutoff 'YYYY-MM-DD HH:MM' (a minute before the re-extract)")
    return os.stat(ib).st_mtime - 300          # Quiver writes it right after the extraction (8 s on 28.11.)


def inventory(cutoff: float, z: zipfile.ZipFile, out: str):
    kit = json.load(open(os.path.join(KIT, "overlay.json"), encoding="utf-8"))["files"]
    up = {i.filename: i for i in z.infolist() if not i.is_dir()}
    files = list(walk_tree(out))
    born = [st for rel, st in files if st.st_birthtime >= cutoff and rel not in QUIVER_MARKERS]
    stamps = collections.Counter(int(st.st_mtime) for st in born if st.st_mtime < cutoff)
    stamp = stamps.most_common(1)[0][0] if stamps else None
    rows = []
    for rel, st in sorted(files):
        if rel in QUIVER_MARKERS:
            if st.st_mtime >= cutoff:
                rows.append((rel, "quiver-marker", None))
            continue
        marked = st.st_birthtime >= cutoff or (stamp is not None and abs(st.st_mtime - stamp) < 2)
        if not marked:
            continue
        cur = sha_file(os.path.join(APP, rel))
        if rel == "game.toml":
            dev = dev_game_toml()
            same = dev is not None and sha(dev) == cur
            rows.append((rel, "same" if same else "game.toml", None))
        elif rel in kit:
            rows.append((rel, "same" if cur == kit[rel]["sha256"] else "kit", None))
        elif rel in up:
            rows.append((rel, "same" if cur == sha(z.read(up[rel])) else "upstream", None))
        elif st.st_birthtime >= cutoff:
            rows.append((rel, "new", None))
        else:
            rows.append((rel, "unknown", None))   # marked but in neither source: left alone, listed
    return rows, stamp


def dev_game_toml() -> bytes | None:
    """game.toml as the dev tree had it: a build dir copy whose non-roster lines match the kit template."""
    tmpl = open(os.path.join(KIT, "overlay", "game.toml"), encoding="utf-8").read().splitlines()
    norm = lambda lines: [l for l in lines if l.split("=", 1)[0].strip() not in ("discs", "disc_serials", "prelaunch")]
    for b in ("build-test", "build-wip"):
        p = os.path.join(APP, b, "game.toml")
        if os.path.exists(p):
            raw = open(p, "rb").read()
            if norm(raw.decode("utf-8").splitlines()) == norm(tmpl):
                return raw
    return None


def restore(rows, z: zipfile.ZipFile, out: str, dry: bool, cutoff: float):
    up = {i.filename: i for i in z.infolist() if not i.is_dir()}
    n = collections.Counter()
    for rel, kind, _ in rows:
        dst = os.path.join(APP, rel)
        if kind in ("kit", "upstream", "game.toml"):
            if kind == "kit":
                data = open(os.path.join(KIT, "overlay", rel), "rb").read()
            elif kind == "upstream":
                data = z.read(up[rel])
            else:
                data = dev_game_toml()
                if data is None:   # no usable build-dir copy: kit template + dev prelaunch; roster via inputs.py below
                    t = open(os.path.join(KIT, "overlay", "game.toml"), encoding="utf-8").read().splitlines(keepends=True)
                    data = "".join(DEV_PRELAUNCH + "\n" if l.split("=", 1)[0].strip() == "prelaunch" else l
                                   for l in t).encode("utf-8")
                    n["game.toml needs register"] += 1
            if not dry:
                bak = _guard(os.path.join(out, "post_update", rel))
                os.makedirs(os.path.dirname(bak), exist_ok=True)
                shutil.copy2(dst, bak)
                tmp = _guard(dst + ".reapply.tmp")
                with open(tmp, "wb") as f:
                    f.write(data)
                os.replace(tmp, _guard(dst))
            n["restored (%s)" % kind] += 1
        elif kind == "new":
            if not dry:
                q = _guard(os.path.join(out, "quarantine", rel))
                os.makedirs(os.path.dirname(q), exist_ok=True)
                shutil.move(_guard(dst), q)
            n["quarantined (newer release only)"] += 1
        else:
            n[kind] += 1
    if not dry:
        for top in os.listdir(APP):
            full = os.path.join(APP, top)
            if not os.path.isdir(full) or top in EXCL_TOP or top.startswith("build") \
                    or os.path.normcase(full) == os.path.normcase(out):
                continue
            for d, ds, fs in os.walk(full, topdown=False):
                try:
                    if not os.listdir(d) and os.stat(d).st_birthtime >= cutoff:
                        os.rmdir(_guard(d)); n["empty folders removed"] += 1
                except OSError:
                    pass
        if n.get("game.toml needs register"):
            cfg = os.path.join(APP, "disc.cfg")
            imgs = [l.strip() for l in open(cfg, encoding="utf-8") if l.strip()] if os.path.exists(cfg) else []
            if imgs:
                subprocess.run([sys.executable, os.path.join(APP, "driver_personal", "chicago", "inputs.py"), "register"] + imgs,
                               check=True, cwd=APP)
            else:
                print("!! game.toml has no disc roster: run  python driver_personal/chicago/inputs.py register <your images>")
    return n


def slot(kind: str, cmd: list[str]) -> list[str]:
    s = os.path.join(APP, "devtest", "_strategy", "slot.py")
    return [sys.executable, s, "run", kind, "--"] + cmd if os.path.exists(s) else cmd


def prove(out: str) -> bool:
    ok = True
    gen = os.path.join(out, "gen")
    os.makedirs(gen, exist_ok=True)
    A = APP.replace("\\", "/") + "/"
    t = open(os.path.join(APP, "game.toml"), encoding="utf-8").read()
    t = t.replace('exe = "disc/SLUS_008.42"', 'exe = "%sdisc/SLUS_008.42"' % A)
    t = t.replace('seeds = "seeds/ghidra_funcs.txt"', 'seeds = "%sseeds/ghidra_funcs.txt"' % A)
    t = t.replace('out_dir = "generated"', 'out_dir = "%s/generated"' % gen.replace("\\", "/"))
    open(os.path.join(gen, "game.toml"), "w", encoding="utf-8", newline="").write(t)
    r = subprocess.run(slot("build", [sys.executable, "psxrecomp/psxrecomp_cli.py", "generate", "--project-root", ".",
                                      "--config", os.path.join(gen, "game.toml"), "--disc", "disc/disc1.cue"]),
                       cwd=APP, capture_output=True, text=True)
    open(os.path.join(out, "generate.log"), "w", encoding="utf-8").write(r.stdout + r.stderr)
    a, b = os.path.join(APP, "generated"), os.path.join(gen, "generated")
    diff = [f for f in sorted(set(os.listdir(a)) | set(os.listdir(b)))
            if not (os.path.exists(os.path.join(a, f)) and os.path.exists(os.path.join(b, f))
                    and sha_file(os.path.join(a, f)) == sha_file(os.path.join(b, f)))]
    print("generate rc %d: %s" % (r.returncode, "IDENTICAL to generated/" if not diff and r.returncode == 0
                                  else "DIFFERS: %s" % diff[:10]))
    ok &= not diff and r.returncode == 0
    T = TOOLCHAIN.replace("\\", "/")
    bdir = os.path.join(out, "build")
    py = shutil.which("python") or sys.executable
    cfg = [T + "/cmake.exe", "-S", ".", "-B", bdir, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
           "-DCMAKE_C_COMPILER=%s/clang.exe" % T, "-DCMAKE_CXX_COMPILER=%s/clang++.exe" % T,
           "-DCMAKE_MAKE_PROGRAM=%s/ninja.exe" % T, "-DCMAKE_C_COMPILER_LAUNCHER=%s/ccache.exe" % T,
           "-DCMAKE_CXX_COMPILER_LAUNCHER=%s/ccache.exe" % T, "-DCMAKE_C_FLAGS=-flto=thin", "-DCMAKE_CXX_FLAGS=-flto=thin",
           "-DCMAKE_EXE_LINKER_FLAGS=-flto=thin -fuse-ld=lld", "-DCMAKE_LINKER=%s/ld.lld.exe" % T,
           "-DPSX_PYTHON=%s" % py.replace("\\", "/"), "-DPSX_PGO="]
    for name, cmd in (("cmake", cfg), ("ninja", [T + "/ninja.exe", "-j", "4", "-C", bdir])):
        r = subprocess.run(slot("build", cmd), cwd=APP, capture_output=True, text=True)
        open(os.path.join(out, name + ".log"), "w", encoding="utf-8").write(r.stdout + r.stderr)
        errs = sum(1 for l in (r.stdout + r.stderr).splitlines() if " error" in l or "FAILED" in l)
        print("%s rc %d, %d error lines" % (name, r.returncode, errs))
        if r.returncode != 0:
            return False
    exe = os.path.join(bdir, "Driver_Recompiled.exe")
    print("scratch exe md5 %s" % hashlib.md5(open(exe, "rb").read()).hexdigest())
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dry-run", action="store_true", help="inventory only, write nothing in the tree")
    ap.add_argument("--prove", action="store_true", help="after the restore: scratch generate diff + scratch build")
    ap.add_argument("--out", default=os.path.join(APP, "devtest", "reapply_" + datetime.datetime.now().strftime("%m%d_%H%M")))
    ap.add_argument("--cutoff", help="'YYYY-MM-DD HH:MM' shortly before the re-extract (default: installed-build.txt - 5 min)")
    a = ap.parse_args()
    out = _guard(a.out)
    os.makedirs(out, exist_ok=True)
    cutoff = find_cutoff(a.cutoff)
    z = upstream_zip(out)
    rows, stamp = inventory(cutoff, z, out)
    with open(os.path.join(out, "inventory.txt"), "w", encoding="utf-8") as f:
        f.write("# cutoff %s, zip stamp %s\n" % (datetime.datetime.fromtimestamp(cutoff),
                                                 datetime.datetime.fromtimestamp(stamp) if stamp else "-"))
        for rel, kind, _ in rows:
            f.write("%s | %s\n" % (rel, kind))
    print("inventory (%s): %s" % (os.path.join(out, "inventory.txt"), dict(collections.Counter(k for _, k, _ in rows))))
    if not any(k in ("kit", "upstream", "game.toml", "new") for _, k, _ in rows):
        print("nothing to restore")
    else:
        print("restore%s: %s" % (" (dry run)" if a.dry_run else "", dict(restore(rows, z, out, a.dry_run, cutoff))))
    if a.prove and not a.dry_run:
        sys.exit(0 if prove(out) else 1)


if __name__ == "__main__":
    main()
