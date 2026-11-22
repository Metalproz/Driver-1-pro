"""C255 (Infrastructure #71 08.11.): near-ground 'edge wedges' in Driver 1 vs Driver 2 cities. Take a Ride CITY (any city,
also miami / frisco / la / ny), magenta background clear (c234_sweep.set_magenta: every magenta pixel = nothing drawn),
then drive LEGS legs of LEG s each (heading changes by TURN rad per leg, reverse when stuck) and take SHOTS screenshots
per leg while moving. Per shot: magenta px below / above the screen middle (HUD strip excluded, c234_sweep.magenta).
Writes edge.json; the shots over FLAG px are kept. Question: does Driver 1 itself leave the bottom-edge wedges
(sub-quads of the tile under the camera dropped by its near routine), i.e. engine behaviour that a no-clear game hides?"""
import importlib.util, json, os, time
from pathlib import Path
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 44")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
CITY = os.environ.get("CITY", "miami")
LEGS, LEG, SHOTS = int(os.environ.get("LEGS", "20")), float(os.environ.get("LEG", "6")), int(os.environ.get("SHOTS", "3"))
TURN = float(os.environ.get("TURN", "1.3"))
FLAG = int(os.environ.get("FLAG", "300"))
SESSION = sw.SESSION


def run(s):
    s.menu("take_a_ride/%s" % CITY)
    s.wait_world(what="start")
    sw.set_magenta(s)
    s.poke32(0x8009681C, 1)                              # invincibility
    h = s.car(0)[3]
    out = []
    for leg in range(LEGS):
        want = h + TURN * leg
        for k in range(SHOTS):
            s.drive(LEG / SHOTS, want)
            sw.ensure_magenta(s)
            s.hold("cross")
            path = s.dir / ("l%02d_%d.png" % (leg, k))
            s.d.shot(str(path))
            s.release()
            lo, hi, _ = sw.magenta(path)
            if lo <= FLAG and hi <= FLAG:
                os.remove(path)
            out.append(dict(leg=leg, k=k, lo=lo, hi=hi, pos=list(s.pos())))
        (s.dir / "edge.json").write_text(json.dumps(dict(city=CITY, shots=out)))
        if s.p.poll() is not None:
            break
    n = len(out); f = sum(1 for o in out if o["lo"] > FLAG)
    s.record("summary", detail="%s: %d shots, %d with > %d magenta px below the middle (%.0f %%)" % (CITY, n, f, FLAG, 100.0 * f / max(1, n)))
    s.check("alive", s.alive())
