/* C869 r2 (Infrastructure #367, 14.12., user: Up / Down in the car carousel cycles the car's colour - 'only if they already
 * existed in the code'; runtime CHI_C869, default OFF). #included by driver_chicago.c after c857_carousel.c.
 * BEYOND Driver 1 / Driver 2 only in the picker itself: every paint is a palette of the discs (Driver 2 PALLET / lump 25,
 * REDRIVER2 cars.c ProcessPalletLump civ_clut + DrawCarObject ap.palette; Driver 1 lump 25, FUN_800154A8 palette byte).
 * Data: assets/cars/c869_paint.bin (package CHI_C869_PAL=1, chicago/c869/c869_paint.py): per car with more than one paint its
 * paint list v (C833's numbering: 0 = as built, v >= 1 = lump 25 entry v - 1) + the CLUT rows; the pictures (assets/c857, with
 * CHI_C868_PICS) carry one set of CLUT entries per paint (c857_carpics.py to_pic869).
 *  - Carousel: a car's page starts on the paint it gets without a choice (c869_first = what C833 / C834 pick on the cross; the
 *    random C834 picks use one seed per menu visit, so picture and car agree); Up / Down = the previous / next paint of this
 *    car, wrap-around. A car with one paint: no hint, no input. Modes without a paint choice, mission rows: the same.
 *  - Cross: on the first paint nothing is claimed: the map's own car stays the level's, C833 / C834 paint exactly as without
 *    C869. Another paint: c869_own (the map's own car takes its pack), c869_pick; pack_tex_entry -> c869_tex_block copies the
 *    CLUTs into the pack's page block before Driver 1's FUN_800516E4 uploads it and C833 / C834 stay out.
 *  - Modes: Free Ride, Survival (C833's rule) and Driver 1's race modes (race_game: the same car screen and the same pack load;
 *    there the first paint is the car as built, as C833 / C834 do not run in races).
 *  - The choice is plugin session state next to the car choice (s_car_sel): kept for restarts and Quick Replay (the pages are
 *    re-read through the same hook); no simulation state (replays exact).
 * PS1 path (M8): one more CD file (the picked car's record read with the pack); a paint = a CLUT copy into the CD-read page
 * block; the picture = a CLUT rewrite of the cached picture + LoadImage. */
static int c869_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C869"); v = e && *e == '1'; } return v; }
static uint8_t* s_c9; static uint32_t s_c9_n, s_c9_nc; static int s_c9_tried;
static int s_c9_k, s_c9_row = -2;                          /* the open page's list position + the car row it belongs to */
static int s_c9_idx = -1, s_c9_v;                          /* the pick: s_cars row + its paint v; -1 = no choice (C833 / C834) */
static const uint8_t* c869_blob(void) {
    if (!s_c9_tried) {
        s_c9_tried = 1;
        char path[256]; snprintf(path, sizeof path, "%scars/c869_paint.bin", ASSET_ROOT);
        FILE* f = fopen(path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
            if (sz > 12 && sz < (4 << 20) && (s_c9 = (uint8_t*)malloc((size_t)sz)) != NULL) s_c9_n = (uint32_t)fread(s_c9, 1, (size_t)sz, f);
            fclose(f);
            if (s_c9 && (s_c9_n < 12u || memcmp(s_c9, "C8P2", 4))) { free(s_c9); s_c9 = NULL; s_c9_n = 0; }
        }
        if (s_c9) s_c9_nc = (uint32_t)le32(s_c9 + 8);
        fprintf(stdout, "driver.chicago: C869 paints %s (%u bytes, %u cars)\n", s_c9 ? "loaded" : "missing", (unsigned)s_c9_n, (unsigned)s_c9_nc);
        fflush(stdout);
    }
    return s_c9;
}
typedef struct { const uint8_t* v; const uint8_t* rows; int n, V, E; } C869Rec;
static int c869_rec(int idx, C869Rec* r) {                  /* the car row's record (a C210 '_x' twin -> its stem's) */
    if (idx < 0 || idx >= s_cars_n || !c869_on() || !c869_blob()) return 0;
    char stem[33] = { 0 };
    size_t l = strcspn(s_cars[idx].file, ".");
    if (l >= sizeof stem) return 0;
    memcpy(stem, s_cars[idx].file, l);
    if (l > 2 && !strcmp(stem + l - 2, "_x")) stem[l - 2] = 0;
    uint32_t p = 12u;
    for (uint32_t i = 0; i < s_c9_nc && p + 44u <= s_c9_n; i++) {
        const uint8_t* q = s_c9 + p;
        uint32_t sz = 44u + (uint32_t)q[34] * (4u + 32u * (uint32_t)q[33]);
        if (p + sz > s_c9_n) return 0;
        if (!strncmp((const char*)q, stem, 32)) {
            r->n = q[32]; r->V = q[33]; r->E = q[34]; r->v = q + 36; r->rows = q + 44;
            return r->n >= 2 && r->n <= 8;
        }
        p += sz;
    }
    return 0;
}
static int c869_mode_ok(int mis) {                          /* the car screen of Free Ride / Survival / a race */
    return c869_on() && !mis && psx_mod_read_word(0x80096844u) != 1u && (c562_game() != 0 || race_game());
}
/* the paint v row gets on the cross without a choice (the order of car_menu_vblank: c560_pick, c833_own, c838_own, c833_pick) */
static int c869_first(int row) {
    if (row < 0 || row >= s_cars_n || !c833_mode_ok(c561_mission_row())) return 0;   /* races: C833 / C834 do not run = as built */
    int d1 = cm_d1_city(), v;
    int native = d1 >= 0 ? cm_is_d1_own(row, d1)
                         : s_cars[row].game == 2u && (int)s_cars[row].city == d2_parent(s_assets_city) && (s_cars[row].flags & 0x80u) && chicago_active();
    if (native) v = c560_on() && s_cars[row].game == 2u ? c833_paint_for(row, 1) : 0;
    else v = c833_paint_for(row, c838_top(s_cars[row].game, s_cars[row].city, row, 1) == row);
    return v > 0 ? v : 0;
}
/* list position k of row -> index into its paint list: the first paint, then the others in the discs' order */
static int c869_item(const C869Rec* r, int row, int k) {
    int f = c869_first(row), j = 0;
    for (int i = 0; i < r->n; i++) if (r->v[i] == f) j = i;
    return k == 0 ? j : k <= j ? k - 1 : k;
}
/* ---- carousel ---- */
static int c869_page_row(void) { return c857_carousel() && s_cm_list_n > 0 ? c857_row_idx(s_cm_page % s_cm_list_n) : -1; }
static int c869_avail(C869Rec* r) {                         /* the page's car has a paint to choose in this mode */
    return c869_mode_ok(c561_mission_row()) && c869_rec(c869_page_row(), r);
}
static const char* c869_hint(int n) {
    C869Rec r;
    if (!c869_avail(&r)) return n > 1 ? "Left / Right: more cars" : "";
    return n > 1 ? "Left / Right: more cars   Up / Down: colour" : "Up / Down: colour";
}
static void c869_follow(void) {                             /* a new page / car: its first paint */
    int row = c869_page_row();
    if (row >= 0 && !s_c833_seed) s_c833_seed = psx_mod_read_word(0x800970D8u) | 1u;   /* this menu visit's random C834 picks */
    if (row != s_c9_row) { s_c9_row = row; s_c9_k = 0; }
}
/* car_menu_vblank, carousel page: Up / Down -> 1 when consumed */
static int c869_input(uint32_t press) {
    C869Rec r;
    if (!(press & (0x1000u | 0x4000u)) || !c869_avail(&r)) return 0;
    c869_follow();
    s_c9_k = (s_c9_k + ((press & 0x1000u) ? r.n - 1 : 1)) % r.n;
    fprintf(stdout, "driver.chicago: C869 paint %d / %d (v %d) for %s\n", s_c9_k + 1, r.n, r.v[c869_item(&r, s_c9_row, s_c9_k)], s_cars[s_c9_row].name);
    fflush(stdout);
    cm_sound();
    return 1;
}
/* every vblank after c857_tick: the cached pictures' paint CLUT entries follow the car's paint (c9 = n sets of c9n entries) */
static void c869_pic_tick(void) {
    if (!c869_on()) return;
    c869_follow();
    int ok = c869_mode_ok(c561_mission_row());
    for (int i = 0; i < 3; i++) {
        C857Pic* p = &s_c857_c[i];
        C869Rec r;
        if (p->idx < 0 || !p->px || !p->c9 || !p->c9n || !c869_rec(p->idx, &r)) continue;
        int j = ok ? c869_item(&r, p->idx, p->idx == s_c9_row ? s_c9_k : 0) : 0;
        if (p->c9k == j || j >= p->c9np) continue;
        memcpy(p->clut, p->clut0, sizeof p->clut);
        for (int e = 0; e < p->c9n && p->c9first + e < 256; e++) {
            const uint8_t* q = p->c9 + 2u * ((uint32_t)j * p->c9n + (uint32_t)e);
            p->clut[p->c9first + e] = (uint16_t)(q[0] | q[1] << 8);
        }
        p->c9k = j;
    }
}
/* ---- the pick + the pack's paint ---- */
static int c869_choice(int row, int mis) {                  /* the page's chosen paint v, -1 = no choice (its first paint) */
    C869Rec r;
    if (!c869_mode_ok(mis) || row < 0 || row != c869_page_row() || row != s_c9_row || !s_c9_k || !c869_rec(row, &r)) return -1;
    return r.v[c869_item(&r, row, s_c9_k)];
}
/* cross on a carousel car: the map's own car (idx -1 = its native model, paint 0) takes its pack for another paint */
static int c869_own(int idx, int mis) {
    int row = c869_page_row();
    if (idx >= 0 || c869_choice(row, mis) <= 0) return idx;
    fprintf(stdout, "driver.chicago: C869 own car -> its pack row %d\n", row); fflush(stdout);
    return row;
}
static void c869_pick(int idx, int mis) {                   /* after pack_select + c833_pick on the car's cross */
    s_c9_idx = -1; s_c9_v = 0;
    if (!c869_on()) return;
    int v = idx >= 0 && idx == s_car_sel && s_pack ? c869_choice(idx, mis) : -1;
    if (v >= 0) { s_c9_idx = idx; s_c9_v = v; }
    fprintf(stdout, "driver.chicago: C869 car %d: %s v %d (first paint v %d)\n", idx, v >= 0 ? "chosen paint" : "no choice, C833 paint",
            v >= 0 ? v : s_c833_v, c869_first(c869_page_row()));
    fflush(stdout);
    s_c833_seed = 0;                                        /* the next menu visit: a new random pick */
}
/* pack_tex_entry: 1 = a chosen paint is on the block (C833 / C834 stay out) */
static int c869_tex_block(int is_a, uint32_t blk) {
    if (s_c9_idx < 0 || s_c9_idx != s_car_sel || !s_pack || !blk || !c869_on()) return 0;
    if (psx_mod_read_word(0x80096844u) == 1u || (c562_game() == 0 && !race_game())) return 0;   /* an attract demo / another mode */
    int32_t sx, sz, sr;
    if (u2_start(&sx, &sz, &sr) || c309_start(&sx, &sz, &sr)) return 0;      /* a Driver 2 mission / demo car */
    C869Rec r;
    if (!c869_rec(s_c9_idx, &r) || s_c9_v > r.V) return 0;
    uint32_t ncl = psx_mod_read_word(blk);
    int done = 0;
    const uint8_t* e = r.rows;
    for (int i = 0; s_c9_v > 0 && i < r.E; i++, e += 4u + 32u * (uint32_t)r.V) {
        if ((e[0] != 0) != !is_a || e[1] >= ncl || e[1] >= 32u) continue;
        const uint8_t* c = e + 4 + 32 * (s_c9_v - 1);
        for (int w = 0; w < 8; w++) psx_mod_write_word(blk + 4u + 32u * e[1] + 4u * (uint32_t)w, (uint32_t)le32(c + 4 * w));
        done++;
    }
    fprintf(stdout, "driver.chicago: C869 pack page %c: %d CLUTs painted v %d\n", is_a ? 'A' : 'B', done, s_c9_v); fflush(stdout);
    return 1;
}
