/* C804 (Infrastructure #325, 05.12.; user probe 73 dump 20261205-193622-v344898-hang: BIOS exception storm in Survival, San
 * Francisco, the car driven past the map's SOUTH edge at z -813313 = 3313 past -810000). Driver 1's PVS decoder FUN_8003A270
 * (slot, region, cell, out) trusts 'cell': off the south / west edge the callers (cop visibility FUN_8003A100 from the car
 * position, the draw FUN_8002D7C4 from the camera) compute cell z = (z + half) / 3000 = -1 (C truncation), region row 0 (still
 * unpacked: C196 keeps the edge regions loaded) and cell = -30 + x part < 0 -> the offset word is read 4 x |cell| bytes BEFORE
 * the region's PVS table -> garbage run-length stream; the decoder's counter (unsigned, steps of 8) skips 0 and writes 0 / 1
 * bytes on and on: user dump 0x800C4CA8..0x800D49D1 (64809 B for a 361-byte buffer) incl. libetc's IRQ chain node 0x800CFFCC
 * -> the BIOS chain walk 'jalr 0x01000101' (EPC 0xE08) in every interrupt = the storm. Same runaway as C230 / C544 (other
 * causes of a bad stream). On the map cell is always 0 .. 899.
 * Fix (CHI_C804=1, runtime getenv, default OFF): 3 words at the decoder's entry re-ordered (no new word):
 *   0x8003A290 sw s0,0x18(sp) / lw v0,0(v0) / nop  ->  lw v0,0(v0) / bltz a2,0x8003A2C0 / sw s0,0x18(sp) (delay slot)
 * = a negative cell takes Driver 1's own 'region not loaded' branch (361 zero bytes = nothing visible there), like Driver 2's
 * GetPVSRegionCell2 'don't draw non-loaded regions' branch (REDRIVER2 map.c; Driver 2's PVSDecode also never writes past its
 * fixed pvs_square_sq output). Valid cells run Driver 1's exact instructions (the store only moved into the delay slot).
 * Written as code words (the function runs interpreted until a generate window compiles an exe group with the same words);
 * OFF = never written (Driver 1's words). PS1-native: plain R3000 words in the retail function (M8: exe group). */
static void c804_frame(void) {
    static int on = -1, warned;
    if (on < 0) { const char* e = getenv("CHI_C804"); on = e && *e == '1'; }
    if (!on) return;
    static const uint32_t d1[3] = { 0xAFB00018u, 0x8C420000u, 0x00000000u };
    static const uint32_t fx[3] = { 0x8C420000u, 0x04C0000Au, 0xAFB00018u };
    const uint32_t A = 0x8003A290u;
    int is_fx = 1, is_d1 = 1;
    for (int i = 0; i < 3; i++) {
        uint32_t w = psx_mod_read_word(A + 4u * (uint32_t)i);
        if (w != fx[i]) is_fx = 0;
        if (w != d1[i]) is_d1 = 0;
    }
    if (is_fx) return;
    if (!is_d1) {
        if (!warned++) fprintf(stdout, "driver.chicago: C804 PVS decoder words at %08X are neither Driver 1's nor ours - left alone\n", (unsigned)A);
        return;
    }
    for (int i = 0; i < 3; i++) psx_mod_write_code_word(A + 4u * (uint32_t)i, fx[i]);
    static int logged;
    if (logged++ < 4) fprintf(stdout, "driver.chicago: C804 PVS decoder guard on (negative cell -> empty visibility)\n");
}
