"""C621 AI (Infrastructure #197 round 2): a Driver 2 attract demo whose recording desyncs is handed to the lead AI before the stall
(CHI_C621_AI=1). DEMO=0..3 (ATTRACT.400..403, CHI_C309_FORCE), log 'the AI takes over at T' -> a frame series around T
(SHOTS frames from T-SPAN_BEFORE to T+SPAN_AFTER by the game's frame counter), the car positions per shot (the AI car must
move on, no jump: position step per shot vs the speed), the demo must end at Driver 2's RecordingEnd ('ended at track frame
N (demo word / level)' with N = the length) and the main menu comes back. AUDIO=1: a WAV of the AI part (engine on).
Run: bash devtest/infra197/run.sh c621_ai DEMO=1 CHI_C621_AI=1"""
import os, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from runner.session import probe_env  # noqa: E402
from c622_menu import clog, menu_loop  # noqa: E402

HERE = Path(__file__).resolve()
DEMO = int(os.environ.get("DEMO", "0"))
NFR = {0: 1378, 1: 2289, 2: 2193, 3: 2352}
ENV = probe_env(os.environ.get("PROBE", "d2 cities 55"))
ENV.update({"CHI_C309": "1", "CHI_C309_DIR": str(HERE.parents[3] / "work" / "c309"), "CHI_C309_FORCE": str(DEMO), "CHI_C309_LOG": "1"})
SESSION = dict(day=os.environ.get("DAY", "var_m56c_chi_day.lev"), night=os.environ.get("NIGHTLEV", "var_m56c_chi_night.lev"), s4=True, env=ENV)
FC, DEMOW = 0x800970D8, 0x80096844


def run(s):
    if not menu_loop(s, 120):
        raise RuntimeError("main menu not reached")
    n0 = len(clog(s, "driver.chicago: C"))
    s.d.cmd("write_ram", addr="0x801CDE68", val=0xD0); s.d.cmd("write_ram", addr="0x801CDE69", val=0x05)
    s.wait_for(lambda: s.word(DEMOW) == 1, 30, "demo started")
    take = None
    t0 = time.time()
    while time.time() - t0 < 30 and take is None:
        for l in clog(s, "driver.chicago: C621")[0:]:
            if "takes over at" in l and ("demo %d" % (400 + DEMO)) in l:
                take = int(l.split("takes over at ")[1].split()[0])
        time.sleep(0.2)
    s.check("C621 takeover planned", take is not None, str(take))
    if take is None:
        return
    before, after, nshot = int(os.environ.get("SPAN_BEFORE", "30")), int(os.environ.get("SPAN_AFTER", "150")), int(os.environ.get("SHOTS", "8"))
    if os.environ.get("TOEND", "1") == "1":                 # round 3: from the takeover to the demo's end
        a0, a1 = take - 10, NFR[DEMO] - 40
        marks = [a0 + (a1 - a0) * i // (nshot - 1) for i in range(nshot)]
    else:
        marks = [take - before + (before + after) * i // (nshot - 1) for i in range(nshot)]
    got = []
    for m in marks:
        while s.word(DEMOW) == 1 and s.word(FC) + 1 < m:
            time.sleep(0.005)
        if s.word(DEMOW) != 1:
            break
        fc = s.word(FC) + 1
        p = s.car(int(os.environ.get("PCAR", "0")))
        shot = s.screenshot("ai_f%04d" % fc)
        try:                                                  # 'lit': mean luminance of the frame and of its centre third
            from PIL import Image, ImageStat
            im = Image.open(shot).convert("L"); w, h = im.size
            lum = (ImageStat.Stat(im).mean[0], ImageStat.Stat(im.crop((w // 3, h // 3, 2 * w // 3, h))).mean[0])
        except Exception:
            lum = (-1, -1)
        got.append((fc, p, lum))
    s.record("frame series", detail=" | ".join("f%d %s lum %.0f/%.0f" % (fc, p[:3], l[0], l[1]) for fc, p, l in got))
    dark = [fc for fc, p, l in got if fc > take and l[1] < float(os.environ.get("DARK", "18"))]
    s.check("C621 every AI frame lit (centre mean >= DARK)", not dark, "dark frames %s" % dark)
    if os.environ.get("AUDIO") == "1":
        s.audio("ai_part", secs=5.0)
    s.wait_for(lambda: s.word(DEMOW) == 0, 900, "demo ended", poll=0.5)
    ls = clog(s, "driver.chicago: C")[n0:]
    starts = [l for l in ls if "the AI takes the player car" in l]
    s.record("C621 recover", detail=" | ".join(x.split("driver.chicago: ")[-1] for x in ls if "recover" in x)[:1500] or "none")
    ends = [l for l in ls if "ended at track frame" in l]
    s.record("C621 log", detail=" | ".join(x.split("driver.chicago: ")[-1] for x in starts + ends + [l for l in ls if "not possible" in l])[:1500])
    s.check("C621 AI took the car", bool(starts), starts[0] if starts else "no takeover line")
    end_f = int(ends[-1].split("track frame ")[1].split()[0]) if ends else -1
    s.check("C621 demo ran to Driver 2's end", end_f >= NFR[DEMO] - 2, "ended at %d of %d" % (end_f, NFR[DEMO]))
    ok = menu_loop(s, 90)
    s.check("C621 main menu back", ok, "")
    time.sleep(2.0)
    s.screenshot("menu_after")
    s.check("C621 alive", s.alive(), "")
