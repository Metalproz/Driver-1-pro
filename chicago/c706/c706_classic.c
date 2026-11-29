/* C706 classic missions (Infrastructure #256, 27.11.; user 27.11.: with Mods 'Beta content' > 'Enable beta skies' on, the
 * beta skies REPLACE the retail ones everywhere, so the classic missions too, not only Take a Ride). Included by
 * driver_chicago.c after the C174 sky map (s_skm_sky / s_skm_alt) and wx_apply.
 *
 * Driver 1 picks the sky in LoadSky 0x8004ED34 from city_index 0x80096834 and the parsed mission flags: Miami (0) base 4,
 * New York (5) base 7; without dawn 0x800977A8 / dusk 0x800977A4: rain 0x80096AA8 or snow 0x80096AA9 -> + 2, else night
 * 0x80096850 -> + 1. The beta replacements are the C706 rows of the package's sky map (#254, row byte 3 = the retail sky
 * + 1): New York Day -> V4.11 NEWYORK (retail 7), Miami Snow (day) -> RAINSKY (retail 6), Miami Rain (night) -> Euro
 * Demo 43's NRAINSKY (Q81; retail 6). So a classic level whose own sky is 7 (New York by day) gets V4.11 NEWYORK and one
 * whose own sky is 6 (Miami rain / snow) gets RAINSKY by day, NRAINSKY at night.
 * How: C174's SKYO word (0x800937E4, read by LoadSky's SKYCV cave: != 0 -> that sky) is set from the parsed flags. A
 * level start's mission parse (wx_apply's hook) arms it when wx_apply left SKYO at 0 (not a Take a Ride weather row); the
 * vblanks after the parse (the parse runs before the level load; LoadSky comes after several CD-wait vblanks, the same
 * window C63 relies on) recompute it from the words LoadSky reads, so the choice is exactly LoadSky's own, then remapped:
 * the same mission always gets the same sky (replays exact; the sky is draw-only). Mods toggle off / no disc / a
 * package without the C706 rows: SKYO stays 0 = Driver 1's sky.
 * No exe change (the brief expected a SKYCV remap; every refscan-dead cave near it is in use, and the plugin path gives
 * the same choice). PS1-native (M8 note): host-only like the whole C174 sky map; the guest version = the remap table in
 * SKYCV (needs ~16 dead words within branch range). Runtime switch CHI_C706_CLASSIC=1 (run_env), default OFF. */
static int c706c_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C706_CLASSIC"); v = e && *e == '1'; }
    return v;
}
static int s_c706c_armed;                         /* 1 between a classic level start's parse and the next parse */
static int c706c_beta_sky(void) {                 /* the beta sky for this level, or -1 */
    if (s_skm_state != 1) return -1;
    uint32_t city = psx_mod_read_word(0x80096834u);
    if (psx_mod_read_word(0x800977A8u) || psx_mod_read_word(0x800977A4u)) return -1;   /* dawn / dusk: own base sky */
    int wet = psx_mod_read_byte(0x80096AA8u) || psx_mod_read_byte(0x80096AA9u);
    int night = psx_mod_read_word(0x80096850u) != 0u;
    if (city == 5u && !wet && !night && s_skm_alt[4][WX_DAY] == 8u && s_skm_sky[4][WX_DAY])
        return s_skm_sky[4][WX_DAY] - 1;                                   /* retail 7 -> V4.11 NEWYORK */
    if (city == 0u && wet) {
        int w = night ? WX_RAIN : WX_SNOW;                                 /* night rain -> Q81, day rain / snow -> RAINSKY */
        if (s_skm_alt[0][w] == 7u && s_skm_sky[0][w]) return s_skm_sky[0][w] - 1;
    }
    return -1;
}
/* mission parse hook, right after wx_apply (s0 = the parsed mission word) */
static void c706c_parse(void) {
    s_c706c_armed = c706c_on() && psx_mod_read_word(C174_SKYO) == 0u;
}
static void c706c_vblank(void) {
    if (!s_c706c_armed) return;
    int sky = chi_beta_on("beta-skies") ? c706c_beta_sky() : -1;
    uint32_t want = sky >= 0 ? 0x100u | (uint32_t)sky : 0u;
    if (psx_mod_read_word(C174_SKYO) != want) {
        psx_mod_write_word(C174_SKYO, want);
        if (want) fprintf(stdout, "driver.chicago: C706 classic level (city %u): beta sky %d\n",
                          (unsigned)psx_mod_read_word(0x80096834u), sky);
    }
}
