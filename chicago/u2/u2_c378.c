/* C378 (Infrastructure #121, 12.11.; runtime CHI_C378, default OFF; package CHI_U2_CUTPED=1): the pedestrians of Driver 2's
 * played in-game cutscenes (#99 C317 left the type-2 streams unplayed: Tanner walking in M6 / M7 / M9 / M38 / M37, the
 * contacts of M2 / M9 / M18 / M21 / M23 / M25 / M33 ...).
 * Driver 2 (REDRIVER2 cutscene.c TriggerInGameCutsceneSystem: a type-2 stream = InitPlayer -> a pedestrian driven by the
 * stream's pad records through pedest.c; DestroyCivPedestrians at the start; pedest.c DrawAllPedestrians: TANNER_MODEL ->
 * DrawTanner, OTHER_MODEL (Jericho's head / torso / arms on Tanner's skeleton) -> DrawCharacter, OTHER_SPRITE / CIVILIAN ->
 * the sprite characters (DrawCharacter / DrawCiv)).
 * Ours = the recorded channel (#103 C328C's way): REDRIVER2 played every cutscene of the player's Driver 2 data and wrote every
 * live pedestrian per cutscene frame (devtools/u2/cutpeds.py -> package asset u2_cutped_<m>_<cut>.bin, disc-derived). Per drawn
 * cutscene frame (u2_hud_entry = the ped drawer's entry):
 *   - the stream that is the on-foot player (flags & 4, TANNER_MODEL): C204's Tanner takes the pose (chi_c204_u2_cut_pose:
 *     position, dir, action = motion lump, frame1) -> after the cutscene he stands where Driver 2 leaves him;
 *   - every other TANNER_MODEL / OTHER_MODEL character: a C204 puppet (Tanner's 3D skeleton + D2 motion); OTHER_MODEL =
 *     Jericho with his own JERI_* parts + textures (TPK chunks JERI / JTEX from the player's Havana level, tanner_asset.py);
 *   - OTHER_SPRITE / CIVILIAN: Driver 1's pedestrian list (the ancestor of DrawCiv; Driver 2's pallet in the palette nibble
 *     +0x55, Driver 1 walk / run / idle / dive motions for Driver 2's actions) - C328C's mapping; Driver 1's own walkers are
 *     out of the list while the cutscene plays (DestroyCivPedestrians) and come back after it.
 *   - padId 0 (the player himself standing, not a stream) is not touched.
 * Host-only (M8): the asset + the writes; the PS1 path is Driver 2's own ped streams (pedest.c on the pad records). */
#include "../c204/tanner.h"
int chi_c204_u2_cut_pose(int32_t x, int32_t z, int32_t dir, int action, int frame);   /* c204_plugin.c (C378) */
int chi_c204_u2_puppets(const C204Tanner* p, int n);
int32_t chi_c204_ground(int32_t x, int32_t y, int32_t z);

static int c378_jeri_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C378_JERI"); v = !(e && *e == '0'); } return v; }   /* default ON since #121's window 12.11. */
static int c378_pal_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C378_PAL"); v = !(e && *e == '0'); } return v; }   /* default ON since #121's window 12.11. */
static int c394_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C394"); v = !(e && *e == '0'); } return v; }   /* C394 (#121): default ON since #121's window 13.11. (=0 off) */
static int c378_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C378"); v = !(e && *e == '0'); }   /* (default ON since #121's window 12.11.; =0 off) */ return v; }
static struct {
    int mission, sub, tried; uint8_t* b; long n; int nf; uint32_t* fo; int maxfr[16];
    int active;                       /* Driver 1's ped list holds our records (cleared after the cutscene) */
    int foff;                         /* our cutscene frame -> REDRIVER2's CutsceneFrameCnt (CHI_C378_OFF, default 0) */
} s_c378 = { -1, -1 };
#define C378_REC 24
#define C378_PEDS 0x800BFA7Cu           /* Driver 1's 20 pedestrian records (0x58 B) */
#define C378_PEDSZ 0x58u
#define C378_PEDN 0x800976C0u           /* records in use */
#define C378_PEDORD 0x800C0340u         /* slot order: the first PEDN are live */

static int c378_load(int mission, int sub) {
    if (s_c378.mission == mission && s_c378.sub == sub && s_c378.tried) return s_c378.b != NULL;
    free(s_c378.b); free(s_c378.fo); s_c378.b = NULL; s_c378.fo = NULL; s_c378.nf = 0;
    memset(s_c378.maxfr, 0, sizeof s_c378.maxfr);
    s_c378.mission = mission; s_c378.sub = sub; s_c378.tried = 1;
    { const char* e = getenv("CHI_C378_OFF"); s_c378.foff = e && *e ? atoi(e) : 0; }
    char nm[40]; snprintf(nm, sizeof nm, "u2_cutped_%d_%d.bin", mission, sub);
    long n = 0; uint8_t* b = u2_file(nm, &n);
    if (!b || n < 20 || memcmp(b, "U2CP", 4) || u2w_le32(b + 4) != 1) { free(b); return 0; }
    int nf = (int)u2w_le32(b + 16);
    if (nf < 1 || nf > 20000) { free(b); return 0; }
    uint32_t* fo = (uint32_t*)calloc((size_t)nf + 1u, sizeof(uint32_t));
    if (!fo) { free(b); return 0; }
    long q = 20;
    for (int f = 1; f <= nf && q < n; f++) {
        int c = b[q];
        if (q + 1 + (long)c * C378_REC > n) break;
        fo[f] = (uint32_t)q;
        for (int i = 0; i < c; i++) {
            const uint8_t* r = b + q + 1 + C378_REC * i;
            int a = r[1] & 15;
            if (r[2] > s_c378.maxfr[a]) s_c378.maxfr[a] = r[2];
        }
        q += 1 + (long)c * C378_REC;
    }
    s_c378.b = b; s_c378.n = n; s_c378.nf = nf; s_c378.fo = fo;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C378 cutscene %d peds: %s, %d frames\n", sub, nm, nf);
    return 1;
}

/* C378 sprite characters' colours: Driver 2's pedestrian palette variants (civ_clut[0][tex][1..5], texture.c ProcessPalletLump)
 * for CHEST1 / ARM1 / JEANS1 (texels + base CLUT identical in both games; the converter keeps Driver 1's variants, which differ).
 * While a cutscene's walkers are drawn (Driver 1's own walkers are out of the list), the CLUT rows of Driver 1's variants 1..4
 * (table 0x800BEC50: texture x 0x14 + variant x 4 = CLUT id; rows found by their Driver 1 colours, u2_pedpal.bin) hold Driver 2's
 * variants (5 -> the row of 4 with Driver 2's 5 when a character asks for it); the originals come back after the cutscene. */
uint16_t gpu_vram_peek(int x, int y);
uint16_t* gpu_get_vram_ptr(void);
void gpu_vram_dirty_mark_rows(uint32_t y0, uint32_t h);
void gr_vram_transfer_in(int x, int y, int w, int h, const uint16_t* data);
static struct { uint8_t* b; long n; int tried, nt; int nrow; int16_t rx[24], ry[24], rk[24], rv[24]; uint16_t save[24][16]; int swapped, five; } s_pp;
static void pp_row_write(int x, int y, const uint16_t* c) {
    uint16_t* v = gpu_get_vram_ptr();
    if (!v || x < 0 || y < 0 || x + 16 > 1024 || y >= 512) return;
    memcpy(v + (size_t)y * 1024u + (size_t)x, c, 32);
    gpu_vram_dirty_mark_rows((uint32_t)y, 1u);
    gr_vram_transfer_in(x, y, 16, 1, c);
}
static const uint8_t* pp_pal(int k, int d2, int v) {     /* texture k: Driver 1 variant v (1..4) / Driver 2 variant v (1..5) */
    return s_pp.b + 12 + (long)k * (8 + 32 * 10) + 8 + 32 * (d2 ? 4 + v : v);
}
static void pp_swap(int need5) {
    if (!s_pp.tried) {
        s_pp.tried = 1; s_pp.b = u2_file("u2_pedpal.bin", &s_pp.n);
        if (s_pp.b && (s_pp.n < 12 || memcmp(s_pp.b, "U2PP", 4) || u2w_le32(s_pp.b + 4) != 1)) { free(s_pp.b); s_pp.b = NULL; }
        if (s_pp.b) { s_pp.nt = (int)u2w_le32(s_pp.b + 8); if (12 + (long)s_pp.nt * (8 + 320) > s_pp.n) { free(s_pp.b); s_pp.b = NULL; } }
    }
    if (!s_pp.b || s_pp.swapped) return;
    s_pp.nrow = 0;
    for (int t = 0; t < 64 && s_pp.nrow < 24; t++)
        for (int v = 1; v <= 4 && s_pp.nrow < 24; v++) {
            uint32_t id = psx_mod_read_word(0x800BEC50u + 0x14u * (uint32_t)t + 4u * (uint32_t)v) & 0xFFFFu;
            if (!id) continue;
            int x = (int)(id & 63u) << 4, y = (int)(id >> 6);
            if (y >= 512) continue;
            uint16_t row[16];
            for (int i = 0; i < 16; i++) row[i] = gpu_vram_peek(x + i, y);
            for (int k = 0; k < s_pp.nt; k++) {
                const uint8_t* d1 = pp_pal(k, 0, v);
                int same = 1, zero = 1;
                for (int i = 0; i < 16; i++) { uint16_t c = (uint16_t)(d1[2 * i] | d1[2 * i + 1] << 8); if (c) zero = 0; if (c != row[i]) same = 0; }
                if (!same || zero) continue;
                s_pp.rx[s_pp.nrow] = (int16_t)x; s_pp.ry[s_pp.nrow] = (int16_t)y; s_pp.rk[s_pp.nrow] = (int16_t)k; s_pp.rv[s_pp.nrow] = (int16_t)v;
                memcpy(s_pp.save[s_pp.nrow], row, 32);
                s_pp.nrow++;
                break;
            }
        }
    for (int r = 0; r < s_pp.nrow; r++) {
        int v = s_pp.rv[r] == 4 && need5 ? 5 : s_pp.rv[r];
        const uint8_t* d2 = pp_pal(s_pp.rk[r], 1, v);
        uint16_t c[16];
        for (int i = 0; i < 16; i++) c[i] = (uint16_t)(d2[2 * i] | d2[2 * i + 1] << 8);
        pp_row_write(s_pp.rx[r], s_pp.ry[r], c);
    }
    s_pp.swapped = 1; s_pp.five = need5;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C378 Driver 2 pedestrian palettes in %d Driver 1 CLUT rows%s\n", s_pp.nrow, need5 ? " (5 in 4's row)" : "");
}
static void pp_restore(void) {
    if (!s_pp.swapped) return;
    for (int r = 0; r < s_pp.nrow; r++) pp_row_write(s_pp.rx[r], s_pp.ry[r], s_pp.save[r]);
    s_pp.swapped = 0;
}


/* C394 (#121, CHI_C394): Driver 1's ped list stays consistent. Records another plugin holds live (C204: +0x56 = 7, the on-foot
 * Tanner stand-in / the pulled-out driver) keep their slot and are counted first; the cutscene walkers take the other slots
 * (+0x42 = own slot, the index Driver 1's ping-out pushes back on the free list). Before, the whole list was rewritten (count =
 * walkers, C204's slot unflagged + uncounted): C204 re-flagged it, Driver 1 pinged it out every frame, the count ran negative
 * and the free-list pushes overwrote memory below 0x800C0340 (M33 mid hang, C394). */
static int c394_keep(uint8_t* keep) {
    int n = 0;
    for (uint32_t s = 0; s < 20u; s++) {
        uint32_t p = C378_PEDS + C378_PEDSZ * s;
        keep[s] = (psx_mod_read_word(p + 0x3Cu) & 0x10u) && psx_mod_read_byte(p + 0x56u) == 7u;
        n += keep[s];
    }
    return n;
}
static void c394_list(const uint8_t* keep, const uint8_t* walk) {   /* order: kept, walkers, free; count = kept + walkers */
    uint32_t k = 0;
    for (uint32_t s = 0; s < 20u; s++) if (keep[s]) psx_mod_write_word(C378_PEDORD + 4u * k++, s);
    for (uint32_t s = 0; s < 20u; s++) if (!keep[s] && walk[s]) psx_mod_write_word(C378_PEDORD + 4u * k++, s);
    uint32_t used = k;
    for (uint32_t s = 0; s < 20u; s++) if (!keep[s] && !walk[s]) {
        psx_mod_write_word(C378_PEDS + C378_PEDSZ * s + 0x3Cu, 0);
        psx_mod_write_word(C378_PEDORD + 4u * k++, s);
    }
    psx_mod_write_word(C378_PEDN, used);
}
/* after the cutscene: Driver 1's ped list back to Driver 1 (its spawner refills it) */
static void c378_clear(void) {
    pp_restore();
    if (!s_c378.active) return;
    if (c394_on()) { uint8_t keep[20], walk[20] = { 0 }; c394_keep(keep); c394_list(keep, walk); }
    else {
    for (uint32_t s = 0; s < 20u; s++) psx_mod_write_word(C378_PEDS + C378_PEDSZ * s + 0x3Cu, 0);
    for (uint32_t s = 0; s < 20u; s++) psx_mod_write_word(C378_PEDORD + 4u * s, s);
    psx_mod_write_word(C378_PEDN, 0);
    }
    s_c378.active = 0;
    chi_c204_u2_puppets(NULL, 0);
}

/* one drawn frame of a played cutscene (u2_hud_entry) */
static void c378_draw(void) {
    if (!c378_on()) return;
    if (!u2_cutplay_on() || s_u2.kp_state != 2) { c378_clear(); return; }
    if (!c378_load((int)s_u2.mission, s_u2.kp_sub)) return;
    int f = s_u2.kp_frame + s_c378.foff;
    if (f < 1) f = 1;
    if (f > s_c378.nf) f = s_c378.nf;
    if (!s_c378.fo[f]) return;
    const uint8_t* fr = s_c378.b + s_c378.fo[f];
    int cnt = fr[0], nwalk = 0, npup = 0, need5 = 0;
    C204Tanner pup[4];
    uint8_t keep[20] = { 0 }, walk[20] = { 0 }; int nslot = 0;   /* C394: the walkers' slots */
    if (c394_on()) c394_keep(keep);
    static const uint8_t k_d1m[16] = { 0, 2, 3, 3, 3, 3, 3, 3, 0, 2, 1, 3, 3, 3, 3, 3 };   /* Driver 2 action -> Driver 1 motion (C328C's;
                                                                                        * a cutscene character's BACK = standing: idle) */
    for (int i = 0; i < cnt; i++) {
        const uint8_t* r = fr + 1 + C378_REC * i;
        int ptype = r[0], act = r[1], f1 = r[2], pal = r[3], pad = (int8_t)r[4];
        int32_t x = u2w_le32(r + 8), y = u2w_le32(r + 12), z = u2w_le32(r + 16);
        int dir = (int16_t)u2w_le16(r + 20) & 4095;
        if (pad == 0) continue;                                /* the player standing (not a stream): C204's own Tanner */
        int k = -pad - 1;                                      /* stream index (player id = CutsceneStreamIndex + k) */
        int32_t x1 = u2_to_d1(x, 0), z1 = u2_to_d1(z, 1);
        int player = ptype == 0 && k >= 0 && k < KP_MAXS && (s_kp.flags[k] & 4) && chi_c204_u2_foot();
        if (player) { chi_c204_u2_cut_pose(x1, z1, dir, act, f1); continue; }
        if (ptype == 0 && k >= 0 && k < KP_MAXS && (s_kp.flags[k] & 4) && s_u2.frame < 5) continue;   /* (the on-foot start comes at core frame 2) */
        if (ptype <= 1) {                                      /* TANNER_MODEL / OTHER_MODEL: Tanner's 3D skeleton */
            if (npup >= 4) continue;
            C204Tanner* t = &pup[npup++];
            memset(t, 0, sizeof *t);
            int32_t yg = -(int32_t)(((int64_t)y * s_d2sf_scale) >> 16);
            int32_t g = chi_c204_ground(x1, yg, z1);
            t->x = x1; t->z = z1; t->y = (g == (int32_t)0x80000000 ? yg - 172 : g) + 172;
            t->dir = (int16_t)dir; t->action = (uint8_t)act; t->frame = (uint8_t)f1; t->on_foot = 1;
            t->car = -1; t->enter_car = -1;
            if (ptype == 1 && c378_jeri_on()) t->flags |= 0x40;   /* OTHER_MODEL = Jericho: C204 swaps in his JERI_* parts */
            continue;
        }
        if (nwalk >= 20) continue;                             /* OTHER_SPRITE / CIVILIAN: a Driver 1 walker */
        if (c394_on()) { while (nslot < 20 && keep[nslot]) nslot++; if (nslot >= 20) continue; }
        int slot = c394_on() ? nslot++ : nwalk;
        uint32_t p = C378_PEDS + C378_PEDSZ * (uint32_t)slot;
        int mo = k_d1m[act & 15];
        uint32_t mp = psx_mod_read_word(0x800C015Cu + 4u * (uint32_t)mo), mk = mp | 0x80000000u;
        int nfr = (mk >> 24) == 0x80u ? psx_mod_read_byte(mk) : 0;
        int mx = s_c378.maxfr[act & 15] > 0 ? s_c378.maxfr[act & 15] : 1;
        int fw = nfr > 1 ? f1 * (2 * nfr - 2) / mx : 0;
        if (fw > 2 * nfr - 2) fw = 2 * nfr - 2;
        if (fw < 0) fw = 0;
        for (uint32_t o = 0; o < C378_PEDSZ; o += 4u) psx_mod_write_word(p + o, 0);
        psx_mod_write_word(p + 0u, (uint32_t)x1);
        int32_t wy = (int32_t)(((int64_t)y * s_d2sf_scale) >> 16) + 172;   /* (C328C's walker y) */
        if (y > 1000) {                                        /* (a recording made out of context: the ped had no ground, y 1918) */
            int32_t g = chi_c204_ground(x1, 0, z1);
            wy = g == (int32_t)0x80000000 ? 0 : -g;
        }
        psx_mod_write_word(p + 4u, (uint32_t)wy);
        psx_mod_write_word(p + 8u, (uint32_t)z1);
        psx_mod_write_half(p + 0x1Au, (uint16_t)dir);
        psx_mod_write_word(p + 0x38u, 0x0008B8F8u);
        psx_mod_write_word(p + 0x3Cu, 0x10u);
        if (c394_on()) { psx_mod_write_half(p + 0x42u, (uint16_t)slot); walk[slot] = 1; }
        psx_mod_write_byte(p + 0x48u, (uint8_t)fw);
        psx_mod_write_word(p + 0x4Cu, mp);
        {   int lo = pal & 15, hi = pal >> 4;                   /* (Driver 1 has variant rows 1..4: Driver 2's 5 goes into 4's row) */
            if (lo == 5 || hi == 5) need5 = 1;
            if (lo > 4) lo = 4;
            if (hi > 4) hi = 4;
            psx_mod_write_byte(p + 0x55u, (uint8_t)(hi << 4 | lo)); }
        nwalk++;
    }
    if (nwalk && c378_pal_on()) { if (s_pp.swapped && s_pp.five != need5) pp_restore(); pp_swap(need5); }   /* the sprite characters' colours */
    if (c394_on()) c394_list(keep, walk);
    else {
    for (int s = nwalk; s < 20; s++) psx_mod_write_word(C378_PEDS + C378_PEDSZ * (uint32_t)s + 0x3Cu, 0);
    for (int s = 0; s < 20; s++) psx_mod_write_word(C378_PEDORD + 4u * (uint32_t)s, (uint32_t)s);
    psx_mod_write_word(C378_PEDN, (uint32_t)nwalk);
    }
    s_c378.active = 1;
    chi_c204_u2_puppets(pup, npup);
    {   static int logged = -1;
        if (u2_log() && logged != f / 60) { logged = f / 60;
            fprintf(stdout, "driver.chicago: U2 C378 f%d: %d recorded peds, %d walkers, %d 3D characters\n", f, cnt, nwalk, npup); }
    }
}
