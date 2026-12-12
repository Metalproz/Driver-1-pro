/* C637 ALL BUSES rework (Infrastructure #208, 23.11.; user probe-58 feedback, supersedes C628's 'police stay police').
 * Included by driver_chicago.c right after chicago/c628/c628_buses.c. CHI_C637=1 (runtime, default OFF; needs CHI_C628 = the
 * cheat's menu row; the cheat itself is toggled in the cheat menu).
 * While ALL BUSES is on, EVERY traffic car and EVERY police car is a bus, on all 8 maps, Free Ride / Take a Ride / missions:
 *  - the bus REPLACES the resident models 1..4 (1 = the cop, 2..4 = the civilians) instead of being an extra model 5: Driver 1's /
 *    Driver 2's own spawn, cop conversion, felony, chase, roadblock and ramming code keep running unchanged on their model numbers
 *    (the mission gang / chaser idea: same AI, another body), so police buses keep every police function; the normal models are
 *    never drawn or used while the cheat is on (their RAM / VRAM is what the bus takes, below).
 *  - ONE bus model on every map (user rule: N = the minimum that fits on the tightest map, NOTES '#208' table: N = 1 because the
 *    Driver 1 maps free only ~20 KB of car-model RAM = one bus) = the first of the user's order: Havana's GM TDH 5303 bus
 *    (assets/havana/specials_<day|night>.bin entry 10, the same asset C628 r2 uses in the Driver 1 maps).
 *  - VRAM: the bus's 256 x 128 slot block goes into texels only the AI models 1..4 drew from (their groups' tpage / UV rects, + Driver
 *    1's +128 u damage twins), never the player's (model 0) or the special's (model 5): FULL 128 rows (C628 r2 squeezed it to 112 at
 *    (960, 304)); its CLUTs into further freed texels. Found at the load from the level's own group entries (every map / time of day).
 *  - per slot: clean / damage / low pointers, cosmetics row (lights, wheels, ride height), zone rows (AI vertex / polygon tables), the
 *    polygon group (one build, shared by the 4 structs), car-car box CBXT 1..4 (cbx_vblank), wheel size (DrawCarWheels hook), the
 *    shadow / body points (C362 / C638 map the slots to Havana model 10), palette 0 + no Driver 1 damage texture shift for these cars.
 *  - Driver 2 maps: traffic picks models 2..4 only (model 5 = the region / mission special stays for missions: C316 / C528 / C309
 *    overrides keep working, a mission's own special car is not a bus).
 *  - swapped at the first spawn-picker call of a level (FUN_80016B24 entry: before any traffic / cop spawn, the same point in a
 *    replay), re-swapped after a restart that reloaded the residents; everything restored when the level ends.
 * Police look (user question, default = no change): the bus as it is, Driver 1's cop light code untouched.
 * Test aids: CHI_C637_LOG=1. M8: host-only now (PS1 path: the same pointer / table writes from a guest loader at the level load:
 * the bus model ~13.6 KB into the freed resident-model RAM, the slot block into the freed car page = no new memory). */
#define C637_PG0  124u                                   /* pages 124 .. 110 (126 = C273R, 127 = C628) */
#define C637_NCL  20u
static int c637_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C637"); v = e && *e == '1'; } return v; }
static int c637_log_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C637_LOG"); v = e && *e == '1'; } return v; }
static int s_c637;                                       /* 1 = the bus owns models 1..4 in this level, -1 = failed this level */
static uint32_t s_c637_mem, s_c637_grp, s_c637_zone, s_c637_mc, s_c637_md, s_c637_ml, s_c637_n, s_c637_lastfc;
static int s_c637_eu0[C637_NCL], s_c637_eu1[C637_NCL], s_c637_ev0[C637_NCL], s_c637_ev1[C637_NCL], s_c637_ew[C637_NCL], s_c637_eh[C637_NCL];
static int s_c637_ex[C637_NCL], s_c637_ey[C637_NCL], s_c637_epg[C637_NCL], s_c637_npg;
static uint32_t s_c637_pgtp[15], s_c637_save_pgtp[15], s_c637_save_pgcl[15][32];
static int s_c637_vx, s_c637_vy, s_c637_clx[C637_NCL], s_c637_cly[C637_NCL];
static int32_t s_c637_box[3], s_c637_wheel;
static uint32_t s_c637_save_ptr[3][5], s_c637_save_cos[5][25], s_c637_save_st[5][15], s_c637_save_zv, s_c637_save_zp;
static uint32_t s_c637_cos[25], s_c637_st[15];
static uint16_t s_c637_clut[C637_NCL][16];
static uint8_t s_c637_free[512][1024];                  /* 1 = freed (AI-only) texel, 2 = taken */
/* C690 (Infrastructure #240, 26.11.; user probe-61 snapshot 230846: Survival in Chicago with ALL BUSES + HELL, the big timer
 * digits garbled, light glows gone): c637_place also hands out the ZERO texels of a car tpage (and a 4-row / 2-halfword band
 * around every freed texel, grown from those zero texels too). Driver 1 uploads some of its own sprite textures into such
 * zero areas only AFTER the bus loaded (the big timer digits 0-9 at (720..767, 0..55) of Chicago's car page 11 appear at the
 * Survival start; light / glow sprites the same way), so the bus's CLUTs / texels landed there and c637_vblank's 16-frame
 * re-upload kept writing over Driver 1's textures. CHI_C690=1 (runtime, default OFF, needs CHI_C637): (a) zero texels and
 * the edge band are only a SECOND choice (value 4; the band grows from polygon texels only): the bus packs into the AI
 * models' own texels first and takes zero texels only when it does not fit otherwise; (b) a bus rect that sits on zero texels
 * and was since written by someone else (a texel that is neither 0 nor the bus's) is left to that upload (logged, never
 * re-uploaded over it) - the HUD / glows win, the bus loses at most that one texture. 0 B VRAM / RAM. M8: host-only like
 * C637 (PS1 path: the same packing order in the guest loader). */
static int c690_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C690"); v = e && *e == '1'; } return v; }
static uint8_t s_c690_zr[512][1024];                    /* 1 = handed out from the zero / band second choice */
static uint8_t s_c690_save[512][1024];
static uint64_t s_c690_yield;                           /* rects left to another upload (bit j = entry j, bit 20 + j = CLUT j) */
/* the cheat is on and C637 rules: C628's own model-5 bus logic steps aside */
static int c637_active(void) { return c637_on() && c628_code_on() && c628_active_raw(); }
int chi_c637_bus_model(uint32_t m) { return s_c637 == 1 && m >= 1u && m <= 4u; }
/* C650 ALL BUSES round 2 (Infrastructure #216, 24.11.; user decisions C650). CHI_C650=1 (runtime, default OFF; needs CHI_C637):
 * (a) police buses are PLAIN buses: while the bus owns models 1..4 (s_c637 == 1 = the cheat is on and the bus loaded) every
 *     police-only effect is off, the police AI (spawn, felony, chase, roadblocks, ramming) unchanged:
 *     - the light bar: Driver 1's FUN_80046000 (Driver 2's AddCopCarLight; C335 per city) -> ShowCarlight 0x80043FDC with ra
 *       0x800461B4: colour 0 for an AI car of models 1..4 (the sprites are additive, as C500); the player's own bar (car 0 /
 *       FUN_80025748, Driver 1's player cop mode) stays;
 *     - the siren: Driver 1's AI siren voice (0x8004CA5C, channels 5 / 6, cop model 1 with car +0x12E == 1; Driver 2's siren
 *       sample via C137, C169's wind-down) gets volume -10000 (code word 0x8004CC84 'subu a3, v0, a3' -> 'addiu a3, zero,
 *       -10000' = the same silence as the function's own FUN_0004db84(ch, -10000) for unused channels); the player's siren
 *       (channel 4) stays;
 *     - the police radio: Driver 1's speech queue 0x800BC9BC plays ids < 100 on channel 9 from bank 3 (felony callouts, 'lost
 *       him', scripted chatter; in the Driver 2 cities C139's Driver 2 phrases): code word 0x8004D170 'beqz v0' (radio flag
 *       0x80096770) -> 'b', so a queued radio id is consumed without a sound (TimeSinceLastSpeech / channel-9 bookkeeping as
 *       after a play); ids >= 100 (bank 4, mission speech) still play;
 *     - the loudhailer (C644_HAIL, Driver 2's DoPoliceLoudhailer): not triggered.
 *     Everything comes back as soon as the cheat goes off (c637_unload) or the level ends; the bus could not load -> normal cops.
 * (b) one bus / truck per map, a different one across the maps (NOTES '#216' size table): Driver 2 cities their own special
 *     (Chicago school bus m10, Havana GM bus m10, Las Vegas box truck m10, Rio Flxible bus m8), Driver 1 maps 8 different
 *     vehicles in all (user 24.11.): Miami Havana VW minibus m11, San Francisco Chicago fire truck m8, Los Angeles Chicago
 *     armoured truck m9, New York Las Vegas ambulance m9; any other map (Interview, extra maps) Havana's bus. Each 15.8-17.9 KB;
 *     checked at the load against the map's freed car RAM (#208 table), else Havana's GM bus.
 * Test aids: CHI_C650_PICK=city:model (every map that bus, runner only), CHI_C650_LOG=1. M8: host-only now (PS1: two code words
 * per level start + one compare in the ShowCarlight cave; the per-map pick = which asset entry the guest loader reads). */
static int c650_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C650"); v = e && *e == '1'; } return v; }
static int c650_log_on_(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C650_LOG"); v = e && *e == '1'; } return v; }
static int c650_quiet(void) { return c650_on() && s_c637 == 1; }
static int s_c637_rc = 1, s_c637_rm = 10;               /* the loaded bus: Driver 2 city (asset set) + model (C362 / C638 rects) */
static uint8_t* s_c650_a[4][2]; static uint32_t s_c650_an[4][2]; static int s_c650_tried[4][2];
static const uint8_t* c650_asset(int city, uint32_t* n) {
    static const char* const dir[4] = { "", "havana/", "vegas/", "rio/" };
    int t = psx_mod_read_word(0x80096850u) == 1u ? 1 : 0;   /* Driver 1's night flag (as c628_asset) */
    if (!s_c650_a[city][t] && !s_c650_tried[city][t]) {
        s_c650_tried[city][t] = 1;
        char path[192];
        snprintf(path, sizeof path, "%s%sspecials_%s.bin", ASSET_ROOT, dir[city], t ? "night" : "day");
        FILE* g = fopen(path, "rb");
        if (g) {
            fseek(g, 0, SEEK_END); long sz = ftell(g); fseek(g, 0, SEEK_SET);
            if (sz > 60 && sz < (8 << 20) && (s_c650_a[city][t] = (uint8_t*)malloc((size_t)sz)) != NULL)
                s_c650_an[city][t] = (uint32_t)fread(s_c650_a[city][t], 1, (size_t)sz, g);
            fclose(g);
        }
        fprintf(stdout, "driver.chicago: C650 bus asset %s: %u bytes\n", path, (unsigned)s_c650_an[city][t]);
    }
    *n = s_c650_an[city][t];
    return s_c650_a[city][t];
}
/* this map's bus: Driver 2 city of the asset + its model id */
static int s_c650_map;                                   /* c650_pick's map index 0..7 (budget row) */
static void c650_pick(int* city, uint32_t* model, const char** name) {
    static const struct { int city; uint32_t m; const char* name; } k[8] = {
        { 0, 10u, "Chicago school bus" }, { 1, 10u, "Havana GM bus" }, { 2, 10u, "Las Vegas box truck" }, { 3, 8u, "Rio Flxible bus" },
        { 1, 11u, "Havana VW minibus" }, { 0, 8u, "Chicago fire truck" }, { 0, 9u, "Chicago armoured truck" }, { 2, 9u, "Las Vegas ambulance" } };
    int i = d2_city();
    if (i < 0 || i > 3) {
        uint32_t c = psx_mod_read_word(CITY_WORD);
        i = c == 0u ? 4 : c == 1u ? 5 : c == 3u ? 6 : c == 5u ? 7 : 4;   /* Miami, San Francisco, Los Angeles, New York; else Havana's */
    }
    *city = k[i].city; *model = k[i].m; *name = k[i].name; s_c650_map = i;
    const char* e = getenv("CHI_C650_PICK");               /* test aid: city:model on every map */
    int pc, pm;
    if (e && sscanf(e, "%d:%d", &pc, &pm) == 2 && pc >= 0 && pc <= 3 && pm >= 1 && pm <= 12) { *city = pc; *model = (uint32_t)pm; *name = "CHI_C650_PICK"; }
}
/* every vblank (sfx_vblank, after the C137 siren words): the siren volume word and the radio branch while the police are buses */
#define C650_SIREN_MUTE 0x2407D8F0u                      /* addiu a3, zero, -10000 */
#define C650_RADIO_PC   0x8004D170u
#define C650_RADIO_ORIG 0x1040000Cu                      /* beqz v0, 0x8004D1A4 (radio flag 0x80096770 == 0 -> no sound) */
#define C650_RADIO_SKIP 0x1000000Cu                      /* b 0x8004D1A4 */
static uint32_t c650_siren_vol_word(uint32_t want) { return c650_quiet() ? C650_SIREN_MUTE : want; }
static void c650_words(void) {
    if (!c650_on()) return;
    uint32_t cur = psx_mod_read_word(C650_RADIO_PC), want = c650_quiet() ? C650_RADIO_SKIP : C650_RADIO_ORIG;
    if (cur != want && (cur == C650_RADIO_ORIG || cur == C650_RADIO_SKIP)) {
        psx_mod_write_code_word(C650_RADIO_PC, want);
        if (c650_log_on_()) fprintf(stdout, "driver.chicago: C650 police radio %s (frame %u)\n", want == C650_RADIO_SKIP ? "silent" : "back", (unsigned)psx_mod_read_word(0x800970D8u));
    }
}
/* ShowCarlight entry (c305_light_entry): no light bar on a police bus */
static void c650_light(struct CPUState* cpu) {
    if (cpu->gpr[31] != 0x800461B4u || !c650_quiet()) return;
    uint32_t car = cpu->gpr[5], col = cpu->gpr[6];
    if (car < 1u || car > 24u || col < 0x80000000u || col >= 0x80200000u) return;
    uint8_t m = psx_mod_read_byte(0x80098950u + 0x50u * (car - 1u) + 0x10u);
    if (m < 1u || m > 4u) return;
    for (uint32_t k = 0; k < 3u; k++) psx_mod_write_byte(col + k, 0);
    static uint32_t n;
    if (c650_log_on_() && (++n, (n & (n - 1u)) == 0u)) fprintf(stdout, "driver.chicago: C650 police bus light bar off: %u lights (car %u)\n", (unsigned)n, (unsigned)car);
}
static void c637_mark(uint32_t sa, int d1, uint8_t val) {   /* the texel rects of polygon group sa into s_c637_free */
    static const uint32_t cnt[7] = { 0x10, 0x18, 0x00, 0x08, 0x30, 0x20, 0x28 }, ptr[7] = { 0x14, 0x1C, 0x04, 0x0C, 0x34, 0x24, 0x2C };
    for (int k = 0; k < 7; k++) {
        uint32_t n = psx_mod_read_word(sa + cnt[k]), p = psx_mod_read_word(sa + ptr[k]);
        if (!n || n > 2000u || (p & 0x1FFFFFFFu) < 0x10000u) continue;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t e = p + 24u * i, w2 = psx_mod_read_word(e + 8u), w3 = psx_mod_read_word(e + 12u), w4 = psx_mod_read_word(e + 16u);
            uint32_t tp = w3 >> 16;
            if (!tp || (tp & 0xFE00u)) continue;
            uint32_t uv[4] = { w2 & 0xFFFFu, w3 & 0xFFFFu, w4 & 0xFFFFu, w4 >> 16 };
            int nuv = uv[3] ? 4 : 3, u0 = 255, u1 = 0, v0 = 255, v1 = 0;
            for (int j = 0; j < nuv; j++) {
                int u = (int)(uv[j] & 0xFFu), v = (int)(uv[j] >> 8);
                if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
            }
            int tx = (int)(tp & 15u) * 64, ty = (int)((tp >> 4) & 1u) * 256, dep = (int)((tp >> 7) & 3u);
            int dv = dep == 0 ? 4 : (dep == 1 ? 2 : 1);
            for (int sh = 0; sh < (d1 && dep == 0 ? 2 : 1); sh++) {
                int a0 = u0 + 128 * sh, a1 = u1 + 128 * sh;
                if (a1 > 255) continue;
                for (int y = ty + v0; y <= ty + v1 && y < 512; y++)
                    for (int x = tx + a0 / dv; x <= tx + a1 / dv && x < 1024; x++)
                        if (val == 0 || s_c637_free[y][x] != 0) s_c637_free[y][x] = val;   /* 0 = keep (player), 1 only where not kept */
            }
        }
    }
}
/* the VRAM block (64 x 128 halfwords, tpage aligned) + n CLUT spots inside the freed texels; 1 = found */
static int c637_place(int d1, uint32_t n) {
    memset(s_c637_free, 0xFF, sizeof s_c637_free);       /* 0xFF = unknown (not freeable) */
    (void)d1;                                            /* both games' AI damage twins sit at u + 128 (Driver 1 DentCar shift;
                                                          * Driver 2 maps: 'the +128 twin at level 2', C192) */
    for (uint32_t m = 1; m <= 4u; m++) c637_mark(0x800A1078u + 0x3Cu * m, 1, 1);   /* AI-only texels = 1 */
    c637_mark(0x800A1078u, 0, 0);                        /* the player's texels (and the special's) are kept */
    c637_mark(0x800A1078u + 5u * 0x3Cu, 0, 0);
    /* the unused (zero) rest of a car page (a tpage holding AI texels) is free too (e.g. Driver 2 maps' halved civilian page) */
    for (int y0 = 0; y0 <= 256; y0 += 256)
        for (int x0 = 0; x0 < 1024; x0 += 64) {
            int car = 0;
            for (int y = y0; y < y0 + 256 && !car; y++) for (int x = x0; x < x0 + 64; x++) if (s_c637_free[y][x] == 1) { car = 1; break; }
            if (!car) continue;
            for (int y = y0; y < y0 + 256; y++)
                for (int x = x0; x < x0 + 64; x++)
                    if (s_c637_free[y][x] == 0xFF && !gpu_vram_peek(x, y)) s_c637_free[y][x] = c690_on() ? 4 : 1;
            /* texture edges the polygons' UVs do not reach (the rest of an AI texture's rectangle): an unknown texel within 4 rows /
             * 2 halfwords (8 texels) of an AI texel in the same car page counts as AI (Miami page 3: 1-row seams between textures) */
            for (int y = y0; y < y0 + 256; y++)
                for (int x = x0; x < x0 + 64; x++) {
                    if (s_c637_free[y][x] != 0xFF) continue;
                    int near = 0;
                    for (int d = 1; d <= 4 && !near; d++)
                        near = (y - d >= y0 && s_c637_free[y - d][x] == 1) || (y + d < y0 + 256 && s_c637_free[y + d][x] == 1);
                    for (int d = 1; d <= 2 && !near; d++)
                        near = (x - d >= x0 && s_c637_free[y][x - d] == 1) || (x + d < x0 + 64 && s_c637_free[y][x + d] == 1);
                    if (near) s_c637_free[y][x] = 3;
                }
            for (int y = y0; y < y0 + 256; y++) for (int x = x0; x < x0 + 64; x++) if (s_c637_free[y][x] == 3) s_c637_free[y][x] = c690_on() ? 4 : 1;
        }
    return 1;
}
/* the bus's slot textures, ENTRY by entry (each texture's UV box from the bus polygons, 4-texel aligned), packed into the freed
 * texels (first fit, tallest first, never across a tpage); every tpage used gets one of the pages C637_PG0 .. C637_PG0 - 14
 * (unused by every level: <= 82 pages; 126 = C273R, 127 = C628), tex index j = the slot entry (its CLUT j on every page).
 * Driver 1 maps / Chicago / Havana: the entries land in the civilian page's freed block; Las Vegas / Rio: the player's own
 * civilian model keeps part of it, the entries spread over the free rest. 0 = not every entry fits. */
static int32_t s_c637_sat[513][1025];
static void c637_sat(void) {
    for (int y = 0; y <= 512; y++) s_c637_sat[y][0] = 0;
    for (int x = 0; x <= 1024; x++) s_c637_sat[0][x] = 0;
    for (int y = 0; y < 512; y++) {
        int32_t row = 0;
        for (int x = 0; x < 1024; x++) { row += s_c637_free[y][x] == 1; s_c637_sat[y + 1][x + 1] = s_c637_sat[y][x + 1] + row; }
    }
}
static int c637_pack(uint32_t n) {
    int order[C637_NCL];
    for (uint32_t j = 0; j < n; j++) order[j] = (int)j;
    for (uint32_t i = 0; i < n; i++) for (uint32_t j = i + 1; j < n; j++)
        if (s_c637_eh[order[j]] * 64 + s_c637_ew[order[j]] > s_c637_eh[order[i]] * 64 + s_c637_ew[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    c637_sat();
    s_c637_npg = 0;
    for (uint32_t i = 0; i < n; i++) {
        int j = order[i], w = s_c637_ew[j], h = s_c637_eh[j], got = 0;
        if (w <= 0 || h <= 0) { s_c637_ex[j] = -1; continue; }   /* an entry no polygon uses */
        for (int y = 0; y + h <= 512 && !got; y++) {
            if (y / 256 != (y + h - 1) / 256) continue;
            for (int x = 0; x + w <= 1024; x++) {
                if (x / 64 != (x + w - 1) / 64) continue;
                if (s_c637_sat[y + h][x + w] - s_c637_sat[y][x + w] - s_c637_sat[y + h][x] + s_c637_sat[y][x] != w * h) continue;
                s_c637_ex[j] = x; s_c637_ey[j] = y; got = 1;
                for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) s_c637_free[y + r][x + c] = 2;
                break;
            }
        }
        if (!got) return 0;
        c637_sat();
        uint32_t tp = (uint32_t)(s_c637_ex[j] / 64) | (uint32_t)((s_c637_ey[j] / 256) << 4);
        int k = 0;
        while (k < s_c637_npg && s_c637_pgtp[k] != tp) k++;
        if (k == s_c637_npg) { if (s_c637_npg >= 15) return 0; s_c637_pgtp[s_c637_npg++] = tp; }
        s_c637_epg[j] = k;
    }
    uint32_t k = 0;                                      /* CLUT spots: 16 freed texels in a row, x % 16 == 0 */
    for (int y = 0; y < 512 && k < n; y++)
        for (int x = 0; x < 1024 && k < n; x += 16) {
            int ok = 1;
            for (int c = 0; c < 16; c++) if (s_c637_free[y][x + c] != 1) { ok = 0; break; }
            if (ok) { s_c637_clx[k] = x; s_c637_cly[k] = y; k++; for (int c = 0; c < 16; c++) s_c637_free[y][x + c] = 2; }
        }
    return k == n;
}
/* pass 0: each entry's UV box (4-texel aligned, in halfwords); pass 1: polygons -> page C637_PG0 - pg, tex j, u / v moved */
static void c637_remap(uint8_t* m, uint32_t size, uint32_t page, uint32_t base, uint32_t n, int pass) {
    static const uint8_t ps[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24 };
    uint32_t q, np = (uint32_t)m[0xE] | ((uint32_t)m[0xF] << 8);
    memcpy(&q, m + 0x14, 4);
    for (uint32_t i = 0; i < np && q + 4u <= size; i++) {
        uint32_t t = m[q] & 31u, sz = ps[t] ? ps[t] : 4u;
        if (t >= 0x14u && t <= 0x17u && q + sz <= size) {
            uint32_t tex = (uint32_t)m[q + 2] | ((uint32_t)m[q + 3] << 8);
            if (m[q + 1] == page && tex >= base && tex < base + n) {
                int j = (int)(tex - base);
                uint32_t uo = t <= 0x15u ? 8u : 12u, kk = (t & 1u) ? 4u : 3u;
                for (uint32_t c = 0; c < kk; c++) {
                    int u = m[q + uo + 2u * c], v = m[q + uo + 2u * c + 1u] >= 128 ? m[q + uo + 2u * c + 1u] - 128 : 0;
                    if (pass == 0) {
                        if (u < s_c637_eu0[j]) s_c637_eu0[j] = u; if (u > s_c637_eu1[j]) s_c637_eu1[j] = u;
                        if (v < s_c637_ev0[j]) s_c637_ev0[j] = v; if (v > s_c637_ev1[j]) s_c637_ev1[j] = v;
                    } else {
                        m[q + uo + 2u * c] = (uint8_t)(u - (s_c637_eu0[j] & ~3) + (s_c637_ex[j] % 64) * 4);
                        m[q + uo + 2u * c + 1u] = (uint8_t)(v - s_c637_ev0[j] + s_c637_ey[j] % 256);
                    }
                }
                if (pass == 1) { m[q + 1] = (uint8_t)(C637_PG0 - (uint32_t)s_c637_epg[j]); m[q + 2] = (uint8_t)j; m[q + 3] = 0; }
            }
        }
        q += sz;
    }
}
static uint16_t s_c637_epx[C637_NCL][64 * 128];
static int c637_vram_ok(void) {
    for (uint32_t j = 0; j < s_c637_n; j++)
        if (s_c637_ex[j] >= 0 && !vram_matches(s_c637_ex[j], s_c637_ey[j], s_c637_ew[j], s_c637_eh[j], s_c637_epx[j])) return 0;
    for (uint32_t j = 0; j < s_c637_n; j++) if (!vram_matches(s_c637_clx[j], s_c637_cly[j], 16, 1, s_c637_clut[j])) return 0;
    return 1;
}
static void c637_vram_put(void) {
    for (uint32_t j = 0; j < s_c637_n; j++)
        if (s_c637_ex[j] >= 0) vram_put(s_c637_ex[j], s_c637_ey[j], s_c637_ew[j], s_c637_eh[j], s_c637_epx[j]);
    for (uint32_t j = 0; j < s_c637_n; j++) vram_put(s_c637_clx[j], s_c637_cly[j], 16, 1, s_c637_clut[j]);
}
/* the slot words for models 1..4 (also after a restart that reloaded the residents) */
static void c637_swap(void) {
    for (uint32_t m = 1; m <= 4u; m++) {
        if (psx_mod_read_word(0x800A1AB0u + 4u * m) != s_c637_mc) {   /* the level's own words (not ours from an earlier swap) */
            s_c637_save_ptr[0][m] = psx_mod_read_word(0x800A1AB0u + 4u * m);
            s_c637_save_ptr[1][m] = psx_mod_read_word(0x800A11E0u + 4u * m);
            s_c637_save_ptr[2][m] = psx_mod_read_word(0x800A11F8u + 4u * m);
            for (uint32_t i = 0; i < 25u; i++) s_c637_save_cos[m][i] = psx_mod_read_word(0x800A0E20u + 100u * m + 4u * i);
            for (uint32_t i = 0; i < 15u; i++) s_c637_save_st[m][i] = psx_mod_read_word(0x800A1078u + 0x3Cu * m + 4u * i);
        }
        psx_mod_write_word(0x800A1AB0u + 4u * m, s_c637_mc);
        psx_mod_write_word(0x800A11E0u + 4u * m, s_c637_md ? s_c637_md : s_c637_mc);
        psx_mod_write_word(0x800A11F8u + 4u * m, s_c637_ml);
        for (uint32_t i = 0; i < 25u; i++) psx_mod_write_word(0x800A0E20u + 100u * m + 4u * i, s_c637_cos[i]);
        for (uint32_t i = 0; i < 15u; i++) psx_mod_write_word(0x800A1078u + 0x3Cu * m + 4u * i, s_c637_st[i]);
    }
    /* cars of models 1..4 already live (spawned at the level start before the first picker call; Miami: 2): their per-car near
     * data came from the old model -> the bus's clean vertices as their dent copy (0x800B09BC + car x 0x400, as C239 resets a cop),
     * no texture shift, no damage (they are 'new' buses; deterministic: the same game frame live / replay) */
    {
        uint32_t nv = psx_mod_read_half(s_c637_mc + 0xCu), vp = psx_mod_read_word(s_c637_mc + 0x10u);
        if (nv > 128u) nv = 128u;
        for (uint32_t k = 1; k < 25u; k++) {
            uint32_t rec = 0x80098950u + 0x50u * (k - 1u), car = 0x8009B0A4u + 0x18Cu * k;
            uint8_t cm = psx_mod_read_byte(rec + 0x10u);
            if (!psx_mod_read_byte(rec + 1u) || cm < 1u || cm > 4u) continue;
            for (uint32_t i = 0; i < 128u; i++) {
                uint32_t a = 0x800B09BCu + 0x400u * k + 8u * i;
                psx_mod_write_word(a, i < nv ? psx_mod_read_word(vp + 8u * i) : 0u);
                psx_mod_write_word(a + 4u, i < nv ? psx_mod_read_word(vp + 8u * i + 4u) : 0u);
            }
            for (uint32_t i = 0; i < 0x96u; i++) psx_mod_write_byte(0x800AF97Au + 0x96u * k + i, 0);
            for (uint32_t i = 0x114u; i < 0x12Cu; i += 4u) psx_mod_write_word(car + i, 0);
            psx_mod_write_half(car + 0x17Cu, 0);
            if (c637_log_on()) fprintf(stdout, "driver.chicago: C637 live car %u (model %u) reset to the bus at the swap\n", (unsigned)k, (unsigned)cm);
        }
    }
    for (uint32_t m = 1; m <= 4u; m++) {               /* CBXT 1..4 now (cbx_vblank keeps them): the same game frame live / replay */
        psx_mod_write_word(0x80093770u + 8u * m, (uint32_t)(uint16_t)s_c637_box[0] | ((uint32_t)(uint16_t)s_c637_box[1] << 16));
        psx_mod_write_word(0x80093774u + 8u * m, (uint32_t)(uint16_t)s_c637_box[2]);
    }
    { void chi_c666_twst_models(int on); chi_c666_twst_models(1); }   /* C666 r2 (#224): bus inertia, same frame live / replay (CHI_C666_TW) */
    if (psx_mod_read_word(0x800973E0u) == s_c637_zone - 300u) return;   /* the zone rows are still ours */
    s_c637_save_zv = psx_mod_read_word(0x800973E0u); s_c637_save_zp = psx_mod_read_word(0x800973D0u);
    uint32_t zb = s_c637_zone, zp = zb + 1500u;          /* rows 1..4 = the bus, row 5 = the level's (the special) */
    for (uint32_t i = 0; i < 300u; i += 4u) psx_mod_write_word(zb + 1200u + i, psx_mod_read_word(s_c637_save_zv + 1500u + i));
    for (uint32_t i = 0; i < 420u; i += 4u) psx_mod_write_word(zp + 1680u + i, psx_mod_read_word(s_c637_save_zp + 2100u + i));
    psx_mod_write_word(0x800973E0u, zb - 300u); psx_mod_write_word(0x800973D0u, zp - 420u);
}
static void c637_unload(const char* why) {
    if (s_c637 != 1) return;
    for (uint32_t m = 1; m <= 4u; m++) {
        if (psx_mod_read_word(0x800A1AB0u + 4u * m) != s_c637_mc) continue;   /* the level reloaded it already */
        psx_mod_write_word(0x800A1AB0u + 4u * m, s_c637_save_ptr[0][m]);
        psx_mod_write_word(0x800A11E0u + 4u * m, s_c637_save_ptr[1][m]);
        psx_mod_write_word(0x800A11F8u + 4u * m, s_c637_save_ptr[2][m]);
        for (uint32_t i = 0; i < 25u; i++) psx_mod_write_word(0x800A0E20u + 100u * m + 4u * i, s_c637_save_cos[m][i]);
        for (uint32_t i = 0; i < 15u; i++) psx_mod_write_word(0x800A1078u + 0x3Cu * m + 4u * i, s_c637_save_st[m][i]);
    }
    if (psx_mod_read_word(0x800973E0u) == s_c637_zone - 300u) {
        psx_mod_write_word(0x800973E0u, s_c637_save_zv); psx_mod_write_word(0x800973D0u, s_c637_save_zp);
    }
    for (int k = 0; k < s_c637_npg; k++) {
        uint32_t pg = C637_PG0 - (uint32_t)k;
        psx_mod_write_half(0x80086F30u + 2u * pg, (uint16_t)s_c637_save_pgtp[k]);
        for (uint32_t j = 0; j < 32u; j++) psx_mod_write_half(0x80087030u + 2u * (pg * 32u + j), (uint16_t)s_c637_save_pgcl[k][j]);
    }
    s_c637 = 0;
    { void chi_c666_twst_models(int on); chi_c666_twst_models(0); }   /* C666 r2 (#224) */
    fprintf(stdout, "driver.chicago: C637 buses unloaded (%s)\n", why);
}
/* C659 (Infrastructure #223, 25.11.; user probe-60: a flipped ALL BUSES bus shows white lines / noise on its underside, near and
 * far): since C651_UNDER (#217) every special's bottom polygons (clean ~12-21 + low model 2) point at the SOURCE city's resident
 * car UNDER (page 6, detail X of that Driver 2 level) instead of a slot copy. c637_remap only moves slot polygons, so the bus on
 * every map drew its underside from whatever texture sits at (6, X) there (another map's texture, or texels C637 itself handed
 * to the bus slot). CHI_C659=1 (runtime, default OFF, needs CHI_C637): the bus's non-slot textured polygons (= its UNDER) are
 * pointed at THIS map's own car UNDER = the down-facing texture (page, detail) of the player's resident model 0 (fallback: the
 * one shared by the most AI models 1..4) (Driver 2 maps: Driver 2's shared UNDER 32 x 64 on car page 6; Driver 1 maps: Driver 1's UNDER 64 x 64), UVs scaled from
 * the bus's UV box to the union UV box of that texture on the same model(s) (both cover the whole texture), and those
 * texels + their CLUT are kept out of the bus's freed-texel packing. Driver 2's own rule (every car and special of a city draws
 * the city's one shared UNDER). 0 B VRAM / RAM. M8: host-only like C637 (PS1 path: the same page / UV bytes written by the guest
 * loader). */
static int c659_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C659"); v = e && *e == '1'; } return v; }
static int s_c659_pg = -1, s_c659_tx, s_c659_box[4];
static const uint8_t c659_ps[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24 };
/* a guest model's textured polygons: box != NULL -> union UV box of (pg_, tx_); else down-facing area per (page, detail) */
static void c659_walk(uint32_t mdl, int pg_, int tx_, int box[4], double area[32], int best[32][3], int mbit) {
    /* box != NULL: the union UV box of every polygon of (pg_, tx_); else the down-facing textured polygons' area (near the
     * bottom, y down; normal close to vertical) per (page, detail) */
    if ((mdl & 0x1FFFFFFFu) < 0x10000u) return;
    uint32_t nv = psx_mod_read_half(mdl + 0xCu), np = psx_mod_read_half(mdl + 0xEu), vp = psx_mod_read_word(mdl + 0x10u), q = psx_mod_read_word(mdl + 0x14u);
    if (!np || np > 400u || !nv || nv > 400u || (vp & 0x1FFFFFFFu) < 0x10000u || (q & 0x1FFFFFFFu) < 0x10000u) return;
    int ymin = 32767, ymax = -32768;
    for (uint32_t i = 0; i < nv; i++) { int y = (int16_t)psx_mod_read_half(vp + 8u * i + 2u); if (y < ymin) ymin = y; if (y > ymax) ymax = y; }
    for (uint32_t i = 0; i < np; i++) {
        uint32_t t = psx_mod_read_byte(q) & 31u, sz = c659_ps[t] ? c659_ps[t] : 4u;
        if (t >= 0x14u && t <= 0x17u) {
            int pg = (int)psx_mod_read_byte(q + 1u), tx = (int)psx_mod_read_byte(q + 2u), k = (t & 1u) ? 4 : 3;
            uint32_t uo = t <= 0x15u ? 8u : 12u;
            double P[3][3], l = 0, ny = 0, cy = 0; int ok = pg != 255 && tx < 32 && (!box || (pg == pg_ && tx == tx_));
            for (int c = 0; c < 3 && ok; c++) {
                uint32_t vi = psx_mod_read_byte(q + 4u + (uint32_t)c);
                if (vi >= nv) { ok = 0; break; }
                for (int d = 0; d < 3; d++) P[c][d] = (int16_t)psx_mod_read_half(vp + 8u * vi + 2u * (uint32_t)d);
            }
            if (ok && box) {                                  /* the box: every polygon of that texture on models 1..4 */
                for (int c = 0; c < k; c++) {
                    int u = psx_mod_read_byte(q + uo + 2u * (uint32_t)c), v = psx_mod_read_byte(q + uo + 2u * (uint32_t)c + 1u);
                    if (u < box[0]) box[0] = u; if (u > box[1]) box[1] = u; if (v < box[2]) box[2] = v; if (v > box[3]) box[3] = v;
                }
                ok = 0;
            }
            if (ok) {
                double ax = P[1][0] - P[0][0], ay = P[1][1] - P[0][1], az = P[1][2] - P[0][2];
                double bx = P[2][0] - P[0][0], by = P[2][1] - P[0][1], bz = P[2][2] - P[0][2];
                double nx = ay * bz - az * by, nz = ax * by - ay * bx;
                ny = az * bx - ax * bz; l = sqrt(nx * nx + ny * ny + nz * nz); cy = (P[0][1] + P[1][1] + P[2][1]) / 3.0;
                ok = l > 0 && fabs(ny) / l > 0.85 && cy > ymax - 0.3 * (ymax - ymin);
            }
            if (ok && box) {
                for (int c = 0; c < k; c++) {
                    int u = psx_mod_read_byte(q + uo + 2u * (uint32_t)c), v = psx_mod_read_byte(q + uo + 2u * (uint32_t)c + 1u);
                    if (u < box[0]) box[0] = u; if (u > box[1]) box[1] = u; if (v < box[2]) box[2] = v; if (v > box[3]) box[3] = v;
                }
            } else if (ok) {
                int j = 0;
                while (j < 32 && best[j][2] && !(best[j][0] == pg && best[j][1] == tx)) j++;
                if (j < 32) { best[j][0] = pg; best[j][1] = tx; best[j][2] |= mbit; area[j] += l * (k == 4 ? 2.0 : 1.0); }
            }
        }
        q += sz;
    }
}
/* this map's car UNDER: page / detail + UV box (before the swap); 1 = found. Source = the player's model 0 (a level model, or a
 * pack whose UNDER the pack loader pointed at this level's UNDER / its own copy on the player's pages): its polygon bytes are
 * intact at runtime, while Driver 1 maps can rewrite the AI models' page / detail bytes (LA: models 1..3 hold no UNDER
 * reference after the load) -> Driver 1 maps: model 0 first, then the AI models 1..4 (the down-facing texture shared by the most);
 * Driver 2 maps (AI models intact, a Driver 1 pack player car carries Driver 1's UNDER): the AI models first, then model 0. */
static int c659_find_under(int d1) {
    s_c659_pg = -1;
    for (int pass = 0; pass < 2 && s_c659_pg < 0; pass++) {
        double area[32] = { 0 }; int best[32][3] = { { 0 } };
        int ai = d1 ? pass : !pass;                       /* Driver 1 maps: model 0 first; Driver 2 maps: the AI models first */
        uint32_t m0 = ai ? 1u : 0u, m1 = ai ? 4u : 0u;
        for (uint32_t m = m0; m <= m1; m++) c659_walk(psx_mod_read_word(0x800A1AB0u + 4u * m), 0, 0, NULL, area, best, 1 << m);
        int bj = -1, bn = 0;
        for (int j = 0; j < 32 && best[j][2]; j++) {
            int n = 0; for (int b = 0; b <= 4; b++) n += (best[j][2] >> b) & 1;
            if (bj < 0 || n > bn || (n == bn && area[j] > area[bj])) { bj = j; bn = n; }
        }
        if (bj < 0) continue;
        s_c659_box[0] = s_c659_box[2] = 255; s_c659_box[1] = s_c659_box[3] = -1;
        for (uint32_t m = m0; m <= m1; m++) c659_walk(psx_mod_read_word(0x800A1AB0u + 4u * m), best[bj][0], best[bj][1], s_c659_box, NULL, NULL, 0);
        if (s_c659_box[1] - s_c659_box[0] < 15 || s_c659_box[3] - s_c659_box[2] < 15) continue;   /* not a whole underside texture */
        s_c659_pg = best[bj][0]; s_c659_tx = best[bj][1];
    }
    return s_c659_pg >= 0;
}
/* keep the map UNDER's texels + CLUT out of the freed set (after c637_place, before c637_pack) */
static void c659_protect(void) {
    if (s_c659_pg < 0) return;
    uint32_t tp = psx_mod_read_half(0x80086F30u + 2u * (uint32_t)s_c659_pg);
    uint32_t cw = psx_mod_read_half(0x80087030u + 2u * ((uint32_t)s_c659_pg * 32u + (uint32_t)s_c659_tx));
    int tx = (int)(tp & 15u) * 64, ty = (int)((tp >> 4) & 1u) * 256;
    for (int y = ty + s_c659_box[2]; y <= ty + s_c659_box[3] && y < 512; y++)
        for (int x = tx + s_c659_box[0] / 4; x <= tx + s_c659_box[1] / 4 && x < 1024; x++) s_c637_free[y][x] = 0;
    int cx = (int)(cw & 0x3Fu) * 16, cy = (int)(cw >> 6);
    if (cy < 512) for (int c = 0; c < 16 && cx + c < 1024; c++) s_c637_free[cy][cx + c] = 0;
}
/* the bus's non-slot textured polygons (its UNDER; after the slot remap): sb != NULL and retarget -> this map's UNDER with UVs
 * box-scaled from sb; else only sb is grown to their UV box. Returns the polygon count. */
static uint32_t c659_polys(uint8_t* m, uint32_t size, int sb[4], int retarget) {
    uint32_t q, np = (uint32_t)m[0xE] | ((uint32_t)m[0xF] << 8), n = 0;
    memcpy(&q, m + 0x14, 4);
    for (uint32_t i = 0; i < np && q + 4u <= size; i++) {
        uint32_t t = m[q] & 31u, sz = c659_ps[t] ? c659_ps[t] : 4u;
        if (t >= 0x14u && t <= 0x17u && q + sz <= size && m[q + 1] != 255u && (m[q + 1] > C637_PG0 || m[q + 1] < C637_PG0 - 14u)) {
            uint32_t uo = t <= 0x15u ? 8u : 12u, kk = (t & 1u) ? 4u : 3u;
            for (uint32_t c = 0; c < kk; c++) {
                int u = m[q + uo + 2u * c], v = m[q + uo + 2u * c + 1u];
                if (!retarget) {
                    if (u < sb[0]) sb[0] = u; if (u > sb[1]) sb[1] = u; if (v < sb[2]) sb[2] = v; if (v > sb[3]) sb[3] = v;
                    continue;
                }
                int su = sb[1] > sb[0] ? sb[1] - sb[0] : 1, sv = sb[3] > sb[2] ? sb[3] - sb[2] : 1;
                int nu = s_c659_box[0] + ((u - sb[0]) * (s_c659_box[1] - s_c659_box[0]) + su / 2) / su;
                int nv = s_c659_box[2] + ((v - sb[2]) * (s_c659_box[3] - s_c659_box[2]) + sv / 2) / sv;
                m[q + uo + 2u * c] = (uint8_t)(nu < 0 ? 0 : nu > 255 ? 255 : nu);
                m[q + uo + 2u * c + 1u] = (uint8_t)(nv < 0 ? 0 : nv > 255 ? 255 : nv);
            }
            if (retarget) { m[q + 1] = (uint8_t)s_c659_pg; m[q + 2] = (uint8_t)s_c659_tx; m[q + 3] = 0; }
            n++;
        }
        q += sz;
    }
    return n;
}
static void c637_load(void) {
    s_c637 = -1;
    int bc = 1; uint32_t bm = 10u; const char* bname = "Havana 10";
    if (c650_on()) c650_pick(&bc, &bm, &bname);           /* C650 (#216): this map's bus / truck */
    uint32_t an; const uint8_t* a = c650_on() ? c650_asset(bc, &an) : c628_asset(&an);
    if (!a) { fprintf(stdout, "driver.chicago: C637 bus asset missing - normal traffic\n"); return; }
    int32_t box0[2] = { s_spc_box[0], s_spc_box[1] }, slot0[8]; const uint8_t* blk0 = s_spc_blk;
    memcpy(slot0, s_spc_slot, sizeof slot0);
    uint32_t mask, sizes[3]; int32_t wheel; const uint8_t *parts[3], *cosr, *zones;
    int ok = spc_entry(a, an, bm, &mask, parts, sizes, &wheel, &cosr, &zones);
    if (c650_on() && ok && sizes[0] >= 0x24u) {           /* C650: the per-map car-RAM check (NOTES '#216' / #208 freed RAM) */
        static const uint32_t budget[8] = { 68332u, 67636u, 67736u, 67376u, 29592u, 30324u, 29580u, 29840u };
        uint32_t np = (uint32_t)parts[0][0xE] | ((uint32_t)parts[0][0xF] << 8), need = sizes[0] + sizes[1] + sizes[2] + 24u * np;
        if (need > budget[s_c650_map] || np > 150u) {
            fprintf(stdout, "driver.chicago: C650 %s needs %u B (%u polygons) > this map's freed car RAM %u B - Havana GM bus instead\n",
                    bname, (unsigned)need, (unsigned)np, (unsigned)budget[s_c650_map]);
            bc = 1; bm = 10u; bname = "Havana GM bus (fallback)";
            a = c650_asset(bc, &an);
            ok = a && spc_entry(a, an, bm, &mask, parts, sizes, &wheel, &cosr, &zones);
        } else if (c650_log_on_())
            fprintf(stdout, "driver.chicago: C650 %s: %u B (%u polygons) of %u B freed car RAM\n", bname, (unsigned)need, (unsigned)np, (unsigned)budget[s_c650_map]);
    }
    s_c637_rc = bc; s_c637_rm = (int)bm;
    int32_t slot[8], box[2] = { s_spc_box[0], s_spc_box[1] }; const uint8_t* blk = s_spc_blk;
    memcpy(slot, s_spc_slot, sizeof slot);
    s_spc_box[0] = box0[0]; s_spc_box[1] = box0[1]; s_spc_blk = blk0; memcpy(s_spc_slot, slot0, sizeof slot0);
    if (!ok || !blk || slot[4] != 256 || slot[5] != 128 || slot[3] != 128 || slot[6] <= 0 || (uint32_t)slot[6] > C637_NCL
        || sizes[0] < 0x24u || sizes[0] + sizes[1] + sizes[2] > 20000u) {
        fprintf(stdout, "driver.chicago: C637 bus asset entry unusable (ok %d)\n", ok); return;
    }
    s_c637_n = (uint32_t)slot[6];
    int d1 = !chicago_active();
    static uint8_t tmp[20480], tmpl[20480];
    memcpy(tmp, parts[0], sizes[0]); if (sizes[2]) memcpy(tmpl, parts[2], sizes[2]);
    for (uint32_t j = 0; j < s_c637_n; j++) { s_c637_eu0[j] = s_c637_ev0[j] = 255; s_c637_eu1[j] = s_c637_ev1[j] = -1; }
    c637_remap(tmp, sizes[0], (uint32_t)slot[0], (uint32_t)slot[1], s_c637_n, 0);
    if (sizes[2]) c637_remap(tmpl, sizes[2], (uint32_t)slot[0], (uint32_t)slot[1], s_c637_n, 0);
    uint32_t texels = 0;
    for (uint32_t j = 0; j < s_c637_n; j++) {
        s_c637_ew[j] = s_c637_eu1[j] < 0 ? 0 : (s_c637_eu1[j] / 4) - (s_c637_eu0[j] / 4) + 1;
        s_c637_eh[j] = s_c637_ev1[j] < 0 ? 0 : s_c637_ev1[j] - s_c637_ev0[j] + 1;
        texels += (uint32_t)(s_c637_ew[j] * s_c637_eh[j]);
    }
    int c659 = 0;                                        /* C659 (#223): this map's car UNDER, found before the swap */
    if (c659_on()) c659 = (s_c637_mc && psx_mod_read_word(0x800A1AB4u) == s_c637_mc) ? s_c659_pg >= 0 : c659_find_under(d1);
    c637_place(d1, s_c637_n);
    if (c659) c659_protect();
    int packed;
    s_c690_yield = 0;
    if (c690_on()) {                                     /* C690 (a): the AI models' own texels first, then the second choice */
        memcpy(s_c690_save, s_c637_free, sizeof s_c637_free);
        memset(s_c690_zr, 0, sizeof s_c690_zr);
        packed = c637_pack(s_c637_n);
        int zr = 0;
        if (!packed) {
            memcpy(s_c637_free, s_c690_save, sizeof s_c637_free);
            for (int y = 0; y < 512; y++) for (int x = 0; x < 1024; x++)
                if (s_c637_free[y][x] == 4) { s_c637_free[y][x] = 1; s_c690_zr[y][x] = 1; }
            packed = c637_pack(s_c637_n);
            for (uint32_t j = 0; packed && j < s_c637_n; j++) {
                if (s_c637_ex[j] >= 0) for (int r = 0; r < s_c637_eh[j]; r++) for (int c = 0; c < s_c637_ew[j]; c++) zr += s_c690_zr[s_c637_ey[j] + r][s_c637_ex[j] + c];
                for (int c = 0; c < 16; c++) zr += s_c690_zr[s_c637_cly[j]][s_c637_clx[j] + c];
            }
        }
        fprintf(stdout, "driver.chicago: C690 bus textures %s (%d halfwords on zero / edge texels)\n",
                !packed ? "do not fit" : zr ? "packed with the second choice" : "packed into the AI models' own texels only", zr);
    } else packed = c637_pack(s_c637_n);
    if (!packed) {
        fprintf(stdout, "driver.chicago: C637 the bus's textures (%u halfwords) do not fit the freed car texels of this level - normal traffic\n", (unsigned)texels);
        return;
    }
    if (!s_c637_mem) s_c637_mem = psx_mod_alloc_guest_memory(20480u, 16u);
    if (!s_c637_grp) s_c637_grp = psx_mod_alloc_guest_memory(24u * SPC_BUF_MAX, 16u);
    if (!s_c637_zone) s_c637_zone = psx_mod_alloc_guest_memory(3600u, 16u);
    if (!s_c637_mem || !s_c637_grp || !s_c637_zone) { fprintf(stdout, "driver.chicago: C637 no guest memory\n"); return; }
    for (uint32_t j = 0; j < s_c637_n; j++) {
        memcpy(s_c637_clut[j], blk + 256u * 128u / 2u + 32u * j, 32u);
        for (int r = 0; r < s_c637_eh[j]; r++)
            memcpy(s_c637_epx[j] + s_c637_ew[j] * r, blk + 128u * (uint32_t)(s_c637_ev0[j] + r) + 2u * (uint32_t)(s_c637_eu0[j] / 4), 2u * (uint32_t)s_c637_ew[j]);
    }
    c637_remap(tmp, sizes[0], (uint32_t)slot[0], (uint32_t)slot[1], s_c637_n, 1);
    if (sizes[2]) c637_remap(tmpl, sizes[2], (uint32_t)slot[0], (uint32_t)slot[1], s_c637_n, 1);
    if (c659) {                                          /* C659: the bus's UNDER polygons -> this map's UNDER */
        int sb[4] = { 255, -1, 255, -1 };
        c659_polys(tmp, sizes[0], sb, 0);
        if (sizes[2]) c659_polys(tmpl, sizes[2], sb, 0);
        if (sb[1] > sb[0] && sb[3] > sb[2]) {
            uint32_t nc = c659_polys(tmp, sizes[0], sb, 1), nl = sizes[2] ? c659_polys(tmpl, sizes[2], sb, 1) : 0u;
            fprintf(stdout, "driver.chicago: C659 bus underside: %u + %u (low) polygons, UV box u %d..%d v %d..%d -> this map's UNDER page %d "
                    "detail %d u %d..%d v %d..%d\n", (unsigned)nc, (unsigned)nl, sb[0], sb[1], sb[2], sb[3], s_c659_pg, s_c659_tx,
                    s_c659_box[0], s_c659_box[1], s_c659_box[2], s_c659_box[3]);
        }
    } else if (c659_on())
        fprintf(stdout, "driver.chicago: C659 no car UNDER found on this map's resident models - bus underside unchanged\n");
    c637_vram_put();
    uint32_t tpl = psx_mod_read_half(0x80086F30u) & ~0x19Fu;
    for (int k = 0; k < s_c637_npg; k++) {
        uint32_t pg = C637_PG0 - (uint32_t)k;
        s_c637_save_pgtp[k] = psx_mod_read_half(0x80086F30u + 2u * pg);
        psx_mod_write_half(0x80086F30u + 2u * pg, (uint16_t)(tpl | s_c637_pgtp[k]));
        for (uint32_t j = 0; j < 32u; j++) {
            s_c637_save_pgcl[k][j] = psx_mod_read_half(0x80087030u + 2u * (pg * 32u + j));
            uint32_t cw = j < s_c637_n ? ((uint32_t)s_c637_cly[j] << 6) | (uint32_t)(s_c637_clx[j] >> 4) : 0u;
            psx_mod_write_half(0x80087030u + 2u * (pg * 32u + j), (uint16_t)cw);
        }
    }
    s_c637_mc = s_c637_mem; s_c637_md = s_c637_mc + ((sizes[0] + 3u) & ~3u); s_c637_ml = s_c637_md + ((sizes[1] + 3u) & ~3u);
    spc_put_model(s_c637_mc, tmp, sizes[0]);
    if (sizes[1]) spc_put_model(s_c637_md, parts[1], sizes[1]); else s_c637_md = 0;
    if (sizes[2]) spc_put_model(s_c637_ml, tmpl, sizes[2]); else s_c637_ml = 0;
    s_c637_vx = s_c637_ex[0]; s_c637_vy = s_c637_ey[0];
    for (uint32_t i = 0; i < 25u; i++) memcpy(&s_c637_cos[i], cosr + 4u * i, 4);
    /* zone rows 1..4 of the new block = the bus (row 5 is filled from the level's at every swap) */
    for (uint32_t k = 1; k <= 4u; k++) {
        for (uint32_t i = 0; i < 300u; i += 4u) { uint32_t w; memcpy(&w, zones + i, 4); psx_mod_write_word(s_c637_zone + 300u * (k - 1u) + i, w); }
        for (uint32_t i = 0; i < 420u; i += 4u) { uint32_t w; memcpy(&w, zones + 300u + i, 4); psx_mod_write_word(s_c637_zone + 1500u + 420u * (k - 1u) + i, w); }
    }
    /* the group (struct 1 as the builder's scratch, copied to 1..4 by the swap) */
    uint32_t sa1 = 0x800A1078u + 0x3Cu, st1[15];
    for (uint32_t i = 0; i < 15u; i++) st1[i] = psx_mod_read_word(sa1 + 4u * i);
    uint32_t ne = spc_build_group(s_c637_mc, sa1, s_c637_grp, SPC_BUF_MAX);
    for (uint32_t i = 0; i < 15u; i++) { s_c637_st[i] = psx_mod_read_word(sa1 + 4u * i); psx_mod_write_word(sa1 + 4u * i, st1[i]); }
    s_c637_box[0] = box[0] > 0 ? box[0] : 0; s_c637_box[1] = (int16_t)((uint32_t)box[1] & 0xFFFFu); s_c637_box[2] = (int16_t)((uint32_t)box[1] >> 16);
    s_c637_wheel = wheel;
    c637_swap();
    s_c637 = 1;
    uint32_t live = 0;
    for (uint32_t i = 0; i < 24u; i++) live += psx_mod_read_byte(0x80098950u + 0x50u * i + 1u) != 0u;
    fprintf(stdout, "driver.chicago: C637 bus (%s, city %d model %u) owns models 1..4 (%s map): %u texture entries in %d tpage(s), first at VRAM (%d, %d), "
            "%u CLUTs from (%d, %d), %u + %u + %u bytes, %u group entries, box %d / %d / %d, wheel %d, %u AI records live at the swap (frame %u)\n",
            bname, bc, (unsigned)bm, d1 ? "Driver 1" : "Driver 2", (unsigned)s_c637_n, s_c637_npg, s_c637_vx, s_c637_vy, (unsigned)s_c637_n, s_c637_clx[0], s_c637_cly[0],
            (unsigned)sizes[0], (unsigned)sizes[1], (unsigned)sizes[2], (unsigned)ne, (int)s_c637_box[0], (int)s_c637_box[1], (int)s_c637_box[2],
            (int)wheel, (unsigned)live, (unsigned)psx_mod_read_word(0x800970D8u));
    if (c637_log_on())
        for (uint32_t j = 0; j < s_c637_n; j++)
            fprintf(stdout, "driver.chicago: C637 entry %u: slot u %d..%d v %d..%d -> VRAM (%d, %d) %d x %d, page %u\n", (unsigned)j, s_c637_eu0[j],
                    s_c637_eu1[j], s_c637_ev0[j], s_c637_ev1[j], s_c637_ex[j], s_c637_ey[j], s_c637_ew[j], s_c637_eh[j], (unsigned)(C637_PG0 - (uint32_t)s_c637_epg[j]));
}
/* FUN_80016B24 entry (the spawn picker, before any spawn of the frame): load / re-swap */
static void c637_spawn_entry(void) {
    if (!c637_on()) return;
    int want = c637_active() && psx_mod_game_started();
    if (!want) { if (s_c637 == 1) c637_unload("cheat off"); return; }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (s_c637 == 0) c637_load();
    else if (s_c637 == 1 && psx_mod_read_word(0x800A1AB0u + 8u) != s_c637_mc) {   /* a restart reloaded the residents */
        c637_swap();
        if (c637_log_on()) fprintf(stdout, "driver.chicago: C637 residents reloaded: swapped again (frame %u)\n", (unsigned)fc);
    }
    s_c637_lastfc = fc;
}
/* every vblank (via c628_d1_vblank's caller): level end -> state reset; VRAM kept (re-upload after a texture reload) */
/* C690 (b): re-upload only the rects nobody else claimed (a texel on a second-choice zero texel that is neither 0 nor ours) */
static int c690_claimed(int x0, int y0, int w, int h, const uint16_t* px) {
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++) {
            int x = x0 + c, y = y0 + r;
            if (!s_c690_zr[y][x]) continue;
            uint16_t v = gpu_vram_peek(x, y);
            if (v && v != px[w * r + c]) return 1;
        }
    return 0;
}
static void c690_reput(void) {
    for (uint32_t j = 0; j < s_c637_n; j++) {
        if (s_c637_ex[j] >= 0 && !(s_c690_yield & (1ull << j)) && !vram_matches(s_c637_ex[j], s_c637_ey[j], s_c637_ew[j], s_c637_eh[j], s_c637_epx[j])) {
            if (c690_claimed(s_c637_ex[j], s_c637_ey[j], s_c637_ew[j], s_c637_eh[j], s_c637_epx[j])) {
                s_c690_yield |= 1ull << j;
                fprintf(stdout, "driver.chicago: C690 bus entry %u at VRAM (%d, %d) claimed by another upload - left to it\n", (unsigned)j, s_c637_ex[j], s_c637_ey[j]);
            } else vram_put(s_c637_ex[j], s_c637_ey[j], s_c637_ew[j], s_c637_eh[j], s_c637_epx[j]);
        }
        if (!(s_c690_yield & (1ull << (20u + j))) && !vram_matches(s_c637_clx[j], s_c637_cly[j], 16, 1, s_c637_clut[j])) {
            if (c690_claimed(s_c637_clx[j], s_c637_cly[j], 16, 1, s_c637_clut[j])) {
                s_c690_yield |= 1ull << (20u + j);
                fprintf(stdout, "driver.chicago: C690 bus CLUT %u at VRAM (%d, %d) claimed by another upload - left to it\n", (unsigned)j, s_c637_clx[j], s_c637_cly[j]);
            } else vram_put(s_c637_clx[j], s_c637_cly[j], 16, 1, s_c637_clut[j]);
        }
    }
}
static void c637_vblank(void) {
    if (!c637_on()) return;
    int in_level = s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX && psx_mod_game_started();
    if (!in_level) { if (s_c637 == 1) c637_unload("level left"); s_c637 = 0; return; }
    if (s_c637 != 1) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    static uint32_t lfc;
    if ((fc & 15u) == 0u && fc != lfc && !c637_vram_ok()) {
        if (c690_on()) { c690_reput(); lfc = fc; return; }
        c637_vram_put();
        if (c637_log_on()) fprintf(stdout, "driver.chicago: C637 bus VRAM re-uploaded (frame %u)\n", (unsigned)fc);
    }
    lfc = fc;
}
/* each game frame: bus cars get palette 0 (their textures are not palettised); after the physics: no damage texture shift */
static void c637_frame(void) {
    if (s_c637 != 1) return;
    for (uint32_t i = 1; i < 25u; i++) {
        uint32_t rec = 0x80098950u + 0x50u * (i - 1u);
        uint8_t cm = psx_mod_read_byte(rec + 0x10u);
        if (cm >= 1u && cm <= 4u && psx_mod_read_byte(rec + 0x11u)) psx_mod_write_byte(rec + 0x11u, 0u);
    }
}
/* C659 test aid CHI_C659_TEST=<d1>,<d2>,..[:<lateral>] (runner only, never in a probe): after physics, one bus (the first live AI
 * car of models 1..4) is put upside down d_k ahead of the player (<lateral> to the right), standing still, every frame; the
 * distance steps to the next d every 150 frames (frame counter 0x800970D8) -> the chase camera sees its underside at near / mid /
 * far (LOD) distances. Host-only test code. */
static void c659_test_frame(void) {
    static int on = -1, slot = 0, nd = 0; static double dl[8], lat;
    if (on < 0) {
        const char* e = getenv("CHI_C659_TEST"); on = e && *e;
        for (const char* c = e; on && c && *c && nd < 8; ) { dl[nd++] = atof(c); c = strpbrk(c, ",:"); if (!c || *c == ':') break; c++; }
        const char* c = on ? strchr(e, ':') : NULL; lat = c ? atof(c + 1) : 0.0;
        if (!nd) on = 0;
    }
    if (!on) return;
    double dist = dl[(psx_mod_read_word(0x800970D8u) / 150u) % (uint32_t)nd];
    if (slot) {
        uint8_t cm = psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)(slot - 1) + 0x10u);
        if (cm < 1u || cm > 4u || !psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)(slot - 1) + 1u)) slot = 0;
    }
    for (int i = 1; i < 20 && !slot; i++) {
        uint32_t rec = 0x80098950u + 0x50u * (uint32_t)(i - 1);
        uint8_t cm = psx_mod_read_byte(rec + 0x10u);
        if (cm >= 1u && cm <= 4u && psx_mod_read_byte(rec + 1u)) slot = i;
    }
    if (!slot) return;
    uint32_t p = 0x8009B0A4u, b = p + 0x18Cu * (uint32_t)slot;
    double fx = (int16_t)psx_mod_read_half(p + 8u) / 4096.0, fz = (int16_t)psx_mod_read_half(p + 20u) / 4096.0;
    int32_t px = (int32_t)psx_mod_read_word(p + 0x18u), py = (int32_t)psx_mod_read_word(p + 0x1Cu), pz = (int32_t)psx_mod_read_word(p + 0x20u);
    int32_t x = px + (int32_t)(dist * fx + lat * fz), z = pz + (int32_t)(dist * fz - lat * fx), y = py - (int32_t)atof(getenv("CHI_C659_TEST_UP") ? getenv("CHI_C659_TEST_UP") : "60");
    int32_t q[4];
    for (int k = 0; k < 4; k++) q[k] = (int32_t)psx_mod_read_word(p + 0x30u + 4u * (uint32_t)k);
    /* q * r, r = 180 deg about the car's forward axis (default) or CHI_C659_TEST_PITCH deg about its lateral axis (nose up:
     * the underside faces the chase camera) */
    static double rq[4] = { 0, 0, 1, 0 }; static int rinit;
    if (!rinit) { rinit = 1; const char* e = getenv("CHI_C659_TEST_PITCH"); if (e && *e) { double a = atof(e) * 3.14159265358979 / 360.0; rq[0] = sin(a); rq[1] = 0; rq[2] = 0; rq[3] = cos(a); } }
    double ax = q[0], ay = q[1], az = q[2], aw = q[3], bx = rq[0], by = rq[1], bz = rq[2], bw = rq[3];
    int32_t qf[4] = { (int32_t)(aw * bx + ax * bw + ay * bz - az * by), (int32_t)(aw * by - ax * bz + ay * bw + az * bx),
                      (int32_t)(aw * bz + ax * by - ay * bx + az * bw), (int32_t)(aw * bw - ax * bx - ay * by - az * bz) };
    int32_t w[16] = { x, y, z, x * 16, y * 16, z * 16, qf[0], qf[1], qf[2], qf[3], 0, 0, 0, 0, 0, 0 };
    for (int k = 0; k < 16; k++) psx_mod_write_word(b + 0x18u + 4u * (uint32_t)k, (uint32_t)w[k]);
}
static void c637_post_physics(void) {
    if (s_c637 != 1) return;
    c659_test_frame();
    for (uint32_t i = 1; i < 25u; i++) {
        uint8_t cm = psx_mod_read_byte(0x80098950u + 0x50u * (i - 1u) + 0x10u);
        if (cm < 1u || cm > 4u) continue;
        uint32_t b = 0x800AF97Au + 0x96u * i;
        for (uint32_t k = 0; k < 0x96u; k += 2u) if (psx_mod_read_half(b + k)) psx_mod_write_half(b + k, 0u);
    }
}
/* cbx_vblank: CBXT 1..4 = the bus's box */
static void c637_cbx(int16_t want[24]) {
    if (s_c637 != 1) return;
    for (int m = 1; m <= 4; m++) { want[4 * m] = (int16_t)s_c637_box[0]; want[4 * m + 1] = (int16_t)s_c637_box[1]; want[4 * m + 2] = (int16_t)s_c637_box[2]; }
}
/* DrawCarWheels hook: the bus's wheel size for models 1..4 (1 = handled) */
static int c637_wheel(uint32_t car, uint32_t model, int* ws) {
    if (s_c637 != 1 || !car || model < 1u || model > 4u || s_c637_wheel <= 20 || s_c637_wheel >= 300) return 0;
    *ws = (int)s_c637_wheel;
    return 1;
}
/* Driver 2 maps: traffic never picks model 5 (the region / mission special) while the buses own 1..4 */
static void c637_spawn_table(uint32_t cs, uint8_t sp[16]) {
    if (s_c637 != 1 || cs != 4u) return;
    for (int i = 0; i < 16; i++) sp[i] = (uint8_t)(2 + i % 3);
}
