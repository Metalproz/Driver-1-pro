/* C701 part A (Infrastructure #251, 27.11.; user GO 27.11. 1a / 2a, devtest/_strategy/brief_c701.md; NOTES '#249' '#250' '#251'):
 * the beta's garage car pick for Driver 1 Undercover missions, without the 3D garage (part B replaces the temporary picker).
 * Included by driver_chicago.c after chicago/c562/c562_spawn.c. Runtime switch CHI_C701=1 (default OFF: nothing below runs,
 * the game is Driver 1's). Package switch CHI_C701=1 (build_package): the beta packs listed with index flags 0x20.
 *
 * (1) Row: on the answerphone (final FRONTEND.BIN 0x801C0000: rows 0x801D32B0 = 16 B {type, accept flag, a, b}, count
 *     0x801CF288, built from the ladder's choice set 0x801CEF58 -> 4 x {u16 flags, u16 data, i32 next}) a choice set that
 *     offers a job (flags 2: data = the mission number) of one of the 45 eligible missions gets ONE extra row {2, 0, 0xC701, 0}:
 *     row type 2 = the beta's flag-8 'car select' row (the list builder 0x801CAEA0 still maps it; 'hear' 0x801CACE0(2) plays
 *     nothing; the accept 0x801CA9C4 returns 0 for accept flag 0 = the screen stays). MLADDER / saves are never touched; a rebuilt
 *     list gets the row again. Fixed-car missions (taxi / police / story cars, devtest/c701/ladder_missions.txt) never.
 * (2) Temporary picker: 'Accept' (label cursor 0x801CF09C = 3) with X on that row opens it: the answerphone's input call
 *     0x801CA6C0 (jal 0x801CA834) -> 'move v0, zero' while it is open (the screen keeps drawing, its own input is off), the bottom
 *     label (pointer 0x801CF0C0, Driver 1's font between the screen's own LEFTARRO / RIGHTARR arrows) shows the car; LEFT / RIGHT
 *     = previous / next, X = keep it, TRIANGLE = back without a change. Entry 0 = 'Mission car' (= no choice).
 * (3) Mission start (MISSION_PARSE entry, before the header pass): a city car = the script's op 0x40 operand (player car type
 *     0x8009683C = slot 5 + n) rewritten to n, and 0x8009683C = n for a script without op 0x40 (FUN_80068384 cleared it before);
 *     a beta car = choice 0 + its pack (C157 / C177 pack path, s_pick_d1 = the mission's map; pack_active via c701_pack_live).
 * (4) Replay: the choice code (1..5 city car type 0..4, 13 / 14 / 15 = beta m06 / m08 / m09) rides in replay header 0x80097644
 *     bits 12-15 for missions 1..64 (the level-variant nibble is 0 / unread there: variant_parse applies it only to 0x7C /
 *     Driving Games and forces LA = 0 for every other mission); a replay start reads it back. No choice = nothing written.
 * PS1-native (M8): (1) row append, (3) the op 0x40 rewrite and (4) the header nibble are plain guest data writes (a FRONTEND
 * cave can do them); host-only: the picker's input / label state and the beta packs (C157 pack path, M8 list). */
/* Gate (user 27.11.): Mods 'Enable mission garage' in the 'Beta content' group = #252's chi_beta_on("mission-garage") (#255;
 * option of the driver.chicago feature 'beta-content', no beta disc needed, default ON per Strategy 27.11.). CHI_C701=1 = the
 * code exists in this build / probe; CHI_C701_MODS=1 = it also needs that Mods toggle: toggle off = no row, no pick, the
 * original game. Without CHI_C701_MODS the env switch alone decides (tests). */
static int c701_on(void) {
    static int v = -1, need = 0;
    if (v < 0) { const char* e = getenv("CHI_C701"); v = e && *e == '1'; e = getenv("CHI_C701_MODS"); need = e && *e == '1'; }
    return v && (!need || chi_beta_on("mission-garage"));   /* #255: #252's shared toggle (Mods 'Beta content' > 'Enable mission garage') */
}
/* C705 hook points (#252, beta audio; user 27.11.: only with the V4.11 disc present and beta music on): c701_row_heard() runs
 * once each time the answerphone's message cursor lands on the 'Choose car' row (the beta's NC.XA clip = that row's message;
 * Driver 1's own 'hear' plays nothing for row type 2); chi_c701_picker_open() = the car pick is up (part B: the garage, its
 * music = V4.11 MV3 ch3; defined at the end of this file). The first does nothing here. */
static void c701_row_heard(int map) { (void)map; }
/* C722 (Infrastructure #271, 28.11., user probe 64: 'I can't find the option to choose a car'): the row is a silent message
 * (no NC.XA clip yet) reached only by 'Hear Next Message' and then 'Accept'. CHI_C722=1 (runtime, default OFF): with the
 * label cursor on 'Hear Next Message' and the row next, the label reads 'Hear Next: Choose Car'; landing on the row (Hear
 * Next / Previous) moves the label cursor to Accept = 'Choose Car' / 'Car: NAME' (one X more opens the garage / picker).
 * Guest words only (label pointer, label cursor 0x801CF09C) = PS1-native like the row itself. */
static int c722_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C722"); v = e && *e == '1'; } return v; }
#define C701_ROWS     0x801D32B0u
#define C701_CNT      0x801CF288u
#define C701_MCUR     0x801CF0A0u
#define C701_LCUR     0x801CF09Cu
#define C701_SETP     0x801CEF58u
#define C701_LABEL    0x801CF0C0u                     /* the answerphone's bottom label (string pointer) */
#define C701_SIG_PC   0x801CAEA0u                     /* final FRONTEND.BIN: andi v0, v1, 8 (flag 8 -> row type 2) */
#define C701_SIG      0x30620008u
#define C701_INPUT_PC 0x801CA6C0u                     /* jal 0x801CA834 (the answerphone loop's input: labels / X) */
#define C701_INPUT_ON 0x0C072A0Du
#define C701_INPUT_OFF 0x00001021u                    /* move v0, zero */
#define C701_MAGIC    0xC701u
#define C701_CARTYPE  0x8009683Cu
#define C701_SCR_END  0x800C71B8u                     /* the loaded script's end (FUN_800686BC, before the parse) */
/* the 45 eligible ladder missions (#249 tools/missions.py: op 0x40 absent or the city's usual car) -> d1 map + 1 (1 Miami,
 * 2 San Francisco, 3 Los Angeles, 4 New York); 0 = fixed car (2, 9, 18, 19, 26, 35, 36, 38, 44, 53) or not a ladder mission */
static const uint8_t s_c701_mmap[65] = {
    0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 2, 2, 2, 2, 0, 0,   /* 0..19 */
    2, 2, 2, 2, 2, 2, 0, 3, 3, 3, 3, 3, 3, 3, 4, 0, 0, 4, 0, 4,   /* 20..39 */
    4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2,   /* 40..59 */
    2, 0, 3, 4, 4 };                                               /* 60..64 */
/* the map's ordinary player cars (types; no police / taxi): Miami Buick / Cutlass / Monte Carlo / Camaro Z28, San Francisco
 * Charger / Dodge Ram / Cordoba, Los Angeles Newport / Camaro / GTO, New York Grand Prix / Camaro / Cadillac */
static const int8_t s_c701_types[4][5] = { { 0, 1, 2, 3, -1 }, { 0, 2, 3, -1, -1 }, { 0, 1, 3, -1, -1 }, { 0, 3, 4, -1, -1 } };
static const char* const s_c701_tname[4][5] = {
    { "1970 Buick Skylark", "1978 Oldsmobile Cutlass", "1977 Chevrolet Monte Carlo", "1969 Chevrolet Camaro Z28", "" },
    { "1976 Dodge Charger SE", "", "1981 Dodge Ram Pickup", "1977 Chrysler Cordoba", "" },
    { "1972 Chrysler Newport", "1974 Chevrolet Camaro", "", "1970 Pontiac GTO", "" },
    { "1978 Pontiac Grand Prix", "", "", "1969 Chevrolet Camaro", "1979 Cadillac Sedan DeVille" } };
static int s_c701_code, s_c701_map = -1;              /* the stored choice (0 none) and the map it was made for */
static int s_c701_pack_idx = -1, s_c701_live_m;       /* the beta pack C701 loaded (index row) / the mission it runs in */
static int s_c701_cur_code;                           /* the code applied at the last level start (replay header nibble) */
static int s_c701_open, s_c701_sel, s_c701_n, s_c701_list[10];   /* the picker */
static uint32_t s_c701_pad_prev, s_c701_blk, s_c701_sig_prev, s_c701_stable;
static int c701_mission_map(uint32_t m) { return m < 65u ? (int)s_c701_mmap[m] - 1 : -1; }
static int c701_beta_idx(int code) {                  /* index row of beta code 13 / 14 / 15 (m06 / m08 / m09), -1 = none */
    int model = code == 13 ? 6 : code == 14 ? 8 : code == 15 ? 9 : -1;
    cars_index_load();
    for (int i = 0; model >= 0 && i < s_cars_n; i++)
        if (s_cars[i].game == 1u && s_cars[i].city == 5u && s_cars[i].model == (uint8_t)model && (s_cars[i].flags & 0x20u)) return i;
    return -1;
}
static const char* c701_name(int map, int code) {
    if (code <= 0) return "Mission car";
    if (code >= 13) { int i = c701_beta_idx(code); return i >= 0 ? s_cars[i].name : "Beta car"; }
    cars_index_load();                                  /* the index row's name (car_names / C502), else the table */
    for (int i = 0; i < s_cars_n; i++)
        if (s_cars[i].game == 1u && (int)s_cars[i].city == map && s_cars[i].model == (uint8_t)(4 + code) && !(s_cars[i].flags & 0x60u)
            && s_cars[i].name[0] && strncmp(s_cars[i].name, "Traffic", 7)) return s_cars[i].name;
    return s_c701_tname[map][code - 1];
}
/* C157 pack path: a beta car = the pack in choice 0 for the map; -1 drops a pack C701 loaded (never another feature's pick) */
static void c701_pack_sync(int idx, int map) {
    if (idx == s_c701_pack_idx && (idx < 0 || (s_car_sel == idx && s_pick_d1 == map))) return;
    if (idx >= 0) { s_pick_d1 = map; pack_select(idx); }
    else if (s_c701_pack_idx >= 0 && s_car_sel == s_c701_pack_idx) { s_pick_d1 = -1; pack_select(-1); }
    s_c701_pack_idx = idx >= 0 && s_car_sel == idx ? idx : -1;
    fprintf(stdout, "driver.chicago: C701 pack %d (map %d, loaded %d)\n", idx, map, s_c701_pack_idx);
}
static int c701_hdr_own(void) {                      /* variant_vblank: the header nibble is C701's in this mission */
    return c701_on() && s_c701_live_m && (uint32_t)s_c701_live_m == psx_mod_read_word(MISSION_NUMBER);
}
static int c701_pack_live(void) {                     /* pack_active(): the C701 mission runs with its beta pack */
    return c701_on() && s_c701_pack_idx >= 0 && s_car_sel == s_c701_pack_idx && s_c701_live_m
        && (uint32_t)s_c701_live_m == psx_mod_read_word(MISSION_NUMBER) && s_pick_d1 >= 0;
}
/* the answerphone of a choice set with an eligible job is up (FRONTEND signature, set pointer, rows stable >= 3 vblanks) */
static int c701_phone_code(void) {                   /* the final FRONTEND's answerphone code is resident (a level overwrites it) */
    uint32_t w = psx_mod_read_word(C701_INPUT_PC);
    return psx_mod_read_word(C701_SIG_PC) == C701_SIG && (w == C701_INPUT_ON || w == C701_INPUT_OFF) && psx_mod_read_byte(0x800967BCu) == 1u;
}
static uint32_t s_c701_jobs;                          /* the job set the stored choice was made on (mission numbers) */
static uint32_t c701_jobs(void) {
    uint32_t p = psx_mod_read_word(C701_SETP), j = 0;
    for (uint32_t k = 0; k < 4u; k++) { uint32_t w = psx_mod_read_word(p + 8u * k); if (w & 2u) j = (j << 8) | ((w >> 16) & 0xFFu); }
    return j;
}
static int c701_phone_map(void) {
    if (!c701_phone_code()) return -1;
    uint32_t p = psx_mod_read_word(C701_SETP), n = psx_mod_read_word(C701_CNT);
    if (p < 0x80100000u || p > 0x801FFFE0u || n < 1u || n > 4u) return -1;
    int map = -1;
    for (uint32_t k = 0; k < 4u; k++) {
        uint32_t w = psx_mod_read_word(p + 8u * k);
        if ((w & 2u) && c701_mission_map(w >> 16) >= 0) map = c701_mission_map(w >> 16);
    }
    return map;
}
static uint32_t c701_str(const char* s) {
    if (!s_c701_blk) s_c701_blk = psx_mod_alloc_guest_memory(0x80u, 16u);
    if (!s_c701_blk) return 0;
    char b[60]; snprintf(b, sizeof b, "%s", s);
    cm_str(s_c701_blk, b);
    return s_c701_blk;
}
static void c701_input(int off) {
    uint32_t w = psx_mod_read_word(C701_INPUT_PC), want = off ? C701_INPUT_OFF : C701_INPUT_ON;
    if (w != want && (w == C701_INPUT_ON || w == C701_INPUT_OFF)) psx_mod_write_code_word(C701_INPUT_PC, want);
}
static void c701_label(int map) {
    if (s_c701_open) {
        char t[64]; snprintf(t, sizeof t, "%s", c701_name(map, s_c701_list[s_c701_sel]));
        uint32_t a = c701_str(t);
        if (a && psx_mod_read_word(C701_LABEL) != a) psx_mod_write_word(C701_LABEL, a);
    }
}
static void c701_close(int keep, int map) {
    if (keep) {
        s_c701_code = s_c701_list[s_c701_sel]; s_c701_map = s_c701_code ? map : -1; s_c701_jobs = c701_jobs();
        c701_pack_sync(s_c701_code >= 13 ? c701_beta_idx(s_c701_code) : -1, map);
        fprintf(stdout, "driver.chicago: C701 car chosen: code %d '%s' (map %d)\n", s_c701_code, c701_name(map, s_c701_code), map);
    } else fprintf(stdout, "driver.chicago: C701 picker closed, choice kept (code %d)\n", s_c701_code);
    s_c701_open = 0;
    c701_input(0);
    uint32_t lc = psx_mod_read_word(C701_LCUR);       /* the screen's own label again (0x801CAC70's table 0x800BFA54..60) */
    psx_mod_write_word(C701_LABEL, psx_mod_read_word(0x800BFA54u + 4u * (lc < 4u ? lc : 0u)));
}
static int c701g_on(void);                            /* part B (#255, c701_garage.c): the garage instead of the picker */
static int c701g_phone(int map, uint32_t row);
static void c701g_reopen_vblank(void);                /* #257 (c701_garage.c): back from the garage -> the answerphone */
static void c726n_vblank(void);                       /* #274 C726 NEIGH (c726_neigh.c): VRAM back when the garage ends */
static void c730_vblank(void);                        /* C730 (#275, c701_garage.c): the flat's CD volume after the garage */
static void c701_vblank(void) {
    if (!c701_on()) return;
    c701g_reopen_vblank();
    c726n_vblank();
    c730_vblank();
    /* the held buttons (0x8009752C = gp+0xDBC, written by the pad read 0x800514E0; same bits as PAD_PRESS: 0x40 X, 0x10 TRIANGLE, 0x8000 LEFT,
     * 0x2000 RIGHT) with our own edge: PAD_PRESS lives one game frame and was missed between two vblanks */
    uint32_t pad = psx_mod_read_half(0x8009752Cu), edge = pad & ~s_c701_pad_prev;
    s_c701_pad_prev = pad;
    { static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C701_LOG"); lg = e && *e == '1'; }
      if (lg && edge) fprintf(stdout, "driver.chicago: C701 pad %04x (press %04x) open %d mcur %u lcur %u\n", (unsigned)pad,
                              (unsigned)(psx_mod_read_word(PAD_PRESS) & 0xFFFFu), s_c701_open, (unsigned)psx_mod_read_word(C701_MCUR),
                              (unsigned)psx_mod_read_word(C701_LCUR)); }
    if (!c701_phone_code() && psx_mod_read_word(IN_FRONTEND) == 0u) {   /* a level (the apartment / answerphone run as a
                                                          * 3D scene too: told apart by its loop's code words): the header */
        uint32_t m = psx_mod_read_word(MISSION_NUMBER);
        if (s_c701_live_m && (uint32_t)s_c701_live_m == m && !psx_mod_read_byte(REPLAY_FLAG) && psx_mod_game_started()) {
            uint32_t h = psx_mod_read_word(REPLAY_HDR), want = (h & ~0xF000u) | ((uint32_t)s_c701_cur_code << 12);
            if (h != want) psx_mod_write_word(REPLAY_HDR, want);
        }
        if (s_c701_open) { s_c701_open = 0; c701_input(0); }
        return;
    }
    int map = c701_phone_map();
    if (map < 0) {
        if (s_c701_open) { s_c701_open = 0; c701_input(0); }
        if (psx_mod_read_byte(0x800967BCu) == 0u && psx_mod_read_word(CH_SCREEN) == 1u && (s_c701_code || s_c701_pack_idx >= 0)) {
            s_c701_code = 0; s_c701_map = -1; c701_pack_sync(-1, -1);   /* the main menu: no choice left over */
        }
        s_c701_stable = 0;
        return;
    }
    /* #257: not once a job is accepted (0x801CF28C = the accepted row, -1 from the answerphone's init 0x801C9128): the set
     * copy changes while the mission loads (San Francisco: FRONTEND stays resident) and cleared the pick before the parse */
    if (s_c701_code && (int32_t)psx_mod_read_word(0x801CF28Cu) < 0
        && (s_c701_map != map || s_c701_jobs != c701_jobs())) {   /* another job set: the choice was for that one */
        s_c701_code = 0; s_c701_map = -1; c701_pack_sync(-1, -1);
        fprintf(stdout, "driver.chicago: C701 new job set: choice cleared\n");
    }
    uint32_t n = psx_mod_read_word(C701_CNT), sig = n ^ (psx_mod_read_word(C701_SETP) << 3) ^ psx_mod_read_word(C701_ROWS + 16u * (n - 1u) + 8u);
    s_c701_stable = sig == s_c701_sig_prev ? s_c701_stable + 1u : 0u;
    s_c701_sig_prev = sig;
    int mine = psx_mod_read_word(C701_ROWS + 16u * (n - 1u) + 8u) == C701_MAGIC && psx_mod_read_word(C701_ROWS + 16u * (n - 1u)) == 2u;
    if (!mine && n <= 3u && s_c701_stable >= 3u) {      /* ONE type-2 row at the end of the list */
        uint32_t r = C701_ROWS + 16u * n;
        psx_mod_write_word(r, 2u); psx_mod_write_word(r + 4u, 0u); psx_mod_write_word(r + 8u, C701_MAGIC); psx_mod_write_word(r + 12u, 0u);
        psx_mod_write_word(C701_CNT, n + 1u);
        fprintf(stdout, "driver.chicago: C701 'Choose car' row %u added (set %08x, map %d)\n", (unsigned)n,
                (unsigned)psx_mod_read_word(C701_SETP), map);
        return;
    }
    if (!mine) return;
    uint32_t row = n - 1u, mcur = psx_mod_read_word(C701_MCUR), lcur = psx_mod_read_word(C701_LCUR);
    { static uint32_t was = 0xFFFFFFFFu; if (mcur == row && was != row) c701_row_heard(map); was = mcur; }   /* C705 hook */
    c701g_phone(map, row);                               /* #255: garage on = the row is accepted like a job -> the garage */
    if (!s_c701_open) {
        if (c722_on()) {                                 /* C722 (#271): Hear Next / Previous onto the row -> the Accept label */
            static uint32_t prev_m = 0xFFFFFFFFu;
            if (mcur == row && prev_m != row && prev_m != 0xFFFFFFFFu && lcur != 3u) { psx_mod_write_word(C701_LCUR, 3u); lcur = 3u; }
            prev_m = mcur;
        }
        if (mcur == row && lcur == 3u) {                 /* 'Choose Car' instead of 'Accept Mission' on this row */
            char t[64];
            if (s_c701_code) snprintf(t, sizeof t, "Car: %s", c701_name(map, s_c701_code)); else snprintf(t, sizeof t, "Choose Car");
            uint32_t a = c701_str(t);
            if (a && psx_mod_read_word(C701_LABEL) != a) psx_mod_write_word(C701_LABEL, a);
            if ((edge & 0x40u) && !c701g_on()) {         /* X: the picker opens on the stored choice (no garage) */
                s_c701_n = 0; s_c701_list[s_c701_n++] = 0;
                for (int k = 0; k < 5; k++) if (s_c701_types[map][k] >= 0) s_c701_list[s_c701_n++] = 1 + s_c701_types[map][k];
                for (int c = 13; c <= 15; c++) if (c701_beta_idx(c) >= 0) s_c701_list[s_c701_n++] = c;
                s_c701_sel = 0;
                for (int k = 0; k < s_c701_n; k++) if (s_c701_list[k] == s_c701_code) s_c701_sel = k;
                s_c701_open = 1;
                c701_input(1);
                cm_sound();
                fprintf(stdout, "driver.chicago: C701 picker open (map %d, %d entries)\n", map, s_c701_n);
            }
        } else if (c722_on() && lcur == 2u && mcur + 1u == row) {   /* C722: the row is the next message: say so */
            uint32_t a = c701_str("Hear Next: Choose Car");
            if (a && psx_mod_read_word(C701_LABEL) != a) psx_mod_write_word(C701_LABEL, a);
        } else if (psx_mod_read_word(C701_LABEL) == s_c701_blk && s_c701_blk) {
            psx_mod_write_word(C701_LABEL, psx_mod_read_word(0x800BFA54u + 4u * (lcur < 4u ? lcur : 0u)));
        }
        return;
    }
    if (edge & 0x8000u) { s_c701_sel = (s_c701_sel + s_c701_n - 1) % s_c701_n; cm_sound(); }   /* LEFT */
    if (edge & 0x2000u) { s_c701_sel = (s_c701_sel + 1) % s_c701_n; cm_sound(); }               /* RIGHT */
    if (edge & 0x40u) { c701_close(1, map); return; }                                           /* X */
    if (edge & 0x10u) { c701_close(0, map); return; }                                           /* TRIANGLE */
    c701_label(map);
}
/* Driver 1's script walk (op sizes = signed bytes 0x8008BCE4[op]; the variable ops as #249 tools/missions.py) */
static int c701_rewrite_op40(uint32_t a, uint32_t end, uint32_t n) {
    int hits = 0;
    for (int guard = 0; a + 8u <= end && guard < 4096; guard++) {
        int32_t op = (int32_t)psx_mod_read_word(a);
        int8_t sz = op >= 0 && op < 0x80 ? (int8_t)psx_mod_read_byte(0x8008BCE4u + (uint32_t)op) : 0;
        uint32_t w1 = psx_mod_read_word(a + 4u), w2 = psx_mod_read_word(a + 8u), w3 = psx_mod_read_word(a + 12u), nx;
        if (op == 0x40) { if (psx_mod_read_word(a + 4u) != n) psx_mod_write_word(a + 4u, n); hits++; }
        if (sz > 0) nx = a + (uint32_t)sz;
        else if (op == 0x46) nx = a + w3 + 0x18u;
        else if (op == 2) nx = psx_mod_read_word(0x8008BD58u + 16u * w1) != 1u ? a + 12u : a + w2 + 0xCu;
        else if (op == 0x16) nx = a + w2 + 0xCu;
        else if (op == 0x14) nx = a + w1 * 0xCu + 8u;
        else if (op == 0x5E) nx = a + w1 + 8u;
        else if (op == 0x68) nx = a + (w1 << 2) + 8u;
        else if (op == 0x56) { nx = a + 4u; while (nx + 4u <= end && psx_mod_read_word(nx) != 0x7FFFFFFFu) nx += 4u; nx += 4u; }
        else break;                                    /* an op the walk does not know: stop (the direct write below holds) */
        if (nx <= a) break;
        a = nx;
    }
    return hits;
}
static int s_c701g_live;                              /* #255: the garage level runs (c701_garage.c) */
static void c701_parse(uint32_t parsed, uint32_t a0) {
    if (!c701_on() || parsed != psx_mod_read_word(MISSION_NUMBER)) return;   /* in-game script parses: s0 differs */
    if (s_c701g_live && parsed == 0xAEu) return;         /* #255: the garage's Interview level keeps the garage's car */
    int map = c701_mission_map(parsed), code = 0, replay = psx_mod_read_byte(REPLAY_FLAG) != 0;
    if (map >= 0) code = replay ? (int)((psx_mod_read_word(REPLAY_HDR) >> 12) & 0xFu) : (s_c701_map == map ? s_c701_code : 0);
    if (code && !((code >= 1 && code <= 5 && s_c701_types[map][0] >= 0) || (code >= 13 && code <= 15))) code = 0;
    s_c701_cur_code = code;
    s_c701_live_m = code ? (int)parsed : 0;
    if (!code) {                                        /* nothing chosen: Driver 1's level start (a C701 pack is dropped) */
        if (s_c701_pack_idx >= 0) c701_pack_sync(-1, -1);
        return;
    }
    uint32_t n = code >= 13 ? 0u : (uint32_t)(code - 1), end = psx_mod_read_word(C701_SCR_END);
    if (end && (end & 0x1FFFFFFFu) < 0x200000u) end = 0x80000000u | (end & 0x1FFFFFu);   /* #257: a KUSEG end word (every
                                                       * run gave 'rewrites -1': op 0x40 missions kept their own car) */
    int hits = (a0 >= 0x80000000u && end > a0 && end - a0 < 0x20000u) ? c701_rewrite_op40(a0, end, n) : -1;
    if (hits < 0) fprintf(stdout, "driver.chicago: C701 script walk skipped (a0 %08x end %08x)\n", (unsigned)a0, (unsigned)end);
    psx_mod_write_word(C701_CARTYPE, n);
    if (code >= 13) c701_pack_sync(c701_beta_idx(code), map); else if (s_c701_pack_idx >= 0) c701_pack_sync(-1, -1);
    fprintf(stdout, "driver.chicago: C701 mission %u (map %d, %s): car code %d '%s' -> type %u (op 0x40 rewrites %d)\n",
            (unsigned)parsed, map, replay ? "replay header" : "choice", code, c701_name(map, code), (unsigned)n, hits);
}
#include "c701_garage.c"                              /* #255 part B: the beta garage (CHI_C701_GARAGE, default off) */
int chi_c701_picker_open(void) { return s_c701_open || s_c701g_live || s_c701g_req; }   /* C705 hook: the pick / garage is up (garage music) */
