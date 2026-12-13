/* #353 MAPS (Infrastructure #353, 09.12.; user request '#349 MAPS': every Driver 2 map under the Driver 2 category, named like
 * "Chicago MP map", traffic in every multiplayer map, Rio Track grey in Survival, not its MP variant; NOTES '#353').
 * Included by driver_chicago.c after chicago/c562/c562_spawn.c (C562Spot, the start-point state); prototypes + M353_PAGE /
 * M353_VCODE / D2C_MP0.. live in driver_chicago.c. Runtime switch CHI_353_MP=1 (default OFF): without it no MP
 * set is probed, the Driver 2 page has no extra row, nothing below runs (byte-identical behaviour).
 *
 * Asset sets (build_package MP_CITIES, s_d2c ids): 4 Chicago MP map (assets/chicago_mp/), 5 Havana MP map, 6 Las Vegas MP map,
 * 7 Rio MP map, 8 Rio Track (= Rio's MP set, slot rio_mp/track.bin: the Mountain Track start). Levels = Driver 2's MLEVELS /
 * MNLEVELS <CITY>.LEV (REDRIVER2 system.c SetCityType CITYTYPE_MULTI_DAY / _NIGHT), converted with CHI_349_MP=1. Parent city
 * (d2_parent) = songs, skies, glows, car lists, Survival score table; the story-coordinate modules (C240 events, C528 / C529,
 * C587, C590, C383, U2 ambience) key on the set id and stay off (REDRIVER2 event.c SetUpEvents: no events without spooling).
 * Beyond Driver 2 (Strategy 08.12., within the user's request): Free Ride + Survival on the MP maps with traffic and cops (Driver 2:
 * civ cars only in 1-player GAME_SECRET), the other arenas as start points (C562 rows).
 *
 * Menu: page 1 (Driver 2 cities) gets the row "Driver 2 MP maps" -> page M353_PAGE (Chicago MP map, Havana MP map, Las Vegas MP
 * map, Rio MP map, Rio Track, "Driver 2 cities"). Labels in guest memory (MENU_STR is full).
 *
 * Replays: variant nibble 10 (replay header 0x80097644 bits 12-15; 10..12 were never written) = "an MP set: see the tape". The
 * extension lives in Driver 1's replay tape struct (*0x80097668 = 0x801FD524, inside the 0x3444-byte tape MCARD saves / loads):
 * its ushort +0x12 carries Driver 1's weather bits 0-2 (FUN_8001AE7C writes the whole ushort at a game start, FUN_8001AECC reads
 * bits 0 / 1 at a replay start); bits 3-15 are free and 0 in every older tape. Ours: bits 3-6 set id, 7 night, 8-10 the C562
 * start row, 11-15 magic 0x15. Old saved replays (nibble 0..9) are untouched. VARIANT_WORD (save states) = 0x56 << 24 | 10 |
 * ext << 4. PS1 path (M8): the tape bits + the header nibble are guest data already; host-only = the plugin's set choice. */
#define M353_MAGIC  0x15u
static int m353_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_353_MP"); v = e && *e == '1'; } return v; }
static int m353_any(void) { for (int c = D2C_MP0; c < D2C_NSET; c++) if (s_have_city[c]) return 1; return 0; }
static int m353_set_of(int v) { int id = d2_id_of(v); return id >= D2C_MP0 ? id : -1; }
static int m859_on(void);                                 /* C859 (#360): one entry per arena, see the end of this file */
static uint32_t m859_label(const char* s);
static const MenuRow* m859_page_rows(int pg, int* n);

/* ---- labels (guest memory) ------------------------------------------------------------------------------------------------ */
static const char* const s_m353_lab[7] = { "Driver 2 MP maps", "Chicago MP map", "Havana MP map", "Las Vegas MP map", "Rio MP map",
                                           "Rio Track", "Driver 2 cities" };
static uint32_t s_m353_str[7];
static uint32_t m353_label(const char* s) {
    if (!s) return 0;
    if (!s_m353_str[0]) {
        uint32_t blk = psx_mod_alloc_guest_memory(128u, 16u), at = blk;
        if (!blk) return 0;
        for (int i = 0; i < 7; i++) { s_m353_str[i] = at; at = cm_str(at, s_m353_lab[i]); }
    }
    for (int i = 0; i < 7; i++) if (!strcmp(s, s_m353_lab[i])) return s_m353_str[i];
    return m859_label(s);                                 /* C859: the arena rows */
}
/* ---- the MP page ---------------------------------------------------------------------------------------------------------- */
static MenuRow s_m353_rows[D2C_NSET - D2C_MP0 + 1];
static int s_m353_n;
static void m353_page_build(void) {
    int n = 0;
    for (int c = D2C_MP0; c < D2C_NSET; c++) {
        MenuRow r = { { NOP_FN, NOP_FN, NOP_FN }, s_m353_lab[1 + c - D2C_MP0], 0, R_GREY, -1, -1 };
        if (s_have_city[c]) { r.fn[0] = 0x001C4610u; r.fn[1] = 0x001C4668u; r.fn[2] = 0x001C444Cu; r.kind = R_CITY; r.virt = s_d2_virt[c]; r.city = 3; }
        s_m353_rows[n++] = r;
    }
    MenuRow b = { { NOP_FN, NOP_FN, NOP_FN }, "Driver 2 cities", 0, R_PAGE, -1, 101 };
    s_m353_rows[n++] = b;
    s_m353_n = n;
}
static const MenuRow* m353_page_rows(int* n) {
    if (m859_on()) return m859_page_rows(s_page == M859_PAGE, n);   /* C859: one row per arena, two pages */
    if (!s_m353_n) m353_page_build(); *n = s_m353_n; return s_m353_rows;
}
static int m353_first_virt(void) {
    if (m859_on()) { int n; const MenuRow* r = m859_page_rows(s_page == M859_PAGE, &n); if (n && r[0].virt >= 0) return r[0].virt; }
    for (int c = D2C_MP0; c < D2C_NSET; c++) if (s_have_city[c]) return s_d2_virt[c];
    return V_CHICAGO;
}

/* ---- start points (C562 rows 2..): the set's other arenas, D1 units (worldscale of the story city; MISSIONS.BLK 2-player
 * Take a Ride / CTF / checkpoint / secret starts, devtest/infra349/inventory.json); cop = a Survival cop on a drivable line
 * (survcop.py) where 6000 behind is water (0 = C562's 6000 behind) ------------------------------------------------------------- */
typedef struct { int8_t set; const char* name; int32_t x, z, rot, cx, cz, crot; } M353Spot;
static const M353Spot s_m353_spots[] = {
    { 4, "Cabrini Green",  272641, -688564,    0, 275906, -691829, 3584 },   /* region 104, CTF 352 (behind = the lake) */
    { 5, "Old Havana",     392112,  -44731, 1025,      0,       0,    0 },   /* region 108, CTF 360 */
    { 6, "Lakes",          -46202,  306164,    0,      0,       0,    0 },   /* region 845, the oval, CTF 368 */
    { 6, "Ghost Town",      27042,  647217, 3070,      0,       0,    0 },   /* region 942, CTF 369 */
    { 6, "North Vegas",    330670,  646450,    0,      0,       0,    0 },   /* region 977, 2P checkpoint 245 */
    { 7, "Flamengo",       257074,   84554, 3070,      0,       0,    0 },   /* region 135 */
    { 8, "Circuit",       -320312, -348225, 2050,      0,       0,    0 },   /* region 58, secret race 482 / 483 */
};
static const C562Spot* m353_spot(int set, int slot) {     /* slot 1.. = rows 2.. */
    static C562Spot one[(int)(sizeof s_m353_spots / sizeof s_m353_spots[0])];
    int k = 0;
    for (int i = 0; i < (int)(sizeof s_m353_spots / sizeof s_m353_spots[0]); i++)
        if (s_m353_spots[i].set == set && ++k == slot) {
            C562Spot s = { (int8_t)(100 + set), s_m353_spots[i].name, s_m353_spots[i].x, s_m353_spots[i].z, s_m353_spots[i].rot };
            one[i] = s;
            return &one[i];
        }
    return NULL;
}
static int m353_cop(const C562Spot* sp, int32_t* cx, int32_t* cz, int32_t* crot) {
    for (int i = 0; sp && i < (int)(sizeof s_m353_spots / sizeof s_m353_spots[0]); i++)
        if (s_m353_spots[i].name == sp->name && (s_m353_spots[i].cx || s_m353_spots[i].cz)) {
            *cx = s_m353_spots[i].cx; *cz = s_m353_spots[i].cz; *crot = s_m353_spots[i].crot;
            return 1;
        }
    return 0;
}
/* the highlighted list row's MP set (-1 none) */
static int m353_row_set(void) {
    if (!m353_on() || (s_page != M353_PAGE && !(s_page == M859_PAGE && m859_on()))) return -1;
    int n; const MenuRow* rows = page_rows(&n);
    uint32_t cur = psx_mod_read_word(MENU_CURSOR);
    return cur < (uint32_t)n && rows[cur].kind == R_CITY ? m353_set_of(rows[cur].virt) : -1;
}

/* ---- replay / state extension ------------------------------------------------------------------------------------------- */
static uint32_t m353_ext(void) {                          /* set | night << 4 | start row << 5 */
    int set = d2_id_of(s_virtual);
    int pick = (s_c562_map == 100 + set && s_c562_pick > 0 && s_c562_pick < 8) ? s_c562_pick : 0;
    return (uint32_t)set | (s_chi_night ? 0x10u : 0u) | ((uint32_t)pick << 5);
}
static uint32_t m353_tape_ptr(void) {
    uint32_t p = psx_mod_read_word(0x80097668u);
    return (p & 0x1FFFFFu) >= 0x1000u && (p & 0x1FFFFFu) < 0x200000u - 0x20u ? (p | 0x80000000u) : 0u;
}
/* live game, MP set: the extension into the tape (bits 3-15 of +0x12; Driver 1's bits 0-2 kept) */
static void m353_tape_write(void) {
    uint32_t p = m353_tape_ptr();
    if (!p) return;
    uint32_t e = m353_ext(), h = psx_mod_read_half(p + 0x12u);
    uint32_t want = (h & 7u) | ((e & 0xFu) << 3) | (((e >> 4) & 1u) << 7) | (((e >> 5) & 7u) << 8) | (M353_MAGIC << 11);
    if (h != want) psx_mod_write_half(p + 0x12u, (uint16_t)want);
}
/* replay start: the tape's extension (0 = none / not ours) */
static uint32_t m353_tape_read(void) {
    uint32_t p = m353_tape_ptr();
    if (!p) return 0u;
    uint32_t h = psx_mod_read_half(p + 0x12u);
    if ((h >> 11) != M353_MAGIC) return 0u;
    return ((h >> 3) & 0xFu) | (((h >> 7) & 1u) << 4) | (((h >> 8) & 7u) << 5);
}
static void m353_apply(uint32_t ext, const char* why) {
    int set = (int)(ext & 0xFu), night = (int)((ext >> 4) & 1u), pick = (int)((ext >> 5) & 7u);
    if (!m353_on() || set < D2C_MP0 || set >= D2C_NSET || !s_have_city[set]) {
        fprintf(stdout, "driver.chicago: #353 %s: MP set %d not in this package\n", why, set); fflush(stdout);
        return;
    }
    if (d2_id_of(s_virtual) != set) select_virtual(s_d2_virt[set]);
    s_chi_night = night; s_la_day = 0; s_slot_chicago = 1;
    if (pick) { s_c562_pick = pick; s_c562_map = 100 + set; s_c562_surv = surv_game(); s_c562_logged = 0; }
    fprintf(stdout, "driver.chicago: level variant MP %s %s, start row %d (%s)\n", s_d2c[set].name, night ? "night" : "day", pick + 1, why);
    fflush(stdout);
    level_entry_apply();
}

/* ---- C859 (#360, user 12.12., snap 'd2 cities 77b' 20261212-151240: the map screen shows two islands, only one reachable) ----
 * Runtime CHI_C859=1 (needs CHI_353_MP=1; default OFF = #353's five rows). Driver 2 loads ONE arena per MP mission
 * (REDRIVER2 mission.c:489-499 multiplayerregions[0] = MissionHeader->region, doSpooling = 0; map.c:418-427 the 2 x 2 regions
 * around it), our MP levels hold every arena of the city. With the switch the MP pages list one entry per arena (names = #349's
 * inventory, cityprofile.MP_349): page M353_PAGE = Chicago 2, Havana 2, Rio 2 + "More MP maps", page M859_PAGE = Las Vegas 4 +
 * the Rio tracks 2 (MENU_MAX_ROWS = 9). An entry = (set, start row): row 0 = the level's start (the first arena), row k = #353's
 * arena start k (s_m353_spots: D2's MISSIONS.BLK 2-player Take a Ride / CTF / checkpoint starts), stored like a C562 pick, so the
 * replay tape / save-state extension (set | night | start row) carries the arena unchanged. C562's start-point screen stays off
 * on these rows (the other arenas were its only MP rows). Map screen + minimap: every lump tile outside the arena's tiles
 * (c859/tiles.py, C856 paint frame) shows tile 0 (empty in all four MP lumps), patched in the heap copy of the lump
 * (*0x800975F8, read by LoadMapTile 0x80056278) each game frame (GlobalTimeStep). PS1 path (M8): the tile-table patch is a guest data write
 * (a per-arena table in the city data block + a few guest instructions); host-only today like the menu code. */
static int m859_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C859"); v = e && *e == '1'; } return v && m353_on(); }
typedef struct { int8_t set, pick, page; const char* label; int8_t tx0, ty0, tx1, ty1; } M859Arena;
static const M859Arena s_m859[] = {
    { 4, 0, 0, "Chicago: River North",    8,  5, 10,  7 },   /* region 198 */
    { 4, 1, 0, "Chicago: Cabrini Green",  2,  7,  4,  9 },   /* region 104 */
    { 5, 0, 0, "Havana: Plaza",           1,  7,  3,  9 },   /* region 55 (Plaza de la Revolucion) */
    { 5, 1, 0, "Havana: Old Havana",      4, 12,  6, 14 },   /* region 108 */
    { 7, 0, 0, "Rio: Centro",            14,  6, 16,  8 },   /* region 203 */
    { 7, 1, 0, "Rio: Flamengo",           9,  8, 11, 10 },   /* region 135 */
    { 6, 0, 1, "Las Vegas: Downtown",    15,  5, 18,  7 },   /* region 882 */
    { 6, 1, 1, "Las Vegas: Lakes",       14,  0, 16,  2 },   /* region 845 (the oval) */
    { 6, 2, 1, "Las Vegas: Ghost Town",  18,  1, 20,  3 },   /* region 942 */
    { 6, 3, 1, "Las Vegas: North Vegas", 19,  4, 20,  6 },   /* region 977 */
    { 8, 0, 1, "Rio: Mountain Track",    11,  1, 13,  3 },   /* region 156 (secret track) */
    { 8, 1, 1, "Rio: Circuit",            4,  1,  6,  3 },   /* region 58 (secret track) */
};
#define M859_N ((int)(sizeof s_m859 / sizeof s_m859[0]))
static const char* const s_m859_extra[2] = { "More MP maps", "Driver 2 MP maps" };
static uint32_t s_m859_str[M859_N + 2];
static uint32_t m859_label(const char* s) {
    if (!s || !m859_on()) return 0;
    if (!s_m859_str[0]) {
        uint32_t blk = psx_mod_alloc_guest_memory(512u, 16u), at = blk;
        if (!blk) return 0;
        for (int i = 0; i < M859_N; i++) { s_m859_str[i] = at; at = cm_str(at, s_m859[i].label); }
        for (int i = 0; i < 2; i++) { s_m859_str[M859_N + i] = at; at = cm_str(at, s_m859_extra[i]); }
    }
    for (int i = 0; i < M859_N; i++) if (s == s_m859[i].label) return s_m859_str[i];
    for (int i = 0; i < 2; i++) if (s == s_m859_extra[i]) return s_m859_str[M859_N + i];
    return 0;
}
static MenuRow s_m859_rows[2][MENU_MAX_ROWS];
static int8_t s_m859_arena[2][MENU_MAX_ROWS];
static int s_m859_n[2] = { -1, -1 };
static const MenuRow* m859_page_rows(int pg, int* n) {
    if (s_m859_n[pg] < 0) {
        int k = 0;
        for (int i = 0; i < M859_N && k < MENU_MAX_ROWS - 2; i++) {
            if (s_m859[i].page != pg) continue;
            int c = s_m859[i].set;
            MenuRow r = { { NOP_FN, NOP_FN, NOP_FN }, s_m859[i].label, 0, R_GREY, -1, -1 };
            if (s_have_city[c]) { r.fn[0] = 0x001C4610u; r.fn[1] = 0x001C4668u; r.fn[2] = 0x001C444Cu; r.kind = R_CITY; r.virt = s_d2_virt[c]; r.city = 3; }
            s_m859_arena[pg][k] = (int8_t)i;
            s_m859_rows[pg][k++] = r;
        }
        if (pg == 0) {
            MenuRow m = { { NOP_FN, NOP_FN, NOP_FN }, s_m859_extra[0], 0, R_PAGE, -1, 100 + M859_PAGE };
            MenuRow b = { { NOP_FN, NOP_FN, NOP_FN }, "Driver 2 cities", 0, R_PAGE, -1, 101 };
            s_m859_arena[pg][k] = -1; s_m859_rows[pg][k++] = m;
            s_m859_arena[pg][k] = -1; s_m859_rows[pg][k++] = b;
        } else {
            MenuRow b = { { NOP_FN, NOP_FN, NOP_FN }, s_m859_extra[1], 0, R_PAGE, -1, 100 + M353_PAGE };
            s_m859_arena[pg][k] = -1; s_m859_rows[pg][k++] = b;
        }
        s_m859_n[pg] = k;
    }
    *n = s_m859_n[pg];
    return s_m859_rows[pg];
}
/* the highlighted row's arena (index into s_m859), -1 none */
static int m859_cursor_arena(void) {
    if (!m859_on() || (s_page != M353_PAGE && s_page != M859_PAGE)) return -1;
    int pg = s_page == M859_PAGE, n;
    m859_page_rows(pg, &n);
    uint32_t cur = psx_mod_read_word(MENU_CURSOR);
    return cur < (uint32_t)n && s_m859_rows[pg][cur].kind == R_CITY ? s_m859_arena[pg][cur] : -1;
}
/* the Day/Night screen opened from an arena row: that arena's start, as a C562 pick (0 = the level's own start) */
static void m859_dn_open(void) {
    int a = m859_cursor_arena();
    if (a < 0) return;
    s_c562_map = 100 + s_m859[a].set; s_c562_pick = s_m859[a].pick; s_c562_surv = c562_game() == 2; s_c562_logged = 0;
    fprintf(stdout, "driver.chicago: C859 MP map '%s' (set %d, start row %d)\n", s_m859[a].label, s_m859[a].set, s_m859[a].pick + 1);
    fflush(stdout);
}
/* every game frame on an MP set: lump tiles outside the arena -> tile 0 (empty) */
static void m859_frame(void) {
    static uint32_t s_done_lump; static int s_done_a = -1, s_logged;
    if (!m859_on()) return;
    int set = m353_set_of(s_virtual);
    if (set < 0) return;
    int pick = (s_c562_map == 100 + set && s_c562_pick > 0 && s_c562_pick < 8) ? s_c562_pick : 0, a = -1;
    for (int i = 0; i < M859_N; i++) if (s_m859[i].set == set && s_m859[i].pick == pick) a = i;
    if (a < 0) return;
    /* the four MP lumps (polish_map F = 1): tiles across x down, data start = behind the table + 8 + CLUT (tile 0 is stored first) */
    static const int across[4] = { 21, 11, 21, 18 }, ntiles[4] = { 252, 187, 189, 234 }, data_at[4] = { 544, 416, 420, 508 };
    int L = set == 8 ? 3 : set - D2C_MP0;
    uint32_t lump = psx_mod_read_word(0x800975F8u);     /* LoadMapTile 0x80056278: tile = lump + (s16)lump[tx + ty * across] */
    if (((lump >> 24) != 0x80u && (lump >> 24) != 0u) || (lump & 3u) || (lump & 0x00FFFFFFu) >= 0x200000u || (lump & 0x00FFFFFFu) < 0x10000u) return;
    lump = (lump & 0x00FFFFFFu) | 0x80000000u;
    uint32_t e = psx_mod_read_half(lump);
    if ((int)e != data_at[L]) return;                     /* not this MP lump (tile 0's offset = the first data byte) */
    int n = 0;
    for (int t = 1; t < ntiles[L]; t++) {
        int tx = t % across[L], ty = t / across[L];
        if (tx >= s_m859[a].tx0 && tx <= s_m859[a].tx1 && ty >= s_m859[a].ty0 && ty <= s_m859[a].ty1) continue;
        if (psx_mod_read_half(lump + 2u * (uint32_t)t) != e) { psx_mod_write_half(lump + 2u * (uint32_t)t, (uint16_t)e); n++; }
    }
    if (n && (lump != s_done_lump || a != s_done_a) && s_logged++ < 20) {
        fprintf(stdout, "driver.chicago: C859 minimap / map screen: only '%s' (%d tiles blanked, lump %08X)\n", s_m859[a].label, n, (unsigned)lump);
        fflush(stdout);
    }
    s_done_lump = lump; s_done_a = a;
}
