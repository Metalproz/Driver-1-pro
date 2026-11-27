"""C649 (Infrastructure #212, user probe 58 23.11.: 'every Driver 2 demo must run its full script and be identical every time'):
one Driver 2 attract demo (DEMO=0..3 = ATTRACT.400..403, CHI_C309_FORCE) played PLAYS times in one session from the idle main
menu (default 3), each to its end. The plugin's test aid CHI_C649_LOG=1 prints every 30th track frame a state digest ('C649D':
h = every car's state / model / position / heading + the camera, H = the whole car array + AI records) - the plays must give
identical lines (= the same traffic, the same demo car, the same camera at every compared frame). Also listed: puppets freed
near the camera ('C649V' = a car vanishing in view), the demo car standing ('C649S'), the C621 takeover / recover / lane lines,
and where the demo ended (must be Driver 2's RecordingEnd) + main menu back after each play.
SHOTS=f1,f2,..: screenshots in play 1 at those track frames (by the frame counter, +-2). AUDIO=f0:secs: a WAV in play 1.
POOL=1: the real idle pool instead (no CHI_C309_FORCE, CHI_C309_POOL=all: 400, 401, 402, 403, 400 ... in turn, other demos
in between); PLAYS demo starts, each play compared with the first play of the same demo.
Result file digest.json in the run dir (per play: frame -> [h, H, car, x, z]) for cross-launch comparisons
(devtest/infra212/tools/cmp649.py RUNDIR RUNDIR ...).
Run: bash devtest/infra212/run.sh c649_demo DEMO=0 [PLAYS=3]"""
import json, os, re, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env  # noqa: E402
from c622_menu import clog, menu_loop  # noqa: E402

HERE = Path(__file__).resolve()
DEMO = int(os.environ.get("DEMO", "0"))
PLAYS = int(os.environ.get("PLAYS", "3"))
NFR = {0: 1378, 1: 2289, 2: 2193, 3: 2352}
ENV = probe_env(os.environ.get("PROBE", "d2 cities 58"))
POOL = os.environ.get("POOL") == "1"
ENV.update({"CHI_C309": "1", "CHI_C309_DIR": str(HERE.parents[3] / "work" / "c309"), "CHI_C649_LOG": "1"})
ENV.update({"CHI_C309_POOL": "all"} if POOL else {"CHI_C309_FORCE": str(DEMO)})
SESSION = dict(day=os.environ.get("DAY", "var_m57_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m57_chi_night.lev"), s4=True, env=ENV)
FC, DEMOW = 0x800970D8, 0x80096844
RX = re.compile(r"C649D f(\d+) fc \d+ h ([0-9A-F]+) H ([0-9A-F]+) car (-?\d+) at (-?\d+) (-?\d+)")


def run(s):
    if not menu_loop(s, 120):
        raise RuntimeError("main menu not reached")
    # #245 C695 (SHARED GATE TEST EDIT, additive): CHEATS="GIANT,MIRROR,ALL BUSES" = these cheats chosen in the Cheats screen first,
    # like a player (u2/finish.select_cheats); every play must still be identical, no cheat word on during a play, the selection
    # back on the menu after each play. Without CHEATS nothing changes.
    w695 = [0x8009681C, 0x80096820, 0x8009D8DC, 0x8009D8E0, 0x8009D8E4, 0x8009D8E8, 0x8009D8EC, 0x800933C4, 0x800933C8, 0x800933CC,
            0x8009342C, 0x800937D4, 0x800937D8, 0x800937F8, 0x80093990, 0x8009D8F0]
    sel695 = None
    if os.environ.get("CHEATS"):
        import importlib.util as _iu
        _fs = _iu.spec_from_file_location("fin649", str(HERE.parents[2] / "u2" / "finish.py"))
        _F = _iu.module_from_spec(_fs); _fs.loader.exec_module(_F)
        _F.select_cheats(s, [c.strip() for c in os.environ["CHEATS"].split(",") if c.strip()])
        menu_loop(s, 90)
        time.sleep(1.0)
        sel695 = [s.word(a) for a in w695]
        s.record("C695 selection", detail=" ".join("%X" % w for w in sel695))
    shots = [int(x) for x in os.environ.get("SHOTS", "").split(",") if x.strip()]
    audio = os.environ.get("AUDIO", "")
    plays = []
    for p in range(PLAYS):
        n0 = len(clog(s, "driver.chicago: C"))
        s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)
        s.wait_for(lambda: s.word(DEMOW) == 1, 40, "demo %d play %d started" % (DEMO, p + 1))
        if sel695 is not None and not shots:               # #245 C695 (additive): the cheat words during the play
            s.wait_for(lambda: s.word(FC) < 40, 60, "play %d frame counter reset" % (p + 1), poll=0.05, fail=False)
            s.wait_for(lambda: 60 < s.word(FC) < 400, 60, "play %d at frame 60" % (p + 1), fail=False)
            on695 = [(hex(a), hex(s.word(a))) for a in w695 if s.word(a)]
            s.check("C695 play %d: no cheat word on during the demo" % (p + 1), not on695, str(on695))
        if p == int(os.environ.get("SHOTPLAY", "1")) - 1 and (shots or audio):
            todo = sorted(shots)
            af = int(audio.split(":")[0]) if audio else -1
            while s.word(DEMOW) == 1 and (todo or af >= 0):
                f = s.word(FC) + 1
                if todo and f >= todo[0] - 2:
                    s.screenshot("d%d_f%04d" % (DEMO, f)); todo.pop(0)
                elif af >= 0 and f >= af:
                    s.audio("d%d_f%04d" % (DEMO, f), secs=float(audio.split(":")[1])); af = -1
                else:
                    time.sleep(0.003)
        sw = os.environ.get("SPUWATCH", "")                  # f0:f1[:start hex] (default the skid loop 0x16500): SPU voice samples
        if p == 0 and sw:
            f0, f1 = int(sw.split(":")[0]), int(sw.split(":")[1]); want = int(sw.split(":")[2], 16) if sw.count(":") >= 2 else 0x16500
            got = []
            while s.word(DEMOW) == 1 and s.word(FC) + 1 <= f1:
                f = s.word(FC) + 1
                if f >= f0:
                    r = s.d.cmd("spu_voices")
                    vs = [v for v in (r.get("voices", []) if isinstance(r, dict) else []) if v.get("start") and int(v["start"], 16) == want]
                    got.append((f, [(v.get("v"), v.get("active"), v.get("vol_l", v.get("voll")), v.get("env", v.get("adsr_vol"))) for v in vs]))
                    if len(got) == 1: s.record("spu_voices sample keys", detail=str(sorted((r.get("voices") or [{}])[0].keys()))[:400])
                time.sleep(0.02)
            act = [g for g in got if any(x[1] for x in g[1])]
            s.record("SPU skid voice f%d..f%d" % (f0, f1), detail="%d samples, %d with the sample %05X active: %s" % (len(got), len(act), want, " ".join("f%d%s" % (g[0], g[1]) for g in got[::max(1, len(got) // 12)])[:1500]))
        s.wait_for(lambda: s.word(DEMOW) == 0, 900, "demo %d play %d ended" % (DEMO, p + 1), poll=0.5)
        back = menu_loop(s, 90)
        if sel695 is not None:                             # #245 C695 (additive): the selection back on the menu
            time.sleep(0.5)
            now695 = [s.word(a) for a in w695]
            s.check("C695 play %d: the selection back on the menu" % (p + 1), now695 == sel695,
                    "now %s chosen %s" % (" ".join("%X" % w for w in now695), " ".join("%X" % w for w in sel695)))
        if back and os.environ.get("MENUSHOT") == "1":       # #226 C665 (additive): the main menu after each play
            time.sleep(1.5); s.screenshot("menu_after_play%d" % (p + 1))
        ls = [l.split("driver.chicago: ")[-1] for l in clog(s, "driver.chicago: C")[n0:]]
        dig = {}
        for l in ls:
            m = RX.search(l)
            if m:
                dig[int(m.group(1))] = [m.group(2), m.group(3), int(m.group(4)), int(m.group(5)), int(m.group(6))]
        ends = [l for l in ls if "ended at track frame" in l]
        dm = DEMO
        st = [l for l in ls if "-> Driver 2 attract demo" in l]
        if st:
            dm = int(st[-1].split("attract demo ")[1].split()[0]) - 400
        end_f = int(ends[-1].split("track frame ")[1].split()[0]) if ends else -1
        ev = [l for l in ls if l.startswith(("C649V", "C649S", "C649T", "C649K", "C649 ", "C621 ", "C621 C129")) or "not possible" in l or "recover" in l]
        plays.append(dict(digest=dig, end=end_f, menu=back, events=ev, demo=dm))
        s.record("play %d" % (p + 1), detail="demo %d end f%d of %d, menu %s, %d digests, events: %s" % (
            400 + dm, end_f, NFR[dm], back, len(dig), " | ".join(ev)[:1800]))
        s.check("C649 play %d (demo %d) ran to RecordingEnd" % (p + 1, 400 + dm), end_f >= NFR[dm] - 2, "ended at %d of %d" % (end_f, NFR[dm]))
        s.check("C649 play %d main menu back" % (p + 1), back, "")
        if not back:
            break
        time.sleep(1.0)
    (s.dir / "digest.json").write_text(json.dumps(dict(demo=DEMO, plays=plays)), encoding="utf-8")
    if len(plays) >= 2:
        first = {}
        for i, pl in enumerate(plays, 1):
            if pl["demo"] not in first:
                first[pl["demo"]] = i
                continue
            ref = plays[first[pl["demo"]] - 1]["digest"]
            d = pl["digest"]
            frames = sorted(set(ref) | set(d))
            diff = [f for f in frames if ref.get(f, [None])[0] != d.get(f, [None])[0]]
            diffH = [f for f in frames if ref.get(f, [None, None])[1] != d.get(f, [None, None])[1]]
            s.check("C649 play %d identical to play %d (demo %d, positions / camera, %d frames)" % (i, first[pl["demo"]], 400 + pl["demo"], len(frames)), not diff,
                    "first different frame %s (of %d)" % (diff[0] if diff else "-", len(diff)))
            s.record("play %d full-state digest" % i, detail="%d of %d frames differ, first %s" % (len(diffH), len(frames), diffH[0] if diffH else "-"))
    s.check("C649 alive", s.alive(), "")
