"""C234 / C235 (Infrastructure #59, 07.11.): does Driver 1 traffic drive onto a lifting-bridge leaf? Chicago Take a Ride
starting next to bridge entry 1 (Driver 2 (-192973, -162304) = D1 x -97000, z -301340, as c235_bridge), every bridge held
fully raised (plugin test aid CHI_C235_HOLD=1300), the player car parked; for SECS (default 90) every 0.25 s every AI car
slot (1..22) is checked against every leaf rectangle (REDRIVER2 LiftingBridges[], the table of d1roads.LIFTING_BRIDGES,
+-1024 D2 across, in Driver 1 units). Counts: samples on a leaf, samples within 8000 of a leaf (traffic was there).
Level: DAY (Chicago day level in chicago/work), package = PROBE env + shell CHI_*."""
import os, struct, sys, time
from runner import session as _session
dt = _session.dt
os.environ.setdefault("CHI_C235", "1")
if os.environ.get("HOLD", "1300") != "none":            # C275: HOLD=none = the bridges' own cycle
    os.environ["CHI_C235_HOLD"] = os.environ.get("HOLD", "1300")
ENV = _session.probe_env()   # #332: was PROBE 'd2 cities 43' (retired: KeyError broke 'runner list'); newest probe unless PROBE is set
if "CHI_C235_HOLD" in os.environ:
    ENV["CHI_C235_HOLD"] = os.environ["CHI_C235_HOLD"]
SESSION = dict(day=os.environ.get("DAY", "var_polish_chi13_day.lev"), night=os.environ.get("NIGHTLEV", "var_polish_chi13_night.lev"),
               s4=True, dev_mode=True, env=ENV, start=(-192973, -162304))
SECS = float(os.environ.get("SECS", "90"))
sys.path.insert(0, str(dt.CHI))
from d1roads import LIFTING_BRIDGES, LEAF_HALF      # noqa: E402
SX, SZ = 157724, -87099                              # Chicago worldscale (driver_chicago.c C235_SX / C235_SZ)


def rects():
    out = []
    for (p0, p2), axis, crossings in LIFTING_BRIDGES:
        for c in crossings:
            if axis == 1:
                x0, x1, z0, z1 = p0, p2, c - LEAF_HALF, c + LEAF_HALF
            else:
                x0, x1, z0, z1 = c - LEAF_HALF, c + LEAF_HALF, p0, p2
            out.append((x0 * 1.32 + SX, x1 * 1.32 + SX, z0 * 1.32 + SZ, z1 * 1.32 + SZ))
    return out


def run(s):
    s.menu("take_a_ride/chicago/car=0")
    s.wait_world(what="start chicago")
    s.poke32(0x8009681C, 1)
    R = rects()
    on, near, samples, hits = 0, 0, 0, []
    pst = {"n": 0, "on": 0, "near": 0, "hits": []}
    t = time.time()
    while time.time() - t < SECS:
        for i in range(1, 23):
            x, y, z, h, dmg = s.car(i)
            if (x, y, z) == (0, 0, 0):
                continue
            samples += 1
            for (x0, x1, z0, z1) in R:
                if x0 <= x <= x1 and z0 <= z <= z1:
                    on += 1
                    if len(hits) < 10:
                        hits.append((i, x, y, z))
                    break
                if x0 - 8000 <= x <= x1 + 8000 and z0 - 8000 <= z <= z1 + 8000:
                    near += 1
                    break
        praw = s.ram(0x800BFA7C, 20 * 0x58)
        for k in range(20):
            if not struct.unpack_from("<I", praw, 0x58 * k + 0x3C)[0] & 0x10:
                continue
            x, y, z = struct.unpack_from("<3i", praw, 0x58 * k)
            pst["n"] += 1
            for (x0, x1, z0, z1) in R:
                if x0 <= x <= x1 and z0 <= z <= z1:
                    pst["on"] += 1
                    if len(pst["hits"]) < 10:
                        pst["hits"].append((k, x, z))
                    break
                if x0 - 8000 <= x <= x1 + 8000 and z0 - 8000 <= z <= z1 + 8000:
                    pst["near"] += 1
                    break
        time.sleep(0.25)
    s.record("traffic", detail="AI samples %d, near a leaf %d, ON a raised leaf %d %s" % (samples, near, on, hits))
    s.check("no traffic car on a raised leaf", on == 0, "%d samples on a leaf (%d near)" % (on, near))
    # C275 (Infrastructure #82): pedestrians too (Driver 1 ped slots 0x800BFA7C, 20 x 0x58, live = flags +0x3C & 0x10)
    s.record("peds", detail="ped samples %d, near a leaf %d, ON a leaf %d %s" % (pst["n"], pst["near"], pst["on"], pst["hits"]))
    s.check("no pedestrian on a leaf", pst["on"] == 0, "%d samples on a leaf (%d near)" % (pst["on"], pst["near"]))
