/* C718 (Infrastructure #266, 28.11., user probe 62: 'when a Driver 1 car changes gear the car visibly reacts; Driver 2 cars don't').
 * Included by driver_chicago.c right before chicago/c692/c692_snd.c (uses chicago_active / pack_active / pack_game / d1pack_now).
 *
 * The visible shift motion is physics, the same in both games: ControlCarRevs (D1 0x8004C72C, called by StepCars 0x8001D648
 * after every StepOneCar; REDRIVER2 gamesnd.c ControlCarRevs) sets changingGear (+0x185) while the revs fall by more than
 * maxrevdrop (1440) a frame = a gear change; the next frame's pad handler (D1 0x8001FF24 at 0x80020430, REDRIVER2 handling.c
 * ProcessCarPad 'if (cp->hndType == 0 && cp->hd.changingGear) cp->thrust = 1') cuts the player's thrust to 1 for those frames
 * (5-7 frames per shift): the car surges back against the chase camera, pitches, then squats as the thrust returns.
 * Our Driver 2 cars run that same code, but with Driver 1's gear table 0x8008A9B4 (shift at ws >> 11 = 245 / 390 / 540; Driver 2's
 * geard[0] x 1.32 (our map scale) = 215 / 343 / 475). With C692 (#243) their SOUND shifts on Driver 2's table (shadow model), so the
 * audible shifts and the physics thrust cuts fall apart (~1 s apart in 1st -> 2nd; coasting downshifts are heard but never felt),
 * and a Driver 2 car that tops out below ws 540 (Miami) never gets its 3rd -> 4th cut at all.
 * Fix (CHI_C718=1, runtime, default OFF): for the player's car when it is a Driver 2 car (C692's rule: Driver 2 maps unless a Driver 1
 * pack drives; Driver 1 maps with a Driver 2 pack), the step's ControlCarRevs result for car 0 is recomputed with Driver 2's player
 * gear table (REDRIVER2 gamesnd.c geard[0], wheel speeds x 1.32 and ratios / 1.32 = Driver 2's revs at the same speed) and written
 * back (revs +0x180, +0x182, gear +0x184, changingGear +0x185), so the pad handler's own thrust cut (= Driver 2's ProcessCarPad rule)
 * comes at Driver 2's shift points, downshifts included. Hooks: GlobalTimeStep entry 0x8001BAC0 (car 0's pre-step revs / +0x182 /
 * gear) and FUN_8004C15C entry (called right after GlobalTimeStep: the recompute), both called from C129 hooks at those addresses (C270: one hook per address). With C692 on, the sound shadow takes gear / revs
 * from the car, so the heard shift and the felt one are the same frame. Driver 1 cars and all AI cars keep Driver 1's table.
 * Deterministic (car state + pack only): replays stay exact. Test aid CHI_C718_CHECK=1 (switch off): the same recompute with the
 * table in RAM, compared with the game's own result every frame (log 'C718 check'), = proof the emulation is ControlCarRevs.
 * M8: host-only now. PS1 path: GetEngineRevs' table base (read at 0x8004C678) from a per-car word (player + D2 pack ->
 * an 80-byte Driver 2 table in dead space), ~6 words of guest code, no host hook. */
static int c718_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C718"); v = e && *e == '1'; } return v; }
static int c718_chk(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C718_CHECK"); v = e && *e == '1'; } return v; }
/* REDRIVER2 gamesnd.c geard[0] {lowidl_ws, low_ws, hi_ws, ratio_ac, ratio_id} = (0,0,163,144,135) (86,133,260,90,85) (186,233,360,60,57)
 * (286,326,9999,48,45) in Driver 1 wheel-speed units (x 1.32) with the ratios / 1.32 (same revs at the same speed) */
static const int32_t k_c718_d2[20] = { 0, 0, 215, 109, 102,   114, 176, 343, 68, 64,   246, 308, 475, 45, 43,   378, 430, 9999, 36, 34 };
static struct { int live; uint16_t revs, x182; uint8_t gear; uint32_t n, bad; } s718;
#define C718_CAR 0x8009B0A4u
/* the player's car is a Driver 2 car (C692 / C242's rule); a taken car (C204) in a Driver 2 map is a Driver 2 car */
static int c718_d2car(void) {
    if (chicago_active()) return !(pack_active() && pack_game() == 1 && chi_c204_player_model() == 0);
    return d1pack_now() && pack_game() == 2 && chi_c204_player_model() == 0;
}
static int c718_applies(void) { return c718_on() && psx_mod_game_started() && c718_d2car(); }
/* Driver 1 GetEngineRevs 0x8004C610 with table t (20 words), gear in / out */
static uint32_t c718_engine_revs(const int32_t* t, uint8_t* gear) {
    int32_t ws = fr32(C718_CAR + 0x104u), acc = fr32(C718_CAR + 0xF0u), g, last;
    if (ws < 1) {
        int32_t n = -ws; if (n < 0) n += 0x7FF;
        ws = n >> 11; last = 0; *gear = 0;
    } else {
        ws >>= 11;
        g = *gear; if (g > 3) g = 3;
        int k = g;
        for (;;) {
            int32_t lws = acc < 1 ? t[5 * k] : t[5 * k + 1];
            last = g;
            if (ws < lws) { k--; last = g - 1; }
            if (k >= 0 && k < 4 && t[5 * k + 2] < ws) { k++; last++; }
            if (g == last) break;
            g = last;
        }
        if (last < 0) last = 0;
        if (last > 3) last = 3;
        *gear = (uint8_t)last;
    }
    return (uint32_t)(t[5 * last + (acc == 0 ? 4 : 3)] * ws) & 0xFFFFu;
}
/* Driver 1 ControlCarRevs 0x8004C72C for car 0 from its pre-step revs / +0x182 / gear; out: revs, +0x182, gear, changingGear */
static void c718_revs(const int32_t* t, uint16_t* revs, uint16_t* x182, uint8_t* gear, uint8_t* cg) {
    uint32_t car = C718_CAR;
    int32_t acc = fr32(car + 0xF0u);
    uint32_t s1 = s718.revs, d;
    *gear = s718.gear; *cg = 0;
    int32_t c7004 = fr32(0x800C7004u), g6858 = fr32(0x80096858u);
    int a = (psx_mod_read_byte(car) != 0x17u || fr32(0x800967F4u) == 0x16) && c7004 != 0x7F && (uint32_t)(c7004 - 0xAA) >= 10u && g6858 == 0;
    if (fr32(car + 0x100u) == 0 && (a || g6858 != 0 || psx_mod_read_byte(car + 0x7Cu) || psx_mod_read_byte(car + 0x84u)))
        d = c718_engine_revs(t, gear);
    else {
        d = 0x4E20u; *gear = 0;
        if (s1 < 0x1F40u) s1 = 0x1F40u;
    }
    uint32_t a1 = s1 & 0xFFFFu, out = d;
    if (fr32(0x80096C68u) < (int32_t)(a1 - (d & 0xFFFFu))) {
        acc = 0; *cg = 1;
        out = s1 - psx_mod_read_half(0x80096C68u);
        d = out & 0xFFFFu;
    }
    if (fr32(0x80096C6Cu) < (int32_t)((d & 0xFFFFu) - a1)) out = s1 + psx_mod_read_half(0x80096C6Cu);
    *revs = (uint16_t)out;
    int16_t v = (int16_t)s718.x182;
    if (acc == 0 && fr32(car + 0x108u) < 0x1F) {
        v = (int16_t)(v + 200);
        if (v > 10000) v = 10000;
    } else {
        int32_t floor = acc == 0 ? fr32(0x80096C64u) : 0;
        v = (int16_t)(uint16_t)(s718.x182 - psx_mod_read_half(0x80096C60u));
        if (v < floor) v = (int16_t)floor;
    }
    *x182 = (uint16_t)v;
}
/* GlobalTimeStep entry: car 0's state before StepCars */
static void c718_pre_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    s718.live = 0;
    if (!(c718_chk() ? psx_mod_game_started() : c718_applies())) return;
    s718.revs = psx_mod_read_half(C718_CAR + 0x180u); s718.x182 = psx_mod_read_half(C718_CAR + 0x182u);
    s718.gear = psx_mod_read_byte(C718_CAR + 0x184u); s718.live = 1;
}
/* FUN_8004C15C entry (right after GlobalTimeStep): car 0's ControlCarRevs again with Driver 2's table */
static void c718_post_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (!s718.live) return;
    s718.live = 0;
    uint32_t n = psx_mod_read_word(0x80097030u), in = 0;        /* num_active_cars (gp + 0x8C0), active_car_list 0x8009AC48 */
    for (uint32_t k = 0; k < n && k < 32u; k++) if ((psx_mod_read_word(0x8009AC48u + 4u * k) & 0x1FFFFFFFu) == 0x0009B0A4u) { in = 1; break; }
    if (!in) return;
    uint16_t revs, x182; uint8_t gear, cg;
    if (c718_chk()) {
        int32_t t[20];
        for (int k = 0; k < 20; k++) t[k] = fr32(0x8008A9B4u + 4u * (uint32_t)k);
        c718_revs(t, &revs, &x182, &gear, &cg);
        uint16_t r0 = psx_mod_read_half(C718_CAR + 0x180u), x0 = psx_mod_read_half(C718_CAR + 0x182u);
        uint8_t g0 = psx_mod_read_byte(C718_CAR + 0x184u), c0 = psx_mod_read_byte(C718_CAR + 0x185u);
        s718.n++;
        if (r0 != revs || x0 != x182 || g0 != gear || c0 != cg) {
            if (s718.bad++ < 40u)
                fprintf(stdout, "driver.chicago: C718 check MISMATCH f%u game %u/%d/%u/%u emu %u/%d/%u/%u\n", (unsigned)psx_mod_read_word(0x800970D8u),
                        r0, (int16_t)x0, g0, c0, revs, (int16_t)x182, gear, cg);
        }
        if ((s718.n & 255u) == 0u) fprintf(stdout, "driver.chicago: C718 check %u frames, %u mismatches\n", (unsigned)s718.n, (unsigned)s718.bad);
        return;
    }
    c718_revs(k_c718_d2, &revs, &x182, &gear, &cg);
    psx_mod_write_half(C718_CAR + 0x180u, revs); psx_mod_write_half(C718_CAR + 0x182u, x182);
    psx_mod_write_byte(C718_CAR + 0x184u, gear); psx_mod_write_byte(C718_CAR + 0x185u, cg);
}
/* C692's shadow follows the car's (now Driver 2) gear / revs: heard shift = felt shift */
static int c718_follow(uint32_t car, int* gear, int16_t* revs) {
    if (car != C718_CAR || !c718_applies()) return 0;
    *gear = psx_mod_read_byte(car + 0x184u); *revs = (int16_t)psx_mod_read_half(car + 0x180u);
    return 1;
}
