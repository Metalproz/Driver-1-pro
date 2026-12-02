"""#286 guard summary: sumguard.py FILE.. [--exe EXE]; merges tables, names writers, prints the violation classes."""
import sys,os,json,collections,re,subprocess,bisect,csv
from scan import A,MG
O={int(k):v for k,v in json.load(open(MG+'guard/objects.json')).items()}
import os
exe=os.environ.get('MGEXE',MG+'gen/bguard/Driver_Recompiled.exe')
SYM='C:/Users/USER/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin/llvm-symbolizer.exe'
fn=sorted({int(x,16)|0x80000000 for x in re.findall(r'func_([0-9A-Fa-f]{8})',open(os.environ.get('MG_GEN',A+'devtest/infra285/gen/generated')+'/SLUS_008.42_decls.h').read())})
nm={}
for f in('labels_d1.csv','labels_d2names.csv'):
    for r in csv.reader(open('D:/recomps/tools/'+f,encoding='utf-8',errors='replace')):
        try: nm[int(r[0],16)|0x80000000]=r[1]
        except Exception: pass
def func(pc):
    p=pc|0x80000000
    if pc>=0xBFC00000: return 'BIOS'
    if (pc&0x1FFFFFFF)>=0x200000: return '?%08X'%pc
    if 0x80097000<=p: return 'ovl'
    i=bisect.bisect(fn,p)-1
    return '%s'%(nm.get(fn[i]) or 'f_%08X'%fn[i]) if i>=0 else '?'
_c={}
def syms(rvas):
    need=[r for r in rvas if r not in _c]
    if need:
        t=subprocess.run([SYM,'--obj='+exe,'--inlining=true','--output-style=GNU','-f','-s']+['0x%X'%(0x140000000+r-1) for r in need],capture_output=True,text=True).stdout
        # GNU style without -p prints 2 lines per frame; run individually batched via JSON instead
        t=subprocess.run([SYM,'--obj='+exe,'--output-style=JSON']+['0x%X'%(0x140000000+r-1) for r in need],capture_output=True,text=True).stdout
        for r,j in zip(need,json.loads(t)):
            fr=[(x.get('FunctionName',''),x.get('FileName','').replace(chr(92),'/').split('/')[-1],x.get('Line',0)) for x in j.get('Symbol',[])]
            _c[r]=fr
    return _c
_obs=sorted((v[0],v[1],v[2],v[3]) for k,v in O.items() if v[0]>=0x80000000 and not v[3].startswith('CAVE'))
_cav=sorted((v[0],v[1],v[2],v[3]) for k,v in O.items() if v[3].startswith('CAVE'))
_st=[o[0] for o in _obs]
PW=set()
for l in open(MG+'guard/objects.txt'):
    if l.startswith('code'):
        _,a,b=l.split()
        PW.update(range(int(a,16),int(b,16),4))
def obj(a):
    a|=0x80000000
    best=None
    for o in _cav:
        if o[0]<=a<o[1]: best=o
    if best: return best
    return _obs[bisect.bisect_right(_st,a)-1]
def wclass(k,pc):
    if k==1: return 8
    if k==2: return 16
    if k==3: return 32
    p=pc&0x1FFFFFFF
    return 4 if p>=0x200000 or p<0x10000 else 2 if (0x80000000|p) in PW else 1
def judge(E):
    """(key, entry, object) not allowed by the current map"""
    out=[]
    for (k,pc,ob),e in E.items():
        if ob>=59990 or e['lo']>=0x200000: continue
        c=wclass(k,pc)
        for a in {e['lo'],e['hi']}:
            o=obj(a)
            if not o[2]&c: out.append(((k,pc,ob),e,o)); break
    return out
def load(files):
    global exe,_c
    E={}; heaps=[]
    for f in files:
        x=f.replace('.txt','.exe')
        m=open(x).read().strip() if os.path.exists(x) else ''
        ex=MG+'guard/exe_%s.exe'%m
        if os.path.exists(ex) and ex!=exe: exe=ex; _c={}
        rows=[]
        for l in open(f):
            if l[0]=='#':
                if 'heap city' in l: heaps.append((f,l.strip()))
                continue
            rows.append(l.split())
        syms(sorted({int(r,16) for t in rows if t[0] in '12' for r in t[12:]}))
        for t in rows:
            k,pc,ob=int(t[0]),int(t[1],16),int(t[2]); lo,hi=int(t[3],16),int(t[4],16)
            d=dict(lo=lo,hi=hi,n=int(t[5]),first=int(t[6]),last=int(t[7]),val=t[8],ra=int(t[9],16),viol=int(t[10]),sp=t[11],st=[int(v,16) for v in t[12:]],files={os.path.basename(f).replace('.txt','')})
            if k in(1,2): d['site']=site(d); pc=d['site']
            e=E.setdefault((k,pc,ob),d)
            if e is not d:
                e['lo']=min(e['lo'],lo); e['hi']=max(e['hi'],hi); e['n']+=d['n']; e['files']|=d['files']; e['last']=d['last']
    return E,heaps
def site(e):
    if 'site' in e: return e['site']
    """first plugin frame not a trivial wrapper"""
    syms(e['st'])
    fr=[f for r in e['st'] for f in _c[r]]
    skip={'c634_write','mg_write','mg_note','mg_write_mod','psx_write_word','psx_write_half','psx_write_byte','psx_write_word_raw','psx_write_half_raw','psx_write_byte_raw','psx_mod_write_word','psx_mod_write_half','psx_mod_write_byte','psx_mod_write_code_word','wr','wrh','wrb','w32','w16','w8','??'}
    g=[f for f in fr if f[0] not in skip and f[1] not in('memory.c','memguard.c')]
    return ' < '.join('%s:%s:%d'%f for f in g[:2]) if g else '?'
if __name__=='__main__':
    fs=[a for a in sys.argv[1:]]
    E,H=load(fs)
    print(len(E),'entries')
    for f,h in H: print(f.split('/')[-1],h)
    V=judge(E)
    print('VIOLATIONS (map v3) by (writer, object)'); agg=collections.OrderedDict()
    for (k,pc,ob),e,o in sorted(V,key=lambda x:(x[0][0],x[1]['lo'])):
        w=('G '+func(pc)) if k==0 else ('D %08X'%pc) if k==3 else 'H%d '%k+site(e)
        a=agg.setdefault((w,o[3]),[0,0xFFFFFFFF,0,pc,set()]); a[0]+=e['n']; a[1]=min(a[1],e['lo']); a[2]=max(a[2],e['hi']); a[4]|=e['files']
    for (w,o),a in agg.items(): print('%-60s -> %-26s %08X..%08X n %d pc %s [%s]'%(w[:100],o,a[1]|0x80000000,a[2]|0x80000000,a[0],a[3] if isinstance(a[3],str) else '%08X'%a[3],','.join(sorted(a[4]))[:40]))
