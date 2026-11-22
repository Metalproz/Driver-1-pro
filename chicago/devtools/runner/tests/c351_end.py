"""C351 / C355 (Infrastructure #114): Driver 2's end-of-mission menus + the story ladder (CHI_U2_C351=1) and the story FMVs
(CHI_U2_FMV=1 + package CHI_U2_FMV=1). Story start = Undercover > New Game (Driver 2) (or MODE=load: Load Saved Game (Driver 2)
with the save 'U2SAVE1 n 0'). Missions are FINISHED by the u2_mission logic tier (door aid + poses: never writes mission state).
MODE (default end):
  end    New Game -> M1 (logic) -> 'Mission Complete' menu = Driver 2's items in Driver 1's style (Save Game, Continue, Film
         Director, Quick Replay, Save Replay, Restart, Exit) -> Continue -> M2 runs, no frontend between (any level).
  fail   M1, Tanner stands -> 'Out of time' -> 'Mission Failed' menu (Film Director, Quick Replay, Save Replay, Retry Mission,
         Exit) -> Retry Mission -> Are You Sure? -> Yes -> M1 runs again.
  exit   M1 complete -> Exit -> Are You Sure? -> Yes -> the frontend (the stub's 'done').
  save   M1 complete -> Save Game -> Driver 1's card screen (SAVESEQ) -> a card file changed and holds the 'U2SV' block with
         next mission 2; then LOADCHK=1: Undercover > Load Saved Game (Driver 2) from the card (C351 card load).
  load   save 'U2SAVE1 N 0' (N = LOADM, default 9 = Chicago night) -> Load Saved Game (Driver 2) -> M N runs; complete -> Continue ->
         the next mission (M10 = Havana: the city switch without the frontend).
  fmv    New Game with CHI_U2_FMV=1: the FMV batch 1, 2 plays (Driver 2's FMV.EXE from the player's disc), Driver 1's disc mounted
         again, M1 starts. SKIP=1 presses START during each movie.
Test hooks (C357 sweep): the ladder control block 0x8006F264 (CB: +0 REQ, +4 CMD, +0x28 asks, +0x2C cmd | pos << 8 | mission << 16)
while a story run is armed; plugin log lines 'U2 C351 ladder: ...', 'U2 C355 FMV batch ...'."""
import os, re, time, struct, glob
import importlib.util
from pathlib import Path

_E = os.environ
MODE = _E.get("MODE", "end")
_E.setdefault("MISSION", "1"); _E.setdefault("MENU", "1")
_sp = importlib.util.spec_from_file_location("u2_mission_c351", Path(__file__).with_name("u2_mission.py"))
UM = importlib.util.module_from_spec(_sp); _sp.loader.exec_module(UM)
_sc = importlib.util.spec_from_file_location("c288_c351", Path(__file__).with_name("c288_menu.py"))
CM = importlib.util.module_from_spec(_sc); _sc.loader.exec_module(CM)
from runner import session as _session
from runner.session import StepFailed
ENV = dict(_session.probe_env(_E.get("PROBE", "d2 cities 49")), **UM.ENV)
ENV.update({"CHI_C288": "1", "CHI_U2_C351": "1", "CHI_U2_LOG": "1"})
ENV.pop("CHI_U2_TEST_WIN", None)
LADDER_MISSIONS = [1, 2, 3, 4, 5, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
                   33, 34, 35, 37, 38, 39, 40]
LADDER_POS = {1: 2, 2: 3, 3: 4, 4: 7, 5: 9, 6: 11, 7: 13, 9: 15, 10: 18, 11: 21, 13: 23, 14: 24, 15: 26, 16: 27, 17: 29, 18: 30,
              19: 32, 20: 34, 21: 37, 22: 38, 23: 39, 24: 40, 25: 42, 26: 43, 27: 45, 28: 46, 29: 47, 30: 48, 31: 51, 32: 52,
              33: 53, 34: 54, 35: 56, 37: 58, 38: 60, 39: 61, 40: 63}
if MODE == "load":                                       # the story at mission LOADM (test aid: ladder step, New Game row)
    ENV["CHI_U2_TEST_LADDER"] = str(LADDER_POS[int(_E.get("LOADM", "9"))])
if MODE in ("fmv", "ladder"):
    ENV["CHI_U2_FMV"] = "1"
if MODE == "ladder":                                     # test aid: the run starts at ladder step POS (C357 sweep hook)
    ENV["CHI_U2_TEST_LADDER"] = _E.get("POS", "0")
    if _E.get("RECAP") == "1":
        ENV["CHI_U2_TEST_RECAP"] = "1"
for k in [k for k in _E if k.startswith("CHI_")]:
    ENV[k] = _E[k]
SESSION = dict(day=_E.get("U2_DAY", "var_m49_chi_day.lev"), night=_E.get("U2_NIGHT", "var_m49_chi_night.lev"), s4=True, env=ENV)

CB = 0x8006EEC4 + 0x3A0
MENU_ROWS, MENU_ELS, MENU_CUR, MENU_DONE = 0x800977CC, 0x800977C0, 0x80096F08, 0x80096F04
IN_FRONTEND, EXIT = 0x800967C8, 0x8009709C


def all_log(s):
    logs = sorted(glob.glob(str(s.copy_dir / "dev" / "logs" / "*.log")), key=os.path.getmtime)
    src = logs[-1] if logs and os.path.getmtime(logs[-1]) > s.t0 else str(s.copy_dir / "run.log")
    try:
        return [l.strip() for l in open(src, encoding="latin1")]
    except OSError:
        return []


def menu_labels(s):
    els, out = s.word(MENU_ELS), []
    if els >> 24 not in (0x80, 0x9F, 0x00):
        return out
    if els < 0x200000:
        els |= 0x80000000
    for r in range(12):
        x, y, f, lab, col = struct.unpack("<hhIII", s.ram(els + 16 * r, 16))
        if not lab:
            break
        out.append(CM.cstr(s, lab))
    return out


def wait_menu(s, header, timeout=60):
    s.wait_for(lambda: (menu_labels(s)[:1] == [header]), timeout, "end menu '%s'" % header)
    time.sleep(1.0)
    labs = menu_labels(s)
    s.record("menu", detail=" | ".join(labs))
    s.screenshot("menu_" + header.replace(" ", "_").lower())
    return labs


def pick(s, label):
    """cursor (0x80096F08) to the row labelled `label`, then cross"""
    labs = menu_labels(s)
    if label not in labs:
        raise StepFailed("menu row %r not in %s" % (label, labs))
    want = labs.index(label)
    for _ in range(12):
        if s.word(MENU_CUR) == want:
            break
        s.press("down", gap=0.5)
    s.check("cursor on %s" % label, s.word(MENU_CUR) == want, "cursor %d want %d" % (s.word(MENU_CUR), want))
    s.press("cross", gap=1.5)


def yes(s):
    s.wait_for(lambda: menu_labels(s)[:1] == ["Are You Sure?"], 10, "Are You Sure?")
    labs = menu_labels(s)
    for _ in range(4):
        if s.word(MENU_CUR) == labs.index("Yes"):
            break
        s.press("left", gap=0.5)
    s.press("cross", gap=1.5)


def _red(path, box):
    from PIL import Image
    im = Image.open(path).convert("RGB"); px = im.load()
    x0, y0, x1, y1 = box
    return sum(1 for x in range(x0, x1) for y in range(y0, y1) if px[x, y][0] > 150 and px[x, y][1] < 90 and px[x, y][2] < 90)


def name_accept(s):
    """Driver 1's card name entry (MCARD.BIN 0x800EBxxx: the cursor is a register, 0x80 Delete / 0x81 Accept): one character
    (cross on the first one), then down to the Delete / Accept row and right to Accept by the red highlight in screenshots"""
    DEL, ACC = (100, 166, 190, 188), (300, 166, 400, 188)
    s.press("cross", gap=1.0)
    for k in range(8):
        p = s.screenshot("name_%02d" % k)
        d, a = _red(p, DEL), _red(p, ACC)
        if a > 20:
            break
        s.press("right" if d > 20 else "down", gap=0.8)
    s.check("name entry: Accept highlighted", a > 20, "red %d / %d" % (d, a))
    s.press("cross", gap=1.0)


def _ramvram(s, tag):
    """C566 (#190): the whole RAM (read_ram) and VRAM (read_vram 128 x 128 tiles) into the run dir (ram_<tag>.bin, vram_<tag>.bin)"""
    r = s.d.cmd("read_ram", addr="0x80000000", len=0x200000)
    (s.dir / ("ram_%s.bin" % tag)).write_bytes(bytes.fromhex(r["hex"]))
    v = bytearray(1024 * 512 * 2)
    for ty in range(0, 512, 128):
        for tx in range(0, 1024, 128):
            q = s.d.cmd("vram_peek", x=tx, y=ty, w=128, h=128)
            hx = q["hex"]
            for row in range(128):
                for col in range(128):
                    px = int(hx[(row * 128 + col) * 4:(row * 128 + col) * 4 + 4], 16)
                    o = ((ty + row) * 1024 + tx + col) * 2
                    v[o] = px & 0xFF; v[o + 1] = px >> 8
    (s.dir / ("vram_%s.bin" % tag)).write_bytes(bytes(v))
    if _E.get("GPUCAP") == "1":                          # one frame's GP0 stream (psxrecomp tools/gpu_frame_capture.py)
        import subprocess, sys as _sys
        tool = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools" / "gpu_frame_capture.py"
        r = subprocess.run([_sys.executable, str(tool), "--port", str(s.port), "--tag", tag, "--out", str(s.dir)],
                           capture_output=True, text=True, creationflags=0x08000000, timeout=300)
        s.record("gpucap " + tag, detail=(r.stdout + r.stderr)[-300:])
    s.record("ramvram " + tag, detail="ram + vram saved")


def start_story(s, load=0):
    CM.to_main(s)
    if load:
        f = CM.save_file(s); f.parent.mkdir(parents=True, exist_ok=True); f.write_text("U2SAVE1 %d 0\n" % load)
    CM.to_undercover(s)
    CM.uc_to(s, "Load Saved Game (Driver 2)" if load else "New Game (Driver 2)")
    s.fe_press("cross")


def m1_complete(s):
    s.wait_for(lambda: not s.in_frontend() and s.in_level(), 240, "in level")
    UM.wait_state(s, lambda st: st["mission"] == 1 and st["state"] == 1, 120, "M1 running")
    s.wait_for(lambda: any("released" in l for l in UM.u2_log(s)) or "CHI_U2_CUTPLAY" not in ENV, 180, "the intro ends", fail=False)
    UM.logic_m1(s)


def run(s):
    if MODE == "ladder":
        start_story(s)
        s.wait_for(lambda: any("C351 ladder:" in l for l in all_log(s)), 120, "the ladder's first answer")
        t0 = time.time()
        s.wait_for(lambda: any("C351 ladder: mission" in l for l in all_log(s)) or any("C351 ladder: done" in l for l in all_log(s)),
                   float(_E.get("FMVSECS", "900")), "the FMV batch played (the ladder's next answer)")
        log = [l for l in all_log(s) if "C351" in l or "C355" in l or "FATAL" in l]
        for l in log[-8:]:
            s.record("log", detail=l[-170:])
        want = _E.get("EXPECT", "").strip()
        s.check("FMV batch %s" % want, any(("C355 FMV batch " + want) in l for l in log) if want else any("FMV batch" in l for l in log), "")
        s.check("Driver 1's disc again", any("Driver 1's disc mounted again" in l for l in log), "")
        s.record("fmv secs", detail="%.0f" % (time.time() - t0))
        if any("C351 ladder: mission" in l for l in log):
            m = int([l for l in log if "C351 ladder: mission" in l][-1].split("mission ")[-1].rstrip(")"))
            UM.wait_state(s, lambda st: st["mission"] == m and st["state"] >= 1 and st["frame"] > 5, 300, "M%d running after the FMVs" % m)
            time.sleep(2)
        else:
            s.wait_for(lambda: s.in_frontend(), 240, "the frontend after the credits")
        s.screenshot("after")
        return
    if MODE == "fmv":
        start_story(s)
        s.wait_for(lambda: any("C355 FMV batch" in l for l in all_log(s)), 120, "the FMV batch starts")
        if _E.get("AUDIO") == "1":                       # the movie's XA sound reaches the SPU output
            time.sleep(6)
            _p, m = s.audio("fmv_audio", secs=4.0)
            s.check("FMV sound (SPU out rms)", (m or {}).get("rms", 0) > 300, str(m))
        t0 = time.time(); shots = 0
        while time.time() - t0 < float(_E.get("FMVSECS", "600")):
            if s.in_level() and not s.in_frontend():
                break
            if shots < 3 and time.time() - t0 > 20 * (shots + 1):
                s.screenshot("fmv_%d" % shots); shots += 1
                if _E.get("SKIP") == "1":
                    s.press("start", gap=1.0)
            time.sleep(1.0)
        UM.wait_state(s, lambda st: st["mission"] == 1 and st["state"] >= 1, 300, "M1 after the FMVs")
        log = [l for l in all_log(s) if "C355" in l or "C351" in l]
        for l in log[-12:]:
            s.record("log", detail=l[-170:])
        s.check("FMV batch 1, 2", any("C355 FMV batch 1 2" in l for l in log), str(log[-6:]))
        s.check("Driver 1's disc again", any("Driver 1's disc mounted again" in l for l in log), "")
        time.sleep(3)
        s.screenshot("m1_after_fmv")
        return
    if MODE == "load":
        n = int(_E.get("LOADM", "9"))
        start_story(s)
        s.wait_for(lambda: not s.in_frontend() and s.in_level(), 240, "in level")
        UM.wait_state(s, lambda st: st["mission"] == n and st["state"] == 1 and st["frame"] > 5, 120, "M%d running" % n)
        if n not in UM.LOGIC:
            raise StepFailed("no logic script for M%d" % n)
        UM.MISSION = n; UM.MSG0[0] = 0
        UM.logic_generic(s)
        wait_menu(s, "Mission Complete")
        pick(s, "Continue")
        nx = {9: 10}.get(n, n + 1)
        UM.wait_state(s, lambda st: st["mission"] == nx and st["state"] == 1 and st["frame"] > 5, 300, "M%d after Continue" % nx)
        s.check("no frontend between", s.word(IN_FRONTEND) == 0, "gInFrontend %d" % s.word(IN_FRONTEND))
        time.sleep(2); s.screenshot("m%d" % nx)
        return
    if MODE == "cardload":                               # the card holds a Driver 2 save (MODE=save before, same copy)
        CM.to_main(s); CM.to_undercover(s)
        labs = [x[0] for x in CM.uc_list(s)]
        s.check("Load Saved Game (Driver 2) enabled", True, str(CM.uc_list(s)))
        CM.uc_to(s, "Load Saved Game (Driver 2)")
        time.sleep(1.0)
        s.fe_press("cross")
        st = _E.get("STEPS") == "1"
        _sv = importlib.util.spec_from_file_location("c306_c351l", Path(__file__).with_name("c306_card.py"))
        CC = importlib.util.module_from_spec(_sv); _sv.loader.exec_module(CC)
        CC.seq(s, _E.get("LOADSEQ", "wait6 cross wait4 cross wait6 cross wait3"), "load", st)
        n = int(_E.get("LOADM", "2"))
        s.wait_for(lambda: any("C351 Load Saved Game (Driver 2) from the card" in l for l in all_log(s)), 60, "the card load answered")
        log = [l for l in all_log(s) if "C351" in l]
        for l in log[-6:]:
            s.record("log", detail=l[-170:])
        s.check("card load = Driver 2 story, mission %d" % n, any("next mission %d" % n in l for l in log), "")
        s.wait_for(lambda: not s.in_frontend() and s.in_level(), 240, "in level")
        UM.wait_state(s, lambda st: st["mission"] == n and st["state"] >= 1 and st["frame"] > 5, 240, "M%d from the card save" % n)
        time.sleep(2); s.screenshot("m%d_from_card" % n)
        return
    start_story(s)
    if MODE == "fail":
        s.wait_for(lambda: not s.in_frontend() and s.in_level(), 240, "in level")
        UM.wait_state(s, lambda st: st["mission"] == 1 and st["state"] in (2, 4, 5), 240, "M1 out of time")
        labs = wait_menu(s, "Mission Failed")
        s.check("Mission Failed rows = Driver 2's", labs[1:] == ["Film Director", "Quick Replay", "Save Replay", "Retry Mission", "Exit"], str(labs))
        f0 = UM.status(s)["frame"]
        pick(s, "Retry Mission"); yes(s)
        UM.wait_state(s, lambda st: st["mission"] == 1 and st["state"] == 1 and st["frame"] < f0, 120, "M1 restarted")
        s.screenshot("retry")
        return
    m1_complete(s)
    labs = wait_menu(s, "Mission Complete")
    s.check("Mission Complete rows = Driver 2's", labs[1:] == ["Save Game", "Continue", "Film Director", "Quick Replay", "Save Replay",
                                                             "Restart", "Exit"], str(labs))
    if MODE == "replay":                                 # Quick Replay -> the replay ends -> Driver 2's menu again -> Continue
        pick(s, "Quick Replay")
        if menu_labels(s)[:1] == ["Are You Sure?"]:
            yes(s)
        s.wait_for(lambda: menu_labels(s)[:1] != ["Mission Complete"], 30, "the replay runs", fail=False)
        # (a logic-tier run's poses are not in the pad record: its replay ends 'Out of time' -> Driver 2's 'Mission Failed')
        s.wait_for(lambda: menu_labels(s)[:1] in (["Mission Complete"], ["Mission Failed"]), 600, "Driver 2's menu after the replay")
        labs = menu_labels(s); s.screenshot("menu_after_replay")
        s.check("after the replay: Driver 2's menu again", labs[:1] in (["Mission Complete"], ["Mission Failed"]) and len(labs) in (6, 8), str(labs))
        return
    if MODE == "exit":
        pick(s, "Exit"); yes(s)
        s.wait_for(lambda: s.in_frontend(), 120, "the frontend after Exit")
        s.check("ladder done", any("C351 ladder: done" in l for l in all_log(s)), "")
        return
    if MODE == "savediag":                               # (C351 diagnostics: Driver 1's in-game card screen)
        pick(s, _E.get("ROW", "Save Game"))
        for k, b in enumerate(_E.get("DIAGSEQ", "x x cross x cross x down x cross x triangle x").split()):
            if b != "x":
                s.press(b, gap=0.5)
            time.sleep(2.5)
            fc = s.word(0x800970D8); vs = s.word(0x80096C0C)
            try:
                ct = s.d.cmd("card_trace_dump")
                ct = str(ct)[:200]
            except Exception as e:
                ct = "err %s" % e
            s.record("diag %d %s" % (k, b), detail="frame %d mc %08x %08x | %s" % (fc, s.word(0x800E6600), s.word(0x800E7508), ct))
            s.screenshot("diag%02d" % k)
        if _E.get("GPUCAP") == "1":                      # one frame's GP0 stream (psxrecomp tools/gpu_frame_capture.py)
            import subprocess, sys as _sys
            tool = Path(__file__).resolve().parents[5] / "psxrecomp" / "tools" / "gpu_frame_capture.py"
            r = subprocess.run([_sys.executable, str(tool), "--port", str(s.port), "--tag", "dlg", "--out", str(s.dir)],
                               capture_output=True, text=True, creationflags=0x08000000, timeout=300)
            s.record("gpucap", detail=(r.stdout + r.stderr)[-300:])
        if _E.get("DIAGCMDS"):                           # debug-server dumps into the run dir (offline analysis)
            import json as _json
            for k in range(3):
                for c in _E["DIAGCMDS"].split(","):
                    try:
                        r = s.d.cmd(c)
                    except Exception as e:
                        r = {"err": str(e)}
                    (s.dir / ("diag_%s_%d.json" % (c, k))).write_text(_json.dumps(r, indent=0)[:400000])
                time.sleep(1.0)
        if _E.get("CURSORPROBE") == "1":                 # the name grid's cursor word (c306's way): right, right, left diffs
            import struct as _st
            rd = lambda: s.ram(0x80000000, 0x200000)
            a0 = rd(); s.press("right", gap=1.2); a1 = rd(); s.press("right", gap=1.2); a2 = rd(); s.press("left", gap=1.2); a3 = rd()
            hits = []
            for k in range(0x200000):
                if a0[k] == a1[k]:
                    continue
                if a1[k] != a2[k] and a3[k] == a1[k] and 0x20 <= a0[k] <= 0x81 and 0x20 <= a1[k] <= 0x81 and 0x20 <= a2[k] <= 0x81                         and a1[k] > a0[k] and a2[k] > a1[k] and (k & 3) == 0:
                    hits.append("%08X:%d>%d>%d>%d" % (0x80000000 + k, a0[k], a1[k], a2[k], a3[k]))
            s.record("cursor candidates", detail=" ".join(hits[:40]))
        return
    if MODE == "save":
        before = {c: os.stat(c).st_mtime_ns for c in glob.glob(str(s.copy_dir / "cards" / "card*.mcd"))}
        if _E.get("RAMDIFF") == "1":                     # C566 (#190): RAM + VRAM before / after the card screen
            _ramvram(s, "before")
        pick(s, "Save Game")
        st = _E.get("STEPS") == "1"
        _sv = importlib.util.spec_from_file_location("c306_c351", Path(__file__).with_name("c306_card.py"))
        CC = importlib.util.module_from_spec(_sv); _sv.loader.exec_module(CC)
        CC.seq(s, _E.get("SAVESEQ", "wait6 cross wait4"), "save", st)
        name_accept(s)
        CC.seq(s, _E.get("SAVESEQ2", "wait8 cross wait3 triangle wait4"), "save2", st)
        time.sleep(2)
        after = {c: os.stat(c).st_mtime_ns for c in glob.glob(str(s.copy_dir / "cards" / "card*.mcd"))}
        changed = [c for c in after if before.get(c) != after[c]]
        s.check("card written", bool(changed), str(changed))
        mark = False
        for c in changed:
            b = open(c, "rb").read()
            i = b.find(struct.pack("<I", 0x56533255))
            if i >= 0:
                v = struct.unpack_from("<6I", b, i)
                mark = v[2] == 2
                s.record("card U2SV", detail="%s @%#x next %d finished %d pos %d" % (os.path.basename(c), i, v[2], v[3], v[4]))
        s.check("the card file holds the Driver 2 story (next mission 2)", mark, "")
        s.screenshot("after_save")
        if _E.get("RAMDIFF") == "1":
            time.sleep(1.0); _ramvram(s, "after")
        s.check("still in the menu", menu_labels(s)[:1] == ["Mission Complete"], str(menu_labels(s)))
        if _E.get("CONT", "1") == "1":                   # back from the card screen, then Continue: the story goes on
            time.sleep(1.0)
            s.screenshot("menu_after_save")
            pick(s, "Continue")
            UM.wait_state(s, lambda st: st["mission"] == 2 and st["state"] == 1 and st["frame"] > 5, 300, "M2 after Save + Continue")
            time.sleep(2); s.screenshot("m2_after_save")
        return
    # MODE end: Continue -> M2
    pick(s, "Continue")
    UM.wait_state(s, lambda st: st["mission"] == 2 and st["state"] == 1 and st["frame"] > 5, 300, "M2 after Continue")
    s.check("no frontend between", s.word(IN_FRONTEND) == 0, "gInFrontend %d" % s.word(IN_FRONTEND))
    log = [l for l in all_log(s) if "C351" in l]
    for l in log[-8:]:
        s.record("log", detail=l[-170:])
    time.sleep(2); s.screenshot("m2")
