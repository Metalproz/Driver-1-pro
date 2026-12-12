"""C833 / C834 (Infrastructure #350, 08.12.): player-car paints for the car packs (package side; disc-derived, never git).

    python c833_paint.py CARS_DIR [OUT]     analysis: per pack the matched CLUTs, default / hidden paint (+ writes OUT if given)

The car packs (C157 CPK1) carry each texture with its BASE CLUT only (polish_carpack: 'base paint, not palettised'). The
original games paint a palettised car with a variant CLUT from lump 25 (PALLET):
  - Driver 2 (REDRIVER2 cars.c ProcessPalletLump: civ_clut[car][tex][palette + 1] = PALLET entry 'palette'; DrawCarObject
    draws ap.palette 0 = the texture's own CLUT, 1..5 = PALLET entries 0..4).
    * Player default (C833): mission.c LoadMission -> PlayerStartInfo[0]->palette = MissionHeader->playerCarColour; Take a
      Drive = mission 50 + 2 x city (glaunch.c GAME_TAKEADRIVE); the car select (FEmain.c carNumLookup {1,2,3,4,0,8,..12})
      keeps that palette for wantedCar 1..4 and forces 0 for the cop (0) and the specials (> 4) (mission.c singlePal).
      MISSIONS.BLK 50 / 52 / 54 / 56 playerCarColour: Chicago 5, Havana 0, Las Vegas 1, Rio 1 (TAD_COLOUR below).
    * Traffic (C834): civ_ai.c PingInCivCar, PS1 retail: civDat.palette = Random2(0) % 5 (0..4) for resident models 1..4
      ([A] in REDRIVER2 = % 6), 0 for the cop and the specials -> palette 5 (PALLET entry 4) is NEVER on traffic.
  - Driver 1 (FUN_800154A8, the civilian spawn): palette byte 1 + frame_counter % 4 (1 = base, 2..5 = lump 25 entries 0..3;
    the exe's resident-3 'city_index 5' exception aside) -> palette 5 (lump 25 entry 3) is never on traffic; Driver 1's
    player cars are not palettised (their own pair pages; lump 25 has no entries for them).
Here: v = 0 base, v >= 1 = lump 25 entry v - 1. Driver 2 civilians default v = TAD_COLOUR[city], hidden v = 5; Driver 1
civilians (lump 28 entries 1 / 2 in Miami, San Francisco, Los Angeles, New York) default 0, hidden v = 4.
Every pack CLUT is matched to its source texture by its exact base CLUT among the textures the model uses (pack PGB index =
Driver 2's detail index on the main page breaks ties). Output assets/cars/c833_paint.bin:
  "C833", u32 version 1, u32 pack count, per pack: char stem[32], u8 default v, u8 hidden mask (bit v = never on traffic), u8 variant count V,
  u8 entry count E, E x {u8 page (0 = PGA, 1 = PGB), u8 CLUT index, u16 0, V x 32-byte CLUT (entry 0 .. V - 1)}.
Plugin: chicago/c833/c833_paint.c (CHI_C833 default paint, CHI_C834 hidden paint; runtime, default OFF). PS1 path (M8): the
same file on the CD, the CLUTs copied into the pack's page block before FUN_800516E4 uploads it (pure data)."""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.dirname(HERE)
sys.path[:0] = [CHI, os.path.join(os.path.dirname(CHI), "design", "previews")]

TAD_COLOUR = {"chicago": 5, "havana": 0, "vegas": 1, "rio": 1}       # MISSIONS.BLK 50 / 52 / 54 / 56 playerCarColour
D2_KEY = {"chicago": "d2_CHICAGO.LEV", "havana": "d2_HAVANA.LEV", "vegas": "d2_VEGAS.LEV", "rio": "d2_RIO.LEV"}
D1_KEY = {"miami": "d1_MIAMI.lev", "frisco": "d1_FRISCO.lev", "la": "d1_LA.lev", "ny": "d1_NEWYORK.lev", "interview": "d1_IVIEW.lev",
          "newtown": "/DRIVER/LEVELS/CREDITS.LEV"}                     # polish_carpack.D1_LEVELS
D1_TRAFFIC = {1, 2}                                                  # lump 28 entries of the civilians (resident 2 / 3)
# C834 (#350 follow-up, Strategy 09.12.): never-shown paints that are visibly broken in the original data -> not chosen
# (devtest/infra350/tools/palcheck*.py, crops out/palcheck_worst.png): LA m01 v4 = garbage stripes on the rear panel
# (tex 5/0), San Francisco m01 / m02 v4 = blotched rear window (tex 68/3). No other free paint -> a random one of the
# paints its traffic shows (v 0..3).
BROKEN = {("la", 1): {4}, ("frisco", 1): {4}, ("frisco", 2): {4}}


def chunks(pk):
    n = struct.unpack_from("<I", pk, 8)[0]; p = 12; out = {}
    for _ in range(n):
        tag, sz = pk[p:p + 4].decode("latin-1"), struct.unpack_from("<I", pk, p + 4)[0]
        out[tag] = pk[p + 8: p + 8 + sz]; p += 8 + ((sz + 3) & ~3)
    return out


def lump25(lev):
    """{(page, tex): {entry: 32-byte CLUT}} (Driver 1: 3 ints + 32 B; Driver 2: 4 ints, inline CLUT when clut_number == -1)."""
    d = lev.loadtime.get(25).data
    out, p = {}, 4
    if lev.d1:
        for _ in range(struct.unpack_from("<i", d, 0)[0]):
            pal, tex, pg = struct.unpack_from("<3i", d, p)
            out.setdefault((pg, tex), {})[pal] = bytes(d[p + 12:p + 44]); p += 44
        return out
    table = []
    while p + 16 <= len(d):
        pal, tex, pg, cn = struct.unpack_from("<4i", d, p)
        if pal == -1:
            break
        p += 16
        if cn == -1:
            table.append(bytes(d[p:p + 32])); p += 32
            c = table[-1]
        else:
            c = table[cn]
        out.setdefault((pg, tex), {})[pal] = c
    return out


_LEV = {}


def source(game, city):
    key = (game, city)
    if key not in _LEV:
        import inputs
        from levfile import Lev
        from texpages import read_pages
        import car_model as cm
        name = (D2_KEY if game == 2 else D1_KEY).get(city)
        if not name:
            _LEV[key] = None
            return None
        if name.startswith("/"):                         # Newtown: CREDITS.LEV straight from the Driver 1 disc
            import psxiso, tempfile
            with psxiso.Disc(inputs.disc_path("d1")) as disc:
                data = disc.get(name)
            fd, path = tempfile.mkstemp(suffix=".lev"); os.write(fd, data); os.close(fd)
        else:
            path = inputs.path(name)
        lev = Lev.parse(open(path, "rb").read())
        try:
            pal = lump25(lev)
        except KeyError:
            pal = {}
        ti, pages = read_pages(lev)
        _LEV[key] = (pal, pages, cm.car_entries(path))
        if name.startswith("/"):
            os.remove(path)
    return _LEV[key]


def match(stem, pk):
    """-> (default v, hidden v or None, V, [(page, index, [V CLUTs])], stats)"""
    from polish_carpack import texrefs
    g, city, m = stem.split("_")
    game, model = (1 if g == "d1" else 2), int(m[1:])
    src = source(game, city)
    st = dict(clut=0, matched=0, amb=0, novar=0)
    if not src:
        return 0, 0, 0, [], st
    pal, pages, ents = src
    e = ents.get(model)
    if not e:
        return 0, 0, 0, [], st
    refs = set()
    for k in ("clean", "damage", "low"):
        if e.get(k):
            refs |= texrefs(e[k])
    refs = {(p, t) for p, t in refs if p in pages}
    V = 5 if game == 2 else 4
    ch = chunks(pk)
    rows = []
    blkb = ch.get("PGB ")
    main = None                                          # PGB = the model's main page verbatim (CLUT index = detail index)
    if blkb and len(blkb) >= 4:
        nb = max(0, min(struct.unpack_from("<i", blkb, 0)[0], 32))
        best = -1
        for p in pages:
            s = sum(1 for k in range(nb) if k < len(pages[p].cluts) and pages[p].cluts[k] == blkb[4 + 32 * k: 36 + 32 * k])
            if s > best:
                best, main = s, p
    for pgi, tag in ((0, "PGA "), (1, "PGB ")):
        blk = ch.get(tag)
        if not blk or len(blk) < 4:
            continue
        n = struct.unpack_from("<i", blk, 0)[0]
        for k in range(max(0, min(n, 32))):
            c = blk[4 + 32 * k: 36 + 32 * k]
            st["clut"] += 1
            if pgi == 1:                                 # exact: (main, k) when the model uses it, else another model's texture
                cand = [(main, k)] if (main, k) in refs and k < len(pages[main].cluts) and pages[main].cluts[k] == c else []
            else:
                cand = [(p, t) for p, t in sorted(refs) if t < len(pages[p].cluts) and pages[p].cluts[t] == c]
            var = {}
            for p, t in cand:
                v = pal.get((p, t))
                if v and all(i in v for i in range(V)):
                    var[(p, t)] = tuple(v[i] for i in range(V))
            if not var:
                st["novar"] += 1
                continue
            vals = sorted(set(var.values()))
            if len(vals) > 1:                            # same base CLUT, other variants: the first texture's (counted)
                st["amb"] += 1
            vv = var[sorted(var)[0]]
            if all(x == c for x in vv):
                continue                                 # all variants = the base (e.g. glass): nothing to paint
            rows.append((pgi, k, list(vv)))
            st["matched"] += 1
    if not rows:
        return 0, 0, 0, [], st
    if game == 2:
        dflt = TAD_COLOUR.get(city, 0) if 1 <= model <= 4 else 0
        hid = 1 << 5 if 1 <= model <= 4 else 0            # traffic 0..4 -> only 5 is never on traffic
    else:
        dflt = 0
        hid = 1 << 4 if model in D1_TRAFFIC else 0       # traffic palette byte 1..4 = v 0..3 -> v 4 never
        if city == "interview" and model == 2:          # FUN_800154A8: resident 3 in city_index 5 always palette byte 5 (v 4)
            hid = 0x0F
    for v in BROKEN.get((city, model), ()):              # C834: a broken free paint is dropped; none left -> any shown paint
        hid &= ~(1 << v)
        if not hid:
            hid = (1 << V) - 1 if game == 1 else 0x1F
    return dflt, hid, V, rows, st


def build_blob(cars_dir, verbose=False):
    import glob
    out, n = [], 0
    for f in sorted(glob.glob(os.path.join(cars_dir, "*.cpk"))):
        stem = os.path.splitext(os.path.basename(f))[0]
        if stem.endswith("_x") or stem.count("_") != 2 or stem.split("_")[0] not in ("d1", "d2"):
            continue
        try:
            dflt, hid, V, rows, st = match(stem, open(f, "rb").read())
        except Exception as e:                           # never stops a package build
            print("C833 %s: %s" % (stem, e))
            continue
        if verbose:
            print("%-18s default v %s hidden mask %#x | CLUTs %d matched %d ambiguous %d no-variant %d" % (
                stem, dflt, hid, st["clut"], st["matched"], st["amb"], st["novar"]))
        if not rows:
            continue
        b = stem.encode("ascii").ljust(32, b"\0")[:32] + bytes([dflt, hid, V, len(rows)])
        for pgi, k, vv in rows:
            b += bytes([pgi, k, 0, 0]) + b"".join(vv)
        out.append(b); n += 1
    return b"C833" + struct.pack("<II", 1, n) + b"".join(out), n


def build(cars_dir):
    """build_package (CHI_C833_PAL=1): assets/cars/c833_paint.bin next to the packs."""
    blob, n = build_blob(cars_dir)
    with open(os.path.join(cars_dir, "c833_paint.bin"), "wb") as fh:
        fh.write(blob)
    return n


if __name__ == "__main__":
    blob, n = build_blob(sys.argv[1], verbose=True)
    print("packs with paints: %d, %d bytes" % (n, len(blob)))
    if len(sys.argv) > 2:
        open(sys.argv[2], "wb").write(blob)
