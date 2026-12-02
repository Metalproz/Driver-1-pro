"""#286: ownership map: object list -> guard/objects.txt (memguard) + objects.json (id -> start,end,allow,name,class)."""
import json,bisect,struct
from scan import A,MG,MODS
from lits import L,D,defs
import sys
runs=json.load(open(MG+'patchruns.json')); notes={int(k,16):v for k,v in runs['notes'].items()}
pw=set(notes)
R=json.load(open(MG+'refs.json'))
inv=lambda n:[k for k,v in defs.items() if v==n]
# our code refs: p69 refs from patched words to addresses D1 does not reference
ours=set()
for a,pc,k,m in R:
    if m=='p69' and pc in pw and k in 'RWA' and a>=0x80084000 and a not in D: ours.add(a)
litn={v for v in L if v>=0x80084000 and v not in D}
ZONES=[(0x800932B0,0x80093F28),(0x80097880,0x800978B0),(0x800988E0,0x800988E8),(0x800988EC,0x800988F0),(0x800A1400,0x800A1610),(0x800A16A0,0x800A1A88)]
inz=lambda a:any(lo<=a<hi for lo,hi in ZONES)
owned=sorted(a for a in ours|litn if inz(a) and not(0x80093F28<=a<0x80094328) and a not in(0x80093000,0x80093300,0x80093700,0x80093B00,0x800A1000,0x80094000))
starts={}
def put(a,name,allow): starts[a]=(name,allow)
for p in range(0x80000000,0x80010000,0x1000): put(p,'kernel',63)
for p in range(0x80010000,0x80084000,0x800): put(p,'text',16)
dref=sorted(a for a in D if 0x80084000<=a<0x80117600)
for a in dref: put(a,'d1',63)
put(0x80084000,'d1',63)
for a in (0x800D8600,0x800E6600,0x800F6600,0x80114600): put(a,'d1',63)
put(0x800932B0,'zero932B0',2|8); put(0x80093350,'ours_or_irqstk',2|8)
put(0x80093F28,'irqstack',1|2|4); put(0x80094328,'d1',63); put(0x80094378,'d1',63)
for a in owned:
    nm=(inv(a)+[sorted(L[a])[0].split(':')[0] if a in L else 'exe'])[0]
    put(a,'O_'+nm,2|8)
put(0x800A1400,'C754_T',2|8); put(0x800A1610,'free_A1610',0); put(0x800A16A0,'COSROWS',2|8|1); put(0x800A1A88,'d1',63)
put(0x800978B0,'d1',63); put(0x800988E8,'d1',63); put(0x800988F0,'d1',63)
for a in range(0x80117600,0x801F8BBC&~0xFFF,0x1000): put(a,'heap',63)
put(0x801F8BBC,'DTM',63); put(0x801FA510,'dtm_tail',63); put(0x801FABBC,'tapeA',63); put(0x801FB774,'tapeC',63); put(0x801FC32C,'tapeB',63); put(0x801FCEE4,'tape_x',63); put(0x801FD524,'tape_cam',63); put(0x801FE000,'stack',63)
put(0x80093B60,'C183_neararr',11); put(0x80093BC4,'free_80093BC4',0); put(0x800939F0,'O_C213_BLNKW',11); put(0x800939F8,'O_C213_LISTW',11)
starts[0x80026000]=('text',17); starts[0x80093F28]=('irqstack',39)
for a in (0x800988E0,0x800988E4,0x800988EC): starts[a]=(starts[a][0],11)   # C183 triage: f_80063C60 zeroes the felony table at level init
ks=sorted(starts); out=[]; meta=[]
for i,a in enumerate(ks):
    e=ks[i+1] if i+1<len(ks) else 0x80200000
    nm,al=starts[a]; meta.append([a,e,al,'%s_%08X'%(nm,a)])
# patched words >= 0x80084000: code/tables of ours: own objects per run
rid=[]
for lo,hi in runs['runs']:
    if lo>=0x80084000: rid.append([lo,hi,24 if lo in(0x800932B8,0x80093750) else 16,'CAVE_%08X'%lo]); [rid.append([a,a+4,16|8,'CAVEW_%08X'%a]) for a in litn if lo<=a<hi]
idn=1; J={}
lines=[]
for a,e,al,n in meta+rid:
    lines.append('%08X %08X %d %d %s'%(a,e,al,idn,n[:38])); J[idn]=[a,e,al,n]; idn+=1
for a in sorted(pw): lines.append('code %08X %08X'%(a,a+4))
for m in meta+rid:
    if m[3].startswith(('CAVE_800932B8','CAVE_80093750')): pass
# caves keep original words in between (manifest-only words included): treat whole runs as our code
for lo,hi in runs['runs']:
    if hi-lo>=32: lines.append('code %08X %08X'%(lo,hi))
open(MG+'guard/objects.txt','w').write('\n'.join(lines)+'\n')
J[59999]=[0x1F800000,0x1F800400,63,'scratchpad']; J[59998]=[0,0,63,'ABOVE_MALLOC']; J[0]=[0,0,63,'none']; J[59997]=[0,0,63,'FE_NOT_RESIDENT']; J[59996]=[0,0,63,'MCARD_NOT_RESIDENT']; J[59995]=[0,0,63,'IVIEW_NOT_RESIDENT']
json.dump(J,open(MG+'guard/objects.json','w'))
print(len(J),'objects; owned words',len(owned),'caves>=84000',len(rid))
