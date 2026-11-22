/* C604 lair (Infrastructure #201, 22.11.; user probe 56 F16): Driver 2's Havana3DOcclusion (REDRIVER2 main.c, 'Steven Adams and
 * Andreas Tawn of Havana team') for the secret base. Driver 2 keeps the base's floors in cell sub-lists, levels 9..15, never
 * drawn by DrawMapPSX in play; while the camera is inside x -480278..-430044, z -134323..-112814 it draws the level the camera
 * is in and its neighbours (draw - 1 .. draw + 1, from 9 / 10, up to 15) - from the surface (camera y < 447) only level 15
 * west of x -469500. The converter (CHI_C604_LEV=1) gives those objects per-(level, model) model copies + a C604NULL model
 * (collapsed polygons, no collision) whose first vertex bytes hold 'C604', the first copy index and the copy count per level 9..15.
 * CHI_C604_LAIR=1 (runtime, default OFF): per frame, in a level that carries C604NULL, the copies of every level Driver 2
 * would not draw point at C604NULL (model table), the others at their own data (also their collision: Driver 2 builds its
 * collision list through the same occlusion). Level choice = Driver 2's v1.0 positional rule (main.c Havana3DLevelMode 0;
 * v1.1 asks the surface index, which our runtime does not have) with v1.1's lowest level 9. Not ported: deep inside, Driver 2
 * also skips the outside world and the sky dome. Host-only (M8: a camera-position compare + ~150 table words per level change,
 * guest code later). */
static uint32_t s_c604_tab, s_c604_null, s_c604_first, s_c604_n, s_c604_ptr[512];
static int s_c604_lv[512], s_c604_cur = -2;
static uint32_t c604_model_table(void) {
    uint32_t i0 = psx_mod_read_word(0x800308ECu), i1 = psx_mod_read_word(0x800308F0u);
    if ((i0 >> 16) != 0x3C04u || (i1 >> 16) != 0x2484u) return 0;
    return ((i0 & 0xFFFFu) << 16) + (uint32_t)(int32_t)(int16_t)(i1 & 0xFFFFu);
}
static int c604_find(void) {
    uint32_t tab = c604_model_table();
    if (!tab) return 0;
    for (uint32_t i = 2047u; i >= 1000u; i--) {
        uint32_t mp = psx_mod_read_word(tab + 4u * i);
        if ((mp & 0x1FFFFFu) == 0u) continue;                              /* table entries are kuseg (0x0013A094) or mod memory */
        uint32_t v = psx_mod_read_word(mp + 0x10u);                        /* the vertex block (offset or resolved pointer) */
        uint32_t vp = (v & 0x1FFFFFFFu) >= 0x10000u ? (0x80000000u | (v & 0x1FFFFFFFu)) : mp + v;   /* resolved at load = absolute */
        if ((vp & 0x1FFFFFu) == 0u || psx_mod_read_word(vp) != 0x34303643u) continue;   /* 'C604' */
        uint32_t first = (uint32_t)psx_mod_read_half(vp + 4u), n = 0;
        int cnt[7];
        for (int l = 0; l < 7; l++) { uint32_t h = (uint32_t)psx_mod_read_half(vp + 6u + 2u * (uint32_t)l); cnt[l] = (int)h; n += h; }
        if (first != i + 1u || n == 0u || n > 512u) return 0;
        s_c604_tab = tab; s_c604_null = mp; s_c604_first = first; s_c604_n = n;
        uint32_t k = 0;
        for (int l = 0; l < 7; l++)
            for (int j = 0; j < cnt[l]; j++, k++) {
                s_c604_lv[k] = 9 + l;
                s_c604_ptr[k] = psx_mod_read_word(tab + 4u * (first + k));
            }
        s_c604_cur = -2;
        fprintf(stdout, "driver.chicago: C604 lair: C604NULL %u, %u copies (levels 9..15: %d %d %d %d %d %d %d)\n", (unsigned)i,
                (unsigned)n, cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], cnt[5], cnt[6]);
        return 1;
    }
    return 0;
}
/* Driver 2 Havana3DOcclusion, v1.0 rule -> visible level range [lo, hi] (lo > hi = none) */
static void c604_levels(int32_t cx, int32_t cy, int32_t cz, int* lo, int* hi, int* deep) {
    *lo = 1; *hi = 0; *deep = 0;
    if (!(cx <= -430044 && cx >= -480278 && cz <= -112814 && cz >= -134323)) return;
    int draw = 10;
    if (cy < 447) draw = cx > -469500 ? 17 : 16;
    else if (cx < -453093 && cx > -457217 && cz < -123393 && cz > -127493 && cy < 3955) {
        if (cy < 1245) draw = 15; else if (cy < 2001) draw = 14; else if (cy < 3071) draw = 13;
    } else {
        draw = 15;
        if (cy >= 1730) {
            draw = 14;
            if (cy >= 2500) {
                draw = 13;
                if (cz < -120000) {
                    draw = 12;
                    if (cy >= 3300 && cx >= -458108) draw = 10;
                }
            }
        }
    }
    int l0 = draw - 1; if (l0 < 9) l0 = 9;
    int l1 = draw + 1; if (l1 > 15) l1 = 15;
    *lo = l0; *hi = l1;
    /* main.c: the default list + DrawSkyDome only when the level loop reaches 16 (draw >= 15) and not draw 15 east of -458001 */
    if (cy >= 447 && (draw + 1 < 16 || (draw == 15 && cx > -458001))) *deep = 1;
}
/* Driver 2 main.c Havana3DOcclusion, deep inside (return 0): DrawMapPSX's default list is not drawn and main.c skips DrawSkyDome.
 * CHI_C604_DEEP=1 (with CHI_C604_LAIR): every other model-table entry points at C604NULL (the base copies stay) and Driver 1's
 * DrawSkyDome (0x80050024) returns at once (jr ra / nop); a pointer the spooler writes meanwhile is kept and re-hidden, so the
 * restore always puts back the engine's latest value. Driver 1 clears no frame either (= Driver 2's isbg 0). */
static int s_c604_deepon = -1, s_c604_hid;
static uint32_t s_c604_save[2048];
static void c604_deep(int want) {
    uint32_t lo = 0u, hi = s_c604_first - 1u;                              /* 0 .. C604NULL - 1 */
    if (want) {
        for (uint32_t i = lo; i < hi; i++) {
            uint32_t a = s_c604_tab + 4u * i, v = psx_mod_read_word(a);
            if (v == s_c604_null) continue;
            s_c604_save[i] = v;                                            /* the engine's latest value */
            if (v) psx_mod_write_word(a, s_c604_null);
        }
        if (psx_mod_read_word(0x80050024u) == 0x27BDFFC0u && psx_mod_read_word(0x80050028u) == 0xAFB00030u) {
            psx_mod_write_code_word(0x80050024u, 0x03E00008u); psx_mod_write_code_word(0x80050028u, 0u);
        }
        s_c604_hid = 1;
    } else if (s_c604_hid) {
        for (uint32_t i = lo; i < hi; i++) {
            uint32_t a = s_c604_tab + 4u * i;
            if (psx_mod_read_word(a) == s_c604_null) psx_mod_write_word(a, s_c604_save[i]);
        }
        if (psx_mod_read_word(0x80050024u) == 0x03E00008u && psx_mod_read_word(0x80050028u) == 0u) {
            psx_mod_write_code_word(0x80050024u, 0x27BDFFC0u); psx_mod_write_code_word(0x80050028u, 0xAFB00030u);
        }
        s_c604_hid = 0;
    }
}
static void c604_lair_frame(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C604_LAIR"); on = e && *e == '1'; e = getenv("CHI_C604_DEEP"); s_c604_deepon = e && *e == '1'; }
    if (!on) return;
    static uint32_t retry;
    if (s_c604_null) {                                                     /* still this level? */
        if (psx_mod_read_word(s_c604_tab + 4u * (s_c604_first - 1u)) != s_c604_null) { s_c604_null = 0; s_c604_n = 0; s_c604_hid = 0; }
    }
    if (!s_c604_null) { if ((retry++ & 63u) == 0u) c604_find(); if (!s_c604_null) return; }
    /* Driver 1 camera (y down) -> Driver 2 (Havana centre (-11158, -90171), x 1.32) */
    int32_t x = (int32_t)psx_mod_read_word(0x8008A8F0u), y = (int32_t)psx_mod_read_word(0x8008A8F4u), z = (int32_t)psx_mod_read_word(0x8008A8F8u);
    int32_t cx = (int32_t)((double)x / 1.32) - 11158, cy = (int32_t)((double)y / 1.32), cz = (int32_t)((double)z / 1.32) - 90171;
    int lo, hi, deep;
    c604_levels(cx, cy, cz, &lo, &hi, &deep);
    c604_deep(deep && s_c604_deepon);
    int key = lo * 16 + hi + (deep ? 1000 : 0);
    for (uint32_t k = 0; k < s_c604_n; k++) {
        uint32_t want = (s_c604_lv[k] >= lo && s_c604_lv[k] <= hi) ? s_c604_ptr[k] : s_c604_null;
        uint32_t a = s_c604_tab + 4u * (s_c604_first + k);
        if (psx_mod_read_word(a) != want) psx_mod_write_word(a, want);
    }
    if (key != s_c604_cur) {
        static int logs;
        if (logs++ < 40) fprintf(stdout, "driver.chicago: C604 lair levels %d..%d%s (camera D2 %d %d %d)\n", lo, hi, deep ? " deep: no outside world / sky" : "", (int)cx, (int)cy, (int)cz);
        s_c604_cur = key;
    }
}
