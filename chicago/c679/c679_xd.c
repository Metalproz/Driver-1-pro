/* C679 XD (Infrastructure #247, 27.11.; user probe 61: 'Extra draw distance: objects appear too early / too late, stretch, or move
 * with the camera compared to normal distance; make it consistent'). Included at the end of driver_gameplay.c (needs C217_XWRAP).
 * Runtime half of exe group CHI_C679_EXE (exe_patches.py 'C679'): the group's gate G679 (zero-block word 0x80093600, 0 = Driver 1
 * bit for bit) = the guest address of a 20-word depth array. CHI_C679=1 (runtime, default OFF): G679 = that array while Extra draw
 * owns the window (XWRAP 0x800939C0 set), else 0. With the gate set:
 *  - the cell loop's cull (exe TC before C283W) lets pure sprites (trees: shape & C283_MASK == 0x4000) past C217's 16-bit axis cut;
 *  - draw_trees (exe TF / TFAR) takes C283's FAR path for |x| + |z| >= 0x7000 (offset halved, MVMVA, TR = MAC x 2 = the true
 *    32-bit depth; OT slot clamped to 4093 of the 4224-entry OT) instead of the saturated IR -> trees reach the building edge at
 *    their true place / size; lamp sprites keep the axis cut but are drawn exact (no saturation) inside it;
 *  - the lamp glow list 0x800A663C (20 slots, Driver 1: filled in cell order, the last slot overwritten when full) keeps the 20
 *    NEAREST lights (exe GL: depth array, a full list replaces its farthest entry); a light deeper than 32700 is not listed (its glow
 *    would be drawn from the saturated GTE IR = nearer / sliding).
 * PS1-native: exe words + RAM; the depth array is allocated by the host here (M8: a fixed 80-byte guest buffer / the level-load code
 * writes G679). */
#define C679_G 0x80093600u
static int c679_xd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C679"); v = e && *e == '1'; } return v; }
/* C721 (Infrastructure #269, 28.11., user probe 64 snapshots 214140 / 214152, Miami on foot: 'shadows a little messed up, only
 * after Tanner steps out of the car'): G679 0x80093600 is NOT a free word at run time: it is C102's SHD[24] corner 0 (shadow
 * offsets 0x80093480 + 16 x car, 25 cars, exe_patches.py C102_SHD; zero on the disc, which is all #247's 'zero block' check
 * saw). Car slot 24 = the car Tanner just left. With CHI_C679=1 + Extra draw the gate holds the depth array's address
 * (0x9F08ABB0 in the user's RAM) = car 24's first shadow corner moved by (-21584, -24824): its PolyFT4 runs from the car to the
 * screen edge (the dark band beside the parked car; runner i269_shadow: v0 -533 vs 317 projected, v1..v3 exact; write trace:
 * only FUN_8002ADEC's own swc2 0x8002AFBC). Tanner's own shadow (C204) is unchanged vs probe 63.
 * CHI_C721=1 (runtime, default OFF): with r3 alone (r2's TF absent) the gate is read only as 'non-zero' (F3: lw / bne), so the
 * plugin no longer writes the array address: the word stays car 24's shadow offset (C102 / C362 / C627 values: non-zero = on as
 * well) and only a ZERO word (Driver 1's quad for car 24) becomes 1 (corner 0 + 1 world unit in x, sub-pixel). Extra draw off:
 * 0 as before. r2 (CHI_C679_EXE=1, in no probe) still needs the array address and keeps #247's behaviour (log line once).
 * Proper fix (next exe window, M8): move G679 to a word outside 0x80093440..0x8009360F (C102 SBUF / SHD). */
static int c721_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C721"); v = e && *e == '1'; } return v; }
static void c679_xd_vsync(struct CPUState* cpu, uint32_t address) {   /* VSync entry: once per game frame, between frames */
    (void)cpu; (void)address;
    {   /* #264 test aid CHI_C679_LOG=1: #235's C679 DEPTH cut counter (its vblank plugin never runs: no manifest id) */
        static int lg = -1;
        if (lg < 0) { const char* e = getenv("CHI_C679_LOG"); lg = e && *e == '1'; }
        if (lg) c679_log_vblank();
    }
    if (!c679_xd_on()) return;
    static uint32_t arr;
    uint32_t want = 0u;
    /* only with the exe group in: r2 = draw_trees' first word 'j TF' (Driver 1: mtc2 t3, IR1); r3 (#264, CHI_C679_EXE=3) = C283's
     * FAR tail 0x80093DEC 'j F3' (C283: sll at, at, 1). r3 reads G679 only as 'on' (the array stays unused there). */
    if (psx_mod_game_started() && psx_mod_read_word(C217_XWRAP) == 0xFFFFFFFFu &&
        (psx_mod_read_word(0x8002C6DCu) != 0x488B4800u || psx_mod_read_word(0x80093DECu) == 0x08013D8Eu)) {
        if (c721_on() && psx_mod_read_word(0x8002C6DCu) == 0x488B4800u) {   /* C721: r3 alone, gate = 'non-zero' only */
            static int lg;
            uint32_t cur = psx_mod_read_word(C679_G);
            if (!lg) { lg = 1; fprintf(stdout, "driver.personal: C721 C679 gate kept off the depth array (r3 alone): word = car 24's shadow offset, 0 -> 1\n"); }
            if (cur == 0u) psx_mod_write_word(C679_G, 1u);             /* non-zero = car 24's own offsets, already 'on' */
            return;
        } else {
            static int lg2;
            if (c721_on() && !lg2) { lg2 = 1; fprintf(stdout, "driver.personal: C721 r2 words in: the gate needs the depth array (car 24's shadow corner 0 moves)\n"); }
            if (!arr) arr = psx_mod_alloc_guest_memory(80u, 16u);
            want = arr;
        }
    }
    if (psx_mod_read_word(C679_G) != want) {
        psx_mod_write_word(C679_G, want);
        fprintf(stdout, "driver.personal: C679 Extra draw trees / glow list gate %s (0x%08X)\n", want ? "on" : "off", (unsigned)want);
    }
}
PSX_MOD_CONSTRUCTOR(c679_xd_register) {
    /* not a vblank plugin: those run only for manifest plugins, and "driver.c679" (#235) has no manifest entry */
    psx_mod_register_function_entry_plugin("driver.c679", 0x80079B00u, c679_xd_vsync);
}
