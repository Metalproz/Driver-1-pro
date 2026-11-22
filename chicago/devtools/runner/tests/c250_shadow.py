"""C250 car shadow on a tipped car (Infrastructure #64 08.11., user probe 44: 'when the car sits on its nose the shadow renders
weirdly on the road'). Take a Ride CITY (default chicago: the player's D2 shadow is stretched by player_shadow), then the
car's orientation quaternion (car +0x30, x / y / z / w x 4096) is held at PITCH degrees nose-down about its own x axis
(+ ROLL about z) for HOLD seconds; the physics corners (car +0x88.., ground points of the rotated body corners) and SHD
(0x80093480) are read: the drawn quad = corners + SHD. Check (CHI_C250=1): the quad is the ground projection of the D2-sized
body box (half length hl x |cos pitch|, half width hw) within 20 % (non-atomic reads of a tumbling car), never wider / longer than the upright quad. Shots:
upright, tipped. Compare with CHI_C250=0 (the old stretch)."""
import os, math, struct, time

_E = os.environ
SESSION = dict(day=_E.get("DAY44", "var_infra59_chi16_day.lev"), night=_E.get("NIGHT44", "var_infra59_chi16_night.lev"), s4=True)
P0 = 0x8009B0A4


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def quad(s):
    pts = [struct.unpack_from("<3i", s.ram(P0 + 0x88 + 0x10 * k, 12)) for k in range(4)]
    shd = [s.word(0x80093480 + 4 * k) for k in range(4)]
    q = [(p[0] + s16(d & 0xFFFF), p[2] + s16(d >> 16)) for p, d in zip(pts, shd)]
    cx, cz = sum(p[0] for p in q) / 4, sum(p[1] for p in q) / 4
    a = math.hypot((q[0][0] + q[1][0]) / 2 - cx, (q[0][1] + q[1][1]) / 2 - cz)   # P0 P1 side: the length axis
    b = math.hypot((q[0][0] + q[2][0]) / 2 - cx, (q[0][1] + q[2][1]) / 2 - cz)
    pc = [(p[0], p[2]) for p in pts]
    pa = math.hypot((pc[0][0] + pc[1][0]) / 2 - sum(p[0] for p in pc) / 4, (pc[0][1] + pc[1][1]) / 2 - sum(p[1] for p in pc) / 4)
    return a, b, pa, max(abs(p[0] - cx) for p in q), max(abs(p[1] - cz) for p in q)


def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def run(s):
    city = _E.get("CITY", "chicago")
    s.menu("take_a_ride/%s" % city)
    s.wait_world(what="start")
    time.sleep(2)
    a0, b0, pa0, ex0, ez0 = quad(s)
    s.record("upright", detail="shadow half %.0f x %.0f (corners half length %.0f)" % (a0, b0, pa0))
    s.screenshot("upright")
    q0 = [struct.unpack_from("<i", s.ram(P0 + 0x30 + 4 * k, 4))[0] / 4096.0 for k in range(4)]
    pitch = math.radians(float(_E.get("PITCH", "70"))); roll = math.radians(float(_E.get("ROLL", "0")))
    qp = (math.sin(pitch / 2), 0.0, 0.0, math.cos(pitch / 2))
    qr = (0.0, 0.0, math.sin(roll / 2), math.cos(roll / 2))
    qt = qmul(qmul(tuple(q0), qp), qr)
    want = [int(round(v * 4096)) & 0xFFFFFFFF for v in qt]
    t0 = time.time(); worst = (0, 0); shot = None; rows = []
    while time.time() - t0 < float(_E.get("HOLD", "3")):
        for k in range(4):
            s.poke32(P0 + 0x30 + 4 * k, want[k])
        for k in range(3):
            s.poke32(P0 + 0x4C + 4 * k, 0)                  # no spin
        a, b, pa, ex, ez = quad(s)
        rows.append((a, b, pa))
        if time.time() - t0 > 1.2 and shot is None:
            shot = s.screenshot("tipped")
            s.record("tipped", detail="shadow half %.0f x %.0f, corners half length %.0f (upright %.0f), extent %.0f / %.0f"
                     % (a, b, pa, pa0, ex, ez))
        worst = max(worst, (a, b))
        time.sleep(0.05)
    late = rows[len(rows) // 3:]
    amax = max(r[0] for r in late); bmax = max(r[1] for r in late)
    ratio = [r[0] / max(r[2], 1) for r in late]
    s.record("tipped summary", detail="shadow half length max %.0f (upright %.0f), half width max %.0f (upright %.0f), "
             "shadow / corner length ratio %.2f..%.2f (upright %.2f)" % (amax, a0, bmax, b0, min(ratio), max(ratio), a0 / max(pa0, 1)))
    if _E.get("CHI_C250") == "1":
        # the 4 corners are read one by one from a tumbling car (non-atomic): 20 % slack
        s.check("tipped shadow not longer / wider than upright (+20 %)", amax <= a0 * 1.2 and bmax <= b0 * 1.2,
                "%.0f / %.0f vs %.0f / %.0f" % (amax, bmax, a0, b0))
        s.check("tipped shadow = the body projection (length ratio kept within 20 %)",
                all(abs(r - a0 / max(pa0, 1)) <= 0.2 * a0 / max(pa0, 1) for r in ratio if r > 0), "%s" % ["%.2f" % r for r in ratio[:8]])
    s.check("alive", s.alive())
