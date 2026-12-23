"""runner.fast - RUNNER_FAST (default off; without it nothing in here is loaded).

RUNNER_FAST=1  safe: package cache, and turbo for boot, menus and level loading; the test itself runs at normal speed
               (a test marks its own dead stretches with `with s.fast():`, e.g. c190_replay's replay).
RUNNER_FAST=2  the whole test in turbo. Tests that measure host time, pictures as presented, or sound (see NORMAL) are
               held at level 1, tests about start-up and pacing (see OFF) run without fast mode at all.
RUNNER_STATES=1  (with FAST) also skip the rest of the boot with a cached save state.

Turbo = the runtime's own `turbo` debug command: no pacer wait and no present; every vblank is still emulated and drawn
into VRAM. While it is on, `time` inside the runner and the test is GAME time (59.94 vblanks = 1 s), so holds, gaps,
timeouts and drives cover the same number of game frames at any speed. A game that stops counting falls back to real time
after a second, so time-outs still fire.
"""
from __future__ import annotations

import builtins, contextlib, hashlib, json, os, re, shutil, sys, time as _rt, types
from pathlib import Path

HZ = 59.94
# source of a test -> level it is held to
OFF = re.compile(r"dt\.launch\(|DT_NORMAL_PRIORITY|HEADLESS_PACE|C310_LOG|C201_LOG|C189_HOST|RUNNER_BOOT_PATH")
NORMAL = re.compile(r"\.perf\(|host_prof|frame_perf|vk_perf|c225_bench|emu_pct|present_shot|present_ring|\.audio\(|audio_wav|audio_stats"
                    r"|spu_events|perf_counter|fps_stats|FPS1|latency_|pacer|DT_WINDOWED")
# a command that only makes sense at normal speed: turbo ends for the rest of the session when one is sent
NEEDS_NORMAL = {"present_shot", "present_shot_seq", "host_prof", "frame_perf", "vk_perf", "c225_bench", "audio_wav",
                "audio_stats", "spu_events", "spu_events_reset"}


def _code(src):
    """the source without comments and docstrings (they may only mention a windowed run)"""
    import ast
    try:
        t = ast.parse(src)
        for n in ast.walk(t):
            if isinstance(getattr(n, "body", None), list):
                n.body = [x for x in n.body if not (isinstance(x, ast.Expr) and isinstance(x.value, ast.Constant))] or [ast.Pass()]
        return ast.unparse(t)
    except (SyntaxError, ValueError):
        return src


def level(src: str = "") -> int:
    v = os.environ.get("RUNNER_FAST", "0")
    v = int(v) if v.isdigit() else 0
    if v and OFF.search(src):
        return 0
    if v > 1 and NORMAL.search(_code(src)) and os.environ.get("RUNNER_FAST_FORCE") != "1":
        return 1
    return v


class Clock:
    """time.time() / time.sleep() of the runner and the tests: real time, or game time while turbo is on"""

    def __init__(self):
        self.d, self.on, self.off = None, False, 0.0          # off: this clock - real clock (it runs ahead after turbo)
        self.f = self.rate = 0.0; self.sync_t = self.moved_t = 0.0; self.extra = self.base = 0.0; self.last = 0.0; self.squeeze = 1.0

    def attach(self, d):
        self.d = d

    def detach(self):
        """the game is about to be stopped: real time again, no more commands to it"""
        if self.on:
            self.off = self.last - _rt.time(); self.on = False
        self.d = None

    def _sync(self):
        t = _rt.perf_counter()
        try:
            f = self.d.raw("frame").get("frame")
        except (OSError, ValueError):
            f = None
        t2 = _rt.perf_counter()
        if f is None:
            f = self.f
        if f > self.f:
            if t2 > self.sync_t:
                r = (f - self.f) / (t2 - self.sync_t); self.rate = r if not self.rate else 0.5 * (self.rate + r)
            self.moved_t = t2
        elif t2 - self.moved_t > 1.0:                             # the game stands still: real time counts
            self.extra += t2 - max(self.sync_t, self.moved_t)
        self.f, self.sync_t = f, t2

    def turbo(self, on: bool):
        on = bool(on and self.d)
        if on == self.on:
            return
        if on:
            self.base = self.time(); self.extra = 0.0
            self.d.raw("turbo", enabled=1)
            self.f0 = self.f = self.d.raw("frame").get("frame") or 0
            self.sync_t = self.moved_t = _rt.perf_counter(); self.rate = 0.0; self.last = self.base; self.on = True
        else:
            self._sync(); v = self._game()
            self.on = False; self.off = v - _rt.time()
            try:
                self.d.raw("turbo", enabled=0)
            except OSError:
                pass

    def _game(self):
        v = self.base + (self.f - self.f0) / HZ + self.extra
        self.last = max(self.last, v)
        return self.last

    def time(self):
        if not self.on:
            return _rt.time() + self.off
        gap = _rt.perf_counter() - self.sync_t
        if gap > 0.03 or not self.rate:
            self._sync(); return self._game()
        self.last = max(self.last, self.base + (self.f - self.f0 + gap * self.rate * 0.9) / HZ + self.extra)
        return self.last

    def sleep(self, s):
        if not self.on or s <= 0:
            return _rt.sleep(max(0.0, s))
        if s >= 0.3:
            s *= self.squeeze
        if s < 2.0 / HZ:                                          # a poll pause: the next command waits for a vblank anyway
            return _rt.sleep(s / max(1.0, self.rate / HZ))
        self._sync(); end = self._game() + s
        while True:
            left = (end - self._game()) * HZ
            if left < 0.5:
                return
            _rt.sleep(min(0.25, max(0.0005, left / (self.rate or HZ) * 0.8)))
            self._sync()


CLOCK = Clock()
proxy = types.ModuleType("time", "runner.fast: game time while turbo is on")
proxy.__dict__.update({k: v for k, v in _rt.__dict__.items() if not k.startswith("__")})
proxy.time, proxy.sleep = CLOCK.time, CLOCK.sleep
proxy.monotonic = CLOCK.time


_KEEP = ("fast.py", "session.py", "__main__.py", "dt.py", "mcp_server.py", "bench.py")
_roots, _seen = [], [0]


def _ours(f):
    f = (f or "").replace("\\", "/").lower()
    return any(f.startswith(r) for r in _roots) and f.rsplit("/", 1)[-1] not in _KEEP


def _import(name, globals=None, locals=None, fromlist=(), level=0):
    if name == "time" and level == 0:
        return proxy
    m = builtins.__import__(name, globals, locals, fromlist, level)
    if len(sys.modules) != _seen[0]:
        convert_helpers()
    return m


def game_time(mod):
    """`import time` inside `mod` (also inside its functions, also later) gives the proxy; call before exec_module"""
    b = dict(builtins.__dict__); b["__import__"] = _import
    mod.__dict__["__builtins__"] = b
    return mod


def convert_helpers():
    """modules a test imported (its own helpers / the u2 drivers): their `time` becomes the proxy too"""
    _seen[0] = len(sys.modules)
    for m in list(sys.modules.values()):
        if _ours(getattr(m, "__file__", None)):
            for k, v in list(m.__dict__.items()):
                if v is _rt:
                    m.__dict__[k] = proxy


def install(roots):
    """from now on every module loaded from `roots` keeps game time, also one loaded through importlib.util (sibling tests)"""
    import importlib.util as iu
    if _roots:
        return
    _roots.extend(str(r).replace("\\", "/").lower().rstrip("/") + "/" for r in roots)
    real = iu.module_from_spec

    def module_from_spec(spec):
        m = real(spec)
        return game_time(m) if _ours(spec.origin) else m
    iu.module_from_spec = module_from_spec


def pin_cpu(copy_dir):
    """Uncap CPU (C189) learns the host's speed while a test runs and raises the emulated CPU step by step: game frames then fall
    differently from run to run. Fast mode starts at the ceiling, so every run of a test has the same CPU speed."""
    pct = os.environ.get("RUNNER_FAST_CPU", "1000")       # 0: leave the guard's memory alone
    if pct == "0":
        return
    h = 0x811C9DC5
    for c in re.sub(r"[^A-Za-z0-9-]", "_", os.environ.get("CHI_C189_HOST") or os.environ.get("COMPUTERNAME") or "host")[:47].encode():
        h = ((h ^ c) * 0x01000193) & 0xFFFFFFFF
    for f in {Path(copy_dir) / ("oc_host_%08x.txt" % h), *Path(copy_dir).glob("oc_host_*.txt")}:
        f.write_text("ok=%s fail=0 wait=60 explore=0\n" % pct, newline="\n")


def light(src):
    """level 2: rewind snapshots and 2x supersampling cost 40 % of turbo (121 -> 195 vblanks/s while driving) and change neither
    the game nor the VRAM screenshots: off, unless the test is about them. RUNNER_FAST_KEEP=1 keeps the caller's settings."""
    if os.environ.get("RUNNER_FAST_KEEP") == "1" or re.search(r"(?i)rewind|supersampl|RUNNER_SETTINGS", src):
        return False
    os.environ.pop("RUNNER_REWIND", None)
    os.environ["RUNNER_SETTINGS"] = ";".join(filter(None, [os.environ.get("RUNNER_SETTINGS", ""), "supersampling=1", "rewind=false"]))
    return True


def together(d, *cmds):
    """several debug commands [(name, {args}), ...] handed over at once: the game serves one per vblank, so they run in
    consecutive vblanks (sent one after the other, a busy PC puts 0-3 vblanks between them) -> their replies"""
    import socket
    con = []
    try:
        for name, kw in cmds:
            d.n += 1
            c = socket.create_connection(("127.0.0.1", d.port), timeout=40); con.append(c)
            c.sendall((json.dumps(dict(kw, id=d.n, cmd=name), separators=(",", ":")) + "\n").encode())
        return [json.loads(c.makefile("r", encoding="utf-8").readline()) for c in con]
    finally:
        for c in con: c.close()


# --- save states ---------------------------------------------------------------------------------------------------------
SLOT = 11                                                         # the runtime's last slot; tests use low ones


def md5(p):
    h = hashlib.md5()
    with open(p, "rb") as f:
        for c in iter(lambda: f.read(1 << 20), b""):
            h.update(c)
    return h.hexdigest()


NOKEY = {"CHI_TEST_POSE", "CHI_PKG_DIR", "CHI_TEST_BUILD"}


def state_key(copy_dir, pkg_id, extra=()):
    """exe + package + settings + Mods state + every CHI_ / PSX_ variable: any difference = another key"""
    d = Path(copy_dir); h = hashlib.md5()
    exe = d / "Driver_Recompiled.exe"
    h.update((md5(exe) + "|" + (pkg_id or md5(d / "mods/packages/driver.chicago/0.1.0/manifest.toml"))).encode())
    for f in ("settings.toml", "mods/state.toml", "game.toml", "game_options.toml"):
        p = d / f
        h.update(f.encode() + (p.read_bytes() if p.exists() else b"-"))
    for k in sorted(os.environ):
        if k.upper().startswith(("CHI_", "PSX_")) and k.upper() not in NOKEY:
            h.update(("%s=%s\n" % (k.upper(), os.environ[k])).encode("utf-8", "replace"))
    for x in extra:
        h.update(str(x).encode())
    return h.hexdigest()[:16]


CAR0 = 0x8009B0A4
VBL, CITY, VARIANT = 0x80095250, 0x80096834, 0x80093620    # the game's vblank count, level city, Driver 2 variant word


class States:
    def __init__(self, root, copy_dir, d, slot=SLOT):
        self.root, self.copy, self.d, self.slot = Path(root), Path(copy_dir), d, slot
        self.root.mkdir(parents=True, exist_ok=True)
        for f in sorted(self.root.glob("*.pst"), key=lambda f: f.stat().st_mtime)[:-300]:       # ~1.7 MB each: the newest 300 stay
            f.unlink(missing_ok=True); f.with_suffix(".json").unlink(missing_ok=True)

    def _wait(self, op, timeout=20.0):
        g0 = self.d.raw("savestate_status").get("generation")
        r = self.d.raw("savestate", op=op, slot=self.slot)
        if not r.get("ok"):
            return False
        t = _rt.time()
        while _rt.time() - t < timeout:
            s = self.d.raw("savestate_status")
            if s.get("generation") != g0 and not s.get("pending"):
                return bool(s.get("last_ok"))
            _rt.sleep(0.005)
        return False

    def _word(self, a):
        return int.from_bytes(self.d.ram(a, 4), "little")

    def poke(self, a, v):
        for k in range(4):
            self.d.raw("write_ram", addr="0x%08X" % (a + k), val=v >> 8 * k & 255)

    def meta(self, name):
        try: return json.loads(self.path(name).with_suffix(".json").read_text())
        except (OSError, ValueError): return {}

    def _file(self):
        c = self.copy / "cards"
        hit = list(c.glob("*/state_*slot%02d.pst" % self.slot))
        if hit:
            return hit[0]
        any_ = list(c.glob("*/state_*slot*.pst"))
        if any_:
            return Path(re.sub(r"slot\d\d", "slot%02d" % self.slot, str(any_[0])))
        return c / "scph1001" / ("state_000738F8_slot%02d.pst" % self.slot)

    def path(self, name):
        return self.root / (name + ".pst")

    def save(self, name, label="", **more):
        lv = {**more, "vbl": self._word(VBL), "city": self._word(CITY), "variant": self._word(VARIANT), "pos": [self._word(CAR0 + 0x18), self._word(CAR0 + 0x20)]}
        if not self._wait("save"):
            return False
        f = self._file()
        if not f.exists():
            return False
        tmp = self.path(name).with_suffix(".tmp%d" % os.getpid())
        shutil.copyfile(f, tmp); os.replace(tmp, self.path(name))
        self.path(name).with_suffix(".json").write_text(json.dumps(dict(lv, label=label, name=name, bytes=f.stat().st_size, made=_rt.strftime("%Y-%m-%d %H:%M"))))
        return True

    def load(self, name, ahead=True):
        p = self.path(name)
        if not p.exists():
            return False
        f = self._file(); f.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(p, f)
        # the plugins notice a restored state only by the vblank count going back; loading a LATER state left them on the old
        # level's variant (arena state after Chicago: variant word 10 -> 1): put the count ahead of the state's first
        now, then = self._word(VBL), self.meta(name).get("vbl", 0)
        if ahead and now <= then + 100:           # (never while booting: a refused state would leave the boot waiting for ever)
            self.poke(VBL, then + 200); self.d.raw("frame"); self.d.raw("frame")
        ok = self._wait("load")
        if ok:
            os.utime(p)
        return ok
