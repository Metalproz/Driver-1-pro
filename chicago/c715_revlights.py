"""c715_revlights.py - C715 (Infrastructure #265, 28.11.): every car's reverse lamp where its own texture shows it.

User 28.11. (probe 62): a taken Miami traffic car reversing showed ONE glow over the plate although its texture has white
lamps beside the red tail lamps; full check-up of every car, centre / default only where the car has no lamp to show.

Cause: Driver 1 draws the reverse glow for car 0 only (PlayerCarFX 0x8003B994 <- DrawCar 0x8003ABB0, 'car == 0'). Since
C204 1b / C606 (CHI_C606) a TAKEN traffic car is car 0 drawing AI model m, and AddReverseLight 0x8004388C then reads model
m's runtime row (0x800A0E20 + 100 m, from the exe table 0x800853D8 rows 5-7 per city), whose revLight is Reflections'
never-drawn placeholder (0, 40, 540) / (0, 40, 500): both mirrored glows on the centre line. C513 fixed the same rows only
inside Driver 1 packs (x = 0.79 brake x), not the exe rows a taken car uses, and never looked at the textures.

Analysis (devtest/infra265/tools: rear.py = orthographic texture-mapped rear view with z-buffer from MCLN + PGA / PGB,
detect.py = red / white / amber lamp components on rear-facing polygons, finalize.py = the reviewed decisions; every car
viewed on the s_d1 / s_d2 / s_beta / z* sheets): 87 car packs (38 Driver 1 retail + IVIEW betas, 39 Driver 2, 9 C704
beta, the Euro Demo 43 Buick) + nt_cop (Miami's cop row):
  - texture: a white / light-grey lens beside or inside the red tail lamp -> its pixel-weighted centre (x, y) and the lens
    surface z + 6 (just outside, like Driver 1's brake points); the IVIEW beta Cutlass takes its inner amber block like
    Driver 1's own Miami m06 row;
  - default: no reverse lens anywhere on the rear (police light bars, red-only clusters) and an AI placeholder row ->
    C513's rule (0.79 brake x, brake y, brake z);
  - unchanged: rows whose value already sits on the right lens, rows Driver 1 / its betas drew themselves with no other
    lens to show, and every Driver 2 row (Driver 2 draws revLight for any car Tanner takes: its own value, D2 functions
    first; 9 of them sit beside the plate = Driver 2's look, user question).

CHI_C715=1 (package, default OFF): build_package rewrites the packs' COSR revLight (before the C210 twin, which scales it),
nt_cop.bin's, and writes assets/c715_rows.bin; the plugin (driver_chicago.c c715_vblank) applies c715_rows.bin to the exe
table rows 0x800853D8 (traffic / taken cars of the Driver 1 cities) and the Driver 2 cities' Driver 1 rows (cosmetics bins)
where the row's whole light block matches. PS1 path (M8): the same numbers are data - pack / nt_cop COSR at package time
(done), exe table words via exe_patches at the next exe window (host binding until then).
"""
from __future__ import annotations

import struct

# stem -> (revLight before, revLight after, how found)
FIX = {
    "beta_d44_m07": ((143, 30, 544), (127, 36, 551), "texture"),
    "beta_v411_miami_m07": ((110, 40, 550), (-131, 37, 550), "texture"),
    "beta_v411_newtown_m01": ((0, 40, 540), (109, 40, 530), "default"),
    "beta_v411_newtown_m02": ((0, 40, 540), (109, 40, 530), "default"),
    "beta_v411_ny_civ1": ((134, 50, 543), (146, 33, 552), "texture"),
    "beta_v411_ny_civ2": ((138, 30, 604), (160, 4, 607), "texture"),
    "d1_frisco_m00": ((0, 40, 540), (95, 15, 520), "default"),
    "d1_frisco_m01": ((0, 40, 540), (95, 41, 511), "texture"),
    "d1_frisco_m02": ((0, 40, 540), (114, 55, 516), "texture"),
    "d1_frisco_m06": ((135, 35, 550), (132, 10, 546), "texture"),
    "d1_frisco_m08": ((130, 35, 480), (123, 26, 485), "texture"),
    "d1_interview_m00": ((0, 40, 540), (109, 40, 525), "default"),
    "d1_interview_m02": ((0, 40, 540), (140, 23, 585), "texture"),
    "d1_interview_m06": ((85, 10, 550), (73, 54, 474), "texture"),
    "d1_interview_m08": ((110, 40, 550), (156, 41, 489), "texture"),
    "d1_la_m00": ((0, 40, 540), (109, 40, 525), "default"),
    "d1_la_m01": ((0, 40, 540), (126, 40, 490), "default"),
    "d1_la_m02": ((0, 40, 540), (112, 35, 478), "texture"),
    "d1_la_m08": ((140, 30, 550), (160, 37, 560), "texture"),
    "d1_miami_m00": ((0, 40, 540), (109, 40, 525), "default"),
    "d1_miami_m01": ((0, 40, 540), (114, 44, 532), "texture"),
    "d1_miami_m02": ((120, 40, 520), (109, 0, 520), "default"),
    "d1_newtown_m01": ((0, 40, 540), (100, 30, 508), "texture"),
    "d1_newtown_m02": ((0, 40, 500), (128, 2, 486), "texture"),
    "d1_ny_m01": ((160, 40, 540), (150, 30, 569), "texture"),
    "d1_ny_m02": ((0, 40, 540), (109, 60, 530), "default"),
    "d1_ny_m06": ((135, 50, 550), (135, 24, 560), "texture"),
    "d1demo_miami_buick": ((100, 30, 550), (72, 37, 554), "texture"),   # Euro Demo 43: the white lens between its red pieces
    "nt_cop": ((0, 40, 540), (109, 40, 525), "default"),     # C181 Newtown cop = Miami's cop body + row
}
# the exe rows carrying the same retail models (exe table 0x800853D8: blocks Miami, SF, Interview, LA, NY, Newtown x 8 rows;
# pack m00-m02 = AI rows 5-7, m05-m09 = player rows 0-4); the IVIEW betas m06 / m08 have no exe row of their own
EXE_CITY = {"miami": 0, "frisco": 1, "interview": 2, "la": 3, "ny": 4, "newtown": 5}
EXE_TABLE = 0x800853D8
REV = 0x20                         # revLight offset in a 100-byte row (5th SVECTOR)


def on() -> bool:
    import os
    return os.environ.get("CHI_C715", "0") == "1"


def _chunks(pk: bytes):
    n, p = struct.unpack_from("<I", pk, 8)[0], 12
    for _ in range(n):
        tag, sz = pk[p:p + 4], struct.unpack_from("<I", pk, p + 4)[0]
        yield tag, p + 8, sz
        p += 8 + ((sz + 3) & ~3)


def fix_pack(pk: bytes, stem: str) -> bytes:
    """CPK1 / NCP1 pack: the COSR revLight -> the C715 value when it still holds the analysed one (else unchanged)."""
    f = FIX.get(stem)
    if not f:
        return pk
    for tag, off, sz in _chunks(pk):
        if tag == b"COSR" and sz == 100:
            if struct.unpack_from("<3h", pk, off + REV) != f[0]:
                print("C715: %s COSR revLight %s is not the analysed %s: left" % (stem, struct.unpack_from("<3h", pk, off + REV), f[0]))
                return pk
            b = bytearray(pk)
            struct.pack_into("<3h", b, off + REV, *f[1])
            return bytes(b)
    return pk


IVIEW_BETAS = {"d1_interview_m06", "d1_interview_m08", "d1_interview_m09"}   # C701 pool: no exe row of their own


def exe_row(stem: str):
    """d1_<city>_mNN -> exe table row index 0..47 (block x 8 + row), None for other packs / the IVIEW betas."""
    p = stem.split("_")
    if len(p) != 3 or p[0] != "d1" or p[1] not in EXE_CITY or stem in IVIEW_BETAS:
        return None
    m = int(p[2][1:])
    if m <= 2:
        return EXE_CITY[p[1]] * 8 + 5 + m
    if 5 <= m <= 9:
        return EXE_CITY[p[1]] * 8 + m - 5
    return None


def rows_blob(packs: dict) -> bytes:
    """assets/c715_rows.bin: 'C715', u32 n, n x (64-byte light block before | i16 x, y, z after | u16 exe row 0..47). packs =
    {stem: bytes} of the Driver 1 retail packs (their COSR light block = their exe row's). The plugin rewrites the revLight of
    exe row 'row' while its first 64 bytes equal the block, and of every cosmetics-bin row (Driver 2 cities' Driver 1 set)
    with that block."""
    out = []
    for stem, pk in sorted(packs.items()):
        f, r = FIX.get(stem), exe_row(stem)
        if not f or r is None:
            continue
        cos = next((pk[o:o + 100] for t, o, s in _chunks(pk) if t == b"COSR" and s == 100), None)
        if cos is None or struct.unpack_from("<3h", cos, REV) != f[0]:
            continue
        out.append(bytes(cos[:64]) + struct.pack("<3hH", *f[1], r))
    return b"C715" + struct.pack("<I", len(out)) + b"".join(out)
