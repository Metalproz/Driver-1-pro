"""C309 (Infrastructure #103): Driver 2 attract demo tracks for the puppet playback (driver_chicago.c c309).

    python make_tracks.py TRACE.txt OUT.trk DEMO          one REDRIVER2 R2DEMO trace (devtest/infra103_r2 tools/r2demo.py)

The trace = what REDRIVER2 drew for Driver 2's REPLAYS/ATTRACT.40N (read from the user's Driver 2 disc): per drawn frame
(CameraCnt) the camera (position, angle, scr_z, view, camera car) and every live car (slot, control type, resident model
slot, palette, position, drawCarMat, wheel / speed words, damage, suspension). Disc-derived: setup cache / chicago/work
only, never git or a shipped file.

Track format (little endian): 'C309TRK1', i32 demo, level, timeofday, weather, nframes, recording_end; per frame
i32 cnt, i32 cam x y z, i16 ang x y z, i16 scr_z, u8 view, u8 camcar, u8 ncars, u8 special model (Driver 2's residentModels[4]; was 0), then ncars x CAR (80 B):
u8 slot, ct, model, pal, i32 x y z, i16 m[9], i16 wheel_angle, i32 wheel_speed, i32 speed, i16 revs, i16 thrust,
u8 gear, u8 handbrake, u16 total_damage, i16 damage[6], i16 fx (lights: 1 brake, 2 / 4 indicator left / right, 8 reverse; was sus[0]), i16 direction (0..4095), i32 linear velocity x y z (Driver 2 units)."""
import struct, sys

CAR = struct.Struct("<4B3i9hhiihhBBH6hhh3i")
assert CAR.size == 80, CAR.size


def convert(trace, out, demo):
    frames, cur = [], None
    for line in open(trace):
        t = line.split()
        if not t:
            continue
        if t[0] == "C":
            v = list(map(int, t[1:]))
            cur = dict(cnt=v[0], cam=v[1:4], ang=v[4:7], scrz=v[7], view=v[8], camcar=v[10], lvl=v[11], tod=v[12], wx=v[13], cars=[],
                       spc=v[15] if len(v) > 15 else 0)   # #103 C328 round 3: the special slot's Driver 2 model
            frames.append(cur)
        elif t[0] == "K" and cur is not None:
            i = t.index("d")
            fx = 0
            if "fx" in t:                                  # #103 C328: light flags (1 brake, 2 / 4 indicator, 8 reverse)
                fx = int(t[t.index("fx") + 1]); v = list(map(int, t[1:t.index("fx")]))
            else:
                v = list(map(int, t[1:i]))
            dmg = list(map(int, t[i + 1:i + 7]))
            sus = list(map(int, t[i + 8:i + 12]))
            cnt, slot, ct, model, pal, cf, x, y, z = v[:9]
            m = v[9:18]
            dirn, ws, sp, wa, revs, gear, thr, hb, wsp = v[18:27]
            tot = v[34]
            cur["cars"].append(CAR.pack(slot, ct, model, pal & 255, x, y, z, *m, wa, ws, sp, revs, thr, gear & 255, hb & 255, tot & 0xFFFF, *dmg, fx, dirn & 4095, *v[31:34]))
    if not frames:
        raise SystemExit("no frames in %s" % trace)
    f0 = frames[0]
    with open(out, "wb") as f:
        f.write(b"C309TRK1" + struct.pack("<6i", demo, f0["lvl"], f0["tod"], f0["wx"], len(frames), frames[-1]["cnt"]))
        for fr in frames:
            f.write(struct.pack("<i3i3hhBBBB", fr["cnt"], *fr["cam"], *fr["ang"], fr["scrz"], fr["view"] & 255, fr["camcar"] & 255, len(fr["cars"]), fr["spc"] & 255))
            for c in fr["cars"]:
                f.write(c)
    print("%s: demo %d level %d tod %d weather %d, %d frames (%d..%d), max %d cars" % (
        out, demo, f0["lvl"], f0["tod"], f0["wx"], len(frames), frames[0]["cnt"], frames[-1]["cnt"], max(len(x["cars"]) for x in frames)))


def pallets(outdir):
    """C328 (#103): the Driver 2 car palettes of Chicago (level 0) / Havana (1) from the user's disc (PALLET lump: per car texture
    base + 5 variants; Driver 1's tables keep base + 4) -> pallet<level>.bin: 'C3PL', count, then entries i32 palette, texnum,
    tpage, u16 clut[16]. The runtime finds a car texture's Driver 2 entry by its variants 0..3 and reads variant 4 from it."""
    import os, inputs, levfile
    for level, name in ((0, "d2_CHICAGO.LEV"), (1, "d2_HAVANA.LEV")):
        lev = levfile.Lev.parse(open(inputs.path(name), "rb").read())
        lumps = []
        for v in vars(lev).values():
            if isinstance(v, levfile.LumpList): lumps += v.lumps
        b = next(l.data for l in lumps if l.name.upper() == "PALLET")
        p, cl, out = 4, [], []
        while p + 16 <= len(b):
            pal, tex, tp, cn = struct.unpack_from("<4i", b, p); p += 16
            if pal == -1: break
            if cn == -1: c = b[p:p + 32]; cl.append(c); p += 32
            else: c = cl[cn] if 0 <= cn < len(cl) else bytes(32)
            out.append(struct.pack("<3i", pal, tex, tp) + c)
        open(os.path.join(outdir, "pallet%d.bin" % level), "wb").write(b"C3PL" + struct.pack("<i", len(out)) + b"".join(out))
        print("pallet%d.bin: %d entries" % (level, len(out)))


FXTEX = ["SMOKE", "DEBRIS", "LITTER", "SKID", "FLARE"]


def fxtex(outdir):
    """C328 round 3 (#103): Driver 2's effect sprite textures (debris.c InitDebrisNames: SMOKE, DEBRIS, LITTER, SKID, FLARE)
    of Chicago (0) / Havana (1) from the user's disc -> fxtex<level>.bin: 'C3FX', count, then per texture name[8], u16 w, h,
    w * h 4-bit indices (one byte each), u16 clut[16]. The runtime writes them over Driver 1's textures of the same name
    in VRAM for a Driver 2 demo (restored at its end)."""
    import os
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    import inputs
    from levfile import Lev
    from texpages import read_pages
    from tanner_asset import find_tex
    for level, name in ((0, "d2_CHICAGO.LEV"), (1, "d2_HAVANA.LEV")):
        lev = Lev.parse(inputs.read(name))
        ti, pages = read_pages(lev)
        out = []
        for nm in FXTEX:
            try:
                pg, k, d = find_tex(lev, (ti, pages), nm)
            except SystemExit:
                print("  %s: not in level %d" % (nm, level)); continue
            x, y, w, h = d[2:]
            rows = pages[pg].rect(x, y, w, h)
            out.append(nm.encode().ljust(8, b"\0") + struct.pack("<2H", w, h) + b"".join(bytes(r) for r in rows) + bytes(pages[pg].cluts[k]))
            print("  level %d %s: page %d tex %d %dx%d" % (level, nm, pg, k, w, h))
        open(os.path.join(outdir, "fxtex%d.bin" % level), "wb").write(b"C3FX" + struct.pack("<i", len(out)) + b"".join(out))
        print("fxtex%d.bin: %d textures" % (level, len(out)))


if __name__ == "__main__":
    if sys.argv[1] == "pallets":
        pallets(sys.argv[2])
    elif sys.argv[1] == "fxtex":
        fxtex(sys.argv[2])
    else:
        convert(sys.argv[1], sys.argv[2], int(sys.argv[3]))
