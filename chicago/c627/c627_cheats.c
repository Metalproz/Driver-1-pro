/* C627-C631 (Infrastructure #204, 22.11., user cheats after probe 57; brief devtest/_strategy/brief_cheats58.md): cheats round 3.
 * Included by driver_chicago.c right after chicago/c569/c569_cheats.c (before the Cheats screen code). Every part behind its own
 * default-OFF runtime switch (the switch only enables the code + the menu row; the cheat itself is toggled in the cheat menu):
 *   CHI_C627=1  GIANT: the player's car x 1.5, either-or with MINIS. The C210 twin transform (chicago/c210_scale.py) applied in
 *               guest RAM to the player's own car (model 0): clean / damage / low vertices + bounding radius, the cosmetics row 0
 *               (lights / exhaust / smoke points, wheel x / z, ride height, C251 track rule), car-car / scenery boxes (PBX / PBZ /
 *               PBS, CBXT[0].cz) + the broad-phase reach (car +0x16), tyre radius / width, glow sizes, head-beam pool, shadow quad,
 *               tyre-track row / strip width, chase camera distance / height / in-car eye, C204 door zone / exit (they read PBX /
 *               PBZ through chi_c210_car_box). A taken car (C204 1b) stays its own size; the own car parked in car 24 stays giant.
 *   CHI_C628=1  ALL BUSES: only the menu row + the word bit here; agent #205 owns the spawn logic and reads chi_c628_on().
 *   CHI_C629=1  GHOST: the player's car passes through every car (car-car SAT 0x80067838: the player's box record is moved
 *               50000 up for that test = no contact; world collision untouched).
 *   CHI_C630=1  HORN JUMP: the horn (0x80097080 rising edge; player cop mode: any R1 toggle) makes the player's car hop
 *               (vy = -CHI_C630_V), one hop per landing (armed again after 4 game frames with a wheel on the ground).
 *               BEYOND DRIVER 2 (Driver 2 has no such cheat).
 *   CHI_C631=1  FREEZE TIMER: mission countdowns stop. Driver 1 missions: the mission block's timer 0x800C71A4 (+0x2A0, counting
 *               when +0x29C bit 8 is set, down unless bit 0x80) is held at its value (bonus time still adds); Driver 2 missions
 *               (u2_core.c HandleTimer): a timer that fails on running out (no TIMER_COMPLETE_ON_OUT, not counting up) stops;
 *               M30 / M35's bomb timer runs again once the 3 detonators are planted (its explosion sequence is timer-driven).
 * Words: SPD2 0x800933CC bits 0x40 GIANT, 0x80 ALL BUSES, 0x100 GHOST, 0x200 HORN JUMP, 0x400 FREEZE TIMER (bits 0 / 1 = SUPER /
 * ULTRA SPEED, 2-5 = #191's). SPD2 is in Driver 1's high-score check (exe c88: any bit = no record); every SPD2 reader masks its own
 * bits. Replay header 0x80097644 bits 25-29 = these 5 bits host-side (as #191's 21-24). Attract demo: cleared at the GlobalTimeStep
 * entry while 0x80096844 == 1; C265 restores the whole SPD2 word after the demo.
 * PS1 path (M8): GHOST = a guest test in the SAT caller (one compare + skip), FREEZE TIMER = the D1 decrement 0x8006ABAC gated by the
 * bit (exe word) + the D2 core rule (guest-side when the D2 mission engine is), HORN JUMP = a few guest words in the control
 * pass, GIANT = the same per-word / per-vertex scale from guest code at the level load (host-only now, like C252 MINIS); the menu /
 * header bits = host-only (as C88 / #191). */
#define C6_GIANT  0x40u
#define C6_BUSES  0x80u
#define C6_GHOST  0x100u
#define C6_HJUMP  0x200u
#define C6_FREEZE 0x400u
#define C6_SHJUMP 0x800u                              /* C639 (#207) SUPER HORN JUMP, replay header bit 30 */
#define C6_BITS   0xFC0u
static int c627_on(void) { static int v = -1; return c5_sw("CHI_C627", &v); }
static int c628_on(void) { static int v = -1; return c5_sw("CHI_C628", &v); }
static int c629_on(void) { static int v = -1; return c5_sw("CHI_C629", &v); }
static int c630_on(void) { static int v = -1; return c5_sw("CHI_C630", &v); }
static int c631_on(void) { static int v = -1; return c5_sw("CHI_C631", &v); }
/* #207 (23.11., user probe-58 feedback), each runtime, default OFF:
 *   CHI_C639=1  SUPER HORN JUMP (menu row + SPD2 0x800, either-or with HORN JUMP; kick = 3 x HORN JUMP's, landing-damage guard)
 *   CHI_C640=1  GIANT round 2: Tanner's get-in range / door window x 1.5 (c204_plugin.c fill_car, tanner.c door_hit) and the
 *               giant's mass (Driver 2 handling.c CheckCarToCarCollisions m1 / m2: the giant takes m_other / m_giant of a hit)
 *   CHI_C641=1  cheat menu layout: page 1 = CREDITS only, every cheat on pages 2+ grouped by kind, LEFT / RIGHT turn pages
 *               (driver_chicago.c c641_pages / cheats_vblank) */
static int c639_on(void) { static int v = -1; return c5_sw("CHI_C639", &v); }
static int c640_on(void) { static int v = -1; return c5_sw("CHI_C640", &v); }
static int c641_on(void) { static int v = -1; return c5_sw("CHI_C641", &v); }
/* #225 (25.11., user probe-60 feedback), each runtime, default OFF:
 *   CHI_C662=1       cheat menu re-layout (driver_chicago.c c662_pages): page 1 = CREDITS + cheats, every page full (7 cheats + the
 *                    'PAGE n' selector row at the bottom, page 1: 6), groups / pairs kept together, GHOST next to NOCLIP, LEFT / RIGHT
 *   CHI_C662_MEGA=1  MEGA HORN JUMP (needs CHI_C662 + C630 + C639): 2 x SUPER HORN JUMP's kick; one either-or group with HORN JUMP /
 *                    SUPER HORN JUMP. Word = BOTH bits SPD2 0x200 | 0x800 (a state neither of the two ever writes alone): the
 *                    group is one 2-bit field in game memory (00 off, 01 HORN, 10 SUPER, 11 MEGA) = exclusive by construction,
 *                    and replays carry it in the existing header bits 28 / 30 (no new bit). Without the switch both bits = SUPER
 *                    (C639's rule, unchanged). */
static int c662_on(void) { static int v = -1; return c5_sw("CHI_C662", &v); }
static int c662_mega_on(void) { static int v = -1; return c5_sw("CHI_C662_MEGA", &v) && c662_on() && c630_on() && c639_on(); }
static int c6_menu(void) { return c627_on() || c628_on() || c629_on() || c630_on() || c631_on() || c639_on(); }
static uint32_t c6_mask(void) {                       /* the bits whose rows exist (switch on) */
    return (c627_on() ? C6_GIANT : 0u) | (c628_on() ? C6_BUSES : 0u) | (c629_on() ? C6_GHOST : 0u) | (c630_on() ? C6_HJUMP : 0u)
           | (c631_on() ? C6_FREEZE : 0u) | (c639_on() ? C6_SHJUMP : 0u);
}
/* the round-3 cheats in effect now (none during an attract demo) */
static uint32_t c6_bits(void) {
    if (!c6_menu() || c5_demo()) return 0u;
    return psx_mod_read_word(C5_SPD2) & c6_mask();
}
static int c6_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C627_LOG"); v = e && *e == '1'; } return v; }
/* ACCESSOR for #205 (C628 ALL BUSES, agreed in WORKLOG 22.11.): 1 while the ALL BUSES cheat is on in game memory */
int chi_c628_on(void) { return (c6_bits() & C6_BUSES) != 0u; }
int chi_c204_u2_foot(void);                          /* c204_plugin.c: Tanner on foot */
int chi_c204_own_parked(void);                       /* c204_plugin.c: the own car parked in car 24 */

/* ---- GIANT ------------------------------------------------------------------------------------------------------------------ */
/* the GIANT cheat is in effect in a level (MINIS wins if both words are set: the pair keeps one) */
static int c627_giant_now(void) {
    return c627_on() && (c6_bits() & C6_GIANT) && psx_mod_game_started() && !psx_mod_read_word(0x8009D8E0u);
}
/* car index ci is the player's own (giant) car: car 0 not driving a taken model, or the own car parked in car 24 */
static int c627_giant_car(uint32_t ci) {
    if (!c627_giant_now()) return 0;
    if (ci == 0u) return !chi_c204_player_model();
    if (ci == 24u) return chi_c204_own_parked() && psx_mod_read_byte(0x8009B0A4u + 24u * 0x18Cu + 2u) == 0u;
    return 0;
}
static int32_t c627_x15(int32_t v) { return v >= 0 ? (v * 3 + 1) / 2 : -((-v * 3 + 1) / 2); }   /* x 1.5, rounded */
static int32_t c627_reach0(void);
/* models: the own car's clean / damage / low (0x800A1AB0 / 0x800A11E0 / 0x800A11F8; MODEL +8 radius, +12 vertex count, +0x10
 * vertex pointer, 8 bytes per vertex) x 1.5 once per load (Driver 1 / the pack loader write them at every level load); a model
 * whose first vertices / radius still read as written here is not scaled again */
static struct { uint32_t m, vo; uint16_t nv, rad; int16_t v0[12]; } s_c627_mdl[3];
static int c627_ram_ok(uint32_t a) { uint32_t p = a & 0x1FFFFFFFu; return (p >= 0x10000u && p < 0x200000u) || (a >= 0x1F000000u && a < 0x1F800000u) || (p >= 0x1F000000u && p < 0x1F800000u); }
static void c627_models(void) {
    static const uint32_t arr[3] = { 0x800A1AB0u, 0x800A11E0u, 0x800A11F8u };
    for (int k = 0; k < 3; k++) {
        uint32_t m = psx_mod_read_word(arr[k]);
        if (!m || !c627_ram_ok(m)) continue;
        uint32_t nv = psx_mod_read_half(m + 12u), vo = psx_mod_read_word(m + 0x10u);
        if (nv < 4u || nv > 2000u || !vo || !c627_ram_ok(vo)) continue;
        int same = s_c627_mdl[k].m == m && s_c627_mdl[k].vo == vo && s_c627_mdl[k].nv == nv && psx_mod_read_half(m + 8u) == s_c627_mdl[k].rad;
        for (uint32_t i = 0; same && i < 12u; i++) same = (int16_t)psx_mod_read_half(vo + 8u * (i / 3u) + 2u * (i % 3u)) == s_c627_mdl[k].v0[i];
        if (same) continue;
        psx_mod_write_half(m + 8u, (uint16_t)(int16_t)c627_x15((int16_t)psx_mod_read_half(m + 8u)));
        for (uint32_t i = 0; i < nv; i++)
            for (uint32_t c = 0; c < 3u; c++) {
                uint32_t a = vo + 8u * i + 2u * c;
                int32_t v = c627_x15((int16_t)psx_mod_read_half(a));
                psx_mod_write_half(a, (uint16_t)(int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v));
            }
        if (k == 0) {                                    /* the per-car dent vertices (DrawCar draws them: 0x800B09BC + car x 0x400, 128
                                                          * vertices) hold a copy of the clean model made at the car's start: x 1.5 too
                                                          * (later dents lerp the scaled clean / damage models) */
            uint32_t cars[2] = { 0u, 24u }, nd = nv > 128u ? 128u : nv;
            for (int c = 0; c < 2; c++) {
                if (c == 1 && !c627_giant_car(24u)) continue;
                uint32_t d = 0x800B09BCu + 0x400u * cars[c];
                for (uint32_t i = 0; i < nd; i++)
                    for (uint32_t q = 0; q < 3u; q++) {
                        uint32_t a = d + 8u * i + 2u * q;
                        int32_t v = c627_x15((int16_t)psx_mod_read_half(a));
                        psx_mod_write_half(a, (uint16_t)(int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v));
                    }
            }
        }
        s_c627_mdl[k].m = m; s_c627_mdl[k].vo = vo; s_c627_mdl[k].nv = (uint16_t)nv; s_c627_mdl[k].rad = psx_mod_read_half(m + 8u);
        for (uint32_t i = 0; i < 12u; i++) s_c627_mdl[k].v0[i] = (int16_t)psx_mod_read_half(vo + 8u * (i / 3u) + 2u * (i % 3u));
        if (c6_log()) fprintf(stdout, "driver.chicago: C627 GIANT model %d (0x%08X, %u vertices, radius %d) x 1.5\n", k, (unsigned)m, (unsigned)nv, (int)s_c627_mdl[k].rad);
    }
}
/* DrawCar entry (before the body / wheels / lights of car ci are drawn) */
static void c627_drawcar(uint32_t ci) {
    if ((ci == 0u || ci == 24u) && c627_giant_now()) c627_models();
}
/* per-word overlay (vblank, after every box / row writer, like C252 MINIS): the writer's full value is remembered, x 1.5 written;
 * the full value comes back when GIANT is off. COS row 0 = the player's cosmetics row (0x800A0E20): points 0-7 (lights, exhaust,
 * smoke, fire), wheels 8-11 (x with the C251 track rule 25 (1 - f), ride height -vy - 1 x f, z). */
enum { C6W_PLAIN, C6W_WXF, C6W_WXR, C6W_WVY };
#define C6_NW (4 + 36)
static uint32_t c627_addr(int i, uint8_t* half, uint8_t* kind, int16_t* dflt) {
    static const struct { uint32_t a; uint8_t half; int16_t dflt; } f[4] = {
        { 0x80093384u, 0, 186 }, { 0x80093388u, 0, 520 }, { 0x8009338Cu, 1, 169 }, { 0x80093774u, 1, 0 } };   /* PBX PBZ PBS CBXT[0].cz */
    if (i < 4) { *half = f[i].half; *kind = C6W_PLAIN; *dflt = f[i].dflt; return f[i].a; }
    int j = i - 4, row = j / 3, c = j % 3;              /* rows 0..11 of the cosmetics row, coordinate x / y / z */
    *half = 1; *dflt = 0;
    *kind = row < 8 ? C6W_PLAIN : c == 0 ? (row < 10 ? C6W_WXF : C6W_WXR) : c == 1 ? C6W_WVY : C6W_PLAIN;
    return 0x800A0E20u + 8u * (uint32_t)row + 2u * (uint32_t)c;
}
static int32_t c627_scale_word(int32_t v, uint8_t kind) {
    switch (kind) {
    case C6W_WXF: return (int32_t)lround(v * 1.5 - 12.5);                     /* xs = x f + 25 (1 - f) */
    case C6W_WXR: return (int32_t)lround(v * 1.5 + 12.5);                     /*      x f - 25 (1 - f) */
    case C6W_WVY: return -c627_x15(-v - 1) - 1;                               /* ride height -vy - 1 x f */
    default: return c627_x15(v);
    }
}
static uint32_t s_c627_skc_copy, s_c627_skc_src;
static int s_c627_skc_act;
static uint32_t s_c627_full[C6_NW], s_c627_gval[C6_NW];     /* #207: file scope (C640 reads the unscaled box) */
static uint8_t s_c627_act[C6_NW];
static void c627_giant_vblank(void) {
    uint32_t* full = s_c627_full; uint32_t* gval = s_c627_gval;
    uint8_t* act = s_c627_act;
    int on = c627_giant_now() && psx_mod_read_word(0x800A1AB0u) != 0u;
    int boxes = on && !chi_c204_player_model();         /* a taken car keeps its own box (C204 1b writes it) */
    for (int i = 0; i < C6_NW; i++) {
        uint8_t half, kind; int16_t dflt;
        uint32_t a = c627_addr(i, &half, &kind, &dflt);
        int want = i < 4 ? boxes : on;
        uint32_t cur = half ? psx_mod_read_half(a) : psx_mod_read_word(a);
        if (want) {
            if (act[i] && cur == gval[i]) continue;
            int32_t v = half ? (int16_t)cur : (int32_t)cur;
            if (i == 2) v = (int16_t)(cur & 0xFFFFu);       /* PBS low half = scenery width (high half: reach) */
            if (v == 0) v = dflt;
            int32_t g = c627_scale_word(v, kind);
            full[i] = cur; gval[i] = half ? (uint32_t)(uint16_t)(int16_t)g : (uint32_t)g; act[i] = 1;
            if (half) psx_mod_write_half(a, (uint16_t)gval[i]); else psx_mod_write_word(a, gval[i]);
        } else if (act[i]) {
            if (cur == gval[i]) { if (half) psx_mod_write_half(a, (uint16_t)full[i]); else psx_mod_write_word(a, full[i]); }
            act[i] = 0;
        }
    }
    /* tyre tracks: SKC 0x800937A4 -> a copy of the (scaled) row 0 whose wheel 2 x carries + 12 (FUN_800299B8's + 25 for the second
     * strip -> 37 = 25 x 1.5); Driver 1 maps point SKC at row 1 (model 1's wheels): the giant leaves its own wheels' tracks */
    uint32_t skc = psx_mod_read_word(0x800937A4u);
    int sk_on = on && !chi_c204_player_model() && skc;
    if (sk_on) {
        if (!s_c627_skc_act || skc != s_c627_skc_copy) s_c627_skc_src = skc;
        if (!s_c627_skc_copy) s_c627_skc_copy = psx_mod_alloc_guest_memory(128u, 16u);
        if (s_c627_skc_copy) {
            for (uint32_t k = 0; k < 25u; k++) psx_mod_write_word(s_c627_skc_copy + 4u * k, psx_mod_read_word(0x800A0E20u + 4u * k));
            uint32_t a = s_c627_skc_copy + 0x40u + 8u * 2u;
            psx_mod_write_half(a, (uint16_t)(int16_t)((int16_t)psx_mod_read_half(a) + 12));
            if (skc != s_c627_skc_copy) psx_mod_write_word(0x800937A4u, s_c627_skc_copy);
            s_c627_skc_act = 1;
        }
    } else if (s_c627_skc_act) {
        if (skc == s_c627_skc_copy) psx_mod_write_word(0x800937A4u, s_c627_skc_src);
        s_c627_skc_act = 0;
    }
    if (on && c6_log()) {
        static uint32_t lf;
        uint32_t fc = psx_mod_read_word(0x800970D8u);
        if (fc - lf >= 150u) {
            lf = fc;
            fprintf(stdout, "driver.chicago: C627 f%u GIANT PBX %d PBZ %d PBS %d cz %d wheel0 (%d %d %d) reach %d cam %d / %d\n", (unsigned)fc,
                    (int)psx_mod_read_word(0x80093384u), (int)psx_mod_read_word(0x80093388u), (int)(int16_t)psx_mod_read_half(0x8009338Cu),
                    (int)(int16_t)psx_mod_read_half(0x80093774u), (int)(int16_t)psx_mod_read_half(0x800A0E60u),
                    (int)(int16_t)psx_mod_read_half(0x800A0E62u), (int)(int16_t)psx_mod_read_half(0x800A0E64u),
                    (int)(int16_t)psx_mod_read_half(0x8009B0A4u + 0x16u), (int)psx_mod_read_word(0x80096A64u), (int)psx_mod_read_word(0x8008A1E0u));
        }
    }
}
/* car 0's broad-phase extra reach (car +0x16, C40) for the giant box: Driver 1's admit window 209 / 585 + 90 grows by the box's
 * excess, as the C40 / R35 rule for a big Driver 2 car (ex + ey over Driver 1's 585 / 209) */
static int32_t c627_reach0(void) {
    int32_t bx = (int32_t)psx_mod_read_word(0x80093384u), bz = (int32_t)psx_mod_read_word(0x80093388u);
    if (bx <= 0 || bx > 2000) bx = 279;
    if (bz <= 0 || bz > 4000) bz = 780;
    int32_t ex = (bz * 585 + 260) / 520 - 585, ey = (bx * 209 + 93) / 186 - 209;
    return (ex > 0 ? ex : 0) + (ey > 0 ? ey : 0);
}
/* glow sizes (LSZ) of the giant car x 1.5 */
static void c627_lsz(uint32_t car, int16_t v[5]) {
    if (!c627_giant_car(car)) return;
    for (int k = 0; k < 5; k++) v[k] = (int16_t)c627_x15(v[k]);
}
/* the giant car's shadow / pool size factor x 1000 (1500 for the giant car, else 1000) */
static int c627_k(uint32_t car) { return c627_giant_car(car) ? 1500 : 1000; }
/* light bar (FUN_80046000 -> ShowCarlight 0x80043FDC, ra 0x800461B4; a0 = a stack SVECTOR the bar loop rewrites for every light,
 * a1 = car, a3 = size): the giant car's bar point (x from the bar table, y / z from COPP / COPW measured on the unscaled body) and
 * size x 1.5 = the bar on the giant roof (police pack / C575 siren special as the player's car) */
static void c627_bar(struct CPUState* cpu) {
    if (cpu->gpr[31] != 0x800461B4u || !c627_giant_car(cpu->gpr[5])) return;
    uint32_t p = cpu->gpr[4];
    for (uint32_t k = 0; k < 3u; k++)
        psx_mod_write_half(p + 2u * k, (uint16_t)(int16_t)c627_x15((int16_t)psx_mod_read_half(p + 2u * k)));
    cpu->gpr[7] = (uint32_t)c627_x15((int32_t)cpu->gpr[7]);
}
/* C362 / C138 shadow rect (xmin, xmax, zmin, zmax, rest height, wheel size) of the giant car x 1.5 (r itself otherwise) */
static const int16_t* c627_rect(uint32_t ci, const int16_t* r) {
    static int16_t buf[2][6];
    if (!r || c627_k(ci) == 1000) return r;
    int16_t* o = buf[ci == 24u];
    for (int i = 0; i < 6; i++) o[i] = i < 4 ? (int16_t)c627_x15(r[i]) : r[i];
    return o;
}
static int c696_managed(uint32_t t);                   /* #246 C696 (chicago/c696/c696_tracks.c): 1 = C696 owns track t's strips */
/* tyre-track strips (FUN_8002A084 entry, before they are drawn): each new segment's width 40 -> 60 (C305's MINIS pairs, x 1.5) */
static void c627_skid(void) {
    static uint32_t fixed[4][64][2];
    static const uint8_t pr[4][2] = { { 4, 0x10 }, { 0xC, 0x18 }, { 0x1C, 0x28 }, { 0x24, 0x30 } };
    if (!c627_giant_car(0u)) return;
    for (uint32_t t = 0; t < 4u; t++)
        for (uint32_t i = 0; i < 64u; i++) {
            uint32_t s = 0x800A295Cu + 0xD00u * t + 0x34u * i;
            uint32_t w4 = psx_mod_read_word(s + 4u), w10 = psx_mod_read_word(s + 0x10u);
            if (fixed[t][i][0] == w4 && fixed[t][i][1] == w10) continue;      /* already widened */
            if (c696_managed(t)) { fixed[t][i][0] = w4; fixed[t][i][1] = w10; continue; }   /* #246 C696 owns these strips */
            for (int k = 0; k < 4; k++) {
                int32_t a = (int32_t)psx_mod_read_word(s + pr[k][0]), c = (int32_t)psx_mod_read_word(s + pr[k][1]);
                psx_mod_write_word(s + pr[k][0], (uint32_t)(c + c627_x15(a - c)));
            }
            fixed[t][i][0] = psx_mod_read_word(s + 4u); fixed[t][i][1] = psx_mod_read_word(s + 0x10u);
        }
}

/* ---- GHOST ------------------------------------------------------------------------------------------------------------------ */
/* FUN_80067838(rec a, rec b, out) entry: the box records FUN_80067C9C built from two cars (+0x00.. orientation from car +4..+0x14,
 * +0x30 centre = car position (+ the CBXT cz shift on x / z), +0x40.. half sizes). A record that is car 0's (orientation words and
 * height equal, centre within 3000) is moved 50000 up for this test: the SAT finds a separating axis -> no contact, no response. */
static int c629_is_car(uint32_t rec, uint32_t car) {
    static const uint8_t ro[9] = { 0, 1, 2, 8, 9, 10, 4, 5, 6 }, co[9] = { 4, 0xA, 0x10, 6, 0xC, 0x12, 8, 0xE, 0x14 };
    if ((int32_t)psx_mod_read_word(rec + 0x34u) != (int32_t)psx_mod_read_word(car + 0x1Cu)) return 0;
    int32_t dx = (int32_t)psx_mod_read_word(rec + 0x30u) - (int32_t)psx_mod_read_word(car + 0x18u);
    int32_t dz = (int32_t)psx_mod_read_word(rec + 0x38u) - (int32_t)psx_mod_read_word(car + 0x20u);
    if (dx > 3000 || dx < -3000 || dz > 3000 || dz < -3000) return 0;
    for (int i = 0; i < 9; i++)
        if ((int32_t)psx_mod_read_word(rec + 4u * ro[i]) != (int32_t)(int16_t)psx_mod_read_half(car + co[i])) return 0;
    return 1;
}
static void c629_sat(struct CPUState* cpu) {
    if (!(c6_bits() & C6_GHOST)) return;
    uint32_t a = cpu->gpr[4], b = cpu->gpr[5];
    int pa = c629_is_car(a, 0x8009B0A4u), pb = !pa && c629_is_car(b, 0x8009B0A4u);
    if (!pa && !pb) return;
    uint32_t r = pa ? a : b;
    psx_mod_write_word(r + 0x34u, (uint32_t)((int32_t)psx_mod_read_word(r + 0x34u) - 50000));
    if (c6_log()) {
        static uint32_t lf, n;
        uint32_t fc = psx_mod_read_word(0x800970D8u);
        if (fc != lf) { lf = fc; n = 0; }
        if (n++ < 2u) fprintf(stdout, "driver.chicago: C629 f%u ghost pair (player record %s)\n", (unsigned)fc, pa ? "a" : "b");
    }
}

/* ---- C640 GIANT round 2 (#207) ------------------------------------------------------------------------------------------- */
/* ACCESSOR for c204_plugin.c fill_car: car idx is the GIANT car (car 0 driving the own car, or the own car parked in car 24) and
 * CHI_C640 is on -> 1 and its UNSCALED box half width / length (PBX / PBZ as the writers left them, zero = Driver 1's 186 / 520);
 * the C204 door window is taken from that box (C245 table / Driver 2's window) and x 1.5, Tanner's reach x 1.5 (tanner.c big) */
int chi_c640_giant_box(int idx, int32_t* hw, int32_t* hl) {
    if (!c640_on() || idx < 0 || !c627_giant_car((uint32_t)idx)) return 0;
    int32_t w = s_c627_act[0] ? (int32_t)s_c627_full[0] : (int32_t)psx_mod_read_word(0x80093384u);
    int32_t l = s_c627_act[1] ? (int32_t)s_c627_full[1] : (int32_t)psx_mod_read_word(0x80093388u);
    if (s_c627_act[0] == 0 && w > 250) w = (w * 2 + 1) / 3;          /* (not overlaid yet but already giant: never seen) */
    *hw = w > 40 && w < 600 ? w : 186;
    *hl = l > 100 && l < 2000 ? l : 520;
    return 1;
}
/* GIANT mass (Driver 2 handling.c CheckCarToCarCollisions: do1 = m2 x 4096 / m1 for the heavier car, the lighter takes the full
 * strength; Driver 1 gives both cars the same impulse). The giant is 1.5^3 = 3.375 x a car's mass (CHI_C640_M permille, default
 * 3375), so it takes 1000 / 3375 of every car-car impulse and pushes the other car with little resistance. Driver 1 applies a
 * pair's impulse in each of the 8 passes of a frame (4 substeps x 2) through exe group c386's MASS flags (IMW 0x80093EFC = the
 * immovable car's id + 1): at the car-car SAT entry of a pair with car 0 the giant is made immovable for that pass except on
 * a Bresenham share 1000 / M of the passes (frame counter x 64 + the frame's car-0 pair count: replay-exact). IMW 1 (car 0) is
 * only ever ours (C386 holds a chase car's id + 1 >= 2: then the giant keeps Driver 1's full impulse); cleared at every
 * GlobalTimeStep entry. INFINITE MASS / FEATHER / GHOST on: untouched (their own rule). */
static int s_c640_mine;
static uint32_t s_c640_fc = 0xFFFFFFFFu, s_c640_n, s_c640_held, s_c640_moved;
static void c640_frame(void) {                         /* GlobalTimeStep entry */
    if (psx_mod_read_word(0x80093EFCu) == 1u && psx_mod_read_word(0x8001C9ECu) == 0x0C024FB1u) psx_mod_write_word(0x80093EFCu, 0u);
    s_c640_mine = 0;
}
static void c640_sat(struct CPUState* cpu) {
    if (!c640_on() || !c627_giant_car(0u) || (c6_bits() & C6_GHOST) || (psx_mod_read_word(0x800933C4u) & 0x120u)) return;
    if (!c629_is_car(cpu->gpr[4], 0x8009B0A4u) && !c629_is_car(cpu->gpr[5], 0x8009B0A4u)) return;
    uint32_t imw = psx_mod_read_word(0x80093EFCu);
    if (imw > 1u) return;                                /* C386: a chase car is immovable now (one car only) */
    if (psx_mod_read_word(0x8001C9ECu) != 0x0C024FB1u) { /* exe group c386 'jal MASS' missing: no mass */
        static int told; if (!told++) fprintf(stdout, "driver.chicago: C640 GIANT mass: exe has no C386 MASS (0x8001C9EC), off\n");
        return;
    }
    static int m = -1;
    if (m < 0) { m = c5_env("CHI_C640_M", 3375); if (m < 1000) m = 1000; if (m > 100000) m = 100000; }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc != s_c640_fc) {
        if (c6_log() && s_c640_n && (fc & 15u) == 0u)
            fprintf(stdout, "driver.chicago: C640 f%u GIANT mass: car-0 pair passes %u, moved %u, held %u (M %d)\n", (unsigned)fc,
                    (unsigned)s_c640_n, (unsigned)s_c640_moved, (unsigned)s_c640_held, m);
        s_c640_fc = fc; s_c640_n = 0;
    }
    uint64_t q = (uint64_t)fc * 64u + (s_c640_n++ & 63u);
    int moved = (q + 1u) * 1000u / (uint64_t)m != q * 1000u / (uint64_t)m;
    if (moved) { if (imw == 1u) psx_mod_write_word(0x80093EFCu, 0u); s_c640_moved++; }
    else { if (imw != 1u) psx_mod_write_word(0x80093EFCu, 1u); s_c640_mine = 1; s_c640_held++; }
}

/* ---- HORN JUMP / FREEZE TIMER / demo / test aid (GlobalTimeStep entry, once per game frame) ------------------------------------ */
/* C639 (#207) SUPER HORN JUMP (BEYOND DRIVER 2, like HORN JUMP): the same hop with 3 x HORN JUMP's kick (CHI_C639_V, default
 * 3 x CHI_C630_V = 0x78000: rise ~2890 = 9 x, 98 frames off the ground), either-or with HORN JUMP (ch_exclusive; both bits =
 * SUPER). Landing damage measured 0 (Chicago, standing and at speed: Driver 1's body-ground impulse in StepOneCar has no damage
 * path; only scenery / car hits damage), so the guard is OPT-IN (CHI_C639_GUARD=1, default off): the car's damage (+0x17C total, +0x114 zones x 6, +0x12F dent flag) as it was the frame before the
 * first wheel contact after the air time is put back when the landing (that frame + CHI_C639_GW (12) frames of bounce) raised it:
 * the giant leap never wrecks the car; damage taken in the air (a car / wall hit before the landing) stays. */
static struct { uint16_t tot; uint8_t dent; int32_t zone[6]; } s_c639_snap;
static void c639_snap_take(uint32_t car) {
    s_c639_snap.tot = psx_mod_read_half(car + 0x17Cu); s_c639_snap.dent = psx_mod_read_byte(car + 0x12Fu);
    for (int k = 0; k < 6; k++) s_c639_snap.zone[k] = (int32_t)psx_mod_read_word(car + 0x114u + 4u * (uint32_t)k);
}
static int c639_guard_on(void) { static int v = -1; if (v < 0) v = c5_env("CHI_C639_GUARD", 0) != 0; return v; }   /* default OFF (#207: x 3 landings measured 0 damage) */
static int c639_guard(uint32_t car, uint32_t fc) {      /* put the snapshot back if the damage rose; returns the damage refused */
    int d = (int)psx_mod_read_half(car + 0x17Cu) - (int)s_c639_snap.tot;
    if (d <= 0) return 0;
    psx_mod_write_half(car + 0x17Cu, s_c639_snap.tot); psx_mod_write_byte(car + 0x12Fu, s_c639_snap.dent);
    for (int k = 0; k < 6; k++) psx_mod_write_word(car + 0x114u + 4u * (uint32_t)k, (uint32_t)s_c639_snap.zone[k]);
    if (c6_log()) fprintf(stdout, "driver.chicago: C639 f%u landing damage %d refused (back to %u)\n", (unsigned)fc, d, (unsigned)s_c639_snap.tot);
    return d;
}
static void c630_frame(void) {
    static uint32_t last_h, lastf = 0xFFFFFFFFu;
    static int ground_n, hopping, air_seen, hop_age;
    uint32_t h = psx_mod_read_word(0x80097080u), fc = psx_mod_read_word(0x800970D8u);
    int cop = psx_mod_read_word(0x80096840u) != 0u;
    int press = cop ? (h != last_h) : (h != 0u && last_h == 0u);
    last_h = h;
    if (fc == lastf) return;
    lastf = fc;
    static int super, guard_left, landing_raw;           /* C639: this hop is a SUPER one; guard frames left after the landing */
    uint32_t hb = c6_bits() & (C6_HJUMP | C6_SHJUMP);
    if (!hb || chi_c204_u2_foot()) { hopping = 0; ground_n = 0; guard_left = 0; return; }
    const uint32_t car = 0x8009B0A4u;
    if (guard_left > 0) {                                /* C639: the bounce frames after a SUPER landing */
        guard_left--;
        landing_raw += c639_guard(car, fc);
        if (!guard_left && c6_log()) fprintf(stdout, "driver.chicago: C639 f%u guard done: %d landing damage refused in all\n", (unsigned)fc, landing_raw);
    }
    int ground = psx_mod_read_byte(car + 0x78u) || psx_mod_read_byte(car + 0x7Cu) || psx_mod_read_byte(car + 0x80u) || psx_mod_read_byte(car + 0x84u);
    static int32_t y0, ymin, air_n;
    int32_t ycur = (int32_t)psx_mod_read_word(car + 0x1Cu);
    static int hop_v, hop_n;                             /* the kick is held for hop_n game frames (Driver 1 eats a one-frame kick) */
    if (hopping && hop_age < hop_n) {
        int32_t vy = (int32_t)psx_mod_read_word(car + 0x44u);
        if (vy < hop_v) psx_mod_write_word(car + 0x44u, (uint32_t)(int32_t)hop_v);
    }
    if (hopping) {
        hop_age++;
        if (!ground) { air_seen = 1; air_n++; }
        if (ycur > ymin) ymin = ycur;                    /* car +0x1C / +0x44: y and vy are positive UP (measured) */
        if (c6_log() > 0 && getenv("CHI_C630_TRACE"))  /* test aid: one line per hop frame */
            fprintf(stdout, "driver.chicago: C630 trace f%u y %d vy %d contact %d %d %d %d\n", (unsigned)fc, (int)ycur,
                    (int)(int32_t)psx_mod_read_word(car + 0x44u), psx_mod_read_byte(car + 0x78u), psx_mod_read_byte(car + 0x7Cu),
                    psx_mod_read_byte(car + 0x80u), psx_mod_read_byte(car + 0x84u));
        if (super && !ground && c639_guard_on()) c639_snap_take(car);   /* C639: the damage before this frame's physics */
        if ((air_seen && ground) || hop_age > (hop_v > 0xA0000 ? 450 : 150)) {   /* #225: MEGA flies ~2 x 98 frames (cap 450) */
            hopping = 0; ground_n = 0;
            if (super && air_seen && c639_guard_on()) {     /* C639: the landing frame + the bounce window */
                if (c6_log()) fprintf(stdout, "driver.chicago: C639 f%u landing: damage %u (before the landing %u)\n", (unsigned)fc,
                                      (unsigned)psx_mod_read_half(car + 0x17Cu), (unsigned)s_c639_snap.tot);
                landing_raw = c639_guard(car, fc);
                static int gw = -1;
                if (gw < 0) { gw = c5_env("CHI_C639_GW", 12); if (gw < 0) gw = 0; if (gw > 120) gw = 120; }
                guard_left = gw;
            }
            if (c6_log()) fprintf(stdout, "driver.chicago: C630 f%u landed: rise %d, %d frames without wheel contact, damage %u\n", (unsigned)fc,
                                  (int)(ymin - y0), (int)air_n, (unsigned)psx_mod_read_half(car + 0x17Cu));
        }
    }
    ground_n = ground ? ground_n + 1 : 0;
    if (press && c6_log()) fprintf(stdout, "driver.chicago: C630 f%u horn press (hopping %d age %d air %d ground %d)\n", (unsigned)fc, hopping, hop_age, air_seen, ground_n);
    if (press && !hopping && ground_n >= 4) {
        static int v = -1, v3 = -1;
        if (v < 0) { v = c5_env("CHI_C630_V", 0x28000); if (v < 0x4000) v = 0x4000; if (v > 0x200000) v = 0x200000;
                     hop_n = c5_env("CHI_C630_N", 1); if (hop_n < 1) hop_n = 1; if (hop_n > 15) hop_n = 15;
                     v3 = c5_env("CHI_C639_V", 3 * v); if (v3 < 0x4000) v3 = 0x4000; if (v3 > 0x200000) v3 = 0x200000; }
        super = (hb & C6_SHJUMP) != 0u;                  /* C639 SUPER HORN JUMP: 3 x the kick */
        hop_v = super ? v3 : v;
        if (super && (hb & C6_HJUMP) && c662_mega_on()) {   /* #225 C662 MEGA HORN JUMP (both bits): 2 x SUPER's kick */
            static int vm = -1;
            if (vm < 0) { vm = c5_env("CHI_C662_V", 2 * v3); if (vm < 0x4000) vm = 0x4000; if (vm > 0x400000) vm = 0x400000; }
            hop_v = vm;
        }
        if (super) { guard_left = 0; c639_snap_take(car); }
        int32_t vy = (int32_t)psx_mod_read_word(car + 0x44u);
        psx_mod_write_word(car + 0x44u, (uint32_t)(int32_t)((vy > 0 ? vy : 0) + hop_v));   /* vy positive = up (trace 23.11.) */
        hopping = 1; air_seen = 0; hop_age = 0; y0 = ymin = ycur; air_n = 0;
        if (c6_log()) fprintf(stdout, "driver.chicago: C630 f%u horn jump%s (vy %d -> %d, y %d)\n", (unsigned)fc, hop_v > v3 ? " MEGA" : super ? " SUPER" : "", (int)vy,
                              (int)(int32_t)psx_mod_read_word(car + 0x44u), (int)(int32_t)psx_mod_read_word(car + 0x1Cu));
    }
}
/* FREEZE TIMER, Driver 1 missions: the mission block 0x800C6F04 +0x29C flags (bit 8 = counting, 0x80 = up), +0x2A0 = time (1/16384 s,
 * - 0x222 per game frame at 0x8006ABAC, 0 = failed 'out of time'); a drop of up to 4 game frames' worth is put back (a script's
 * bigger penalty and every bonus stay) */
int chi_c631_frozen(void) { return (c6_bits() & C6_FREEZE) != 0u; }
static void c631_frame(void) {
    static int32_t last; static int have;
    uint32_t fl = psx_mod_read_word(0x800C71A0u);
    int32_t t = (int32_t)psx_mod_read_word(0x800C71A4u);
    if (!chi_c631_frozen() || !(fl & 8u) || (fl & 0x80u)) { have = 0; return; }
    if (have && t < last && last - t <= 4 * 0x222) {
        psx_mod_write_word(0x800C71A4u, (uint32_t)last);
        static uint32_t told;
        if (c6_log() && !told++) fprintf(stdout, "driver.chicago: C631 Driver 1 mission timer held at %d\n", (int)last);
        return;
    }
    last = t; have = 1;
}
static void c627_timestep(void) {
    if (!c6_menu()) return;
    uint32_t w = psx_mod_read_word(C5_SPD2);
    if (c5_demo()) { if (w & C6_BITS) psx_mod_write_word(C5_SPD2, w & ~C6_BITS); return; }
    static int force = -1;                               /* test aid CHI_C627_FORCE=<bits>: these cheats always on (gates) */
    if (force < 0) { force = c5_env("CHI_C627_FORCE", 0) & (int)c6_mask(); }
    if (force && (w & (uint32_t)force) != (uint32_t)force) psx_mod_write_word(C5_SPD2, w | (uint32_t)force);
    if (c640_on()) c640_frame();                         /* #207 C640: IMW (car 0 immovable) cleared every frame */
    c630_frame();
    c631_frame();
}
/* replay header bits 25-29 = SPD2 bits 6-10, bit 30 = SPD2 0x800 (C639, #207) (host side): a header the game loads (saved replay) wins, else it follows the words */
static void c627_hdr_vblank(void) {
    /* 'in' = the header before c569_hdr_vblank (bits 21-24) wrote it this vblank, 'last' shared with it (Strategy 23.11.: DENSE
     * TRAFFIC + ALL BUSES set in one vblank made the first sync's write look like a loaded replay here) */
    uint32_t hin = s_c5_hdr_in_ok ? s_c5_hdr_in : psx_mod_read_word(0x80097644u);
    uint32_t base = s_c5_hdr_in_ok ? s_c5_hdr_prev : s_c5_hdr_last;   /* the header as both syncs left it last vblank */
    s_c5_hdr_in_ok = 0;
    if (!c6_menu() || psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;   /* exe + mod plan in RAM */
    uint32_t hdr = psx_mod_read_word(0x80097644u), w = psx_mod_read_word(C5_SPD2);
    if (c5_demo()) { s_c5_hdr_last = hdr; return; }
    uint32_t m = c6_mask() >> 6, hb = (hdr >> 25) & m, wb = (w >> 6) & m;
    if (hb != wb) {
        if (hin != base && base != 0xFFFFFFFFu) {         /* the game wrote the header (a saved replay): it wins */
            w = (w & ~(m << 6)) | (hb << 6);
            psx_mod_write_word(C5_SPD2, w);
            fprintf(stdout, "driver.chicago: C627 replay header: round-3 cheats %X\n", (unsigned)(hb << 6));
        } else {                                          /* the words changed (Cheats screen): the header follows */
            hdr = (hdr & ~(m << 25)) | (wb << 25);
            psx_mod_write_word(0x80097644u, hdr);
        }
    }
    s_c5_hdr_last = hdr;
}
