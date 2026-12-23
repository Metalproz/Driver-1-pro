/* driver_chicago_04_slot_carpacks.c: part 4 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - the Driver 2 city slot: level table, city assets, day / night sets (C147), damage and shadow tables
 *   - car packs CPK1 (C157, C177, C715, C790), Newtown's cop (C181), low-poly cars (C227)
 ==== C897 end of the part header ==== */
/* --- Chicago's own city slot (chicago-slot feature, 2026-10-13) ----------------
 * Chicago no longer replaces Los Angeles on the disc: CHICAGO.LEV lies past the disc
 * end (package overlay) and LA.LEV is original. The game resolves the 8 level files
 * once at boot into 0x800BE0A4 (32 B each: 4 x (absolute byte position, size), from
 * the LEV header, 0x800503xx). Chicago shares LA's city index 3 (it was tuned in LA's
 * slot: LA's music, night-only, LA's CITY switches); when Chicago is chosen the plugin
 * writes Chicago's 32 bytes into entry 3 (from assets/chicago_slot.bin, written by
 * build_package), else LA's own, and moves the Take a Ride player start in the
 * mission script (0x13 x z) from LA's to Chicago's. CHICAGO_FLAG_ADDR tells the exe's
 * area rule (and this plugin) that the loaded city is Chicago. */
#define LEVEL_LOC_TABLE     0x800BE0A4u
#define CHICAGO_FLAG_ADDR   0x8009788Cu   /* must match exe_patches.CHICAGO_FLAG_ADDR (S4a: RAM word gp+0x111C) */
#define SLOT_FILE           "mods/packages/driver.chicago/0.1.0/assets/chicago_slot.bin"
#define MISSION_LO          0x80120000u   /* the mission script (Take a Ride start seen at 0x8012A7A8) */
#define MISSION_HI          0x80140000u
#define MISSION_NUMBER      0x80096808u   /* Take a Ride: Miami 0x78/79, SF 0x7A/7B, LA 0x7C, NY 0x7D/7E */
#define NIGHT_FLAG          0x80096850u   /* mission script opcode 0x1F (exe 0x800689C8) */
static int s_slot_enabled, s_slot_chicago, s_la_saved, s_start_done, s_have_night, s_chi_night, s_have_music;
static int s_have_map, s_have_sky;
static uint32_t s_stable_end, s_carsets = 0x10303u;
static uint32_t s_dmg_civ[900], s_dmg_civ_n;        /* civ verts (75 words per model) + polys (105 per model); 3 or 5 models */
static uint32_t s_civ_block, s_pbuf;
static void specials_vblank(uint32_t cs, int frame);
static void spawn_table_write(uint32_t cs);
static int s_c747_live;                                    /* C747 (#277): Driver 2's Las Vegas x table in use (c504_bar_set restores it) */
static int s_c504_d1;                                      /* C504 (#176, c335_coplight.c): Driver 1 bar words / x table live (player's bar) */
static void c504_bar_city(void);
static void c504_keep_d1_siren(const uint8_t* spu);
static int c208_pending(void);                      /* C211 #40: a C208 pick sits in SPAWN / PALT for the picker's spawn */
/* C200 (Infrastructure #19 03.11.): the specials' swap / spawn-table / palette decisions run once per GAME FRAME (GlobalTimeStep
 * entry) instead of per vblank: per vblank they landed at another game-frame phase in a Quick Replay (special loaded at frame
 * 55 live vs 57 replay; model-5 palette byte cleared inside the physics live, a frame later in the replay) -> Chicago replays
 * with Nightmare (many respawns) diverged. CHI_C200=0: the old vblank timing. */
static int c200_on(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C200"); en = !(e && *e == '0'); }
    return en;
}
static uint32_t s_spc_cs, s_spc_free;                    /* C200: car set of the level (vblank caller); frames model 5 unused */
static int32_t s_spc_reach, s_player_reach;   /* R35: the loaded special's broad-phase extra reach over Driver 1's 209 / 585 (C42E PBS high half) */
static void sfx_vblank(uint32_t cs);
static uint8_t* s_sfx; static uint32_t s_sfx_n;
static uint32_t s_spc_valid, s_spc_cur, s_spc_wheel;
static uint32_t s_spc_unloadable;
static int32_t s_pps[2][2 + 12 * 4]; static uint32_t s_pps_n[2];   /* C138: "PPS1", 4, per choice {model, 4 x (x, z), box x / z, ratio} */
static int32_t s_sps[2][2 + 9 * 16]; static uint32_t s_sps_n[2];   /* C102: "SPS1", n, n x {model, 4 x (x, z)} */
static uint8_t* s_spc[4]; static uint32_t s_spc_n[4];   /* 2/3: the extra-draw levels (C101) */                 /* C42 r3 (b): civ zone rows / car polygon buffer in mod memory */
static uint32_t s_dmg_ply[720], s_dmg_ply_n;        /* C42E: player verts (300 words) + polys (420 words), D2 player cars */
static int32_t s_car_box[12]; static uint32_t s_car_box_n;
static int16_t s_car_whl[9]; static uint32_t s_car_whl_n;
/* Q45 B (Polish CHI_POLISH_SPECDMG, <lev>.spd.bin): "SPD1", n, DMG_OFF (64), n x {model, 256 B DentCar level row over the
 * special's clean polygon order (1 = shifts at level 2, 3 = none)}; LTAB row 5 takes the loaded special's row, the exe
 * (c42d DCAVE2, Q45 B) shifts row 5 by 64 instead of 128 */
static uint8_t s_spd[2][12u + 16u * 260u]; static uint32_t s_spd_n[2];   /* C460 (#164): room for 16 specials (was 16 + 4 x 260 = 4: the
 * converter writes 5 (Chicago, 1312 B) / 6 (Havana, Las Vegas, 1572 B) -> fread cut the file and spd_row lost models 4 / 12 = no
 * Q45 B damage shift on those specials). CHI_C460=1 reads the whole file; off = the old 1056-byte read, bit for bit. */
static int c460_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C460"); v = e && *e == '1'; } return v; }
static int32_t s_spt[2][3u + 3u * 16u + 1u]; static uint32_t s_spt_n[2];   /* + C165 Z block (CHI_POLISH_SPTZ): civ Z, n x Z */   /* C82: <lev>.spt.bin "SPT1", n, civ twist, n x {model, twist} */
static const uint8_t* spd_row(int t, uint32_t model) {
    const uint8_t* b = s_spd[t & 1];
    uint32_t n = s_spd_n[t & 1], cnt;
    if (n < 12u || memcmp(b, "SPD1", 4) != 0) return NULL;
    memcpy(&cnt, b + 4, 4);
    for (uint32_t i = 0; i < cnt && 12u + 260u * (i + 1u) <= n; i++) {
        uint32_t m; memcpy(&m, b + 12u + 260u * i, 4);
        if (m == model) return b + 16u + 260u * i;
    }
    return NULL;
}
/* C596 (Infrastructure #199 21.11., user probe 56 F5: 'after taking and damaging the secret car, a sprite glitch on top of its
 * hood'; p56 snaps 165611 / 165721 / 165746: Chicago, D2 model 12 Buick, a pixel block on the rear deck). C528's c528_fit_spc
 * (#183) fits Chicago's 152-polygon model 12 into Driver 1's 150 damage bytes by moving its two smallest polygons to the end of
 * the clean / damage blocks; every polygon after them moved down one or two indices, but the polygon-indexed tables of that
 * model did not: the Q45 B damage-level row (<lev>.spd.bin, LTAB row 5: which polygon shifts its UVs to the damaged texture)
 * and the 6 x 70 polygon zone lists (DentCar). Damage then shifted the wrong polygons' UVs (a polygon without a damaged
 * texture = the block of foreign texels) and dented zones landed on neighbours. CHI_C596=1 (runtime, default OFF): the same
 * permutation is applied to the zone lists (in the host asset copy, once, inside c528_fit_spc) and to the spd row whenever row
 * 5 is written for model 12. Host-only like C528's fit (M8: the converter writes the reordered tables). */
static int c596_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C596"); v = e && *e == '1'; } return v; }
static uint8_t s596_map[2][256]; static uint8_t s596_valid[2]; static int s596_cur_t;   /* per spc copy t: old polygon index -> new index */
static void c596_reordered(int t, const int* pick, int npick, int np, uint8_t* zones) {
    if (!c596_on() || t < 0 || t > 3 || np > 255 || npick < 1) return;
    uint8_t* map = s596_map[t & 1];      /* copies 2 / 3 (extra-draw levels) = the same model, same picks */
    int nk = 0, ex = 0;
    for (int k = 0; k < 256; k++) map[k] = (uint8_t)k;
    for (int k = 0; k < np; k++) {
        int is = 0; for (int j = 0; j < npick; j++) if (pick[j] == k) is = 1;
        if (is) { map[k] = (uint8_t)(np - npick + ex); ex++; } else map[k] = (uint8_t)nk++;
    }
    s596_valid[t & 1] = 1;
    int moved = 0;
    if (zones)                                            /* polygon zone lists: 6 x 70 bytes after the 300 vertex bytes, 0xFF ends a list */
        for (int z = 0; z < 6; z++)
            for (int i = 0; i < 70; i++) {
                uint8_t* p = zones + 300 + 70 * z + i;
                if (*p == 0xFFu) break;
                if (map[*p] != *p) { *p = map[*p]; moved++; }
            }
    fprintf(stdout, "driver.chicago: C596 special 12 (copy %d): polygon tables re-indexed (%d zone entries moved, picks %d / %d)\n",
            t, moved, pick[0], npick > 1 ? pick[1] : -1);
}
static void spd_write_row5(uint32_t blk, int t, uint32_t model) {
    const uint8_t* r = spd_row(t, model);
    uint8_t r596[256];
    if (r && model == 12u && c596_on() && s596_valid[t & 1]) {   /* C596: the row in C528's polygon order */
        memset(r596, 3, sizeof r596);
        for (int k = 0; k < 256; k++) r596[s596_map[t & 1][k]] = r[k];
        r = r596;
    }
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_Q45B"); on = !(e && *e == '0'); }
    for (uint32_t i = 0; i < 256u; i += 4u) {
        uint32_t w = 0x03030303u;
        if (r && on) memcpy(&w, r + i, 4);
        psx_mod_write_word(blk + 5u * 256u + i, w);
    }
}
/* C790 (Infrastructure #309): a city's assets load bumps s_c790_gen; with CHI_C790_ROWS (else CHI_C790) = 1 it joins the
 * level block's cache key (lvl_choice), so the block never keeps another city's player / AI damage-kind rows */
static uint32_t s_c790_gen;
static int c790_rows(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C790_ROWS"); if (!e || !*e) e = getenv("CHI_C790"); on = e && e[0] == '1'; }
    return on;
}
static uint8_t s_dmg_lvl[2304]; static uint32_t s_dmg_lvl_n, s_lvl_block;   /* C42 r3: D2 damage kinds, AI 1..3 + choices 0..3 */    /* C42 r3: wheel size (tread) per choice 0..3, AI 1..3 */   /* C42E: player choices 0..3: half x, y, z (D2 colBox x1.32) */
static uint32_t s_cos[2][250], s_cos_n[2];          /* C42/C53: cosmetics rows (8 or 10 x 100 B) day / night, car set 4 */
static uint8_t s_cyc[4][8 + 28 * 24]; static uint32_t s_cyc_n[4];
static uint8_t s_c746[4][8 + 60 * 16]; static uint32_t s_c746_n[4];   /* C746 (#277): CYP1 = cycling names + Driver 2 palettes */
/* C147 (3): per-time civilian sets (Driver 2: Las Vegas day 1/3/4, night 1/2/4): the package writes *_night assets only when
 * the night level's civilians differ; [0] day, [1] night; civ_time_select() copies the running time's set into the active
 * arrays (s_dmg_civ, s_dmg_lvl, s_car_whl) and the car-sound map. */
static uint32_t s_t_dmg_civ[2][900], s_t_dmg_civ_n[2]; static uint8_t s_t_dmg_lvl[2][2304]; static uint32_t s_t_dmg_lvl_n[2];
static int16_t s_t_car_whl[2][9]; static uint32_t s_t_car_whl_n[2]; static uint8_t s_sx_map_night[28]; static int s_sx_map_night_ok, s_civ_t = -1;   /* C147 (2): CYC1 per variant (day, night, xd day, xd night) */
static uint32_t s_chi_map[6];
static uint32_t s_map_cal[4];
static int16_t s_cbx[2][16][7]; static int s_cbx_n[2];   /* C150: car_cbx(_night).bin rows (Polish CBX1) */                       /* C154: MSZ, MBZ, MSX, MBX (mapcal.bin; 0 = Driver 1's formula) */
static uint32_t s_chi_entry[8], s_la_entry[8], s_night_entry[8], s_xd_entry[2][8];
static int s_have_xd, s_lvl_xd;   /* C101: extra-draw level pair in the package / the level table points at it */
/* C63 LA by Day (17.10.): the LA row gets Miami's confirm (Day/Night screen) when the package carries an LA day
 * level (sidecar words 29-36, build_package CHI_LA_DAY_LEV); "day" points level table entry 3 at it and plays
 * LA's Take a Ride (0x7C) with the night flag off, the day look (LOOK_CITY 0x7F), a day sky and song 2 */
static uint32_t s_laday_entry[8];
static int s_have_laday, s_la_day, s_have_laday_sky;
static int32_t s_la_start[2], s_chi_start[2], s_chi_start_n[2];   /* C156: day / night Take a Ride start */
#define START_HEADING       0x800C7030u     /* C156: the parsed script heading (case 0x34), copied to the car at level start */
static int s_have_rot;                                     /* C156: the sidecar carries the start heading (word 54) */

/* Levels that run in LA's city index 3 through LA's Take a Ride (user, 2026-10-13: two-page
 * city menu): the plugin points level table entry 3 at the chosen level and moves the start.
 * Driver 1's other level files (IVIEW 2, TRAIN 6, CREDITS = Newtown 7) keep their own
 * boot-time entries; forcing their own CITY into Take a Ride crashed (CITY 7), index 3 works. */
enum { V_LA = 0, V_CHICAGO = 1, V_IVIEW = 2, V_HAVANA = 4, V_TRAIN = 6, V_NEWTOWN = 7, V_VEGAS = 8, V_RIO = 9,
       V_CHIMP = 10, V_HAVMP = 11, V_VEGMP = 12, V_RIOMP = 13, V_RIOTRK = 14 };   /* #353: the MP sets 4..8 */   /* FLAT (4): not used (user R20, a
     * bare dev level); V_HAVANA / V_VEGAS / V_RIO = D2 cities (virtual, CITY 3: Q68 user 68 B; ids s_d2c) */
static int s_virtual = V_LA;
static int s_iv_sel;                                      /* C80: the selector's Interview is running (timer off) */
static int s_classic = 1;                  /* menu option: classic (5 rows) or pages */
static const int32_t s_level_start[8][2] = {      /* by level index (QA-2 13.10.; Newtown from its roads) */
    { 0, 0 }, { 0, 0 }, { -10500, -22144 }, { 0, 0 }, { 0, 4500 }, { 0, 0 }, { 25227, 29933 }, { 18000, 7500 },
};

static void preview_load(void);
/* M3: (re)load one city's asset set (0 Chicago, 1 Havana). Returns 0 when its slot sidecar is missing / short. */
static uint32_t s_sky_base = 13u, s_song_base = 8u;   /* SKY.BIN number of the city's day sky (+1 night, +2 rain); song */
static int32_t s_sea_y = -1084, s_start_rot;                       /* the city's water surface (y up), sidecar word 53 */
static void d2sf_unload(void);
static void sx_reset(void);
static int s_prev_have, s_prev_state;
static void preview_vblank(int chicago_row);
/* ---- C157 car packs (Infrastructure #4 31.10.; NOTES 'C157 design' / 'car pack file format CPK1') ----------------------
 * A pack replaces the player's car (resident 0 = lump 28 entry 5 + choice 0) through Driver 1's own loaders: H-tex (entry
 * FUN_800516E4: the special PAIR pages' blocks), H-model (entry FUN_8003BBF8: clean / damage / low pointers of model 0)
 * and the choice-0 rows of every per-choice table the plugin keeps (pack_apply_assets). Step (a): Driver 2 cities only.
 * Dev / test: CHI_CARPACK=<file.cpk>. Host-only (M8: the pack becomes a CD file; the CD read of the pair and lump 28 entry 5
 * point at it). */
static uint8_t* s_pack; static uint32_t s_pack_n, s_pack_gen;
static int s_pack_c210;                                 /* C210: the loaded pack is a scaled twin <stem>_x.cpk */
static uint32_t s_pack_mem, s_pack_blk;                 /* guest memory: models (32 KB) / one page block (40 KB) */
static uint32_t s_pack_mem_cap = 32768u, s_pack_blk_cap = 40960u;   /* C297 PACK: sized to the biggest listed pack */
static void c297_pack_caps(uint32_t* page, uint32_t* models);
static int32_t s_pair_a = -1, s_pair_b = -1;           /* the pair pages seen by H-tex at this level load */
static int chicago_active(void);
static const uint8_t* pack_chunk(const char* tag, uint32_t* size) {
    if (!s_pack || s_pack_n < 12u) return NULL;
    uint32_t n = (uint32_t)le32(s_pack + 8), p = 12u;
    for (uint32_t i = 0; i < n && p + 8u <= s_pack_n; i++) {
        uint32_t sz = (uint32_t)le32(s_pack + p + 4);
        if (p + 8u + sz > s_pack_n) return NULL;
        if (!memcmp(s_pack + p, tag, 4)) { if (size) *size = sz; return s_pack + p + 8; }
        p += 8u + ((sz + 3u) & ~3u);
    }
    return NULL;
}
static int pack_loaded(void) {
    static int init;
    if (!init) {
        init = 1;
        const char* e = getenv("CHI_CARPACK");
        FILE* f = e && *e ? fopen(e, "rb") : NULL;
        if (f) {
            fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
            if (sz > 12 && sz < (1 << 20) && (s_pack = (uint8_t*)malloc((size_t)sz)) != NULL) s_pack_n = (uint32_t)fread(s_pack, 1, (size_t)sz, f);
            fclose(f);
            if (s_pack && (s_pack_n < 12u || memcmp(s_pack, "CPK1", 4))) { free(s_pack); s_pack = NULL; s_pack_n = 0; }
            if (s_pack) { s_pack_gen++; fprintf(stdout, "driver.chicago: C157 car pack %s (%u bytes)\n", e, (unsigned)s_pack_n); }
        }
    }
    return s_pack != NULL;
}
/* C177 (Infrastructure #7): a pack also in a Driver 1 Take a Ride (Miami / SF / LA / NY), picked on that map's own car list */
static int s_pick_d1 = -1;                              /* the Driver 1 map the pack was picked for (index of CAR_CITY_ORDER d1), -1 = D2 */
static int d1_running(void);
static int c701_pack_live(void);                        /* C701 (#251, chicago/c701/c701_pick.c): an Undercover mission's beta car */
static int chi_c726n_pbuf(uint32_t* buf, uint32_t* cap);   /* #274 C726 NEIGH (chicago/c701/c726_neigh.c): garage polygon buffer */
static int c701_hdr_own(void);
static void c701_vblank(void);
static void c705_vblank(void);                             /* C705 (#254): beta menu music (chicago/c705/c705_music.c) */
static void c706c_vblank(void);                            /* C706 (#256): beta skies in classic levels (chicago/c706/c706_classic.c) */
static void c706c_parse(void);
static void c701_parse(uint32_t parsed, uint32_t a0);
static void c701_garage_frame(void);                  /* #255 C701 part B: the garage's car / camera / pad per game frame */
static void c701g_tex_block(int is_a, int32_t page, const uint8_t** c, uint32_t* n);   /* #259: garage pair pages (CLUT room) */
static void c833_tex_block(int is_a, uint32_t blk);         /* C833 / C834 (#350): the player car's paint (CHI_C833 / CHI_C834, default off) */
static int c833_own(int raw, int idx, int mis); static void c833_pick(int idx, int mis);
static int c838_top(int game, int city, int first, int n); static void c838_own(int raw, int idx, int mis);   /* C838 (#354) */
static int c857_carousel(void); static int c857_skip_row(int i); static void c857_cursor(int row); static void c857_tick(void);   /* C857 (#367) */
static void c857_present(uint32_t ra); static void c857_list_extra(int game, int city);
static uint32_t c857_tables(uint32_t tab, uint32_t lst, uint32_t s, int* nrows);
static int c873_card(void); static int c873_arena_card(void); static void c873_present(uint32_t ra);   /* C873 (#372) */
static uint32_t c873_tables(uint32_t tab, uint32_t lst, uint32_t s, int* nrows);
static int c869_on(void); static const char* c869_hint(int n); static int c869_input(uint32_t press);   /* C869 (#367) */
static void c869_pic_tick(void); static int c869_own(int idx, int mis); static void c869_pick(int idx, int mis);
static int c869_tex_block(int is_a, uint32_t blk);
static int pack_active(void) {
    if (!pack_loaded()) return 0;
    if (s_pick_d1 < 0) return chicago_active();
    return d1_running() == s_pick_d1 || c701_pack_live();
}
/* C513 (Infrastructure #174, user probe-54 feedback 18.11.: 'reverse lights mispositioned on cars where WE chose the position'):
 * a Driver 1 pack of an AI model (traffic / cop: the 'Traffic Car N', police and AI rows 5-7 of the exe table 0x800853D8) carries
 * the AI row's revLight, which Driver 1 never draws (its reverse glow is the player car's only, like Driver 2's PlayerCarFX):
 * 13 packs hold the placeholder (0, 40, 540) / (0, 40, 500) = both mirrored glows on the car's centre line, up to 69
 * units behind the bumper. Driver 1's player rows (the real ones) put the reverse lamp at the brake lamp's y / z, x = 0.62..1.0
 * of the brake x (median 0.79). CHI_C513=1 (runtime, default OFF): a Driver 1 pack whose rev x is 0 gets rev = (brake x x
 * 0.79, brake y, brake z) of its own row (twins: the scaled row, the ratio holds); zoomed reversing frames of all 13
 * (devtest/infra174/revgrid.png): both glows inside the tail-lamp clusters like the player rows. Every other row (Driver 1 player rows, Driver 2 rows) unchanged. M8: the same numbers into the packs'
 * COSR at package time. */
static int c513_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C513"); v = e && *e == '1'; }
    return v;
}
static const uint8_t* c513_cosr(const uint8_t* c) {      /* c = the pack's 100-byte COSR; returns it or the corrected copy */
    static uint8_t b[100];
    uint32_t n; const uint8_t* inf = pack_chunk("INFO", &n);
    if (!c513_on() || !inf || n < 4u || le32(inf) != 1 || (int16_t)le16(c + 0x20) != 0) return c;
    int bx = (int16_t)le16(c + 0x18), by = (int16_t)le16(c + 0x1A), bz = (int16_t)le16(c + 0x1C);
    if (bx <= 40) return c;
    memcpy(b, c, 100);
    int16_t r[3] = { (int16_t)lround(bx * 0.79), (int16_t)by, (int16_t)bz };
    memcpy(b + 0x20, r, 6);
    static const uint8_t* told;
    if (told != c) {
        told = c;
        fprintf(stdout, "driver.chicago: C513 reverse light (0, %d, %d) -> (%d, %d, %d)\n", (int16_t)le16(c + 0x22), (int16_t)le16(c + 0x24), r[0], r[1], r[2]);
        fflush(stdout);
    }
    return b;
}
/* C715 (Infrastructure #265, user probe 62 28.11.: 'a reversing Miami traffic car shows ONE glow over the plate; it has white
 * lamps next to its red ones'): Driver 1 draws the reverse glow for car 0 only (PlayerCarFX 0x8003B994 <- DrawCar 0x8003ABB0);
 * a C204 1b taken traffic car is car 0 drawing AI model m and, with C606, AddReverseLight reads model m's runtime row
 * (0x800A0E20 + 100 m, copied by LoadCosmetics from the exe table 0x800853D8 rows 5-7), whose revLight is Reflections'
 * never-drawn placeholder (0, 40, 540): both glows on the centre line (C513 fixed packs only). chicago/c715_revlights.py found
 * every car's reverse lens on its own texture; package CHI_C715=1 (default OFF) writes the packs' / nt_cop's COSR and
 * assets/c715_rows.bin = (64-byte light block before, revLight after, exe row) of the retail Driver 1 rows. Here: that exe-table
 * row while it still holds the block (vblank, idempotent) and every cosmetics-bin row (Driver 2 cities' Driver 1 set, at load)
 * with that block gets the new revLight; anything else (Driver 2 rows, other exes) is untouched. CHI_C715=0 at run time: off. Host binding (M8:
 * the same halfwords into the exe table via exe_patches at the next exe window; the packs' COSR already carry them). */
static uint8_t s_c715[64][72]; static int s_c715_n = -1;
static int c715_load(void) {
    if (s_c715_n >= 0) return s_c715_n;
    s_c715_n = 0;
    const char* e = getenv("CHI_C715");
    FILE* f = e && *e == '0' ? NULL : fopen(ASSET_ROOT "c715_rows.bin", "rb");
    if (!f) return 0;
    uint8_t h[8];
    if (fread(h, 1, 8, f) == 8u && !memcmp(h, "C715", 4)) {
        uint32_t n = (uint32_t)le32(h + 4);
        while (s_c715_n < 64 && (uint32_t)s_c715_n < n && fread(s_c715[s_c715_n], 1, 72, f) == 72u) s_c715_n++;
    }
    fclose(f);
    fprintf(stdout, "driver.chicago: C715 reverse lamps: %d row entries\n", s_c715_n);
    return s_c715_n;
}
static int c715_fix_row(uint8_t* row) {                  /* a 100-byte row in host memory; 1 = rewritten */
    for (int i = 0; i < c715_load(); i++)
        if (!memcmp(row, s_c715[i], 64)) { memcpy(row + 0x20, s_c715[i] + 64, 6); return 1; }   /* rewritten rows no longer match */
    return 0;
}
static void c715_vblank(void) {
    if (c715_load() <= 0) return;
    static int told;
    for (int i = 0; i < s_c715_n; i++) {                 /* exe table: 6 city blocks x 8 rows of 100 B; entry = its own row */
        uint32_t r = (uint32_t)(s_c715[i][70] | s_c715[i][71] << 8);
        if (r >= 48u) continue;
        uint32_t a = 0x800853D8u + 100u * r;
        uint8_t row[64];
        for (uint32_t k = 0; k < 16u; k++) { uint32_t w = psx_mod_read_word(a + 4u * k); memcpy(row + 4u * k, &w, 4); }
        if (memcmp(row, s_c715[i], 64)) continue;        /* already written, or another exe / table */
        for (uint32_t k = 0; k < 3u; k++) psx_mod_write_half(a + 0x20u + 2u * k, (uint16_t)(s_c715[i][64 + 2 * k] | s_c715[i][65 + 2 * k] << 8));
        if (told < 64) { told++; fprintf(stdout, "driver.chicago: C715 exe row %u (city block %u row %u) revLight -> (%d, %d, %d)\n", (unsigned)r, (unsigned)(r / 8u), (unsigned)(r % 8u),
                                         (int16_t)(s_c715[i][64] | s_c715[i][65] << 8), (int16_t)(s_c715[i][66] | s_c715[i][67] << 8), (int16_t)(s_c715[i][68] | s_c715[i][69] << 8)); }
    }
}
/* the pack's rows become choice 0's in the loaded city set (call after city_assets_load) */
static void pack_apply_assets(void) {
    if (!pack_loaded()) return;
    uint32_t n; const uint8_t* c;
    if ((c = pack_chunk("COSR", &n)) && n == 100u && (c = c513_cosr(c)) != NULL)
        for (int t = 0; t < 2; t++) if (s_cos_n[t] >= 25u) memcpy(&s_cos[t][0], c, 100);
    if ((c = pack_chunk("WHEL", &n)) && n >= 2u) {
        int16_t w = le16(c);
        if (s_car_whl_n) s_car_whl[0] = w;
        for (int t = 0; t < 2; t++) if (s_t_car_whl_n[t]) s_t_car_whl[t][0] = w;
    }
    if ((c = pack_chunk("CBOX", &n)) && n >= 8u) {
        if (s_car_box_n >= 3u) { s_car_box[0] = le16(c); s_car_box[2] = le16(c + 2); }
        if (s_car_box_n >= 3u && n >= 10u && le16(c + 8) > 0) s_car_box[1] = le16(c + 8);   /* C163: colBox.vy x 1.32 (packs_2) */
        for (int t = 0; t < 2; t++)
            for (int r = 0; r < s_cbx_n[t]; r++)
                if (s_cbx[t][r][0] == 1 && s_cbx[t][r][1] == 0) { s_cbx[t][r][3] = le16(c); s_cbx[t][r][4] = le16(c + 2); s_cbx[t][r][6] = le16(c + 4); }
    }
    if ((c = pack_chunk("SHDW", &n)) && n == 48u)
        for (int t = 0; t < 2; t++) if (s_pps_n[t] >= 14u) memcpy(&s_pps[t][2], c, 48);
    if ((c = pack_chunk("DMGR", &n)) && n == 4u + 4u * 180u && s_dmg_ply_n >= 720u) {
        memcpy(&s_dmg_ply[0], c + 4, 4u * 75u); memcpy(&s_dmg_ply[300], c + 4 + 300, 4u * 105u);
    }
    if ((c = pack_chunk("LVLR", &n)) && n == 256u) {
        uint32_t nai = s_dmg_lvl_n == 2304u ? 5u : (s_dmg_lvl_n == 1792u ? 3u : 0u);
        if (nai) memcpy(s_dmg_lvl + 256u * nai, c, 256);
        for (int t = 0; t < 2; t++) {
            uint32_t na = s_t_dmg_lvl_n[t] == 2304u ? 5u : (s_t_dmg_lvl_n[t] == 1792u ? 3u : 0u);
            if (na) memcpy(s_t_dmg_lvl[t] + 256u * na, c, 256);
        }
    }
    /* Q83 (Infrastructure #7): Driver 1 packs carry SND2 = Driver 1's own engine / idle at 22050 Hz (build_package): bank 201,
     * placed instead of SNDB's 11 kHz pair when the SPU room of this city / pick allows it (sfx_v2_vblank step 3) */
    for (int pass = 0; pass < 2; pass++)
    if ((c = pack_chunk(pass ? "SND2" : "SNDB", &n)) && n >= 4u && s_sfx && s_sfx_n >= 8u) {
        const int32_t pk_bank = pass ? 201 : 200;
        /* engine / idle / horn of the pack: appended to the set's CSX2 as bank 200, the player choice 0's map entry -> 200 */
        uint32_t mg, old_n; memcpy(&mg, s_sfx, 4); memcpy(&old_n, s_sfx + 4, 4);
        uint32_t k = (uint32_t)le32(c), q = 4u, add = 0;
        if (mg == 0x32585343u /* CSX2 */ && old_n <= 40u && k <= 4u) {
            uint32_t hdr_end = 8u + 20u * old_n + 28u;
            uint32_t ks[4], rt[4], lp[4], sz[4], at[4], got = 0;
            /* C447 (1): k = only the fully parsed entries (a short chunk used to leave k unchanged -> uninitialised rows,
             * memcpy past nb); sz checked against the room left before q advances (no uint32 wrap on a huge sz) */
            for (uint32_t i = 0; i < k && q + 16u <= n; i++) {
                ks[i] = (uint32_t)le32(c + q); rt[i] = (uint32_t)le32(c + q + 4); lp[i] = (uint32_t)le32(c + q + 8); sz[i] = (uint32_t)le32(c + q + 12);
                if (sz[i] > n - (q + 16u)) break;
                at[i] = q + 16u; q += 16u + ((sz[i] + 3u) & ~3u);
                if (q > n) break;
                add += (sz[i] + 15u) & ~15u;
                got = i + 1u;
            }
            k = got;
            uint32_t nn = old_n + k, nsz = 8u + 20u * nn + 28u + (s_sfx_n - hdr_end) + add;
            uint8_t* nb = (uint8_t*)calloc(1, nsz + 16u);
            if (nb && k) {
                memcpy(nb, s_sfx, 4); memcpy(nb + 4, &nn, 4);
                memcpy(nb + 8, s_sfx + 8, 20u * old_n);
                for (uint32_t i = 0; i < k; i++) {
                    int32_t h[5] = { pk_bank, (int32_t)ks[i], (int32_t)sz[i], (int32_t)lp[i], (int32_t)rt[i] };
                    memcpy(nb + 8u + 20u * (old_n + i), h, 20);
                }
                uint8_t* map = nb + 8u + 20u * nn;
                memcpy(map, s_sfx + 8u + 20u * old_n, 28);
                if (!pass) map[8] = 200;
                uint32_t dp = 8u + 20u * nn + 28u;
                memcpy(nb + dp, s_sfx + hdr_end, s_sfx_n - hdr_end); dp += s_sfx_n - hdr_end;
                for (uint32_t i = 0; i < k; i++) { memcpy(nb + dp, c + at[i], sz[i]); dp += (sz[i] + 15u) & ~15u; }
                free(s_sfx); s_sfx = nb; s_sfx_n = dp;
                if (s_sx_map_night_ok && !pass) s_sx_map_night[8] = 200;
                sx_reset();
                fprintf(stdout, "driver.chicago: C157 car pack sounds: %u samples as bank %d\n", (unsigned)k, (int)pk_bank);
            } else free(nb);
        }
    }
    s_pack_gen++;
    fprintf(stdout, "driver.chicago: C157 car pack rows applied to choice 0\n");
}
/* H-tex: FUN_800516E4(vram xy *, clut xy *, page, block *) from the pair loader (ra 0x80051FE8) or the restart re-read of
 * the first pair page (ra 0x80052228): a3 -> the pack's page block (Driver 1 then allocates its CLUTs and tpage itself) */
static void pack_tex_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    uint32_t ra = cpu->gpr[31];
    if ((ra != 0x80051FE8u && ra != 0x80052228u) || !pack_active() || psx_mod_read_word(0x8009683Cu) != 0u) return;
    int32_t page = (int32_t)cpu->gpr[6];
    int is_a = ra == 0x80052228u || s_pair_a < 0 || page == s_pair_a;
    if (ra == 0x80051FE8u) { if (is_a) s_pair_a = page; else s_pair_b = page; }
    uint32_t n; const uint8_t* c = pack_chunk(is_a ? "PGA " : "PGB ", &n);
    c701g_tex_block(is_a, page, &c, &n);                 /* #259 C701 garage (CHI_C701_GARAGE): CLUT room for every pool car */
    if (!c || n < 4u || n > 40960u) return;
    if (s_pack_blk && n > s_pack_blk_cap) s_pack_blk = 0;  /* C297 PACK: a bigger page than sized for (old block stays) */
    if (!s_pack_blk) {
        uint32_t cap = 40960u, pg = 0, md = 0;
        if (c297_pack_on()) { c297_pack_caps(&pg, &md); cap = ((pg > n ? pg : n) + 15u) & ~15u; }
        s_pack_blk = psx_mod_alloc_guest_memory(cap, 16u);
        s_pack_blk_cap = s_pack_blk ? cap : 0u;
    }
    if (!s_pack_blk) return;
    for (uint32_t i = 0; i < n; i += 4u) {
        uint32_t w = 0; memcpy(&w, c + i, (n - i) < 4u ? (n - i) : 4u);
        psx_mod_write_word(s_pack_blk + i, w);
    }
    cpu->gpr[7] = s_pack_blk;
    if (!c869_tex_block(is_a, s_pack_blk))                /* C869 (#367): the carousel's colour (CHI_C869, default off) */
        c833_tex_block(is_a, s_pack_blk);                 /* C833 / C834 (#350): paint CLUTs (default off) */
    fprintf(stdout, "driver.chicago: C157 pair page %d <- pack %s (%u B)\n", (int)page, is_a ? "A" : "B", (unsigned)n); fflush(stdout);
}
static uint32_t pack_put_model(uint32_t dst, const uint8_t* blob, uint32_t n) {
    /* blob = int size + MODEL; offsets +0x10..+0x1C made absolute (FUN_80052944), page bytes 0xFA / 0xFB -> the pair */
    uint32_t size = (uint32_t)le32(blob);
    if (size + 4u > n || size < 0x24u) return 0;
    const uint8_t* m = blob + 4;
    for (uint32_t i = 0; i < size; i += 4u) {
        uint32_t w = 0; memcpy(&w, m + i, (size - i) < 4u ? (size - i) : 4u);
        psx_mod_write_word(dst + i, w);
    }
    for (uint32_t o = 0x10u; o <= 0x1Cu; o += 4u) {
        int32_t off = le32(m + o);
        if (off > 0 && (uint32_t)off < size) psx_mod_write_word(dst + o, dst + (uint32_t)off);
    }
    static const uint8_t psize[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0,
                                       12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint32_t np = (uint32_t)(uint16_t)le16(m + 0xE), p = (uint32_t)le32(m + 0x14);
    for (uint32_t i = 0; i < np && p + 2u < size; i++) {
        uint32_t ty = m[p] & 31u;
        /* textured types carry the page at +1: 4, 5, 9, 10, 11, 17 (low models too, Polish 31.10.) and 20-23 */
        if ((0x00F00E30u >> ty) & 1u || ty == 17u) {
            uint8_t pg = m[p + 1];
            if (pg == 0xFAu && s_pair_a >= 0) psx_mod_write_byte(dst + p + 1u, (uint8_t)s_pair_a);
            if (pg == 0xFBu && s_pair_b >= 0) psx_mod_write_byte(dst + p + 1u, (uint8_t)s_pair_b);
        }
        if (!psize[ty]) break;
        p += psize[ty];
    }
    return (size + 15u) & ~15u;
}
/* H-model: FUN_8003BBF8 (group build; after FUN_800527BC loaded the 6 residents, before LoadCosmetics) */
/* C162 (cop light bar height): the cop's roof top measured from the loaded cop model (resident 1 = lump model 0, clean
 * model valid at the group build): COPW y = top + 3, z = the middle of the top vertices, x pair = min(50, their half span).
 * Chicago chi11 gives Driver 2's hand-set -120 / 46 / 50 (R32); every city / ride-height build follows its own body
 * (RIDEEXACT moved the bodies 16-29 up: a fixed bar sat inside the roof). Read when FUN_8003BBF8 starts. */
static int32_t s_cop_y = -120, s_cop_z = 46, s_cop_x = 50; static int s_cop_ok;
static uint32_t s_ply_bar;                               /* C157b: COPP word of a police pack as the player's car (0 = none) */
/* roof light bar of the model whose clean pointer is at ptr_at: y = top + 3, z = middle of the top vertices, x <= 50 */
static int bar_measure(uint32_t ptr_at, int32_t* by, int32_t* bz, int32_t* bx, int32_t* top) {
    uint32_t m = psx_mod_read_word(ptr_at);
    if ((m & 0x0FFFFFFFu) < 0x200000u) m = 0x80000000u | (m & 0x1FFFFFu);   /* KUSEG / KSEG0 main RAM */
    else if ((m >> 24) != 0x9Fu) return 0;
    uint32_t nv = psx_mod_read_half(m + 0xCu), vo = psx_mod_read_word(m + 0x10u);
    if ((vo & 0x0FFFFFFFu) < 0x200000u) vo = 0x80000000u | (vo & 0x1FFFFFu);
    if (nv == 0u || nv > 512u || ((vo >> 24) != 0x80u && (vo >> 24) != 0x9Fu)) return 0;
    int32_t ymin = 32767, zl = 32767, zh = -32768, xh = 0;
    for (uint32_t i = 0; i < nv; i++) { int32_t y = (int16_t)psx_mod_read_half(vo + 8u * i + 2u); if (y < ymin) ymin = y; }
    for (uint32_t i = 0; i < nv; i++) {
        int32_t x = (int16_t)psx_mod_read_half(vo + 8u * i), y = (int16_t)psx_mod_read_half(vo + 8u * i + 2u), z = (int16_t)psx_mod_read_half(vo + 8u * i + 4u);
        if (y > ymin + 6) continue;
        if (z < zl) zl = z;
        if (z > zh) zh = z;
        if (abs(x) > xh) xh = abs(x);
    }
    if (ymin < -400 || ymin > -40) return 0;
    *by = ymin + 3; *bz = (zl + zh) / 2; *bx = xh < 50 ? xh : 50; *top = ymin;
    if (*bz < 0) *bz = 0;
    if (*bz > 255) *bz = 255;
    return 1;
}
/* C157b (Infrastructure #7): a police pack (INFO flags & 1) as the player's car = Driver 1's own player cop car mode: COPF
 * (0x800937DC; exe c157b: 0x8002360C's 0x80096840 starts from it) -> the siren voice keyed at the level start, R1 toggles
 * the siren (Driver 1's cop horn rule), light bar FUN_80046000(0) while it runs; COPP (0x800937E0, exe cave COPCV) = the
 * light bar word measured from the pack's own body (COPW keeps serving the resident cops). Zero = Driver 1. */
static int pack_is_police(void) {
    uint32_t n; const uint8_t* c = pack_chunk("INFO", &n);
    return c && n >= 16u && (le32(c + 12) & 1);
}
/* C575 (Infrastructure #191 20.11., user probe 55: 'fire truck, ambulance etc.: the player can switch their sirens on'):
 * Driver 2's CarHasSiren (gamesnd.c) gives the special slot a siren for Chicago model 8 (Ward LaFrance fire truck), Las Vegas
 * model 9 (F-350 ambulance) and Rio model 10 (GMC Pumper fire truck); such a car-pack (INFO game 2, city, model) as the player's
 * car takes C157b's player cop mode like a police pack: siren keyed at the level start, R1 switches siren + light bar (COPP
 * from the pack's own roof). Runtime CHI_C575=1 (default OFF). Beyond Driver 2: D2 plays its special-siren bank
 * (SBK_ID_SPECIAL_SIREN1/2) on the horn and draws no light bar for the player; here the city's cop siren (bank-0 entry 4) and
 * Driver 1's player light bar. A taken traffic fire truck / ambulance (C204) is not covered yet. */
static int c575_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C575"); v = e && *e == '1'; } return v; }
static int pack_is_siren_special(void) {
    if (!c575_on()) return 0;
    uint32_t n; const uint8_t* c = pack_chunk("INFO", &n);
    if (!c || n < 16u || le32(c) != 2u) return 0;
    uint32_t city = le32(c + 4), model = le32(c + 8);
    return (city == 0u && model == 8u) || (city == 2u && model == 9u) || (city == 3u && model == 10u);
}
static void cop_bar_measure(void) {
    int32_t y, z, x, ymin;
    s_cop_ok = bar_measure(0x800A1AB4u, &y, &z, &x, &ymin);   /* clean[1] */
    if (!s_cop_ok) return;
    s_cop_y = y; s_cop_z = z; s_cop_x = x;
    fprintf(stdout, "driver.chicago: C162 cop light bar y %d z %d x %d (cop roof top %d)\n", (int)s_cop_y, (int)s_cop_z, (int)s_cop_x, (int)ymin);
}
static int nt_surv_now(void);
static int vram_put(int x, int y, int w, int h, const uint16_t* px);
static int vram_matches(int x, int y, int w, int h, const uint16_t* px);
/* C181 stage 3: Newtown Survival's cop (resident 1) = the Miami police car of assets/cars/nt_cop.bin: at the group build
 * (before it bakes the polygons) clean / damage / low [1] -> the asset's models, tpage 0x80086F30[127] -> VRAM (896, 256)
 * 4-bit, CLUT words 0x80087030[127 * 32 + k] -> (896, 384 + k), the block + CLUTs uploaded (nt_cop_vblank keeps them) */
static uint32_t s_ntc_mem;
static const uint8_t* ntc_chunk(const char* tag, uint32_t* size);
static int nt_cop_tables(int upload) {
    uint32_t ni, nt, nc; const uint8_t* info = ntc_chunk("INFO", &ni); const uint8_t* tx = ntc_chunk("TEXL", &nt); const uint8_t* cl = ntc_chunk("CLUT", &nc);
    if (!info || ni < 24u || !tx || nt != 16384u || !cl) return 0;
    uint32_t page = (uint32_t)le32(info), n = (uint32_t)le32(info + 4), vx = (uint32_t)le32(info + 8), vy = (uint32_t)le32(info + 12);
    uint32_t cx = (uint32_t)le32(info + 16), cy = (uint32_t)le32(info + 20);
    if (page >= 128u || n > 32u || nc < 32u * n || vx + 64u > 1024u || vy + 128u > 512u || cx + 16u > 1024u || cy + n > 512u) return 0;
    uint16_t tp = (uint16_t)(((vy >> 8) & 1u) << 4 | (vx >> 6));
    if (psx_mod_read_half(0x80086F30u + 2u * page) != tp) psx_mod_write_half(0x80086F30u + 2u * page, tp);
    for (uint32_t k = 0; k < n; k++) {
        uint16_t cw = (uint16_t)(((cy + k) << 6) | (cx >> 4));
        if (psx_mod_read_half(0x80087030u + 2u * (page * 32u + k)) != cw) psx_mod_write_half(0x80087030u + 2u * (page * 32u + k), cw);
    }
    static uint16_t px[64 * 128];
    memcpy(px, tx, sizeof px);
    if (upload || !vram_matches((int)vx, (int)vy, 64, 128, px)) {
        vram_put((int)vx, (int)vy, 64, 128, px);
        for (uint32_t k = 0; k < n; k++) { uint16_t c[16]; memcpy(c, cl + 32u * k, 32); vram_put((int)cx, (int)(cy + k), 16, 1, c); }
        if (!upload) fprintf(stdout, "driver.chicago: C181 Newtown cop block re-uploaded\n");
    }
    return 1;
}
static void nt_cop_model_entry(void) {
    if (!nt_surv_now() || psx_mod_read_word(0x80096834u) != 7u) return;   /* CITY 7 */
    if (!s_ntc_mem) s_ntc_mem = psx_mod_alloc_guest_memory(16384u, 16u);
    if (!s_ntc_mem || !nt_cop_tables(1)) return;
    static const char* tags[3] = { "MCLN", "MDMG", "MLOW" };
    static const uint32_t arr[3] = { 0x800A1AB4u, 0x800A11E4u, 0x800A11FCu };   /* clean / damage / low [1] = the cop */
    uint32_t at = s_ntc_mem;
    for (int k = 0; k < 3; k++) {
        uint32_t n; const uint8_t* c = ntc_chunk(tags[k], &n);
        uint32_t used = c && (at - s_ntc_mem) + n < 16384u ? pack_put_model(at, c, n) : 0u;
        if (!used) { fprintf(stdout, "driver.chicago: C181 Newtown cop model %s rejected\n", tags[k]); continue; }
        psx_mod_write_word(arr[k], at);
        at += used;
    }
    fprintf(stdout, "driver.chicago: C181 Newtown cop models in (%u B), page 127 -> VRAM (896, 256)\n", (unsigned)(at - s_ntc_mem));
}
/* every vblank while Newtown Survival runs: the block / tables (64 vblanks), the cop's COS row 1 (0x800A0E20 + 100), its AI
 * zone rows in the loaded damage file (car set 7 rows 1 via the civ verts / polys pointer tables 0x8008A6DC / 0x8008A71C +
 * 4 x 7), palette 0 for model-1 cars (the car-palette handlers take CLUTs from the car CLUT table: Newtown's pages only) */
static void nt_cop_vblank(void) {
    if (!nt_surv_now() || psx_mod_read_word(0x80096834u) != 7u || !psx_mod_game_started() || !s_ntc_mem) return;
    static uint32_t vb;
    if ((++vb & 63u) == 0u) nt_cop_tables(0);
    uint32_t n; const uint8_t* c = ntc_chunk("COSR", &n);
    if (c && n == 100u)
        for (uint32_t i = 0; i < 25u; i++) {
            uint32_t w = (uint32_t)le32(c + 4u * i);
            if (psx_mod_read_word(0x800A0E20u + 100u + 4u * i) != w) psx_mod_write_word(0x800A0E20u + 100u + 4u * i, w);
        }
    c = ntc_chunk("DMGR", &n);
    uint32_t pv = psx_mod_read_word(0x8008A6DCu + 28u) | 0x80000000u, pp = psx_mod_read_word(0x8008A71Cu + 28u) | 0x80000000u;
    if (c && n == 724u && pv >= 0x80100000u && pv < 0x80200000u && pp >= 0x80100000u && pp < 0x80200000u) {
        for (uint32_t i = 0; i < 75u; i++) { uint32_t w = (uint32_t)le32(c + 4u + 4u * i); if (psx_mod_read_word(pv + 300u + 4u * i) != w) psx_mod_write_word(pv + 300u + 4u * i, w); }
        for (uint32_t i = 0; i < 105u; i++) { uint32_t w = (uint32_t)le32(c + 304u + 4u * i); if (psx_mod_read_word(pp + 420u + 4u * i) != w) psx_mod_write_word(pp + 420u + 4u * i, w); }
    }
    for (uint32_t i = 1; i < 25u; i++) {
        uint32_t rec = 0x80098950u + 0x50u * (i - 1u);
        if (psx_mod_read_byte(rec + 0x10u) == 1u && psx_mod_read_byte(rec + 0x11u)) psx_mod_write_byte(rec + 0x11u, 0u);
    }
}
/* C227 (Infrastructure #57 07.11., user probe 43: 'make sure every car in the game has a low poly version'): Driver 1's own
 * player cars have no low model (lump 28 entries 5.. low offset -1), so a model-0 car drawn beyond the LOD distance (the
 * car Tanner leaves = car 24) drew nothing (DrawCar 0x8003AB7C: LOWM null -> no draw). assets/c227_lows.bin (package
 * CHI_C227_LOWS=1, chicago/c227_lows.py: Design's slim lows moved onto each Driver 1 level's own car: its pages / texture
 * ids / UVs) -> LOWM[0] for (CITY, choice) when the level left it 0 and no pack replaces model 0. A pack without MLOW no
 * longer keeps the LEVEL's choice-0 low in LOWM[0] (another car's): it becomes 0 (every pack has one since packs_10).
 * CHI_C227=0: off. Host-only (M8: the same blob appended to lump 28 entry 5 + choice at package time). */
int chi_c227_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C227"); v = !(e && *e == '0'); }
    return v;
}
static uint32_t s_c227_mem;
static void c227_level_low(void) {
    if (!chi_c227_on() || psx_mod_read_word(0x800A11F8u) != 0u || psx_mod_read_word(0x800A1AB0u) == 0u) return;
    uint32_t city = psx_mod_read_word(0x80096834u), choice = psx_mod_read_word(0x8009683Cu);
    FILE* f = fopen(ASSET_ROOT "c227_lows.bin", "rb");
    if (!f) return;
    uint8_t hdr[8], e[8];
    uint32_t n = fread(hdr, 1, 8, f) == 8 && !memcmp(hdr, "C27L", 4) ? (uint32_t)le32(hdr + 4) : 0u;
    for (uint32_t i = 0; i < n && fread(e, 1, 8, f) == 8; i++) {
        uint32_t sz = (uint32_t)le32(e + 4);
        if (sz > 8192u) break;
        if (e[0] != city || e[1] != choice) { fseek(f, (long)((sz + 3u) & ~3u), SEEK_CUR); continue; }
        static uint8_t blob[8196];
        memcpy(blob, &sz, 4);
        if (fread(blob + 4, 1, sz, f) != sz) break;
        if (!s_c227_mem && !(s_c227_mem = c297_slot_alloc(8192u, "C227 level low model")))   /* C297 TOP */
            s_c227_mem = psx_mod_alloc_guest_memory(8192u, 16u);
        if (s_c227_mem && pack_put_model(s_c227_mem, blob, sz + 4u)) {
            psx_mod_write_word(0x800A11F8u, s_c227_mem);
            fprintf(stdout, "driver.chicago: C227 level car low model (city %u, choice %u): %u B\n", (unsigned)city, (unsigned)choice, (unsigned)sz);
        }
        break;
    }
    fclose(f);
}
static void pack_model_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    c240_level_end();                                      /* C269: C240's city-3 list back before InitEvents */
    nt_cop_model_entry();                                  /* C181: Newtown Survival's cop */
    if (chicago_active()) cop_bar_measure();
    if (!pack_active() || psx_mod_read_word(0x8009683Cu) != 0u) { if (!chicago_active()) c227_level_low(); return; }
    if (chi_c227_on() && !pack_chunk("MLOW", NULL)) psx_mod_write_word(0x800A11F8u, 0u);   /* C227: not the level's car's */
    if (s_pair_a < 0 || s_pair_b < 0) { fprintf(stdout, "driver.chicago: C157 pack models skipped (pair pages not seen)\n"); return; }
    if (s_pack_mem && c297_pack_on()) {                   /* C297 PACK: this pack's models need more than sized for */
        uint32_t need = 16u;
        for (int k = 0; k < 3; k++) { uint32_t n; if (pack_chunk(k == 0 ? "MCLN" : k == 1 ? "MDMG" : "MLOW", &n)) need += (n + 15u) & ~15u; }
        if (need > s_pack_mem_cap) s_pack_mem = 0;
    }
    if (!s_pack_mem) {
        uint32_t cap = 32768u, pg = 0, md = 0;
        if (c297_pack_on()) {
            c297_pack_caps(&pg, &md);
            uint32_t need = 16u;
            for (int k = 0; k < 3; k++) { uint32_t n; if (pack_chunk(k == 0 ? "MCLN" : k == 1 ? "MDMG" : "MLOW", &n)) need += (n + 15u) & ~15u; }
            cap = md > need ? md : need;
        }
        s_pack_mem = psx_mod_alloc_guest_memory(cap, 16u);
        s_pack_mem_cap = s_pack_mem ? cap : 0u;
    }
    if (!s_pack_mem) return;
    static const char* tags[3] = { "MCLN", "MDMG", "MLOW" };
    static const uint32_t arr[3] = { 0x800A1AB0u, 0x800A11E0u, 0x800A11F8u };
    uint32_t at = s_pack_mem;
    for (int k = 0; k < 3; k++) {
        uint32_t n; const uint8_t* c = pack_chunk(tags[k], &n);
        if (!c) continue;
        uint32_t used = (at - s_pack_mem) + n < s_pack_mem_cap ? pack_put_model(at, c, n) : 0u;
        if (!used) { fprintf(stdout, "driver.chicago: C157 pack model %s rejected\n", tags[k]); continue; }
        psx_mod_write_word(arr[k], at);
        at += used;
    }
    fprintf(stdout, "driver.chicago: C157 pack models in (pair %d / %d, %u B)\n", (int)s_pair_a, (int)s_pair_b, (unsigned)(at - s_pack_mem)); fflush(stdout);
    s_pair_a = s_pair_b = -1;
    s_ply_bar = 0;
    if (pack_is_police() || pack_is_siren_special()) {         /* C157b: the player's own light bar (COPP); C575 (#191) */
        int32_t y, z, x, top;
        if (bar_measure(0x800A1AB0u, &y, &z, &x, &top)) {
            s_ply_bar = (((uint32_t)(y + 164) & 0xFFFFu) << 16) | (uint32_t)z | 0x100u;   /* bit 8 = set (z <= 255) */
            fprintf(stdout, "driver.chicago: C157b player cop light bar y %d z %d (roof top %d)\n", (int)y, (int)z, (int)top);
        }
    }
}
static void c528_fit_spc(uint8_t* a, uint32_t n);       /* C528 (#183, chicago/c528/c528_secret.c) */
static int city_assets_load(int city) {
    int old = s_assets_city;
    preview_vblank(0);                               /* LA's picture back before another city's preview */
    s_assets_city = city;
    if (city < 0 || city >= D2C_NSET) return 0;
    FILE* f = fopen(apath(s_d2c[city].slot), "rb");
    uint32_t w[57];
    if (!f) { fprintf(stderr, "driver.chicago: %s missing\n", apath(s_d2c[city].slot)); s_assets_city = old; return 0; }
    size_t n = fread(w, 4, 57, f);
    fclose(f);
    if (n != 12 && n != 20 && n != 27 && n != 28 && n != 29 && n != 37 && n != 53 && n != 54 && n != 55 && n != 57) { fprintf(stderr, "driver.chicago: slot sidecar short (%u words)\n", (unsigned)n); s_assets_city = old; return 0; }
    for (int t = 0; t < 4; t++) { free(s_spc[t]); s_spc[t] = NULL; s_spc_n[t] = 0; }
    free(s_sfx); s_sfx = NULL; s_sfx_n = 0;
    sx_reset();                                      /* C121: the car-sound parse belongs to the old set */
    s_dmg_civ_n = s_dmg_ply_n = s_car_box_n = s_dmg_lvl_n = s_car_whl_n = 0;
    s_c790_gen++;                                    /* C790: the level block's rows belong to the old city */
    s_sps_n[0] = s_sps_n[1] = s_spt_n[0] = s_spt_n[1] = s_spd_n[0] = s_spd_n[1] = s_cos_n[0] = s_cos_n[1] = 0;
    s_sky_base = n >= 27 && ((w[26] >> 8) & 0xFFu) ? (w[26] >> 8) & 0xFFu : 13u;
    s_song_base = s_d2c[city].song_base;
    s_sea_y = n >= 54 ? (int32_t)w[53] : -1084;
    s_start_rot = n >= 55 ? (int32_t)w[54] : 0;     /* the start heading (0 = LA's script heading) */
    s_have_rot = n >= 55;
    for (int i = 0; i < 8; i++) s_chi_entry[i] = w[i];
    s_la_start[0] = (int32_t)w[8]; s_la_start[1] = (int32_t)w[9];
    s_chi_start[0] = (int32_t)w[10]; s_chi_start[1] = (int32_t)w[11];
    s_chi_start_n[0] = n >= 57 ? (int32_t)w[55] : s_chi_start[0];   /* C156: D2's night start (Las Vegas / Rio differ) */
    s_chi_start_n[1] = n >= 57 ? (int32_t)w[56] : s_chi_start[1];
    s_have_night = n >= 20 && w[12] != 0;           /* + night Chicago's 8 entry words */
    for (int i = 0; s_have_night && i < 8; i++) s_night_entry[i] = w[12 + i];
    s_have_map = n >= 27 && w[20] != 0;             /* + Driver 2's minimap frame (C12) */
    for (int i = 0; s_have_map && i < 6; i++) s_chi_map[i] = w[20 + i];
    {   /* C154: the set's minimap calibration (minimap_cal.py; exe c154_patches read MSZ..MBX), none = Driver 1's formula */
        FILE* g = fopen(apath("mapcal.bin"), "rb");
        memset(s_map_cal, 0, sizeof s_map_cal);
        if (g) { if (fread(s_map_cal, 4, 4, g) != 4u) memset(s_map_cal, 0, sizeof s_map_cal); fclose(g); }
    }
    for (int t = 0; t < 2; t++) {   /* C150: per-model car-car boxes (day; night when its civilians differ) */
        FILE* g = fopen(apath(t ? "car_cbx_night.bin" : "car_cbx.bin"), "rb");
        uint32_t hdr[3] = { 0, 0, 0 };
        s_cbx_n[t] = 0;
        if (g) {
            if (fread(hdr, 4, 3, g) == 3u && hdr[0] == 0x31584243u && hdr[1] == 1u && hdr[2] <= 16u)
                s_cbx_n[t] = (int)fread(s_cbx[t], 14, hdr[2], g);
            else if (hdr[0] == 0x31584243u && hdr[2] > 16u) {   /* #167 C464 (2): was silent (every D2 car back to D1's box) */
                fprintf(stdout, "driver.chicago: C464 %s has %u rows (max 16): ignored, Driver 1's car-car boxes\n",
                        t ? "car_cbx_night.bin" : "car_cbx.bin", (unsigned)hdr[2]);
                fflush(stdout);
            }
            fclose(g);
        }
    }
    if (!s_cbx_n[1] && s_cbx_n[0]) { memcpy(s_cbx[1], s_cbx[0], sizeof s_cbx[0]); s_cbx_n[1] = s_cbx_n[0]; }
    s_have_sky = n >= 27 && (w[26] & 1u);           /* + SKY.BIN with Chicago's skies 13-15 (C10) */
    s_have_music = n >= 27 && (w[26] & 2u);         /* + MUSIC.BIN with Chicago's songs 8 / 9 (milestone 2) */
    s_stable_end = n >= 28 ? w[27] : 0u;            /* + C45 stable-page end (skip-resident patch) */
    s_carsets = n >= 29 ? w[28] : 0x10303u;         /* + C51 car-set CITY: day | night << 8 (default LA's) */
    /* LA by day (C63) lives in Chicago's sidecar only (the other cities' slot.bin carry zeros there): bug d2 cities 14 'LA has
     * no Day / Night after a Havana / Las Vegas / Rio hover' = their asset load cleared it. Only Chicago's set sets it. */
    if (city == D2C_CHICAGO) {
        s_have_laday_sky = n >= 27 && (w[26] & 4u);     /* + Design's LA day sky as SKY.BIN 16 (C63) */
        s_have_laday = n >= 37 && w[29] != 0;           /* + C63 LA day level's 8 entry words */
        for (int i = 0; s_have_laday && i < 8; i++) s_laday_entry[i] = w[29 + i];
    }
    s_have_xd = n >= 53 && w[37] != 0 && w[45] != 0;  /* + C101 extra-draw day / night entries */
    for (int i = 0; s_have_xd && i < 8; i++) { s_xd_entry[0][i] = w[37 + i]; s_xd_entry[1][i] = w[45 + i]; }
    {   /* C42 step 1: Driver 2 civ damage tables (car-set city 4), written to 0x800A0E20 while in use */
        FILE* g = fopen(apath("dmg_civ.bin"), "rb");
        if (g) { s_dmg_civ_n = (uint32_t)fread(s_dmg_civ, 4, 900, g); fclose(g); }
        for (int t = 0; t < 2; t++) {                    /* C147 (3): per-time civilian sets (day = the plain assets) */
            g = t ? fopen(apath("dmg_civ_night.bin"), "rb") : NULL;
            s_t_dmg_civ_n[t] = g ? (uint32_t)fread(s_t_dmg_civ[t], 4, 900, g) : 0u;
            if (g) fclose(g);
            g = t ? fopen(apath("dmg_levels_night.bin"), "rb") : NULL;
            s_t_dmg_lvl_n[t] = g ? (uint32_t)fread(s_t_dmg_lvl[t], 1, sizeof s_t_dmg_lvl[t], g) : 0u;
            if (g) fclose(g);
            g = t ? fopen(apath("car_wheels_night.bin"), "rb") : NULL;
            s_t_car_whl_n[t] = g ? (uint32_t)fread(s_t_car_whl[t], 2, 9, g) : 0u;
            if (g) fclose(g);
        }
        s_sx_map_night_ok = 0;
        g = fopen(apath("car_sfx_night_map.bin"), "rb");
        if (g) { s_sx_map_night_ok = fread(s_sx_map_night, 1, 28, g) == 28u; fclose(g); }
        s_civ_t = -1;
        g = fopen(apath("dmg_player.bin"), "rb");
        if (g) { s_dmg_ply_n = (uint32_t)fread(s_dmg_ply, 4, 720, g); fclose(g); }
        g = fopen(apath("car_boxes.bin"), "rb");
        if (g) { s_car_box_n = (uint32_t)fread(s_car_box, 4, 12, g); fclose(g); }
        g = fopen(apath("dmg_levels.bin"), "rb");
        if (g) { s_dmg_lvl_n = (uint32_t)fread(s_dmg_lvl, 1, sizeof s_dmg_lvl, g); fclose(g); }
        g = fopen(apath("car_sfx.bin"), "rb");   /* C42 r3 (e): D2 car engine sounds */
        if (g) {
            fseek(g, 0, SEEK_END); long sz = ftell(g); fseek(g, 0, SEEK_SET);
            if (sz > 4 && sz < (1 << 20) && (s_sfx = (uint8_t*)malloc((size_t)sz)) != NULL) s_sfx_n = (uint32_t)fread(s_sfx, 1, (size_t)sz, g);
            fclose(g);
        }
        for (int t = 0; t < 4; t++) {                    /* C42 r3 (c): regional specials (convert polish_specials); 2/3 = xd */
            static const char* nm[4] = { "specials_day", "specials_night", "specials_xd_day", "specials_xd_night" };
            char path[128];
            snprintf(path, sizeof path, "%s", apath(nm[t])); { size_t l_ = strlen(path); if (l_ + 4 < sizeof path) strcpy(path + l_, ".bin"); }
            g = fopen(path, "rb");
            if (g) {
                fseek(g, 0, SEEK_END); long sz = ftell(g); fseek(g, 0, SEEK_SET);
                if (sz > 28 && sz < (8 << 20) && (s_spc[t] = (uint8_t*)malloc((size_t)sz)) != NULL)
                    s_spc_n[t] = (uint32_t)fread(s_spc[t], 1, (size_t)sz, g);
                fclose(g);
                s596_cur_t = t;                          /* C596 (#199): which copy c528_fit_spc re-indexes */
                c528_fit_spc(s_spc[t], s_spc_n[t]);      /* C528 (#183): Chicago's secret car 152 -> 150 polygons (CHI_C528 only) */
            }
        }
        for (int t = 0; t < 2; t++) {                    /* C102: the specials' shadow quads (Polish .sps.bin, SPS1) */
            g = fopen(apath(t ? "spcshadow_night.bin" : "spcshadow_day.bin"), "rb");
            if (g) { s_sps_n[t] = (uint32_t)fread(s_sps[t], 4, sizeof s_sps[t] / 4, g); fclose(g); }
        }
        for (int t = 0; t < 2; t++) {                    /* C138: the player cars' D2 shadow quads (Polish .pps.bin, PPS1) */
            s_pps_n[t] = 0;
            g = fopen(apath(t ? "plrshadow_night.bin" : "plrshadow_day.bin"), "rb");
            if (g) { s_pps_n[t] = (uint32_t)fread(s_pps[t], 4, sizeof s_pps[t] / 4, g); fclose(g); }
        }
        for (int t = 0; t < 2; t++) {                    /* C82: the specials' twistRateY per city (Polish .spt.bin) */
            g = fopen(apath(t ? "spctwist_night.bin" : "spctwist_day.bin"), "rb");
            if (g) { s_spt_n[t] = (uint32_t)fread(s_spt[t], 4, sizeof s_spt[t] / 4, g); fclose(g); }
        }
        for (int t = 0; t < 2; t++) {                    /* Q45 B: the specials' DentCar level rows (polish SPECDMG, .spd.bin) */
            g = fopen(apath(t ? "specdmg_night.bin" : "specdmg_day.bin"), "rb");
            if (g) { s_spd_n[t] = (uint32_t)fread(s_spd[t], 1, c460_on() ? sizeof s_spd[t] : 16u + 4u * 260u, g); fclose(g); }
        }
        for (int t = 0; t < 4; t++) {                    /* C147 (2): Driver 2's palette-cycling neon (Polish .cyc.bin, CYC1) */
            static const char* nm[4] = { "colcycle_day.bin", "colcycle_night.bin", "colcycle_xd_day.bin", "colcycle_xd_night.bin" };
            s_cyc_n[t] = 0;
            g = fopen(apath(nm[t]), "rb");
            if (g) { s_cyc_n[t] = (uint32_t)fread(s_cyc[t], 1, sizeof s_cyc[t], g); fclose(g); }
            static const char* nm2[4] = { "colcycle_day.c746", "colcycle_night.c746", "colcycle_xd_day.c746", "colcycle_xd_night.c746" };
            s_c746_n[t] = 0;                             /* C746 (#277): package CHI_C746=1 only; used with runtime CHI_C746=1 */
            g = fopen(apath(nm2[t]), "rb");
            if (g) { s_c746_n[t] = (uint32_t)fread(s_c746[t], 1, sizeof s_c746[t], g); fclose(g); }
        }
        g = fopen(apath("car_wheels.bin"), "rb");
        if (g) { s_car_whl_n = (uint32_t)fread(s_car_whl, 2, 9, g); fclose(g); }
        memcpy(s_t_dmg_civ[0], s_dmg_civ, sizeof s_dmg_civ); s_t_dmg_civ_n[0] = s_dmg_civ_n;   /* C147 (3): the day set */
        memcpy(s_t_dmg_lvl[0], s_dmg_lvl, sizeof s_dmg_lvl); s_t_dmg_lvl_n[0] = s_dmg_lvl_n;
        memcpy(s_t_car_whl[0], s_car_whl, sizeof s_car_whl); s_t_car_whl_n[0] = s_car_whl_n;
        for (int t = 0; t < 2; t++) {
            g = fopen(apath(t ? "cosmetics_night.bin" : "cosmetics_day.bin"), "rb");
            if (g) { s_cos_n[t] = (uint32_t)fread(s_cos[t], 4, 250, g); fclose(g); }
            for (uint32_t r = 0; r + 25u <= s_cos_n[t]; r += 25u) c715_fix_row((uint8_t*)&s_cos[t][r]);   /* C715 (#265) */
        }
    }
    d2sf_unload();
    s_prev_have = 0; s_prev_state = -1;
    preview_load();
    fprintf(stdout, "driver.chicago: %s assets loaded\n", s_d2c[city].name);
    pack_apply_assets();                             /* C157: a car pack's rows become choice 0's */
    return 1;
}

static void page2_build(void);
static void chicago_slot_activate(void) {
    if (!city_assets_load(0)) { fprintf(stderr, "driver.chicago: Chicago slot off\n"); return; }
    for (int c = 1; c < D2C_NSET; c++) {   /* M3: the other D2 cities' sets the package carries (build switches) */
        char path[192];
        if (c >= D2C_MP0 && !m353_on()) { s_have_city[c] = 0; continue; }   /* #353: the MP sets only with CHI_353_MP=1 */
        snprintf(path, sizeof path, "%s%s%s", ASSET_ROOT, s_d2c[c].dir, s_d2c[c].slot);
        FILE* h = fopen(path, "rb");
        s_have_city[c] = h != NULL;
        if (h) fclose(h);
    }
    s_have_city[0] = 1;
    s_have_havana = s_have_city[D2C_HAVANA] || (row_city_override() > 0 && s_have_city[row_city_override()]);
    page2_build();
    /* C224: a pages package (Driver 1 Pro) no longer declares the classic-menu options 'city' / 'menu': absent = pages,
     * the LA row = Los Angeles (what every pages package set). */
    char v[32] = {0};
    if (!psx_mod_option_value("driver.chicago", "chicago-slot", "city", v, sizeof v)) strcpy(v, "la");
    s_slot_chicago = strcmp(v, "la") != 0;          /* before any menu choice: the mod setting */
    s_virtual = s_slot_chicago ? V_CHICAGO : V_LA;
    char m[16] = {0};
    if (!psx_mod_option_value("driver.chicago", "chicago-slot", "menu", m, sizeof m)) strcpy(m, "pages");
    s_classic = strcmp(m, "pages") != 0;
    s_slot_enabled = 1;
    fprintf(stdout, "driver.chicago: own city slot on, LA slot plays %s\n", s_slot_chicago ? "Chicago" : "Los Angeles");
}

