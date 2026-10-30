"""car_model.py - parse the car models (lump 28) of a Driver 1 / Driver 2 LEV (Design, C157)."""
import struct, sys, hashlib
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parents[2] / "chicago"))
from levfile import Lev
from models import Model, POLY_SIZES


def car_entries(lev_path):
    """{entry: {'clean': bytes|None, 'damage': .., 'low': ..}} for the 13 entries of lump 28."""
    lev = Lev.parse(open(lev_path, "rb").read())
    cm = lev.loadtime.get(28).data
    ents = [struct.unpack_from("<3i", cm, 4 + 12 * i) for i in range(13)]
    base = 4 + 12 * 13
    out = {}
    for i, e in enumerate(ents):
        d = {}
        for k, off in zip(("clean", "damage", "low"), e):
            if off != -1:
                size = struct.unpack_from("<i", cm, base + off)[0]
                d[k] = bytes(cm[base + off + 4: base + off + 4 + size])
        if d.get("clean"):
            out[i] = d
    return out


def decode(model_bytes):
    """-> (verts[(x,y,z)], polys[dict(v=[..], uv=[..]|None, page, id, color)])"""
    m = Model.parse(-1, model_bytes)
    b = model_bytes
    V = [struct.unpack_from("<3h", b, m.vertices + 8 * i) for i in range(m.num_vertices)]
    P, p = [], m.poly_block
    for _ in range(m.num_polys):
        if p >= len(b):
            break
        t = b[p] & 31
        sz = POLY_SIZES.get(t)
        if not sz:
            break
        r = b[p:p + sz]
        q = None
        if t in (4, 10, 20):
            q = dict(v=[r[4], r[5], r[6]], uv=[(r[8], r[9]), (r[10], r[11]), (r[12], r[13])], page=r[1], id=r[2], color=tuple(r[16:19]))
        elif t in (5, 7, 9, 11, 21):
            q = dict(v=list(r[4:8]), uv=[(r[8 + 2 * k], r[9 + 2 * k]) for k in range(4)], page=r[1], id=r[2], color=tuple(r[16:19]))
        elif t == 22:
            q = dict(v=[r[4], r[5], r[6]], uv=[(r[12], r[13]), (r[14], r[15]), (r[16], r[17])], page=r[1], id=r[2], color=tuple(r[20:23]))
        elif t == 23:
            q = dict(v=list(r[4:8]), uv=[(r[12 + 2 * k], r[13 + 2 * k]) for k in range(4)], page=r[1], id=r[2], color=tuple(r[20:23]))
        elif t in (0, 8, 16, 18):
            q = dict(v=list(r[1:4]), uv=None, page=255, id=255, color=tuple(r[8:11]) if sz >= 12 else (128, 128, 128))
        elif t in (1, 17, 19):
            c = r[12:15] if t == 19 else r[8:11]
            q = dict(v=list(r[4:8]), uv=None, page=255, id=255, color=tuple(c))
        if q:
            if q["page"] == 255:
                q["uv"] = None
            if len(q["v"]) == 4 and q["v"][2] == q["v"][3]:
                q["v"] = q["v"][:3]; q["uv"] = q["uv"][:3] if q["uv"] else None
            if all(i < len(V) for i in q["v"]):
                P.append(q)
        p += sz
    return V, P


def digest(model_bytes):
    """geometry hash (vertices + polygon vertex indices / uvs; texture page numbers ignored: they differ per level)"""
    V, P = decode(model_bytes)
    h = hashlib.md5(repr(V).encode())
    h.update(repr([(p["v"], p["color"]) for p in P]).encode())
    return h.hexdigest()[:8]


def paints(lev_path):
    """{(page, id, palette): 32-byte CLUT} from lump 25 (D1: 3 ints + 32 B per entry; D2: 4 ints, CLUT inline when clut_number == -1)."""
    lev = Lev.parse(open(lev_path, "rb").read())
    d = lev.loadtime.get(25).data
    n = struct.unpack_from("<i", d, 0)[0]
    out, p = {}, 4
    if lev.d1:
        for _ in range(n):
            pal, tex, pg = struct.unpack_from("<3i", d, p)
            out[(pg, tex, pal)] = bytes(d[p + 12:p + 44]); p += 44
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
        out[(pg, tex, pal)] = c
    return out


def load_tex(lev_path):
    """(pages {page: 256x256 uint8 index array}, cluts {(page,id): 32 B})"""
    import numpy as np
    from texpages import read_pages
    lev = Lev.parse(open(lev_path, "rb").read())
    ti, pages = read_pages(lev)
    idx, cl = {}, {}
    for pg, P in pages.items():
        a = np.frombuffer(bytes(P.texels), np.uint8).reshape(256, 128)
        full = np.zeros((256, 256), np.uint8)
        full[:, 0::2] = a & 15
        full[:, 1::2] = a >> 4
        idx[pg] = full
        for k, c in enumerate(P.cluts):
            cl[(pg, k)] = c
    return idx, cl
