"""C268 U2 (Infrastructure #78): input files for the stream-car sim harness (chicago/u2/u2_simtest.c), all from the user's
Driver 2 disc into chicago/work/ (git-ignored, never shipped):

    python simdata.py CITY            -> work/u2_d2sf_<city>.bin   Driver 2's surface (d2surf_asset layout, as the plugin's)
                                         work/u2_world_<city>.bin  cell objects + collision boxes (CheckScenaryCollisions)
                                         work/u2_<city>.lcf        car cosmetics (cosmetic.c CosmeticFiles)
                                         work/u2_cut<n>.R          REPLAYS\\CUT<n>.R for the city's missions (cutscene.c)

World layout: 'U2W1', n_models, n_objects; models: n x (index, flags2, shape_flags, bounding_sphere, num_boxes,
num_boxes x COLLISION_PACKET 10 shorts); objects: n x (x, y, z, yang, model) int32, in cell-list order (d2cells.extract
with the setup RECIPE's CHI_C234_LEVEL100 = the objects our converted level keeps)."""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CHI = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, CHI); sys.path.insert(0, HERE)
CUTS = {"chicago": range(1, 10), "havana": range(10, 21), "vegas": range(21, 31), "rio": range(31, 41)}
LCF = {"chicago": "CHICAGO", "havana": "HAVANA", "vegas": "VEGAS", "rio": "RIO"}


def main(city):
    city = city.lower()
    os.environ["CHI_CITY"] = city.upper()
    os.environ["CHI_C234_LEVEL100"] = "1"
    import inputs, cityprofile as cp, d2cells, d2surf_asset, psxiso, offroad
    from levfile import Lev
    work = os.path.join(CHI, "work")
    lev_path = inputs.path(cp.P.lev_day)
    open(os.path.join(work, "u2_d2sf_%s.bin" % city), "wb").write(d2surf_asset.build(lev_path))
    _h, _s, objs, _r = d2cells.extract(lev_path)
    lev = Lev.parse(open(lev_path, "rb").read())
    mem = offroad._models(lev)
    used, mdat = sorted({o.model for o in objs.values()}), []
    for mid in used:
        m = mem.get(mid)
        if m is None:
            continue
        src = mem.get(m.instance_number, m) if m.instance_number >= 0 else m
        boxes = []
        if src.collision_block and src.collision_block + 4 <= len(src.data):
            n = struct.unpack_from("<i", src.data, src.collision_block)[0]
            for j in range(max(0, min(n, 64))):
                o_ = src.collision_block + 4 + 20 * j
                if o_ + 20 <= len(src.data):
                    boxes.append(struct.unpack_from("<10h", src.data, o_))
        if boxes:
            mdat.append(struct.pack("<5i", mid, m.flags2 & 0xFFFF, m.shape_flags & 0xFFFF, m.bounding_sphere, len(boxes))
                        + b"".join(struct.pack("<10h", *b) for b in boxes))
    ob = [struct.pack("<5i", o.x, o.y, o.z, o.yang, o.model) for o in objs.values()]
    open(os.path.join(work, "u2_world_%s.bin" % city), "wb").write(
        struct.pack("<4s2i", b"U2W1", len(mdat), len(ob)) + b"".join(mdat) + b"".join(ob))
    # C671 (#233): the registered Driver 2 disc (was this PC's path only; same files on the dev PC); a CUT file is written only
    # when the disc has it (was: an empty u2_cut<n>.R for a mission without one, e.g. 8, which build_package then packed)
    disc = (inputs.disc_path("d2_disc1", required=False) or inputs.disc_path("d2_disc2", required=False)
            or "D:/recomps/games/Driver 2 (USA) (Disc 1) (v1.1).cue")
    with psxiso.Disc(disc) as d:
        open(os.path.join(work, "u2_%s.lcf" % city), "wb").write(d.get("/DRIVER2/LEVELS/%s.LCF" % LCF[city]))
        for n in CUTS[city]:
            p = "/DRIVER2/REPLAYS/%sCUT%d.R" % ("A/" if n >= 21 else "", n)
            try:
                data = d.get(p)
            except Exception as e:                                # not every mission has a CUT file
                print("no", p, e)
                continue
            open(os.path.join(work, "u2_cut%d.R" % n), "wb").write(data)
    print("%s: %d models with boxes, %d objects" % (city, len(mdat), len(ob)))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "chicago")
