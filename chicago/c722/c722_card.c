/* C722 (Infrastructure #271, 28.11., user probe 64 snapshot 20261128-223319: after the apartment's 'Save Game' the answerphone
 * showed only its label, 'things are not there'). #included by chicago/c373/c373_card.c (needs vram_put / gpu_get_vram_ptr).
 *
 * Cause (runner devtest/infra271/tests/c722_phone.py, VRAM before / after the save): the apartment and answerphone are the
 * city's LEV + FRONTEND sprites; their CLUTs come from Driver 1's level-load CLUT allocator, which our S1 / S2 CLUT strip
 * (exe_patches CHI_CLUT_STRIP, 20.10.) moved out of the column x 960..1023 into region A (y 240..255 x 320..511) and region B
 * (y 496..511 x 0..511) - rows that are free in play but inside the 512 x 256 buffers of MCARD.BIN's card screen. The card
 * screen (MCARD at 0x800E6600) paints over them; Driver 1's apartment then carries on without reloading anything (retail:
 * CLUTs in the column, untouched), so every palette there reads 0 = fully transparent: TV, VCR, the menu's LEFT / RIGHT
 * arrows and the answerphone's four button icons (CLUTs (448..511, 250) / (352, 251)) vanish. In a level the same card
 * screen is covered by C360's full VRAM restore (CHI_C360_CARD), which never arms in the apartment.
 *
 * Fix CHI_C722_CARD=1 (runtime, default OFF): while the apartment / answerphone is up (FRONTEND answerphone code resident,
 * 3D scene flag, no mission) and its loop runs (frame word 0x8009707C advances per frame wait; it stands still in MCARD's
 * card screen), the two CLUT regions are copied every 30 frames once the scene has run 60; when a frame finds >= 90 % of
 * the copy's non-zero region-A texels cleared to 0 (the card screen's damage), the copy is written back before that frame draws on.
 * A legitimate new CLUT set (another level) never matches that pattern and the copy is dropped whenever the apartment
 * goes. (Frame-wait return addresses cannot tell the card apart: after the first card screen the apartment's own frame
 * wait runs through MCARD's code at 0x800E9190 too.) Host-only (M8: a PS1 version re-uploads these rows from a RAM copy in
 * a FRONTEND cave after its MCARD call, or keeps the apartment's CLUTs out of rows 240..255 / 496..511). */
static int c722_card_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C722_CARD"); v = e && *e == '1'; } return v; }
#define C722_AW 192
#define C722_BW 512
static uint16_t s_c722_snap[16 * C722_AW + 16 * C722_BW], s_c722_tmp[16 * C722_AW + 16 * C722_BW];
static int s_c722_have, s_c722_frozen;
static uint32_t s_c722_live, s_c722_last = 0xFFFFFFFFu, s_c722_lastsnap, s_c722_fixes;
/* #271 r2 (user probe 65, 29.11. 03:41: no C722 line at all): after a New Game the Interview leaves the mission word
 * 0x80096808 = 0xAE in the flat (r1 wanted -1, so the copy was never taken). Now: FRONTEND's answerphone code + 3D scene
 * + gInFrontend 0 + the flat's camera-path pointer 0x801D3150 (DATA\<CITY>.PBN) + no Driver 1 ladder mission (1..64). */
/* C728 (#275, user probe 67 snapshot 20261129-142820: TV / VCR gone again after a Save Game in the flat; log: no 'copied' line
 * before that card screen): back in the flat after a ladder MISSION the mission word keeps that mission (user RAM 0x35), so r2's
 * 'no ladder mission' term refused the flat. CHI_C728=1 (runtime, default OFF): the mission word is not asked at all; the flat
 * = FRONTEND's answerphone code + 3D scene + gInFrontend 0 + the PBN pointer (no level among the user's 34 level snapshots of
 * probe 67 matches the code word 0x30620008). */
static int c728_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C728"); v = e && *e == '1'; } return v; }
static int c722_apartment(void) {
    uint32_t m = psx_mod_read_word(0x80096808u), pbn = psx_mod_read_word(0x801D3150u) & 0x1FFFFFFFu;
    return psx_mod_read_word(0x801CAEA0u) == 0x30620008u && psx_mod_read_byte(0x800967BCu) == 1u
        && psx_mod_read_word(0x800967C8u) == 0u && pbn > 0x10000u && pbn < 0x200000u
        && (m == 0xFFFFFFFFu || m > 0x40u || c728_on());
}
static void c722_copy(uint16_t* d, const uint16_t* v) {
    for (int y = 0; y < 16; y++) memcpy(d + y * C722_AW, v + (size_t)(240 + y) * 1024u + 320u, C722_AW * 2u);
    for (int y = 0; y < 16; y++) memcpy(d + 16 * C722_AW + y * C722_BW, v + (size_t)(496 + y) * 1024u, C722_BW * 2u);
}
/* the card screen's damage (measured: rows 240..255 x 320..511 and 496..497 read 0, 498..511 untouched): >= 90 % of the
 * held copy's non-zero texels in region A read 0 now */
static int c722_cleared(const uint16_t* now) {
    uint32_t nz = 0, lost = 0;
    for (size_t i = 0; i < 16u * C722_AW; i++) if (s_c722_snap[i]) { nz++; if (!now[i]) lost++; }
    return nz >= 16u && lost * 10u >= nz * 9u;
}
#include "../c757/c757_mcard.c"                               /* C757 (#282): MCARD overwrite keeps the old game title (CHI_C757, default OFF) */
static void c722_card_vsync(uint32_t ra, uint32_t a0) {
    c756_vsync(ra);                                               /* C756 (#275, chicago/c756/c756_save.c; CHI_C756, default OFF) */
    c757_vsync();                                                 /* C757 (#282, chicago/c757/c757_mcard.c; CHI_C757, default OFF) */
    if (!c722_card_on()) return;
    if (!c722_apartment()) { if (s_c722_have) { fprintf(stdout, "driver.chicago: C722 flat left: copy dropped\n"); fflush(stdout); }
        s_c722_have = 0; s_c722_live = 0; s_c722_last = 0xFFFFFFFFu; s_c722_frozen = 0; return; }
    if ((int32_t)a0 < 0) return;                                  /* VSync(-1): a counter read, not a frame wait */
    uint16_t* v = gpu_get_vram_ptr();
    if (!v) return;
    uint32_t c = psx_mod_read_word(0x8009707Cu);                 /* advances once per apartment / answerphone frame, stands
                                                                  * still while MCARD's card screen runs (RAM probe #271) */
    if (c == s_c722_last) {                                       /* not an apartment frame (card screen, load, sub-loop) */
        if (++s_c722_frozen == 10 && s_c722_have) { fprintf(stdout, "driver.chicago: C722 apartment loop paused (card screen?), CLUT rows held\n"); fflush(stdout); }
        return;
    }
    s_c722_last = c; s_c722_frozen = 0;
    c722_copy(s_c722_tmp, v);
    if (s_c722_have && c722_cleared(s_c722_tmp)) {                /* back from the card screen: the rows it cleared */
        vram_put(320, 240, C722_AW, 16, s_c722_snap);
        vram_put(0, 496, C722_BW, 16, s_c722_snap + 16 * C722_AW);
        if (s_c722_fixes++ < 8u) { fprintf(stdout, "driver.chicago: C722 apartment CLUT rows restored (y 240..255 x 320..511, y 496..511 x 0..511)\n"); fflush(stdout); }
        s_c722_live = 0;                                          /* settle again before the next copy */
        return;
    }
    if (++s_c722_live < 60u) return;                              /* the scene settled (level load, fade-in) */
    if (s_c722_have && s_c722_live - s_c722_lastsnap < 30u) return;
    memcpy(s_c722_snap, s_c722_tmp, sizeof s_c722_snap);
    if (!s_c722_have) { fprintf(stdout, "driver.chicago: C722 flat CLUT rows copied (mission word %x; refreshed every 30 frames)\n",
                                (unsigned)psx_mod_read_word(0x80096808u)); fflush(stdout); }
    s_c722_have = 1; s_c722_lastsnap = s_c722_live;
}
