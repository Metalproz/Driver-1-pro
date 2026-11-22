"""C362 / C363 (Infrastructure #117, 11.11.): Driver 2's per-model car geometry straight from the player's D2 data
(LCF CAR_COSMETICS + LEV lump 28), with REDRIVER2's own formulas, x 1.32 (polish_cars.SCALE), in the car frame
Driver 2 draws in (origin = hd.where; Driver 1 origin = the same point since polish_cars.cog_shift moves the body by cog).

    python c362/d2cars.py            -> table of every model of the 4 cities

shadow (handling.c SetShadowPoints): cPoints[0..3] after FixCarCos (z + delta.vz), MapHeight under each.
wheels (cars.c DrawCarWheels): x = +-17 - wheelDisp.vx (wheels 0/1 +), z = -(wheelDisp.vz + delta.vz)... see wheel_d2().
body: clean model vertices + cog (DrawCarObject: where + R cog)."""
from __future__ import annotations
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CHI = os.path.dirname(HERE); sys.path.insert(0, CHI)
S = 1.32
CITIES = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}


def _inputs():
    import inputs
    return inputs


def lcf_models(city: str) -> dict:
    """D2 model -> dict(cpoints, colbox, cog (FixCarCos'd), dz, wheels, wheelSize) in D2 units."""
    inp = _inputs()
    lcf = open(inp.path("d2_%s.LCF" % CITIES[city]), "rb").read()
    offs = struct.unpack_from("<13i", lcf, 0)
    out = {}
    for m, o in enumerate(offs):
        if not (0 < o < len(lcf)):
            continue
        w = [struct.unpack_from("<4h", lcf, o + 72 + 8 * i) for i in range(4)]
        dz = -int((w[0][2] + w[1][2] - 14) / 2)            # FixCarCos delta.vz (C division)
        cp = [struct.unpack_from("<3h", lcf, o + 116 + 8 * i) for i in range(12)]
        cog = struct.unpack_from("<3h", lcf, o + 220)
        out[m] = dict(cpoints=[(x, y, z + dz) for x, y, z in cp], colbox=struct.unpack_from("<3h", lcf, o + 212),
                      cog=(cog[0], cog[1], cog[2] - dz), dz=dz, wheels=w, wheelSize=struct.unpack_from("<h", lcf, o + 114)[0],
                      police=struct.unpack_from("<3h", lcf, o + 40))
    return out


def lev_bodies(city: str, night=False) -> dict:
    """D2 model -> clean / low model vertices (D2 units, model frame) from the D2 LEV lump 28."""
    inp = _inputs()
    from levfile import Lev
    import polish_cars as pc
    lev = Lev.parse(open(inp.path("d2_%s%s" % (CITIES[city], "_night.lev" if night else ".LEV")), "rb").read())
    cm = lev.loadtime.get(28).data
    ents = pc._entries(cm)
    out = {}
    for m in range(13):
        row = []
        for k in range(3):
            if ents[m][k] == -1:
                row.append(None); continue
            d = pc._model_bytes(cm, ents[m][k])
            nv, vo = struct.unpack_from("<h", d, 12)[0], struct.unpack_from("<i", d, 16)[0]
            row.append([struct.unpack_from("<3h", d, vo + 8 * i) for i in range(nv) if vo + 8 * i + 6 <= len(d)])
        out[m] = row
    return out


def rect(pts):
    xs = [p[0] for p in pts]; zs = [p[2] if len(p) > 2 else p[1] for p in pts]
    return (min(xs), max(xs), min(zs), max(zs))


def shadow_d2(md):
    """Driver 2's shadow quad of model md (D2 units, car frame): (xmin, xmax, zmin, zmax) of cPoints[0..3]."""
    return rect(md["cpoints"][:4])


def body_d2(md, verts):
    """Driver 2's drawn body box (car frame) = vertices + cog."""
    cx, cy, cz = md["cog"]
    return rect([(x + cx, y + cy, z + cz) for x, y, z in verts])


def wheel_d2(md, i):
    """Driver 2 wheel i centre in the car frame (D2 units; y = below origin positive, at rest: compression 14.3 ~ 14)."""
    vx, vy, vz, _ = md["wheels"][i]
    sg = 1 if i < 2 else -1
    return (sg * 17 - vx, -md["wheelSize"] - vy + 14 - 14, -(vz + md["dz"]))


if __name__ == "__main__":
    for city in CITIES:
        try:
            ms, bodies = lcf_models(city), lev_bodies(city)
        except Exception as e:                              # pragma: no cover
            print(city, "skip", e); continue
        print("==", city)
        for m, md in ms.items():
            if bodies.get(m, [None])[0] is None:
                continue
            sx0, sx1, sz0, sz1 = shadow_d2(md)
            bx0, bx1, bz0, bz1 = body_d2(md, bodies[m][0])
            print("m%-2d shadow x %5d..%-5d z %5d..%-5d (%3d x %4d)  body x %5d..%-5d z %5d..%-5d (%3d x %4d)  cog %s dz %d wsz %d"
                  % (m, sx0, sx1, sz0, sz1, sx1 - sx0, sz1 - sz0, bx0, bx1, bz0, bz1, bx1 - bx0, bz1 - bz0, md["cog"], md["dz"], md["wheelSize"]))
