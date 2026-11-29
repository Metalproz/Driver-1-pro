/* C726 NEIGH (Infrastructure #274, 29.11.; Strategy brief after #271's measurement, NOTES '#274'): the garage shows real pool
 * cars at the neighbour stops. Included by chicago/c701/c701_garage.c (before c701_garage_frame). Switch CHI_C726_NEIGH=1
 * (runtime, default OFF; only together with CHI_C726=1, whose text-off keeps the freed pages undrawn). Off = #259's one-car
 * garage exactly as before.
 *
 * User (probe 65): "the cars itself when selecting inbetween cars are sometimes spawning in and out and at certain angles the
 * other cars arent showing". Cause: #259 keeps ONE pool car resident and swaps it mid-glide (both spots in view at once).
 *
 * Design (Driver 2 basis: REDRIVER2 cars.c keeps several resident car models, each with its own texture pages / CLUTs -
 * carTpages[GameLevel][] / GetCarPalIndex / civ_clut - and civ_ai.c CreateStationaryCivCar parks a car of a resident model
 * (residentCarModels[]) at a given position; here the same with Driver 1's 4 resident models):
 *  - 4 slots = Driver 1's resident car models 0..3 (0 = the player model, car 0; 1..3 = IVIEW's showroom bodies, taken by
 *    cars 1..3, whose model bytes become 1..3). Each slot holds one pool stop's car, parked at that stop's spot (C45 pose).
 *  - textures: slot 0 = #259's pair pages; slots 1..3 = the 6 IVIEW pages the garage never draws (#271's GPU capture):
 *    (576,0)+(640,0) page indices 3 / 4, (768,0)+(704,256) indices 31 / 17, (576,256)+(512,256) indices 37 / 5 (5 is unused:
 *    tpage 0x0F). CLUTs: the CLUT slots owned only by those pages' indices (71 in IVIEW; a pool car uses <= 14 of its 31).
 *  - the build: a cave in IVIEW's stopwatch body (as #259) runs Driver 1's group builder FUN_8003BDC8 for the 6 groups itself
 *    (all non-palettised: FUN_8003BBF8 builds models 2-4 through the civilian palette table 0x800BE9FC, 2 car pages x 600 B,
 *    which our page indices would overrun), into a bigger polygon buffer (PBUF / PCAP, C42's words), then the flat-polygon
 *    words per group (Driver 1's loop 0x8003BC50 copies group 0's onto all groups; here group 0 keeps that rule and each
 *    neighbour gets the words its own model would get as the player car), then the vertex copies FUN_8003EAE0 (car 0) /
 *    FUN_8003EB0C(car, model) (cars 1..3).
 *  - window (measured on #271's frame-synced glides: a car leaves the 512-px picture at ~37 deg in #259's off-axis metric, so
 *    up to 6 spots are in view at stops 5-6): the 4 stops {dest-2 .. dest+1} (dest = the stop at rest / the glide's target)
 *    are wanted; a slot is reloaded only when its old spot AND the new spot are out of the picture for the next M frames (the
 *    glide path is known in advance) -> no car ever appears or vanishes in view; the current stop and both neighbours are
 *    always present; spots further back (s-3, s-4 at stops 4-6) stay empty.
 * PS1 path / budget (NOTES '#274'): VRAM = the 6 freed IVIEW pages + their CLUT slots (no extra VRAM); RAM: slot 1's models in
 * the freed showroom-model RAM (0x8014480C.., ~14 KB); slots 2 / 3 models (2 x <= 12.3 KB) and the polygon buffer (<= 1400 x
 * 24 B) are mod memory here (host-only, M8: ~58 KB of PS1 RAM, candidates in NOTES); page / CLUT data staged by the host
 * (M8: CD reads of the pool packs during the glide, as #259). */
static int c726n_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C726_NEIGH"); v = e && *e == '1'; }
    return v && c726_on();
}
#define C726N_K       4                               /* resident slots */
#define C726N_PCAP    1400u                           /* polygon buffer entries (4 pool cars <= ~1040) */
#define C726N_BDC8    0x8003BDC8u                     /* Driver 1's group builder (group, model, first, palettised, player) */
#define C726N_VCOPY   0x8003EB0Cu                     /* FUN_8003EB0C(car, model): the car's vertex / damage copies */
static const int s_c726n_car[C726N_K] = { 0, 1, 2, 3 };
static const int s_c726n_pg[C726N_K][2] = { { -1, -1 }, { 3, 4 }, { 31, 17 }, { 37, 5 } };          /* page indices */
static const uint16_t s_c726n_tp[C726N_K][2] = { { 0, 0 }, { 0x09, 0x0A }, { 0x0C, 0x1B }, { 0x19, 0x18 } };   /* tpages */
static int s_c726n_live, s_c726n_bad, s_c726n_res[C726N_K], s_c726n_arm, s_c726n_reloads;
static uint8_t* s_c726n_pk[10]; static uint32_t s_c726n_pkn[10];
static uint32_t s_c726n_blk, s_c726n_pool, s_c726n_mdl[C726N_K], s_c726n_mdlcap[C726N_K];
static uint16_t s_c726n_cl[C726N_K][24]; static int s_c726n_ncl[C726N_K];
static uint32_t s_c726n_flat[C726N_K][2];
static uint16_t s_c726n_tp_old[6], s_c726n_cl_old[6][32]; static int s_c726n_saved;
static uint16_t* s_c726n_vsave; static uint16_t s_c726n_vcl[160][16]; static uint16_t s_c726n_vclid[160]; static int s_c726n_vn = -1;
static int s_c726n_gi = -1;                           /* frame index inside the running glide */
static double s_c726n_fov = 40.0;                     /* picture edge (deg, #259 metric; measured ~37) + margin */
static int s_c726n_margin = 4;                        /* frames both spots must stay out of the picture */
/* block layout (GPU-DMA memory, read by the cave) */
#define C726N_HDR    0u                               /* 0 pending, 4 nwr, 8 wr*, 12 up*, 16 flats*, 20 pool, 24 cap, 28 nv, 32 v* */
#define C726N_WR     64u                              /* 32 x {addr, value} */
#define C726N_UP     320u                             /* 140 x 16 B upload entries */
#define C726N_FL     2560u                            /* 6 x {clut hi, tpage hi} (-1 = group 0's) */
#define C726N_VL     2624u                            /* 4 x {car, model} */
#define C726N_STG    2688u                            /* per slot: 2 pages + 32 CLUTs */
#define C726N_STGSZ  (2u * 32768u + 64u * 32u)
static const uint8_t* c726n_chunk(const uint8_t* b, uint32_t bn, const char* tag, uint32_t* size) {
    if (!b || bn < 12u) return NULL;
    uint32_t n = (uint32_t)le32(b + 8), p = 12u;
    for (uint32_t i = 0; i < n && p + 8u <= bn; i++) {
        uint32_t sz = (uint32_t)le32(b + p + 4);
        if (p + 8u + sz > bn) return NULL;
        if (!memcmp(b + p, tag, 4)) { if (size) *size = sz; return b + p + 8; }
        p += 8u + ((sz + 3u) & ~3u);
    }
    return NULL;
}
static void c726n_load_packs(void) {                  /* every stop's pack file (host copy; M8: CD reads) */
    for (int s = 0; s < 10; s++) { free(s_c726n_pk[s]); s_c726n_pk[s] = NULL; s_c726n_pkn[s] = 0; }
    for (int s = 0; s < s_c701g_n && s < 10; s++) {
        int idx = s_c701g_pidx[s];
        if (idx < 0 || idx >= s_cars_n) continue;
        char path[256]; snprintf(path, sizeof path, "%scars/%s", ASSET_ROOT, s_cars[idx].file);
        FILE* f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t* b = sz > 12 && sz < (1 << 20) ? (uint8_t*)malloc((size_t)sz) : NULL;
        uint32_t got = b ? (uint32_t)fread(b, 1, (size_t)sz, f) : 0u;
        fclose(f);
        if (!b || got < 12u || memcmp(b, "CPK1", 4)) { free(b); continue; }
        s_c726n_pk[s] = b; s_c726n_pkn[s] = got;
    }
}
/* textured polygons of a pack model: (type, page byte, texid) in order; cb returns nonzero to stop */
static void c726n_polys(const uint8_t* blob, uint32_t n, void (*cb)(void*, int, int, int), void* ctx) {
    static const uint8_t psize[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0,
                                       12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
    if (!blob || n < 4u) return;
    uint32_t size = (uint32_t)le32(blob);
    if (size + 4u > n || size < 0x24u) return;
    const uint8_t* m = blob + 4;
    uint32_t np = (uint32_t)(uint16_t)le16(m + 0xE), p = (uint32_t)le32(m + 0x14);
    for (uint32_t i = 0; i < np && p + 4u <= size; i++) {
        uint32_t ty = m[p] & 31u;
        if ((0x00F00E30u >> ty) & 1u || ty == 17u) cb(ctx, (int)ty, m[p + 1], (int)(uint16_t)le16(m + p + 2));
        if (!psize[ty]) break;
        p += psize[ty];
    }
}
typedef struct { uint32_t used[2]; int f20[2], f21[2]; int have20, have21; } C726nScan;
static void c726n_scan_cb(void* c, int ty, int pg, int tex) {
    C726nScan* s = (C726nScan*)c;
    int k = pg == 0xFA ? 0 : pg == 0xFB ? 1 : -1;
    if (k < 0) return;
    if (tex < 32) s->used[k] |= 1u << tex;
    if (ty == 20 && !s->have20) { s->have20 = 1; s->f20[0] = k; s->f20[1] = tex; }
    if (ty == 21 && !s->have21) { s->have21 = 1; s->f21[0] = k; s->f21[1] = tex; }
}
static int s_c726n_first20;                           /* scan pass: only MCLN decides the flat words */
static void c726n_scan(const uint8_t* pk, uint32_t pn, C726nScan* sc) {
    memset(sc, 0, sizeof *sc);
    uint32_t n; const uint8_t* c = c726n_chunk(pk, pn, "MCLN", &n);
    c726n_polys(c, c ? n : 0u, c726n_scan_cb, sc);
    int h20 = sc->have20, h21 = sc->have21, a20[2] = { sc->f20[0], sc->f20[1] }, a21[2] = { sc->f21[0], sc->f21[1] };
    c = c726n_chunk(pk, pn, "MLOW", &n);
    c726n_polys(c, c ? n : 0u, c726n_scan_cb, sc);
    sc->have20 = h20; sc->have21 = h21; sc->f20[0] = a20[0]; sc->f20[1] = a20[1]; sc->f21[0] = a21[0]; sc->f21[1] = a21[1];
}
static int c726n_page_xy(int page, uint32_t* x, uint32_t* y) {
    uint32_t tp = psx_mod_read_half(0x80086F30u + 2u * (uint32_t)page);
    *x = (tp & 0xFu) * 64u; *y = ((tp >> 4) & 1u) * 256u;
    return 1;
}
/* the cave (IVIEW stopwatch body, 163 words; #259's call site 0x801E042C) - a small assembler with labels */
static uint32_t s_c726n_cv[163]; static int s_c726n_cvn, s_c726n_lab[16], s_c726n_fx[24][2], s_c726n_nfx;
#define CV_I(op, rs, rt, imm) (((uint32_t)(op) << 26) | ((uint32_t)(rs) << 21) | ((uint32_t)(rt) << 16) | ((uint32_t)(imm) & 0xFFFFu))
#define CV_R(rs, rt, rd, fn) (((uint32_t)(rs) << 21) | ((uint32_t)(rt) << 16) | ((uint32_t)(rd) << 11) | (uint32_t)(fn))
#define CV_JAL(a) (0x0C000000u | (((uint32_t)(a) >> 2) & 0x03FFFFFFu))
enum { cZ = 0, cA0 = 4, cA1 = 5, cA2 = 6, cA3 = 7, cT0 = 8, cT1, cT2, cT3, cT4, cT5, cT6, cT7, cS0 = 16, cS1, cS2, cS3,
       cT8 = 24, cT9 = 25, cSP = 29, cRA = 31 };
enum { oBEQ = 4, oBNE = 5, oBLEZ = 6, oBGTZ = 7, oADDIU = 9, oSLTI = 10, oSLTIU = 11, oORI = 13, oLUI = 15, oLW = 35, oSW = 43 };
static void cv_e(uint32_t w) { if (s_c726n_cvn < 163) s_c726n_cv[s_c726n_cvn++] = w; }
static void cv_l(int l) { s_c726n_lab[l] = s_c726n_cvn; }
static void cv_b(int op, int rs, int rt, int l) { s_c726n_fx[s_c726n_nfx][0] = s_c726n_cvn; s_c726n_fx[s_c726n_nfx++][1] = l; cv_e(CV_I(op, rs, rt, 0)); }
static void cv_mv(int rd, int rs) { cv_e(CV_R(rs, cZ, rd, 0x21)); }
static int c726n_cave_build(uint32_t blk) {
    s_c726n_cvn = 0; s_c726n_nfx = 0;
    enum { RET, WL, WD, UL, UW, UD, BL, FG, FU, FE, FN, VL, VA, VN, VD };
    cv_e(CV_I(oLUI, 0, cT0, blk >> 16)); cv_e(CV_I(oORI, cT0, cT0, blk & 0xFFFFu));
    cv_e(CV_I(oLW, cT0, cT1, 0)); cv_e(0);
    cv_b(oBEQ, cT1, cZ, RET); cv_e(0);
    cv_e(CV_I(oADDIU, cSP, cSP, -56));
    cv_e(CV_I(oSW, cSP, cS0, 20)); cv_e(CV_I(oSW, cSP, cS1, 24)); cv_e(CV_I(oSW, cSP, cS2, 28)); cv_e(CV_I(oSW, cSP, cS3, 32));
    cv_e(CV_I(oSW, cSP, cRA, 36));
    cv_mv(cS0, cT0);
    cv_e(CV_I(oSW, cS0, cZ, 0));                                          /* taken */
    cv_e(CV_JAL(C701G_DRAWSYNC)); cv_mv(cA0, cZ);                         /* DrawSync(0) */
    cv_e(CV_I(oLW, cS0, cS1, 4)); cv_e(CV_I(oLW, cS0, cS2, 8));           /* word writes {addr, value} */
    cv_l(WL); cv_b(oBEQ, cS1, cZ, WD); cv_e(0);
    cv_e(CV_I(oLW, cS2, cT2, 0)); cv_e(CV_I(oLW, cS2, cT3, 4)); cv_e(CV_I(oADDIU, cS1, cS1, -1)); cv_e(CV_I(oSW, cT2, cT3, 0));
    cv_b(oBEQ, cZ, cZ, WL); cv_e(CV_I(oADDIU, cS2, cS2, 8));
    cv_l(WD); cv_e(CV_I(oLW, cS0, cS2, 12)); cv_e(CV_I(oLUI, 0, cT3, 0x1F80));   /* uploads (#259's GP0 copy) */
    cv_l(UL); cv_e(CV_I(oLW, cS2, cT2, 4)); cv_e(CV_I(oLW, cS2, cT1, 0));
    cv_b(oBEQ, cT2, cZ, UD); cv_e(CV_I(oLW, cS2, cT4, 8));
    cv_e(CV_I(oLW, cS2, cT5, 12));
    cv_e(CV_I(oLUI, 0, cT6, 0x0100)); cv_e(CV_I(oSW, cT3, cT6, 0x1810));
    cv_e(CV_I(oLUI, 0, cT6, 0xA000)); cv_e(CV_I(oSW, cT3, cT6, 0x1810));
    cv_e(CV_I(oSW, cT3, cT1, 0x1810)); cv_e(CV_I(oSW, cT3, cT2, 0x1810));
    cv_l(UW); cv_e(CV_I(oLW, cT5, cT6, 0)); cv_e(CV_I(oADDIU, cT4, cT4, -1)); cv_e(CV_I(oSW, cT3, cT6, 0x1810));
    cv_b(oBNE, cT4, cZ, UW); cv_e(CV_I(oADDIU, cT5, cT5, 4));
    cv_b(oBEQ, cZ, cZ, UL); cv_e(CV_I(oADDIU, cS2, cS2, 16));
    cv_l(UD); cv_e(CV_I(oLUI, 0, cT7, 0x8009));                          /* PBUF / PCAP (0x800933A0 / A4) -> ours */
    cv_e(CV_I(oLW, cT7, cT8, 0x33A0)); cv_e(CV_I(oLW, cT7, cT9, 0x33A4));
    cv_e(CV_I(oLW, cS0, cT1, 20)); cv_e(CV_I(oLW, cS0, cT2, 24));
    cv_e(CV_I(oSW, cSP, cT8, 40)); cv_e(CV_I(oSW, cSP, cT9, 44));
    cv_e(CV_I(oSW, cT7, cT1, 0x33A0)); cv_e(CV_I(oSW, cT7, cT2, 0x33A4));
    cv_mv(cS1, cZ);                                                       /* k = 0..5: FUN_8003BDC8(grp k, model k, k == 0, 0, k == 0) */
    cv_e(CV_I(oLUI, 0, cS2, 0x800A)); cv_e(CV_I(oADDIU, cS2, cS2, 0x1078));
    cv_e(CV_I(oLUI, 0, cS3, 0x800A)); cv_e(CV_I(oADDIU, cS3, cS3, 0x1AB0));
    cv_l(BL); cv_e(CV_I(oSLTIU, cS1, cA2, 1)); cv_e(CV_I(oSW, cSP, cA2, 16));
    cv_mv(cA0, cS2); cv_e(CV_I(oLW, cS3, cA1, 0));
    cv_e(CV_JAL(C726N_BDC8)); cv_mv(cA3, cZ);
    cv_e(CV_I(oADDIU, cS1, cS1, 1)); cv_e(CV_I(oADDIU, cS2, cS2, 0x3C)); cv_e(CV_I(oSLTI, cS1, cT0, 6));
    cv_b(oBNE, cT0, cZ, BL); cv_e(CV_I(oADDIU, cS3, cS3, 4));
    cv_e(CV_I(oLW, cSP, cT8, 40)); cv_e(CV_I(oLW, cSP, cT9, 44)); cv_e(CV_I(oLUI, 0, cT7, 0x8009));
    cv_e(CV_I(oSW, cT7, cT8, 0x33A0)); cv_e(CV_I(oSW, cT7, cT9, 0x33A4));
    /* flat polygons (list +0x30 / +0x34): group 0's words as Driver 1 (its first sublist-2 entry), the rest from the table */
    cv_e(CV_I(oLUI, 0, cS2, 0x800A)); cv_e(CV_I(oADDIU, cS2, cS2, 0x1078));
    cv_e(CV_I(oLW, cS2, cT0, 4)); cv_e(0);
    cv_e(CV_I(oLW, cT0, cT1, 8)); cv_e(CV_I(oLW, cT0, cT2, 12)); cv_e(CV_I(oLUI, 0, cT3, 0xFFFF));
    cv_e(CV_R(cT1, cT3, cT8, 0x24)); cv_e(CV_R(cT2, cT3, cT9, 0x24));
    cv_e(CV_I(oLW, cS0, cS1, 16)); cv_e(CV_I(oADDIU, cZ, cT7, 6)); cv_e(CV_I(oADDIU, cZ, cT6, -1));
    cv_l(FG); cv_e(CV_I(oLW, cS1, cT1, 0)); cv_e(CV_I(oLW, cS1, cT2, 4)); cv_e(0);
    cv_b(oBNE, cT1, cT6, FU); cv_e(0);
    cv_mv(cT1, cT8); cv_mv(cT2, cT9);
    cv_l(FU); cv_e(CV_I(oLW, cS2, cT4, 0x30)); cv_e(CV_I(oLW, cS2, cT5, 0x34)); cv_e(0);
    cv_b(oBLEZ, cT4, cZ, FN); cv_e(CV_I(oADDIU, cT5, cT5, 12));
    cv_l(FE); cv_e(CV_I(oSW, cT5, cT1, -4)); cv_e(CV_I(oSW, cT5, cT2, 0)); cv_e(CV_I(oADDIU, cT4, cT4, -1));
    cv_b(oBGTZ, cT4, cZ, FE); cv_e(CV_I(oADDIU, cT5, cT5, 24));
    cv_l(FN); cv_e(CV_I(oADDIU, cT7, cT7, -1)); cv_e(CV_I(oADDIU, cS2, cS2, 0x3C));
    cv_b(oBGTZ, cT7, cZ, FG); cv_e(CV_I(oADDIU, cS1, cS1, 8));
    /* vertex copies: {0, 0} -> FUN_8003EAE0 (the player), else FUN_8003EB0C(car, model) */
    cv_e(CV_I(oLW, cS0, cS1, 28)); cv_e(CV_I(oLW, cS0, cS2, 32));
    cv_l(VL); cv_b(oBEQ, cS1, cZ, VD); cv_e(0);
    cv_e(CV_I(oLW, cS2, cA0, 0)); cv_e(CV_I(oLW, cS2, cA1, 4)); cv_e(0);
    cv_b(oBNE, cA0, cZ, VA); cv_e(0);
    cv_e(CV_JAL(C701G_CARINIT)); cv_e(0);
    cv_b(oBEQ, cZ, cZ, VN); cv_e(0);
    cv_l(VA); cv_e(CV_JAL(C726N_VCOPY)); cv_e(0);
    cv_l(VN); cv_e(CV_I(oADDIU, cS1, cS1, -1));
    cv_b(oBEQ, cZ, cZ, VL); cv_e(CV_I(oADDIU, cS2, cS2, 8));
    cv_l(VD); cv_e(CV_I(oLW, cSP, cS0, 20)); cv_e(CV_I(oLW, cSP, cS1, 24)); cv_e(CV_I(oLW, cSP, cS2, 28)); cv_e(CV_I(oLW, cSP, cS3, 32));
    cv_e(CV_I(oLW, cSP, cRA, 36)); cv_e(CV_I(oADDIU, cSP, cSP, 56));
    cv_l(RET); cv_e(0x03E00008u); cv_e(0);
    if (s_c726n_cvn >= 163) return 0;
    for (int i = 0; i < s_c726n_nfx; i++) {
        int at = s_c726n_fx[i][0], off = s_c726n_lab[s_c726n_fx[i][1]] - (at + 1);
        s_c726n_cv[at] |= (uint32_t)off & 0xFFFFu;
    }
    return 1;
}
static void c726n_cave(int on) {
    if (psx_mod_read_word(0x801E0714u) != 0x28621000u) return;           /* IVIEW.BIN not resident */
    const uint32_t jcave = CV_JAL(C701G_CAVE);
    if (!on) { c701g_cave(0); return; }
    if (!s_c726n_blk || !s_c726n_cvn) return;
    if (psx_mod_read_word(C701G_CAVE) != s_c726n_cv[0] || psx_mod_read_word(C701G_CAVE + 4u * (uint32_t)(s_c726n_cvn - 1)) != s_c726n_cv[s_c726n_cvn - 1]
        || psx_mod_read_word(C701G_CAVE + 8u) != s_c726n_cv[2])
        for (int i = 0; i < s_c726n_cvn; i++)
            if (psx_mod_read_word(C701G_CAVE + 4u * (uint32_t)i) != s_c726n_cv[i]) psx_mod_write_code_word(C701G_CAVE + 4u * (uint32_t)i, s_c726n_cv[i]);
    if (psx_mod_read_word(C701G_CAVE_SITE) != jcave) psx_mod_write_code_word(C701G_CAVE_SITE, jcave);
}
/* ---- visibility along the known camera path ---- */
static double c726n_off(int s, const int32_t* cam) {   /* #259's off-axis angle (deg) of stop s's spot */
    int32_t sl[4]; c701g_slot(s, sl);
    double th = 2.0 * 3.14159265358979 * (double)cam[4] / 4096.0, fx = -sin(th), fz = cos(th);
    double dx = sl[0] - cam[0], dz = sl[2] - cam[2], d = sqrt(dx * dx + dz * dz);
    if (d < 1.0) return 0.0;
    double c = (fx * dx + fz * dz) / d; if (c > 1.0) c = 1.0; if (c < -1.0) c = -1.0;
    return acos(c) * 180.0 / 3.14159265358979 - atan(420.0 / d) * 180.0 / 3.14159265358979;
}
static uint32_t c726n_mask(const int32_t* cam) {
    uint32_t m = 0;
    for (int q = 0; q < s_c701g_n; q++) if (c726n_off(q, cam) <= s_c726n_fov) m |= 1u << q;
    return m;
}
#define C726N_PMAX 128
static uint16_t s_c726n_path[10][2][C726N_PMAX]; static int s_c726n_plen[10][2]; static uint16_t s_c726n_rest[10];
static void c726n_paths(void) {                        /* every glide of the row, stepped exactly as c701_garage_frame */
    for (int s = 0; s < s_c701g_n && s < 10; s++) {
        s_c726n_rest[s] = (uint16_t)c726n_mask(s_c701g_key[c701g_stop_key(s)]);
        for (int dir = 0; dir < 2; dir++) {
            s_c726n_plen[s][dir] = 0;
            if ((dir == 0 && s + 1 >= s_c701g_n) || (dir == 1 && s == 0)) continue;
            int d = dir ? -1 : 1, k = c701g_stop_key(s) + (dir ? 1 : -1), t = 0, dest = s + d, n = 0;
            while (n < C726N_PMAX) {
                t += 2;
                if (t >= 100) {
                    t = 0; k += d;
                    if ((dir ? k - 1 : k + 1) == c701g_stop_key(dest)) { s_c726n_path[s][dir][n++] = (uint16_t)c726n_mask(s_c701g_key[c701g_stop_key(dest)]); break; }
                }
                double u = t / 100.0; int32_t cam[5];
                for (int c = 0; c < 5; c++)
                    cam[c] = c701g_cr(s_c701g_key[c701g_ki(k)][c], s_c701g_key[c701g_ki(k + d)][c], s_c701g_key[c701g_ki(k + 2 * d)][c], s_c701g_key[c701g_ki(k + 3 * d)][c], u);
                s_c726n_path[s][dir][n++] = (uint16_t)c726n_mask(cam);
            }
            s_c726n_plen[s][dir] = n;
        }
    }
}
/* the visible-stops mask k frames from now (glide: its path, then the rest at dest + both next glides; rest: the rest + both glides) */
static uint32_t c726n_future(int k) {
    int s = s_c701g_stop, glide = s_c701g_glide && s_c726n_gi >= 0, dir = s_c701g_dir;
    if (glide) {
        int n = s_c726n_plen[s][dir], i = s_c726n_gi + k;
        if (i < n) return s_c726n_path[s][dir][i];
        s = dir ? s - 1 : s + 1; k = i - n;
    }
    uint32_t m = s_c726n_rest[s];
    for (int d2 = 0; d2 < 2; d2++) { int n = s_c726n_plen[s][d2]; if (n) m |= s_c726n_path[s][d2][k < n ? k : n - 1]; }
    return m;
}
static int c726n_safe(int q) {                         /* stop q's spot stays out of the picture for the margin */
    if (q < 0) return 1;
    for (int k = 0; k < s_c726n_margin; k++) if (c726n_future(k) >> q & 1u) return 0;
    return 1;
}
static int c726n_need(int q) {                         /* frames until q's spot comes into the picture (lookahead 300) */
    for (int k = 0; k < 300; k++) if (c726n_future(k) >> q & 1u) return k;
    return 1000;
}
/* ---- reload staging ---- */
typedef struct { uint32_t nwr, nup; } C726nJob;
static C726nJob s_c726n_job;
static void c726n_wr(uint32_t a, uint32_t v) {
    if (s_c726n_job.nwr >= 32u) return;
    psx_mod_write_word(s_c726n_blk + C726N_WR + 8u * s_c726n_job.nwr, a); psx_mod_write_word(s_c726n_blk + C726N_WR + 8u * s_c726n_job.nwr + 4u, v);
    s_c726n_job.nwr++;
}
static void c726n_up(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t data) {
    if (s_c726n_job.nup >= 139u) return;
    uint32_t e = s_c726n_blk + C726N_UP + 16u * s_c726n_job.nup;
    psx_mod_write_word(e, (y << 16) | x); psx_mod_write_word(e + 4u, (h << 16) | w); psx_mod_write_word(e + 8u, w * h / 2u); psx_mod_write_word(e + 12u, data);
    s_c726n_job.nup++;
}
static int c726n_stage(int j, int q) {                 /* slot j <- stop q: models, pages, CLUTs, tables, COS row, flats */
    const uint8_t* pk = q >= 0 && q < 10 ? s_c726n_pk[q] : NULL; uint32_t pn = q >= 0 && q < 10 ? s_c726n_pkn[q] : 0u;
    if (!pk) { fprintf(stdout, "driver.chicago: C726N slot %d: stop %d has no pack\n", j, q); return 0; }
    int pa = j ? s_c726n_pg[j][0] : s_c701g_page[0], pb = j ? s_c726n_pg[j][1] : s_c701g_page[1];
    if (pa < 0 || pb < 0) return 0;
    C726nScan sc; c726n_scan(pk, pn, &sc);
    uint32_t na_n, nb_n; const uint8_t* ca = c726n_chunk(pk, pn, "PGA ", &na_n); const uint8_t* cb = c726n_chunk(pk, pn, "PGB ", &nb_n);
    if (!ca || !cb || na_n < 4u || nb_n < 4u) return 0;
    const uint8_t* cc[2] = { ca, cb }; uint32_t cn[2] = { na_n, nb_n };
    int32_t nc[2] = { le32(ca), le32(cb) };
    uint16_t ids[2][32];
    if (j) {                                           /* this slot's CLUT slots: one per used texid */
        int a = 0;
        for (int k = 0; k < 2; k++)
            for (int t = 0; t < 32; t++) {
                if (!(sc.used[k] >> t & 1u) || t >= nc[k]) { ids[k][t] = 0; continue; }
                if (a >= s_c726n_ncl[j]) { fprintf(stdout, "driver.chicago: C726N slot %d: stop %d needs more than %d CLUTs\n", j, q, s_c726n_ncl[j]); return 0; }
                ids[k][t] = s_c726n_cl[j][a++];
            }
        for (int k = 0; k < 2; k++) for (int t = 0; t < 32; t++) if (!ids[k][t]) ids[k][t] = s_c726n_cl[j][0];
    } else {
        for (int k = 0; k < 2; k++) {
            if (nc[k] < 0 || nc[k] > s_c701g_cmax[k]) { fprintf(stdout, "driver.chicago: C726N slot 0: stop %d page %c CLUTs %d > room %d\n", q, k ? 'B' : 'A', (int)nc[k], s_c701g_cmax[k]); return 0; }
            for (int t = 0; t < 32; t++) ids[k][t] = psx_mod_read_half(0x80087030u + 0x40u * (uint32_t)(k ? pb : pa) + 2u * (uint32_t)t);
        }
    }
    /* models */
    uint32_t mdl = j ? s_c726n_mdl[j] : s_c701g_mdl, cap = j ? s_c726n_mdlcap[j] : s_c701g_mdl_cap;
    if (!j && !mdl && cap) mdl = s_c701g_mdl = psx_mod_alloc_guest_memory(cap, 16u);
    if (!mdl) return 0;
    static const char* tags[3] = { "MCLN", "MDMG", "MLOW" };
    int32_t sa = s_pair_a, sb = s_pair_b; s_pair_a = pa; s_pair_b = pb;
    uint32_t at = mdl, put[3] = { 0, 0, 0 };
    for (int k = 0; k < 3; k++) {
        uint32_t n; const uint8_t* c = c726n_chunk(pk, pn, tags[k], &n);
        if (!c) continue;
        uint32_t used = (at - mdl) + n + 16u <= cap ? pack_put_model(at, c, n) : 0u;
        if (used) { put[k] = at; at += used; }
    }
    s_pair_a = sa; s_pair_b = sb;
    if (!put[0]) { fprintf(stdout, "driver.chicago: C726N slot %d: stop %d no MCLN\n", j, q); return 0; }
    /* pages + CLUTs into the slot's staging, uploaded by the cave */
    uint32_t stg = s_c726n_blk + C726N_STG + C726N_STGSZ * (uint32_t)j;
    static uint8_t page[32768];
    for (int k = 0; k < 2; k++) {
        if (nc[k] < 0 || nc[k] > 32 || 4u + 32u * (uint32_t)nc[k] > cn[k]) return 0;
        if (!c701g_rle(cc[k] + 4u + 32u * (uint32_t)nc[k], cn[k] - 4u - 32u * (uint32_t)nc[k], page)) return 0;
        uint32_t im = stg + 32768u * (uint32_t)k, x, y;
        c701g_wr(im, page, 32768u);
        if (j) { uint16_t tp = s_c726n_tp[j][k]; x = (tp & 0xFu) * 64u; y = ((tp >> 4) & 1u) * 256u; }
        else c726n_page_xy(k ? pb : pa, &x, &y);
        c726n_up(x, y, 64u, 256u, im);
        for (int t = 0; t < nc[k] && t < 32; t++) {    /* slot 0: every CLUT (#259); slots 1..3: the used ones */
            if (j && !(sc.used[k] >> t & 1u)) continue;
            uint32_t id = ids[k][t], cd = stg + 65536u + 32u * (uint32_t)(32 * k + t);
            c701g_wr(cd, cc[k] + 4u + 32u * (uint32_t)t, 32u);
            c726n_up((id & 0x3Fu) << 4, id >> 6, 16u, 1u, cd);
        }
    }
    /* tables (read by the builder in the cave; the old car's baked words stay until then) */
    if (j) {
        for (int k = 0; k < 2; k++) {
            int pg = k ? pb : pa;
            if (psx_mod_read_half(0x80086F30u + 2u * (uint32_t)pg) != s_c726n_tp[j][k]) psx_mod_write_half(0x80086F30u + 2u * (uint32_t)pg, s_c726n_tp[j][k]);
            for (int t = 0; t < 32; t++) psx_mod_write_half(0x80087030u + 0x40u * (uint32_t)pg + 2u * (uint32_t)t, ids[k][t]);
        }
        uint32_t n; const uint8_t* c = c726n_chunk(pk, pn, "COSR", &n);   /* the model's cosmetics row (wheels, lights) */
        if (c && n == 100u) for (uint32_t i = 0; i < 25u; i++) psx_mod_write_word(0x800A0E20u + 100u * (uint32_t)j + 4u * i, (uint32_t)le32(c + 4u * i));
        /* flat words = what this model gets as the player car (group 0 rule: first type-20 polygon, else type 21, else 0) */
        int fk = sc.have20 ? sc.f20[0] : sc.have21 ? sc.f21[0] : -1, ft = sc.have20 ? sc.f20[1] : sc.f21[1];
        if (fk >= 0) {
            int pg = fk ? pb : pa;
            s_c726n_flat[j][0] = (uint32_t)psx_mod_read_half(0x80087030u + 0x40u * (uint32_t)pg + 2u * (uint32_t)(ft & 31)) << 16;
            s_c726n_flat[j][1] = (uint32_t)psx_mod_read_half(0x80086F30u + 2u * (uint32_t)pg) << 16;
        } else s_c726n_flat[j][0] = s_c726n_flat[j][1] = 0;
    }
    c726n_wr(0x800A1AB0u + 4u * (uint32_t)j, put[0]);
    c726n_wr(0x800A11E0u + 4u * (uint32_t)j, put[1] ? put[1] : put[0]);
    c726n_wr(0x800A11F8u + 4u * (uint32_t)j, put[2] ? put[2] : put[0]);
    return 1;
}
static void c726n_commit(void) {                      /* header of the job; the cave runs it from the next game frame */
    uint32_t b = s_c726n_blk;
    psx_mod_write_word(b + C726N_UP + 16u * s_c726n_job.nup + 4u, 0u);   /* wh 0 = the end */
    psx_mod_write_word(b + 4u, s_c726n_job.nwr); psx_mod_write_word(b + 8u, b + C726N_WR);
    psx_mod_write_word(b + 12u, b + C726N_UP);
    for (int g = 0; g < 6; g++) {
        int j = g >= 1 && g < C726N_K && s_c726n_res[g] >= 0;
        psx_mod_write_word(b + C726N_FL + 8u * (uint32_t)g, j ? s_c726n_flat[g][0] : 0xFFFFFFFFu);
        psx_mod_write_word(b + C726N_FL + 8u * (uint32_t)g + 4u, j ? s_c726n_flat[g][1] : 0xFFFFFFFFu);
    }
    psx_mod_write_word(b + 16u, b + C726N_FL);
    psx_mod_write_word(b + 20u, s_c726n_pool); psx_mod_write_word(b + 24u, C726N_PCAP);
    for (int j = 0; j < C726N_K; j++) { psx_mod_write_word(b + C726N_VL + 8u * (uint32_t)j, (uint32_t)s_c726n_car[j]); psx_mod_write_word(b + C726N_VL + 8u * (uint32_t)j + 4u, (uint32_t)j); }
    psx_mod_write_word(b + 28u, C726N_K); psx_mod_write_word(b + 32u, b + C726N_VL);
    s_c726n_arm = 1;
}
/* ---- VRAM: the freed pages / CLUT slots hold the apartment's art (FRONTEND's return path does not upload it again; the
 * answerphone's cabinet / floor came back garbled in the first gate run) -> saved at the garage start, put back at the first
 * vblank after the garage level (host-only, M8: FRONTEND re-uploads its apartment textures on the way back) ---- */
static void c726n_vram(int save) {
    static const uint16_t tp[6] = { 0x09, 0x0A, 0x0C, 0x1B, 0x19, 0x18 };
    uint16_t* v = gpu_get_vram_ptr();
    { static int nv = -1; if (nv < 0) { const char* e = getenv("CHI_C726N_NOVRAM"); nv = e && *e == '1'; } if (nv) return; }   /* test aid */
    if (!v) return;
    if (save) {
        if (!s_c726n_vsave) s_c726n_vsave = (uint16_t*)malloc(6u * 64u * 256u * 2u);
        if (!s_c726n_vsave) return;
        for (int k = 0; k < 6; k++) {
            int x = (tp[k] & 15) * 64, y = ((tp[k] >> 4) & 1) * 256;
            for (int r = 0; r < 256; r++) memcpy(s_c726n_vsave + (size_t)k * 64u * 256u + (size_t)r * 64u, v + (size_t)(y + r) * 1024u + (size_t)x, 128u);
        }
        s_c726n_vn = 0;
        for (int j = 1; j < C726N_K; j++)
            for (int i = 0; i < s_c726n_ncl[j] && s_c726n_vn < 160; i++) {
                uint16_t id = s_c726n_cl[j][i]; int x = (id & 0x3F) << 4, y = id >> 6;
                s_c726n_vclid[s_c726n_vn] = id; memcpy(s_c726n_vcl[s_c726n_vn], v + (size_t)y * 1024u + (size_t)x, 32u); s_c726n_vn++;
            }
        return;
    }
    if (s_c726n_vn < 0 || !s_c726n_vsave) return;
    for (int k = 0; k < 6; k++) vram_put((tp[k] & 15) * 64, ((tp[k] >> 4) & 1) * 256, 64, 256, s_c726n_vsave + (size_t)k * 64u * 256u);
    for (int i = 0; i < s_c726n_vn; i++) vram_put((s_c726n_vclid[i] & 0x3F) << 4, s_c726n_vclid[i] >> 6, 16, 1, s_c726n_vcl[i]);
    fprintf(stdout, "driver.chicago: C726N VRAM back (6 pages, %d CLUT slots)\n", s_c726n_vn);
    s_c726n_vn = -1;
}
static void c726n_tables_back(void);
static void c726n_vblank(void) {
    if ((s_c726n_vn >= 0 || s_c726n_saved) && s_c701g_seen && !c701g_in_level()) { c726n_tables_back(); c726n_vram(0); }
}
/* ---- garage start / end ---- */
static void c726n_tables_back(void) {                  /* IVIEW's page / CLUT table words as they were (the apartment scene
                                                       * builds its polygons from these tables when it loads) */
    if (s_c726n_saved) {
        static const int pg[6] = { 3, 4, 31, 17, 37, 5 };
        for (int k = 0; k < 6; k++) {
            psx_mod_write_half(0x80086F30u + 2u * (uint32_t)pg[k], s_c726n_tp_old[k]);
            for (int t = 0; t < 32; t++) psx_mod_write_half(0x80087030u + 0x40u * (uint32_t)pg[k] + 2u * (uint32_t)t, s_c726n_cl_old[k][t]);
        }
        s_c726n_saved = 0;
    }
}
static void c726n_end(void) {                          /* back at the answerphone */
    c726n_tables_back();
    c726n_vram(0);                                    /* (normally done at the first vblank after the level) */
    if (s_c726n_live) fprintf(stdout, "driver.chicago: C726N garage left (%d reloads)\n", s_c726n_reloads);
    s_c726n_live = 0; s_c726n_bad = 0; s_c726n_arm = 0; s_c726n_gi = -1;
}
static int c726n_init(void) {
    static const int pg[6] = { 3, 4, 31, 17, 37, 5 };
    static const uint16_t want[6] = { 0x09, 0x0A, 0x0C, 0x1B, 0x19, 0x0F };
    s_c726n_live = 1; s_c726n_reloads = 0;
    { const char* e = getenv("CHI_C726N_FOV"); if (e && *e) s_c726n_fov = atof(e);
      e = getenv("CHI_C726N_MARGIN"); if (e && *e) s_c726n_margin = atoi(e); }
    for (int k = 0; k < 6; k++)
        if (psx_mod_read_half(0x80086F30u + 2u * (uint32_t)pg[k]) != want[k]) {
            fprintf(stdout, "driver.chicago: C726N off: page %d tpage %04x (IVIEW layout not as measured)\n", pg[k], (unsigned)psx_mod_read_half(0x80086F30u + 2u * (uint32_t)pg[k]));
            return 0;
        }
    if (s_c701g_page[0] < 0 || s_c701g_page[1] < 0) { fprintf(stdout, "driver.chicago: C726N off: pair pages unknown\n"); return 0; }
    /* CLUT slots owned only by the freed pages' indices */
    uint16_t own[160]; int no = 0;
    for (int k = 0; k < 5; k++)
        for (int t = 0; t < 32; t++) {
            uint16_t id = psx_mod_read_half(0x80087030u + 0x40u * (uint32_t)pg[k] + 2u * (uint32_t)t);
            if (!id || id == 0x43Cu) continue;
            int dup = 0; for (int i = 0; i < no; i++) if (own[i] == id) dup = 1;
            if (dup) continue;
            for (int p = 0; p < 128 && !dup; p++) {
                if (p == 3 || p == 4 || p == 31 || p == 17 || p == 37 || p == 5) continue;
                for (int u = 0; u < 32; u++) if (psx_mod_read_half(0x80087030u + 0x40u * (uint32_t)p + 2u * (uint32_t)u) == id) { dup = 1; break; }
            }
            if (!dup && no < 160) own[no++] = id;
        }
    int per = no / 3 > 24 ? 24 : no / 3;
    for (int j = 1; j < C726N_K; j++) { s_c726n_ncl[j] = per; for (int i = 0; i < per; i++) s_c726n_cl[j][i] = own[(j - 1) * per + i]; }
    if (per < 8) { fprintf(stdout, "driver.chicago: C726N off: only %d free CLUT slots\n", no); return 0; }
    for (int k = 0; k < 6; k++) {                      /* saved for the way back */
        s_c726n_tp_old[k] = psx_mod_read_half(0x80086F30u + 2u * (uint32_t)pg[k]);
        for (int t = 0; t < 32; t++) s_c726n_cl_old[k][t] = psx_mod_read_half(0x80087030u + 0x40u * (uint32_t)pg[k] + 2u * (uint32_t)t);
    }
    s_c726n_saved = 1;
    c726n_vram(1);                                    /* before the first upload */
    /* memory: staging block, polygon buffer, model areas (slot 1: the freed showroom-model RAM when the pool fits) */
    if (!s_c726n_blk) s_c726n_blk = psx_mod_alloc_gpu_dma_memory(C726N_STG + C726N_K * C726N_STGSZ, 16u);
    if (!s_c726n_pool) s_c726n_pool = psx_mod_alloc_guest_memory((C726N_PCAP + 8u) * 24u, 16u);
    c726n_load_packs();
    uint32_t mx = 0;
    for (int s = 0; s < s_c701g_n && s < 10; s++) {
        uint32_t m = 16u;
        for (int k = 0; k < 3; k++) { uint32_t n; if (c726n_chunk(s_c726n_pk[s], s_c726n_pkn[s], k == 0 ? "MCLN" : k == 1 ? "MDMG" : "MLOW", &n)) m += (n + 15u) & ~15u; }
        if (m > mx) mx = m;
    }
    uint32_t r0 = psx_mod_read_word(0x800A1AB4u), r1 = psx_mod_read_word(0x800A11FCu + 8u);   /* model 1 clean .. model 3 low */
    uint32_t r0k = 0x80000000u | (r0 & 0x1FFFFFu), r1k = 0x80000000u | (r1 & 0x1FFFFFu), rend = 0;
    if ((r0 & 0x0FFFFFFFu) < 0x200000u && (r1 & 0x0FFFFFFFu) < 0x200000u && r1k > r0k) {
        uint32_t np = psx_mod_read_half(r1k + 0xEu), pp = 0x80000000u | (psx_mod_read_word(r1k + 0x14u) & 0x1FFFFFu);
        static const uint8_t psz[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
        for (uint32_t i = 0; i < np && np < 1024u; i++) { uint32_t ty = psx_mod_read_byte(pp) & 31u; if (!psz[ty]) { pp = 0; break; } pp += psz[ty]; }
        rend = pp;
    }
    if (rend > r0k && rend - r0k >= mx && rend - r0k < 0x10000u) { s_c726n_mdl[1] = (r0k + 15u) & ~15u; s_c726n_mdlcap[1] = rend - s_c726n_mdl[1]; }
    else { s_c726n_mdl[1] = 0; s_c726n_mdlcap[1] = 0; }
    for (int j = 1; j < C726N_K; j++) {
        if (s_c726n_mdl[j] && s_c726n_mdlcap[j] >= mx) continue;
        static uint32_t heap[C726N_K], heapcap[C726N_K];
        if (!heap[j] || heapcap[j] < mx) { heap[j] = psx_mod_alloc_guest_memory(mx + 64u, 16u); heapcap[j] = heap[j] ? mx + 64u : 0u; }
        s_c726n_mdl[j] = heap[j]; s_c726n_mdlcap[j] = heapcap[j];
    }
    if (!s_c726n_blk || !s_c726n_pool || !c726n_cave_build(s_c726n_blk)) { fprintf(stdout, "driver.chicago: C726N off: memory / cave\n"); return 0; }
    psx_mod_write_word(s_c726n_blk, 0u);
    c726n_paths();
    for (int j = 0; j < C726N_K; j++) s_c726n_res[j] = j ? -1 : 0;   /* car 0 = stop 0 (the level's pack load) */
    for (int j = 1; j < C726N_K; j++) {                /* cars 1..3 take models 1..3 (car_data +2, record +0x10), palette 0 */
        int c = s_c726n_car[j];
        psx_mod_write_byte(0x8009B0A4u + 0x18Cu * (uint32_t)c + 2u, (uint8_t)j);
        psx_mod_write_byte(0x80098900u + 0x50u * (uint32_t)c + 0x10u, (uint8_t)j);
        psx_mod_write_byte(0x80098900u + 0x50u * (uint32_t)c + 0x11u, 0u);
    }
    c726n_cave(1);
    fprintf(stdout, "driver.chicago: C726N garage: %d stops, %d free CLUT slots (%d per slot), models slot 1 %08x (%s, %u B), pool cap %u, cave %d words, fov %.1f margin %d\n",
            s_c701g_n, no, per, (unsigned)s_c726n_mdl[1], s_c726n_mdl[1] >= 0x80100000u && s_c726n_mdl[1] < 0x80200000u ? "showroom RAM" : "mod memory",
            (unsigned)s_c726n_mdlcap[1], (unsigned)C726N_PCAP, s_c726n_cvn, s_c726n_fov, s_c726n_margin);
    for (int s = 0; s < s_c701g_n && s < 10; s++)
        fprintf(stdout, "driver.chicago: C726N stop %d rest view %03x, glides %d / %d frames\n", s, (unsigned)s_c726n_rest[s], s_c726n_plen[s][0], s_c726n_plen[s][1]);
    return 1;
}
/* each game frame (after the camera): window, reloads, poses */
static void c726n_hold(void) {
    for (int j = 0; j < C726N_K; j++) {
        if (s_c726n_res[j] < 0) continue;
        c701g_pose(0x8009B0A4u + 0x18Cu * (uint32_t)s_c726n_car[j], s_c726n_res[j]);
    }
}
static int chi_c726n_pbuf(uint32_t* buf, uint32_t* cap) {   /* C42's PBUF / PCAP writer (every vblank): ours while the garage runs */
    if (!s_c726n_live || s_c726n_bad || !s_c726n_pool || !c701g_in_level()) return 0;
    *buf = s_c726n_pool; *cap = C726N_PCAP;
    return 1;
}
static int c726n_active(void) { return c726n_on() && !s_c726n_bad; }   /* off after a failed start: #259's one-car garage */
static void c726n_frame(int step) {
    if (!s_c726n_live && !s_c726n_bad) { if (!c726n_init()) { c726n_end(); s_c726n_bad = 1; return; } }
    if (s_c726n_bad || !s_c726n_live) return;
    c726n_cave(1);
    if (s_c701g_glide) {                               /* frame index inside the glide (t += 2 per game frame) */
        int d = s_c701g_dir ? -1 : 1, k0 = c701g_stop_key(s_c701g_stop) + (s_c701g_dir ? 1 : -1);
        s_c726n_gi = (d * (s_c701g_k - k0) * 100 + s_c701g_t) / 2 - 1;
        if (s_c726n_gi < 0) s_c726n_gi = 0;
    } else s_c726n_gi = -1;
    if (!step) { c726n_hold(); return; }
    if (s_c726n_arm) {                                 /* one game frame after the staging: the cave may run */
        s_c726n_arm = 0; psx_mod_write_word(s_c726n_blk, 1u);
        c726n_hold(); return;
    }
    if (psx_mod_read_word(s_c726n_blk) != 0u) { c726n_hold(); return; }   /* the last job not taken yet */
    int dest = s_c701g_glide ? (s_c701g_dir ? s_c701g_stop - 1 : s_c701g_stop + 1) : s_c701g_stop;
    int lo = dest - 2, n = s_c701g_n;
    if (lo > n - C726N_K) lo = n - C726N_K;
    if (lo < 0) lo = 0;
    int want[C726N_K], nw = 0;
    for (int q = lo; q < lo + C726N_K && q < n; q++) want[nw++] = q;
    for (int a = 0; a < nw; a++) for (int b = a + 1; b < nw; b++) if (c726n_need(want[b]) < c726n_need(want[a])) { int t = want[a]; want[a] = want[b]; want[b] = t; }
    memset(&s_c726n_job, 0, sizeof s_c726n_job);
    int did = 0;
    for (int a = 0; a < nw; a++) {
        int w = want[a], have = 0;
        for (int j = 0; j < C726N_K; j++) if (s_c726n_res[j] == w) have = 1;
        if (have || !c726n_safe(w)) continue;
        int best = -1, bneed = -1;
        for (int j = 0; j < C726N_K; j++) {
            int r = s_c726n_res[j], inw = 0;
            for (int b = 0; b < nw; b++) if (want[b] == r) inw = 1;
            if (inw || !c726n_safe(r)) continue;
            int nd = r < 0 ? 100000 : c726n_need(r);
            if (nd > bneed) { bneed = nd; best = j; }
        }
        if (best < 0) continue;
        if (!best) c701g_load_car(w);                  /* car 0: the selected pack follows (COSR / WHEL rows, #259) */
        if (!c726n_stage(best, w)) continue;
        fprintf(stdout, "driver.chicago: C726N slot %d (car %d) <- stop %d '%s' (was %d; fc %u, %s %d, view %03x)\n", best, s_c726n_car[best], w,
                c701_name(s_c701g_map, s_c701g_pool[w]), s_c726n_res[best], (unsigned)psx_mod_read_word(0x800970D8u),
                s_c701g_glide ? "glide frame" : "rest at", s_c701g_glide ? s_c726n_gi : s_c701g_stop, (unsigned)c726n_future(0));
        s_c726n_res[best] = w; did++; s_c726n_reloads++;
    }
    if (did) c726n_commit();
    { static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C701_LOG"); lg = e && *e == '1'; }
      if (lg && (s_c701g_glide || (s_c701g_frames % 20) == 1))
          fprintf(stdout, "driver.chicago: C726N f%d fc %u stop %d glide %d gi %d res %d %d %d %d view %03x\n", s_c701g_frames,
                  (unsigned)psx_mod_read_word(0x800970D8u), s_c701g_stop, s_c701g_glide, s_c726n_gi, s_c726n_res[0], s_c726n_res[1],
                  s_c726n_res[2], s_c726n_res[3], (unsigned)c726n_future(0)); }
    c726n_hold();
    { static int lg = -1; static uint32_t last[7]; if (lg < 0) { const char* e = getenv("CHI_C726N_DIAG"); lg = e && *e == '1'; }
      if (lg) for (int c = 0; c < 7; c++) {          /* test log: damage words of cars 0..6 (car_data +0x114..+0x128, +0x17C) */
          uint32_t cd = 0x8009B0A4u + 0x18Cu * (uint32_t)c, h = psx_mod_read_half(cd + 0x17Cu);
          for (int k = 0; k < 6; k++) h = h * 31u + psx_mod_read_word(cd + 0x114u + 4u * (uint32_t)k);
          if (h != last[c]) {
              last[c] = h;
              fprintf(stdout, "driver.chicago: C726N diag fc %u car %d dmg %d %d %d %d %d %d / %d pos %d %d %d\n", (unsigned)psx_mod_read_word(0x800970D8u), c,
                      (int)psx_mod_read_word(cd + 0x114u), (int)psx_mod_read_word(cd + 0x118u), (int)psx_mod_read_word(cd + 0x11Cu), (int)psx_mod_read_word(cd + 0x120u),
                      (int)psx_mod_read_word(cd + 0x124u), (int)psx_mod_read_word(cd + 0x128u), (int)(int16_t)psx_mod_read_half(cd + 0x17Cu),
                      (int)psx_mod_read_word(cd + 0x18u), (int)psx_mod_read_word(cd + 0x1Cu), (int)psx_mod_read_word(cd + 0x20u));
          }
      } }
}
