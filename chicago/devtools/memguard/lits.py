import re,glob,json,collections,bisect,os
from scan import A,MG
P=A+'driver_personal/'
fs=[f for f in glob.glob(P+'*.c')+glob.glob(P+'chicago/*/*.c')+glob.glob(P+'chicago/*/*.cpp')+glob.glob(P+'chicago/*/*.h')+glob.glob(P+'chicago/*/*.inc') if '_pylib' not in f and 'host_test' not in f and 'mipsrun' not in f and 'c209_textref' not in f]
def strip(s):
    s=re.sub(r'/\*.*?\*/',lambda m:'\n'*m.group(0).count('\n'),s,flags=re.S)
    return re.sub(r'//[^\n]*','',s)
L=collections.defaultdict(set); defs={}
src={}
for f in fs:
    s=strip(open(f,'rb').read().decode('latin1')); src[f]=s
    n=os.path.basename(f)
    for m in re.finditer(r'#define\s+(\w+)\s+\(?(0x[89A][0-9A-Fa-f]{7})u?',s): defs[m.group(1)]=int(m.group(2),16)
    for i,l in enumerate(s.split('\n'),1):
        for m in re.finditer(r'0x((?:80|A0|00|1F)[0-9A-Fa-f]{6})(?![0-9A-Fa-f])',l): 
            v=int(m.group(1),16)
            if v>=0xA0000000: v=v-0x20000000
            if 0x80010000<=v<0x80200000: L[v].add('%s:%d'%(n,i))
R=json.load(open(MG+'refs.json'))
D=collections.defaultdict(list)
for a,pc,k,m in R:
    if m!='p69' and k in 'RWAP': D[a].append((pc,k,m))
if __name__=='__main__':
    json.dump({'%08X'%k:sorted(v) for k,v in L.items()},open(MG+'lits.json','w'))
    ks=sorted(D)
    print(len(fs),'files',len(L),'literals')
    for v in sorted(L):
        if v<0x80084000: continue
        if v in D: continue
        i=bisect.bisect(ks,v); lo=ks[i-1]; hi=ks[i] if i<len(ks) else 0
        print('%08X  D1 prev %08X(+%X) next %08X(+%X) %s'%(v,lo,v-lo,hi,hi-v,' '.join(sorted(L[v])[:3])))
