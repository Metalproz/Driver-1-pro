/* C569-C574 (Infrastructure #191, 20.11., user probe-55 feedback): new cheats and cheat rules. Included by driver_chicago.c before
 * the Cheats screen code (cheats_vblank). Every part behind its own default-OFF runtime switch:
 *   CHI_C569=1  CHAOS: every second one random traffic car / cop (never the car the player drives, never a mission car) is flung in
 *               a random direction at PING PONG ULTRA strength (horizontal speed of an ULTRA sling, Driver 1's hop, a yaw spin).
 *   CHI_C570=1  FEATHER / INFINITE MASS: either-or pair (in the words too), FEATHER right under INFINITE MASS.
 *   CHI_C571=1  HIGH GRAVITY: gravity x 1.5 (exe c267's GD word: -0x2AAA + GD = 1.5 x the city's normal gravity), either-or with
 *               LOW GRAVITY.
 *   CHI_C572=1  HANDLING: the player car's friction scales x 1.5 (StepOneCar's player branch 0x8001E300.., rewritten in place).
 *   CHI_C573=1  DENSE TRAFFIC (see c573_* below).
 *   CHI_C574=1  LOW POLY keeps the car the player drives (car 0) at full detail (exe c170's LPCV: the player takes the normal path).
 * Words: the new cheats are bits of SPD2 0x800933CC (bits 0 / 1 = SUPER / ULTRA SPEED stay): 0x04 HIGH GRAVITY, 0x08 HANDLING,
 * 0x10 CHAOS, 0x20 DENSE TRAFFIC. SPD2 is in Driver 1's high-score check (exe c88: any bit set = no record), the C190 table packs
 * only its bits 0 / 1, so the new bits ride in the replay header 0x80097644 bits 21-24 host-side (c569_hdr_vblank, like C180 did
 * before C190: the C190 table cave has room for 3 more rows only). Attract demo: the bits are cleared at the GlobalTimeStep
 * entry while 0x80096844 == 1 (C190DM clears only table bits); C265 puts the chosen word back after the demo.
 * PS1 path (M8): HIGH GRAVITY = one guest word (GD), HANDLING / LOW POLY = in-place exe words (the same words as the runtime
 * patch, exe groups possible without a cave), CHAOS / the header bits / the menu = host-only (guest version: a post-physics cave). */
#define C5_SPD2   0x800933CCu
#define C5_HIGHG  0x04u
#define C5_HAND   0x08u
#define C5_CHAOS  0x10u
#define C5_DENSE  0x20u
#define C5_BITS   0x3Cu
static int c5_sw(const char* n, int* v) { if (*v < 0) { const char* e = getenv(n); *v = e && *e == '1'; } return *v; }
static int c569_on(void) { static int v = -1; return c5_sw("CHI_C569", &v); }
static int c570_on(void) { static int v = -1; return c5_sw("CHI_C570", &v); }
static int c571_on(void) { static int v = -1; return c5_sw("CHI_C571", &v); }
static int c572_on(void) { static int v = -1; return c5_sw("CHI_C572", &v); }
static int c573_on(void) { static int v = -1; return c5_sw("CHI_C573", &v); }
static int c574_on(void) { static int v = -1; return c5_sw("CHI_C574", &v); }
static int c633_on(void) { static int v = -1; return c5_sw("CHI_C633", &v); }   /* C633 (#206): CHAOS fling up = +vy (car +0x44 positive UP, #204) */
static int c5_menu(void) { return c569_on() || c570_on() || c571_on() || c572_on() || c573_on(); }
static int c5_env(const char* n, int dflt) { const char* e = getenv(n); return e && *e ? (int)strtol(e, NULL, 0) : dflt; }
static uint32_t c5_mask(void) {                       /* the bits whose rows exist (switch on) */
    return (c571_on() ? C5_HIGHG : 0u) | (c572_on() ? C5_HAND : 0u) | (c569_on() ? C5_CHAOS : 0u) | (c573_on() ? C5_DENSE : 0u);
}
static int c5_demo(void) { return psx_mod_read_word(0x80096844u) == 1u; }
/* the new cheats in effect now (none during an attract demo) */
static uint32_t c5_bits(void) {
    if (!c5_menu() || c5_demo()) return 0u;
    return psx_mod_read_word(C5_SPD2) & c5_mask();
}
static int c5_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C569_LOG"); v = e && *e == '1'; } return v; }

/* GlobalTimeStep entry (before c267_frame and StepCars): the attract demo plays without the new cheats */
static void c5_timestep(void) {
    if (!c5_menu()) return;
    uint32_t w = psx_mod_read_word(C5_SPD2);
    if (c5_demo()) { if (w & C5_BITS) psx_mod_write_word(C5_SPD2, w & ~C5_BITS); return; }
    static int force = -1;                               /* test aid CHI_C569_FORCE=<bits>: these new cheats always on (gates) */
    if (force < 0) { force = c5_env("CHI_C569_FORCE", 0) & (int)c5_mask(); }
    if (force && (w & (uint32_t)force) != (uint32_t)force) psx_mod_write_word(C5_SPD2, w | (uint32_t)force);
}

/* C571 HIGH GRAVITY: the GD value for a city whose normal GD is base (gravity -0x2AAA + base) -> 1.5 x that gravity */
static uint32_t c571_gd(uint32_t base) {
    if (!(c5_bits() & C5_HIGHG) || psx_mod_read_word(0x8009D8E8u)) return base;   /* LOW GRAVITY wins (the pair keeps one) */
    int32_t g = (int32_t)base - 0x2AAA;                  /* the city's gravity (negative = down) */
    return (uint32_t)(int32_t)(0x2AAA + (g * 3) / 2);    /* Driver 1: -0x1555, Driver 2 cities (base 1080): -3841 */
}

/* replay header bits 21-24 = SPD2 bits 2-5 (host side): a header the game loads (saved replay) wins, else it follows the words */
/* #204: both header syncs (this one, bits 21-24, and c627_hdr_vblank, bits 25-29, called right after it in the same vblank) share
 * 'last' = the header as the syncs left it, and 'in' = this vblank's header before either sync wrote it: a header write by the
 * other sync is never taken for a loaded replay (two cheats of the two groups changed in one menu visit). Alone = as before. */
static uint32_t s_c5_hdr_last = 0xFFFFFFFFu, s_c5_hdr_in, s_c5_hdr_prev = 0xFFFFFFFFu;
static int s_c5_hdr_in_ok;
static void c569_hdr_vblank(void) {
    s_c5_hdr_in = psx_mod_read_word(0x80097644u); s_c5_hdr_prev = s_c5_hdr_last; s_c5_hdr_in_ok = 1;
    if (!c5_menu() || psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;   /* exe + mod plan in RAM */
    uint32_t hdr = s_c5_hdr_in, w = psx_mod_read_word(C5_SPD2);
    if (c5_demo()) { s_c5_hdr_last = hdr; return; }
    uint32_t m = c5_mask() >> 2, hb = (hdr >> 21) & m, wb = (w >> 2) & m;
    if (hb != wb) {
        if (hdr != s_c5_hdr_last && s_c5_hdr_last != 0xFFFFFFFFu) {   /* the game wrote the header (a saved replay): it wins */
            w = (w & ~(m << 2)) | (hb << 2);
            psx_mod_write_word(C5_SPD2, w);
            fprintf(stdout, "driver.chicago: C569 replay header: new cheats %X\n", (unsigned)(hb << 2));
        } else {                                          /* the words changed (Cheats screen): the header follows */
            hdr = (hdr & ~(m << 21)) | (wb << 21);
            psx_mod_write_word(0x80097644u, hdr);
        }
    }
    s_c5_hdr_last = hdr;
}

/* C574: LOW POLY keeps the player's car at full detail. exe c170's LPCV (cave 0x8007B7A0): for car 0 it called PlayerCarFX and
 * took the far-car (low model) branch unless the cockpit view was on; words 13 / 14 ('lw v1, cockpit' / 'addiu at, zero, 1')
 * become 'b LPN' / nop: car 0 takes Driver 1's player path (0x8003ABAC), every other car with a low model stays low (the parked
 * own car = car 24 too: low again once left). Written only while LOWP 0x800937D4 is set (cheat off = the exe's words). */
static void c574_vblank(void) {
    if (!c574_on()) return;
    const uint32_t a = 0x8007B7D4u;
    if (psx_mod_read_word(0x8007B7A0u) != 0x8F83D064u) return;     /* LPCV not where exe c170 puts it */
    int want = psx_mod_read_word(0x800937D4u) != 0u;
    uint32_t w0 = psx_mod_read_word(a), w1 = psx_mod_read_word(a + 4u);
    if (want && w0 == 0x8F830104u && w1 == 0x24010001u) {
        psx_mod_write_code_word(a, 0x10000008u); psx_mod_write_code_word(a + 4u, 0u);
        if (c5_log()) fprintf(stdout, "driver.chicago: C574 LPCV player full detail on\n");
    } else if (!want && w0 == 0x10000008u && w1 == 0u) {
        psx_mod_write_code_word(a, 0x8F830104u); psx_mod_write_code_word(a + 4u, 0x24010001u);
        if (c5_log()) fprintf(stdout, "driver.chicago: C574 LPCV back to exe c170\n");
    }
}

/* C572 HANDLING: StepOneCar's player branch (controlType +0x12E == 1) 0x8001E300..0x8001E3B0 computes the friction scales
 * s4 (front) / fp (rear) x {45, 55, 68} / 32 by difficulty 0x80096870 with shift-add sequences; car id 0 with +0x12E 0 (the
 * player in free roam) skips every ratio (0x8001E3BC). Rewritten in place (0x8001E300..0x8001E3BC, see c572_new):
 * ratio by the same rule, x 1.5 (ratio + ratio / 2) when SPD2 bit 0x08 is set, then the same products (mult / mflo = the same low
 * 32 bits) and the same rounding (s4 here, fp at 0x8001E3F8 as before): bit clear = Driver 1 bit for bit. Every other car (AI
 * branch 0x8001E3B4) unchanged. Written while the bit is set. */
static const uint32_t c572_old[48] = {
    0x3C030009u, 0x8C636870u, 0x00000000u, 0x1064000Fu, 0x28620002u, 0x10400003u, 0x00141100u, 0x10600018u, 0x00000000u,
    0x00541021u, 0x00021080u, 0x04410003u, 0x0002A143u, 0x2442001Fu, 0x0002A143u, 0x001E1100u, 0x005E1021u, 0x080078FEu,
    0x00021080u, 0x001410C0u, 0x00541023u, 0x000210C0u, 0x00541023u, 0x04410003u, 0x0002A143u, 0x2442001Fu, 0x0002A143u,
    0x001E10C0u, 0x005E1023u, 0x000210C0u, 0x080078FEu, 0x005E1023u, 0x00141040u, 0x00541021u, 0x00021900u, 0x00621023u,
    0x04410003u, 0x0002A143u, 0x2442001Fu, 0x0002A143u, 0x001E1040u, 0x005E1021u, 0x00021900u, 0x080078FEu, 0x00621023u,
    0x92A30000u, 0x00000000u, 0x10600012u };
/* 0..25 the controlType-1 block: lui v1,9 / lw v1,0x6870(v1) / li v0,68 / bne v1,a0,N1 / nop / b H / li v0,55 / N1: bnez v1,H /
 * nop / li v0,45 / H: lw at,SPD2(gp) / nop / andi at,at,8 / beqz at,M / sra at,v0,1 / addu v0,v0,at / M: mult s4,v0 / mflo at /
 * bgez at,P / sra s4,at,5 / addiu at,at,31 / sra s4,at,5 / P: mult fp,v0 / mflo v0 / j 0x8001E3F8 / nop;
 * 26..34 HND (0x8001E368, the block's freed tail) for car id 0 (the player's car: its +0x12E is 0 in free roam, measured, so
 * Driver 1 gives it no ratio at all): lw at,SPD2(gp) / nop / andi at,at,8 / beqz at,0x8001E408 / sra at,s4,1 / addu s4,s4,at /
 * sra at,fp,1 / j 0x8001E408 / addu fp,fp,at; 35..46 unchanged; 47 (0x8001E3BC) 'beqz v1 (id 0), 0x8001E408' -> HND */
static const uint32_t c572_new[48] = {
    0x3C030009u, 0x8C636870u, 0x24020044u, 0x14640003u, 0x00000000u, 0x10000004u, 0x24020037u, 0x14600002u, 0x00000000u,
    0x2402002Du, 0x8F81CC5Cu, 0x00000000u, 0x30210008u, 0x10200002u, 0x00020843u, 0x00411021u, 0x02820018u, 0x00000812u,
    0x04210003u, 0x0001A143u, 0x2421001Fu, 0x0001A143u, 0x03C20018u, 0x00001012u, 0x080078FEu, 0x00000000u, 0x8F81CC5Cu,
    0x00000000u, 0x30210008u, 0x10200024u, 0x00140843u, 0x0281A021u, 0x001E0843u, 0x08007902u, 0x03C1F021u, 0x00621023u,
    0x04410003u, 0x0002A143u, 0x2442001Fu, 0x0002A143u, 0x001E1040u, 0x005E1021u, 0x00021900u, 0x080078FEu, 0x00621023u,
    0x92A30000u, 0x00000000u, 0x1060FFEAu };
static void c572_vblank(void) {
    if (!c572_on()) return;
    int want = (psx_mod_read_word(C5_SPD2) & C5_HAND) != 0u;
    int is_old = 1, is_new = 1;
    for (int i = 0; i < 48; i++) {
        uint32_t w = psx_mod_read_word(0x8001E300u + 4u * (uint32_t)i);
        if (w != c572_old[i]) is_old = 0;
        if (w != c572_new[i]) is_new = 0;
    }
    if (want && is_old) {
        for (int i = 0; i < 48; i++) if (c572_old[i] != c572_new[i]) psx_mod_write_code_word(0x8001E300u + 4u * (uint32_t)i, c572_new[i]);
        /* the dirty-RAM interpreter takes a call by the page of the address it dispatches to; StepOneCar starts at 0x8001D6E4
         * (page 0x8001D000) and the block sits in page 0x8001E000 -> the entry word is re-written too (same value) so the whole
         * function runs from RAM while the cheat is used (not separately measured; the page then stays interpreted). */
        psx_mod_write_code_word(0x8001D6E4u, psx_mod_read_word(0x8001D6E4u));
        if (c5_log()) fprintf(stdout, "driver.chicago: C572 handling block on\n");
    } else if (!want && is_new) {
        for (int i = 0; i < 48; i++) if (c572_old[i] != c572_new[i]) psx_mod_write_code_word(0x8001E300u + 4u * (uint32_t)i, c572_old[i]);
        if (c5_log()) fprintf(stdout, "driver.chicago: C572 handling block back to Driver 1\n");
    }
}

/* C569 CHAOS (post-physics hook, once per game frame): every CHI_C569_PERIOD game frames (default 30 = 1 s) one car is flung.
 * Candidates: AI records 0..21 in use (cars 1..22: traffic, parked, cops, roadblocks), not a running mission's car (u2_rec_reserved),
 * in Driver 1's active car list this frame; never car 0 (the car the player drives) nor record 23 (the parked own car). The pick,
 * the direction and the spin come from a hash of the game frame counter (replays pick the same cars). Fling = horizontal speed
 * CHI_C569_V (default 0x300000 = PING PONG ULTRA's sling cap, 2 x PING PONG's), upward CHI_C569_VY (0x40000, Driver 1's hop),
 * yaw spin +-CHI_C569_W (0x180000); record +2 = 1 (Driver 1's 'hit by the player' flag: the car gets its scenery test, so it meets
 * walls instead of passing into them, as C197 does for PING PONG). */
static uint32_t c569_hash(uint32_t x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
static void c569_chaos_frame(void) {
    static uint32_t lastf = 0xFFFFFFFFu;
    if (!(c5_bits() & C5_CHAOS) || !psx_mod_game_started()) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lastf) return;
    lastf = fc;
    static int per = -1, v, vy, w;
    if (per < 0) { per = c5_env("CHI_C569_PERIOD", 30); if (per < 1) per = 1; v = c5_env("CHI_C569_V", 0x300000);
                   vy = c5_env("CHI_C569_VY", 0x40000); w = c5_env("CHI_C569_W", 0x180000); }
    if (fc == 0u || fc % (uint32_t)per) return;
    int na = (int)psx_mod_read_word(0x80097030u);       /* num_active_cars / active_car_list 0x8009AC48 */
    if (na < 0 || na > 32) return;
    int cand[22], n = 0;
    for (int r = 0; r < 22; r++) {
        uint32_t rec = 0x80098950u + 0x50u * (uint32_t)r, car = 0x8009B0A4u + 0x18Cu * (uint32_t)(r + 1);
        if (!psx_mod_read_byte(rec + 1u) || u2_rec_reserved(r)) continue;
        int act = 0;
        for (int k = 0; k < na && !act; k++) act = (psx_mod_read_word(0x8009AC48u + 4u * (uint32_t)k) & 0x1FFFFFFFu) == (car & 0x1FFFFFFFu);   /* KUSEG pointers */
        if (act) cand[n++] = r;
    }
    if (!n) {
        if (c5_log()) fprintf(stdout, "driver.chicago: C569 f%u no candidate (active %d, list[0..2] %08X %08X %08X)\n", (unsigned)fc, na,
                              (unsigned)psx_mod_read_word(0x8009AC48u), (unsigned)psx_mod_read_word(0x8009AC4Cu), (unsigned)psx_mod_read_word(0x8009AC50u));
        return;
    }
    uint32_t h = c569_hash(fc * 2654435761u + 0x569u);
    int r = cand[h % (uint32_t)n];
    static int near = -1;                                /* test aid CHI_C569_NEAR=1: the candidate nearest the player (proof shots) */
    if (near < 0) near = c5_env("CHI_C569_NEAR", 0);
    if (near) {
        int32_t px = (int32_t)psx_mod_read_word(0x8009B0BCu), pz = (int32_t)psx_mod_read_word(0x8009B0C4u);
        double best = 1e30;
        for (int i = 0; i < n; i++) {
            uint32_t c = 0x8009B0A4u + 0x18Cu * (uint32_t)(cand[i] + 1);
            double dx = (int32_t)psx_mod_read_word(c + 0x18u) - px, dz = (int32_t)psx_mod_read_word(c + 0x20u) - pz, d = dx * dx + dz * dz;
            if (d < best) { best = d; r = cand[i]; }
        }
    }
    uint32_t rec = 0x80098950u + 0x50u * (uint32_t)r, car = 0x8009B0A4u + 0x18Cu * (uint32_t)(r + 1);
    double a = (double)((h >> 8) & 4095u) * (6.283185307179586 / 4096.0);
    int32_t vx = (int32_t)lround(cos(a) * v), vz = (int32_t)lround(sin(a) * v);
    psx_mod_write_word(car + 0x40u, (uint32_t)vx);
    psx_mod_write_word(car + 0x44u, (uint32_t)(int32_t)(c633_on() ? vy : -vy));   /* C633 on: +vy (car +0x44 / +0x1C positive UP, #204); off = #191 as shipped (pushed down) */
    psx_mod_write_word(car + 0x48u, (uint32_t)vz);
    psx_mod_write_word(car + 0x50u, (uint32_t)(int32_t)((h & 0x100000u) ? w : -w));
    psx_mod_write_byte(rec + 2u, 1u);
    if (c5_log())
        fprintf(stdout, "driver.chicago: C569 f%u chaos car %d (record %d state %u, %d candidates) dir %u v %d %d %d\n", (unsigned)fc, r + 1, r,
                (unsigned)psx_mod_read_byte(rec + 1u), n, (unsigned)((h >> 8) & 4095u), (int)vx, c633_on() ? vy : -vy, (int)vz);
}

/* C573 DENSE TRAFFIC: the Driver 2 cities' traffic cap (C129: Driver 2's maxCivCars - 1 = 13 live records) -> c573_cap */
static int c573_cap(void) {
    if (!(c5_bits() & C5_DENSE)) return 13;
    static int cap = -1;
    if (cap < 0) { cap = c5_env("CHI_C573_CAP", 20); if (cap < 13) cap = 13; if (cap > 22) cap = 22; }
    static uint32_t lf;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (c5_log() && fc - lf >= 300u) { lf = fc; fprintf(stdout, "driver.chicago: C573 f%u cap %d\n", (unsigned)fc, cap); }
    return cap;
}

static void c569_vblank(void) {
    c569_hdr_vblank();
    c574_vblank();
    c572_vblank();
}
