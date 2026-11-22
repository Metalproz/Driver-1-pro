"""C195 (Infrastructure #15 02.11.; user: 25 FPS at Uncap 500 %, does it apply in Driver 1 maps, is 500 % really 5x?): one
Take a Ride in CITY (chicago starts at SPOT, default fps_drop_2 = dense downtown), the plugin's test aid CHI_OC_SWEEP cycles
the CPU speed (e.g. 100,200,300,500,1000, CHI_OC_SWEEP_S s each, in-level time); STAND s standing, then DRIVE s driving.
Per speed: guest FPS (game frames / vblanks), EMU %, host cores of the game process (c189_coldstart sampler). Needs
RUNNER_UNCAP (any value: the feature's vblank runs the sweep). Run windowed + paced (DT_WINDOWED=1 DT_NORMAL_PRIORITY=1)."""
import json, os, re, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import c189_coldstart as cs   # noqa: E402  (patches dt.launch: per-second sampler, optional laptop simulation LOAD)

CITY = os.environ.get("CITY", "chicago")
SPOTS = json.load(open(Path(__file__).resolve().parents[2] / "spots.json"))
SPOT = os.environ.get("SPOT", "fps_drop_2")
STAND = float(os.environ.get("STAND_S", "75"))
DRIVE = float(os.environ.get("DRIVE_S", "75"))
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True,
               start=tuple(SPOTS[SPOT]["d2"]) if CITY == "chicago" else None)


def table(ser, ph):
    seg, cur, order = {}, None, []
    for e in ser:
        for l in e.get("log", []):
            m = re.search(r"C195 sweep: CPU (\d+)", l)
            if m:
                cur = int(m.group(1)); order.append(cur) if cur not in order else None; seg.setdefault(cur, []); e["_x"] = 1
        if cur and e["ph"] == ph and not e.get("_x") and e["fps"] < 61:
            seg[cur].append(e)
    out = []
    for k in order:
        xs = seg[k][1:]
        if xs:
            out.append("%d%%: FPS %.1f (min %.1f) EMU %d cores %.2f n%d" % (k, sum(x["fps"] for x in xs) / len(xs), min(x["fps"] for x in xs),
                       sum(x["emu"] for x in xs) / len(xs), sum(x["cpu"] for x in xs) / len(xs), len(xs)))
    return out


def run(s):
    try:
        s.menu("take_a_ride/" + CITY); s.wait_world(what="start")
        cs.STATE["phase"] = "stand"; time.sleep(STAND)
        cs.STATE["phase"] = "drive"; s.drive(DRIVE, s.car(0)[3])
    finally:
        cs.STATE["stop"] = True
        if cs.STATE["hog"]:
            cs.STATE["hog"].kill()
        time.sleep(1.2)
        (s.dir / "series.json").write_text(json.dumps(cs.STATE["series"]))
        for ph in ("stand", "drive"):
            for line in table(cs.STATE["series"], ph):
                s.record(ph, detail="%s %s" % (CITY, line))
