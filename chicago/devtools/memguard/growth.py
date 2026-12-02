"""D1 vs D2 tours: a guest store pc (D1 code) whose static-data address span ends higher in D2 and crosses a Driver 1 object boundary that it does not cross in D1."""
import sumguard as S,sys,bisect
d1=sys.argv[1].split(','); d2=sys.argv[2].split(',')
def span(fs):
    E,_=S.load(fs); P={}
    for (k,pc,ob),e in E.items():
        if k or ob>=59990 or e['first']<200 or not(0x84000<=e['lo']<0x115600): continue
        a=P.setdefault(pc,[1<<40,0]); a[0]=min(a[0],e['lo']); a[1]=max(a[1],e['hi'])
    return P
A,B=span(d1),span(d2); n=0
import collections
G=collections.OrderedDict()
for pc,(lo,hi) in sorted(B.items(),key=lambda x:x[1][1]):
    if pc not in A or S.wclass(0,pc)!=1: continue
    if hi>A[pc][1]+4: G.setdefault((S.func(pc),A[pc][1]&~0x3F,hi&~0x3F),[]).append((pc,lo,A[pc][1],hi))
for (f,a,b),v in G.items(): print('%-28s pc %08X.. x%d  span lo %06X  D1 max %06X  D2 max %06X (+%X)  obj at D2 max %s'%(f,v[0][0],len(v),v[0][1],v[0][2],v[0][3],v[0][3]-v[0][2],S.obj(v[0][3])[3]))
