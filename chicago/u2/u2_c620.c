/* C620 (Infrastructure #198, 22.11., user probe 56 F34: 'the minimap is wrong after a mission's intro cutscene with another
 * start point; it doesn't refocus', snapshot 202542 = M27 after its intro released the player ~25000 from the start).
 * REDRIVER2 cutscene.c (CutsceneFrameCnt == CutsceneLength): ReleaseInGameCutscene(); InitOverheadMap(); - Driver 1's
 * InitOverheadMap = FUN_800541C8 (16 x LoadMapTile 0x80056278 at the player's map pixel), called only by the level init and
 * at the end of every full-map frame; its per-frame ring FUN_8005474C shifts one column / row only when x_map / y_map & 31
 * crosses 16, so after a jump the ring keeps the old area's tiles. Ours (u2kp_release) never re-inits.
 * Fix CHI_C620=1 (runtime, default OFF): at the release, Driver 1's HUD call 0x80054544 'jal 0x8005474C' (the minimap ring /
 * draw, in FUN_800543D8) becomes 'jal 0x800541C8' for exactly one game frame (InitOverheadMap takes no arguments and returns
 * nothing), then Driver 1's word is put back: Driver 2's InitOverheadMap at the same moment; one frame without the minimap
 * drawn. No cave / no dead space (Driver 1's own function, one code word, restored). PS1 (M8): the same one word switch from
 * the mission code (or a jal InitOverheadMap in the release routine). */
static int c620_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C620"); v = e && *e == '1'; } return v; }
#define C620_SITE  0x80054544u
#define C620_ORIG  (0x0C000000u | ((0x8005474Cu >> 2) & 0x03FFFFFFu))   /* jal 0x8005474C */
#define C620_INIT  (0x0C000000u | ((0x800541C8u >> 2) & 0x03FFFFFFu))   /* jal 0x800541C8 */
static int s_c620_req;                                    /* 1 = re-init wanted, 2 = the word is switched (since game frame s_c620_fc) */
static uint32_t s_c620_fc;
static void c620_request(void) { if (c620_on()) s_c620_req = 1; }   /* u2kp_release */
static void c620_frame(void) {                            /* every game frame (u2_frame_entry) */
    if (!c620_on()) return;
    uint32_t fc = psx_mod_read_word(U2_FRAME), w = psx_mod_read_word(C620_SITE);
    if (s_c620_req == 2 && fc != s_c620_fc) {             /* one HUD frame ran with InitOverheadMap: Driver 1's call back */
        if (w == C620_INIT) psx_mod_write_code_word(C620_SITE, C620_ORIG);
        s_c620_req = 0;
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C620 game frame %u: minimap ring re-initialised (InitOverheadMap), Driver 1's call back\n", (unsigned)fc);
        return;
    }
    if (s_c620_req == 1 && w == C620_ORIG) {
        psx_mod_write_code_word(C620_SITE, C620_INIT);
        s_c620_req = 2; s_c620_fc = fc;
        return;
    }
    if (!s_c620_req && w == C620_INIT) psx_mod_write_code_word(C620_SITE, C620_ORIG);   /* (a rewind / state load mid-switch) */
}
