/* C857 (Infrastructure #367, 12.12., user: a car select carousel with car pictures like Driver 1 PC). #included by
 * driver_chicago.c (uses its car menu statics: s_cm_*, s_cars, s_grp, CarGroup, cm_* helpers, vram_upload, c287_* helpers).
 * Runtime switch CHI_C857=1 (default OFF; off = the C172 list exactly as before). Pictures: package CHI_C857_PICS=1
 * (build_package runs chicago/c857_carpics.py over the packaged car packs -> assets/c857/<pack stem>.pic, made on the
 * player's PC from the player's discs; NOTES 'C857 car carousel').
 *
 * Screen 2 (a city's cars) becomes a carousel: one car per page (CM_ROWS = 1, so Driver 1's row handler keeps one row and
 * the C172 page turn = LEFT / RIGHT with wrap-around and Driver 1's cursor sound C167), the picture in the middle, the name
 * row under it, the title 'Miami cars  3 / 17' above, a small hint line at the bottom. Cross on the name = the C172 pick
 * (page = car). The Driver 1 beta cars (C704 group, city 7) join Miami's carousel at its end (their group is not listed).
 *
 * Drawing: at FRONTEND's frame present (C308's VSync entry hook, ra 0x801C1200: the frame's OT complete, before DrawOTag),
 * the picture (8-bit texture + 256-colour CLUT) is uploaded to free frontend VRAM when the slot does not hold it, and three
 * nodes (at the frame's free primitive pointer) are linked into the frame's OT right AFTER the menu background quad drawn
 * last (CLUT 0x403C / 0x407C): a raw-texture semi-transparent POLY_FT4 (own 8-bit tpage, texel 0 = transparent, STP texels = the soft ground shadow subtracted, 2 lines per row), DR_TPAGE (the
 * background quad's page back) - so the picture lies on
 * the background and under every text / wipe / shutter prim Driver 1 draws later (C308's lesson). Nothing is linked when
 * the OT has no background quad, during a wipe (BLNKW != 0) or a pending screen change.
 *
 * Memory: the PS1 path keeps three pictures (current, previous, next) of the open city in RAM (3 x 18,828 B = 55 KB),
 * reads a neighbour when it becomes one, drops all three when the city's carousel closes; one VRAM slot (88 x 104
 * halfwords + one 256-entry CLUT row = 18.8 KB). The host mirrors exactly that policy (cache log 'C857 cache').
 * Host-only (M8): the plugin's file reads, upload and OT link; PS1 path = one CD file per city (pictures in carousel
 * order, sector aligned), a FRONTEND stub at 'jal VSync' 0x801C11F8 linking the same nodes, LoadImage from the RAM cache. */
#define C857_W_MAX 256
#define C857_H_MAX 160
static int c857_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C857"); v = e && *e == '1'; } return v; }
static int s_c857_have = -1;                                /* assets/c857/index.txt present */
static int c857_have(void) {
    if (s_c857_have < 0) {
        FILE* f = fopen(ASSET_ROOT "c857/index.txt", "rb");
        s_c857_have = f != NULL;
        if (f) fclose(f);
        fprintf(stdout, "driver.chicago: C857 carousel %s\n", !c857_on() ? "off (CHI_C857)" : s_c857_have ? "on (assets/c857)" :
                "on, but no pictures (package CHI_C857_PICS=1): names only");
        fflush(stdout);
    }
    return s_c857_have;
}
static int c857_carousel(void) { return c857_on() && s_cm_phase == 2; }
/* the Driver 1 beta cars live in Miami's carousel (cm_groups_build skips their group) */
static int c857_skip_row(int i) { return c857_on() && c704_row(i); }
static void c857_list_extra(int game, int city) {
    if (!c857_on() || game != 1 || city != 0 || !c704_shown()) return;
    for (int i = 0; i < s_cars_n && s_cm_list_n < 24; i++)
        if (c704_row(i) && !(s_cars[i].flags & 0x20u)) s_cm_list[s_cm_list_n++] = i;
}
/* entering screen 2 on list row `row`: the carousel turns to that page (its single row is the cursor row 0) */
static void c857_cursor(int row) {
    if (c857_carousel()) { s_cm_page = row < 0 ? 0 : row; psx_mod_write_word(DN_CURSOR, 0u); }
    else psx_mod_write_word(DN_CURSOR, (uint32_t)row);
}
/* layout (frontend list units for text, SPRT pixels for the picture); CHI_C857_XY=px,py,namey dev knob */
static int s_c857_px = -1, s_c857_py, s_c857_namey;
static void c857_layout(void) {
    if (s_c857_px >= 0) return;
    s_c857_px = 72; s_c857_py = 172; s_c857_namey = 388;  /* 448-line screen: the picture 176 x 208 lines between title and name */
    const char* e = getenv("CHI_C857_XY");
    if (e) sscanf(e, "%d,%d,%d", &s_c857_px, &s_c857_py, &s_c857_namey);
}
/* cm_tables' rows for the carousel page: the name under the picture + title + hint (returns the next string address) */
static uint32_t c857_tables(uint32_t tab, uint32_t lst, uint32_t s, int* nrows) {
    c857_layout();
    int k = s_cm_page, n = s_cm_list_n;
    const CarGroup* g = &s_grp[s_cm_group];
    int miss = k < n && s_cm_list[k] >= 0 && s_car_miss[s_cm_list[k]];
    int later = c562_screen();
    psx_mod_write_word(tab + 0u, DN_HIGHLIGHT);
    psx_mod_write_word(tab + 4u, DN_LEAVE);
    psx_mod_write_word(tab + 8u, miss || later ? NOP_FN : DN_CONFIRM);
    psx_mod_write_word(tab + 12u, 0u);                       /* row 0, up / down = itself */
    psx_mod_write_word(lst + 0u, ((uint32_t)s_c857_namey << 16) | 320u);
    psx_mod_write_word(lst + 4u, miss ? 0x203u : 0x201u);   /* the cursor row (highlight byte 1) */
    psx_mod_write_word(lst + 8u, s);
    psx_mod_write_word(lst + 12u, 0xFFFFFFFFu);
    const char* nm = k >= n ? "" : s_cm_list[k] < 0 ? cm_own_name() : miss ? (c704_row(s_cm_list[k]) ? c704_missing_label(s_cm_list[k])
                                                                                     : "Euro Demo 43 missing!") : s_cars[s_cm_list[k]].name;
    s = cm_str(s, nm);
    char title[96];
    snprintf(title, sizeof title, "%s cars   %d / %d", cm_group_name(g), k + 1, n);
    psx_mod_write_word(lst + 16u, (134u << 16) | 320u);
    psx_mod_write_word(lst + 20u, 0x202u);                  /* small font, centred */
    psx_mod_write_word(lst + 24u, s);
    psx_mod_write_word(lst + 28u, 0xFFFFFFFFu);
    s = cm_str(s, title);
    psx_mod_write_word(lst + 32u, ((uint32_t)(s_c857_namey + 28) << 16) | 320u);
    psx_mod_write_word(lst + 36u, 0x202u);
    psx_mod_write_word(lst + 40u, s);
    psx_mod_write_word(lst + 44u, 0xFFFFFFFFu);
    s = cm_str(s, c869_hint(n));                            /* C869 off: 'Left / Right: more cars' / '' as before */
    *nrows = 3;
    return s;
}
/* ---- pictures: the three-picture cache (current, previous, next of the open carousel) ---- */
typedef struct { int idx; uint16_t w, h, ys; uint16_t clut[256]; uint8_t* px; uint32_t bytes;
                 uint8_t* c9; uint16_t c9n, c9first, c9np; int c9k; uint16_t clut0[256]; } C857Pic;   /* ys = screen lines per row;
                                                              * C869 (#367): the paint layer, the colour shown, the stored CLUT */
static C857Pic s_c857_c[3];                                  /* slot 0..2, idx -1 = empty */
static int s_c857_init, s_c857_grp = -1;
static uint32_t s_c857_loads, s_c857_drops;
static int c857_row_idx(int k) {                             /* carousel entry k -> index row (the own-car entry -> its pack row) */
    if (k < 0 || k >= s_cm_list_n) return -1;
    int i = s_cm_list[k];
    if (i >= 0) return i;
    int d1 = cm_d1_city();
    for (int j = 0; j < s_cars_n; j++)
        if (d1 >= 0 ? cm_is_d1_own(j, d1) : (s_cars[j].game == 2u && (int)s_cars[j].city == s_assets_city && (s_cars[j].flags & 0x80u))) return j;
    return -1;
}
static void c857_drop(int slot) {
    if (s_c857_c[slot].idx < 0) return;
    fprintf(stdout, "driver.chicago: C857 cache -%s (%u B)\n", s_cars[s_c857_c[slot].idx].file, (unsigned)s_c857_c[slot].bytes);
    free(s_c857_c[slot].px); s_c857_c[slot].px = NULL; s_c857_c[slot].idx = -1; s_c857_drops++;
    free(s_c857_c[slot].c9); s_c857_c[slot].c9 = NULL; s_c857_c[slot].c9n = 0;
}
static void c857_load(int slot, int idx) {
    C857Pic* p = &s_c857_c[slot];
    p->idx = idx; p->px = NULL; p->w = p->h = 0; p->bytes = 0;
    p->c9 = NULL; p->c9n = p->c9np = 0; p->c9first = 0; p->c9k = -1;
    if (idx < 0 || idx >= s_cars_n || s_car_miss[idx]) return;
    char path[256];
    const char* dot = strrchr(s_cars[idx].file, '.');
    int stem = dot ? (int)(dot - s_cars[idx].file) : (int)strlen(s_cars[idx].file);
    snprintf(path, sizeof path, "%sc857/%.*s.pic", ASSET_ROOT, stem, s_cars[idx].file);
    FILE* f = fopen(path, "rb");
    if (!f) return;
    uint8_t hd[12];
    if (fread(hd, 1, 12, f) == 12u && !memcmp(hd, "C857", 4)) {
        uint16_t w = (uint16_t)(hd[4] | hd[5] << 8), h = (uint16_t)(hd[6] | hd[7] << 8), ys = (uint16_t)(hd[10] | hd[11] << 8);
        p->ys = ys >= 1 && ys <= 2 ? ys : 2;                 /* FRONTEND is a 448-line screen: one square-pixel row = 2 lines */
        if (w >= 2 && w <= C857_W_MAX && !(w & 1) && h >= 1 && h <= C857_H_MAX && fread(p->clut, 2, 256, f) == 256u
            && (p->px = (uint8_t*)malloc((size_t)w * h)) != NULL) {
            if (fread(p->px, 1, (size_t)w * h, f) == (size_t)w * h) { p->w = w; p->h = h; p->bytes = 12u + 512u + (uint32_t)w * h; }
            else { free(p->px); p->px = NULL; }
            memcpy(p->clut0, p->clut, sizeof p->clut0);
            uint8_t c9h[8];                                 /* C869 (#367): the paint layer after the pixels */
            if (p->px && c869_on() && fread(c9h, 1, 8, f) == 8u && !memcmp(c9h, "C8P2", 4) && c9h[5] && c9h[6]
                && (p->c9 = (uint8_t*)malloc(2u * c9h[5] * c9h[6])) != NULL) {   /* one CLUT set per paint */
                if (fread(p->c9, 2u * c9h[5], c9h[6], f) == c9h[6]) { p->c9first = c9h[4]; p->c9n = c9h[5]; p->c9np = c9h[6]; p->bytes += 8u + 2u * c9h[5] * c9h[6]; }
                else { free(p->c9); p->c9 = NULL; }
            }
        }
    }
    fclose(f);
    s_c857_loads++;
    fprintf(stdout, "driver.chicago: C857 cache +%s (%u B)\n", s_cars[idx].file, (unsigned)p->bytes);
}
/* every vblank: the cache follows the carousel (want = current, previous, next); everything goes when it closes */
static void c857_tick(void) {
    if (!s_c857_init) { for (int i = 0; i < 3; i++) s_c857_c[i].idx = -1; s_c857_init = 1; }
    int open = c857_carousel() && s_cm_open && c857_have() && s_cm_list_n > 0;
    if (!open || s_c857_grp != s_cm_group) {
        int any = 0;
        for (int i = 0; i < 3; i++) { if (s_c857_c[i].idx >= 0) any = 1; c857_drop(i); }
        if (any) { fprintf(stdout, "driver.chicago: C857 carousel closed: cache empty (loads %u, drops %u)\n", (unsigned)s_c857_loads, (unsigned)s_c857_drops); fflush(stdout); }
        s_c857_grp = open ? s_cm_group : -1;
        if (!open) return;
    }
    int n = s_cm_list_n, k = s_cm_page % n;
    int want[3] = { c857_row_idx(k), c857_row_idx((k + n - 1) % n), c857_row_idx((k + 1) % n) };
    int changed = 0;
    for (int i = 0; i < 3; i++) {                            /* drop what is no longer wanted */
        int keep = 0;
        for (int j = 0; j < 3; j++) if (s_c857_c[i].idx == want[j]) keep = 1;
        if (!keep && s_c857_c[i].idx >= 0) { c857_drop(i); changed = 1; }
    }
    for (int j = 0; j < 3; j++) {                            /* load what is missing (current first) */
        int have = 0;
        for (int i = 0; i < 3; i++) if (s_c857_c[i].idx == want[j]) have = 1;
        if (have || want[j] < 0) continue;
        for (int i = 0; i < 3; i++) if (s_c857_c[i].idx < 0) { c857_load(i, want[j]); changed = 1; break; }
    }
    if (changed) {
        uint32_t res = 0;
        for (int i = 0; i < 3; i++) res += s_c857_c[i].idx >= 0 ? s_c857_c[i].bytes : 0u;
        fprintf(stdout, "driver.chicago: C857 cache resident %u B (car %d / %d)\n", (unsigned)res, k + 1, n); fflush(stdout);
    }
}
static const C857Pic* c857_current(void) {
    if (!c857_carousel() || s_cm_list_n <= 0) return NULL;
    int idx = c857_row_idx(s_cm_page % s_cm_list_n);
    for (int i = 0; i < 3; i++) if (s_c857_c[i].idx == idx && idx >= 0 && s_c857_c[i].px) return &s_c857_c[i];
    return NULL;
}
/* ---- VRAM slot + OT link ---- */
static int s_c857_tx = 832, s_c857_ty = 256, s_c857_cx = 768, s_c857_cy = 510;   /* CHI_C857_VRAM=tx,ty,cx,cy dev knob */
static int s_c857_vram_init;
static uint16_t s_c857_up[(C857_W_MAX / 2) * C857_H_MAX];
static int s_c857_up_idx = -1, s_c857_up_n, s_c857_up_c9 = -1;   /* C869: the colour uploaded */
static int s_c857_linked_log;
static void c857_vram_cfg(void) {
    if (s_c857_vram_init) return;
    s_c857_vram_init = 1;
    const char* e = getenv("CHI_C857_VRAM");
    if (e) sscanf(e, "%d,%d,%d,%d", &s_c857_tx, &s_c857_ty, &s_c857_cx, &s_c857_cy);
    fprintf(stdout, "driver.chicago: C857 VRAM texture (%d, %d), CLUT (%d, %d)\n", s_c857_tx, s_c857_ty, s_c857_cx, s_c857_cy);
}
static int c857_slot_holds(const C857Pic* p) {
    if (s_c857_up_idx != p->idx || s_c857_up_c9 != p->c9k) return 0;
    for (int i = 0; i < 256; i += 17) if (gpu_vram_peek(s_c857_cx + i, s_c857_cy) != p->clut[i]) return 0;
    int hw = p->w / 2;
    for (int i = 0; i < hw * p->h; i += 97) if (gpu_vram_peek(s_c857_tx + i % hw, s_c857_ty + i / hw) != s_c857_up[i]) return 0;
    return 1;
}
static void c857_upload(const C857Pic* p) {
    int hw = p->w / 2;
    for (int i = 0; i < hw * p->h; i++) s_c857_up[i] = (uint16_t)(p->px[2 * i] | (uint16_t)p->px[2 * i + 1] << 8);
    vram_upload(s_c857_tx, s_c857_ty, hw, p->h, s_c857_up);
    vram_upload(s_c857_cx, s_c857_cy, 256, 1, p->clut);
    s_c857_up_idx = p->idx; s_c857_up_c9 = p->c9k; s_c857_up_n++;
}
/* the menu background (two POLY_FT4, CLUTs 0x403C left / 0x407C right, C327) in the frame's OT: the one drawn LAST (the
 * picture goes right after it, so neither half covers it), else 0 */
static uint32_t c857_bg_node(uint32_t ot, uint32_t* tpage) {
    uint32_t p = ot + 0x40u, last = 0; int n = 0;
    while (n++ < 6000) {
        if (!c287_ram(p)) break;
        uint32_t h = psx_mod_read_word(p), len = h >> 24;
        if (len == 9u) {
            uint32_t cmd = psx_mod_read_word(p + 4u) >> 24, cl = psx_mod_read_word(p + 12u) >> 16;
            if (cmd >= 0x2Cu && cmd <= 0x2Fu && (cl == 0x407Cu || cl == 0x403Cu)) { last = p; *tpage = psx_mod_read_word(p + 20u) >> 16; }
        }
        if ((h & 0x00FFFFFFu) == 0x00FFFFFFu) break;
        p = (h & 0x00FFFFFFu) | 0x80000000u;
    }
    return last;
}
/* C898 (user 22.12.: 'the blink animation removes the car, it should stay visible till it is all black'): the finished frame the
 * shutter closes over (change pending, BLNKW 2 / 1) keeps the picture; from the open phase on (BLNKW 0) as before. The close
 * frames themselves have no background quad = nothing linked, they only add bars. CHI_C898=1 (runtime, default OFF until tested). */
static int c898_on(void) { static int v = -1; return c5_sw("CHI_C898", &v); }
/* FRONTEND's present (called from c308_vsync_entry with the VSync return address) */
static void c857_present(uint32_t ra) {
    if ((ra & 0x1FFFFFFFu) != 0x001C1200u || !c857_on() || !s_menu || !s_slot_enabled || s_classic) return;
    if (!fe_mark() || psx_mod_read_word(IN_FRONTEND) == 0u || psx_mod_read_word(0x80096844u) != 0u) return;
    if (psx_mod_read_word(CH_SCREEN) != 6u || !s_cm_open || !c857_carousel()) return;
    int closing = c898_on() && s_c213_pend && psx_mod_read_word(C213_BLNKW) != 0u;   /* C898: the shutter is closing over our frame */
    if (!closing && (s_c213_pend || psx_mod_read_word(C213_BLNKW) != 0u)) return;   /* a wipe / pending change: Driver 1's frames only */
    const C857Pic* p = c857_current();
    if (!p) return;
    uint32_t ctx = c287_k0(psx_mod_read_word(0x80097530u));
    uint32_t ot = c287_ram(ctx) ? c287_k0(psx_mod_read_word(ctx + 4u)) : 0u;
    if (!c287_ram(ot)) return;
    uint32_t bgtp = 0, bg = c857_bg_node(ot, &bgtp);
    if (!bg) return;
    c857_vram_cfg();
    if (!c857_slot_holds(p)) c857_upload(p);
    /* the 12 words go at the frame's free primitive pointer (ctx +0; main RAM, or the GPU-DMA aperture with Extra draw): the
     * menu adds nothing after this hook, the buffer is rebuilt every frame (no clean-up, no exe words) */
    uint32_t na = c287_k0(psx_mod_read_word(ctx + 0u));
    if (!(c287_ram(na) && c287_ram(na + 48u)) && !(na >= 0x80F00000u && na + 48u < 0x81000000u)) return;
    uint32_t nd = na & 0x00FFFFFFu, h = psx_mod_read_word(bg);
    if ((h & 0x00FFFFFFu) == nd) return;                     /* already linked in this frame */
    c857_layout();
    uint32_t st = gpu_read_gpustat();
    uint32_t tpage = ((uint32_t)s_c857_tx / 64u) | (((uint32_t)s_c857_ty / 256u) << 4) | (2u << 5) | (1u << 7) | 0x400u | (st & 0x200u);   /* 8-bit, semi mode 2 = B - F (the shadow texels) */
    uint32_t clut = ((uint32_t)s_c857_cy << 6) | ((uint32_t)s_c857_cx >> 4);
    uint32_t u0 = (uint32_t)((s_c857_tx & 63) * 2), v0 = (uint32_t)(s_c857_ty & 255);
    /* raw-texture semi-transparent POLY_FT4 (0x2F, its own 8-bit tpage, mode 2): texels without the STP bit = the opaque
     * car, STP texels = the soft ground shadow subtracted from the background. w x h*ys: FRONTEND's 448-line screen shows a
     * square-pixel picture row as 2 lines; then DR_TPAGE = the background quad's page back for Driver 1's text sprites */
    uint32_t x0 = (uint32_t)s_c857_px & 0xFFFFu, x1 = (uint32_t)(s_c857_px + p->w) & 0xFFFFu;
    uint32_t y0 = (uint32_t)s_c857_py & 0xFFFFu, y1 = (uint32_t)(s_c857_py + p->h * p->ys) & 0xFFFFu;
    uint32_t u1 = u0 + p->w > 255u ? 255u : u0 + p->w, v1 = v0 + p->h > 255u ? 255u : v0 + p->h;
    const uint32_t w[12] = {
        0x09000000u | (nd + 40u), 0x2F808080u,
        (y0 << 16) | x0, (clut << 16) | (v0 << 8) | u0,
        (y0 << 16) | x1, ((tpage & 0x1FFu) << 16) | (v0 << 8) | u1,
        (y1 << 16) | x0, (v1 << 8) | u0,
        (y1 << 16) | x1, (v1 << 8) | u1,
        0x01000000u | (h & 0x00FFFFFFu), 0xE1000000u | (bgtp & 0x9FFu) | (st & 0x600u) };
    for (int i = 0; i < 12; i++) psx_mod_write_word(na + 4u * (uint32_t)i, w[i]);
    psx_mod_write_word(bg, (h & 0xFF000000u) | nd);          /* background quad -> our nodes -> what followed it */
    if (s_c857_linked_log < 3) {
        s_c857_linked_log++;
        fprintf(stdout, "driver.chicago: C857 picture %s linked after the background quad %08X (uploads %d)\n", s_cars[p->idx].file, bg, s_c857_up_n);
        fflush(stdout);
    }
}
