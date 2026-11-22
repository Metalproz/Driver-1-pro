"""C362 (Infrastructure #117, 11.11.): Driver 2's shadow quad of every car model of the 4 Driver 2 cities, for the plugin.

car_shadow.bin = b"CSH1", int32 4 (cities: 0 Chicago, 1 Havana, 2 Las Vegas, 3 Rio = polish_carpack CITIES ids),
int32 13 (Driver 2 models), then int16 [city][model][6] = (xmin, xmax, zmin, zmax) of cPoints[0..3] after FixCarCos
(REDRIVER2 handling.c SetShadowPoints / FixCarCos: z + delta.vz) x 1.32, in the car's physics frame (hd.where = Driver 1's
car matrix frame; the drawn model is turned 180 degrees in both games), then (C363) the car origin's rest height above the
road x 1.32 (wheelforces.c: rest compression 7456 / 520 = 14.34 -> -wheelDisp[0].vy - 0.34) and wheelSize x 1.32.
All zero = no such model / city input missing.
Read from the player's D2 discs at package time (never shipped as data of ours).

    python c362/carshadow.py [OUT]     -> writes OUT (default work/car_shadow.bin) and prints the table"""
from __future__ import annotations
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CHI = os.path.dirname(HERE); sys.path.insert(0, CHI); sys.path.insert(0, HERE)

S = 1.32
CITY_ORDER = ("chicago", "havana", "vegas", "rio")


def table() -> dict:
    """{(city id, model): (xmin, xmax, zmin, zmax, rest height, wheel size)} in Driver 1 units (where frame)."""
    import d2cars
    out = {}
    for cid, city in enumerate(CITY_ORDER):
        try:
            ms = d2cars.lcf_models(city)
        except Exception as e:          # an input not set up (that disc missing): the city's rows stay zero
            print("C362 car_shadow: %s skipped (%s)" % (city, e))
            continue
        for m, md in ms.items():
            x0, x1, z0, z1 = d2cars.shadow_d2(md)
            out[(cid, m)] = tuple(int(round(v * S)) for v in (x0, x1, z0, z1, -md["wheels"][0][1] - 0.34, md["wheelSize"]))
    return out


def blob() -> bytes:
    t = table()
    b = struct.pack("<4s2i", b"CSH1", 4, 13)
    for cid in range(4):
        for m in range(13):
            b += struct.pack("<6h", *t.get((cid, m), (0, 0, 0, 0, 0, 0)))
    return b


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(CHI, "work", "car_shadow.bin")
    b = blob()
    open(out, "wb").write(b)
    for (cid, m), r in sorted(table().items()):
        print(CITY_ORDER[cid], m, r)
    print(out, len(b))
