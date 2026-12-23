"""runner fast mode: loaded (PYTHONPATH) into build_package.py and its Python children only when CHI_PKGTRACE names a directory.
Appends what the build reads - environment names, files, directory listings, existence tests - and what it writes."""
import os as _os


def _install(d):
    import sys, threading
    f = open(_os.path.join(d, "t%d_%d.txt" % (_os.getpid(), threading.get_ident())), "a", encoding="utf-8", errors="surrogateescape", buffering=1)
    seen, lock, env, bulk = set(), threading.RLock(), type(_os.environ), []

    def rec(kind, what):
        k = (kind, what)
        if k in seen:
            return
        with lock:
            seen.add(k)
            f.write("%s\t%s\n" % k)

    get0, iter0 = env.__getitem__, env.__iter__

    def getitem(self, key):
        # dict(os.environ) / items() walk every name in order: that is a copy for a child, not a read
        if bulk and bulk[0] == key:
            bulk.pop(0)
        else:
            del bulk[:]
            rec("E", str(key).upper())
        return get0(self, key)

    def it(self):
        ks = list(iter0(self)); bulk[:] = ks
        return iter(ks)
    env.__getitem__, env.__iter__ = getitem, it

    ap = _os.path.abspath
    busy = threading.local()

    def hook(ev, a):
        if getattr(busy, "v", 0):
            return
        if ev == "open":
            p, mode, flags = a
            if not isinstance(p, (str, bytes)) or p in ("nul", "NUL"):
                return
            wr = any(c in mode for c in "wax+") if isinstance(mode, str) else bool((flags or 0) & 3)
            busy.v = 1
            try: rec("W" if wr else "R", ap(_os.fsdecode(p)))
            finally: busy.v = 0
        elif ev == "glob.glob":                                   # (pattern, recursive); its own scandir calls are not listed
            busy.v = 1
            try: rec("G", "%d%s" % (bool(a[1]), ap(_os.fsdecode(a[0]))))
            finally: busy.v = 0
        elif ev in ("os.listdir", "os.scandir"):
            fr = sys._getframe(1).f_code.co_filename.replace("\\", "/")
            if "importlib" in fr or fr.endswith("/glob.py") or not isinstance(a[0], str):
                return
            busy.v = 1
            try: rec("L", ap(a[0]))
            finally: busy.v = 0
        elif ev in ("os.rename", "shutil.move"):
            busy.v = 1
            try: rec("W", ap(_os.fsdecode(a[1])))
            finally: busy.v = 0
        elif ev == "subprocess.Popen":
            rec("P", repr(a[1])[:300].replace("\n", " "))
    sys.addaudithook(hook)

    def wrap(fn):
        def w(p, *a, **k):
            r = fn(p, *a, **k)
            if isinstance(p, (str, _os.PathLike)):
                busy.v = 1
                try: rec("X" if r else "N", ap(_os.fspath(p)))
                finally: busy.v = 0
            return r
        return w
    for n in ("exists", "isfile", "isdir"):
        setattr(_os.path, n, wrap(getattr(_os.path, n)))


if _os.environ.get("CHI_PKGTRACE"):
    _install(_os.environ["CHI_PKGTRACE"])
