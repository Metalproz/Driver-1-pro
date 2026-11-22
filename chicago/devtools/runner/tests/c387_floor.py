"""C387 (Infrastructure #110 12.11., user probe 48 snapshot 205215: "on that one bridge the cars get teleported up; the height of
the drivable floor is too high for a section"): drive runs in a Driver 2 city, each sample compared with Driver 2's own surface
(chicago/d2surface.py on the disc's level: every level at the car's x / z).
RUNS = "name:d2x,d2z,hdg_deg,v0[;...]" (Driver 2 units; hdg = atan2(dx, dz) degrees; v0 = start speed in D1 units / s along the
heading, 0 = standing start), CITY (chicago), SECS (6). Per run: the car posed there (CHI_TEST_POSE + ground), speed kicked, full
throttle; samples every ~0.1 s: t, D1 x / y / z, matrix m[1][1], and the nearest Driver 2 level's height (x 1.32 + street ride).
Flags 'launch' when the car is > LAUNCH (500 D1) above every Driver 2 level under it (= lifted off a floor, not a jump off an
edge: also flags a real ramp jump, see the path). Writes c387.json."""
import json, math, os, sys, time
from runner import session as _session
dt = _session.dt
os.environ.setdefault("PROBE", "d2 cities 49")
CITY = os.environ.get("CITY", "chicago").lower()
SESSION = dict(day=os.environ.get("DAY", "var_m49_chi_day.lev"), night="var_m49_chi_night.lev", s4=True, dev_mode=True,
               env=_session.probe_env())
SECS = float(os.environ.get("SECS", "6"))
LAUNCH = int(os.environ.get("LAUNCH", "500"))
RUNS = [q for q in os.environ.get("RUNS", "west:-110901,-353058,-90,9000;east:-139000,-353058,90,0").split(";") if q]
LEVS = {"chicago": "d2_CHICAGO.LEV", "havana": "d2_HAVANA.LEV", "vegas": "d2_VEGAS.LEV", "rio": "d2_RIO.LEV"}
CAR = 0x8009B0A4


def run(s):
    sys.path.insert(0, str(dt.CHI))
    import worldscale as ws, inputs
    from d2surface import Surface
    surf = Surface(inputs.path(LEVS[CITY]))
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what="start")
    s.poke32(0x8009681C, 1)
    out = {}
    for rq in RUNS:
        name, v = rq.split(":"); d2x, d2z, hdg, v0 = (float(t) for t in v.split(","))
        x1, z1 = ws.to_d1(int(d2x), int(d2z))
        h = math.radians(hdg)
        try:
            hs0 = sorted(round(hh * 1.32) for hh, _t in (surf.levels(int(d2x), int(d2z)) or [(0, 0)]))
            s.pose(int(x1), int(z1), h, y=hs0[-1] + 400, settle=1.0)     # just above the top floor there
        except _session.StepFailed as e:
            s.check("%s: pose" % name, False, str(e)[:80]); continue
        s.poke32(0x80097708, 0)
        if v0:
            s.poke32(CAR + 0x40, int(v0 * 4096 / 30 * math.sin(h)) & 0xFFFFFFFF)
            s.poke32(CAR + 0x48, int(v0 * 4096 / 30 * math.cos(h)) & 0xFFFFFFFF)
        rows, t0 = [], time.time()
        while time.time() - t0 < SECS:
            s.d.cmd("set_input", buttons="0x%04X" % (0xFFFF & ~(1 << _session.BTN["cross"])))
            s.poke32(0x80097708, 0)
            x, y, z = s.pos()
            m11 = s.word(CAR + 0xC) & 0xFFFF
            m11 = m11 - 0x10000 if m11 & 0x8000 else m11
            dx, dz = ws.to_d2(x, z)
            lv = surf.levels(dx, dz) or []
            hs = sorted(round(hh * 1.32) for hh, _t in lv)
            rows.append((round(time.time() - t0, 2), x, y, z, m11, dx, dz, hs))
            time.sleep(0.08)
        s.release()
        launch = [r for r in rows if r[0] > 0.6 and r[7] and all(r[2] - (hh + 164) > LAUNCH for hh in r[7])]
        out[name] = rows
        s.record("run", detail="%s: %d samples, ymax %d, launch samples %d, first %s" % (
            name, len(rows), max(r[2] for r in rows), len(launch), launch[:1]))
        s.check("%s: no launch above Driver 2's floor" % name, not launch, "%d samples > %d above every level" % (len(launch), LAUNCH))
        s.screenshot("end_%s" % name)
    (s.dir / "c387.json").write_text(json.dumps(out))
