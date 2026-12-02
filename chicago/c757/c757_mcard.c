/* C757 (Infrastructure #282, 29.11.; found by #275's runner c756_save: 'in-level Save Game cannot overwrite an existing card
 * file, the name grid ignores X on Accept'). #included by chicago/c722/c722_card.c (its VSync entry calls c757_vsync).
 *
 * Cause (static, MCARD.BIN read from disc/disc1.bin, devtest/infra282/{save_fn.s, grid_fn.s}): NOT specific to the Driver 2
 * path. MCARD.BIN has ONE save routine 0x800E9CE0 and ONE name grid 0x800EB728 for every caller (the flat's Save Game =
 * FRONTEND 0x801C962C, Driver 1's in-game Save Game 0x8006C3A8 and our Driver 2 handler all call 0x800E7508(4, ..) = mode
 * code 3 'Save game'). The grid starts from the caller's title buffer (save routine sp+0x30, zeroed at entry); empty -> it
 * prints 'DRIVER (GAME)    - ' and sets the length to 18 (0x800EB8F0); its Accept branch 0x800EBD0C finishes only when the
 * length is >= 19 ('slti v0, s4, 0x13'), otherwise X on Accept is silently ignored = at least one typed character is
 * required. Overwriting a Driver file (0x800EA088 'Overwrite block?' -> Yes -> strncmp 'BASLUS-00842' 0x800EA0DC) keeps the
 * old FILE name (strcpy into sp+0x18 at 0x800EA118) but not its title, so the grid starts empty there too. Retail Driver 1
 * behaves the same (unpatched MCARD code). #275's runs never typed a character on the overwrite path; its 'flat overwrite
 * 8/8' never wrote either (block 1 of card_in == card_out in all 8 runs; the checks passed on the unchanged card) -> the
 * flat and in-level overwrite behave identically: they work once a character is typed (proof devtest/infra282).
 * REDRIVER2 has no PSX card UI to follow (pause.c SaveReplay: '// CallMemoryCard(0x10, 1)', UNIMPLEMENTED); its PC branch
 * pre-fills a name. Beyond Driver 1: a convenience, not a fix of a broken path.
 *
 * CHI_C757=1 (runtime, default OFF): overwriting a Driver 1 GAME save with a game save starts the name grid with the old
 * save's title ('DRIVER (GAME)    - NAME'): Accept works at once, the name is kept, Delete / typing still edit it. Replays /
 * hi-scores / non-game titles keep Driver 1's empty start (a replay save over a game file must not take a game title, its
 * load checks the title). MCARD words, written every VSync while MCARD.BIN is resident (it is reloaded from the CD for every
 * card screen; a word is written only while it still holds Driver 1's value):
 *  - cave = mode 3's case block 0x800E7664..0x800E7697 (13 words; mode 3 'Save configuration' has no caller: FRONTEND
 *    passes 0 / 1 / 2 / 4 / 6, the exe 4 / 5), its jump-table entry 0x800E66EC -> the invalid-mode path 0x000E7774;
 *  - 0x800EA118 'jal strcpy' -> 'jal cave': strcpy(sp+0x18, rec) as before, then if the mode code (0x800EF144) is 3 and the
 *    old title's 9th byte (rec+0x20) is 'G' (= 0x44 + 3): strcpy(sp+0x30, rec+0x18) (rec = 0x800EE938 + card * 0x404 +
 *    block * 0x44; +0x18 = the title MCARD's own duplicate-name check compares, 0x800EA1E4), else strcpy(sp+0x30, sp+0x30).
 *    Uses s6 / s7, dead on that path (rewritten at 0x800EA190 / restored by the epilogue).
 * M8 (PS1-native): 15 MCARD.BIN words (code + data) = a disc patch of MCARD.BIN; host-side only the VSync writer here. */
static int c757_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C757"); v = e && *e == '1'; } return v; }
static const uint32_t s757_cave_orig[13] = {
    0x3C04000Fu, 0x2484D784u, 0x3C05000Eu, 0x24A56644u, 0x3C06000Eu, 0x24C66650u, 0x00151342u,
    0x32A71FFFu, 0x0007382Bu, 0x00473821u, 0x3C03000Fu, 0x08039DBFu, 0x24020005u };
static const uint32_t s757_cave[13] = {
    0x03E0B821u,   /* move  s7, ra                                                  */
    0x0C01FA9Du,   /* jal   strcpy 0x8007EA74   (sp+0x18 <- rec: Driver 1's call)   */
    0x00A0B021u,   /* move  s6, a1              (rec)                               */
    0x3C0A800Fu,   /* lui   t2, 0x800F                                              */
    0x8D4AF144u,   /* lw    t2, -0xEBC(t2)      (MCARD mode code, 3 = Save game)    */
    0x92C80020u,   /* lbu   t0, 0x20(s6)        (old title[8]: 'G' of '(GAME)')     */
    0x27A40030u,   /* addiu a0, sp, 0x30        (the name grid's title buffer)      */
    0x254A0044u,   /* addiu t2, t2, 0x44        (code 3 -> 'G')                     */
    0x110A0002u,   /* beq   t0, t2, +2                                              */
    0x26C50018u,   /* addiu a1, s6, 0x18        (old title)                         */
    0x00802821u,   /* move  a1, a0              (no match: '' -> '', Driver 1's)    */
    0x0801FA9Du,   /* j     strcpy                                                  */
    0x02E0F821u }; /* move  ra, s7                                                  */
#define C757_CAVE  0x800E7664u
#define C757_CALL  0x800EA118u
#define C757_TAB3  0x800E66ECu
static uint32_t s757_logs;
static void c757_vsync(void) {
    if (!c757_on()) return;
    if (psx_mod_read_word(0x800E6728u) != 0x4C534142u || psx_mod_read_word(0x800E85F0u) != 0x266805E0u) return;   /* MCARD 'BASL' */
    int put = 0;
    for (int i = 0; i < 13; i++) {
        uint32_t a = C757_CAVE + 4u * (uint32_t)i, w = psx_mod_read_word(a);
        if (w == s757_cave_orig[i]) { psx_mod_write_code_word(a, s757_cave[i]); put = 1; }
        else if (w != s757_cave[i]) return;                     /* not Driver 1's MCARD (or a half-loaded one): leave it */
    }
    if (psx_mod_read_word(C757_TAB3) == 0x000E7664u) { psx_mod_write_word(C757_TAB3, 0x000E7774u); put = 1; }
    if (psx_mod_read_word(C757_CALL) == 0x0C01FA9Du) { psx_mod_write_code_word(C757_CALL, 0x0C039D99u); put = 1; }
    if (put && s757_logs++ < 12u) { fprintf(stdout, "driver.chicago: C757 MCARD overwrite keeps the old game title (cave %08X, call %08X)\n", (unsigned)C757_CAVE, (unsigned)C757_CALL); fflush(stdout); }
}
