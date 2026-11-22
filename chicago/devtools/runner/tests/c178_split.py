"""C178 bottleneck (Infrastructure #7 01.11.): Take a Ride CITY (chicago at SPOT fps_drop_2 = dense downtown, or miami) standing;
over WIN s: EMU % (copies run unpaced: the host's headroom at the set CPU speed; RUNNER_UNCAP = CPU %), guest FPS, interpreted
guest instructions per game frame, host time split (phase_profile: native recompiled / interpreted / static / GPU / other) and
the top interpreted PCs (dirty_ram_stats per_pc deltas). DT_WINDOWED=1 for the render cost as the player sees it."""
import json, os, time
from pathlib import Path
CITY = os.environ.get("CITY", "chicago")
WIN = float(os.environ.get("WIN", "10"))
SPOTS = json.load(open(Path(__file__).resolve().parents[2] / "spots.json"))
SPOT = os.environ.get("SPOT", "fps_drop_2")
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True,
               start=tuple(SPOTS[SPOT]["d2"]) if CITY == "chicago" else None)


def pcs(d):
    return {e["pc"]: e["insns"] for e in d.get("per_pc", [])}


def run(s):
    s.menu("take_a_ride/%s" % CITY + ("/car=0" if CITY == "chicago" else "")); s.wait_world(what="start"); time.sleep(6)
    d0 = s.d.cmd("dirty_ram_stats"); p0, v0, t0 = s.word(0x800970D8), s.word(0x80095250), time.time()
    time.sleep(WIN)
    d1 = s.d.cmd("dirty_ram_stats"); p1, v1, t1 = s.word(0x800970D8), s.word(0x80095250), time.time()
    ph = s.d.cmd("phase_profile", window=int(WIN) - 1)
    vb = (v1 - v0) & 0xFFFFFFFF; fr = (p1 - p0) & 0xFFFFFFFF
    emu = vb / (t1 - t0) / 59.94 * 100
    fps = fr / max(vb, 1) * 59.94
    ins = (d1.get("insns_run", 0) - d0.get("insns_run", 0)) / max(fr, 1)
    a, b = pcs(d0), pcs(d1)
    top = sorted(((pc, b[pc] - a.get(pc, 0)) for pc in b), key=lambda kv: -kv[1])[:10]
    split = {k[:-6]: round(ph[k], 3) for k in ph if k.endswith("_share")}
    s.record("result", detail="EMU %d %%, guest FPS %.1f, interpreted %d insns/frame, host split %s" % (emu, fps, ins, split))
    s.record("top interpreted", detail=str([(pc, int(n / max(fr, 1))) for pc, n in top]))
    s.check("alive", s.alive())
