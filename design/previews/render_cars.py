"""render_cars.py - clean 3/4-front thumbnails of every car model (Design, C157).
Software z-buffer renderer on the original Driver 1 / Driver 2 LEV car models (lump 28) + the texture pages exported by
DriverLevelTool (-textures 1; each detail already with its default CLUT = default paint).

    python render_cars.py CARS_DIR OUT_DIR [game_city ...]
CARS_DIR holds lev/<game>_<CITY>.LEV and <game>_<CITY>/L_textures/PAGE_n.tga (see make_cars.sh in README of this folder)."""
import sys, math, json
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
sys.path.insert(0, str(Path(__file__).parent))
import car_model as cm

W, H, SS = 320, 200, 3
YAW, PITCH = 38.0, 16.0          # camera azimuth (front-left) and elevation, degrees
PAINT = int(__import__('os').environ.get('CAR_PAINT', '-1')) if __import__('os').environ.get('CAR_PAINT', '-1') != '-1' else None
FRONT = 1                        # +1: the car's front is +z
LIGHT = np.array([-0.45, -0.75, 0.5]); LIGHT /= np.linalg.norm(LIGHT)


def pal_rgba(c32):
    out = np.zeros((16, 4), np.float32)
    for i in range(16):
        w = int.from_bytes(c32[2 * i:2 * i + 2], "little")
        out[i] = ((w & 31) * 255 // 31, (w >> 5 & 31) * 255 // 31, (w >> 10 & 31) * 255 // 31, 0 if w == 0 else 255)
    return out


class Tex:
    """indexed pages + CLUTs (+ lump-25 paints) of one level"""
    def __init__(self, lev_path, paint=None):
        self.idx, self.cl = cm.load_tex(lev_path)
        self.pt = cm.paints(lev_path)
        self.paint = paint
        self._c = {}

    def palette(self, page, tid):
        k = (page, tid)
        if k not in self._c:
            c = self.pt.get((page, tid, self.paint)) if self.paint is not None else None
            c = c or self.cl.get(k)
            self._c[k] = pal_rgba(c) if c else None
        return self._c[k]


def rot(yaw, pitch):
    a, b = math.radians(yaw), math.radians(pitch)
    ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
    rx = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]])
    return rx @ ry


def wheel_polys(V, wheels, nseg=14):
    """tyre (dark) + hub (light grey) cylinders along x; returns extra vertices / polys"""
    verts, polys = [], []
    for (cx, cy, cz, r, hw) in wheels:
        for side in (-1, 1):
            base = len(V) + len(verts)
            for k in range(nseg):
                a = 2 * math.pi * k / nseg
                verts.append((cx + side * hw, cy + r * math.sin(a), cz + r * math.cos(a)))
        b0 = len(V) + len(verts) - 2 * nseg
        for k in range(nseg):
            k2 = (k + 1) % nseg
            polys.append(dict(v=[b0 + k, b0 + k2, b0 + nseg + k2, b0 + nseg + k], uv=None, page=255, id=255, color=(34, 34, 36)))
        for side in (0, 1):                      # outer faces: dark tyre wall ring + lighter hub disc
            xo = cx + (-1 if side == 0 else 1) * hw
            ci = len(V) + len(verts)
            verts.append((xo, cy, cz))
            hub = []
            for k in range(nseg):
                a = 2 * math.pi * k / nseg
                hub.append(len(V) + len(verts))
                verts.append((xo + (-1 if side == 0 else 1) * 1.0, cy + 0.58 * r * math.sin(a), cz + 0.58 * r * math.cos(a)))
            for k in range(nseg):
                k2 = (k + 1) % nseg
                polys.append(dict(v=[ci, b0 + side * nseg + k, b0 + side * nseg + k2], uv=None, page=255, id=255, color=(46, 46, 48)))
                polys.append(dict(v=[ci, hub[k], hub[k2]], uv=None, page=255, id=255, color=(150, 150, 154)))
    return verts, polys


def render(model_bytes, pages, yaw=YAW, pitch=PITCH, wheels=None, front=1):
    V, P = cm.decode(model_bytes)
    if wheels:
        wv, wp = wheel_polys(V, wheels)
        V = list(V) + wv
        P = list(P) + wp
    nbody0 = len(cm.decode(model_bytes)[0])
    V = np.array(V, dtype=np.float64)
    V[:, 0] *= front; V[:, 2] *= front      # front = -1: turn the model 180 degrees about the vertical axis
    V -= (V.max(0) + V.min(0)) / 2
    R = rot(yaw, pitch)
    X = V @ R.T                                   # x right, y down, z away from camera
    ext = max(X[:, 0].max() - X[:, 0].min(), (X[:, 1].max() - X[:, 1].min()) * 1.6)
    s = (W * SS * 0.80) / ext
    cx, cy = W * SS / 2, H * SS * 0.52
    sx = X[:, 0] * s + cx
    sy = X[:, 1] * s + cy - (X[:, 1].min() + X[:, 1].max()) / 2 * s
    sz = X[:, 2]
    nbody = len(cm.decode(model_bytes)[0])
    img = np.zeros((H * SS, W * SS, 4), np.float32)
    zb = np.full((H * SS, W * SS), 1e9, np.float32)

    def tri(ia, ib, ic, uv, tex, col, shade):
        xs = sx[[ia, ib, ic]]; ys = sy[[ia, ib, ic]]; zs = sz[[ia, ib, ic]]
        x0, x1 = int(max(0, math.floor(xs.min()))), int(min(W * SS - 1, math.ceil(xs.max())))
        y0, y1 = int(max(0, math.floor(ys.min()))), int(min(H * SS - 1, math.ceil(ys.max())))
        if x1 < x0 or y1 < y0:
            return
        d = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
        if abs(d) < 1e-6:
            return
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        l0 = ((ys[1] - ys[2]) * (gx - xs[2]) + (xs[2] - xs[1]) * (gy - ys[2])) / d
        l1 = ((ys[2] - ys[0]) * (gx - xs[2]) + (xs[0] - xs[2]) * (gy - ys[2])) / d
        l2 = 1 - l0 - l1
        m = (l0 >= -0.002) & (l1 >= -0.002) & (l2 >= -0.002)
        if not m.any():
            return
        z = l0 * zs[0] + l1 * zs[1] + l2 * zs[2]
        if tex is not None:
            u = l0 * uv[0][0] + l1 * uv[1][0] + l2 * uv[2][0]
            v = l0 * uv[0][1] + l1 * uv[1][1] + l2 * uv[2][1]
            ui = np.clip(u.astype(int), 0, 255); vi = np.clip(v.astype(int), 0, 255)
            t = tex[0][tex[1][vi, ui]]
            m &= t[..., 3] > 8
            rgb = t[..., :3] * (np.array(col, np.float32) / 128.0)
        else:
            rgb = np.ones(z.shape + (3,), np.float32) * np.array(col, np.float32)
        sub = zb[y0:y1 + 1, x0:x1 + 1]
        m &= z < sub
        if not m.any():
            return
        sub[m] = z[m]
        out = img[y0:y1 + 1, x0:x1 + 1]
        out[m, :3] = np.clip(rgb[m] * shade, 0, 255)
        out[m, 3] = 255

    ylow = V[:nbody0, 1].min() + 0.62 * (V[:nbody0, 1].max() - V[:nbody0, 1].min())
    for q in P:
        idx = q["v"]
        n = np.cross(V[idx[1]] - V[idx[0]], V[idx[2]] - V[idx[0]])
        nn = np.linalg.norm(n)
        shade = 1.0
        if nn > 0:
            nw = (R @ (n / nn))
            if nw[2] > 0:                      # facing away from the camera: flip for two-sided lighting
                nw = -nw
            shade = 0.62 + 0.55 * max(0.0, float(nw @ -LIGHT))
        tex = None
        col = q["color"]
        if q["uv"] is not None and q["page"] in pages.idx and pages.palette(q["page"], q["id"]) is not None:
            tex = (pages.palette(q["page"], q["id"]), pages.idx[q["page"]])
            col = tuple(max(c, 96) if sum(col) else 128 for c in col) if sum(col) < 150 else col
        elif q["uv"] is None:
            cy_ = float(np.mean([V[i][1] for i in idx]))
            low = cy_ > ylow
            col = tuple(int(c * (0.30 if low else 1.0)) for c in col)
        tris = [(0, 1, 2)] + ([(0, 2, 3)] if len(idx) == 4 else [])
        for a, b, c in tris:
            uv = [q["uv"][k] for k in (a, b, c)] if q["uv"] else None
            tri(idx[a], idx[b], idx[c], uv, tex, col, shade)
    return img, (sx, sy, X, s, nbody)


def compose(img, info):
    sx, sy, X, s, nbody = info
    bg = np.zeros((H * SS, W * SS, 3), np.float32)
    g = np.linspace(0, 1, H * SS)[:, None, None]
    bg[:] = (236 - 34 * g) * np.ones((1, W * SS, 3))
    bg[..., 2] += 4 * (1 - g[..., 0])
    base = Image.fromarray(bg.clip(0, 255).astype(np.uint8))
    # soft ground shadow under the car
    sh = Image.new("L", base.size, 0)
    x0, x1 = sx[:nbody].min(), sx[:nbody].max(); yb = sy.max()
    ImageDraw.Draw(sh).ellipse((x0 + (x1 - x0) * 0.04, yb - (x1 - x0) * 0.07, x1 - (x1 - x0) * 0.04, yb + (x1 - x0) * 0.05), fill=120)
    sh = sh.filter(ImageFilter.GaussianBlur(14 * SS / 3))
    base = Image.composite(Image.new("RGB", base.size, (70, 72, 78)), base, sh)
    car = Image.fromarray(img.astype(np.uint8), "RGBA")
    base.paste(car, (0, 0), car)
    return base.resize((W, H), Image.Resampling.LANCZOS)


FRONT_BY_GAME = {"d1": 1, "d2": 1}


def wheels_for(game, root, key, e, clean):
    """[(cx, cy, cz, radius, half_width)] in model coordinates"""
    V = np.array(cm.decode(clean)[0], np.float64)
    if game == "d2":
        import struct
        lcf = Path(root) / "lev" / (key + ".LCF")
        d = lcf.read_bytes()
        o = struct.unpack_from("<13i", d, 0)[e]
        wd = [struct.unpack_from("<4h", d, o + 72 + 8 * i)[:3] for i in range(4)]
        size = struct.unpack_from("<6h", d, o + 104)[5]
        cog = struct.unpack_from("<4h", d, o + 104 + 12 + 96 + 8)[:3]
        r = size / 2.0 * 1.18
        return [((abs(w[0] - cog[0]) + r * 0.30) * (1 if w[0] > 0 else -1), w[1] - cog[1] - 9, w[2] - cog[2], r, r * 0.46) for w in wd]
    # Driver 1: no per-model table kept here -> proportions of the body (axles at 0.55 of the half length, tyres at the sides)
    xmax, ymax = V[:, 0].max(), V[:, 1].max()
    zlen = (V[:, 2].max() - V[:, 2].min()) / 2
    r = 50.0
    zc = (V[:, 2].max() + V[:, 2].min()) / 2
    return [(sx * (xmax - r * 0.05), ymax - r * 1.18, zc + sz * zlen * 0.56, r, r * 0.42) for sx in (-1, 1) for sz in (-1, 1)]


def main():
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    only = set(sys.argv[3:])
    names = json.loads((Path(__file__).parent / "car_names.json").read_text()) if (Path(__file__).parent / "car_names.json").exists() else {}
    seen, index = {}, {}
    order = ["d1_MIAMI", "d1_FRISCO", "d1_LA", "d1_NEWYORK", "d1_CREDITS", "d1_IVIEW", "d1_TRAIN",
             "d2_CHICAGO", "d2_HAVANA", "d2_VEGAS", "d2_RIO"]
    city_name = {"CREDITS": "newtown", "IVIEW": "interview", "TRAIN": "training", "FRISCO": "sf", "NEWYORK": "ny"}
    for key in order:
        if only and key not in only:
            continue
        game, city = key.split("_")
        cname = city_name.get(city, city.lower())
        pages = Tex(root / "lev" / (key + ".LEV"), PAINT)
        ents = cm.car_entries(root / "lev" / (key + ".LEV"))
        for e, d in ents.items():
            dg = cm.digest(d["clean"])
            fn = "%s_%s_m%02d.png" % (game, cname, e)
            dup = seen.get((game, dg))
            index[fn] = dict(game=game, city=cname, model=e, digest=dg, same_as=dup, verts=len(cm.decode(d["clean"])[0]))
            seen.setdefault((game, dg), fn)
            img, info = render(d["clean"], pages, wheels=wheels_for(game, root, key, e, d["clean"]), front=FRONT_BY_GAME[game])
            compose(img, info).save(out / fn)
            print("wrote", fn, flush=True)
    jf = out / "index.json"
    old = json.loads(jf.read_text()) if jf.exists() else {}
    old.update(index)
    jf.write_text(json.dumps(old, indent=1))


if __name__ == "__main__":
    main()
