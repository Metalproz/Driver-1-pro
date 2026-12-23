/* C335 (Infrastructure #103, 11.11.; included by driver_chicago.c): Driver 2's cop light bar per city (CHI_C335, default ON since #103's window 11.11., =0 off).
 * Driver 1's light bar FUN_80046000 = Driver 2's Las Vegas style (cosmetic.c AddCopCarLight, GameLevel 2): two sides of 3
 * lights, red one side / blue the other, the x positions cycling through "p`P@@P`p" (= xpos1 48 32 16 0 0 16 32 48 + 64)
 * on odd frames, coplife + 16 per light. Driver 2 draws other cities differently:
 *   Chicago (GameLevel 0): both sides RED, pos fixed at 3 (no cycling: x = policeLight.vx = 64 here), + 16;
 *   Havana / Rio (1 / 3): ONE side, BLUE, x = the car's centre (no offset), coplife + 48.
 * While a Driver 2 city runs, these code words of FUN_80046000 are switched (psx_mod_write_code_word, checked against the
 * expected Driver 1 words first; Driver 1's back in any other level, so Driver 1 cities and classic stay bit-exact):
 *   0x800460B0 andi s0, v0, 7      -> addiu s0, zero, 3      (Chicago / Havana / Rio: pos 3)
 *   0x80046120 addiu s0, s0, 1     -> nop                    (no cycling)
 *   0x800461E0 addiu s0, s0, 1     -> nop
 *   0x80046158 beqz s3, blue       -> nop                    (Chicago: both sides red)
 *   0x80046098 addiu s3, zero, 1   -> addiu s3, zero, 0      (Havana / Rio: one pass = the blue side)
 *   0x800460DC mflo t0             -> addu t0, zero, zero    (Havana / Rio: x 0)
 *   0x80046198 addiu v0, v0, 0x10  -> addiu v0, v0, 0x30     (Havana / Rio: count speed 48)
 * Las Vegas keeps Driver 1's (= Driver 2's) code. Rendering only (coplife is the bar's pulse, read by nothing else).
 * PS1-native: the same words as an exe patch set per city (M8 host-only: the runtime switch). */
static int c335_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C335"); v = !(e && *e == '0'); } return v; }
typedef struct { uint32_t a, orig, chi, hav; } C335W;
static const C335W k_c335[] = {
    { 0x800460B0u, 0x30500007u, 0x24100003u, 0x24100003u },
    { 0x80046120u, 0x26100001u, 0x00000000u, 0x00000000u },
    { 0x800461E0u, 0x26100001u, 0x00000000u, 0x00000000u },
    { 0x80046158u, 0x12600005u, 0x00000000u, 0x12600005u },
    { 0x80046098u, 0x24130001u, 0x24130001u, 0x24130000u },
    { 0x800460DCu, 0x00004012u, 0x00004012u, 0x00004021u },
    { 0x80046198u, 0x24420010u, 0x24420010u, 0x24420030u },
};
static int s_c335_mode = 0, s_c335_bad = 0;     /* 0 Driver 1, 1 Chicago, 2 Havana / Rio */
static void c504_frame(void);                     /* C504 (#176): the player's Driver 1 police pack keeps Driver 1's bar */
static void c335_frame_mode(void);
/* C751 (Infrastructure #277, 29.11., user probe 67 snapshot 153358: Chicago D2 mission 1 start, Tanner on foot, 'a big ground
 * tile renders almost in front of the view'): the near tile routine's piece emitter FUN_80027E08 (called from the near routine
 * 0x800287A4 for every 4 x 4 / C655 2 x 2 piece) draws a piece when the SUM of its 4 corner SZ is non-zero (C344's per-piece
 * slot words 0x80027F08..0x80027F28: OT = sum >> 5). A piece with a corner behind the camera (GTE SZ saturates to 0, its SXY is
 * the mirrored projection) is still drawn; FUN_80028FA4 / FUN_80028AF8 then clip it in SCREEN space against x -128 / 640,
 * which turns the garbage corner into a huge slanted quad (user frame replay, write trace: FT4 (640,426) (640,193) (-128,292)
 * (413,147), writer pc 0x80029434 / ra 0x80028FE4). Driver 2 (REDRIVER2 tile.c drawMesh) only draws a piece whose average
 * SZ > 5 and that faces the camera; its PS1 GTE never hands a behind-camera corner to a 2D guard-band clipper.
 * CHI_C751=1 (runtime, default OFF; Driver 2 cities only): the same 9 words test each corner (skip the piece if any SZ is 0 =
 * at / behind the camera plane), then the sum / OT slot as before (sum 0 -> skip, as before). Driver 1's words in any other
 * level. PS1-native as an exe word group (M8: the same 9 words, no cave). */
static int c751_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C751"); v = e && *e == '1'; } return v; }
static const uint32_t k_c751_old[9] = { 0x00481021u, 0x012A4821u, 0x00491021u, 0x00024142u, 0x104000FDu, 0xAFA80020u, 0u, 0u, 0u };
static const uint32_t k_c751_new[9] = { 0x10400101u, 0x00481021u, 0x110000FFu, 0x00491021u, 0x112000FDu, 0x004A1021u, 0x114000FBu,
                                        0x00024142u, 0xAFA80020u };
static int s_c751_mode = 0, s_c751_bad = 0;
static void c751_frame(void) {
    if (s_c751_bad) return;
    int want = c751_on() && d2_city() >= 0;
    if (want == s_c751_mode) return;
    for (int i = 0; i < 9; i++) {                            /* only Driver 1's / C344's words or ours */
        uint32_t w = psx_mod_read_word(0x80027F08u + 4u * (uint32_t)i);
        if (w != k_c751_old[i] && w != k_c751_new[i]) {
            s_c751_bad = 1;
            fprintf(stdout, "driver.chicago: C751 near piece test: unexpected word %08x at %08x, left alone\n", (unsigned)w, (unsigned)(0x80027F08u + 4u * (uint32_t)i));
            fflush(stdout);
            return;
        }
    }
    for (int i = 0; i < 9; i++) {
        uint32_t w = want ? k_c751_new[i] : k_c751_old[i];
        if (psx_mod_read_word(0x80027F08u + 4u * (uint32_t)i) != w) psx_mod_write_code_word(0x80027F08u + 4u * (uint32_t)i, w);
    }
    s_c751_mode = want;
    fprintf(stdout, "driver.chicago: C751 near tile pieces: %s\n", want ? "a corner at / behind the camera skips the piece (Driver 2 city)" : "Driver 1 / C344 test");
    fflush(stdout);
}
/* C754 (Infrastructure #281, 29.11., user: M4 'Tailing the drop' end cutscene, the gate post over the car): gate word G754 of the
 * exe group c754 (exe_patches.py CHI_C754_EXE=1: Driver 2's per-polygon OT slot for the plain textured object polygons of a
 * model's sorted groups, REDRIVER2 draw.c PlotBuildingModel addPrim(ot + (Z >> 1))). CHI_C754=1 (runtime, default OFF): G754 = 1
 * while a Driver 2 city runs, else 0 (rewritten every vblank: the boot / FMV clear of the zero block wipes it). Without the exe
 * group the word is read by nothing. M8 host-only item: the gate writer (the level load would set it). */
static int c754_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C754"); v = e && *e == '1'; } return v; }
/* C758 (#286 memory checkup): G754 0x800935F0 is SHD[23] corner 0 (C102's 25 x 16 B at 0x80093480). With the exe group
 * CHI_C758_EXE=1 the gate sits elsewhere; CHI_C758=1 (runtime, default OFF) takes its address from TS's first word
 * 'lw at, G754(gp)' (0x80078618), so plugin and exe always agree; any other word = the old place. */
static uint32_t c754_g(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C758"); v = e && *e == '1'; }
    if (v) {
        uint32_t w = psx_mod_read_word(0x80078618u);
        if ((w & 0xFFFF0000u) == 0x8F810000u) return 0x80096770u + (uint32_t)(int32_t)(int16_t)(w & 0xFFFFu);
    }
    return 0x800935F0u;
}
static void c754_frame(void) {
    static int logged = -1;
    uint32_t want = (c754_on() && d2_city() >= 0) ? 1u : 0u;
    uint32_t g754 = c754_g();
    if (psx_mod_read_word(g754) != want) psx_mod_write_word(g754, want);
    if ((int)want != logged) {
        logged = (int)want;
        if (c754_on()) {
            fprintf(stdout, "driver.chicago: C754 plain object polygons: %s\n", want ? "per-polygon OT slot (Driver 2 city)" : "origin slot (Driver 1)");
            fflush(stdout);
        }
    }
}
static void c851_frame(void);                     /* C851 (#361, chicago/c851): a siren special's own siren on channel 4 */
static void c335_frame(void) { c335_frame_mode(); c504_frame(); c751_frame(); c916_frame(); c754_frame(); c851_frame(); }
static void c335_frame_mode(void) {
    if (s_c335_bad) return;
    int city = d2_city(), want = 0;
    if (c335_on() && city >= 0) want = city == 0 ? 1 : (city == 1 || city == 3) ? 2 : 0;
    if (want == s_c335_mode) return;
    const int n = (int)(sizeof k_c335 / sizeof k_c335[0]);
    for (int i = 0; i < n; i++) {                /* the words must be Driver 1's or one of ours (another patch set: leave it) */
        uint32_t w = psx_mod_read_word(k_c335[i].a);
        if (w != k_c335[i].orig && w != k_c335[i].chi && w != k_c335[i].hav) {
            s_c335_bad = 1;
            fprintf(stdout, "driver.chicago: C335 cop light bar: unexpected word %08x at %08x, left alone\n", (unsigned)w, (unsigned)k_c335[i].a);
            fflush(stdout);
            return;
        }
    }
    for (int i = 0; i < n; i++) {
        uint32_t w = want == 1 ? k_c335[i].chi : want == 2 ? k_c335[i].hav : k_c335[i].orig;
        if (psx_mod_read_word(k_c335[i].a) != w) psx_mod_write_code_word(k_c335[i].a, w);
    }
    s_c335_mode = want;
    fprintf(stdout, "driver.chicago: C335 cop light bar: %s\n", want == 1 ? "Chicago (both sides red, fixed)" : want == 2 ? "Havana / Rio (one blue centre bar, speed 48)" : "Driver 1 / Las Vegas");
    fflush(stdout);
}

/* C504 (Infrastructure #176, 18.11., user probe 54 Havana night snapshots 28-36 (173801..174900: the player in Driver 1's police
 * car, light bar = Havana's one blue centre light): 'choosing a Driver 1 police car in a Driver 2 map uses the city police's
 * lights / siren / light positions -> both must be possible, each with its own; the city police must never get Driver 1
 * sirens'; CHI_C504, runtime, default OFF). Driver 2 draws every siren car with its city's AddCopCarLight (cosmetic.c,
 * GameLevel) and plays its city's siren bank: there a Driver 1 car never exists, so its own lights / siren follow Driver 1
 * (beyond Driver 2: the car comes from Driver 1, the user's rule). Ours before: C335 switches FUN_80046000's words per CITY
 * (every bar, the player's too), the R32 / C162 x table 0x8008A8D8 holds the city cop's roof positions, and C137 put the
 * city's Driver 2 siren into bank-0 entry 4, which Driver 1's level start keys on channel 4 (player cop mode, FUN_8004C438)
 * as well as on the AI cops' channels 5 / 6. On (the player's car = a Driver 1 police pack: INFO word 0 = 1 (Driver 1),
 * flags & 1, C157b's COPF set, in a Driver 2 city):
 *   bar: FUN_80025748 draws the player's bar (FUN_80046000(0)) after the world (0x800307FC entry = this frame hook) and
 *        before FUN_8002A084 / the AI cars (FUN_80014A8C: DrawCar then the bar per car): Driver 1's words + Driver 1's x
 *        table "p`P@@P`p" from here until the FUN_8002A084 entry / an AI DrawCar entry (c504_bar_city), then the city's
 *        again: the AI police keep the city style. (The y / z of the player's bar = C157b's COPP, the pack's own roof.)
 *   siren: c137_bank0 keeps Driver 1's entry 4 (address / size / loop / rate) and a copy of its SPU bytes; channel 4 (the
 *        player's siren only, Driver 1 FUN_8004CF50: pitch 0x1000, volume 1000 / -10000 by 0x80097080) is retargeted to
 *        Driver 1's sample while it still holds the city siren and the bytes are intact. Channels 5 / 6 (AI cops) and entry
 *        4 stay the city's siren. Host-only (M8: per-call code words; PS1 path = a guest branch in FUN_80046000 on a0 == 0
 *        + a second bank-0 entry for channel 4). */
static int c504_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C504"); v = e && *e == '1'; } return v; }
static int s_c504_want;                                /* this frame: the player's car is a Driver 1 police pack in a D2 city */
static uint32_t s_c504_ent[4];                         /* Driver 1's bank-0 entry 4 (addr, size, loop, rate) at the fresh bank */
static uint8_t s_c504_spu[8192];                       /* its SPU bytes then */
static int s_c504_have;
static int c504_d1_cop_pack(void) {
    if (!pack_active() || psx_mod_read_word(0x8009683Cu) != 0u) return 0;
    uint32_t n; const uint8_t* c = pack_chunk("INFO", &n);
    return c && n >= 16u && le32(c) == 1u && (le32(c + 12) & 1u);
}
/* 1: Driver 1's words + x table (the player's bar), 0: the city's (C335 mode + R32 / C162 table) */
static void c504_bar_set(int d1) {
    if (d1 == s_c504_d1) return;
    const int n = (int)(sizeof k_c335 / sizeof k_c335[0]);
    if (!s_c335_bad) {
        for (int i = 0; i < n; i++) {
            uint32_t w = d1 ? k_c335[i].orig : s_c335_mode == 1 ? k_c335[i].chi : s_c335_mode == 2 ? k_c335[i].hav : k_c335[i].orig;
            uint32_t cur = psx_mod_read_word(k_c335[i].a);
            if (cur != w && (cur == k_c335[i].orig || cur == k_c335[i].chi || cur == k_c335[i].hav)) psx_mod_write_code_word(k_c335[i].a, w);
        }
    }
    uint32_t xb = (uint32_t)(s_cop_x & 0xFF) * 0x01010101u;
    uint32_t x0 = d1 ? 0x40506070u : xb, x1 = d1 ? 0x70605040u : xb;
    if (!d1 && s_c747_live) { x0 = 0x2D42576Cu; x1 = 0x6C57422Du; }   /* C747 (#277): Driver 2's Las Vegas x table */
    if (psx_mod_read_word(0x8008A8D8u) != x0) psx_mod_write_word(0x8008A8D8u, x0);
    if (psx_mod_read_word(0x8008A8DCu) != x1) psx_mod_write_word(0x8008A8DCu, x1);
    s_c504_d1 = d1;
    static int lg = -1, lgn;
    if (lg < 0) { const char* e = getenv("CHI_C504_LOG"); lg = e && *e == '1'; }
    if (lg && lgn++ < 60) fprintf(stdout, "driver.chicago: C504 f%u bar words -> %s\n", (unsigned)psx_mod_read_word(0x800970D8u), d1 ? "Driver 1 (player)" : "city");
}
static void c504_bar_city(void) { if (s_c504_d1) c504_bar_set(0); }
/* c137_bank0 (a fresh Driver 1 bank 0 in a D2 city, before entry 4 becomes the city siren) */
static void c504_keep_d1_siren(const uint8_t* spu) {
    s_c504_have = 0;
    if (!c504_on() || !spu) return;
    for (uint32_t w = 0; w < 4u; w++) s_c504_ent[w] = psx_mod_read_word(0x800BCA74u + 16u * 4u + 4u * w);
    uint32_t a = s_c504_ent[0], z = s_c504_ent[1];
    if (!a || !z || z > sizeof s_c504_spu || a + z > 0x80000u) return;
    memcpy(s_c504_spu, spu + a, z);
    s_c504_have = 1;
    fprintf(stdout, "driver.chicago: C504 Driver 1 siren kept (entry 4: SPU 0x%05X, %u B, rate %u)\n", (unsigned)a, (unsigned)z, (unsigned)s_c504_ent[3]);
}
static void c504_siren(void) {
    static int told_bad;
    if (!s_c504_want || !s_c504_have || !s_siren_addr || !s_sx_live) return;
    uint32_t base = 0x800BD498u + 0x84u * 4u, cur = psx_mod_read_word(base + 0x1Cu), want = s_c504_ent[0];
    if (cur == want || cur != s_siren_addr) return;          /* already Driver 1's / channel 4 holds something else */
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu || memcmp(spu + want, s_c504_spu, s_c504_ent[1]) != 0) {
        if (!told_bad++) fprintf(stdout, "driver.chicago: C504 Driver 1 siren bytes at SPU 0x%05X were reused: channel 4 keeps the city siren\n", (unsigned)want);
        return;
    }
    uint32_t vmask = psx_mod_read_word(base) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(vmask & (1u << v))) v++;
    if (v >= 24u) return;
    psx_mod_write_word(base + 0x1Cu, want);
    psx_mod_write_word(base + 0x44u, s_c504_ent[3]);
    spu_write(0x1F801C06u + 16u * v, (want >> 3) & 0xFFFFu);
    if (v < 16u) spu_write(0x1F801D88u, 1u << v); else spu_write(0x1F801D8Au, 1u << (v - 16u));
    fprintf(stdout, "driver.chicago: C504 player siren (channel 4, voice %u) -> Driver 1's siren (SPU 0x%05X), city siren stays on the AI cops\n", (unsigned)v, (unsigned)want);
}
static void c504_frame(void) {
    s_c504_want = c504_on() && d2_city() >= 0 && psx_mod_read_word(0x800937DCu) == 1u && c504_d1_cop_pack();
    if (!s_c504_want) { c504_bar_city(); return; }
    c504_bar_set(1);                                           /* the player's bar comes next (FUN_80025748) */
    c504_siren();
}
