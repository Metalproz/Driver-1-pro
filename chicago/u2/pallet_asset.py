"""C372 (Infrastructure #115): Driver 2's car palettes (PALLET lump: per car texture base + 5 variants) of every D2 city, day and
night level, from the user's disc -> 'C3PL' files in c309/make_tracks.py pallets() format (count, then entries i32 palette,
texnum, tpage, u16 clut[16]) for the plugin's start-car paint (chicago/u2/u2_c372.c). Disc-derived: package / work only, never git.
build(adir) writes assets/u2_pallet<c><d|n>.bin (c = 0 Chicago, 1 Havana, 2 Las Vegas, 3 Rio), cached in chicago/work."""
import os, struct

CITIES = ((0, "CHICAGO"), (1, "HAVANA"), (2, "VEGAS"), (3, "RIO"))
HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(os.path.dirname(HERE), "work")


def pallet_bytes(lev_path):
    import levfile
    lev = levfile.Lev.parse(open(lev_path, "rb").read())
    lumps = []
    for v in vars(lev).values():
        if isinstance(v, levfile.LumpList):
            lumps += v.lumps
    b = next(l.data for l in lumps if l.name.upper() == "PALLET")
    p, cl, out = 4, [], []
    while p + 16 <= len(b):
        pal, tex, tp, cn = struct.unpack_from("<4i", b, p); p += 16
        if pal == -1:
            break
        if cn == -1:
            c = b[p:p + 32]; cl.append(c); p += 32
        else:
            c = cl[cn] if 0 <= cn < len(cl) else bytes(32)
        out.append(struct.pack("<3i", pal, tex, tp) + c)
    return b"C3PL" + struct.pack("<i", len(out)) + b"".join(out)


def build(adir):
    import inputs, shutil
    n = 0
    for c, name in CITIES:
        for sfx, key in (("d", "d2_%s.LEV" % name), ("n", "d2_%s_night.lev" % name)):
            fn = "u2_pallet%d%s.bin" % (c, sfx)
            cache = os.path.join(WORK, fn)
            try:
                if not os.path.exists(cache):
                    open(cache, "wb").write(pallet_bytes(inputs.path(key)))
                shutil.copy2(cache, os.path.join(adir, fn))
                n += 1
            except Exception as e:          # never stops a package build
                print("C372 pallet %s not built: %s" % (fn, e))
    return n
