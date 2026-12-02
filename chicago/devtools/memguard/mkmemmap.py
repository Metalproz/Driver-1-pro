"""#286: the ownership table memmap.csv + memmap.md: exe caves / patch runs (probe 69 exe + manifest), our RAM words, Driver 1 regions, overlays, mod memory,
VRAM; shared-by-time rows name their gate. Overlap check: any two 'exclusive' rows that intersect are listed."""
import json,csv,bisect,collections,re
from scan import A,MG,MODS
from lits import L,D,defs
J=json.load(open(MG+'patchruns.json')); notes={int(k,16):v for k,v in J['notes'].items()}
rows=[]   # start,end,owner,kind,detail
def add(a,b,o,k,d=''): rows.append((a,b,o,k,d))
for lo,hi in J['runs']:
    c=collections.OrderedDict()
    for a in range(lo,hi,4):
        n=notes.get(a)
        if n: c[re.sub(r'\s+\d+$','',n)]=1
    k='cave' if hi-lo>=32 else 'patch'
    add(lo,hi,'ours',k,' + '.join(list(c)[:3])[:110])
obj=json.load(open(MG+'guard/objects.json'))
inv=collections.defaultdict(list)
for k,v in defs.items(): inv[v].append(k)
for k,v in obj.items():
    if v[3].startswith(('O_','C754_T','C183','COSROWS','zero932B0','ours_or')):
        src=sorted({x.split(':')[0] for x in L.get('%08X'%v[0],[])} if isinstance(L.get('%08X'%v[0]),list) else {x.split(':')[0] for x in L.get(v[0],[])})
        add(v[0],v[1],'ours','RAM word' if v[1]-v[0]<=16 else 'RAM table',(','.join(inv.get(v[0],[])[:2])+' '+','.join(src[:3])).strip() or v[3])
B=[(0x80000000,0x80010000,'BIOS kernel','region','rand seed word 0x80009010 written by C211 / C649 (BIOS data word)'),
(0x80010000,0x80012800,'Driver 1','rodata','strings / jump tables; unreferenced debug texts hold our caves'),
(0x80012800,0x80084000,'Driver 1','code',''),
(0x80084000,0x80097000,'Driver 1','data','initialised data'),
(0x80097000,0x800D8600,'Driver 1','bss','cars, AI, peds, tables'),
(0x80093310,0x80094378,'Driver 1 intr.c','region','interrupt environment; handler stack top 0x80094328 (deepest write seen 0x800941C8), low part = our caves / words'),
(0x800D8600,0x800F6600,'Driver 1','prim buffer 0','0x1E000 B; with Extra draw the primitives live in the GPU-DMA aperture'),
(0x800F6600,0x80114600,'Driver 1','prim buffer 1','0x1E000 B'),
(0x800E6600,0x800F2A88,'MCARD.BIN','overlay (shared by time)','gate: MCARD runs with the level paused (C373 / C722 / C360 copy + restore 0xC800 B at 0x800E6600 + all VRAM; C757 cave 0x800E7664 written only while MCARD signature resident)'),
(0x8010C600,0x80112600,'MCARD.BIN','card buffers (shared by time)','0x8010C600 file image, 0x8010E600 / 0x80110600 verify buffers = tail of prim buffer 1; C756 reads / clears +0x600 / +0x800 inside MCARD only'),
(0x80114600,0x80115600,'Driver 1','malloc scratch','0x1000'),
(0x80115600,0x80117600,'ours (S4a)','model table','2048 pointers; FRONTEND RAM in menus (cave ZT clears it at every level start)'),
(0x80117600,0x801F5000,'Driver 1 level heap','heap','S4C: cell objects on the heap only below 0x801F5000'),
(0x801C0000,0x801D7000,'FRONTEND.BIN','overlay (shared by time)','gate: menus only (level heap reloaded at each level start); host patches check the original words first'),
(0x801E0000,0x801F3888,'IVIEW.BIN / CRED.BIN','overlay (shared by time)','gate: CITY 2 / 6 or credits only (their heap ends below 0x801E0000)'),
(0x801F8BBC,0x801FABBC,'Driver 1','DTx.BIN','8 KB read (6484 B used)'),
(0x801FABBC,0x801FE000,'Driver 1','replay tape','pads 3 streams, camera 0x801FD524, params 0x801FD790'),
(0x801FE000,0x80200000,'Driver 1','stack','top 0x801FFFF0'),
(0x9F000000,0x9F002000,'ours (host-only)','mod memory','old model-table slot (C297)'),(0x9F002000,0x9F082000,'ours (host-only)','mod memory','cell-object buffer + C297 carry + top blocks (cop array, chairs)'),
(0x9F082000,0x9F200000,'ours (host-only)','mod memory','pool blocks in allocation order'),
(0x1F800000,0x1F800400,'Driver 1','scratchpad','')]
for b in B: add(*b)
rows.sort()
w=csv.writer(open(MG+'memmap.csv','w',newline=''))
w.writerow(['start','end','bytes','owner','kind','detail'])
for r in rows: w.writerow(['%08X'%r[0],'%08X'%r[1],r[1]-r[0],r[2],r[3],r[4]])
ex=[r for r in rows if r[2]=='ours' and r[3] in('cave','patch','RAM word','RAM table')]
ov=[]
for i,a in enumerate(ex):
    for b in ex[i+1:i+40]:
        if b[0]>=a[1]: break
        if a[3] in('RAM word','RAM table') or b[3] in('RAM word','RAM table'): ov.append((a,b))
print(len(rows),'rows; ours-vs-ours intersections',len(ov))
for a,b in ov: print('  %08X..%08X %s %s | %08X..%08X %s %s'%(a[0],a[1],a[3],a[4][:40],b[0],b[1],b[3],b[4][:40]))
tot=collections.Counter()
for r in ex: tot[r[3]]+=r[1]-r[0]
print(dict(tot))
