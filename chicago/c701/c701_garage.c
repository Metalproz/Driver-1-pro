/* C701 part B (Infrastructure #255, 27.11.; brief_c701.md incl. the user's 27.11. beta-fidelity rule; NOTES '#255'): the
 * V4.11 beta's 3D garage car select, rebuilt on the final engine. Included at the end of chicago/c701/c701_pick.c.
 * Switch CHI_C701_GARAGE=1 (runtime, default OFF; needs CHI_C701): the answerphone's 'Choose car' row opens the garage instead
 * of #251's temporary picker. Off = part A exactly as before.
 *
 * The beta (V4.11 FRONTEND.BIN 0x801C0000, devtest/c701/garage_spec.json, read 27.11. by #255):
 *  - flow: answerphone 'Accept Mission' on the flag-8 row -> loading -> the IVIEW car park -> X / TRIANGLE -> loading ->
 *    the same answerphone. Here: the row's accept flag is 1 (the screen accepts it like a job), the accepted row word
 *    0x801CF28C is turned into -2 = the final game's own 'run a level and come back to this answerphone' path of the ladder's
 *    answerphone step (FUN_8006EEC4: 0x800967F4 = 0x17, 0x80096814 = 3, FUN_80024754 -> FUN_80024F1C, then FRONTEND and the
 *    same choice set again); at that level start (VSync(0) in FUN_80024754) the level becomes the Interview's: CITY 2,
 *    mission 0xAE, 0x80096854 = 1 (= FUN_80024754 case 0, Driver 1's own Interview start). X / TRIANGLE end the level with
 *    0x8009709C = 6 (FUN_80024F1C: plain end, no result).
 *  - camera keys 0x801CDA7C {6, then 6 x pos, 6 x rot}; entry = key 1; stops 0x801CDC00 (8 B: id, choice column, left stop,
 *    right stop, LEFT start key, LEFT end key, RIGHT start key, RIGHT end key); entry stop 0 = the right end.
 *  - glide 0x801CBE00: Catmull-Rom 0x801C0820 (basis 0x801CC048 / 2) over keys k..k+3 (LEFT) or k..k-3 (RIGHT), counter
 *    0x801D1850 + 2 per frame up to 101 per key interval.
 *  - arrows 0x801CB9C4: LEFTARRO at (30, 200) only when the stop has a left neighbour, RIGHTARR at (452, 200) only when it has
 *    a right one, brightness 0x801CDCFC pulsing by 0x801CDD00 (50, 20) between 0 and 255.
 *  - parked cars 0x801CDC34 / 0x801CDC84: slot 0 (-16170, -20584) yaw -1040, slots 1..4 x -15000 / -13570 / -12570 / -11570,
 *    z -22224, yaw -2080; stop 0 looks at slot 0, stop 1 at slot 1, stop 2 at slot 2.
 * Allowed fixes (user 27.11.), each derived from the beta's own data:
 *  (1) glide: the spline's scale N (0x801CC088) is 20 while the counter runs to 100, so the curve was evaluated up to 5x past
 *      its end (the off-target swings of devtest/c701/preview); here u = counter / 100 (N = the counter's range), same keys,
 *      same counter speed (2 per game frame, 50 frames per key interval).
 *  (2) neighbour bodies: not yet (see NOTES '#255': one car loaded at a time; open item).
 *  (3) the choice after op 0x40: part A (c701_parse) unchanged.
 *  (4) NC.XA: #254 (c701_row_heard) unchanged.
 * Longer row (user 2a pool > 3 stops): stops 3.. repeat the beta's stop 1 -> stop 2 pattern one slot further each (slots 1000
 * apart in x as slots 2..4): keys 3 / 4 shifted by +1000 x per stop, the end control point = last key + (key 5 - key 4).
 * Host-only (M8): the camera / glide / arrows / car hold are host code (the beta's own loop was guest code in FRONTEND.BIN; a
 * PS1 path = a FRONTEND-cave port of 0x801CB540 with the fixed N); the -2 / Interview level words are guest data writes. */
static int c701g_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C701_GARAGE"); v = e && *e == '1'; }
    return v && c701_on();
}
#define C701G_CAMPOS  0x8008A8F0u                     /* camera position (y down) */
#define C701G_CAMANG  0x80096C48u                     /* camera angles vx (pitch) / vy (yaw) / vz */
#define C701G_CAR0    0x8009B0A4u                     /* car 0 (matrix +4, pos +0x18, pos x16 +0x24, quaternion +0x30) */
#define C701G_EXIT    0x8009709Cu                     /* FUN_80024F1C's level end request (6 = plain end) */
#define C701G_TRACK   0x8003D50Cu                     /* FUN_8003D4D0 (camera mode 5): 'beqz track' -> 'b' (C691's word) */
static const int32_t s_c701g_kp[6][3] = { { -14700, -400, -19224 }, { -15140, -360, -20384 }, { -14580, -320, -21304 },
                                          { -13940, -320, -21299 }, { -12988, -240, -21419 }, { -12508, -240, -21419 } };
static const int32_t s_c701g_kr[6][2] = { { 80, 1564 }, { 160, 1203 }, { 160, 1763 }, { 160, 2403 }, { 160, 1563 }, { 160, 1563 } };
static const int32_t s_c701g_slot[5][4] = { { -16170, -165, -20584, -1040 }, { -15000, -165, -22224, -2080 },
                                            { -13570, -165, -22224, -2080 }, { -12570, -165, -22224, -2080 }, { -11570, -165, -22224, -2080 } };
#define C701G_MAXK 24
static int32_t s_c701g_key[C701G_MAXK][5];            /* the row's keys: x, y, z, pitch, yaw */
static int s_c701g_nk, s_c701g_n, s_c701g_pool[10];
static int s_c701g_req, s_c701g_map = -1, s_c701g_stop, s_c701g_glide, s_c701g_dir, s_c701g_k, s_c701g_t;
static int s_c701g_pulse = 50, s_c701g_pstep = 20, s_c701g_exit, s_c701g_y, s_c701g_have_y, s_c701g_frames, s_c701g_seen;
static uint32_t s_c701g_jobs, s_c701g_pad_prev, s_c701g_track_old;
static int c701g_stop_key(int s) { return s <= 0 ? 1 : s == 1 ? 2 : 4 + 2 * (s - 2); }
static void c701g_slot(int s, int32_t* o) {          /* slot s: x, y, z, yaw (slots >= 5 continue 1000 apart) */
    if (s < 5) { memcpy(o, s_c701g_slot[s], 4 * sizeof(int32_t)); return; }
    o[0] = s_c701g_slot[4][0] + 1000 * (s - 4); o[1] = -165; o[2] = -22224; o[3] = -2080;
}
static void c701g_build(void) {                       /* the beta's 6 keys, extended by the stop 1 -> 2 pattern */
    int nk = 0;
    for (int i = 0; i < 5; i++) {
        s_c701g_key[nk][0] = s_c701g_kp[i][0]; s_c701g_key[nk][1] = s_c701g_kp[i][1]; s_c701g_key[nk][2] = s_c701g_kp[i][2];
        s_c701g_key[nk][3] = s_c701g_kr[i][0]; s_c701g_key[nk][4] = s_c701g_kr[i][1]; nk++;
    }
    for (int s = 3; s < s_c701g_n && nk + 2 < C701G_MAXK; s++)
        for (int j = 3; j <= 4; j++) {
            s_c701g_key[nk][0] = s_c701g_kp[j][0] + 1000 * (s - 2); s_c701g_key[nk][1] = s_c701g_kp[j][1];
            s_c701g_key[nk][2] = s_c701g_kp[j][2]; s_c701g_key[nk][3] = s_c701g_kr[j][0]; s_c701g_key[nk][4] = s_c701g_kr[j][1]; nk++;
        }
    for (int c = 0; c < 5; c++)                       /* end control point = last key + (key 5 - key 4) */
        s_c701g_key[nk][c] = s_c701g_key[nk - 1][c] + (c < 3 ? s_c701g_kp[5][c] - s_c701g_kp[4][c] : s_c701g_kr[5][c - 3] - s_c701g_kr[4][c - 3]);
    s_c701g_nk = nk + 1;
}
/* the beta's spline 0x801C0820 (Catmull-Rom, basis 0x801CC048 / 2) with u = t / 100 (fix 1) */
static int32_t c701g_cr(int32_t p0, int32_t p1, int32_t p2, int32_t p3, double u) {
    double u2 = u * u, u3 = u2 * u;
    double v = 0.5 * ((-u3 + 2 * u2 - u) * p0 + (3 * u3 - 5 * u2 + 2) * p1 + (-3 * u3 + 4 * u2 + u) * p2 + (u3 - u2) * p3);
    return (int32_t)lround(v);
}
static int c701g_ki(int k) { return k < 0 ? 0 : k >= s_c701g_nk ? s_c701g_nk - 1 : k; }
static void c701g_camera(int32_t* o) {                /* o = x, y, z, pitch, yaw */
    if (!s_c701g_glide) { memcpy(o, s_c701g_key[c701g_stop_key(s_c701g_stop)], 5 * sizeof(int32_t)); return; }
    int d = s_c701g_dir ? -1 : 1, k = s_c701g_k;
    double u = (s_c701g_t > 100 ? 100 : s_c701g_t) / 100.0;
    for (int c = 0; c < 5; c++)
        o[c] = c701g_cr(s_c701g_key[c701g_ki(k)][c], s_c701g_key[c701g_ki(k + d)][c], s_c701g_key[c701g_ki(k + 2 * d)][c],
                        s_c701g_key[c701g_ki(k + 3 * d)][c], u);
}
static void c701g_pose(uint32_t car, int s) {         /* a car parked at slot s (test pose method, C45); #274: any car */
    int32_t sl[4]; c701g_slot(s, sl);
    if (!s_c701g_have_y) { s_c701g_y = (int32_t)psx_mod_read_word(C701G_CAR0 + 0x1Cu); s_c701g_have_y = 1; }
    double ang = 2.0 * 3.14159265358979 * (double)(sl[3] + 2048) / 4096.0;   /* beta model yaw + half a turn = the pose angle
                                                       * (slot 0 front view = V4.11 frame 03, measured 27.11.) */
    int16_t c = (int16_t)lround(4096.0 * cos(ang)), sn = (int16_t)lround(4096.0 * sin(ang));
    int16_t m[9] = { c, 0, sn, 0, 4096, 0, (int16_t)-sn, 0, c };
    for (int k = 0; k < 9; k++) psx_mod_write_half(car + 4u + 2u * (uint32_t)k, (uint16_t)m[k]);
    int32_t y = s_c701g_y;
    int32_t w[16] = { sl[0], y, sl[2], sl[0] * 16, y * 16, sl[2] * 16, 0, (int32_t)lround(4096.0 * sin(ang / 2.0)), 0,
                      (int32_t)lround(4096.0 * cos(ang / 2.0)), 0, 0, 0, 0, 0, 0 };
    for (int k = 0; k < 16; k++) psx_mod_write_word(car + 0x18u + 4u * (uint32_t)k, (uint32_t)w[k]);
}
static void c701g_hold_car(int s) { c701g_pose(C701G_CAR0, s); }   /* the stop's car = car 0 (#259) */
static int c701g_in_level(void) {
    return s_c701g_live && psx_mod_read_word(IN_FRONTEND) == 0u && psx_mod_game_started() && psx_mod_read_word(MISSION_NUMBER) == 0xAEu
        && psx_mod_read_word(0x80096834u) == 2u;      /* (FRONTEND's answerphone words can stay in RAM under IVIEW) */
}
static void c701g_track(int on) {                     /* the fixed camera keeps our angles (C691's code word) */
    uint32_t w = psx_mod_read_word(C701G_TRACK);
    if (on && w == 0x10800024u) {                     /* C572 method (as C691): the function's entry word first */
        if (psx_mod_read_word(0x8003D4D0u) == 0x27BDFFD0u) psx_mod_write_code_word(0x8003D4D0u, 0x27BDFFD0u);
        s_c701g_track_old = w; psx_mod_write_code_word(C701G_TRACK, 0x10000024u);
        fprintf(stdout, "driver.chicago: C701G fixed camera: tracking word set\n");
    }
    if (!on && s_c701g_track_old && w == 0x10000024u && !c691_gta_now()) { psx_mod_write_code_word(C701G_TRACK, s_c701g_track_old); s_c701g_track_old = 0; }
}
/* the stop's pool entry -> the car loaded for the garage level (one car at a time: the pack path of part A) */
static int c701g_pack_for(int code) {
    if (code >= 13) return c701_beta_idx(code);
    cars_index_load();
    for (int i = 0; i < s_cars_n; i++)
        if (s_cars[i].game == 1u && (int)s_cars[i].city == s_c701g_map && s_cars[i].model == (uint8_t)(4 + code) && !(s_cars[i].flags & 0x60u))
            return i;
    return -1;
}
static void c701g_load_car(int s) {
    int idx = c701g_pack_for(s_c701g_pool[s]);
    s_c701_live_m = 0xAE;                             /* c701_pack_live(): the garage level runs with this pack */
    c701_pack_sync(idx, 5);
    fprintf(stdout, "driver.chicago: C701G stop %d car code %d '%s' pack %d\n", s, s_c701g_pool[s], c701_name(s_c701g_map, s_c701g_pool[s]), idx);
}
/* #259 (Strategy 28.11., user pool 2a, no loading screen): EACH STOP SHOWS ITS POOL CAR. The garage level loads the entry car
 * through the C157 pack path (pair pages PGA / PGB via Driver 1's pair loader FUN_80051FE8 -> FUN_800516E4, models via
 * pack_model_entry). While the camera glides and the departing car has left the picture, the next stop's pack takes its place:
 *  - models: MCLN / MDMG / MLOW written into a garage model area, Driver 1's player model words 0x800A1AB0 / 0x800A11E0 /
 *    0x800A11F8 pointed at them (FUN_8003BA7C reads 0x800A1AB0 at every draw); page bytes 0xFA / 0xFB = the same pair pages;
 *  - textures: the pack's two pages decoded (Driver 1's backward RLE FUN_80035B5C) and its CLUTs, uploaded into the SAME VRAM
 *    rectangles / CLUT slots the entry car got (tpage 0x80086F30[page], CLUT ids 0x80087030 + 0x40 x page), so the page
 *    tables stay valid. The CLUT slots: at the garage level's pair load every page block is padded to the pool's largest CLUT
 *    count (c701g_tex_block), so a car with more CLUTs never writes into another texture's slots;
 *  - the upload itself is guest code: a cave in IVIEW.BIN's stopwatch body 0x801E1248 (the stopwatch is hidden in the
 *    garage), reached by the checklist call site 0x801E042C (also hidden) every frame: DrawSync(0), then each {xy, wh, words,
 *    data *} entry of the host's list straight into GP0 (A0 copy to VRAM, data words by the CPU). No CD read, no loading screen.
 *  - COSR / WHEL (wheel points, wheel size) follow the selected pack every vblank (d1pack_cos_vblank / wheel hook, C177).
 * PS1 path (M8): the same IVIEW cave words as an IVIEW.BIN disc patch, the pages / models read from the disc into the freed
 * stopwatch / checklist memory with Driver 1's own CD loader (wait_level_ready) during the glide. */
static int s_c701g_pidx[10], s_c701g_cmax[2], s_c701g_page[2] = { -1, -1 }, s_c701g_hold = 0, s_c701g_swapped, s_c701g_arm;
static uint32_t s_c701g_cave_p, s_c701g_dma, s_c701g_mdl, s_c701g_mdl_cap;
static int s_c701g_swapped_now;                       /* the swap ran in this game frame (arm the cave from the next one) */
static uint8_t* s_c701g_blk[2];
#define C701G_CAVE      0x801E1248u                   /* IVIEW stopwatch body (163 words; hidden in the garage) */
#define C701G_CAVE_SITE 0x801E042Cu                   /* the checklist call (runs every IVIEW update) */
#define C701G_DRAWSYNC  0x800741F0u
#define C701G_DRAWPREP  0x8003BBF8u                   /* Driver 1's car draw-entry build (FUN_800527BC calls it at model install) */
#define C701G_CARINIT   0x8003EAE0u                  /* the player's car init: FUN_8003EB0C(0, 0) (vertex / damage copies of
                                                       * model word 0x800A1AB0) + FUN_8003ED58, as Driver 1 calls it */
#define C701G_HALF_FOV  29.0                          /* degrees past the car half width: the picture edge (measured on frame-synced glides, NOTES #259) */
static int c701g_pack_counts(int idx, int* na, int* nb, uint32_t* mdl) {   /* a pool pack's CLUT counts + model bytes */
    *na = *nb = 0; *mdl = 0;
    if (idx < 0 || idx >= s_cars_n) return 0;
    char path[256]; snprintf(path, sizeof path, "%scars/%s", ASSET_ROOT, s_cars[idx].file);
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = sz > 12 && sz < (1 << 20) ? (uint8_t*)malloc((size_t)sz) : NULL;
    uint32_t got = b ? (uint32_t)fread(b, 1, (size_t)sz, f) : 0u;
    fclose(f);
    if (!b || got < 12u || memcmp(b, "CPK1", 4)) { free(b); return 0; }
    uint32_t n = (uint32_t)le32(b + 8), p = 12u;
    for (uint32_t i = 0; i < n && p + 8u <= got; i++) {
        uint32_t cs = (uint32_t)le32(b + p + 4);
        if (p + 8u + cs > got) break;
        if (!memcmp(b + p, "PGA ", 4) && cs >= 4u) *na = le32(b + p + 8);
        if (!memcmp(b + p, "PGB ", 4) && cs >= 4u) *nb = le32(b + p + 8);
        if (!memcmp(b + p, "MCLN", 4) || !memcmp(b + p, "MDMG", 4) || !memcmp(b + p, "MLOW", 4)) *mdl += (cs + 15u) & ~15u;
        p += 8u + ((cs + 3u) & ~3u);
    }
    free(b);
    return 1;
}
/* pack_tex_entry (the garage level's pair load): pad the page block's CLUT count to the pool's largest (zero CLUTs) */
static void c701g_tex_block(int is_a, int32_t page, const uint8_t** c, uint32_t* n) {
    if (!c701g_on() || !s_c701g_live || s_c701g_seen || !*c || *n < 4u) return;
    int k = is_a ? 0 : 1;
    s_c701g_page[k] = page;
    int32_t have = le32(*c), want = s_c701g_cmax[k];
    if (have < 0 || have > 32 || want <= have || want > 32 || 4u + 32u * (uint32_t)have > *n) return;
    uint32_t pad = 32u * (uint32_t)(want - have), nn = *n + pad;
    if (nn > 40960u) return;
    free(s_c701g_blk[k]); s_c701g_blk[k] = (uint8_t*)malloc(nn);
    if (!s_c701g_blk[k]) return;
    uint8_t* o = s_c701g_blk[k];
    memcpy(o, c[0], *n);
    memcpy(o, &want, 4);
    memmove(o + 4u + 32u * (uint32_t)want, c[0] + 4u + 32u * (uint32_t)have, *n - 4u - 32u * (uint32_t)have);
    memset(o + 4u + 32u * (uint32_t)have, 0, pad);
    *c = o; *n = nn;
    fprintf(stdout, "driver.chicago: C701G pair page %d (%c): CLUTs %d -> %d (pool room)\n", (int)page, is_a ? 'A' : 'B', (int)have, (int)want);
}
static void c701g_cave(int on) {                      /* IVIEW: cave body + its call at the checklist site */
    if (psx_mod_read_word(0x801E0714u) != 0x28621000u) return;   /* IVIEW.BIN not resident */
    const uint32_t jcave = 0x0C000000u | ((C701G_CAVE >> 2) & 0x03FFFFFFu);
    if (!on) { if (psx_mod_read_word(C701G_CAVE_SITE) == jcave) psx_mod_write_code_word(C701G_CAVE_SITE, 0x0C078535u); return; }
    if (!s_c701g_cave_p) return;
    uint32_t hi = s_c701g_cave_p >> 16, lo = s_c701g_cave_p & 0xFFFFu;
    /* DrawSync(0) (the GPU idle), then each {xy, wh, words, data *} entry straight into GP0 (cache reset, A0 copy-to-VRAM,
     * data words by the CPU: libgpu's LoadImage sends 16-word blocks by DMA, which cannot read the GPU-DMA aperture) */
    const uint32_t w[50] = {
        0x3C080000u | hi,  0x35080000u | lo,   /*  0  1 t0 = P                       */
        0x8D090000u, 0u,                       /*  2  3 lw t1, 0(t0) (pending)       */
        0x1120002Bu, 0u,                       /*  4  5 beqz t1, 48                  */
        0x27BDFFE8u, 0xAFBF0010u, 0xAFB00014u, /*  6- 8 frame, save ra / s0          */
        0x01008021u,                           /*  9 s0 = t0                         */
        0x0C000000u | ((C701G_DRAWSYNC >> 2) & 0x03FFFFFFu), 0x00002021u,   /* 10 11 DrawSync(0)  */
        0xAE000000u,                           /* 12 taken                           */
        0x8E090004u, 0x8E0C0008u, 0x8E0D000Cu, /* 13-15 the new MCLN / MDMG / MLOW   */
        0x3C0A800Au, 0xAD491AB0u, 0xAD4C11E0u, 0xAD4D11F8u,   /* 16-19 -> 0x800A1AB0 / 11E0 / 11F8 (here, one game
                                                * frame after the car moved: never the new model at the old spot) */
        0x26100010u,                           /* 20 s0 = first entry                */
        0x3C0B1F80u,                           /* 21 t3 = 0x1F800000                 */
        0x8E0A0004u, 0x8E090000u,              /* 22 23 t2 = wh, t1 = xy             */
        0x1140000Fu, 0x8E0C0008u,              /* 24 25 beqz t2, 40; t4 = words     */
        0x8E0D000Cu,                           /* 26 t5 = data                       */
        0x3C0E0100u, 0xAD6E1810u,              /* 27 28 GP0 = 0x01000000             */
        0x3C0EA000u, 0xAD6E1810u,              /* 29 30 GP0 = 0xA0000000             */
        0xAD691810u, 0xAD6A1810u,              /* 31 32 GP0 = xy, wh                 */
        0x8DAE0000u, 0x258CFFFFu, 0xAD6E1810u, /* 33-35 GP0 = *t5; t4--              */
        0x1580FFFCu, 0x25AD0004u,              /* 36 37 bnez t4, 33; t5 += 4         */
        0x1000FFEFu, 0x26100010u,              /* 38 39 b 22; next entry             */
        0x0C000000u | ((C701G_DRAWPREP >> 2) & 0x03FFFFFFu), 0u, 0u,   /* 40-42 FUN_8003BBF8: the car draw entries
                                                * 0x800AF5B0.. (poly lists with baked tpage / CLUT ids) from 0x800A1AB0.. */
        0x0C000000u | ((C701G_CARINIT >> 2) & 0x03FFFFFFu), 0u,   /* 43 44 FUN_8003EAE0: the player's vertex / damage
                                                * copies from the new model (else the old car's vertices) */
        0x8FBF0010u, 0x8FB00014u, 0x27BD0018u, /* 45-47 restore                     */
        0x03E00008u, 0u };                     /* 48 49 jr ra                        */
    for (int i = 0; i < 50; i++)
        if (psx_mod_read_word(C701G_CAVE + 4u * (uint32_t)i) != w[i]) psx_mod_write_code_word(C701G_CAVE + 4u * (uint32_t)i, w[i]);
    if (psx_mod_read_word(C701G_CAVE_SITE) != jcave) psx_mod_write_code_word(C701G_CAVE_SITE, jcave);
}
/* Driver 1's page RLE (FUN_80035B5C): backwards from the page's last byte; n >= 0: n + 1 literals, n < 0: one byte -n + 2 times */
static int c701g_rle(const uint8_t* src, uint32_t sn, uint8_t* dst) {
    int o = 0x7FFF; uint32_t p = 0;
    while (o >= 0) {
        if (p + 1u >= sn) return 0;
        int n = (int8_t)src[p];
        if (n >= 0) { for (int k = 0; k <= n; k++) { if (p + 1u + (uint32_t)k >= sn) return 0; if (o >= 0) dst[o] = src[p + 1u + (uint32_t)k]; o--; } p += 2u + (uint32_t)n; }
        else { uint8_t v = src[p + 1u]; for (int k = 0; k < 2 - n; k++) { if (o >= 0) dst[o] = v; o--; } p += 2u; }
    }
    return 1;
}
static void c701g_wr(uint32_t a, const uint8_t* b, uint32_t n) {
    for (uint32_t i = 0; i < n; i += 4u) { uint32_t w = 0; memcpy(&w, b + i, (n - i) < 4u ? (n - i) : 4u); psx_mod_write_word(a + i, w); }
}
/* the current pack (s_pack, already selected) -> models + the upload list; returns 1 when queued */
static int c701g_swap_now(void) {
    if (s_c701g_page[0] < 0 || s_c701g_page[1] < 0) { fprintf(stdout, "driver.chicago: C701G swap skipped (pair pages unknown)\n"); return 0; }
    /* models */
    if (!s_c701g_mdl && s_c701g_mdl_cap) s_c701g_mdl = psx_mod_alloc_guest_memory(s_c701g_mdl_cap, 16u);
    if (!s_c701g_mdl) return 0;
    static const char* tags[3] = { "MCLN", "MDMG", "MLOW" };
    static const uint32_t arr[3] = { 0x800A1AB0u, 0x800A11E0u, 0x800A11F8u };
    int32_t sa = s_pair_a, sb = s_pair_b;
    s_pair_a = s_c701g_page[0]; s_pair_b = s_c701g_page[1];
    uint32_t at = s_c701g_mdl, put[3] = { 0, 0, 0 };
    for (int k = 0; k < 3; k++) {
        uint32_t n; const uint8_t* c = pack_chunk(tags[k], &n);
        if (!c) continue;
        uint32_t used = (at - s_c701g_mdl) + n < s_c701g_mdl_cap ? pack_put_model(at, c, n) : 0u;
        if (used) { put[k] = at; at += used; }
    }
    s_pair_a = sa; s_pair_b = sb;
    if (!put[0]) { fprintf(stdout, "driver.chicago: C701G swap: no MCLN\n"); return 0; }
    /* textures: decoded pages + CLUTs into GPU-DMA memory, one RECT per upload */
    uint32_t need = 16u + 16u * 70u + 2u * 32768u + 2u * 32u * 32u;
    if (!s_c701g_dma) s_c701g_dma = psx_mod_alloc_gpu_dma_memory(need, 16u);
    if (!s_c701g_dma) { fprintf(stdout, "driver.chicago: C701G swap: no DMA memory\n"); return 0; }
    s_c701g_cave_p = s_c701g_dma;
    uint32_t list = s_c701g_dma + 16u, img = list + 16u * 70u, clut = img + 2u * 32768u, nl = 0;
    static uint8_t page[32768];
    for (int k = 0; k < 2; k++) {
        uint32_t n; const uint8_t* c = pack_chunk(k ? "PGB " : "PGA ", &n);
        if (!c || n < 4u) return 0;
        int32_t nc = le32(c);
        if (nc < 0 || nc > s_c701g_cmax[k] || 4u + 32u * (uint32_t)nc > n) { fprintf(stdout, "driver.chicago: C701G swap: page %c CLUTs %d > room %d\n", k ? 'B' : 'A', (int)nc, s_c701g_cmax[k]); return 0; }
        if (!c701g_rle(c + 4u + 32u * (uint32_t)nc, n - 4u - 32u * (uint32_t)nc, page)) { fprintf(stdout, "driver.chicago: C701G swap: page %c RLE short\n", k ? 'B' : 'A'); return 0; }
        uint32_t im = img + 32768u * (uint32_t)k;
        c701g_wr(im, page, 32768u);
        uint32_t tp = psx_mod_read_half(0x80086F30u + 2u * (uint32_t)s_c701g_page[k]);
        uint32_t e = list + 16u * nl;
        psx_mod_write_word(e, ((((tp >> 4) & 1u) * 256u) << 16) | ((tp & 0xFu) * 64u));
        psx_mod_write_word(e + 4u, (256u << 16) | 64u); psx_mod_write_word(e + 8u, 64u * 256u / 2u); psx_mod_write_word(e + 12u, im); nl++;
        for (int32_t i = 0; i < nc; i++) {
            uint32_t id = psx_mod_read_half(0x80087030u + 0x40u * (uint32_t)s_c701g_page[k] + 2u * (uint32_t)i);
            uint32_t cd = clut + 32u * 32u * (uint32_t)k + 32u * (uint32_t)i;
            c701g_wr(cd, c + 4u + 32u * (uint32_t)i, 32u);
            e = list + 16u * nl;
            psx_mod_write_word(e, ((id >> 6) << 16) | ((id & 0x3Fu) << 4));
            psx_mod_write_word(e + 4u, (1u << 16) | 16u); psx_mod_write_word(e + 8u, 8u); psx_mod_write_word(e + 12u, cd); nl++;
        }
    }
    psx_mod_write_word(list + 16u * nl + 4u, 0u);         /* wh 0 = the end */
    for (int k = 0; k < 3; k++) psx_mod_write_word(s_c701g_dma + 4u + 4u * (uint32_t)k, put[k] ? put[k] : put[0]);   /* the cave sets
                                                       * Driver 1's words arr[] (no MLOW: the clean model far too) */
    (void)arr;
    s_c701g_arm = 1;                                  /* pending = 1 at the next game frame (the car is at its new spot by then) */
    c701g_cave(1);
    fprintf(stdout, "driver.chicago: C701G swap: models %u B, pages %d / %d, %u uploads queued\n", (unsigned)(at - s_c701g_mdl),
            (int)s_c701g_page[0], (int)s_c701g_page[1], (unsigned)nl);
    return 1;
}
static void c701g_swap(int s) {                       /* stop s's pool car into the garage (pack + models + pages) */
    c701g_load_car(s);
    if (c701g_swap_now()) s_c701g_hold = s;
}
/* how far (degrees) slot s lies off the camera's view axis (forward = (-sin yaw, cos yaw), measured on the beta keys) */
static double c701g_off_axis(int s, const int32_t* cam) {
    int32_t sl[4]; c701g_slot(s, sl);
    double th = 2.0 * 3.14159265358979 * (double)cam[4] / 4096.0, fx = -sin(th), fz = cos(th);
    double dx = sl[0] - cam[0], dz = sl[2] - cam[2], d = sqrt(dx * dx + dz * dz);
    if (d < 1.0) return 0.0;
    double c = (fx * dx + fz * dz) / d; if (c > 1.0) c = 1.0; if (c < -1.0) c = -1.0;
    return acos(c) * 180.0 / 3.14159265358979 - atan(420.0 / d) * 180.0 / 3.14159265358979;   /* minus the car's half width */
}
/* #257 (Strategy review of #255, item 3: the beta garage shows only cars + arrows): the Interview overlay IVIEW.BIN
 * (0x801E0000) still runs in the garage level (FUN_80022818: mission 0xAA..0xB3 in CITY 2 sets 0x80096854 again after our
 * level-start write; FUN_8002360C then calls its update 0x801E0290 every frame): it draws the stopwatch (jal 0x801E1248 at
 * 0x801E0424) and the checklist (jal 0x801E14D4 at 0x801E042C; 0x801E1BCC = its X marks) and its timer store 0x801E0738 runs
 * the clock to the test's end (C80's words). While the garage level runs these three words are nops (checked every game
 * frame: the overlay loads with the level); the words we changed are put back when the garage ends. */
/* C726 (#271, user probe 65: "At the start it says 'Show us what you can do...' - needs to be gone"): IVIEW's own texts are
 * printed by six calls in the overlay (runner c701_garage GEARLY frames: the text at f19, fading out by f30): 0x801E0FA0 /
 * 0x801E225C FUN_8005C8F4 ('Show us what you can do...' 0x801E3490, 'Follow my leader...' 0x801E3508, y 180), 0x801E03CC /
 * 0x801E1E7C FUN_8005CC68 ('Demonstration'), 0x801E2D10 / 0x801E2D58 (score / penalties). With CHI_C726=1 they are nops while
 * the garage runs (same handling as #257's stopwatch / checklist words; V4.11's garage showed only cars + arrows). */
static int c726_on(void);
static const uint32_t s_c701g_hud[9][2] = { { 0x801E0424u, 0x0C078492u }, { 0x801E042Cu, 0x0C078535u }, { 0x801E0738u, 0xAC824278u },
    { 0x801E0FA0u, 0x0C01723Du }, { 0x801E225Cu, 0x0C01723Du }, { 0x801E03CCu, 0x0C01731Au }, { 0x801E1E7Cu, 0x0C01731Au },
    { 0x801E2D10u, 0x0C01731Au }, { 0x801E2D58u, 0x0C01731Au } };
static int s_c701g_hud_mask;
static void c701g_hud(int off) {
    if (psx_mod_read_word(0x801E0714u) != 0x28621000u) { s_c701g_hud_mask = 0; return; }   /* IVIEW.BIN not resident */
    for (int k = 0; k < (c726_on() ? 9 : 3); k++) {
        uint32_t w = psx_mod_read_word(s_c701g_hud[k][0]);
        if (off && w == s_c701g_hud[k][1]) { psx_mod_write_code_word(s_c701g_hud[k][0], 0u); s_c701g_hud_mask |= 1 << k; }
        else if (!off && (s_c701g_hud_mask >> k & 1) && w == 0u) psx_mod_write_code_word(s_c701g_hud[k][0], s_c701g_hud[k][1]);
    }
    if (!off) s_c701g_hud_mask = 0;
}
/* #257 (review item 3: X / TRIANGLE return to the ANSWERPHONE as in V4.11): the final game's -2 path comes back to the
 * apartment menu (FUN_801C9048). One apartment frame later 'Get A New Job' is taken for the player: menu state
 * 0x801CEF84 = 4 + its label (0x801CEF38 = the language word 0x800BFA74, as FUN_801C9298 sets it), and the menu input
 * FUN_801C9344's pad load (0x801C935C 'lhu v1, 0x7538(v0)') reads X once ('addiu v1, zero, 0x40'; restored the next
 * vblank) -> FUN_801C9404 case 4 -> the answerphone 0x801CA600, Driver 1's own code path. Waits while the menu fades
 * (0x801CEF88). PS1 path: the same three guest words from a FRONTEND cave. */
#define C701G_APT_PAD     0x801C935Cu
#define C701G_APT_PAD_ON  0x94437538u
#define C701G_APT_PAD_X   0x24030040u
static int s_c701g_reopen, s_c701g_reopen_wait;
static void c701g_reopen_vblank(void) {
    if (!s_c701g_reopen) return;
    uint32_t w = psx_mod_read_word(C701G_APT_PAD);
    if (s_c701g_reopen == 2) {
        if (++s_c701g_reopen_wait > 600 || (w != C701G_APT_PAD_ON && w != C701G_APT_PAD_X)) { s_c701g_reopen = 0; return; }
        if (s_c701g_reopen_wait < 4 || psx_mod_read_word(0x801CEF88u) != 0u) return;
        psx_mod_write_word(0x801CEF84u, 4u);
        psx_mod_write_word(0x801CEF38u, psx_mod_read_word(0x800BFA74u));
        psx_mod_write_code_word(C701G_APT_PAD, C701G_APT_PAD_X);
        s_c701g_reopen = 1; s_c701g_reopen_wait = 0;
        fprintf(stdout, "driver.chicago: C701G back: 'Get A New Job' -> the answerphone\n");
        return;
    }
    /* the menu loop waits several vblanks per frame: the word stays until the answerphone is up (its bottom label pointer
     * 0x801CF0C0 set; 0 at the apartment menu) or 30 vblanks passed */
    if (psx_mod_read_word(0x801CF0C0u) == 0u && ++s_c701g_reopen_wait < 30) return;
    if (w == C701G_APT_PAD_X) psx_mod_write_code_word(C701G_APT_PAD, C701G_APT_PAD_ON);
    s_c701g_reopen = 0;
}
/* answerphone side (from c701_vblank): the row accepted -> the garage path; returns 1 when it handled the frame */
static void c701g_back(void);
static int c701g_in_level(void);
static int c701g_phone(int map, uint32_t row) {
    if (!c701g_on()) return 0;
    if (s_c701g_live && s_c701g_seen && !c701g_in_level()) c701g_back();   /* the answerphone is up again (its words stay
                                                       * resident under IVIEW, so 'not in the garage level' decides) */
    if (psx_mod_read_word(C701_ROWS + 16u * row + 4u) != 1u) psx_mod_write_word(C701_ROWS + 16u * row + 4u, 1u);   /* accept flag */
    if ((int32_t)psx_mod_read_word(0x801CF28Cu) == (int32_t)row && !s_c701g_req) {
        psx_mod_write_word(0x801CF28Cu, 0xFFFFFFFEu);      /* -2: FUN_8006EEC4 runs a level and comes back to this answerphone */
        s_c701g_req = 1; s_c701g_map = map; s_c701g_jobs = c701_jobs();
        s_c701g_n = 0;
        for (int k = 0; k < 5; k++) if (s_c701_types[map][k] >= 0) s_c701g_pool[s_c701g_n++] = 1 + s_c701_types[map][k];
        for (int c = 13; c <= 15; c++) if (c701_beta_idx(c) >= 0) s_c701g_pool[s_c701g_n++] = c;
        c701g_build();
        s_c701g_cmax[0] = s_c701g_cmax[1] = 0; s_c701g_mdl_cap = 0; s_c701g_page[0] = s_c701g_page[1] = -1;
        for (int k = 0; k < s_c701g_n; k++) {          /* #259: every stop's pack: CLUT room + model area */
            int na, nb; uint32_t md;
            s_c701g_pidx[k] = c701g_pack_for(s_c701g_pool[k]);
            if (c701g_pack_counts(s_c701g_pidx[k], &na, &nb, &md)) {
                if (na > s_c701g_cmax[0]) s_c701g_cmax[0] = na;
                if (nb > s_c701g_cmax[1]) s_c701g_cmax[1] = nb;
                if (md + 64u > s_c701g_mdl_cap) s_c701g_mdl_cap = md + 64u;
            }
        }
        if (s_c701g_mdl_cap < 32768u) s_c701g_mdl_cap = 32768u;   /* one area for the whole session (allocated once) */
        s_c701g_hold = 0; s_c701g_swapped = 0;
        fprintf(stdout, "driver.chicago: C701G pool CLUT room A %d / B %d\n", s_c701g_cmax[0], s_c701g_cmax[1]);
        s_c701g_stop = 0; s_c701g_glide = 0; s_c701g_t = 0; s_c701g_exit = 0; s_c701g_have_y = 0; s_c701g_frames = 0;
        s_c701g_pulse = 50; s_c701g_pstep = 20;
        c701g_load_car(0);
        { void c730_save(void); c730_save(); }      /* C730 (#275): the flat's CD volume before the garage level */
        fprintf(stdout, "driver.chicago: C701G garage requested (map %d, %d stops, %d keys)\n", map, s_c701g_n, s_c701g_nk);
    }
    return 1;
}
/* VSync entry (c308_vsync_entry): FUN_80024754's VSync(0) of the garage request = the level start -> the Interview's level */
static void c701_vsync(uint32_t ra) {
    if (!s_c701g_req || ra < 0x80024754u || ra > 0x80024780u) return;
    if (psx_mod_read_word(0x800967F4u) != 0x17u || psx_mod_read_word(0x80096814u) != 3u) { s_c701g_req = 0; return; }
    psx_mod_write_word(MISSION_NUMBER, 0xAEu);
    psx_mod_write_word(0x80096834u, 2u);
    psx_mod_write_word(0x80096854u, 1u);
    s_c701g_req = 0; s_c701g_live = 1; s_c701g_seen = 0;
    fprintf(stdout, "driver.chicago: C701G garage level start (Interview car park)\n");
}
static void c701g_leave(int keep) {
    if (keep) {
        s_c701_code = s_c701g_pool[s_c701g_stop]; s_c701_map = s_c701g_map; s_c701_jobs = s_c701g_jobs;
        fprintf(stdout, "driver.chicago: C701G car chosen: stop %d code %d '%s'\n", s_c701g_stop, s_c701_code, c701_name(s_c701g_map, s_c701_code));
    } else fprintf(stdout, "driver.chicago: C701G garage left, choice kept (code %d)\n", s_c701_code);
    s_c701g_exit = 1;
    psx_mod_write_word(C701G_EXIT, 6u);
}
/* C730 (Infrastructure #275, 29.11., user probe 67: 'after the garage and selecting a car, there is a leftover audio playing ...
 * it seems stuck'). Measured (runner c701_garage AFTERSND, Miami VK + LA GL, NEIGH on and off): in the flat before the garage the
 * SPU output is silent and the CD input volume (SPU 0x1F801DB0 / DB2) is 0; the garage (IVIEW level, its XA music) turns it to
 * 0x3FFF, and our way back (FUN_8006EEC4 reloads FRONTEND without ReInitFrontend, #257) never turns it down again: no SPU voice
 * plays, but the CD input mix keeps the decoder's last buffer looping = a steady 70 / 85 Hz hum (rms ~260, 12 s unchanged,
 * stays until a level starts). CHI_C730=1 (runtime, default OFF): the flat's SPU mix words (saved at the garage request: CD volume,
 * reverb output volume, external volume, reverb-on mask) are put back when the garage returns to the answerphone, and (r2) the
 * reverb work area is cleared: the garage's music voices 16-23 ran with reverb (EON, SPUCNT bit 7); the flat turns the work-area
 * writes off but the reverb output keeps reading the frozen buffer = the garage music's last echo looping (197 / 233 / 292 Hz, the
 * garage music's tones, no SPU voice keyed, CD volume 0) - the 'stuck' leftover (and held there for 180 vblanks: the FRONTEND reload's own writes come first).
 * Guest-visible register only (SPU). M8: PS1 path = SpuSetCommonCDVolume(0, 0) in the return cave (2 guest calls). */
static int c730_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C730"); v = e && *e == '1'; } return v; }
static const uint32_t s730_reg[8] = { 0x1F801DB0u, 0x1F801DB2u, 0x1F801D84u, 0x1F801D86u, 0x1F801DB4u, 0x1F801DB6u, 0x1F801D98u, 0x1F801D9Au };
static uint32_t s730_v[8], s730_hold; static int s730_have;   /* CD vol L / R, reverb out L / R, external L / R, reverb on (EON) */
void c730_save(void) {
    if (!c730_on()) return;
    for (int i = 0; i < 8; i++) s730_v[i] = spu_read(s730_reg[i]) & 0xFFFFu;
    s730_have = 1;
}
uint8_t* spu_get_ram_ptr(void);
uint32_t spu_get_ram_bytes(void);
static void c730_vblank(void) {
    if (!s730_hold) return;
    s730_hold--;
    if (s730_hold == 170u || s730_hold == 60u) {      /* r2: the reverb work area the garage's music left (frozen echo loop) */
        uint32_t mb = (spu_read(0x1F801DA2u) & 0xFFFFu) * 8u, n = spu_get_ram_bytes();
        uint8_t* ram = spu_get_ram_ptr();
        int any = 0;
        if (ram && mb >= 0x1000u && mb < n) { for (uint32_t a = mb; a < n; a++) if (ram[a]) { any = 1; ram[a] = 0; } }
        if (any) { fprintf(stdout, "driver.chicago: C730 flat: reverb work area 0x%05X..0x%05X cleared (SPU control %04X)\n", (unsigned)mb, (unsigned)n, (unsigned)(spu_read(0x1F801DAAu) & 0xFFFFu)); fflush(stdout); }
    }
    for (int i = 0; i < 8; i++) {
        uint32_t now = spu_read(s730_reg[i]) & 0xFFFFu;
        if (now == s730_v[i]) continue;
        spu_write(s730_reg[i], s730_v[i]);
        fprintf(stdout, "driver.chicago: C730 flat SPU mix word %08X back %04X (garage left %04X)\n", (unsigned)s730_reg[i], (unsigned)s730_v[i], (unsigned)now);
        fflush(stdout);
    }
}
/* post-physics (each game frame): car, camera, pad */
static void c726n_end(void);                          /* #274 C726 NEIGH (c726_neigh.c) */
static void c701g_back(void) {                      /* back at the answerphone (FUN_8006EEC4 reloads FRONTEND, no ReInitFrontend) */
    s_c701g_live = 0; c701g_track(0);
    c701g_cave(0);                                    /* #259: the checklist call back (IVIEW reloads with the next level) */
    c701g_hud(0);                                     /* #257: the Interview overlay's words as they were */
    c726n_end();                                      /* #274: IVIEW's page / CLUT table words as they were */
    s_c701g_hold = 0; s_c701g_swapped = 0;
    s_c701g_reopen = 2; s_c701g_reopen_wait = 0;      /* #257: straight on to the answerphone (V4.11) */
    psx_mod_write_word(0x80096854u, 0u);
    s_c701_live_m = 0;
    c701_pack_sync(s_c701_code >= 13 ? c701_beta_idx(s_c701_code) : -1, s_c701_map);
    if (c730_on() && s730_have) s730_hold = 180u;     /* C730 (#275): the flat's CD volume back */
    fprintf(stdout, "driver.chicago: C701G back at the answerphone (choice code %d)\n", s_c701_code);
}
/* C726 (Infrastructure #271, 29.11., user probe 65: 'car engine noises playing which isn't right'): the held car 0 runs
 * Driver 1's player engine (FUN_8004CF50 voices 0 / 1). V4.11's garage was a FRONTEND scene (no car simulation, only its
 * MV3 music) -> CHI_C726=1 (runtime, default OFF): while the garage level runs, the two engine volume words take C204's
 * 'shut up' form (addiu a3, zero, -10000; Driver 2 MakeTheCarShutUp), put back on every other game frame. Guest code words
 * (PS1-native as C204's). */
static int c726_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C726"); v = e && *e == '1'; } return v; }
static void c726_mute(int on) {
    static const uint32_t a[2] = { 0x8004D05Cu, 0x8004D080u }, o[2] = { 0x24E7D120u, 0x24E7F830u };
    static int muted;
    if (!c726_on() || on == muted) return;
    for (int k = 0; k < 2; k++) {
        uint32_t w = psx_mod_read_word(a[k]), want = on ? 0x2407D8F0u : o[k], from = on ? o[k] : 0x2407D8F0u;
        if (w == from) psx_mod_write_code_word(a[k], want);
    }
    muted = on;
    fprintf(stdout, "driver.chicago: C726 garage engine sound %s\n", on ? "off" : "back");
}
int chi_c726_garage_mute(void) { return c726_on() && s_c701g_live && c701g_in_level(); }   /* C204's engine words (c204_plugin.c) */
#include "c726_neigh.c"                               /* #274 C726 NEIGH: 4 resident pool cars (CHI_C726_NEIGH, default off) */
static void c701_garage_frame(void) {
    c726_mute(s_c701g_live && c701g_in_level());
    if (!s_c701g_live || !c701g_in_level()) return;
    static uint32_t last_fc;                          /* the hook can run more than once per game frame: step once per frame */
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int step = fc != last_fc; last_fc = fc;
    if (step) s_c701g_frames++;
    { static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C701_LOG"); lg = e && *e == '1'; }
      if (lg && (s_c701g_frames % 20) == 1)            /* test log: what the frame's camera words held before our write */
          fprintf(stdout, "driver.chicago: C701G f%d mode %u track %u fixidx %d cam %d %d %d yaw %u car %d %d word %08x\n", s_c701g_frames,
                  (unsigned)psx_mod_read_byte(0x80096897u), (unsigned)psx_mod_read_byte(0x80097658u), (int)psx_mod_read_word(0x80096890u),
                  (int)psx_mod_read_word(C701G_CAMPOS), (int)psx_mod_read_word(C701G_CAMPOS + 4u), (int)psx_mod_read_word(C701G_CAMPOS + 8u),
                  (unsigned)psx_mod_read_half(C701G_CAMANG + 2u), (int)psx_mod_read_word(C701G_CAR0 + 0x18u),
                  (int)psx_mod_read_word(C701G_CAR0 + 0x20u), (unsigned)psx_mod_read_word(C701G_TRACK)); }
    if (!s_c701g_seen) {                              /* first garage frame: the Interview's own run is not wanted */
        s_c701g_seen = 1;
        psx_mod_write_word(0x80096854u, 0u);          /* Interview flag back to 0 (it only chose IVIEW.LEV for the load) */
        fprintf(stdout, "driver.chicago: C701G garage running\n");
    }
    { uint32_t fl = psx_mod_read_word(0x800C71A0u);   /* the mission block's timer stops counting (no Interview countdown) */
      if (fl & 8u) psx_mod_write_word(0x800C71A0u, fl & ~8u); }
    c701g_hud(1);                                     /* #257: no stopwatch / checklist (the beta garage: cars + arrows) */
    uint32_t pad = psx_mod_read_half(0x8009752Cu), edge = step ? pad & ~s_c701g_pad_prev : 0u;
    if (step) s_c701g_pad_prev = pad;
    if (s_c701g_frames < 8) edge = 0;                 /* the accept press is still held */
    if (!s_c701g_exit && step) {
        if (s_c701g_glide) {
            s_c701g_t += 2;
            if (s_c701g_t >= 100) {
                s_c701g_t = 0;
                s_c701g_k += s_c701g_dir ? -1 : 1;
                int dest = s_c701g_dir ? s_c701g_stop - 1 : s_c701g_stop + 1;
                int land = s_c701g_dir ? s_c701g_k - 1 : s_c701g_k + 1;   /* the key the next segment would start from */
                if (land == c701g_stop_key(dest)) {
                    s_c701g_glide = 0; s_c701g_stop = dest;
                    if (!s_c701g_swapped && !c726n_active()) {   /* #259: never off-screen in this glide: swap on landing */
                        fprintf(stdout, "driver.chicago: C701G late swap at stop %d (old car never left the picture)\n", dest);
                        c701g_swap(dest); s_c701g_swapped_now = 1;
                    }
                    s_c701g_swapped = 0; s_c701g_hold = dest;
                }
            }
        } else if (edge & 0x10u) c701g_leave(0);                       /* TRIANGLE */
        else if (edge & 0x40u) c701g_leave(1);                         /* X */
        else if ((edge & 0x8000u) && s_c701g_stop + 1 < s_c701g_n) {   /* LEFT: towards the next slot (the beta's stop order) */
            s_c701g_glide = 1; s_c701g_dir = 0; s_c701g_t = 0; s_c701g_k = c701g_stop_key(s_c701g_stop) - 1; s_c701g_swapped = 0;
        } else if ((edge & 0x2000u) && s_c701g_stop > 0) {             /* RIGHT */
            s_c701g_glide = 1; s_c701g_dir = 1; s_c701g_t = 0; s_c701g_k = c701g_stop_key(s_c701g_stop) + 1; s_c701g_swapped = 0;
        }
    }
    int32_t cam[5]; c701g_camera(cam);
    if (s_c701g_glide && !s_c701g_swapped && step && !c726n_active()) {   /* #259: the departing car has left the picture -> the next stop's car */
        double off = c701g_off_axis(s_c701g_hold, cam);
        int dest = s_c701g_dir ? s_c701g_stop - 1 : s_c701g_stop + 1;
        static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C701_LOG"); lg = e && *e == '1'; }
        if (lg) fprintf(stdout, "driver.chicago: C701G glide f%d fc %u k %d t %d: slot %d off-axis %.1f, slot %d %.1f\n", s_c701g_frames,
                        (unsigned)psx_mod_read_word(0x800970D8u), s_c701g_k, s_c701g_t, s_c701g_hold, off, dest, c701g_off_axis(dest, cam));
        if (off > C701G_HALF_FOV) {
            fprintf(stdout, "driver.chicago: C701G swap mid-glide (f%d fc %u, slot %d %.1f deg off-axis, slot %d %.1f)\n", s_c701g_frames,
                    (unsigned)psx_mod_read_word(0x800970D8u), s_c701g_hold, off, dest, c701g_off_axis(dest, cam));
            s_c701g_swapped = 1; s_c701g_swapped_now = 1;
            c701g_swap(dest);
        }
    }
    if (s_c701g_arm && step && s_c701g_cave_p && !s_c701g_swapped_now) {   /* one game frame after the swap: the cave may run */
        s_c701g_arm = 0; psx_mod_write_word(s_c701g_cave_p, 1u);
    }
    s_c701g_swapped_now = 0;
    {   /* C729R (#275, user probe 67 'garage glide not correct'; CHI_C729R=1, runtime, default OFF): the held car 0 still gets
         * Driver 1's player controls, so the LEFT / RIGHT press that starts a glide steers it (car +0xF4 past +-200 at standstill)
         * and PlayerCarFX 0x8003B994 lights its turn indicator (AddIndicatorLight; brake / reverse light on a thrust sign change)
         * for 1-3 frames (measured: red lamp at fc 84 / 87 / 95 of the first glide, with C715 / C678 / C500 off too). ON: car 0's
         * thrust / steering words are zero after physics, every garage frame (a parked show car). Guest data words (PS1-native). */
        static int c729r = -1; if (c729r < 0) { const char* e = getenv("CHI_C729R"); c729r = e && *e == '1'; }
        if (c729r) { psx_mod_write_word(C701G_CAR0 + 0xF0u, 0u); psx_mod_write_word(C701G_CAR0 + 0xF4u, 0u); }
    }
    if (c726n_active()) c726n_frame(step);            /* #274: the 4-car window (reloads off-screen, all 4 cars held) */
    if (!c726n_active()) c701g_hold_car(s_c701g_hold);
    c701g_track(1);
    psx_mod_write_byte(0x80096897u, 5u);
    psx_mod_write_byte(0x80097658u, 0u);
    psx_mod_write_word(C701G_CAMPOS, (uint32_t)cam[0]);
    psx_mod_write_word(C701G_CAMPOS + 4u, (uint32_t)cam[1]);
    psx_mod_write_word(C701G_CAMPOS + 8u, (uint32_t)cam[2]);
    psx_mod_write_half(C701G_CAMANG, (uint16_t)cam[3]);
    psx_mod_write_half(C701G_CAMANG + 2u, (uint16_t)(cam[4] & 4095));
    psx_mod_write_half(C701G_CAMANG + 4u, 0u);
    if (step) s_c701g_pulse += s_c701g_pstep;         /* 0x801CB9C4's pulse */
    if (s_c701g_pulse > 255) { s_c701g_pulse = 255; s_c701g_pstep = -s_c701g_pstep; }
    if (s_c701g_pulse < 0) { s_c701g_pulse = 0; s_c701g_pstep = -s_c701g_pstep; }
}
/* the arrows: Driver 1's frame draw (the ped draw list entry FUN_8005DB30, c204_draw_entry) -> two flat polygons per arrow
 * (LEFTARRO / RIGHTARR's outline: head + stem) at the front of the ordering table, only while not gliding (0x801CB73C) */
static void c701g_tri(uint32_t* pp, uint32_t ot, int x0, int y0, int x1, int y1, int x2, int y2, int b) {
    uint32_t p = *pp;
    uint32_t o = psx_mod_read_word(ot);
    psx_mod_write_word(p, (4u << 24) | (o & 0x00FFFFFFu));
    psx_mod_write_word(p + 4u, 0x20000000u | ((uint32_t)b << 16) | ((uint32_t)b << 8) | (uint32_t)b);
    psx_mod_write_word(p + 8u, ((uint32_t)(y0 & 0xFFFF) << 16) | (uint32_t)(x0 & 0xFFFF));
    psx_mod_write_word(p + 12u, ((uint32_t)(y1 & 0xFFFF) << 16) | (uint32_t)(x1 & 0xFFFF));
    psx_mod_write_word(p + 16u, ((uint32_t)(y2 & 0xFFFF) << 16) | (uint32_t)(x2 & 0xFFFF));
    psx_mod_write_word(ot, (o & 0xFF000000u) | (p & 0x00FFFFFFu));
    *pp = p + 20u;
}
static void c701g_arrow(uint32_t* pp, uint32_t ot, int cx, int cy, int dir, int b) {   /* dir -1 = left, 1 = right */
    int h = 9, sw = 7, st = 4;                        /* head half-height / length, stem length / half-height (LEFTARRO ~ 24 x 18) */
    c701g_tri(pp, ot, cx + dir * 9, cy, cx + dir * (9 - sw - 2), cy - h, cx + dir * (9 - sw - 2), cy + h, b);
    int sx0 = cx + dir * (9 - sw - 2), sx1 = cx - dir * 9;
    c701g_tri(pp, ot, sx0, cy - st, sx1, cy - st, sx0, cy + st, b);
    c701g_tri(pp, ot, sx1, cy - st, sx1, cy + st, sx0, cy + st, b);
}
void chi_c701_garage_draw(void) {
    if (!c701g_in_level() || s_c701g_glide || s_c701g_exit) return;
    { static uint32_t last = 0xFFFFFFFFu; uint32_t fc = psx_mod_read_word(0x800970D8u);   /* #257: once per game frame */
      if (fc == last) return;
      last = fc; }
    uint32_t db = psx_mod_read_word(0x80097530u);
    if ((db & 0x1FFFFFFFu) < 0x10000u || (db & 0x1FFFFFFFu) > 0x1FFFF0u) return;   /* #257: KUSEG pointers too */
    db = 0x80000000u | (db & 0x1FFFFFu);
    uint32_t pp = psx_mod_read_word(db), ot = psx_mod_read_word(db + 4u), seg = pp & 0xE0000000u;   /* the game's own pointer form */
    { static int lg = -1, n; if (lg < 0) { const char* e = getenv("CHI_C701_LOG"); lg = e && *e == '1'; }
      if (lg && n++ < 3) fprintf(stdout, "driver.chicago: C701G draw db %08x prims %08x ot %08x\n", (unsigned)db, (unsigned)pp, (unsigned)ot); }
    if ((pp & 0x1FFFFFFFu) >= 0x200000u || (ot & 0x1FFFFFFFu) >= 0x200000u || !pp || !ot) return;
    pp = 0x80000000u | (pp & 0x1FFFFFu); ot = 0x80000000u | (ot & 0x1FFFFFu);
    uint32_t w = psx_mod_display_width(), hgt = psx_mod_display_height();
    if (w < 256u || w > 640u) w = 320u;
    if (hgt < 200u || hgt > 512u) hgt = 240u;
    int y = (int)(200u * hgt / 256u), b = s_c701g_pulse;
    uint32_t p0 = pp;
    if (s_c701g_stop + 1 < s_c701g_n) c701g_arrow(&pp, ot, (int)(30u * w / 512u) + 9, y, -1, b);   /* left neighbour */
    if (s_c701g_stop > 0) c701g_arrow(&pp, ot, (int)(452u * w / 512u) + 9, y, 1, b);              /* right neighbour */
    if (pp != p0) psx_mod_write_word(db, seg | (pp & 0x1FFFFFFFu));
    { static int told; if (!told++) fprintf(stdout, "driver.chicago: C701G arrows drawn (prims %08x ot %08x, %u x %u)\n", (unsigned)p0, (unsigned)ot, (unsigned)w, (unsigned)hgt); }
}
