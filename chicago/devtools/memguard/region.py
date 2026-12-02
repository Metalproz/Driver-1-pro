import sumguard as S,sys,collections
E,H=S.load(sys.argv[1:])
E={k:e for k,e in E.items() if e['first']>=200}
def w(k,pc,e): return 'G '+S.func(pc) if k==0 else 'D %08X'%pc if k==3 else 'H%d '%k+S.site(e)[:60]
def reg(name,lo,hi,only=None):
    agg=collections.OrderedDict()
    for (k,pc,ob),e in E.items():
        if ob>=59990 or e['hi']<lo or e['lo']>=hi: continue
        if only and k not in only: continue
        a=agg.setdefault(w(k,pc,e),[1<<40,0,0]); a[0]=min(a[0],e['lo']); a[1]=max(a[1],e['hi']); a[2]+=e['n']
    print('##',name)
    for x,a in sorted(agg.items(),key=lambda t:t[1][0])[:25]: print('   %-50s %08X..%08X n %d'%(x,a[0],a[1],a[2]))
print('## ABOVE_MALLOC')
agg={}
for (k,pc,ob),e in E.items():
    if ob==59998:
        a=agg.setdefault(w(k,pc,e),[1<<40,0,0]); a[0]=min(a[0],e['lo']); a[1]=max(a[1],e['hi']); a[2]+=e['n']
for x,a in sorted(agg.items()): print('   %-50s %08X..%08X n %d'%(x,*a))
for q,nm in((59997,'FE_NOT_RESIDENT'),(59996,'MCARD_NOT_RESIDENT'),(59995,'IVIEW_NOT_RESIDENT')):
    print('##',nm)
    for (k,pc,ob),e in E.items():
        if ob==q: print('   ',w(k,pc,e)[:80],'%08X..%08X n %d f%d val %s'%(e['lo'],e['hi'],e['n'],e['first'],e['val']))
reg('kernel by host',0,0x10000,(1,2))
reg('DTM',0x1F8BBC,0x1FABBC); reg('tape',0x1FABBC,0x1FD524); reg('cam',0x1FD524,0x1FE000)
reg('host on heap',0x117600,0x1F8BBC,(1,2)); reg('host >1FE000',0x1FE000,0x200000,(1,2))
reg('A1610',0xA1610,0xA16A0); reg('93BC4',0x93BC4,0x93BC8)
m=min([e['lo'] for (k,pc,ob),e in E.items() if k==0 and 0x1FE000<=e['lo']] or [0]); print('deepest write >=1FE000: %08X'%m)
m=[(e['lo'],pc) for (k,pc,ob),e in E.items() if k in(0,3) and 0x93F28<=e['lo']<0x94328]; print('deepest irq stack write %08X pc %08X'%min(m) if m else '-')
mod=collections.defaultdict(lambda:[1<<40,0,0,set()])
for (k,pc,ob),e in E.items():
    if 0x9F000000<=e['lo']<0x9F400000:
        a=mod[ob]; a[0]=min(a[0],e['lo']);a[1]=max(a[1],e['hi']);a[2]+=e['n'];a[3].add(w(k,pc,e).split(' < ')[0][:40])
print('mod-memory blocks written',len(mod),'unblocked',[ (hex(a[0]),hex(a[1]),list(a[3])[:4]) for o,a in mod.items() if o>=65000])
