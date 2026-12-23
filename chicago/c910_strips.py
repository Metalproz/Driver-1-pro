"""c910_strips.py - C910 (Infrastructure #414, 23.12.; user probe 83: lane lines on the curved Chicago bridge break off / change
shape in front of the car).

A ground tile's near polygon types (3 bits each in the word at model +0x24, >> 2, first polygon = type 0) 3 and 4 are strips:
Driver 1's near routine 0x800287A4 cuts them with FUN_800277D4 into 4 x 1 pieces ALONG v0 -> v1 (v3 -> v2). In Driver 1's own four
cities v0 -> v1 is the long side of every such strip; Driver 2's data has strips stored the other way round (lane lines, kerbs:
e.g. Chicago DETAIL_CURVE21A / 21B's yellow line, 51 x 1541 units). Those are cut into 4 slivers of the full length: as soon as the
near end is behind the camera, the near emitter FUN_80027E08 (any corner with SZ 0 -> piece skipped) drops the WHOLE line, although
most of the tile is still in front of the car. Driver 2 does not depend on the order (REDRIVER2 tile.c SubdivNxM / makeMesh).

CHI_C910=1 (converter: last step on the finished level bytes, default OFF): such a strip's corners (vertex indices + their (u, v)) are rotated by one place, so v0 -> v1 is
the long side. Same shape, winding, texture and size, no extra polygon or primitive. Level data only (PS1-native).
python c910_strips.py IN.lev OUT.lev   the same edit on a finished (converted) level, byte for byte what the converter writes."""
import math
import os
import struct
import sys

from models import POLY_SIZES

ON = os.environ.get("CHI_C910", "0") == "1"
TILE_FLAGS = 0x2400


def fix(data: bytes, src: bytes = None):
    """one tile model: (data, strips turned); src = the model whose vertices an instanced tile uses"""
    if len(data) < 0x30:
        return data, 0
    flags, _f2, inst = struct.unpack_from("<Hhh", data, 0)
    nv, np_ = struct.unpack_from("<2h", data, 0x0C)
    verts, pblk = struct.unpack_from("<2i", data, 0x10)
    if not flags & TILE_FLAGS or np_ < 2:
        return data, 0
    if inst < 0:
        src = data
    elif not src or len(src) < 0x30:
        return data, 0
    else:
        nv, verts = struct.unpack_from("<h", src, 0x0C)[0], struct.unpack_from("<i", src, 0x10)[0]
    if not 0x28 <= verts <= len(src) - 8 * nv:
        return data, 0
    types = struct.unpack_from("<I", data, 0x24)[0] >> 2
    d, q, n = bytearray(data), pblk, 0
    for k in range(np_):
        if q + 20 > len(d):
            break
        t = d[q] & 31
        near = 0 if k == 0 else (types >> (3 * (k - 1))) & 7
        ix = list(d[q + 4:q + 8])
        if t == 21 and near in (3, 4) and max(ix) < nv:
            p = [struct.unpack_from("<3h", src, verts + 8 * i) for i in ix]
            if math.dist(p[1], p[2]) + math.dist(p[3], p[0]) > math.dist(p[0], p[1]) + math.dist(p[2], p[3]):
                uv = bytes(d[q + 8:q + 16])
                d[q + 4:q + 8] = bytes(ix[1:] + ix[:1])
                d[q + 8:q + 16] = uv[2:] + uv[:2]
                n += 1
        q += POLY_SIZES.get(t, 0) or len(d)
    return bytes(d), n


def patch_level(raw: bytes):
    """a finished Driver 1 format level: (new bytes of the same size, strips, models)"""
    from levfile import Lev
    from mapinfo import MODELS, SPOOLINFO, SpoolInfo
    import models
    raw = bytearray(raw)
    lev = Lev.parse(bytes(raw))
    lt_off, _lt, _tp, _tps, im_off, _ims, sp_off, _sps = struct.unpack_from("<8I", raw, 8)
    allm = {**models.area_models(lev), **models.inmem_models(lev)[0]}
    tot = [0, 0]

    def edit(off, size):
        old = bytes(raw[off:off + size])
        inst = struct.unpack_from("<h", old, 4)[0] if size >= 0x30 else -1
        new, n = fix(old, allm[inst].data if inst >= 0 and inst in allm else None)
        if n:
            raw[off:off + size] = new
            tot[0] += n
            tot[1] += 1
    body = lev.inmem.get(MODELS).data
    at = raw.find(body, im_off)
    assert at > 0 and raw.count(body) == 1
    p = at + 4
    for _ in range(struct.unpack_from("<i", body, 0)[0]):
        n = struct.unpack_from("<i", raw, p)[0]
        p += 4
        if n > 0:
            edit(p, n)
            p += n
    sp = SpoolInfo.parse(lev.inmem.get(SPOOLINFO).data)
    for a in {(x[1], x[4]) for x in sp.areas}:
        blk = sp_off + a[0] * 2048
        tail = blk + (a[1] - 1) * 2048
        if not a[1] or tail + 2048 > len(raw):
            continue
        k = struct.unpack_from("<H", raw, tail)[0]
        if k > 1000:
            continue
        p = blk
        for _ in range(k):
            n = struct.unpack_from("<i", raw, p)[0]
            p += 4
            if n < 0 or p + n > tail + 2048:
                break
            if n:
                edit(p, n)
                p += n
    return bytes(raw), tot[0], tot[1]


def main(src, dst):
    out, strips, n = patch_level(open(src, "rb").read())
    open(dst, "wb").write(out)
    print("C910: %d strips turned in %d models -> %s" % (strips, n, dst))


if __name__ == "__main__":
    main(*sys.argv[1:3])
