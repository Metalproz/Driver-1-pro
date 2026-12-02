"""#286 memmap guard: project RAM tables with their REAL extents vs every other project word (exe words of probe 69 + plugin literals).
Exit 1 when a foreign word lies inside a table (C721 / C758 class). EXE=path to check another patched exe."""
import json,sys,os,struct
import scan
from scan import A,MG
from lits import L
T=[('SHD (C102 per-car shadow offsets, 25 x 16)',0x80093480,25*16,{0x80094718,0x80094798}),('SBUF (C102 vertex copy)',0x80093440,64,set()),
('TAB (C143)',0x80093648,256,set()),('OVR (C237, 25 x 12)',0x80093810,300,set()),('FCL (C239, 25 B)',0x80093950,25,set()),
('YH (C232, 8 x i16)',0x80093980,16,set()),('TWST (C165, 8 x 2 i16)',0x800937B0,32,set()),('H (C181 tables)',0x80093A00,0x134,set()),
('near-car array (C183, 25 w)',0x80093B60,100,set()),('C287 nodes (9 w)',0x80093F00,36,set()),('T (C754, 132 w)',0x800A1400,528,set()),
('cosmetics rows (C42, 10 x 100)',0x800A16A0,1000,set()),('CBXT (C147, 6 rows)',0x80093770,0x34,set())]
exe=os.environ.get('EXE')
refs=[]
if exe:
    d,b=scan.ps(exe); refs=scan.scan('x',d,b)
else: refs=[tuple(r) for r in json.load(open(MG+'refs.json')) if r[3]=='p69']
pw={int(k,16) for k in json.load(open(MG+'patchruns.json'))['notes']}
bad=0
for n,b,sz,own in T:
    inside={}
    for a,pc,k,m in refs:
        if b<a<b+sz and k in 'RWA' and pc in pw: inside.setdefault(a,[set(),set()])[0].add('%08X'%pc)
    for a,s in L.items():
        if b<a<b+sz: inside.setdefault(a,[set(),set()])[1]|={x for x in s}
    print('%-46s %08X..%08X'%(n,b,b+sz))
    for a in sorted(inside): print('     +%03X %08X exe %s src %s'%(a-b,a,','.join(sorted(inside[a][0]))[:40],','.join(sorted(inside[a][1]))[:60]))
