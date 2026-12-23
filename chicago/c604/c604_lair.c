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
/* C783 (Infrastructure #303, 03.12., user probe 70 snaps 230106 / 230137: 'no platform spawned' in the secret base): Driver 2 draws
 * its EVENTS outside Havana3DOcclusion (REDRIVER2 main.c DrawEvents(1) / DrawEvents(0) run before Havana3DOcclusion(DrawMapPSX);
 * event.c SetUpEvents GameLevel 1 = FERRY (event[0]), LIFT (event[1], the secret-car platform), DOOR / LIFT_SHAFT / BASEDOOR
 * (havanaFixed[0..2], FixedEvents with EventCop collision). Deep inside only DrawMapPSX's default list goes; C604_DEEP pointed
 * every model below C604NULL at C604NULL, the event stand-ins too: the lift platform and its shaft vanished (the Mini stood 'on a
 * ledge' over the pit, collision gone with them). CHI_C783=1 (runtime, default OFF): the deep hide skips the Havana event models
 * (indices of the converted Havana level = Driver 2's: c528_secret.c already uses LIFT 1507 / BASEDOOR 1493). Host-only words
 * (M8: the same table walk in guest code later). */
static int c783_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C783"); v = e && *e == '1'; } return v; }
static int c783_keep(uint32_t i) {
    return c783_on() && (i == 1023u || i == 1476u || i == 1485u || i == 1493u || i == 1507u);   /* LIFT_SHAFT FERRY DOOR BASEDOOR LIFT */
}
static void c604_sky_back(void) {                                          /* Driver 1's DrawSkyDome entry words */
    if (psx_mod_read_word(0x80050024u) == 0x03E00008u && psx_mod_read_word(0x80050028u) == 0u) {
        psx_mod_write_code_word(0x80050024u, 0x27BDFFC0u); psx_mod_write_code_word(0x80050028u, 0xAFB00030u);
    }
}
static void c604_deep(int want, int sky) {                                  /* sky (C918): hide the world but keep the sky dome */
    uint32_t lo = 0u, hi = s_c604_first - 1u;                              /* 0 .. C604NULL - 1 */
    if (want) {
        for (uint32_t i = lo; i < hi; i++) {
            if (c783_keep(i)) continue;                                    /* C783: Driver 2's events are drawn by DrawEvents */
            uint32_t a = s_c604_tab + 4u * i, v = psx_mod_read_word(a);
            if (v == s_c604_null) continue;
            s_c604_save[i] = v;                                            /* the engine's latest value */
            if (v) psx_mod_write_word(a, s_c604_null);
        }
        if (sky) c604_sky_back();
        else if (psx_mod_read_word(0x80050024u) == 0x27BDFFC0u && psx_mod_read_word(0x80050028u) == 0xAFB00030u) {
            psx_mod_write_code_word(0x80050024u, 0x03E00008u); psx_mod_write_code_word(0x80050028u, 0u);
        }
        s_c604_hid = 1;
    } else if (s_c604_hid) {
        for (uint32_t i = lo; i < hi; i++) {
            uint32_t a = s_c604_tab + 4u * i;
            if (psx_mod_read_word(a) == s_c604_null) psx_mod_write_word(a, s_c604_save[i]);
        }
        c604_sky_back();
        s_c604_hid = 0;
    }
}
/* C798 (#303, user probe 70 snap 20261203-230106: FPS 21 / EMU 68 % in the secret-base hall): every hidden object (deep hide,
 * levels Driver 2 would not draw) still points at C604NULL, whose sphere 4017 passes Driver 1's cell-loop cull_objects
 * (FUN_8002C8FC) almost always -> listed, matrix set up, 21 vertices transformed, 12 collapsed polygons sorted, per object, per
 * frame. Driver 2 never lists them (DrawMapPSX walks only the camera's level). Driver 1's cell loop skips a model whose shape
 * flags carry 0x10 before cull_objects (D1: 'not drawn', the invisible-wall flag). CHI_C798=1 (runtime, default OFF): C604NULL
 * gets flag 0x10 -> hidden objects cost one flag test. C604NULL has no collision boxes (unchanged). PS1 (M8): a flag bit in the
 * level data (the converter can set it). */
static void c798_frame(void) {
    static int on = -1; if (on < 0) { const char* e = getenv("CHI_C798"); on = e && *e == '1'; }
    if (!on || !s_c604_null) return;
    uint32_t f = psx_mod_read_word(s_c604_null);
    if (!(f & 0x10u)) {
        psx_mod_write_word(s_c604_null, f | 0x10u);
        static int logs; if (logs++ < 4) fprintf(stdout, "driver.chicago: C798 C604NULL flags %08X -> %08X: hidden objects skipped before cull_objects\n", (unsigned)f, (unsigned)(f | 0x10u));
    }
}
/* C918 (Infrastructure #425, 23.12., user probe 84 snaps 184250 / 184252 / 184253: 'theres walls missing'): a lair copy of an INSTANCE model
 * borrows vertices / group planes / collision from its source model. Driver 1 resolves that once, when the in-memory models load
 * (FUN_80052434); a source kept in area memory is not there yet, so the copy points at an empty record: nothing drawn (the walls do
 * hold the car without this switch: pushed ON / OFF, same stop),
 * and (deep inside no sky, no clear) the last frames' pixels stay in the hole. Two rooms: level 15 model 201 (source 193) and
 * level 10 model 253 (source 256). Driver 2 resolves it when the area loads (REDRIVER2 spool.c:667-691,
 * parentmodel->vertices / normals / point_normals / collision_block). CHI_C918=1 (runtime, default OFF): the copy takes the source's
 * resolved pointers (+0x10 / +0x18 / +0x1C / +0x20) while the source is resident, else it points at C604NULL. Guest RAM words only (PS1: the same 4 lw / sw after an area load). */
static int c918_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C918"); v = e && *e == '1'; } return v; }
static int c918_ok(uint32_t k) {                                           /* 1 = copy k is usable */
    uint32_t a = s_c604_ptr[k]; int src = (int16_t)psx_mod_read_half(a + 4u);
    if (src < 0 || (uint32_t)src >= s_c604_first - 1u) return 1;           /* own geometry */
    uint32_t p = psx_mod_read_word(s_c604_tab + 4u * (uint32_t)src);
    if (p == s_c604_null && s_c604_hid) p = s_c604_save[src];              /* hidden by the deep rule: the engine's own pointer */
    if ((p & 0x1FFFFFu) == 0u || p == s_c604_null || (uint16_t)psx_mod_read_half(p + 4u) != 0xFFFFu
        || psx_mod_read_half(p + 0x0Cu) != psx_mod_read_half(a + 0x0Cu) || (psx_mod_read_word(p + 0x10u) & 0x1FFFFFFFu) < 0x10000u) return 0;
    int n = 0;
    for (uint32_t o = 0x10u; o <= 0x20u; o += 4u) {
        if (o == 0x14u) continue;                                          /* the polygons are the copy's own */
        uint32_t w = psx_mod_read_word(p + o);
        if (psx_mod_read_word(a + o) != w) { psx_mod_write_word(a + o, w); n++; }
    }
    if (n) {
        static int logs; if (logs++ < 20) fprintf(stdout, "driver.chicago: C918 lair copy %u (level %d) takes the shape of area model %d at %08X\n",
                                                  (unsigned)(s_c604_first + k), s_c604_lv[k], src, (unsigned)p);
    }
    return 1;
}
/* C918 part 2: Driver 2's v1.1 level choice. The disc's Havana level is the v1.1 one (main.c:2545-2556 autodetect: surface 27 at
 * (-461964, -3823, -124831)); v1.0's position boxes hide the camera's OWN floor on 1344 of 7088 lair cells of 256 units (levels 10
 * and 11, z > -124272 at y 2638..3891 and the corridor at z -131440..-129648). main.c:2618-2676: above y 447 level 17 / 16 (split at
 * x -468500); inside = the surface index under the camera, 25..31 -> level 9..15, 17 (lift shaft) -> 9 and forget; a jump of 2+ levels
 * or another surface (camera behind a wall) keeps the last level and returns 'outside' = the sky dome is drawn. Ours on top: a
 * level refused for 10 frames in a row is taken (teleports), and leaving the box forgets the level. */
static int s_c918_draw = -1, s_c918_ref;
static int c918_levels(int32_t cx, int32_t cy, int32_t cz, int* lo, int* hi, int* deep, int* sky) {
    if (!(cx <= -430044 && cx >= -480278 && cz <= -112814 && cz >= -134323)) { s_c918_draw = -1; s_c918_ref = 0; return 0; }
    int draw;
    if (cy < 447) { draw = cx > -468500 ? 17 : 16; s_c918_draw = draw; s_c918_ref = 0; *sky = 1; }
    else {
        d2sf_load();
        if (!s_d2sf) return 0;
        const uint8_t* pl = d2sf_cell(cx, cz, -cy);
        int t = pl ? le16(pl) : -1;
        *sky = 0;
        if (t == 17) { draw = 9; s_c918_draw = -1; s_c918_ref = 0; }
        else {
            int in = t >= 25 && t <= 31, d = t & 15;
            if (!in && c918b_on()) {
                /* C918B (#425): camera behind a wall and the remembered level is not the car's (teleport, restart, state load: this
                 * memory is not in a state): the whole room was missing. The player's car stands inside, its own floor decides. */
                const uint8_t* cp = d2sf_cell((int32_t)floor(fr32(0x8009B0A4u + 0x18u) / 1.32 - 11158.0), (int32_t)floor(fr32(0x8009B0A4u + 0x20u) / 1.32 - 90171.0),
                                              (int32_t)(fr32(0x8009B0A4u + 0x1Cu) / 1.32) + 60);
                int ct = cp ? le16(cp) : -1, cd = ct & 15;
                if (ct >= 25 && ct <= 31 && (s_c918_draw < 0 || s_c918_draw > 15 || abs(s_c918_draw - cd) >= 2)) { s_c918_draw = cd; s_c918_ref = 0; }
            }
            if (in && (s_c918_draw == -1 || abs(s_c918_draw - d) < 2 || ++s_c918_ref >= 10)) { draw = s_c918_draw = d; s_c918_ref = 0; }
            else if (s_c918_draw == -1) return 0;                          /* no level known yet: the v1.0 rule */
            else { draw = s_c918_draw; *sky = 1; }
        }
    }
    *lo = draw - 1 < 9 ? 9 : draw - 1; *hi = draw + 1 > 15 ? 15 : draw + 1;
    *deep = cy >= 447 && (draw + 1 < 16 || (draw == 15 && cx > -458001));
    return 1;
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
    c798_frame();                                                          /* C798: hidden objects skipped early (CHI_C798) */
    /* Driver 1 camera (y down) -> Driver 2 (Havana centre (-11158, -90171), x 1.32) */
    int32_t x = (int32_t)psx_mod_read_word(0x8008A8F0u), y = (int32_t)psx_mod_read_word(0x8008A8F4u), z = (int32_t)psx_mod_read_word(0x8008A8F8u);
    int32_t cx = (int32_t)((double)x / 1.32) - 11158, cy = (int32_t)((double)y / 1.32), cz = (int32_t)((double)z / 1.32) - 90171;
    int lo, hi, deep;
    int sky = 0;
    if (!c918_on() || !c918_levels(cx, cy, cz, &lo, &hi, &deep, &sky)) { c604_levels(cx, cy, cz, &lo, &hi, &deep); sky = 0; }
    c604_deep(deep && s_c604_deepon, sky);
    int key = lo * 16 + hi + (deep ? 1000 : 0);
    for (uint32_t k = 0; k < s_c604_n; k++) {
        uint32_t want = (s_c604_lv[k] >= lo && s_c604_lv[k] <= hi) ? s_c604_ptr[k] : s_c604_null;
        if (want != s_c604_null && c918_on() && !c918_ok(k)) want = s_c604_null;   /* C918 */
        uint32_t a = s_c604_tab + 4u * (s_c604_first + k);
        if (psx_mod_read_word(a) != want) psx_mod_write_word(a, want);
    }
    if (key != s_c604_cur) {
        static int logs;
        if (logs++ < 40) fprintf(stdout, "driver.chicago: C604 lair levels %d..%d%s (camera D2 %d %d %d)\n", lo, hi, deep ? " deep: no outside world / sky" : "", (int)cx, (int)cy, (int)cz);
        s_c604_cur = key;
    }
}
