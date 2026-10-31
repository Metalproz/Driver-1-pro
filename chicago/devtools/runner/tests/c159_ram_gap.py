"""C159 (user 'd2 cities 9': the Havana mini stops with a gap before the car it rams): Take a Ride CITY (default havana),
NIGHT. Drives straight on (heading hold) for SECS (25) polling at ~30 ms; on every new player damage step (car +0x17C) it
takes the nearest AI car and measures the gap between the two DRAWN bodies along the line between them: centre distance
minus the bodies' support distances (model vertex extents of resident 0 / the car's model, at their headings). Also the
gap between the collision BOXES (PBX / PBZ + CBXT cz for the player, CBXT[model] / Driver 1 186 x 520 for the other).
Check: median body gap at contacts <= GAPMAX (60)."""
import math, os, struct, time

from runner.session import CARS, CAR_SIZE, AI_REC

CITY = os.environ.get("CITY", "havana")
NIGHT = os.environ.get("NIGHT", "0") == "1"
SECS = float(os.environ.get("SECS", "25"))
GAPMAX = float(os.environ.get("GAPMAX", "60"))
TRANSPOSE = os.environ.get("TRANSPOSE") == "1"
SESSION = dict(day="var_polish_chi10_day.lev", night="var_polish_chi10_night.lev", s4=True)


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def extents(s, model):
    fix = lambda w: w if w >= 0x9F000000 else w | 0x80000000
    mp = fix(s.word(0x800A1AB0 + 4 * model))
    nv = s.word(mp + 0xC) & 0xFFFF
    vp = fix(s.word(mp + 0x10))
    raw = s.ram(vp, 8 * nv)
    pts = [struct.unpack_from("<3h", raw, 8 * i) for i in range(nv)]
    return [(p[0], p[2]) for p in pts]


def support(pts, mat, d):
    """max over the body's (x, z) points of (R p) . d (car frame -> world with the car matrix rows m00 m02 / m20 m22)"""
    m00, m02, m20, m22 = mat
    best = -1e9
    for x, z in pts:
        if TRANSPOSE:
            wx = (m00 * x + m20 * z) / 4096.0; wz = (m02 * x + m22 * z) / 4096.0
        else:
            wx = (m00 * x + m02 * z) / 4096.0; wz = (m20 * x + m22 * z) / 4096.0
        best = max(best, wx * d[0] + wz * d[1])
    return best


def box_pts(hx, hz, cz):
    return [(sx * hx, cz + sz * hz) for sx in (-1, 1) for sz in (-1, 1)]


def run(s):
    s.menu("take_a_ride/%s%s" % (CITY, "/night" if NIGHT else "")); s.wait_world(what=CITY)
    time.sleep(1)
    body = {m: extents(s, m) for m in range(6) if s.word(0x800A1AB0 + 4 * m)}
    pbx, pbz = s.word(0x80093384), s.word(0x80093388)
    cbxt = struct.unpack("<24h", s.ram(0x80093770, 48))
    s.record("boxes", detail="PBX %d PBZ %d CBXT %s" % (pbx, pbz, [cbxt[4 * k:4 * k + 3] for k in range(6)]))
    h0 = s.car(0)[3]
    last_dmg = s.car(0)[4]
    hits = []; mins = []; aligned = []
    t0 = time.time(); stuck = rev = 0; lastp = s.pos()
    from runner.session import BTN
    while time.time() - t0 < SECS:
        raw = s.ram(CARS, CAR_SIZE * 23)
        def car(i):
            b = CAR_SIZE * i
            x, y, z = struct.unpack_from("<3i", raw, b + 0x18)
            m00, m02 = s16(struct.unpack_from("<H", raw, b + 4)[0]), s16(struct.unpack_from("<H", raw, b + 8)[0])
            m20, m22 = s16(struct.unpack_from("<H", raw, b + 0x10)[0]), s16(struct.unpack_from("<H", raw, b + 0x14)[0])
            return x, z, (m00, m02, m20, m22), raw[b + 2], struct.unpack_from("<H", raw, b + 0x17C)[0]
        px, pz, pm, _, dmg = car(0)
        for i in range(1, 23):                         # minimum gaps over every frame (robust against bounce / walls)
            x, z, m, model, _ = car(i)
            if (x, z) == (0, 0) or abs(x - px) + abs(z - pz) > 2500:
                continue
            dd = math.hypot(x - px, z - pz)
            if dd < 1:
                continue
            u = ((x - px) / dd, (z - pz) / dd)
            ob = box_pts(cbxt[4 * model], cbxt[4 * model + 1], cbxt[4 * model + 2]) if model < 5 and cbxt[4 * model] else box_pts(186, 520, 0)
            g1 = dd - support(box_pts(pbx, pbz, cbxt[2]), pm, u) - support(ob, m, (-u[0], -u[1]))
            g2 = dd - support(box_pts(186, 520, 0), pm, u) - support(box_pts(186, 520, 0), m, (-u[0], -u[1]))
            g3 = dd - support(body[0], pm, u) - support(body.get(model, body[0]), m, (-u[0], -u[1]))
            mins.append((round(g1), round(g2), round(g3), model))
            # aligned pairs only (no matrix convention needed): headings within 12 deg of 0 / 180, lateral offset < 120
            hp = struct.unpack_from("<i", raw, 0xF8)[0] & 4095
            ho = struct.unpack_from("<i", raw, CAR_SIZE * i + 0xF8)[0] & 4095
            fx, fz = math.sin(hp * math.pi / 2048), math.cos(hp * math.pi / 2048)
            along = (x - px) * fx + (z - pz) * fz; lat = abs(-(x - px) * fz + (z - pz) * fx)
            rel = (ho - hp) & 4095
            same = rel < 137 or rel > 4096 - 137; opp = abs(rel - 2048) < 137
            if lat < 120 and (same or opp) and along > 0:
                pts0 = body[0]; ptsm = body.get(model, body[0])
                pf = -min(zz for _, zz in pts0)                                   # player front (model faces -z)
                of = (-min(zz for _, zz in ptsm)) if opp else max(zz for _, zz in ptsm)   # other's front (head-on) / rear
                hzo, czo = (cbxt[4 * model + 1], cbxt[4 * model + 2]) if model < 5 and cbxt[4 * model] else (520, 0)
                bpf = pbz - cbxt[2]; bof = (hzo - czo) if opp else (hzo + czo)
                aligned.append((round(along - pf - of), round(along - bpf - bof), round(along), model, "opp" if opp else "same"))
        if dmg > last_dmg:
            best = None
            for i in range(1, 23):
                x, z, m, model, _ = car(i)
                if (x, z) == (0, 0):
                    continue
                d = math.hypot(x - px, z - pz)
                if best is None or d < best[0]:
                    best = (d, i, x, z, m, model)
            if best and best[0] < 2500:
                d, i, x, z, m, model = best
                u = ((x - px) / d, (z - pz) / d)
                gap = d - support(body[0], pm, u) - support(body.get(model, body[0]), m, (-u[0], -u[1]))
                ob = box_pts(cbxt[4 * model], cbxt[4 * model + 1], cbxt[4 * model + 2]) if model < 5 and cbxt[4 * model] else box_pts(186, 520, 0)
                bgap = d - support(box_pts(pbx, pbz, cbxt[2]), pm, u) - support(ob, m, (-u[0], -u[1]))
                d1gap = d - support(box_pts(186, 520, 0), pm, u) - support(box_pts(186, 520, 0), m, (-u[0], -u[1]))
                hits.append((round(gap), round(bgap), round(d1gap), round(d), model, dmg - last_dmg))
        last_dmg = dmg
        p = (px, 0, pz); spd = math.hypot(p[0] - lastp[0], p[2] - lastp[2]); lastp = p
        stuck = stuck + 1 if spd < 8 else 0
        mask = 0xFFFF & ~(1 << BTN["cross"])
        if rev:
            mask = 0xFFFF & ~(1 << BTN["square"]); rev -= 1
        elif stuck > 30:
            rev = 25; stuck = 0
        s.d.cmd("set_input", buttons="0x%04X" % mask)
        time.sleep(0.03)
    s.release()
    s.record("hits", detail="(body gap, box gap, D1-box gap, centre dist, model, dmg step): %s" % hits[:20])
    for k, name in enumerate(("our boxes", "Driver 1 boxes", "bodies")):
        v = sorted(mins, key=lambda r: r[k])[:3]
        s.record("min gap " + name, detail=str(v))
    s.record("aligned min", detail="(body gap, box gap, along, model, kind): %s" % sorted(aligned)[:6])
    gaps = sorted(h[0] for h in hits)
    med = gaps[len(gaps) // 2] if gaps else None
    s.record("median", detail="body gap median %s over %d contacts" % (med, len(gaps)))
    s.check("contacts seen", len(gaps) >= 1, str(len(gaps)))
    if gaps:
        s.check("median body gap at contact <= %d" % GAPMAX, med <= GAPMAX, str(med))
    s.check("alive", s.alive())
