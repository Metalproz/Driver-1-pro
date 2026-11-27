/* C695 (Infrastructure #245, 26.11., user): "the player may turn any cheat on and it stays on when starting a mission (Driver 1 and
 * Driver 2 story missions, Select Mission too); during the main-menu attract demos no cheat is active, but the selection stays
 * saved, so after the demo (idle) the cheats are still selected." Included by driver_chicago.c right after c265_vblank (needs
 * C265's word list / s_c265_cheats_up, C642's MIRROR word, C215's s_c215_left, c5_sw). Runtime CHI_C695, default OFF (=1 on).
 *
 * The SELECTION = the player's 16 cheat words (Driver 1's 7 + INFM / NGHT / SPD2 (every bit: SUPER / ULTRA SPEED, #191 / #204 /
 * #207 / #225 / #238 cheats incl. WIDE VIEW / GTA VIEW) / HELL / LOW POLY / NOCLIP / PPM / DMGX + C642 MIRROR), held host-side:
 *   - taken when the Cheats screen is left (c695_commit, the true values just written) and, like C265, from values that read the
 *     same on two vblanks while the frontend runs (no game since the last return, no demo, not the Cheats screen, not right
 *     after a restore);
 *   - written back on every way back to the menus (C215's 'frontend left' flag 1 -> 0: pause / game-over Quit, mission end, a
 *     saved replay, Driving Games, the D2 story's 'next mission in another city') and when a demo ends (button press or its
 *     end): what a saved replay unpacked from its header (Driver 1 load block 0x80024868 + C190UN + the host header syncs) is
 *     undone in the menu, so the menu shows the player's choice again (Driver 1's Survival / Getaway clears of INVINCIBILITY /
 *     IMMUNITY at 0x80024838.. are already gone: exe C89 stores them into a dummy word);
 *   - at every game start's mission parse (c695_parse, s0 = the mission word, before the level loads): a live game (no replay
 *     flag, not the attract demo) gets the selection if a word differs (with the replay header bits of those words, so a saved
 *     replay of that game carries them); an attract demo gets every one of the 16 words 0 (Driver 1's demo branch 0x80024CF8 +
 *     C190DM clear all but C642's MIRROR, which C642 clears only at its next vblank) so every demo starts from the same cheat
 *     state wherever the menu stood.
 * Driver 1's high-score rule stays (end screen 0x8006C964: any of REAR WHEEL / MINIS / STILTS / LOW GRAVITY + exe c88's words =
 * no record); story progress is saved with cheats on as in Driver 1 (no cheat test in its mission-end / save path).
 * Test aid CHI_C695_LOG=1: one line per parse / restore with all 16 words. PS1 path (M8): host-only (a guest copy of the 16 words
 * in the Cheats-screen exit + 3 guest stores at the parse / ReInitFrontend would do the same). */
static int c695_on(void) { static int v = -1; return c5_sw("CHI_C695", &v); }
static int c695_log(void) { static int v = -1; return c5_sw("CHI_C695_LOG", &v); }
#define C695_N 16
static const uint32_t s_c695_w[C695_N] = { 0x8009681Cu, 0x80096820u, 0x8009D8DCu, 0x8009D8E0u, 0x8009D8E4u, 0x8009D8E8u,
                                           0x8009D8ECu, 0x800933C4u, 0x800933C8u, 0x800933CCu, 0x8009342Cu, 0x800937D4u,
                                           0x800937D8u, 0x800937F8u, 0x80093990u, 0x8009D8F0u };   /* = C265's 15 + C642 MIRROR */
static uint32_t s_c695_sel[C695_N];
static int s_c695_have, s_c695_settle;
static void c695_read(uint32_t* w) { for (int i = 0; i < C695_N; i++) w[i] = psx_mod_read_word(s_c695_w[i]); }
static void c695_line(const char* what, const uint32_t* w) {
    char b[240]; int n = 0;
    for (int i = 0; i < C695_N; i++) n += snprintf(b + n, sizeof b - (size_t)n, " %X", (unsigned)w[i]);
    fprintf(stdout, "driver.chicago: C695 %s:%s (mode %#x mission %#x)\n", what, b, (unsigned)psx_mod_read_word(0x800967F4u),
            (unsigned)psx_mod_read_word(0x80096808u));
    fflush(stdout);
}
/* the Cheats screen was left: its true values are the selection */
static void c695_commit(void) {
    if (!c695_on()) return;
    c695_read(s_c695_sel); s_c695_have = 1; s_c695_settle = 0;
    if (c695_log()) c695_line("selection (Cheats screen left)", s_c695_sel);
}
/* the selection back into the words; returns the number of words written */
static int c695_put(const char* why) {
    if (!s_c695_have) return 0;
    uint32_t now[C695_N]; int n = 0;
    c695_read(now);
    for (int i = 0; i < C695_N; i++) if (now[i] != s_c695_sel[i]) { psx_mod_write_word(s_c695_w[i], s_c695_sel[i]); n++; }
    if (n || c695_log()) {
        char b[96]; snprintf(b, sizeof b, "%s: %d word(s) back to the selection, was", why, n);
        c695_line(b, now);
    }
    return n;
}
/* replay header bits of the words that C190PK packs at the game-run entry 0x80024F1C, i.e. BEFORE this parse (exe_patches
 * C190_CHEATS): hdr word, bit, cheat word, mask. Driver 1's own bits (0x80097644 bits 0-3, 0x80097640 bits 30 / 31 = INV / IMM) are
 * packed by its memory-card packer when a replay is saved (from the words then); the host syncs (#191 bits 21-24, #204 25-30,
 * #215 31) follow the words on their own. */
static const uint32_t s_c695_hdr[][4] = {
    { 0x80097644u, 4, 0x8009D8E8u, 1u }, { 0x80097644u, 5, 0x800933C4u, 0x20u }, { 0x80097644u, 6, 0x800933C8u, 1u },
    { 0x80097644u, 7, 0x800933CCu, 1u }, { 0x80097644u, 8, 0x800933C4u, 0x100u }, { 0x80097644u, 9, 0x8009342Cu, 1u },
    { 0x80097644u, 10, 0x800937D8u, 1u }, { 0x80097644u, 11, 0x800937F8u, 0x10u }, { 0x80097644u, 16, 0x800937D4u, 1u },
    { 0x80097644u, 17, 0x800937F8u, 0x20u }, { 0x80097644u, 18, 0x800933CCu, 2u }, { 0x80097644u, 19, 0x80093990u, 1u },
    { 0x80097644u, 20, 0x80093990u, 2u } };
static void c695_hdr(void) {
    for (unsigned i = 0; i < sizeof s_c695_hdr / sizeof s_c695_hdr[0]; i++) {
        uint32_t h = psx_mod_read_word(s_c695_hdr[i][0]), b = 1u << s_c695_hdr[i][1];
        uint32_t on = (psx_mod_read_word(s_c695_hdr[i][2]) & s_c695_hdr[i][3]) != 0u;
        uint32_t nh = on ? (h | b) : (h & ~b);
        if (nh != h) psx_mod_write_word(s_c695_hdr[i][0], nh);
    }
}
/* the mission parse of a game / replay start (s0 = the mission word; in-game script parses have another s0) */
static void c695_parse(uint32_t s0) {
    if (!c695_on()) return;
    if (psx_mod_read_word(0x80096844u) == 1u) {          /* attract demo: every cheat word 0 (the selection stays host-side; any
                                                          * parse of the demo: C309 / C665 may move the mission word) */
        uint32_t now[C695_N]; int n = 0;
        c695_read(now);
        for (int i = 0; i < C695_N; i++) if (now[i]) { psx_mod_write_word(s_c695_w[i], 0u); n++; }
        if (n || c695_log()) c695_line(n ? "attract demo start: cheat words cleared for the demo, were" : "attract demo start: no cheat word on", now);
        return;
    }
    if (s0 != psx_mod_read_word(0x80096808u)) return;    /* an in-game script parse */
    if (psx_mod_read_byte(0x80096899u)) {                /* a replay (Quick Replay / saved): its own cheats */
        if (c695_log()) { uint32_t now[C695_N]; c695_read(now); c695_line("replay start: the replay's cheats", now); }
        return;
    }
    if (c695_put("mission start")) c695_hdr();
}
static void c695_vblank(void) {
    static int last_demo = 0, last_left = 0, prev_ok = 0;
    static uint32_t prev[C695_N];
    if (!c695_on() || psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;   /* exe + mod plan in RAM */
    int demo = psx_mod_read_word(0x80096844u) == 1u;
    int left = s_c215_left;
    uint32_t now[C695_N];
    c695_read(now);
    if (!demo && last_demo) {                            /* a demo ended (its end or a button): the selection back */
        c695_put("attract demo ended"); c695_read(now); s_c695_settle = 8; prev_ok = 0;
    } else if (!left && last_left && !demo) {            /* back in the menus from a game / replay */
        c695_put("back in the menus"); c695_read(now); s_c695_settle = 8; prev_ok = 0;
    } else if (!demo && !left && psx_mod_read_word(MENU_MARK) == 0x0172001Au && !s_c265_cheats_up) {
        if (s_c695_settle > 0) s_c695_settle--;
        else if (prev_ok && !memcmp(now, prev, sizeof now)) {
            if (!s_c695_have || memcmp(now, s_c695_sel, sizeof now)) {
                memcpy(s_c695_sel, now, sizeof now); s_c695_have = 1;
                if (c695_log()) c695_line("selection (menu)", now);
            }
        }
        prev_ok = 1;
    } else prev_ok = 0;
    memcpy(prev, now, sizeof prev);
    last_demo = demo; last_left = left;
}
