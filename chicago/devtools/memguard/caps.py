"""#286: high-water of fixed-capacity arrays from guard tables: caps.py FILES. Array list: name, base, stride, cap (bytes = stride * cap)."""
import sys,sumguard as S
ARR=[('spool queue (gp+0x27C..), 16 B x 48',0x800A7BA4,16,48),
('model table 0x80115600 (2048 ptr)',0x80115600,4,2048),
('ped slots 0x800BFA7C 20 x 0x58',0x800BFA7C,0x58,20),
('car_data 0x8009B0A4 20/21 x 0x18C',0x8009B0A4,0x18C,21),
('AI records 0x80098950 24 x 0x50',0x80098950,0x50,24),
('C183 near-car array 0x80093B60 25 w',0x80093B60,4,25),
('C754 T 0x800A1400 132 w',0x800A1400,4,132),
('C237 path nodes 0x80093810',0x80093810,4,76),
('scenery coll. objects 0x800BC004 60 x 0x20',0x800BC004,0x20,60),
('cosmetics rows 0x800A16A0 10 x 100',0x800A16A0,100,10),
('prim buffer 0 0x800D8600 0x1E000',0x800D8600,1,0x1E000),
('prim buffer 1 0x800F6600 0x1E000',0x800F6600,1,0x1E000),
('tape A.. 0x801FABBC 13380 B',0x801FABBC,1,0x3444)]
E,H=S.load(sys.argv[1:])
for n,b,st,cap in ARR:
    lo=b&0x1FFFFF; hi=lo+st*cap
    mx=0; w={}
    for (k,pc,ob),e in E.items():
        if e['first']<200 or e['hi']<lo or e['lo']>=hi+0x40000 or ob>=59990: continue
        if e['lo']<hi and e['lo']>=lo:
            if e['hi']>=hi and e['hi']<hi+0x2000: w[(S.func(pc) if k==0 else str(pc)[:40])]=(e['lo'],e['hi'])
            mx=max(mx,min(e['hi'],hi-1))
    print('%-44s hi %08X use %d / %d%s'%(n,mx|0x80000000,(mx-lo)//st+1 if mx else 0,cap,'  CROSSES END: '+str({a:('%X'%x,'%X'%y) for a,(x,y) in list(w.items())[:4]}) if w else ''))
