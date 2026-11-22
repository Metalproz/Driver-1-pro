"""C315 (Infrastructure #98): the Driver 2 missions' HUD in Driver 1's look - message, timer, target markers - for every mission.

MISSIONS=1,7 (default: all 37, ladder order), MODE=start|functional|d1ref (default start), XDRAW=1|0 (Extra draw distance on =
the user's probe-46 setting; default 1), WATCH=s (start mode: game seconds per mission, default 12), SHOTS=n (max screenshots
per mission, default 8).
- start: one session, the real menu path for each mission (Undercover > Select Mission > Driver 2 Missions), WATCH game
  seconds idle, then back to the menu.
- functional: ONE mission (MISSIONS=n) driven to its end by its functional finisher (devtools/u2/fin_<city>.py, the same aids
  as U2-A..D) while a monitor thread records every HUD change (objective changes).
- d1ref: Driver 1's own Undercover first mission (reference for the look and the words).
Every check point (the first visible frame, then each change of the message / the timer on-off / the marker set): the HUD
state = Driver 1's words that C315 writes (message 0x800C7028 / frames 0x800C7018, timer 0x800C71A0 bit 4 / 0x800C71A4,
markers 0x800C7034 x 6 + 0x800C71C0, minimap pointer 0x800975EC) against Driver 2's rules recomputed here from the core's
targets (REDRIVER2 mdraw.c DrawWorldTarget / DrawOverheadTarget, DrawMissionInfo's message / DrawTimer), + a headless screenshot
with pixel checks (Driver 1's yellow message band at y 84, the timer digits at x 187.., y 24..). Table: devtest/_out/c315/<run>.json."""
import importlib.util, json, math, os, struct, sys, threading, time
from pathlib import Path

_E = os.environ
sys.path.insert(0, str(Path(__file__).resolve().parent))        # city_switch
_spec = importlib.util.spec_from_file_location("u2m", str(Path(__file__).with_name("u2_mission.py")))
U = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(U)

MODE = _E.get("MODE", "start")
LADDER = [1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33,
          34, 35, 37, 38, 39, 40]
MISSIONS = [int(x) for x in _E.get("MISSIONS", "").split(",") if x.strip()] or LADDER
WATCH = float(_E.get("WATCH", "12"))
SHOTS = int(_E.get("SHOTS", "8"))
if _E.get("XDRAW", "1") == "1":
    os.environ["RUNNER_XDRAW"] = "1"
os.environ.setdefault("RUNNER_SELECT_MISSION", "1")
ENV = {"CHI_U2": "1", "CHI_U2_LOG": "1", "CHI_U2_TEST": "1", "CHI_C204": "1", "CHI_C204_LOG": "1", "CHI_C288": "1",
       "CHI_U2_BRIDGES": _E.get("CHI_U2_BRIDGES", "1")}             # probe-46 run_env
for k in ("CHI_C315", "CHI_U2_TIMESCALE"):
    if _E.get(k):
        ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m46_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m46_chi_night.lev"), s4=True, env=ENV)
OUT = Path(__file__).resolve().parents[5] / "devtest" / "_out" / "c315"

D1M = 0x800C6F04
MSGT, MSG, TFL, TIME = D1M + 0x114, D1M + 0x124, D1M + 0x29C, D1M + 0x2A0
TGT_TAB, TGT_ON, TGTSET, MAPARR, BE9B4 = 0x800C7034, 0x800C71C0, 0x800975DC, 0x800975EC, 0x800BE9B4
TF_ACTIVE_P1, TF_COMPLETED_P1, TF_COMPLETED_P2, TF_VISIBLE_P1, TF_VISIBLE_P2 = 0x1, 0x2, 0x100, 0x200, 0x400


def s32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def cstr(d, a, n=96):
    if not a or (a >> 24) not in (0x80, 0x9F, 0x00):
        return ""
    return d.ram(a | 0x80000000 if a < 0x01000000 else a, n).split(b"\0")[0].decode("latin1")


def hud_words(d):
    """Driver 1's mission-HUD words as C315 leaves them"""
    blk = d.ram(TGT_TAB, 6 * 0x2C)
    ents = []
    for k in range(6):
        e = struct.unpack_from("<11I", blk, 0x2C * k)
        if e[3] & 1:
            v = d.ram(e[4], 12) if e[4] else b""
            x, y, z = struct.unpack("<3i", v) if len(v) == 12 else (0, 0, 0)
            ents.append(dict(fl=e[3], x=x, z=z, d3=not (e[3] & 0x20), dot=(e[3] & 0x11) == 1))
    msg_a, msg_t = d.word(MSG), d.word(MSGT)
    tfl, tm = d.word(TFL), d.word(TIME)
    return dict(msg=cstr(d, msg_a) if msg_t else "", msgt=msg_t, timer_on=bool(tfl & 4), timer_s=s32(tm) / 16384.0,
                tfl=tfl, on=d.word(TGT_ON), ents=ents, tgtset=d.word(TGTSET), maparr=d.word(MAPARR),
                peds=d.word(0x800970D0), ovl=d.word(0x80096878))   # (ped drawer gate = the HUD hook runs; control-off word)


def d2_expect(d, st):
    """Driver 2's own rules (REDRIVER2 mdraw.c) over the core's targets: per target 3D arrow / minimap blip / minimap arrow"""
    data = d.word(st["base"] + 0xD0)
    size = struct.unpack("<i", d.ram(data + 4, 4))[0]
    raw = d.ram(data + size, 16 * 64)
    out = []
    for i in range(16):
        t = struct.unpack_from("<16i", raw, 64 * i)
        typ, fl, disp, x, z = t[0], t[1], t[2], t[3], t[4]
        if typ not in (1, 2, 3) or not (disp & 0xF0):
            continue
        if typ == 3:                                  # event: position only from the plugin (train / helicopter)
            out.append(dict(i=i, typ=typ, disp=disp, event=True))
            continue
        dist = math.hypot(x - st["px"], z - st["pz"])
        w3d = bool(fl & TF_ACTIVE_P1) and not (fl & TF_COMPLETED_P1) and bool(disp & 0xA0) and dist <= 15900
        ovh = bool(fl & (TF_VISIBLE_P1 | TF_VISIBLE_P2)) and (fl & (TF_COMPLETED_P1 | TF_COMPLETED_P2)) != (TF_COMPLETED_P1 | TF_COMPLETED_P2)
        dot, arr = ovh and bool(disp & 0x10), ovh and bool(disp & 0x40)
        if w3d or dot or arr:
            out.append(dict(i=i, typ=typ, disp=disp, d3=w3d, dot=dot, arr=arr, dist=int(dist)))
    return out


def pixels(png):
    """Driver 1's mission message (yellow, centred band y 76..100) and timer digits (x 180..330, y 18..48) in the shot"""
    try:
        from PIL import Image
        import numpy as np
        im = np.asarray(Image.open(png).convert("RGB")).astype(int)
    except Exception as e:
        return dict(err=str(e))
    h, w = im.shape[:2]
    sy, sx = h / 240.0, w / 512.0
    def box(x0, y0, x1, y1):
        return im[int(y0 * sy):int(y1 * sy), int(x0 * sx):int(x1 * sx)]
    m = box(60, 76, 452, 102)
    yellow = int(((m[..., 0] > 170) & (m[..., 1] > 170) & (m[..., 2] < 110)).sum())
    t = box(180, 18, 330, 48)
    grey = int(((abs(t[..., 0] - t[..., 1]) < 18) & (abs(t[..., 1] - t[..., 2]) < 18) & (t[..., 0] > 150)).sum())
    return dict(yellow=yellow, timer_px=grey, mean=float(im.mean()), scale=round(sx, 2))


class Monitor(threading.Thread):
    """polls the core + Driver 1's words ~5 x / s; a check point at the first visible frame and on every HUD change"""
    def __init__(self, s, n, rows):
        super().__init__(daemon=True)
        from dt import Dbg
        self.s, self.n, self.rows, self.stop_ev = s, n, rows, threading.Event()
        self.d = Dbg(s.port)
        self.sig, self.shots, self.seen_msgs, self.first = None, 0, set(), False

    def point(self, st, why):
        d, s = self.d, self.s
        hw = hud_words(d)
        exp = d2_expect(d, st)
        row = dict(mission=self.n, frame=st["frame"], why=why, state=st["state"], core_msg=st["msg"], core_timer=st["timer"],
                   hud=hw, expect=exp)
        # state checks: what Driver 2 shows vs the words Driver 1's HUD draws from
        row["msg_ok"] = True                              # (set from the screenshot below: the plugin draws the message itself)
        tim_exp = st["timer"] >= 0 and st["state"] in (1, 2, 3)
        row["timer_ok"] = (hw["timer_on"] == tim_exp) and (not tim_exp or abs(hw["timer_s"] - st["timer"]) <= 1.2)
        e3 = sorted(e["i"] for e in exp if e.get("d3")); edot = sorted(e["i"] for e in exp if e.get("dot"))
        edge = any(abs(e.get("dist", 0) - 15900) < 400 for e in exp)   # the 3D range crossed between the frame and the read
        n3 = sum(1 for e in hw["ents"] if e["d3"]); ndot = sum(1 for e in hw["ents"] if e["dot"])
        narr = any(e.get("arr") for e in exp)
        ev = any(e.get("event") for e in exp)
        row["marker_ok"] = ev or edge or (n3 == len(e3) and ndot == len(edot) and bool(hw["maparr"]) == (narr and bool(hw["ents"])))
        row["markers"] = "3D %d/%d dot %d/%d maparrow %d/%d%s" % (n3, len(e3), ndot, len(edot), hw["maparr"], narr,
                                                                  " (event target)" if ev else "")
        if self.shots < SHOTS:
            self.shots += 1
            p = s.screenshot("m%02d_%02d_%s" % (self.n, self.shots, why))
            row["shot"] = p.name
            row["px"] = pixels(p)
            for k in range(3):                            # no text in the shot while the core has a message: the display may
                if not st["msg"] or row["px"].get("yellow", 0) > 120:   # still hold an older frame (area-load wait after a
                    break                                 # test pose): shoot again while the message lasts
                time.sleep(0.25)
                st5 = U.status(self) or st
                if st5["msg"] != st["msg"]:
                    break
                p = s.screenshot("m%02d_%02d_%s_re%d" % (self.n, self.shots, why, k + 1))
                row["px"] = pixels(p); row["reshot"] = k + 1
            st3 = U.status(self) or st                    # Driver 1's yellow message band vs the core's message (both sides of the shot)
            if bool(st["msg"]) == bool(st3["msg"]):
                row["msg_ok"] = (row["px"].get("yellow", 0) > 120) == bool(st["msg"]) or st["state"] >= 4
        if st["state"] >= 4:                              # Driver 1's end menu: the HUD is Driver 1's own
            row["timer_ok"] = row["marker_ok"] = True
        if not (row["timer_ok"] and row["marker_ok"]):    # a change point: words and core read a frame apart -> read again
            time.sleep(0.15)
            st4 = U.status(self) or st
            hw4, exp4 = hud_words(d), d2_expect(d, st4)
            t4 = st4["timer"] >= 0 and st4["state"] in (1, 2, 3)
            ok_t = hw4["timer_on"] == t4 and (not t4 or abs(hw4["timer_s"] - st4["timer"]) <= 1.2)
            n3 = sum(1 for e in hw4["ents"] if e["d3"]); nd = sum(1 for e in hw4["ents"] if e["dot"])
            ok_m = any(e.get("event") for e in exp4) or (n3 == sum(1 for e in exp4 if e.get("d3")) and
                   nd == sum(1 for e in exp4 if e.get("dot")) and bool(hw4["maparr"]) == (any(e.get("arr") for e in exp4) and bool(hw4["ents"])))
            if (ok_t or row["timer_ok"]) and (ok_m or row["marker_ok"]) or st4["state"] >= 4:
                row["recheck"] = "ok 0.15 s later (a change point read across frames)"
                row["timer_ok"] = row["marker_ok"] = True
        self.rows.append(row)
        s.record("hud M%d f%d %s" % (self.n, st["frame"], why), ok=row["msg_ok"] and row["timer_ok"] and row["marker_ok"],
                 detail="msg %r (core %r) timer %s %.1f (core %d) %s px %s peds %d ovl %d" % (hw["msg"], st["msg"], hw["timer_on"], hw["timer_s"],
                                                                               st["timer"], row["markers"], row.get("px"), hw["peds"], hw["ovl"]))

    def run(self):
        while not self.stop_ev.is_set():
            try:
                st = U.status(self)
                if st and st["mission"] == self.n and st["state"] >= 1:
                    hw = hud_words(self.d)
                    sig = (st["msg"], hw["timer_on"], tuple((e["fl"]) for e in hw["ents"]), hw["maparr"], st["state"])
                    vis = st["frame"] >= int(_E.get("C315_VISIBLE_F", "8"))   # (headless: the picture is up from frame ~7)
                    if not self.first and (vis or st["state"] != 1):
                        self.first = True; self.sig = sig; self.point(st, "start")
                    elif self.first and sig != self.sig:
                        why = "msg" if sig[0] != self.sig[0] and sig[0] else "timer" if sig[1] != self.sig[1] else \
                              "markers" if sig[2:4] != self.sig[2:4] else "state" if sig[4] != self.sig[4] else "msg_off"
                        self.sig = sig
                        time.sleep(0.02 if why == "msg" else 0.15)   # the drawn frame after the change (messages can be short)
                        st2 = U.status(self) or st
                        self.point(st2, why)
            except Exception as e:                        # a read during a level switch
                self.s.record("monitor", ok=True, detail="%s: %s" % (type(e).__name__, e))
            time.sleep(0.2)

    # U.status(s) needs .word / .ram
    def word(self, a):
        return self.d.word(a)

    def ram(self, a, n):
        return self.d.ram(a, n)


def back_to_menu(s):
    from city_switch import quit_to_menu
    for k in range(3):
        if s.in_frontend():
            break
        st = U.status(s) or {}
        if st.get("state") in (2, 3):
            s.wait_for(lambda: s.word(U.EXIT) != 0, 15, "game over menu", fail=False)
        if s.word(U.EXIT) != 0:
            time.sleep(2)
            for _ in range(4):
                s.press("down", gap=0.5)
            s.press("cross", gap=1.0); s.press("left", gap=0.4); s.press("cross", gap=1.0)
            time.sleep(5)
        else:
            quit_to_menu(s)
        s.wait_for(s.in_frontend, 25, "back in the menus (try %d)" % (k + 1), fail=False)
    time.sleep(2)


def summary(s, rows):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / ("%s.json" % s.dir.name)).write_text(json.dumps(rows, indent=1), encoding="utf-8")
    by = {}
    for r in rows:
        m = by.setdefault(r["mission"], dict(points=0, msg=0, msg_px=0, timer=0, timer_px=0, d3=0, dot=0, arr=0, bad=[]))
        m["points"] += 1
        h, px = r["hud"], r.get("px") or {}
        if r["core_msg"]:
            m["msg"] += 1
            if px.get("yellow", 0) > 120:
                m["msg_px"] += 1
        if h["timer_on"]:
            m["timer"] += 1
            if px.get("timer_px", 0) > 40:
                m["timer_px"] += 1
        m["d3"] += sum(1 for e in h["ents"] if e["d3"]); m["dot"] += sum(1 for e in h["ents"] if e["dot"]); m["arr"] += bool(h["maparr"])
        for k in ("msg_ok", "timer_ok", "marker_ok"):
            if not r[k]:
                m["bad"].append("f%d %s" % (r["frame"], k))
    for n, m in sorted(by.items()):
        s.record("M%d table" % n, ok=not m["bad"], detail=json.dumps(m))
    return by


def run(s):
    rows = []
    if MODE == "d1ref":
        s.menu("undercover/new_game")
        t0 = time.time()
        while time.time() - t0 < 40:
            hw = hud_words(s.d)
            s.record("d1 words", detail="state96f80 %d 975dc %d 975ec %d c71c0 %d tfl %#x time %.1f msg %r ents %s be9b4 %s" % (
                s.word(0x80096F80), hw["tgtset"], hw["maparr"], hw["on"], hw["tfl"], hw["timer_s"], hw["msg"],
                [(hex(e["fl"]), e["x"], e["z"]) for e in hw["ents"]], struct.unpack("<3i", s.ram(BE9B4, 12))))
            p = s.screenshot("d1ref_%02d" % int(time.time() - t0))
            s.record("px", detail=str(pixels(p)))
            time.sleep(4)
        return
    if MODE == "fade":                                    # when does the level picture appear vs the core's first frames?
        sys.path.insert(0, str(U.STATUS_JSON.parent))
        import finish, types
        finish.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
        for n in MISSIONS:
            pts = []
            def early(st, n=n, pts=pts):
                last = -99
                t0 = time.time()
                while time.time() - t0 < 60:
                    st = U.status(s) or st
                    if st["frame"] >= last + 12:
                        last = st["frame"]
                        p = s.screenshot("fade_m%02d_f%03d" % (n, st["frame"]))
                        px = pixels(p); hw = hud_words(s.d)
                        pts.append((st["frame"], round(px.get("mean", 0), 1), px.get("yellow"), st["msg"], hw["msg"], s.word(0x80096F80)))
                    if st["frame"] > int(_E.get("FADE_F", "260")):
                        break
                    time.sleep(0.02)
            finish.start(s, n, early=early)
            s.record("fade M%d" % n, detail=json.dumps(pts))
            back_to_menu(s)
        return
    if MODE == "functional":
        sys.path.insert(0, str(U.STATUS_JSON.parent))
        import finish, types
        finish.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
        U.MISSION = MISSIONS[0]
        mon = Monitor(s, MISSIONS[0], rows); mon.start()
        try:
            finish.run_functional(s, MISSIONS[0])
        finally:
            time.sleep(1.0); mon.stop_ev.set(); mon.join(5)
        by = summary(s, rows)
        m = by.get(MISSIONS[0], {})
        s.check("M%d HUD = Driver 2's rules at every check point" % MISSIONS[0], bool(m) and not m["bad"], json.dumps(m))
        return
    sys.path.insert(0, str(U.STATUS_JSON.parent))
    import finish, types
    finish.bind(types.SimpleNamespace(**{k: getattr(U, k) for k in dir(U) if not k.startswith("__")}))
    for n in MISSIONS:
        mon = None
        try:
            box = []
            def early(st, n=n, box=box):                  # the monitor from the core's first frames (the start message)
                box.append(Monitor(s, n, rows)); box[0].start()
            finish.start(s, n, early=early)
            mon = box[0]
            f0 = U.status(s)["frame"]
            s.wait_for(lambda: (U.status(s) or {}).get("frame", 0) >= f0 + WATCH * 30 or (U.status(s) or {}).get("state", 1) >= 4,
                       120, "watch M%d" % n, fail=False)
        except Exception as e:
            s.record("M%d" % n, ok=False, detail="%s: %s" % (type(e).__name__, e))
            try:
                s.screenshot("m%02d_error" % n)
            except Exception:
                pass
        if mon:
            time.sleep(0.5); mon.stop_ev.set(); mon.join(5)
        back_to_menu(s)
    by = summary(s, rows)
    for n in MISSIONS:
        m = by.get(n)
        s.check("M%d HUD = Driver 2's rules (start + changes)" % n, bool(m) and not m["bad"], json.dumps(m) if m else "no check point")
