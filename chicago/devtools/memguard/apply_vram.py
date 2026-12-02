"""#286: VRAM rect log hooks (PSX_MEMGUARD) into the PRIVATE runtime copy argv[1]."""
import sys,os
R=sys.argv[1]; assert 'devtest' in os.path.abspath(R).replace(chr(92),'/')
def ed(f,pairs):
    p=R+'/src/'+f; s=open(p,encoding='utf-8',newline='').read(); nl=chr(13)+chr(10) if chr(13) in s else chr(10); s=s.replace(chr(13)+chr(10),chr(10))
    if 'mg_vram' in s: return
    for o,n in pairs:
        assert s.count(o)==1,(f,o,s.count(o)); s=s.replace(o,n)
    open(p,'w',encoding='utf-8',newline='').write(s.replace(chr(10),nl))
L=chr(10)
D='#ifdef PSX_MEMGUARD'+L+'extern void mg_vram(int, int, int, int, int, void*);'+L+'extern int g_mg_gp0;'+L+'#endif'+L
ed('gpu_render.c',[('void gr_vram_transfer_in(int x, int y, int w, int h, const uint16_t *d)  {'+L, D+'void gr_vram_transfer_in(int x, int y, int w, int h, const uint16_t *d)  {'+L+'#ifdef PSX_MEMGUARD'+L+'    mg_vram(g_mg_gp0 ? 0 : 1, x, y, w, h, __builtin_return_address(0));'+L+'#endif'+L)])
ed('gpu.c',[('static void gp0_commit_cpu_to_vram(void) {'+L, D+'static void gp0_commit_cpu_to_vram(void) {'+L+'#ifdef PSX_MEMGUARD'+L+'    g_mg_gp0 = 1;'+L+'#endif'+L),
 ('    depth24_note_upload(vram_write_x, vram_write_w);'+L+'    gp0_state = GP0_IDLE;','#ifdef PSX_MEMGUARD'+L+'    g_mg_gp0 = 0;'+L+'#endif'+L+'    depth24_note_upload(vram_write_x, vram_write_w);'+L+'    gp0_state = GP0_IDLE;'),
 ('    gr_fill_rect((int)dst_x, (int)dst_y, (int)width, (int)height, color16);'+L+L+'    /* Native-wide: when','#ifdef PSX_MEMGUARD'+L+'    mg_vram(2, (int)dst_x, (int)dst_y, (int)width, (int)height, 0);'+L+'#endif'+L+'    gr_fill_rect((int)dst_x, (int)dst_y, (int)width, (int)height, color16);'+L+L+'    /* Native-wide: when')])
print('ok')
