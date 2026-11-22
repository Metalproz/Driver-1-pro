"""U2-A (C268 finish round, 10.11.): safe read-modify-write of devtools/u2/status.json for several agents at once.

update(fn): take the lock file status.json.lock (O_CREAT | O_EXCL; a lock older than 120 s = a dead writer, removed),
re-read the file INSIDE the lock, fn(data) merges its change, write a temp file + os.replace (atomic for readers),
release. A file that does not parse is never overwritten (raises: the old writer reset it to {} = every result lost).
Readers need no lock (os.replace: they see the old or the new file)."""
import json, os, random, time
from pathlib import Path

STATUS = Path(__file__).resolve().parent / "status.json"
STALE_S = 120.0


def _lock(path, timeout):
    lock = str(path) + ".lock"
    t0 = time.time()
    while True:
        try:
            fd = os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
            os.write(fd, ("%d %s" % (os.getpid(), time.strftime("%H:%M:%S"))).encode())
            os.close(fd)
            return lock
        except FileExistsError:
            try:
                if time.time() - os.path.getmtime(lock) > STALE_S:
                    os.remove(lock)
                    continue
            except OSError:
                pass
            if time.time() - t0 > timeout:
                raise TimeoutError("status.json lock held > %ds (%s)" % (timeout, lock))
            time.sleep(0.05 + random.random() * 0.1)


def read(path=STATUS):
    """the current file (no lock); {} if missing; a parse error (a non-atomic writer mid-write) is retried"""
    path = Path(path)
    for k in range(20):
        if not path.exists():
            return {}
        try:
            return json.loads(path.read_text(encoding="utf-8"))
        except (ValueError, PermissionError):
            if k == 19:
                raise
            time.sleep(0.1)


def update(fn, path=STATUS, timeout=60.0):
    """locked re-read -> fn(data) (mutates; may return a value) -> atomic write; returns fn's value"""
    path = Path(path)
    lock = _lock(path, timeout)
    try:
        data = read(path)
        ret = fn(data)
        tmp = "%s.%d.tmp" % (path, os.getpid())
        with open(tmp, "w", encoding="utf-8") as f:
            f.write(json.dumps(data, indent=1, sort_keys=True))
        for k in range(50):                   # Windows: a reader holding the file open blocks the replace for a moment
            try:
                os.replace(tmp, path)
                break
            except PermissionError:
                if k == 49:
                    raise
                time.sleep(0.05)
        return ret
    finally:
        try:
            os.remove(lock)
        except OSError:
            pass
