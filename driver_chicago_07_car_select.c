/* driver_chicago_07_car_select.c: part 7 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - car select screen, groups by city, names (C157, C172, C177, C210, C213, C704)
 *   - race and Survival menu patches, own score tables (C181), chicago_slot_vblank = the frontend's per-vblank step
 ==== C897 end of the part header ==== */
/* ---- C157 car select screen (FRONTEND option B, Infrastructure #4 31.10.; NOTES 'C157 design' Menu) --------------------
 * The Day/Night submenu 0x801C4AE4 reads its row table / drawn list through 11 overlay words that the plugin points at a
 * guest block (and its confirm reads day / night from 0x801D2DBC instead of its cursor). Phase 1 = Day / Night as before;
 * when the highlighted city has car packs (step a: a Driver 2 city), cross keeps the screen up (confirm NOP_FN) and the same
 * screen becomes the car list (phase 2: 8 rows per page, left / right turn the page); cross on a car runs Driver 1's real
 * confirm. Cars: assets/cars/index.bin ("CIX1", n, n x {file 32, name 48, game, city, model, flags}); row 0 of page 1 =
 * the city's own car. Host-only (M8: a guest stub as the phase-1 confirm in a FRONTEND cave). CHI_C157_MENU=0: off. */
#define DN_CURSOR    0x801D2DC0u
#define DN_MIRROR    0x801D2DB8u
#define DN_DAYNIGHT  0x801D2DBCu
#define DN_HIGHLIGHT 0x001C4A2Cu
#define DN_LEAVE     0x001C4A50u
#define DN_CONFIRM   0x001C4A7Cu
static int cm_rows_cap(void);                               /* C704: the groups screen takes up to 12 rows (else 10) */
#define CM_ROWS      cm_rows_cap()
typedef struct { char file[32]; char name[48]; uint8_t game, city, model, flags; } CarRow;
static CarRow s_cars[160]; static int s_cars_n = -1;
static uint8_t s_car_miss[160];                             /* C173: optional-disc row (flags 0x40) whose pack file is absent */
static int s_car_sel = -1;                                  /* chosen car (index into s_cars), -1 = the city's own */
static uint32_t s_cm_blk;                                   /* guest: table +0 (12 x 16), list +0x100, strings +0x200 */
static int s_cm_phase, s_cm_page, s_cm_open, s_cm_blk_armed;
static int s_nt_auto;                                      /* C177: Newtown's car groups opened this visit */
static uint32_t s_cm_pad_prev;
static int s_cars_n_pub(void) { return s_cars_n; }
static void cars_index_load(void) {
    if (s_cars_n >= 0) return;
    s_cars_n = 0;
    FILE* f = fopen(ASSET_ROOT "cars/index.bin", "rb");
    if (!f) return;
    uint32_t h[2] = { 0, 0 };
    if (fread(h, 4, 2, f) == 2u && h[0] == 0x31584943u)    /* "CIX1" */
        s_cars_n = (int)fread(s_cars, sizeof(CarRow), h[1] < 160u ? h[1] : 160u, f);
    fclose(f);
    for (int i = 0; i < s_cars_n; i++) {
        s_cars[i].file[31] = 0; s_cars[i].name[47] = 0; s_car_miss[i] = 0;
        if (s_cars[i].flags & 0x40u) {                       /* C173: built at install from the optional Euro Demo 43 disc */
            char path[256];
            snprintf(path, sizeof path, "%scars/%s", ASSET_ROOT, s_cars[i].file);
            FILE* t = fopen(path, "rb");
            if (t) fclose(t); else s_car_miss[i] = 1;
        }
    }
    fprintf(stdout, "driver.chicago: C157 %d cars in the select list\n", s_cars_n);
}
/* C297 PACK: the biggest page block (PGA / PGB) and model set (MCLN + MDMG + MLOW, 16-aligned + 16) of every listed pack, its
 * C210 twin, CHI_CARPACK and the loaded pack (chunk headers only; once per session) */
static void c297_pack_caps(uint32_t* page, uint32_t* models) {
    static uint32_t pg, md; static int done;
    if (!done) {
        done = 1;
        cars_index_load();
        for (int i = -2; i < 2 * (s_cars_n > 0 ? s_cars_n : 0); i++) {
            char path[256];
            if (i == -2) { const char* e = getenv("CHI_CARPACK"); if (!e || !*e) continue; snprintf(path, sizeof path, "%s", e); }
            else if (i == -1) continue;
            else {
                const CarRow* r = &s_cars[i >> 1];
                const char* dot = strrchr(r->file, '.');
                int stem = dot ? (int)(dot - r->file) : (int)strlen(r->file);
                if (i & 1) snprintf(path, sizeof path, "%scars/%.*s_x.cpk", ASSET_ROOT, stem, r->file);
                else snprintf(path, sizeof path, "%scars/%s", ASSET_ROOT, r->file);
            }
            FILE* f = fopen(path, "rb");
            uint8_t h[12];
            if (!f) continue;
            if (fread(h, 1, 12, f) == 12u && !memcmp(h, "CPK1", 4)) {
                uint32_t n = (uint32_t)le32(h + 8), m = 16u;
                for (uint32_t k = 0; k < n && k < 64u; k++) {
                    uint8_t c[8];
                    if (fread(c, 1, 8, f) != 8u) break;
                    uint32_t sz = (uint32_t)le32(c + 4);
                    if (!memcmp(c, "PGA ", 4) || !memcmp(c, "PGB ", 4)) { if (sz > pg) pg = sz; }
                    else if (!memcmp(c, "MCLN", 4) || !memcmp(c, "MDMG", 4) || !memcmp(c, "MLOW", 4)) m += (sz + 15u) & ~15u;
                    if (fseek(f, (long)((sz + 3u) & ~3u), SEEK_CUR)) break;
                }
                if (m > md) md = m;
            }
            fclose(f);
        }
        fprintf(stdout, "driver.chicago: C297 pack blocks sized: page %u B, models %u B (were 40960 / 32768)\n", (unsigned)pg, (unsigned)md);
    }
    *page = pg; *models = md;
}
/* C210 (Infrastructure #29 06.11., user Q93 = B; design/C210_CAR_SCALE.md, chicago/c210_scale.py): a car going to the OTHER
 * game's map (a Driver 2 car in a Driver 1 map, s_pick_d1 >= 0; a Driver 1 car in a Driver 2 map) loads the pack's twin
 * <stem>_x.cpk (package CHI_C210=1: the whole car x 1.11 / x 1 / 1.11, ride height with it; thrust, handling and the camera
 * box word unchanged), when the package has it. Same game = the pack itself (a Driver 1 car in a Driver 1 map: no change,
 * C61). CHI_C210=0 at run time: never the twin. Host-only file choice (M8: the twin is one more pack file on the CD). */
static int c210_twin_path(int idx, char* path, size_t n) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C210"); en = !(e && *e == '0'); }
    if (!en || idx < 0 || idx >= s_cars_n) return 0;
    int to_d1 = s_pick_d1 >= 0, game = s_cars[idx].game;
    if (!((game == 2 && to_d1) || (game == 1 && !to_d1))) return 0;
    const char* dot = strrchr(s_cars[idx].file, '.');
    int stem = dot ? (int)(dot - s_cars[idx].file) : (int)strlen(s_cars[idx].file);
    snprintf(path, n, "%scars/%.*s_x.cpk", ASSET_ROOT, stem, s_cars[idx].file);
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}
/* load (or drop) the chosen car's pack; the city's rows are reloaded so a dropped pack leaves no trace */
static void pack_select(int idx) {
    free(s_pack); s_pack = NULL; s_pack_n = 0; s_pack_c210 = 0;
    if (idx >= 0 && idx < s_cars_n) {
        char path[256];
        if (c210_twin_path(idx, path, sizeof path)) s_pack_c210 = 1;
        else snprintf(path, sizeof path, "%scars/%s", ASSET_ROOT, s_cars[idx].file);
        FILE* f = fopen(path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
            if (sz > 12 && sz < (1 << 20) && (s_pack = (uint8_t*)malloc((size_t)sz)) != NULL) s_pack_n = (uint32_t)fread(s_pack, 1, (size_t)sz, f);
            fclose(f);
        }
        if (s_pack && (s_pack_n < 12u || memcmp(s_pack, "CPK1", 4))) { free(s_pack); s_pack = NULL; s_pack_n = 0; }
        fprintf(stdout, "driver.chicago: C157 car %d '%s' (%s, %u bytes)\n", idx, s_cars[idx].name, path, (unsigned)s_pack_n);
    } else fprintf(stdout, "driver.chicago: C157 the city's own car\n");
    s_car_sel = s_pack ? idx : -1;
    if (!s_pack) s_pack_c210 = 0;
    s_pack_gen++;
    if (s_assets_city >= 0) city_assets_load(s_assets_city);   /* fresh rows (+ the pack's for choice 0) */
}
static uint32_t cm_str(uint32_t at, const char* s) {
    size_t n = strlen(s) + 1;
    for (size_t k = 0; k < n; k += 4) {
        uint32_t w = 0;
        for (size_t b = 0; b < 4 && k + b < n; b++) w |= (uint32_t)(uint8_t)s[k + b] << (8 * b);
        psx_mod_write_word(at + (uint32_t)k, w);
    }
    return at + (uint32_t)((n + 3) & ~(size_t)3);
}
/* C172 (user 01.11.): the car select is grouped. Screen 1 = the car groups by city (Driver 1 Miami .. Newtown, Interview
 * (beta), then Driver 2 Chicago .. Rio; index order), screen 2 = that group's cars (the running city's group starts with
 * its own car, whose pack row is then not listed twice). Triangle: screen 2 -> 1 -> Day / Night (the row handler's
 * triangle test 0x801C2778 is switched off while screens 1 / 2 are up; the plugin turns the screens). Left / right turn a
 * group's pages when it has more than CM_ROWS cars. Move sound (C167): the row handler's own on up / down, MSNDW (exe
 * c167 cave MSNDF in the Day/Night loop) on screen and page turns. Step (b): every pack in a Driver 2 city. */
#define CM_GROUPS 16
typedef struct { uint8_t game, city; int first, n; } CarGroup;
static CarGroup s_grp[CM_GROUPS]; static int s_grp_n = -1;
static int s_cm_group;                                      /* screen 2's group */
static int s_cm_list[24]; static int s_cm_list_n;           /* screen 2: index rows (-1 = the city's own car) */
static int s_cm_tri_hold;                                   /* screens 1 / 2 (or their triangle still held): triangle off */
#define C167_MSNDW   0x800937D0u
#define DN_TRI_PC    0x801C2778u
#define DN_TRI_ORIG  0x30820010u                            /* andi v0, a0, 0x10 (triangle) */
#define DN_TRI_OFF   0x30820000u                            /* andi v0, a0, 0 */
static void cm_sound(void) { psx_mod_write_word(C167_MSNDW, 1u); }
/* C233 (user 07.11., probe 43): the Interview car group is called "Interview" (was "Interview (beta)"). Runtime switch
 * CHI_C233 (default on; =0 = the old label). */
static int c233_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C233"); v = !(e && *e == '0'); } return v; }
/* C704 (Infrastructure #253, 27.11., user: DRIVER 1 BETA CARS group; chicago/c704_betacars.py): index rows game 1, city 7 =
 * the beta cars, built at Prepare from the player's own optional beta discs (package CHI_C704=1; no such rows = nothing
 * changes here). User 27.11.: the group is shown only with the Mods toggle 'Enable beta cars' (group 'Beta content') on =
 * #252's chi_beta_on("beta-cars") (toggle on AND a beta disc present); then a car whose disc is missing (flags 0x40, no pack
 * file) shows greyed as "<car>: <disc> missing!". CHI_C704_FORCE=1 (tests) shows the group without the toggle. */
#define C704_CITY 7u
static int c704_shown(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("CHI_C704_FORCE");
        v = (e && *e == '1') || chi_beta_on("beta-cars");
        fprintf(stdout, "driver.chicago: C704 beta cars group %s\n", v ? "shown" : "hidden (Mods 'Enable beta cars' off or no beta disc)");
    }
    return v;
}
static int c704_row(int i) { return s_cars[i].game == 1u && s_cars[i].city == C704_CITY; }
static int s_c704_grouped;                                  /* the groups list holds the beta group */
/* the beta group is the 11th group (Rio would go to a second groups page nobody sees: the groups screen has no page hint) ->
 * with it the groups screen shows up to 12 rows on one page (row step 24 / 22 below); 10 rows everywhere else as before */
static int c883_on(void);                                   /* C883 (#372, chicago/c562/c562_spawn.c) */
static int cm_rows_cap(void) {
    if (s_cm_phase == 2 && c857_carousel()) return 1;      /* C857 (#367): the carousel = one car a page */
    if (s_cm_phase == 3 && c873_card()) return 1;          /* C873 (#372): the map card = one start point a page */
    if (s_cm_phase == 3 && c883_on() && c562_nslots() > 10) return 12;   /* C883 (#372): the list = up to 12 start points a page */
    if (s_cm_phase == 1 && s_c704_grouped && s_grp_n > 10) return s_grp_n > 12 ? 12 : s_grp_n;
    return 10;
}
static const char* c704_missing_label(int i) {
    static char b[64];
    const char* f = s_cars[i].file;
    const char* disc = !strncmp(f, "beta_d44", 8) ? "Euro Demo 44" : !strncmp(f, "beta_v411", 9) ? "V4.11 beta" : "Euro Demo 43";
    const char* par = strstr(s_cars[i].name, " (");
    int n = par ? (int)(par - s_cars[i].name) : (int)strlen(s_cars[i].name);
    snprintf(b, sizeof b, "%.*s: %s missing!", n, s_cars[i].name, disc);
    return b;
}
static const char* cm_group_name(const CarGroup* g) {
    static const char* d1[7] = { "Miami", "San Francisco", "Los Angeles", "New York", "Newtown", "Interview", "Desert" };
    static const char* d2[4] = { "Chicago", "Havana", "Las Vegas", "Rio" };
    if (g->game == 1u && g->city == C704_CITY) return "DRIVER 1 BETA CARS";   /* C704 */
    if (g->game == 1u && g->city == 5u && !c233_on()) return "Interview (beta)";
    if (g->game == 1u && g->city < 7u) return d1[g->city];
    if (g->game == 2u && g->city < 4u) return d2[g->city];
    return "Other cars";
}
static int cm_d1_city(void);
/* C213 (Infrastructure #38 06.11., user review of probe 41): Take a Ride's weather / car screens and city pages.
 *  (a) + (c) every screen change of ours puts the cursor on the TOP row and rewrites every row's highlight byte (+4 of the
 *      drawn list) so only that row has the black outline: weather -> groups, group -> cars, back cars -> groups, back groups
 *      -> weather (before: the old row's outline stayed and the cursor went to the Day / Night row); back from the weather
 *      screen to the city list -> the page's first row (Miami / Chicago, as a page turn).
 *  (b) the 'blink' = Driver 1's own menu wipe 0x801C2114 (a2 0 = the dark shutter closes, a2 1 = it opens again over the new
 *      list; the main menu's confirm and every city confirm run it): a FRONTEND cave BLNK (8 words in Day/Night's own row table
 *      0x801CE0FC, unused while cm_patch points the screen at our tables) replaces the list draw call of the Day/Night loop
 *      (0x801C4B78) and of the city list loop (0x801C43AC): BLNKW 0 = draw the list as before; 2 = close (BLNKW 1); 1 = open
 *      with the list (BLNKW 0). The plugin sets 2 on a forward change (weather / group chosen, page row) and 1 on a back step
 *      (as Driver 1: back = open only).
 *  (d) the car groups start with the map's own city, every city's car list with that city's own player car (Driver 1: model 5,
 *      not the demo Buick; Driver 2: the package's 0x80 row).
 * Words: BLNKW 0x800939F0, marker 0x800939F4 = 'C213' while on (the runner's car picker reads it). Classic menus (C61): nothing
 * (car_menu_vblank does not run there). CHI_C213=0: off (default on since the tests passed). Host-only part: the plugin's table
 * writes (M8: the same words from a FRONTEND patch). */
#define C213_BLNKW 0x800939F0u
#define C213_MARK  0x800939F4u
#define C213_CAVE  0x801CE0FCu
static int c213_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C213"); v = !(e && *e == '0'); } return v; }
/* C213 round 2 (Infrastructure #45 07.11., user review of probe 42), runtime switch CHI_C213B (needs CHI_C213 on):
 *  (f) the select click plays to its end: Driver 1's row handler plays it on cross (SPU voice 0, 0x16F0, 4 frames); our screen
 *      change then played the move sound on the same voice one frame later (cut). Forward steps no longer add a sound.
 *  (g) the wipe as Driver 1's main menu -> map select: the dark shutter closes over the WHOLE old screen (the cave now sits at
 *      the loops' frame flip 0x801C11E4, after the list was drawn), the screen stays black, and only then the new screen's
 *      content (tables, cursor, picture) is put in: the plugin applies a forward change when the cave starts the open phase
 *      (BLNKW 0; the open keeps the display masked / the shutter shut for 3 frames). Back = open only, as before.
 *  (h) the page title 'Driver 1 cities' / 'Driver 2 cities' centred.
 *  (i) Newtown / Interview / Desert (they open on the car groups): Back from the groups leaves straight to the map list.
 *  (j) the car groups in their own order (Miami first, as Driver 1); each group's list keeps its city's own car on top.
 *  (k) Desert in Take a Ride gets the car select like Newtown (Day only, no weather screen).
 * Marker 0x800939F4 = 'C21B' while on (runner: group order). Default ON since its tests passed (runner c213_menu round 2,
 * 07.11.); CHI_C213B=0 = probe 42's menu. */
static int c213b_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C213B"); v = c213_on() && !(e && *e == '0'); } return v; }
#define C213_MARK_A 0x33313243u                              /* 'C213' */
#define C213_MARK_B 0x42313243u                              /* 'C21B' */
#define C213_LISTW 0x800939F8u                               /* the list the open draws (cave B) */
static const uint32_t s_c213_cave[8] = {
    0x3C088009u,    /* lui   t0, 0x8009 */
    0x8D0939F0u,    /* lw    t1, 0x39F0(t0)       BLNKW */
    0x00802821u,    /* move  a1, a0               the list */
    0x1120CEB2u,    /* beqz  t1, 0x801C1BD4       0: the list draw as before */
    0x2529FFFFu,    /* addiu t1, t1, -1 */
    0xAD0939F0u,    /* sw    t1, 0x39F0(t0) */
    0x08070845u,    /* j     0x801C2114           the wipe (returns to the loop) */
    0x39260001u };  /* xori  a2, t1, 1            2 -> close, 1 -> open with the list */
static const uint32_t s_c213_site[2] = { 0x801C4B78u, 0x801C43ACu };   /* Day/Night loop, city list loop: jal 0x801C1BD4 */
#define C213_SITE_ORIG 0x0C0706F5u
#define C213_SITE_CALL 0x0C07383Fu                          /* jal 0x801CE0FC */
/* C213B (g) cave (same 8 words): at the loops' frame flip 'jal 0x801C11E4' (after the list draw): BLNKW 0 = the flip as before;
 * 2 = close over the finished frame (BLNKW 1); 1 = open with the list in LISTW (BLNKW 0). The list draw call goes back. */
static const uint32_t s_c213_caveb[8] = {
    0x3C088009u,    /* lui   t0, 0x8009 */
    0x8D0939F0u,    /* lw    t1, 0x39F0(t0)       BLNKW */
    0x8D0539F8u,    /* lw    a1, 0x39F8(t0)       LISTW (load delay slot of t1) */
    0x1120CC36u,    /* beqz  t1, 0x801C11E4       0: the flip as before */
    0x2529FFFFu,    /* addiu t1, t1, -1 */
    0xAD0939F0u,    /* sw    t1, 0x39F0(t0) */
    0x08070845u,    /* j     0x801C2114           the wipe (it flips its own frames; returns to the loop) */
    0x39260001u };  /* xori  a2, t1, 1            2 -> close, 1 -> open with the list */
static const uint32_t s_c213_flip[2] = { 0x801C4B80u, 0x801C43B4u };   /* Day/Night loop, city list loop: jal 0x801C11E4 */
#define C213_FLIP_ORIG 0x0C070479u
static int s_c213_blink_ok;                                 /* cave + sites in place this vblank */
/* only while cm_patch has moved Day/Night to our tables (its row table = the cave space); else the sites go back */
static void c213_blink_patch(int dn_moved) {
    s_c213_blink_ok = 0;
    int on = c213_on() && dn_moved, b = c213b_on();
    for (int i = 0; i < 2; i++) {
        uint32_t w = psx_mod_read_word(s_c213_site[i]), f = psx_mod_read_word(s_c213_flip[i]);
        if (w != C213_SITE_ORIG && w != C213_SITE_CALL) return;   /* not Driver 1's loop */
        if (f != C213_FLIP_ORIG && f != C213_SITE_CALL) return;
    }
    if (!on) {
        for (int i = 0; i < 2; i++) {
            if (psx_mod_read_word(s_c213_site[i]) != C213_SITE_ORIG) psx_mod_write_code_word(s_c213_site[i], C213_SITE_ORIG);
            if (psx_mod_read_word(s_c213_flip[i]) != C213_FLIP_ORIG) psx_mod_write_code_word(s_c213_flip[i], C213_FLIP_ORIG);
        }
        return;
    }
    const uint32_t* cave = b ? s_c213_caveb : s_c213_cave;
    for (int i = 0; i < 2; i++) {                             /* the other mode's sites off, then the cave, then its sites */
        if (b && psx_mod_read_word(s_c213_site[i]) != C213_SITE_ORIG) psx_mod_write_code_word(s_c213_site[i], C213_SITE_ORIG);
        if (!b && psx_mod_read_word(s_c213_flip[i]) != C213_FLIP_ORIG) psx_mod_write_code_word(s_c213_flip[i], C213_FLIP_ORIG);
    }
    for (int i = 0; i < 8; i++)
        if (psx_mod_read_word(C213_CAVE + 4u * (uint32_t)i) != cave[i]) psx_mod_write_code_word(C213_CAVE + 4u * (uint32_t)i, cave[i]);
    for (int i = 0; i < 2; i++) {
        uint32_t a = b ? s_c213_flip[i] : s_c213_site[i];
        if (psx_mod_read_word(a) != C213_SITE_CALL) psx_mod_write_code_word(a, C213_SITE_CALL);
    }
    s_c213_blink_ok = 1;
}
static uint32_t s_c213_blink_kind, s_c213_blinks;          /* the wipe asked for (0 none); wipes the cave ran (log) */
static void c213_blink(uint32_t kind) {
    if (!s_c213_blink_ok) return;
    psx_mod_write_word(C213_LISTW, psx_mod_read_word(CH_SCREEN) == 6u ? s_cm_blk + 0x100u : MENU_LIST);   /* cave B's open */
    psx_mod_write_word(C213_BLNKW, kind);
    s_c213_blink_kind = kind;
}
/* C213B (g): a forward change waits for the shutter: kind of change, its argument, vblanks waited */
enum { C213P_NONE, C213P_PAGE, C213P_GROUPS, C213P_CARS, C213P_SPAWN };   /* C562: + the start-point screen */
static int s_c213_pend, s_c213_pend_arg, s_c213_pend_vbl;
static uint32_t s_c213_vbl;                                 /* frontend vblanks (log / test) */
static int c213_defer(int kind, int arg) {
    if (!c213b_on() || !s_c213_blink_ok) return 0;          /* no shutter: the caller changes the screen at once */
    c213_blink(2u);
    s_c213_pend = kind; s_c213_pend_arg = arg; s_c213_pend_vbl = 0;
    fprintf(stdout, "driver.chicago: C213 v%u close requested (change %d)\n", (unsigned)s_c213_vbl, kind); fflush(stdout);
    return 1;
}
/* the change is due: the open phase started (the cave wrote BLNKW 0), or the shutter never came (60 vblanks) */
static int c213_due(void) {
    if (!s_c213_pend) return 0;
    int miss = ++s_c213_pend_vbl > 60;
    if (psx_mod_read_word(C213_BLNKW) != 0u && !miss) return 0;
    if (miss) { psx_mod_write_word(C213_BLNKW, 0u); fprintf(stdout, "driver.chicago: C213 shutter missed, change applied\n"); }
    fprintf(stdout, "driver.chicago: C213 v%u change %d applied (open phase)\n", (unsigned)s_c213_vbl, s_c213_pend); fflush(stdout);
    return 1;
}
/* every vblank in the frontend: the cave counted our request down to 0 = Driver 1's wipe ran (only the cave writes it) */
static void c213_blink_vblank(void) {
    if (s_c213_blink_kind && psx_mod_read_word(C213_BLNKW) == 0u) {
        fprintf(stdout, "driver.chicago: C213 wipe %u done (%s)\n", (unsigned)++s_c213_blinks, s_c213_blink_kind == 2u ? "close + open" : "open");
        fflush(stdout);
        s_c213_blink_kind = 0;
    }
}
static int s_c213_back;                                     /* back from the weather screen: the city list goes to its top */
static void cm_groups_build(void) {
    /* C177: a Driver 1 city without packs of its own (Newtown) gets an own-car-only group while it is the highlighted map */
    static int ctx = -2, ctx2 = -2;
    int d1 = cm_d1_city();
    if (s_grp_n >= 0 && ctx == d1 && ctx2 == s_assets_city) return;
    ctx = d1; ctx2 = s_assets_city;
    s_grp_n = 0;
    int have_own = d1 < 0 || c560_on();                    /* C560: no map-specific own-car-only group (Desert hid Rio) */
    s_c704_grouped = 0;
    for (int i = 0; i < s_cars_n; i++) {
        if (c704_row(i) && !c704_shown()) continue;         /* C704: Mods 'Enable beta cars' off = no beta group */
        if (c857_skip_row(i)) continue;                     /* C857 (#367): the beta cars are in Miami's carousel */
        if (c704_row(i)) s_c704_grouped = 1;
        CarGroup* g = s_grp_n ? &s_grp[s_grp_n - 1] : NULL;
        if (!have_own && (s_cars[i].game > 1u || (s_cars[i].game == 1u && (int)s_cars[i].city > d1)) && s_grp_n < CM_GROUPS) {
            s_grp[s_grp_n].game = 1u; s_grp[s_grp_n].city = (uint8_t)d1; s_grp[s_grp_n].first = i; s_grp[s_grp_n].n = 0;
            s_grp_n++; have_own = 1; g = &s_grp[s_grp_n - 1];
        }
        if (s_cars[i].game == 1u && (int)s_cars[i].city == d1) have_own = 1;
        if (g && g->n && g->game == s_cars[i].game && g->city == s_cars[i].city) { g->n++; continue; }
        if (g && !g->n && g->game == s_cars[i].game && g->city == s_cars[i].city) { g->n = 1; g->first = i; continue; }
        if (s_grp_n >= CM_GROUPS) break;
        s_grp[s_grp_n].game = s_cars[i].game; s_grp[s_grp_n].city = s_cars[i].city;
        s_grp[s_grp_n].first = i; s_grp[s_grp_n].n = 1; s_grp_n++;
    }
    if (c213_on() && !c213b_on()) {                        /* C213 (d): the map's own city first (C213B (j): Driver 1's order) */
        int own = -1;
        for (int k = 0; k < s_grp_n && own < 0; k++)
            if (d1 >= 0 ? (s_grp[k].game == 1u && (int)s_grp[k].city == d1) : (s_grp[k].game == 2u && (int)s_grp[k].city == s_assets_city)) own = k;
        if (own > 0) { CarGroup g = s_grp[own]; memmove(&s_grp[1], &s_grp[0], sizeof(CarGroup) * (size_t)own); s_grp[0] = g; }
    }
}
static int cm_own_group(void) {
    int d1 = cm_d1_city();
    for (int k = 0; k < s_grp_n; k++)
        if (d1 >= 0 ? (s_grp[k].game == 1u && (int)s_grp[k].city == d1) : (s_grp[k].game == 2u && (int)s_grp[k].city == s_assets_city)) return k;
    return 0;
}
/* C177 (user 01.11.: the own-car row shows the car's name, like C161 in the D2 cities): a Driver 1 map's own car = player
 * choice 0 = lump slot 5 = its pack row model 5 (not the demo Buick, flags 0x40); that row is not listed twice */
static int cm_is_d1_own(int i, int d1) {
    return s_cars[i].game == 1u && (int)s_cars[i].city == d1 && s_cars[i].model == 5u && !(s_cars[i].flags & 0x40u);
}
static void cm_list_build(int grp) {
    s_cm_list_n = 0;
    if (grp < 0 || grp >= s_grp_n) return;
    const CarGroup* g = &s_grp[grp];
    int d1 = cm_d1_city();
    int own = d1 >= 0 ? g->game == 1u && (int)g->city == d1 : g->game == 2u && (int)g->city == s_assets_city;
    if (c560_on()) own = 0;                                 /* C560: every map the same list (names only, no 'Own car' row; the
                                                             * running map's own row picks its own car: c560_pick) */
    if (own) s_cm_list[s_cm_list_n++] = -1;
    int top = -1;                                           /* C213 (d): another city's group starts with that city's own car */
    if ((c213_on() || c560_on()) && !own)
        for (int i = g->first; i < g->first + g->n && top < 0; i++)
            if (g->game == 1u ? cm_is_d1_own(i, (int)g->city) : (s_cars[i].flags & 0x80u) != 0) top = i;
    if (!own) { int t838 = c838_top(g->game, g->city, g->first, g->n); if (t838 >= 0) top = t838; }   /* C838 (#354): D2's start car on top */
    if (top >= 0) s_cm_list[s_cm_list_n++] = top;
    for (int i = g->first; i < g->first + g->n && s_cm_list_n < 24; i++)
        if (i != top && !(own && (d1 >= 0 ? cm_is_d1_own(i, d1) : (s_cars[i].flags & 0x80u) != 0))
            && !(s_cars[i].flags & 0x20u)) s_cm_list[s_cm_list_n++] = i;   /* C701 (#251): flags 0x20 = the answerphone pick only */
    c857_list_extra(g->game, g->city);                                     /* C857 (#367): + the Driver 1 beta cars in Miami's carousel */
}
static int cm_total(void) { return s_cm_phase == 1 ? s_grp_n : s_cm_phase == 3 ? c562_nslots() : s_cm_list_n; }   /* C562: 3 = starts */
static int cm_rows_on_page(int page) {
    int total = cm_total(), left = total - page * CM_ROWS;
    return left < 0 ? 0 : (left > CM_ROWS ? CM_ROWS : left);
}
static int cm_pages(void) { int t = cm_total(); return t <= 0 ? 1 : (t + CM_ROWS - 1) / CM_ROWS; }
/* the running Driver 2 city's own car (player choice 0): the index row the package marked (flags 0x80 = choice 0 of its
 * city, cityprofile d1_from_d2[5]), else Driver 2's model by city (Chicago / Havana 12, Las Vegas / Rio 1) */
static const char* cm_own_name(void) {
    static const uint8_t own_model[D2C_N] = { 12, 12, 1, 1 };
    int d1 = cm_d1_city();
    if (d1 >= 0) {                                           /* C177: a Driver 1 map's own choice 0 by its pack row's name */
        for (int i = 0; i < s_cars_n; i++) if (cm_is_d1_own(i, d1)) return s_cars[i].name;
        return "Own car";
    }
    int city = s_assets_city, hit = -1;
    if (city < 0 || city >= D2C_N) return "Own car of this city";
    for (int i = 0; i < s_cars_n && hit < 0; i++)
        if (s_cars[i].game == 2u && s_cars[i].city == (uint8_t)city && (s_cars[i].flags & 0x80u)) hit = i;
    for (int i = 0; i < s_cars_n && hit < 0; i++)
        if (s_cars[i].game == 2u && s_cars[i].city == (uint8_t)city && s_cars[i].model == own_model[city]) hit = i;
    return hit >= 0 ? s_cars[hit].name : "Own car of this city";
}
/* phase 0: Day / Night (Driver 1's rows); 1: the groups; 2: the cars of s_cm_group (page s_cm_page) */
static void cm_tables(int car_mode) {
    uint32_t tab = s_cm_blk, lst = s_cm_blk + 0x100u, str = s_cm_blk + 0x200u;
    int n;
    if (s_cm_phase == 0) {
        wx_rows_build(wx_map_of_row());                       /* C174: the map's weathers (Day / Night first) */
        n = s_wx_n;
        for (int r = 0; r < n; r++) {
            psx_mod_write_word(tab + 16u * r + 0u, DN_HIGHLIGHT);
            psx_mod_write_word(tab + 16u * r + 4u, DN_LEAVE);
            psx_mod_write_word(tab + 16u * r + 8u, car_mode ? NOP_FN : DN_CONFIRM);
            uint32_t up = (uint32_t)((r + n - 1) % n), dn = (uint32_t)((r + 1) % n);
            psx_mod_write_word(tab + 16u * r + 12u, (uint32_t)r | ((uint32_t)r << 8) | (up << 16) | (dn << 24));
        }
        static const uint32_t lab[2] = { 0x801C03BCu, 0x801C03B4u };   /* "Day", "Night" */
        uint32_t s = str;
        for (int r = 0; r < n; r++) {
            uint32_t y = n == 2 ? 240u + 60u * (uint32_t)r : 176u + 36u * (uint32_t)r;
            psx_mod_write_word(lst + 16u * r + 0u, (y << 16) | 320u);
            uint32_t b = psx_mod_read_word(lst + 16u * r + 4u) & 0xFFu;
            if (c213_on() && s_cm_open) b = (uint32_t)r == psx_mod_read_word(DN_CURSOR) ? 1u : 0u;   /* C213 (a): the cursor row only */
            psx_mod_write_word(lst + 16u * r + 4u, 0x200u | (b == 1u ? 1u : 0u));   /* DN's highlight byte kept */
            if (r < 2 && s_wx_rows[r] == r) psx_mod_write_word(lst + 16u * r + 8u, lab[r]);   /* C181: Desert row 1 may be Rain */
            else { psx_mod_write_word(lst + 16u * r + 8u, s); s = cm_str(s, wx_name(s_wx_rows[r])); }
            psx_mod_write_word(lst + 16u * r + 12u, 0xFFFFFFFFu);
        }
    } else if (s_cm_phase == 2 && c857_carousel()) {         /* C857 (#367): the carousel page (picture drawn at the present) */
        (void)c857_tables(tab, lst, str, &n);
    } else if (s_cm_phase == 3 && c873_card()) {             /* C873 (#372): the start-point map card (map drawn at the present) */
        (void)c873_tables(tab, lst, str, &n);
    } else {
        int rows = cm_rows_on_page(s_cm_page), pages = cm_pages();
        n = rows;
        int dy = rows > 11 ? 22 : rows > 10 ? 24 : rows > 8 ? 26 : 29;   /* C704: 11 / 12 group rows */
        uint32_t cur = psx_mod_read_word(DN_CURSOR);
        uint32_t s = str;
        for (int r = 0; r < n; r++) {
            int k = s_cm_page * CM_ROWS + r;
            psx_mod_write_word(tab + 16u * r + 0u, DN_HIGHLIGHT);
            psx_mod_write_word(tab + 16u * r + 4u, DN_LEAVE);
            int miss = s_cm_phase == 2 && s_cm_list[k] >= 0 && s_car_miss[s_cm_list[k]];   /* C173: greyed, no confirm */
            int later = s_cm_phase == 2 && c562_screen();    /* C562: the start-point screen comes after the car */
            psx_mod_write_word(tab + 16u * r + 8u, s_cm_phase == 1 || miss || later ? NOP_FN : DN_CONFIRM);
            uint32_t up = (uint32_t)((r + n - 1) % n), dn = (uint32_t)((r + 1) % n);
            psx_mod_write_word(tab + 16u * r + 12u, (uint32_t)r | ((uint32_t)r << 8) | (up << 16) | (dn << 24));
            psx_mod_write_word(lst + 16u * r + 0u, ((uint32_t)(162 + dy * r) << 16) | 320u);   /* below the DRIVER logo */
            psx_mod_write_word(lst + 16u * r + 4u, miss ? 0x202u | ((uint32_t)r == cur ? 1u : 0u) : 0x200u | ((uint32_t)r == cur ? 1u : 0u));
            psx_mod_write_word(lst + 16u * r + 8u, s);
            psx_mod_write_word(lst + 16u * r + 12u, 0xFFFFFFFFu);
            const char* nm;
            if (s_cm_phase == 1) nm = cm_group_name(&s_grp[k]);
            else if (s_cm_phase == 3) nm = c562_slot_name(k);   /* C562 */
            else nm = s_cm_list[k] < 0 ? cm_own_name() : miss ? (c704_row(s_cm_list[k]) ? c704_missing_label(s_cm_list[k])
                                                                                     : "Euro Demo 43 missing!") : s_cars[s_cm_list[k]].name;
            s = cm_str(s, nm);
        }
        char title[96];
        if (s_cm_phase == 3) snprintf(title, sizeof title, "%s", c562_title());
        else if (s_cm_phase == 1) snprintf(title, sizeof title, "Choose the cars of a city");
        else if (pages > 1) snprintf(title, sizeof title, "%s cars - page %d / %d - press Left / Right to change page",
                                     cm_group_name(&s_grp[s_cm_group]), s_cm_page + 1, pages);
        else if (s_grp[s_cm_group].game == 1u && s_grp[s_cm_group].city == C704_CITY)   /* C704: the group name is the title */
            snprintf(title, sizeof title, "%s", cm_group_name(&s_grp[s_cm_group]));
        else snprintf(title, sizeof title, "%s cars", cm_group_name(&s_grp[s_cm_group]));
        psx_mod_write_word(lst + 16u * n + 0u, (134u << 16) | 320u);
        psx_mod_write_word(lst + 16u * n + 4u, 0x202u);      /* small font, centred */
        psx_mod_write_word(lst + 16u * n + 8u, s);
        psx_mod_write_word(lst + 16u * n + 12u, 0xFFFFFFFFu);
        s = cm_str(s, title);
        n++;
    }
    psx_mod_write_word(lst + 16u * n + 0u, 0xFFFFFFFFu);
    psx_mod_write_word(lst + 16u * n + 4u, 0);
    psx_mod_write_word(lst + 16u * n + 8u, 0);                /* label 0 ends the draw */
    psx_mod_write_word(lst + 16u * n + 12u, 0xFFFFFFFFu);
}
/* the row handler's triangle test: off while screens 1 / 2 are up (only over Driver 1's word or ours) */
static void cm_triangle(int off) {
    uint32_t w = psx_mod_read_word(DN_TRI_PC), want = off ? DN_TRI_OFF : DN_TRI_ORIG;
    if (w != want && (w == DN_TRI_ORIG || w == DN_TRI_OFF)) psx_mod_write_code_word(DN_TRI_PC, want);
}
/* C167: the cheats screen's down / up (FRONTEND 0x801C7200 / 0x801C72B8 'lw a0, 0x2e48(s0)') -> jal MSNDC (exe c167 cave:
 * the cursor sound, then the same load); the Day/Night loop's per-frame call 0x801C4B70 'jal 0x801C19C4' -> jal MSNDF (the
 * sound when MSNDW is set). Only over Driver 1's words (FRONTEND loaded) and only when the cave holds its code. */
static void fe_sound_patch(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C167"); en = !(e && *e == '0'); }
    if (psx_mod_read_word(0x8007B638u) != 0x27BDFFE8u) return;            /* exe c167 cave (addiu sp, sp, -24; C183: moved) */
    static const uint32_t site[3][3] = { { 0x801C7200u, 0x8E042E48u, 0x0C01ED8Eu }, { 0x801C72B8u, 0x8E042E48u, 0x0C01ED8Eu },
                                         { 0x801C4B70u, 0x0C070671u, 0x0C01ED9Fu } };   /* jal MSNDC 0x8007B638 / MSNDF 0x8007B67C */
    if (psx_mod_read_word(0x801C7204u) != 0u || psx_mod_read_word(0x801C72BCu) != 0u || psx_mod_read_word(0x801C4B74u) != 0u) return;
    for (int i = 0; i < 3; i++) {
        uint32_t w = psx_mod_read_word(site[i][0]), want = site[i][en ? 2 : 1];
        if (w != want && (w == site[i][1] || w == site[i][2])) psx_mod_write_code_word(site[i][0], want);
    }
}
/* C181: the city confirms' Survival skip (type 0x13 -> return 1 without the Day/Night screen) -> always the Day/Night path
 * (Survival recomputes its mission from CITY afterwards). Only over Driver 1's words; Driver 1 again with CHI_C181=0. */
#define C181_RCAVE 0x801CE060u
#define C181_RCAVE2 0x801CE0CCu
static void c181_race_patch(void) {
    /* RCAVE (10 words in the old Take a Ride row table's tail, free since the table moved to mod memory): the Day/Night screen
     * 0x801C4AE4 (weather + car), then tail jump to the game 0x801C4BC8(row) (returns to the confirm's 0x801C57E0).
     * C181 rest: a back-out (DN returns 0) goes to RCAVE2 (12 words in DN's own drawn list 0x801CE0CC, unused while cm_patch
     * points DN at the plugin's lists): the race city list's wipe-in 0x801C2114(0, 0x801CE2AC, 1), CH_SCREEN 6 (as the
     * confirm), then return 0 from the confirm itself (its frame: ra at +0x10, 0x18 B) = the list stays (before: the race type
     * list). */
    static const uint32_t cave[10] = { 0x27BDFFE0u, 0xAFBF0018u, 0x0C0712B9u, 0xAFA40014u, 0x8FA40014u, 0x10400015u,
                                       0x8FBF0018u, 0x080712F2u, 0x27BD0020u, 0x00000000u };
    static const uint32_t cave2[12] = { 0x00002021u, 0x3C05001Du, 0x24A5E2ACu, 0x0C070845u, 0x24060001u, 0x24080006u,
                                        0x3C09001Du, 0xAD28DE5Cu, 0x8FBF0030u, 0x00001021u, 0x03E00008u, 0x27BD0038u };
    const uint32_t site = 0x801C57D8u, orig = 0x0C0712F2u, call = 0x0C000000u | ((C181_RCAVE >> 2) & 0x3FFFFFFu);
    uint32_t w = psx_mod_read_word(site);
    if (w != orig && w != call) return;                       /* not Driver 1's race confirm */
    if (psx_mod_read_word(0x801C41DCu) != 0x3C049F08u) return;   /* the row table did not move (no slot package): no cave */
    int dn_moved = psx_mod_read_word(0x801C4B20u) != 0x2605E0CCu && psx_mod_read_word(0x801C4A38u) != 0x2463E0CCu;   /* cm_patch on */
    if (!c181_on() || !dn_moved) { if (w != orig) psx_mod_write_code_word(site, orig); return; }
    for (int i = 0; i < 10; i++)
        if (psx_mod_read_word(C181_RCAVE + 4u * (uint32_t)i) != cave[i]) psx_mod_write_code_word(C181_RCAVE + 4u * (uint32_t)i, cave[i]);
    for (int i = 0; i < 12; i++)
        if (psx_mod_read_word(C181_RCAVE2 + 4u * (uint32_t)i) != cave2[i]) psx_mod_write_code_word(C181_RCAVE2 + 4u * (uint32_t)i, cave2[i]);
    if (w != call) psx_mod_write_code_word(site, call);
}
/* C181 stage 4 (Infrastructure #9 02.11.): own Survival score tables for the new maps (0 Newtown, 1 Chicago, 2 Havana, 3 Las
 * Vegas, 4 Rio) in H = 0x80093A00 (zero block above the project words; exe c181s4 stops the boot / FMV clear at 0x80093A00):
 * 'C181' + 5 x 0x3C + byte sum. Guest code (exe c181s4): SWIN (the game runner's getter call 0x801C4BFC) exchanges LA's
 * Survival row (0x80086964; the new maps run LA's script, row 2) with the selected table when SWPF (0x800937FC, plugin: 1 +
 * table of the confirmed row, 0 = none) is set, SWOUT (the runner's epilogue 0x801C4CE4, after the score insert) exchanges it
 * back -> HUD best, the game over menu's ranking and the insert all see the map's own table, and LA's table is back before any
 * menu / save. Memcard: CAVS (MCARD save copy tail 0x800E8624) writes H behind Driver 1's 0x5E4 bytes (data 0x5E4..0x718; Driver
 * 1 never reads / verifies them), CAVL (Hi-Scores load 0x800E9B54) takes a valid tail into H, else empties the new tables (an
 * old save). The FRONTEND / MCARD jumps are written here (host-only: M8 = FRONTEND / MCARD disc patches). */
#define C184_SWPF 0x800937FCu
static int s4_exe(void) { return psx_mod_read_word(0x8007B8F8u) == 0x3C088009u && psx_mod_read_word(0x80074E10u) == 0x3C0C8009u; }
static int surv_table_of(int v) { if (v == V_NEWTOWN) return 0; int id = d2_id_of(v); return id >= 0 ? 1 + d2_parent(id) : -1; }   /* #353: MP = the city's table */
static void s4_fe_patch(void) {
    static const uint32_t site[2][3] = { { 0x801C4BFCu, 0x0C01B906u, 0x0C01EE3Eu },    /* jal 0x8006E418 -> jal SWIN */
                                         { 0x801C4CE4u, 0x8FBF0028u, 0x0801D36Au } };   /* lw ra, 0x28(sp) -> j SWOUT */
    int on = c181_on() && s4_exe();
    for (int i = 0; i < 2; i++) {
        uint32_t w = psx_mod_read_word(site[i][0]), want = on ? site[i][2] : site[i][1];
        if (w != want && (w == site[i][1] || w == site[i][2])) psx_mod_write_code_word(site[i][0], want);
    }
    /* the High Scores viewer: Survival rows 4..8 = the new tables (VGET 0x801C7A70, VCNT 0x801C798C when VWF), their names from
     * a 9-entry table (Driver 1's 4 + Newtown, Chicago, Havana, Las Vegas, Rio) the label load 0x801C79EC / F0 points at */
    {
        static uint32_t ntab;
        if (on && !ntab && (ntab = psx_mod_alloc_guest_memory(9u * 4u + 48u, 16u)) != 0u) {
            static const char* nm[5] = { "Newtown", "Chicago", "Havana", "Las Vegas", "Rio" };
            uint32_t at = ntab + 36u;
            for (int i = 0; i < 5; i++) { psx_mod_write_word(ntab + 16u + 4u * (uint32_t)i, at); at = cm_str(at, nm[i]); }
        }
        int vok = on && ntab && psx_mod_read_word(0x801C79ECu) != 0u;
        if (vok)
            for (int i = 0; i < 4; i++) {                    /* Driver 1's four names as the FRONTEND has them */
                uint32_t w = psx_mod_read_word(0x801CE09Cu + 4u * (uint32_t)i);
                if (psx_mod_read_word(ntab + 4u * (uint32_t)i) != w) psx_mod_write_word(ntab + 4u * (uint32_t)i, w);
            }
        const uint32_t vs[4][3] = { { 0x801C7A70u, 0x0C01B906u, 0x0C01D3C3u }, { 0x801C798Cu, 0x24020004u, 0x0C01D3D1u },
                                    { 0x801C79ECu, 0x3C03001Du, 0x3C030000u | ((ntab + 0x8000u) >> 16) },
                                    { 0x801C79F0u, 0x2463E09Cu, 0x24630000u | (ntab & 0xFFFFu) } };
        int ok = vok;
        for (int i = 0; i < 4 && ok; i++) { uint32_t w = psx_mod_read_word(vs[i][0]); if (w != vs[i][1] && w != vs[i][2]) ok = 0; }
        for (int i = 0; i < 4 && ok; i++)
            if (psx_mod_read_word(vs[i][0]) != vs[i][2]) psx_mod_write_code_word(vs[i][0], vs[i][2]);
        uint32_t vw = ok ? 1u : 0u;
        if (psx_mod_read_word(0x80093804u) != vw) psx_mod_write_word(0x80093804u, vw);
    }
    /* SWPF: the confirmed Survival row's own table (only a new map with Survival; LA / D1 maps: 0) */
    uint32_t f = 0;
    if (on && !s_classic && surv_game()) {
        int t = surv_table_of(s_virtual);
        if ((t >= 1 && surv_d2_ok(s_virtual)) || (t == 0 && nt_surv_ok())) f = (uint32_t)(1 + t);
    }
    if (psx_mod_read_word(C184_SWPF) != f) psx_mod_write_word(C184_SWPF, f);
}
/* every vblank: MCARD.BIN (0x800E6600, reloaded from the CD for each card screen) -> its save tail / Hi-Scores load jumps */
static void s4_mcard_vblank(void) {
    if (!c181_on() || !s4_exe()) return;
    if (psx_mod_read_word(0x800E6728u) != 0x4C534142u || psx_mod_read_word(0x800E85F0u) != 0x266805E0u) return;   /* MCARD 'BASL' */
    static const uint32_t site[2][3] = { { 0x800E8624u, 0x0803A205u, 0x0801D384u },    /* j 0x800E8814 -> j CAVS */
                                         { 0x800E9B54u, 0x0803A70Cu, 0x0801D3A0u } };   /* j 0x800E9C30 -> j CAVL */
    for (int i = 0; i < 2; i++)
        if (psx_mod_read_word(site[i][0]) == site[i][1]) psx_mod_write_code_word(site[i][0], site[i][2]);
}
static void c181_fe_patch(void) {
    s4_fe_patch();
    c181_race_patch();
    static const uint32_t site[3] = { 0x801C4468u, 0x801C457Cu, 0x801C477Cu };
    const uint32_t orig = 0x14620009u, want = c181_on() ? 0x10000009u : orig;   /* bne v1, v0, +9 -> beq zero, zero, +9 */
    for (int i = 0; i < 3; i++) {
        uint32_t w = psx_mod_read_word(site[i]);
        if (w != want && (w == orig || w == 0x10000009u)) psx_mod_write_code_word(site[i], want);
    }
}
static int cm_patch(int on) {
    uint32_t tab = s_cm_blk, lst = s_cm_blk + 0x100u;
    uint32_t ht = (tab + 0x8000u) >> 16, lt = tab & 0xFFFFu, hl = (lst + 0x8000u) >> 16, ll = lst & 0xFFFFu;
    const uint32_t site[11][3] = {
        { 0x801C4AECu, 0x3C12001Du, 0x3C120000u | ht }, { 0x801C4AF0u, 0x2644E0FCu, 0x26440000u | lt },
        { 0x801C4B50u, 0x2644E0FCu, 0x26440000u | lt }, { 0x801C4B1Cu, 0x3C10001Du, 0x3C100000u | hl },
        { 0x801C4B20u, 0x2605E0CCu, 0x26050000u | ll }, { 0x801C4B7Cu, 0x2604E0CCu, 0x26040000u | ll },
        { 0x801C4A2Cu, 0x3C03001Du, 0x3C030000u | hl }, { 0x801C4A38u, 0x2463E0CCu, 0x24630000u | ll },
        { 0x801C4A60u, 0x3C03001Du, 0x3C030000u | hl }, { 0x801C4A64u, 0x2463E0CCu, 0x24630000u | ll },
        { 0x801C4AC4u, 0x8C442DC0u, 0x8C442DBCu } };
    for (int i = 0; i < 11; i++) {                           /* only Driver 1's FRONTEND words (or ours) are touched */
        uint32_t w = psx_mod_read_word(site[i][0]);
        if (w != site[i][1] && w != site[i][2]) return 0;
    }
    for (int i = 0; i < 11; i++) {
        uint32_t want = on ? site[i][2] : site[i][1];
        if (psx_mod_read_word(site[i][0]) != want) psx_mod_write_code_word(site[i][0], want);
    }
    return 1;
}
static void car_menu_vblank(void) {
    c857_tick();                                              /* C857 (#367): the carousel's picture cache */
    c869_pic_tick();                                          /* C869 (#367): the pictures' paint follows the colour */
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C157_MENU"); en = !(e && *e == '0'); }
    static int fe_seen;                                       /* C174: the frontend was up last vblank */
    if (!en || !s_slot_enabled || s_classic || !fe_mark()) {   /* C215: + not while a level loads */
        s_cm_open = 0; s_cm_phase = 0; fe_seen = 0; s_c213_blink_ok = 0; s_c213_back = 0; s_c213_blink_kind = 0; s_c213_pend = 0;
        return;
    }
    s_c213_vbl++;
    fe_sound_patch();                                         /* C167 */
    c181_fe_patch();                                          /* C181 */
    c213_blink_vblank();                                      /* C213 */
    cars_index_load();
    skm_load();                                               /* C174 */
    if (!fe_seen) { s_wx = -1; s_wx_map = -1; s_la_day_sel = 0; s_surv_sel = 0; }   /* C174: a new frontend session forgets the weather (C181: + LA's choice) */
    fe_seen = 1;
    if (s_cars_n <= 0 && s_skm_state != 1) return;
    if (!s_cm_blk) s_cm_blk = psx_mod_alloc_guest_memory(0x600u, 16u);
    if (!s_cm_blk) return;
    int mis = c561_mission_row();                            /* C561: a Select Mission row opened the screen (the car list) */
    int car_mode = (chicago_active() || cm_d1_city() >= 0 || mis) && s_cars_n > 0;   /* D2 cities; C177: + Driver 1 cities */
    uint32_t screen = psx_mod_read_word(CH_SCREEN);
    uint32_t pad = psx_mod_read_word(PAD_PRESS) & 0xFFFFu, press = pad & ~s_cm_pad_prev;
    s_cm_pad_prev = pad;
    if (s_cm_phase == 0) {                                    /* the confirm's day / night (C174: rain = night level) */
        uint32_t dc = psx_mod_read_word(DN_CURSOR);
        psx_mod_write_word(DN_DAYNIGHT, race_game() ? 0u      /* C181: the race confirm keeps its mission (night = flag) */
                           : dc < (uint32_t)s_wx_n ? (uint32_t)wx_is_night(s_wx_rows[dc]) : dc & 1u);
        if (s_cm_open && dc < (uint32_t)s_wx_n && !mis) { s_wx = s_wx_rows[dc]; s_wx_map = wx_map_of_row(); }   /* C174 (C561: a
                                                              * mission keeps its own weather, u2_arm) */
    }
    static uint32_t city_cur = 0xFFFFFFFFu;
    uint32_t ccur = psx_mod_read_word(MENU_CURSOR);
    if (s_cm_open && (screen != 6u || ccur != city_cur)) {   /* DN left */
        /* C213 (c): left by triangle (Driver 1 leaves the screen in the frame it reads the press; the pad word keeps it while
         * the city confirm's wipe runs) -> the city list goes to its first row */
        if (c213_on() && screen != 6u && (pad & 0x10u)) s_c213_back = 1;
        if (s_c213_pend == C213P_GROUPS || s_c213_pend == C213P_CARS || s_c213_pend == C213P_SPAWN) {   /* C213B: left while a
                                                              * change waited: no open later */
            s_c213_pend = 0; psx_mod_write_word(C213_BLNKW, 0u); s_c213_blink_kind = 0;
        }
        s_cm_open = 0; s_cm_phase = 0;
    }
    if (!s_cm_open || s_cm_phase == 0) {                      /* C172: the triangle test back once no car screen is up */
        if (s_cm_tri_hold > 0 && !(pad & 0x10u)) s_cm_tri_hold--;
        cm_triangle(s_cm_tri_hold > 0);
    }
    city_cur = ccur;
    if (!s_cm_open) {                                         /* the Day/Night screen is not up: keep its phase-1 tables ready */
        s_nt_auto = 0;
        s_cm_phase = 0; s_cm_page = 0;
        uint32_t lst = s_cm_blk + 0x100u;
        int armed = 1;
        for (int r = 0; r < WX_N; r++) if (psx_mod_read_word(lst + 16u * r + 4u) & 0xFFu) armed = 0;
        /* DN's init runs row 0's highlight (0x801C4A2C: list[cursor].byte4 = 1 in OUR list): that is the open signal */
        if (screen == 6u && !armed && s_cm_blk_armed) {
            s_cm_open = 1; s_cm_blk_armed = 0;
            c562_dn_open();                                   /* C562: no start chosen on this screen yet */
            if (race_game()) {                                /* C181: the race confirm set its type in the frame DN opened:
                                                               * the rows built before it (another map / type) are redone */
                car_mode = cm_d1_city() >= 0 && s_cars_n > 0;
                cm_tables(car_mode);
                if (psx_mod_read_word(DN_CURSOR) >= (uint32_t)s_wx_n) psx_mod_write_word(DN_CURSOR, 0);
            }
        }
        else {
            for (int r = 0; r < WX_N; r++) psx_mod_write_word(lst + 16u * r + 4u, 0x200u);   /* re-arm (byte4 0) */
            cm_tables(car_mode);
            if (!cm_patch(1)) return;
            c213_blink_patch(1);                          /* C213 (b) */
            uint32_t mk = c213_on() ? (c213b_on() ? C213_MARK_B : C213_MARK_A) : 0u;   /* runner: C213 menu / round 2 order */
            if (psx_mod_read_word(C213_MARK) != mk) psx_mod_write_word(C213_MARK, mk);
            s_cm_blk_armed = 1;
            return;
        }
    }
    cm_groups_build();
    /* C177: Newtown (C181: + Day-only Desert, C194: Interview) opens straight on the car groups (once a visit) */
    int ntmap = wx_map_of_row() == 9 || wx_map_of_row() == WXM_IVIEW || (wx_map_of_row() == WXM_DESERT && s_wx_n == 1)
                || mis;                                       /* C561: a mission row opens on the car groups too */
    if (s_cm_phase == 0) {
        int nt = ntmap && !s_nt_auto, due = s_c213_pend == C213P_GROUPS && c213_due();
        if (s_c213_pend && !due) return;                    /* C213B (g): the shutter is closing: the weather screen stays */
        if (nt) s_nt_auto = 1;
        if (car_mode && ((press & 0x40u) || nt || due) && s_grp_n > 0) {    /* cross on Day / Night: screen 1 (the groups) */
            if (!nt && !due && c213_defer(C213P_GROUPS, 0)) return;   /* C213B (g): change once the shutter is shut */
            s_c213_pend = 0;
            s_cm_phase = 1; s_cm_page = 0;
            int g = c213_on() ? 0 : cm_own_group();          /* C213 (c): the top row (C213B (j): Miami, Driver 1's order) */
            if (mis && c561_group() >= 0) g = c561_group();  /* C561: on the mission's own car (cross, cross = as before) */
            s_cm_page = g / CM_ROWS;
            psx_mod_write_word(DN_CURSOR, (uint32_t)(g % CM_ROWS));
            cm_triangle(1); s_cm_tri_hold = 3;
            cm_tables(car_mode);
            if (!c213b_on()) cm_sound();                     /* C213B (f): Driver 1's select click plays alone, to its end */
            if (!nt && !c213b_on()) c213_blink(2u);          /* C213 (b): a weather was chosen (C213B: deferred above) */
        }
        return;
    }
    /* C213B (i): a map that opens on the groups leaves them with Driver 1's own Back (DN returns to the map list); the
     * triangle test comes back once the press that brought us here is released */
    int ntback = c213b_on() && ntmap && s_cm_phase == 1;
    if (ntback) {
        if (s_cm_tri_hold > 0 && !(pad & 0x10u)) s_cm_tri_hold--;
        cm_triangle(s_cm_tri_hold > 0);
    } else {
        cm_triangle(1); s_cm_tri_hold = 3;
    }
    if (s_c213_pend == C213P_CARS) {                         /* C213B (g): the group's cars once the shutter is shut */
        if (!c213_due()) return;
        int k = s_c213_pend_arg;
        s_c213_pend = 0;
        s_cm_group = k; cm_list_build(k);
        s_cm_phase = 2; s_cm_page = 0;
        c857_cursor(mis ? c561_row(k) : 0);                 /* C561: the mission's car row (C857: its carousel page) */
        cm_triangle(1); s_cm_tri_hold = 3;
        cm_tables(car_mode);
        return;
    }
    if (s_c213_pend == C213P_SPAWN) {                        /* C562: the start points once the shutter is shut */
        if (!c213_due()) return;
        s_c213_pend = 0;
        s_cm_phase = 3; s_cm_page = 0;
        psx_mod_write_word(DN_CURSOR, 0);
        cm_triangle(1); s_cm_tri_hold = 3;
        cm_tables(car_mode);
        return;
    }
    int pages = cm_pages();
    uint32_t cur = psx_mod_read_word(DN_CURSOR);
    if (s_cm_phase == 2) {                                   /* C173: greyed rows stay small / light (0x202; 0x203 under the
                                                              * cursor) - the row highlight handler rewrites byte 4 */
        uint32_t lst = s_cm_blk + 0x100u;
        int m = cm_rows_on_page(s_cm_page);
        for (int r = 0; r < m; r++) {
            int k = s_cm_page * CM_ROWS + r;
            if (k >= s_cm_list_n || s_cm_list[k] < 0 || !s_car_miss[s_cm_list[k]]) continue;
            uint32_t want = 0x202u | ((uint32_t)r == cur ? 1u : 0u);
            if (psx_mod_read_word(lst + 16u * r + 4u) != want) psx_mod_write_word(lst + 16u * r + 4u, want);
        }
    }
    if ((press & 0x10u) && !ntback) {                        /* triangle: screen 2 -> 1, screen 1 -> Day / Night */
        if (s_cm_phase == 3) {                               /* C562: start points -> the cars (top row, C213 (c)) */
            s_cm_phase = 2; s_cm_page = 0;
            psx_mod_write_word(DN_CURSOR, 0);
        } else if (s_cm_phase == 2) {
            s_cm_phase = 1; s_cm_page = c213_on() ? 0 : s_cm_group / CM_ROWS;
            psx_mod_write_word(DN_CURSOR, c213_on() ? 0u : (uint32_t)(s_cm_group % CM_ROWS));   /* C213 (c): top row */
        } else {
            s_cm_phase = 0; s_cm_page = 0;
            psx_mod_write_word(DN_CURSOR, c213_on() ? 0u : psx_mod_read_word(DN_DAYNIGHT) & 1u);
        }
        cm_tables(car_mode);
        cm_sound();
        c213_blink(1u);                                      /* C213 (b): back = the shutter opens (as Driver 1's back) */
        return;
    }
    if (s_cm_phase == 2 && c869_input(press)) return;        /* C869 (#367): Up / Down = the car's colour (default off) */
    if ((press & (0x8000u | 0x2000u)) && pages > 1) {        /* left / right: turn the page */
        s_cm_page = (s_cm_page + ((press & 0x8000u) ? pages - 1 : 1)) % pages;
        int m = cm_rows_on_page(s_cm_page);
        if (cur >= (uint32_t)m) psx_mod_write_word(DN_CURSOR, (uint32_t)(m - 1));
        cm_tables(car_mode);
        cm_sound();
        return;
    }
    if (press & 0x40u) {
        int k = s_cm_page * CM_ROWS + (int)cur;
        if (s_cm_phase == 1) {                               /* cross on a group: screen 2 (its cars, page 1) */
            if (k < 0 || k >= s_grp_n) return;
            if (c213_defer(C213P_CARS, k)) return;           /* C213B (g)/(f): after the shutter, no extra sound */
            s_cm_group = k; cm_list_build(k);
            s_cm_phase = 2; s_cm_page = 0;
            c857_cursor(mis ? c561_row(k) : 0);             /* C561: the mission's car row (C857: its carousel page) */
            cm_tables(car_mode);
            cm_sound();
            c213_blink(2u);                                  /* C213 (b): a group was chosen */
            return;
        }
        if (s_cm_phase == 3) {                               /* C562: cross on a start point: Driver 1's confirm runs */
            if (k >= 0 && k < c562_nslots()) c562_choose(k);
            return;
        }
        if (k < 0 || k >= s_cm_list_n) return;               /* cross on a car: Driver 1's confirm runs this frame */
        int idx = s_cm_list[k];
        if (idx >= 0 && s_car_miss[idx]) return;             /* C173: greyed row (its confirm is NOP_FN) */
        int raw_idx = idx;
        idx = c560_pick(idx);                                /* C560: the running map's own row = its own car (-1) */
        idx = c833_own(raw_idx, idx, mis);                   /* C833 / C834 (#350): an own Driver 2 car with a paint -> its pack */
        idx = c869_own(idx, mis);                            /* C869 (#367): the own car in another colour -> its pack */
        c838_own(raw_idx, idx, mis);                         /* C838 (#354): the start car row = the city's own car (paint) */
        int pd1 = mis ? c561_d1_city() : cm_d1_city();       /* C561: a Driver 1 mission's map */
        if (idx != s_car_sel || (idx >= 0 && !s_pack) || s_pick_d1 != pd1) { s_pick_d1 = pd1; pack_select(idx); }
        c833_pick(idx, mis);                                 /* C833 / C834 (#350): the paint of this pick (default off) */
        c869_pick(idx, mis);                                 /* C869 (#367): the carousel colour of this pick (default off) */
        if (race_game() && race_map() == 2) {               /* C181: a race in LA: the weather picks LA's day / night level */
            s_la_day = s_have_laday && s_wx >= 0 && !wx_is_night(s_wx); s_la_day_sel = 1;
            if (s_virtual != V_LA) select_virtual(V_LA);
        }
        fprintf(stdout, "driver.chicago: C157 car select: %s\n", idx < 0 ? "own car" : s_cars[idx].name); fflush(stdout);
        if (c562_screen()) {                                 /* C562: the start-point screen (the car's confirm is NOP_FN) */
            if (c213_defer(C213P_SPAWN, 0)) return;
            s_cm_phase = 3; s_cm_page = 0;
            psx_mod_write_word(DN_CURSOR, 0);
            cm_tables(car_mode);
            cm_sound();
        }
    }
}

static void chicago_slot_vblank(void) {
    c215_vblank();                                       /* C215: before the frontend writers */
    if (psx_mod_read_word(IN_FRONTEND) != 0u) c240_level_end();   /* C269: no C240 list swap in the frontend */
    c255_vblank();                                      /* C255: Driver 2 tile depth bias (TB words) */
    c484_vblank();                                      /* C484 (#177): sprite shadows over the ground (SHB word) */
    c642_hdr_pre();                                      /* #215 C642: the replay header before the syncs below write it */
    cheats_vblank();
    c569_vblank();                                       /* #191 C569-C574: header bits, LOW POLY player, HANDLING */
    c876_vblank();                                       /* C876 (#371): the dropped ground back on quit / cheat off / city change */
    c627_hdr_vblank();                                   /* #204 C627-C631: replay header bits 25-29 */
    c642_hdr_vblank();                                   /* #215 C642 MIRROR: header bit 31, demo, code words */
    c265_vblank();                                       /* C265: cheats back after the attract demo */
    c695_vblank();                                       /* #245 C695: the selection back in the menus / after a demo (CHI_C695) */
    car_menu_vblank();                                   /* C157 */
    u2_mainmenu_vblank();                                /* C268 U1 / #86 C288: the Undercover screen + Select Mission (CHI_U2=1 only) */
    c287_vblank();                                       /* C287 (#86): PRO stamp (Driver 1 Pro, CHI_C287) */
    variant_vblank();
    c701_vblank();                                       /* #251 C701: answerphone 'Choose car' row + picker (CHI_C701) */
    if (s_menu && s_slot_enabled && psx_mod_read_word(MENU_ADDR) == 0)
        menu_tables();                                    /* before the menu's first init reads it */
    if (s_menu && s_slot_enabled && fe_mark()) {          /* C215: not while a level loads */
        uint32_t cur = psx_mod_read_word(MENU_CURSOR);
        int n;
        const MenuRow* rows = page_rows(&n);
        uint32_t pad = psx_mod_read_word(PAD_PRESS) & 0xFFFFu;
        int pdue = s_c213_pend == C213P_PAGE && c213_due();
        if (!s_c213_pend && cur < (uint32_t)n && rows[cur].kind == R_PAGE) s_u2_page_to = rows[cur].city;   /* C268 */
        if (pdue || (!s_c213_pend && cur < (uint32_t)n && rows[cur].kind == R_PAGE && (pad & 0x40u) && !(s_pad_prev & 0x40u)
                     && !c288_block_turn())) {      /* C288 (#86): the cross that opened Select Mission's list */
            if (pdue || !c213_defer(C213P_PAGE, 0)) {     /* C213B (g): the page turns once the shutter is shut */
                s_c213_pend = 0;
                s_page = u2_next_page(s_page, s_u2_page_to);   /* cross on the page row: turn the page (C268: to its page) */
                psx_mod_write_word(MENU_CURSOR, 0);
                apply_first_row();
                cur = 0;
                rows = page_rows(&n);
                if (!pdue) c213_blink(2u);                /* C213 (b) */
                if (!pdue && c213b_on()) { fprintf(stdout, "driver.chicago: C213 page turned at once (shutter not ready)\n"); fflush(stdout); }
            }
        } else if (s_c213_back && psx_mod_read_word(CH_SCREEN) == 2u) {
            s_c213_back = 0;                              /* C213 (c): back from the weather screen -> the page's first row */
            if (!s_classic && cur != 0u) {
                psx_mod_write_word(MENU_CURSOR, 0);
                apply_first_row();
                cur = 0;
            }
        }
        s_pad_prev = pad;
        u2_menu_cursor(s_page, (int)cur);                 /* C268: a mission row arms its mission */
        if (cur < (uint32_t)n && rows[cur].virt >= 0) {   /* a row of index 3: which level it loads */
            if (rows[cur].virt != s_virtual) select_virtual(rows[cur].virt);
            s_slot_chicago = s_virtual == V_CHICAGO;
        }
        if (c206_load()) {                               /* C206: every row's own picture */
            /* the list reopened after a game on page 2: FRONTEND's init drew Miami's quad / city for row 0 (Chicago) */
            if (!s_classic && s_page && cur == 0u && psx_mod_read_word(0x801D2DB0u) == 0x001D2D10u)
                apply_first_row();
            const MenuRow* r = cur < (uint32_t)n ? &rows[cur] : NULL;
            /* C206 v6: a page row's NOP handler leaves the previous row's quad (Miami's after a wrap from Miami): show LA's
             * quad = the slot our cover goes into, as apply_first_row does (only inside the list: the quad word is LA's /
             * Miami's family there) */
            if (r && r->kind == R_PAGE && c206_pic_of(r) >= 0
                && (psx_mod_read_word(0x801D2DB0u) & 0x7FFFFF00u) == 0x001D2D00u && psx_mod_read_word(0x801D2DB0u) != 0x801D2D60u)
                psx_mod_write_word(0x801D2DB0u, 0x801D2D60u);
            c206_vblank(r);
        }
        else preview_vblank(cur < (uint32_t)n && d2_virtual(rows[cur].virt));
        menu_tables();
    }
    /* Day/Night for the Chicago row: its confirm (Miami's) sets mission 0x78 and the Day/Night
     * screen adds the choice (0 day / 1 night). With city index 3 that is Chicago: the mission
     * goes back to LA's Take a Ride (0x7C: MISSION.BLK entry 0x5C, city 3) and the choice is kept. */
    if (s_slot_enabled && psx_mod_read_word(CITY_WORD) == 3u) {
        uint32_t m = psx_mod_read_word(MISSION_NUMBER);
        if ((m == 0x78u || m == 0x79u || m == 0x7Du) && c561_confirmed()) {
            /* C561: a Select Mission row's car list confirmed (Miami's confirm: 0x78 + day / night) -> the row's own mission:
             * a Driver 1 mission's number, a Driver 2 mission = LA's 0x7C (U2 runs it); city / time / weather stay the armed ones */
            uint32_t want = c561_d1_mission() ? (uint32_t)c561_d1_mission() : 0x7Cu;
            psx_mod_write_word(MISSION_NUMBER, want);
            fprintf(stdout, "driver.chicago: C561 Select Mission confirmed with the car list: mission %#x\n", (unsigned)want); fflush(stdout);
        } else if ((m == 0x78u || m == 0x79u || m == 0x7Du) && surv_game()) {
            /* the Survival flow replaces the mission (0x64 + map) in the frame the screen confirms: the night choice is read
             * from the highlighted weather (rain = the night level), not from 0x78 / 0x79 */
            int wnight = s_wx >= 0 && s_wx_map >= 0 ? wx_is_night(s_wx) : (int)(psx_mod_read_word(DN_DAYNIGHT) & 1u);
            if (s_virtual == V_LA) {                             /* C181: Survival's LA row: its Day/Night choice */
                int d = s_have_laday && !wnight;
                if (d != s_la_day || !s_la_day_sel)
                    fprintf(stdout, "driver.chicago: C181 Survival Los Angeles %s\n", d ? "day" : "night");
                s_la_day = d; s_la_day_sel = 1;
            } else if (d2_virtual(s_virtual) && surv_d2_ok(s_virtual)) {   /* C181 stage 3: a D2 city's Survival */
                int night = wnight;
                if (!s_surv_sel || night != s_chi_night)
                    fprintf(stdout, "driver.chicago: C181 Survival %s %s\n", s_d2c[s_assets_city].name, night ? "night" : "day");
                s_chi_night = night; s_slot_chicago = 1; s_surv_sel = 1;
            } else if (s_virtual == V_NEWTOWN && nt_surv_ok()) {   /* C181 stage 3: Newtown's Survival (Day only) */
                if (!s_surv_sel) fprintf(stdout, "driver.chicago: C181 Survival Newtown\n");
                s_surv_sel = 1;
            }
        } else if ((m == 0x78u || m == 0x79u || m == 0x7Du) && (s_virtual == V_NEWTOWN || s_virtual == V_IVIEW
                   || (s_virtual == V_TRAIN && c213b_on())) && newtown_cars()) {
            psx_mod_write_word(MISSION_NUMBER, 0x7Cu);   /* C177: Newtown's car list confirm -> LA's Take a Ride route (C194: Interview
                                                          * too: the extras swap below then gives it its own mission 0xAE; C213B
                                                          * (k): the Desert = LA's 0x7C with CITY 6, as its own row did) */
            fprintf(stdout, "driver.chicago: %s (car list)\n", s_virtual == V_IVIEW ? "Interview" : s_virtual == V_TRAIN ? "Desert" : "Newtown");
        } else if ((m == 0x78u || m == 0x79u || m == 0x7Du) && s_virtual == V_LA && s_have_laday) {
            s_la_day = m == 0x78u;                        /* C63: the LA row's Day/Night choice */
            psx_mod_write_word(MISSION_NUMBER, 0x7Cu);
            fprintf(stdout, "driver.chicago: Los Angeles %s\n", s_la_day ? "day" : "night");
        } else if (m == 0x78u || m == 0x79u || m == 0x7Du) {
            s_chi_night = m != 0x78u;
            if (d2_id_of(s_virtual) <= 0) select_virtual(V_CHICAGO);   /* the Chicago row (or LA's confirm) */
            s_slot_chicago = 1;
            psx_mod_write_word(MISSION_NUMBER, 0x7Cu);
            fprintf(stdout, "driver.chicago: %s %s\n", s_d2c[s_assets_city].name, s_chi_night ? "night" : "day");
        }
    }
    /* C181: no score table for this map yet (stage 4). The game over menu FUN_8006C964 computes its record flag 0x80096F00 at
     * entry (an earlier write is overwritten) and skips the score when the mission block's byte +0x2E4 (0x800C71E8; set 1 by
     * the mission init 0x80068384, cleared by the Driving Game scripts, read only there) is set: keep it 1 while it runs. */
    if (surv_new_map() && !s4_exe() && psx_mod_game_started() && psx_mod_read_byte(0x800C71E8u) == 0u)
        psx_mod_write_byte(0x800C71E8u, 1u);              /* stage 4 exe present: the map's own table instead */
    if (s_slot_enabled && !s_classic && psx_mod_read_word(CITY_WORD) == 3u && extra_mission(s_virtual)
        && psx_mod_read_word(MISSION_NUMBER) == 0x7Cu) {
        psx_mod_write_word(MISSION_NUMBER, extra_mission(s_virtual));
        fprintf(stdout, "driver.chicago: Take a Ride -> mission 0x%X (level %d)\n", (unsigned)extra_mission(s_virtual), s_virtual);
        if (extra_mission(s_virtual) == 0xAEu) s_iv_sel = 1;
    }
    /* C80 (user R43: the selector's Interview without its timer): the IVIEW.BIN overlay (0x801E0000) adds 2 per update
     * to its timer 0x801E4278 (store 0x801E0738, a jump's delay slot) and ends the test at 0x1000 (0x801E0714); the
     * clock is drawn by 0x801E1248 (jal 0x801E0424). Only the selector's Interview (s_iv_sel: set by its Take a Ride
     * confirm, cleared when the frontend loads again; Undercover's interview keeps its timer): both become nops, re-checked
     * every vblank (Play Again reloads the overlay). RAM code: the runtime drops a native copy of changed code.
     * CHI_C80=0: unchanged. Host-only (M8: the same two words patched by guest code after the overlay load). */
    {
        static int c80 = -1, mark_prev = 1;
        if (c80 < 0) { const char* e = getenv("CHI_C80"); c80 = !(e && *e == '0'); }
        int mark = psx_mod_read_word(MENU_MARK) == 0x0172001Au;
        if (mark && !mark_prev) s_iv_sel = 0;                /* a new frontend session */
        mark_prev = mark;
        if (c80 && s_iv_sel && psx_mod_read_word(CITY_WORD) == 2u && psx_mod_read_word(0x801E0714u) == 0x28621000u) {
            if (psx_mod_read_word(0x801E0738u) == 0xAC824278u) psx_mod_write_word(0x801E0738u, 0u);
            if (psx_mod_read_word(0x801E0424u) == 0x0C078492u) {
                psx_mod_write_word(0x801E0424u, 0u);
                fprintf(stdout, "driver.chicago: C80 Interview (selector): timer + clock off\n");
            }
            /* C85 (user: hits never end the test, no X marks; the comments stay): the hit counter 0x801E35B8 (0..4) is
             * stored at 0x801E0D7C after the comment / speech; the X marks (0x801E1BCC) and the stop at 4 (0x801E0828)
             * read it -> the store becomes a nop, hits stay 0 (Polish 23.10.). CHI_C85=0: unchanged. */
            static int c85 = -1;
            if (c85 < 0) { const char* e = getenv("CHI_C85"); c85 = !(e && *e == '0'); }
            if (c85 && psx_mod_read_word(0x801E0D7Cu) == 0xAC8235B8u) {
                psx_mod_write_word(0x801E0D7Cu, 0u);
                fprintf(stdout, "driver.chicago: C85 Interview (selector): hits never counted\n");
            }
        }
    }
    {
        int via_la = via_la_for(s_virtual) && is_extra(s_virtual);
        int on = s_slot_enabled && !s_classic && via_la && (psx_mod_read_word(MISSION_NUMBER) == 0x7Cu
                 || (s_virtual == V_NEWTOWN && nt_surv_now()));   /* C181: + Newtown Survival (LA's 0x66 with CITY 7) */
        uint32_t want_op = 0x24020000u | (uint32_t)(on ? s_virtual : 0);   /* addiu v0, zero, CITY */
        /* C135 (probe q73 freeze dumps): code words MUST go through psx_mod_write_code_word; a plain data write left the
         * native block running 'lw v0,4(t0)' (LA's CITY 3) while the plugin ran Newtown / Desert: the level loaded with
         * the wrong city's tables and a REPLAY.BLK read ran past the top of RAM into the exception vectors (FAIL-FAST
         * unknown dispatch 0x04200374 / 0x0C010034, ra 0x80077AC8). */
        uint32_t w = psx_mod_read_word(CITY_OP_WORD);
        if (on && w != want_op && (w == CITY_OP_ORIG || (w & 0xFFFFFFF8u) == 0x24020000u)) psx_mod_write_code_word(CITY_OP_WORD, want_op);
        else if (!on && (w & 0xFFFFFFF8u) == 0x24020000u) psx_mod_write_code_word(CITY_OP_WORD, CITY_OP_ORIG);
    }
    if (s_sea_level)                                       /* the flag word shares the sea level block */
        psx_mod_write_word(CHICAGO_FLAG_ADDR, chicago_active() ? 1u : 0u);
    {   /* S4a (20.10.): CHI_S4=1 -> the exe keeps a level's cell objects on the heap when they fit (Driver 1's own
         * layout, PS1-native); 0 (default for now) = the mod buffer for every city as before */
        static int s4 = -1;
        if (s4 < 0) {                                        /* env CHI_S4=1, or a file chi_s4.flag next to the exe (probes) */
            const char* e = getenv("CHI_S4");
            if (e && *e) s4 = (*e == '1') ? 1 : 0;
            else { FILE* f = fopen("chi_s4.flag", "rb"); s4 = f ? 1 : 0; if (f) fclose(f); }
            fprintf(stdout, "driver.chicago: S4 (cell objects on the heap when they fit) %s\n", s4 ? "on" : "off");
        }
        if (psx_mod_read_word(S4_FLAG_ADDR) != (uint32_t)s4) psx_mod_write_word(S4_FLAG_ADDR, (uint32_t)s4);
    }
    c277_vblank();                                         /* C277 (#88): Pro Miami decks */
    c342_nosky_vblank();                                   /* C342 (#110) test aid: no sky dome while a file exists */
    if (!s_slot_enabled || !psx_mod_game_started())
        return;
    if (!level_entry_apply())
        return;
    /* Take a Ride start: the mission script still names LA's start */
    int extra_run = is_extra(s_virtual) && psx_mod_read_word(CITY_WORD) == (uint32_t)s_virtual;
    if (!other_level_active() && !extra_run)
        return;
    if (extra_mission(s_virtual))                          /* their own missions carry their starts */
        return;
    const int32_t* cs = s_chi_night ? s_chi_start_n : s_chi_start;     /* C156: night start where D2's differs */
    int32_t sx = d2_virtual(s_virtual) ? cs[0] : s_level_start[s_virtual][0];
    int32_t sz = d2_virtual(s_virtual) ? cs[1] : s_level_start[s_virtual][1];
    int32_t u2x = 0, u2z = 0, u2rot = 0;
    int u2s = d2_virtual(s_virtual) && u2_start(&u2x, &u2z, &u2rot);   /* C268 U1: the D2 mission's own start */
    if (u2s) { sx = u2x; sz = u2z; }
    int c309s = d2_virtual(s_virtual) && c309_start(&u2x, &u2z, &u2rot);   /* C309 (#103): a Driver 2 attract demo's start */
    if (c309s) { sx = u2x; sz = u2z; u2s = 1; }
    /* C156 (Analyst): LA's script follows the start with '0x34 5' (heading 5; case 0x34 stores it in 0x800C7030, which
     * 0x800148C4 copies to the car at level start): a D2 city with its own heading (sidecar word 54) gets D2's there, so
     * Driver 1's own start code faces the car (PS1-native: the heading in the script data) */
    int rot_on = (d2_virtual(s_virtual) && s_have_rot) || u2s;
    int32_t rot_w = u2s ? u2rot : s_start_rot;
    /* C156: a start already moved to the OTHER time of day's point (the day / night choice can settle after the first
     * rewrite: Las Vegas / Rio night kept the day point) is moved again */
#define START_STALE(x, z) (((x) == s_la_start[0] && (z) == s_la_start[1]) || (d2_virtual(s_virtual) && ((x) != sx || (z) != sz) && (((x) == s_chi_start[0] && (z) == s_chi_start[1]) || ((x) == s_chi_start_n[0] && (z) == s_chi_start_n[1]))))
    /* the mission parse copies the start into (x, y, z) vectors at once; the car is placed
     * from them only at level start: rewrite x / z there (checked every vblank) */
    static const uint32_t copies[] = { 0x800C71A8u, 0x801FD790u };
    for (unsigned i = 0; i < sizeof copies / sizeof copies[0]; i++)
        if (START_STALE((int32_t)psx_mod_read_word(copies[i]), (int32_t)psx_mod_read_word(copies[i] + 8u))) {
            psx_mod_write_word(copies[i], (uint32_t)sx);
            psx_mod_write_word(copies[i] + 8u, (uint32_t)sz);
            if (rot_on && psx_mod_read_word(START_HEADING) == 5u)
                psx_mod_write_word(START_HEADING, (uint32_t)(rot_w & 4095));
            /* C50 (14.10.): on Play Again the script is parsed again at once, and y is taken from the
             * ground at LA's start in the loaded map; outside a small map (Newtown, Interview, Training)
             * that is garbage (car at y 4524, game stuck). Keep the y of the level's first load. */
            {
                static int32_t first_y[16][2];
                static uint8_t have_y[16][2];
                int v = s_virtual & 15;                 /* #353: V_CHIMP.. 10..14 (was & 7: 10 = Interview's 2) */
                int32_t y = (int32_t)psx_mod_read_word(copies[i] + 4u);
                if (!have_y[v][i]) { first_y[v][i] = y; have_y[v][i] = 1; }
                else if (y != first_y[v][i]) psx_mod_write_word(copies[i] + 4u, (uint32_t)first_y[v][i]);
                fprintf(stdout, "driver.chicago: start vector %u (level %d): y %d, first load %d\n",
                        i, s_virtual, (int)y, (int)first_y[v][i]);
            }
            /* night: LA's own night look (CITY 3) on D2's night textures, without Driver 1's
             * extra night dimming on top (user R15: it should look like D2's night) */
            psx_mod_write_word(NIGHT_FLAG, 0u);
        }
    /* the script itself, rescanned every 30 vblanks: Play Again reloads it with LA's start */
    if (++s_start_done % 30 != 0)
        return;
    for (uint32_t a = MISSION_LO; a < MISSION_HI; a += 4u)
        if (psx_mod_read_word(a) == 0x13u && (START_STALE((int32_t)psx_mod_read_word(a + 4u), (int32_t)psx_mod_read_word(a + 8u)))) {
            psx_mod_write_word(a + 4u, (uint32_t)sx);
            psx_mod_write_word(a + 8u, (uint32_t)sz);
            if (rot_on && psx_mod_read_word(a + 12u) == 0x34u && psx_mod_read_word(a + 16u) == 5u)
                psx_mod_write_word(a + 16u, (uint32_t)(rot_w & 4095));
            fprintf(stdout, "driver.chicago: Take a Ride start moved (level %d) at 0x%08X, heading %d\n", s_virtual, (unsigned)a,
                    rot_on ? (int)(rot_w & 4095) : 5);
        }
#undef START_STALE
}

