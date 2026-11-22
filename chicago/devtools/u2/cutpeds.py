r"""C378 (Infrastructure #121): Driver 2's in-game cutscene pedestrians as a recorded channel (C328C's way).
REDRIVER2 (the private trace build, devtest/infra121_r2 + devtest/infra121_tools/r2cam.py) plays every cutscene of the player's
Driver 2 data and writes, per cutscene frame (CutsceneFrameCnt), every live pedestrian (pedest.c pUsedPeds: pedType, type =
the action, frame1, pallet, position, dir.vy, padId) as 'P' lines after its 'K' line (cutscene id). This turns them into
chicago/work/u2_cutped_<mission>_<cut>.bin (disc-derived: work / package only, never git; package switch CHI_U2_CUTPED=1):
  'U2CP', int32 version 1, mission, cut, nframes; then per cutscene frame 1..nframes: u8 count, count x 24-byte records
  { u8 pedType, u8 action, u8 frame1, u8 pallet, s8 padId, u8 0, u8 0, u8 0, s32 x, y, z (Driver 2), s16 dir, s16 0 }.
Read by chicago/u2/u2_c378.c (CHI_C378).
Usage: python cutpeds.py TRACE_DIR   (the r2cam.py output folder: cam_m<M>.txt intros, cam_m<M>_c<T>_<cut>.txt forced cutscenes)
       python cutpeds.py --natural CAM_FILE M CUT   (a mission played to the cutscene by its own script: R2_NOFAIL run, e.g. M2's
       end; prefer it: a FORCED mid / end cutscene runs out of its context: M2's contact walked 1900 units below the stairs)"""
import os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.normpath(os.path.join(HERE, "..", "..", "work"))


def parse(path, cut):
    frames, cur = {}, -1
    for l in open(path):
        q = l.split()
        if not q:
            continue
        if q[0] == "K":
            cur = int(q[8]) if q[4] == "1" else -1
        elif q[0] == "P" and cur == cut:
            cf, pt, ty, fr, pal, x, y, z, d, pad = map(int, q[1:11])
            frames.setdefault(cf, []).append((pt, ty, fr, pal, pad, x, y, z, d))
    return frames


def write(mission, cut, fr):
    nf = max(fr)
    out = bytearray(b"U2CP" + struct.pack("<4i", 1, mission, cut, nf))
    for k in range(1, nf + 1):
        recs = fr.get(k, [])[:255]
        out.append(len(recs))
        for pt, ty, f1, pal, pad, x, y, z, d in recs:
            out += struct.pack("<BBBBbBBBiiihh", pt & 255, ty & 255, f1 & 255, pal & 255, max(-128, min(127, pad)), 0, 0, 0, x, y, z, d, 0)
    dst = os.path.join(WORK, "u2_cutped_%d_%d.bin" % (mission, cut))
    open(dst, "wb").write(out)
    return dst, len(out), nf


PED_TEX = ["CHEST1", "ARM1", "FOREARM1", "JEANS1"]


def pedpal():
    """C378: Driver 2's pedestrian palette variants (texture.c ProcessPalletLump: civ_clut[0][tex][1..5]) of the body-sprite
    textures CHEST1 / ARM1 / FOREARM1 / JEANS1 (texels and base CLUT identical to Driver 1's), with Driver 1's own variants
    (d1_LA.lev PALLET, palettes 0..3 = variants 1..4) to find their CLUT rows at run time -> work/u2_pedpal.bin:
    'U2PP', int32 1, n; per texture: name[8], D1 base CLUT, D1 variants 1..4, D2 variants 1..5 (16 x u16 each; absent = 0)"""
    sys.path.insert(0, os.path.join(HERE, "..", ".."))
    sys.argv = sys.argv[:1]
    import inputs, convert
    from levfile import Lev
    from texpages import read_pages
    import tanner_asset as T

    def name(ti, nraw, tp, t):
        try:
            dd = ti.details[tp][t]
            return nraw[dd[1]:nraw.index(bytes(1), dd[1])].decode()
        except Exception:                                 # noqa: BLE001
            return "?"
    d2 = Lev.parse(inputs.read("d2_CHICAGO.LEV"))
    ti, pages = read_pages(d2); nraw = d2.loadtime.get(5).data; d = d2.loadtime.get(convert.L_PALLET).data
    q, table, v2 = 4, [], {}
    while struct.unpack_from("<i", d, q)[0] != -1:
        pal, t, tp, cn = struct.unpack_from("<4i", d, q); q += 16
        if cn == -1:
            c = d[q:q + 32]; q += 32; table.append(c)
        else:
            c = table[cn]
        v2.setdefault(name(ti, nraw, tp, t), {})[pal + 1] = c
    d1 = Lev.parse(inputs.read("d1_LA.lev"))
    ti1, pages1 = read_pages(d1); nraw1 = d1.loadtime.get(5).data; d = d1.loadtime.get(convert.L_PALLET).data
    v1 = {}
    for q in range(4, 4 + 44 * struct.unpack_from("<i", d, 0)[0], 44):
        pal, t, tp = struct.unpack_from("<3i", d, q)
        if pal == -1:
            break
        v1.setdefault(name(ti1, nraw1, tp, t), {})[pal + 1] = d[q + 12:q + 44]
    out = bytearray(b"U2PP" + struct.pack("<2i", 1, len(PED_TEX)))
    for nm in PED_TEX:
        pg, k, _d = T.find_tex(d1, (ti1, pages1), nm)
        out += nm.encode().ljust(8, bytes(1)) + bytes(pages1[pg].cluts[k])
        for v in range(1, 5):
            out += v1.get(nm, {}).get(v, bytes(32))
        for v in range(1, 6):
            out += v2.get(nm, {}).get(v, bytes(32))
    dst = os.path.join(WORK, "u2_pedpal.bin")
    open(dst, "wb").write(out)
    print("pedpal -> %s (%d B): D1 variants %s, D2 variants %s" % (dst, len(out), {n: sorted(v1.get(n, {})) for n in PED_TEX},
                                                                  {n: sorted(v2.get(n, {})) for n in PED_TEX}))


def main():
    if sys.argv[1] == "--pedpal":
        pedpal()
        return
    if sys.argv[1] == "--natural":
        f, m, c = sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
        fr = parse(f, c)
        print("M%d cut %d (natural): -> %s" % (m, c, write(m, c, fr)))
        return
    src = sys.argv[1]
    n = 0
    for f in sorted(os.listdir(src)):
        m = re.match(r"cam_m(\d+)(?:_c\d+_(\d+))?\.txt$", f)
        if not m:
            continue
        mission, cut = int(m.group(1)), int(m.group(2) or 0)
        fr = parse(os.path.join(src, f), cut)
        if not fr:
            continue
        nf = max(fr)
        out = bytearray(b"U2CP" + struct.pack("<4i", 1, mission, cut, nf))
        for k in range(1, nf + 1):
            recs = fr.get(k, [])[:255]
            out.append(len(recs))
            for pt, ty, f1, pal, pad, x, y, z, d in recs:
                out += struct.pack("<BBBBbBBBiiihh", pt & 255, ty & 255, f1 & 255, pal & 255, max(-128, min(127, pad)), 0, 0, 0, x, y, z, d, 0)
        dst = os.path.join(WORK, "u2_cutped_%d_%d.bin" % (mission, cut))
        open(dst, "wb").write(out)
        kinds = sorted({(r[0], r[4]) for v in fr.values() for r in v})
        print("M%d cut %d: %d frames, peds (pedType, padId) %s -> %s (%d B)" % (mission, cut, nf, kinds, os.path.basename(dst), len(out)))
        n += 1
    print("%d files" % n)


if __name__ == "__main__":
    main()
