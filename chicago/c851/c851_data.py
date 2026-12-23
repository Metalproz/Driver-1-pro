"""C851 (Infrastructure #361, 10.12.; package side, disc-derived, never git): the emergency packs' own siren + lamp points.

    python c851_data.py CARS_DIR [OUT]     analysis (+ writes OUT if given; the package writes CARS_DIR/c851_siren.bin)

User probe 77 (10.12.): 'picking the ambulance from Las Vegas the siren is wrong ... the location of the lights need to be
adjusted', 'same for the firetruck in Chicago'; police packs: the flashes hang ahead of the car (C157b's COPP z clamp 255).
Driver 2 (REDRIVER2):
  - gamesnd.c CarHasSiren: the special slot's Chicago model 8 (fire truck), Las Vegas 9 (ambulance), Rio 10 (fire truck) =
    SOUND_BANK_SFX sample 12 = the level's special-siren bank, LoadLevelSFX: GameLevel 0 / 3 -> lump 67
    (SBK_ID_SPECIAL_SIREN1), 2 -> lump 68 (SPECIAL_SIREN2) of SOUND\\VOICES2.BLK (LoadBankFromLump); the player's siren
    car plays it on its 3rd channel (StartPlayerCarSounds), pitch 4096, volume 0 while horn.on (UpdatePlayerSounds).
  - cosmetic.c AddCopCarLight: the lamps at car_cos->cog + policeLight (x + xpos1[pos], mirrored per side), the same cog
    offset as every other car light (head / brake / indicator) -> converted like the pack's COSR head light (x f + shift).
Output c851_siren.bin: "C851", u32 version 1, u32 lamp count L, u32 siren count S (a city's entries in order: the plugin takes
the first that fits; Rio also gets SIREN1 at 4,700 Hz, see COMPACT);
  L x {char stem[24] (pack file stem, '_x' = the C210 twin), i16 x, y, z (Driver 1 units, the + x side), i16 0};
  S x {u32 lump, u32 city mask (bit = the pack's Driver 2 city), u32 size, u32 rate} + the VAG data (each padded to 16).
Lamps: police packs (Driver 2 model 0) and the siren specials whose policeLight is real data (Rio's fire truck carries
Driver 2's default (34, 0, 83): no lamp entry, the plugin keeps C157b's roof point). Plugin: chicago/c851/c851_siren.c
(CHI_C851, runtime, default OFF). PS1 path (M8): the same file on the CD (lamps = pure data for a guest bar branch, the
siren = an SPU upload like C137's)."""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path.insert(0, CHI)

CITIES = {0: "d2_CHICAGO.LCF", 1: "d2_HAVANA.LCF", 2: "d2_VEGAS.LCF", 3: "d2_RIO.LCF"}
SPECIAL = {0: 8, 2: 9, 3: 10}                    # CarHasSiren's special model per GameLevel
SIREN_LUMP = {67: (1 << 0) | (1 << 3), 68: 1 << 2}   # LoadLevelSFX: Chicago / Rio SIREN1, Las Vegas SIREN2
# Rio's own cop siren (12,336 B) leaves 6,016 B of C137's 18,352-B block: SIREN1 again at 4,700 Hz (5,950 B; 98.7 % of its
# energy lies below 2,350 Hz, peak 1,215 Hz) as a second Rio entry the plugin takes when the 8 kHz one does not fit.
COMPACT = {67: (1 << 3, 4700)}
D2_DEFAULT_VX = 34                               # policeLight.vx of models without a lamp (every non-siren model)


def _chunks(b):
    """CPK1 chunks {tag: bytes} (tag 4 chars + u32 length + data padded to 4, after the 8-byte header)"""
    out, p = {}, b.find(b"INFO")
    while 0 <= p and p + 8 <= len(b):
        tag = b[p:p + 4].decode("latin-1"); n = struct.unpack_from("<I", b, p + 4)[0]
        out[tag] = b[p + 8:p + 8 + n]
        p += 8 + n + (-n % 4)
    return out


def lamps(cars_dir, verbose=False):
    import c739_lights, inputs, polish_cosmetics as pc
    d2 = {c: pc.d2_models(inputs.read(f)) for c, f in CITIES.items()}
    out = []
    for fn in sorted(os.listdir(cars_dir)):
        if not fn.endswith(".cpk") or not fn.startswith("d2_"):
            continue
        ch = _chunks(open(os.path.join(cars_dir, fn), "rb").read())
        if "INFO" not in ch or "COSR" not in ch:
            continue
        game, city, model, flags = struct.unpack_from("<4i", ch["INFO"], 0)
        if game != 2 or city not in d2 or model not in d2[city]:
            continue
        police = bool(flags & 1) or model == 0
        if not police and SPECIAL.get(city) != model:
            continue
        m = d2[city][model]
        pl = m["lights"][5]
        if model != 0 and pl[0] == D2_DEFAULT_VX:
            if verbose: print("%-22s no Driver 2 lamp data (policeLight %s)" % (fn, pl[:3]))
            continue
        cos = [struct.unpack_from("<3h", ch["COSR"], 8 * k) for k in range(8)]
        hd, bk = m["lights"][0], m["lights"][3]
        z3 = cos[3][2]                                              # C766 (#391): packs with CHI_C739 have the brake lamp moved
        dz = c739_lights.DZ.get((CITIES[city][3:-4], model), {}).get(3, 0)      # onto its lens; undo it: the scale needs Driver 2's own z
        if dz:
            fx = cos[3][0] / float(bk[0])                           # x is never moved: tells the moved row from the old one (and the twin)
            z3 = min((z3, z3 - dz, z3 - int(round(dz * 1.11))), key=lambda z: abs((z - cos[0][2]) / float(bk[2] - hd[2]) - fx))
        f = (z3 - cos[0][2]) / float(bk[2] - hd[2])                 # the pack's scale (x 1.32, the twin x 1.11 more)
        sh = [cos[0][i] - f * hd[i] for i in range(3)]              # its light shift (the converter's cog / ride rule)
        p = [int(round(f * pl[i] + sh[i])) for i in range(3)]
        p[0] = abs(int(round(f * pl[0])))                           # x: the + side (the bar mirrors it)
        out.append((fn[:-4], p))
        if verbose:
            print("%-22s model %2d policeLight %-16s cog %-14s f %.3f shift (%d, %d, %d) -> D1 lamp %s" % (
                fn, model, pl[:3], m["cog"], f, sh[0], sh[1], sh[2], p))
    return out


def sirens():
    import inputs
    v2 = inputs.read("d2_VOICES2.BLK")
    offs = struct.unpack_from("<73I", v2, 0)
    out = []
    import vag
    for lump, mask in sorted(SIREN_LUMP.items()):
        blk = v2[offs[lump]: offs[lump + 1]]
        o, size, loop, rate = struct.unpack_from("<4I", blk, 4)
        smp = blk[4 + 16 * struct.unpack_from("<I", blk, 0)[0]:][o: o + size]
        out.append((lump, mask, smp, rate))
        if lump in COMPACT:
            m2, r2 = COMPACT[lump]
            out.append((lump, m2, vag.convert(smp, rate, r2, bool(loop)), r2))
    return out


def build_blob(cars_dir, verbose=False):
    L, S = lamps(cars_dir, verbose), sirens()
    b = b"C851" + struct.pack("<III", 1, len(L), len(S))
    for stem, p in L:
        b += stem.encode("ascii")[:23].ljust(24, b"\0") + struct.pack("<4h", p[0], p[1], p[2], 0)
    for lump, mask, smp, rate in S:
        b += struct.pack("<4I", lump, mask, len(smp), rate)
    for lump, mask, smp, rate in S:
        b += smp + bytes(-len(smp) % 16)
        if verbose: print("siren lump %d: %d B @ %d Hz, cities mask %x" % (lump, len(smp), rate, mask))
    return b, len(L)


def build(cars_dir):
    """build_package (CHI_C851_PKG=1): assets/cars/c851_siren.bin next to the packs."""
    blob, n = build_blob(cars_dir)
    with open(os.path.join(cars_dir, "c851_siren.bin"), "wb") as fh:
        fh.write(blob)
    return n


if __name__ == "__main__":
    blob, n = build_blob(sys.argv[1], verbose=True)
    print("lamps %d, %d bytes" % (n, len(blob)))
    if len(sys.argv) > 2:
        open(sys.argv[2], "wb").write(blob)
