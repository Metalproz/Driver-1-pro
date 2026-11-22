"""C377 (Infrastructure #110 11.11., found by c277_decks step 3): does the car stay on the Pro Miami decks when pushed against a
parapet? Per deck piece (PIECES = "x,z,yang,halfwidth;..." model space across = world (sin a, cos a); default: the 8 model-79 pieces
of sites A / B / C + 3 south freeway 315 instances) and side (+ / -): posed 1700 up on the piece centre (c277_decks' hop pose),
heading across, throttle for PUSH s; records max |lateral| and min y. Check: |lateral| < halfwidth + 150 and y > 1300 all the time.
Env: PUSH (4), PIECES, SIDES (+-)."""
import importlib.util, json, math, os, struct, time
from pathlib import Path
from runner import session as _session
os.environ.setdefault("PROBE", "d2 cities 49")
_spec = importlib.util.spec_from_file_location("c234_sweep_mod", str(Path(__file__).with_name("c234_sweep.py")))
sw = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(sw)
SESSION = dict(day="var_m49_chi_day.lev", night="var_m49_chi_night.lev", s4=True, dev_mode=True, env=_session.probe_env())
PUSH = float(os.environ.get("PUSH", "4"))
PIECES = [tuple(int(v) for v in q.split(",")) for q in os.environ.get("PIECES",
    "70559,158902,38,2000;60181,165849,38,2000;59338,250829,27,2000;70356,256705,27,2000;"
    "-70387,387512,13,2000;-73992,399467,13,2000;-77550,411350,13,2000;-81160,423310,13,2000;"
    "-29215,-129375,32,2000;20765,-129375,32,2000;58255,-129375,32,2000").split(";") if q]
SIDES = os.environ.get("SIDES", "+-")


def _surfaces():
    """(deck quads, ramp quads) of the ORIGINAL footprints (c277_decks_v1.bin +-2000, c343_decks_v2.json ramps +-1524)."""
    raw = open(dt_work("c277_decks_v1.bin"), "rb").read()
    n = struct.unpack_from("<I", raw, 4)[0]
    deck = [struct.unpack_from("<14i", raw, 8 + 56 * i) for i in range(n)]
    ramps = [dict(cs=[tuple(c) for c in q["corners"]], K=q["K"], top=q["h"][0]) for q in json.load(open(dt_work("c343_decks_v2.json")))["quads"]]
    return deck, ramps


def dt_work(name):
    return str(_session.dt.CHI / "work" / name)


def _inside(cs, x, z):
    cr = 0
    for k in range(4):
        (x0, z0), (x1, z1) = cs[k], cs[(k + 1) % 4]
        cr = (x1 - x0) * (z - z0) - (z1 - z0) * (x - x0)
        if cr < 0:
            return None
    return cr


def under_surface(deck, ramps, x, y, z):
    """the car (y = origin, street 164) more than 300 below the deck / ramp surface it stands over = fell through"""
    for q in ramps:
        cr = _inside(q["cs"], x, z)
        if cr is not None:
            return y < q["top"] + ((cr * q["K"]) >> 32) + 164 - 300
    for q in deck:
        if _inside([(q[4 + 2 * k], q[5 + 2 * k]) for k in range(4)], x, z) is not None:
            return y < -q[12] + 164 - 300
    return False


def run(s):
    global DECK, RAMPS
    DECK, RAMPS = _surfaces()
    s.menu("take_a_ride/miami"); s.wait_world(what="miami")
    s.poke32(0x8009681C, 1)
    res = []
    for (cx, cz, yang, hw) in PIECES:
        a = (yang & 63) * 2 * math.pi / 64
        ax, az = math.sin(a), math.cos(a)                 # model +z (across) in world
        for side in SIDES:
            sg = 1 if side == "+" else -1
            hd = math.atan2(sg * ax, sg * az)
            try:
                sw.walk_to(s, cx, cz)
                s._write_pose(cx, 1700, cz, hd); time.sleep(1.0); s.wait_world(what="pose")
                time.sleep(1.0); s._release_pose(); s.poke32(0x8009B220, 0)
            except _session.StepFailed as e:
                res.append(dict(piece=(cx, cz), side=side, fail=str(e)[:80])); continue
            time.sleep(1.0)
            y0 = s.pos()[1]
            s.record("words", detail="96880 %08x 96798 %08x 9681C %08x 974a4 %08x" % (s.word(0x80096880), s.word(0x80096798), s.word(0x8009681C), s.word(0x800974A4)))
            lat, ys = [], []
            def tick(q):
                p = q.pos(); lat.append(((p[0] - cx) * ax + (p[2] - cz) * az) * sg); ys.append(p[1]); sw.unsink(q)
            t0 = time.time()
            creep = os.environ.get("CREEP") == "1"           # throttle pulses: the car arrives at the parapet slowly
            trace = []
            while time.time() - t0 < PUSH:
                on = not creep or int((time.time() - t0) / 0.15) % 3 == 0
                s.d.cmd("set_input", buttons="0x%04X" % ((0xFFFF & ~(1 << _session.BTN["cross"])) if on else 0xFFFF))
                tick(s)
                pq = s.pos(); trace.append((round(time.time() - t0, 2), round(lat[-1]), ys[-1], pq[0], pq[2], s.word(0x8009B0A4 + 0x17C) & 0xFFFF))
                if os.environ.get("COLLIST") == "1":      # the player's scenery collision list (CheckScenaryCollisions raw)
                    n = s.word(0x800BC7A8); base = s.word(0x800974A4)
                    raw = s.ram(base, 4 * min(n, 300)) if 0 < n < 600 else b""
                    types = []
                    for k in range(len(raw) // 4):
                        po = struct.unpack_from("<I", raw, 4 * k)[0]
                        rec = s.ram(0x80000000 | (po & 0x1FFFFF), 16)
                        ox, oy, oz, _p, oyang, typ = struct.unpack("<iiiBBH", rec)
                        if typ in (72, 73, 74, 75, 78, 79, 315):
                            types.append((typ, ox, oz))
                    s.record("collist", detail="n %d deck objects %s" % (n, sorted(set(types))))
                time.sleep(0.05)
            s.release(); tick(s)
            # a fall counts only beside the piece (|along| <= 6000): deflected along the parapet the car may leave by an open end
            # or drive down a ramp (legit)
            ux, uz = math.cos(a), -math.sin(a)
            side_fall = [t for t in trace if under_surface(DECK, RAMPS, t[3], t[2], t[4])]   # below a deck / ramp it is over
            beside = [t for t in trace if abs((t[3] - cx) * ux + (t[4] - cz) * uz) <= 6000]
            ok = y0 > 1300 and max([t[1] for t in beside] or [0]) < hw + 150 and not side_fall
            r = dict(piece=(cx, cz, yang), side=side, y0=y0, max_lat=round(max(lat)), min_y=min(ys), ok=ok, trace=trace)
            res.append(r)
            s.check("piece (%d,%d) side %s holds" % (cx, cz, side), ok, "start y %d, max lateral %d, min y %d, samples below a deck / ramp it is over %d" % (y0, max(lat), min(ys), len(side_fall)))
            if not ok:
                s.screenshot("leak_%d_%d_%s" % (cx, cz, "p" if sg > 0 else "m"))
    (s.dir / "c377.json").write_text(json.dumps(res, indent=0))
