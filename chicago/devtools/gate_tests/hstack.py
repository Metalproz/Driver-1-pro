"""host stack of a test copy's busiest thread (private): python hstack.py PID EXE [samples]. Function names from llvm-nm (static symbols), frames via dbghelp."""
import ctypes as C, ctypes.wintypes as W, subprocess, sys, bisect, time, struct, os, pickle
k=C.WinDLL("kernel32",use_last_error=True); d=C.WinDLL("dbghelp"); n=C.WinDLL("psapi")
NM=__import__("os").path.expanduser("~/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin/llvm-nm.exe")
def syms(exe):
    c=exe+".syms408"
    c=os.path.join(os.environ.get("GATES_TMP","."),os.path.basename(os.path.dirname(os.path.abspath(exe)))+".syms.pkl")
    if os.path.exists(c): return pickle.load(open(c,"rb"))
    o=subprocess.run([NM,"-C",exe],capture_output=True,text=True,errors="replace",creationflags=0x08000000).stdout; T=[];D={}
    for l in o.splitlines():
        p=l.split(None,2)
        if len(p)==3:
            try:a=int(p[0],16)
            except ValueError: continue
            if p[1] in "tT": T.append((a,p[2]))
            else: D[p[2]]=a
    T.sort(); pickle.dump((T,D),open(c,"wb")); return T,D
k.OpenProcess.restype=W.HANDLE; k.OpenThread.restype=W.HANDLE; k.CreateToolhelp32Snapshot.restype=W.HANDLE
class TE(C.Structure): _fields_=[("s",W.DWORD),("u",W.DWORD),("tid",W.DWORD),("pid",W.DWORD),("b",W.LONG),("p",W.LONG),("f",W.DWORD)]
def threads(pid):
    h=k.CreateToolhelp32Snapshot(4,0); e=TE(); e.s=C.sizeof(e); r=[]; ok=k.Thread32First(W.HANDLE(h),C.byref(e))
    while ok:
        if e.pid==pid: r.append(e.tid)
        ok=k.Thread32Next(W.HANDLE(h),C.byref(e))
    k.CloseHandle(W.HANDLE(h)); return r
def cpu(t):
    h=k.OpenThread(0x40,False,t)
    if not h: return 0
    a=[W.FILETIME() for _ in range(4)]; k.GetThreadTimes(W.HANDLE(h),*[C.byref(x) for x in a]); k.CloseHandle(W.HANDLE(h)); return sum((x.dwHighDateTime<<32)|x.dwLowDateTime for x in a[2:])
class P:
    def __init__(s,pid,exe):
        s.pid=pid; s.h=W.HANDLE(k.OpenProcess(0x1F0FFF&0x0410|0x0010|0x0400,False,pid)); m=(C.c_void_p*4)(); q=W.DWORD(); n.EnumProcessModulesEx(s.h,m,C.sizeof(m),C.byref(q),3); s.base=m[0]; s.T,s.D=syms(exe); s.A=[a for a,_ in s.T]; s.off=s.base-0x140000000
        d.SymInitialize(s.h,None,True)
    def rd(s,a,l):
        b=C.create_string_buffer(l); g=C.c_size_t(); k.ReadProcessMemory(s.h,C.c_void_p(a),b,C.c_size_t(l),C.byref(g)); return b.raw[:g.value]
    def var(s,name,l=4): return s.rd(s.D[name]+s.off,l)
    def name(s,a):
        x=a-s.off; i=bisect.bisect_right(s.A,x)-1
        return "%s+%x"%(s.T[i][1][:60],x-s.T[i][0]) if 0<=i and x-s.T[i][0]<0x400000 and x<0x170000000 else "%x"%a
    def stack(s,t,depth=24):
        h=W.HANDLE(k.OpenThread(0x5A,False,t)); buf=C.create_string_buffer(1232+16); al=(C.addressof(buf)+15)&~15
        k.SuspendThread(h); C.memmove(al+0x30,struct.pack("<I",0x10000B),4)   # full context
        out=[]
        try:
            k.GetThreadContext(h,C.c_void_p(al)); ctx=C.string_at(al,1232); rip=struct.unpack_from("<Q",ctx,0xF8)[0]; rsp=struct.unpack_from("<Q",ctx,0x98)[0]; rbp=struct.unpack_from("<Q",ctx,0xA0)[0]; regs=struct.unpack_from("<16Q",ctx,0x78)
            f=C.create_string_buffer(400)                              # STACKFRAME64: AddrPC 0, AddrReturn 16, AddrFrame 32, AddrStack 48 (offset,seg,mode)
            for o,v in ((0,rip),(32,rbp),(48,rsp)): struct.pack_into("<QHxxI",f,o,v,0,3)
            for _ in range(depth):
                if not d.StackWalk64(0x8664,s.h,h,f,C.c_void_p(al),None,C.cast(d.SymFunctionTableAccess64,C.c_void_p),C.cast(d.SymGetModuleBase64,C.c_void_p),None): break
                pc=struct.unpack_from("<Q",f,0)[0]
                if not pc: break
                out.append(s.name(pc))
        finally: k.ResumeThread(h); k.CloseHandle(h)
        return out,regs
def busiest(pid,sec=0.5):
    a={t:cpu(t) for t in threads(pid)}; time.sleep(sec); r=sorted(((cpu(t)-v,t) for t,v in a.items()),reverse=True); return r
if __name__=="__main__":
    p=P(int(sys.argv[1]),sys.argv[2]); b=busiest(p.pid); print("cpu ms/0.5 s",[(x//10000,t) for x,t in b[:4]])
    for _ in range(int(sys.argv[3]) if len(sys.argv)>3 else 3):
        o,_r=p.stack(b[0][1]); print(" <- ".join(o)); time.sleep(0.2)
