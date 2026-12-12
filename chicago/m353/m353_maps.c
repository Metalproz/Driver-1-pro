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
    return 0;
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
static const MenuRow* m353_page_rows(int* n) { if (!s_m353_n) m353_page_build(); *n = s_m353_n; return s_m353_rows; }
static int m353_first_virt(void) {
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
    if (!m353_on() || s_page != M353_PAGE) return -1;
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
