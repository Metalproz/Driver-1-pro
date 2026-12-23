/* C560 / C561 / C562 (Infrastructure #189, 20.11., user probe-55 feedback; ROADMAP C560-C562, NOTES '#189').
 * Included by driver_chicago.c after the U2 plugin (uses its page / arming state). All three default OFF.
 *
 * C560 (CHI_C560=1): one car list for every map. The car groups are the index groups only (Driver 1 Miami .. Interview, Driver 2
 *   Chicago .. Rio; no own-car-only group for a map without pack rows: the Desert's pushed Rio to a second page), every group's
 *   list starts with its city's own player car (C213 (d)) and has no 'Own car' row: a picked row that is the running map's own
 *   car (Driver 1 model 5, Driver 2 the 0x80 row) loads that map's own car without a pack (c560_pick), so classic picks stay
 *   bit-exact. The Desert / Interview own cars (no pack row, no name) are no longer offered.
 * C561 (CHI_C561=1): Select Mission rows (Driver 1 + Driver 2 pages) confirm through Miami's confirm = the Day/Night screen,
 *   which opens straight on the car groups (as Newtown) with the cursor on the mission's own car (cross, cross = the mission's
 *   car as before); the confirmed 0x78 / 0x79 is turned back into the row's mission (driver_chicago.c remap block). A Driver 1
 *   mission keeps the pick (s_pick_d1 = its map) through d1_running (c561_d1_running); a Driver 2 mission uses its city's pack
 *   path (u2_arm only re-arms the mission car while the list cursor is on a row). The mission's weather / time stay U2's.
 * C562 (CHI_C562=1): Free Ride (Take a Ride) and Survival get a start-point screen after the car (phase 3 of the Day/Night
 *   screen, same font / rows / wipe as the car list): 4 rows per map, row 1 'Default Spawn' = today's start (no change at
 *   all), rows 2-4 = the table below (D1 units; Driver 2 points = Driver 2 mission starts from MISSIONS.BLK converted with the
 *   city's d2_surface scale / offset). The chosen point goes into the mission script at the parse (the '0x13 x z' start and
 *   its '0x34 heading'; Survival also the pursuing cop '0x14 1 heading x z', 6000 behind the start facing the same way, like
 *   Driver 1's own Survival cops), the same way C156 / C181 move the default starts: PS1-native data path (the operands in the
 *   script). Quick Replay / Play Again parse again with the same point. Host-only part (M8 list): the menu rows / state. */
static int c56x_flag(const char* name) { const char* e = getenv(name); return e && *e == '1'; }
static int c560_on(void) { static int v = -1; if (v < 0) v = c56x_flag("CHI_C560"); return v; }
static int c561_on(void) { static int v = -1; if (v < 0) v = c56x_flag("CHI_C561"); return v; }
static int c562_on(void) { static int v = -1; if (v < 0) v = c56x_flag("CHI_C562"); return v; }

/* ---- C561 --------------------------------------------------------------------------------------------------------- */
static int s_c561_run;                                     /* the Driver 1 mission launched with the car list (0 none) */
static int s_c561_d2pick;                                  /* the Driver 2 mission whose car the player picked (u2_arm keeps it) */
static int c561_mission_row(void) {
    if (!c561_on() || !s_slot_enabled || s_classic) return 0;
    if (psx_mod_read_word(CH_SCREEN) == 1u) { s_c561_run = 0; s_c561_d2pick = 0; return 0; }   /* the main menu: a new choice */
    if (s_page < 2) return 0;
    int n; const MenuRow* rows = page_rows(&n);
    uint32_t cur = psx_mod_read_word(MENU_CURSOR);
    if (cur >= (uint32_t)n || rows[cur].kind != R_CITY || row_kind(&rows[cur]) != R_CITY) return 0;
    if (c288_is_d1page(s_page)) return s_c288_d1 != 0;
    int pi = s_page - 2;
    return pi >= 0 && pi < u2_pages() && s_u2_armed != 0;
}
static int c561_d1_mission(void) { return c561_mission_row() && c288_is_d1page(s_page) ? s_c288_d1 : 0; }
static int c561_d1_city(void) {
    int m = c561_d1_mission();
    for (int i = 0; m && i < C288_ND1; i++) if (s_c288_d1m[i].n == m) return s_c288_d1m[i].city;   /* 0 Miami .. 3 NY = d1 maps */
    return -1;
}
static int c561_confirmed(void) {
    if (!c561_mission_row()) return 0;
    s_c561_run = c561_d1_mission();
    return 1;
}
static int c561_d1_running(uint32_t m) { return c561_on() && s_c561_run && (uint32_t)s_c561_run == m && s_pick_d1 >= 0; }
/* C561 r2 (Infrastructure #198, user probe 56 F22 'the chosen car isn't spawned; some missions (e.g. Driver 1) still use the
 * mission's own car'). Driver 1 mission 44 (NY) + the GM bus (runner c561_any): picked with pick_d1 3 (NY), but the level
 * loads while CITY still holds LA's 3 from the Select Mission confirm (C288: LA's confirm, the script's CITY step comes later)
 * -> d1_running() = 2 (LA) != 3 -> pack_active() 0 at the pack's page / model load -> the mission's own car. CHI_C561R=1
 * (runtime, default OFF): d1_running() of a Select Mission Driver 1 mission with a pick = that mission's own map (C288 table). */
static int c561r_on(void) { static int v = -1; if (v < 0) v = c56x_flag("CHI_C561R"); return v; }
static int c561r_map(void) {
    if (!c561r_on() || !s_c561_run) return -1;
    for (int i = 0; i < C288_ND1; i++) if (s_c288_d1m[i].n == s_c561_run) return s_c288_d1m[i].city;
    return -1;
}
/* the index row of the mission's own car: a Driver 1 mission = its map's model-5 row; a Driver 2 mission = U2's mission car
 * (s_car_sel, set by u2_arm), else the city's 0x80 row */
static int c561_car(void) {
    int d1 = c561_d1_city();
    if (d1 >= 0) { for (int i = 0; i < s_cars_n; i++) if (cm_is_d1_own(i, d1)) return i; return -1; }
    if (s_car_sel >= 0 && s_car_sel < s_cars_n) return s_car_sel;
    for (int i = 0; i < s_cars_n; i++)
        if (s_cars[i].game == 2u && (int)s_cars[i].city == d2_parent(s_assets_city) && (s_cars[i].flags & 0x80u)) return i;   /* #353: MP = its city */
    return -1;
}
static int c561_group(void) {
    int c = c561_car();
    for (int k = 0; c >= 0 && k < s_grp_n; k++) if (c >= s_grp[k].first && c < s_grp[k].first + s_grp[k].n) return k;
    return -1;
}
static int c561_row(int grp) {
    int c = c561_car();
    if (grp != c561_group()) return 0;
    /* #407 (CHI_C561S=1, default OFF): in C857's carousel CM_ROWS is 1 (one car a page), so only the first car was looked at and
     * the list always opened on it: cross, cross gave the Oldsmobile 442 in M7 (its own car: the Mercury Monarch), Rio's first car in
     * M38 ... = 'another car' (C561R) instead of the mission's own. On: the whole list is searched, the row = its page. */
    static int s407 = -1;
    if (s407 < 0) s407 = c56x_flag("CHI_C561S");
    int cap = s407 && c857_carousel() ? s_cm_list_n : CM_ROWS;
    for (int r = 0; r < s_cm_list_n && r < cap; r++) if (s_cm_list[r] == c) return r;
    return 0;
}

static void c561_level_log(uint32_t parsed) {              /* C561 r2 (#198): diagnostics at a level's mission parse */
    if (!c561_on() || (!s_c561_run && !s_c561_d2pick)) return;
    /* C561 r2 (CHI_C561R): a Driver 1 mission's script picks its own player car (choice 0x8009683C = 1..3: e.g. mission 44
     * 'The President's Run'); the pack replaces choice 0 only (C157: loaded through the choice-0 pair / model) -> the
     * mission's own car. With a pick: choice 0 before the level load (as Take a Ride's script 0x80068A38 does). */
    if (c561r_on() && s_c561_run && (uint32_t)s_c561_run == psx_mod_read_word(MISSION_NUMBER) && s_pick_d1 >= 0 && s_car_sel >= 0
        && psx_mod_read_word(0x8009683Cu) != 0u) {
        fprintf(stdout, "driver.chicago: C561R Driver 1 mission %d: car choice %u -> 0 (the picked car)\n", s_c561_run,
                (unsigned)psx_mod_read_word(0x8009683Cu));
        psx_mod_write_word(0x8009683Cu, 0u);
    }
    fprintf(stdout, "driver.chicago: C561 parse %#x: MISSION %u CITY %u, run %d d2pick %d, pick_d1 %d d1_running %d, pack loaded %d active %d, car_sel %d\n",
            (unsigned)parsed, (unsigned)psx_mod_read_word(MISSION_NUMBER), (unsigned)psx_mod_read_word(CITY_WORD), s_c561_run, s_c561_d2pick,
            s_pick_d1, d1_running(), pack_loaded(), pack_active(), s_car_sel);
}
/* C561 r2, Driver 2 ON-FOOT starts (most of Driver 2's missions: Tanner walks to the mission's car; runner c561_any KIND=d2):
 * the pick was loaded as car 0, but the on-foot start turned car 0 into Tanner and the player's ride stayed the target car
 * the script makes (the mission's own model). CHI_C561R=1: the mission's own-car target (the first car target that is parked
 * (type 1), plain (flags 0x20: no steal / chase / tail rule), of the mission's playerCarModel, within 6000 of the start - M21
 * M24 M25 M28-M31 M34 M35 M39 M7 M14) is the picked car: C204 parks car 0 as the own car (car 24) at the on-foot start
 * (chi_c204_u2_park_request), the target's 'create' places car 24 at the target's spot and links it; getting in = C204's
 * own-car path (the pick's model / sound / camera), the target follows the player's car (slot 0) and back to car 24 when he
 * leaves it parked. Steal / chase targets keep the mission's car (the script needs that car). Beyond Driver 2 (no car choice). */
void chi_c204_u2_park_request(void);
int chi_c204_u2_own_parked(void);
static int c561_keep(int n);
static int s_c561r_m = -1, s_c561r_ti = -1;
static int c561r_target(void) {                            /* the own-car target index of the running mission, -1 none */
    if (!c561r_on() || !s_u2_run || !c561_keep(s_u2_run)) return -1;
    if (s_c561r_m == s_u2_run) return s_c561r_ti;
    s_c561r_m = s_u2_run; s_c561r_ti = -1;
    int32_t* h = u2_hdr(&s_u2);
    if (!(h[H_TYPE] & 2)) return -1;
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = u2_tgt(&s_u2, i);
        if (t[T_TYPE] != TGT_CAR || t[T_D9] != 1 || (t[T_D10] & 0xF0) != 0x20 || t[T_D7] != h[H_PCAR]) continue;
        double dx = (double)t[T_X] - h[H_STARTX], dz = (double)t[T_Z] - h[H_STARTZ];
        if (dx * dx + dz * dz > 6000.0 * 6000.0) continue;
        s_c561r_ti = i;
        break;
    }
    fprintf(stdout, "driver.chicago: C561R mission %d: own car target %d (the picked car parks there)\n", s_u2_run, s_c561r_ti);
    return s_c561r_ti;
}
static int c561r_own24(void) { return c561r_target() >= 0 && chi_c204_u2_own_parked(); }   /* u2_car_info: car 24 = the target's car */
static void c561r_foot_start(void) {                       /* u2_frame_entry, right before chi_c204_start_on_foot */
    if (c561r_target() >= 0) chi_c204_u2_park_request();
}
/* u2_create_car for target t: 0 = not ours; else the car (24) or -1 (retry: the own car is not parked yet) */
static int c561r_create(const int32_t* t, int32_t* ox, int32_t* oz, int* k) {
    int ti = c561r_target();
    if (ti < 0 || t != u2_tgt(&s_u2, ti)) return 0;
    *k = -1;
    if (!chi_c204_u2_own_parked()) return 1;
    uint32_t c = U2_CAR(24);
    int32_t x = u2_to_d1(t[T_X], 0), z = u2_to_d1(t[T_Z], 1);
    int32_t y = (int32_t)psx_mod_read_word(c + 0x1Cu), my = (int32_t)psx_mod_read_word(c + 0xCCu), g0, gt;
    if (chi_c204_d2_height((int32_t)psx_mod_read_word(c + 0x18u), y, (int32_t)psx_mod_read_word(c + 0x20u), &g0)
        && chi_c204_d2_height(x, y, z, &gt)) { y += gt - g0; my += gt - g0; }
    u2_place(24, x, y, z, my, t[T_D5]);
    *ox = t[T_X]; *oz = t[T_Z]; *k = 24;
    fprintf(stdout, "driver.chicago: C561R U2 f%d target %d = the picked car (car 24) at D2 (%d, %d) rot %d\n", (int)s_u2.frame, ti,
            (int)t[T_X], (int)t[T_Z], (int)t[T_D5]);
    return 1;
}
static void c561r_vblank(void) {                           /* (u2_mainmenu_vblank, every vblank) */
    /* C561 r2: a Driver 1 mission's script sets its own car choice after the parse (0x8009683C 1..3, seen in mission 44): with a
     * pick it is held at 0 (the pack's choice) while that mission is the running / loading one */
    if (!c561r_on() || !s_c561_run || s_pick_d1 < 0 || s_car_sel < 0 || (uint32_t)s_c561_run != psx_mod_read_word(MISSION_NUMBER)) return;
    uint32_t ch = psx_mod_read_word(0x8009683Cu);
    if (ch != 0u) {
        psx_mod_write_word(0x8009683Cu, 0u);
        static int told = -1;
        if (told != s_c561_run) { told = s_c561_run; fprintf(stdout, "driver.chicago: C561R Driver 1 mission %d: car choice %u -> 0 (the picked car)\n", s_c561_run, (unsigned)ch); }
    }
}
static void c561r_frame(void) {                            /* the target follows the own car (C204's own-car path has no took / left call) */
    int ti = c561r_target();
    if (ti < 0) return;
    int32_t* t = u2_tgt(&s_u2, ti);
    if (t[T_D6] == 24 && !chi_c204_u2_foot() && !chi_c204_u2_own_parked()) t[T_D6] = 0;          /* got in */
    else if (t[T_D6] == 0 && chi_c204_u2_foot() && chi_c204_u2_own_parked()) t[T_D6] = 24;      /* left it parked */
}
/* ---- C560 --------------------------------------------------------------------------------------------------------- */
static int c561_keep(int n) { return c561_on() && n && s_c561_d2pick == n; }
static int c560_pick(int idx) {                            /* called on the car's cross (car_menu_vblank) */
    /* C561: another car than the mission's own (u2_arm / C354 keep it); the mission's own car = U2's usual path (paint) */
    s_c561_d2pick = c561_mission_row() && !c288_is_d1page(s_page) && idx != c561_car() ? s_u2_armed : 0;
    if (c561_on()) fprintf(stdout, "driver.chicago: C561 pick %d: mission row %d (page %d cursor %u screen %u), d1 mission %d city %d, run %d, d2pick %d, map row city %d\n",
                           idx, c561_mission_row(), s_page, (unsigned)psx_mod_read_word(MENU_CURSOR), (unsigned)psx_mod_read_word(CH_SCREEN),
                           c561_d1_mission(), c561_d1_city(), s_c561_run, s_c561_d2pick, cm_d1_city());
    if (!c560_on() || idx < 0 || idx >= s_cars_n) return idx;
    int d1 = c561_mission_row() ? c561_d1_city() : cm_d1_city();
    if (d1 >= 0) return cm_is_d1_own(idx, d1) ? -1 : idx;
    if (s_cars[idx].game == 2u && (int)s_cars[idx].city == d2_parent(s_assets_city) && (s_cars[idx].flags & 0x80u) && chicago_active()) return -1;
    return idx;
}

/* ---- C562 --------------------------------------------------------------------------------------------------------- */
typedef struct { int8_t map; const char* name; int32_t x, z, rot; } C562Spot;
/* wx map numbering (wx_map_of_row): 0 Miami, 1 San Francisco, 2 Los Angeles, 4 New York, 5 Chicago, 6 Havana, 7 Las Vegas,
 * 8 Rio, 9 Newtown, 10 Desert (WXM_DESERT), 11 Interview (WXM_IVIEW); three rows each (slots 2-4), D1 units, heading 0..4095 */
static const C562Spot s_c562_spots[] = {
    /* Driver 2 cities: Driver 2 mission starts (MISSIONS.BLK n, D2 -> D1 with the city's d2_surface scale 86508 / 65536) */
    { 5, "Wrigleyville",       -142841,  715429,    0 },   /* Chicago 103: Wrigleyville, a block from the ballpark */
    { 5, "Greektown",          -255956, -236870,    0 },   /* Chicago 134 */
    { 5, "Prairie Avenue",       47490, -502646, 2048 },   /* Chicago 4: Prairie Ave Historic District (229 Meigs Field = water, Game Over) */
    { 6, "Capitolio",           316721,   49740, 3072 },   /* Havana 20: beside the Capitolio (19 Old Havana: camera at the roof at the start) */
    { 6, "Malecon",             -65735,  194831, 1025 },   /* Havana 269: the sea wall road */
    { 6, "Docks",               225121, -338513, 1025 },   /* Havana 204: the road to the docks (17 = the quay end: dead end, no traffic) */
    { 7, "Ghost Town",           61641,  571691, 3070 },   /* Las Vegas 244 */
    { 7, "The Strip",            58703,    6170, 3070 },   /* Las Vegas 436: Mid Strip */
    { 7, "Koval Lane",          261163,  -75035, 3075 },   /* Las Vegas 151 (28 Airport = a cafe plaza; 26 Tropicana = walled-in look) */
    { 8, "Centro",              281374,  430365, 3070 },   /* Rio 126 */
    { 8, "Copacabana",          152209, -373415,  800 },   /* Rio 127: the beach road (32 Botafogo = inside a garage) */
    { 8, "Praca da Bandeira",  -111595,  563218, 3070 },   /* Rio 221 */
    /* Driver 1 cities: Driver 1 mission starts (MISSION.BLK '0x13 x z' + '0x34 heading') */
    { 0, "Downtown",            267300,  -35617, -1024 },   /* Driver 1 Miami cop-chase start (293839, -59343 = the hideout drive: faces a garage door) */
    { 0, "South Miami",         116901, -412102, -1033 },
    { 0, "West Miami",         -317948,  378486,    0 },
    { 1, "Downtown",            120281,    1960,   -7 },   /* (-196941, 84733 = the hideout drive: faces a wall) */
    { 1, "Waterfront",          478310,  181384, -2048 },
    { 1, "Palace of Fine Arts", 116323,  386987, 1329 },   /* (-506064, 615964 = under a deck, posts around) */
    { 2, "Downtown",            -21163, -130012, 1026 },
    { 2, "West Side",          -527369, -246067, 1010 },
    { 2, "East Side",           411217,  -92138, -1346 },   /* (134236, -376328 = a barrel yard; 339187, -52904 = inside road-work cones) */
    { 4, "Midtown",              12060,  109470, 3093 },
    { 4, "Uptown",                -401,  530069, 2048 },
    { 4, "Downtown",            124212, -410948, 1020 },
    /* Newtown: lanes its own traffic drives (runner c562_roads: position + heading of a moving traffic car) */
    { 9, "North Road",           19500,   37000,    0 },
    { 9, "Town Centre",           -101,   31310, 3069 },   /* (19482, -16637 = the same bridge as the default start) */
    { 9, "West End",            -12500,   20931, 3072 },
    /* Desert: Dirt Track starts (MISSION.BLK, CITY 6) */
    { 10, "Rock Arch",           -6913, -103397,    0 },
    { 10, "Dirt Track",         -58113,   42010, 1024 },
    { 10, "Red Rocks",           10392,   56835, 1024 },
};
#define C562_NSPOTS ((int)(sizeof s_c562_spots / sizeof s_c562_spots[0]))
/* C780 (Infrastructure #299, 03.12., user: "add 4 more extra spawn options for every map, besides desert and newtown and
 * interview"; CHI_C780=1, default OFF): the 8 cities get rows 5-8 after C562's three (Newtown / Desert keep 4 rows, Interview
 * none). Points = the middle of a traffic road (the level's ROADBOUNDS, Driver 1's AI road network: traffic spawns there),
 * right lane (750 off the centre line), facing along the road towards the city's road centre; Driver 2 names from Driver 2's
 * own map labels (overlay map), Driver 1 names from what the start shows. Same parse rewrite as C562 (PS1-native data: the
 * '0x13 x z' + '0x34 heading' operands; host-only: the rows / table). Beyond Driver 2: Take a Drive has one fixed start. */
static int c780_on(void) { static int v = -1; if (v < 0) v = c56x_flag("CHI_C780"); return v; }
/* C835 (Infrastructure #350, user 08.12. 'the new spawn areas in free ride need to be available in survival gamemode too';
 * CHI_C835=1, needs CHI_C780=1, default OFF): Survival gets C780's rows 5-8 too (the 8 cities; same parse rewrite, its cop
 * 6000 behind like C562's rows). Beyond Driver 1 (Survival has one start per city). */
static int c835_on(void) { static int v = -1; if (v < 0) v = c56x_flag("CHI_C835"); return v; }
static const C562Spot s_c780_spots[] = {
/*@C780TABLE@*/
    { 0, "Causeway",              -8250,   135000, 2048 },
    { 0, "Downtown North",         9000,  -121500, 1024 },
    { 0, "North Beach",          -91500,   395250, 1024 },
    { 0, "Miami River",          249750,  -228750,    0 },
    { 1, "Marin",                534750,  -315000, 3072 },
    { 1, "Embarcadero",         -478500,   645750, 1024 },
    { 1, "Telegraph Hill",      -501000,  -108000, 1024 },
    { 1, "Russian Hill",        -137250,    75000,    0 },
    { 2, "Beverly Hills",       -312750,   -74250, 2048 },
    { 2, "Freeway",             -159000,  -267750, 1024 },
    { 2, "Warehouse District",   169500,   -57000, 3072 },
    { 2, "Hillside",             131250,  -318750,    0 },
    { 4, "Riverside",           -358500,   319500, 2048 },
    { 4, "West Side Highway",   -207000,   -16500,    0 },
    { 4, "East River",           113250,  -141750, 3072 },
    { 4, "Upper West Side",     -124500,   307500, 2048 },
    { 5, "Gold Coast",           144750,   220500, 2048 },
    { 5, "Ukrainian Village",   -419250,   288750, 2048 },
    { 5, "Lincoln Park",         -48000,   441750, 1024 },
    { 5, "Chinatown",             -6000,  -782876, 1024 },
    { 6, "East Havana",          504000,   386250, 3072 },
    { 6, "Vedado",              -291750,    90750, 2048 },
    { 6, "Revolucion",            19798,  -249001,    0 },
    { 6, "Old Havana",           558000,   -18000, 2048 },
    { 7, "Lakeside",            -168750,   297000, 2048 },
    { 7, "Flamingo",             188999,  -236202, 3072 },
    { 7, "Lower Strip",           90859,  -588000,    0 },
    { 7, "Downtown",             368600,   450750, 3072 },
    { 8, "Flamengo",             325516,   165800, 2048 },
    { 8, "Botafogo",              95054,  -158999,    0 },
    { 8, "Leblon",              -212100,  -574750, 1024 },
    { 8, "Lagoa",               -134999,  -203924, 1024 },
};
#define C780_NSPOTS ((int)(sizeof s_c780_spots / sizeof s_c780_spots[0]))
/* C883 (Infrastructure #372, 15.12., user probe 80: 'lets add 4 more spawns for each map *less for smaller ones* for more variety
 * ... doublecheck that this all works too in the survival minigame'; CHI_C883=1, default OFF, needs CHI_C780=1 like C780's rows,
 * Survival also CHI_C835=1): the 8 cities get rows 9-12 after C780's four, Newtown and Desert rows 5-6 after C562's three
 * (Interview none). Driver 1 cities: the middle of a straight Driver 1 road (road-map cells, >= 5 cells of the same road each
 * way), facing along it towards the city's road centre, in the lane Driver 1's traffic drives (runner c883_roads, Miami + NY
 * 15.12.: traffic keeps to the (cos h, -sin h) side of the road centre, +750 on 2-cell roads, +1500 on 3-cell roads; the cells'
 * rot bits do not give the direction). Driver 2 cities: a legal AI lane of a Driver 2 straight (STRAIGHTS2, REDRIVER2 civ_ai
 * rules, as C780's d2lane.py). Newtown: its AI road cells; Desert: the runway end bowl + a dirt track (C883's own map card).
 * Names from each map's own labels (Navy Pier, Meigs Field, Dodge Island, LAX ...) or what the place is. Same parse rewrite as
 * C562 (PS1-native data: the '0x13 x z' + '0x34 heading' operands; host-only: the rows / table). Beyond Driver 1 / 2. */
static int c883_on(void) { static int v = -1; if (v < 0) v = c56x_flag("CHI_C883"); return v; }
static const C562Spot s_c883_spots[] = {
/*@C883TABLE@*/
    { 0, "Dodge Island",          198000,   130500, 2048 },
    { 0, "Star Island",            63000,   277500, 2048 },
    { 0, "Coconut Grove",         249000,  -369000,    0 },
    { 0, "Intracoastal",         -196500,   279000, 1024 },
    { 1, "Nob Hill",               42000,   193500, 2048 },
    { 1, "Golden Gate",           481500,   -69000,    0 },
    { 1, "Financial District",   -528000,    93000, 1024 },
    { 1, "South of Market",      -355500,   508500, 2048 },
    { 2, "LAX",                  -483000,  -388500,    0 },
    { 2, "Pacific Coast",        -552000,   -54000, 1024 },
    { 2, "LA River",              210000,  -205500, 3072 },
    { 2, "Hollywood",            -166500,   -96000, 1024 },
    { 4, "Battery Park",         -207000,  -238500,    0 },
    { 4, "Chinatown",             -66000,   -43500,    0 },
    { 4, "Harlem",               -283500,   534000, 2048 },
    { 4, "Upper East Side",        75000,   415500, 2048 },
    { 5, "Navy Pier",             329725,   -58038,    0 },
    { 5, "Meigs Field",           282416,  -663591,    0 },
    { 5, "Goose Island",         -108895,   152824, 2048 },
    { 5, "Downtown",              -32187,  -300327, 3072 },
    { 6, "Necropolis",           -162341,  -284788, 1024 },
    { 6, "Atares",                391607,  -167966, 2560 },
    { 6, "Universidad",           100561,    51104, 3072 },
    { 6, "Colon",                -160314,   -55003, 3072 },
    { 7, "Airport",               300031,  -707262, 1024 },
    { 7, "Upper Strip",           238868,   120304, 2048 },
    { 7, "Tropicana",            172973,  -451795, 1024 },
    { 7, "North Vegas",           300031,   696457, 3072 },
    { 8, "Santa Tereza",          -47210,   172519, 1024 },
    { 8, "Tijuca",               -367976,   191309, 3072 },
    { 8, "Ipanema",               -87761,  -410055, 3072 },
    { 8, "Urca",                  229546,    -8944, 2048 },
    { 9, "West Road",             -45000,    21000, 1024 },
    { 9, "East End",               34500,    67500, 2048 },
    { 10, "Canyon Bowl",            -6900,    85400, 2048 },
    { 10, "Sand Flats",              8400,   -23390,    0 },
};
#define C883_NSPOTS ((int)(sizeof s_c883_spots / sizeof s_c883_spots[0]))
static int s_c562_pick, s_c562_map = -1, s_c562_surv, s_c562_logged;
static const C562Spot* m353_spot(int set, int slot);       /* #353 (chicago/m353/m353_maps.c): an MP set's other arenas */
static int m353_cop(const C562Spot* sp, int32_t* cx, int32_t* cz, int32_t* crot);
static int m859_on(void);                                   /* C859 (#360, chicago/m353/m353_maps.c): one MP entry per arena */
static void m859_dn_open(void);
/* the start-point map of the highlighted row: wx map numbering, an MP set = 100 + set (#353) */
static int c562_map_now(void) { int set = m353_row_set(); return set >= 0 ? 100 + set : wx_map_of_row(); }
static const C562Spot* c562_spot(int map, int slot) {      /* slot 1..3 = the map's rows 2..4 (C780: 4..7 = rows 5..8) */
    int k = 0;
    if (map >= 100) return m353_spot(map - 100, slot);   /* #353 */
    for (int i = 0; i < C562_NSPOTS; i++)
        if (s_c562_spots[i].map == map && ++k == slot) return &s_c562_spots[i];
    if (slot < 4 || k < 3 || !c780_on()) return NULL;     /* C780: only after the map's three C562 rows */
    for (int i = 0; i < C780_NSPOTS; i++)
        if (s_c780_spots[i].map == map && ++k == slot) return &s_c780_spots[i];
    if (!c883_on() || k != (map == 9 || map == WXM_DESERT ? 3 : 7)) return NULL;   /* C883: after C780's four (Newtown / Desert:
                                                          * after C562's three) */
    for (int i = 0; i < C883_NSPOTS; i++)
        if (s_c883_spots[i].map == map && ++k == slot) return &s_c883_spots[i];
    return NULL;
}
static int c562_game(void) {                               /* 1 Free Ride (Take a Ride, type 0x17), 2 Survival, 0 other */
    uint32_t t = psx_mod_read_word(0x800967F4u);
    if (surv_game()) return 2;
    return t == 0x17u && !race_game() ? 1 : 0;
}
static int c562_screen(void) {
    if (!c562_on() || !s_slot_enabled || s_classic || c561_mission_row() || !c562_game()) return 0;
    if (m859_on() && m353_row_set() >= 0) return c873_arena_card();   /* C859: an arena row = its own start (the other arenas have
                                                          * their rows); C873 (#372): with its map card, a one-point card */
    return c562_spot(c562_map_now(), 1) != NULL;
}
static int c562_nslots(void) {
    if (c873_arena_card()) return 1;                      /* C873 (#372): an arena card = its own start only */
    int m = c562_map_now(), n = 1;
    int g = c562_game();
    while (n < (c780_on() && (g == 1 || (g == 2 && c835_on())) ? (c883_on() ? 12 : 8) : 4) && c562_spot(m, n)) n++;   /* C780: Free Ride up to 8 rows (CM_ROWS >= 10); C835: Survival too; C883: 12 (CM_ROWS 12) */
    return n;
}
static const char* c562_slot_name(int k) {
    const C562Spot* sp = k > 0 ? c562_spot(c562_map_now(), k) : NULL;
    return sp ? sp->name : "Default Spawn";
}
static const char* c562_title(void) { return "Choose where to start"; }
static void c562_dn_open(void) { s_c562_pick = 0; s_c562_map = -1; s_c561_d2pick = 0; m859_dn_open(); }   /* C859: an arena row's start */
static void c562_choose(int k) {
    if (c873_arena_card()) {                               /* C873 (#372): an arena card keeps m859_dn_open's pick */
        fprintf(stdout, "driver.chicago: C873 arena start kept (map %d, start row %d)\n", s_c562_map, s_c562_pick + 1); fflush(stdout);
        return;
    }
    s_c562_pick = k; s_c562_map = c562_map_now(); s_c562_surv = c562_game() == 2; s_c562_logged = 0;
    const C562Spot* sp = k > 0 ? c562_spot(s_c562_map, k) : NULL;
    fprintf(stdout, "driver.chicago: C562 start point %d (%s) map %d %s\n", k + 1, sp ? sp->name : "Default Spawn", s_c562_map,
            s_c562_surv ? "Survival" : "Free Ride");
    fflush(stdout);
}
/* the parsed mission belongs to the chosen map / game */
static int c562_mission_ok(uint32_t m) {
    int map = s_c562_map;
    if (s_c562_surv) {
        if (!surv_mission(m)) return 0;
        if (map == 0) return m == 0x64u;
        if (map == 1) return m == 0x65u;
        if (map == 4) return m == 0x67u;
        if (m != 0x66u) return 0;
    } else {
        if (map == 0) return m == 0x78u || m == 0x79u;
        if (map == 1) return m == 0x7Au || m == 0x7Bu;
        if (map == 4) return m == 0x7Du || m == 0x7Eu;
        if (map == WXM_IVIEW) return m == 0xAEu && s_virtual == V_IVIEW;
        if (m != 0x7Cu) return 0;
    }
    if (map == 2) return s_virtual == V_LA;
    if (map >= 100) return d2_id_of(s_virtual) == map - 100;   /* #353: the MP set */
    if (map >= 5 && map <= 8) return d2_id_of(s_virtual) == map - 5;
    if (map == 9) return s_virtual == V_NEWTOWN;
    if (map == WXM_DESERT) return s_virtual == V_TRAIN;
    return 0;
}
static void c562_parse(uint32_t parsed, uint32_t a0, uint32_t a1) {
    if (!c562_on() || s_c562_pick <= 0 || !s_slot_enabled || s_classic) return;
    if (psx_mod_read_word(0x80096844u) == 1u) return;     /* an attract demo */
    const C562Spot* sp = c562_spot(s_c562_map, s_c562_pick);
    if (!sp || !c562_mission_ok(parsed) || a1 <= a0 || a1 - a0 > 0x20000u) return;
    int32_t ux, uz, ur;
    if (u2_start(&ux, &uz, &ur) || c309_start(&ux, &uz, &ur)) return;   /* a Driver 2 mission / demo owns its start */
    double a = 2.0 * 3.14159265358979 * (double)sp->rot / 4096.0;
    int32_t cx = sp->x - (int32_t)lround(6000.0 * sin(a)), cz = sp->z - (int32_t)lround(6000.0 * cos(a)), crot = sp->rot;
    if (s_c562_map >= 100) m353_cop(sp, &cx, &cz, &crot);   /* #353: an arena whose 'behind' is water: its own cop point */
    int st = 0, cop = 0;
    for (uint32_t p = a0; p + 16u < a1; p += 4u) {
        uint32_t op = psx_mod_read_word(p);
        if (!st && op == 0x13u && psx_mod_read_word(p + 12u) == 0x34u) {
            psx_mod_write_word(p + 4u, (uint32_t)sp->x); psx_mod_write_word(p + 8u, (uint32_t)sp->z);
            psx_mod_write_word(p + 16u, (uint32_t)sp->rot);
            st = 1;
        } else if (s_c562_surv && !cop && op == 0x14u && psx_mod_read_word(p + 4u) == 1u) {
            psx_mod_write_word(p + 8u, (uint32_t)crot); psx_mod_write_word(p + 12u, (uint32_t)cx); psx_mod_write_word(p + 16u, (uint32_t)cz);
            cop = 1;
        }
    }
    fprintf(stdout, "driver.chicago: C562 '%s' start (%d, %d) heading %d%s set in mission %#x (start %d, cop %d, replay %d)\n", sp->name,
            (int)sp->x, (int)sp->z, (int)sp->rot, s_c562_surv ? ", cop 6000 behind" : "", (unsigned)parsed, st, cop,
            (int)psx_mod_read_byte(REPLAY_FLAG));
    fflush(stdout);
}
