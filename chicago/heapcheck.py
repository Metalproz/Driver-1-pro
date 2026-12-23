"""C902 (Infrastructure #401, 23.12.2026): offline level heap budget of a converted Driver 2 level (build check for C760).

Driver 1's level loader puts everything of a level on one growing heap (0x80115600 -> word 0x80097098) and never checks its end; the next
owner is the mission file DTx.BIN at 0x801F8BBC. The level-dependent blocks, from the loader's own code:
  FUN_8002258C  the INMEMORY lump, rounded up to 2048 B
  FUN_800346C8  the model spool buffer (SPOOLINFO +0 x 2048, at least 0x10000) + 4 region buffers (each rounded up to 2048 B)
  0x80039748    InitCellData: region_size^2 x 8 + 4 B per cell slot (a Driver 2 level's cell objects are in mod memory, not here)
The rest (REST) = road tables, tile lists, model table, music header, pedestrians, mission block: measured heap end minus the blocks above =
0x33C5C..0x37C78 in Chicago / Havana / Las Vegas / Rio (devtest/infra401/c902/fit.txt); 0x38000 = above all of them.
CHI_C902=1 (build, default OFF): a level with less than MARGIN left stops the build. usage: heapcheck.py LEV.."""
import os
import struct

HEAP, DTX, REST = 0x80115600, 0x801F8BBC, 0x38000
MARGIN = int(os.environ.get("CHI_C902_MARGIN", "0x4000"), 0)     # 16 KB (C760's proposal)


def level_bytes(path: str) -> int:
    import levfile
    import mapinfo
    lev = levfile.Lev.parse(open(path, "rb").read())
    sp = mapinfo.SpoolInfo.parse(lev.inmem.get(mapinfo.SPOOLINFO).data)
    region = mapinfo.MapHeader.parse(lev.loadtime.get(mapinfo.MAP).data).region_size
    up = lambda n: (n + 0x7FF) & ~0x7FF
    return up(lev.sizes["inmem"]) + max(sp.model_spool_buffer_size << 11, 0x10000) + sum(up(n) for n in sp.pvs_sizes) \
        + region * region * 8 + 4 * sum(sp.cell_slots)


def left(path: str) -> int:
    return DTX - (HEAP + level_bytes(path) + REST)


def check(paths) -> None:
    if os.environ.get("CHI_C902") != "1":
        return
    for p in dict.fromkeys(q for q in paths if q):
        n = left(p)
        print("C902 level heap: %s at least %d B free before the mission file (margin %d)" % (os.path.basename(p), n, MARGIN))
        if n < MARGIN:
            raise SystemExit("C902: %s: only %d B of level heap left before the mission file 0x801F8BBC, margin %d (make the level's "
                             "resident models / region buffers smaller)" % (p, n, MARGIN))


if __name__ == "__main__":
    import sys
    for a in sys.argv[1:]:
        print("%-36s %7d B free (margin %d)" % (os.path.basename(a), left(a), MARGIN))
