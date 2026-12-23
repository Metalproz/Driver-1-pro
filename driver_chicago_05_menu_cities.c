/* driver_chicago_05_menu_cities.c: part 5 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - which city runs (chicago_active, d2_city, select_virtual), ground tile depth bias (C255)
 *   - Take a Ride city pages, Undercover pages, Driving Games / Survival / Dirt Track (C181), MP maps page (#353)
 *   - city pictures (C206, C843)
 ==== C897 end of the part header ==== */
/* Chicago is the loaded city: index 3 and (with its own slot) Chicago chosen; with the
 * old chicago-la feature index 3 always is Chicago. */
static const int s_d2_virt[D2C_NSET] = { V_CHICAGO, V_HAVANA, V_VEGAS, V_RIO, V_CHIMP, V_HAVMP, V_VEGMP, V_RIOMP, V_RIOTRK };
static int d2_id_of(int v) { for (int c = 0; c < D2C_NSET; c++) if (s_d2_virt[c] == v) return c; return -1; }   /* the set id */
static int d2_virtual(int v) { return d2_id_of(v) >= 0; }
static int c920_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C920"); v = e && *e == '1'; } return v; }
static int chicago_active(void) {   /* M3: d2_city(): a Driver 2 city (its asset set loaded) is running in the D2 slot */
    return psx_mod_read_word(0x80096834u) == D2_SLOT_CITY && (!s_slot_enabled || d2_virtual(s_virtual));
}
/* the running D2 city id, -1 when none (pause map / music / minimap / drowning key on this, not on the slot) */
static int d2_city(void) { return chicago_active() ? d2_parent(s_assets_city) : -1; }   /* #353: an MP set = its city */
/* any level other than LA's own runs in index 3 */
static int other_level_active(void) {
    return psx_mod_read_word(0x80096834u) == 3u && (!s_slot_enabled || s_virtual != V_LA);
}
/* M3: the selector's choice; a Driver 2 city loads its own asset set (Havana falls back to Chicago without one) */
static int city_assets_load(int city);
static void select_virtual(int v) {
    if (v == V_HAVANA && row_city_override() > 0) v = s_d2_virt[row_city_override()];   /* debug: the row loads city N */
    int id = d2_id_of(v);
    if (id > 0 && s_assets_city != id && !city_assets_load(id)) { v = V_CHICAGO; id = 0; }
    if (id == 0 && s_assets_city != 0) city_assets_load(0);
    s_virtual = v;
}
/* C63: LA's Take a Ride by day is chosen (story / Undercover LA missions stay LA night) */
static int surv_game(void);                               /* C181 */
static int dg_mission(uint32_t m);
static int s_la_day_sel;
static int la_day_active(void) {
    uint32_t m = psx_mod_read_word(0x80096808u);
    return s_slot_enabled && s_have_laday && s_la_day && s_virtual == V_LA
        && psx_mod_read_word(0x80096834u) == 3u && (m == 0x7Cu || (s_la_day_sel && dg_mission(m)));
}

/* The Take a Ride city menu (FRONTEND overlay at 0x801C0000, QA-3's map) in two pages. The
 * row table (handler, leave, confirm, bytes [row, row, up, down]) and the drawn struct list
 * (FRONTEND patch: its base register s0 at 0x801C435C) live in mod memory; the plugin writes
 * both for the current page, sets the highlight, and turns the page when cross is pressed on
 * the last row (whose callbacks do nothing; a confirm returning 0 keeps the menu up). */
#define MENU_CURSOR         0x801CE088u
#define MENU_MARK           0x801CE038u   /* FRONTEND patch word: the overlay with our patches is loaded */
/* C215 (Infrastructure #44 07.11., user probe 42 'Nightmare New York: damage + felony bars gone, cars without proper
 * sprites'): MENU_MARK stays in RAM after the confirm until the level load overwrites it, so the frontend writers below
 * kept writing overlay addresses (C174: DN_DAYNIGHT 0x801D2DBC every vblank) into the level data that was already loading
 * there. NY night put its minimap tiles at 0x801D2778: one compressed tile changed, FUN_80056278's decompress overran its
 * 512-byte buffer 0x800BE790 by ~900 B (Felony / Damage bar structs 0x800BE998 / 0x800BE9C4, car CLUT table 0x800BE9FC).
 * Fix: the game start blocks them until Driver 1 is back in its frontend, or the overlay is loaded anew (marker absent ->
 * present). CHI_C215=0: off.
 * r2 (Infrastructure #50 07.11., #49's candidate-43 regression: after a pause-menu Quit from Chicago the Take a Ride menu
 * ignored up / down): r1 took 'player position 0 again' as the level end, but the quit leaves the position set and
 * Chicago's level never overwrites the marker, so the block stayed for the whole next menu session. Now Driver 1's own
 * frontend flag: 0x800967C8 (gp+0x58) = Driver 2's gInFrontend (REDRIVER2 glaunch.c): GameStart FUN_80024754 sets it 0
 * (D2 GameStart: gInFrontend = 0), ReInitFrontend FUN_80025638 sets it 1 (D2 ReInitFrontend: gInFrontend = 1) before it
 * reloads FRONTEND.BIN; no other writer (exe xrefs; the FRONTEND overlay never touches it). It is 0 from boot until the
 * first ReInitFrontend, hence the latch: set by the mission parse or a 1 -> 0 edge (GameStart), cleared once the flag is 1
 * (every route back to the menus: pause / game-over Quit, mission end, replays, Driving Games, the undercover ladder's
 * end; the ladder's own between-mission screens stay blocked, none of the writers serves them). */
#define IN_FRONTEND         0x800967C8u   /* Driver 1's gInFrontend (gp+0x58) */
static int s_c215_left;                           /* 1 = a game started, frontend writers blocked until gInFrontend = 1 */
static int c215_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C215"); v = !(e && *e == '0'); }   /* default on (tested 07.11.) */
    return v;
}
static int fe_mark(void) {
    return psx_mod_read_word(MENU_MARK) == 0x0172001Au && !(s_c215_left && c215_on());
}
/* C255 (Infrastructure #66, 08.11.): Driver 2's ground-tile depth bias. Driver 1 sorts ground tiles 3000-5000 depth units
 * behind every object (tile loop FUN_800270D4: OT (depth >> 3) + 0x280 road / + 0x180 other); Driver 2's decks over trenches
 * then lose to the objects under them (trench walls drawn over the bridge = 'seeing through the bridge', user snapshot
 * Chicago 132212). Driver 2 (REDRIVER2 tile.c) sorts tiles at (Z >> 1) + 133 against objects at Z >> 1. exe c255_patches
 * reads the four biases from TB (0x800939D0: road idx0 / idx1, other idx0 / idx1, each XOR Driver 1's value, 0 = Driver 1);
 * here, in a Driver 2 city: road 0xA5 / 0x65, other 0x85 / 0x45 (other tiles stay 32 slots in front of roads as in Driver 1:
 * crossings / kerbs over the road). Default ON (#71); CHI_C255_TILEOT=0: Driver 1's biases. PS1-native: exe + RAM words (M8: level-load code). */
#define C255_TB 0x800939D0u
/* C484 (Infrastructure #177, 18.11., user probe 54: tree shadows cut / missing depending on the view angle): Driver 1's sprite
 * shadows go into the OT at depth + 0x100 slots, its own ground tiles at + 0x180 / + 0x280 (shadows on the ground); C255 / C344
 * gave the Driver 2 cities Driver 2's per-piece ground depth (+ 176 / + 302 / + 99), so the shadows sorted under the ground pieces
 * near them. Driver 2 (REDRIVER2 draw.c addSubdivSpriteShadow: plotContext.ot += 28) puts a sprite shadow at depth + 28 = 37 at
 * our 1.32 scale. Exe c484 (CHI_C484_EXE) adds SHB 0x800937A8 (OT byte delta) to both shadow addPrims; here SHB = (37 - 256) x 4
 * in a Driver 2 city, 0 = Driver 1 everywhere else. CHI_C484 (runtime, default OFF; =1 on), CHI_C484_BIAS=n slots (test aid).
 * PS1-native: exe + RAM word (M8: the level-load code writes SHB). */
static void c484_vblank(void) {
    static int on = -1, bias = 37;
    if (on < 0) { const char* e = getenv("CHI_C484"); on = e && *e == '1';
                  const char* b = getenv("CHI_C484_BIAS"); if (b && *b) bias = atoi(b); }
    uint32_t w = (on && chicago_active()) ? (uint32_t)((bias - 256) * 4) : 0u;
    if (psx_mod_read_word(0x800937A8u) != w) psx_mod_write_word(0x800937A8u, w);
}
static void c255_vblank(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C255_TILEOT"); on = !(e && *e == '0'); }   /* default ON since #71 (08.11.: bridge spot fixed, replays exact) */
    uint32_t w0 = 0u, w1 = 0u;
    if (on && chicago_active()) {
        w0 = ((0x065u ^ 0x180u) << 16) | (0x0A5u ^ 0x280u);
        w1 = ((0x045u ^ 0x0C0u) << 16) | (0x085u ^ 0x180u);
    }
    if (psx_mod_read_word(C255_TB) != w0) psx_mod_write_word(C255_TB, w0);
    if (psx_mod_read_word(C255_TB + 4u) != w1) psx_mod_write_word(C255_TB + 4u, w1);
    /* C255N (Infrastructure #71, 08.11.): exe c255n's near-band margin NBM 0x800939D8: in a Driver 2 city a ground tile also
     * takes the near routine (4 x 4 + near clip) while its origin depth < its bounding radius + 900 (Driver 1's own margin for
     * its ~1100-radius tiles); Driver 2's 2756 / 5512-wide tiles otherwise drop their polygons under the camera (bottom-corner
     * wedges, suspected). 0 = Driver 1's depth < 2000 rule (every Driver 1 city). Default OFF: #71's tests did not remove the wedges
     * (all tiles near = more of them); CHI_C255_NEAR=1 on, CHI_C255_NEAR_M=<margin> test aid. */
    static int nr = -1, nm = 900;
    if (nr < 0) {
        const char* e = getenv("CHI_C255_NEAR"); nr = e && *e == '1';
        const char* m = getenv("CHI_C255_NEAR_M"); if (m && *m) nm = atoi(m);   /* test aid: the margin (30000 = every tile < 8192 near) */
    }
    uint32_t nb = (nr && chicago_active()) ? (uint32_t)nm : 0u;
    if (psx_mod_read_word(0x800939D8u) != nb) psx_mod_write_word(0x800939D8u, nb);
    /* C255BIL (Infrastructure #72, 08.11.): exe c255bil's gate BIL 0x800939E4: in a Driver 2 city the near ground tiles' 4 x 4
     * grid interpolates all four corners (Driver 2's TileNxN) instead of Driver 1's parallelogram from v0 / v1 / v3, which
     * missed a triangle at v2 of Driver 2's non-parallelogram quads (the 'edge wedges' beside the car). 0 = Driver 1's grid
     * (every Driver 1 city). Default ON (#72: sweep 98 %, replays exact); CHI_C255_BIL=0: off. PS1-native: exe + RAM word (M8:
     * the level-load code writes BIL). */
    static int bl = -1;
    if (bl < 0) { const char* e = getenv("CHI_C255_BIL"); bl = !(e && *e == '0'); }   /* default ON since #72's window (08.11.) */
    uint32_t bw = (bl && chicago_active()) ? 1u : 0u;
    if (psx_mod_read_word(0x800939E4u) != bw) psx_mod_write_word(0x800939E4u, bw);
    /* C283 (Infrastructure #85, 09.11., user probe 45 "buildings disappear at certain angles"): exe c283's gate FARW 0x800939E8:
     * in a Driver 2 city plain buildings are exempt from C217's 16-bit axis cut (Extra draw: 33-40k away along a world axis)
     * and the world renderer draws them through its halved-offset path WFAR. 0 = Driver 1 / C217 exactly (every Driver 1
     * city). Default ON since #85 (generated exe 9e673157: Chicago Extra draw far skyline drawn, no crash); CHI_C283=0 off. PS1-native: exe + RAM word (M8: the level-load code writes FARW). */
    static int fw = -1;
    if (fw < 0) { const char* e = getenv("CHI_C283"); fw = !(e && *e == '0'); }
    /* C610 D1B (Infrastructure #200 r3, Strategy 22.11.): CHI_C610_D1B=1 (default OFF) = the same far-building path in a Driver 1
     * city while Extra draw (opt-in Mods option) owns the window (XWRAP 0x800939C0 set by driver_gameplay.c c217_vblank); with
     * Extra draw off FARW stays 0 = Driver 1 exactly. With exe CHI_C546_EXE the FAR path also covers diagonals (no saturation). */
    static int d1b = -1;
    if (d1b < 0) { const char* e = getenv("CHI_C610_D1B"); d1b = e && *e == '1'; }
    int farc = chicago_active() || (d1b && psx_mod_read_word(0x800939C0u) == 0xFFFFFFFFu);
    uint32_t fv = (fw && farc) ? 1u : 0u;
    if (psx_mod_read_word(0x800939E8u) != fv) psx_mod_write_word(0x800939E8u, fv);
    /* C546 (Infrastructure #186, 20.11., user probe 55 'the Las Vegas pyramid forms weird shapes, worst far away'): exe group
     * c546ot's word OTCS 0x80093B5C = world_renderer's sorted-polygon OT clamp (image value 0x3FFC = Driver 1). At camera depth
     * >= 32760 Driver 1 clamps the sorted slot and the unsorted slot to the same entry and the object's final unsorted store drops
     * the sorted polygons (the pyramid faces vanished one by one). 0x3FF8 in a Driver 2 city keeps the two slots apart; Driver 1
     * cities keep 0x3FFC. CHI_C546=1 (runtime, default OFF); only meaningful with CHI_C546OT_EXE in the exe. PS1-native: exe + RAM
     * word (M8: the level-load code writes OTCS). */
    static int c546 = -1;
    if (c546 < 0) { const char* e = getenv("CHI_C546"); c546 = e && *e == '1'; }
    if (c546) {                  /* never touch the word before the package's exe words are in (boot / frontend: 0 or 0x3FFC) */
        uint32_t cur = psx_mod_read_word(0x80093B5Cu);
        if (farc && cur == 0x3FFCu) psx_mod_write_word(0x80093B5Cu, 0x3FF8u);
        else if (!farc && cur == 0x3FF8u) psx_mod_write_word(0x80093B5Cu, 0x3FFCu);
    }
    /* C295P / RIO-5 (Infrastructure #88, 10.11.): exe c295p's gate TPGW 0x800939C4: in a Driver 2 city the area-page callback
     * 0x80033870 uploads a page even when it is already resident in its target slot (Driver 1 / Driver 2's SendTPage skip
     * assumes one content per page index; the converter's per-area page contents break that: Rio night facades kept another
     * area's bright CLUT). 0 = Driver 1's skip (every Driver 1 city). Default ON since #88 round 3 (Rio night spot 13924 -> 688 px;
     * the Chicago splits were C296, fixed by CHI_C296; c190 x5 exact in all 5 cities with it on). CHI_C295P=0 off. PS1-native:
     * exe + RAM word (M8: the level-load code writes TPGW). */
    static int tp = -1;
    if (tp < 0) { const char* e = getenv("CHI_C295P"); tp = !(e && *e == '0'); }
    uint32_t tv = (tp && chicago_active()) ? 1u : 0u;
    if (psx_mod_read_word(0x800939C4u) != tv) psx_mod_write_word(0x800939C4u, tv);
    /* C344 / C346 (Infrastructure #111, 11.11., user probe 48: 'tiles render over the car' + 'tiles look chopped in long turns'):
     * exe c344's gate word WP 0x800939DC = R | G << 9 | D << 18: in a Driver 2 city every near ground-tile piece sorts at its own
     * depth (avg SZ >> 3) + Driver 2's tile offset (REDRIVER2 tile.c: 133 others, 229 grass / water, Dofse 75 for type-3 strips;
     * x 1.32 = Driver 1 units: R 176 / G 302 / D 99; grass = model flags2 0x0400 from the converter's CHI_C344_GRASS) instead of
     * the tile centre's slot. 0 = Driver 1's per-tile slot (every Driver 1 city). Default ON (#111's window); CHI_C344=0 off,
     * CHI_C344_R / _G / _D test aids (0..511). PS1-native: exe + RAM word (M8: the level-load code writes WP). */
    static int c344 = -1, c344r = 176, c344g = 302, c344d = 99;
    if (c344 < 0) {
        const char* e = getenv("CHI_C344"); c344 = !(e && *e == '0');   /* default ON since #111's window (11.11.) */
        const char* v;
        if ((v = getenv("CHI_C344_R")) && *v) c344r = atoi(v);
        if ((v = getenv("CHI_C344_G")) && *v) c344g = atoi(v);
        if ((v = getenv("CHI_C344_D")) && *v) c344d = atoi(v);
    }
    static const char* c344ab = (const char*)1;          /* test aid CHI_C344_ABFILE: while that file exists = Driver 1's slots */
    static int c344n, c344st;
    if (c344ab == (const char*)1) c344ab = getenv("CHI_C344_ABFILE");
    if (c344ab && *c344ab && (c344n++ & 7) == 0) { FILE* g = fopen(c344ab, "rb"); c344st = g != NULL; if (g) fclose(g); }
    uint32_t c344wp = 0u;
    if (c344 && chicago_active() && !(c344ab && *c344ab && c344st))
        c344wp = ((uint32_t)(c344r & 0x1FF)) | ((uint32_t)(c344g & 0x1FF) << 9) | ((uint32_t)(c344d & 0x1FF) << 18);
    if (psx_mod_read_word(0x800939DCu) != c344wp) psx_mod_write_word(0x800939DCu, c344wp);
    /* C655 (Infrastructure #229, 26.11., user probe 60 snap 184747 'grounds / slabs through the road'): exe group c655's band
     * word MM 0x80093EF8: in a Driver 2 city a ground tile whose origin depth is 2000..MM takes the near routine with Driver 2's
     * 2 x 2 pieces (REDRIVER2 tile.c DrawTILES: TileNxN(2) for Z <= 4000 = 5280 here), each piece at its own depth through C344's
     * PP, instead of Driver 1's mid routine (one OT slot per tile). Needs WP (C344) on. 0 = Driver 1 / C255N exactly (every
     * Driver 1 city). CHI_C655=1 (runtime, default OFF), CHI_C655_M=<depth> test aid; only meaningful with exe CHI_C655_EXE.
     * PS1-native: exe + RAM word (M8: the level-load code writes MM).
     * C657 (#229): CHI_C657_NEAR=1 (with CHI_C655) = MM 8191, the cave's limit: every tile < 8192 takes the 2 x 2 path (corner-
     * computed grid instead of the mid routine's SUBDIVISION grid) -> most of Rio's mid-distance crack dashes gone, prims per
     * frame not up (Rio 191412). BEYOND Driver 2 (TileNxN(2) only to Z 4000 = 5280; REDRIVER2's float vertices hide its cracks). */
    static int c655 = -1, c655m = 5280;
    if (c655 < 0) { const char* e = getenv("CHI_C655"); c655 = e && *e == '1';
                    e = getenv("CHI_C657_NEAR"); if (e && *e == '1') c655m = 8191;
                    const char* m = getenv("CHI_C655_M"); if (m && *m) c655m = atoi(m); }
    uint32_t c655w = (c655 && c344wp) ? (uint32_t)c655m : 0u;
    /* C805 (Infrastructure #327, 06.12., user probe-73 snap 191658: Survival Chicago, a dark band across the road one cell ahead
     * showing the sky dome's mirrored lower half): Driver 1's far camera (view byte 0x80096897 = 1, FUN_8003D4D0) zooms the GTE
     * screen distance H 0x800970E4 up to 800 (REDRIVER2 camera.c tripod: the same dist / 16 + 256, max 800). Tiles on C655's 2 x 2
     * near-routine path (origin depth 2000..MM) then leave a band undrawn (A/B: CHI_C655=0 -> solid; Miami, Driver 1's own tiles,
     * solid at the same camera). CHI_C805=1 (runtime, default OFF): while H != 256 (zoomed views only) MM = 0 = Driver 1's own mid
     * routine for those tiles (pre-C655 path, draws the band). The default chase / in-car views (H 256) keep C655. PS1-native:
     * RAM word only (M8: the frame code writes MM from H). */
    static int c805 = -1;
    if (c805 < 0) { const char* e = getenv("CHI_C805"); c805 = e && *e == '1'; }
    /* C920 (#423, 23.12., user probe 84 snap 184602: grass across the ramp in survival): the band was C738's spike guard (c656_tiles.c),
     * which projected a tile's outline with H 256 and dropped every 2 x 2 piece of a zoomed view. With CHI_C920=1 (runtime, default
     * OFF) it uses the real H, so the zoomed views keep C655 like Driver 2 (tile.c DrawTILES never looks at the zoom). */
    if (c805 && !c920_on() && c655w && psx_mod_read_word(0x800970E4u) != 256u) c655w = 0u;
    if (psx_mod_read_word(0x80093EF8u) != c655w) psx_mod_write_word(0x80093EF8u, c655w);
}
static void c215_vblank(void) {
    static int mark_prev = 1, inf_prev = 0;
    int mark = psx_mod_read_word(MENU_MARK) == 0x0172001Au;
    int inf = psx_mod_read_word(IN_FRONTEND) != 0u;
    if (inf_prev && !inf) s_c215_left = 1;               /* GameStart */
    else if (inf && s_c215_left) s_c215_left = 0;        /* ReInitFrontend: back in the menus */
    if (mark && !mark_prev) s_c215_left = 0;             /* the overlay was loaded anew */
    mark_prev = mark; inf_prev = inf;
}
#define MENU_LIST           (MENU_ADDR + 0xC0u)   /* must match build_package.MENU_LIST */
#define MENU_STR            (MENU_ADDR + 0x180u)
#define PAD_PRESS           0x80097538u   /* new presses (the menu loop reads it): 0x40 cross */
#define NOP_FN              0x001C78A8u   /* FRONTEND: jr ra; move v0, zero (an exe address is not a recompiled entry) */
#define CITY_WORD           0x80096834u
enum { R_CITY, R_PAGE, R_GREY };
typedef struct { uint32_t fn[3]; const char* label; uint32_t label_ptr; int kind; int virt; int city; } MenuRow;
/* #353 MAPS (chicago/m353/m353_maps.c, included after c562_spawn.c; CHI_353_MP=1, default OFF) */
static int m353_any(void);
static int m353_set_of(int v);
static uint32_t m353_label(const char* s);
static const MenuRow* m353_page_rows(int* n);
static int m353_first_virt(void);
static int m353_row_set(void);
static int m859_on(void);                                /* C859 (#360): one MP map entry per arena (CHI_C859, default OFF) */
static void m859_dn_open(void);
static void m859_frame(void);
static void m353_tape_write(void);
static uint32_t m353_tape_read(void);
static uint32_t m353_ext(void);
static void m353_apply(uint32_t ext, const char* why);
static const MenuRow s_page1[] = {
    { { 0x001C43ECu, 0x001C4440u, 0x001C444Cu }, 0, 0x001C0398u, R_CITY, -1, 0 },          /* Miami */
    { { 0x001C44FCu, 0x001C4554u, 0x001C4560u }, 0, 0x001C0388u, R_CITY, -1, 1 },          /* San Francisco */
    { { 0x001C4610u, 0x001C4668u, 0x001C4674u }, 0, 0x001C037Cu, R_CITY, V_LA, 3 },        /* Los Angeles */
    { { 0x001C46FCu, 0x001C4754u, 0x001C4760u }, 0, 0x001C0370u, R_CITY, -1, 5 },          /* New York */
    { { 0x001C4610u, 0x001C4668u, 0x001C4674u }, "Newtown", 0, R_CITY, V_NEWTOWN, 3 },
    { { 0x001C4610u, 0x001C4668u, 0x001C4674u }, "Interview", 0, R_CITY, V_IVIEW, 3 },
    { { 0x001C4610u, 0x001C4668u, 0x001C4674u }, "Desert", 0, R_CITY, V_TRAIN, 3 },   /* C65: TRAIN.LEV (CITY 6) */
    { { NOP_FN, NOP_FN, NOP_FN }, "Driver 2 cities", 0, R_PAGE, -1, -1 },
};
/* classic: the menu as before the pages (5 rows, "Take A Ride:"), package option menu = classic */
static const MenuRow s_classic_rows[] = {
    { { 0x001C43ECu, 0x001C4440u, 0x001C444Cu }, 0, 0x001C0398u, R_CITY, -1, 0 },
    { { 0x001C44FCu, 0x001C4554u, 0x001C4560u }, 0, 0x001C0388u, R_CITY, -1, 1 },
    { { 0x001C4610u, 0x001C4668u, 0x001C4674u }, 0, 0x001C037Cu, R_CITY, V_LA, 3 },
    { { 0x001C46FCu, 0x001C4754u, 0x001C4760u }, 0, 0x001C0370u, R_CITY, -1, 5 },
    { { 0x001C4610u, 0x001C4668u, 0x001C444Cu }, "Chicago", 0, R_CITY, V_CHICAGO, 3 },
};
static const MenuRow s_page2[] = {
    { { 0x001C4610u, 0x001C4668u, 0x001C444Cu }, "Chicago", 0, R_CITY, V_CHICAGO, 3 },   /* Miami's confirm: Day/Night */
    { { NOP_FN, NOP_FN, NOP_FN }, "Havana", 0, R_GREY, -1, -1 },
    { { NOP_FN, NOP_FN, NOP_FN }, "Las Vegas", 0, R_GREY, -1, -1 },
    { { NOP_FN, NOP_FN, NOP_FN }, "Rio", 0, R_GREY, -1, -1 },
    { { NOP_FN, NOP_FN, NOP_FN }, "Driver 1 cities", 0, R_PAGE, -1, -1 },
};
static const MenuRow s_page2h[] = {   /* M3: the package carries Havana (assets/havana/): its row is a city like Chicago's */
    { { 0x001C4610u, 0x001C4668u, 0x001C444Cu }, "Chicago", 0, R_CITY, V_CHICAGO, 3 },
    { { 0x001C4610u, 0x001C4668u, 0x001C444Cu }, "Havana", 0, R_CITY, V_HAVANA, 3 },    /* LA's handler, Day/Night confirm */
    { { NOP_FN, NOP_FN, NOP_FN }, "Las Vegas", 0, R_GREY, -1, -1 },
    { { NOP_FN, NOP_FN, NOP_FN }, "Rio", 0, R_GREY, -1, -1 },
    { { NOP_FN, NOP_FN, NOP_FN }, "Driver 1 cities", 0, R_PAGE, -1, -1 },
};
/* M3 / Q68 B: page 2 built from the package (chicago_slot_activate): a D2 city whose asset set the package carries is a
 * row like Chicago's (Miami's confirm: Day/Night), the others stay grey. */
static MenuRow s_page2d[D2C_N + 2];
static int s_page2d_n = D2C_N + 1;
static void page2_build(void) {
    for (int c = 0; c < D2C_N; c++) {
        int live = s_have_city[c] || (c == D2C_HAVANA && s_have_havana);
        MenuRow r = { { NOP_FN, NOP_FN, NOP_FN }, s_d2c[c].name, 0, R_GREY, -1, -1 };
        if (live) { r.fn[0] = 0x001C4610u; r.fn[1] = 0x001C4668u; r.fn[2] = 0x001C444Cu; r.kind = R_CITY; r.virt = s_d2_virt[c]; r.city = 3; }
        s_page2d[c] = r;
    }
    s_page2d[D2C_N] = s_page2[sizeof s_page2 / sizeof s_page2[0] - 1];   /* "Driver 1 cities" */
    s_page2d_n = D2C_N + 1;
    if (m353_on() && m353_any()) {                       /* #353: "Driver 2 MP maps" -> the MP page, before "Driver 1 cities" */
        MenuRow r = { { NOP_FN, NOP_FN, NOP_FN }, "Driver 2 MP maps", 0, R_PAGE, -1, 100 + M353_PAGE };
        s_page2d[D2C_N + 1] = s_page2d[D2C_N];
        s_page2d[D2C_N] = r;
        s_page2d_n = D2C_N + 2;
    }
}
#define MENU_MAX_ROWS 9
/* Newtown / Interview / Training load through their own original missions (EXP 13.10.: the
 * script's CITY opcode, not index 3): Credits 0x7F (CITY 7), Interview 0xAE (2), Desert
 * training 0xAA (6); the plugin swaps LA's Take a Ride mission 0x7C for it after the confirm. */
#define CITY_OP_WORD       0x800689F8u
#define CITY_OP_ORIG       0x8D020004u   /* lw v0, 4(t0) */
/* default since 2026-10-13 (EXP's mission decode): the D1 extras run LA's Take a Ride (free
 * drive, no timer / Game Over) with only the CITY operand switched and the start moved like
 * Chicago's; CHI_EXTRA_LA=0 goes back to their own missions below */
static int extra_via_la(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_EXTRA_LA"); on = !(e && *e == '0'); }
    return on;
}
static int is_extra(int v) { return v == V_NEWTOWN || v == V_IVIEW || v == V_TRAIN; }
/* C64 (16.10., EXP research_classic_maps.md 6): Interview runs its own first mission 0xAE through the original
 * mission start (FUN_80022818: the interview setup, its traffic, (0xAE + 3) & 7 = song 1 = New York night) */
static int via_la_for(int v) { return extra_via_la() && v != V_IVIEW; }
static uint32_t extra_mission(int v) {
    if (via_la_for(v)) return 0u;
    return v == V_NEWTOWN ? 0x7Fu : v == V_IVIEW ? 0xAEu : v == V_TRAIN ? 0xAAu : 0u;
}
static void cars_index_load(void);
static int s_cars_n_pub(void);
/* C177: Newtown gets the car select (its row opens the Day/Night screen = Day + the car list) when the package has car packs */
static int newtown_cars(void) { cars_index_load(); return s_cars_n_pub() > 0; }
/* C560 / C561 / C562 (Infrastructure #189 20.11.; chicago/c562/c562_spawn.c, included after the U2 plugin): one car list for
 * every map, the car select in Select Mission, the start-point screen after the car (Free Ride + Survival). Default OFF. */
static int c560_on(void);
static int c561_on(void);
static int c562_on(void);
static int c561_mission_row(void);                          /* the highlighted list row is a Select Mission row (armed) */
static int c561_d1_city(void);                              /* its Driver 1 mission's map (0..3), -1 none / a D2 mission */
static int c561_group(void);                                /* the group of the mission's own car, -1 none */
static int c561_row(int grp);                               /* its row in group grp (0 = top) */
static int c561_confirmed(void);                            /* a mission row's car list was confirmed (this visit) */
static int c561_d1_mission(void);                           /* its Driver 1 mission number, 0 = a Driver 2 mission */
static int c560_pick(int idx);                              /* a picked index row -> -1 when it is the running map's own car */
static int c562_screen(void);                               /* the start-point screen follows the car */
static int c562_nslots(void);
static const char* c562_slot_name(int k);
static const char* c562_title(void);
static void c562_dn_open(void);                             /* the Day/Night screen opened: no start chosen yet */
static void c562_choose(int k);                             /* cross on start row k (0 = Default Spawn) */
static int c561_d1_running(uint32_t m);                     /* d1_running: the Select Mission Driver 1 mission with a car pick */
static int c561r_map(void);                                 /* C561 r2 (#198): that mission's Driver 1 map (0..3), -1 = off / none */
static int c561_keep(int n);                                /* u2_arm: the player picked this Driver 2 mission's car (C561) */
static void c562_parse(uint32_t parsed, uint32_t a0, uint32_t a1);   /* the mission parse: the chosen start into the script */
static int s_page;                                        /* 0 = Driver 1 cities, 1 = Driver 2 cities, 2.. = C268 mission pages */
static int s_u2_page_to = -1;                             /* C268: the highlighted page row's target (MenuRow.city) */
static uint32_t s_pad_prev;

static uint32_t str_ptrs[16];
static void write_strings(void) {                          /* every label once, word-packed */
    static const char* all[] = { "Driver 1 cities", "Driver 2 cities", "Newtown", "Interview", "Desert",
                                 "Chicago", "Havana", "Las Vegas", "Rio" };
    uint32_t a = MENU_STR;
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++) {
        size_t n = strlen(all[i]) + 1;
        str_ptrs[i] = a;
        for (size_t k = 0; k < n; k += 4) {
            uint32_t w = 0;
            for (size_t b = 0; b < 4 && k + b < n; b++) w |= (uint32_t)(uint8_t)all[i][k + b] << (8 * b);
            psx_mod_write_word(a + (uint32_t)k, w);
        }
        a += (uint32_t)((n + 3) & ~3u);
    }
}
static uint32_t label_of(const MenuRow* r) {
    static const char* all[] = { "Driver 1 cities", "Driver 2 cities", "Newtown", "Interview", "Desert",
                                 "Chicago", "Havana", "Las Vegas", "Rio" };
    if (!r->label) return r->label_ptr;
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++)
        if (!strcmp(r->label, all[i])) return str_ptrs[i];
    return m353_on() ? m353_label(r->label) : 0;        /* #353: the MP rows' labels (guest memory) */
}
/* C268 U1 (chicago/u2/u2_plugin.c, CHI_U2=1): "Undercover (Driver 2)" row on page 0 + the mission pages (s_page >= 2) */
static int u2_pages(void);
static const MenuRow* u2_page0(const MenuRow* base, int nbase, int* n);
static const MenuRow* u2_page_rows(int page, int* n);
static uint32_t u2_page_title(int page);
static int u2_next_page(int page, int city);
static void u2_menu_cursor(int page, int cur);
static void u2_level_start(uint32_t parsed, uint32_t mission_word);
static int u2_music_song(uint32_t parsed, uint32_t mission_word);                    /* C319 (#102, chicago/u2/u2_music.c): the mission's song, -1 = none */
static int u2_start(int32_t* x, int32_t* z, int32_t* rot);
static void u2_register(void);
static void u2_frame_entry(void);
static void u2_lorry_dummy_frame(void);   /* C316 (#98, chicago/u2/u2_trucks.c) */
static uint32_t u2_spc_override(void);   /* C316 (#98, chicago/u2/u2_plugin.c): the special a mission's car targets need */
static uint32_t c528_spc_override(void); /* C528 (#183, chicago/c528/c528_secret.c): PrepareSecretCar's model 12 */
static uint32_t c309_spc_override(void);   /* C328 round 3 (chicago/c309/c309_demo.c): a Driver 2 demo's special (CHI_C328C) */
static int u2_rec_reserved(int r);
int u2_c353_spawn(int* bx2, int* bz2, int* rel, int* cookie);   /* C353 (#115, chicago/u2/u2_c353.c): Driver 2's chase traffic */
int u2_c353_centre(int* x2, int* z2);
int u2_c353_hold(int c);
int u2_c353_spawn_ok(int x2, int z2);
int u2_c451_keep(int c);   /* C451 (#154, chicago/u2/u2_c353.c): a car the player can see survives the chase-centre ping-out */
int u2_c422_nospawn(void);   /* C422 (#144, chicago/u2/u2_cutplay.c): a played D2 cutscene - no spawn (PingInCivCar, gInGameCutsceneActive) */
extern void c129_set_ping_cookie(int c);
static int u2_rec_lead(int r);                            /* C268 #90 (u2_plugin.c): the lead AI car's record */
static void u2_lead_frame(void);                          /* C268 #90: its controls, after C129's frame */
static void u2_mainmenu_vblank(void);
static void c287_vblank(void);   /* C287 (#86): the PRO stamp on the main menu (chicago/c287/c287_stamp.c, CHI_C287) */
static int c288_block_turn(void);  /* C288 (#86): no page turn while Select Mission's list is opening (u2_plugin.c) */
static const MenuRow* page_rows(int* n) {
    if (s_classic) { *n = (int)(sizeof s_classic_rows / sizeof s_classic_rows[0]); return s_classic_rows; }
    if ((s_page == M353_PAGE || s_page == M859_PAGE) && m353_on()) return m353_page_rows(n);   /* #353: the MP maps */
    if (s_page >= 2) return u2_page_rows(s_page, n);
    if (!s_page) return u2_page0(s_page1, (int)(sizeof s_page1 / sizeof s_page1[0]), n);
    if (s_page) { *n = s_page2d_n; return s_page2d; }
    if (s_page) { *n = (int)(sizeof s_page2 / sizeof s_page2[0]); return s_page2; }
    *n = (int)(sizeof s_page1 / sizeof s_page1[0]); return s_page1;
}
/* C181 (user 01.11.): Driving Games. Survival uses this selector (type 0x800967F4 = 0x13, Take a Ride 0x17): it gets the
 * weather + car screen like Take a Ride (the confirms' Survival skip at 0x801C4468 / 457C / 477C -> always the Day/Night
 * path; LA's row -> Miami's confirm), maps without a Survival setup yet are grey (stage 1: Miami / SF / LA / NY; before,
 * Newtown / Interview / Desert / D2 rows ran LA's Survival script in another level). CHI_C181=0: off. */
static int c181_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C181"); v = !(e && *e == '0'); } return v; }
static int c213b_on(void);                                  /* C213 round 2 (#45): see the C213 block */
static int surv_game(void) { return c181_on() && psx_mod_read_word(0x800967F4u) == 0x13u; }
static int surv_mission(uint32_t m) { return m >= 0x64u && m <= 0x67u && surv_game(); }
/* C181 stage 2: Pursuit (type 0x14, 0x6E + row), Getaway (0x15, 0x46 + row), Cross Town Checkpoint (0x12, 0x50 + row), Trail
 * Blazer (0x11, 0x5A + row); rows Miami 1 / 2, SF 1 / 2, LA 1 / 2, NY 1 / 2 (Getaway: one per city). The race confirm's
 * game call 0x801C57D8 goes through RCAVE (FRONTEND 0x801CE060, the old Take a Ride row table's free tail): the Day/Night
 * screen 0x801C4AE4 first (weather + car, as Take a Ride), back-out = no game. */
/* C181 rest: Dirt Track (type 0x16, Practice 0x97 + track / Time Trial 0x9B + track, CITY 6 Desert) goes through the same
 * race confirm: wx map 10 = the Desert, Day only (Q85 = B, final: the CHI_C181_DIRT_WX test switch for Driver 1's Rain / Dawn / Dusk / Snow effects is gone
 * on the Desert's day sky), car list = the Desert's own car + every pack (car set 6). */
#define WXM_DESERT 10
#define WXM_IVIEW 11   /* C194: Interview (Day only, the car list follows like Newtown's) */
static int race_game(void) {
    uint32_t t = psx_mod_read_word(0x800967F4u);
    return c181_on() && (t == 0x11u || t == 0x12u || t == 0x14u || t == 0x15u || t == 0x16u);
}
static int race_mission(uint32_t m) {
    uint32_t t = psx_mod_read_word(0x800967F4u);
    if (!race_game()) return 0;
    return t == 0x14u ? m >= 0x6Eu && m <= 0x75u : t == 0x15u ? m >= 0x46u && m <= 0x49u
         : t == 0x16u ? m >= 0x97u && m <= 0x9Eu
         : t == 0x12u ? m >= 0x50u && m <= 0x57u : m >= 0x5Au && m <= 0x61u;
}
/* the race list's chosen map (wx map numbering: 0 Miami, 1 SF, 2 LA, 4 NY, 10 Desert), -1 outside a race */
static int race_map(void) {
    if (!race_game()) return -1;
    if (psx_mod_read_word(0x800967F4u) == 0x16u) return WXM_DESERT;
    uint32_t race = psx_mod_read_word(0x801CE200u), row = psx_mod_read_word(0x801CE3BCu);
    uint32_t c = race == 1u ? row : row / 2u;
    return c == 0u ? 0 : c == 1u ? 1 : c == 2u ? 2 : c == 3u ? 4 : -1;
}
/* a Driving Game mission that runs in a map the player picked on the weather / car screen (Survival or a race) */
static int dg_mission(uint32_t m) { return surv_mission(m) || race_mission(m); }
static int s_la_day_sel;                                   /* C181: s_la_day was chosen on this frontend visit's screen */
/* C181 stage 3: Survival in the Driver 2 cities. assets/survival.bin (build_package, cityprofile.C181_SURVIVAL): "SRV1" + per
 * city id {flag, x, z, heading, cop x, cop z, cop heading} in D1 units = Driver 2's own Survival start (MISSIONS.BLK 292 /
 * 300 / 308 / 316) and Driver 1's one pursuing cop (script opcode 0x14) on a road lane ~7000 away. LA's Survival script
 * (0x66) runs in the D2 level (CITY 3); the mission parse hook rewrites its operands before the parse. Scores stay off
 * there until the own tables exist (stage 4: 0x80096F00 = 0 while it runs). */
static int32_t s_surv[D2C_NSET][7]; static int s_surv_state;    /* 0 unread, 1 loaded, -1 none (#353: + rows 4..8) */
static int s_surv_sel;                                     /* a new-map Survival row was confirmed on this frontend visit */
static void surv_load(void) {
    if (s_surv_state) return;
    s_surv_state = -1;
    FILE* f = fopen(ASSET_ROOT "survival.bin", "rb");
    if (!f) return;
    uint8_t b[4 + D2C_NSET * 7 * 4];
    size_t got = fread(b, 1, sizeof b, f);
    if ((got == 4u + 28u * D2C_N || got == sizeof b) && !memcmp(b, "SRV1", 4)) {   /* #353: 9 rows when the package has MP sets */
        for (int c = 0; c < D2C_NSET; c++) for (int k = 0; k < 7; k++) s_surv[c][k] = 4u + 28u * (size_t)c + 28u <= got ? (int32_t)le32(b + 4 + 28 * c + 4 * k) : 0;
        s_surv_state = 1;
    }
    fclose(f);
}
static int surv_d2_ok(int v) { surv_load(); int id = d2_id_of(v); return id >= 0 && s_surv_state == 1 && s_surv[id][0] != 0 && s_have_city[id]; }
/* C181 stage 3 Newtown (Infrastructure #9 02.11.): Survival on Newtown with Driver 1 Miami's police car as Newtown's cop
 * (Newtown has none: lump 28 entry 0 = a placeholder box). assets/cars/nt_cop.bin (newtown_cop.py, 'NCP1': the Miami cop's
 * models with page byte 127, its textures repacked into one 256 x 128 block for Newtown's free tpage slot VRAM (896, 256),
 * 12 CLUTs for (896, 384 + k), Miami's cop COS row and AI zone rows). LA's Survival script runs with CITY 7 (CITY opcode
 * word), start / heading / cop rewritten (Newtown road 8: start (18000, 7500) heading 0, cop (19500, 0) heading 0); C79 /
 * C141 (no police in Newtown) stay for Take a Ride only. Host-only (M8
 * list): the asset load, VRAM upload, model / table words (a PS1 build: a CD file read at the level load + the same words).
 * CHI_C181_NT=0: off. */
static uint8_t* s_ntc; static uint32_t s_ntc_n; static int s_ntc_state;   /* 0 unread, 1 loaded, -1 none */
static const uint8_t* ntc_chunk(const char* tag, uint32_t* size) {
    if (!s_ntc || s_ntc_n < 12u) return NULL;
    uint32_t n = (uint32_t)le32(s_ntc + 8), p = 12u;
    for (uint32_t i = 0; i < n && p + 8u <= s_ntc_n; i++) {
        uint32_t sz = (uint32_t)le32(s_ntc + p + 4);
        if (p + 8u + sz > s_ntc_n) return NULL;
        if (!memcmp(s_ntc + p, tag, 4)) { if (size) *size = sz; return s_ntc + p + 8; }
        p += 8u + ((sz + 3u) & ~3u);
    }
    return NULL;
}
static int nt_surv_ok(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C181_NT"); en = !(e && *e == '0'); }   /* default on (d2 cities 21) */
    if (!en || !c181_on()) return 0;
    if (!s_ntc_state) {
        s_ntc_state = -1;
        FILE* f = fopen(ASSET_ROOT "cars/nt_cop.bin", "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
            if (sz > 12 && sz < (1 << 20) && (s_ntc = (uint8_t*)malloc((size_t)sz)) != NULL) s_ntc_n = (uint32_t)fread(s_ntc, 1, (size_t)sz, f);
            fclose(f);
            uint32_t n1, n2;
            if (s_ntc && s_ntc_n >= 12u && !memcmp(s_ntc, "NCP1", 4) && ntc_chunk("MCLN", &n1) && ntc_chunk("TEXL", &n2) && n2 == 16384u) {
                s_ntc_state = 1;
                fprintf(stdout, "driver.chicago: C181 Newtown cop asset %u B\n", (unsigned)s_ntc_n);
            } else { free(s_ntc); s_ntc = NULL; s_ntc_n = 0; }
        }
    }
    return s_ntc_state == 1;
}
static int surv_row_ok(const MenuRow* r) {
    return r->kind != R_CITY || r->virt < 0 || r->virt == V_LA || surv_d2_ok(r->virt) || (r->virt == V_NEWTOWN && nt_surv_ok());
}
/* Newtown Survival confirmed on this frontend visit and its level runs (CITY 7) or loads */
static int nt_surv_now(void) {
    return s_slot_enabled && !s_classic && s_surv_sel && s_virtual == V_NEWTOWN && nt_surv_ok()
        && surv_mission(psx_mod_read_word(MISSION_NUMBER));
}
/* a Survival in a map Driver 1 has no table for (D2 cities, Newtown; stage 3) is running */
static int surv_new_map(void) {
    if (!s_slot_enabled || s_classic || !surv_mission(psx_mod_read_word(MISSION_NUMBER))) return 0;
    uint32_t c = psx_mod_read_word(CITY_WORD);
    return (c == 3u && d2_virtual(s_virtual)) || (c == 7u && s_virtual == V_NEWTOWN && s_surv_sel);
}
static int row_kind(const MenuRow* r) {
    if (r->kind == R_CITY && !s_classic && surv_game() && !surv_row_ok(r)) return R_GREY;
    return r->kind;
}
static int row_usable(const MenuRow* r) {
    if (row_kind(r) == R_GREY) return 0;
    if (r->kind == R_CITY && r->virt != V_LA && r->virt < 0) {   /* Miami, SF, NY: only when unlocked */
        int unlocked = (int)psx_mod_read_word(0x800967E0u);
        int order = r->city == 0 ? 0 : r->city == 1 ? 1 : 3;      /* menu order: Miami, SF, LA, NY */
        return unlocked < 1 || unlocked > 4 || order < unlocked;
    }
    if (r->virt == V_LA) {
        int unlocked = (int)psx_mod_read_word(0x800967E0u);
        return unlocked < 1 || unlocked > 4 || 2 < unlocked;
    }
    return 1;
}
/* C843 (Infrastructure #358, 10.12.; CHI_C843=1, default OFF): on the MP maps page (#353) the picture quad (LA's POLY_FT4
 * 0x801D2D60, xy words +8/+0x10/+0x18/+0x20, frontend x 0..639) covered the end of the long row "Las Vegas MP map". Only there
 * the quad moves CHI_C843_DX (24) to the right; the other pages keep Driver 1's position (put back when the MP page is left).
 * Host plugin write like the rest of the menu code (M8: guest patcher). */
static void c843_picture(void) {
    static int on = -1, dx = 24, shifted = 0;
    static uint32_t orig[4], moved0;
    static const uint32_t off[4] = { 0x08u, 0x10u, 0x18u, 0x20u };
    if (on < 0) {
        const char* e = getenv("CHI_C843"); on = e && *e == '1';
        e = getenv("CHI_C843_DX"); if (e && *e) dx = atoi(e);
    }
    if (!on) return;
    if ((s_page == M353_PAGE || s_page == M859_PAGE) && m353_on()) {
        if (shifted && psx_mod_read_word(0x801D2D60u + off[0]) == moved0) return;
        for (int i = 0; i < 4; i++) {
            orig[i] = psx_mod_read_word(0x801D2D60u + off[i]);
            psx_mod_write_word(0x801D2D60u + off[i], (orig[i] & 0xFFFF0000u) | ((orig[i] + (uint32_t)dx) & 0xFFFFu));
        }
        moved0 = psx_mod_read_word(0x801D2D60u + off[0]); shifted = 1;
    } else if (shifted) {
        if (psx_mod_read_word(0x801D2D60u + off[0]) == moved0)
            for (int i = 0; i < 4; i++) psx_mod_write_word(0x801D2D60u + off[i], orig[i]);
        shifted = 0;
    }
}
static void menu_tables(void) {
    if (!str_ptrs[0]) write_strings();
    int n;
    const MenuRow* rows = page_rows(&n);
    int order[MENU_MAX_ROWS], k = 0;
    for (int i = 0; i < n; i++)
        if (row_usable(&rows[i])) order[k++] = i;
    for (int r = 0; r < MENU_MAX_ROWS; r++) {
        const MenuRow* row = &rows[r < n ? r : n - 1];
        for (int w = 0; w < 3; w++) {
            uint32_t fn = r < n && row_kind(row) != R_GREY ? row->fn[w] : NOP_FN;
            if (w == 2 && r < n && row_kind(row) != R_GREY
                && ((row->virt == V_LA && (s_have_laday || surv_game()))
                    || ((row->virt == V_NEWTOWN || row->virt == V_IVIEW || (row->virt == V_TRAIN && c213b_on())) && newtown_cars())))
                fn = 0x001C444Cu;                         /* C63: Miami's confirm = the Day/Night screen (C177: Newtown's car list) */
            if (w == 2 && r < n && fn == 0x001C4674u && c561_on() && row->virt != V_LA && s_page >= 2 && row_kind(row) == R_CITY)
                fn = 0x001C444Cu;                         /* C561: a Select Mission row -> the Day/Night screen = the car list */
            psx_mod_write_word(MENU_ADDR + 16u * r + 4u * w, fn);
        }
        int up = r, down = r;
        for (int i = 0; i < k; i++)
            if (order[i] == r) { up = order[(i + k - 1) % k]; down = order[(i + 1) % k]; }
        psx_mod_write_word(MENU_ADDR + 16u * r + 12u, (uint32_t)r | ((uint32_t)r << 8) | ((uint32_t)up << 16) | ((uint32_t)down << 24));
    }
    /* the drawn list: page header (y 150), rows from y 180 every 30, terminator */
    uint32_t cur = psx_mod_read_word(MENU_CURSOR);
    int y0 = s_classic ? 210 : 168, step = s_classic ? 40 : 30;
    int mid = !s_classic && c213b_on();                    /* C213B (h): the page title centred (x 320, centre flag 0x200) */
    psx_mod_write_word(MENU_LIST + 0u, ((s_classic ? 150u : 140u) << 16) | (mid ? 320u : 40u));
    psx_mod_write_word(MENU_LIST + 4u, mid ? 0x200u : 0u);
    psx_mod_write_word(MENU_LIST + 8u, s_classic ? 0x001C0324u : (s_page == M353_PAGE || s_page == M859_PAGE) && m353_on() ? m353_label("Driver 2 MP maps")
                       : s_page >= 2 ? u2_page_title(s_page) : str_ptrs[s_page ? 1 : 0]);   /* "Take A Ride:" (#353: the MP page's title) */
    psx_mod_write_word(MENU_LIST + 12u, 0xFFFFFFFFu);
    for (int r = 0; r < n; r++) {
        uint32_t s = MENU_LIST + 16u * (uint32_t)(r + 1);
        psx_mod_write_word(s + 0u, ((uint32_t)(y0 + step * r) << 16) | 26u);
        static int grey = -1;                             /* struct byte +5 of a greyed row (font colour) */
        if (grey < 0) { const char* g = getenv("CHI_MENU_GREY"); grey = g ? (int)strtol(g, 0, 0) : 3; }   /* small, dimmer style */
        /* C293 (Infrastructure #84 09.11., user probe 45: 'greyed-out cities in the Survival list are drawn in a smaller font;
         * same size, still grey'): the FRONTEND list draw (0x801C1BFC) passes byte +4 as the font (0 = the rows' font, 1 its
         * highlight, 3 = the small font) and +12 as the colour of 0x800E6F14 / 0x800E7398's textured quads (r 0xFF = neutral
         * 0x80, else r g b modulate the letters): a greyed row = font 0 + a dim colour (CHI_C293_TINT, r | g << 8 | b << 16).
         * Every R_GREY row (Survival, unpackaged D2 rows). Runtime CHI_C293 (default ON since #84 10.11., =0 off). Host-only like the list. */
        static int c293 = -1; static uint32_t tint;
        if (c293 < 0) {
            const char* e = getenv("CHI_C293"); c293 = !(e && *e == '0');   /* default ON since #84 10.11. */
            e = getenv("CHI_C293_TINT"); tint = e && *e ? (uint32_t)strtoul(e, 0, 0) : 0x00606060u;
        }
        int gr = row_kind(&rows[r]) == R_GREY;
        psx_mod_write_word(s + 4u, gr ? (c293 ? 0u : (uint32_t)grey) : (uint32_t)r == cur ? 1u : 0u);
        psx_mod_write_word(s + 8u, label_of(&rows[r]));
        psx_mod_write_word(s + 12u, gr && c293 ? tint : 0xFFFFFFFFu);
    }
    uint32_t t = MENU_LIST + 16u * (uint32_t)(n + 1);
    psx_mod_write_word(t + 0u, 0xFFFFFFFFu);
    psx_mod_write_word(t + 4u, 0);
    psx_mod_write_word(t + 8u, 0);
    psx_mod_write_word(t + 12u, 0xFFFFFFFFu);
    c843_picture();
}
/* what a row's highlight handler does, for the first row after a page turn (the cursor lands
 * there without the menu calling its handler): city index, picture, caption */
static void apply_first_row(void) {
    if (s_page) {                                         /* Chicago: LA's handler */
        psx_mod_write_word(CITY_WORD, 3u);
        psx_mod_write_word(0x801D2DB0u, 0x801D2D60u);
        psx_mod_write_word(0x801CDFC4u, 0x001C037Cu);
        psx_mod_write_word(0x801CDFC0u, (0xC8u << 16) | 0x148u);
        select_virtual((s_page == M353_PAGE || s_page == M859_PAGE) && m353_on() ? m353_first_virt() : V_CHICAGO); s_slot_chicago = 1;   /* #353 */
    } else {                                              /* Miami's handler */
        psx_mod_write_word(CITY_WORD, 0u);
        psx_mod_write_word(0x801D2DB0u, 0x801D2D10u);
        psx_mod_write_word(0x801CDFC4u, 0x001C03ACu);
        psx_mod_write_word(0x801CDFC0u, (0xB6u << 16) | 0x147u);
    }
}

/* Chicago's own Take a Ride picture (Design 14.10., design/previews; assets/chicago_preview.bin = 128 x 232 4-bit
 * + 16-colour CLUT). The Chicago row borrows LA's handler, i.e. LA2's quad: texpage 0x0008 (VRAM x 512, y 0), u 0..127,
 * v 0..227, CLUT 0x447C (VRAM 960, 273). While the Chicago row is highlighted the plugin uploads Chicago's block
 * (rows 2..229 of the 232) and CLUT over LA2's with a GP0 0xA0 CPU->VRAM copy, the command libgpu's LoadImage
 * sends; any other row restores LA2 from a copy taken before the first upload. Host-only (M8: a FRNT.B1 page +
 * TPDATA / FECLUT entries and the Chicago row's own quad). */
#define PREVIEW_X 512
#define PREVIEW_Y 0
#define PREVIEW_W 32               /* halfwords = 128 4-bit pixels */
#define PREVIEW_H 228
#define PREVIEW_CLUT_X 960
#define PREVIEW_CLUT_Y 273
static uint16_t s_prev_chi[PREVIEW_W * 232], s_prev_chi_clut[16], s_prev_la[PREVIEW_W * PREVIEW_H], s_prev_la_clut[16];
static int s_prev_have, s_prev_saved, s_prev_rows;
static void vram_upload(int x, int y, int w, int h, const uint16_t* px) {
    gpu_write_gp0(0xA0000000u);
    gpu_write_gp0(((uint32_t)y << 16) | (uint32_t)x);
    gpu_write_gp0(((uint32_t)h << 16) | (uint32_t)w);
    for (int i = 0; i + 1 < w * h; i += 2)
        gpu_write_gp0((uint32_t)px[i] | ((uint32_t)px[i + 1] << 16));
}
const uint16_t* gpu_c777_rect(int x, int y, int w, int h);   /* C777 (#297, runtime gpu_render.c; PSX_C777, default OFF) */
static int vram_matches(int x, int y, int w, int h, const uint16_t* px) {
    const uint16_t* c = gpu_c777_rect(x, y, w, h);      /* C777: the rect's copy (fenced only after a write there); NULL = off */
    for (int i = 0; i < w * h; i += 37)
        if ((c ? c[i] : gpu_vram_peek(x + i % w, y + i / w)) != px[i]) return 0;
    return 1;
}
static void preview_load(void) {
    FILE* f = fopen(apath(s_d2c[s_assets_city].preview), "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    s_prev_rows = (int)((size - 32) / (2 * PREVIEW_W));         /* 228 (exact) or 232 (rows 2..229 shown) */
    if (s_prev_rows == 228 || s_prev_rows == 232)
        s_prev_have = fread(s_prev_chi, 2, (size_t)(PREVIEW_W * s_prev_rows), f) == (size_t)(PREVIEW_W * s_prev_rows)
                      && fread(s_prev_chi_clut, 2, 16, f) == 16;
    fclose(f);
}
/* C73/C46 (17.10., Polish: "ghost towers" in the sky): the menu mark stays in RAM after the frontend, so this ran
 * every vblank in game too and, with the Chicago row still under the cursor, put the picture back over VRAM
 * x 512, y 0..227 = the left half of the level's sky page (texpage 8), i.e. dome pieces 0/1 of every band showed it.
 * Now only a change of the highlighted row uploads (Chicago picture) or restores (LA2); the cursor does not move in
 * game, so the level's own sky upload stays intact. */
static int s_prev_state = -1;
static void preview_vblank(int chicago_row) {
    if (!s_prev_have)
        return;
    if (chicago_row == s_prev_state)
        return;
    s_prev_state = chicago_row;
    const uint16_t* chi = s_prev_chi + (s_prev_rows == 232 ? 2 * PREVIEW_W : 0);   /* LA2's quad shows 228 rows */
    if (chicago_row) {
        if (vram_matches(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, chi))
            return;
        if (!s_prev_saved) {                              /* LA2 as the frontend loaded it */
            for (int i = 0; i < PREVIEW_W * PREVIEW_H; i++)
                s_prev_la[i] = gpu_vram_peek(PREVIEW_X + i % PREVIEW_W, PREVIEW_Y + i / PREVIEW_W);
            for (int i = 0; i < 16; i++) s_prev_la_clut[i] = gpu_vram_peek(PREVIEW_CLUT_X + i, PREVIEW_CLUT_Y);
            s_prev_saved = 1;
        }
        vram_upload(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, chi);
        vram_upload(PREVIEW_CLUT_X, PREVIEW_CLUT_Y, 16, 1, s_prev_chi_clut);
    } else if (s_prev_saved && vram_matches(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, chi)) {
        vram_upload(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, s_prev_la);
        vram_upload(PREVIEW_CLUT_X, PREVIEW_CLUT_Y, 16, 1, s_prev_la_clut);
    }
}

/* C206 (Infrastructure #26, 06.11.; Design's pictures, design/previews/README.md C206): a Take a Ride picture for every
 * selector row without a Driver 1 picture of its own: Chicago, Havana, Las Vegas, Rio, Newtown, Desert, Interview
 * (Miami / SF / LA / NY keep theirs). build_package (CHI_C206=1) runs design/previews/make_c206.py on the player's discs
 * and writes assets/c206/NAME.bin = 128 x 228 4-bit (14592 B) + CLUT (32 B); a missing file = that row keeps LA2. All of
 * these rows use LA's highlight handler, i.e. LA2's quad, so the picture goes over LA2's slot + CLUT exactly as Chicago's
 * did (vram_upload above; LA2 copy s_prev_la shared). Upload only on a change of the highlighted row (C73: never in game),
 * and only while the slot holds the frontend's LA2 or one of ours; restore LA2 when a row without one is highlighted.
 * Repair: back in the frontend with the cursor still on a picture row (FRONTEND reloaded LA2) on Take a Ride's city list.
 * With assets/c206 absent the older chicago_preview.bin / preview.bin path below runs unchanged. Host-only (M8 list: as
 * Chicago's picture; a PS1 build: FRNT pages + TPDATA / FECLUT entries per picture). */
/* C206 v6 (Infrastructure #29 06.11., design/previews/README 'C206 v4' wiring): + the page rows' covers: the row that says
 * "Driver 2 cities" (page 1's last) shows D2CITIES (Driver 2's FELOAD), "Driver 1 cities" (page 2's last) D1CITIES (Driver 1's
 * MLOAD); their handlers are NOPs, so while one is highlighted the plugin also sets LA's quad (as apply_first_row) */
#define C206_N 19
#define C909_0 14          /* C909: first of the five pictures in Driver 1's style */
#define C206_D1CITIES 7
#define C206_D2CITIES 8
static const char* const s_c206_names[C206_N] = { "CHICAGO", "HAVANA", "VEGAS", "RIO", "NEWTOWN", "DESERT", "INTERVIEW",
                                                  "D1CITIES", "D2CITIES",
                                                  "CHICAGO_MP", "HAVANA_MP", "VEGAS_MP", "RIO_MP", "RIO_TRACK",   /* #353 */
                                                  "C909_CHICAGO", "C909_HAVANA", "C909_VEGAS", "C909_RIO", "C909_NEWTOWN" };
/* C909 (Infrastructure #417 23.12.; CHI_C909=1, default OFF): cut-out city pictures in Driver 1's style, made at Prepare from the
 * player's discs (build_package c909_assets, 4-bit = LA2's slot + CLUT only) for the four Driver 2 cities + Newtown in every list
 * (Take a Ride, Survival, the Driver 2 mission pages); every MP map row (sets 4..8, both pages) shows its parent city's picture.
 * A picture that is not in the package = the row keeps the C206 one. OFF: the files are not opened. PS1 path: as C206 (4-bit). */
static int c909_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C909"); v = e && *e == '1'; } return v; }
/* C206 8-bit (Infrastructure #38 06.11., user review of probe 41 'the covers look really bad, colours missing'): (1) the covers'
 * CLUTs held pure black as 0x0000 = transparent on the PS1, so the menu's white map showed through Tanner / the dark parts
 * (make_c206 now writes black as 0x8000; LA's quad is POLY_FT4 code 0x2C, opaque, so the STP bit changes nothing else).
 * (2) A picture file of 29696 B = 128 x 228 BYTES + a 256-entry CLUT is an 8-bit picture (package CHI_C206_BPP=8: the four
 * cities, Newtown, both covers): it fills LA2's slot AND SF2's (VRAM 512..575 x 0..227, 64 halfwords; only one picture is
 * drawn at a time, SF's row restores SF2), its CLUT goes to (768, 255) (a row the frontend leaves empty: pages 12-15 rows
 * 211..255 are zero in the city list and the Day / Night screen, measured 06.11.), and while it is up LA's quad (FRONTEND
 * prim 0x801D2D60: uv0+clut word +0xC, uv1+tpage word +0x14) is switched to colour mode 1 (tpage 0x0088) and that CLUT (0x3FF0).
 * Everything the slot / CLUT row / quad held is saved before the first upload and put back when a row without a picture is
 * highlighted. 4-bit files (14624 B) work as before. Host-only (M8: an 8-bit FRNT page + CLUT row + per-row quad words). */
#define C206_W8          64                 /* halfwords of an 8-bit picture (128 px) */
#define C206_CLUT8_X     768
#define C206_CLUT8_Y     255
#define C206_QUAD        0x801D2D60u        /* LA's picture quad (POLY_FT4) */
#define C206_QUAD_CLUT   (C206_QUAD + 0xCu) /* u0 v0 | clut << 16 */
#define C206_QUAD_TPAGE  (C206_QUAD + 0x14u)/* u1 v1 | tpage << 16 */
static uint16_t* s_c206_px[C206_N];
static uint16_t s_c206_clut[C206_N][256];
static uint8_t s_c206_8[C206_N];                 /* 1 = 8-bit picture */
static uint16_t s_c206_sf2[(C206_W8 - PREVIEW_W) * PREVIEW_H], s_c206_clut8_orig[256];   /* SF2's half + the CLUT row as found */
static uint32_t s_c206_quad_orig[2];             /* LA's quad words (clut, tpage) as found */
static int s_c206_state;                         /* 0 unread, 1 at least one picture, -1 none (older path) */
static int s_c206_want = -1, s_c206_cur = -1;    /* highlighted row's picture; the picture we put in LA2's slot (-1 none) */
static int c206_load(void) {
    if (s_c206_state) return s_c206_state > 0;
    s_c206_state = -1;
    for (int k = 0; k < (c909_on() ? C206_N : C909_0); k++) {
        char path[192];
        snprintf(path, sizeof path, "%sc206/%s.bin", ASSET_ROOT, s_c206_names[k]);
        FILE* f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        int b8 = sz == 2L * C206_W8 * PREVIEW_H + 512, w = b8 ? C206_W8 : PREVIEW_W, nc = b8 ? 256 : 16;
        uint16_t* px = (uint16_t*)malloc(sizeof(uint16_t) * (size_t)(w * PREVIEW_H));
        if (px && (b8 || sz == 2L * PREVIEW_W * PREVIEW_H + 32) && fread(px, 2, (size_t)(w * PREVIEW_H), f) == (size_t)(w * PREVIEW_H)
            && fread(s_c206_clut[k], 2, (size_t)nc, f) == (size_t)nc && fgetc(f) == EOF) {
            s_c206_px[k] = px; s_c206_8[k] = (uint8_t)b8; s_c206_state = 1;
        } else {
            free(px);
            fprintf(stderr, "driver.chicago: C206 %s: wrong size, row keeps LA's picture\n", path);
        }
        fclose(f);
    }
    if (s_c206_state > 0) {
        fprintf(stdout, "driver.chicago: C206 selector pictures:");
        for (int k = 0; k < C206_N; k++) if (s_c206_px[k]) fprintf(stdout, " %s%s", s_c206_names[k], s_c206_8[k] ? "(8-bit)" : "");
        fprintf(stdout, "\n"); fflush(stdout);
    }
    return s_c206_state > 0;
}
static int u2_page_row_game(int page, uint32_t label_ptr);   /* C340 (#109): chicago/u2/u2_plugin.c */
static int c340_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C340"); v = !(e && *e == '0'); } return v; }   /* default ON since #109's window (11.11.), =0 = D1CITIES on mission pages */
static int c206_pic_of(const MenuRow* r) {
    if (!r) return -1;
    int virt = r->virt, k;
    int g = r->kind == R_PAGE && !r->label && s_page >= 2 && c340_on() ? u2_page_row_game(s_page, r->label_ptr) : 0;
    if (g)                                       /* C340: Select Mission / mission pages: the game the row's list belongs to */
        k = g == 2 ? C206_D2CITIES : C206_D1CITIES;
    else if (r->kind == R_PAGE)                  /* page rows: by what the row says (page 1 "Driver 2 cities", page 2 "Driver 1 cities") */
        k = r->label && strstr(r->label, "Driver 2") ? C206_D2CITIES : r->label && strstr(r->label, "Driver 1") ? C206_D1CITIES
          : (s_page ? C206_D1CITIES : C206_D2CITIES);
    else
        k = virt == V_CHICAGO ? 0 : virt == V_HAVANA ? 1 : virt == V_VEGAS ? 2 : virt == V_RIO ? 3
          : virt == V_NEWTOWN ? 4 : virt == V_TRAIN ? 5 : virt == V_IVIEW ? 6
          : m353_set_of(virt) >= 0 ? 9 + m353_set_of(virt) - D2C_MP0 : -1;   /* #353: the MP maps' loading-screen pictures */
    if (c909_on()) {                             /* C909: the city's new picture; an MP set shows its parent city's */
        int set = r->kind == R_PAGE ? -1 : m353_set_of(virt), c = r->kind == R_PAGE ? -1 : set >= 0 ? d2_parent(set) : k <= 4 ? k : -1;
        if (c >= 0 && s_c206_px[C909_0 + c]) return C909_0 + c;
    }
    return k >= 0 && s_c206_px[k] ? k : -1;
}
static int c206_slot_is(const uint16_t* px) { return vram_matches(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, px); }
/* the slot holds picture k (an 8-bit one: both halves) */
static int c206_slot_is_pic(int k) {
    return s_c206_8[k] ? vram_matches(PREVIEW_X, PREVIEW_Y, C206_W8, PREVIEW_H, s_c206_px[k]) : c206_slot_is(s_c206_px[k]);
}
/* LA's quad words: 8-bit mode + our CLUT row, or the words as the frontend had them (callers only run it inside the list) */
static void c206_quad(int eight) {
    if (!s_c206_quad_orig[1]) return;            /* not saved yet */
    uint32_t c = psx_mod_read_word(C206_QUAD_CLUT), p = psx_mod_read_word(C206_QUAD_TPAGE);
    uint32_t wc = eight ? (c & 0xFFFFu) | ((uint32_t)((C206_CLUT8_Y << 6) | (C206_CLUT8_X >> 4)) << 16) : s_c206_quad_orig[0];
    uint32_t wp = eight ? (p & 0xFFFFu) | ((((s_c206_quad_orig[1] >> 16) & ~0x180u) | 0x80u) << 16) : s_c206_quad_orig[1];
    if (c != wc) psx_mod_write_word(C206_QUAD_CLUT, wc);
    if (p != wp) psx_mod_write_word(C206_QUAD_TPAGE, wp);
}
static void c206_put(int k) {
    if (s_c206_8[k]) {
        vram_upload(PREVIEW_X, PREVIEW_Y, C206_W8, PREVIEW_H, s_c206_px[k]);
        vram_upload(C206_CLUT8_X, C206_CLUT8_Y, 256, 1, s_c206_clut[k]);
    } else {
        vram_upload(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, s_c206_px[k]);
        vram_upload(PREVIEW_X + PREVIEW_W, PREVIEW_Y, C206_W8 - PREVIEW_W, PREVIEW_H, s_c206_sf2);   /* SF2 as found */
        vram_upload(PREVIEW_CLUT_X, PREVIEW_CLUT_Y, 16, 1, s_c206_clut[k]);
        if (s_c206_cur >= 0 && s_c206_8[s_c206_cur]) vram_upload(C206_CLUT8_X, C206_CLUT8_Y, 256, 1, s_c206_clut8_orig);
    }
    c206_quad(s_c206_8[k]);
    s_c206_cur = k;
}
/* everything the pictures overwrite, as the frontend loaded it (first upload) */
static void c206_save(void) {
    for (int i = 0; i < PREVIEW_W * PREVIEW_H; i++)
        s_prev_la[i] = gpu_vram_peek(PREVIEW_X + i % PREVIEW_W, PREVIEW_Y + i / PREVIEW_W);
    for (int i = 0; i < 16; i++) s_prev_la_clut[i] = gpu_vram_peek(PREVIEW_CLUT_X + i, PREVIEW_CLUT_Y);
    for (int i = 0; i < (C206_W8 - PREVIEW_W) * PREVIEW_H; i++)
        s_c206_sf2[i] = gpu_vram_peek(PREVIEW_X + PREVIEW_W + i % (C206_W8 - PREVIEW_W), PREVIEW_Y + i / (C206_W8 - PREVIEW_W));
    for (int i = 0; i < 256; i++) s_c206_clut8_orig[i] = gpu_vram_peek(C206_CLUT8_X + i, C206_CLUT8_Y);
    s_c206_quad_orig[0] = psx_mod_read_word(C206_QUAD_CLUT);
    s_c206_quad_orig[1] = psx_mod_read_word(C206_QUAD_TPAGE);
    s_prev_saved = 1;
}
static void c206_restore(void) {
    int was8 = s_c206_cur >= 0 && s_c206_8[s_c206_cur];
    vram_upload(PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H, s_prev_la);
    vram_upload(PREVIEW_CLUT_X, PREVIEW_CLUT_Y, 16, 1, s_prev_la_clut);
    if (was8) {
        vram_upload(PREVIEW_X + PREVIEW_W, PREVIEW_Y, C206_W8 - PREVIEW_W, PREVIEW_H, s_c206_sf2);
        vram_upload(C206_CLUT8_X, C206_CLUT8_Y, 256, 1, s_c206_clut8_orig);
    }
    c206_quad(0);
    s_c206_cur = -1;
}
static void c206_vblank(const MenuRow* row) {
    int want = c206_pic_of(row);
    /* the drawn picture quad (0x801D2DB0): LA's 0x801D2D60 / Miami's 0x?01D2D10 etc. in the list; in game the word is
     * reused (e.g. 0x66000100) while the screen id / list words keep the city list's values (measured 06.11.) */
    int fe = (psx_mod_read_word(0x801D2DB0u) & 0x7FFFFF00u) == 0x001D2D00u;
    if (want == s_c206_want) {                   /* no change: only the repair (frontend reloaded LA2, LA's quad drawn) */
        if (want >= 0 && fe && s_prev_saved && (psx_mod_read_word(0x801D2DB0u) & 0x7FFFFFFFu) == 0x001D2D60u
            && c206_slot_is(s_prev_la)) {
            s_c206_quad_orig[0] = psx_mod_read_word(C206_QUAD_CLUT);     /* the reloaded overlay's own quad words */
            s_c206_quad_orig[1] = psx_mod_read_word(C206_QUAD_TPAGE);
            c206_put(want);
        } else if (want >= 0 && fe && s_c206_cur == want && s_c206_8[want])
            c206_quad(1);                        /* LA's quad stays in 8-bit mode while our 8-bit picture is up */
        return;
    }
    s_c206_want = want;
    if (want >= 0) {
        if (!fe) return;                         /* never outside the list (C73) */
        if (s_prev_saved && c206_slot_is_pic(want)) { s_c206_cur = want; c206_quad(s_c206_8[want]); return; }
        if (!s_prev_saved) {                     /* LA2 (+ SF2, the CLUT row, LA's quad) as the frontend loaded it */
            c206_save();
        } else if (!c206_slot_is(s_prev_la) && !(s_c206_cur >= 0 && c206_slot_is_pic(s_c206_cur))) {
            s_c206_cur = -1;                     /* the slot holds something else (a level's texture): leave it */
            return;
        }
        c206_put(want);
    } else if (s_c206_cur >= 0 && s_prev_saved && c206_slot_is_pic(s_c206_cur)) {
        if (fe) c206_restore();                  /* the quad words are overlay memory: only inside the list */
        else s_c206_want = -2;                   /* outside the list: try again when the list is back */
    }
}

