/* C371 (Infrastructure #115, 11.11.): Driver 2's mission bars in Driver 1's look (CHI_C371, runtime, default ON inside CHI_U2 since #115's window 11.11. (=0 off);
 * inside CHI_U2). #included by u2_plugin.c (uses s_u2, u2_car_info, u2_print, u2_text_width).
 * Driver 2 (REDRIVER2 overlay.c InitOverlays / DrawPercentageBar / DrawProximityBar, mission.c, leadai.c):
 *  - DamageBar (xpos gOverlayXOppPos, ypos 24, flags 1 = filled from the right, tag 'Damage'): EnablePercentageBar(maxDamage) for a
 *    ram target (MRProcessTarget case 0 with chasing.maxDamage, not M2 / M6; M11 / M13 / M26 x 3/4) and a lead AI car (MRCreateCar);
 *    position = RegisterChaseHit's hits (mission.c 1156) or the lead car's totalDamage (leadai.c 2769); off when the car becomes
 *    'to be stolen'. Drawn by DrawOverlay every frame while active.
 *  - ProxyBar (xpos gOverlayXPos, ypos 46, tag 'Proximity'): a tail target (0x10) sets active + position = distance every frame;
 *    DrawProximityBar (mdraw.c DrawMission): a red -> green -> red gradient over TAIL_TOOCLOSE 4000 .. TAIL_TOOFAR 15900 with a
 *    dark 2-wide marker at the distance and a grey frame.
 * Ours: the core keeps dmgbar_max / dmgbar_pos / proxy_dist (#77). The DamageBar = Driver 1's OWN target damage bar (the same
 * PERCENTAGE_BAR struct at 0x800BE9C4: x 332, y 24, width 164, flags 1 = Driver 2's DamageBar; the frame's HUD block 0x80025AF0
 * draws it with FUN_80056BDC from the mission block +0x2D8 / +0xF8 car's +0x17C): +0x2D8 = -1, +0xF8 = a guest word block whose
 * +0x17C holds the position, the struct's max / active set; Driver 1's words put back when the bar goes. The ProxyBar = Driver
 * 2's gradient + marker drawn in the HUD hook at Driver 1's bar geometry (x 16, width 164, height 10 of Driver 1's 320-wide HUD
 * space = x 8 / 5 on the 512 screen) one row under the Felony bar (y 68), its tag in Driver 1's font. Host-only (M8: the same
 * words from the guest core; the proximity prims from guest code). */
static void u2_print(const char* s, int x, int y, uint8_t r, uint8_t g, uint8_t b);   /* (below in u2_plugin.c) */
static int c371_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C371"); v = !(e && *e == '0'); } return v; }
#define C371_BAR   0x800BE9C4u        /* Driver 1's target damage bar (PERCENTAGE_BAR: +0 tag, +4 x, +6 y, +8 w, +0xA h, +0xC pos, +0xE max, +0x14 flags, +0x18 active) */
#define C371_FEL   0x800BE998u        /* Driver 1's felony bar */
#define C371_D1M   0x800C6F04u        /* Driver 1's mission block (+0x2D8 target car index, -1 = the car at +0xF8) */
static uint32_t s_c371_buf; static int s_c371_shown; static uint32_t s_c371_save[3];
/* C386 (#125, CHI_C386_BAR, default OFF until its window): Driver 2's tail missions (MissionHeader->type & 0x30 == 0x10: M4 / M10 /
 * M18) run WITHOUT the felony bar (mission.c: FelonyBar.active = 0) and the ProxyBar sits in its place (overlay.c InitOverlays:
 * both at gOverlayXPos, ypos 46). Driver 1's felony bar = the same PERCENTAGE_BAR at the same spot (x 16, y 46, FUN_800542CC):
 * hidden (+0x18 active = 0) while such a mission runs, the ProxyBar drawn at its geometry; Driver 1's word back afterwards. */
static int c386_bar_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C386_BAR"); v = !(e && *e == '0'); } return v; }   /* default ON since #125's window 13.11. (=0 off) */
static int s_c386_felhid; static uint32_t s_c386_felsave;
static int c386_tail_mission(void) { return c386_bar_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.active && (u2_hdr(&s_u2)[H_TYPE] & 0x30) == 0x10; }
static void c386_felony_frame(void) {
    int want = c386_tail_mission() && !s_u2.over;
    if (want && !s_c386_felhid) { s_c386_felsave = psx_mod_read_word(C371_FEL + 0x18u); s_c386_felhid = 1; }
    if (want) psx_mod_write_word(C371_FEL + 0x18u, 0u);
    else if (s_c386_felhid) { psx_mod_write_word(C371_FEL + 0x18u, s_c386_felsave); s_c386_felhid = 0; }
}
/* once per mission frame (u2_frame_entry, after the core) */
static void c371_frame(void) {
    c386_felony_frame();                                      /* C386 (#125): the tail missions' bar in the felony bar's place */
    int want = c371_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.active && !s_u2.over && s_u2.dmgbar_max > 0;
    if (!want) {
        if (s_c371_shown) {
            psx_mod_write_word(C371_D1M + 0x2D8u, s_c371_save[0]); psx_mod_write_word(C371_D1M + 0xF8u, s_c371_save[1]);
            psx_mod_write_word(C371_BAR + 0x18u, s_c371_save[2]);
            s_c371_shown = 0;
        }
        return;
    }
    if (!s_c371_buf) s_c371_buf = psx_mod_alloc_guest_memory(0x180u, 16u);
    if (!s_c371_buf) return;
    if (!s_c371_shown) {
        s_c371_save[0] = psx_mod_read_word(C371_D1M + 0x2D8u); s_c371_save[1] = psx_mod_read_word(C371_D1M + 0xF8u);
        s_c371_save[2] = psx_mod_read_word(C371_BAR + 0x18u);
        s_c371_shown = 1;
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C371 f%d DamageBar on (max %d)\n", (int)s_u2.frame, (int)s_u2.dmgbar_max);
    }
    int32_t pos = s_u2.dmgbar_pos;
    if (s_u2.ld_on && s_u2.ld_slot >= 1) {                    /* leadai.c: DamageBar.position = the lead car's totalDamage */
        int32_t x, z, d;
        if (u2_car_info(NULL, s_u2.ld_slot, &x, &z, &d)) pos = d;
    }
    if (pos < 0) pos = 0;
    if (pos > s_u2.dmgbar_max) pos = s_u2.dmgbar_max;
    int32_t mx = s_u2.dmgbar_max;
    while (mx > 32000) { mx >>= 1; pos >>= 1; }               /* (Driver 1's struct keeps shorts) */
    psx_mod_write_half(s_c371_buf + 0x17Cu, (uint16_t)pos);
    psx_mod_write_word(C371_D1M + 0x2D8u, 0xFFFFFFFFu);
    psx_mod_write_word(C371_D1M + 0xF8u, s_c371_buf);
    psx_mod_write_half(C371_BAR + 0xEu, (uint16_t)mx);
    psx_mod_write_word(C371_BAR + 0x18u, 1u);
}
static void c386_mass_set(int k);
static void c371_level_start(void) { s_c371_shown = 0; s_c386_felhid = 0; c386_mass_set(0); }   /* (Driver 1's level init sets its felony bar again) */   /* (Driver 1's level init rewrites the mission block) */
/* the HUD hook (front OT slot): DrawProximityBar in Driver 1's bar geometry */
/* #135 (CHI_C371_XD): C350's Extra draw / Nightmare primitive-buffer map for the ProxyBar too (same cause as C350 / C315:
 * big buffers at KUSEG 0x00F00000..). Default ON since #136 (13.11., =0 off): M4 with the user's Extra draw state shows no
 * meter without it, D2's meter with it (devtest/infra136/i136_m4.py). */
static int c371_xd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C371_XD"); v = !(e && *e == '0'); } return v; }
/* C487 (Infrastructure #172, 18.11., user probe 54 snaps 17 / 18: 'proximity meter way too big'): Driver 1's bars are in the 512-wide
 * screen's own pixels (FUN_80056BDC: felony x 16, y 46, w 164, h 10; tag at x + 8, y - 11 in (0xFF, 0xFF, 0x40)); #115 scaled them
 * by 8 / 5 as if they were in a 320 space -> the meter came out 262 wide (x 25..288) instead of the damage bar's 164. CHI_C487=1
 * (runtime, default OFF): the bar at the felony bar's exact geometry (= Driver 2's ProxyBar at gOverlayXPos / ypos 46 under the
 * Damage bar in the tail missions, C386), Driver 1's bar shading (FUN_80056BDC: top = the colour, bottom = colour >> 2) over
 * Driver 2's red -> green -> red gradient (overlay.c DrawProximityBar), Driver 1's tag spot / colour. */
static int c487_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C487"); v = e && *e == '1'; } return v; }
/* C563 (Infrastructure #190, 20.11., user probe 55 snaps 11 / 52 / 53: 'proximity bar colours differ from Driver 2'): C487's Driver 1
 * bottom shade (colour >> 2) made the lower half of the meter dark red / dark green; Driver 2 (overlay.c DrawProximityBar: two
 * POLY_G4, top AND bottom vertices 255 red / 255 green / 255 red, no shade; REDRIVER2 reference shot M4 = one flat colour per column
 * from the top row to the bottom row) -> CHI_C563=1 (runtime, default OFF): Driver 2's vertex colours on every row; Driver 1's bar
 * geometry, tag spot / font / colour (C487) unchanged. */
static int c563_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C563"); v = e && *e == '1'; } return v; }
static void c371_draw(void) {
    if (!c371_on() || !s_u2.active || s_u2.over || s_u2.proxy_dist <= 0) return;
    uint32_t kmax = c371_xd_on() ? 0x01000000u : 0x00200000u;   /* (#135 CHI_C371_XD) */
#define C371_K0(a) ((a) && (a) < kmax ? (a) | 0x80000000u : (a))
    uint32_t db = C371_K0(psx_mod_read_word(0x80097530u));
    if (!db || (db >> 24) != 0x80u) return;
    uint32_t prim_raw = psx_mod_read_word(db);
    uint32_t prim = C371_K0(prim_raw), ot = C371_K0(psx_mod_read_word(db + 4u)), start = C371_K0(psx_mod_read_word(db + 8u));
    if ((prim >> 24) != 0x80u || (ot >> 24) != 0x80u) return;
    uint32_t pbsz = c371_xd_on() && dp_big_prim_buffers_active() ? 0x50000u : 0x1E000u;
    if (start && prim + 160u > start + pbsz - 0x400u) return;
    int fx = (int16_t)psx_mod_read_half(C371_FEL + 4u), fy = (int16_t)psx_mod_read_half(C371_FEL + 6u);
    int fw = (int16_t)psx_mod_read_half(C371_FEL + 8u), fh = (int16_t)psx_mod_read_half(C371_FEL + 0xAu);
    if (fw <= 0 || fw > 300 || fh <= 0 || fh > 30) { fx = 16; fy = 46; fw = 164; fh = 10; }
    int x0 = fx * 8 / 5, x1 = (fx + fw) * 8 / 5, xm = (fx + fw / 2) * 8 / 5, y0 = s_c386_felhid ? fy : fy + 22, y1 = y0 + fh;   /* (C386: Driver 2's spot) */
    uint32_t dk = 0u;                                         /* C487: Driver 1's bottom shade (colour >> 2) */
    if (c487_on()) { x0 = fx; x1 = fx + fw; xm = fx + fw / 2; dk = 1u; }
    int32_t d = s_u2.proxy_dist < 4000 ? 4000 : s_u2.proxy_dist > 15900 ? 15900 : s_u2.proxy_dist;
    int xk = x0 + (int)((int64_t)(x1 - x0) * (d - 4000) / (15900 - 4000)) - 1;
    uint32_t words[64]; int n = 0;
    /* (each prim: tag word first, linked below) */
    #define C371_XY(x, y) ((uint32_t)(uint16_t)(y) << 16 | (uint16_t)(x))
    uint32_t p0 = prim;
    /* marker TILE (16, 16, 16), 2 wide */
    words[n++] = 0; words[n++] = 0x60101010u; words[n++] = C371_XY(xk, y0); words[n++] = (uint32_t)fh << 16 | 3u;
    /* left half: red -> green (POLY_G4 0x38); C487: bottom vertices at Driver 1's colour >> 2; C563: Driver 2's colours (none) */
    uint32_t rb = dk && !c563_on() ? 0x3Fu : 0xFFu, gb = dk && !c563_on() ? 0x3F00u : 0xFF00u;
    words[n++] = 0; words[n++] = 0x380000FFu; words[n++] = C371_XY(x0, y0); words[n++] = 0x0000FF00u; words[n++] = C371_XY(xm, y0);
    words[n++] = rb; words[n++] = C371_XY(x0, y1); words[n++] = gb; words[n++] = C371_XY(xm, y1);
    /* right half: green -> red */
    words[n++] = 0; words[n++] = 0x3800FF00u; words[n++] = C371_XY(xm, y0); words[n++] = 0x000000FFu; words[n++] = C371_XY(x1, y0);
    words[n++] = gb; words[n++] = C371_XY(xm, y1); words[n++] = rb; words[n++] = C371_XY(x1, y1);
    /* frame (Driver 2: LINE_F4 grey 80): four 1-pixel TILEs */
    words[n++] = 0; words[n++] = 0x60505050u; words[n++] = C371_XY(x0 - 1, y0 - 1); words[n++] = 1u << 16 | (uint32_t)(x1 - x0 + 2);
    words[n++] = 0; words[n++] = 0x60505050u; words[n++] = C371_XY(x0 - 1, y1); words[n++] = 1u << 16 | (uint32_t)(x1 - x0 + 2);
    words[n++] = 0; words[n++] = 0x60505050u; words[n++] = C371_XY(x0 - 1, y0); words[n++] = (uint32_t)fh << 16 | 1u;
    words[n++] = 0; words[n++] = 0x60505050u; words[n++] = C371_XY(x1, y0); words[n++] = (uint32_t)fh << 16 | 1u;
    static const uint8_t sizes[7] = { 4, 9, 9, 4, 4, 4, 4 };
    int w = 0;
    for (int k = 0; k < 7; k++) {                            /* prims drawn last-linked-first: link the marker last (on top) */
        uint32_t a = prim + 4u * (uint32_t)w;
        for (int j = 1; j < sizes[k]; j++) psx_mod_write_word(a + 4u * (uint32_t)j, words[w + j]);
        w += sizes[k];
    }
    w = 0;
    uint32_t addr[7];
    for (int k = 0; k < 7; k++) { addr[k] = prim + 4u * (uint32_t)w; w += sizes[k]; }
    static const int order[7] = { 0, 1, 2, 3, 4, 5, 6 };     /* (the OT head is drawn first: the marker linked first = drawn last, on top) */
    for (int i = 0; i < 7; i++) {
        int k = order[i];
        uint32_t o = psx_mod_read_word(ot);
        psx_mod_write_word(addr[k], (uint32_t)(sizes[k] - 1) << 24 | (o & 0xFFFFFFu));
        psx_mod_write_word(ot, (o & 0xFF000000u) | (addr[k] & 0xFFFFFFu));
    }
    (void)p0;
    psx_mod_write_word(db, (prim_raw & 0xFF000000u) | ((prim + 4u * (uint32_t)w) & 0x00FFFFFFu));
    if (dk) u2_print("Proximity", x0 + 8, y0 - 11, 0xFF, 0xFF, 0x40);   /* C487: Driver 1's tag (x + 8, FUN_8005C7D0(0xFF, 0xFF, 0x40)) */
    else u2_print("Proximity", x0, y0 - 11, 0xC0, 0xC0, 0x40);
}
