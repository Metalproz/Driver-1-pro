"""C210 (user Q93 = B, factor 1.11; design/C210_CAR_SCALE.md): a car pack scaled for the other game's world.

Driver 2 cars are built at the world scale 1.32 (Driver 1's 350-region cap), but each original game sizes its cars to its own
world (Driver 1 ~1.465 x Driver 2): a Driver 2 car in a Driver 1 map looks ~11 % too small, a Driver 1 car in a Driver 2 map
~10 % too big. CHI_C210=1 (build_package car_packs_assets): every pack gets a twin <stem>_x.cpk scaled by F (Driver 2 car,
for the Driver 1 maps) or 1 / F (Driver 1 car, for the Driver 2 maps); the plugin loads the twin when the car goes to the
other game's map. The twin is a uniform scale of the whole car about its origin, with the ride height scaled too (so the
scaled body still stands on the road):
- MCLN / MDMG / MLOW: vertices + bounding sphere (normals and polygons unchanged)
- COSR: the 8 light / exhaust / smoke points x f; the 4 wheels x / z x f, wheelDisp.y so that the ride height (-vy - 1, the
  origin's height over the road) scales by f; the tail (+96: thrust) unchanged
- WHEL: tyre radius x f (the plugin's C144 offset keeps the tyre on the road)
- CBOX: car box x / z, cog z shift, wall box x f; +8 (colBox.vy, the C163 camera) x f too (C210 audit, Infrastructure #33:
  Driver 2 picks the chase camera's distance / height per car from colBox z AND y, so a bigger / smaller car frames like a
  native one; regular cars stay inside C163's 0.85..1.15 band = Driver 1's camera exactly)
- SHDW: the 4 shadow corners, box x / z and the length ratio x f
- everything else (textures, damage rows, sounds, handling HNDL, INFO) unchanged
A uniform transform of the finished pack = the same numbers the builder would give with SCALE x f except rounding (and the
constant 34 clearance, which scales here with the car). PS1 (M8): the twins are ordinary pack files on the disc.
"""
from __future__ import annotations

import struct

F = 1.11


def _r(v: float) -> int:
    return max(-32768, min(32767, int(round(v))))


def _scale_model(data: bytes, f: float) -> bytes:
    b = bytearray(data)
    struct.pack_into("<h", b, 8, _r(struct.unpack_from("<h", b, 8)[0] * f))
    nv, vo = struct.unpack_from("<h", b, 12)[0], struct.unpack_from("<i", b, 16)[0]
    for i in range(nv):
        o = vo + 8 * i
        if o + 6 > len(b):
            break
        struct.pack_into("<3h", b, o, *(_r(v * f) for v in struct.unpack_from("<3h", b, o)))
    return bytes(b)


# C251 (Infrastructure #64 08.11., analyst table chicago/c251/table.py): Driver 1's DrawCarWheels draws a wheel at x = +-25 - vx
# (+25 for rows 8 / 9, -25 for 10 / 11), so 'vx x f' left the fixed 25 unscaled: the twin's track was 25 (1 - f) per side off
# (Driver 2 twins x 1.11: 2.75 too wide; Driver 1 twins x 0.9: 2.5 too narrow). Package time, default on (CHI_C251_TWIN=0: old): vx x f + s 25 (1 - f)
# = the drawn wheel x f exactly. Physics reads vx too: its track moves by the same 2.5-2.75 (the scaled car's own track).
import os as _os
C251_TWIN = _os.environ.get("CHI_C251_TWIN", "1") != "0"   # default ON (table.py: 0 mismatches)


def _cosr(c: bytes, f: float) -> bytes:
    b = bytearray(c)
    for k in range(8):                                  # lights / exhaust / smoke / fire points
        struct.pack_into("<3h", b, 8 * k, *(_r(v * f) for v in struct.unpack_from("<3h", b, 8 * k)))
    for k in range(8, 12):                              # wheels: x / z with the body, ride height x f
        x, vy, z = struct.unpack_from("<3h", b, 8 * k)
        xs = x * f + ((25 if k < 10 else -25) * (1 - f) if C251_TWIN else 0)
        struct.pack_into("<3h", b, 8 * k, _r(xs), -_r((-vy - 1) * f) - 1, _r(z * f))
    return bytes(b)


def _chunks(pk: bytes):
    n, p = struct.unpack_from("<I", pk, 8)[0], 12
    for _ in range(n):
        tag, sz = pk[p:p + 4], struct.unpack_from("<I", pk, p + 4)[0]
        yield tag, pk[p + 8:p + 8 + sz]
        p += 8 + ((sz + 3) & ~3)


def scale_cpk(pk: bytes, f: float) -> bytes:
    """the pack with every size-derived chunk scaled by f (see the module text)"""
    if pk[:4] != b"CPK1":
        raise ValueError("not a CPK1 pack")
    out = []
    for tag, d in _chunks(pk):
        if tag in (b"MCLN", b"MDMG", b"MLOW") and len(d) > 4:
            n = struct.unpack_from("<i", d, 0)[0]
            d = d[:4] + _scale_model(d[4:4 + n], f) + d[4 + n:]
        elif tag == b"COSR" and len(d) == 100:
            d = _cosr(d, f)
        elif tag == b"WHEL" and len(d) >= 2:
            d = struct.pack("<h", _r(struct.unpack_from("<h", d, 0)[0] * f)) + d[2:]
        elif tag == b"CBOX" and len(d) >= 8:
            bx, bz, shz, wall = struct.unpack_from("<4h", d, 0)
            tail = d[8:]
            if len(tail) >= 2:                          # +8 colBox.vy (C163 camera): scaled like the body (audit)
                tail = struct.pack("<h", _r(struct.unpack_from("<h", tail, 0)[0] * f)) + tail[2:]
            d = struct.pack("<4h", _r(bx * f), _r(bz * f), _r(shz * f), _r(wall * f)) + tail
        elif tag == b"SHDW" and len(d) == 48:
            v = list(struct.unpack_from("<12i", d, 0))
            d = struct.pack("<12i", v[0], *(int(round(x * f)) for x in v[1:]))
        out.append(tag + struct.pack("<I", len(d)) + d + b"\0" * (-len(d) % 4))
    return pk[:8] + struct.pack("<I", len(out)) + b"".join(out)


def factor(game: int) -> float:
    """game 2 (a Driver 2 car) -> F for the Driver 1 maps; game 1 -> 1 / F for the Driver 2 maps"""
    return F if game == 2 else 1.0 / F


if __name__ == "__main__":                          # self-check on a pack: python c210_scale.py PACK.cpk
    import sys
    pk = open(sys.argv[1], "rb").read()
    for f in (F, 1.0 / F):
        x = scale_cpk(pk, f)
        c0, c1 = dict(_chunks(pk)), dict(_chunks(x))
        print("f %.4f: %d -> %d B, chunks %s" % (f, len(pk), len(x), [t.decode() for t in c1]))
        for t in (b"WHEL", b"CBOX"):
            if t in c0:
                print("  %s %s -> %s" % (t.decode(), struct.unpack_from("<%dh" % (len(c0[t]) // 2), c0[t]),
                                         struct.unpack_from("<%dh" % (len(c1[t]) // 2), c1[t])))
        w0 = [struct.unpack_from("<3h", c0[b"COSR"], 8 * k) for k in range(8, 12)]
        w1 = [struct.unpack_from("<3h", c1[b"COSR"], 8 * k) for k in range(8, 12)]
        print("  wheels %s -> %s" % (w0[0], w1[0]))
