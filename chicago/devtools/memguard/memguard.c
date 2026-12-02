/* memguard.c (#286): TEST-ONLY shadow ownership guard. Compiled in only with -DPSX_MEMGUARD (private builds; never a probe).
 * Every main-RAM / scratchpad / mod-memory write is attributed to a writer: guest store pc (kind 0), host plugin data write (kind 1),
 * host plugin code write (kind 2), DMA (kind 3). The object map (PSX_MEMGUARD=file, written by tools/mkmap.py) gives every RAM word an
 * object id. Map lines:
 *   start end allow id name    allow = bit mask of allowed writer classes: 1 D1 guest code, 2 our guest code, 4 BIOS / kernel guest
 *                              code, 8 host data, 16 host code word, 32 DMA (hex addresses, decimal allow / id)
 *   code start end             our guest code (patched exe words) = class 2
 * Per (kind, writer, object): count, min / max address, first / last frame, last value, ra / sp (guest) or stack (host). Writes not
 * allowed by the mask are logged at once to <out>.viol (first 3 per key). PSX_MEMGUARD_OUT = the table (rewritten every 300 frames
 * and at exit). The plants (proof) are PSX_MEMGUARD_PLANT=host / guest, see mg_plant. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu_state.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
extern uint32_t g_debug_last_store_pc, g_dma_initiator_pc;
extern int g_dma_exec_depth, g_dma_cur_ch;
extern uint64_t s_frame_count;
extern CPUState* debug_cpu_ptr;
extern uint8_t* g_psx_ram;
typedef struct {
    uint64_t key, n;
    uint32_t pc, lo, hi, first, last, val, ra, sp;
    uint16_t obj;
    uint8_t kind, viol, nst;
    void* st[8];
} Ent;
#define CAP (1u << 18)
static Ent* s_tab;
static uint32_t s_ents, s_drop, s_viol, s_lastdump;
static uint16_t s_sh[524288];
static uint8_t s_code[524288 / 8];
static uint8_t s_allow[65536];
static char (*s_name)[40];
static int s_on = -1;
static FILE* s_log;
static char s_out[512];
static uint8_t* s_base;
int g_mg_host;      /* 0 none, 1 data, 2 code */
void* g_mg_ret;
typedef struct { uint32_t key, mp, frames; } Heap;                 /* (CITY, night, D2 variant, XD word) -> highest mallocptr seen at a dump */
static Heap s_heap[64];
static uint32_t rw(uint32_t p) { uint32_t v; memcpy(&v, g_psx_ram + p, 4); return v; }
static void mg_heap(void) {
    uint32_t key = (rw(0x96834) & 15u) | ((rw(0x96850) & 1u) << 4) | ((rw(0x93620) & 15u) << 8) | ((rw(0x93408) != 0x9c40 ? 1u : 0u) << 12), mp = rw(0x97098);
    for (int i = 0; i < 64; i++) {
        if (s_heap[i].frames && s_heap[i].key != key) continue;
        s_heap[i].key = key; s_heap[i].frames++;
        if (mp > s_heap[i].mp) s_heap[i].mp = mp;
        break;
    }
}
typedef struct { uint64_t key; uint32_t n, first, last, lvl; uint16_t r[4]; uint8_t kind, nst; void* st[6]; } VEnt;
static VEnt* s_vt;
int g_mg_gp0;
void mg_vram(int kind, int x, int y, int w, int h, void* ret) {      /* kind 0 guest CPU->VRAM, 1 host, 2 guest fill */
    if (s_on < 1 || w <= 0 || h <= 0 || (w >= 1024 && h >= 512) || (uint32_t)s_frame_count < 200u) return;
    if (!s_vt) s_vt = calloc(1u << 16, sizeof(VEnt));
    uint32_t lvl = (rw(0x96834) & 15u) | (rw(0x96850) & 1u) << 4 | (rw(0x93620) & 15u) << 8, site = kind == 1 ? (uint32_t)((uint8_t*)ret - s_base) : 0;
    uint64_t key = 1ull | (uint64_t)(x & 1023) << 1 | (uint64_t)(y & 511) << 11 | (uint64_t)(w & 1023) << 20 | (uint64_t)(h & 511) << 30 | (uint64_t)kind << 39 | (uint64_t)lvl << 41;
    key ^= (uint64_t)site << 54;
    uint32_t i = (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 48), t = 0;
    for (;; i = (i + 1) & 65535u) {
        VEnt* e = &s_vt[i];
        if (!e->key) {
            e->key = key; e->kind = (uint8_t)kind; e->first = (uint32_t)s_frame_count; e->lvl = lvl;
            e->r[0] = (uint16_t)x; e->r[1] = (uint16_t)y; e->r[2] = (uint16_t)w; e->r[3] = (uint16_t)h;
            if (kind == 1) e->nst = (uint8_t)CaptureStackBackTrace(1, 6, e->st, NULL);
        }
        if (e->key == key) { e->n++; e->last = (uint32_t)s_frame_count; return; }
        if (++t > 2048u) return;
    }
}
static void mg_dump(void) {
    if (!s_out[0]) return;
    mg_heap();
    char t[600];
    snprintf(t, sizeof t, "%s.tmp", s_out);
    FILE* f = fopen(t, "w");
    if (!f) return;
    for (int i = 0; i < 64 && s_heap[i].frames; i++)
        fprintf(f, "# heap city %u night %u variant %u xdd_changed %u max_malloc %08X dumps %u\n", s_heap[i].key & 15u, (s_heap[i].key >> 4) & 1u,
                (s_heap[i].key >> 8) & 15u, (s_heap[i].key >> 12) & 1u, s_heap[i].mp, s_heap[i].frames);
    fprintf(f, "# frame %u entries %u dropped %u violations %u base %p\n", (unsigned)s_frame_count, s_ents, s_drop, s_viol, (void*)s_base);
    for (uint32_t i = 0; i < CAP; i++) {
        Ent* e = &s_tab[i];
        if (!e->key) continue;
        fprintf(f, "%u %08X %u %08X %08X %llu %u %u %08X %08X %u %08X", e->kind, e->pc, e->obj, e->lo, e->hi, (unsigned long long)e->n,
                e->first, e->last, e->val, e->ra, e->viol, e->sp);
        for (int k = 0; k < e->nst; k++) fprintf(f, " %llX", (unsigned long long)((uint8_t*)e->st[k] - s_base));
        fputc(10, f);
    }
    for (uint32_t i = 0; s_vt && i < 65536u; i++) {
        VEnt* e = &s_vt[i];
        if (!e->key) continue;
        fprintf(f, "#V %u %u %u %u %u %03X %u %u %u", e->kind, e->r[0], e->r[1], e->r[2], e->r[3], e->lvl, e->n, e->first, e->last);
        for (int k = 0; k < e->nst; k++) fprintf(f, " %llX", (unsigned long long)((uint8_t*)e->st[k] - s_base));
        fputc(10, f);
    }
    fclose(f);
    MoveFileExA(t, s_out, MOVEFILE_REPLACE_EXISTING);
}
static void mg_init(void) {
    const char* p = getenv("PSX_MEMGUARD");
    s_on = 0;
    if (getenv("PSX_ASAN_PLANT")) {                            /* proof for the ASan / UBSan build: one global overflow */
        static int plant[4];
        volatile int ix = 5;
        plant[ix] = 1;
        fprintf(stdout, "memguard: ASAN PLANT done %d\n", plant[0]);
    }
    if (!p || !*p) return;
    FILE* f = fopen(p, "r");
    if (!f) { fprintf(stdout, "memguard: cannot open %s\n", p); return; }
    s_base = (uint8_t*)GetModuleHandleA(NULL);
    s_tab = calloc(CAP, sizeof(Ent));
    s_name = calloc(65536, 40);
    char ln[256];
    while (fgets(ln, sizeof ln, f)) {
        unsigned a, b, al, id;
        char nm[64] = "";
        if (sscanf(ln, "code %x %x", &a, &b) == 2) {
            for (a &= 0x1FFFFC, b &= 0x1FFFFF; a < b; a += 4) s_code[a >> 5] |= (uint8_t)(1u << ((a >> 2) & 7));
            continue;
        }
        if (sscanf(ln, "%x %x %u %u %39s", &a, &b, &al, &id, nm) == 5 && id < 65536) {
            a &= 0x1FFFFF; b = (b - 1) & 0x1FFFFF;
            for (a &= ~3u; a <= b; a += 4) s_sh[a >> 2] = (uint16_t)id;
            s_allow[id] = (uint8_t)al;
            memcpy(s_name[id], nm, 39);
        }
    }
    fclose(f);
    const char* o = getenv("PSX_MEMGUARD_OUT");
    snprintf(s_out, sizeof s_out, "%s", o && *o ? o : "memguard_out.txt");
    char lg[600];
    snprintf(lg, sizeof lg, "%s.viol", s_out);
    s_log = fopen(lg, "w");
    s_on = 1;
    atexit(mg_dump);
    fprintf(stdout, "memguard: ON map %s out %s\n", p, s_out);
    fflush(stdout);
}
static void mg_note(uint32_t full, uint32_t val, int width, uint16_t obj) {
    uint32_t kind, pc, ra = 0, sp = 0;
    uint8_t cls;
    static int armed;
    if (!armed) {                                             /* boot (BIOS exe load, crt0, intr clear) is not judged: start clean at frame 200 */
        if ((uint32_t)s_frame_count < 200u) return;
        armed = 1;
    }
    if (g_mg_host) { kind = (uint32_t)g_mg_host; pc = (uint32_t)((uint8_t*)g_mg_ret - s_base); cls = kind == 1 ? 8 : 16; }
    else if (g_dma_exec_depth > 0) { kind = 3; pc = g_dma_initiator_pc ? g_dma_initiator_pc : (uint32_t)g_dma_cur_ch; cls = 32; }
    else {
        kind = 0; pc = g_debug_last_store_pc;
        uint32_t pp = pc & 0x1FFFFFFFu;
        cls = pp >= 0x200000u || pp < 0x10000u ? 4 : (s_code[pp >> 5] >> ((pp >> 2) & 7)) & 1 ? 2 : 1;
        if (debug_cpu_ptr) { ra = debug_cpu_ptr->gpr[31]; sp = debug_cpu_ptr->gpr[29]; }
    }
    int viol = full < 0x200000u && obj && !(s_allow[obj] & cls);
    uint64_t key = ((uint64_t)(kind + 1) << 56) | ((uint64_t)obj << 32) | pc;
    uint32_t i = (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 46) & (CAP - 1), tries = 0;
    Ent* e;
    for (;; i = (i + 1) & (CAP - 1)) {
        e = &s_tab[i];
        if (e->key == key) break;
        if (!e->key) {
            if (s_ents > CAP * 3 / 4) { s_drop++; return; }
            s_ents++;
            e->key = key; e->kind = (uint8_t)kind; e->pc = pc; e->obj = obj; e->lo = e->hi = full;
            e->first = (uint32_t)s_frame_count; e->ra = ra; e->sp = sp; e->viol = (uint8_t)viol;
            if (kind == 1 || kind == 2 || viol) e->nst = (uint8_t)CaptureStackBackTrace(1, 8, e->st, NULL);
            break;
        }
        if (++tries > 4096) { s_drop++; return; }
    }
    e->n++;
    if (full < e->lo) e->lo = full;
    if (full + (uint32_t)width - 1 > e->hi) e->hi = full + (uint32_t)width - 1;
    e->last = (uint32_t)s_frame_count;
    e->val = val;
    if (viol && e->n <= 3 && s_log) {
        s_viol++;
        fprintf(s_log, "VIOL f%u kind %u pc %08X ra %08X -> %08X w%d val %08X obj %u %s\n", (unsigned)s_frame_count, kind, pc, ra,
                0x80000000u | full, width, val, obj, s_name[obj]);
        fflush(s_log);
    }
}
/* proof: PSX_MEMGUARD_PLANT=<frame>: at that frame one host-style write (class 8) into 0x80011930 (C67 cave word, same value) and a fake
 * guest store from pc 0x80058900 into 0x80093614 (one of our zero-block words, same value). Values unchanged = no game effect. */
static void mg_plant(void) {
    static int done = -1;
    static uint32_t fr;
    if (done < 0) { const char* e = getenv("PSX_MEMGUARD_PLANT"); done = !(e && *e); fr = e ? (uint32_t)strtoul(e, NULL, 0) : 0; }
    if (done || (uint32_t)s_frame_count < fr) return;
    done = 1;
    uint32_t v, opc = g_debug_last_store_pc;
    int oh = g_mg_host;
    void* orr = g_mg_ret;
    g_mg_host = 1; g_mg_ret = __builtin_return_address(0);
    memcpy(&v, g_psx_ram + 0x11930, 4);
    mg_note(0x11930, v, 4, s_sh[0x11930 >> 2]);
    g_mg_host = 0;
    memcpy(&v, g_psx_ram + 0x93614, 4);
    g_debug_last_store_pc = 0x80058900u;
    mg_note(0x93614, v, 4, s_sh[0x93614 >> 2]);
    g_debug_last_store_pc = opc; g_mg_host = oh; g_mg_ret = orr;
    fprintf(stdout, "memguard: PLANT done at frame %u\n", (unsigned)s_frame_count);
    fflush(stdout);
}
void mg_write(uint32_t phys, uint32_t val, int width) {          /* main RAM */
    if (s_on < 0) mg_init();
    if (!s_on) return;
    uint16_t obj = s_sh[phys >> 2];
    if (phys >= 0x117600u && phys < 0x1F8BBCu) {                /* level heap: at / above mallocptr (0x80097098) = object 59998 */
        uint32_t mp; memcpy(&mp, g_psx_ram + 0x97098, 4); mp &= 0x1FFFFFu;
        if (mp >= 0x117600u && phys >= mp) obj = 59998;
    }
    if (g_mg_host) {                                           /* host writes to an overlay's range while that overlay is not resident */
        if (phys >= 0x1C0000u && phys < 0x1D7000u && rw(0x1C0000) != 0x65646E55u) obj = 59997;      /* FRONTEND.BIN */
        else if (phys >= 0xE6600u && phys < 0xF2A88u && rw(0xE6600) != 0x00642546u) obj = 59996;     /* MCARD.BIN */
        else if (phys >= 0x1E0000u && phys < 0x1F3888u && rw(0x1E0000) != 0x6F6D6544u && rw(0x1E0000) != 0x6372614Du) obj = 59995;  /* IVIEW / CRED */
    }
    mg_note(phys, val, width, obj);
    if ((uint32_t)s_frame_count - s_lastdump >= 300u) { s_lastdump = (uint32_t)s_frame_count; mg_plant(); mg_dump(); }
}
extern uint32_t psx_mg_block(uint32_t kind, uint32_t addr, uint32_t* start, uint32_t* size);
void mg_write_mod(uint32_t gaddr, uint32_t val, int width, int aper) {   /* mod memory / aperture: object = 60000 + block index */
    if (s_on < 0) mg_init();
    if (!s_on) return;
    uint32_t st = 0, sz = 0, b = psx_mg_block((uint32_t)aper, gaddr, &st, &sz);
    if (b != 0xFFFFFFFFu && sz && gaddr + (uint32_t)width > st + sz && s_log) {
        fprintf(s_log, "MODSTRADDLE %08X w%d block %u\n", gaddr, width, b); fflush(s_log);
    }
    mg_note(gaddr, val, width, (uint16_t)(60000u + (b > 5000u ? 5000u : b)));
}
void mg_write_spad(uint32_t off, uint32_t val, int width) {
    if (s_on < 0) mg_init();
    if (!s_on) return;
    mg_note(0x1F800000u + off, val, width, 59999);
}
