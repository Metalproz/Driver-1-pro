"""C362 / C363 (Infrastructure #117, 11.11.): per-model audit of the converted D2 cars vs Driver 2 (offline, level data).

    python c362/audit.py [TAG=m48] [--night]

For every Driver 2 city level work/var_<TAG>_<city>_day.lev (+ sidecars) and every car model the city draws (AI resident
models 1-5 = slots 0-4, the specials of .spc.bin, the player choices 0-3 = slots 5-8):
- shadow: what the plugin draws today (traffic: Driver 1's 370 x 1040 corner quad; special: .sps sizes; player: .pps sizes;
  all centred on the car origin) vs Driver 2's (handling.c SetShadowPoints: cPoints[0..3] after FixCarCos, in the hd.where
  frame = the model frame turned 180 degrees: UpdateCarDrawMatrix negates x / z) x 1.32;
- wheels: our cosmetics row (Driver 1 DrawCarWheels: x = +-25 - vx, z = -vz; centre R above the road with WDY = 70 - R) vs
  Driver 2's DrawCarWheels (x = +-17 - vx, z = -(vz + dz); centre wheelSize above the road) x 1.32, and both against the body
  (our lump 28 model vs Driver 2's vertices + cog): arch fit (wheel z vs body length), clearance.
All in Driver 1 units, model frame (Driver 1 draw convention)."""
from __future__ import annotations
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CHI = os.path.dirname(HERE); sys.path.insert(0, CHI); sys.path.insert(0, HERE)
import d2cars
S = 1.32
CITY_TAG = {"chicago": "chi", "havana": "hav", "vegas": "vegas", "rio": "rio"}


def verts(model: bytes):
    nv, vo = struct.unpack_from("<h", model, 12)[0], struct.unpack_from("<i", model, 16)[0]
    return [struct.unpack_from("<3h", model, vo + 8 * i) for i in range(nv) if vo + 8 * i + 6 <= len(model)]


def lump28_models(lev_path):
    from levfile import Lev
    cm = Lev.parse(open(lev_path, "rb").read()).loadtime.get(28).data
    base = 4 + 13 * 12
    out = {}
    for d1 in range(13):
        off = struct.unpack_from("<3i", cm, 4 + 12 * d1)[0]
        if off == -1:
            continue
        size = struct.unpack_from("<i", cm, base + off)[0]
        out[d1] = verts(cm[base + off + 4: base + off + 4 + size])
    return out


def specials(path):
    if not os.path.exists(path):
        return {}
    b = open(path, "rb").read()
    magic, n = struct.unpack_from("<2i", b, 0)
    slot = magic != 0x31435053
    p = 28 + (32 if slot else 0)
    blk = struct.unpack_from("<i", b, 28 + 28)[0] if slot else 0
    out = {}
    pad = lambda x: x + (-x) % 4
    for _ in range(n):
        m, mask, lc, ld, ll, wheel, bx, bzw = struct.unpack_from("<7iI", b, p)
        cos = b[p + 32: p + 132]
        q = p + 32 + 100 + 720
        out[m] = dict(cos=cos, wheel=wheel, verts=verts(b[q:q + lc]) if lc else [])
        p = q + pad(lc) + pad(ld) + pad(ll) + blk
    return out


def rows(b, k):
    r = b[100 * k: 100 * k + 100]
    return [struct.unpack_from("<4h", r, 64 + 8 * i) for i in range(4)]


def box(pts):
    return (min(p[0] for p in pts), max(p[0] for p in pts), min(p[2] for p in pts), max(p[2] for p in pts),
            max(p[1] for p in pts))


def sizes(path, magic, stride):
    if not os.path.exists(path):
        return {}
    b = open(path, "rb").read()
    q = struct.unpack_from("<%di" % (len(b) // 4), b)
    out = {}
    if q[0] != magic:
        return out
    for k in range(q[1]):
        e = q[2 + stride * k: 2 + stride * k + stride]
        xs = [e[1 + 2 * c] for c in range(4)]
        zs = [e[2 + 2 * c] for c in range(4)]
        out[k] = (e[0], (max(xs) - min(xs)) / 2.0, (max(zs) - min(zs)) / 2.0)
    return out


def cbx_rows(lev):
    out = {}
    if os.path.exists(lev + ".cbx.bin"):
        b = open(lev + ".cbx.bin", "rb").read()
        n = struct.unpack_from("<i", b, 8)[0]
        for k in range(n):
            r = struct.unpack_from("<7h", b, 12 + 14 * k)
            out[(r[0], r[1])] = r
    return out


def cars_of(city, lev):
    """(role, d1 slot, d2 model, wheel rows, R, our verts, current shadow (hl, hw)) of every model the level draws."""
    ours = lump28_models(lev)
    cos = open(lev + ".cos.bin", "rb").read()
    whl = struct.unpack_from("<%dh" % (os.path.getsize(lev + ".whl.bin") // 2), open(lev + ".whl.bin", "rb").read())
    spc = specials(lev + ".spc.bin")
    pps = sizes(lev + ".pps.bin", 0x31535050, 12)
    sps = {v[0]: v for v in sizes(lev + ".sps.bin", 0x31535053, 9).values()}
    cbx = cbx_rows(lev)
    cars = []
    for s in range(5):
        r = cbx.get((0, s + 1))
        if not r or s not in ours:
            continue
        role = "cop" if s == 0 else ("special-default" if s == 4 else "civ%d" % s)
        cars.append((role, s, r[2], rows(cos, 5 + s), whl[4 + s], ours[s], (520, 185)))
    for m, sp in spc.items():
        v = sps.get(m)
        cars.append(("special", 4, m, [struct.unpack_from("<4h", sp["cos"], 64 + 8 * i) for i in range(4)], sp["wheel"],
                     sp["verts"], (v[2], v[1]) if v else (520, 185)))
    for c in range(4):
        r = cbx.get((1, c))
        if not r or 5 + c not in ours:
            continue
        p = pps.get(c)
        cars.append(("player%d" % c, 5 + c, r[2], rows(cos, c), whl[c], ours[5 + c], (p[2], p[1]) if p else (520, 185)))
    return cars


def d2_shadow_model_frame(d):
    sx0, sx1, sz0, sz1 = d2cars.shadow_d2(d)
    return (-sx1 * S, -sx0 * S, -sz1 * S, -sz0 * S)          # where frame -> model frame (x, z negated)


def audit(city, tod="day", tag="m48"):
    lev = os.path.join(CHI, "work", "var_%s_%s_%s.lev" % (tag, CITY_TAG[city], tod))
    md = d2cars.lcf_models(city)
    d2b = d2cars.lev_bodies(city, tod == "night")
    out = []
    for role, s, m, wr, R, ov, (shl, shw) in cars_of(city, lev):
        d = md[m]
        t_sh = d2_shadow_model_frame(d)
        cx, cy, cz = d["cog"]
        b2 = box([((x + cx) * S, (y + cy) * S, (z + cz) * S) for x, y, z in d2b[m][0]])
        b1 = box(ov)
        w2 = [(((1 if i < 2 else -1) * 17 - d["wheels"][i][0]) * S, -(d["wheels"][i][2] + d["dz"]) * S) for i in range(4)]
        w1 = [((1 if i < 2 else -1) * 25 - wr[i][0], -wr[i][2]) for i in range(4)]
        R2 = d["wheelSize"] * S
        clear2 = (-d["wheels"][0][1] - 0.34 - cy - max(v[1] for v in d2b[m][0])) * S
        clear1 = -wr[0][1] - 1 - b1[4]
        dw = max(max(abs(a[0] - b[0]), abs(a[1] - b[1])) for a, b in zip(w1, w2))
        dbody = max(abs(a - b) for a, b in zip(b1[:4], b2[:4]))
        sh_now = (-shw, shw, -shl, shl)
        sh_err = max(abs(a - b) for a, b in zip(sh_now, t_sh))
        out.append(dict(city=city, tod=tod, role=role, slot=s, d2=m, R1=R, R2=round(R2, 1), dw=round(dw, 1),
                        dbody=round(dbody, 1), clear1=round(clear1, 1), clear2=round(clear2, 1),
                        body1=b1[:4], body2=tuple(round(v) for v in b2[:4]),
                        sh_now=tuple(round(v) for v in sh_now), sh_d2=tuple(round(v) for v in t_sh), sh_err=round(sh_err),
                        w1=[tuple(round(v) for v in w) for w in w1], w2=[tuple(round(v) for v in w) for w in w2]))
    return out


if __name__ == "__main__":
    tag = next((a.split("=")[1] for a in sys.argv[1:] if a.startswith("TAG=")), "m48")
    tods = ["night"] if "--night" in sys.argv else ["day"]
    for city in CITY_TAG:
        for tod in tods:
            for r in audit(city, tod, tag):
                print("%-7s %-15s s%d d2m%-2d R %3d/%5.1f wheel dxz %5.1f body d %5.1f clear %5.1f/%5.1f | shadow now %s D2 %s err %d"
                      % (r["city"], r["role"], r["slot"], r["d2"], r["R1"], r["R2"], r["dw"], r["dbody"], r["clear1"], r["clear2"],
                         r["sh_now"], r["sh_d2"], r["sh_err"]))
