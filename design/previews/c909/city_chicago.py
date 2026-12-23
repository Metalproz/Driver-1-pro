"""city_chicago.py - C909 city picture CHICAGO in Driver 1's collage style (Design worker, 23.12.2026).

    python city_chicago.py [OUT_DIR]        -> CHICAGO.4bit / .clut / .png (kit.save); run time ~2 s, deterministic

The elevated train comes at us and leaves the frame at the bottom; the tower with the stepped top and its two masts leaves it at the top.
Inputs, only from the player's Driver 2 disc: LEVELS/CHICAGO.LEV (models ELTRAIN, ELTRACK1A / 1B + their texture pages, drawn by the small
z-buffer renderer below) and DATA/SKY0.RAW (the photographed skyline). Drawn here: the tower (tube heights and light after the one in SKY0.RAW),
lamps, lattice girder, white paper between the sleepers, tone.
"""
import sys, struct, math
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parent)); import kit
import inputs, car_model as cm
from levfile import Lev
from models import area_models, inmem_models, model_names, POLY_SIZES
from kit import CW, CH, Layer
from PIL import Image, ImageDraw
from scipy import ndimage as nd
import make_c206 as c206


class City:
    def __init__(s, name="d2_CHICAGO.LEV"):
        s.path = inputs.path(name); s.lev = Lev.parse(open(s.path, "rb").read())
        s.M = {**area_models(s.lev), **inmem_models(s.lev)[0]}; s.names = model_names(s.lev)
        s.idx, s.cl = cm.load_tex(s.path); s.pal = {}; s.cache = {}

    def named(s, n): return s.names.index(n)

    def palette(s, k):
        if k not in s.pal:
            c = s.cl.get(k)
            if c is None: s.pal[k] = None
            else:
                w = np.frombuffer(bytes(c)[:32], "<u2").astype(int)
                s.pal[k] = np.stack([(w & 31) * 8.2, (w >> 5 & 31) * 8.2, (w >> 10 & 31) * 8.2, (w != 0) * 1.], 1).astype(np.float32)
        return s.pal[k]

    def model(s, i):
        """(V n x 3 with Y up, polys)"""
        if i in s.cache: return s.cache[i]
        m = s.M[i]; src = s.M.get(m.instance_number, m) if m.instance_number not in (-1, i) else m
        s.cache[i] = parse(m, src); return s.cache[i]


def parse(m, src=None):
    src = src or m; b = m.data
    nv = min((len(src.data) - src.vertices) // 8, 256) if src is not m else m.num_vertices
    V = np.array([struct.unpack_from("<3h", src.data, src.vertices + 8 * k) for k in range(nv)], float).reshape(-1, 3) * (1, -1, 1)
    P, p = [], m.poly_block
    for _ in range(m.num_polys):
        t = b[p] & 31; sz = POLY_SIZES.get(t)
        if not sz or p + sz > len(b): break
        r = b[p:p + sz]; p += sz
        if t in (4, 10, 20, 22):
            o = 8 if t != 22 else 12; P.append((list(r[4:7]), [(r[o + 2 * k], r[o + 1 + 2 * k]) for k in range(3)], r[1], r[2]))
        elif t in (5, 7, 11, 21, 23):
            o = 8 if t != 23 else 12; P.append((list(r[4:8]), [(r[o + 2 * k], r[o + 1 + 2 * k]) for k in range(4)], r[1], r[2]))
        elif t in (0, 8, 16, 18): P.append((list(r[1:4]), None, 255, 255))
        elif t in (1, 9, 17, 19): P.append((list(r[4:8]), None, 255, 255))
    return V, [q for q in P if max(q[0]) < len(V)]


class View:
    """camera at pos looking along yaw / pitch / roll (degrees); f in pixels, (cx, cy) principal point"""
    def __init__(s, w, h, pos, yaw, pitch=0, roll=0, f=1000, cx=None, cy=None, light=(-.5, .7, -.5), amb=.45, bilinear=True):
        s.w, s.h, s.f = w, h, f; s.cx = w / 2 if cx is None else cx; s.cy = h / 2 if cy is None else cy
        s.pos = np.asarray(pos, float); a, e, r = map(math.radians, (yaw, pitch, roll))
        fw = np.array([math.sin(a) * math.cos(e), math.sin(e), math.cos(a) * math.cos(e)]); ri = np.array([math.cos(a), 0, -math.sin(a)]); up = np.cross(fw, ri)
        s.R = np.stack([ri * math.cos(r) + up * math.sin(r), up * math.cos(r) - ri * math.sin(r), fw])
        s.rgb = np.zeros((h, w, 3), np.float32); s.z = np.full((h, w), np.inf, np.float32); s.a = np.zeros((h, w), np.float32); s.tag = np.zeros((h, w), np.int32)
        L = np.asarray(light, float); s.L = L / np.linalg.norm(L); s.amb = amb; s.bil = bilinear

    def draw(s, city, i, at=(0, 0, 0), yang=0, mat=None, tag=1, tint=1.):
        V, P = city.model(i); a = yang * math.pi / 32; c, n = math.cos(a), math.sin(a)
        X = V @ mat.T if mat is not None else np.stack([V[:, 0] * c + V[:, 2] * n, V[:, 1], -V[:, 0] * n + V[:, 2] * c], 1)
        s.mesh(X + np.asarray(at, float), P, city, tag, tint)

    def mesh(s, X, P, city, tag=1, tint=1., flat=128.):
        C = (X - s.pos) @ s.R.T
        for v, uv, pg, d in P:
            pal = city.palette((pg, d)) if uv else None; tex = city.idx.get(pg) if uv else None
            pts = C[v]
            if pts[:, 2].max() < 20: continue
            nrm = np.cross(X[v[1]] - X[v[0]], X[v[2]] - X[v[0]]); ln = np.linalg.norm(nrm)
            if ln == 0: continue
            nrm /= ln
            if nrm @ (s.pos - X[v[0]]) < 0: nrm = -nrm
            sh = (s.amb + (1.25 - s.amb) * max(0., nrm @ s.L)) * tint
            for t in ((0, 1, 2), (0, 2, 3))[:len(v) - 2]:
                s.clip([(pts[k], uv[k] if uv else (0, 0)) for k in t], tex, pal, sh, tag, flat)

    def clip(s, T, tex, pal, sh, tag, flat, near=20.):
        out = []
        for (a, ua), (b, ub) in zip(T, T[1:] + T[:1]):
            if a[2] >= near: out.append((a, ua))
            if (a[2] >= near) != (b[2] >= near):
                k = (near - a[2]) / (b[2] - a[2]); out.append((a + (b - a) * k, tuple(np.add(ua, np.subtract(ub, ua) * k))))
        for k in range(1, len(out) - 1): s.tri([out[0], out[k], out[k + 1]], tex, pal, sh, tag, flat)

    def tri(s, T, tex, pal, sh, tag, flat):
        p = np.array([t[0] for t in T]); x = s.cx + s.f * p[:, 0] / p[:, 2]; y = s.cy - s.f * p[:, 1] / p[:, 2]; iz = 1 / p[:, 2]
        x0, x1, y0, y1 = max(0, int(x.min())), min(s.w, int(x.max()) + 2), max(0, int(y.min())), min(s.h, int(y.max()) + 2)
        if x0 >= x1 or y0 >= y1: return
        D = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(D) < 1e-6: return
        gx = np.arange(x0, x1) + .5; gy = (np.arange(y0, y1) + .5)[:, None]
        a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / D; b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / D; c = 1 - a - b
        m = (a >= -1e-4) & (b >= -1e-4) & (c >= -1e-4)
        if not m.any(): return
        a, b, c = a[m], b[m], c[m]; z = 1 / (a * iz[0] + b * iz[1] + c * iz[2])
        near = z < s.z[y0:y1, x0:x1][m]
        if tex is not None and pal is not None:
            uv = np.array([t[1] for t in T], float)
            u = (a * uv[0, 0] * iz[0] + b * uv[1, 0] * iz[1] + c * uv[2, 0] * iz[2]) * z; v = (a * uv[0, 1] * iz[0] + b * uv[1, 1] * iz[1] + c * uv[2, 1] * iz[2]) * z
            ulo, uhi, vlo, vhi = uv[:, 0].min(), uv[:, 0].max(), uv[:, 1].min(), uv[:, 1].max()
            g = lambda uu, vv: pal[tex[np.clip(vv, vlo, vhi).astype(int) & 255, np.clip(uu, ulo, uhi).astype(int) & 255]]
            if s.bil:
                fu, fv = np.floor(u), np.floor(v); ku, kv = (u - fu)[:, None], (v - fv)[:, None]
                q = (g(fu, fv) * (1 - ku) + g(fu + 1, fv) * ku) * (1 - kv) + (g(fu, fv + 1) * (1 - ku) + g(fu + 1, fv + 1) * ku) * kv
            else: q = g(u, v)
            ok = near & (q[:, 3] > .5); col = q[:, :3] / np.maximum(q[:, 3:], .01)
        else: ok = near; col = np.full((len(z), 3), flat, np.float32)
        yy, xx = np.nonzero(m); yy, xx = yy[ok] + y0, xx[ok] + x0
        s.z[yy, xx] = z[ok]; s.rgb[yy, xx] = np.clip(col[ok] * sh, 0, 255); s.a[yy, xx] = 1; s.tag[yy, xx] = tag


yy, xx = np.mgrid[0:CH, 0:CW].astype(np.float32)


def grey(a): return a @ np.array([.30, .59, .11], np.float32)
def tone(g, lo, hi, gamma=1.): return 255 * np.clip((g - lo) / (hi - lo), 0, 1) ** gamma
def poly(pts, w=CW, h=CH, S=4):
    im = Image.new("L", (w * S, h * S), 0); ImageDraw.Draw(im).polygon([(x * S, y * S) for x, y in pts], fill=255)
    return np.asarray(im.resize((w, h), Image.BOX), np.float32) / 255
def warp(a, M, mode=Image.BICUBIC, fill=0):
    """a (h, w) placed on the canvas; M = 2 x 3 source -> canvas"""
    A = np.linalg.inv(np.vstack([M, [0, 0, 1]])); return np.asarray(Image.fromarray(a.astype(np.float32)).transform((CW, CH), Image.AFFINE, tuple(A[:2].ravel()), mode, fillcolor=fill))
def place(x, y, sx, sy=None, rot=0, ox=0, oy=0):
    """scale + rotate about the source point (ox, oy), which lands on (x, y)"""
    sy = sx if sy is None else sy; r = math.radians(rot); c, n = math.cos(r), math.sin(r)
    L = np.array([[c * sx, -n * sy], [n * sx, c * sy]]); t = np.array([x, y]) - L @ (ox, oy); return np.c_[L, t]
def sharp(g, s=1.2, k=.9): return np.clip(g + k * (g - nd.gaussian_filter(g, s)), 0, 255)


# --- the tower with the stepped top: 3 x 3 tubes, 50 / 66 / 90 / 108 floors, two masts (shape and light after the tower in SKY0.RAW) --------------
MT = 494
HT = {(-1, 1): 205, (1, -1): 205, (1, 1): 270, (-1, -1): 270, (0, 1): 366, (1, 0): 366, (0, -1): 366, (-1, 0): 442, (0, 0): 442}
def tower(cx, top, ppm, bottom, yaw=38, pitch=10, dist=900, cam=60, light=250, dark=14, roll=0, mast=1.):
    """cx, top: canvas position of the mast tops; ppm: canvas pixels per metre there; bottom: cut line"""
    f = ppm * dist; base = top + f * math.tan(math.atan((MT - cam) / dist) - math.radians(pitch))
    a = math.radians(yaw); pos = np.array([-math.sin(a) * dist, cam, -math.cos(a) * dist])
    v = View(CW, CH, pos, yaw, pitch, roll, f, cx, base); T = 22.9
    def box(x0, x1, y0, y1, z0, z1, tag):
        V = np.array([(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)], float)
        for t, q in enumerate(([0, 1, 3, 2], [4, 5, 7, 6], [0, 1, 5, 4], [2, 3, 7, 6], [0, 2, 6, 4], [1, 3, 7, 5])): v.mesh(V, [(q, None, 255, 255)], None, tag * 10 + t)
    for (i, j), h in HT.items(): box((i - .5) * T, (i + .5) * T, 0, h, (j - .5) * T, (j + .5) * T, 1)
    v0 = v.a.copy()
    for mx in (-1, 0):                                                                      # the two masts, thick foot + thin top
        for w, y0, y1 in ((3.8 * mast, 442, 472), (2.2 * mast, 472, MT)): box(mx * T - w, mx * T + w, y0, y1, -w, w, 2)
    zc = np.where(np.isfinite(v.z), v.z, 1e6)[..., None]; ray = np.dstack([(xx + .5 - v.cx) / f, -(yy + .5 - v.cy) / f, np.ones_like(xx)])
    W = (ray * zc) @ v.R + pos; X, Y, Z = W[..., 0], W[..., 1], W[..., 2]; fc = v.tag % 10; tag = v.tag // 10
    side = np.where((fc == 0) | (fc == 1), Z, X); u = (side / T + .5) % 1                   # 0..1 across a tube
    lit = (fc == 0) | (fc == 1); g = np.where(lit, float(light), float(dark))
    col = (u * 2 + .2) % 1; fl = (Y / 4.1) % 1
    mull = (col < .42)                                                                      # dark piers between the window columns
    g = np.where(lit, np.where(mull, light * .16, light), np.where(mull, dark * .5, dark + 34))
    band = np.zeros_like(Y, bool)
    for y0, y1 in ((118, 131), (262, 271), (357, 367), (424, 443), (196, 205)): band |= (Y > y0) & (Y < y1)
    g = np.where(band, np.where(lit, light * .22, dark * .5), g)
    rng = np.random.RandomState(4); n = rng.rand(140, 80); ci, fi = (side / T * 5 + 40).astype(int) % 80, (Y / 8.2).astype(int) % 140
    g = np.where(lit & ~mull & ~band, g * (.72 + .4 * n[fi, ci]), g); g = np.where(~lit & ~mull & ~band & (n[fi, ci] > .80), 128, g)
    edge = (u < .045) | (u > .955); g = np.where(edge, np.where(lit, light * .5, 6), g)
    g = np.where(fc == 3, 120, g); g = np.where(tag == 2, 12, g)
    return Layer(g.astype(np.float32), v.a * (yy < bottom), True)


# --- elevated railway: Driver 2's own steel track models and its train --------------------------------------------------------------------------
_c = []
def city():
    if not _c: _c.append(City())
    return _c[0]
def el(pos, yaw, pitch, roll, f, cx=None, cy=None, n=9, n0=0, train=1400, cars=4, side=500, light=(-.8, .5, -.3), amb=.35):
    c = city(); v = View(CW, CH, pos, yaw, pitch, roll, f, cx, cy, light, amb)
    for k in range(n0, n):
        v.draw(c, c.named("ELTRACK1A"), (0, 0, k * 3072), tag=1); v.draw(c, c.named("ELTRACK1B"), (2048, 0, k * 3072), tag=3)
    t = View(CW, CH, pos, yaw, pitch, roll, f, cx, cy, light, amb)
    for k in range(cars): t.draw(c, c.named("ELTRAIN"), (side, 1517 + 240, train + k * 1575), 16, tag=2)
    return v, t


def flat(v): return Layer(np.full((CH,CW),float(v)))
def sky2(box,x,y,k,ky,lo=60,hi=170,ga=1.):
    g=np.asarray(c206.pano(0),np.float32).copy(); x0,y0,x1,y1=box
    keep=np.maximum.accumulate(~nd.binary_opening(g[84:168]>182,np.ones((2,2))),0); lab,_=nd.label(keep,np.ones((3,3))); keep=lab==lab[-3,214]
    keep[95-84:,261:283]=True; g[95:150,268:283]=np.minimum(g[95:150,268:283],250)*.80; g[95:150,281:283]=70   # the white marble tower against the white sky
    g[86:88,228:239]=70; g[88,226:240]=90; keep[2:5,228:239]=True; g[110:168,301:306]=np.minimum(g[110:168,301:306],250)*.72   # roof of the tapered tower, side wall of the slanted one
    G=np.full_like(g,255); G[84:168]=np.where(keep,g[84:168],255); K=np.zeros_like(g); K[84:168]=keep
    g=G[y0:y1,x0:x1]; K=K[y0:y1,x0:x1]; S=6
    gb=np.asarray(Image.fromarray(g).resize((g.shape[1]*S,g.shape[0]*S),Image.BICUBIC)); kb=(nd.gaussian_filter(np.kron(K,np.ones((S,S),np.float32)),S*.3)>.5)*1.
    M=place(x,y,k/S,ky/S); return Layer(warp(tone(sharp(gb,6,1.),lo,hi,ga),M),warp(kb,M,Image.BILINEAR))
def clouds(box,lo,hi,dark):
    g=np.asarray(c206.pano(0).crop(box).resize((CW,CH),Image.BICUBIC),np.float32); return grain(Layer(dark+(250-dark)*np.clip((nd.gaussian_filter(g,3)-lo)/(hi-lo),0,1)),9)
def grain(L,amp=7):
    c=((np.arange(CH)//4)[:,None]+(np.arange(CW)//8))%2*2-1; m=np.clip(1-abs(L.g-128)/112,0,1); L.g=L.g+c*amp*m; return L
def make(pos=(-500,2700,-1500),yaw=20,pitch=-16,roll=-12,f=1150,tx=520,ty=860,win=(32,226,992,770),twx=740,ppm=3.6,top=46,mast=1.2,sk=((126,84,300,166),-60,330,5.2,5),
         light=(-.9,.35,-.05),tr=(35,150,.9),lamp=True,cl=None,sleep=90,far=(45,170),tyaw=222):
    p=np.array([500,1517,0.])-pos; v0=View(8,8,pos,yaw,pitch,roll,f,0,0); q=v0.R@p; cx=tx-f*q[0]/q[2]; cy=ty+f*q[1]/q[2]
    v,w=el(pos,yaw,pitch,roll,f,cx=cx,cy=cy,n=14,train=773,cars=7,light=light)
    g=tone(sharp(grey(w.rgb),2,.8),*tr)
    if lamp:                                                                                     # headlamps and a dark coupler skirt, in the front plane of the train
        pr=lambda x,y:(lambda r:(cx+f*r[0]/r[2],cy-f*r[1]/r[2]))(v0.R@(np.array([500+x,1757+y,-3.])-pos))
        for x0 in (-100,40):
            m=poly([pr(x0,-95),pr(x0+65,-95),pr(x0+65,-45),pr(x0,-45)]); g=g*(1-m)+252*m
        m=poly([pr(-190,-237),pr(190,-237),pr(190,-165),pr(-190,-165)]); g=g*(1-m)+14*m
    inn=((xx>win[0])&(xx<win[2])).astype(np.float32)
    gv=sharp(grey(v.rgb),2,.6); zc=np.where(np.isfinite(v.z),v.z,1e6)[...,None]
    W=(np.dstack([(xx+.5-cx)/f,-(yy+.5-cy)/f,np.ones_like(xx)])*zc)@v.R+v.pos; X,Y,Z=W[...,0],W[...,1],W[...,2]; tk=tone(gv,28,105)
    low=Y<1400; tk=np.where(low&(X>400)&(X<1700),248,np.where(low&(X<=400),16,tk))                # white paper between the sleepers
    wall=(abs(X-2048)<14)&(Y>1041)&(Y<1500); a=(Z/440)%1; h=(Y-1041)/476                         # lattice girder, redrawn: crossed bars, posts, lower chord
    bar=(abs(a-h)<.10)|(abs(1-a-h)<.10)|(a<.07)|(a>.93)|(h<.16); tk=np.where(wall,np.where(bar,20,248),tk)
    if sleep: s_=(abs(Y-1517)<8)&(X>100)&(X<1700); tk=np.where(s_&(gv<sleep),14,tk)
    return [clouds(*cl) if cl else flat(248),sky2(*sk),tower(twx,top,ppm,750,yaw=tyaw,mast=mast),grain(Layer(tk,v.a)),grain(Layer(g,w.a*inn,True))],win


ARGS = dict(light=(-.95, .18, -.35), ppm=3.2, top=40, ty=874, tr=(46, 165, 1.), sk=((126, 84, 330, 166), -187, 290, 6.2, 5.8), pos=(-550, 2480, -1450), pitch=-11,
            yaw=21, twx=745, win=(32, 204, 992, 792), tyaw=222, mast=1.2, f=1250, tx=500)
def picture():
    L, w = make(**ARGS); return kit.compose(L, "grey", w)


if __name__ == "__main__":
    kit.save(*picture(), sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parent, "CHICAGO")
