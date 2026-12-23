"""pkgcache - reuse a driver.chicago package that was built before (runner fast mode, RUNNER_FAST=1).

The build is run once with pkgtrace/sitecustomize.py, which records every environment variable, file, directory listing and
existence test that build_package.py and its children really use. An entry is reused only when all of them are unchanged
(files: size + mtime_ns). Entries: devtest/_cache/pkg/<id>/{deps.json, pkg/}; the last used RUNNER_PKG_KEEP (default 7, ~480 MB
each) stay. A second run that wants a package being built right now waits for it. Every outcome: devtest/_cache/pkg/log.txt.
"""
from __future__ import annotations

import glob, hashlib, json, os, shutil, subprocess, sys, time, uuid
from pathlib import Path

HERE = Path(__file__).resolve().parent
NOENV = {"CHI_PKG_DIR", "CHI_PKGTRACE", "PYTHONPATH"}


def _sig(p):
    try:
        s = os.stat(p)
        return [s.st_size, s.st_mtime_ns]
    except OSError:
        return None


def _names(p):
    try:
        return hashlib.md5("\n".join(sorted(n for n in os.listdir(p) if n != "__pycache__" and not n.startswith("var_"))).encode("utf-8", "surrogateescape")).hexdigest()
    except OSError:
        return None


def _glob(g):
    return hashlib.md5("\n".join(sorted(glob.glob(g[1:], recursive=g[0] == "1"))).encode("utf-8", "surrogateescape")).hexdigest()


def _env(env, k):
    return hashlib.md5(env[k].encode("utf-8", "surrogateescape")).hexdigest() if k in env else None


def why_stale(dep, env, packs):
    """'' = the entry fits, else the first difference"""
    real = lambda p: p.replace("@PK@", str(packs), 1)
    for k, v in dep["env"].items():
        if _env(env, k) != v:
            return "env " + k
    for p, v in dep["files"].items():
        if _sig(real(p)) != v:
            return "file " + p
    for p, v in dep["dirs"].items():
        if _names(real(p)) != v:
            return "listing " + p
    for g, v in dep.get("globs", {}).items():
        if _glob(real(g)) != v:
            return "glob " + g[1:]
    for p in dep["absent"]:
        if os.path.exists(real(p)):
            return "new " + p
    return ""


def tree(d):
    d = str(d)
    return {os.path.relpath(os.path.join(r, f), d): _sig(os.path.join(r, f)) for r, _, fs in os.walk(d) for f in fs}


def deps(tdir, env, packs, chi):
    got = {k: set() for k in "ERWLXNPG"}
    for t in Path(tdir).glob("t*.txt"):
        for l in t.read_text(encoding="utf-8", errors="surrogateescape").splitlines():
            k, _, v = l.partition("\t")
            if k == "R" and v.endswith(".pyc") and "__pycache__" in v:     # an imported module: its source is the input
                v = os.path.join(os.path.dirname(os.path.dirname(v)), os.path.basename(v).split(".")[0] + ".py")
            if k in got:
                got[k].add(v)
    pk, low = str(packs).lower(), lambda p: p.lower()
    out = os.path.join(str(packs), "driver.chicago").lower()
    wrote = {low(p) for p in got["W"]}
    skip = (low(os.environ.get("TEMP", "?:")), low(sys.base_prefix), low(sys.prefix), low(str(HERE)), out)
    ok = lambda p: not low(p).startswith(skip) and "__pycache__" not in p and low(p) not in wrote
    rel = lambda p: "@PK@" + p[len(pk):] if low(p).startswith(pk) else p
    # a directory the build itself writes into (work caches) cannot be judged by its listing
    wdirs = {os.path.dirname(p) for p in wrote}
    return {"env": {k: _env(env, k) for k in sorted((got["E"] | {"DT_PKG_CMD"}) - NOENV)},
            "files": {rel(p): _sig(p) for p in sorted(got["R"]) if ok(p) and os.path.isfile(p)},
            "dirs": {rel(p): _names(p) for p in sorted(got["L"]) if ok(p) and low(p) not in wdirs},
            "globs": {g: _glob(g) for g in sorted(got["G"]) if ok(g[1:])},
            "absent": [rel(p) for p in sorted(got["N"]) if ok(p) and not os.path.exists(p)],
            "wrote": sorted(p for p in got["W"] if not low(p).startswith(skip)), "procs": sorted(got["P"])}


def _alive(pid):
    import ctypes
    k = ctypes.windll.kernel32; k.OpenProcess.restype = ctypes.c_void_p; h = k.OpenProcess(0x1000, False, pid)
    if not h:
        return False
    c = ctypes.c_ulong(); k.GetExitCodeProcess(ctypes.c_void_p(h), ctypes.byref(c)); k.CloseHandle(ctypes.c_void_p(h))
    return c.value == 259


def _find(root, packs, env, log):
    """(entry id, its deps) that fits, else (None, why the most recent ones do not)"""
    why = []
    for e in sorted(root.glob("[0-9]*/deps.json"), key=lambda p: -p.stat().st_mtime):
        try:
            dep = json.loads(e.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        r = why_stale(dep, env, packs)
        if r:
            why.append(r); continue
        if tree(e.parent / "pkg") != dep["tree"]:
            log("pkgcache: %s damaged, ignored" % e.parent.name); shutil.rmtree(e.parent, ignore_errors=True); continue
        os.utime(e)
        return e.parent.name, dep
    return None, why


def install(root, packs, env, build, log=print):
    """Put the package for `env` into packs/driver.chicago/0.1.0. build(env) runs build_package.py into it. -> (id, how)"""
    t0 = time.time()
    n, how = _install(Path(root), Path(packs), env, build, log)
    try:
        with open(Path(root) / "log.txt", "a", encoding="utf-8") as f:
            f.write("%s %-40s %s %5.0f s %s\n" % (time.strftime("%m-%d %H:%M:%S"), "/".join(Path(packs).parts[-4:-2]), n, time.time() - t0, how))
    except OSError:
        pass
    return n, how


def _install(root, packs, env, build, log):
    dst, mark = packs / "driver.chicago" / "0.1.0", packs.parent / "pkg_id.txt"
    root.mkdir(parents=True, exist_ok=True)

    def take(n, dep):
        if mark.exists() and mark.read_text().strip() == n and tree(dst) == dep["tree"]:
            return n, "already in the copy"
        mark.unlink(missing_ok=True)
        shutil.rmtree(dst, ignore_errors=True)
        shutil.copytree(root / n / "pkg", dst)
        mark.write_text(n)
        return n, "copied"
    n, dep = _find(root, packs, env, log)
    if n:
        return take(n, dep)
    why = dep
    # the same package being built by another run right now (same command, same CHI_ variables)? wait for that one
    want = hashlib.md5(repr(sorted((k, v) for k, v in env.items() if k == "DT_PKG_CMD" or (k.startswith("CHI_") and k not in NOENV | {"CHI_TEST_POSE", "CHI_TEST_BUILD"}))).encode("utf-8", "replace")).hexdigest()
    end = time.time() + 420
    while time.time() < end:
        busy = False
        for w in root.glob("tmp_*/want.txt"):
            try:
                h, pid = w.read_text().split()
                busy |= h == want and int(pid) != os.getpid() and _alive(int(pid))
            except (OSError, ValueError):
                pass
        if not busy:
            break
        time.sleep(1.0)
        n, dep = _find(root, packs, env, log)
        if n:
            n, how = take(n, dep)
            return n, how + " (waited for the other build)"
    mark.unlink(missing_ok=True)
    shutil.rmtree(dst, ignore_errors=True)
    n = time.strftime("%m%d%H%M%S-") + uuid.uuid4().hex[:6]
    tr = root / ("tmp_" + n); tr.mkdir()
    (tr / "want.txt").write_text("%s %d" % (want, os.getpid()))
    env2 = dict(env, CHI_PKGTRACE=str(tr), PYTHONPATH=str(HERE / "pkgtrace") + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else ""))
    t0 = time.time()
    try:
        build(env2)
        dep = deps(tr, env, packs, None)
        shutil.copytree(dst, tr / "pkg")
        dep["tree"], dep["secs"] = tree(tr / "pkg"), round(time.time() - t0, 1)
        changed = [p for p, v in dep["files"].items() if v and v[1] > t0 * 1e9]     # an input changed while the build ran
        if not changed:
            for t in list(tr.glob("t*.txt")) + [tr / "want.txt"]:
                t.unlink(missing_ok=True)
            (tr / "deps.json").write_text(json.dumps(dep, indent=0), encoding="utf-8")
            os.replace(tr, root / n)
            mark.write_text(n)
        else:
            log("pkgcache: not kept, input changed meanwhile: %s" % changed[0])
            shutil.rmtree(tr, ignore_errors=True)
    except BaseException:
        shutil.rmtree(tr, ignore_errors=True)
        raise
    keep = int(os.environ.get("RUNNER_PKG_KEEP", "7"))
    for old in sorted(root.glob("[0-9]*/deps.json"), key=lambda p: -p.stat().st_mtime)[keep:]:
        if time.time() - old.stat().st_mtime > 60:                    # (another run may be copying from one just taken)
            shutil.rmtree(old.parent, ignore_errors=True)
    for old in root.glob("tmp_*"):
        if time.time() - old.stat().st_mtime > 7200:
            shutil.rmtree(old, ignore_errors=True)
    return n, "built (%s)" % ("; ".join(why[:3]) if why else "no entry")
