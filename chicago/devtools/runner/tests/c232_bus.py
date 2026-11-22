"""C232 (user 07.11., probe 43: "there is a bus without collision hitbox", Rio snapshot 160214: the player's car inside
the side of the Rio bus = the city's special, car model 5): side rams on the special. Take a Ride CITY (default rio),
Invincibility on; wait for a model-5 car on the road, pose the player SIDE units beside it at ALONG units along its axis
(ALONGS="0,600,-700": middle / front half / rear half), facing it, and hold throttle HOLD s. Every tick the player's
position in the bus's frame (x across, z along, from the bus matrix columns 0 / 2) is logged; penetration = (bus half x SPBX +
player half length PBZ, head-on) - |x| while |z - SPBO| < SPBZ. A working box stops the player at ~0 penetration (Driver 1's push-out
leaves < ~150); a missing one lets it drive through (x crosses 0). Results in bus.json."""
import json, math, os, struct, time
from runner import session as _session
dt = _session.dt

CITY = os.environ.get("CITY", "rio")
SIDE = int(os.environ.get("SIDE", "1400"))
HOLD = float(os.environ.get("HOLD", "2.5"))
ALONGS = [int(a) for a in os.environ.get("ALONGS", "0,600,-700").split(",")]
_PENV = _session.probe_env(default_newest=False) if os.environ.get("PROBE") else {}
SESSION = dict(day="var_polish_chi13_day.lev", night="var_polish_chi13_night.lev", s4=True, dev_mode=True, env=_PENV)
INV, CARS, SZ = 0x8009681C, 0x8009B0A4, 0x18C


def h16(s, a):
    return struct.unpack("<h", s.ram(a, 2))[0]


def frame(s, i):
    raw = s.ram(CARS + i * SZ, 0x40)
    m = struct.unpack_from("<9h", raw, 4)
    return m, struct.unpack_from("<3i", raw, 0x18)


def run(s):
    s.menu("take_a_ride/%s" % CITY); s.wait_world(what=CITY)
    s.poke32(INV, 1)
    res = []
    contacts, tries = 0, 0
    want = int(os.environ.get("CONTACTS", "3"))
    while contacts < want and tries < int(os.environ.get("TRIES", "10")):
        along = ALONGS[tries % len(ALONGS)]; tries += 1
        s.wait_for(lambda: s.find_model(5) is not None, 240, "a special (model 5) on the road")
        bi = s.find_model(5)
        m, (bx, by, bz) = frame(s, bi)
        # bus axes in world x / z: along = column 2 (m02, m22) = the heading Session.car uses, across = column 0 (m00, m20)
        ax, az = m[0] / 4096.0, m[6] / 4096.0
        lx, lz = m[2] / 4096.0, m[8] / 4096.0
        px, pz = bx + ax * SIDE + lx * along, bz + az * SIDE + lz * along
        s.pose(int(px), int(pz), math.atan2(bx + lx * along - px, bz + lz * along - pz), settle=0.0, ground=False)
        m, (bx, by, bz) = frame(s, bi)                    # the bus moved during the pose: aim again from its new place
        ax, az, lx, lz = m[0] / 4096.0, m[6] / 4096.0, m[2] / 4096.0, m[8] / 4096.0
        s._write_pose(int(bx + ax * SIDE + lx * along), s.pos()[1], int(bz + az * SIDE + lz * along),
                      math.atan2(-ax, -az)); time.sleep(0.3); s._release_pose()
        spbx, spbz, spbo = h16(s, 0x800933AC), h16(s, 0x800933B0), h16(s, 0x800933B4)
        pbx = h16(s, 0x80093384)
        rows = []
        s.hold("cross"); t = time.time()
        while time.time() - t < HOLD:
            m, (bx, by, bz) = frame(s, bi)
            _, (qx, qy, qz) = frame(s, 0)
            dx, dz = qx - bx, qz - bz
            x = (dx * m[0] + dz * m[6]) / 4096.0; z = (dx * m[2] + dz * m[8]) / 4096.0
            rows.append((round(x), round(z)))
            time.sleep(0.05)
        s.release()
        inside = [r for r in rows if abs(r[1] - spbo) < spbz]
        pbz = h16(s, 0x80093388)                          # head-on into the side: the player's half LENGTH meets the bus
        pen = max([(spbx + pbz) - abs(x) for x, z in inside] or [None]) if inside else None
        crossed = any(x * rows[0][0] < 0 and abs(z - spbo) < spbz for x, z in rows)   # through the body, not past its end
        r = {"along": along, "box": [spbx, spbz, spbo], "pbx": pbx, "min_abs_x": min(abs(x) for x, _ in rows),
             "max_pen": pen, "crossed": crossed, "n": len(rows), "rows": rows,
             "yh": list(struct.unpack("<8h", s.ram(0x80093980, 16)))}
        r["contact"] = bool(inside) and min(abs(x) for x, _ in inside) < spbx + pbz + 60
        res.append(r)
        if not r["contact"]:
            s.record("ram", detail="no contact: " + json.dumps(r)); continue
        contacts += 1
        s.record("ram", ok=not crossed and (pen is None or pen < 250), detail=json.dumps(r))
        s.screenshot("ram_%d_%d" % (tries, along))
        s.check("side ram %d (along %d) stopped by the box" % (tries, along), not crossed and (pen is None or pen < 250), json.dumps(r))
    (s.dir / "bus.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    s.check("%d contacts" % want, contacts >= want, "%d contacts in %d tries" % (contacts, tries))
