/* C426 minimap target arrow (Infrastructure #146, 15.11., user probe 52 M7: 'street label mirrored' + 'a dark gradient wedge
 * next to it'). #included by u2_plugin.c inside C315's HUD section (after u2_c383.c). CHI_C426 (runtime getenv, default OFF;
 * =1 on).
 *
 * Findings (runner c424_minimap, GP0 captures at the user's poses, devtest/infra146):
 *  - the label is not mirrored: the converted map (polish_map: D2's overmap turned a quarter, rows = x, columns = z) shows
 *    'Goose Island' exactly as Driver 2's overmap at heading 0 (vertical, bottom to top); the map rotates with the car like
 *    Driver 2's (overmap.c DrawOverheadMap _RotMatrixY(player dir)), so driving east the label reads upside down ('puelsI' =
 *    'Island' turned 180 degrees, not mirrored) and the N arrow points left. Same in Driver 2.
 *  - the dark wedge = Driver 1's own minimap pointer FUN_80055CA0 (never used by Driver 1 itself: 0x800975EC only ever 0),
 *    switched on by C315 for Driver 2's display flag 0x40 (DrawOverheadTarget -> DrawTargetArrow): a subtractive (E1 abr 2)
 *    POLY_G4 band from the player dot out towards the nearest marked target, 0 at the dot, 180 (night 75) at the far end,
 *    capped length: a broad black wedge. Driver 2's DrawTargetArrow (REDRIVER2 overmap.c) is a thin subtractive POLY_G3
 *    (tpage 0x40 = abr 2): base at the player's map position, half width = (player - target) / 8 perpendicular, colour 24,
 *    tip ON the target's map position, colour 64 - a faint narrow triangle pointing at every target with flag 0x40.
 * Fix (on): the 0x40 targets get Driver 2's triangle instead of Driver 1's band: the pointer word stays 0 while the minimap is
 * drawn (kept 1 for Driver 1's full map 0x800967E8, which has no Driver 2 counterpart in Driver 1's look), and per arrow target
 * one G3 (24, 24, 64) in Driver 1's minimap space (FUN_800539C8 = Driver 1's WorldToOverheadMapPositions: (x - px) / scale,
 * (pz - z) / scale, rotated by the player's heading with x 512 / 320, + (448, 190)) is drawn on top of the HUD, clipped to
 * Driver 1's minimap draw area (400, 160)-(495, 219) as Driver 1 / Driver 2 clip their map prims (DR_AREA), E1 abr 2 around it
 * and Driver 1's 0x620 + the full-screen area after it (= the state Driver 1's own pointer leaves); the player dot's white
 * pixel (Driver 1's Rect1 at (448, 190)) again on top of the arrows, as Driver 2 draws its dot after DrawTargetArrow.
 * Host-only (M8): four packets in the HUD hook; the PS1 path = Driver 2's DrawTargetArrow in the guest minimap code (FUN_80055CA0
 * replaced: ~40 instructions, same words). */
static int u2_c426_on(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("CHI_C426"); v = e && *e == '1';
        /* C491 (Infrastructure #172, 18.11., user probe 54: 'minimap target indicator replaced by D2's -> Driver 1's black arrow';
         * rule: Driver 1's UI art stays): CHI_C491=1 (runtime, default OFF) switches C426 off whatever CHI_C426 says -> C315's
         * Driver 1 pointer band FUN_80055CA0 for Driver 2's 0x40 targets (the black arrow of Driver 1's own missions). */
        const char* f = getenv("CHI_C491"); if (f && *f == '1') v = 0;
    }
    return v;
}
static int32_t s_c426_x[U2_C315_N], s_c426_z[U2_C315_N]; static int s_c426_n;   /* D1 positions of this frame's 0x40 targets */
static void u2_c426_add(int32_t x2, int32_t z2) {
    if (s_c426_n < U2_C315_N) { s_c426_x[s_c426_n] = u2_to_d1(x2, 0); s_c426_z[s_c426_n] = u2_to_d1(z2, 1); s_c426_n++; }
}
/* Driver 1's FUN_800539C8 (absolute input, minimap output): world (x, z) -> minimap screen (sx, sy) */
static void u2_c426_w2m(int32_t x, int32_t z, int32_t* sx, int32_t* sy) {
    uint32_t pc = 0x8009B0A4u + 0x18Cu * (psx_mod_read_word(0x80096888u) & 0xFFu);
    int32_t px = (int32_t)psx_mod_read_word(pc + 0xC8u), pz = (int32_t)psx_mod_read_word(pc + 0xD0u);
    uint32_t dir = psx_mod_read_word(pc + 0xF8u) & 0xFFFu;
    int32_t sn = (int16_t)psx_mod_read_half(0x8008EAA8u + dir * 4u), cs = (int16_t)psx_mod_read_half(0x8008EAA8u + dir * 4u + 2u);
    int32_t scale = (int32_t)psx_mod_read_word(0x8008B094u + 0x18u * psx_mod_read_word(0x80096834u));
    if (scale <= 0) scale = 1;
    int32_t m00 = (int16_t)((cs << 9) / 320), m02 = (int16_t)((sn << 9) / 320), m20 = -sn, m22 = cs;
    int32_t mz = (int32_t)psx_mod_read_word(0x80093610u);   /* C494 (#172): exe MZF scales Driver 1's matrix by MZ / 256 */
    if (mz > 0 && mz < 1024) { m00 = m00 * mz >> 8; m02 = m02 * mz >> 8; m20 = m20 * mz >> 8; m22 = m22 * mz >> 8; }
    int32_t vx = (int16_t)((x - px) / scale), vz = (int16_t)((pz - z) / scale);
    *sx = (int32_t)(((int64_t)448 * 4096 + (int64_t)m00 * vx + (int64_t)m02 * vz) >> 12);
    *sy = (int32_t)(((int64_t)190 * 4096 + (int64_t)m20 * vx + (int64_t)m22 * vz) >> 12);
}
static void u2_c426_draw(void) {
    if (!u2_c426_on() || !s_c426_n) return;
    if (psx_mod_read_word(0x80096800u) || !psx_mod_read_word(0x800970A4u) || psx_mod_read_word(0x80096F80u) != 5u
        || psx_mod_read_byte(0x800967DDu) || psx_mod_read_byte(0x80096899u) || psx_mod_read_word(0x800967E8u)) return;   /* the HUD's minimap gates */
    uint32_t kmax = 0x01000000u;
#define C426_K0(a) ((a) && (a) < kmax ? (a) | 0x80000000u : (a))
    uint32_t db = C426_K0(psx_mod_read_word(0x80097530u));
    if (!db || (db >> 24) != 0x80u) return;
    uint32_t prim_raw = psx_mod_read_word(db);
    uint32_t prim = C426_K0(prim_raw), ot = C426_K0(psx_mod_read_word(db + 4u)), start = C426_K0(psx_mod_read_word(db + 8u));
    if ((prim >> 24) != 0x80u || (ot >> 24) != 0x80u) return;
    uint32_t need = 16u + 12u + 8u + 28u * (uint32_t)s_c426_n + 16u;
    uint32_t pbsz = dp_big_prim_buffers_active() ? 0x50000u : 0x1E000u;
    if (start && prim + need > start + pbsz - 0x400u) return;
    uint32_t yb = (psx_mod_read_word(0x80097534u) & 1u) ? 256u : 0u;   /* the buffer being drawn (FUN_8005474C's choice) */
    uint32_t o = psx_mod_read_word(ot) & 0xFFFFFFu, top = psx_mod_read_word(ot) & 0xFF000000u;
    /* built back to front: each packet links to the one drawn after it */
    uint32_t p = prim;
    psx_mod_write_word(p + 4u, 0xE1000620u);                              /* after: Driver 1's state after its pointer */
    psx_mod_write_word(p + 8u, 0xE3000000u | yb << 10);                   /* + the full-screen draw area */
    psx_mod_write_word(p + 12u, 0xE4000000u | (yb + 239u) << 10 | 511u);
    psx_mod_write_word(p, 0x03000000u | o); o = p & 0xFFFFFFu; p += 16u;
    psx_mod_write_word(p + 4u, 0x68FFFFFFu);                              /* the player dot on top of the arrows (D2 order: its */
    psx_mod_write_word(p + 8u, 190u << 16 | 448u);                        /* TILE_1 255 drawn after them) = Driver 1's Rect1 */
    psx_mod_write_word(p, 0x02000000u | o); o = p & 0xFFFFFFu; p += 12u;
    for (int k = 0; k < s_c426_n; k++) {                                  /* overmap.c DrawTargetArrow (flags 1: the minimap) */
        int32_t tx, ty; u2_c426_w2m(s_c426_x[k], s_c426_z[k], &tx, &ty);
        int32_t dx = (448 - tx) / 8, dy = (190 - ty) / 8;
        int32_t v[3][2] = { { 448 + dy, 190 - dx }, { 448 - dy, 190 + dx }, { tx, ty } };
        uint32_t c[3] = { 0x181818u, 0x181818u, 0x404040u };
        for (int i = 0; i < 3; i++) {
            psx_mod_write_word(p + 4u + 8u * (uint32_t)i, (i ? 0u : 0x32000000u) | c[i]);
            psx_mod_write_word(p + 8u + 8u * (uint32_t)i, (uint32_t)(uint16_t)v[i][1] << 16 | (uint16_t)v[i][0]);
        }
        psx_mod_write_word(p, 0x06000000u | o); o = p & 0xFFFFFFu; p += 28u;
    }
    psx_mod_write_word(p + 4u, 0xE1000640u);                              /* abr 2 (subtract), as Driver 2's null tpage 0x40 */
    psx_mod_write_word(p, 0x01000000u | o); o = p & 0xFFFFFFu; p += 8u;
    psx_mod_write_word(p + 4u, 0xE3000000u | (yb + 160u) << 10 | 400u);   /* Driver 1's minimap draw area (E3 / E4 of FUN_8005474C) */
    psx_mod_write_word(p + 8u, 0xE4000000u | (yb + 219u) << 10 | 495u);
    psx_mod_write_word(p + 12u, 0u);
    psx_mod_write_word(p, 0x03000000u | o); o = p & 0xFFFFFFu; p += 16u;
    psx_mod_write_word(ot, top | o);
    psx_mod_write_word(db, (prim_raw & 0xFF000000u) | (p & 0x00FFFFFFu));
#undef C426_K0
}
