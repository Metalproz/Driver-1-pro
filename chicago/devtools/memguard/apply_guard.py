"""#286: patch a PRIVATE runtime copy (argv[1] = .../devtest/.../psxrecomp/runtime) with the memguard hooks (-DPSX_MEMGUARD)."""
import sys, shutil, os
R = sys.argv[1]
H = os.path.dirname(os.path.abspath(__file__))
assert 'devtest' in os.path.abspath(R).replace('\\', '/')
shutil.copy(H + '/memguard.c', R + '/src/memguard.c')


def load(p):
    s = open(p, encoding='utf-8', newline='').read()
    return s.replace('\r\n', '\n'), ('\r\n' if '\r\n' in s else '\n')


def save(p, s, nl):
    open(p, 'w', encoding='utf-8', newline='').write(s.replace('\n', nl))


p = R + '/src/memory.c'
s, nl = load(p)
if 'PSX_MEMGUARD' not in s:
    def rep(o, n):
        global s
        assert s.count(o) == 1, (o, s.count(o))
        s = s.replace(o, n)
    rep('#define RAM_SIZE        (2',
        '#ifdef PSX_MEMGUARD\nextern void mg_write(uint32_t,uint32_t,int); extern void mg_write_mod(uint32_t,uint32_t,int,int);\n'
        'extern void mg_write_spad(uint32_t,uint32_t,int);\n#define MG(p,v,w) mg_write(p,(uint32_t)(v),w)\n'
        '#define MGM(a,v,w,k) mg_write_mod(a,(uint32_t)(v),w,k)\n#define MGS(o,v,w) mg_write_spad(o,(uint32_t)(v),w)\n#else\n'
        '#define MG(p,v,w) ((void)0)\n#define MGM(a,v,w,k) ((void)0)\n#define MGS(o,v,w) ((void)0)\n#endif\n#define RAM_SIZE        (2')
    b2 = '        ram[phys]     = (uint8_t)(val);\n        ram[phys + 1] = (uint8_t)(val >> 8);\n'
    rep(b2 + '        ram[phys + 2]', '        MG(phys, val, 4);\n' + b2 + '        ram[phys + 2]')
    rep(b2 + '        return;', '        MG(phys, val, 2);\n' + b2 + '        return;')
    rep('        ram[phys] = val;\n        return;', '        MG(phys, val, 1);\n        ram[phys] = val;\n        return;')
    G = 'PSX_MOD_GPU_DMA_GUEST_BASE + off'
    rep('            memcpy(mod_gpu_dma_memory + off, &val', '            MGM(%s, val, 4, 1);\n            memcpy(mod_gpu_dma_memory + off, &val' % G)
    rep('            memcpy(mod_memory + off, &val', '            MGM(0x9F000000u + off, val, 4, 0);\n            memcpy(mod_memory + off, &val')
    rep('            mod_gpu_dma_memory[off] = (uint8_t)val;', '            MGM(%s, val, 2, 1);\n            mod_gpu_dma_memory[off] = (uint8_t)val;' % G)
    rep('            mod_memory[off] = (uint8_t)val;', '            MGM(0x9F000000u + off, val, 2, 0);\n            mod_memory[off] = (uint8_t)val;')
    rep('            mod_gpu_dma_memory[off] = val;', '            MGM(%s, val, 1, 1);\n            mod_gpu_dma_memory[off] = val;' % G)
    rep('            mod_memory[off] = val;', '            MGM(0x9F000000u + off, val, 1, 0);\n            mod_memory[off] = val;')
    sp = '        scratchpad[off]     = (uint8_t)(val);\n        scratchpad[off + 1] = (uint8_t)(val >> 8);\n'
    rep(sp + '        scratchpad[off + 2]', '        MGS(off, val, 4);\n' + sp + '        scratchpad[off + 2]')
    rep('uint32_t psx_mod_memory_used_bytes(void)',
        '#ifdef PSX_MEMGUARD\nuint32_t psx_mg_block(uint32_t kind, uint32_t a, uint32_t* st, uint32_t* sz) {\n'
        '    for (uint32_t i = 0; i < s_c466_n; i++)\n'
        '        if (s_c466_dir[i].kind == kind && a >= s_c466_dir[i].start && a < s_c466_dir[i].start + s_c466_dir[i].size) {\n'
        '            *st = s_c466_dir[i].start; *sz = s_c466_dir[i].size; return i; }\n'
        '    return 0xFFFFFFFFu;\n}\n#endif\nuint32_t psx_mod_memory_used_bytes(void)')
    save(p, s, nl)
p = R + '/src/mod_runtime.cpp'
s, nl = load(p)
if 'PSX_MEMGUARD' not in s:
    for w, c in (('byte', 'uint8_t'), ('half', 'uint16_t'), ('word', 'uint32_t')):
        o = 'extern "C" void psx_mod_write_%s(uint32_t address, %s value) {\n' % (w, c)
        assert s.count(o) == 1
        s = s.replace(o, o + '    MGH(1);\n')
    o = 'extern "C" void psx_mod_write_code_word(uint32_t address, uint32_t value) {\n'
    assert s.count(o) == 1
    s = s.replace(o, o + '    MGH(2);\n')
    o = 'extern "C" void psx_mod_write_byte(uint32_t address'
    s = s.replace(o, '#ifdef PSX_MEMGUARD\nextern "C" int g_mg_host;\nextern "C" void* g_mg_ret;\n'
                  'struct MgScope { int o; void* r; MgScope(int k, void* ret) : o(g_mg_host), r(g_mg_ret) { g_mg_host = k; g_mg_ret = ret; }\n'
                  '    ~MgScope() { g_mg_host = o; g_mg_ret = r; } };\n'
                  '#define MGH(k) MgScope mg_scope_((k), __builtin_return_address(0))\n#else\n#define MGH(k) ((void)0)\n#endif\n' + o, 1)
    save(p, s, nl)
p = R + '/runtime.cmake'
s, nl = load(p)
if 'memguard.c' not in s:
    i = s.index('src/memory.c')
    j = s.rfind('\n', 0, i) + 1
    line = s[j:s.index('\n', i) + 1]
    print(repr(line))
    s = s.replace(line, line + line.replace('src/memory.c', 'src/memguard.c'), 1)
    save(p, s, nl)
print('applied')
