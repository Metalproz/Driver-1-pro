"""C909 Havana city picture (Take a Ride / Survival / Multiplayer), Driver 1 cut-out style. Design 23.12.2026.

    python city_havana.py [OUT_DIR]      -> HAVANA.4bit / .clut / .png

Collage: Driver 2's Capitolio rendered from the level in hard sun with a real cast shadow (its dome breaks the frame at the top), Havana's
own dusk clouds (SKY1.RAW), the 1950s car of Driver 2's Havana garage (HCARS.RAW picture 1), mirrored and repainted (glass, chrome,
headlamp, tyre), nose + front wheel through the bottom edge. Input = the player's Driver 2 disc 1 only (d2_HAVANA.LEV through inputs.py);
needs numpy, scipy, Pillow, kit.py. Deterministic, a few seconds.
"""
import math, struct, sys
from functools import lru_cache
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import kit
from kit import Layer, CW, CH
import inputs, psxiso, d2cells, models, levfile
from texpages import read_pages


# ------------------------------------------------- offline renderer for Driver 2's Havana level
class City:
    def __init__(s,name='d2_HAVANA.LEV'):
        p=inputs.path(name); lev=levfile.Lev.parse(open(p,'rb').read())
        s.names=models.model_names(lev); mem,_=models.inmem_models(lev); s.al={**models.area_models(lev),**mem}
        hdr,sp,obj,refs=d2cells.extract(p); s.ob=list(obj.values())
        s.ti,pg=read_pages(lev); s.tex={}
        for k,P in pg.items():
            a=np.frombuffer(bytes(P.texels),np.uint8).reshape(256,128); f=np.zeros((256,256),np.uint8); f[:,::2]=a&15; f[:,1::2]=a>>4
            s.tex[k]=(f,P.cluts)
        s.cache={}
    def geo(s,k):
        if k in s.cache: return s.cache[k]
        m=s.al[k]; b=m.data
        if m.instance_number!=-1: vb=s.al[m.instance_number].data; 
        else: vb=b
        V=[struct.unpack_from('<3h',vb,m.vertices+8*i) for i in range(m.num_vertices) if m.vertices+8*i+6<=len(vb)]
        P=[];p=m.poly_block
        for _ in range(m.num_polys):
            if p>=len(b): break
            t=b[p]&31; sz=models.POLY_SIZES.get(t)
            if not sz: break
            r=b[p:p+sz]; p+=sz
            if len(r)<sz: break
            if t in(20,22,4,10): nv=3
            elif t in(5,7,11,21,23): nv=4
            else: continue
            v=list(r[4:4+nv]); o=12 if t in(22,23) else 8
            uv=[(r[o+2*i],r[o+1+2*i]) for i in range(nv)]
            if nv==4 and v[2]==v[3]: v=v[:3];uv=uv[:3]
            if max(v)<len(V): P.append((v,uv,r[1],r[2]))
        s.cache[k]=(np.array(V,float).reshape(-1,3),P); return s.cache[k]
    def near(s,x,z,R): return [o for o in s.ob if (o.x-x)**2+(o.z-z)**2<R*R and o.model in s.al]
def yrot(a):
    t=a*2*math.pi/64; return math.cos(t),math.sin(t)
def render(city,obs,cam,look,fov,W,H,sun=(-.5,.7,-.5),ss=1,near=60,roll=0,amb=.55,dif=.75,norm=None,ox=0,oy=0,shadow=False,dark=.0,bias=60.):
    """cam/look in world (x, y up, z). -> grey HxW float, cov, depth"""
    cam=np.array(cam,float); f=np.array(look,float)-cam; f/=np.linalg.norm(f)
    r=np.cross([0,1,0],f); r/=np.linalg.norm(r); u=np.cross(f,r)
    cr,srr=math.cos(roll),math.sin(roll); r,u=r*cr+u*srr,u*cr-r*srr
    F=(W/2)/math.tan(math.radians(fov)/2); sun=np.array(sun,float); sun/=np.linalg.norm(sun)
    Z=np.full((H,W),np.inf); G=np.zeros((H,W)); A0=np.zeros((H,W))
    for o in obs:
        V,P=city.geo(o.model)
        if len(V)==0: continue
        c,s=yrot(o.yang)
        w=np.stack([V[:,0]*c+V[:,2]*s+o.x, -V[:,1]-o.y*1.0, -V[:,0]*s+V[:,2]*c+o.z],1)
        rel=w-cam; cz=rel@f; cx=rel@r; cy=rel@u
        for v,uv,pg,cl in P:
            if pg not in city.tex or cl>=len(city.tex[pg][1]): continue
            q=np.stack([cx[v],cy[v],cz[v]],1); A=np.array(uv,float)+.5
            n=np.cross(w[v[1]]-w[v[0]],w[v[2]]-w[v[0]]); L=np.linalg.norm(n); 
            if L<1e-6: continue
            n/=L
            if n@(cam-w[v[0]])<0: n=-n
            if norm is None: sh = np.full(len(v), amb + dif * max(0, n @ sun))
            else: sh = amb + dif * np.clip(np.array([norm(w[i], n) @ sun for i in v]), 0, 1)
            Q=np.hstack([q,A,sh[:,None]])
            # near clip
            if (q[:,2]<near).all(): continue
            if (q[:,2]<near).any():
                R=[]
                for i in range(len(Q)):
                    a,b=Q[i],Q[(i+1)%len(Q)]
                    if a[2]>=near: R.append(a)
                    if (a[2]<near)!=(b[2]<near): t=(near-a[2])/(b[2]-a[2]); R.append(a+t*(b-a))
                Q=np.array(R)
            px,cs=city.tex[pg]; cw=np.frombuffer(cs[cl],'<u2').astype(int)
            lum=((cw&31)*.3+((cw>>5)&31)*.59+((cw>>10)&31)*.11)*255/31
            sx=W/2+ox+Q[:,0]/Q[:,2]*F; sy=H/2+oy-Q[:,1]/Q[:,2]*F; iz=1/Q[:,2]
            if sx.max()<0 or sx.min()>W or sy.max()<0 or sy.min()>H: continue
            for k in range(1,len(Q)-1):
                T=[0,k,k+1]; X=sx[T];Y=sy[T]; I=iz[T]; U=Q[T,3]*I; Vv=Q[T,4]*I; S=Q[T,5]*I
                ar=(X[1]-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(Y[1]-Y[0])
                if abs(ar)<1e-6: continue
                x0,x1=max(int(X.min()),0),min(int(X.max())+1,W-1); y0,y1=max(int(Y.min()),0),min(int(Y.max())+1,H-1)
                if x0>x1 or y0>y1: continue
                yy,xx=np.mgrid[y0:y1+1,x0:x1+1]; ax=xx+.5; ay=yy+.5
                b1=((ax-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(ay-Y[0]))/ar; b2=((X[1]-X[0])*(ay-Y[0])-(ax-X[0])*(Y[1]-Y[0]))/ar; b0=1-b1-b2
                m=(b0>=-1e-9)&(b1>=-1e-9)&(b2>=-1e-9)
                zi=b0*I[0]+b1*I[1]+b2*I[2]; zs=Z[y0:y1+1,x0:x1+1]; m&=1/np.maximum(zi,1e-12)<zs
                if not m.any(): continue
                zi=zi[m]; uu=((b0*U[0]+b1*U[1]+b2*U[2])[m]/zi-.5); vv=((b0*Vv[0]+b1*Vv[1]+b2*Vv[2])[m]/zi-.5)
                # bilinear within the page
                iu=np.clip(np.floor(uu).astype(int),0,254); iv=np.clip(np.floor(vv).astype(int),0,254); fu=np.clip(uu-iu,0,1); fv=np.clip(vv-iv,0,1)
                hit=px[np.clip(np.round(vv).astype(int),0,255),np.clip(np.round(uu).astype(int),0,255)]; ok=cw[hit]!=0
                g=(lum[px[iv,iu]]*(1-fu)+lum[px[iv,iu+1]]*fu)*(1-fv)+(lum[px[iv+1,iu]]*(1-fu)+lum[px[iv+1,iu+1]]*fu)*fv
                ys,xs=yy[m][ok],xx[m][ok]; sh=(b0*S[0]+b1*S[1]+b2*S[2])[m]/zi
                Z[ys,xs]=1/zi[ok]; G[ys,xs]=(g*sh)[ok]; A0[ys,xs]=(g*amb)[ok]
    if shadow:
        # hard cast shadow: the same scene seen from the sun (far away, nearly parallel)
        ok=np.isfinite(Z); yy,xx=np.nonzero(ok); z=Z[ok]; P3=cam+f*z[:,None]+r*((xx+.5-W/2-ox)/F*z)[:,None]+u*((H/2+oy-yy-.5)/F*z)[:,None]
        mid=np.array([shadow[0],0.,shadow[1]]); D=80000.; sc=mid+sun*D; N=1600; half=shadow[2]; ff=math.degrees(2*math.atan(half/D))
        _,_,Zs=render(city,obs,sc,mid,ff,N,N,near=1000.)
        fs=(mid-sc)/D; rs=np.cross([0,1,0],fs); rs/=np.linalg.norm(rs); us=np.cross(fs,rs); q=P3-sc; zq=q@fs; FF=(N/2)/(half/D)
        ix=np.clip((N/2+q@rs/zq*FF).astype(int),0,N-1); iy=np.clip((N/2-q@us/zq*FF).astype(int),0,N-1)
        sm=np.zeros((H,W)); sm[ok]=zq-bias>Zs[iy,ix]; sm=nd.uniform_filter(sm,3); G=G*(1-sm)+A0*sm
    return G,np.isfinite(Z),Z


# ------------------------------------------------- collage helpers (canvas 1024 x 912)
@lru_cache(None)
def disc(): return psxiso.Disc(inputs.disc_path("d2_disc1"))


def garage(k):
    """grey 219 x 256 of Driver 2's Havana garage picture k (HCARS.RAW), 4-bit dither smoothed out"""
    b = disc().get("DRIVER2/DATA/CARS/HCARS.RAW")[k * 32768:]
    v = np.frombuffer(disc().get("DRIVER2/DATA/CARS/CARBACK.RAW")[0x58000:0x58020], "<u2").astype(int)
    a = np.frombuffer(b[:219 * 128], np.uint8).reshape(219, 128); i = np.empty((219, 256), int); i[:, ::2] = a & 15; i[:, 1::2] = a >> 4
    g = (.3 * (v & 31) + .59 * (v >> 5 & 31) + .11 * (v >> 10 & 31)) * 255 / 31
    return nd.gaussian_filter(g[i], .55)


def poly(pts, w, h, S=4, blur=0):
    im = Image.new("L", (w * S, h * S), 0); ImageDraw.Draw(im).polygon([(x * S, y * S) for x, y in pts], fill=255)
    a = np.asarray(im.resize((w, h), Image.BOX), np.float32) / 255
    return nd.gaussian_filter(a, blur) if blur else a


def tone(g, lo, hi, gam=1.0): return np.clip((g - lo) / (hi - lo), 0, 1) ** gam * 255


def put(g, a, cx, cy, scale, rot=0., flip=False, out=False, src=None):
    """picture g (alpha a) on the canvas: its point src (default centre) lands on (cx, cy), scaled + turned (degrees, clockwise)"""
    h, w = g.shape
    if flip: g, a = g[:, ::-1], a[:, ::-1]
    sx, sy = src or (w / 2, h / 2)
    if flip and src: sx = w - sx
    t = math.radians(rot); c, s = math.cos(t) / scale, math.sin(t) / scale
    M = np.array([[c, -s], [s, c]]); off = np.array([sy, sx]) - M @ np.array([cy, cx])     # rows, cols
    k = lambda v, o: nd.affine_transform(v.astype(np.float32), M, off, (CH, CW), order=o, cval=0)
    A = np.clip(k(a, 1), 0, 1); G = np.clip(k(g, 3) if scale > 1 else k(g, 1), 0, 255)
    return Layer(G, np.clip((A - .5) * 3 + .5, 0, 1), out)


def full(v): return np.full((CH, CW), float(v), np.float32)


def sky(seg):
    """Driver 2's Havana sky seg (0 day 1 night 2 rain 3 dawn 4 dusk), cloud rows + skyline: grey 252 x 512"""
    d = disc().get("DRIVER2/DATA/SKY1.RAW")[seg * 0x10000:(seg + 1) * 0x10000]
    a = np.frombuffer(d, np.uint8).reshape(256, 256); i = np.empty((256, 512), int); i[:, ::2] = a & 15; i[:, 1::2] = a >> 4
    out = np.zeros((252, 512), np.float32)
    for r in range(3):
        for c in range(4):
            v = np.frombuffer(d, "<u2", 16, (252 + r) * 256 + 32 * c).astype(int); g = (.3 * (v & 31) + .59 * (v >> 5 & 31) + .11 * (v >> 10 & 31)) * 255 / 31
            out[r * 84:r * 84 + 84, c * 128:c * 128 + 128] = g[i[r * 84:r * 84 + 84, c * 128:c * 128 + 128]]
    return out


CAP = (251392, -119552)                              # the dome's axis in the level
WINDOW = (32, 144, 992, 772)
def cap_norm(w,n):
    if w[1]<2050 or np.hypot(w[0]-CAP[0],w[2]-CAP[1])>1500: return n
    r=np.array([w[0]-CAP[0],0,w[2]-CAP[1]]); L=np.linalg.norm(r)
    if L<150: return np.array([0,1.,0])
    r/=L
    if abs(n[1])>.95: return n
    v=np.array([r[0]*math.sqrt(max(0,1-n[1]**2)),n[1],r[2]*math.sqrt(max(0,1-n[1]**2))]); return v


def cut(L, keep):
    """an element may leave the window only inside keep"""
    return Layer(L.g, L.a * np.maximum(kit._rr(WINDOW, 70), keep), True)


def rect(x0, y0, x1, y1): m = np.zeros((CH, CW), np.float32); m[y0:y1, x0:x1] = 1; return m


# ------------------------------------------------- the car: outline and repainting in the garage picture's own pixels
C1=[(-2,86),(8,72),(26,62),(40,53),(60,50),(80,50),(110,53),(137,58),(143,62),(150,73),(155,82),(190,84),(236,86),(245,95),(248,112),(250,120),(247,128),(243,134),(243,142),(239,157),(232,164),(212,172),(190,176),(168,183),(142,196),(140,199),(121,192),(125,196),(122,203),(105,207),(92,208),(82,195),(77,177),(76,161),(65,158),(45,146),(28,130),(15,118),(-2,95)]
def car_glass():
    g=tone(garage(1),14,190,1.25); w,h=256,219; yy,xx=np.mgrid[0:h,0:w]
    ws=poly([(70,92),(68,80),(69,68),(80,61),(100,60),(139,63),(152,84),(131,84),(110,88)],w,h,blur=.5)
    glass=np.clip(18+190*np.exp(-((xx-yy*.7-62)/9.)**2),0,255); g=g*(1-ws)+glass*ws
    sw=poly([(33,86),(33,68),(41,63),(54,65),(61,73),(64,90)],w,h,blur=.5); g=g*(1-sw)+30*sw
    return g,poly(C1,w,h)

def car_paint():
    g,a=car_glass(); h,w=g.shape
    up=poly([(-2,50),(150,50),(256,80),(250,118),(170,128),(150,122),(140,132),(70,112),(30,98),(-2,84)],w,h,blur=1.5)
    base,_=car_glass(); g=g*(1-up)+tone(g,30,200,.8)*up
    return tone(g,12,235,1.0),a

def crisp(g,r=2.2,k=.9): return np.clip(g+k*(g-nd.gaussian_filter(g,r)),0,255)

def car():
    g,a=car_paint(); w,h=256,219
    yy,xx=np.mgrid[0:h,0:w]
    g=crisp(g)
    # headlamp: clean chrome ring, white glass
    for cx,cy,rx,ry in ((155,139,12.5,11.5),):
        d=np.hypot((xx-cx)/rx,(yy-cy)/ry); g=np.where(d<1.0,20.,g); g=np.where(d<.74,np.where(xx-cx+yy-cy<9,250.,150.),g)
    # grille: black mouth, chrome lip, bar and bumper redrawn over the soft original
    def bar(p,top,bot):
        P=np.array(p,float); m=poly(p,w,h); x0,x1=P[0,0],P[len(P)//2-1,0]; n=len(P)//2
        yt=np.interp(xx,P[:n,0],P[:n,1]); yb=np.interp(xx,P[n:,0][::-1],P[n:,1][::-1]); t=np.clip((yy-yt)/np.maximum(yb-yt,1),0,1)
        return m,np.where(t<.62,top,bot)
    m=poly([(146,157),(170,146),(205,140),(236,133),(242,141),(236,157),(205,167),(172,176),(150,178),(142,167)],w,h); g=g*(1-m)+m*np.minimum(g*.45,70)
    for p,a0,b0 in (([(144,156),(170,144),(205,138),(240,130),(241,134),(205,143),(171,149),(147,161)],250,190),
                    ([(164,156),(200,148),(234,140),(236,147),(200,157),(166,164)],255,150),
                    ([(140,166),(155,172),(172,170),(205,161),(240,151),(241,160),(208,172),(172,182),(152,183),(139,176)],255,130)):
        m,v=bar(p,a0,b0); g=g*(1-m)+v*m
    # tyre: black rubber, white wall kept
    d=np.hypot((xx-91)/15.5,(yy-174)/33); t=poly([(76,160),(86,146),(100,146),(118,160),(126,196),(120,205),(92,208),(80,192)],w,h)
    g=np.where((t>.5)&(np.hypot((xx-92)/11.5,(yy-174)/22)>1)&(xx<119),14.,g)
    d=np.hypot((xx-92)/11.5,(yy-174)/22); g=np.where(d<.55,np.where(d<.4,225.,95.),g)
    return g,a


def picture():
    c = City(); W = WINDOW
    # 1 sky
    sk = nd.gaussian_filter(sky(4)[:160], .6); clouds = put(tone(sk, 38, 190), np.ones(sk.shape), 620, 330, 3.4, src=(230, 80))
    # 2 Capitolio: only the building (no lamps, palms, cones), sun from the left front
    ob = [o for o in c.near(*CAP, 7000) if len(c.geo(o.model)[0]) and np.ptp(c.geo(o.model)[0][:, 0:3:2], axis=0).max() > 700]
    G, cov, _ = render(c, ob, (262600, 300, -110600), (251900, 2600, -120000), 28, CW, CH, sun=(.86, .6, -.30), amb=.27, dif=1.4, norm=cap_norm,
                       ox=-190, oy=32, shadow=(251400, -118500, 9000))
    cap = cut(Layer(crisp(tone(G, 28, 212, 1.05), 5, .7), cov), rect(120, 0, 800, 400))
    # 3 black street, 4 car
    street = Layer(full(16), poly([(0, 750), (1024, 640), (1024, 912), (0, 912)], CW, CH, 1))
    g, a = car(); auto = cut(put(g, a, 720, 654, 2.35, rot=-3, flip=True), rect(330, 600, 980, CH))
    # a hard dark edge behind the car's roof and tail parts its white from the white facade
    edge = Layer(full(24), nd.grey_dilation(auto.a, size=(9, 13)) * kit._rr(W, 70) * .92)
    return kit.compose([Layer(full(60)), clouds, cap, street, edge, auto], ramp="sepia", window=W)


if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE
    kit.save(*picture(), out, "HAVANA"); print("ok", out / "HAVANA.png")
