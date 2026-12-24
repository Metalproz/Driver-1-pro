"""runner.session - one game instance on a test copy, driven like a browser page (Q42, Infrastructure 23.10.).

Test-copy only: dt.prepare + dt.launch (devtest/<copy>, own memory cards, own debug port, BELOW_NORMAL); never build-dev
or build-release. The process is stopped by its PID only. Every step goes to <run dir>/steps.jsonl; the console gets one
short line per step (capped), screenshots / WAVs / dumps stay on disk.
"""
from __future__ import annotations

import contextlib, glob, json, math, os, shutil, struct, sys, time, wave
import time as _real_time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent.parent))
import dt  # noqa: E402

WORK = dt.CHI / "work"
RUNS = dt.OUT / "runner"

# game addresses (Driver 1, see chicago/NOTES.md)
CITY, MISSION, NIGHT = 0x80096834, 0x80096808, 0x80096850
AREA, LOADING, VSYNC, REGION = 0x800972C0, 0x800969E8, 0x80095250, 0x8009732C
CARS, CAR_SIZE, AI_REC = 0x8009B0A4, 0x18C, 0x80098950
C213_BLNKW, C213_MARK = 0x800939F0, 0x800939F4      # C213 plugin: wipe request count, marker 'C213' (menu behaviour on)
C213_A, C213_B = 0x33313243, 0x42313243              # 'C213': own city's group first; 'C21B' (CHI_C213B, #45): Driver 1's group order
BTN = dt.BTN
PAGE_TITLE = 0x9F0821D8                               # plugin MENU_LIST + 8: the page title string (changes on a page turn)
CH_SCREEN = 0x801CDE5C                                # frontend screen: 2 = Take a Ride city list
MENU_CURSOR = 0x801CE088                              # C238: Take a Ride list cursor = the plugin's row index on the page
# C562 (#189, CHI_C562=1): maps with the start-point screen after the car (plugin c562_spawn.c table); spawn N = row N (1 = Default)
C562_MAPS = ("miami", "frisco", "la", "ny", "chicago", "havana", "vegas", "rio", "desert", "newtown")
MAIN_CURSOR = 0x801CDE60                              # #76: main-menu cursor (0 Undercover .. 5 Take a Ride; CHI_U2: 8 = Undercover (Driver 2))
IN_FRONTEND = 0x800967C8                              # Driver 1's gInFrontend (gp+0x58): 0 GameStart .. 1 ReInitFrontend (#50 C215)
VARIANT = 0x80093620                                  # plugin mirror word: magic 0x56, low nibble = the level variant
D1_CITY = {"miami": 0, "frisco": 1, "interview": 2, "la": 3, "ny": 5, "desert": 6, "newtown": 7}
D2_VARIANT = {"chicago": (1, 2), "havana": (3, 4), "vegas": (6, 7), "rio": (8, 9)}


def probe_env(name: str | None = None, default_newest: bool = True) -> dict:
    """#50: env for a probe-like run = probes.json entry `name` (else PROBE, else the newest entry with an env when
    default_newest) 'env' (package) + 'run_env' (runtime switches). RUN_ENV="K=V,K=V" replaces the entry's run_env
    (RUN_ENV="" = none: a stale probe's test switch, e.g. probe 42's CHI_C212=0, is not re-applied). Every CHI_* set in
    the shell wins over both."""
    pr = json.load(open(dt.HERE.parents[1] / "probes.json", encoding="utf-8"))
    name = name or os.environ.get("PROBE")
    if name and name not in pr and (HERE / "retired_probes.json").exists():   # #94: a published-over probe (45 -> 46) tests still name
        pr = dict(json.load(open(HERE / "retired_probes.json", encoding="utf-8")), **pr)
    if name:
        p = pr[name]
    elif default_newest:
        p = [v for v in pr.values() if isinstance(v, dict) and v.get("env")][-1]
    else:
        p = {}
    env = dict(p.get("env", {}) or {})
    if "RUN_ENV" in os.environ:
        env.update(dict(kv.split("=", 1) for kv in os.environ["RUN_ENV"].replace(";", ",").split(",") if "=" in kv))
    else:
        env.update(p.get("run_env", {}) or {})
    env.update({k: v for k, v in os.environ.items() if k.startswith("CHI_")})
    return env

BASE_STATE = """format_version = 2

[[package]]
id = "driver.chicago"
version = "0.1.0"

[[package]]
id = "driver.personal"
version = "1.0.0"

[[feature]]
package_id = "driver.personal"
id = "skip-intro"
enabled = true

[[feature]]
package_id = "driver.personal"
id = "unlock-all"
enabled = true

[[feature]]
package_id = "driver.chicago"
id = "model-table"
enabled = true

[[feature]]
package_id = "driver.chicago"
id = "chicago-slot"
enabled = true
values = { city = "la", menu = "pages" }
"""


class StepFailed(AssertionError):
    pass


class Session:
    """with Session("bus_head_on", day="var_polish_opt2d_day.lev", ...) as s: s.menu("take_a_ride/chicago") ..."""

    def __init__(self, test: str, day: str = "var_polish_opt2d_day.lev", night: str | None = "var_polish_opt2d_night.lev",
                 copy: str = "runner", port: int = 4468, build: str = "build-test", s4: bool = True, dev_mode: bool = True,
                 env: dict | None = None, out: str | None = None, quiet: bool = False, reuse: bool = False, start=None,
                 fast: int | None = None):
        global time
        v = os.environ.get("RUNNER_FAST", "0")          # #406: 0 = off (nothing changes), see runner/fast.py
        self.fast_level = (int(v) if v.isdigit() else 0) if fast is None else fast
        self.F = self.states = None
        if self.fast_level:
            from runner import fast as F
            self.F = F
            time = dt.time = F.proxy                       # holds, gaps and time-outs in game time while turbo is on
        self.test, self.copy, self.port, self.build = test, copy, port, build
        self.day = str(WORK / day) if not os.path.isabs(day) else day
        self.night = (str(WORK / night) if night and not os.path.isabs(night) else night)
        self.s4, self.dev_mode, self.env, self.quiet, self.reuse = s4, dev_mode, dict(env or {}), quiet, reuse
        self.start_d2 = start            # (x, z) Driver 2 coords: the level STARTS there (package start)
        self.dir = Path(out) if out else RUNS / ("%s-%s" % (time.strftime("%Y%m%d-%H%M%S"), test))
        if not out:                      # C186: two runs started in the same second (parallel copies) shared one dir
            base, k = self.dir, 1
            while True:
                try:
                    self.dir.mkdir(parents=True); break
                except FileExistsError:
                    k += 1; self.dir = base.with_name("%s-%d" % (base.name, k))
        self.dir.mkdir(parents=True, exist_ok=True)
        self.pose_file = self.dir / "pose.txt"
        self.steps, self.checks, self.p, self.d, self.t0 = [], [], None, None, _real_time.time()
        self._log = open(self.dir / "steps.jsonl", "w", encoding="utf-8")
        self._printed = 0

    # --- lifecycle -------------------------------------------------------------------------------------------------
    def __enter__(self):
        try:
            self.start()
        except BaseException as e:         # #76: a check failing inside start (C270 hooks) must not leave the game running
            try:                           # #77 (review 2): record the real failure first (stop() used to die on a
                self.record("error", ok=False, detail="%s: %s" % (type(e).__name__, e))   # missing dumps_before)
            except Exception:
                pass
            self.stop()
            raise
        return self

    def __exit__(self, et, ev, tb):
        if et is not None:
            self.record("error", ok=False, detail="%s: %s" % (et.__name__, ev))
            try:
                self.screenshot("on_error")
            except Exception:
                pass
        self.stop()
        return False

    def start(self):
        os.environ.update({"CHI_TEST_BUILD": self.build, "CHI_SLOT": "1", "CHI_MENU_PAGES": "1",
                           "CHI_TEST_POSE": str(self.pose_file), **self.env})
        if self.night:
            os.environ["CHI_NIGHT"] = self.night
        dt.BUILD = self.build
        if self.reuse:                     # an exact copy prepared elsewhere (ship pre-check): exe, package, state as they are
            d0 = dt.TEST / self.copy
        else:
            d0 = dt.prepare(self.copy, self.start_d2, self.day)
            st = BASE_STATE
            if os.environ.get("RUNNER_FRESH_CARD") == "1":   # C238 r2: a test that wants a new card's locks (no Unlock All)
                st = st.replace('id = "unlock-all"\nenabled = true', 'id = "unlock-all"\nenabled = false')
            elif os.environ.get("RUNNER_SELECT_MISSION") == "1":   # C288 (#86): Mods > Unlock All > Select Mission ticked
                st = st.replace('id = "unlock-all"\nenabled = true', 'id = "unlock-all"\nenabled = true\nvalues = { select-mission = "true" }')
            if self.dev_mode:
                st += '\n[[feature]]\npackage_id = "driver.personal"\nid = "dev-mode"\nenabled = true\n'
            if os.environ.get("RUNNER_REWIND"):          # C166: the Mods feature 'Rewind' on (as the user plays)
                st += '\n[[feature]]\npackage_id = "driver.personal"\nid = "rewind"\nenabled = true\n'
            if os.environ.get("RUNNER_XDRAW"):           # C94: "Extra draw distance"
                st += '\n[[feature]]\npackage_id = "driver.personal"\nid = "extra-draw"\nenabled = true\n'
            if os.environ.get("RUNNER_UNCAP"):           # C92: "Uncap GPU usage" at RUNNER_UNCAP % CPU
                st += ('\n[[feature]]\npackage_id = "driver.personal"\nid = "uncap-gpu"\nenabled = true\n'
                       'values = { cpu_percent = %d }\n' % int(os.environ["RUNNER_UNCAP"]))
            for pf in filter(None, os.environ.get("CHI_FEATURES_OFF", "").split(",")):   # C130: e.g. driver.personal:rewind
                pk, fe = pf.split(":")
                st += '\n[[feature]]\npackage_id = "%s"\nid = "%s"\nenabled = false\n' % (pk, fe)
            for pf in filter(None, os.environ.get("CHI_FEATURES_ON", "").split(",")):    # C199: e.g. psx.enhancement.pgxp:pgxp
                pk, fe, *vals = pf.split(":")         # C198: optional option values pkg:feature:k=v|k=v (strings)
                st += '\n[[feature]]\npackage_id = "%s"\nid = "%s"\nenabled = true\n' % (pk, fe)
                if vals:
                    st += 'values = { %s }\n' % ", ".join('%s = "%s"' % tuple(kv.split("=", 1)) for kv in vals[0].split("|"))
            (d0 / "mods" / "state.toml").write_text(st, encoding="utf-8")
            # RUNNER_SETTINGS="key=value;key=value": settings.toml overrides in the copy (host-speed profiling)
            sf = d0 / "settings.toml"
            if sf.exists():
                import re as _re
                txt = sf.read_text(encoding="utf-8")   # dt.prepare wrote build-dev's settings (minus memcards) just now
                for kv in filter(None, os.environ.get("RUNNER_SETTINGS", "").split(";")):
                    k, v = kv.split("=", 1)
                    txt, n = _re.subn(r"(?m)^(%s\s*=\s*).*$" % _re.escape(k.strip()), lambda m: m.group(1) + v.strip(), txt)
                    if not n:
                        raise SystemExit("RUNNER_SETTINGS: %s not in settings.toml" % k)
                sf.write_text(txt, encoding="utf-8")
            # C225 / Q101: RUNNER_SETTINGS_FILE=<settings.toml> replaces the copy's settings ([memcard] dropped), =none
            # removes it (a fresh install); RUNNER_STATE_FILE=<mods/state.toml> replaces the Mods state written above
            if os.environ.get("RUNNER_SETTINGS_FILE"):
                if os.environ["RUNNER_SETTINGS_FILE"].lower() == "none":
                    sf.unlink(missing_ok=True)
                else:
                    import re as _re2
                    txt = Path(os.environ["RUNNER_SETTINGS_FILE"]).read_text(encoding="utf-8")
                    txt = _re2.sub(r"(?ms)^\[memcard\].*?(?=^\[|\Z)", "", txt)
                    txt = _re2.sub(r"(?m)^(skip_launcher\s*=\s*).*$", r"\g<1>true", txt)
                    sf.write_text(txt, encoding="utf-8")
            if os.environ.get("RUNNER_STATE_FILE"):
                shutil.copy2(os.environ["RUNNER_STATE_FILE"], d0 / "mods" / "state.toml")
            flag = d0 / "chi_s4.flag"
            if self.s4:
                flag.write_text("1")
            elif flag.exists():
                flag.unlink()
        self.copy_dir = d0
        self._check_plugins(d0)
        self.dumps_before = set(glob.glob(str(d0 / "dev" / "dumps" / "*")))
        if self.F:
            if self.fast_level > 1: self.F.pin_cpu(d0)
            self.t_launch = _real_time.time()
        self.p, self.d = dt.launch(self.copy, self.port)
        self.record("launch", detail="copy %s port %d pid %d build %s s4 %s" % (self.copy, self.port, self.p.pid, self.build, self.s4))
        if self.F:
            self._fast_boot(d0)
        else:
            self.wait_for(lambda: (self.d.frame() or 0) >= 2300, float(os.environ.get("RUNNER_BOOT_S", "120")), "boot")   # #91: RUNNER_BOOT_S on a loaded machine
        self._check_hooks(d0)

    # --- fast mode (#406, RUNNER_FAST; every method below is a no-op / plain call without it) ---------------------------
    @contextlib.contextmanager
    def fast(self):
        """a stretch the test only waits through: turbo inside (RUNNER_FAST >= 1), as before after it"""
        if not self.F or getattr(self, "_held_normal", False):
            yield; return
        c = self.F.CLOCK; was = c.on and not self._menu_turbo; self._menu_turbo = False
        c.turbo(True)
        try:
            yield
        finally:
            if not was or getattr(self, "_held_normal", False):
                c.turbo(False)

    def _fast_boot(self, d0):
        d, F, raw = self.d, self.F, self.d.cmd
        def cmd(name, **kw):
            if name in F.NEEDS_NORMAL and not getattr(self, "_held_normal", False) and os.environ.get("RUNNER_FAST_FORCE") != "1":
                self._held_normal = True
                F.CLOCK.turbo(False)
                self.record("normal speed", detail="from here on (%s needs presented frames / host time / sound)" % name)
                _real_time.sleep(0.1)
            elif self._menu_turbo and _real_time.time() - self._menu_look > 0.1:      # level 1: turbo until the first level is there
                self._menu_look = _real_time.time()
                b = bytes.fromhex(raw("read_ram", addr="0x%08X" % (CARS + 0x18), len=12).get("hex", ""))
                if any(b):
                    self._menu_turbo = False; F.CLOCK.turbo(False)
            return raw(name, **kw)
        self._menu_turbo = False; self._menu_look = 0.0
        d.raw, d.cmd = raw, cmd
        F.CLOCK.attach(d)
        boot_s = float(os.environ.get("RUNNER_BOOT_S", "120"))
        with self.fast():
            done = False
            if os.environ.get("RUNNER_STATES") == "1":
                pid = d0 / "pkg_id.txt"
                self.state_key = F.state_key(d0, pid.read_text().strip() if pid.exists() else "")
                self.states = F.States(dt.TEST / "_cache" / "states", d0, d)
                name = self.state_key + "_boot"
                # C466: a state is refused until this process has made its memory blocks (within the first seconds): ask again
                while self.states.path(name).exists() and not done and (d.frame() or 0) < 2100:
                    if (d.frame() or 0) >= 300:
                        done = self.states.load(name, ahead=False)
                    time.sleep(0.0 if done else 1.0)
                if done:
                    self.record("wait", detail="boot (state %s, %.1fs after the launch)" % (name, _real_time.time() - self.t_launch))
            if not done:
                self.wait_for(lambda: (d.frame() or 0) >= 2300, boot_s, "boot")
                if self.states and self.wait_for(lambda: self.word(CH_SCREEN) == 1, 20, "main menu", fail=False):
                    self.states.save(self.state_key + "_boot")
        F.CLOCK.turbo(True)
        self._menu_turbo = self.fast_level == 1

    def menu(self, path: str):
        """Named navigation from the title screen (see _menu); RUNNER_FAST: in turbo, with shorter pauses between the presses
        (every press is still held and the menu's wipe awaited by game frames, cursors are read back)"""
        if not self.F:
            return self._menu(path)
        with self.fast():
            self.F.CLOCK.squeeze = float(os.environ.get("RUNNER_MENU_X", "0.35"))
            try:
                return self._menu(path)
            except StepFailed as e:
                if self.in_level():
                    raise
                self.record("menu again", detail="at normal speed after: %s" % e)
            finally:
                self.F.CLOCK.squeeze = 1.0
        for _ in range(6):                               # a press lost in turbo: back to the main menu, the old way
            if self.word(CH_SCREEN) == 1:
                break
            self.fe_press("triangle", gap=1.0)
        self._menu_retry = True
        try:
            return self._menu(path)
        finally:
            self._menu_retry = False

    def _check_plugins(self, d0):
        """C224 fix (#55, probe 44 lost on foot): the copy's manifests must declare every plugin the build expects exactly
        once. 'driver.on-foot' lives in driver.personal (old layout) or in a slot package's Driver 1 Pro (C224); none = the
        option silently gone, two = the launch fails. Any plugin id declared twice also fails here."""
        import re as _re
        ids, slot = [], False
        for m in (d0 / "mods" / "packages").glob("*/*/manifest.toml"):
            txt = m.read_text(encoding="utf-8", errors="replace")
            ids += _re.findall(r'(?m)^\[\[plugin\]\]\s*\nfeature\s*=\s*"[^"]*"\s*\nid\s*=\s*"([^"]+)"', txt)
            slot |= m.parent.parent.name == "driver.chicago" and 'id = "chicago-slot"' in txt
        dup = sorted({i for i in ids if ids.count(i) > 1})
        bad = []
        if dup:
            bad.append("declared twice: %s" % ", ".join(dup))
        if slot and "driver.on-foot" not in ids:
            bad.append("driver.on-foot declared by no package (Driver 1 Pro claim missing)")
        self.record("plugins", ok=not bad, detail="; ".join(bad) or "%d plugin ids, on-foot %s" % (len(ids), "driver.on-foot" in ids))
        if bad:
            raise StepFailed("package / build plugin mismatch: " + "; ".join(bad))

    def _check_hooks(self, d0):
        """C270 (#76): the runtime keeps only the first entry hook per (plugin id, address); a second, different callback
        is dropped and logged as 'C270 DUPLICATE ENTRY HOOK' (stderr, flushed at registration = before the boot frame).
        Any such line in this run's log fails the test (the dropped hook silently disabled C129 once)."""
        hits = []
        logs = [d0 / "run.log"] + [Path(x) for x in glob.glob(str(d0 / "dev" / "logs" / "*.log"))]
        for lg in logs:
            try:
                if lg.exists() and lg.stat().st_mtime >= self.t0 - 1:
                    hits += [l.strip() for l in lg.read_text(errors="replace").splitlines() if "C270 DUPLICATE ENTRY HOOK" in l]
            except OSError:
                pass
        # #77 (review 10): the runtime's counter g_mod_entry_duplicates, read through the debug server's ping (a build
        # before #77 has no field: the log line stays the check)
        try:
            dup = self.d.cmd("ping").get("entry_hook_duplicates")
        except Exception:
            dup = None
        if dup:
            hits.append("runtime counter entry_hook_duplicates = %d" % dup)
        self.record("hooks", ok=not hits, detail="; ".join(sorted(set(hits)))[:400]
                    or "no duplicate entry hooks (counter %s)" % ("n/a" if dup is None else dup))
        if hits:
            raise StepFailed("duplicate entry hook registered: " + hits[0])

    def stop(self):
        if self.F:
            self.F.CLOCK.detach()
        if self.p is not None and self.p.poll() is None:
            self.p.kill()                    # by PID (our own Popen), never by image name
            time.sleep(1)
        # #77 (review 2): dumps_before is set after _check_plugins; a failure before it must not raise here
        self.new_dumps = sorted(set(glob.glob(str(self.copy_dir / "dev" / "dumps" / "*"))) - self.dumps_before) \
            if hasattr(self, "copy_dir") and hasattr(self, "dumps_before") else []
        crash = getattr(self, "copy_dir", None) and self.copy_dir / "psx_crash.txt"
        if crash and crash.exists() and crash.stat().st_mtime > self.t0:
            self.record("crash", ok=False, detail=crash.read_text(errors="replace")[:300])
        stalls = [x for x in self.new_dumps if x.endswith("-stall")]      # watchdog fired, game recovered (FMV)
        self.new_dumps = [x for x in self.new_dumps if x not in stalls]
        if stalls:
            self.record("stalls", detail="recovered watchdog snapshots: " + " ".join(Path(x).name for x in stalls))
        if self.new_dumps:
            self.record("dumps", ok=False, detail=" ".join(self.new_dumps))
        if hasattr(self, "copy_dir"):
            logs = sorted(glob.glob(str(self.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
            src = Path(logs[-1]) if logs and os.path.getmtime(logs[-1]) > self.t0 else self.copy_dir / "run.log"
            if src.exists():
                shutil.copy2(src, self.dir / "game.log")       # dev-mode sends stdout to dev/logs
                # C268 #89 r3: a failed plugin guest-memory allocation (psxrecomp mod memory pool full) fails every test:
                # the plugin silently loses a feature (C204 on foot, C240 records, ...)
                try:
                    bad = [l.strip() for l in open(src, encoding="latin1") if "mod memory: ALLOCATION FAILED" in l
                           or "no guest memory" in l]
                except OSError:
                    bad = []
                if bad:
                    self.check("plugin guest memory (no failed allocation)", False,
                               "%d failed allocation(s): %s" % (len(bad), " | ".join(bad[:3])))
        self._log.close()

    # --- recording -------------------------------------------------------------------------------------------------
    def record(self, step, ok=True, detail="", **data):
        e = {"t": round(_real_time.time() - self.t0, 2), "step": step, "ok": ok, "detail": detail, **data}
        self.steps.append(e)
        self._log.write(json.dumps(e) + "\n"); self._log.flush()
        if not self.quiet and self._printed < 60:
            print("  %6.1fs %-4s %s %s" % (e["t"], "ok" if ok else "FAIL", step, str(detail)[:110]), flush=True)
            self._printed += 1
        return e

    def check(self, name, cond, detail=""):
        self.checks.append({"name": name, "ok": bool(cond), "detail": detail})
        self.record("check:" + name, ok=bool(cond), detail=detail)
        return bool(cond)

    # --- reading ---------------------------------------------------------------------------------------------------
    def word(self, a):
        return self.d.word(a)

    def ram(self, a, n):
        return self.d.ram(a, n)

    def poke32(self, a, v):
        for k, b in enumerate(struct.pack("<I", v & 0xFFFFFFFF)):
            self.d.cmd("write_ram", addr="0x%08X" % (a + k), val=b)
        self.record("poke", detail="%08x = %08x (readback %08x)" % (a, v, self.word(a)))

    def pos(self):
        return tuple(self.d.pos())

    def car(self, i):
        """(x, y, z, heading rad, damage) of car slot i (0 = player)."""
        raw = self.d.ram(CARS + i * CAR_SIZE, 0x180)
        x, y, z = struct.unpack_from("<3i", raw, 0x18)
        fx, fz = struct.unpack_from("<h", raw, 8)[0], struct.unpack_from("<h", raw, 20)[0]
        return x, y, z, math.atan2(fx, fz), struct.unpack_from("<H", raw, 0x17C)[0]

    def find_model(self, model):
        rec = self.d.ram(AI_REC, 0x50 * 22)
        for i in range(22):
            if rec[i * 0x50 + 0x10] == model:
                x, y, z, h, _ = self.car(i + 1)
                if (x, y, z) != (0, 0, 0):
                    return i + 1
        return None

    def in_level(self):
        return self.pos() != (0, 0, 0)

    def in_frontend(self):
        """Driver 1's gInFrontend: 1 after ReInitFrontend (back from a level), 0 from GameStart on (and from boot until
        the first level ends). The player position is NOT cleared by a quit, so in_level() alone is true in the next
        menu session too (#49: a stuck menu restarted the old city unnoticed)."""
        return self.word(IN_FRONTEND) != 0

    def level_city(self):
        """(CITY word, variant or -1) of the running level."""
        v = self.word(VARIANT)
        return self.word(CITY), (v & 15 if (v >> 24) == 0x56 else -1)

    def check_city(self, city, what=""):
        """The running level is `city` (D1 name or a D2 city): CITY word, for D2 cities / LA also the variant word."""
        c, var = self.level_city()
        d2v = [x for t in D2_VARIANT.values() for x in t]
        if city in D2_VARIANT:
            ok = c == 3 and var in D2_VARIANT[city]
        else:
            ok = c == D1_CITY[city] and (city != "la" or var not in d2v)
        return self.check("level is %s%s" % (city, (" (" + what + ")") if what else ""), ok, "CITY %d variant %d" % (c, var))

    def wait_game_start(self, what, timeout=120.0):
        """After a confirm in a menu session that followed a level: GameStart cleared gInFrontend, then the new level's
        world is loaded (wait_world). Fails if the game never starts (stuck menu)."""
        self.wait_for(lambda: not self.in_frontend(), timeout, "game start (%s)" % what)
        self.wait_for(self.in_level, timeout, "in level (%s)" % what)
        return self.wait_world(what=what)

    # --- waiting ---------------------------------------------------------------------------------------------------
    def wait_for(self, pred, timeout, what, poll=0.25, fail=True):
        timeout *= float(os.environ.get("RUNNER_WAIT_X", "1"))   # #91: wall-clock waits x N on a saturated host
        t = time.time()
        while time.time() - t < timeout:
            try:
                if pred():
                    self.record("wait", detail="%s (%.1fs)" % (what, time.time() - t))
                    return True
            except (OSError, ConnectionError):
                pass
            if self.p.poll() is not None:
                raise StepFailed("game exited while waiting for %s" % what)
            time.sleep(poll)
        self.record("wait", ok=False, detail="%s: timeout %ds" % (what, timeout))
        if fail:
            raise StepFailed("timeout waiting for " + what)
        return False

    def perf(self, secs=5.0):
        """(FPS, GP0 packets per game frame) over secs: game frames = word 0x800970D8 (PHASE), VBlanks = 0x80095250
        (research_fps.md method); packets from the runtime's GP0 ring counter (gpu_ring_stats total)."""
        p0, v0, g0 = self.word(0x800970D8), self.word(VSYNC), int(self.d.cmd("gpu_ring_stats").get("total", 0))
        time.sleep(secs)
        p1, v1, g1 = self.word(0x800970D8), self.word(VSYNC), int(self.d.cmd("gpu_ring_stats").get("total", 0))
        frames, vbl = (p1 - p0) & 0xFFFFFFFF, (v1 - v0) & 0xFFFFFFFF
        return (round(frames / vbl * 59.94, 1) if vbl else 0.0), (round((g1 - g0) / frames) if frames else 0)

    def alive(self, secs=3.0):
        a = self.word(VSYNC); time.sleep(secs); return self.word(VSYNC) != a

    # --- input -----------------------------------------------------------------------------------------------------
    def press(self, *buttons, hold=0.12, gap=0.8):
        self.d.press(*buttons, hold=hold, gap=gap)

    def tap(self, button, frames=1, gap=0.5):
        """C181 (Infrastructure #9): a frame-counted press for grids that move every frame a button is held (name entry):
        set the button, wait until the game's frame counter advanced `frames`, release."""
        f0 = self.d.frame() or 0
        self.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << BTN[button])))
        t = time.time()
        while (self.d.frame() or 0) < f0 + frames and time.time() - t < 2.0:
            time.sleep(0.005)                         # C447 (#152): was a busy loop (one TCP connection per poll, no sleep)
        self.d.cmd("clear_input")
        time.sleep(gap)

    def hold(self, *buttons):
        m = 0xFFFF
        for b in buttons:
            m &= ~(1 << BTN[b])
        self.d.cmd("set_input", buttons="0x%04X" % m)

    def release(self):
        self.d.cmd("set_input", buttons="0xFFFF")

    # --- frontend presses (C213, Infrastructure #41) ------------------------------------------------------------------
    # With C213 (plugin default on) every menu step runs Driver 1's wipe (FRONTEND 0x801C2114, ~6 drawn frames per phase,
    # the pad is not read meanwhile) and Back puts the cursor on the top row. Wall-clock presses got lost when the copy ran
    # slowly (several instances at BELOW_NORMAL: #37's c204_felony stuck on Miami's car page after wipe 2). fe_press holds
    # the button for at least FE_HOLD_VBL vblanks and then waits, in GAME time, until the plugin's wipe request word is 0
    # and FE_SETTLE_VBL more vblanks passed (covers the last 'open' phase that runs after the count reached 0).
    FE_HOLD_VBL, FE_SETTLE_VBL = 4, 24

    def _vs(self):
        return self.word(VSYNC)

    def c213_menu(self):
        return self.word(C213_MARK) in (C213_A, C213_B)

    def fe_settle(self, timeout=20.0):
        """wait (game time) until no C213 wipe is pending or running; no-op without the C213 marker"""
        if not self.c213_menu():
            return
        v0, t0 = self._vs(), time.time()
        while time.time() - t0 < timeout and (self.word(C213_BLNKW) != 0 or self._vs() - v0 < 8):
            time.sleep(0.02)
        v1 = self._vs()
        while time.time() - t0 < timeout and self._vs() - v1 < self.FE_SETTLE_VBL:
            time.sleep(0.02)

    def fe_press(self, *buttons, hold=0.12, gap=0.8):
        """a menu press that the frontend cannot miss: held >= FE_HOLD_VBL vblanks (and >= hold s), then the C213 wipe
        settles (game time), then the wall-clock gap as before"""
        m = 0xFFFF
        for b in buttons:
            m &= ~(1 << BTN[b])
        v0, t0 = self._vs(), time.time()
        self.d.cmd("set_input", buttons="0x%04X" % m)
        while (time.time() - t0 < hold or self._vs() - v0 < self.FE_HOLD_VBL) and time.time() - t0 < 10.0:
            time.sleep(0.01)
        self.d.cmd("clear_input")
        self.fe_settle()
        time.sleep(gap)

    # --- in-game pause menu (C447 #152: c190_replay's C442 lost-press safety for every Quick Replay test) ----------------
    PAUSE_CURSOR, QUICK_REPLAY_ROW = 0x80096F08, 8   # Driver 1's pause-menu cursor (rows 1,2,3,5,7,8,9: 4 / 6 are skipped)

    def vpress(self, button, hold=0.25, gap=0.5, vbl=4):
        """C442 (#151): a press the game cannot miss: held >= hold s AND >= vbl vblanks (the guest saw it), then the gap"""
        m = 0xFFFF & ~(1 << BTN[button])
        v0, t0 = self._vs(), time.time()
        self.d.cmd("set_input", buttons="0x%04X" % m)
        while (time.time() - t0 < hold or self._vs() - v0 < vbl) and time.time() - t0 < 10.0:
            time.sleep(0.01)
        self.d.cmd("clear_input")
        time.sleep(gap)

    def quick_replay(self, hold=0.25):
        """pause -> Quick Replay -> 'Are You Sure?' Yes, as c190_replay.quick_replay_path (C442, #151): every press held
        >= 4 vblanks, DOWN / UP until the pause cursor reads row 8 (a lost press is repeated, a doubled one undone); a
        cursor outside 0..15 (not the pause menu) falls back to the old fixed 5 downs and records it. Replaces the
        'start, 5 x down, cross, left, cross' wall-clock presses (a host stall lost one -> Film Director, frame 0).
        Test aid C442_DROP=n: the n-th DOWN is not sent (simulated lost press)."""
        drop = int(os.environ.get("C442_DROP", "0"))
        self.vpress("start", hold, 1.2)
        cur, sent, tries = self.word(self.PAUSE_CURSOR), 0, 0
        if not 0 <= cur <= 15:
            self.record("quick replay path", ok=False, detail="cursor %x not a pause row: fixed 5 downs" % cur)
            for _ in range(5):
                self.vpress("down", hold, 0.5)
        else:
            while cur != self.QUICK_REPLAY_ROW and tries < 16:
                tries += 1
                b = "down" if cur < self.QUICK_REPLAY_ROW else "up"
                sent += 1
                if b == "down" and sent == drop:
                    time.sleep(hold + 0.5)
                else:
                    self.vpress(b, hold, 0.5)
                t0 = time.time()
                while self.word(self.PAUSE_CURSOR) == cur and time.time() - t0 < 1.0:
                    time.sleep(0.05)
                cur = self.word(self.PAUSE_CURSOR)
            self.record("quick replay path", ok=cur == self.QUICK_REPLAY_ROW, detail="cursor %d after %d presses%s" %
                        (cur, tries, " (C442_DROP %d)" % drop if drop else ""))
        self.vpress("cross", hold, 1.0)
        self.vpress("left", hold, 0.6); self.vpress("cross", hold, 0.3)   # "Are You Sure?" -> Yes

    def cursor_to(self, row: int, what: str = "", timeout: float = None):
        """C238 (#55): move the Take a Ride list cursor to plugin row `row` by reading the cursor after each DOWN press (the
        cursor skips locked / greyed rows, so fixed press counts land elsewhere on a fresh card). A press the menu has not
        taken yet (cursor unchanged: list still opening, wipe running) is retried; StepFailed only when the cursor has gone
        round the whole list without reaching the row (locked / not packaged) or after `timeout` s.
        #59 17:32: the first version declared 'not reachable' after 3 unchanged reads while the list was still opening."""
        if timeout is None:                                   # U2-B 10.11.: a saturated host moves the cursor one row per ~10 s
            timeout = float(os.environ.get("RUNNER_CURSOR_TIMEOUT", "30"))
        t0, order, stuck, laps = time.time(), [], 0, 0
        while time.time() - t0 < timeout:
            cur = self.word(MENU_CURSOR)
            if cur == row:
                return
            if not order or order[-1] != cur:
                if cur in order and len(order) >= 2:          # back at a row already visited: the full cycle is known
                    laps += 1                                # U2-D 10.11.: a saturated host can take one DOWN twice and
                    if laps >= 3:                             # jump over the row: fail only after 3 laps without it
                        break
                    order = []
                order.append(cur); stuck = 0
            else:
                stuck += 1
                if stuck > 1:
                    time.sleep(0.5 * min(stuck, 4))           # the menu did not take the press yet
            self.fe_press("down", gap=0.5)
        raise StepFailed("menu %s: row %d not reachable (locked / greyed?), cursor visited %s" % (what, row, order))

    def main_to(self, row: int, timeout: float = 40.0):
        """#76 (C268): move the main-menu cursor to `row` with RIGHT presses, reading it after each press (with CHI_U2=1 the
        ring is Undercover, Undercover (Driver 2) = row 8, Car Chases, Training, Cheats, Driving Games, Take a Ride ..)"""
        timeout = float(os.environ.get("RUNNER_MAIN_TIMEOUT", timeout))   # #91: a saturated host (as U2-B's RUNNER_CURSOR_TIMEOUT)
        t0, n = time.time(), 0
        while time.time() - t0 < timeout and n < int(os.environ.get("RUNNER_MAIN_PRESSES", "24")):
            if self.word(MAIN_CURSOR) == row:
                return
            self.fe_press("right"); n += 1
        if self.word(MAIN_CURSOR) == row:            # #77 (review 8): the last press may have reached it
            return
        raise StepFailed("main menu: row %d not reached (cursor %d after %d presses)" % (row, self.word(MAIN_CURSOR), n))

    def wait_city_list(self, timeout: float = 15.0):
        """C238 r2 (#55): wait until Take a Ride's city list is the screen (0x801CDE5C == 2) before navigating it."""
        t0 = time.time()
        while time.time() - t0 < timeout:
            if self.word(CH_SCREEN) == 2:
                return True
            time.sleep(0.2)
        self.record("city list", ok=False, detail="screen word %d after %.0f s (navigating anyway)" % (self.word(CH_SCREEN), timeout))
        return False

    def _menu(self, path: str):
        """Named navigation from the title screen (pages menu, quick-city-select off):
        take_a_ride/<miami|frisco|la|ny|newtown|interview|desert|chicago|havana|vegas|rio>[/night], undercover/new_game."""
        parts = path.split("/")
        self.press("triangle"); time.sleep(2)
        if parts[0] == "undercover":
            self.press("cross"); time.sleep(2); self.press("cross")
            t = time.time()
            while time.time() - t < 150 and not self.in_level():   # intro FMV: start skips it
                time.sleep(9); self.press("start", gap=0.5)
            self.record("menu", ok=self.in_level(), detail=path)
            return
        rows = {"miami": 0, "frisco": 1, "la": 2, "ny": 3, "newtown": 4, "interview": 5, "desert": 6}
        self.spawn = next((int(p[6:]) for p in parts if p.startswith("spawn=")), int(os.environ.get("RUNNER_SPAWN", "1")))   # C562
        self.main_to(5)                              # Take a Ride (#76: by the cursor word; CHI_U2 adds a row)
        self.fe_press("cross")
        time.sleep(1.5)
        self.wait_city_list()
        city = parts[1]
        d2rows = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}
        if city in d2rows and city != "chicago" and not os.environ.get("CHI_%s_DAY" % city.upper()):
            # Polish 30.10.: an unpackaged city's row is greyed and the cursor skips it, so a fixed row index loads another
            # city (Rio -> Chicago) or stalls; package all four (CHI_HAVANA_DAY / CHI_VEGAS_DAY / CHI_RIO_DAY)
            raise StepFailed("menu %s: CHI_%s_DAY not set (the D2 rows assume all four cities are packaged)" % (path, city.upper()))
        # C238 (#55): rows are reached by reading the cursor (locked D1 cities on a fresh card are skipped by the cursor)
        if city in d2rows:                           # page 2 "Driver 2 cities": Chicago, Havana, Las Vegas, Rio (M3)
            try:
                self.cursor_to(7, path)              # page 1 row 7 = "Driver 2 cities"
                turned = False
            except StepFailed as e:                  # #411: the second try after a lost press: the list reopened on that page (6 rows)
                if not getattr(self, "_menu_retry", False) or not str(e).endswith("[0, 1, 2, 3, 4, 5]"):
                    raise
                turned = True; self.record("menu", detail="the list is already on the Driver 2 page")
            if not turned:
                title = self.word(PAGE_TITLE)
                self.fe_press("cross", gap=1.0); time.sleep(1)
                t0 = time.time()                     # C238 r2: the page has turned (its title pointer changed)
                while time.time() - t0 < 10 and self.word(PAGE_TITLE) == title:
                    time.sleep(0.2)
            self.cursor_to(d2rows[city], path)
            self.fe_press("cross"); time.sleep(3)
        else:
            self.cursor_to(rows[city], path)
            self.fe_press("cross"); time.sleep(3)
        nt = city in ("newtown", "interview") or (city == "desert" and self.word(C213_MARK) == C213_B)   # C213B (k): + Desert
        if nt and os.environ.get("CHI_CARPACKS"):   # C177: Newtown (C194: + Interview) opens on the car groups
            self._car_pick(next((int(p[4:]) for p in parts if p.startswith("car=")), 0), city)
            self.wait_for(self.in_level, 120, "in level (%s)" % path)
            time.sleep(3)
            self.record("menu", detail="%s city %d" % (path, self.word(CITY)))
            return
        if len(parts) > 2 and parts[2] == "night":
            self.fe_press("down")
        for _ in range(next((int(p[3:]) for p in parts if p.startswith("wx=")), 0)):   # C174: weather row N
            self.fe_press("down", gap=0.5)
        self.fe_press("cross")
        if (city in d2rows or city in ("miami", "frisco", "la", "ny")) and os.environ.get("CHI_CARPACKS"):   # C177: + D1 cities
            # C157: with car packs the Day/Night screen turns into the car list (8 rows a page, row 0 of page 1 = the
            # city's own car); path part car=N picks list entry N (0 = own car)
            car = next((int(p[4:]) for p in parts if p.startswith("car=")), 0)
            self._car_pick(car, city)
        self.wait_for(self.in_level, 120, "in level (%s)" % path)
        time.sleep(3)
        self.record("menu", detail="%s city %d" % (path, self.word(CITY)))
        if city in d2rows:                           # the variant word says which D2 city really loaded (CITY is 3 for all)
            want = {"chicago": (1, 2), "havana": (3, 4), "vegas": (6, 7), "rio": (8, 9)}[city]
            v = self.word(0x80093620)
            if (v >> 24) == 0x56 and (v & 15) not in want:
                raise StepFailed("menu %s: loaded variant %d, not %s" % (path, v & 15, want))

    def car_list_pick(self, car=0, d2=True, city=None):
        """C157: with car packs packaged (CHI_CARPACKS) the Day / Night confirm of a Driver 2 city opens the car select;
        pick entry `car` (0 = the city's own car, N = index row N - 1). No-op without packs or for Driver 1 cities."""
        if not (d2 and os.environ.get("CHI_CARPACKS")):
            return
        self._car_pick(car, city)

    def car_groups(self, city=None):
        """C172: the car select's groups as the plugin builds them: [(game, city, [entries])], entries = list entry numbers
        (index row + 1; 0 = the running city's own car first in its group, its flagged pack row skipped)."""
        import glob as _g
        idx = _g.glob(str(self.copy_dir / "mods" / "packages" / "driver.chicago" / "*" / "assets" / "cars" / "index.bin"))
        b = open(idx[0], "rb").read() if idx else b""
        n = struct.unpack_from("<I", b, 4)[0] if len(b) >= 8 else 0
        rows = [tuple(b[8 + 84 * i + 80: 8 + 84 * i + 84]) for i in range(n)]
        d2c = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}.get(city if city else "", -1)
        d1c = {"miami": 0, "frisco": 1, "la": 2, "ny": 3, "newtown": 4, "interview": 5, "desert": 6}.get(city if city else "", -1)   # C177 (C181: Desert, C194: Interview)
        groups = []
        for i, (game, cty, model, flags) in enumerate(rows):
            if not groups or groups[-1][0] != game or groups[-1][1] != cty:
                groups.append((game, cty, []))
            # C177: a D1 map's own car (model 5, not the demo 0x40) is not listed twice, like a D2 city's 0x80 row
            groups[-1][2].append((i + 1, flags | (0x80 if game == 1 and model == 5 and not flags & 0x40 else 0)))
        if os.environ.get("CHI_C857") == "1":                  # C857 (#367): the beta cars (group 1/7) join Miami's carousel
            beta = [e for g, c, ents in groups if (g, c) == (1, 7) for e in ents]
            groups = [(g, c, ents + (beta if (g, c) == (1, 0) and os.environ.get("CHI_C704_FORCE") == "1" else []))
                      for g, c, ents in groups if (g, c) != (1, 7)]
        if os.environ.get("CHI_C560") == "1":                  # C560 (#189): one list for every map (no own-car row / group)
            out = []
            for game, cty, ents in groups:
                top = next((e for e, f in ents if f & 0x80), None)
                out.append((game, cty, ([top] if top is not None else []) + [e for e, f in ents if e != top]))
            return out
        if d1c >= 0 and not any(g == 1 and c == d1c for g, c, _e in groups):   # C177: Newtown's own-car-only group
            k = next((i for i, (g, c, _e) in enumerate(groups) if g > 1 or (g == 1 and c > d1c)), len(groups))
            groups.insert(k, (1, d1c, []))
        mark = self.word(0x800939F4)
        c213 = mark in (C213_A, C213_B)                       # C213 (plugin marker 'C213'): own city's group first, every
        out = []                                               # other group starts with its city's own car (0x80 / D1 model 5)
        for game, cty, ents in groups:
            own = (game == 2 and cty == d2c) or (game == 1 and cty == d1c)
            lst = ([0] if own else []) + [e for e, f in ents if not (own and f & 0x80)]
            if c213 and not own:
                top = next((e for e, f in ents if f & 0x80), None)
                if top is not None:
                    lst = [top] + [e for e in lst if e != top]
            out.append((game, cty, lst))
        if mark == C213_A:                                     # C213B ('C21B'): the groups keep Driver 1's order (Miami first)
            out = [g for g in out if 0 in g[2]] + [g for g in out if 0 not in g[2]]
        return out

    def _car_pick(self, car, city=None):
        """C172 two screens: Day / Night cross -> the groups (cursor on the running city's group) -> the group's cars."""
        time.sleep(1.5)
        if os.environ.get("CHI_C560") == "1":             # C560 (#189): car 0 (own car) = the map's own row, else the first car
            groups = self.car_groups(city)
            if car == 0 and groups:
                d2c = {"chicago": 0, "havana": 1, "vegas": 2, "rio": 3}.get(city or "", -1)
                d1c = {"miami": 0, "frisco": 1, "la": 2, "ny": 3, "newtown": 4}.get(city or "", -1)
                own = next((l[0] for g, c, l in groups if l and ((g == 2 and c == d2c) or (g == 1 and c == d1c))), None)
                car = own if own is not None else groups[0][2][0]
            self._car_pick_raw(car, city, groups)
            self._spawn_pick(city)
            return
        b = self.word(C213_MARK) == C213_B                 # C213B: the cursor starts on the TOP group (Miami), not the own one
        if car == 0 and not b:                        # the cursor starts on the running city's group, its own car first
            self.fe_press("cross", gap=1.0); self.fe_press("cross"); self._spawn_pick(city); return
        groups = self.car_groups(city)
        if not groups:                                # C447 (#152): no index.bin / no groups (was ZeroDivisionError below)
            raise StepFailed("car pick %s car=%s: no car groups (mods/packages/driver.chicago/*/assets/cars/index.bin "
                             "missing or empty in %s)" % (city, car, self.copy_dir))
        g0 = 0 if b else next((k for k, (game, cty, lst) in enumerate(groups) if 0 in lst), 0)
        hit = next(((k, lst.index(car)) for k, (game, cty, lst) in enumerate(groups) if car in lst), None)
        if hit is None:                               # C447 (#152): was a silent pick of the cursor group's first car
            raise StepFailed("car pick %s: car %s is in no group (groups %s)" % (city, car, [(g, c, l[:12]) for g, c, l in groups]))
        gk, pos = hit
        n = len(groups)
        dn = (gk - g0) % n
        for _ in range(dn if dn <= n // 2 else 0):
            self.fe_press("down", gap=0.5)
        for _ in range(0 if dn <= n // 2 else n - dn):
            self.fe_press("up", gap=0.5)
        self.fe_press("cross", gap=1.0)
        for _ in range(pos // 10):
            self.fe_press("right", gap=0.6)
        for _ in range(pos % 10):
            self.fe_press("down", gap=0.5)
        self.fe_press("cross")
        self._spawn_pick(city)

    def _carousel_page(self):
        """#407: the car the C857 carousel stands on (0 = the first), from the plugin's last cache line 'car K / N'; 0 = unknown"""
        import glob as _g, re as _re
        logs = sorted(_g.glob(str(self.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
        src = logs[-1] if logs and os.path.getmtime(logs[-1]) > self.t0 else str(self.copy_dir / "run.log")
        try:
            hit = _re.findall(r"C857 cache resident [0-9]+ B [(]car ([0-9]+) / [0-9]+[)]", open(src, encoding="latin1").read())
        except OSError:
            hit = []
        return int(hit[-1]) - 1 if hit else 0

    def _car_pick_raw(self, car, city, groups):
        """C560: entry `car` (index row + 1) from the groups (cursor on the top group, Driver 1's order)"""
        hit = next(((k, lst.index(car)) for k, (game, cty, lst) in enumerate(groups) if car in lst), None)
        if hit is None:
            raise StepFailed("car pick %s: car %s is in no group (C560 groups %s)" % (city, car, [(g, c, l[:12]) for g, c, l in groups]))
        gk, pos = hit
        n = len(groups)
        g0 = self.word(0x801D2DC0)                         # the groups' cursor (C561 opens on the mission car's group)
        dn = (gk - (g0 if g0 < n else 0)) % n
        for _ in range(dn if dn <= n // 2 else 0):
            self.fe_press("down", gap=0.5)
        for _ in range(0 if dn <= n // 2 else n - dn):
            self.fe_press("up", gap=0.5)
        self.fe_press("cross", gap=1.0)
        time.sleep(0.5)
        if os.environ.get("CHI_C857") == "1":              # C857 (#367): a carousel (one car a page): LEFT / RIGHT only
            n2 = len(groups[gk][2])
            pos = (pos - self._carousel_page()) % n2       # #407: a mission's list opens on the mission's own car (CHI_C561S)
            for _ in range(pos if pos <= n2 // 2 else 0):
                self.fe_press("right", gap=0.6)
            for _ in range(0 if pos <= n2 // 2 else n2 - pos):
                self.fe_press("left", gap=0.6)
            self.fe_press("cross")
            return
        r0 = self.word(0x801D2DC0)                         # C561: the mission's car row may hold the cursor
        pos -= r0 if r0 < 10 else 0
        for _ in range(max(0, pos) // 10):
            self.fe_press("right", gap=0.6)
        for _ in range(max(0, pos) % 10):
            self.fe_press("down", gap=0.5)
        for _ in range(max(0, -pos)):
            self.fe_press("up", gap=0.5)
        self.fe_press("cross")

    def _spawn_pick(self, city):
        """C562 (#189): Free Ride / Survival maps with start points: the screen after the car; row self.spawn (1 = Default Spawn)"""
        if os.environ.get("CHI_C562") != "1" or city not in C562_MAPS or self.word(0x800967F4) not in (0x13, 0x17):
            return
        n = getattr(self, "spawn", int(os.environ.get("RUNNER_SPAWN", "1")))
        time.sleep(1.5)
        for _ in range(max(0, n - 1)):
            self.fe_press("down", gap=0.5)
        self.record("C562 start point", detail="row %d (%s)" % (n, city))
        self.fe_press("cross")

    def _write_pose(self, x, y, z, heading):
        tmp = str(self.pose_file) + ".t"
        open(tmp, "w").write("%d %d %d %d" % (x, y, z, int(round(heading * 4096 / (2 * math.pi))) & 4095))
        for _ in range(50):
            try:
                os.replace(tmp, self.pose_file); break
            except PermissionError:
                time.sleep(0.02)

    def _release_pose(self):
        for _ in range(50):
            try:
                os.remove(self.pose_file); break
            except FileNotFoundError:
                break
            except PermissionError:
                time.sleep(0.02)

    def wait_world(self, *a, **kw):
        """see _wait_world (RUNNER_FAST: the wait itself in turbo)"""
        with self.fast():
            return self._wait_world(*a, **kw)

    def _wait_world(self, timeout=45.0, stable_s=1.5, what="world loaded"):
        """The world around the car is loaded and drawn: no area load running (0x800969E8), the region (0x8009732C)
        unchanged and NO CD sector read for stable_s (the region / texture / model spooling has finished). A plain
        'loading flag = 0' check returns at once after a teleport, before the spool even starts (the old bug: white /
        grey ground, invalid screenshots and FPS). Fails loudly."""
        timeout *= float(os.environ.get("RUNNER_WAIT_X", "1"))   # #91: wall-clock waits x N on a saturated host
        t = time.time(); last = None; since = None
        while time.time() - t < timeout:
            try:
                total = self.d.cmd("cdrom_sector_history", count=1).get("total")
            except Exception:
                total = None
            state = (total, self.word(REGION), self.word(LOADING))
            if state == last and not state[2]:
                since = since or time.time()
                if time.time() - since >= stable_s:
                    self.record("wait", detail="%s (%.1fs, %s sectors read)" % (what, time.time() - t, total))
                    return True
            else:
                since = None
            last = state
            if self.p.poll() is not None:
                raise StepFailed("game exited while waiting for " + what)
            time.sleep(0.25)
        self.record("wait", ok=False, detail="%s: not settled after %ds" % (what, timeout))
        raise StepFailed("world not loaded after %ds (%s)" % (timeout, what))

    def region_areas(self):
        """(region, its area byte or the border list's areas, loaded area). Driver 1 (CheckLoadAreaData 0x80033F9C):
        spool info = *0x80097254 + offsets(*0x800972AC)[region]; byte +8 = the region's area, 0xFF = border region whose
        +9 entries at +2.. (area | side << 6) switch only near the region's edge."""
        reg = self.word(REGION)
        info, offs = self.word(0x80097254), self.word(0x800972AC)
        off = int.from_bytes(self.ram(offs + reg * 2, 2), "little")
        rec = self.ram(info + off, 2 + 64)
        area, n = rec[8], rec[9]
        areas = [area] if area != 0xFF else sorted({b & 0x3F for b in rec[2:2 + n]})
        return reg, areas, self.word(AREA)

    def ensure_region(self, timeout=20.0):
        """#185 C586 (20.11.): Driver 1 (like Driver 2's map.c CheckUnpackNewRegions) only ever unpacks the NEIGHBOURS of the
        current region; the current region itself is unpacked only at a level start (ControlMap: current_region == -1). After
        a teleport into a region whose barrel slot still holds another region (Rio: the start's region 281 in slot 3, posed
        into 279) the current region never loads: the PVS decode sees regions_unpacked[slot] != region and fills zeros ->
        nothing but sky / sea / ground planes is drawn (#183's 'Rio yard not drawn'). Fix (test harness only): if the current
        region is not the one unpacked in its slot, current_region = -1 -> the level-start unpack of exactly that region."""
        across = max(1, self.word(0x80096A24) // max(1, self.word(0x8009733C)))   # cells across / region size
        t = time.time()
        while True:                                   # (the pose's frames may still be on the old region: watch ~1.5 s)
            reg = self.word(REGION)
            slot = ((reg % across) & 1) + 2 * ((reg // across) & 1) if reg < 0x10000 else 0
            unp = self.word(0x800A8024 + 4 * slot)
            if unp != reg or time.time() - t > 1.5:
                break
            time.sleep(0.25)
        if unp == reg:
            return True
        t = time.time()
        while time.time() - t < timeout:
            self.d.cmd("pause")                       # write_ram is one byte per call: ControlMap rewrites current_region every
            try:                                      # frame, so the 4 bytes must land between two frames (else old_region is
                for k, b in enumerate((0xFFFFFFFF).to_bytes(4, "little")):    # garbage, not -1, and nothing is unpacked)
                    self.d.cmd("write_ram", addr="0x%08X" % (REGION + k), val=b)   # current_region = -1
            finally:
                self.d.cmd("continue")
            t1 = time.time()
            while time.time() - t1 < 3.0:             # retried until the unpack shows (a write can still straddle a frame)
                if self.word(0x800A8024 + 4 * slot) == self.word(REGION) == reg:
                    self.record("wait", detail="region %d unpacked into slot %d (held %d; teleport) %.1fs" % (reg, slot, unp, time.time() - t))
                    return self.wait_world(what="world after region %d unpack" % reg)
                time.sleep(0.25)
        self.record("wait", ok=False, detail="region %d still not unpacked in slot %d (holds %d)" % (reg, slot, self.word(0x800A8024 + 4 * slot)))
        return False

    def ensure_area(self, timeout=40.0):
        """After a teleport the loaded area (textures / models) can belong to the old place: Driver 1 switches areas only
        when the car crosses a border region's edge. A plain region: force its load (old_region = -1 = the level-start
        path of CheckLoadAreaData) and wait; a border region whose areas do not include the loaded one: fail."""
        reg, areas, loaded = self.region_areas()
        if loaded in areas:
            return True
        if len(areas) == 1:
            for k, b in enumerate((0xFFFFFFFF).to_bytes(4, "little")):
                self.d.cmd("write_ram", addr="0x%08X" % (0x80097324 + k), val=b)   # old_region = -1
            t = time.time()
            while time.time() - t < timeout:
                if self.word(AREA) == areas[0] and not self.word(LOADING):
                    self.record("wait", detail="area %d loaded for region %d (%.1fs)" % (areas[0], reg, time.time() - t))
                    return self.wait_world(what="world after area load")
                time.sleep(0.25)
        self.record("wait", ok=False, detail="region %d needs area %s, area %d is loaded" % (reg, areas, loaded))
        raise StepFailed("teleport target's area not loaded (region %d needs %s, loaded %d): start at the spot instead"
                         % (reg, areas, loaded))

    def pose(self, x, z, heading, y=None, settle=2.0, ground=True):
        """Teleport the player (plugin test pose, any city; test copies only): hold the car there until the world around it is
        loaded and drawn (wait_world), then release it. ground=True: if the car then drops / rises by more than 200
        (the pose y was not the ground's), it is posed again at the height it landed on and repaired. This is a
        TELEPORT: the menu's start position is not moved. To start a level AT a spot, use the package start
        (dt.prepare(name, d2_start, ...) / CHI_START) instead."""
        # M3 (Polish 27.10., RAM dump): after a long teleport the target region's road / height table slot (barrel) can
        # keep the start region's data (cars standing on 'water', lifts, white ground). A pose more than one region
        # (90000) away goes to a point one region short of the target first, so the target region is loaded the way
        # driving loads it. Not a guarantee (Polish: one region stayed stale even so); spots that matter get a second
        # pose or a drive-in (havana_sea_trace / havana_water_p).
        here = self.pos()
        if abs(x - here[0]) > 90000 or abs(z - here[2]) > 90000:
            sx = x - 90000 if x > here[0] else x + 90000
            # Infrastructure #74 (08.11.): the waypoint can be open sea (Rio): with C253's Driver 1 drowning the HELD car
            # sank there (countdown -> Game Over menu, frame counter stopped, every later pose 'stuck'). The waypoint is
            # now held >= 2500 up (c234_sweep's hop rule: wheels never touch water) and the drowning words are reset.
            self._write_pose(sx, max(here[1] if y is None else y, 2500), z, heading)
            time.sleep(1.0)
            self.wait_world(what="world one region before %d %d" % (x, z))
            self.unsink()
            # (28.10., Polish: a waypoint over water / void drowned the car once released) the car stays held: the
            # pose moves straight on to the target
            if y is None:
                y = here[1]
        y = self.pos()[1] if y is None else y
        self._write_pose(x, y, z, heading)
        time.sleep(1.0)
        self.wait_world(what="world after pose %d %d" % (x, z))
        self.ensure_region()
        self.ensure_area()
        time.sleep(settle)
        self._release_pose()
        if ground:
            time.sleep(1.5)
            y1 = self.pos()[1]
            if abs(y1 - y) > 200:
                self._write_pose(x, y1 - 40, z, heading)
                for k, b in enumerate(struct.pack("<I", 0)):
                    self.d.cmd("write_ram", addr="0x%08X" % (0x8009B220 + k), val=b)   # repair (DAMAGE)
                time.sleep(1.0)
                self.wait_world(what="world after re-pose at ground %d" % y1)
                self._release_pose()
                time.sleep(1.0)
                self.record("pose", detail="re-posed at the ground: y %d -> %d" % (y, y1 - 40))
        self.record("pose", detail="%d %d heading %.0f deg, y %d" % (x, z, math.degrees(heading), self.pos()[1]))

    def unsink(self):
        """Driver 1's drowning (FUN_8003A698): countdown 0x80097004 (25) then timer 0x800970DC (100) -> Game Over; reset
        both (only while they count: a dry car keeps its words)."""
        for a, v in ((0x80097004, 25), (0x800970DC, 100)):
            if self.word(a) != v:
                self.poke32(a, v)

    def drive(self, secs, want=None, on_tick=None):
        """Throttle; with `want` (rad) hold that heading, reverse when stuck. on_tick(s) -> True stops."""
        t = time.time(); last = self.pos(); stuck = rev = 0
        while time.time() - t < secs:
            p = self.pos(); mvx, mvz = p[0] - last[0], p[2] - last[2]; spd = math.hypot(mvx, mvz); last = p
            stuck = stuck + 1 if spd < 30 else 0
            m = 0xFFFF & ~(1 << BTN["cross"])
            if rev:
                m = 0xFFFF & ~(1 << BTN["square"]); rev -= 1
            elif stuck > 8:
                rev = 6; stuck = 0
            elif want is not None and spd > 40:
                err = (math.atan2(mvx, mvz) - want + math.pi) % (2 * math.pi) - math.pi
                if abs(err) > math.radians(8):
                    m &= ~(1 << BTN["left" if err > 0 else "right"])
            self.d.cmd("set_input", buttons="0x%04X" % m)
            if on_tick and on_tick(self):
                break
            time.sleep(0.25)
        self.release()

    # --- capture ---------------------------------------------------------------------------------------------------
    def screenshot(self, name, baseline: str | None = None, tol: float = 12.0, mask=None):
        path = self.dir / ("%s.png" % name)
        self.d.shot(str(path))
        e = self.record("screenshot", detail=str(path))
        if baseline:
            score = image_diff(path, baseline, mask)
            self.check("image:" + name, score <= tol, "mean abs diff %.1f (tol %.1f) vs %s" % (score, tol, baseline))
        return path

    def audio(self, name, secs=5.0, tap=0):
        """The last `secs` of the game's audio (tap 0 = SPU out, 3 = SPU voices) -> WAV + metrics."""
        time.sleep(secs)
        st = self.d.cmd("audio_stats")
        frames = int(st["taps"][0]["frames"]) if tap in (0, 3) else int(st["taps"][min(tap, 2)]["frames"])
        n = int(secs * 44100)
        path = self.dir / ("%s.wav" % name)
        r = self.d.cmd("audio_wav", path=str(path), tap=tap, start=str(max(0, frames - n)), count=str(n))
        m = wav_metrics(path) if path.exists() else {}
        self.record("audio", ok=bool(r.get("ok")) and path.exists(), detail="%s %s" % (path.name, m), metrics=m)
        return path, m


def image_diff(a, b, mask=None) -> float:
    import numpy as np
    from PIL import Image
    x = np.asarray(Image.open(a).convert("RGB"), dtype=np.int16)
    y = np.asarray(Image.open(b).convert("RGB").resize((x.shape[1], x.shape[0])), dtype=np.int16)
    d = np.abs(x - y).mean(axis=2)
    if mask:                                     # [(x0, y0, x1, y1), ...] ignored rectangles
        for x0, y0, x1, y1 in mask:
            d[y0:y1, x0:x1] = 0
    return float(d.mean())


def wav_metrics(path) -> dict:
    """RMS, peak, clicks (sample steps above 4 x the 99.9th percentile step), silent stretches (> 50 ms)."""
    import numpy as np
    with wave.open(str(path)) as w:
        ch, rate, n = w.getnchannels(), w.getframerate(), w.getnframes()
        a = np.frombuffer(w.readframes(n), dtype=np.int16).reshape(-1, ch).astype(np.int32)
    mono = a.mean(axis=1)
    if len(mono) < 2:
        return {"frames": int(len(mono))}
    step = np.abs(np.diff(mono)); p999 = float(np.percentile(step, 99.9)) or 1.0
    clicks = int((step > 4 * p999).sum())
    silent = np.abs(mono) < 8
    runs, cur, longest = 0, 0, 0
    for s in silent[:: max(1, rate // 1000)]:          # 1 ms resolution
        cur = cur + 1 if s else 0
        if cur == 50: runs += 1
        longest = max(longest, cur)
    return {"secs": round(len(mono) / rate, 2), "rms": round(float(np.sqrt((mono ** 2).mean())), 1),
            "peak": int(np.abs(mono).max()), "clicks": clicks, "silences_50ms": runs, "longest_silence_ms": longest}
