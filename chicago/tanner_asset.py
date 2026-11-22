"""tanner_asset.py - C204 stage 1c: Driver 2's Tanner (models, textures, motion capture, voice bank) read from the
player's Driver 2 disc (inputs.py: d2_CHICAGO.LEV day = the single source, identical in every D2 city; d2_VOICES2.BLK)
into one "TPK1" file for the package. Disc-derived: lives in work/ / the package only, never in git.

    python tanner_asset.py [OUT]        (default work/tanner.tpk)

TPK1 = b"TPK1" + u32 chunk count + chunks (4-char id, u32 size, data padded to 4):
  INFO  u32 version 1, u32 scale (132 = x1.32, Driver 1 world), u32 parts, then per part a 16-byte name
  MDLS  per part: u32 size + the Driver 2 MODEL (36-byte header, SVECTOR vertices x1.32, FT3 / FT4 polygons) with
        texture_set = 0xFA (the plugin's own block) and texture_id = 0 (TAN8F) / 1 (TANFLIP3), UVs moved into the block
  TEXB  u16 width 128, u16 height 64 (4-bit texels: TAN8F at u 0..63, TANFLIP3 at u 64..127), 4096 bytes (low nibble
        first), then 2 CLUTs x 32 bytes (TAN8F, TANFLIP3)
  MOCP  u32 count 8 (actions WALK RUN BACK GETINCAR GETOUTCAR TIME PRESSBUTTON SIT), per lump u32 size + data; bind
        positions and root positions x1.32 (rotations unchanged)
  SNDT  VOICES2.BLK bank 66 as stored (u32 n, n x {addr, len, loop, rate}, VAG data): s0 / s1 footsteps, s2 door open,
        s3 door close, s4 engine start, s5 'Hey!'
Driver 2 references: pedest.c InitTanner (part names), motion_c.c (skeleton lumps), gamesnd.c (bank 66)."""
from __future__ import annotations

import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import inputs                                     # noqa: E402
from levfile import Lev                           # noqa: E402
from models import inmem_models, model_names, POLY_SIZES   # noqa: E402
from texpages import read_pages                   # noqa: E402

PARTS = ["TORSO", "HEAD", "U_ARM_RIGHT", "L_ARM_RIGHT", "HAND_RIGHT", "THIGH_RIGHT", "CALF_RIGHT", "FOOT_LEFT",
         "U_ARM_LEFT", "L_ARM_LEFT", "HAND_LEFT", "THIGH_LEFT", "CALF_LEFT", "FOOT_RIGHT", "NECK", "HIPS", "BAG"]
TEXTURES = ["TAN8F", "TANFLIP3"]
SCALE = 132
SET_ID = 0xFA


def sc(v: int) -> int:
    return int(round(v * SCALE / 100.0))


def find_tex(lev, pages, name):
    from textures import TexInfo  # noqa: F401  (read_pages already parsed it)
    ti = pages[0]
    nraw = lev.loadtime.get(5).data
    for pg, dets in enumerate(ti.details):
        for k, d in enumerate(dets):
            nm = nraw[d[1]:nraw.index(b"\0", d[1])].decode("latin-1")
            if nm == name and pg in pages[1]:
                return pg, k, d
    raise SystemExit("texture %s not in the Driver 2 level" % name)


def convert_model(data: bytes, tex: dict) -> bytes:
    """Scale vertices, move texture refs into the TPK block."""
    out = bytearray(data)
    hdr = struct.unpack_from("<3hBB4h5i", data, 0)
    nverts, npolys, vtx, poly = hdr[7], hdr[8], hdr[9], hdr[10]
    for i in range(nverts):
        x, y, z, pad = struct.unpack_from("<4h", data, vtx + 8 * i)
        struct.pack_into("<4h", out, vtx + 8 * i, sc(x), sc(y), sc(z), pad)
    struct.pack_into("<h", out, 8, sc(hdr[5]))    # bounding sphere (offset 8; 10 = num_point_normals)
    p = poly
    for _ in range(npolys):
        t = data[p] & 31
        size = POLY_SIZES.get(t)
        if t not in (20, 21) or size is None:
            raise SystemExit("unexpected Tanner polygon type %d" % t)
        key = (data[p + 1], data[p + 2])
        if key not in tex:
            raise SystemExit("polygon uses texture %s, not a Tanner texture" % (key,))
        slot, (tx, ty) = tex[key]
        out[p + 1] = SET_ID
        out[p + 2] = slot
        for k in range(4 if t == 21 else 3):
            u, v = data[p + 8 + 2 * k], data[p + 9 + 2 * k]
            nu, nv = u - tx + 64 * slot, v - ty
            if not (0 <= nu < 128 and 0 <= nv < 64):
                raise SystemExit("uv outside the texture (%d, %d)" % (u, v))
            out[p + 8 + 2 * k], out[p + 9 + 2 * k] = nu, nv
        p += size
    return bytes(out)


def scale_mocap(d: bytes) -> bytes:
    if (len(d) - 146) % 144:
        raise SystemExit("unexpected motion lump size %d" % len(d))
    out = bytearray(d)
    for i in range(22):
        o = 14 + 6 * i
        struct.pack_into("<3h", out, o, *(sc(v) for v in struct.unpack_from("<3h", d, o)))
    for f in range((len(d) - 146) // 144):
        o = 146 + 144 * f
        struct.pack_into("<3h", out, o, *(sc(v) for v in struct.unpack_from("<3h", d, o)))
    return bytes(out)


# C378 (Infrastructure #121): Driver 2's Jericho (pedest.c InitTanner pmJerichoModels, motion_c.c SetSkelModelPointers
# OTHER_MODEL: JOINT_1 / HEAD / LELBOW / LHAND / RELBOW / RHAND, LHIP none, the rest Tanner's) from the Havana level (also in
# Las Vegas): chunk JERI = the 6 parts as MDLS (x1.32), their polygons' set byte = SET_ID, texture byte = 2 + the texture
# (JERICOAT / SIDEFACE / FRNTFACE), UVs texture-local; chunk JTEX = u16 count, per texture u16 w, h, h rows of w / 2 bytes
# (4-bit), then its 16-colour CLUT (32 bytes). Disc-derived like the rest of the TPK (never shipped / committed).
JERI_PARTS = ["JERI_TORSO", "JERI_HEAD", "JERI_U_ARM_LEFT", "JERI_L_ARM_LEFT", "JERI_U_ARM_RIGHT", "JERI_L_ARM_RIGHT"]
JERI_TEXTURES = ["JERICOAT", "SIDEFACE", "FRNTFACE"]


def convert_jeri(data: bytes, tex: dict) -> bytes:
    out = bytearray(data)
    hdr = struct.unpack_from("<3hBB4h5i", data, 0)
    nverts, npolys, vtx, poly = hdr[7], hdr[8], hdr[9], hdr[10]
    for i in range(nverts):
        x, y, z, pad = struct.unpack_from("<4h", data, vtx + 8 * i)
        struct.pack_into("<4h", out, vtx + 8 * i, sc(x), sc(y), sc(z), pad)
    struct.pack_into("<h", out, 8, sc(hdr[5]))
    p = poly
    for _ in range(npolys):
        t = data[p] & 31
        size = POLY_SIZES.get(t)
        if t not in (20, 21) or size is None:
            raise SystemExit("unexpected Jericho polygon type %d" % t)
        key = (data[p + 1], data[p + 2])
        if key not in tex:
            raise SystemExit("Jericho polygon uses texture %s" % (key,))
        slot, (tx, ty, w, h) = tex[key]
        out[p + 1] = SET_ID
        out[p + 2] = 2 + slot
        for k in range(4 if t == 21 else 3):
            u, v = data[p + 8 + 2 * k], data[p + 9 + 2 * k]
            nu, nv = u - tx, v - ty
            if not (0 <= nu < w and 0 <= nv < h):
                raise SystemExit("Jericho uv outside the texture (%d, %d)" % (u, v))
            out[p + 8 + 2 * k], out[p + 9 + 2 * k] = nu, nv
        p += size
    return bytes(out)


def build_jeri():
    lev = Lev.parse(inputs.read("d2_HAVANA.LEV"))
    names = model_names(lev)
    mem = inmem_models(lev)
    mem = mem[0] if isinstance(mem, tuple) else mem
    ti, pages = read_pages(lev)
    tex, jtex = {}, struct.pack("<H", len(JERI_TEXTURES))
    for slot, nm in enumerate(JERI_TEXTURES):
        pg, k, d = find_tex(lev, (ti, pages), nm)
        x, y, w, h = d[2:]
        tex[(pg, k)] = (slot, (x, y, w, h))
        rows = pages[pg].rect(x, y, w, h)
        blk = bytearray(w // 2 * h)
        for j, row in enumerate(rows):
            for i, v in enumerate(row):
                b = blk[j * (w // 2) + (i >> 1)]
                blk[j * (w // 2) + (i >> 1)] = ((b & 0x0F) | (v << 4)) if i & 1 else ((b & 0xF0) | v)
        jtex += struct.pack("<2H", w, h) + bytes(blk) + bytes(pages[pg].cluts[k])
    mdls = b""
    for nm in JERI_PARTS:
        m = convert_jeri(mem[names.index(nm)].data, tex)
        mdls += struct.pack("<I", len(m)) + m + bytes((-len(m)) & 3)
    return mdls, jtex


def chunk(cid: bytes, data: bytes) -> bytes:
    pad = (-len(data)) & 3
    return cid + struct.pack("<I", len(data)) + data + b"\0" * pad


def build() -> bytes:
    lev = Lev.parse(inputs.read("d2_CHICAGO.LEV"))
    names = model_names(lev)
    mem = inmem_models(lev)
    mem = mem[0] if isinstance(mem, tuple) else mem
    ti, pages = read_pages(lev)
    tex, texels, cluts = {}, [bytearray(64 * 64) for _ in TEXTURES], []
    for slot, nm in enumerate(TEXTURES):
        pg, k, d = find_tex(lev, (ti, pages), nm)
        x, y, w, h = d[2:]
        if (w, h) != (64, 64):
            raise SystemExit("%s is %dx%d, expected 64x64" % (nm, w, h))
        tex[(pg, k)] = (slot, (x, y))
        rows = pages[pg].rect(x, y, 64, 64)
        texels[slot] = rows
        cluts.append(bytes(pages[pg].cluts[k]))
    blk = bytearray(128 * 64 // 2)
    for slot in range(2):
        for j, row in enumerate(texels[slot]):
            for i, v in enumerate(row):
                xx = 64 * slot + i
                b = blk[j * 64 + (xx >> 1)]
                blk[j * 64 + (xx >> 1)] = ((b & 0x0F) | (v << 4)) if xx & 1 else ((b & 0xF0) | v)
    info = struct.pack("<3I", 1, SCALE, len(PARTS))
    mdls = b""
    for nm in PARTS:
        info += nm.encode().ljust(16, b"\0")
        if nm not in names or names.index(nm) not in mem:
            mdls += struct.pack("<I", 0)                      # BAG: absent in every Driver 2 city (D2 draws without it)
            continue
        m = convert_model(mem[names.index(nm)].data, tex)
        mdls += struct.pack("<I", len(m)) + m + b"\0" * ((-len(m)) & 3)
    lumps = [l.data for l in lev.loadtime.lumps if l.type == 22][:8]
    mocp = struct.pack("<I", len(lumps)) + b"".join(struct.pack("<I", len(x)) + scale_mocap(x) + b"\0" * ((-len(x)) & 3)
                                                   for x in lumps)
    v2 = inputs.read("d2_VOICES2.BLK")
    offs = struct.unpack_from("<73I", v2, 0)
    sndt = v2[offs[66]:offs[67]]
    texb = struct.pack("<2H", 128, 64) + bytes(blk) + b"".join(cluts)
    body = [chunk(b"INFO", info), chunk(b"MDLS", mdls), chunk(b"TEXB", texb), chunk(b"MOCP", mocp), chunk(b"SNDT", sndt)]
    try:                                                  # C378: Jericho (Havana level; a missing disc keeps Tanner only)
        jm, jt = build_jeri()
        body += [chunk(b"JERI", jm), chunk(b"JTEX", jt)]
    except Exception as e:                                # noqa: BLE001
        print("tanner_asset: no Jericho (%s)" % e)
    return b"TPK1" + struct.pack("<I", len(body)) + b"".join(body)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "work", "tanner.tpk")
    data = build()
    with open(out, "wb") as f:
        f.write(data)
    print("tanner_asset: %s, %d bytes" % (out, len(data)))


if __name__ == "__main__":
    main()
