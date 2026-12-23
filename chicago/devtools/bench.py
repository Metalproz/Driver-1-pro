"""bench.py - private test bench: a game that stays loaded and jumps straight to the thing under test (workers only, never shipped).

  bench.py open [--build DIR] [--probe NAME] [--port N] [--day LEV --night LEV] [--idle MIN] [K=V ...]   start (takes a game slot)
  bench.py go NAME [opts] | go CITY [X Z [HEADING_DEG [Y]]] [opts] | go DUMPFOLDER [opts]     be there
       opts: night wx=N car=N spawn=N cops damage=N cheats=inv,feather,... fresh (rebuild the state) keep-heading
  bench.py names                         every NAME `go` knows
  bench.py save NAME | load NAME         your own state of this build + settings (go NAME finds it as well)
  bench.py poke ADDR=VAL ... | read ADDR[:WORDS] ... | car [N] | where
  bench.py run FRAMES [ROUTE]            pad ROUTE, exact to the vblank: "60:cross 30:cross+left 90:-" (repeats until FRAMES vblanks)
  bench.py shot [NAME]                   picture of what the game shows
  bench.py set K=V ...                   other start-up switches: restarts the game and returns to the last state
  bench.py ab K=V [...] [--at NAME] [--frames N] [--route R] [--shots 60,300] [--fresh]   same state, same input: off / on
  bench.py test NAME [K=V ...]           a runner test on this copy (RUNNER_FAST=2, cached states)
  bench.py status | log [REGEX] | close

Results: devtest/bench/out/. HOWTO: devtools/BENCH.md. Every session closes by itself after --idle minutes (default 3; 1 while
others wait for a slot). States: devtest/_cache/states, one set per exe + package + settings + switches; others are refused.
"""
from __future__ import annotations

import glob, io, json, math, os, re, shlex, shutil, socket, struct, subprocess, sys, threading, time, traceback
from pathlib import Path

MY = Path(__file__).resolve().parent
sys.path.insert(0, str(MY))
import dt  # noqa: E402
ROOT = dt.TEST / "bench"
OUT = ROOT / "out"
SLOT = dt.TEST / "_strategy" / "slot.py"
NOWIN = getattr(subprocess, "CREATE_NO_WINDOW", 0)
FC, FELONY, DAMAGE = 0x800970D8, 0x80097708, 0x8009B220
D1C = ("miami", "frisco", "la", "ny", "newtown", "interview", "desert")
D2C = ("chicago", "havana", "vegas", "rio")
ARENAS = ["chicago-north", "chicago-cabrini", "havana-plaza", "havana-old", "rio-centro", "rio-flamengo",
          "vegas-downtown", "vegas-lakes", "vegas-ghost", "vegas-north", "rio-mountain", "rio-circuit"]
MISSIONS = [1, 2, 3, 5, 7, 9, 10, 13, 16, 20, 26, 30, 35, 40]
CHEAT = {"inv": (0x8009681C, 1), "imm": (0x80096820, 1), "minis": (0x8009D8E0, 1), "stilts": (0x8009D8E4, 1), "lowg": (0x8009D8E8, 1),
         "infm": (0x800933C4, 0x20), "feather": (0x800933C4, 0x100), "nm": (0x800933C8, 1), "spd2": (0x800933CC, 1),
         "nocl": (0x800937D8, 1), "tank": (0x80093990, 1), "onehit": (0x80093990, 2), "chaos": (0x800933CC, 0x10),
         "dense": (0x800933CC, 0x20), "giant": (0x800933CC, 0x40), "buses": (0x800933CC, 0x80), "ghost": (0x800933CC, 0x100),
         "hjump": (0x800933CC, 0x200), "mirror": (0x8009D8F0, 1), "wide": (0x800933CC, 0x1000), "gta": (0x800933CC, 0x2000)}
ROUTE = "120:cross 40:cross+left 90:cross 50:cross+right 60:cross 30:square 70:cross+right 100:cross 40:cross+left 30:-"


def names():
    """NAME -> one line"""
    n = {"title": "main menu", "citylist": "Take a Ride city list"}
    for c in D1C[:4] + D2C:
        n[c] = "standing on the road, day"
        n[c + "-night"] = "the same at night"
        n["chase-" + c] = "cops behind the player (felony, 6 s of driving)"
        n["foot-" + c] = "Tanner on foot beside his car"
        n["cars-" + c] = "car select"
        n["map-" + c] = "start-point map card"
    for c in D1C[4:]:
        n[c] = "standing, day"
    for a in ARENAS:
        n["arena-" + a] = "Driver 2 MP arena"
    n["water-chicago"], n["water-havana"], n["water-rio"], n["water-miami"] = "lake shore", "Malecon sea wall", "Copacabana beach road", "Causeway"
    for m in MISSIONS:
        n["m%d" % m] = "Undercover (Driver 2) mission %d, first frames" % m
    for m in (5, 7, 9):
        n["m%d-last" % m] = "mission %d just before its last step" % m
    n["d1undercover"] = "Driver 1 Undercover, new game"
    return n


# --- server --------------------------------------------------------------------------------------------------------------
class Fail(Exception):
    pass


class _Stop(Exception):
    """a menu walk reached the page the state wants"""


class Bench:
    def __init__(self, a):
        self.a, self.env0, self.s, self.last, self.base_key = a, dict(a["env"]), None, None, None
        self.base = None                                 # the one start this game process has made (see go)
        self.origins = None                              # how to make that start again
        self.mods = {}
        self.phase = {}                                  # state -> guest vblank its pad routes start at
        self.origin = {}                                 # state name -> file key of the last `go` (used across `set` / `ab`)

    # -- game ---------------------------------------------------------------------------------------------------------
    def start(self, extra=None):
        import runner.session as S
        self.S = S
        env = dict(self.env0, **(extra or {}))
        for k in [k for k in os.environ if k.upper().startswith("CHI_")]:
            del os.environ[k]
        os.environ.update(env)
        os.environ.update(RUNNER_FAST="2", RUNNER_STATES="1", RUNNER_SELECT_MISSION="1")
        self.run_env, self.base, self.made = env, None, set()      # made: states saved by this very process
        t = time.time()
        s = S.Session("bench", day=self.a["day"], night=self.a["night"], copy=self.a["copy"], port=self.a["port"], build=self.a["build"],
                      env={}, out=str(OUT / ("session_%d" % self.a["port"])), fast=2)
        s.__enter__()
        self.s = s
        self.where = None
        s.F.CLOCK.turbo(False)
        print("game up in %.1f s (state key %s)" % (time.time() - t, s.state_key))

    def stop(self):
        if self.s:
            self.freeze(False)
            try: self.s.stop()
            except Exception as e: print("stop: %s" % e)
            self.s = None

    def freeze(self, on):
        """an idle session uses no CPU: the whole game process is suspended between commands"""
        if not self.s or self.s.p.poll() is not None or on == getattr(self, "_frozen", False):
            return
        import ctypes
        h = int(self.s.p._handle)
        f = ctypes.windll.ntdll.NtSuspendProcess if on else ctypes.windll.ntdll.NtResumeProcess
        f.argtypes = [ctypes.c_void_p]; f(h)
        self._frozen = on

    # -- states -------------------------------------------------------------------------------------------------------
    def key(self, name):
        return self.s.state_key + "_b4_" + re.sub(r"[^\w.-]", "-", name)

    def boot_menu(self):
        """at the main menu of a game that has not been in a level yet"""
        s = self.s
        s.F.CLOCK.sleep(0.5)

    def lists(self, *rows):
        """main menu -> Take a Ride's list -> one page row after another"""
        s = self.s
        s.main_to(5); s.fe_press("cross"); self.settle(1.5); s.wait_city_list()
        for row in rows:
            s.cursor_to(row, "page"); t = s.word(self.S.PAGE_TITLE); s.fe_press("cross", gap=1.0)
            s.wait_for(lambda: s.word(self.S.PAGE_TITLE) != t, 12, "page turned")

    def settle(self, sec=1.5):
        self.s.F.CLOCK.sleep(sec)

    def build(self, name, o):
        """make the state NAME from the main menu; the game is in it afterwards"""
        s, w = self.s, name.split("-")
        if w[0] not in ("chase", "foot", "water"): self.boot_menu()
        if name == "title":
            return
        if name == "citylist":
            def halt(*a, **k): raise _Stop
            return self.walk("take_a_ride/miami", cursor_to=halt)
        if w[0] in ("cars", "map") and w[1] in D1C + D2C:
            def halt(*a, **k): raise _Stop
            self.walk("take_a_ride/" + w[1], **{"_car_pick" if w[0] == "cars" else "_spawn_pick": halt})
            return self.settle(2.0)
        if w[0] == "arena":
            return self.arena(ARENAS.index("-".join(w[1:])), o)
        if re.fullmatch(r"m\d+", w[0]):
            return self.mission(int(w[0][1:]), "last" in w)
        if name == "d1undercover":
            s.menu("undercover/new_game"); return s.wait_world(what=name)
        if w[0] in ("chase", "foot", "water"):
            if name == "water-chicago":
                x, z = __import__("worldscale").to_d1(*dt.spots()["lakeview"]["d2"]); s.pose(int(x), int(z), 0.0)
            if w[0] == "chase":
                s.poke32(FELONY, 0x1000); s.drive(6)
            if w[0] == "foot":
                m = self.testmod("c204_getin"); self.settle(2.5); m.get_out(s, name)
                if not m.foot(s): raise Fail("Tanner did not get out")
            return
        raise Fail("unknown name %s (bench.py names)" % name)

    def walk(self, path, **hooks):
        """Session's own menu walk, stopped where one of its steps is called"""
        s = self.s
        for k, f in hooks.items(): setattr(s, k, f)
        try: s._menu(path)
        except _Stop: pass
        finally:
            for k in hooks: s.__dict__.pop(k, None)
        self.settle(1.0)

    def testmod(self, name, **env):
        if name in self.mods and not env: return self.mods[name]
        os.environ.update(env)
        from runner import fast
        import importlib.util
        fast.install([dt.APP / "driver_personal", dt.APP / "devtest"])
        p = dt.HERE / "runner" / "tests" / (name + ".py")
        sp = importlib.util.spec_from_file_location("bench_" + name, p); m = importlib.util.module_from_spec(sp)
        sp.loader.exec_module(m)
        fast.convert_helpers()
        self.mods[name] = m; return m

    def arena(self, i, o):
        s = self.s
        s.press("triangle"); self.settle(2); self.lists(*((7, 4, 6) if i >= 6 else (7, 4)))
        s.cursor_to(i % 6, ARENAS[i]); self.settle(1.5); s.fe_press("cross"); self.settle(3)
        if o.get("night"): s.fe_press("down")
        s.fe_press("cross")
        s._car_pick(int(o.get("car", 0)), ARENAS[i].split("-")[0])
        s.wait_for(s.in_level, 150, "in level"); s.wait_world(what=ARENAS[i])

    def mission(self, n, last):
        s = self.s
        m = self.testmod("u2_mission", MISSION=str(n), MODE="logic")
        if not last:
            m.start(s); return
        steps = m.LOGIC[n]

        class Until(list):
            def __iter__(self_):
                for k, x in enumerate(steps):
                    if k == len(steps) - 1: raise _Stop
                    yield x
        m.LOGIC[n] = Until(steps); m.start(s)
        try: m.logic_generic(s)
        except _Stop: return
        raise Fail("mission %d ended before its last step" % n)

    def go(self, what, o=None):
        s, o = self.s, dict(o or {})
        w = shlex.split(what, posix=False) if isinstance(what, str) else list(what)
        name, pos = w[0], []
        for x in w[1:]:
            if re.fullmatch(r"-?\d+(\.\d+)?", x): pos.append(float(x))
            elif "=" in x: k, v = x.split("=", 1); o[k] = v
            else: o[x] = 1
        dump = Path(name)
        if (dump / "ram.bin").exists():
            name, pos, d = self.from_dump(dump); o = dict(d, **o)
        if name.endswith("-night") and name[:-6] in D1C + D2C: name, o["night"] = name[:-6], 1
        t = time.time(); known = names(); w = name.split("-")
        with s.fast():
            # A game process makes ONE start (menu walk -> level) and the states that begin there; another start = another
            # process (~20 s). The plugins keep level tables, mission and on-foot data outside the state, so states of two
            # starts in one process mix them up (car at the old place, the traffic AI looping for ever).
            if w[0] in ("chase", "water") and len(w) == 2:
                spawn = {"havana": 3, "rio": 3, "miami": 5}.get(w[1], 1) if w[0] == "water" else 1
                root, ro = w[1], dict(o, spawn=spawn) if spawn > 1 else o
            elif w[0] == "foot": root, ro = w[1], dict(o, foot=1)
            else: root, ro = name, o
            if root in D1C + D2C:
                path = "take_a_ride/" + root + ("/night" if ro.get("night") else "") + "".join("/%s=%s" % (k, ro[k]) for k in ("wx", "car", "spawn") if ro.get(k))
                base = path[12:].replace("/", "-").replace("=", "") + ("-foot" if ro.get("foot") else "")
                def start(): self.boot_menu(); s.menu(path); s.wait_world(what=root)
            else:
                base = root + "".join("-%s%s" % (k, o[k]) for k in ("night", "car") if o.get(k)); start = (lambda: self.build(root, o))
            saved = self.origin.get(name) or self.key(name)
            if name not in known and not s.states.path(saved).exists():
                raise Fail("unknown name %s (bench.py names; saved ones belong to one build + settings)" % name)
            if name not in known: base = s.states.meta(saved).get("base", base); st = name
            else: st = base if root == name else name + base[len(root):]
            how = "state"
            if self.base != base:
                if name not in known: self.go(*s.states.meta(saved)["from"]); s = self.s
                else:
                    if self.base: self.stop(); self.start(self.run_env); s = self.s; s.F.CLOCK.turbo(True)
                    self.base = "?"                          # (a start that fails: the next go restarts the game)
                    start(); self.base, self.origins = base, [name if ro.get("foot") else root, {k: ro[k] for k in ("night", "wx", "car", "spawn") if ro.get(k)}]; self.save(self.key(base), base); how = "started"
            if st != base or how == "state":
                key = self.key(st); have = s.states.path(key).exists() and not o.get("fresh")
                if have: self.load(key); how += ", state"
                elif st != base:
                    self.load(self.key(base)); self.build(name, o); how += ", made" if self.save(key, st) else ", made, NOT saved"
            self.last = st; self.origin[st] = self.key(st)
            if pos:
                x, z = int(pos[0]), int(pos[1]); h = math.radians(pos[2]) if len(pos) > 2 else 0.0
                s.pose(x, z, h, y=int(pos[3]) if len(pos) > 3 else None)
                self.origin["_spot"] = self.key("_spot"); self.save(self.origin["_spot"]); self.last = "_spot"
            extra = 0
            for c in filter(None, str(o.get("cheats", "")).split(",")):
                a, v = CHEAT[c]; s.poke32(a, s.word(a) | v); extra = 1
            if o.get("damage"): s.poke32(DAMAGE, int(o["damage"])); extra = 1
            if o.get("cops"): s.poke32(FELONY, 0x1000); extra = 1
            if extra:
                self.settle(0.1); self.origin["_spot"] = self.key("_spot"); self.save(self.origin["_spot"]); self.last = "_spot"
        print("%s: %s in %.1f s | %s" % (st, how, time.time() - t, self.pos()))

    def pos(self):
        s = self.s; x, y, z, h, dmg = s.car(0); c, v = s.level_city()
        return "city %d variant %d pos %d %d %d heading %.0f damage %d felony %d frame %d" % (c, v, x, y, z, math.degrees(h) % 360, dmg, s.word(FELONY), s.word(FC))

    @staticmethod
    def from_dump(d):
        ram = (d / "ram.bin").read_bytes(); W = lambda a: struct.unpack_from("<i", ram, a & 0x1FFFFF)[0]
        v = struct.unpack_from("<I", ram, 0x80093620 & 0x1FFFFF)[0]; city = W(0x80096834); name = None
        if v >> 24 == 0x56:
            var = v & 15
            name = next((n for n, t in {"chicago": (1, 2), "havana": (3, 4), "vegas": (6, 7), "rio": (8, 9)}.items() if var in t), None)
            if var == 10: raise Fail("the snapshot is on an MP arena: use go arena-NAME X Z HEADING")
        name = name or {0: "miami", 1: "frisco", 2: "interview", 3: "la", 5: "ny", 6: "desert", 7: "newtown"}.get(city)
        car = 0x8009B0A4 & 0x1FFFFF
        x, y, z = struct.unpack_from("<3i", ram, car + 0x18); fx = struct.unpack_from("<h", ram, car + 8)[0]; fz = struct.unpack_from("<h", ram, car + 20)[0]
        o = {}
        if W(0x80096850) & 0xFF: o["night"] = 1
        dmg = struct.unpack_from("<H", ram, car + 0x17C)[0]
        if dmg: o["damage"] = dmg
        for c, (a, bit) in CHEAT.items():
            if W(a) & bit: o["cheats"] = ",".join(filter(None, [o.get("cheats", ""), c]))
        if W(FELONY) > 300: o["cops"] = 1
        print("snapshot: %s %d %d %d %s" % (name, x, y, z, o))
        return name, [x, z, math.degrees(math.atan2(fx, fz)), y], o

    # -- exact input ----------------------------------------------------------------------------------------------------
    def back(self, name=None):
        """load the last `go` state again (also after `set`: the state is the one made with the first settings)"""
        key = self.origin[name or self.last]
        self.enter(key); return key

    def enter(self, key):
        """load a state; a fresh game first makes the start the state comes from"""
        m = self.s.states.meta(key)
        if m.get("base") != self.base:
            last, keep = self.last, dict(self.origin)
            for k in range(2):
                self.go(*m["from"])
                try: self.load(key); break
                except Fail:                             # C466: this process made its memory blocks in another order: a new one
                    if k == 1 or "order" not in " ".join(self.log("reject")[-1:]): raise
                    self.base = "?"
            self.last, self.origin = last, keep; return
        self.load(key)

    def save(self, key, label=""):
        ok = self.s.states.save(key, label, **{"base": self.base, "from": self.origins})
        self.made.add(key)
        if not ok: print("state %s NOT saved: %s" % (label, self.log("reject|FAILED")[-1:]))
        return ok

    def load(self, key):
        s = self.s
        for k in range(6):
            if s.states.load(key): return
            # C466: a state saved after some play is refused until this process has made as many memory blocks: play a little
            if "not set up" not in " ".join(self.log("reject")[-1:]) or not s.in_level(): break
            with s.fast():
                s.poke32(FELONY, 0x1000); s.drive(5)
        raise Fail("state %s refused: %s" % (key, self.log("reject")[-1:]))

    def route(self, text, n):
        segs, k = [], 0
        for x in text.split():
            f, b = x.split(":"); m = 0xFFFF
            for q in b.split("+"):
                if q != "-": m &= ~(1 << dt.BTN[q])
            segs.append((int(f), m))
        out = []
        while k < n:
            for f, m in segs:
                f = min(f, n - k)
                if f <= 0: break
                out.append((f, m)); k += f
        raw = self.s.d.raw; raw("input_route_clear")
        for f, m in out: raw("input_route_append", frames=f, buttons=m)

    def lines(self):
        lg = sorted(glob.glob(str(self.s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
        src = lg[-1] if lg else str(self.s.copy_dir / "run.log")
        return open(src, errors="replace").read().splitlines()

    def log(self, rx):
        r = re.compile(rx, re.I); return [l[:220] for l in self.lines() if r.search(l)]

    def play(self, key, n, route, shots, tag, trace=0, shift=0):
        """state + pad route from the same vblank on -> ({game frame: car-state line}, {vblank: picture})"""
        s = self.s; raw = s.d.raw; pics = {}
        s.F.CLOCK.turbo(False)
        for k in range(20):                              # the route has to start a fixed 2 vblanks after the load request
            if not k: self.enter(key); continue
            self.route(route, n); n0 = len(self.lines())
            f, _, r = s.F.together(s.d, ("frame", {}), ("savestate", {"op": "load", "slot": s.states.slot}), ("input_route_start", {}))
            F_, V_ = ("frame", {}), ("read_ram", {"addr": "0x%08X" % s.F.VBL, "len": 4}); ds = []      # guest vblank count - host frame
            for _ in range(12):
                x = s.F.together(s.d, F_, *([V_, F_] * 6))
                for a, v, b_ in zip(x[::2], x[1::2], x[2::2]):   # the game answers once or twice a vblank: use only sure frames
                    f0 = a["frame"] if a["frame"] == b_["frame"] else a["frame"] + 1 if b_["frame"] - a["frame"] == 2 else None
                    if f0 is not None: ds.append(int.from_bytes(bytes.fromhex(v["hex"]), "little") - f0)
                if len(ds) >= 4: break
            if not ds: continue
            at = min(ds) + r["start_frame"]
            want = self.phase.setdefault(key, at) + shift
            if at == want or k > 12 and abs(at - want) == 1: break
        else: raise Fail("input start not exact (host too busy): try again")
        f1 = r["start_frame"]; turbo = False; self.tr = {}
        if trace:                                        # guest vblank -> game frame counter, for the first 400 vblanks
            G = ("read_ram", {"addr": "0x%08X" % FC, "len": 4})
            while raw("frame")["frame"] < f1 + 400:
                x = s.F.together(s.d, V_, *([G, V_] * 7)); w = lambda q: int.from_bytes(bytes.fromhex(q["hex"]), "little")
                for a, g, b_ in zip(x[::2], x[1::2], x[2::2]):
                    if w(a) == w(b_): self.tr[w(a)] = w(g)
        for at in sorted(shots) + [None]:
            end = f1 + (at - 3 if at is not None else n + 4)
            while True:
                f = raw("frame")["frame"]; far = end - f > 24
                if far != turbo: raw("turbo", enabled=int(far)); turbo = far
                if f >= end - 1: break
                time.sleep(0.002 if not far else 0.01)
            if at is not None:
                tmp = [OUT / ("%s_%d_t%d.png" % (tag, at, j)) for j in range(8)]      # a burst: the best matching pair is compared
                r = s.F.together(s.d, *[c for q in tmp for c in (("frame", {}), ("screenshot", {"path": str(q)}))], ("frame", {}))
                fr = [x["frame"] - f1 for x in r[::2]]
                pics[at] = [(q, fr[j]) for j, q in enumerate(tmp)]
        raw("turbo", enabled=0); time.sleep(0.3)
        L = [l.split("C190F ", 1)[1].split() for l in self.lines()[n0:] if "C190F " in l]
        return {int(l[0][1:]): l for l in L if l and l[0][1:].isdigit()}, pics

    # -- commands -------------------------------------------------------------------------------------------------------
    def do(self, argv):
        c, a = argv[0], argv[1:]; s = self.s
        if c == "go": self.go(a)
        elif c == "save": self.origin[a[0]] = self.key(a[0]); print("saved" if self.save(self.key(a[0]), a[0]) else "NOT saved"); self.last = a[0]
        elif c == "load": self.last = a[0] if a else self.last; self.origin.setdefault(self.last, self.key(self.last)); self.back(); print(self.pos())
        elif c == "where": print(self.pos())
        elif c == "poke":
            for x in a: k, v = x.split("="); s.poke32(int(k, 0), int(v, 0)); print("%s = %08x" % (k, s.word(int(k, 0))))
        elif c == "read":
            for x in a:
                k, _, n = x.partition(":"); b = s.ram(int(k, 0), 4 * int(n or 1)); print(k, " ".join("%08x" % w for w in struct.unpack("<%dI" % (len(b) // 4), b)))
        elif c == "car": print(s.car(int(a[0]) if a else 0))
        elif c == "run":
            n = int(a[0]); self.route(" ".join(a[1:]) or "9999:-", n); raw = s.d.raw; f0 = raw("input_route_start")["start_frame"]
            if n > 60: raw("turbo", enabled=1)
            while raw("frame")["frame"] < f0 + n: time.sleep(0.002)
            raw("turbo", enabled=0); print(self.pos())
        elif c == "shot":
            p = OUT / ((a[0] if a else "shot") + ".png"); s.d.raw("screenshot", path=str(p)); print(p)
        elif c == "log": print("\n".join(self.log(a[0] if a else ".")[-40:]))
        elif c == "set": self.set(dict(x.split("=", 1) for x in a)); print(self.pos() if self.last else "at the main menu")
        elif c == "ab": self.ab(a)
        elif c == "test": self.test(a)
        elif c == "repeat":                              # repeat K [FRAMES]: is the play from the last state the same every time?
            key, n = self.origin[self.last], int((a + [0, 600])[1]) or 600; self.first = getattr(self, "first", {})
            for k in range(int(a[0])):
                L, _ = self.play(key, n, ROUTE, [], "rep", trace=1); f0 = self.first.setdefault(self.last, (L, self.tr)); A, T = f0
                c_ = sorted(set(A) & set(L)); bad = [f for f in c_ if A[f][1:] != L[f][1:]]
                tb = [v for v in sorted(set(T) & set(self.tr)) if T[v] != self.tr[v]]
                print("play %d: start vblank %d, %d frames, %d differ from the first play, first %s; game frame at vblank: first other at %s %s %s" % (
                    k, self.phase[key], len(c_), len(bad), bad[:1], tb[:1], [(v - self.phase[key], T[v], self.tr[v]) for v in tb[:4]], [(f, A[f][2:6], L[f][2:6]) for f in bad[:3]]))
        elif c == "status": print("%s port %d build %s last %s | %s" % (self.a["copy"], self.a["port"], self.a["build"], self.last, self.pos()))
        else: raise Fail("unknown command " + c)

    def set(self, kv, load=True):
        self.stop(); self.start(kv)
        if load and self.last: self.back()

    def ab(self, a):
        kv, o, i = {}, {"frames": "900", "route": ROUTE, "shots": "", "at": None}, 0
        while i < len(a):
            if a[i] == "--fresh": o["fresh"] = 1; i += 1
            elif a[i].startswith("--"): o[a[i][2:]] = a[i + 1]; i += 2
            else: k, v = a[i].split("=", 1); kv[k] = v; i += 1
        n = int(o["frames"]); shots = [int(x) for x in o["shots"].split(",") if x]
        off = {k: self.env0.get(k, "1" if v == "0" else "0") for k, v in kv.items()}      # what the session was opened with
        off = {k: v if v != kv[k] else "1" if v == "0" else "0" for k, v in off.items()}
        t = time.time(); res = {}
        for tag, e in (("off", off), ("on", kv)):
            if any(self.run_env.get(k) != v for k, v in e.items()): self.set(e, load=False)
            if o["at"] and (tag == "off" or o.get("fresh")): self.go(o["at"].split())
            if not self.last: raise Fail("no state yet: go somewhere first or --at NAME")
            if o.get("fresh") and not o["at"]: raise Fail("--fresh needs --at NAME")
            last = self.last
            if self.origin[last] in self.made and not o.get("fresh"):
                # the process that made a state keeps plugin data that belongs to it and plays it a little differently (a kerb at
                # frame 279) from every later process; those agree with each other: so both sides run in a later process
                keep = dict(self.origin); self.set(e, load=False); self.origin, self.last = keep, last
            try: res[tag] = self.play(self.origin[last], n, o["route"], shots, "ab_" + tag)
            except Fail as e:
                if tag == "off" or "refused" not in str(e) or not o["at"]: raise
                print("NOT THE SAME STATE: the switch changes the plugins' memory, so the 'on' side cannot load the 'off' state (C466). It made\n"
                      "its own start: compare pictures and behaviour, not the per-frame car state.")
                res["note"] = "refused"; self.go(o["at"].split(), {"fresh": 1}); res[tag] = self.play(self.origin[self.last], n, o["route"], shots, "ab_" + tag)
        def differ(X, Y): return [f for f in sorted(set(X) & set(Y)) if X[f][1:] != Y[f][1:]]
        d0 = differ(res["off"][0], res["on"][0]); shift = 0
        for sh in (1, -1) if d0 else ():                 # the pad can land one vblank beside the other side's: play those as well,
            r = self.play(self.origin[self.last], n, o["route"], shots, "ab_on%+d" % sh, shift=sh); d = differ(res["off"][0], r[0])      # the closest counts
            if not d or d[0] > d0[0]: res["on"], d0, shift = r, d, sh
            if not d: break
        (A, pa), (B, pb) = res["off"], res["on"]
        c = sorted(set(A) & set(B)); bad = [f for f in c if A[f][1:] != B[f][1:]]
        print("A/B %s vs %s at %s, %d vblanks, %.1f s" % (off, kv, self.last, n, time.time() - t))
        print("car state: %d common frames, %s" % (len(c), "all equal" if not bad else "%d differ, first at frame %d: off %s on %s, cars %s" % (
            len(bad), bad[0], A[bad[0]][2:6], B[bad[0]][2:6], [i for i in range(20) if A[bad[0]][7 + i:8 + i] != B[bad[0]][7 + i:8 + i]])))
        if not c: print("  (no per-frame lines: CHI_C190_FLOG is off or this state is not in a level)")
        if bad and "refused" not in str(res.get("note", "")):     # how far do two runs of the SAME side agree across two processes?
            keep, last = dict(self.origin), self.last; self.set(off, load=False); self.origin, self.last = keep, last
            try: d = differ(A, self.play(self.origin[last], n, o["route"], [], "ab_ctl")[0])
            except Fail as x: d = None; print("control run failed (%s): the car-state difference is NOT proven to come from the switch" % x)
            if d is not None: print("control (off against off in another process): %s" % ("all equal: the difference above is the switch" if not d else "differs from frame %d on as well: %s" % (
                d[0], "the switch acts earlier, so it is real" if bad[0] < d[0] else "NO proof that the switch does anything to the cars")))
        for at in shots:
            v, p, q, ga, gb = min((self.S.image_diff(x, y), x, y, fx, fy) for x, fx in pa[at] for y, fy in pb[at] if abs(fx - fy) <= 3 or len(pa[at]) == 1)
            print("picture %d: mean difference %.2f (vblank %d / %d)  %s" % (at, v, ga, gb, self.pair(p, q, at)))
        for q in OUT.glob("ab_o*_t?.png"): q.unlink()

    def pair(self, p, q, at):
        from PIL import Image, ImageChops
        x, y = Image.open(p).convert("RGB"), Image.open(q).convert("RGB").resize(Image.open(p).size)
        d = ImageChops.difference(x, y).point(lambda v: min(255, v * 4)); w, h = x.size
        m = Image.new("RGB", (w * 3 + 8, h)); m.paste(x, (0, 0)); m.paste(y, (w + 4, 0)); m.paste(d, (2 * w + 8, 0))
        f = OUT / ("ab_%d.png" % at); m.save(f); return f

    def test(self, a):
        """one runner test in its own process on this copy: the game is closed for it and comes back afterwards"""
        name, kv = a[0], dict(x.split("=", 1) for x in a[1:]); self.stop()
        r = subprocess.run([sys.executable, "-m", "runner", "run", name, "--port", str(self.a["port"]), "--copy", self.a["copy"], "--build", self.a["build"],
                            "--day", self.a["day"], "--night", self.a["night"]], cwd=MY, env=dict(os.environ, **self.env0, RUNNER_FAST="2", RUNNER_STATES="1", **kv),
                           stdin=subprocess.DEVNULL, capture_output=True, text=True, creationflags=NOWIN, timeout=1500)
        print("\n".join((r.stdout + r.stderr).splitlines()[-25:])); self.start(); self.last and self.back()


def waiting():
    q = SLOT.parent / "slots" / "queue"
    return any(f.name.startswith("game_") for f in q.glob("game_*")) if q.exists() else False


def serve(cfg):
    a = json.loads(Path(cfg).read_text()); info = ROOT / ("session_%d.json" % a["port"])
    b = Bench(a); lk = socket.socket(); lk.bind(("127.0.0.1", 0)); lk.listen(4); lk.settimeout(2.0)
    try:
        b.start(); b.freeze(True)
        info.write_text(json.dumps({"ctl": lk.getsockname()[1], "pid": os.getpid(), "game": b.s.p.pid, "build": a["build"], "port": a["port"]}))
        idle = time.time()
        while time.time() - idle < 60 * (min(2.0, a["idle"]) if waiting() else a["idle"]):
            if b.s and b.s.p.poll() is not None: print("the game is gone (code %s)" % b.s.p.returncode); break
            try: c, _ = lk.accept()
            except socket.timeout: continue
            with c:
                c.settimeout(None); line = c.makefile("r", encoding="utf-8").readline()
                if not line.strip(): continue                # sessions() only asks whether this port answers
                req = json.loads(line); buf = io.StringIO(); rc = 0; old = sys.stdout; sys.stdout = buf
                try:
                    b.freeze(False)
                    if req["argv"][0] == "close": idle = 0
                    else: b.do(req["argv"])
                except Exception as e:
                    rc = 1; print("%s: %s" % (type(e).__name__, e))
                    if not isinstance(e, (Fail, b.S.StepFailed)): traceback.print_exc(file=buf)
                finally:
                    sys.stdout = old
                    try: b.freeze(True)
                    except Exception: pass
                out = [l for l in buf.getvalue().splitlines() if not re.match(r"\s+[\d.]+s ok ", l)]
                try: c.sendall(json.dumps({"rc": rc, "out": "\n".join(out)}).encode() + b"\n")
                except OSError: pass
            if idle: idle = time.time()
    finally:
        info.unlink(missing_ok=True); b.stop()


# --- client --------------------------------------------------------------------------------------------------------------
def sessions():
    out = []
    for f in ROOT.glob("session_*.json"):
        i = json.loads(f.read_text())
        try: socket.create_connection(("127.0.0.1", i["ctl"]), timeout=1).close(); out.append(i)
        except OSError: f.unlink(missing_ok=True)
    return out


def ask(i, argv):
    with socket.create_connection(("127.0.0.1", i["ctl"]), timeout=1500) as c:
        c.sendall((json.dumps({"argv": argv}) + "\n").encode()); r = json.loads(c.makefile("r", encoding="utf-8").readline())
    print(r["out"]); return r["rc"]


def open_(argv):
    o = {"build": "devtest/infra373/build_p81", "probe": "", "port": "4500", "idle": "3", "day": "", "night": "", "wait": "3600"}; kv, i = {}, 0
    while i < len(argv):
        if argv[i].startswith("--"): o[argv[i][2:]] = argv[i + 1]; i += 2
        else: k, v = argv[i].split("=", 1); kv[k] = v; i += 1
    pr = json.load(open(dt.HERE.parents[1] / "probes.json", encoding="utf-8")); p = pr[o["probe"]] if o["probe"] else [v for v in pr.values() if isinstance(v, dict) and v.get("env")][-1]
    env = dict(p["env"], **(p.get("run_env") or {})); env["CHI_C190_FLOG"] = "1"; env.update(kv)
    port = int(o["port"]); ROOT.mkdir(exist_ok=True); OUT.mkdir(exist_ok=True)
    if any(s["port"] == port for s in sessions()): print("already open on port %d" % port); return 1
    cfg = ROOT / ("cfg_%d.json" % port); lev = lambda x: str(dt.CHI / x) if x.startswith("work/") else x
    cfg.write_text(json.dumps({"env": env, "build": o["build"], "port": port, "copy": "bench/run%d" % port, "idle": float(o["idle"]), "day": o["day"] or lev(p["lev"]), "night": o["night"] or lev(p["night"])}))
    e = dict(os.environ, DT_HIDDENVK="1", DT_RENDERER=os.environ.get("DT_RENDERER", "vulkan"), SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
             SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="0", SDL_GAMECONTROLLER_IGNORE_DEVICES="0x054C/0x0CE6", SDL_GAMEPAD_IGNORE_DEVICES="0x054C/0x0CE6",
             PSX_STARVATION_TIMEOUT_US="3600000000", PYTHONUNBUFFERED="1")
    e.setdefault("RUNNER_SETTINGS", 'renderer="%s";rewind=false;supersampling=1' % e["DT_RENDERER"])
    log = open(ROOT / ("serve_%d.log" % port), "w")
    slot = [] if os.environ.get("BENCH_NOSLOT") == "1" else [sys.executable, str(SLOT), "run", "game", "--"]     # 1: the caller holds a slot already
    q = subprocess.Popen(slot + [sys.executable, str(MY / "bench.py"), "serve", str(cfg)], stdout=log, stderr=subprocess.STDOUT,
                         stdin=subprocess.DEVNULL, creationflags=NOWIN | 0x00000200, env=e, cwd=str(MY))
    t = time.time()
    while time.time() - t < float(o["wait"]):
        if (ROOT / ("session_%d.json" % port)).exists(): print("open on port %d after %.0f s (slot wait included)" % (port, time.time() - t)); return 0
        if q.poll() is not None: print("did not start:\n" + "\n".join((ROOT / ("serve_%d.log" % port)).read_text(errors="replace").splitlines()[-15:])); return 1
        time.sleep(0.5)
    print("still waiting for a slot"); return 2


def main(argv):
    if not argv or argv[0] in ("-h", "--help", "help"): print(__doc__); return 0
    if argv[0] == "serve": serve(argv[1]); return 0
    if argv[0] == "names":
        for k, v in names().items(): print("%-26s %s" % (k, v))
        return 0
    if argv[0] == "open": return open_(argv[1:])
    if argv[0].startswith("--port"): port, argv = int(argv[1]), argv[2:]
    else: port = int(os.environ.get("BENCH_PORT", "0"))
    s = [i for i in sessions() if not port or i["port"] == port]
    if len(s) != 1: print("%s session%s; bench.py open first / --port N" % ("no" if not s else "more than one", "" if s else " open")); return 1
    return ask(s[0], argv)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
