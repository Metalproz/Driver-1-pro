"""C427 (Infrastructure #142, 14.11., user probe 52 M7 snaps 212534 / 212611 / 212717: 'a van drawn as long spikes from the top
of the screen to the ground', 'white triangles through a wall', 'two diagonal beams'): Take a Ride CITY (default chicago) with
the C235 bridges held (CHI_C235_HOLD, default 1000 = raised as in M7's TriggerEvent(2) stage 0), the player posed at each
POSES entry 'x,z,heading_rad' (D1; default = the user's three snapshot spots), shots after the world is drawn; with ORBIT=1
also the camera turned (LEFT / RIGHT held) for 4 extra shots per spot. Visual test: sheet.png. Package = probe env + run_env."""
import os, time
from runner import session as _session

_E = os.environ
_E.setdefault("PROBE", "d2 cities 52")
ENV = dict(_session.probe_env())
ENV.setdefault("CHI_C235_HOLD", _E.get("HOLD", "1000"))
for k, v in _E.items():
    if k.startswith("CHI_"):
        ENV[k] = v
SESSION = dict(day=_E.get("DAY", "var_m52_chi_day.lev"), night=_E.get("NIGHTLEV", "var_m52_chi_night.lev"), s4=True, env=ENV)
POSES = _E.get("POSES", "-221917,224730,1.308;-221968,226377,1.2;-199769,213101,-0.152;-216728,321462,1.458")
CITY = _E.get("CITY", "chicago")


def run(s):
    s.menu("take_a_ride/" + CITY)
    s.wait_for(s.in_level, 120, "in level")
    time.sleep(2)
    shots = []
    for i, p in enumerate(POSES.split(";")):
        x, z, h = (float(v) for v in p.split(","))
        s.pose(int(x), int(z), h)
        time.sleep(1.0)
        s.screenshot("p%d" % i); shots.append("p%d" % i)
        if _E.get("ORBIT") == "1":
            for j, b in enumerate(("left", "left", "right", "right")):
                s.hold(b); time.sleep(0.35); s.release(); time.sleep(0.6)
                s.screenshot("p%d_o%d" % (i, j)); shots.append("p%d_o%d" % (i, j))
    try:
        from PIL import Image
        ims = [Image.open(s.dir / ("%s.png" % n)).convert("RGB").resize((480, 360)) for n in shots]
        W = Image.new("RGB", (480 * 4, 360 * ((len(ims) + 3) // 4)))
        for k, im in enumerate(ims):
            W.paste(im, ((k % 4) * 480, (k // 4) * 360))
        W.save(s.dir / "sheet.png")
    except Exception as e:
        s.record("sheet", ok=False, detail=str(e))
