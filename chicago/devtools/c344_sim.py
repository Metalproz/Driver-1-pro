"""C344 / C346 (Infrastructure #111): offline model of Driver 1's near ground-tile sort, for EVERY ground-tile placement of a
converted Driver 2 level, before (Driver 1: one slot per tile = centre depth >> 3 + TB bias) and after exe c344 (Driver 2:
every 4 x 4 / 2 x 2 piece at its own avg depth >> 3 + 176 / grass 302 / type-3 99).

A view = the player's car standing on the level's ground at (x, z) with heading h, the chase camera behind it (calibrated
from in-game samples: c344_tiles points.jsonl 'cam'). Per view: every tile placement whose origin depth < 2000 (Driver 1's
near band) is cut into its pieces (bilinear 4 corners, C255BIL), each piece gets its OT slot (old / new rule) and its screen
quad; the car = a box (L x W x H) whose visible faces get their own slots (avg depth >> 3). A piece paints over the car where
its screen quad overlaps a car face drawn BEFORE it (higher slot = drawn earlier; equal slots: the car is inserted later =
drawn first, Driver 1's LIFO OT) - counted in pixels on a 512 x 240 grid.

python c344_sim.py LEV [--views N | --all] [--heads 4] [--out FILE] [--car L,W,H] [--cam FILE]
"""
from __future__ import annotations
import json, math, os, struct, sys
from collections import defaultdict
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import d1cells                                       # noqa: E402
from mapinfo import MODELS                           # noqa: E402
from d1models import VERT_OFF                        # noqa: E402

# Driver 1 TB biases in a Driver 2 city (C255 plugin): road (shape 0x2000) idx0 / idx1, other idx0 / idx1
TB = {True: (0xA5, 0x65), False: (0x85, 0x45)}
NEW = dict(R=176, G=302, D=99)
GRASS_BIT = 0x0400


def load_models(levo, sp):
    """{model id: raw bytes} from the in-memory pack and every area's spooled models"""
    out = {}
    raw = levo.inmem.get(MODELS).data
    cnt = struct.unpack_from("<i", raw, 0)[0]; p = 4
    for i in range(cnt):
        n = struct.unpack_from("<i", raw, p)[0]; p += 4
        if n > 0:
            out[i] = raw[p:p + n]; p += n
    for area in sp.areas:
        mo, ms = area[1], area[4]
        if not ms:
            continue
        blk = levo.spooled[mo * 2048:(mo + ms) * 2048]
        tail = blk[(ms - 1) * 2048:]
        k = struct.unpack_from("<H", tail, 0)[0]
        if k > 1500 or 2 + 2 * k > len(tail):
            continue
        q = 0
        try:
            for mid in struct.unpack_from("<%dH" % k, tail, 2):
                n = struct.unpack_from("<i", blk, q)[0]; q += 4
                if n > 0:
                    out.setdefault(mid, blk[q:q + n]); q += n
        except struct.error:
            pass
    return out


class TileModel:
    def __init__(self, mid, d, vd=None):
        self.id = mid
        self.shape, self.flags2 = struct.unpack_from("<HH", d, 0)
        self.radius = struct.unpack_from("<h", d, 8)[0]
        nv, npoly = struct.unpack_from("<HH", d, 0x0C)
        voff, poff = struct.unpack_from("<ii", d, 0x10)
        if vd is not None:                             # instanced: the vertices of the source model
            nv = struct.unpack_from("<H", vd, 0x0C)[0]; vsrc, voff = vd, struct.unpack_from("<i", vd, 0x10)[0]
        else:
            vsrc = d
        self.verts = np.array([struct.unpack_from("<3h", vsrc, voff + 8 * i) for i in range(nv)], float) if nv else np.zeros((0, 3))
        types = struct.unpack_from("<I", d, 0x24)[0] >> 2 if len(d) >= 0x28 else 0
        self.polys = []                                # (vertex idx x4 (v0 v1 v2 v3 in D1 order), near type)
        q = poff
        from models import POLY_SIZES
        for k in range(npoly):
            if q >= len(d):
                break
            t = d[q] & 31
            ntype = 0 if k == 0 else (types >> (3 * (k - 1))) & 7 if k <= 10 else 0
            if t in (9, 11, 21):
                o = VERT_OFF[t]
                vi = list(d[q + o:q + o + 4])
                if max(vi) < nv:
                    self.polys.append((vi, ntype))
            elif t in (8, 10, 20):
                o = VERT_OFF[t]
                vi = list(d[q + o:q + o + 3])
                if max(vi) < nv:
                    self.polys.append((vi + [vi[2]], 2))
            q += POLY_SIZES.get(t, 0) or 1000000
        self.road = bool(self.shape & 0x2000)
        self.water = bool(self.shape & 0x80)
        self.grass = bool(self.flags2 & GRASS_BIT)


def load_level(path):
    levo, hdr, sp, strad, regions = d1cells.extract(path)
    objs, refs, _ = d1cells.unique_objects(hdr, sp, strad, regions)
    raw = load_models(levo, sp)
    models, tiles = {}, []
    for o in objs.values():
        d = raw.get(o.model)
        if d is None:
            continue
        fl = struct.unpack_from("<H", d, 0)[0]
        if not fl & 0x2400:
            continue
        if o.model not in models:
            inst = struct.unpack_from("<h", d, 4)[0]
            try:
                models[o.model] = TileModel(o.model, d, raw.get(inst) if inst >= 0 and inst != o.model else None)
            except struct.error:
                continue
        tiles.append((o.x, getattr(o, "y", 0), o.z, getattr(o, "yang", 0) & 63, o.model))
    return models, tiles


def rot_y(yang):
    a = yang * 2 * math.pi / 64
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


# ---- camera / car (calibrated from in-game samples, c344_tiles 'cam': eye 800 behind the car's centre and 610 above it,
#      pitch 157/4096 down, x row scaled 1.6, H 256, screen centre (256, 120); corners: 1040 x 370 contact rectangle) ----
CAM_BACK, CAM_UP, PITCH, XS, H, OFX, OFY = 1800.0, 450.0, 157.0 / 4096, 1.6, 256.0, 256.0, 120.0
CAR_L, CAR_W, CAR_H = 1040.0, 370.0, 200.0
ZNEAR = 16.0


def camera(pos, hdeg):
    h = math.radians(hdeg)
    f = np.array([math.sin(h), 0.0, math.cos(h)])
    r = np.array([math.cos(h), 0.0, -math.sin(h)])
    sp = PITCH; cp = math.sqrt(1 - sp * sp)
    up = np.array([0.0, cp, 0.0]) - sp * f
    fw = cp * f + np.array([0.0, sp, 0.0])
    M = np.stack([XS * r, up, fw])
    eye = np.asarray(pos, float) - CAM_BACK * f + np.array([0.0, -CAM_UP, 0.0])
    return M, eye


def to_cam(M, eye, w):
    return (M @ (np.asarray(w, float) - eye).T).T


def clip_poly(c):
    """Sutherland-Hodgman against z >= ZNEAR (camera space), returns list of points"""
    out = []
    n = len(c)
    for i in range(n):
        a, b = c[i], c[(i + 1) % n]
        ia, ib = a[2] >= ZNEAR, b[2] >= ZNEAR
        if ia:
            out.append(a)
        if ia != ib:
            t = (ZNEAR - a[2]) / (b[2] - a[2])
            out.append(a + t * (b - a))
    return out


def project(pts):
    return [(OFX + H * p[0] / p[2], OFY + H * p[1] / p[2]) for p in pts]


def car_faces(pos, hdeg, ground_y, M, eye, L=None, W=None, Hh=None):
    """visible box faces of the car: [(slot, screen polygon)], slot = avg corner depth >> 3"""
    L, W, Hh = L or CAR_L, W or CAR_W, Hh or CAR_H
    h = math.radians(hdeg)
    f = np.array([math.sin(h), 0.0, math.cos(h)]); r = np.array([math.cos(h), 0.0, -math.sin(h)])
    c0 = np.array([pos[0], ground_y, pos[2]])
    corners = {}
    for sx in (-1, 1):
        for sz in (-1, 1):
            for sy in (0, 1):
                corners[(sx, sy, sz)] = c0 + sx * W / 2 * r + sz * L / 2 * f + np.array([0.0, -sy * Hh, 0.0])
    faces = [[(-1, 1, -1), (1, 1, -1), (1, 1, 1), (-1, 1, 1)],          # top
             [(-1, 0, -1), (1, 0, -1), (1, 1, -1), (-1, 1, -1)],        # rear
             [(-1, 0, 1), (1, 0, 1), (1, 1, 1), (-1, 1, 1)],            # front
             [(-1, 0, -1), (-1, 0, 1), (-1, 1, 1), (-1, 1, -1)],        # left
             [(1, 0, -1), (1, 0, 1), (1, 1, 1), (1, 1, -1)]]            # right
    out = []
    for fc in faces:
        w = np.array([corners[k] for k in fc])
        c = to_cam(M, eye, w)
        if (c[:, 2] < ZNEAR).any():
            continue
        out.append((int(c[:, 2].mean()) >> 3, project(c)))
    return out


class Level:
    def __init__(self, path):
        self.models, self.tiles = load_level(path)
        self.T = np.array([t[:3] for t in self.tiles], float)
        self.grid = defaultdict(list)
        for k, (x, y, z, yang, mid) in enumerate(self.tiles):
            self.grid[(int(x) >> 12, int(z) >> 12)].append(k)
        self.world = {}

    def world_polys(self, k):
        """world-space quads of placement k: [(4x3 array, near type)]"""
        if k in self.world:
            return self.world[k]
        x, y, z, yang, mid = self.tiles[k]
        m = self.models[mid]
        R = rot_y(yang)
        w = (R @ m.verts.T).T + np.array([x, y, z]) if len(m.verts) else m.verts
        out = [(w[vi], nt) for vi, nt in m.polys]
        self.world[k] = out
        if len(self.world) > 200000:
            self.world.clear()
        return out

    def near(self, x, z, r):
        g = (int(r) >> 12) + 1
        cx, cz = int(x) >> 12, int(z) >> 12
        out = []
        for i in range(cx - g - 1, cx + g + 2):
            for j in range(cz - g - 1, cz + g + 2):
                out += self.grid.get((i, j), [])
        return out


def pieces(q, n):
    """n x n bilinear pieces of quad q (D1 corner order v0 v1 v2 v3 -> grid A=v0, B=v1, C=v2, D=v3)"""
    A, B, C, D = q
    out = []
    for i in range(n):
        for j in range(n):
            def P(u, v):
                return (1 - u) * (1 - v) * A + u * (1 - v) * B + u * v * C + (1 - u) * v * D
            u0, u1, v0, v1 = i / n, (i + 1) / n, j / n, (j + 1) / n
            out.append(np.array([P(u0, v0), P(u1, v0), P(u1, v1), P(u0, v1)]))
    return out


def view(lv, pos, hdeg, ground_y, rules=("old", "new"), raster=True):
    """-> {rule: covered car pixels, rule + '_n': covering pieces} for one car pose"""
    from PIL import Image, ImageDraw
    M, eye = camera(pos, hdeg)
    faces = car_faces(pos, hdeg, ground_y, M, eye)
    if not faces:
        return None
    cmax = max(s for s, _ in faces)
    xs = [p[0] for _, poly in faces for p in poly]; ys = [p[1] for _, poly in faces for p in poly]
    box = (max(0, int(min(xs))), max(0, int(min(ys))), min(511, int(max(xs)) + 1), min(239, int(max(ys)) + 1))
    if box[2] <= box[0] or box[3] <= box[1]:
        return None
    cands = {r: [] for r in rules}
    for k in lv.near(eye[0], eye[2], 6000):
        x, y, z, yang, mid = lv.tiles[k]
        m = lv.models[mid]
        dep = to_cam(M, eye, [(x, y, z)])[0][2]
        if dep >= 2000:                                        # Driver 1's near band (origin depth); mid / far tiles sort >= 250 + 69
            continue
        if (m.water and not m.shape & 0x400):
            continue                                           # Driver 1's fixed water slots (drawn first)
        d8 = max(int(dep), 8) >> 3
        i0, i1 = TB[m.road]
        for q, nt in lv.world_polys(k):
            n = 4 if nt in (0, 1) else 2 if nt in (3, 4) else 1
            for pc in (pieces(q, n) if n > 1 else [q]):
                c = to_cam(M, eye, pc)
                if (c[:, 2] < 1).all():
                    continue
                avg = int(np.clip(c[:, 2], 0, 65535).sum()) >> 5
                for rule in rules:
                    if rule == "old":
                        slot = min(d8 + (i0 - 4 if nt == 0 else i1), 0xFFF)
                    else:
                        b = NEW["D"] if nt == 3 else (NEW["G"] if (m.grass or m.water) else NEW["R"])
                        slot = min(avg + b, 0xFFF)
                    if slot <= cmax:
                        cands[rule].append((slot, c))
    res = {}
    for rule in rules:
        res[rule + "_n"] = len(cands[rule])
        if not raster or not cands[rule]:
            res[rule] = 0
            continue
        W, Hh = box[2] - box[0] + 1, box[3] - box[1] + 1
        car = Image.new("I", (W, Hh), 0); dc = ImageDraw.Draw(car)
        for s, poly in sorted(faces, key=lambda t: -t[0]):          # far faces first
            dc.polygon([(px - box[0], py - box[1]) for px, py in poly], fill=s + 1)
        carslot = np.asarray(car, dtype=np.int32)
        cov = np.zeros_like(carslot, dtype=bool)
        for s, c in cands[rule]:
            pts = clip_poly(list(c))
            if len(pts) < 3:
                continue
            im = Image.new("1", (W, Hh), 0)
            ImageDraw.Draw(im).polygon([(px - box[0], py - box[1]) for px, py in project(pts)], fill=1)
            m = np.asarray(im, dtype=bool)
            cov |= m & (carslot > 0) & (carslot - 1 >= s)
        res[rule] = int(cov.sum())
    res["car_px"] = None
    return res


def surfaces(lv, x, z):
    """y of every tile polygon under (x, z) (bilinear-free: plane of the quad's 3 nearest corners) - sorted"""
    out = []
    for k in lv.near(x, z, 4096):
        for q, _nt in lv.world_polys(k):
            p2 = q[:, [0, 2]]
            inside = True
            sgn = 0
            for i in range(4):
                a, b = p2[i], p2[(i + 1) % 4]
                cr = (b[0] - a[0]) * (z - a[1]) - (b[1] - a[1]) * (x - a[0])
                if cr != 0:
                    if sgn == 0:
                        sgn = 1 if cr > 0 else -1
                    elif (cr > 0) != (sgn > 0):
                        inside = False; break
            if inside:
                a, b, c = q[0], q[1], q[2]
                n = np.cross(b - a, c - a)
                if abs(n[1]) > 1e-6:
                    out.append(a[1] - (n[0] * (x - a[0]) + n[2] * (z - a[2])) / n[1])
    return sorted(out)


# ---- fast path: pieces precomputed per model (model space), vectorised per placement ----
ROT = [rot_y(k) for k in range(64)]


def model_pieces(m):
    if hasattr(m, "_pc"):
        return m._pc
    pcs, nts = [], []
    for vi, nt in m.polys:
        q = m.verts[vi]
        n = 4 if nt in (0, 1) else 2 if nt in (3, 4) else 1
        for pc in (pieces(q, n) if n > 1 else [q]):
            pcs.append(pc); nts.append(nt)
    m._pc = (np.array(pcs) if pcs else np.zeros((0, 4, 3)), np.array(nts, int))
    return m._pc


def view_fast(lv, pos, hdeg, ground_y, raster=True):
    """as view(), vectorised; returns dict(old, new, old_n, new_n, tiles_old=[placement ids covering], tiles_new=[...])"""
    from PIL import Image, ImageDraw
    M, eye = camera(pos, hdeg)
    faces = car_faces(pos, hdeg, ground_y, M, eye)
    if not faces:
        return None
    cmax = max(s for s, _ in faces)
    xs = [p[0] for _, poly in faces for p in poly]; ys = [p[1] for _, poly in faces for p in poly]
    box = (max(0, int(min(xs))), max(0, int(min(ys))), min(511, int(max(xs)) + 1), min(239, int(max(ys)) + 1))
    if box[2] <= box[0] or box[3] <= box[1]:
        return None
    ks = lv.near(eye[0], eye[2], 6000)
    if not ks:
        return dict(old=0, new=0, old_n=0, new_n=0, tiles_old=[], tiles_new=[])
    org = lv.T[ks]
    dep = to_cam(M, eye, org)[:, 2]
    cand = {"old": [], "new": []}
    for k, d in zip(ks, dep):
        if d >= 2000:
            continue
        x, y, z, yang, mid = lv.tiles[k]
        m = lv.models[mid]
        if m.water and not m.shape & 0x400:
            continue
        pc, nts = model_pieces(m)
        if not len(pc):
            continue
        w = pc @ ROT[yang].T + np.array([x, y, z])
        c = (w - eye) @ M.T                                   # (P, 4, 3) camera space
        zc = c[:, :, 2]
        live = ~(zc < 1).all(1)
        avg = (np.clip(zc, 0, 65535).astype(np.int64).sum(1)) >> 5
        d8 = max(int(d), 8) >> 3
        i0, i1 = TB[m.road]
        old = np.minimum(np.where(nts == 0, d8 + i0 - 4, d8 + i1), 0xFFF)
        b = np.where(nts == 3, NEW["D"], NEW["G"] if (m.grass or m.water) else NEW["R"])
        new = np.minimum(avg + b, 0xFFF)
        zz = np.maximum(zc, ZNEAR)
        sx = OFX + H * c[:, :, 0] / zz; sy = OFY + H * c[:, :, 1] / zz
        front = (zc >= ZNEAR).all(1)                           # fully in front: exact bbox; else keep (clipped later)
        inbox = ~front | ((sx.max(1) >= box[0]) & (sx.min(1) <= box[2]) & (sy.max(1) >= box[1]) & (sy.min(1) <= box[3]))
        for rule, sl in (("old", old), ("new", new)):
            for j in np.where(live & inbox & (sl <= cmax))[0]:
                cand[rule].append((int(sl[j]), c[j], k))
    res = dict(old_n=len(cand["old"]), new_n=len(cand["new"]))
    W, Hh = box[2] - box[0] + 1, box[3] - box[1] + 1
    carslot = None
    for rule in ("old", "new"):
        res["tiles_" + rule] = []
        if not raster or not cand[rule]:
            res[rule] = 0
            continue
        if carslot is None:
            car = Image.new("I", (W, Hh), 0); dc = ImageDraw.Draw(car)
            for s, poly in sorted(faces, key=lambda t: -t[0]):
                dc.polygon([(px - box[0], py - box[1]) for px, py in poly], fill=s + 1)
            carslot = np.asarray(car, dtype=np.int32)
        cov = np.zeros(carslot.shape, dtype=bool)
        hit = set()
        for s, c, k in cand[rule]:
            pts = clip_poly(list(c))
            if len(pts) < 3:
                continue
            im = Image.new("1", (W, Hh), 0)
            ImageDraw.Draw(im).polygon([(px - box[0], py - box[1]) for px, py in project(pts)], fill=1)
            mm = np.asarray(im, dtype=bool) & (carslot > 0) & (carslot - 1 >= s)
            if mm.any():
                hit.add(k)
                cov |= mm
        res[rule] = int(cov.sum())
        res["tiles_" + rule] = sorted(hit)
    return res


# ---- batch: every tile placement x HEADS headings (multiprocessing) ----
_LV = None


def _init(path):
    global _LV
    _LV = Level(path)


def _views(args):
    ks, heads, minpx = args
    out = []
    for k in ks:
        polys = _LV.world_polys(k)
        if not polys:
            continue
        allv = np.concatenate([q for q, _ in polys])
        cx, cy, cz = allv.mean(0)
        sf = surfaces(_LV, cx, cz)
        if sf and min(sf) < cy - 150:                     # another ground lies over this spot (deck / street over a sunken
            out.append((k, None, 0, 0, [], []))           # tile): the car could not stand here unseen -> not a view
            continue
        for h in heads:
            r = view_fast(_LV, (cx, cy, cz), h, cy)
            if r is None:
                continue
            out.append((k, h, r["old"], r["new"], r["tiles_old"][:3], r["tiles_new"][:3]))
    return out


def batch(path, heads=(0, 90, 180, 270), procs=3, minpx=40, limit=None, seed=1):
    import multiprocessing as mp, random
    lv0 = Level(path)
    ks = list(range(len(lv0.tiles)))
    if limit:
        random.Random(seed).shuffle(ks); ks = ks[:limit]
    chunks = [(ks[i:i + 500], heads, minpx) for i in range(0, len(ks), 500)]
    res = []
    with mp.Pool(procs, initializer=_init, initargs=(path,)) as pool:
        for part in pool.imap_unordered(_views, chunks):
            res += part
    return lv0, res


if __name__ == "__main__":
    import argparse, time, ctypes
    try:                                                   # BELOW_NORMAL: the machine is shared
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x4000)
    except Exception:
        pass
    ap = argparse.ArgumentParser()
    ap.add_argument("lev"); ap.add_argument("--out"); ap.add_argument("--limit", type=int); ap.add_argument("--procs", type=int, default=3)
    ap.add_argument("--minpx", type=int, default=40)
    a = ap.parse_args()
    t0 = time.time()
    lv, res = batch(a.lev, procs=a.procs, limit=a.limit, minpx=a.minpx)
    covered = {r[0] for r in res if r[1] is None}
    res = [r for r in res if r[1] is not None]
    fo = [r for r in res if r[2] >= a.minpx]; fn = [r for r in res if r[3] >= a.minpx]
    tested = {r[0] for r in res}
    summ = dict(lev=os.path.basename(a.lev), placements=len(lv.tiles), placements_tested=len(tested), placements_under_other_ground=len(covered - tested), views=len(res),
                fail_old=len(fo), fail_new=len(fn), fail_old_placements=len({r[0] for r in fo}),
                fail_new_placements=len({r[0] for r in fn}), secs=round(time.time() - t0))
    print(json.dumps(summ))
    if a.out:
        json.dump(dict(summary=summ, fail_old=[[*lv.tiles[r[0]][:3], r[0], r[1], r[2], r[4]] for r in fo],
                       fail_new=[[*lv.tiles[r[0]][:3], r[0], r[1], r[3], r[5]] for r in fn]), open(a.out, "w"))


def c346_view(lv, pos, hdeg, ground_y, scale=2):
    """C346 metric (near band, the whole screen at 1/scale): pixels where a grass / water piece is drawn OVER a non-grass piece
    that also covers the pixel (Driver 2: grass always under pavements) -> {'old': px, 'new': px}"""
    from PIL import Image, ImageDraw
    M, eye = camera(pos, hdeg)
    W, Hh = 512 // scale, 240 // scale
    items = {"old": [], "new": []}
    for k in lv.near(eye[0], eye[2], 6000):
        x, y, z, yang, mid = lv.tiles[k]
        m = lv.models[mid]
        d = to_cam(M, eye, [(x, y, z)])[0][2]
        if d >= 2000 or (m.water and not m.shape & 0x400):
            continue
        pc, nts = model_pieces(m)
        if not len(pc):
            continue
        c = (pc @ ROT[yang].T + np.array([x, y, z]) - eye) @ M.T
        zc = c[:, :, 2]
        avg = (np.clip(zc, 0, 65535).astype(np.int64).sum(1)) >> 5
        d8 = max(int(d), 8) >> 3
        i0, i1 = TB[m.road]
        g = bool(m.grass or m.water)
        old = np.minimum(np.where(nts == 0, d8 + i0 - 4, d8 + i1), 0xFFF)
        new = np.minimum(avg + np.where(nts == 3, NEW["D"], NEW["G"] if g else NEW["R"]), 0xFFF)
        for j in range(len(pc)):
            if (zc[j] < 1).all():
                continue
            items["old"].append((int(old[j]), g, c[j])); items["new"].append((int(new[j]), g, c[j]))
    out = {}
    for rule, its in items.items():
        own = np.zeros((Hh, W), np.int8)                      # 0 none, 1 non-grass, 2 grass
        ng = np.zeros((Hh, W), bool)
        for s, g, c in sorted(its, key=lambda t: -t[0]):        # higher slot drawn first
            pts = clip_poly(list(c))
            if len(pts) < 3:
                continue
            im = Image.new("1", (W, Hh), 0)
            ImageDraw.Draw(im).polygon([(px / scale, py / scale) for px, py in project(pts)], fill=1)
            mk = np.asarray(im, dtype=bool)
            if g:
                own[mk] = 2
            else:
                own[mk] = 1; ng |= mk
        out[rule] = int(((own == 2) & ng).sum()) * scale * scale
    return out
