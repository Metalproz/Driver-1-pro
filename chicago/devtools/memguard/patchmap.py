"""exe-diff + manifest patches -> cave / patch ranges; for each cave run: D1 references into it (exe.orig + overlays) from unpatched code."""
import os,struct,re,json,collections
from scan import MODS,A,MG
o,base=MODS['d1']; p,_=MODS['p69']
diff={base+i:(struct.unpack_from('<I',o,i)[0],struct.unpack_from('<I',p,i)[0]) for i in range(0,len(o)&~3,4) if o[i:i+4]!=p[i:i+4]}
man=open(os.environ.get('MG_PKG',A+'devtest/_probe_pkgs/probe_d2_cities_69')+'/driver.chicago/0.1.0/manifest.toml',encoding='utf-8').read()
pat={}
dup=[]
for m in re.finditer(r'\[\[patch\]\]\s*\nfeature = "([^"]+)"\s*\ntarget = "([^"]+)"\s*\naddress = (0x[0-9A-Fa-f]+)\s*\nexpected = "([^"]*)"\s*\nreplace = "([^"]*)"\s*(?:#\s*(.*))?',man):
    f,t,a,e,r,n=m.groups(); a=int(a,16)
    if a in pat: dup.append(a)
    pat[a]=(t,e,r,(n or '').strip())
print('exe diff words',len(diff),'manifest patches',len(pat),'dups',len(dup),'targets',collections.Counter(v[0] for v in pat.values()))
miss=[a for a in diff if a not in pat]; extra=[a for a in pat if a not in diff]
print('in exe not manifest',len(miss),[hex(a) for a in miss[:20]]); print('manifest only',len(extra),[(hex(a),pat[a][3][:50]) for a in extra[:100]])
bad=[a for a in pat if a in diff and bytes.fromhex(pat[a][2].replace(' ',''))!=struct.pack('<I',diff[a][1])]
print('value mismatch',len(bad),[hex(a) for a in bad[:10]])
allp=sorted(set(diff)|set(pat))
runs=[]
for a in allp:
    if runs and a-runs[-1][1]<=8: runs[-1][1]=a
    else: runs.append([a,a])
runs=[(a,b+4) for a,b in runs]
json.dump({'runs':runs,'notes':{hex(a):pat[a][3] for a in pat}},open(MG+'patchruns.json','w'))
R=json.load(open(MG+'refs.json'))
ps=set(allp)
big=[r for r in runs if r[1]-r[0]>=0x20]
print('runs',len(runs),'runs>=32B',len(big),sum(b-a for a,b in big))
for a,b in big:
    hits=[r for r in R if r[3]!='p69' and a<=r[0]<b and r[2]!='J' and r[1] not in ps and not(a<=r[1]<b)]
    hj=[r for r in R if r[3]!='p69' and a<=r[0]<b and r[2]=='J' and r[1] not in ps and not(a<=r[1]<b)]
    n=pat.get(a,('','','',''))[3][:60]
    if hits: print('%08X..%08X %5d  %s | dataRefs %s'%(a,b,b-a,n,' '.join('%08X<-%s:%08X%s'%(h[0],h[3],h[1],h[2]) for h in hits[:6])))
print('--- jump/call refs into patched runs >=12 bytes from unpatched pcs (not run start)')
for a,b in runs:
    if b-a<12: continue
    hj=[r for r in R if r[3]!='p69' and a<=r[0]<b and r[2]=='J' and r[1] not in ps and not(a<=r[1]<b)]
    if hj: print('%08X..%08X %s | %s'%(a,b,pat.get(a,('','','',''))[3][:50],' '.join('%08X<-%s:%08X'%(h[0],h[3],h[1]) for h in hj[:5])))
