/* C873 (Infrastructure #372, 13.12.; user: a start-point picker like Driv3r's location select, option A). #included by
 * driver_chicago.c after the C857 carousel (uses the car menu statics s_cm_*, C562's spot table / screen, C859's arena table,
 * vram_upload, gpu_vram_peek, c287_* helpers). Runtime switch CHI_C873=1 (default OFF: off = C562's 'Choose where to start'
 * list exactly as before). Cards: package CHI_C873_PKG=1 (build_package runs chicago/c873/c873_cards.py -> assets/c873/<key>.cmc,
 * made on the player's PC from the player's discs; NOTES '#372 C873'). A map without a card file keeps the list.
 *
 * C562's start-point screen (phase 3 of the Day/Night screen, Free Ride + Survival) becomes a map card: one start point a page
 * (CM_ROWS = 1: Driver 1's row handler keeps one row, the C172 page turn = LEFT / RIGHT with wrap-around and Driver 1's cursor
 * sound C167). r2 (user 14.12.: one larger centred map, Driver 1's own player dot, no overview): all centred under the logo -
 * the title, the map (252 x 90 texels at full detail round the chosen point, never past the map's edge), the point's name in
 * Driver 1's gold font, a small hint line with the count. The chosen point = Driver 1's minimap player dot (FUN_8005717C: texture
 * SUN2 drawn subtractively = the dark disc, FUN_80055530: a white TILE_1 on it; here 14 px wide instead of 6), the other points =
 * small gold dots. The map glides to the next point (16 presents, ease in / out) and the dot travels with it: both come from the
 * same gliding position, so the dot is inside the map on every frame (r1 drew the marker at the new point against the window of
 * the old one: Miami 4 -> 3 began at (-117, 154) of a 160 x 90 window). Cross = C562's pick (page = point), Triangle = back to
 * the cars (C562). Points = C562 'Default Spawn' (the card file's Take a Ride / Survival start) + C562 / C780 rows (c562_spot,
 * the same parse rewrite). C859 MP arenas (CHI_C859=1): a card of one point (the arena's own start, m859_dn_open's pick is kept),
 * the city's map centred on the arena, everything outside the arena at half brightness. Interview / Desert (no map) keep the list.
 * Beyond Driver 2 / Driver 1: neither game has a start-point choice (Take a Ride starts at one fixed point).
 *
 * Drawing (C857's picture path): at FRONTEND's frame present (C308's VSync entry hook, ra 0x801C1200: the frame's OT complete,
 * before DrawOTag) the 4-bit map window (960, 320) + CLUT (768, 509) and the dot sprite (928, 320) + CLUT (928, 398) go to free
 * frontend VRAM (re-uploaded when VRAM no longer holds them), and the card's nodes are written at the frame's free primitive
 * pointer and linked right AFTER the menu background quad drawn last (C857's c857_bg_node): frame (TILE), the raw-texture opaque
 * POLY_FT4, arena shade (semi TILE), the markers (TILE / POLY_FT4), DR_TPAGE (the background quad's page back) - so the card lies
 * on the background and under every text / wipe prim Driver 1 draws later. Nothing during a wipe / pending change.
 *
 * Memory: one card in RAM (the file: 4-bit map + dot, 43-132 KB), 2 VRAM pictures (63 x 90, 20 x 78 halfwords) + 2 x 16 CLUT
 * entries. Host-only (M8): the plugin's file read, window crop, upload and OT link; PS1 path = one CD file per map read when the
 * screen opens (freed when it closes), the crop + LoadImage (11.6 KB a present while it glides, else none) + the same nodes from a
 * FRONTEND stub at 'jal VSync' 0x801C11F8 (as C857); no floating point. */
/* layout (FRONTEND pixels / lines: 320 x 448, a texel row = 2 lines): free between the PRO stamp (ends at line 171) and the
 * background's bottom border (line 426), centred on x 160 */
#define C873_CW 252                                          /* the map window, texels (u 0..252 of one texture page) */
#define C873_CH 90
#define C873_CX 34
#define C873_CY 184
#define C873_TITLEY 148                                      /* r2b: below the PRO stamp's slanted edge (x >= 245 from line 156) */
#define C873_NAMEY 366                                       /* list y: the name's letters cover about y + 5 .. y + 30 */
#define C873_HINTY 393
#define C873_DW 80                                           /* SUN2 */
#define C873_DH 78
static int c873_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C873"); v = e && *e == '1'; } return v; }
typedef struct {
    char key[16];
    int ok;                                                  /* 1 loaded, 0 no card (missing / bad file) */
    uint16_t flags, w, h, dw, dh, empty;
    int32_t a, b, d, e, c, f;                                /* px = (a x + b z) / 2^24 + c / 2^8 (py: d, e, f) */
    uint16_t clut[16];
    int32_t def[3][3];                                       /* Free Ride day, Free Ride night, Survival: x, z, rot */
    uint16_t rect[4];
    uint8_t* map;                                            /* W * H / 2, low nibble = left texel */
    uint16_t dclut[16];                                      /* Driver 1's player dot (SUN2): CLUT, DW * DH / 2 */
    uint8_t* dot;
    uint32_t bytes;
} C873Card;
static C873Card s_c873;
static int s_c873_loads, s_c873_fresh;                       /* fresh: a new picture, upload it and no glide */
static void c873_free(void) { free(s_c873.map); s_c873.map = NULL; s_c873.dot = NULL; s_c873.ok = 0; }
static FILE* c873_open(const char* key, uint8_t* hd) {       /* the card's 136-byte header (version 2), NULL = none / bad */
    char path[256];
    snprintf(path, sizeof path, "%sc873/%s.cmc", ASSET_ROOT, key);
    const char* dir = getenv("CHI_C873_DIR");                /* dev knob: cards from another folder */
    if (dir && *dir) snprintf(path, sizeof path, "%s/%s.cmc", dir, key);
    FILE* fp = fopen(path, "rb");
    if (fp && (fread(hd, 1, 136, fp) != 136u || memcmp(hd, "C873", 4) != 0 || (hd[4] | hd[5] << 8) != 2)) { fclose(fp); fp = NULL; }
    return fp;
}
static void c873_load(const char* key) {
    c873_free();
    snprintf(s_c873.key, sizeof s_c873.key, "%s", key);
    uint8_t hd[136];
    FILE* fp = c873_open(key, hd);
    if (fp) {
        #define C873_U16(o) ((uint16_t)(hd[o] | hd[(o) + 1] << 8))
        #define C873_I32(o) ((int32_t)((uint32_t)hd[o] | (uint32_t)hd[(o) + 1] << 8 | (uint32_t)hd[(o) + 2] << 16 | (uint32_t)hd[(o) + 3] << 24))
        s_c873.flags = C873_U16(6); s_c873.w = C873_U16(8); s_c873.h = C873_U16(10);
        s_c873.a = C873_I32(16); s_c873.b = C873_I32(20); s_c873.d = C873_I32(24); s_c873.e = C873_I32(28);
        s_c873.c = C873_I32(32); s_c873.f = C873_I32(36);
        for (int i = 0; i < 16; i++) s_c873.clut[i] = C873_U16(40 + 2 * i);
        for (int i = 0; i < 9; i++) s_c873.def[i / 3][i % 3] = C873_I32(72 + 4 * i);
        for (int i = 0; i < 4; i++) s_c873.rect[i] = C873_U16(108 + 2 * i);
        s_c873.empty = C873_U16(116) & 15u;
        if (hd[120]) {                                       /* arena: the picture is the city card's */
            char base[17];
            memcpy(base, hd + 120, 16); base[16] = 0;
            fclose(fp);
            fp = c873_open(base, hd);
            if (fp && (hd[120] || C873_U16(8) != s_c873.w || C873_U16(10) != s_c873.h)) { fclose(fp); fp = NULL; }
        }
    }
    if (fp) {
        s_c873.dw = C873_U16(12); s_c873.dh = C873_U16(14);
        #undef C873_U16
        #undef C873_I32
        size_t nm = ((size_t)s_c873.w * s_c873.h + 1) / 2, nd = (size_t)s_c873.dw * s_c873.dh / 2;
        uint8_t dc[32];
        if (s_c873.w >= C873_CW && s_c873.w <= 1024 && s_c873.h >= C873_CH && s_c873.h <= 1024 && !(s_c873.w & 1)
            && s_c873.dw == C873_DW && s_c873.dh == C873_DH && (s_c873.map = (uint8_t*)malloc(nm + nd)) != NULL) {
            if (fread(s_c873.map, 1, nm, fp) == nm && fread(dc, 1, 32, fp) == 32u && fread(s_c873.map + nm, 1, nd, fp) == nd) {
                for (int i = 0; i < 16; i++) s_c873.dclut[i] = (uint16_t)(dc[2 * i] | dc[2 * i + 1] << 8);
                s_c873.dot = s_c873.map + nm; s_c873.ok = 1; s_c873.bytes = (uint32_t)(136u + nm + 32u + nd);
            } else c873_free();
        }
        fclose(fp);
    }
    s_c873_loads++;
    s_c873_fresh = 1;
    fprintf(stdout, "driver.chicago: C873 card %s: %s (%u B, map %ux%u)\n", key, s_c873.ok ? "loaded" : "none (list stays)",
            (unsigned)s_c873.bytes, s_c873.w, s_c873.h);
    fflush(stdout);
}
/* the highlighted map's card key (NULL = no card: the list) */
static const char* c873_key(char* buf, size_t n) {
    if (!c873_on() || !s_slot_enabled || s_classic || c561_mission_row() || !c562_game()) return NULL;
    if (m353_row_set() >= 0) {
        int a = m859_on() ? m859_cursor_arena() : -1;      /* #353 MP sets without C859: the list */
        if (a < 0) return NULL;
        snprintf(buf, n, "arena_%d", a);
        return buf;
    }
    switch (wx_map_of_row()) {
        case 0: return "miami";
        case 1: return "frisco";
        case 2: return "la";
        case 4: return "ny";
        case 5: return "chicago";
        case 6: return "havana";
        case 7: return "vegas";
        case 8: return "rio";
        case 9: return c883_on() ? "newtown_c883" : "newtown";   /* C883 (#372): drawn from the level's geometry */
        case 10: return c883_on() ? "desert_c883" : NULL;       /* C883: Desert's card (else its list) */
        default: return NULL;                                /* Desert, Interview: the list */
    }
}
static int c873_card(void) {
    char buf[16];
    const char* k = c873_key(buf, sizeof buf);
    if (!k) return 0;
    if (strcmp(k, s_c873.key) != 0) c873_load(k);
    return s_c873.ok;
}
static int c873_arena_card(void) { return c873_card() && (s_c873.flags & 1u); }
/* r2b (14.12.): on the card a point is named after the district the map prints where it starts (the city map's own label;
 * start points, order and count unchanged; C562's list keeps its names). Driver 1 maps only: the Driver 2 names already match. */
static const struct { int map; const char* from; const char* to; } k_c873_names[] = {
    { 0, "South Miami", "Coral Gables" },  { 0, "West Miami", "Bal Harbour" },
    { 1, "Downtown", "Russian Hill" },      { 1, "Waterfront", "Presidio" },   { 1, "Palace of Fine Arts", "Pacific Heights" },
    { 1, "Embarcadero", "Downtown" },       { 1, "Russian Hill", "Chinatown" },
    { 2, "West Side", "Santa Monica" },     { 4, "Downtown", "Brooklyn" } };
static const char* c873_name(int map, const char* name) {
    for (size_t i = 0; i < sizeof k_c873_names / sizeof k_c873_names[0]; i++)
        if (k_c873_names[i].map == map && strcmp(k_c873_names[i].from, name) == 0) return k_c873_names[i].to;
    return name;
}
/* start point k of the open card: D1 world position + heading + name (0 = no point) */
static int c873_point(int k, int32_t* x, int32_t* z, int32_t* rot, const char** name) {
    if (!s_c873.ok) return 0;
    if (s_c873.flags & 1u) {                                 /* C859 arena: its own start (m859_dn_open's pick) */
        int a = m859_cursor_arena();
        if (k != 0 || a < 0) return 0;
        const C562Spot* sp = s_m859[a].pick > 0 ? m353_spot(s_m859[a].set, s_m859[a].pick) : NULL;
        if (sp) { *x = sp->x; *z = sp->z; *rot = sp->rot; }
        else { *x = s_c873.def[0][0]; *z = s_c873.def[0][1]; *rot = s_c873.def[0][2]; }
        *name = s_m859[a].label;
        return 1;
    }
    if (k == 0) {
        int g = c562_game() == 2 ? 2 : (s_wx >= 0 && wx_is_night(s_wx)) ? 1 : 0;
        *x = s_c873.def[g][0]; *z = s_c873.def[g][1]; *rot = s_c873.def[g][2];
        *name = "Default Spawn";
        return 1;
    }
    const C562Spot* sp = c562_spot(c562_map_now(), k);
    if (!sp) return 0;
    *x = sp->x; *z = sp->z; *rot = sp->rot; *name = c873_name(c562_map_now(), sp->name);
    return 1;
}
/* world -> map px (x 256) */
static void c873_to_map(int32_t x, int32_t z, int32_t* u, int32_t* v) {
    *u = (int32_t)((((int64_t)s_c873.a * x + (int64_t)s_c873.b * z) >> 16) + s_c873.c);
    *v = (int32_t)((((int64_t)s_c873.d * x + (int64_t)s_c873.e * z) >> 16) + s_c873.f);
}
/* cm_tables' rows for the card page: the name under the map + title + hint (returns the next string address) */
static uint32_t c873_tables(uint32_t tab, uint32_t lst, uint32_t s, int* nrows) {
    int k = s_cm_page, n = c562_nslots();
    int32_t x, z, r; const char* nm = "";
    if (!c873_point(k, &x, &z, &r, &nm)) nm = c562_slot_name(k);
    const char* full = nm, *colon = (s_c873.flags & 1u) ? strstr(nm, ": ") : NULL;
    if (colon) nm = colon + 2;                               /* arena 'Chicago: Cabrini Green' -> 'Cabrini Green' (the city in the hint) */
    psx_mod_write_word(tab + 0u, DN_HIGHLIGHT);
    psx_mod_write_word(tab + 4u, DN_LEAVE);
    psx_mod_write_word(tab + 8u, DN_CONFIRM);
    psx_mod_write_word(tab + 12u, 0u);                       /* row 0, up / down = itself */
    psx_mod_write_word(lst + 0u, ((uint32_t)C873_NAMEY << 16) | 320u);
    psx_mod_write_word(lst + 4u, 0x201u);                   /* the cursor row: Driver 1's gold font */
    psx_mod_write_word(lst + 8u, s);
    psx_mod_write_word(lst + 12u, 0xFFFFFFFFu);
    s = cm_str(s, nm);
    psx_mod_write_word(lst + 16u, ((uint32_t)C873_TITLEY << 16) | 320u);
    psx_mod_write_word(lst + 20u, 0x202u);                  /* small font, centred */
    psx_mod_write_word(lst + 24u, s);
    psx_mod_write_word(lst + 28u, 0xFFFFFFFFu);
    s = cm_str(s, n > 1 ? c562_title() : "Your start point");
    char hint[96] = "";
    if (colon) snprintf(hint, sizeof hint, "%.*s multiplayer map", (int)(colon - full), full);
    else if (n > 1) snprintf(hint, sizeof hint, "%d / %d   Left / Right: more start points", k + 1, n);
    psx_mod_write_word(lst + 32u, ((uint32_t)C873_HINTY << 16) | 320u);
    psx_mod_write_word(lst + 36u, 0x202u);
    psx_mod_write_word(lst + 40u, s);
    psx_mod_write_word(lst + 44u, 0xFFFFFFFFu);
    s = cm_str(s, hint);
    *nrows = 3;
    return s;
}
/* ---- VRAM + OT link ---- */
#define C873_DTX 928                                         /* dot sprite: tpage 14 (x 896..959), u 128.., v 64.. */
#define C873_TY 320
#define C873_CTX 960                                         /* map window: tpage 15, u 0.., v 64.. */
#define C873_CLX 768
#define C873_CLY 509
#define C873_DCY (C873_TY + C873_DH)                         /* the dot's CLUT right under its sprite: (928, 398) */
#define C873_GLIDE 16
static uint16_t s_c873_dup[(C873_DW / 4) * C873_DH], s_c873_cup[(C873_CW / 4) * C873_CH];
static int s_c873_cx0 = 1 << 30, s_c873_cy0, s_c873_up_n, s_c873_logged, s_c873_last_k = -1;
static int32_t s_c873_gu, s_c873_gv, s_c873_fu, s_c873_fv, s_c873_tu, s_c873_tv;   /* gliding position, from, to (map px x 256) */
static int s_c873_step = C873_GLIDE;
static const uint16_t k_c873_ease[C873_GLIDE + 1] = {        /* 256 t^2 (3 - 2 t), t = i / 16 */
    0, 3, 11, 24, 40, 59, 81, 104, 128, 152, 175, 197, 216, 232, 245, 253, 256 };
static int c873_nib(const uint8_t* p, int w, int x, int y) { uint8_t b = p[(y * w + x) >> 1]; return (x & 1) ? b >> 4 : b & 15; }
static int c873_vram_holds(const uint16_t* buf, int x, int y, int hw, int h, const uint16_t* cl, int clx, int cly) {
    for (int i = 0; i < 16; i++) if (gpu_vram_peek(clx + i, cly) != cl[i]) return 0;
    for (int i = 0; i < hw * h; i += 37) if (gpu_vram_peek(x + i % hw, y + i / hw) != buf[i]) return 0;
    return 1;
}
static void c873_pack(uint16_t* out, const uint8_t* src, int w, int h, int x0, int y0, int tw, int th) {   /* w x h window -> halfwords */
    for (int y = 0; y < th; y++)
        for (int q = 0; q < tw / 4; q++) {
            uint16_t v = 0;
            for (int t = 0; t < 4; t++) {
                int mx = x0 + 4 * q + t, my = y0 + y;
                int c = mx >= 0 && mx < w && my >= 0 && my < h ? c873_nib(src, w, mx, my) : s_c873.empty;
                v |= (uint16_t)(c << (4 * t));
            }
            out[y * (tw / 4) + q] = v;
        }
}
static void c873_upload(int cx0, int cy0) {
    const int dhw = C873_DW / 4, chw = C873_CW / 4;
    if (s_c873_fresh) { c873_pack(s_c873_dup, s_c873.dot, C873_DW, C873_DH, 0, 0, C873_DW, C873_DH); s_c873_cx0 = 1 << 30; s_c873_fresh = 0; }
    if (!c873_vram_holds(s_c873_dup, C873_DTX, C873_TY, dhw, C873_DH, s_c873.dclut, C873_DTX, C873_DCY)) {
        vram_upload(C873_DTX, C873_TY, dhw, C873_DH, s_c873_dup);
        vram_upload(C873_DTX, C873_DCY, 16, 1, s_c873.dclut);
        s_c873_up_n++;
    }
    int moved = cx0 != s_c873_cx0 || cy0 != s_c873_cy0;
    if (moved) { c873_pack(s_c873_cup, s_c873.map, s_c873.w, s_c873.h, cx0, cy0, C873_CW, C873_CH); s_c873_cx0 = cx0; s_c873_cy0 = cy0; }
    if (moved || !c873_vram_holds(s_c873_cup, C873_CTX, C873_TY, chw, C873_CH, s_c873.clut, C873_CLX, C873_CLY)) {
        vram_upload(C873_CTX, C873_TY, chw, C873_CH, s_c873_cup);
        vram_upload(C873_CLX, C873_CLY, 16, 1, s_c873.clut);
        s_c873_up_n++;
    }
}
/* node writer: prims back to back, each tag links to the next */
static uint32_t s_c873_w[400];
static int s_c873_nw, s_c873_last_tag;
static void c873_prim(int len, const uint32_t* body) {
    if (s_c873_nw + 1 + len > (int)(sizeof s_c873_w / sizeof s_c873_w[0])) return;
    s_c873_last_tag = s_c873_nw;
    s_c873_w[s_c873_nw++] = (uint32_t)len << 24;            /* next filled in by c873_present */
    for (int i = 0; i < len; i++) s_c873_w[s_c873_nw++] = body[i];
}
static uint32_t c873_xy(int x, int y) { return ((uint32_t)(y & 0xFFFF) << 16) | (uint32_t)(x & 0xFFFF); }
static void c873_tile(int x, int y, int w, int h, uint32_t bgr) {
    const uint32_t b[3] = { 0x60000000u | bgr, c873_xy(x, y), c873_xy(w, h) };
    c873_prim(3, b);
}
/* a tile in window px (x, lines y from the window's corner), cut at the window's edge; semi = half-bright shade (black, abr 0) */
static void c873_wtile(int x, int y, int w, int h, uint32_t bgr, int semi) {
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > C873_CW) x1 = C873_CW;
    if (y1 > 2 * C873_CH) y1 = 2 * C873_CH;
    if (x1 <= x || y1 <= y) return;
    const uint32_t b[3] = { (semi ? 0x62000000u : 0x60000000u) | bgr, c873_xy(C873_CX + x, C873_CY + y), c873_xy(x1 - x, y1 - y) };
    c873_prim(3, b);
}
static void c873_quad(int x, int y, int w, int lines, int u0, int v0, int tw, int th, uint32_t tpage, int clx, int cly, uint32_t op) {
    uint32_t clut = ((uint32_t)cly << 6) | ((uint32_t)clx >> 4), u1 = (uint32_t)(u0 + tw), v1 = (uint32_t)(v0 + th);
    const uint32_t b[9] = { op,
        c873_xy(x, y), (clut << 16) | ((uint32_t)v0 << 8) | (uint32_t)u0,
        c873_xy(x + w, y), ((tpage & 0x1FFu) << 16) | ((uint32_t)v0 << 8) | u1,
        c873_xy(x, y + lines), (v1 << 8) | (uint32_t)u0,
        c873_xy(x + w, y + lines), (v1 << 8) | u1 };
    c873_prim(9, b);
}
#define C873_BLACK 0x101010u
#define C873_WHITE 0xFFFFFFu                                 /* FUN_80055530's colour */
#define C873_GOLD  0x10B8F0u                                 /* BGR: (240, 184, 16) */
#define C873_FRAME 0x707070u
static int c873_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C873_LOG"); v = e && *e == '1'; } return v; }   /* dev */
static void c873_present(uint32_t ra) {
    if ((ra & 0x1FFFFFFFu) != 0x001C1200u || !c873_on() || !s_menu || !s_slot_enabled || s_classic) return;
    if (s_cm_phase != 3 || !s_cm_open) { s_c873_last_k = -1; s_c873_step = -1; }   /* reopened: the log names the point again, no glide */
    if (!fe_mark() || psx_mod_read_word(IN_FRONTEND) == 0u || psx_mod_read_word(0x80096844u) != 0u) return;
    if (psx_mod_read_word(CH_SCREEN) != 6u || !s_cm_open || s_cm_phase != 3 || !c873_card()) return;
    if (s_c213_pend || psx_mod_read_word(C213_BLNKW) != 0u) return;   /* a wipe / pending change: Driver 1's frames only */
    uint32_t ctx = c287_k0(psx_mod_read_word(0x80097530u));
    uint32_t ot = c287_ram(ctx) ? c287_k0(psx_mod_read_word(ctx + 4u)) : 0u;
    if (!c287_ram(ot)) return;
    uint32_t bgtp = 0, bg = c857_bg_node(ot, &bgtp);
    if (!bg) return;
    uint32_t na = c287_k0(psx_mod_read_word(ctx + 0u)), start = c287_k0(psx_mod_read_word(ctx + 8u));
    uint32_t nd = na & 0x00FFFFFFu, h = psx_mod_read_word(bg);
    if ((h & 0x00FFFFFFu) == nd) return;                     /* already linked in this frame */
    int k = s_cm_page, n = c562_nslots();
    int32_t x, z, rot; const char* nm;
    if (!c873_point(k, &x, &z, &rot, &nm)) return;
    int32_t tu, tv;
    c873_to_map(x, z, &tu, &tv);
    if (s_c873_fresh || s_c873_step < 0) { s_c873_fu = s_c873_gu = tu; s_c873_fv = s_c873_gv = tv; s_c873_step = C873_GLIDE; }
    else if (tu != s_c873_tu || tv != s_c873_tv) { s_c873_fu = s_c873_gu; s_c873_fv = s_c873_gv; s_c873_step = 0; }   /* from where it is now */
    s_c873_tu = tu; s_c873_tv = tv;
    if (s_c873_step < C873_GLIDE) {
        int e = k_c873_ease[++s_c873_step];
        s_c873_gu = s_c873_fu + (tu - s_c873_fu) * e / 256; s_c873_gv = s_c873_fv + (tv - s_c873_fv) * e / 256;
    }
    /* the window round the gliding position (arena: round the arena's middle), never past the map's edge */
    const uint16_t* rc = s_c873.rect;
    int arena = (s_c873.flags & 1u) && rc[2] > rc[0];
    int cx0 = (arena ? (rc[0] + rc[2]) / 2 : s_c873_gu >> 8) - C873_CW / 2, cy0 = (arena ? (rc[1] + rc[3]) / 2 : s_c873_gv >> 8) - C873_CH / 2;
    cx0 = cx0 < 0 ? 0 : cx0 > s_c873.w - C873_CW ? s_c873.w - C873_CW : cx0;
    cy0 = cy0 < 0 ? 0 : cy0 > s_c873.h - C873_CH ? s_c873.h - C873_CH : cy0;
    c873_upload(cx0, cy0);
    /* ---- the nodes ---- */
    s_c873_nw = 0;
    c873_tile(C873_CX - 3, C873_CY - 4, C873_CW + 6, 2 * C873_CH + 8, C873_BLACK);                   /* frame */
    c873_tile(C873_CX - 1, C873_CY - 2, C873_CW + 2, 2 * C873_CH + 4, C873_FRAME);
    c873_quad(C873_CX, C873_CY, C873_CW, 2 * C873_CH, 0, C873_TY - 256, C873_CW, C873_CH, 15u | (1u << 4), C873_CLX, C873_CLY, 0x2D808080u);
    if (arena) {                                             /* everything round the arena at half brightness (abr 0 = the quad's page) */
        int x0 = rc[0] - cx0, x1 = rc[2] - cx0, y0 = 2 * (rc[1] - cy0), y1 = 2 * (rc[3] - cy0);
        c873_wtile(0, 0, C873_CW, y0, 0u, 1); c873_wtile(0, y1, C873_CW, 2 * C873_CH - y1, 0u, 1);
        c873_wtile(0, y0, x0, y1 - y0, 0u, 1); c873_wtile(x1, y0, C873_CW - x1, y1 - y0, 0u, 1);
    }
    for (int j = 0; j < n; j++) {                            /* the other points: small gold dots */
        int32_t px, pz, pr; const char* pn;
        if (j == k || !c873_point(j, &px, &pz, &pr, &pn)) continue;
        int32_t u, v; c873_to_map(px, pz, &u, &v);
        int mx = (u >> 8) - cx0, my = 2 * ((v >> 8) - cy0);
        c873_wtile(mx - 3, my - 5, 6, 10, C873_BLACK, 0); c873_wtile(mx - 2, my - 3, 4, 6, C873_GOLD, 0);
    }
    int mx = (s_c873_gu >> 8) - cx0, my = 2 * ((s_c873_gv >> 8) - cy0);   /* the dot: the gliding position itself, inside by construction */
    c873_quad(C873_CX + mx - 7, C873_CY + my - 13, 14, 26, (C873_DTX - 896) * 4, C873_TY - 256, C873_DW, C873_DH,
              14u | (1u << 4) | (2u << 5), C873_DTX, C873_DCY, 0x2E808080u);      /* Driver 1's dark disc (B - F, its own CLUT) */
    c873_wtile(mx - 1, my - 3, 3, 6, C873_WHITE, 0);         /* Driver 1's white point */
    if (c873_log()) {
        fprintf(stdout, "driver.chicago: C873G %s k %d step %d dot (%d, %d) window (%d, %d)\n", s_c873.key, k + 1, s_c873_step, mx, my / 2, cx0, cy0);
        fflush(stdout);
    }
    uint32_t st = gpu_read_gpustat();
    const uint32_t tp[1] = { 0xE1000000u | (bgtp & 0x9FFu) | (st & 0x600u) };   /* the background quad's page back */
    c873_prim(1, tp);
    /* the words go at the frame's free primitive pointer (ctx +0; main RAM inside the frame's 0x1E000 buffer, or the GPU-DMA
     * aperture with Extra draw): the menu adds nothing after this hook, the buffer is rebuilt every frame */
    uint32_t bytes = 4u * (uint32_t)s_c873_nw;
    int ram_ok = c287_ram(na) && c287_ram(na + bytes) && (!c287_ram(start) || na + bytes <= start + 0x1E000u);
    if (!ram_ok && !(na >= 0x80F00000u && na + bytes < 0x81000000u)) return;
    for (int i = 0, p = 0; i < s_c873_nw; p++) {             /* tags: link prim p to prim p + 1, the last to what followed bg */
        int len = (int)(s_c873_w[i] >> 24), nx = i + 1 + len;
        uint32_t next = nx < s_c873_nw ? ((na + 4u * (uint32_t)nx) & 0x00FFFFFFu) : (h & 0x00FFFFFFu);
        s_c873_w[i] = ((uint32_t)len << 24) | next;
        i = nx;
    }
    for (int i = 0; i < s_c873_nw; i++) psx_mod_write_word(na + 4u * (uint32_t)i, s_c873_w[i]);
    psx_mod_write_word(bg, (h & 0xFF000000u) | nd);          /* background quad -> our nodes -> what followed it */
    if (k != s_c873_last_k || s_c873_logged < 1) {
        s_c873_last_k = k; s_c873_logged = 1;
        fprintf(stdout, "driver.chicago: C873 %s point %d / %d '%s' (%d, %d) heading %d -> map (%.1f, %.1f), %d words at %08X (uploads %d)\n",
                s_c873.key, k + 1, n, nm, (int)x, (int)z, (int)rot, tu / 256.0, tv / 256.0, s_c873_nw, na, s_c873_up_n);
        fflush(stdout);
    }
}
