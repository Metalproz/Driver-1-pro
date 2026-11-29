/* C705 (Infrastructure #254, 27.11.; user: the main menu alternates the final and the V4.11 beta menu music each time it
 * opens, only with the V4.11 disc present and Mods 'Beta content' > 'Enable beta music' on). Included by driver_chicago.c.
 *
 * Final FRONTEND.BIN plays its menu music with XA_Play 0x8006F5CC(8 = MV, 4 = MV5, 7 = channel) at three sites: 0x801C0B80 /
 * 0x801C0C08 (menu entry) and 0x801C2750 (restart when the track has ended); each site = 'addiu a1, zero, 4; jal
 * 0x8006F5CC; addiu a2, zero, 7'. XA_Play type 8 reads the start LBA from the exe's file table 0x800C784C + 8 x file (MV1..MV5
 * = 0..4, filled by 0x8006F2DC with CdSearchFile; slot 5 = 0x800C7874 has no reference in the exe) and streams file 1,
 * channel a2 from there. V4.11 played MV5 channel 6 (97.6 s); its MV5.XA is served by the package (beta_discs.c705_manifest,
 * when_option beta-music) at the LBA in assets/c705.bin. A beta visit: slot 5 = that LBA and the three sites -> (8, 5, 6);
 * a final visit writes the original immediates back. Visits: boot = 1 (final), then every gInFrontend 0 -> 1 (back from a
 * game; an attract demo's return does not count) counts one more; even visits = beta.
 * PS1-native (M8 note): the stream is a CD file; the host part is the alternation + the 7 word writes per load (a guest
 * version = a FRONTEND init stub with a RAM counter). */
#define C705_TAB5     0x800C7874u
#define C705_JAL      0x0C01BD73u          /* jal 0x8006F5CC */
static const uint32_t c705_sites[3] = { 0x801C0B80u, 0x801C0C08u, 0x801C2750u };
static int s_c705_lba = -1, s_c705_visits;   /* menu visit number (1 = boot) */
static int s_c705_clip_lba[2];                /* #256: c705.bin v2: MV3 (garage music), NC (answerphone clips) LBAs */
static int c705_lba(void) {
    if (s_c705_lba < 0) {
        unsigned char b[20];
        FILE* f = fopen(ASSET_ROOT "c705.bin", "rb");
        s_c705_lba = 0;
        if (f) {
            size_t n = fread(b, 1, 20, f);
            if (n >= 12 && memcmp(b, "C705", 4) == 0 && (b[4] == 1 || b[4] == 2))
                s_c705_lba = (int)(b[8] | (b[9] << 8) | (b[10] << 16) | ((unsigned)b[11] << 24));
            if (n == 20 && memcmp(b, "C705", 4) == 0 && b[4] == 2)
                for (int i = 0; i < 2; i++)
                    s_c705_clip_lba[i] = (int)(b[12 + 4 * i] | (b[13 + 4 * i] << 8) | (b[14 + 4 * i] << 16)
                                               | ((unsigned)b[15 + 4 * i] << 24));
            fclose(f);
        }
    }
    return s_c705_lba;
}
/* #256 play API for the beta garage (C701, #255): the V4.11 clips are served as CD files (beta_discs.c705_manifest) and
 * played by Driver 1's own XA_Play type 8 from the exe's XA file table. chi_c705_clip_slot(clip) writes the clip file's
 * LBA into the free table slot 6 (0x800C787C; refscan: no reference, slot 5 = the menu's beta MV5) and returns 6, or -1
 * when beta music is unavailable (package without CHI_C705, no V4.11 disc, Mods toggle off) - the caller then plays
 * nothing (the original game). Then XA_Play(8, 6, channel):
 *   C705_CLIP_GARAGE (MV3.XA) channel 3 = the garage music (user 27.11.);
 *   C705_CLIP_NC (NC.XA) channel data + 4 = the answerphone message of a flag-8 car row (Euro Demo 44: type 2 = NC
 *   channel data + 4); the final answerphone's Hear plays a kind-8 message entry (0x801D32B0 + 16 x cursor: +8 file,
 *   +0xC channel) with exactly XA_Play(8, file, channel) at 0x801CAD90, so a row entry {.., .., 6, data + 4} with
 *   kind 8 is played by Driver 1's own code (PS1-native). */
#define C705_TAB6 0x800C787Cu
int chi_c705_clip_slot(int clip) {
    if (clip < 0 || clip > 1 || !c705_lba() || !s_c705_clip_lba[clip] || !chi_beta_on("beta-music"))
        return -1;
    psx_mod_write_word(C705_TAB6, (uint32_t)s_c705_clip_lba[clip]);
    return 6;
}
static int c705_site_ok(uint32_t a) {                                /* the FRONTEND menu-music call, original or ours */
    uint32_t a1 = psx_mod_read_word(a), a2 = psx_mod_read_word(a + 8u);
    return psx_mod_read_word(a + 4u) == C705_JAL && (a1 == 0x24050004u || a1 == 0x24050005u)
        && (a2 == 0x24060007u || a2 == 0x24060006u);
}
/* #256: a menu visit = one stay in the menus: FRONTEND resident AND gInFrontend 0x800967C8 = 1 AND no attract demo
 * (C265's demo word 0x80096844 = 1). Boot (the title) = visit 1 (final); each time the menus are left (a game, a
 * movie, an attract demo) the NEXT visit is decided at once, so the sites hold its form from the moment FRONTEND is
 * (re)loaded - before its first menu-music call (#254 counted gInFrontend rises, which boot's own transitions and the
 * demos shifted, and patched only after the call). Safety net: if a visit's first 3 s still play the other menu track
 * (a load that ran its music call before our vblank), the stream is switched through the menu's own restart: the
 * 'playing' flag gp+0x828 := 0 -> 0x801C273C / 0x801C2750 call XA_Play again with the patched immediates. */
static int s_c705_in_menu = -1, s_c705_menu_frames;
static int c705_want_beta(int visit) { return (visit & 1) == 0 && c705_lba() && chi_beta_on("beta-music"); }
static void c705_vblank(void) {
    int sites = 1;
    for (int i = 0; i < 3; i++) if (!c705_site_ok(c705_sites[i])) { sites = 0; break; }
    int in_menu = sites && psx_mod_read_word(0x800967C8u) != 0u && psx_mod_read_word(0x80096844u) != 1u;
    if (s_c705_in_menu < 0) s_c705_visits = 1;                        /* boot: visit 1 = final */
    else if (s_c705_in_menu == 1 && !in_menu && s_c705_menu_frames >= 30)
        s_c705_visits++;                    /* left the menus after a real stay (a quit passes a few in-menu frames) */
    if (in_menu && s_c705_in_menu != 1) s_c705_menu_frames = 0;
    s_c705_in_menu = in_menu;
    if (!sites) return;                                               /* FRONTEND not resident */
    int beta = c705_want_beta(s_c705_visits);
    uint32_t w1 = beta ? 0x24050005u : 0x24050004u, w2 = beta ? 0x24060006u : 0x24060007u;
    if (beta && psx_mod_read_word(C705_TAB5) != (uint32_t)s_c705_lba)
        psx_mod_write_word(C705_TAB5, (uint32_t)s_c705_lba);          /* XA table slot 5 = V4.11 MV5 */
    if (psx_mod_read_word(c705_sites[0]) != w1 || psx_mod_read_word(c705_sites[0] + 8u) != w2) {
        for (int i = 0; i < 3; i++) {
            psx_mod_write_code_word(c705_sites[i], w1);               /* addiu a1, zero, 5 | 4 (table slot) */
            psx_mod_write_code_word(c705_sites[i] + 8u, w2);          /* addiu a2, zero, 6 | 7 (channel) */
        }
        if (beta || s_c705_visits > 1)
            fprintf(stdout, "driver.chicago: C705 menu visit %d: %s menu music\n", s_c705_visits,
                    beta ? "beta (V4.11 MV5 ch 6)" : "final");
    }
    if (!in_menu) return;
    if (s_c705_menu_frames < 1000) s_c705_menu_frames++;
    if (s_c705_menu_frames > 180) return;
    /* safety net: the other menu track is playing in this visit's first 3 s -> restart through the menu loop */
    uint32_t lba = psx_mod_read_word(0x800977F8u), ch = psx_mod_read_word(0x80096F9Cu) & 0xFFFFu;   /* gp+0x1088, +0x82C */
    uint32_t fin = psx_mod_read_word(0x800C786Cu);                    /* table slot 4 = the disc's MV5 */
    int other = beta ? (lba == fin && ch == 7u) : (s_c705_lba > 0 && lba == (uint32_t)s_c705_lba && ch == 6u);
    if (other && psx_mod_read_word(0x80096F98u) == 1u) {
        psx_mod_write_word(0x80096F98u, 0u);
        fprintf(stdout, "driver.chicago: C705 menu visit %d: restarted the menu music (%s)\n", s_c705_visits,
                beta ? "beta" : "final");
    }
}
