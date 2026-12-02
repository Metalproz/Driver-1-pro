"""#286 VRAM rect ownership: per level key, host rects (by site) vs guest uploads / fills that overlap them AFTER the host wrote them."""
import sys,collections,sumguard as S,os
for f in sys.argv[1:]:
    S.load([f])     # selects exe
    ent=[]
    for l in open(f):
        if not l.startswith('#V '): continue
        t=l.split(); k,x,y,w,h=map(int,t[1:6]); lvl=int(t[6],16); n,fi,la=map(int,t[7:10]); st=[int(v,16) for v in t[10:]]
        ent.append((k,x,y,w,h,lvl,n,fi,la,st))
    S.syms(sorted({r for e in ent for r in e[9]}))
    skip={'mg_vram','gr_vram_transfer_in','vram_put'}
    def site(st):
        fr=[g for r in st for g in S._c[r] if g[0] not in skip]
        return ' < '.join(g[0] for g in fr[:2]) if fr else '?'
    print(os.path.basename(f),len(ent),collections.Counter(e[0] for e in ent))
    for lvl in sorted({e[5] for e in ent}):
        host=[e for e in ent if e[5]==lvl and e[0]==1]; gst=[e for e in ent if e[5]==lvl and e[0]!=1]
        if not host: continue
        ov=collections.Counter(); ex={}
        for a in host:
            for b in gst:
                if (b[3]>=512 and b[4]>=256) or b[8]<=a[8]: continue
                if a[1]<b[1]+b[3] and b[1]<a[1]+a[3] and a[2]<b[2]+b[4] and b[2]<a[2]+a[4]:
                    key=(site(a[9]),b[0]); ov[key]+=1; ex.setdefault(key,(a[1:5],a[6:9],b[1:5],b[6:9]))
        hh=collections.Counter()
        print('  level key %03X: host rects %d, guest rects %d, overlaps:'%(lvl,len(host),len(gst)))
        for k,v in ov.most_common(12): print('     %-60s %s x%d e.g. host %s (n,f,l)%s guest %s %s'%(k[0][:60],'fill' if k[1]==2 else 'load',v,*ex[k]))
        # host vs host different sites
        hv=collections.Counter(); hx={}
        for i,a in enumerate(host):
            for b in host[i+1:]:
                sa,sb=site(a[9]).split(' < ')[0],site(b[9]).split(' < ')[0]
                if sa!=sb and a[1]<b[1]+b[3] and b[1]<a[1]+a[3] and a[2]<b[2]+b[4] and b[2]<a[2]+a[4]:
                    hv[tuple(sorted((sa,sb)))]+=1; hx.setdefault(tuple(sorted((sa,sb))),(a[1:5],a[6:9],b[1:5],b[6:9]))
        for k,v in hv.most_common(12): print('     HOST/HOST %s x%d %s'%(k,v,hx[k]))
