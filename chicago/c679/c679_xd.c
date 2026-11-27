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
static void c679_xd_vsync(struct CPUState* cpu, uint32_t address) {   /* VSync entry: once per game frame, between frames */
    (void)cpu; (void)address;
    if (!c679_xd_on()) return;
    static uint32_t arr;
    uint32_t want = 0u;
    /* only with the exe group in (draw_trees' first word = 'j TF', Driver 1: mtc2 t3, IR1) */
    if (psx_mod_game_started() && psx_mod_read_word(C217_XWRAP) == 0xFFFFFFFFu && psx_mod_read_word(0x8002C6DCu) != 0x488B4800u) {
        if (!arr) arr = psx_mod_alloc_guest_memory(80u, 16u);
        want = arr;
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
