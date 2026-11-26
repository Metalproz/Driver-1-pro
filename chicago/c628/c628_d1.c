/* C628 round 2 (#205, 23.11.; Strategy: 'must work in every map'): the bus in the Driver 1 cities (included by c628_buses.c).
 * Driver 1's levels have no bus / truck (audit) and no special slot. While the cheat is on in Miami / San Francisco / New York / LA
 * (Driver 1's own maps) Havana's GM bus (Driver 2 model 10; its 2CPS entry needs no texture outside its slot, unlike Chicago's school
 * bus: page 9 entry 1) becomes resident model 5 the way C42 r3 (c) loads a special in a Driver 2 city:
 *  - models: assets/havana/specials_<day|night>.bin entry 10 (clean / damage / low) -> guest memory (pointers relocated);
 *    textured polygons of the slot (page 8, entries base..base+n) -> page C628_PAGE (127, unused by every Driver 1 level: <= 82
 *    pages), entries 0..n-1; v rows 128..255 -> 48..159 (x 7/8, see VRAM).
 *  - VRAM (survey devtest/infra205/res_vram.txt + r2/vfree.py: Miami / SF / LA / NY day + night, 6 samples each): tpage 31 (x 960,
 *    y 256) rows 304..415 are zero in every sample (its content sits in rows 256..303 and 416..502) -> the 256 x 128 slot block
 *    scaled to 256 x 112 (every 8th row dropped) at (960, 304); its CLUTs at (0..319, 502) (zero in every sample; rows 500..503 x 0..319 under the frame buffers).
 *    Both are checked zero before the upload (else no bus this level, log) and re-checked every 64 frames (re-upload if VRAM was
 *    reset, give up if the game wrote there). The page / CLUT table entries 0x80086F30[127] / 0x80087030[127 * 32 + j] point at
 *    them, so the group builder (spc_build_group) and the far draw resolve the bus's textures like any level page.
 *  - cosmetics row 5, zone rows (AI verts / polys pointers 0x800973E0 / 0x800973D0 -> a block with Driver 1's rows 1..3, row 4 =
 *    row 3, row 5 = the bus), the special's box / twist / nose words (SPBX..SPLB as specials_vblank), group 5 (spc_build_group into
 *    its own 240-entry buffer), wheel size (DrawCarWheels hook), palette 0 + the C162 spawn lift for model-5 cars, and Driver 1's
 *    AI damage texture shift (+128 u at level 1 = outside the bus's textures) cleared for model-5 cars after the physics.
 *  - Everything is saved and restored when the cheat / level ends: with the cheat off nothing here runs (classic bit-exact).
 * Loads at the first frame of a Driver 1 level with the cheat on (Driver 1's cheats are set in the menu, before a level).
 * Host-only (M8: a guest loader + a free VRAM spot in the PS1 layout; the bus asset is Driver 2 disc data from the package). */
#define C628_PAGE    127u
#define C628_VX      960
#define C628_VY      304
#define C628_VH      112
#define C628_NCL     20u
#ifndef C628_CLX
#define C628_CLX     0
#define C628_CLY     502
#endif
static uint8_t* s_c628_a[2]; static uint32_t s_c628_an[2]; static int s_c628_tried[2];
static int s_c628_d1;                                    /* 1 = the bus is loaded in this Driver 1 level */
static int s_c628_fail;                                  /* 1 = not possible in this level (VRAM taken / asset missing) */
static int s_c628_tab;                                   /* the SPAWN override is live: latched at a fixed game-frame point */
static uint32_t s_c628_mem, s_c628_grp, s_c628_zone, s_c628_wheel, s_c628_n, s_c628_lastfc;
static uint32_t s_c628_save_cos[25], s_c628_save_zv, s_c628_save_zp, s_c628_save_tp, s_c628_save_cl[C628_NCL];
static uint16_t s_c628_px[64 * C628_VH]; static uint16_t s_c628_cl[C628_NCL][16];
static int c628_d1_city(void) {
    if (chicago_active() || !s_slot_enabled) return 0;
    uint32_t c = psx_mod_read_word(CITY_WORD);
    return c == 0u || c == 1u || c == 5u || (c == 3u && s_virtual == V_LA);   /* Miami 0, SF 1, NY 5, LA 3 (own slot); 2 = Interview */
}
int chi_c628_d1_bus(void) { return s_c628_d1 && !s_c628_fail && s_c628_tab; }   /* the bus is model 5 in this Driver 1 level */
static const uint8_t* c628_asset(uint32_t* n) {
    int t = psx_mod_read_word(0x80096850u) == 1u ? 1 : 0;   /* Driver 1's night flag */
    if (!s_c628_a[t] && !s_c628_tried[t]) {
        s_c628_tried[t] = 1;
        char path[160];
        snprintf(path, sizeof path, "%shavana/specials_%s.bin", ASSET_ROOT, t ? "night" : "day");
        FILE* g = fopen(path, "rb");
        if (g) {
            fseek(g, 0, SEEK_END); long sz = ftell(g); fseek(g, 0, SEEK_SET);
            if (sz > 60 && sz < (8 << 20) && (s_c628_a[t] = (uint8_t*)malloc((size_t)sz)) != NULL)
                s_c628_an[t] = (uint32_t)fread(s_c628_a[t], 1, (size_t)sz, g);
            fclose(g);
        }
        fprintf(stdout, "driver.chicago: C628 Driver 1 bus asset %s: %u bytes\n", path, (unsigned)s_c628_an[t]);
    }
    *n = s_c628_an[t];
    return s_c628_a[t];
}
static int c628_vram_zero(int x, int y, int w, int h) {
    for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) if (gpu_vram_peek(x + c, y + r)) return 0;
    return 1;
}
static void c628_remap(uint8_t* m, uint32_t size, uint32_t page, uint32_t base, uint32_t n) {   /* slot polygons -> C628_PAGE */
    static const uint8_t ps[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24 };
    uint32_t q, np = (uint32_t)m[0xE] | ((uint32_t)m[0xF] << 8);
    memcpy(&q, m + 0x14, 4);
    for (uint32_t i = 0; i < np && q + 4u <= size; i++) {
        uint32_t t = m[q] & 31u, sz = ps[t] ? ps[t] : 4u;
        if (t >= 0x14u && t <= 0x17u && q + sz <= size) {
            uint32_t tex = (uint32_t)m[q + 2] | ((uint32_t)m[q + 3] << 8);
            if (m[q + 1] == page && tex >= base && tex < base + n) {
                m[q + 1] = (uint8_t)C628_PAGE; m[q + 2] = (uint8_t)(tex - base); m[q + 3] = 0;
                uint32_t uo = t <= 0x15u ? 8u : 12u, k = (t & 1u) ? 4u : 3u;
                for (uint32_t j = 0; j < k; j++) {
                    uint32_t v = m[q + uo + 2u * j + 1u];
                    v = (uint32_t)(C628_VY - 256) + (v >= 128u ? ((v - 128u) * 7u) / 8u : 0u);
                    m[q + uo + 2u * j + 1u] = (uint8_t)v;
                }
            }
        }
        q += sz;
    }
}
static int c628_upload(int check) {
    if (check) {
        if (!vram_matches(C628_VX, C628_VY, 64, C628_VH, s_c628_px)) return 0;
        for (uint32_t j = 0; j < s_c628_n; j++) if (!vram_matches(C628_CLX + 16 * (int)j, C628_CLY, 16, 1, s_c628_cl[j])) return 0;
        return 1;
    }
    vram_put(C628_VX, C628_VY, 64, C628_VH, s_c628_px);
    for (uint32_t j = 0; j < s_c628_n; j++) vram_put(C628_CLX + 16 * (int)j, C628_CLY, 16, 1, s_c628_cl[j]);
    return 1;
}
/* C636 (#208, user probe 58: 'ALL BUSES does not work at all in a Driver 1 map'): the spot had to read ZERO before the upload, but
 * the intro FMV (Mods 'Skip Intro' off = the user's setup; runner boot with it: texel (961, 384) set from the boot on) and earlier
 * levels / screens that drew there leave texels that no Driver 1 map ever draws or clears (#205's survey: rows 304..415 of the
 * (960, 256) tpage and the CLUT row (0..319, 502) are never written by a Driver 1 map, 48 samples) -> 'not free' in every level of
 * the session = no bus. CHI_C636=1 (runtime, default OFF): in a Driver 1 map the spot counts as free whatever stale texels it
 * holds (logged, overwritten); the 64-frame check still stops new buses if the game writes there during the level. */
static int c636_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C636"); v = e && *e == '1'; } return v; }
static int c628_region_free_x(int load) {
    if (load && c636_on()) {
        int n = 0;
        for (int r = 0; r < C628_VH; r++) for (int c = 0; c < 64; c++) n += gpu_vram_peek(C628_VX + c, C628_VY + r) != 0;
        for (int c = 0; c < 16 * (int)C628_NCL; c++) n += gpu_vram_peek(C628_CLX + c, C628_CLY) != 0;
        if (n) fprintf(stdout, "driver.chicago: C636 bus VRAM spot held %d stale texels (no level data there): overwritten\n", n);
        static uint16_t z[16 * C628_NCL];
        vram_put(C628_CLX, C628_CLY, 16 * (int)C628_NCL, 1, z);   /* unused CLUT positions zero (the upload writes ours) */
        return 1;
    }
    return c628_vram_zero(C628_VX, C628_VY, 64, C628_VH) && c628_vram_zero(C628_CLX, C628_CLY, 16 * (int)C628_NCL, 1);
}
static int c628_region_free(void) { return c628_region_free_x(0); }   /* in-level re-checks: zero = VRAM reset, else the game wrote */
static void c628_d1_unload(const char* why) {
    if (!s_c628_d1) return;
    psx_mod_write_word(0x800A1AC4u, 0u); psx_mod_write_word(0x800A11E0u + 20u, 0u); psx_mod_write_word(0x800A11F8u + 20u, 0u);
    for (uint32_t f = 0; f < 0x3Cu; f += 4u) psx_mod_write_word(SPC_STRUCT + f, 0u);
    for (uint32_t i = 0; i < 25u; i++) psx_mod_write_word(0x800A0E20u + 500u + 4u * i, s_c628_save_cos[i]);
    psx_mod_write_word(0x800973E0u, s_c628_save_zv); psx_mod_write_word(0x800973D0u, s_c628_save_zp);
    psx_mod_write_half(0x80086F30u + 2u * C628_PAGE, (uint16_t)s_c628_save_tp);
    for (uint32_t j = 0; j < C628_NCL; j++) psx_mod_write_half(0x80087030u + 2u * (C628_PAGE * 32u + j), (uint16_t)s_c628_save_cl[j]);
    static const uint32_t bw[5] = { 0x800933ACu, 0x800933B0u, 0x800933B4u, 0x800933BCu, 0x800933C0u };
    for (int i = 0; i < 5; i++) psx_mod_write_word(bw[i], 0u);
    if (!s_c628_fail && c628_upload(1)) {                /* our bus pixels still there: back to the zeros we found */
        static uint16_t z[64 * C628_VH];
        vram_put(C628_VX, C628_VY, 64, C628_VH, z);
        vram_put(C628_CLX, C628_CLY, 16 * (int)C628_NCL, 1, z);
    }
    s_c628_d1 = 0;
    fprintf(stdout, "driver.chicago: C628 Driver 1 bus unloaded (%s)\n", why);
}
static void c628_d1_load(void) {
    uint32_t an; const uint8_t* a = c628_asset(&an);
    if (!a) { s_c628_fail = 1; return; }
    int32_t box0[2] = { s_spc_box[0], s_spc_box[1] }, slot0[8]; const uint8_t* blk0 = s_spc_blk;
    memcpy(slot0, s_spc_slot, sizeof slot0);
    uint32_t mask, sizes[3]; int32_t wheel; const uint8_t *parts[3], *cosr, *zones;
    int ok = spc_entry(a, an, 10u, &mask, parts, sizes, &wheel, &cosr, &zones);
    int32_t slot[8], box[2] = { s_spc_box[0], s_spc_box[1] }; const uint8_t* blk = s_spc_blk;
    memcpy(slot, s_spc_slot, sizeof slot);
    s_spc_box[0] = box0[0]; s_spc_box[1] = box0[1]; s_spc_blk = blk0; memcpy(s_spc_slot, slot0, sizeof slot0);
    if (!ok || !blk || slot[4] != 256 || slot[5] != 128 || slot[3] != 128 || slot[6] <= 0 || (uint32_t)slot[6] > C628_NCL
        || sizes[0] < 0x24u || sizes[0] + sizes[1] + sizes[2] > 20000u) {
        fprintf(stdout, "driver.chicago: C628 Driver 1 bus: asset entry unusable (ok %d)\n", ok); s_c628_fail = 1; return;
    }
    if (!c628_region_free_x(1)) {
        fprintf(stdout, "driver.chicago: C628 Driver 1 bus: VRAM spot (%d, %d) / CLUT row not free in this level - no bus\n", C628_VX, C628_VY);
        s_c628_fail = 1; return;
    }
    if (!s_c628_mem) s_c628_mem = psx_mod_alloc_guest_memory(20480u, 16u);
    if (!s_c628_grp) s_c628_grp = psx_mod_alloc_guest_memory(24u * SPC_BUF_MAX, 16u);
    if (!s_c628_zone) s_c628_zone = psx_mod_alloc_guest_memory(3600u, 16u);
    if (!s_c628_mem || !s_c628_grp || !s_c628_zone) { s_c628_fail = 1; return; }
    s_c628_n = (uint32_t)slot[6];
    for (uint32_t r = 0; r < C628_VH; r++) {                  /* 128 slot rows -> 112: dest row r takes source row ceil(r * 8 / 7) */
        uint32_t s = (r * 8u + 6u) / 7u; if (s > 127u) s = 127u;
        memcpy(s_c628_px + 64u * r, blk + 128u * s, 128u);
    }
    for (uint32_t j = 0; j < s_c628_n; j++) memcpy(s_c628_cl[j], blk + 256u * 128u / 2u + 32u * j, 32u);
    c628_upload(0);
    /* page / CLUT table entries for C628_PAGE (a 4-bit tpage like the level's page 0, at x 960 y 256) */
    s_c628_save_tp = psx_mod_read_half(0x80086F30u + 2u * C628_PAGE);
    uint32_t tp = (psx_mod_read_half(0x80086F30u) & ~0x1Fu) | (uint32_t)(C628_VX / 64) | (uint32_t)((C628_VY / 256) << 4);
    psx_mod_write_half(0x80086F30u + 2u * C628_PAGE, (uint16_t)tp);
    for (uint32_t j = 0; j < C628_NCL; j++) {
        s_c628_save_cl[j] = psx_mod_read_half(0x80087030u + 2u * (C628_PAGE * 32u + j));
        uint32_t cw = j < s_c628_n ? ((uint32_t)C628_CLY << 6) | (uint32_t)((C628_CLX + 16 * (int)j) >> 4) : 0u;
        psx_mod_write_half(0x80087030u + 2u * (C628_PAGE * 32u + j), (uint16_t)cw);
    }
    /* models: clean (remapped) / damage (vertices) / low (remapped), consecutive like the C42 special block */
    static uint8_t tmp[20480];
    uint32_t mc = s_c628_mem, md = mc + ((sizes[0] + 3u) & ~3u), ml = md + ((sizes[1] + 3u) & ~3u);
    memcpy(tmp, parts[0], sizes[0]); c628_remap(tmp, sizes[0], (uint32_t)slot[0], (uint32_t)slot[1], s_c628_n); spc_put_model(mc, tmp, sizes[0]);
    if (sizes[1]) spc_put_model(md, parts[1], sizes[1]);
    if (sizes[2]) { memcpy(tmp, parts[2], sizes[2]); c628_remap(tmp, sizes[2], (uint32_t)slot[0], (uint32_t)slot[1], s_c628_n); spc_put_model(ml, tmp, sizes[2]); }
    psx_mod_write_word(0x800A1AC4u, mc);
    psx_mod_write_word(0x800A11E0u + 20u, sizes[1] ? md : mc);
    psx_mod_write_word(0x800A11F8u + 20u, sizes[2] ? ml : 0u);
    for (uint32_t i = 0; i < 25u; i++) {
        s_c628_save_cos[i] = psx_mod_read_word(0x800A0E20u + 500u + 4u * i);
        uint32_t w; memcpy(&w, cosr + 4u * i, 4); psx_mod_write_word(0x800A0E20u + 500u + 4u * i, w);
    }
    /* zone rows: Driver 1's rows 1..3 (+ row 4 = row 3) and the bus as row 5 */
    s_c628_save_zv = psx_mod_read_word(0x800973E0u); s_c628_save_zp = psx_mod_read_word(0x800973D0u);
    uint32_t zb = s_c628_zone, zp = zb + 1500u;
    for (uint32_t k = 1; k <= 4u; k++) {
        uint32_t sk = k <= 3u ? k : 3u;
        for (uint32_t i = 0; i < 300u; i += 4u) psx_mod_write_word(zb + 300u * (k - 1u) + i, psx_mod_read_word(s_c628_save_zv + 300u * sk + i));
        for (uint32_t i = 0; i < 420u; i += 4u) psx_mod_write_word(zp + 420u * (k - 1u) + i, psx_mod_read_word(s_c628_save_zp + 420u * sk + i));
    }
    for (uint32_t i = 0; i < 300u; i += 4u) { uint32_t w; memcpy(&w, zones + i, 4); psx_mod_write_word(zb + 1200u + i, w); }
    for (uint32_t i = 0; i < 420u; i += 4u) { uint32_t w; memcpy(&w, zones + 300u + i, 4); psx_mod_write_word(zp + 1680u + i, w); }
    psx_mod_write_word(0x800973E0u, zb - 300u); psx_mod_write_word(0x800973D0u, zp - 420u);
    /* box / twist / nose words (specials_vblank's R33 / R34 / C82 / C87 rules; Havana's bus: twistRateY 50 of 224) */
    uint32_t bx = box[0] > 0 ? (uint32_t)box[0] : 0u, bz = (uint32_t)box[1] & 0xFFFFu;
    psx_mod_write_word(0x800933ACu, bx); psx_mod_write_word(0x800933B0u, bz);
    psx_mod_write_word(0x800933B4u, (uint32_t)(int32_t)(int16_t)((uint32_t)box[1] >> 16));
    psx_mod_write_word(0x800933BCu, (0x37u * 50u + 112u) / 224u);
    psx_mod_write_word(0x800933C0u, bz ? (2u * 260u * 4096u) / bz : 0u);
    s_c628_wheel = (uint32_t)wheel;
    uint32_t ne = spc_build_group(mc, SPC_STRUCT, s_c628_grp, SPC_BUF_MAX);
    s_c628_d1 = 1;
    fprintf(stdout, "driver.chicago: C628 Driver 1 bus loaded as model 5 (Havana 10: %u + %u + %u bytes, %u group entries, %u CLUTs, "
            "VRAM (%d, %d) 64 x %d, CLUTs (%d, %d), box %u / %u, wheel %d)\n", (unsigned)sizes[0], (unsigned)sizes[1], (unsigned)sizes[2],
            (unsigned)ne, (unsigned)s_c628_n, C628_VX, C628_VY, C628_VH, C628_CLX, C628_CLY, (unsigned)bx, (unsigned)bz, (int)wheel);
}
/* every vblank (spawn_table_write) and game frame: load / keep / unload */
static void c628_d1_vblank(void) {
    if (!c628_code_on()) return;
    int in_level = s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX && psx_mod_game_started();
    int want = in_level && c628_active() && c628_d1_city();
    if (!want) {
        if (s_c628_d1) c628_d1_unload(in_level ? "cheat off / not a Driver 1 map" : "level left");
        if (!in_level) s_c628_fail = 0;                  /* the next level tries again */
        return;
    }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc < s_c628_lastfc) s_c628_tab = 0;              /* level / replay restart: frame 0's spawns use the normal table again */
    if (fc + 2u < s_c628_lastfc && s_c628_d1 && !s_c628_fail && !c628_upload(1)) {   /* restart / replay: VRAM reloaded? */
        if (c628_region_free()) c628_upload(0);
        else { s_c628_fail = 1; fprintf(stdout, "driver.chicago: C628 VRAM spot taken after a restart - no buses\n"); }
    }
    s_c628_lastfc = fc;
    if (!s_c628_d1 && !s_c628_fail) c628_d1_load();
    if (s_c628_d1 && !s_c628_fail && (fc & 63u) == 0u && !c628_upload(1)) {
        if (c628_region_free()) { c628_upload(0); fprintf(stdout, "driver.chicago: C628 bus VRAM re-uploaded\n"); }
        else { s_c628_fail = 1; fprintf(stdout, "driver.chicago: C628 the game wrote into the bus VRAM spot - no new buses\n"); }
    }
}
/* each game frame (after the spawns, before the physics): model-5 cars: palette 0 (R34), the C162 spawn lift (the spawn sets
 * the player's ride height, row 0; the bus rests at row 5's) */
static void c628_d1_frame(void) {
    c628_d1_vblank();
    /* C190 (replays): the override starts at the GlobalTimeStep entry of game frame 1 in the live run AND the replay (the bus loads
     * at a vblank: in the live run after frame 0's first spawns, in a replay already before them) */
    s_c628_tab = s_c628_d1 && !s_c628_fail && psx_mod_read_word(0x800970D8u) >= 1u;
    if (s_c628_tab) {
        uint8_t sp[16];
        for (int i = 0; i < 16; i++) sp[i] = 0;
        c628_spawn(0u, sp, 0);                           /* the table now (vblank writes keep it) */
        for (int i = 0; i < 4 && sp[0] && psx_mod_read_word(0x800932C8u) == 0x8F87CC30u; i++) {
            uint32_t w = (uint32_t)sp[4 * i] | ((uint32_t)sp[4 * i + 1] << 8) | ((uint32_t)sp[4 * i + 2] << 16) | ((uint32_t)sp[4 * i + 3] << 24);
            if (psx_mod_read_word(0x800932B8u + 4u * (uint32_t)i) != w) psx_mod_write_word(0x800932B8u + 4u * (uint32_t)i, w);
        }
    }
    if (!s_c628_d1) return;
    static int32_t lx[25], lz[25]; static uint8_t lm[25]; static uint32_t lfc;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int contiguous = fc == lfc + 1u; lfc = fc;
    int32_t d = (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 66u) - (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 566u);
    for (uint32_t i = 1; i < 25u; i++) {
        uint32_t car = 0x8009B0A4u + 0x18Cu * i, rec = 0x80098950u + 0x50u * (i - 1u);
        int32_t cx = fr32(car + 0x18u), cz = fr32(car + 0x20u);
        uint8_t cm = psx_mod_read_byte(rec + 0x10u);
        int live = (cx | fr32(car + 0x1Cu) | cz) != 0;
        int fresh = contiguous && live && cm == 5u && (lm[i] != cm || abs(cx - lx[i]) + abs(cz - lz[i]) > 3000);
        lx[i] = live ? cx : 0; lz[i] = live ? cz : 0; lm[i] = live ? cm : 0xFF;
        if (!live || cm != 5u) continue;
        if (psx_mod_read_byte(rec + 0x11u)) psx_mod_write_byte(rec + 0x11u, 0u);
        if (fresh && !chi_c229_left_slot((int)i) && d != 0 && d > -1000 && d < 1000) {
            psx_mod_write_word(car + 0x1Cu, (uint32_t)(fr32(car + 0x1Cu) + d));
            psx_mod_write_word(car + 0x28u, (uint32_t)(fr32(car + 0x28u) + d * 16));
            c628_log("d1 lift", i, (uint32_t)d);
        }
    }
}
/* after the physics: Driver 1's AI damage shift (+128 u at level 1, DentCar 0x8003E6A0 per-car bytes 0x800AF97A + car x 0x96)
 * would leave the bus's textures -> cleared for model-5 cars (Driver 2's row-5 rule '3 = no shift'; the dents themselves stay) */
static void c628_d1_post_physics(void) {
    if (!s_c628_d1) return;
    for (uint32_t i = 1; i < 25u; i++) {
        if (psx_mod_read_byte(0x80098950u + 0x50u * (i - 1u) + 0x10u) != 5u) continue;
        uint32_t b = 0x800AF97Au + 0x96u * i;
        for (uint32_t k = 0; k < 0x96u; k += 2u) if (psx_mod_read_half(b + k)) psx_mod_write_half(b + k, 0u);
    }
}
/* DrawCarWheels hook: the bus's wheel size in a Driver 1 city (1 = handled) */
static int c628_d1_wheel(uint32_t car, uint32_t model, int* ws) {
    if (!s_c628_d1 || !car || model != 5u || s_c628_wheel <= 20u || s_c628_wheel >= 300u) return 0;
    *ws = (int)s_c628_wheel;
    return 1;
}
