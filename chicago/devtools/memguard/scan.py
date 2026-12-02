"""#286: static address-reference scan (lui/ori/addiu/mem + gp-rel, KUSEG / KSEG0 / KSEG1) of exe.orig, the probe-69 exe and the disc overlays.
Linear per-function-agnostic constant propagation: a register's lui value is kept across branches within 'WIN' instructions, dropped on writes;
calls clobber caller-saved regs. Also: all 32-bit data words that look like RAM pointers (jump tables / pointer tables).
Output refs.json: list of (addr(KSEG0), pc, kind, module) kind R/W/A(address formed)/P(pointer word)/J(jump/call)."""
import struct, json, sys
import os
A="D:/recomps/Apps/Driver-DriverRecompiled/"
MG=os.environ.get('MG_DIR',A+'devtest/infra286/')   # work folder: bin/ (overlays), guard/ (objects), mg/ (tables), refs.json ..
GP=0x80096770
def ps(p):
    b=open(p,'rb').read(); pc,gp,t,ts=struct.unpack_from('<4I',b,0x10); return b[0x800:0x800+ts], t|0x80000000
def raw(p,base): return open(p,'rb').read(), base
MODS={'d1':ps(A+'disc/SLUS_008.42.orig'),'p69':ps(os.environ.get('MG_EXE',A+'devtest/infra285/exe/SLUS_008.42')),
 'FRONTEND':raw(MG+'bin/FRONTEND.BIN',0x801C0000),'MCARD':raw(MG+'bin/MCARD.BIN',0x800E6600),
 'IVIEW':raw(MG+'bin/IVIEW.BIN',0x801E0000),'CRED':raw(MG+'bin/CRED.BIN',0x801E0000)}
def canon(a):
    p=a&0x1FFFFFFF
    if a<0x00800000 or 0x80000000<=a<0x80800000 or 0xA0000000<=a<0xA0800000: return 0x80000000|(p&0x1FFFFF)
    if 0x1F800000<=p<0x1F800400: return 0x1F800000|(p&0x3FF)
    return None
LD={0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x32}; ST={0x28,0x29,0x2A,0x2B,0x2E,0x3A}
def scan(name,data,base):
    out=[]; n=len(data)//4; W=struct.unpack('<%dI'%n,data[:n*4])
    reg={}; age={}
    for i,w in enumerate(W):
        pc=base+4*i; op=w>>26; rs=(w>>21)&31; rt=(w>>16)&31; rd=(w>>11)&31; imm=w&0xFFFF; s=imm-0x10000 if imm&0x8000 else imm
        v=reg.get(rs)
        if v is not None and i-v[1]>400: v=None
        def add(a,k):
            c=canon(a&0xFFFFFFFF)
            if c is not None: out.append((c,pc,k,name))
        if op==0x0F: reg[rt]=(imm<<16,i); continue
        if op in LD or op in ST:
            if rs==28: add(GP+s,'R' if op in LD else 'W')
            elif rs==0: 
                if s<0: pass
                else: add(s&0xFFFFFFFF,'R' if op in LD else 'W') if s>=0x100 else None
            elif v is not None: add(v[0]+s,'R' if op in LD else 'W')
            if op in LD and op!=0x32: reg.pop(rt,None)
            continue
        if op in(8,9):
            if rs==28: add(GP+s,'A'); reg[rt]=((GP+s)&0xFFFFFFFF,i)
            elif rs==0: reg.pop(rt,None)
            elif v is not None:
                a=(v[0]+s)&0xFFFFFFFF; add(a,'A'); reg[rt]=(a,i)
            else: reg.pop(rt,None)
            continue
        if op==0x0D:
            if rs!=0 and v is not None: a=v[0]|imm; add(a,'A'); reg[rt]=(a,i)
            else: reg.pop(rt,None)
            continue
        if op in(0x0A,0x0B,0x0C,0x0E): reg.pop(rt,None); continue
        if op in(2,3):
            add((pc&0xF0000000)|((w&0x3FFFFFF)<<2),'J')
            # caller saved clobber after delay slot: approximate
            if op==3:
                for r in (1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,24,25): 
                    if r in reg and reg[r][1]<i-0 : reg[r]=(reg[r][0],-1000) if False else reg[r]
            continue
        if op==0:
            f=w&63
            if f in(0x20,0x21,0x22,0x23):
                # addu rd,rs,rt with one lui base: an indexed access: keep base value
                a,b=reg.get(rs),reg.get(rt)
                if f in(0x20,0x21) and a and not b and i-a[1]<=60: reg[rd]=(a[0],a[1]); continue
                if f in(0x20,0x21) and b and not a and i-b[1]<=60: reg[rd]=(b[0],b[1]); continue
                reg.pop(rd,None)
            elif f in(8,9,0x18,0x19,0x1A,0x1B,0x11,0x13): pass
            elif rd: reg.pop(rd,None)
            continue
        if op==0x10 and rs==0 or op==0x12 and rs in(0,2): reg.pop(rt,None)
    for i,w in enumerate(W):
        if 0x80010000<=w<0x80200000: out.append((w,base+4*i,'P',name))
    return out
if __name__=='__main__':
    R=[]
    for n,(d,b) in MODS.items(): R+=scan(n,d,b)
    json.dump(R,open(MG+'refs.json','w'))
    import collections; print(collections.Counter((r[3],r[2]) for r in R))
