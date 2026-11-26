/* C565 map scroll (Infrastructure #190 r2, 20.11.; user probe 55: 'map menu scrolling in Las Vegas drops FPS a lot'; Strategy:
 * scroll the previous frame and load only the newly exposed tiles, identical picture, 60 fps). #included by driver_chicago.c.
 *
 * Measured first (runner c565_pan, Las Vegas pause map, d-pad up / down, software headless): a pan frame costs 2 vblanks of guest
 * time (FPS(guest) 32). Code pokes while panning: LoadMapTile's LoadImage call skipped -> 59.9; the cache copy (DCAC) or the
 * out-of-map byte fill skipped -> 32-33: the per-tile LoadImage (libgpu 0x80074404: queue + transfer of the 8 x 32 tile) is the
 * cost, ~90 tiles per pan frame. Driver 2 (overmap.c DrawFullscreenMap / LoadMapTile) also reloads every visible tile per frame.
 *
 * CHI_C565_SCROLL=1 (runtime, default OFF; needs the exe groups C483 + C511: the MAPC D2 branch and the decoded-tile cache): a pan
 * frame copies the other draw buffer (the previous map frame) shifted by the layout change with ONE GP0 0x80 VRAM copy, blacks the
 * overlay areas (player marker / compass zone +-48 px, the 'Press Any Button' band) and draws only the tiles that are not fully
 * inside the copied area or touch those areas (paper GT4 + LoadMapTile + map FT4 = Driver 1's own tile code).
 * Guest code = runtime code words (interpreted; M8 list): Driver 1's full map 0x80057AE4 has blocks only CITY 0 / 1 / 5 run (city-1
 * layout 0x80057BE8 19 w, city-0/5 and city-1 tile corners 0x80057CD4 7 w / 0x80057CF8 10 w, their FT4 UVs 0x80057EE0 7 w /
 * 0x80057F08 9 w); while CITY 3 is loaded they hold
 *   TST  (0x80057BE8; hook 0x80057D34 'j TST; andi v1, s0, 0x40'): CACHE (0x80093618) != 0 -> the latched mask word of the outer
 *        tile index 0x44(sp), bit = the inner index s6; set -> skip the tile (loop registers stored as the draw path does,
 *        j 0x80057F60); else Driver 1's tile code;
 *   SCRS (0x80057CD4.. over the 4 other blocks; hook = MAPC's D2 tail 0x8008A528 'j 0x80057c5c' -> 'j SCRS', its delay slot already
 *        doubled v0): key = (2 fp & 0xFFFF) | l50 << 16 -> DONE[b] (b = the buffer being drawn); the plugin's plan for b with the
 *        same key -> SC = its mask + DrawOTag(its prims: the copy + 2 black TILEs); else SC = the all-zero mask.
 * Header in front of the C511 cache (CACHE - 0x100): +0 SC, +0x10 zero-mask pointer, +0x20 + 16 b: DONE, PKEY, PMASK, POT,
 * +0x40 the zero mask (32 words).
 * The plugin plans both buffers every vblank from DONE[other] (= the complete frame in the other buffer): dx = fp - fp', dy = l50' -
 * l50, copy rect, dirty areas, per-tile mask. No plan while a mission target is shown (its triangle spans the map), for a change
 * over 384 / 192 px or maps over 32 x 32 tiles, or shifts that are not multiples of 4 px: the GPU's 4 x 4 dither pattern is tied to
 * the screen position, a copy by 13 px left every copied gouraud pixel one dither step (+-8) off the full frame (measured, Chicago A/B);
 * so the d-pad pan steps 12 / 12 / 12 / 12 / 16 px across (= Driver 2's 8 map px x 1.6 = 12.8 on average; C483 13), 8 px down
 * (CHI_C565_MOD4=0: any shift).
 * Driver 1's words go back whenever CITY is not 3. LA (CITY 3, no Driver 2 map) runs TST with CACHE 0 = unchanged.
 * PS1 path (M8): the same words from the exe of a Driver 2 city build + the plan arithmetic in guest code. */
static int c565s_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C565_SCROLL"); v = e && *e == '1'; } return v; }
static int c565s_mod4(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C565_MOD4"); v = !(e && *e == '0'); } return v; }   /* (default on with the scroll) */
/* devtest/infra190/c565s/gen.py (exe_patches.asm) */
static const uint32_t k_c565_a[19] = { /* 80057BE8 */ 0x8F99CEA8u, 0x8FAF0044u, 0x1320000Eu, 0x000F7880u, 0x8F38FF00u, 0x00000000u, 0x01F87821u, 0x8DEF0000u, 0x00000000u, 0x02CF7806u, 0x31EF0001u, 0x11E00005u, 0xAFA70058u, 0xAFA8005Cu, 0xAFA90060u, 0x08015FD8u, 0xAFAA0064u, 0x08015F4Fu, 0x2465003Fu };
static const uint32_t k_c565_b1[7] = { /* 80057CD4 */ 0x8F99CEA8u, 0x8FB80040u, 0x1320008Fu, 0x3C030009u, 0x8C637534u, 0x08015F3Eu, 0x3041FFFFu };
static const uint32_t k_c565_b2[10] = { /* 80057CF8 */ 0x0018C400u, 0x00380825u, 0x30630001u, 0x00031900u, 0x00791821u, 0xAC61FF20u, 0x8C78FF24u, 0x8F24FF10u, 0x08015FB8u, 0x8C65FF28u };
static const uint32_t k_c565_c1[7] = { /* 80057EE0 */ 0x17010010u, 0x8C66FF2Cu, 0xAFA20058u, 0xAFA9005Cu, 0xAFAA0060u, 0x08015FC2u, 0xAF25FF00u };
static const uint32_t k_c565_c2[9] = { /* 80057F08 */ 0x0C01D1A1u, 0x00C02021u, 0x8FA20058u, 0x8FA9005Cu, 0x8FAA0060u, 0x08015F17u, 0x00000000u, 0x08015F17u, 0xAF24FF00u };
static const uint32_t k_c565_hook[2] = { /* 80057D34 */ 0x08015EFAu, 0x32030040u };
static const uint32_t k_c565_mapc[1] = { /* 8008A528 */ 0x08015F35u };
static const uint32_t k_c565_a_o[19] = { /* 80057BE8 */ 0x8FA3001Cu, 0x00000000u, 0x28620079u, 0x1440000Au, 0x00000000u, 0x28620104u, 0x10400005u, 0x240BFF74u, 0x24020078u, 0x00431023u, 0x08015F09u, 0xAFA20040u, 0x08015F09u, 0xAFAB0040u, 0xAFA00040u, 0x8FAC003Cu, 0x24020200u, 0x08015F17u, 0x004C1023u };
static const uint32_t k_c565_b1_o[7] = { /* 80057CD4 */ 0x02BE8821u, 0x8FAC0048u, 0x8FAB0040u, 0x022A9821u, 0x018B8021u, 0x08015F4Du, 0x02099021u };
static const uint32_t k_c565_b2_o[10] = { /* 80057CF8 */ 0x8FAC0048u, 0x8FAB0040u, 0x00000000u, 0x018B8821u, 0x8FAC0038u, 0x02299821u, 0x01951023u, 0x005E8021u, 0x08015F4Du, 0x020A9021u };
static const uint32_t k_c565_c1_o[7] = { /* 80057EE0 */ 0xA097000Cu, 0xA080000Du, 0xA0880014u, 0xA0800015u, 0xA097001Cu, 0xA087001Du, 0x08015FD2u };
static const uint32_t k_c565_c2_o[9] = { /* 80057F08 */ 0xA097000Cu, 0xA087000Du, 0xA0970014u, 0xA0800015u, 0xA088001Cu, 0xA087001Du, 0xA0880024u, 0x08015FD3u, 0xA0800025u };
static const uint32_t k_c565_hook_o[2] = { /* 80057D34 */ 0x32030040u, 0x2465003Fu };
static const uint32_t k_c565_mapc_o[1] = { /* 8008A528 */ 0x08015F17u };
static const struct { uint32_t a; const uint32_t* w; const uint32_t* o; int n; } k_c565_sites[7] = {
    { 0x80057BE8u, k_c565_a, k_c565_a_o, 19 }, { 0x80057CD4u, k_c565_b1, k_c565_b1_o, 7 }, { 0x80057CF8u, k_c565_b2, k_c565_b2_o, 10 },
    { 0x80057EE0u, k_c565_c1, k_c565_c1_o, 7 }, { 0x80057F08u, k_c565_c2, k_c565_c2_o, 9 },
    { 0x80057D34u, k_c565_hook, k_c565_hook_o, 2 }, { 0x8008A528u, k_c565_mapc, k_c565_mapc_o, 1 } };   /* code first, hooks last */
static int s_c565_in, s_c565_bad;
static int c565_words_are(int patched) {
    for (int s = 0; s < 7; s++)
        for (int i = 0; i < k_c565_sites[s].n; i++)
            if (psx_mod_read_word(k_c565_sites[s].a + 4u * (uint32_t)i) != (patched ? k_c565_sites[s].w[i] : k_c565_sites[s].o[i])) return 0;
    return 1;
}
static void c565_write_all(int patched) {
    if (patched) { for (int s = 0; s < 7; s++) for (int i = 0; i < k_c565_sites[s].n; i++) psx_mod_write_code_word(k_c565_sites[s].a + 4u * (uint32_t)i, k_c565_sites[s].w[i]); }
    else { for (int s = 6; s >= 0; s--) for (int i = 0; i < k_c565_sites[s].n; i++) psx_mod_write_code_word(k_c565_sites[s].a + 4u * (uint32_t)i, k_c565_sites[s].o[i]); }
}
/* every vblank: the words in while CITY 3 runs (the map can only open in a level), Driver 1's words otherwise */
static void c565_install(void) {
    int want = c565s_on() && psx_mod_game_started() && psx_mod_read_word(0x80096834u) == 3u;
    if (want && !s_c565_in) {
        if (s_c565_bad) return;
        if (!c565_words_are(0)) {
            s_c565_bad = 1;
            fprintf(stdout, "driver.chicago: C565 scroll off: the exe's full-map words differ (needs the C483 + C511 exe groups)\n"); fflush(stdout);
            return;
        }
        c565_write_all(1); s_c565_in = 1;
        fprintf(stdout, "driver.chicago: C565 map scroll words in (CITY 3)\n"); fflush(stdout);
    } else if (!want && s_c565_in) {
        c565_write_all(0); s_c565_in = 0;
        fprintf(stdout, "driver.chicago: C565 map scroll words out\n"); fflush(stdout);
    } else if (want && s_c565_in && psx_mod_read_word(0x8008A528u) != k_c565_mapc[0]) {
        c565_write_all(1);                                     /* (a restored state: the words again) */
    }
}
static uint32_t s_c565_mask, s_c565_ot;                 /* guest memory: 4 mask slots (32 w); GPU-DMA memory: 4 prim slots */
static uint32_t s_c565_ptag[2], s_c565_slot[2] = { 9u, 9u };
static int s_c565_open, s_c565_tgt, s_c565_log;
static void c565_rw(uint32_t a, uint32_t v) { if (psx_mod_read_word(a) != v) psx_mod_write_word(a, v); }
/* every vblank from c172_map_vblank (after the layout words): open / d2, the next frame's layout, the marker X / Y, the cache */
static void c565_plan(int open, int d2, int32_t fp, int32_t l50, int32_t sx, int32_t sy, int32_t w, int32_t h, int32_t X, int32_t Y,
                      uint32_t cache) {
    if (!s_c565_in || !cache || !open || !d2) { s_c565_open = 0; return; }
    uint32_t H = cache - 0x100u, zmask = H + 0x40u;      /* (the zero mask: 32 words of the header) */
    int tgt = psx_mod_read_word(0x800975ECu) != 0u && psx_mod_read_word(0x800975DCu) != 0u;
    if (!s_c565_open || tgt != s_c565_tgt) {             /* the map opened (both buffers hold other pictures) / a target came or went */
        for (uint32_t k = 0; k < 32u; k++) psx_mod_write_word(zmask + 4u * k, 0u);
        psx_mod_write_word(H + 0x10u, zmask);
        psx_mod_write_word(H, zmask);
        for (uint32_t b = 0; b < 2u; b++) {
            psx_mod_write_word(H + 0x20u + 16u * b, 0xFFFFFFFFu); psx_mod_write_word(H + 0x24u + 16u * b, 0xFFFFFFFEu);
            s_c565_ptag[b] = 0u; s_c565_slot[b] = 9u;
        }
        s_c565_open = 1; s_c565_tgt = tgt;
    }
    if (!s_c565_mask) s_c565_mask = psx_mod_alloc_guest_memory(4u * 128u, 16u);
    if (!s_c565_ot) s_c565_ot = psx_mod_alloc_gpu_dma_memory(4u * 0x60u, 16u);
    if (!s_c565_mask || !s_c565_ot) {                      /* (no plans: every frame stays a full frame, SC = the zero mask) */
        if (!s_c565_log++) fprintf(stdout, "driver.chicago: C565 scroll: no memory (mask %08X ot %08X)\n", (unsigned)s_c565_mask, (unsigned)s_c565_ot);
        return;
    }
    int32_t m = h >> 5, n = w >> 5;
    uint32_t key = ((uint32_t)(2 * fp) & 0xFFFFu) | ((uint32_t)l50 << 16);
    uint32_t sc = psx_mod_read_word(H);
    for (uint32_t b = 0; b < 2u; b++) {
        uint32_t kd = psx_mod_read_word(H + 0x20u + 16u * (b ^ 1u));
        int32_t fpo = (int16_t)(kd & 0xFFFFu) / 2, l50o = (int32_t)kd >> 16;
        int32_t dx = fp - fpo, dy = l50o - l50;
        /* (dx, dy) = (0, 0): no plan = a full frame: Driver 1 anchors the paper texture to the SCREEN (the paper GT4's u / v =
         * tile x / y & 0x40), so a copied frame keeps the old paper phase under the map (+-8, one 5-bit step); the full frames when
         * the pan stops make the standing picture Driver 1's own (both buffers, before MDRW's static skip) */
        int ok = kd != 0xFFFFFFFFu && kd != key && !tgt && m > 0 && m <= 32 && n > 0 && n <= 32 && dx > -384 && dx < 384 && dy > -192 && dy < 192
                 && !(c565s_mod4() && ((dx | dy) & 3)) && !getenv("CHI_C565_NOPLAN")   /* (test aid: words in, no plans) */
                 && !chi_c642_flipx();                    /* #215 C642: the mirrored map = full frames (the copy would shift the wrong way) */
        if (!ok) { c565_rw(H + 0x24u + 16u * b, 0xFFFFFFFEu); s_c565_ptag[b] = 0u; continue; }
        uint32_t tag = (key ^ (kd * 2654435761u)) | 1u;      /* (the plan depends on this key and the other buffer's) */
        if (s_c565_ptag[b] == tag && psx_mod_read_word(H + 0x24u + 16u * b) == key) continue;   /* (unchanged) */
        uint32_t s = 0;                                       /* a slot no running frame can be using */
        while (s < 4u && (s == s_c565_slot[0] || s == s_c565_slot[1] || s_c565_mask + 128u * s == sc)) s++;
        if (s >= 4u) continue;
        uint32_t mk = s_c565_mask + 128u * s, otk = ((s_c565_ot + 0x60u * s) & 0x00FFFFFFu) | 0x80000000u;
        int32_t X0 = dx > 0 ? dx : 0, X1 = dx < 0 ? 512 + dx : 512, Y0 = dy > 0 ? dy : 0, Y1 = dy < 0 ? 240 + dy : 240;
        /* dirty: the 'Press Any Button' text (FUN_8005C8F4 at y 210: rows 204..228, x 24..488) where it is drawn now and where
         * the copy put the old one; the player overlays: marker FT4 (+-4), FUN_800585D8's 3 lines + FUN_80053C88's N 30 px along
         * the city's north angle (0x8008B268[CITY], sine table 0x8008EAA8), +-12 */
        int32_t bt0 = 204 + (dy < 0 ? dy : 0), bt1 = 228 + (dy > 0 ? dy : 0), bx0 = 24 + (dx < 0 ? dx : 0), bx1 = 488 + (dx > 0 ? dx : 0);
        if (bt0 < 0) bt0 = 0;
        if (bt1 > 240) bt1 = 240;
        if (bx0 < 0) bx0 = 0;
        if (bx1 > 512) bx1 = 512;
        uint32_t na = psx_mod_read_half(0x8008B268u + 2u * 3u) & 0xFFFu;
        int32_t nx = (int16_t)psx_mod_read_half(0x8008EAA8u + 4u * na) * 15 >> 11, ny = (int16_t)psx_mod_read_half(0x8008EAA8u + 4u * na + 2u) * 15 >> 11;
        int32_t mx0 = (nx < 0 ? X + nx : X) - 12, mx1 = (nx > 0 ? X + nx : X) + 12, my0 = (ny < 0 ? Y + ny : Y) - 12, my1 = (ny > 0 ? Y + ny : Y) + 12;
        int ndraw = 0;
        for (int32_t i = 0; i < 32; i++) {
            uint32_t bits = 0u;
            if (i < n)
                for (int32_t j = 0; j < m; j++) {
                    int32_t x0 = fp + j * sx, x1 = x0 + sx, y0 = w - l50 - i * sy, y1 = y0 + sy;
                    int32_t vx0 = x0 < 0 ? 0 : x0, vx1 = x1 > 512 ? 512 : x1, vy0 = y0 < 0 ? 0 : y0, vy1 = y1 > 240 ? 240 : y1;
                    if (vx1 <= vx0 || vy1 <= vy0) { bits |= 1u << j; continue; }   /* (off screen: nothing to draw) */
                    int inside = vx0 >= X0 && vx1 <= X1 && vy0 >= Y0 && vy1 <= Y1;   /* (its visible part comes with the copy) */
                    int dirty = (x0 < mx1 && x1 > mx0 && y0 < my1 && y1 > my0) || (x0 < bx1 && x1 > bx0 && y0 < bt1 && y1 > bt0);
                    if (inside && !dirty) bits |= 1u << j;
                    else ndraw++;
                }
            psx_mod_write_word(mk + 4u * (uint32_t)i, bits);
        }
        /* prims: the GP0 0x80 copy + 2 black TILEs (draw-offset relative). Absolute VRAM: a frame built while the buffer word
         * 0x80097534 & 1 = b draws (immediate DrawPrim) into the half at y = 256 (b ^ 1) (measured: the other half was black) */
        uint32_t p = otk, q = otk + 20u;
        psx_mod_write_word(p + 0u, 4u << 24 | (q & 0x00FFFFFFu));
        psx_mod_write_word(p + 4u, 0x80000000u);
        uint32_t pb = getenv("CHI_C565_NOFLIP") ? b : b ^ 1u;     /* (test aid) */
        psx_mod_write_word(p + 8u, (uint32_t)(256 * (int32_t)(pb ^ 1u) + Y0 - dy) << 16 | (uint32_t)(X0 - dx));
        psx_mod_write_word(p + 12u, (uint32_t)(256 * (int32_t)pb + Y0) << 16 | (uint32_t)X0);
        psx_mod_write_word(p + 16u, (uint32_t)(Y1 - Y0) << 16 | (uint32_t)(X1 - X0));
        {
            int32_t tx0 = mx0 < 0 ? 0 : mx0, tx1 = mx1 > 512 ? 512 : mx1, ty0 = my0 < 0 ? 0 : my0, ty1 = my1 > 240 ? 240 : my1;
            if (tx1 <= tx0 || ty1 <= ty0) { tx0 = ty0 = 0; tx1 = ty1 = 1; }
            psx_mod_write_word(q + 0u, 3u << 24 | ((q + 16u) & 0x00FFFFFFu));
            psx_mod_write_word(q + 4u, 0x60000000u);
            psx_mod_write_word(q + 8u, (uint32_t)ty0 << 16 | (uint32_t)tx0);
            psx_mod_write_word(q + 12u, (uint32_t)(ty1 - ty0) << 16 | (uint32_t)(tx1 - tx0));
            q += 16u;
        }
        psx_mod_write_word(q + 0u, 3u << 24 | 0x00FFFFFFu);
        psx_mod_write_word(q + 4u, 0x60000000u);
        psx_mod_write_word(q + 8u, (uint32_t)bt0 << 16 | (uint32_t)bx0);
        psx_mod_write_word(q + 12u, (uint32_t)(bt1 - bt0) << 16 | (uint32_t)(bx1 - bx0));
        psx_mod_write_word(H + 0x28u + 16u * b, mk);
        psx_mod_write_word(H + 0x2Cu + 16u * b, otk);
        psx_mod_write_word(H + 0x24u + 16u * b, key);           /* (the key last) */
        s_c565_ptag[b] = tag; s_c565_slot[b] = s;
        if (s_c565_log < 12) {
            s_c565_log++;
            fprintf(stdout, "driver.chicago: C565 plan b%u key %08X dx %d dy %d copy %d,%d-%d,%d text %d..%d marker %d,%d box %d,%d-%d,%d: %d visible tiles drawn\n",
                    (unsigned)b, (unsigned)key, (int)dx, (int)dy, (int)X0, (int)Y0, (int)X1, (int)Y1, (int)bt0, (int)bt1, (int)X, (int)Y,
                    (int)mx0, (int)my0, (int)mx1, (int)my1, ndraw);
            fflush(stdout);
        }
    }
}
