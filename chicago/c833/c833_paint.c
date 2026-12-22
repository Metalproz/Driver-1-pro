/* C833 / C834 (Infrastructure #350, 08.12.): the player's car paint in Free Ride / Survival (runtime, default OFF).
 * #included by driver_chicago.c after c562_spawn.c (uses s_cars, s_car_sel, s_pack, ASSET_ROOT, c562_game, c561_mission_row).
 * Data: assets/cars/c833_paint.bin (package CHI_C833_PAL=1, chicago/c833/c833_paint.py): per car pack the variant CLUTs of its
 * palettised textures (lump 25 / PALLET, matched to the pack's own CLUT slots), the original game's default paint and the
 * paints that never appear on traffic. Numbering v: 0 = base (the pack as built), v >= 1 = lump 25 entry v - 1.
 *  - CHI_C833=1 (fix, Driver 2's own rule): a Driver 2 civilian model picked as the car gets the city's Take a Drive paint
 *    (REDRIVER2 mission.c LoadMission palette = MissionHeader->playerCarColour, kept for wantedCar 1..4 by the car select;
 *    MISSIONS.BLK 50 / 52 / 54 / 56: Chicago 5 = dark grey on the Oldsmobile 442, Havana 0, Las Vegas 1, Rio 1). Cops,
 *    specials and every Driver 1 car stay as built (D2 forces palette 0 for them; Driver 1 player cars are not palettised).
 *  - CHI_C834=1 (BEYOND Driver 1 / Driver 2, user 08.12.): a traffic model picked as the car gets a paint its traffic never
 *    shows (Driver 2: palette 5, civ_ai.c PingInCivCar Random2 % 5; Driver 1: palette byte 5, FUN_800154A8 1 + fc % 4;
 *    Interview's resident 3: palette 5 only -> one of the other four); several candidates or none -> a random existing one.
 *    C834 wins over C833 for traffic models.
 * The running map's own Driver 2 car (C560's 0x80 row: Las Vegas / Rio = the civilian model 1, drawn from the shared civilian
 * CLUTs) loads its car pack instead when a paint applies (own CLUTs: traffic keeps its paints).
 * How: the pack's page block is copied into guest memory by pack_tex_entry before Driver 1's FUN_800516E4 uploads it; the
 * listed CLUTs of that block are replaced there (the restart re-read of page A goes through the same hook). Paint only, no
 * simulation state: replays / rewind unaffected. PS1 path (M8): the same CLUT copy into the CD-read block (pure data). */
static int c833_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C833"); v = e && *e == '1'; } return v; }
static int c834_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C834"); v = e && *e == '1'; } return v; }
static uint8_t* s_c833; static uint32_t s_c833_n; static int s_c833_tried;
static int s_c833_idx = -1, s_c833_v;                      /* the picked car (s_cars index) and its paint v (0 = as built) */
static uint32_t s_c833_seed;                               /* C869: one seed per car-menu visit (picture = car); 0 = the frame counter */
static int s_c833_own = -1;                                /* the row c833_own turned into the city's own car (C834 skips it) */
static const uint8_t* c833_find(const char* file, uint32_t* len) {
    if (!s_c833_tried) {
        s_c833_tried = 1;
        char path[256]; snprintf(path, sizeof path, "%scars/c833_paint.bin", ASSET_ROOT);
        FILE* f = fopen(path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
            if (sz > 12 && sz < (4 << 20) && (s_c833 = (uint8_t*)malloc((size_t)sz)) != NULL) s_c833_n = (uint32_t)fread(s_c833, 1, (size_t)sz, f);
            fclose(f);
            if (s_c833 && (s_c833_n < 12u || memcmp(s_c833, "C833", 4))) { free(s_c833); s_c833 = NULL; s_c833_n = 0; }
        }
        fprintf(stdout, "driver.chicago: C833 paints %s (%u bytes)\n", s_c833 ? "loaded" : "missing", (unsigned)s_c833_n); fflush(stdout);
    }
    if (!s_c833) return NULL;
    char stem[32] = { 0 };
    size_t l = strcspn(file, ".");
    if (l >= sizeof stem) return NULL;
    memcpy(stem, file, l);
    uint32_t cnt = (uint32_t)le32(s_c833 + 8), p = 12u;
    for (uint32_t i = 0; i < cnt && p + 36u <= s_c833_n; i++) {
        const uint8_t* r = s_c833 + p;
        uint32_t sz = 36u + (uint32_t)r[35] * (4u + 32u * (uint32_t)r[34]);
        if (p + sz > s_c833_n) return NULL;
        if (!strncmp((const char*)r, stem, 32)) { *len = sz; return r; }
        p += sz;
    }
    return NULL;
}
static int c833_mode_ok(int mis) {                           /* Free Ride / Survival from the car list, no mission row / demo */
    return !mis && c562_game() != 0 && psx_mod_read_word(0x80096844u) != 1u;
}
static int c833_paint_for(int idx, int own) {                /* -> v (0 = as built) for car row idx (own = the city's own car) */
    if (idx < 0 || idx >= s_cars_n || (!c833_on() && !c834_on())) return 0;
    uint32_t len = 0;
    const uint8_t* r = c833_find(s_cars[idx].file, &len);
    if (!r) return 0;
    int dflt = r[32], mask = r[33], nv = r[34];
    if (c834_on() && mask && !own) {                         /* a picked traffic model: one of the paints its traffic never shows
                                                              * (Strategy 09.12.: not the city's own / start car = D2's own paint) */
        int c[8], n = 0;
        for (int v = 0; v <= nv && v < 8; v++) if (mask & (1 << v)) c[n++] = v;
        if (n == 1) return c[0];
        uint32_t h = (s_c833_seed ? s_c833_seed : psx_mod_read_word(0x800970D8u)) * 2654435761u ^ (uint32_t)idx * 40503u;
        return n ? c[(h >> 16) % (uint32_t)n] : (int)((h >> 16) % (uint32_t)(nv + 1));
    }
    return c833_on() ? dflt : 0;
}
/* C560's own row of a Driver 2 map -> its pack when that car gets a paint (raw = the picked row, idx = after c560_pick) */
static int c833_own(int raw, int idx, int mis) {
    s_c833_own = -1;
    if (idx >= 0 || raw < 0 || raw >= s_cars_n || s_cars[raw].game != 2u || !c833_mode_ok(mis)) return idx;
    if (c833_paint_for(raw, 1) <= 0) return idx;
    s_c833_own = raw;
    fprintf(stdout, "driver.chicago: C833 own car row %d -> its pack (paint)\n", raw); fflush(stdout);
    return raw;
}
static void c833_pick(int idx, int mis) {                    /* after pack_select on the car's cross */
    s_c833_idx = -1; s_c833_v = 0;
    if (!c833_mode_ok(mis) || idx < 0 || idx != s_car_sel || !s_pack) return;
    s_c833_v = c833_paint_for(idx, idx == s_c833_own);
    if (s_c833_v > 0) s_c833_idx = idx;
    if (c833_on() || c834_on())
        fprintf(stdout, "driver.chicago: C833 car %d '%s': paint v %d (%s)\n", idx, s_cars[idx].name, s_c833_v,
                s_c833_v <= 0 ? "as built" : idx == s_c833_own ? "own car, C833 default" : c834_on() ? "C834 / C833" : "C833 default");
    fflush(stdout);
}
/* C837 (#355, CHI_C837 only): a Driver 2 attract demo's car in its recorded paint. REDRIVER2 main.c InitGameVariables:
 * PlayerStartInfo[0] = &ReplayStreams[0].SourceType; State_GameInit -> InitPlayer(.., plStart->palette) (ATTRACT.400: 5,
 * 401: 4, 402 / 403: 2). c309_player_car sets the pack row + v (= that palette: lump 25 entry v - 1); the same CLUT copy as
 * C833 below (data: CHI_C833_PAL package; without it the pack stays as built). PS1 path (M8): the same pure-data copy. */
static int s_c837p_idx = -1, s_c837p_v;
static int c837_tex_block(int is_a, uint32_t blk) {
    if (s_c837p_v <= 0 || s_c837p_idx < 0 || s_c837p_idx != s_car_sel || !s_pack || !blk) return 0;
    if (psx_mod_read_word(0x80096844u) != 1u) return 0;   /* only while the attract demo runs */
    uint32_t len = 0;
    const uint8_t* r = c833_find(s_cars[s_c837p_idx].file, &len);
    if (!r) return 0;
    int nv = r[34], ne = r[35], v = s_c837p_v, done = 0;
    if (v > nv) return 0;
    uint32_t ncl = psx_mod_read_word(blk);
    const uint8_t* e = r + 36;
    for (int i = 0; i < ne; i++, e += 4u + 32u * (uint32_t)nv) {
        if ((e[0] != 0) != !is_a || e[1] >= ncl || e[1] >= 32u) continue;
        const uint8_t* c = e + 4 + 32 * (v - 1);
        for (int w = 0; w < 8; w++) psx_mod_write_word(blk + 4u + 32u * e[1] + 4u * (uint32_t)w, (uint32_t)le32(c + 4 * w));
        done++;
    }
    fprintf(stdout, "driver.chicago: C837 demo car pack page %c: %d CLUTs painted v %d\n", is_a ? 'A' : 'B', done, v); fflush(stdout);
    return 1;
}
static void c833_tex_block(int is_a, uint32_t blk) {        /* pack_tex_entry: the block is in guest memory at blk */
    if (c837_tex_block(is_a, blk)) return;
    if (s_c833_v <= 0 || s_c833_idx < 0 || s_c833_idx != s_car_sel || !s_pack || !blk) return;
    if (psx_mod_read_word(0x80096844u) == 1u || c562_game() == 0) return;   /* an attract demo / not Free Ride or Survival */
    int32_t sx, sz, sr;
    if (u2_start(&sx, &sz, &sr) || c309_start(&sx, &sz, &sr)) return;      /* a Driver 2 mission / demo car (C354 / C309 paint) */
    uint32_t len = 0;
    const uint8_t* r = c833_find(s_cars[s_c833_idx].file, &len);
    if (!r) return;
    int nv = r[34], ne = r[35], v = s_c833_v;
    if (v > nv) return;
    uint32_t ncl = psx_mod_read_word(blk);
    int done = 0;
    const uint8_t* e = r + 36;
    for (int i = 0; i < ne; i++, e += 4u + 32u * (uint32_t)nv) {
        if ((e[0] != 0) != !is_a || e[1] >= ncl || e[1] >= 32u) continue;
        const uint8_t* c = e + 4 + 32 * (v - 1);
        for (int w = 0; w < 8; w++) psx_mod_write_word(blk + 4u + 32u * e[1] + 4u * (uint32_t)w, (uint32_t)le32(c + 4 * w));
        done++;
    }
    fprintf(stdout, "driver.chicago: C833 pack page %c: %d CLUTs painted v %d\n", is_a ? 'A' : 'B', done, v); fflush(stdout);
}
