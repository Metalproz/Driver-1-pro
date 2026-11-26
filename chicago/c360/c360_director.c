/* C360 (Infrastructure #116, 11.11.; included by driver_chicago.c): Driver 1's Film Director in the Driver 2 cities
 * (user probe 48 snapshot 162613 'director bugged'). Runner test: runner/tests/c360_director.py.
 *
 * (1) CHI_C360_ICONS (default ON since #116's window 11.11., =0 off): the 20 director icons. Driver 1 finds them by name (InitDebrisNames
 *     0x80041E2C -> TEXTURE_DETAILS at fixed addresses) on every Driver 1 city's first car-pair page (u128..255, v0..119);
 *     a converted Driver 2 level has no such names, so all 20 resolved to one fallback texture (grey stripes). While a
 *     director replay runs in a Driver 2 city (replay flag 0x80096899, not Quick Replay 0x8009763C, not the attract demo
 *     0x80096844), Los Angeles' own icon rectangle (assets/c360_icons.bin, chicago/c360/c360_icons.py from the player's disc)
 *     is copied to the same u / v of the running level's first pair page (*0x800974B4; CHI_SPECIAL_FLIP keeps that rectangle
 *     empty, the minimap tile cache uses it only in live play, every level load re-reads the page) with its 6 distinct CLUTs
 *     in the rectangle's unused rows v120..122, and the 20 TEXTURE_DETAILS words point there. Re-checked every vblank
 *     (sampled vram_matches) and re-uploaded after anything wrote over it.
 *     Driver 2 (REDRIVER2 debris.c InitDebrisNames 986-1005) finds the same names in its own permanent pages.
 * (2) CHI_C360_EXIT (default ON): after 'Exit' in the director Driver 2 shows the game's completion menu again
 *     (director.c ControlReplay case 8: EnablePause(gMissionCompletionState) -> pause.c TakeARideFinished 'Game Over':
 *     Restart / Film Director / Quick Replay / Save Replay / Exit; a mission: MissionComplete / the failed menu). Driver 1's
 *     exit (ControlReplay 0x8005AF4C: end word 0x8009709C = 4) restarts the live game when the director came from the pause
 *     menu and leaves for the main menu when it came from the Game Over menu (FUN_80024F1C: 0x80096818); only a Quick Replay
 *     (0x8009763C = 1) comes back to Driver 1's own end menu ('Game Over': Film Director / Quick Replay / Save Replay /
 *     Play Again / Exit = Driver 2's list in Driver 1's look). In a Driver 2 city the director's exit takes that path: at the
 *     game loop's VSync (after ControlReplay, before FUN_80024F1C reads the word) end word 4 in a director replay -> 0x8009763C
 *     = 1. Driver 2 cities; with CHI_C360_EXIT_D1=1 every city while Driver 1 Pro runs (Strategy 11.11.); classic Driver 1
 *     keeps its own exit (bit-exact).
 * (3) CHI_C360_START (driver_chicago.c c360_start_at_parse; default ON since #116's window): the director's 'Rewind to the beginning' (and any
 *     level load from replay mode) placed the car at Los Angeles' script start for a few frames (the 30-vblank start rewrite
 *     raced the parse): area 15's pages loaded, then area 9's on top with stale slot tables -> every texture wrong (the
 *     skyline texture on the ground). The Take a Ride start is now rewritten in the script at the mission parse itself.
 * Host-only (M8): (1) a guest copy of the icon rectangle + a LoadImage at the director start; (2) one exe word (the
 * director's exit sets 0x8009763C in a D2 city: a cave); (3) the same rewrite in guest code at the parse. */
static int c360_sw(const char* name) { const char* e = getenv(name); return !(e && *e == '0'); }   /* default ON since #116's window (=0 off) */
static int c360_icons_on(void) { static int v = -1; if (v < 0) v = c360_sw("CHI_C360_ICONS"); return v; }
static int c360_exit_on(void) { static int v = -1; if (v < 0) v = c360_sw("CHI_C360_EXIT"); return v; }

#define C360_REPLAY   0x80096899u
#define C360_QUICK    0x8009763Cu
#define C360_DEMO     0x80096844u
#define C360_END      0x8009709Cu
#define C360_PAIR     0x800974B4u
static const uint32_t k_c360_td[20] = {   /* TEXTURE_DETAILS in c360_icons.NAMES order (InitDebrisNames 0x80041E2C) */
    0x800BBA70u, 0x800B81B8u, 0x800B9038u, 0x800BBC20u, 0x800B7F2Cu, 0x800B9028u, 0x800BABB0u, 0x800B90C0u, 0x800BB520u, 0x800B8FD8u,
    0x800BABA0u, 0x800BBDC0u, 0x800BBDB0u, 0x800B7EB8u, 0x800B736Cu, 0x800B9290u, 0x800B737Cu, 0x800BBA60u, 0x800BBA50u, 0x800B7EA8u,
};
static uint16_t s_c360_img[128 * 32];
static uint8_t s_c360_rec[20][5];        /* u, v, w, h, clut index */
static int s_c360_n = -1;
static void c360_load(void) {
    if (s_c360_n >= 0) return;
    s_c360_n = 0;
    FILE* f = fopen(ASSET_ROOT "c360_icons.bin", "rb");
    if (!f) { fprintf(stdout, "driver.chicago: C360 icons: no assets/c360_icons.bin\n"); fflush(stdout); return; }
    uint8_t h[8], r[16];
    if (fread(h, 1, 8, f) == 8 && !memcmp(h, "C3I1", 4) && (h[4] | (h[5] << 8)) == 20 && (h[6] | (h[7] << 8)) <= 16) {
        int ok = 1;
        for (int i = 0; i < 20 && ok; i++) {
            if (fread(r, 1, 16, f) != 16) { ok = 0; break; }
            memcpy(s_c360_rec[i], r + 8, 5);
        }
        if (ok && fread(s_c360_img, 2, 128 * 32, f) == 128u * 32u) s_c360_n = 20;
    }
    fclose(f);
    fprintf(stdout, "driver.chicago: C360 icons: %d loaded\n", s_c360_n);
    fflush(stdout);
}
/* a director replay in any city while Driver 1 Pro runs (classic Driver 1: s_slot_enabled 0 / s_classic 1 -> never) */
static int c360_director_pro(void) {
    return psx_mod_read_byte(C360_REPLAY) == 1u && psx_mod_read_word(C360_QUICK) == 0u && psx_mod_read_word(C360_DEMO) == 0u
        && s_slot_enabled && !s_classic;
}
static int c360_director_replay(void) {
    return psx_mod_read_byte(C360_REPLAY) == 1u && psx_mod_read_word(C360_QUICK) == 0u && psx_mod_read_word(C360_DEMO) == 0u
        && chicago_active() && s_slot_enabled && !s_classic;
}
/* C646 (Infrastructure #210, 23.11., user probe 58 snap 193525: Driver 1's director icons EDIT / ZOOM / OK / arrows over the
 * title screen): after a Driver 2 attract demo returns to the main menu the replay flag 0x80096899 stays 1 and the demo word
 * 0x80096844 is 0 again, so c360_director_replay() held in the FRONTEND and the 'keep the icons there' check re-uploaded the
 * 32 x 128 icon rectangle into the last level's pair page every time the menu loaded its own picture there (user log:
 * 'C360 icons uploaded to page 14 (VRAM 800, 0)' after demo 401 = the menu picture's tpage 0x0C layer). CHI_C646=1 (runtime,
 * default OFF): the icons only while a level runs (FRONTEND not resident, the game started). Host-only like C360 (1). */
static int c646_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C646"); v = e && *e == '1'; } return v; }
static void c360_icons_vblank(void) {
    if (!c360_icons_on() || !c360_director_replay()) return;
    if (c646_on() && (psx_mod_read_word(IN_FRONTEND) != 0u || !psx_mod_game_started())) return;
    c360_load();
    if (s_c360_n != 20) return;
    uint32_t page = psx_mod_read_word(C360_PAIR);
    if (page >= 128u) return;
    uint32_t tp = psx_mod_read_half(0x80086F30u + 2u * page);
    int px = (int)((tp & 15u) * 64u), py = (int)(((tp >> 4) & 1u) * 256u);
    if (!vram_matches(px + 32, py, 32, 128, s_c360_img)) {
        static int lg;
        vram_put(px + 32, py, 32, 128, s_c360_img);
        if (lg++ < 6) { fprintf(stdout, "driver.chicago: C360 icons uploaded to page %u (VRAM %d, %d)\n", (unsigned)page, px + 32, py); fflush(stdout); }
    }
    for (int i = 0; i < 20; i++) {
        const uint8_t* r = s_c360_rec[i];
        uint8_t u0 = r[0], v0 = r[1], u1 = (uint8_t)(r[0] + r[2] - 1), v1 = (uint8_t)(r[1] + r[3] - 1);
        int cx = px + 32 + 16 * (r[4] & 1), cy = py + 120 + r[4] / 2;
        uint32_t w0 = (uint32_t)u0 | ((uint32_t)v0 << 8) | ((uint32_t)u1 << 16) | ((uint32_t)v0 << 24);
        uint32_t w1 = (uint32_t)u0 | ((uint32_t)v1 << 8) | ((uint32_t)u1 << 16) | ((uint32_t)v1 << 24);
        uint32_t w2 = (tp & 0xFFFFu) | ((uint32_t)(((unsigned)cy << 6) | ((unsigned)cx >> 4)) << 16);
        uint32_t a = k_c360_td[i];
        if (psx_mod_read_word(a) != w0) psx_mod_write_word(a, w0);
        if (psx_mod_read_word(a + 4u) != w1) psx_mod_write_word(a + 4u, w1);
        if (psx_mod_read_word(a + 8u) != w2) psx_mod_write_word(a + 8u, w2);
    }
}
/* (2) at the game loop's VSync (ra 0x8002425C / 0x8002427C, right after ControlReplay): the director's Exit (end word 4 in a
 * director replay) -> Driver 1's Quick Replay return path. Only there: FUN_80024F1C turns the director's 'Rewind' (5) into 4
 * as well and waits in its fade loop (VSync from elsewhere) before reloading the replay. */
static void c360_exit_vsync(uint32_t ra) {
    ra &= 0x1FFFFFFFu;
    if (ra != 0x0002425Cu && ra != 0x0002427Cu) return;
    static int d1 = -1;   /* Strategy 11.11.: Driver 1 cities too while Pro runs: CHI_C360_EXIT_D1=1 (default OFF until its window) */
    if (d1 < 0) { const char* e = getenv("CHI_C360_EXIT_D1"); d1 = !(e && *e == '0'); }   /* default ON since #116's 2nd window */
    if (!c360_exit_on() || psx_mod_read_word(C360_END) != 4u || !(c360_director_replay() || (d1 && c360_director_pro()))) return;
    psx_mod_write_word(C360_QUICK, 1u);
    fprintf(stdout, "driver.chicago: C360 director exit -> the end menu (Driver 2's EnablePause(gMissionCompletionState))\n");
    fflush(stdout);
}
/* (4) CHI_C360_CARD (default 1 = Driver 2 cities since #116's window; 0 off, 2 = every city outside classic): 'Save' in the director (ControlReplay
 * case 7) and 'Save Replay' in the end menu load MCARD.BIN over the level's heap at 0x800E6600 (+0xC800, measured in Miami and
 * Chicago) and the card screen paints VRAM x 0..511 (the sky, fonts, permanent textures); Driver 1 then only reloads the area
 * pages (FUN_8003A068): broken world after the card screen (Miami: stretched roads, no sky; Chicago: white sky, no skyline, no
 * cars), also after Rewind (a replay restart is not a full load). While a save can be chosen (director cursor 7 or the end
 * menu: end word 1) the heap range and VRAM are copied once; the first VSync from game code after VSyncs from inside the
 * overlay (ra 0x800E6600..0x800F3000) puts both back. Host-only (M8: a full level reload after the card, D2's way). */
static int c360_card_mode(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C360_CARD"); v = e && (*e == '0' || *e == '1') ? *e - '0' : 2; } return v; }   /* default 2 (every city in Pro) since #116's 2nd window */
#define C360_MC_LO 0x800E6600u
#define C360_MC_N  0xC800u
uint16_t* gpu_get_vram_ptr(void);
static uint8_t s_c360c_ram[C360_MC_N];
static uint16_t* s_c360c_vram;
static int s_c360c_have, s_c360c_in;
/* C566 (Infrastructure #190, 20.11., user probe 55 snap 49: after Save Game in Driver 2's 'Mission Complete' menu the menu and HUD
 * text came back garbled, every renderer): the card screen runs MCARD.BIN's frontend init (u2_story2.c s2_mcinit 0: its own font
 * + CLUT), which rewrites Driver 1's font CLUT word 0x80097684 (0x3CD5 -> 0x40FD, the card font's CLUT) - a global outside the
 * heap range above - so every print after the card screen drew Driver 1's glyphs with the card font's palette (RAM / VRAM diff
 * before / after: VRAM textures identical, 0x80097684 changed). Driver 1's own in-game init (1) keeps the game's font.
 * CHI_C566=1 (runtime, default OFF): the font CLUT / tpage words 0x80097684 / 0x80097694 join the snapshot and the restore.
 * Host-only like the rest of this snapshot (M8: the Save Game stub saves / restores the two halfwords in guest code). */
static int c566_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C566"); v = e && *e == '1'; } return v; }
static uint16_t s_c566_font[2];
static void c360_card_vsync(uint32_t ra) {
    int m = c360_card_mode();
    if (!m || !s_slot_enabled || s_classic) return;
    if (psx_mod_read_word(IN_FRONTEND) != 0u || !psx_mod_game_started() || !(chicago_active() || m == 2)) { s_c360c_have = s_c360c_in = 0; return; }
    uint32_t r = ra & 0x1FFFFFFFu;
    if (r >= 0x000E6600u && r < 0x000F3000u) {                  /* the card screen runs (MCARD.BIN's own VSync calls) */
        if (!s_c360c_in) { fprintf(stdout, "driver.chicago: C360 card screen (snapshot %s)\n", s_c360c_have ? "held" : "MISSING"); fflush(stdout); }
        s_c360c_in = 1;
        return;
    }
    if (s_c360c_in && r != 0x0002425Cu && r != 0x0002427Cu && r != 0x00025C38u)
        return;   /* only at a frame-level VSync (game loop / FUN_80025C04 of the end menu): the overlay calls game code too */
    if (s_c360c_in) {                                            /* back in game code: the heap range + VRAM as before */
        if (s_c360c_have && s_c360c_vram) {
            for (uint32_t k = 0; k < C360_MC_N; k += 4u) {
                uint32_t w = (uint32_t)s_c360c_ram[k] | ((uint32_t)s_c360c_ram[k + 1] << 8) | ((uint32_t)s_c360c_ram[k + 2] << 16) | ((uint32_t)s_c360c_ram[k + 3] << 24);
                psx_mod_write_word(C360_MC_LO + k, w);
            }
            vram_put(0, 0, 1024, 512, s_c360c_vram);
            if (c566_on()) { psx_mod_write_half(0x80097684u, s_c566_font[0]); psx_mod_write_half(0x80097694u, s_c566_font[1]); }   /* C566 */
            fprintf(stdout, "driver.chicago: C360 card screen closed: heap 0x%08X +0x%X and VRAM restored\n", (unsigned)C360_MC_LO, (unsigned)C360_MC_N);
            fflush(stdout);
        }
        s_c360c_in = 0; s_c360c_have = 0;
        return;
    }
    int arm = (psx_mod_read_byte(C360_REPLAY) == 1u && psx_mod_read_word(C360_QUICK) == 0u && psx_mod_read_word(C360_DEMO) == 0u
               && psx_mod_read_word(0x80097624u) == 7u) || psx_mod_read_word(C360_END) == 1u;
    if (!arm) { s_c360c_have = 0; return; }
    if (s_c360c_have) return;
    uint16_t* v = gpu_get_vram_ptr();
    if (!v) return;
    if (!s_c360c_vram) s_c360c_vram = (uint16_t*)malloc(1024u * 512u * 2u);
    if (!s_c360c_vram) return;
    memcpy(s_c360c_vram, v, 1024u * 512u * 2u);
    for (uint32_t k = 0; k < C360_MC_N; k += 4u) {
        uint32_t w = psx_mod_read_word(C360_MC_LO + k);
        s_c360c_ram[k] = (uint8_t)w; s_c360c_ram[k + 1] = (uint8_t)(w >> 8); s_c360c_ram[k + 2] = (uint8_t)(w >> 16); s_c360c_ram[k + 3] = (uint8_t)(w >> 24);
    }
    s_c566_font[0] = psx_mod_read_half(0x80097684u); s_c566_font[1] = psx_mod_read_half(0x80097694u);   /* C566 */
    s_c360c_have = 1;
}
static void c360_vsync(uint32_t ra) {
    c360_card_vsync(ra);
    if ((ra & 0x1FFFFFFFu) == 0x0002425Cu || (ra & 0x1FFFFFFFu) == 0x0002427Cu) c358_replay_vsync();   /* C358 (#116): replay chase camera per car */
    c360_exit_vsync(ra);
    c360_icons_vblank();
}
