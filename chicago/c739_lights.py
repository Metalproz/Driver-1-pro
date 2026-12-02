"""C739 (#278): rear-lamp depth fix for Driver 2 car rows, switch CHI_C739=1 (default OFF). Not wired into shared code.

Cause (offline, devtest/infra278/c739/analyse.py): Driver 1 draws brake / tail / rear-indicator / reverse glows at the
row point as stored (exe 0x80043D0C AddBrakeLight, 0x800439E4 AddIndicatorLight, 0x8004388C AddReverseLight, night tails
0x80046234: p, mirror x -> -x, no offsets). Our rows = round(1.32 * LCF point) + the body's own shift (LIGHTCOG), so
relative to the body they equal Driver 2's drawn points (REDRIVER2 cosmetic.c: point + cog, body at cog + v). The
Havana flatbed (D2 model 8) carries Driver 2's own z = 436 for brake / 426 for backInd: the bed end (441), 70 D2 units
behind its lamp lenses (z 366) -> the glow hangs in the air under the bed end, 86 / 72 D1 units behind the lamps.
Same Driver-2-data flaw, smaller, on the Chicago fire engine, both buses' reverse / brake points, a few cars.

Fix: z of slots 2 (backInd), 3 (brakeLight = day brake + night tail), 4 (revLight) moved onto the lamp lens surface
+ 6 (Driver 1's own convention, cf. #265 C715) where the row point floats > 20 units behind the visible rear surface or
sits > 14 units inside the body (texture-mapped rear view of each pack, infra265 rear.py). x / y stay Driver 2's.
DZ values are deltas in Driver 1 units; body and lights carry the same shift, so they hold for every ride / wheel-road
variant (measured with the probe-67 env: LIGHTCOG + RIDEEXACT + WHEELROAD + SPCRIDE=d2wheel, scale 1.32).

Hook (polish_cosmetics.d1_row, last line):      return c739_fix.fix_row(d2, bytes(out) + tail)
fix_row is a no-op unless CHI_C739=1, the scale is 1.32 and the model is identified (city LCF + exact light match).
"""
import os
import struct

SLOT_NAME = {2: "backInd", 3: "brake/tail", 4: "rev"}
# (D2 city, D2 model) -> {row slot: dz (D1 units)}
DZ = {
    ("CHICAGO", 0): {2: 23},                     # police car: backInd 17 inside the boot panel
    ("CHICAGO", 1): {4: 21},                     # 442: rev 15 inside
    ("CHICAGO", 8): {2: -27, 3: -33, 4: -35},    # fire engine: all three 33-41 behind the rear step face
    ("CHICAGO", 10): {2: 23},                    # school bus: backInd 17 inside
    ("HAVANA", 0): {2: 32},                      # police car: backInd 26 inside
    ("HAVANA", 8): {2: -72, 3: -86},             # Loadstar flatbed (C739): brake / backInd 92 / 78 behind the lamps
    ("HAVANA", 10): {3: -22, 4: -25},            # TDH bus: 28 / 31 behind
    ("RIO", 3): {2: -15},                        # 450SL: backInd 21 behind
    ("RIO", 4): {3: -22},                        # Dodge Ram: brake 28 behind
    ("RIO", 8): {4: -33},                        # Flxible bus: rev 39 behind
    ("VEGAS", 11): {4: -17},                     # K5 Blazer: rev 23 behind
    ("VEGAS", 12): {4: -18},                     # Ranchero: rev 24 behind
}
_ID = {}


def on() -> bool:
    return os.environ.get("CHI_C739", "") == "1"


def _cities():
    try:
        from cityprofile import P
        first = os.path.basename(P.lcf).upper().replace("D2_", "").replace(".LCF", "")
    except Exception:
        first = None
    return [first] + [c for c in ("CHICAGO", "HAVANA", "VEGAS", "RIO") if c != first] if first else \
        ["CHICAGO", "HAVANA", "VEGAS", "RIO"]


def identify(d2: dict):
    """(city, model) whose LCF lights equal d2['lights'] (current city first); None if not unique in that city."""
    key = tuple(tuple(v) for v in d2["lights"])
    if key in _ID:
        return _ID[key]
    import inputs, polish_cosmetics as pcs
    hit = None
    for city in _cities():
        ms = [m for m, d in pcs.d2_models(inputs.read("d2_%s.LCF" % city)).items()
              if tuple(tuple(v) for v in d["lights"]) == key]
        if len(ms) == 1:
            hit = (city, ms[0])
            break
    _ID[key] = hit
    return hit


def fix_row(d2: dict, row: bytes, f: float = None) -> bytes:
    """row = a 100-byte Driver 1 cosmetics row built by polish_cosmetics.d1_row from d2; returns it with DZ applied."""
    if not on():
        return row
    if f is None:
        import polish_cosmetics as pcs
        f = pcs.scale()
    if abs(f - 1.32) > 1e-6:
        return row
    who = identify(d2)
    if not who or who not in DZ:
        return row
    b = bytearray(row)
    for slot, dz in DZ[who].items():
        z = struct.unpack_from("<h", b, 8 * slot + 4)[0]
        struct.pack_into("<h", b, 8 * slot + 4, max(-32768, min(32767, z + dz)))
    return bytes(b)


if __name__ == "__main__":
    # before -> after with the probe-67 rows (pack COSR = the level / pack rows of that env)
    import sys, glob
    sys.path.insert(0, "D:/recomps/Apps/Driver-DriverRecompiled/devtest/infra265/tools")
    from rear import chunks
    PK = "D:/recomps/Apps/Driver-DriverRecompiled/driver_personal/chicago/work/var_infra251_carpacks/"
    for (city, m), dz in sorted(DZ.items()):
        cos = chunks(open(PK + "d2_%s_m%02d.cpk" % (city.lower(), m), "rb").read())["COSR"]
        for slot in sorted(dz):
            p = struct.unpack_from("<3h", cos, 8 * slot)
            print("%-7s m%-2d %-10s %-16s -> %s" % (city, m, SLOT_NAME[slot], p, (p[0], p[1], p[2] + dz[slot])))
