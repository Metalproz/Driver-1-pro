"""city_newtown.py - C909: Newtown's city picture in Driver 1's style (128 x 228, 16 colours).

    python city_newtown.py [OUT_DIR]  -> NEWTOWN.4bit / .clut / .png

Newtown (CREDITS.LEV, Driver 1 disc) is Reflections' home town Newcastle upon Tyne: its textures are called TBRIDGE, SWINGB1,
QUAYSIDE, its town sign says so. The picture: the great steel arch bridge out of the top of the frame, the level's own saloon
(car model 5) out of the bottom, the quay with the office tower behind. All shapes and textures are read from the player's
Driver 1 disc, rendered here and relit in hard black and white; water, quay and road are drawn by the code. No image inputs."""
import sys, os, math, struct, tempfile
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parent))
import kit, car_model as cm
from kit import CW,CH,Layer,compose
from scipy import ndimage as nd
from PIL import Image,ImageDraw
QUAD={1,5,7,9,11,17,19,21,23}; TRI4={4,10,20,22}; TRI1={0,8,16,18}; TEX={4,5,6,7,10,11,20,21,22,23}
def c555(v): return ((v&31)<<3,((v>>5)&31)<<3,((v>>10)&31)<<3)
def tex_images(lev):
    from texpages import read_pages
    ti,pages=read_pages(lev); cache={}
    names=lev.loadtime.get(5).data
    nm={}
    for pg,dets in enumerate(ti.details):
        for k,(_i,off,x,y,w,h) in enumerate(dets): nm[(pg,k)]=(names[off:names.index(b"\0",off)].decode("latin1"),x,y,w,h)
    def tex(pg,k,clut=None):
        key=(pg,k,clut)
        if key not in cache:
            try:
                P=pages[pg]; cl=struct.unpack("<16H",(clut or P.cluts[k])[:32])
                lut=np.array([c555(v)+(0 if v==0 else 255,) for v in cl],np.uint8)
                t=np.frombuffer(bytes(P.texels),np.uint8).reshape(256,128); i=np.empty((256,256),np.uint8); i[:,0::2]=t&15; i[:,1::2]=t>>4
                cache[key]=lut[i]
            except Exception: cache[key]=None
        return cache[key]
    return tex,nm
class World:
    def __init__(s,level="CREDITS"):
        from c227_lows import d1_level
        from models import inmem_models, area_models, model_names
        import d1cells
        fd,p=tempfile.mkstemp(suffix=".lev")
        with os.fdopen(fd,"wb") as f: f.write(d1_level(level))
        try: lev,hdr,sp,strad,regs=d1cells.extract(p)
        finally: os.remove(p)
        s.lev=lev; objs,_,_=d1cells.unique_objects(hdr,sp,strad,regs); s.objs=list(objs.values())
        mem,_=inmem_models(lev); s.models={**area_models(lev),**mem}; s.names=model_names(lev); s.tex,s.tn=tex_images(lev); s.pc={}
    def polys(s,mid):
        from models import POLY_SIZES
        if mid in s.pc: return s.pc[mid]
        out=[]; m=s.models.get(mid)
        if m is not None:
            src=s.models.get(m.instance_number,m) if (m.instance_number>=0 and m.instance_number!=m.index) else m
            try: vs=[struct.unpack_from("<3h",src.data,src.vertices+8*i) for i in range(src.num_vertices)]
            except struct.error: vs=[]
            pm=m if m.num_polys else src; q=pm.poly_block
            for _ in range(pm.num_polys if vs else 0):
                if q>=len(pm.data): break
                t=pm.data[q]&31; size=POLY_SIZES.get(t)
                if not size: break
                r=pm.data[q:q+size]; q+=size
                if t in QUAD: idx=list(r[4:8])
                elif t in TRI4: idx=list(r[4:7])
                elif t in TRI1: idx=list(r[1:4])
                else: continue
                if len(idx)==4 and idx[2]==idx[3]: idx=idx[:3]
                if any(i>=len(vs) for i in idx): continue
                o=12 if t in (22,23) else 8
                tx=(r[1],r[2],[(r[o+2*j],r[o+1+2*j]) for j in range(len(idx))]) if t in TEX and size>=16 else None
                out.append(([vs[i] for i in idx],tuple(r[-4:-1]) if size>=12 else (128,)*3,tx))
        s.pc[mid]=out; return out
    def tris(s,keep=lambda o,m:True):
        """list of (P 4x3 float world, col, tx, model id)"""
        out=[]
        for o in s.objs:
            m=s.models.get(o.model)
            if m is None or not keep(o,m): continue
            a=o.yang*2*math.pi/64; c,sn=math.cos(a),math.sin(a)
            spr=bool(m.shape_flags&0x4000)
            for P,col,tx in s.polys(o.model):
                out.append(([(o.x+v[0]*c+v[2]*sn,o.y+v[1],o.z-v[0]*sn+v[2]*c) for v in P],col,tx,o.model,(o.x,o.y,o.z) if spr else None,P))
        return out
def camera(eye,target,roll=0.):
    """PS1 world: y down. Returns 3x3 with rows right, down, forward"""
    e,t=np.array(eye,float),np.array(target,float); f=t-e; f/=np.linalg.norm(f)
    d=np.array([0,1.,0]); r=np.cross(d,f); r/=np.linalg.norm(r); d=np.cross(f,r)
    if roll: c,s_=math.cos(roll),math.sin(roll); r,d=r*c+d*s_,d*c-r*s_
    return np.stack([r,d,f]),e
def render(tris,tex,R,eye,w,h,foc,cx=None,cy=None,bright=1.,near=60.,bias=None):
    """-> rgb float, depth (inf = nothing), id. Perspective correct. Nearest texel."""
    cx=w/2 if cx is None else cx; cy=h/2 if cy is None else cy
    rgb=np.zeros((h,w,3),np.float32); zb=np.full((h,w),np.inf); ids=np.full((h,w),-1,np.int32); nrm=np.zeros((h,w,3),np.float32)
    for P,col,tx,mid,spr,loc in tris:
        if spr is not None:            # sprite: turn to the camera
            rr=np.array([R[0][0],0,R[0][2]]); rr/=np.linalg.norm(rr)
            P=[(spr[0]+v[0]*rr[0],spr[1]+v[1],spr[2]+v[0]*rr[2]) for v in loc]
        V=(np.asarray(P,float)-eye)@R.T; Wp=np.asarray(P,float)
        if (V[:,2]<=near).all(): continue
        uv=np.asarray(tx[2],float) if tx else np.zeros((len(P),2))
        n=np.cross(Wp[1]-Wp[0],Wp[2]-Wp[0]); L=np.linalg.norm(n); n=n/L if L else n
        img=tex(tx[0],tx[1]) if tx else None
        faces=((0,1,2),)+(((0,2,3),) if len(P)==4 else ())
        A=np.hstack([V,uv])
        for f in faces:
            poly=[A[i] for i in f]; cl=[]
            for i in range(3):
                a,b=poly[i],poly[(i+1)%3]
                if a[2]>near: cl.append(a)
                if (a[2]>near)!=(b[2]>near): k=(near-a[2])/(b[2]-a[2]); cl.append(a+(b-a)*k)
            for j in range(1,len(cl)-1):
                T=np.array([cl[0],cl[j],cl[j+1]]); iz=1/T[:,2]; X=T[:,0]*iz*foc+cx; Y=T[:,1]*iz*foc+cy
                x0,x1=int(max(0,math.floor(X.min()))),int(min(w-1,math.ceil(X.max()))); y0,y1=int(max(0,math.floor(Y.min()))),int(min(h-1,math.ceil(Y.max())))
                if x1<x0 or y1<y0: continue
                d=(Y[1]-Y[2])*(X[0]-X[2])+(X[2]-X[1])*(Y[0]-Y[2])
                if abs(d)<1e-6: continue
                gx,gy=np.meshgrid(np.arange(x0,x1+1)+.5,np.arange(y0,y1+1)+.5)
                l0=((Y[1]-Y[2])*(gx-X[2])+(X[2]-X[1])*(gy-Y[2]))/d; l1=((Y[2]-Y[0])*(gx-X[2])+(X[0]-X[2])*(gy-Y[2]))/d; l2=1-l0-l1
                ins=(l0>=-1e-6)&(l1>=-1e-6)&(l2>=-1e-6)
                q=l0*iz[0]+l1*iz[1]+l2*iz[2]
                with np.errstate(divide="ignore",invalid="ignore"): z=1/q
                sub=zb[y0:y1+1,x0:x1+1]; ok=ins&(z<sub)
                if not ok.any(): continue
                if img is not None:
                    u=(l0*iz[0]*T[0,3]+l1*iz[1]*T[1,3]+l2*iz[2]*T[2,3])*z; v=(l0*iz[0]*T[0,4]+l1*iz[1]*T[1,4]+l2*iz[2]*T[2,4])*z
                    c=img[np.clip(np.nan_to_num(v),0,255).astype(int),np.clip(np.nan_to_num(u),0,255).astype(int)]; ok&=c[...,3]>0; cc=c[...,:3].astype(np.float32)
                else: cc=np.broadcast_to(np.array(col,np.float32),ok.shape+(3,))
                sub[ok]=z[ok]; rgb[y0:y1+1,x0:x1+1][ok]=cc[ok]*bright; ids[y0:y1+1,x0:x1+1][ok]=mid; nrm[y0:y1+1,x0:x1+1][ok]=n
    return rgb,zb,ids,nrm
LUM=np.array([.30,.59,.11],np.float32)
def car(W,ent,az,el,dist,foc,cx,cy,roll=0.,key=(-.35,-.9,-.35),tilt=0.,flank=95.,glare=1.):
    """hero car: own light on the disc's model + texture -> grey, alpha, ground-shadow alpha"""
    d=W.lev.loadtime.get(28).data; e=struct.unpack_from("<3i",d,4+12*ent)[0]; b=4+12*13; n=struct.unpack_from("<i",d,b+e)[0]
    V,P=cm.decode(bytes(d[b+e+4:b+e+4+n])); V=np.array(V,float)
    fn=[]
    for p in P:
        q=V[p['v']]; m=np.cross(q[1]-q[0],q[2]-q[0]); L=np.linalg.norm(m); m=m/L if L else m
        fn.append(m)
    # outward side by winding: the majority against the body centre
    if sum(np.sign(m@V[p['v']].mean(0)) for m,p in zip(fn,P))<0: fn=[-m for m in fn]
    WH={1:(330,-270,190),2:(315,-280,185),5:(370,-285,190)}[ent]; Rw=88; yb=V[:,1].max()+38
    tr=[]
    for p,m in zip(P,fn):
        nm=W.tn.get((p['page'],p['id']),('?',))[0]
        tr.append((V[p['v']],p['color'],(p['page'],p['id'],p['uv']) if p['uv'] else None,m,nm))
    a,bb=math.radians(az),math.radians(el); D=np.array([math.sin(a)*math.cos(bb),-math.sin(bb),-math.cos(a)*math.cos(bb)])
    c=np.array([0,20.,0]); R,eye=camera(c+D*dist,c,math.radians(roll))
    K=np.array(key,float); K/=np.linalg.norm(K)
    # texture medians per part: the painted lacquer becomes light silver, detail stays
    g=np.zeros((CH,CW),np.float32); zb=np.full((CH,CW),np.inf)
    def raster(P3,uv,img,fun):
        T=(np.asarray(P3,float)-eye)@R.T
        for f in ((0,1,2),)+(((0,2,3),) if len(P3)==4 else ()):
            A=T[list(f)]; iz=1/A[:,2]; X=A[:,0]*iz*foc+cx; Y=A[:,1]*iz*foc+cy
            x0,x1=int(max(0,X.min())),int(min(CW-1,X.max()+1)); y0,y1=int(max(0,Y.min())),int(min(CH-1,Y.max()+1))
            if x1<x0 or y1<y0: continue
            de=(Y[1]-Y[2])*(X[0]-X[2])+(X[2]-X[1])*(Y[0]-Y[2])
            if abs(de)<1e-6: continue
            gx,gy=np.meshgrid(np.arange(x0,x1+1)+.5,np.arange(y0,y1+1)+.5)
            l0=((Y[1]-Y[2])*(gx-X[2])+(X[2]-X[1])*(gy-Y[2]))/de; l1=((Y[2]-Y[0])*(gx-X[2])+(X[0]-X[2])*(gy-Y[2]))/de; l2=1-l0-l1
            z=1/(l0*iz[0]+l1*iz[1]+l2*iz[2]); sub=zb[y0:y1+1,x0:x1+1]; ok=(l0>=-1e-6)&(l1>=-1e-6)&(l2>=-1e-6)&(z<sub)
            if not ok.any(): continue
            B=[l0*iz[0]*z,l1*iz[1]*z,l2*iz[2]*z]; t=np.full(ok.shape,110.,np.float32)
            if img is not None:
                U=np.asarray(uv,float)[list(f)]; u=B[0]*U[0,0]+B[1]*U[1,0]+B[2]*U[2,0]; v=B[0]*U[0,1]+B[1]*U[1,1]+B[2]*U[2,1]
                t=nd.map_coordinates(img,[np.clip(v,0,255),np.clip(u,0,255)],order=1,mode="nearest")
            w=sum(B[i][...,None]*np.asarray(P3)[f[i]] for i in range(3))
            val=fun(t,w,B,f); sub[ok]=z[ok]; g[y0:y1+1,x0:x1+1][ok]=val[ok]
    # smooth normals over edges flatter than 40 degrees
    share={}
    for q,_,_,m,_ in tr:
        for v in q: share.setdefault(tuple(v),[]).append(m)
    def vn(v,m):
        s=sum(k for k in share[tuple(v)] if k@m>.72); return s/np.linalg.norm(s)
    H=K-R[2]; H/=np.linalg.norm(H)
    for q,col,tx,m,nm in tr:
        img=None if tx is None else W.tex(tx[0],tx[1])[...,:3]@LUM
        N=[vn(v,m) for v in q]
        glass="WIN" in nm or nm=="BWN"; under=nm=="UNDER"; front=("FNT" in nm or "FRNT" in nm)
        def fun(t,w,B,f,N=N,glass=glass,under=under,front=front):
            n=sum(B[i][...,None]*N[f[i]] for i in range(3)); n/=np.linalg.norm(n,axis=-1,keepdims=True)
            if under: return np.full(t.shape,8.,np.float32)
            up=np.clip(-n[...,1],0,1); k=np.clip(n@K,0,1); sp=np.clip(n@H,0,1)**30
            if glass:
                if up.mean()>.25:             # front screen: the sky slides over it from one side (as LA's and Miami's cars)
                    q=np.clip((w[...,0]*glare+w[...,1]*.55+95)/290,0,1); return 14+215*q**1.7+(t>95)*60
                return t*.35+np.clip((w[...,1]+118)/-60+.55,0,1)*60+(t>95)*70
            if front: return np.clip((t-76)*4.2,6,250)
            L=(.16+1.25*k+.55*up**1.5)*(t/98)**1.25*165+sp*90
            side=np.clip(1-up*3,0,1); L=L+side*flank*np.exp(-((w[...,1]+18)/26)**2)
            return L
        raster(q,tx[2] if tx else None,img,fun)
    for zf in WH[:2]:
        for s in (1,-1):
            cxw=s*(WH[2]+8); hub=np.array([cxw,yb-Rw,-zf]); M=22; an=[2*math.pi*k/M for k in range(M)]
            ring=lambda x,r:[np.array([x,hub[1]+r*math.sin(t),hub[2]+r*math.cos(t)]) for t in an]
            o,i,h=ring(cxw,Rw),ring(cxw-s*70,Rw),ring(cxw+s,Rw*.62)
            for k in range(M):
                j=(k+1)%M; raster([o[k],o[j],i[j],i[k]],None,None,lambda t,w,B,f:np.full(t.shape,10.))
                raster([hub,o[k],o[j]],None,None,lambda t,w,B,f:np.full(t.shape,16.))
                c1=hub+[s*1.5,0,0]
                def cap(t,w,B,f):
                    r=np.hypot(w[...,1]-hub[1],w[...,2]-hub[2])/Rw; q=np.arctan2(w[...,1]-hub[1],w[...,2]-hub[2])
                    return np.where(r>.52,235,np.where(r<.2,240,np.where(np.sin(q*10)>0,205,40))).astype(np.float32)
                raster([c1,h[k],h[j]],None,None,cap)
    al=np.isfinite(zb).astype(np.float32)
    # ground shadow: footprint under the body, thrown away from the light
    foot=np.array([[x,yb,z] for x,z in ((-190,-560),(170,-575),(250,-520),(300,-330),(300,480),(200,560),(-200,560),(-235,-470))]); T=(foot-eye)@R.T
    im=Image.new("L",(CW,CH)); ImageDraw.Draw(im).polygon([(t[0]/t[2]*foc+cx,t[1]/t[2]*foc+cy) for t in T],fill=255)
    return g,al,np.asarray(im,np.float32)/255
def bridge(W,keep,eye,target,foc,cx,cy,key=(-.6,-.5,-.6),roll=0.,gain=1.):
    T=W.tris(keep); R,e=camera(eye,target,roll); rgb,z,ids,n=render(T,W.tex,R,e,CW,CH,foc,cx,cy)
    K=np.array(key,float); K/=np.linalg.norm(K); t=rgb@LUM
    v=e-0; facing=np.sign((n@R[2]));  n=-n*facing[...,None]           # two-sided: normal towards the eye
    k=np.clip(n@K,0,1); return t,z,ids,k
def poly(pts,blur=0):
    im=Image.new("L",(CW,CH)); ImageDraw.Draw(im).polygon([tuple(p) for p in pts],fill=255); a=np.asarray(im,np.float32)/255
    return nd.gaussian_filter(a,blur) if blur else a
INF=np.isinf; W=None
MAIN={108,109,110,5,14,111,148,149,150,74,121}
def arch(e,t,f,cx,cy,key=(-.6,-.5,-.6),models=MAIN,dark=12,gain=330):
    t_,z,ids,k=bridge(W,lambda o,m:o.model in models and abs(o.x-19500)<4500 and -52000<o.z<38000,e,t,f,cx,cy,key)
    g=np.clip((t_/120)**1.5*(dark+gain*k**1.6),0,250); a=(~INF(z)).astype(np.float32); return g,a,ids
def solid(a,ymax):
    """silhouette of a lattice part, holes closed, only above ymax (white sky inside the gold line)"""
    b=a>0; b=nd.binary_closing(np.pad(b,60),np.ones((25,25)))[60:-60,60:-60]
    cols=np.where(b.any(0))[0]; m=np.zeros_like(b)
    top=np.where(b.any(0),b.argmax(0),CH)
    y=np.arange(CH)[:,None]; m=(y>=top[None])&(y<ymax); return m.astype(np.float32)
def town(e,t,f,cx,cy,drop=(),lo=70,gain=2.2):
    T=W.tris(lambda o,m:o.model not in {108,109,110,111,158,159,160,126,127,82,85,74}|set(drop))
    R,ee=camera(e,t); rgb,z,i,n=render(T,W.tex,R,ee,CW,CH,f,cx,cy); g=np.clip(((rgb@LUM)-lo)*gain+20,0,250); return g,(~INF(z)).astype(np.float32),z
Y,X=np.mgrid[0:CH,0:CW].astype(np.float32)
def water(seed,scale=(5,60),cut=.2,y0=500):
    r=np.random.default_rng(seed); n=nd.gaussian_filter(r.standard_normal((CH,CW)),scale); n/=n.std()
    return np.where(n>cut,245.,20.).astype(np.float32)
WHITE=np.full((CH,CW),248.,np.float32); BLACK=np.full((CH,CW),10.,np.float32)
def up(a,win,x0=48,x1=976):
    """a landmark that may leave the window only through the top"""
    return a*np.maximum(kit._rr(win,70),(Y<win[1]+75)&(X>x0)&(X<x1))
def down(a,win,x0=48,x1=976,y1=876):
    return a*np.maximum(kit._rr(win,70),(Y>win[3]-75)&(X>x0)&(X<x1)&(Y<y1))
def road(poly_,marks):
    a=poly(poly_); m=sum(poly(p) for p in marks); return a,np.where(m>0,240.,10.).astype(np.float32)
def bridge_picture(eye,tgt,foc,cx,cy,carp,win=(32,250,992,790),tw=(1350,770,512),key=(-.6,-.5,-.6),dark=16,gain=190,hz=606,quay=(690,672),bx=(48,976)):
    g,a,_=arch(eye,tgt,foc,cx,cy,key,dark=dark,gain=gain)
    q=np.clip((g-28)/150,0,1); g=np.clip(g,0,30)+218*q*q*(3-2*q)          # steel: lit pieces white, the rest black
    tg,ta,tz=town((-9000,-3000,-6000),(12000,-2500,42000),*tw,lo=85,gain=3); tg=np.clip(tg,14,212)
    c,ca,cs=car(W,*carp); r=np.random.default_rng(4); n=nd.gaussian_filter(r.standard_normal((CH,CW)),(5,45)); n/=n.std(); wt=np.where(n>1.15,240,np.where(n<-.55,60,138)).astype(np.float32)
    ra,rg=road([(0,quay[0]),(1024,quay[1]),(1024,912),(0,912)],[[(0,quay[0]),(1024,quay[1]),(1024,quay[1]+13),(0,quay[0]+13)],
        [(60,790),(250,752),(262,764),(60,812)]])
    L=[Layer(WHITE),Layer(tg,ta*(Y<hz)*(X>500)),Layer(wt,(Y>hz).astype(np.float32)),Layer(WHITE,up(solid(a,win[1]+5),win,*bx),True),Layer(g,up(a,win,*bx),True),
       Layer(rg,ra),Layer(BLACK,down(cs,win)*(Y<873),True),Layer(c,down(ca,win),True)]
    return compose(L,window=win)

def concept_a():
    return bridge_picture((33000,-1700,-51000),(20000,-5500,-15500),1360,515,385,(5,33,21,1900,1220,650,654,-3),win=(32,196,992,790),tw=(1420,790,505),dark=20,gain=420,key=(-.8,-.35,-.5))
if __name__=="__main__":
    out=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent; W=World(); kit.save(*concept_a(),out,"NEWTOWN")
