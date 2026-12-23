/* driver_chicago_14_traffic.c: part 14 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - Driver 2 traffic: lanes and controller (C129), ping-in / ping-out, placement and parking (C284, C285, C507)
 *   - PING PONG (C180), test aids C193 / C197 / C278, taken cars (C204), traffic options (C300, C782, C860)
 ==== C897 end of the part header ==== */
/* C129 phase 2 (user: Driver 2's traffic lanes, a "perfect replica"; Strategy 30.10.: the D2 civ-AI core runs host-side
 * in the plugin for now, D2 cities only; NOTES "C129 plan"). The core = chicago/c129 (REDRIVER2 civ_ai.c road following,
 * the same sources as the verified mipsel build) in c129_plugin.cpp, working in Driver 2 coordinates on the city's D2
 * road blob (package asset c129_roads.bin: "C129", D1 offset x / z, then export_roads.py's "D2RD" blob; D1 = D2 x 1.32 +
 * offset, the converter's worldscale). Hook = the entry of FUN_8004C15C (called once per frame right after
 * GlobalTimeStep = after physics; game.toml). Every civilian D1 spawns (record state 2, resident model 2-5) is put on the
 * nearest D2 lane point running along its heading and its record goes to state 10 (handler table entry 10 = the empty
 * one; exe c129_patches make FUN_80013D88 return early for states >= 9, so Driver 1's speed / lane logic never touches
 * it); each frame the core advances it (kinematic follow) and the car's x / z (+ the <<4 copies), velocity, yaw
 * (quaternion rotated about y, matrix rebuilt) and heading are written; y and pitch / roll stay physics'. Driver 1 still
 * despawns it far from the player (record cleared -> detached). Cops, the player, felony / red-light rules: Driver 1's
 * roads as before. D1 cities: nothing. CHI_C129=kin (phase 3 below replaced it as CHI_C129=1).
 * Host-only (M8: the mipsel build of the same core as a guest overlay after the RAM diet). */
extern int c129_roads_load(const void* blob, uint32_t size, const int16_t* rcossin);
extern void c129_set_ric(int (*fn)(int x, int z));
extern void c129_set_ric_y(int (*fn)(int x, int z, int* vy));   /* C285 */
extern void c129_set_max_parked(int n);                   /* C284 */
extern void c129_set_cop_ping(int on);
extern void c129_set_xd_ping(int mult, int fx, int fz, int cos4096);   /* C300 */
extern void c129_set_c436_ping(int near_mult, int fx, int fz, int cos4096, int cookie);   /* C436 (#146) */
static void c436_pop_check(uint32_t c, int32_t x1, int32_t z1);   /* C436 (#146) test aid: where an extra's car appears */
/* C300 (Infrastructure #96, user probe 45 Las Vegas + Extra draw: "the cars weirdly render in ... when driving closer"): Driver 2
 * pings civilians in on a ring of 8 x 2048 D2 units (~21900 D1; cops 10 x 2048) and out past 24000 (~31700 D1), both just
 * outside ITS view (~20000 D1). Driver 1 Pro's Extra draw distance draws the street to ~39000, so every ping-in ahead appeared
 * in plain view (runner c300_cars, Las Vegas, standing 40 s: 58 cars popped in at 21.9k straight ahead). While Extra draw owns
 * the window (XDD 1, XR > 9) a cookie inside the player's forward cone (+-55 deg of the car's heading: guest state, so live
 * and replay agree) takes the 14 x 2048 ring (28-29k D2 = 37-39k D1: past the drawn car range = C217's 32767 axis cut and
 * exe c300's Manhattan 39000, inside Driver 1's own far despawn 40527); a car past 24000 inside the +-75 deg cone stays until
 * 30600 D2 (40400 D1) instead of going in view. Behind / beside the player Driver 2's rings stay (density near the player
 * unchanged there). Driver 2 has no such rule (it has no Extra draw). CHI_C300_PING=0 off (default ON since #96's window 10.11.).
 * Host-only like the C129 core (M8: the mipsel core takes the same three words). */
static int c300_ping_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C300_PING"); v = !(e && *e == '0'); }   /* default ON since #96's window */
    return v;
}
static int c300_xd_active(void) {
    return c300_ping_on() && psx_mod_read_word(0x80093408u) == 1u && psx_mod_read_word(0x80093404u) > 9u;
}
#define C300_MULT 14
#define C300_COS_IN 2350                                  /* cos 55 deg x 4096 */
#define C300_COS_OUT 1060                                 /* cos 75 deg x 4096 */
#define C300_KEEP 30600.0                                 /* D2 units: < Driver 1's despawn 40527 D1 */
static int32_t s_c300_fx, s_c300_fz;                      /* player forward x 4096 (car 0 matrix m02 / m22) */
static void c300_ping_frame(void) {
    int on = c300_xd_active();
    s_c300_fx = (int16_t)psx_mod_read_half(0x8009B0A4u + 8u);
    s_c300_fz = (int16_t)psx_mod_read_half(0x8009B0A4u + 0x14u);
    c129_set_xd_ping(on ? C300_MULT : 0, s_c300_fx, s_c300_fz, C300_COS_IN);
}
static int c300_keep(double dx, double dz) {             /* 1 = a car past 24000 stays (in view, inside the keep radius) */
    if (!c300_xd_active()) return 0;
    double d2 = dx * dx + dz * dz;
    if (d2 > C300_KEEP * C300_KEEP) return 0;
    return dx * s_c300_fx + dz * s_c300_fz > (double)C300_COS_OUT * sqrt(d2);
}
extern void c129_reset(void);
extern void c129_frame(void);
extern int c129_attach(int slot, int x, int z, int heading, int maxd, int* ox, int* oz, int* odir, int* oroad, int* olane);
extern void c129_detach(int slot);
extern int c129_step(int slot, int speed, int* ox, int* oz, int* odir, int* oroad, int* olane, int* octrl);
extern int c129_speed_limit(int slot);
#define C129_REC   0x80098950u
#define C129_CARS  0x8009B0A4u
#define C129_STATE 10u
static int s_c129_city = -2, s_c129_ok;
static int32_t s_c129_off[2];
static uint8_t s_c129_on[22];
static int32_t s_c129_spd[22], s_c129_pos[22][2];
static uint32_t s_c129_att, s_c129_fail, s_c129_lost, s_c129_fc;
static int32_t c129_to_d1(int32_t v, int axis) { return (int32_t)lround(v * 1.32) + s_c129_off[axis]; }
static int32_t c129_to_d2(int32_t v, int axis) { return (int32_t)lround((v - s_c129_off[axis]) / 1.32); }
static int c285_on(void);
static int c285_ric_y(int x, int z, int* vy);
static int c284_on(void);
static int c860_on(void);                                /* C860 (#369) */
static void c129_load_city(void) {
    s_c129_ok = 0;
    memset(s_c129_on, 0, sizeof s_c129_on);
    FILE* f = fopen(apath("c129_roads.bin"), "rb");
    if (!f) { fprintf(stdout, "driver.chicago: C129 no road blob for this city\n"); return; }
    static uint8_t buf[64 * 1024];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n < 28 || memcmp(buf, "C129", 4) != 0) { fprintf(stdout, "driver.chicago: C129 road blob bad\n"); return; }
    {   /* C698 (Infrastructure #239 27.11., CHI_C698, runtime, default OFF; beyond Driver 2): Driver 2's own Chicago road data
         * allows parking (DRIVER2_STRAIGHT NumLanes 0x40 / 0x80) on only 103 of 779 straights (17 % of the length, none in the
         * Take a Ride start district; Rio 436 / 655, Havana 492 / 611), so PingInCivCar (civ_ai.c, our C129 core) almost never
         * parks a car there. On: Chicago's two-lane-per-side streets with both lane pairs AI-driven and no parking flag (232
         * straights) get both curb lanes as parking lanes = the shape of Rio's / Havana's ordinary streets (NumLanes 0xC2,
         * AILanes 11); Driver 2's own parked / unpark code then works on them unchanged. Host-only data edit (M8: the same bits
         * in the converted road lump). */
        static int c698 = -1;
        if (c698 < 0) { const char* e = getenv("CHI_C698"); c698 = e && *e == '1'; }
        if (c698 && s_assets_city == 0 && n >= 28u && memcmp(buf + 12, "D2RD", 4) == 0) {
            int32_t ns; memcpy(&ns, buf + 16, 4);
            uint32_t made = 0;
            for (int32_t i = 0; i >= 0 && i < ns && 28u + 28u * (uint32_t)(i + 1) <= n; i++) {
                uint8_t* st = buf + 28u + 28u * (uint32_t)i;
                if ((st[22] & 15u) == 2u && (st[22] & 0xC0u) == 0u && (st[24] & 3u) == 3u) { st[22] |= 0xC0u; made++; }
            }
            fprintf(stdout, "driver.chicago: C698 Chicago curb parking on %u two-lane straights (Driver 2 data: parking on %s)\n",
                    (unsigned)made, "103 of 779");
        }
    }
    const char* c860tw = getenv("CHI_C860_TWIN");                /* C860 test aid: =0 keeps Driver 2's links as they are */
    if (c860_on() && !(c860tw && *c860tw == '0') && n >= 28u && memcmp(buf + 12, "D2RD", 4) == 0) {
        /* C860 (#369): Driver 2's Las Vegas MP level lists straights 151 / 152 in junctions 26 / 27 / 57 / 64 while its surface
         * (RoadInCell, the cars' current road) holds their exact duplicates 27 / 77, which name those junctions but are not named
         * back -> GetNextRoadInfo (civ_ai.c 'exitFrom == -1') sets every car on 27 / 77 CONFUSED (stopped) at both ends. Driver 2
         * never drove civ cars there (MP = no traffic). Fix: a junction exit that is a geometric duplicate (same mid / length /
         * angle) of a straight naming that junction without a back reference is pointed at that straight. Story levels: none. */
        int32_t ns, nc, nj; memcpy(&ns, buf + 16, 4); memcpy(&nc, buf + 20, 4); memcpy(&nj, buf + 24, 4);
        uint32_t jo = 28u + 28u * (uint32_t)ns + 28u * (uint32_t)nc, fixed = 0;
        if (ns >= 0 && nc >= 0 && nj >= 0 && jo + 12u * (uint32_t)nj <= n) {
            /* detect on Driver 2's links first, then apply (both twins name the junction: an in-place pass would swap back) */
            static uint32_t tw_at[64]; static int16_t tw_to[64]; uint32_t ntw = 0;
            for (int32_t s = 0; s < ns; s++) {
                const uint8_t* st = buf + 28u + 28u * (uint32_t)s;
                for (int k = 0; k < 4; k++) {
                    int16_t c; memcpy(&c, st + 14 + 2 * k, 2);
                    if (c == -1 || (c & 0xE000) != 0x2000 || (c & 0x1FFF) >= nj) continue;
                    uint8_t* jn = buf + jo + 12u * (uint32_t)(c & 0x1FFF);
                    int has = 0;
                    for (int e = 0; e < 4; e++) { int16_t x; memcpy(&x, jn + 2 * e, 2); if (x == s) has = 1; }
                    if (has) continue;
                    for (int e = 0; e < 4; e++) {
                        int16_t x; memcpy(&x, jn + 2 * e, 2);
                        if (x < 0 || (x & 0xE000) != 0 || x >= ns || x == s) continue;
                        const uint8_t* d = buf + 28u + 28u * (uint32_t)x;
                        if (memcmp(d, st, 10) == 0 && memcmp(d + 12, st + 12, 2) == 0) {   /* Midx, Midz, length, angle */
                            if (ntw < 64u) { tw_at[ntw] = (uint32_t)(jn + 2 * e - buf); tw_to[ntw] = (int16_t)s; ntw++; }
                            fprintf(stdout, "driver.chicago: C860 junction %d exit %d: straight %d -> its surface twin %d\n", (int)(c & 0x1FFF), e, (int)x, (int)s);
                            break;
                        }
                    }
                }
            }
            for (uint32_t q = 0; q < ntw; q++) { memcpy(buf + tw_at[q], &tw_to[q], 2); fixed++; }
        }
        fprintf(stdout, "driver.chicago: C860 road blob: %u junction exits re-pointed to their surface straights\n", (unsigned)fixed);
        /* C860 (#369) MP sets only: Driver 2's Rio MP level joins straights without a junction whose lanes run opposite ways
         * (Centro boulevard 0x45-0x50: 5-unit roads with LaneDirs 0 / 2 / 6 where every story boulevard has 0x18, fed by
         * two-way 2-unit splits that do not line up with its units; Circuit 0x33 / 0x34). GetNextRoadInfo's continuation
         * (civ_ai.c 'road continuation using connections', new lane = the old node's lateral position, no direction / AI check)
         * puts such a car in an opposite lane: startDist follows the new lane's direction, the car turns back and stands
         * CONFUSED at the next junction. A lane is BAD when its continuation at the end it travels to (lane dir 0 -> ConnectIdx
         * 0 / 1, dir 1 -> 2 / 3; straight-to-straight links) lands in an opposite lane or in a BAD lane (fixed point, so no AI
         * lane feeds a doomed chain); every unit holding a BAD lane loses its AI bit (no PingIn, no junction exit, no lane change
         * into it). Checked offline on all 8 Driver 2 levels (devtest/infra369/tools/breakfix3.py): MP Chicago / Havana /
         * Las Vegas none, Rio MP 17 units; story levels are never touched (MP sets only). */
        const char* c860br = getenv("CHI_C860_BREAKS");             /* test aid: =0 keeps them */
        if (s_assets_city >= D2C_MP0 && !(c860br && *c860br == '0') && ns > 0 && jo <= n) {
            static uint32_t bad[1024];                               /* per straight: BAD lanes (bit = lane) */
            uint32_t cleared = 0;
            int32_t nsl = ns < 1024 ? ns : 1024;
            memset(bad, 0, sizeof bad);
            for (int pass = 0; pass < 64; pass++) {
                int changed = 0;
                for (int32_t i = 0; i < nsl; i++) {
                    const uint8_t* A = buf + 28u + 28u * (uint32_t)i;
                    int32_t ax, az; int16_t alen, aang; memcpy(&ax, A, 4); memcpy(&az, A + 4, 4); memcpy(&alen, A + 8, 2); memcpy(&aang, A + 12, 2);
                    int anl = A[22] & 15; double aa = aang * (6.283185307179586 / 4096.0), sa = sin(aa), ca = cos(aa);
                    for (int l = 0; l < anl * 2; l++) {
                        if ((bad[i] >> l) & 1u) continue;
                        int da = (A[23] == 0xFF && A[22] == 1) ? (l & 1) : ((A[23] >> (l / 2)) & 1);
                        double sg = da ? -1.0 : 1.0, side = anl * 512 - (l * 512 + 256);
                        double ex = ax + sg * sa * (uint16_t)alen / 2.0 + side * ca, ez = az + sg * ca * (uint16_t)alen / 2.0 - side * sa;
                        for (int k = da ? 2 : 0; k < (da ? 4 : 2); k++) {
                            int16_t c; memcpy(&c, A + 14 + 2 * k, 2);
                            if (c < 0 || (c & 0xE000) != 0 || c >= nsl) continue;
                            const uint8_t* B = buf + 28u + 28u * (uint32_t)c;
                            int32_t bx, bz; int16_t bang; memcpy(&bx, B, 4); memcpy(&bz, B + 4, 4); memcpy(&bang, B + 12, 2);
                            int bnl = B[22] & 15; double ba = bang * (6.283185307179586 / 4096.0), sb = sin(ba), cb = cos(ba);
                            double bs = (ex - bx) * cb - (ez - bz) * sb;
                            int lb = (int)floor((bnl * 512 - bs) / 512.0);
                            if (lb < 0 || lb >= bnl * 2) continue;
                            int db = (B[23] == 0xFF && B[22] == 1) ? (lb & 1) : ((B[23] >> (lb / 2)) & 1);
                            int wa = (aang + (da ? 2048 : 0)) & 4095, wb = (bang + (db ? 2048 : 0)) & 4095;
                            int df = ((wa - wb + 2048) & 4095) - 2048;
                            if (df > 1024 || df < -1024 || ((bad[c] >> lb) & 1u)) { bad[i] |= 1u << l; changed = 1; break; }
                        }
                    }
                }
                if (!changed) break;
            }
            for (int32_t i = 0; i < nsl; i++) if (bad[i]) {
                uint8_t* A = buf + 28u + 28u * (uint32_t)i;
                uint8_t clr = 0;
                for (int l = 0; l < 30; l++) if (((bad[i] >> l) & 1u) && l / 2 < 8) clr |= (uint8_t)(1u << (l / 2));
                clr &= A[24];
                if (!clr) continue;
                for (int u = 0; u < 8; u++) if ((clr >> u) & 1u) cleared++;
                A[24] &= (uint8_t)~clr;
                fprintf(stdout, "driver.chicago: C860 straight %d: AI units %02X cleared (lane-direction break)\n", (int)i, (unsigned)clr);
            }
            fprintf(stdout, "driver.chicago: C860 road blob: %u AI units cleared at lane-direction breaks\n", (unsigned)cleared);
        }
    }
    memcpy(s_c129_off, buf + 4, 8);
    static int16_t tab[4096 * 2];
    for (uint32_t i = 0; i < 4096u * 2u; i += 2) {
        uint32_t w = psx_mod_read_word(0x8008EAA8u + 2u * i);
        tab[i] = (int16_t)(w & 0xFFFFu); tab[i + 1] = (int16_t)(w >> 16);
    }
    s_c129_ok = c129_roads_load(buf + 12, (uint32_t)(n - 12), tab);
    c129_set_ric(c261_on() ? c261_road_in_cell : NULL);   /* C261: Driver 2's own RoadInCell for PingIn */
    c129_set_ric_y(c285_on() ? c285_ric_y : NULL);        /* C285: + the road plane's level (PingIn pos[1]) */
    c129_set_max_parked(c284_on() ? 7 : 0);               /* C284: Driver 2's maxParkedCars (mission.c free roam 7) */
    fprintf(stdout, "driver.chicago: C129 D2 roads %s (offset %d, %d)\n", s_c129_ok ? "loaded" : "REJECTED",
            (int)s_c129_off[0], (int)s_c129_off[1]);
}
/* yaw the car to `dir` (4096 = full turn) keeping physics' pitch / roll: q' = qy(delta) * q, matrix as LongQuaternion2Matrix */
static void c129_set_yaw(uint32_t car, int32_t dir) {
    int16_t m02 = (int16_t)psx_mod_read_half(car + 4u + 4u), m22 = (int16_t)psx_mod_read_half(car + 4u + 16u);
    double cur = atan2((double)m02, (double)m22), want = dir * (2.0 * 3.14159265358979 / 4096.0);
    double d = want - cur, s = sin(d / 2.0), c = cos(d / 2.0);
    double qx = (int32_t)psx_mod_read_word(car + 0x30u), qy = (int32_t)psx_mod_read_word(car + 0x34u);
    double qz = (int32_t)psx_mod_read_word(car + 0x38u), qw = (int32_t)psx_mod_read_word(car + 0x3Cu);
    /* Hamilton product (0, s, 0, c) * (qx, qy, qz, qw) */
    double nx = c * qx + s * qz, ny = c * qy + s * qw, nz = c * qz - s * qx, nw = c * qw - s * qy;
    double len = sqrt(nx * nx + ny * ny + nz * nz + nw * nw);
    if (len < 1.0) return;
    double k = 4096.0 / len;
    int32_t q[4] = { (int32_t)lround(nx * k), (int32_t)lround(ny * k), (int32_t)lround(nz * k), (int32_t)lround(nw * k) };
    for (int i = 0; i < 4; i++) psx_mod_write_word(car + 0x30u + 4u * (uint32_t)i, (uint32_t)q[i]);
#define FHR(a) (((a) + (1 << 10)) >> 11)
    int32_t yy = FHR(q[1] * q[1]), zz = FHR(q[2] * q[2]), xx = FHR(q[0] * q[0]), zw = FHR(q[2] * q[3]), xy = FHR(q[0] * q[1]);
    int32_t xz = FHR(q[0] * q[2]), yw = FHR(q[1] * q[3]), xw = FHR(q[0] * q[3]), yz = FHR(q[1] * q[2]);
#undef FHR
    int16_t m[9] = { (int16_t)(4096 - (yy + zz)), (int16_t)(xy - zw), (int16_t)(xz + yw),
                     (int16_t)(xy + zw), (int16_t)(4096 - (xx + zz)), (int16_t)(yz - xw),
                     (int16_t)(xz - yw), (int16_t)(yz + xw), (int16_t)(4096 - (xx + yy)) };
    for (int i = 0; i < 9; i++) psx_mod_write_half(car + 4u + 2u * (uint32_t)i, (uint16_t)m[i]);
    psx_mod_write_word(car + 0xF8u, (uint32_t)(dir & 4095));
}
/* C180 PING PONG (user 01.11.: any two cars that collide sling apart; Infrastructure #8). Exe c180: GlobalTimeStep's car-car
 * x / z impulse x (16 + PPM) / 16 (PPM 0x800937F8, zero = Driver 1; vertical part unscaled); the cheat writes PPM = c180_val()
 * (CHI_C180_PPM, default 16 = 2x: runner c180_pingpong 3x-5x pushed cars through the road now and then). Stability (plugin, once per frame after physics, only while PPM != 0, every car in use):
 * upward speed, spin and horizontal speed capped (CHI_C180_VY / _W / _V), so no car leaves the map or tunnels through
 * walls. Replays: header 0x80097644 bit 11 = PPM != 0 (kept in step here; a header the game loads from a saved replay with
 * a different bit 11 sets PPM, like Driver 1's unpack does for its cheats); high scores off while it is on (record flag
 * 0x80096F00 = 0, as the exe's cheat check). Host-only for now (M8: replay bit / score flag / caps as guest code; exe cave
 * space exhausted in 01.11.). */
#define C180_PPM  0x800937F8u
#define C180_HDR  0x80097644u
static int c180_env(const char* n, int dflt) { const char* e = getenv(n); return e && *e ? (int)strtol(e, NULL, 0) : dflt; }   /* C193: hex too */
static uint32_t c180_val(void) {
    static int v = -1;
    if (v < 0) { v = c180_env("CHI_C180_PPM", 16); if (v < 1) v = 1; if (v > 240) v = 240; }
    return (uint32_t)v;
}
static void c180_vblank(void) {
    static uint32_t last_hdr = 0xFFFFFFFFu;
    uint32_t ppm = psx_mod_read_word(C180_PPM), hdr = psx_mod_read_word(C180_HDR);
    if (psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;    /* exe + mod plan not in RAM yet (BIOS boot) */
    uint32_t bit = (hdr >> 11) & 1u, on = ppm != 0u;
    if (psx_mod_read_word(0x80024F1Cu) == 0x0801D9E5u) {          /* C190 exe (j 0x80076794): the cheat table packs / unpacks
                                                                     * bit 11 with the others (guest code): nothing to do here */
        last_hdr = hdr;
    } else if (hdr != last_hdr && last_hdr != 0xFFFFFFFFu && bit != on) {  /* the game wrote a header (a saved replay): it wins */
        ppm = bit ? c180_val() : 0u;
        psx_mod_write_word(C180_PPM, ppm);
        fprintf(stdout, "driver.chicago: C180 replay header: ping pong %s\n", bit ? "on" : "off");
    } else if (bit != on) {
        hdr = on ? (hdr | 0x800u) : (hdr & ~0x800u);
        psx_mod_write_word(C180_HDR, hdr);
    }
    last_hdr = hdr;
    {   /* C193: PPF 0x80093808 = the minimum horizontal sling S while Ping pong is on (exe FLCV; 0 = none). Default 0x18000 (runner
         * c180_pingpong + CHI_C193_LOG: weak contacts 14 % -> 6 %, every side alike; no falls in Miami / NY / SF / Chicago bus); host-written
         * (M8: a constant in FLCV, e.g. PPM x 0x1800). CHI_C193_FLOOR=n. C197 exe (FLCV2: 10x, floor / cap in the guest) does not
         * read PPF any more; the write stays for an exe without C197. */
        static int fl = -1;
        if (fl < 0) { fl = c180_env("CHI_C193_FLOOR", 0x18000); if (fl < 0) fl = 0; }
        uint32_t want = ppm ? (uint32_t)fl : 0u;
        if (psx_mod_read_word(0x80093808u) != want) psx_mod_write_word(0x80093808u, want);
    }
    if (ppm && psx_mod_game_started() && psx_mod_read_word(0x80096F00u)) psx_mod_write_word(0x80096F00u, 0u);   /* no record */
    if (ppm && psx_mod_game_started() && psx_mod_read_byte(0x800C71E8u) == 0u) psx_mod_write_byte(0x800C71E8u, 1u);   /* C181: the
                                                    * game over menu recomputes 0x80096F00 at entry; +0x2E4 set = no score */
}
/* C193 test aid CHI_C193_LOG=1: once per game frame, every pair of cars in use whose centres are within 1300 (touching or
 * about to): 'C193C f i j dvi dvj side' = each car's horizontal velocity change since the last frame and where j sits relative
 * to i's heading (0 front, 1 right, 2 rear, 3 left) - a contact event's sling = the biggest dv while the pair stays close */
static void c193_log(void) {
    static int on = -1; static int32_t pv[25][2]; static uint32_t lf = 0xFFFFFFFFu;
    if (on < 0) { const char* e = getenv("CHI_C193_LOG"); on = e && *e == '1'; }
    if (!on) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lf) return;
    int fresh = fc != lf + 1u;
    lf = fc;
    int32_t x[25], z[25], vx[25], vz[25], dv[25]; int use[25];
    for (int i = 0; i < 25; i++) {
        uint32_t car = 0x8009B0A4u + 0x18Cu * (uint32_t)i;
        x[i] = (int32_t)psx_mod_read_word(car + 0x18u); z[i] = (int32_t)psx_mod_read_word(car + 0x20u);
        vx[i] = (int32_t)psx_mod_read_word(car + 0x40u); vz[i] = (int32_t)psx_mod_read_word(car + 0x48u);
        use[i] = x[i] || z[i];
        dv[i] = fresh ? 0 : (int32_t)hypot((double)(vx[i] - pv[i][0]), (double)(vz[i] - pv[i][1]));
        pv[i][0] = vx[i]; pv[i][1] = vz[i];
    }
    for (int i = 0; i < 25; i++) for (int j = i + 1; j < 25; j++) {
        if (!use[i] || !use[j]) continue;
        double dx = (double)(x[j] - x[i]), dz = (double)(z[j] - z[i]);
        if (fabs(dx) > 1300 || fabs(dz) > 1300 || dx * dx + dz * dz > 1300.0 * 1300.0) continue;
        {   /* touching: the two corner quads (car +0x88 / 0x98 / 0xA8 / 0xB8 = P0 P1 P3 P2, the physics' points) overlap within 60
             * (separating-axis test on both quads' edge normals) */
            double q[2][4][2]; static const uint32_t off[4] = { 0x88u, 0x98u, 0xB8u, 0xA8u };   /* P0 P1 P2 P3 around */
            for (int c = 0; c < 2; c++) for (int k = 0; k < 4; k++) {
                uint32_t a = 0x8009B0A4u + 0x18Cu * (uint32_t)(c ? j : i) + off[k];
                q[c][k][0] = (double)(int32_t)psx_mod_read_word(a); q[c][k][1] = (double)(int32_t)psx_mod_read_word(a + 8u);
            }
            int sep = 0;
            for (int c = 0; c < 2 && !sep; c++) for (int k = 0; k < 4 && !sep; k++) {
                double ex = q[c][(k + 1) & 3][0] - q[c][k][0], ez = q[c][(k + 1) & 3][1] - q[c][k][1], L = hypot(ex, ez);
                if (L < 1) continue;
                double nx = -ez / L, nz = ex / L, mn[2] = { 1e18, 1e18 }, mx[2] = { -1e18, -1e18 };
                for (int cc = 0; cc < 2; cc++) for (int kk = 0; kk < 4; kk++) {
                    double p = q[cc][kk][0] * nx + q[cc][kk][1] * nz;
                    if (p < mn[cc]) mn[cc] = p;
                    if (p > mx[cc]) mx[cc] = p;
                }
                if (mn[0] > mx[1] + 60 || mn[1] > mx[0] + 60) sep = 1;
            }
            if (sep) continue;
        }
        uint32_t car = 0x8009B0A4u + 0x18Cu * (uint32_t)i;
        double fx = (int16_t)psx_mod_read_half(car + 8u), fz = (int16_t)psx_mod_read_half(car + 20u);
        double ang = atan2(dx, dz) - atan2(fx, fz);
        while (ang < -M_PI) ang += 2 * M_PI;
        while (ang >= M_PI) ang -= 2 * M_PI;
        int side = fabs(ang) < M_PI / 4 ? 0 : fabs(ang) > 3 * M_PI / 4 ? 2 : ang > 0 ? 1 : 3;
        fprintf(stdout, "driver.chicago: C193C f%u %d %d %d %d %d\n", (unsigned)fc, i, j, (int)dv[i], (int)dv[j], side);
    }
}
/* C197 test aid CHI_C197_LOG=1 (Infrastructure #18): once per game frame, every car in use. 'C197J f i d hs' = a car moved
 * more than 1200 horizontally in one frame (the post-physics speed cap allows 448, 896 with SUPER SPEED; > 20000 = a slot
 * respawned elsewhere, not counted; maxd only counts moves within 3 x speed / 4096 + 300 = flights); 'C197G f i y gy' = the car's centre more than 400 below the lowest of its 4 ground points
 * (car +0x8C.. = the surface StepOneCar found under the corners this frame; y grows upward); 'C197O f i x z' = off the map
 * (cell outside cells_across 0x80096A24 / cells_down 0x80096A28, half sizes 0x80097398 / 0x80097368). Every 300 frames
 * 'C197S f maxd maxhs maxup jumps ground off snaps'; 'C197Y f i dy y vy' = y changed by more than 3 x |vy| / 4096 + 300 in
 * one frame (a vertical snap: a surface lift or box push-out, not a flight). devtools/c197_events.py summarises a run. */
static void c197_log(void) {
    static int on = -1; static int32_t px[25], py[25], pz[25]; static uint8_t have[25]; static uint32_t lf = 0xFFFFFFFFu;
    static int32_t maxd, maxhs, maxup; static int nj, ng, no, ny;
    if (on < 0) { const char* e = getenv("CHI_C197_LOG"); on = e && *e == '1'; }
    if (!on) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lf) return;
    int fresh = fc != lf + 1u;
    lf = fc;
    int32_t hx = (int32_t)psx_mod_read_word(0x80097398u), hz = (int32_t)psx_mod_read_word(0x80097368u);
    int32_t ca = (int32_t)psx_mod_read_word(0x80096A24u), cd = (int32_t)psx_mod_read_word(0x80096A28u);
    for (int i = 0; i < 25; i++) {
        uint32_t car = 0x8009B0A4u + 0x18Cu * (uint32_t)i;
        int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), y = (int32_t)psx_mod_read_word(car + 0x1Cu), z = (int32_t)psx_mod_read_word(car + 0x20u);
        if (!x && !z) { have[i] = 0; continue; }
        int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vy = (int32_t)psx_mod_read_word(car + 0x44u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
        int32_t hs = (int32_t)hypot((double)vx, (double)vz);
        if (hs > maxhs) maxhs = hs;
        if (-vy > maxup) maxup = -vy;
        if (have[i] && !fresh) {
            int32_t d = (int32_t)hypot((double)(x - px[i]), (double)(z - pz[i]));
            if (d <= 3 * (hs >> 12) + 300 && d > maxd) maxd = d;          /* a flight (not a placement / respawn) */
            if (d > 1200 && d <= 20000) { nj++; fprintf(stdout, "driver.chicago: C197J f%u %d %d %d\n", (unsigned)fc, i, (int)d, (int)hs); }
        }
        if (have[i] && !fresh) {   /* a vertical snap: y changed far beyond its own vertical speed in one frame (a surface
                                    * lift / box push-out, not a flight) */
            int32_t dy = y - py[i], lim = 3 * (abs(vy) >> 12) + 300;
            if ((dy > lim || -dy > lim) && abs(dy) <= 20000) { ny++; fprintf(stdout, "driver.chicago: C197Y f%u %d %d %d %d\n", (unsigned)fc, i, (int)dy, (int)y, (int)vy); }
        }
        int32_t pyl = have[i] ? py[i] : y;
        px[i] = x; pz[i] = z; py[i] = y; have[i] = 1;
        int32_t gy = 0x7FFFFFFF;
        for (uint32_t k = 0; k < 4u; k++) { int32_t g = (int32_t)psx_mod_read_word(car + 0x8Cu + 0x10u * k); if (g < gy) gy = g; }
        if (y < gy - 400) {   /* + last frame's y, vy, the car's first word and its AI record's state byte (diagnosis) */
            ng++;
            fprintf(stdout, "driver.chicago: C197G f%u %d %d %d %d %d %08X %u\n", (unsigned)fc, i, (int)y, (int)gy, (int)pyl, (int)vy,
                    (unsigned)psx_mod_read_word(car), i ? (unsigned)psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)(i - 1) + 1u) : 0u);
        }
        if (ca > 0 && cd > 0) {
            int32_t cx = (x + hx - 1500) / 3000, cz = (z + hz - 1500) / 3000;
            if (x + hx - 1500 < 0 || z + hz - 1500 < 0 || cx >= ca || cz >= cd) {
                no++; fprintf(stdout, "driver.chicago: C197O f%u %d %d %d\n", (unsigned)fc, i, (int)x, (int)z);
            }
        }
    }
    if (fc % 300u == 0u) {
        fprintf(stdout, "driver.chicago: C197S f%u %d %d %d %d %d %d %d\n", (unsigned)fc, (int)maxd, (int)maxhs, (int)maxup, nj, ng, no, ny);
        maxd = maxhs = maxup = 0; nj = ng = no = ny = 0;
    }
}
/* C278 test aid (Infrastructure #84 09.11., runner c278_angles; test copies only: env CHI_C278_TEST = a file path, unset =
 * off): the file holds "seq car dist off phi speed"; once per new seq, at a game frame (post-physics), traffic car `car`
 * (1..22, its record parked like C204's left car: state 1, road -1) is put at rest `dist` ahead of the player and `off` to
 * its side, heading = the player's + phi (degrees), and the player gets `speed` straight ahead (spin 0): the same contact
 * geometry every time, exact to the frame. Log 'C278T f.. car k at (x, z) heading h, player speed v'. Host-only test aid. */
static void c278_test_frame(void) {
    static int on = -1, last = -1;
    static char path[512];
    if (on < 0) { const char* e = getenv("CHI_C278_TEST"); on = e && *e; if (on) snprintf(path, sizeof path, "%s", e); }
    if (!on || !psx_mod_game_started()) return;
    static int run_k, run_n, run_first, run_seq; static double run_tmax, run_dv;   /* the trial's summary over 45 frames */
    static double run_pv[2];
    if (run_n > 0) {
        const uint32_t P = 0x8009B0A4u, T = P + 0x18Cu * (uint32_t)run_k;
        double dd = hypot((double)((int32_t)psx_mod_read_word(T + 0x18u) - (int32_t)psx_mod_read_word(P + 0x18u)),
                          (double)((int32_t)psx_mod_read_word(T + 0x20u) - (int32_t)psx_mod_read_word(P + 0x20u)));
        if (!run_first && dd > 1300.0) {                    /* not reached yet: the target held at rest (Driver 2 cities' C129 */
            for (uint32_t i = 0; i < 6u; i++) psx_mod_write_word(T + 0x40u + 4u * i, 0u);   /* cars keep their drive) */
            psx_mod_write_word(T + 0xF0u, 0u); psx_mod_write_word(T + 0xF4u, 0u);
        }
        double tv = hypot((double)(int32_t)psx_mod_read_word(T + 0x40u), (double)(int32_t)psx_mod_read_word(T + 0x48u));
        double px = (double)(int32_t)psx_mod_read_word(P + 0x40u), pz = (double)(int32_t)psx_mod_read_word(P + 0x48u);
        double dv = hypot(px - run_pv[0], pz - run_pv[1]);
        run_pv[0] = px; run_pv[1] = pz;
        if (tv > run_tmax) run_tmax = tv;
        if (dv > run_dv) run_dv = dv;
        if (!run_first && tv > 4096.0) run_first = 46 - run_n;
        if (--run_n == 0)
            fprintf(stdout, "driver.chicago: C278R %d target top %d player dv %d first %d\n", run_seq, (int)run_tmax, (int)run_dv, run_first);
    }
    FILE* f = fopen(path, "r");
    if (!f) return;
    int seq, k, dist, off, phi, spd;
    int n = fscanf(f, "%d %d %d %d %d %d", &seq, &k, &dist, &off, &phi, &spd);
    fclose(f);
    if (n != 6 || seq == last || k < 1 || k > 22) return;
    last = seq;
    run_k = k; run_n = 45; run_first = 0; run_seq = seq; run_tmax = 0; run_dv = 0;
    const uint32_t P = 0x8009B0A4u, T = P + 0x18Cu * (uint32_t)k, R = 0x80098950u + 0x50u * (uint32_t)(k - 1);
    double fx = (int16_t)psx_mod_read_half(P + 8u) / 4096.0, fz = (int16_t)psx_mod_read_half(P + 20u) / 4096.0;
    double h = atan2(fx, fz), a = h + phi * 3.14159265358979 / 180.0;
    int32_t px = (int32_t)psx_mod_read_word(P + 0x18u), py = (int32_t)psx_mod_read_word(P + 0x1Cu), pz = (int32_t)psx_mod_read_word(P + 0x20u);
    int32_t tx = px + (int32_t)lround(fx * dist + fz * off), tz = pz + (int32_t)lround(fz * dist - fx * off);
    psx_mod_write_byte(R + 1u, 1u); psx_mod_write_byte(R + 0xBu, 0xFFu); psx_mod_write_word(R + 0x28u, 0xFFFFFFFFu);
    int16_t c = (int16_t)lround(4096.0 * cos(a)), sn = (int16_t)lround(4096.0 * sin(a));
    int16_t m[9] = { c, 0, sn, 0, 4096, 0, (int16_t)-sn, 0, c };
    for (int i = 0; i < 9; i++) psx_mod_write_half(T + 4u + 2u * (uint32_t)i, (uint16_t)m[i]);
    int32_t w[16] = { tx, py, tz, tx * 16, py * 16, tz * 16, 0, (int32_t)lround(4096.0 * sin(a / 2.0)), 0,
                      (int32_t)lround(4096.0 * cos(a / 2.0)), 0, 0, 0, 0, 0, 0 };
    for (int i = 0; i < 16; i++) psx_mod_write_word(T + 0x18u + 4u * (uint32_t)i, (uint32_t)w[i]);
    psx_mod_write_word(T + 0xF0u, 0u); psx_mod_write_word(T + 0xF4u, 0u); psx_mod_write_word(T + 0xFCu, 1u);
    psx_mod_write_word(P + 0x40u, (uint32_t)(int32_t)lround(fx * spd)); psx_mod_write_word(P + 0x44u, 0u);
    psx_mod_write_word(P + 0x48u, (uint32_t)(int32_t)lround(fz * spd));
    for (uint32_t i = 0; i < 3u; i++) psx_mod_write_word(P + 0x4Cu + 4u * i, 0u);
    run_pv[0] = (double)(int32_t)lround(fx * spd); run_pv[1] = (double)(int32_t)lround(fz * spd);
    fprintf(stdout, "driver.chicago: C278T f%u car %d at (%d, %d) heading %d, player (%d, %d) heading %d speed %d\n",
            (unsigned)psx_mod_read_word(0x800970D8u), k, (int)tx, (int)tz, (int)lround(a * 2048.0 / 3.14159265358979) & 4095,
            (int)px, (int)pz, (int)lround(h * 2048.0 / 3.14159265358979) & 4095, spd);
    fflush(stdout);
}
static void c180_post_physics(void) {
    c278_test_frame();
    c193_log();
    c197_log();
    if (!psx_mod_read_word(C180_PPM)) return;
    static int vy = -1, w, v;
    if (vy < 0) { vy = c180_env("CHI_C180_VY", 0x100000); w = c180_env("CHI_C180_W", 0x600000); v = c180_env("CHI_C180_V", 0x1C0000); }
    uint32_t spd2 = psx_mod_read_word(0x800933CCu) & 3u;   /* #191: bits 2-5 = other cheats */
    int vmax = spd2 == 2u ? 4 * v : spd2 ? 2 * v : v;               /* SUPER SPEED doubles the top speed, C252 ULTRA SPEED x 4 */
    int wmax = w;
    if (psx_mod_read_word(C180_PPM) & 0x20u) { vmax *= 2; wmax = 2 * w; }   /* C252 PING PONG ULTRA: 2 x the sling, 2 x the caps */
    /* safety net (CHI_C180_NET=1, default off: it cannot tell a fall through the road from a car pushed into the sea or an
     * SF hill jump landing lower): a car more than 2500 below where it last drove level goes back there, at rest */
    static int32_t good[25][3]; static uint8_t have[25]; static int net = -1;
    if (net < 0) net = c180_env("CHI_C180_NET", 0);
    for (uint32_t i = 0; i < 25u; i++) {
        uint32_t car = 0x8009B0A4u + 0x18Cu * i;
        if (!psx_mod_read_word(car + 0x18u) && !psx_mod_read_word(car + 0x20u)) { have[i] = 0; continue; }
        int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vyv = (int32_t)psx_mod_read_word(car + 0x44u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
        if (net) {
            int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), y = (int32_t)psx_mod_read_word(car + 0x1Cu), z = (int32_t)psx_mod_read_word(car + 0x20u);
            if (have[i] && (abs(x - good[i][0]) > 6000 || abs(z - good[i][2]) > 6000) && y - good[i][1] <= 2500) have[i] = 0;
            if (have[i] && y - good[i][1] > 2500) {
                for (uint32_t a = 0; a < 3u; a++) {
                    psx_mod_write_word(car + 0x18u + 4u * a, (uint32_t)good[i][a]);
                    psx_mod_write_word(car + 0x24u + 4u * a, (uint32_t)(good[i][a] << 4));
                    psx_mod_write_word(car + 0x40u + 4u * a, 0u); psx_mod_write_word(car + 0x4Cu + 4u * a, 0u);
                }
                psx_mod_write_word(car + 0x1Cu, (uint32_t)(good[i][1] - 60));
                psx_mod_write_word(car + 0x28u, (uint32_t)((good[i][1] - 60) << 4));
                fprintf(stdout, "driver.chicago: C180 car %u fell through (y %d, ground %d): put back\n", i, (int)y, (int)good[i][1]);
                continue;
            }
            double hsp = sqrt((double)vx * vx + (double)vz * vz);   /* on the ground: little vertical speed, or a slope */
            if ((vyv > -0x8000 && vyv < 0x8000) || fabs((double)vyv) * 3.0 < hsp) { good[i][0] = x; good[i][1] = y; good[i][2] = z; have[i] = 1; }
        }
        if (vyv < -vy) psx_mod_write_word(car + 0x44u, (uint32_t)-vy);  /* upward (y is negative up) */
        double hs = sqrt((double)vx * vx + (double)vz * vz);
        if (hs > vmax) {
            double k = vmax / hs;
            psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)(vx * k)); psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)(vz * k));
        }
        for (uint32_t a = 0; a < 3u; a++) {
            int32_t m = (int32_t)psx_mod_read_word(car + 0x4Cu + 4u * a);
            if (m > wmax) psx_mod_write_word(car + 0x4Cu + 4u * a, (uint32_t)wmax);
            else if (m < -wmax) psx_mod_write_word(car + 0x4Cu + 4u * a, (uint32_t)-wmax);
        }
    }
}
/* C129 phase 3 (Infrastructure #10 02.11., NOTES "C129 phase 3 design"): Driver 2's own civ controller drives Driver 1's
 * physics. Each game frame (post-physics hook = before the next physics step) every car is mirrored into the core in Driver 2
 * units (D2 = (D1 - offset) / 1.32; wheel speed car +0x104 / 1.32; car-car box: CBXT / PBX / PBZ / Driver 1's 186 x 520,
 * / 1.32), a car Driver 1 spawns (record 0 -> state 1 / 2, not the cop model 1) gets Driver 2's PingIn placement (cookie ring
 * round the player, lane / parking, spacing) and is moved there at rest (record state 10 = Driver 1's AI off, exe c129), then
 * Driver 2's CivControl (steer to the node path, CivAccel with stop / yield / car-ahead rules, unparking) writes the wheel
 * angle +0xF4 and thrust +0xF0 (x CHI_C129_THR % = 132: the same acceleration in Driver 2 units). Over 24000 D2 units from
 * the player = Driver 2's ping-out: the slot pings in again. Rewind / savestate: a state-10 car without core state gets
 * InitCivState at its spot (or goes back to Driver 1 as parked). CameraCnt = the guest frame counter (replays). Cops,
 * Nightmare pursuers and the player rules stay Driver 1's. CHI_C129=1 (D2 cities in CHI_C129_CITIES, default '0123' = all four
 * since 'd2 cities 23', '2' = Las Vegas only as in 22;
 * digits = D2 city ids), CHI_C129=kin = the phase 2 kinematic follow, CHI_C129=0 = off (default on since 'd2 cities 22').
 * Host-only (M8: the mipsel build of the same core). */
extern void c129_begin_frame(int camcnt);
extern void c129_tanner(int x, int y, int z, int dir);       /* C204 (g)/(i) */
int chi_c204_tanner_traffic(int32_t* x, int32_t* y, int32_t* z, int32_t* dir);   /* c204_plugin.c */
extern void c129_mirror(int i, int type, const int* pos, int dir, int wheel_speed, const short* m, int boxx, int boxz, int model, int damage);
extern void c129_rules(int ns, int we);
extern void c129_light_stats(unsigned* red, unsigned* amber, unsigned* green);
extern int c129_control(int i, int* steer, int* thrust, int* brake, int* ctrl, int* thr, int* horn, int* ind);
extern int c129_pingin(int i, int bx, int by, int bz, int boxx, int boxz, int* pos, int* dir, int* parked, int* road, int* lane);
extern int c129_resync(int i, const int* pos, int dir);
extern void c129_release(int i);
extern int c129_state(int i, int* ctrl, int* thr, int* road, int* lane, int* maxspd);
extern void c129_set_confused(int i);                    /* C507U (#199) */
extern int c129_lane_at(int x, int z, int* road, int* lane);   /* C284 test aid */
extern int c129_dbg(int i, int* coll, int* pause, int* wa);
extern int c129_pend_make(int bx, int by, int bz, int boxx, int boxz, int frame, int* pos, int* dir);
extern int c129_pend_take(int i, int x, int z, int maxd, int* pos, int* dir, int* parked, int* road, int* lane);
extern void c129_pend_expire(int frame);
extern void c129_level_reset(void);
extern void c129_set_frame(int camcnt);
extern int c129_random2(int camcnt);
static uint8_t s_c3_mode[22], s_c3_pend[22];       /* 0 Driver 1's, 1 waiting for a ping-in, 2 driven here, 3 left to Driver 1 */
static uint8_t s_c3_last[22];
static uint32_t s_c3_hornf[22];                     /* the game frame (| 1) Driver 2 last wanted car i's horn (c129_horn_req) */                       /* the record state the last phase-3 frame saw (0 -> 1 / 2 = a new spawn) */
static uint32_t s_c3_fc = 0xFFFFFFFFu, s_c3_pings, s_c3_repings, s_c3_resyncs, s_c3_gaveup, s_c3_frames, s_c3_fed, s_c3_adopted;
static int s_c3_city = -1;                         /* the city phase 3 runs in (-1: none) */
static uint32_t s_c261_cops, s_c261_readopt;        /* C261: cops pinged in on Driver 2's lanes, Driver 1 traffic re-adopted */
static uint32_t s_c3_seen = 0xFFFFFFFFu;            /* the last game frame any phase-3 hook saw */
static int s_c3_cam;                                /* phase-3 frames since the level (re)start = Driver 2's CameraCnt */
/* a level (re)start, replay start or rewind = the game frame went back: Driver 2's per-level state restarts (state-10 cars
 * re-sync from their spots); checked by the spawn picker hook (the dispatcher runs first in a frame) and the control hook */
static int c3_dlog(void) { static int dl = -1; if (dl < 0) { const char* e = getenv("CHI_C129_DLOG"); dl = e && *e == '1'; } return dl; }
static uint32_t s507u_f[23]; static int32_t s507u_x[23], s507u_z[23]; static uint8_t s507u_wasp[23];   /* C507U (#199): unpark frame (0 = none) + spot per car */
static void c3_restart_check(uint32_t fc) {
    if (c3_dlog() && s_c3_seen != 0xFFFFFFFFu && fc < s_c3_seen)
        fprintf(stdout, "driver.chicago: C129DR restart fc %u seen %u cam %d\n", (unsigned)fc, (unsigned)s_c3_seen, s_c3_cam);
    if (s_c3_seen != 0xFFFFFFFFu && fc < s_c3_seen) {
        c129_level_reset();
        memset(s_c3_mode, 0, sizeof s_c3_mode);
        memset(s_c3_last, 0, sizeof s_c3_last);
        memset(s507u_f, 0, sizeof s507u_f); memset(s507u_wasp, 0, sizeof s507u_wasp);   /* C507U (#199) */
        s_c3_cam = 0;
    }
    s_c3_seen = fc;
}
static int c309_running(void);                       /* C309 (#103): a Driver 2 attract demo (puppets) runs */
static int c621_civ_live(void);                    /* C621 (#197 SHARED EDIT, chicago/c309/c309_demo.c): C129 drives only the demo car */
static int c621_civ_car(void);
static int c649_traffic_live(void);                /* C649 (#212 SHARED EDIT, chicago/c309/c309_demo.c, CHI_C649_TRAFFIC): the demo's traffic = C129 after the takeover */
static int c665_live(void);                        /* C665 (#226 SHARED EDIT, chicago/c309/c665_demo.c, CHI_C665): the rebuilt demo's traffic = C129 from frame 1 */
static int c837_live(void);                        /* C837 (#355 SHARED EDIT, chicago/c309/c837_demo.c, CHI_C837): the demo's traffic = Driver 2's recording */
static int c129_mode(void) {                       /* 0 off, 1 phase 3, 2 kinematic */
    static int m = -1;
    if (c309_running()) return (c621_civ_live() || (c665_live() && !c837_live())) ? 1 : 0;   /* C309: the demo's traffic = the recorded puppets; C621 (#197, CHI_C621_CIV): the demo car only; C665 (#226): Driver 2's civ traffic */
    if (m < 0) { const char* e = getenv("CHI_C129"); m = e && *e == '0' ? 0 : (e && *e == 'k' ? 2 : 1); }   /* default on (d2 cities 22) */
    return m;
}
/* C860 (Infrastructure #369 12.12., CHI_C860=1, runtime, default OFF): Driver 2's civ traffic (C129 phase 3 + C261 cops) on the
 * Driver 2 MP maps too. The MP sets are asset ids 4..8 (#353), so c129_city_on(s_assets_city) never matched CHI_C129_CITIES '0123':
 * the MP maps ran Driver 1's own traffic AI on the converter's axis road map (records state 2 / 3: cars cutting corners through
 * junction boxes, standing across lanes, on pavements; user snapshot 20261212-151354). On: the set's parent city decides
 * (d2_parent), the set's own road blob / surface load (assets/<city>_mp/c129_roads.bin, d2_surface.bin = the MP level's Driver 2
 * roads), the reload still keys on the set. Beyond Driver 2 (as #349's traffic): Driver 2 runs civ cars only in 1-player free roam. */
static int c860_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C860"); on = e && *e == '1'; }
    return on;
}
static int c129_city_on(int city) {
    static char list[16] = { 0 };
    if (!list[0]) { const char* e = getenv("CHI_C129_CITIES"); snprintf(list, sizeof list, "%s", e && *e ? e : "0123"); }   /* all D2 cities ('d2 cities 23') */
    return city >= 0 && city < 10 && strchr(list, '0' + city) != NULL;
}
static int32_t c3_d2(int32_t v, int axis) { return (int32_t)lround((v - s_c129_off[axis]) / 1.32); }
static int32_t c3_d1(int32_t v, int axis) { return (int32_t)lround(v * 1.32) + s_c129_off[axis]; }
/* C400 (#125, CHI_C400, runtime getenv, default ON since #125's window 13.11. (build-wip); =0 off): C129 sees the special car
 * (model 5) with its real box + its steer scaled by its length */
static int c400_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C400"); on = !(e && *e == '0'); }
    return on;
}
/* the car-car box half sizes (D1 units) Driver 1 uses for car c (model byte car +2) */
static void c3_box(uint32_t c, uint32_t car, int32_t* bx, int32_t* bz) {
    *bx = 186; *bz = 520;
    if (c == 0u || c == 24u) {                        /* the player's car (24: C204's own parked car, model 0) */
        int32_t ox, oz, ore;                          /* C221: car 24 = the own car's box also while a taken car sets PBX */
        if (c == 24u && chi_c204_left_own_box(&ox, &oz, &ore)) { *bx = ox; *bz = oz; return; }
        int32_t px = (int32_t)psx_mod_read_word(0x80093384u), pz = (int32_t)psx_mod_read_word(0x80093388u);
        if (px > 0 && pz > 0) { *bx = px; *bz = pz; }
        return;
    }
    uint32_t model = psx_mod_read_byte(car + 2u);
    if (model >= 1u && model <= 4u) {
        int16_t hx = (int16_t)psx_mod_read_half(CBXT + 8u * model), hz = (int16_t)psx_mod_read_half(CBXT + 8u * model + 2u);
        if (hx > 0 && hz > 0) { *bx = hx; *bz = hz; }
    }
}
/* C400 (#125): the special (model 5, M33's limo) had c3_box's default 186 / 520 in C129's car list, ~half the limo's real length,
 * so Driver 2's SetUpCivCollFlags / CheckChangeLanes / CivSteerAngle (civ_ai.c: every car's own car_cos->colBox) braked too late
 * for it and let other cars drive into it: the limo hit the car waiting at the light on its first turn and was shoved / ground
 * while it stood after the pull-over (wrecked, mission failed). C129 now gets its real box SPBX / SPBZ (as chi_c210_car_box).
 * Only C129's mirror: c3_box's other users (U2 contact / chase-hit test, lead colBox fallback, C353, bombs) keep 186 / 520. */
static void c400_box(uint32_t c, uint32_t car, int32_t* bx, int32_t* bz) {
    c3_box(c, car, bx, bz);
    if (!c400_on() || c == 0u || c == 24u || psx_mod_read_byte(car + 2u) != 5u) return;
    int32_t w = (int32_t)psx_mod_read_word(0x800933ACu), l = (int32_t)(psx_mod_read_word(0x800933B0u) & 0xFFFFu);
    if (w > 40 && w < 600 && l > 100 && l < 2000) { *bx = w; *bz = l; }
    static int logged;
    if (!logged && getenv("CHI_C129_LOGCAR")) { logged = 1; fprintf(stdout, "driver.chicago: C400 special car %u box %d / %d (SPBX / SPBZ %d / %d)\n", c, *bx, *bz, w, l); }
}
/* C210 audit (Infrastructure #33 06.11.; for C204 Tanner, c204_plugin.c): the car-car box half width / length the engine uses
 * for car index `car` (model byte car +2): model 0 (the player, and C204's parked own car 24) = PBX / PBZ (a pack's CBOX,
 * C210-scaled for a twin), models 1-4 = CBXT (Driver 2 cities), 5 = the special's SPBX / SPBZ; zero words = Driver 1's
 * 186 / 520. Returns 0 (caller keeps Driver 1's constants) when the package has no C210 or CHI_C210=0: the door zone, exit
 * spot and Tanner-vs-car box then stay as before. Host-only read of guest words (M8: the same words in the guest drawer). */
int chi_c210_car_box(int car, int32_t* half_w, int32_t* half_l) {
    if (!chi_c210_on() || car < 0 || car > 25) return 0;
    uint32_t a = C129_CARS + 0x18Cu * (uint32_t)car, m = psx_mod_read_byte(a + 2u);
    int32_t w = 0, l = 0;
    if (car == 0 || m == 0u) { w = (int32_t)psx_mod_read_word(0x80093384u); l = (int32_t)psx_mod_read_word(0x80093388u); }
    else if (m <= 4u) { w = (int16_t)psx_mod_read_half(CBXT + 8u * m); l = (int16_t)psx_mod_read_half(CBXT + 8u * m + 2u); }
    else if (m == 5u) { w = (int32_t)psx_mod_read_word(0x800933ACu); l = (int32_t)(psx_mod_read_word(0x800933B0u) & 0xFFFFu); }
    *half_w = w > 40 && w < 600 ? w : 186;
    *half_l = l > 100 && l < 2000 ? l : 520;
    return 1;
}
static void c3_mirror_as(uint32_t c, uint32_t dst, int type);
/* C576 (Infrastructure #192, 20.11., user probe 55: 'cars at outward intersections sometimes take very long to turn'): Driver 2's
 * CivAccelTrafficRules (civ_ai.c, THRUST_YIELD) lets a turning car wait while any car with thrustState != STOP stands up to 2048 ahead
 * in a band of colBox.vx x 60 across; Driver 2 holds parked / empty cars as CIV_AI THRUST_STOP (skipped), our obstacle mirrors (Driver 1
 * parked records, the own parked car, a left taken car) had THRUST_ACCELERATE -> the turning car waited until that car pinged out.
 * CHI_C576 (runtime, default OFF; =1 on): such a mirror is THRUST_STOP + CTRL_PARKED (c129_mirror_parked). Host-only like C129. */
extern void c129_mirror_parked(int i, int parked);
extern int c129_yield_obst(int i);
extern void c129_set_c576(int gain, int minv);
extern void c129_set_c782(int on);                       /* C782 (#302) */
extern void c129_set_parked(int i);                      /* C782 (#302) */
extern int c129_dbg_node(int i, int* velratio);
static int c576_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C576"); v = e && *e == '1'; }
    return v;
}
static void c3_mirror(uint32_t c, int type) { c3_mirror_as(c, c, type); }
/* C204 (u) (Infrastructure #43; CHI_C204_PARKMIRROR=1, runtime getenv, default on since C262, =0 off): the player's own car parked / empty in
 * car 24 (Tanner out of it, or driving another car) was not in C129's car list (it mirrors cars 0..22 only), so Driver
 * 2-driven traffic in the Driver 2 cities drove into it instead of braking / steering round it (Driver 2 SetUpCivCollFlags
 * tests every car in car_data, the player's empty car included). Mirrored as an obstacle into C129 slot 23 (Driver 1's
 * mission car slot, used only while its record 22 is free = Take a Ride), like a left taken car. Host-only (C129 is). */
int chi_c204_own_parked(void);
static void c3_mirror_own_parked(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C204_PARKMIRROR"); on = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    if (!on) return;
    static int was;
    int now = chi_c204_own_parked() && psx_mod_read_byte(C129_REC + 0x50u * 22u + 1u) == 0u;
    if (now) c3_mirror_as(24u, 23u, 3);
    else if (was) c3_mirror_as(24u, 23u, 0);
    was = now;
}
static void c3_mirror_as(uint32_t c, uint32_t dst, int type) {
    uint32_t car = C129_CARS + c * 0x18Cu;
    if (!type) { c129_mirror((int)dst, 0, NULL, 0, 0, NULL, 0, 0, 0, 0); return; }
    int pos[3] = { c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), (int)lround((int32_t)psx_mod_read_word(car + 0x1Cu) / 1.32),
                   c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1) };
    short m[9];
    for (uint32_t k = 0; k < 9u; k++) m[k] = (short)psx_mod_read_half(car + 4u + 2u * k);
    int32_t bx, bz;
    c400_box(c, car, &bx, &bz);
    c129_mirror((int)dst, type, pos, (int)(psx_mod_read_word(car + 0xF8u) & 4095u),
                (int)lround((int32_t)psx_mod_read_word(car + 0x104u) / 1.32), m, (int)lround(bx / 1.32), (int)lround(bz / 1.32),
                (int)psx_mod_read_byte(car + 2u), (int)psx_mod_read_half(car + 0x17Cu));
    if (type == 3 && c576_on()) {                          /* C576 (#192): a parked / empty obstacle = Driver 2's THRUST_STOP car */
        int parked = c == 24u || (c >= 1u && c <= 22u && psx_mod_read_byte(C129_REC + 0x50u * (c - 1u) + 1u) == 1u) || chi_c204_left_car() == (int)c;
        c129_mirror_parked((int)dst, parked);
    }
}
/* Driver 2's ground height (y down, D2 units) at a D2 point near the query level vy, or INT32_MIN */
static int32_t c3_ground(int32_t x, int32_t z, int32_t vy) {
    if (!s_d2sf) d2sf_load();
    if (!s_d2sf) return INT32_MIN;
    const uint8_t* pl = d2sf_cell(x, z, vy);
    return pl ? d2sf_height(pl, x, z) : INT32_MIN;
}
/* InitCarPhysics-like move of a Driver 1 car to (x, z) D1 heading dir, at rest; y follows Driver 2's ground difference */
/* C208 (user 'd2 cities 39': traffic arrives already wrecked, few colours; Infrastructure #29 06.11.). Driver 2's CheckPingOut
 * removes a civ car beyond 24000 units (PingOutCar) and PingInCivCar makes a NEW one (InitCar: no damage; model from
 * modelRandomList[Random2 & 15], palette Random2 % 5). Phase 3 re-pinged the same car instead (teleport: damage, dents,
 * model and paint kept), and every phase-3 spawn is Driver 1's 'parked' branch of FUN_800154A8, which takes the model
 * (SPAWN[frame_counter & 15]) and the paint (PALT[frame_counter & 15]) from the same frame counter -> one fixed paint per
 * model. Now: ping-out = Driver 1's own despawn FUN_80017C50 (the picker then spawns a fresh car at a PingIn point, Driver 1's
 * spawn resets damage / dents through FUN_8003EB0C), and the picker hook sets SPAWN / PALT to ONE random pick for the fed
 * spawn (model index r & 15 over the car set's D2 list, paint r % 5 = Driver 2's base + 4 variants), restored right after.
 * Driver 1 cities untouched (C129 runs in D2 cities only). CHI_C208=0 = the old behaviour. Host-only (M8: the same two
 * steps in the PS1 overlay: a despawn call and two table writes around the picker's candidate). */
static int c208_on(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C208"); en = !(e && *e == '0'); }
    return en;
}
static int c208_pingout(uint32_t i) {               /* Driver 1's FUN_80017C50 for traffic record i; 0 = left alone */
    uint32_t rec = C129_REC + 0x50u * i, n = psx_mod_read_word(0x80096FC4u);
    if (psx_mod_read_byte(rec + 5u) != 0u || n == 0u || n > 24u) return 0;   /* a cop / chaser slot, or no sane free stack */
    if (psx_mod_read_byte(rec + 1u) != 0u && psx_mod_read_word(0x8009677Cu) != 0u) {
        psx_mod_write_word(0x80096FD0u, psx_mod_read_word(0x800970D8u));
        psx_mod_write_word(0x80096FF0u, i);
    }
    psx_mod_write_byte(rec + 1u, 0u); psx_mod_write_byte(rec + 8u, 0u);
    psx_mod_write_word(0x80096FC4u, n - 1u);
    psx_mod_write_byte(0x80099AF0u + n - 1u, (uint8_t)i);
    return 1;
}
static uint8_t s_c208_tab[32]; static int s_c208_set;   /* SPAWN + PALT as they were before a fed spawn's pick */
static uint32_t s_c208_fc;                               /* the game frame of that pick */
/* C211 #40 (CHI_C211=1, the replay-fix switch): cause 2 of C211 = this pick sits in SPAWN / PALT from the picker hook to the
 * spawn's reads (0x80015E84 / 0x80015ED8, same picker call), and the vblank writers (glow_offsets_vblank: PALT loop +
 * spawn_table_write) healed the tables whenever a vblank fell in between: live and replay vblanks fall at other points of a
 * game frame, so the same fed spawn got the pick in one run and Driver 1's frame-counter entry in the other (c190 Chicago:
 * f1528 live model 3 paint 2 = the pick, replay model 4 paint 4 = SPAWN / PALT[1528 & 15]). Now the vblank writers wait while
 * a pick is pending (the next picker call or the C129 frame restores the tables at a fixed guest point). */
static int c211_spawn_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C211"); on = !(e && *e == '0'); }   /* default ON since #40 (c190 exact; =0 off) */
    return on;
}
static int c208_pending(void) {
    if (!s_c208_set || !c211_spawn_on()) return 0;
    uint32_t d = psx_mod_read_word(0x800970D8u) - s_c208_fc;
    return d <= 1u;                                      /* a pick older than a frame is stale (level end / replay start) */
}
static void c208_restore(void) {
    if (!s_c208_set) return;
    if (c211_spawn_on() && psx_mod_read_word(0x800970D8u) - s_c208_fc > 1u) { s_c208_set = 0; return; }   /* stale: the vblank
                                                             * writers rebuild the tables (no old level's bytes into a new one) */
    for (uint32_t k = 0; k < 32u; k++) psx_mod_write_byte((k < 16u ? 0x800932B8u : 0x800932ECu - 16u) + k, s_c208_tab[k]);
    s_c208_set = 0;
}
static void c208_pick(int x, int z) {               /* the fed spawn's model + paint: hash of the frame and the PingIn point */
    if (!c208_on() || psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;   /* exe + mod plan in RAM (PCAVE) */
    c208_restore();
    uint32_t h = psx_mod_read_word(0x800970D8u) * 2654435761u ^ (uint32_t)x * 2246822519u ^ (uint32_t)z * 3266489917u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    /* C211 #40 (CHI_C211=1): Driver 2's own draw (civ_ai.c PingInCivCar: model = modelRandomList[Random2(0) & 15], palette =
     * Random2(0) % 5; convert.c Random2 = RAND((CameraCnt - frameStart)^2) >> 8 & 0xFFFF, CameraCnt = the phase-3 frame of this
     * level / replay = the guest frame) instead of the hash: the same frame's value as the PingIn point just placed */
    if (c211_spawn_on()) { h = (uint32_t)c129_random2(s_c3_cam); h = (h & 15u) | ((h % 5u) << 8); }
    for (uint32_t k = 0; k < 32u; k++) s_c208_tab[k] = psx_mod_read_byte((k < 16u ? 0x800932B8u : 0x800932ECu - 16u) + k);
    s_c208_set = 1; s_c208_fc = psx_mod_read_word(0x800970D8u);
    uint8_t m = s_c208_tab[h & 15u], p = (uint8_t)(1u + (h >> 8) % 5u);
    for (uint32_t k = 0; k < 16u; k++) { psx_mod_write_byte(0x800932B8u + k, m); psx_mod_write_byte(0x800932ECu + k, p); }
}
/* C261: a fed cop's model + paint = the police model 1, palette 1 (Driver 1's cops: FUN_800154A8 after FUN_80063B74) */
static int c261_cop_pick(void) {
    if (psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return 0;   /* the C208 spawn tables (PCAVE) are needed */
    c208_restore();
    for (uint32_t k = 0; k < 32u; k++) s_c208_tab[k] = psx_mod_read_byte((k < 16u ? 0x800932B8u : 0x800932ECu - 16u) + k);
    s_c208_set = 1; s_c208_fc = psx_mod_read_word(0x800970D8u);
    for (uint32_t k = 0; k < 16u; k++) { psx_mod_write_byte(0x800932B8u + k, 1u); psx_mod_write_byte(0x800932ECu + k, 1u); }
    return 1;
}
/* C261: Driver 1's cop conversion FUN_80063B74 (+ FUN_8001548C) for a car spawned at a fed cop point: the first free cop slot
 * of 4 (base = SLOT0 0x800933D4 when the C88 slot patch moved them, else 0x800C4E38; free = +0x78C 0), cleared, +0x78C 1,
 * +0x790 0, +0x794 1, +0x40 0, +0x7A4 car; record +5 = slot + 1; 0x80096FC8 = 0, cops 0x80097764 + 1; then FUN_800154A8's
 * side: the felony's cop request 0x80096FF4 = 0, last cop 0x80096FC0 = car, model / palette 1. 0 = no free slot. */
static int c261_make_cop(uint32_t rec, uint32_t car) {
    uint32_t base = psx_mod_read_word(0x800933D4u);
    if (!base) base = 0x800C4E38u;
    uint32_t k = 0;
    while (k < 4u && psx_mod_read_word(base + k * 0x7A8u + 0x78Cu)) k++;
    if (k >= 4u) return 0;
    uint32_t sl = base + k * 0x7A8u;
    for (uint32_t o = 0; o < 0x7A8u; o += 4u) psx_mod_write_word(sl + o, 0u);
    psx_mod_write_word(sl + 0x78Cu, 1u); psx_mod_write_word(sl + 0x790u, 0u); psx_mod_write_word(sl + 0x794u, 1u);
    psx_mod_write_word(sl + 0x40u, 0u); psx_mod_write_word(sl + 0x7A4u, car);
    psx_mod_write_byte(rec + 5u, (uint8_t)(k + 1u));
    psx_mod_write_word(0x80096FC8u, 0u);
    psx_mod_write_word(0x80097764u, psx_mod_read_word(0x80097764u) + 1u);
    psx_mod_write_word(0x80096FF4u, 0u);
    psx_mod_write_word(0x80096FC0u, car);
    psx_mod_write_byte(rec + 0x10u, 1u); psx_mod_write_byte(rec + 0x11u, 1u); psx_mod_write_byte(car + 2u, 1u);
    return 1;
}
/* C417 (Infrastructure #142, 14.11., user probe 50 Chicago M5 'a bus chases me, only police should'): the host-side despawns
 * (u2_ping_out_civs / u2_pool_alloc / u2_rec_free / u2_c353 / C204 d1_despawn / C208 ping-out / C356) copied only the record
 * half of Driver 1's FUN_80017C50 (state 0, lane flag 0, index back on the free stack) and never its cop part
 * (FUN_80063AB4: record +5 = 0, the slot's +0x78C = 0, cop count 0x80097764 - 1, 0x80097744 >= 0x100 when it reaches 0).
 * A despawned mission cop (M5 T0 / T1 = C388 ISCOP cars, pinged out by u2_ping_out_civs as 'inform' targets) kept its slot:
 * the record's next occupant (a C208 / C129 traffic spawn: civilian model 4 or the special = the school bus) inherited the
 * slot, Driver 1's FUN_80064FE0 (runs for every slotted record) saw the player and set pursuit (state 4): a bus chasing,
 * and the leaked slots / count starved Driver 1's own cop spawns. Driver 2 (civ_ai.c PingOutCar): numCopCars-- for a
 * CONTROL_FLAG_COP car and the whole CAR_DATA cleared, so a pinged-in car never inherits cop state. Here: every host
 * despawn calls chi_d1_free_cop_slot first = FUN_80063AB4 for the record's slot (a C88 Nightmare chaser slot: only its
 * bit, Nightmare does not count those). CHI_C417 runtime (default OFF until tested; =1 on). M8: the guest despawn
 * FUN_80017C50 already does this; a PS1 build calls it instead of the host copy. */
static int c417_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C417"); v = e && *e == '1'; }
    return v;
}
int chi_d1_free_cop_slot(int r) {
    if (!c417_on() || r < 0 || r >= 24) return 0;
    uint32_t rec = 0x80098950u + 0x50u * (uint32_t)r, k = psx_mod_read_byte(rec + 5u);
    if (!k) return 0;
    uint32_t car = 0x8009B0A4u + 0x18Cu * (uint32_t)(r + 1);
    uint32_t base = psx_mod_read_word(0x800933D4u), n = base ? NM_SLOTS : 4u;
    if (!base) base = 0x800C4E38u;
    if (k <= n) {
        uint32_t sl = base + (k - 1u) * 0x7A8u;
        if (psx_mod_read_word(sl + 0x7A4u) == car) psx_mod_write_word(sl + 0x78Cu, 0u);
    }
    psx_mod_write_byte(rec + 5u, 0u);
    if (k <= 32u && (s_nm_mine >> (k - 1u) & 1u)) { s_nm_mine &= ~(1u << (k - 1u)); return 1; }   /* a C88 chaser slot */
    uint32_t c = psx_mod_read_word(0x80097764u);
    if (c) { c--; psx_mod_write_word(0x80097764u, c); }
    if (c == 0u && (int32_t)psx_mod_read_word(0x80097744u) < 0x100) psx_mod_write_word(0x80097744u, 0x100u);
    if (getenv("CHI_C417_LOG"))
        fprintf(stdout, "driver.chicago: C417 host despawn of record %d freed its cop slot %u (cops now %u)\n", r, (unsigned)k, (unsigned)c);
    return 1;
}
static int32_t s_c261_copx, s_c261_copz; static uint32_t s_c261_copf; static int s_c261_copset;   /* the fed cop point (D1) */
/* C285 (Infrastructure #82 09.11., user probe 45: traffic spawned on upper / lower roads, hills and ramps dropped, clipped
 * into the road or got stuck). Cause: a fed spawn is Driver 1's 'parked' branch of FUN_800154A8, whose FUN_80020A64 sets
 * y = MapHeight(car +0xC8) - the model's rest offset (0x800A0E62 + 100 x model, - 1 for model 0) with +0xCC still holding
 * the slot's PREVIOUS car's y: the d2sf hook picks the Driver 2 level by that stale y (sdGetCell's level list), so on a
 * stacked road the new car got another level's height; c3_place then only added the ground difference between Driver 1's
 * spot and the PingIn point at that same level. Driver 2 (civ_ai.c PingInCivCar -> InitCar): RoadInCell sets randomLoc.vy
 * = sdHeightOnPlane(road plane) + 256 (dr2roads.c; the first road plane of the cell's level list), pos[1] = that vy, and
 * InitCar puts the car at MapHeight(lane point at that level) - wheelDisp.vy. Probe 45 runner (c285_spawns, Chicago):
 * 37 of 85 spawns sat on the El / an upper deck 1200 above their street lane (and drove there). CHI_C285 (runtime, default ON since
 * the tests below; =0 off): the core's PingIn takes RoadInCell's level (c129_ric_y_fn, needs CHI_C261's RoadInCell port) and c3_place
 * sets y = Driver 2's ground at the lane point on that level x scale - Driver 1's rest offset (= FUN_80020A64's formula on
 * the right level). Test aid CHI_C285_LOG=1: every placement (+ its level list) and the car 30 / 150 frames later.
 * Host-only like C129 (M8: the PS1 overlay computes the same y from the loaded surface regions). */
static int c285_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C285"); on = !(e && *e == '0'); }   /* default ON since #82's tests (09.11.) */
    return on && c261_on();
}
static int c285_log(void) { static int on = -1; if (on < 0) { const char* e = getenv("CHI_C285_LOG"); on = e && *e == '1'; } return on; }
static int c285_ric_y(int x, int z, int* vy) {          /* RoadInCell with pos->vy (dr2roads.c) */
    int r = c261_road_in_cell(x, z);
    if (r >= 0 && s_c261_pl) *vy = d2sf_height(s_c261_pl, x, z) + 256;
    return r;
}
/* Driver 1 car y for a car of `model` standing at D1 (x, z) on the Driver 2 level picked by vy2 (D2, y down), INT32_MIN = no data.
 * x2z2 = 1: x / z are already Driver 2 coordinates (the core's lane point: a D1 round trip can land on the other side of a
 * straight / curve seam, where a curve plane's angle wraps: Vegas curve 87 at its end gave -3072 instead of the straight's 1024) */
static int32_t c285_rest_y2(uint32_t model, int32_t x, int32_t z, int32_t vy2, int x2z2) {
    if (!s_d2sf) d2sf_load();
    if (!s_d2sf || s_d2sf_scale <= 0) return INT32_MIN;
    int32_t x2 = x2z2 ? x : (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale);
    int32_t z2 = x2z2 ? z : (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale);
    const uint8_t* pl = d2sf_cell(x2, z2, vy2);
    if (pl) pl = c235_event_plane(pl, x2, z2, vy2);
    if (!pl) return INT32_MIN;
    int32_t g = (int32_t)lround(d2sf_height(pl, x2, z2) * ((double)s_d2sf_scale / 65536.0));
    if (psx_mod_read_word(0x80096858u)) return g + 0xA3;   /* FUN_80020A64's other branch */
    return g - (int16_t)psx_mod_read_half(0x800A0E20u + 100u * model + 0x42u) - (model == 0u ? 1 : 0);
}
static int32_t c285_rest_y(uint32_t model, int32_t x, int32_t z, int32_t vy2) { return c285_rest_y2(model, x, z, vy2, 0); }
static struct { uint32_t fc; int32_t x, z, y, vy2; uint8_t on; } s_c285_t[23];
static uint32_t s_c285_n, s_c285_bad, s_c285_stuck;
static int32_t s_c285_oy;      /* C285 log: the y Driver 1's spawn gave the car before c3_place */
static void c285_note(uint32_t c, uint32_t car, int32_t oy, int32_t y, int32_t vy2, const char* kind) {
    if (!c285_log() || c > 22u) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u), model = psx_mod_read_byte(car + 2u);
    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
    int x2 = c3_d2(x, 0), z2 = c3_d2(z, 1), lvy = vy2;
    if (lvy == INT32_MIN) { int t = 0; if (c285_ric_y(x2, z2, &t) >= 0) lvy = t; }   /* the lane's level by Driver 2's rule */
    int32_t want = lvy == INT32_MIN ? INT32_MIN : c285_rest_y2(model, x2, z2, lvy, 1);
    char b[400]; int k = snprintf(b, sizeof b, "driver.chicago: C285 place f%u car %u %s model %u D2 %d %d d1y old %d new %d want %d dy %d levels",
                                  (unsigned)fc, c, kind, model, x2, z2, (int)oy, (int)y, want == INT32_MIN ? 0 : (int)want,
                                  want == INT32_MIN ? 0 : (int)(y - want));
    if (s_d2sf) {                                          /* every level's ground at the point (y down, D1 units) / surface */
        int32_t xx = (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale), zz = (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale);
        const uint8_t* last = NULL;
        for (int32_t v = -20000; v <= 20000 && k < 380; v += 250) {
            const uint8_t* pl = d2sf_cell(xx, zz, v);
            if (!pl || pl == last) continue;
            last = pl;
            k += snprintf(b + k, sizeof b - (size_t)k, " %d/%d", (int)lround(d2sf_height(pl, xx, zz) * ((double)s_d2sf_scale / 65536.0)), (int)le16(pl));
        }
    }
    fprintf(stdout, "%s\n", b);
    s_c285_n++;
    if (want != INT32_MIN && abs(y - want) > 40) s_c285_bad++;
    s_c285_t[c].fc = fc; s_c285_t[c].x = x; s_c285_t[c].z = z; s_c285_t[c].y = y; s_c285_t[c].vy2 = lvy; s_c285_t[c].on = 1;
}
/* C285 test aid: 30 frames after a placement the car's y vs Driver 2's rest y at its spot (same level), 150 frames after: moved? */
static void c285_check(void) {
    if (!c285_log()) return;
    static uint32_t lf = 0xFFFFFFFFu;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lf) return;
    lf = fc;
    for (uint32_t c = 1; c < 23u; c++) {
        if (!s_c285_t[c].on) continue;
        uint32_t car = C129_CARS + c * 0x18Cu, d = fc - s_c285_t[c].fc;
        if (d > 400u) { s_c285_t[c].on = 0; continue; }
        if (d != 30u && d != 150u) continue;
        int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), y = (int32_t)psx_mod_read_word(car + 0x1Cu), z = (int32_t)psx_mod_read_word(car + 0x20u);
        uint32_t model = psx_mod_read_byte(car + 2u), st = psx_mod_read_byte(C129_REC + 0x50u * (c - 1u) + 1u);
        int vy = s_c285_t[c].vy2;
        int32_t want = vy == INT32_MIN ? INT32_MIN : c285_rest_y(model, x, z, vy);
        int32_t moved = (int32_t)hypot((double)(x - s_c285_t[c].x), (double)(z - s_c285_t[c].z));
        int cs = -1, ts = -1, rd, ln, ms;
        if (st == C129_STATE) c129_state((int)c, &cs, &ts, &rd, &ln, &ms);
        fprintf(stdout, "driver.chicago: C285 check f%u car %u +%u st %u ctrl %d thr %d y %d dy %d drop %d moved %d ws %d\n", (unsigned)fc, c,
                (unsigned)d, (unsigned)st, cs, ts, (int)y, want == INT32_MIN ? 0 : (int)(y - want), (int)(y - s_c285_t[c].y), (int)moved,
                (int)psx_mod_read_word(car + 0x104u));
        if (d == 150u) {
            if (st == C129_STATE && cs == 0 && ts == 0 && moved < 300) s_c285_stuck++;   /* CIV_AI_CTRL_DRIVE + ACCELERATE, not moving */
            s_c285_t[c].on = 0;
        }
    }
    if (fc % 1800u == 0u && s_c285_n)
        fprintf(stdout, "driver.chicago: C285 stats placements %u off-level %u stuck %u\n", (unsigned)s_c285_n, (unsigned)s_c285_bad, (unsigned)s_c285_stuck);
}
static void c3_place(uint32_t car, int32_t x, int32_t z, int32_t dir, int32_t vy2) {
    int32_t ox = (int32_t)psx_mod_read_word(car + 0x18u), oy = (int32_t)psx_mod_read_word(car + 0x1Cu), oz = (int32_t)psx_mod_read_word(car + 0x20u);
    int32_t vy = (int32_t)lround(-oy / 1.32);
    int32_t g0 = c3_ground(c3_d2(ox, 0), c3_d2(oz, 1), vy), g1 = c3_ground(c3_d2(x, 0), c3_d2(z, 1), vy);
    int32_t y = oy;
    if (g0 != INT32_MIN && g1 != INT32_MIN && abs(g1 - g0) < 3000) y = oy - (int32_t)lround((g1 - g0) * 1.32);
    if (c285_on() && vy2 != INT32_MIN) {                 /* C285: Driver 2's InitCar height on the lane's level */
        int32_t ry = c285_rest_y2(psx_mod_read_byte(car + 2u), c3_d2(x, 0), c3_d2(z, 1), vy2, 1);
        if (ry != INT32_MIN) { y = ry; c578_mark(car); }   /* C578 (#192): its own model's rest height (no C162 lift on top) */
    }
    s_c285_oy = oy;
    int32_t p[3] = { x, y, z };
    for (uint32_t a = 0; a < 3u; a++) {
        psx_mod_write_word(car + 0x18u + 4u * a, (uint32_t)p[a]);
        psx_mod_write_word(car + 0x24u + 4u * a, (uint32_t)(p[a] << 4));
        psx_mod_write_word(car + 0xC8u + 4u * a, (uint32_t)p[a]);
    }
    for (uint32_t o = 0x40u; o < 0x74u; o += 4u) psx_mod_write_word(car + o, 0u);       /* velocities, spin, accumulators */
    for (uint32_t o = 0xF0u; o <= 0x108u; o += 4u) if (o != 0xF8u) psx_mod_write_word(car + o, 0u);   /* controls, wheel speed */
    /* yaw-only quaternion (0, sin(dir / 2), 0, cos(dir / 2)) as FUN_8001B720, matrix as LongQuaternion2Matrix */
    double h = (dir & 4095) * (3.14159265358979 / 4096.0);
    int32_t q[4] = { 0, (int32_t)lround(4096.0 * sin(h)), 0, (int32_t)lround(4096.0 * cos(h)) };
    for (int i = 0; i < 4; i++) psx_mod_write_word(car + 0x30u + 4u * (uint32_t)i, (uint32_t)q[i]);
    int16_t sn = (int16_t)lround(4096.0 * sin(2.0 * h)), cs = (int16_t)lround(4096.0 * cos(2.0 * h));
    const int16_t m[9] = { cs, 0, sn, 0, 4096, 0, (int16_t)-sn, 0, cs };   /* forward (m02, m22) = (sin, cos) */
    for (uint32_t k = 0; k < 9u; k++) psx_mod_write_half(car + 4u + 2u * k, (uint16_t)m[k]);
    c129_set_yaw(car, dir & 4095);                     /* delta 0: rebuilds the matrix from q, writes +0xF8 */
}
/* C284 (Infrastructure #82): Driver 2's parking - CHI_C284 (runtime, default ON since #82 tests, =0 off): a record Driver 1 re-used
 * in one dispatcher pass is adopted as a new spawn (see the loop below) */
static uint32_t s_c284_respawns;
/* C782 (Infrastructure #302 03.12., user probe 70 snapshot 20261203-225810-v112928, Havana night: 'a police car, after parking
 * it roamed, but it's not a police car and doesn't chase me; parked police cars can never unpark'). Snapshot RAM: record 3 =
 * model 1 / palette 1 (car +2 = 1), cop slot +5 = 0, C129 state 10, driving (wheel speed 198k): a C682 parked police ping-in
 * that Driver 2's AttemptUnPark pulled out. Driver 2 (REDRIVER2 civ_ai.c CivControl 3580-3583): a PARKED + THRUST_STOP car
 * unparks only if totalDamage < 4 && cp->ap.model != 3 (residentCarModels[3] = the police car) && the 1 / 512 draw -> a
 * parked cop body NEVER pulls out; it stays until pinged out (or Tanner takes it: TannerCanEnterCar, no CONTROL_FLAG_COP).
 * Ours: c129_mirror hands Driver 1's model index to ap.model (police = 1, model 3 = a civilian) -> the police body unparked
 * and Driver 1 civilian model 3 never did. CHI_C782=1 (runtime, default OFF): (a) the guard reads Driver 1's police model
 * (d2civ_ctrl.cpp, c129_c782); (b) a re-sync (rewind / restore / restart: InitCivState = drive) of a police-body car without
 * a cop slot keeps it PARKED; (c) a fresh C129 ping-in / adoption that would DRIVE a police body without a cop slot (a
 * Driver 1 sleeping patrol car or a fed cop whose adoption missed: a roaming police car that never chases) becomes a real
 * cop (C261's c261_make_cop = Driver 2's requestCopCar ping-in is a cop), or goes (c208_pingout) when all 4 slots are busy.
 * Test aid CHI_C782_LOG=1: every unpark (police body / civilian) + every roaming police body without a slot. Host-only like
 * C129 (M8 list). */
static int c782_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C782"); on = e && *e == '1'; }
    return on;
}
static int c782_log(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C782_LOG"); on = e && *e == '1'; }
    return on;
}
int chi_c682_parked_police(int c);                        /* C682 / C699 (#239): chicago/c682 */
static uint32_t s_c782_unpark_cop, s_c782_unpark_civ, s_c782_roam, s_c782_kept, s_c782_made, s_c782_gone;
static int c782_police_body(uint32_t i) {                /* record i: police model, no cop slot, not a Driver 2 mission car */
    uint32_t rec = C129_REC + 0x50u * i, car = C129_CARS + 0x18Cu * (i + 1u);
    return psx_mod_read_byte(car + 2u) == 1u && psx_mod_read_byte(rec + 5u) == 0u && !u2_rec_reserved((int)i);
}
/* (c): after a successful ping-in / adoption of record i (driven by C129 now); 1 = pinged out (the caller marks it free) */
static int c782_fresh(uint32_t i, int parked, const char* how) {
    if (!c782_on() || parked || !c782_police_body(i)) return 0;
    uint32_t rec = C129_REC + 0x50u * i, car = C129_CARS + 0x18Cu * (i + 1u);
    if (c261_on() && c261_make_cop(rec, car)) {
        s_c782_made++;
        if (c782_log()) fprintf(stdout, "driver.chicago: C782 f%u car %u: %s police body driving without a cop slot -> cop slot %u\n",
                                (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)(i + 1u), how, (unsigned)psx_mod_read_byte(rec + 5u));
        return 0;
    }
    if (!c208_pingout(i)) return 0;
    s_c782_gone++;
    if (c782_log()) fprintf(stdout, "driver.chicago: C782 f%u car %u: %s police body driving without a cop slot, no free slot -> pinged out\n",
                            (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)(i + 1u), how);
    return 1;
}
/* (b): after a successful c129_resync of record i */
static void c782_resync(uint32_t i) {
    if (!c782_on() || !c782_police_body(i)) return;
    c129_set_parked((int)(i + 1u));
    s_c782_kept++;
    if (c782_log()) fprintf(stdout, "driver.chicago: C782 f%u car %u: re-sync of a parked police body -> kept parked\n",
                            (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)(i + 1u));
}
static int c284_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C284"); on = !(e && *e == '0'); }   /* default ON since #82's tests (09.11.) */
    return on;
}
/* C284 r2 (Infrastructure #199 21.11., user probe 56 F35: 'parked cars on highways, e.g. Las Vegas; only D2's real parking
 * spots'; p56 snap 202700: record 3 = a police model in Driver 1 state 1 (parked, no cop slot +5) on the Strip's driving lane,
 * 893 from the player; CHI_C284B=1, runtime, default OFF). Driver 1's own parked spawner places its parked cars (police models
 * among them: Driver 1's sleeping patrol cars) at Driver 1 parking candidates, which in a Driver 2 map are converted road
 * points, not Driver 2 parking lanes. C129 re-pings such a spawn onto a Driver 2 lane (PingIn; parked ones only on
 * ROAD_IS_PARKING_ALLOWED lanes) and pings it out after 90 frames without a lane - but the C261 rule 'a cop keeps waiting'
 * (meant for a cop SLOT spawn, +5 != 0, that Driver 2's requestCopCar ring will place) also kept these police-MODEL parked
 * cars waiting where Driver 1 put them, for good. Driver 2 has no parked police cars outside missions (civ_ai.c PingInCivCar:
 * parked = civilian models on parking lanes). Here such a record (state 1, model 1, +5 == 0) is pinged out like a civilian
 * (Driver 1's FUN_80017C50, c208_pingout). Host-only like C129. */
static void c682_parked_ping(uint32_t i, uint32_t rec, uint32_t car, int parked, int cop);   /* C682 (#239): chicago/c682 */
static void c686_pre(int d2city);                         /* C686 (#239): chicago/c686 */
static int c284b_parked_cop(uint32_t i) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C284B"); on = e && *e == '1'; }
    uint32_t rec = 0x80098950u + 0x50u * i, car = 0x8009B0A4u + 0x18Cu * (i + 1u);
    if (!on || psx_mod_read_byte(rec + 1u) != 1u || psx_mod_read_byte(rec + 5u) != 0u || psx_mod_read_byte(car + 2u) != 1u) return 0;
    if (u2_rec_reserved((int)i)) return 0;                /* a Driver 2 mission's car stays */
    fprintf(stdout, "driver.chicago: C284B f%u car %u: parked Driver 1 police car without a Driver 2 lane -> pinged out\n",
            (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)(i + 1u));
    return 1;
}
static void c129_phase3_frame(int city) {
    c208_restore();                                   /* C208: the dispatcher's spawns are done */
    c285_check();                                     /* C285 test aid (CHI_C285_LOG) */
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s_c3_fc) return;                        /* once per game frame */
    c3_restart_check(fc);
    s_c3_fc = fc;
    s_c3_frames++;
    static int thr = -1;
    if (thr < 0) { const char* e = getenv("CHI_C129_THR"); thr = e && *e ? atoi(e) : 132; }
    c129_begin_frame(s_c3_cam++);
    c300_ping_frame();                                /* C300: the Extra-draw forward ring for this frame's PingIns */
    {   /* C204 (g)/(i) (CHI_C204_TRAFFIC=1): Tanner on foot = Driver 2's Tanner collider (60 x 60), car 0 (his invisible body)
         * is no player car then (Driver 2: playerCarId -1) */
        int32_t tx, ty, tz, td;
        if (chi_c204_tanner_traffic(&tx, &ty, &tz, &td)) {
            c3_mirror(0u, 0);
            c129_tanner(c3_d2(tx, 0), (int)lround(ty / 1.32), c3_d2(tz, 1), td);
        } else c3_mirror(0u, 1);
    }
    int32_t px = (int32_t)psx_mod_read_word(C129_CARS + 0x18u), pz = (int32_t)psx_mod_read_word(C129_CARS + 0x20u);
    int32_t py = (int32_t)psx_mod_read_word(C129_CARS + 0x1Cu);
    int bx = c3_d2(px, 0), bz = c3_d2(pz, 1), by = (int)lround(py / 1.32);
    { int x353, z353; if (u2_c353_centre(&x353, &z353)) { bx = x353; bz = z353; } }   /* C353 (#115): the chase car = Driver 2's world centre */
    for (uint32_t i = 0; i < 22u; i++) {
        uint32_t rec = C129_REC + 0x50u * i, c = i + 1u, car = C129_CARS + c * 0x18Cu;
        uint32_t st = psx_mod_read_byte(rec + 1u);
        uint8_t was = s_c3_last[i];
        s_c3_last[i] = (uint8_t)st;
        if (c621_civ_live() && !c649_traffic_live()) {    /* C621 (#197 SHARED EDIT, CHI_C621_CIV): during a C309 demo only the demo car is
                                                           * Driver 2's (adopted where it stands); every puppet = an obstacle */
            if ((int)c != c621_civ_car() || st == 0u) { if (s_c3_mode[i] == 2u) c129_release((int)c); s_c3_mode[i] = 3; c3_mirror(c, st ? 3 : 0); continue; }
            if (s_c3_mode[i] != 2u) {
                int pos[3] = { c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), 0, c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1) };
                if (!c129_resync((int)c, pos, (int)(psx_mod_read_word(car + 0xF8u) & 4095u))) { c3_mirror(c, 3); continue; }
                psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE); s_c3_mode[i] = 2;
                fprintf(stdout, "driver.chicago: C621 C129 adopted the demo car %u (D2 %d, %d)\n", c, pos[0], pos[2]); fflush(stdout);
            }
            c3_mirror(c, 2); continue;
        }
        if (st == 0u || psx_mod_read_byte(rec) != i) {
            if (s_c3_mode[i] == 2u) c129_release((int)c);
            s_c3_mode[i] = 0; c3_mirror(c, 0); continue;
        }
        if (u2_rec_lead((int)i)) {                        /* C268 #90: a D2 mission's lead AI car (u2_plugin.c drives it): */
            if (s_c3_mode[i] == 2u) c129_release((int)c);  /* an obstacle for Driver 2's traffic, never adopted / pinged */
            s_c3_mode[i] = 3; s_c3_last[i] = (uint8_t)st; c3_mirror(c, 3); continue;
        }
        {   /* C284 (Infrastructure #82, CHI_C284=1): Driver 1 despawned a car and its picker re-used the record in the SAME
             * dispatcher pass (a fed Driver 2 point -> its 'parked' state 1): the old rule saw 'was 10 / 1, now 1' = 'Driver 1
             * took it' and left the new car Driver 1's, parked on a Driver 2 driving lane for good (runner c274_peds Chicago:
             * every standing car = such a state-1 car on an AI lane, model 1 police among them). A record whose car jumped
             * more than 6000 since the last phase-3 frame in state 1 / 2 is a new spawn: adopted like any other. */
            static int32_t lp[22][2]; static uint8_t lv[22];
            int32_t cx = (int32_t)psx_mod_read_word(car + 0x18u), cz = (int32_t)psx_mod_read_word(car + 0x20u);
            if (c284_on() && lv[i] && was != 0u && (st == 1u || st == 2u) && s_c3_mode[i] != 0u && s_c3_mode[i] != 1u &&
                (abs(cx - lp[i][0]) > 6000 || abs(cz - lp[i][1]) > 6000)) {
                if (s_c3_mode[i] == 2u) c129_release((int)c);
                s_c3_mode[i] = 0; was = 0; s_c284_respawns++;
            }
            lp[i][0] = cx; lp[i][1] = cz; lv[i] = 1;
        }
        /* only a NEW spawn becomes Driver 2's: a record that turns into traffic from another state (a Nightmare chaser
         * released, a cop) stays Driver 1's where it is */
        if (s_c3_mode[i] == 0u && was != 0u && st != C129_STATE) s_c3_mode[i] = 3;
        /* C204 1b: a car Tanner left (parked, no road +0x28 = -1: Driver 1's parked handler 0x80017D74 never pulls it out)
         * stays an empty Driver 1 parked car until Driver 1 pings it out (also when its slot was reused in the same frame) */
        if (st == 1u && s_c3_mode[i] != 3u && psx_mod_read_word(rec + 0x28u) == 0xFFFFFFFFu
            && (chi_c204_left_car() == (int)c || u2_rec_reserved((int)i))) {   /* C268: + a parked D2 mission car */
            if (s_c3_mode[i] == 2u) c129_release((int)c);
            s_c3_mode[i] = 3;
        }
        if (s_c3_mode[i] == 2u && st != C129_STATE) { c129_release((int)c); s_c3_mode[i] = 3; }   /* Driver 1 took it */
        /* C261: a record Driver 1 drives as traffic again (a cop that lost the pursuit 4 -> 2, a released chaser) follows
         * Driver 2's lanes from where it stands (InitCivState at its spot, as a rewind re-sync; no teleport), checked every
         * 16 frames; off any lane it stays Driver 1's */
        if (c361_on() && psx_mod_read_byte(rec + 0xDu) != 0u && st == C129_STATE && s_c3_mode[i] == 2u) {
            /* C361: a wrecked cop already adopted (savestate / rewind from before the fix): back to Driver 1's state 2 */
            c129_release((int)c); psx_mod_write_byte(rec + 1u, 2u);
            st = 2u; s_c3_last[i] = (uint8_t)st; s_c3_mode[i] = 3; s_c361_kept++;
        }
        if (c261_on() && s_c3_mode[i] == 3u && (st == 2u || st == 3u) && ((fc + i) & 15u) == 0u &&
            psx_mod_read_byte(rec + 0x10u) != 5u && !(c361_on() && psx_mod_read_byte(rec + 0xDu) != 0u)) {
            int pos[3] = { c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), 0, c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1) };
            if (c129_resync((int)c, pos, (int)(psx_mod_read_word(car + 0xF8u) & 4095u))) {
                psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
                st = C129_STATE; s_c3_last[i] = (uint8_t)st;
                s_c3_mode[i] = 2; s_c261_readopt++;
            }
        }
        if (st == C129_STATE && s_c3_mode[i] != 2u) {     /* rewind / savestate / restart: driven per guest, no route here */
            int pos[3] = { c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), 0, c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1) };
            if (c129_resync((int)c, pos, (int)(psx_mod_read_word(car + 0xF8u) & 4095u))) { s_c3_mode[i] = 2; s_c3_resyncs++; c782_resync(i); }
            else { psx_mod_write_byte(rec + 1u, 1u); s_c3_mode[i] = 3; }
        }
        /* C261: a Driver 1 cop spawn (model 1 / cop slot, made at Driver 1's road candidate while the felony wants a cop) is
         * Driver 2's too: PingIn with Driver 2's requestCopCar ring, then it patrols Driver 2's lanes (civ_ai.c: a cop pings
         * in as a CIV_AI car with CONTROL_FLAG_COP until PassiveCopTasks -> InitCopState); Driver 1's cop spot check
         * FUN_80064FE0 (dispatcher, any record state with a cop slot) still turns it to pursuit (state 4) -> released below */
        if (s_c3_mode[i] == 0u && (st == 1u || st == 2u) && (psx_mod_read_byte(car + 2u) != 1u || c261_on())) {
            /* a car Driver 1 spawned at a point Driver 2's PingIn fed to its picker (c129_spawn_pick_entry): adopt it */
            int pos[3], dir, parked, road, lane;
            int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
            if (c129_pend_take((int)c, c3_d2(x, 0), c3_d2(z, 1), 200, pos, &dir, &parked, &road, &lane)) {
                c3_place(car, c3_d1(pos[0], 0), c3_d1(pos[2], 1), dir, c285_on() ? pos[1] : INT32_MIN);
                c285_note(c, car, s_c285_oy, (int32_t)psx_mod_read_word(car + 0x1Cu), c285_on() ? pos[1] : INT32_MIN, "adopt");
                c436_pop_check(c, c3_d1(pos[0], 0), c3_d1(pos[2], 1));   /* C436 (#146) test aid (CHI_C436_POP) */
                psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
                c682_parked_ping(i, rec, car, parked, 0);         /* C682 (#239, CHI_C682): Driver 2's parked police cars */
                s_c3_mode[i] = 2; s_c3_adopted++;
                if (s_c261_copset && fc - s_c261_copf <= 2u && abs(x - s_c261_copx) < 700 && abs(z - s_c261_copz) < 700) {   /* C261: the fed cop */
                    s_c261_copset = 0;
                    if (psx_mod_read_byte(rec + 5u) == 0u && c261_make_cop(rec, car)) s_c261_cops++;
                }
                if (c782_fresh(i, parked, "adopted")) { c129_release((int)c); s_c3_mode[i] = 0; s_c3_last[i] = 0; c3_mirror(c, 0); continue; }   /* C782 (#302) */
                if (s_c3_adopted <= 12u || getenv("CHI_C129_LOG"))
                    fprintf(stdout, "driver.chicago: C129 spawn f%u car %u road %#x lane %d dir %d%s (D2 %d, %d)\n", (unsigned)fc, c, road, lane, dir,
                            parked ? " parked" : "", pos[0], pos[2]);
            } else { s_c3_mode[i] = 1; s_c3_pend[i] = 0; }
        }
        c3_mirror(c, s_c3_mode[i] == 2u ? 2 : 3);
    }
    c3_mirror_own_parked();                               /* C204 (u): the own parked car = an obstacle for Driver 2's traffic */
    for (uint32_t i = 0; i < 22u && (!c621_civ_live() || c649_traffic_live()); i++) {   /* PingIn: new spawns, and Driver 2's ping-out distance (C621 demo car: none; C649 TRAFFIC #212: all) */
        uint32_t rec = C129_REC + 0x50u * i, c = i + 1u, car = C129_CARS + c * 0x18Cu;
        int reping = 0;
        if (s_c3_mode[i] == 2u) {
            double dx = c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0) - bx, dz = c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1) - bz;
            if (dx * dx + dz * dz <= 24000.0 * 24000.0) continue;
            if (c300_keep(dx, dz)) continue;                 /* C300: no ping-out in view while Extra draw shows it */
            if (u2_rec_reserved((int)i)) continue;           /* C268 #87: a D2 mission car that drives (M33's limo) stays */
            if (c261_on() && psx_mod_read_byte(rec + 5u) != 0u) continue;   /* C261: a cop goes by Driver 1's despawn (frees its slot) */
            if (u2_c451_keep((int)c)) continue;              /* C451 (#154, CHI_C451): never in the player's view (goes once out of it) */
            if (c208_on() && c208_pingout(i)) {            /* C208: Driver 2's PingOutCar = the car goes; a fresh one pings in */
                c129_release((int)c);
                s_c3_mode[i] = 0; s_c3_last[i] = 0; s_c3_repings++;
                c3_mirror(c, 0);
                if (s_c3_repings <= 12u || getenv("CHI_C129_LOG"))
                    fprintf(stdout, "driver.chicago: C129 ping-out car %u (D2 distance %.0f)\n", c, sqrt(dx * dx + dz * dz));
                continue;
            }
            reping = 1;
        } else if (s_c3_mode[i] != 1u) continue;
        int32_t hx, hz;
        c3_box(c, car, &hx, &hz);
        int pos[3], dir, parked, road, lane;
        int cop = c261_on() && (psx_mod_read_byte(rec + 5u) != 0u || psx_mod_read_byte(car + 2u) == 1u);
        c129_set_cop_ping(cop);
        int okp = c129_pingin((int)c, bx, by, bz, (int)lround(hx / 1.32), (int)lround(hz / 1.32), pos, &dir, &parked, &road, &lane);
        c129_set_cop_ping(0);
        if (!okp) {
            /* C261: a Driver 1 spawn Driver 2 found no lane for in 90 frames goes (Driver 1's despawn; Driver 2 would not have
             * pinged it in); a cop keeps trying (it waits at its spawn, which Driver 1 made far from the player) */
            if (!reping && ++s_c3_pend[i] > 90u) {
                if (!c261_on()) { s_c3_mode[i] = 3; s_c3_gaveup++; }
                else if (!cop && c208_pingout(i)) { s_c3_mode[i] = 0; s_c3_last[i] = 0; s_c3_gaveup++; c3_mirror(c, 0); }
                else if (c284b_parked_cop(i) && c208_pingout(i)) {   /* C284 r2 (#199, CHI_C284B): a parked Driver 1 police car */
                    s_c3_mode[i] = 0; s_c3_last[i] = 0; s_c3_gaveup++; c3_mirror(c, 0);
                }
                else s_c3_pend[i] = 90u;
            }
            continue;
        }
        if (cop) s_c261_cops++;
        c682_parked_ping(i, rec, car, parked && !reping, cop);   /* C682 (#239, CHI_C682): Driver 2's parked police cars */
        if (c782_fresh(i, parked, reping ? "re-pinged" : "pinged-in")) {   /* C782 (#302): no slotless police body drives */
            if (s_c3_mode[i] == 2u) c129_release((int)c);
            s_c3_mode[i] = 0; s_c3_last[i] = 0; c3_mirror(c, 0); continue;
        }
        c3_place(car, c3_d1(pos[0], 0), c3_d1(pos[2], 1), dir, c285_on() ? pos[1] : INT32_MIN);
        c285_note(c, car, s_c285_oy, (int32_t)psx_mod_read_word(car + 0x1Cu), c285_on() ? pos[1] : INT32_MIN, reping ? "again" : "ping");
        psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
        s_c3_mode[i] = 2;
        if (reping) s_c3_repings++; else s_c3_pings++;
        c3_mirror(c, 2);
        if (s_c3_pings + s_c3_repings <= 12u || getenv("CHI_C129_LOG"))
            fprintf(stdout, "driver.chicago: C129 ping-in car %u %s road %#x lane %d dir %d%s (D2 %d, %d)\n", c, reping ? "again" : "new",
                    road, lane, dir, parked ? " parked" : "", pos[0], pos[2]);
    }
    c129_pend_expire(s_c3_cam - 1);
    {   /* traffic lights (Chicago / Havana / Rio junctions; Las Vegas has none): Driver 1's drawn cycle (NS 0x80097054 = Driver 2
         * exits 0 / 2, WE 0x80097050 = exits 1 / 3; 1 red, 2 red + amber, 3 green, 4 amber) -> Driver 2's phase (3 green, 2
         * amber, 1 red), so cars stop at the reds the player sees; CHI_C129_LIGHTS=0 = Driver 2's own 512-frame cycle */
        static int dl = -1;
        if (dl < 0) { const char* e = getenv("CHI_C129_LIGHTS"); dl = e && *e == '0' ? 0 : 1; }
        int ns = 0, we = 0;
        if (dl) {
            uint32_t a = psx_mod_read_byte(0x80097054u), b = psx_mod_read_byte(0x80097050u);
            ns = a == 3u ? 3 : a == 4u ? 2 : 1;
            we = b == 3u ? 3 : b == 4u ? 2 : 1;
        }
        if (getenv("CHI_C129_LIGHTLOG") && s_c3_cam % 100 == 1)
            fprintf(stdout, "driver.chicago: C129 lights cam %d fc %u NS %u WE %u t %d\n", s_c3_cam - 1, (unsigned)fc,
                    (unsigned)psx_mod_read_byte(0x80097054u), (unsigned)psx_mod_read_byte(0x80097050u), (int)psx_mod_read_word(0x80097058u));
        {   /* C576 (#192): CHI_C576_CREEP=1 (experimental, separate from CHI_C576): the STOP_AT_NODE approach floor (0 = Driver 2 exactly) */
            static int g = -1, mn;
            if (g < 0) { const char* e = getenv("CHI_C576_GAIN"); const char* cr = getenv("CHI_C576_CREEP");   /* experimental, default OFF */
                         g = !(cr && *cr == '1') ? 0 : e && *e ? atoi(e) : 64;
                         e = getenv("CHI_C576_MIN"); mn = e && *e ? atoi(e) : 24000; }
            c129_set_c576(g, mn);
        }
        c129_set_c782(c782_on());                         /* C782 (#302): the cop-model unpark guard */
        c129_rules(ns, we);
    }
    if (c782_log() && (fc % 30u) == 0u) {   /* C782 (#302) test aid: a police body without a cop slot that drives (once per record life) */
        static uint8_t seen[22];
        for (uint32_t i = 0; i < 22u; i++) {
            uint32_t rec = C129_REC + 0x50u * i, car = C129_CARS + 0x18Cu * (i + 1u), st = psx_mod_read_byte(rec + 1u);
            if (st == 0u || psx_mod_read_byte(car + 2u) != 1u) { seen[i] = 0; continue; }
            if (seen[i] || psx_mod_read_byte(rec + 5u) != 0u || (st != 2u && st != 3u && st != (uint32_t)C129_STATE)) continue;
            int32_t ws = (int32_t)psx_mod_read_word(car + 0x104u);
            if (ws > -20000 && ws < 20000) continue;
            int ctrl = -1, thr = -1, road, lane, ms;
            if (st == (uint32_t)C129_STATE) c129_state((int)(i + 1u), &ctrl, &thr, &road, &lane, &ms);
            seen[i] = 1; s_c782_roam++;
            fprintf(stdout, "driver.chicago: C782 f%u car %u ROAMING POLICE BODY no slot: st %u mode %u ws %d ctrl %d thrust %d c682 %d [n %u]\n", (unsigned)fc,
                    (unsigned)(i + 1u), (unsigned)st, (unsigned)s_c3_mode[i], (int)ws, ctrl, thr, chi_c682_parked_police((int)(i + 1u)), (unsigned)s_c782_roam);
        }
    }
    for (uint32_t i = 0; i < 22u; i++) {
        if (s_c3_mode[i] != 2u) { s507u_f[i + 1u] = 0; s507u_wasp[i + 1u] = 0; continue; }   /* C507U (#199): no stale unpark */
        uint32_t c = i + 1u, car = C129_CARS + c * 0x18Cu;
        int steer, thrust, brake, ctrl, thst, horn, ind;
        if (!c129_control((int)c, &steer, &thrust, &brake, &ctrl, &thst, &horn, &ind)) continue;
        if (horn) s_c3_hornf[i] = fc | 1u;                   /* SetUpCivCollFlags: blocked by the player (horn wanted) */
        if (c782_log()) {   /* C782 (#302) test aid: unparks (PARKED / EMPTY + STOP -> other) by body */
            static int8_t w782[23];
            int pk = thst == 3 && (ctrl == 5 || ctrl == 7);
            if (w782[c] == 1 && !pk) {
                int cop = c782_police_body(i);
                if (cop) s_c782_unpark_cop++; else s_c782_unpark_civ++;
                fprintf(stdout, "driver.chicago: C782 f%u car %u UNPARK %s model %u (ctrl %d thrust %d) [police %u civ %u]\n", (unsigned)fc, c,
                        cop ? "POLICE" : "civ", (unsigned)psx_mod_read_byte(car + 2u), ctrl, thst, (unsigned)s_c782_unpark_cop, (unsigned)s_c782_unpark_civ);
            }
            w782[c] = (int8_t)(pk ? 1 : 0);
        }
        {   /* CivCarFX -> Driver 1's AI light fields (FUN_80014A8C draws them after this): +0x15 brake light, +0x17 bits
             * 0x10 / 0x20 left / right indicator (FUN_80013D88 cleared +0x15 at its entry this frame) */
            uint32_t rec = C129_REC + 0x50u * i;
            psx_mod_write_byte(rec + 0x15u, (uint8_t)(brake ? 1 : 0));
            uint8_t f = (uint8_t)(psx_mod_read_byte(rec + 0x17u) & ~0x31u);
            if (ind == 0) f |= 0x10u; else if (ind == 1) f |= 0x20u;
            if (c507_on() && c507_part(1)) {
                /* C507 (Infrastructure #175, CHI_C507=1): Driver 2 cars.c draws no night lights for a civ car with thrustState STOP
                 * and ctrlState PARKED / EMPTY / STOP_AT_NODE, and lights it again once it drives off. Driver 1 lights an AI record
                 * (DrawCar 0x8003B078 -> AddFrontLights 0x80046234) by +0x17 bit 0x40, which it sets from the lights-on word
                 * 0x800970E8 at the spawn (its own parked records = state 1 never light); a Driver 2-driven record (state 10) kept
                 * its spawn bit. Here bit 0x40 = lights on && not parked, every frame (= Driver 1's own rule for a driving car). */
                int parked = thst == 3 && (ctrl == 5 || ctrl == 7 || ctrl == 8);
                if (!parked && psx_mod_read_word(0x800970E8u) != 0u) f |= 0x40u; else f &= (uint8_t)~0x40u;
            }
            psx_mod_write_byte(rec + 0x17u, f);
        }
        /* C507: Driver 2 wheelforces.c GetFrictionScalesDriver1 locks all four wheels of a civ car in thrustState STOP (ctrlState
         * != DIED_WITH_MUSIC); with C220's flat-normal rule (locked byte 2) it stays put on a slope until a hit moves it.
         * Marked here, applied by C204's lock words at the next frame's timestep (c204_plugin.c left_cars_step). */
        /* C507 r2 (#181 finding 19.11.: M26 sub 4 failed 3/3 with the hold): only REAL parked traffic is held = Driver 2's
         * ping-in parked car (civ_ai.c PingInCivCar / InitCivState: THRUST_STOP + CTRL_PARKED, counted in numParkedCars) or an
         * EMPTY (standing, confused) traffic car; never a
         * mission car (CreateStationaryCivCar: CTRL_EMPTY; u2_rec_reserved), a cop record (CONTROL_FLAG_COP / a Driver 1 cop slot
         * +5) or a car braking at a light / node (Driver 2 locks those too: beyond-D2 narrowing, safe). */
        if (c507_on() && c507_part(2))
            chi_c507_mark((int)c, thst == 3 && (ctrl == 5 || ctrl == 7) && !psx_mod_read_byte(C129_REC + 0x50u * i + 5u) && !u2_rec_reserved((int)i));
        {   /* C507U (Infrastructure #199 22.11., Strategy round 2: 'D2 unpark cars stuck in YIELD_TURN forever, lit'; CHI_C507U=1,
             * runtime, default OFF). Driver 2 civ_ai.c AttemptUnPark (1 / 512 per frame per parked car): InitCivState, then
             * CheckChangeLanes; no usable lane -> CIV_STATE_SET_CONFUSED (STOP + EMPTY: no lights). A car that got a lane pulls out.
             * Ours (runs #199 c507_lights, CHI_C507_LOG 'C507U'): unparked cars that never left their bay - YIELD_TURN / THRUST_YIELD
             * on a far obstacle, or ACCELERATE with thrust 0 behind the car parked ahead of it (brakeLength) - stood lit for good.
             * Here: an unparked car (PARKED / EMPTY -> other) that has not moved 400 from its bay within 300 game frames gets
             * Driver 2's own failure state (CIV_STATE_SET_CONFUSED): lights off, held parked by C507 again. Beyond Driver 2 in the
             * timeout (flagged; Driver 2 decides the failure at once, our Driver 1 physics pulls out slower). Host-only like C129. */
            static int u = -1; static uint32_t s507u_lim = 300u;
            if (u < 0) { const char* e = getenv("CHI_C507U"); u = e && *e == '1'; e = getenv("CHI_C507U_F"); if (e && atoi(e) > 0) s507u_lim = (uint32_t)atoi(e); }   /* _F: test aid */
            if (u && c < 23u) {
                int pk = thst == 3 && (ctrl == 5 || ctrl == 7);
                int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
                if (pk) s507u_f[c] = 0;
                else if (s507u_wasp[c]) { s507u_f[c] = fc ? fc : 1u; s507u_x[c] = x; s507u_z[c] = z; }
                else if (s507u_f[c]) {
                    double dx = (double)(x - s507u_x[c]), dz = (double)(z - s507u_z[c]);
                    if (dx * dx + dz * dz > 400.0 * 400.0) s507u_f[c] = 0;          /* pulled out */
                    else if (fc - s507u_f[c] > s507u_lim) {
                        c129_set_confused((int)c);
                        if (getenv("CHI_C507_LOG")) fprintf(stdout, "driver.chicago: C507U f%u car %u: unparked %u frames ago, still in its bay (ctrl %d thrust %d) -> Driver 2 confused (parked, lights off)\n",
                                                            (unsigned)fc, c, (unsigned)s507u_lim, ctrl, thst);
                        s507u_f[c] = 0;
                    }
                }
                s507u_wasp[c] = (uint8_t)pk;
            }
        }
        {   /* #199 C507 r3 test aid (CHI_C507_LOG=1): a car leaving PARKED / EMPTY -> its Driver 2 states, then every 60 frames while it
             * stands (wheel speed 0) unparked: what keeps an unparked car (lit) standing */
            static int lg = -1; static int8_t was[23]; static uint16_t cnt[23];
            if (lg < 0) { const char* e = getenv("CHI_C507_LOG"); lg = e && *e == '1'; }
            if (lg && c < 23u) {
                int pk = thst == 3 && (ctrl == 5 || ctrl == 7);
                int ws = (int)psx_mod_read_word(car + 0x104u);
                if (was[c] && !pk) { cnt[c] = 0; fprintf(stdout, "driver.chicago: C507U f%u car %u unparked: ctrl %d thrust %d\n", (unsigned)fc, c, ctrl, thst); }
                else if (!pk && ws == 0 && cnt[c] < 20u && (fc % 60u) == 0u) {
                    cnt[c]++;
                    int yo = c129_yield_obst((int)c);
                    uint32_t oc = yo >= 0 && yo < 26 ? C129_CARS + (uint32_t)yo * 0x18Cu : 0u;
                    double ddx = oc ? (double)((int32_t)psx_mod_read_word(oc + 0x18u) - (int32_t)psx_mod_read_word(car + 0x18u)) : 0.0;
                    double ddz = oc ? (double)((int32_t)psx_mod_read_word(oc + 0x20u) - (int32_t)psx_mod_read_word(car + 0x20u)) : 0.0;
                    fprintf(stdout, "driver.chicago: C507U f%u car %u standing unparked: ctrl %d thrust %d steer %d thr %d brake %d | waits for car %d (rec st %d, model %d, ws %d, dist %d, mode %u)\n",
                            (unsigned)fc, c, ctrl, thst, steer, thrust, brake, yo,
                            yo >= 1 && yo <= 23 ? (int)psx_mod_read_byte(C129_REC + 0x50u * (uint32_t)(yo - 1) + 1u) : -1,
                            oc ? (int)psx_mod_read_byte(oc + 2u) : -1, oc ? (int)psx_mod_read_word(oc + 0x104u) : 0,
                            oc ? (int)sqrt(ddx * ddx + ddz * ddz) : -1, (unsigned)(yo >= 1 && yo <= 22 ? s_c3_mode[yo - 1] : 9u));
                }
                if (ws != 0) cnt[c] = 0;
                was[c] = (int8_t)pk;
            }
        }
        {   /* C507 test aid (devtest only): CHI_C507_TEST=<file>; when the runner writes "x z dir hold" there, the next parked
             * Driver 2 car is set at that D1 spot (C129's own placement c3_place: ground-relative y, at rest) and re-set every frame
             * while hold > 0 (a file "release" ends the hold): a parked car on a known slope, switch on or off */
            static int tp = -1, th, tc; static int32_t tx, tz, td; static const char* tf; static uint32_t tpf;
            if (tp < 0) { tf = getenv("CHI_C507_TEST"); tp = tf && *tf ? 0 : 3; }
            if (tp != 3 && fc != tpf) {
                tpf = fc;
                FILE* f = fopen(tf, "r");
                if (f) {
                    char w[16] = { 0 };
                    if (fscanf(f, "%15s", w) == 1 && strcmp(w, "release") == 0) th = 0;
                    else if (sscanf(w, "%d", &tx) == 1 && fscanf(f, "%d %d %d", &tz, &td, &th) == 3) { tp = 1; tc = 0; }
                    fclose(f); remove(tf);
                }
            }
            if ((tp == 1 && thst == 3 && ctrl == 5 && !tc) || (tc == (int)c && th > 0)) {
                c3_place(car, tx, tz, td, INT32_MIN);
                if (!tc) fprintf(stdout, "driver.chicago: C507 test: parked car %u set at %d %d dir %d (y %d) hold %d\n", c, (int)tx,
                                 (int)tz, (int)td, (int)psx_mod_read_word(car + 0x1Cu), th);
                tc = (int)c; tp = 0;
                if (th > 0) th--;
            }
        }
        psx_mod_write_word(car + 0xF4u, (uint32_t)steer);
        psx_mod_write_word(car + 0xF0u, (uint32_t)(thrust * thr / 100));
        psx_mod_write_word(car + 0xFCu, 0u);
        psx_mod_write_word(car + 0x100u, 0u);
        if (c400_on() && psx_mod_read_byte(car + 2u) == 5u) {
            /* C400 (beyond Driver 2, flagged): Driver 2's CivSteerAngle (civ_ai.c) returns the heading error to its look-ahead
             * point as the wheel angle, which suits a normal car's wheelbase; the long special (M33's limo, real box above)
             * then turns so wide on a right turn that its nose points at the cross traffic waiting at the light and both wait
             * for each other for good (SetUpCivCollFlags). Its wheel angle is scaled by its length / a normal car's (SPBZ / 520,
             * capped at full lock); CHI_C400_SGAIN=percent overrides (test aid) */
            static int sg = -2;
            if (sg == -2) { const char* e = getenv("CHI_C400_SGAIN"); sg = e && *e ? atoi(e) : -1; }
            int32_t bx, bz, g = sg;
            if (g < 0) { c400_box(c, car, &bx, &bz); g = bz > 520 ? bz * 100 / 520 : 100; }
            if (g != 100) {
                int s2 = steer * g / 100;
                if (s2 > 511) s2 = 511;
                if (s2 < -511) s2 = -511;
                psx_mod_write_word(car + 0xF4u, (uint32_t)s2);
            }
        }
        if (u2_c353_hold((int)c)) {                        /* C353 (#115): the chase path guard brakes this car (user rule) */
            psx_mod_write_word(car + 0xF0u, 0u); psx_mod_write_word(car + 0xFCu, 1u);
            psx_mod_write_byte(C129_REC + 0x50u * i + 0x15u, 1u);
        }
        {   /* C222 test aid: CHI_C129_LOGCAR=c = car c every frame (pos, heading, wheel speed, controls, Driver 2's brakeLength /
             * carPauseCnt) */
            static int lc = -2;
            if (lc == -2) { const char* e = getenv("CHI_C129_LOGCAR"); lc = e && *e ? atoi(e) : -1; }
            if (lc == (int)c || (lc == 99 && u2_rec_reserved((int)i))) {   /* 99 = a reserved D2 mission car (M33's limo, C400) */
                int cs, ts, rd, ln, ms, cd, pc, wa;
                c129_state((int)c, &cs, &ts, &rd, &ln, &ms);
                c129_dbg((int)c, &cd, &pc, &wa);
                fprintf(stdout, "driver.chicago: C129C f%u car %u x %d z %d h %d ws %d ctrl %d thr %d steer %d thrust %d brake %d coll %d pause %d dmg %d wa %d f0 %d road %#x lane %d\n",
                        (unsigned)fc, c, (int)psx_mod_read_word(car + 0x18u), (int)psx_mod_read_word(car + 0x20u),
                        (int)(psx_mod_read_word(car + 0xF8u) & 4095u), (int)psx_mod_read_word(car + 0x104u), cs, ts, steer, thrust, brake, cd, pc,
                        (int)(psx_mod_read_word(car + 0x17Cu) & 0xFFFFu), wa, (int)psx_mod_read_word(car + 0xF0u), rd, ln);
            }
        }
        static int lg = -1;
        if (lg < 0) { const char* e = getenv("CHI_C129_LOG"); lg = e && *e ? atoi(e) : 0; }
        if (lg > 0 && fc % (uint32_t)lg == 0u) {
            int cs, ts, rd, ln, ms;
            c129_state((int)c, &cs, &ts, &rd, &ln, &ms);
            int yo = c129_yield_obst((int)c);                  /* C576 (#192) test aid: the car a yielding car waits for */
            int vr576 = 0, dn576 = c129_dbg_node((int)c, &vr576);
            fprintf(stdout, "driver.chicago: C129 car %u ctrl %d thr %d road %#x lane %d max %d steer %d thrust %d ws %d spd %d brake %d x %d z %d yob %d st %d dn %d vr %d" "\n", c,
                    cs, ts, rd, ln, ms, steer, thrust, (int)psx_mod_read_word(car + 0x104u), (int)psx_mod_read_word(car + 0x108u), brake,
                    (int)psx_mod_read_word(car + 0x18u), (int)psx_mod_read_word(car + 0x20u), yo,
                    yo >= 1 && yo <= 22 ? (int)psx_mod_read_byte(C129_REC + 0x50u * (uint32_t)(yo - 1) + 1u) : yo == 23 ? 99 : -1,
                    dn576, vr576);
        }
    }
    {   /* C188 test aid: CHI_C129_DLOG=1 = one line per phase-3 frame (frame, CameraCnt, every driven car's guest state after
         * the controls were written), to diff a live run against its replay */
        static int dl = -1;
        if (dl < 0) { const char* e = getenv("CHI_C129_DLOG"); dl = e && *e == '1'; }
        if (dl) {
            char b[4096]; int k = snprintf(b, sizeof b, "driver.chicago: C129D f%u cam %d p %d %d y %d d %d q %d %d |", (unsigned)fc, s_c3_cam - 1,
                                           (int)psx_mod_read_word(C129_CARS + 0x18u), (int)psx_mod_read_word(C129_CARS + 0x20u),
                                           (int)psx_mod_read_word(C129_CARS + 0x1Cu), (int)psx_mod_read_word(C129_CARS + 0xF8u),
                                           (int)psx_mod_read_word(C129_CARS + 0x34u), (int)psx_mod_read_word(C129_CARS + 0x3Cu));
            for (uint32_t i = 0; i < 22u && k < 3900; i++) {
                if (s_c3_mode[i] != 2u) continue;
                uint32_t c = i + 1u, car = C129_CARS + c * 0x18Cu;
                int cs, ts, rd, ln, ms;
                c129_state((int)c, &cs, &ts, &rd, &ln, &ms);
                k += snprintf(b + k, sizeof b - (size_t)k, " %u:%d,%d,%d,%d,%d,%d,%d/%d", c, (int)psx_mod_read_word(car + 0x18u),
                              (int)psx_mod_read_word(car + 0x20u), (int)(psx_mod_read_word(car + 0xF8u) & 4095u), (int)psx_mod_read_word(car + 0x104u),
                              (int)psx_mod_read_word(car + 0xF4u), (int)psx_mod_read_word(car + 0xF0u), cs, ts);
            }
            fprintf(stdout, "%s\n", b);
            static int dc = -2, d0, d1;                       /* CHI_C129_DDUMP=car:from:to = that car's struct + record */
            if (dc == -2) { const char* e = getenv("CHI_C129_DDUMP"); dc = -1; if (e && sscanf(e, "%d:%d:%d", &dc, &d0, &d1) != 3) dc = -1; }
            if (dc >= 0 && (int)fc >= d0 && (int)fc <= d1) {
                uint32_t car = C129_CARS + (uint32_t)dc * 0x18Cu, rec = C129_REC + 0x50u * (uint32_t)(dc - 1);
                k = snprintf(b, sizeof b, "driver.chicago: C129DP f%u", (unsigned)fc);
                for (uint32_t o = 0; o < 0x18Cu; o += 4u) k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)psx_mod_read_word(car + o));
                for (uint32_t o = 0; dc > 0 && o < 0x50u; o += 4u) k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)psx_mod_read_word(rec + o));
                {   /* the ground the physics sees there: Driver 1 road-map cell, its surface pointer, the 4 map tables */
                    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
                    uint32_t cell = road_cell_fast(x, z), ty = (cell >> 16) & 0x3FFu;
                    k += snprintf(b + k, sizeof b - (size_t)k, " | cell %x surf %x tabs %x %x %x %x par %x", (unsigned)cell,
                                  (unsigned)(ty < 900u ? psx_mod_read_word(SURF_PTRS + 4u * ty) : 0u), (unsigned)psx_mod_read_word(RM_TABLES),
                                  (unsigned)psx_mod_read_word(RM_TABLES + 4u), (unsigned)psx_mod_read_word(RM_TABLES + 8u),
                                  (unsigned)psx_mod_read_word(RM_TABLES + 12u), (unsigned)psx_mod_read_word(RM_PARITY));
                }
                fprintf(stdout, "%s\n", b);
            }
        }
    }
    {   /* C284 test aid CHI_C284_LOG=1 (Infrastructure #82): Driver 2's parking (civ_ai.c CheckChangeLanes tryToPark ->
         * STOP_AT_NODE on a parking lane; AttemptUnPark -> DRIVE): counts, and every 150 frames each standing car (Driver 1
         * parked record state 1, Driver 2 PARKED / EMPTY / STOP_AT_NODE) with the Driver 2 lane under it (kind bit 0 parking
         * lane, bit 1 AI lane, -1 no straight / curve) */
        static int lg = -1; static int8_t prev[23]; static uint32_t parks, unparks;
        if (lg < 0) { const char* e = getenv("CHI_C284_LOG"); lg = e && *e == '1'; memset(prev, -1, sizeof prev); }
        if (lg) {
            for (uint32_t i = 0; i < 22u; i++) {
                uint32_t c = i + 1u;
                int cs, ts, rd, ln, ms;
                if (s_c3_mode[i] == 2u && c129_state((int)c, &cs, &ts, &rd, &ln, &ms)) {
                    if (prev[c] == 0 && cs == 8) {
                        uint32_t car = C129_CARS + c * 0x18Cu; int r2, l2;
                        int k = c129_lane_at(c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1), &r2, &l2);
                        parks++;
                        fprintf(stdout, "driver.chicago: C284 park f%u car %u lane kind %d (D2 lane %d)\n", (unsigned)fc, c, k, ln);
                    }
                    if ((prev[c] == 5 || prev[c] == 8) && cs == 0) {
                        unparks++;
                        fprintf(stdout, "driver.chicago: C284 unpark f%u car %u\n", (unsigned)fc, c);
                    }
                    prev[c] = (int8_t)cs;
                } else prev[c] = -1;
            }
            if (fc % 150u == 0u)
                for (uint32_t i = 0; i < 22u; i++) {
                    uint32_t c = i + 1u, rec = C129_REC + 0x50u * i, car = C129_CARS + c * 0x18Cu, st = psx_mod_read_byte(rec + 1u);
                    int cs = -1, ts = -1, rd, ln, ms;
                    if (st == 0u || psx_mod_read_byte(rec) != i) continue;
                    if (s_c3_mode[i] == 2u) c129_state((int)c, &cs, &ts, &rd, &ln, &ms);
                    if (!(st == 1u || (s_c3_mode[i] == 2u && (cs == 5 || cs == 7 || cs == 8)))) continue;
                    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
                    int r2 = -1, l2 = -1, k = c129_lane_at(c3_d2(x, 0), c3_d2(z, 1), &r2, &l2);
                    int32_t p0x = (int32_t)psx_mod_read_word(C129_CARS + 0x18u), p0z = (int32_t)psx_mod_read_word(C129_CARS + 0x20u);
                    fprintf(stdout, "driver.chicago: C284 stand f%u car %u st %u ctrl %d model %u cop %u kind %d road %#x lane %d D1 %d %d mode %u pend %u +B %02x dist %d\n", (unsigned)fc, c,
                            (unsigned)st, cs, (unsigned)psx_mod_read_byte(car + 2u), (unsigned)psx_mod_read_byte(rec + 5u), k, r2, l2, (int)x, (int)z,
                            (unsigned)s_c3_mode[i], (unsigned)s_c3_pend[i], (unsigned)psx_mod_read_byte(rec + 0xBu),
                            (int)sqrt((double)(x - p0x) * (x - p0x) + (double)(z - p0z) * (z - p0z)));   /* #199 C284 r2: host mode / distance */
                }
            if (fc % 1800u == 0u) fprintf(stdout, "driver.chicago: C284 stats parks %u unparks %u respawns %u\n", (unsigned)parks, (unsigned)unparks, (unsigned)s_c284_respawns);
        }
    }
    {   /* Driver 2 states seen (ctrlState x thrustState), for the periodic line */
        static uint32_t hist[10][8];
        for (uint32_t i = 0; i < 22u; i++) {
            int cs, ts, rd, ln, ms;
            if (s_c3_mode[i] == 2u && c129_state((int)(i + 1u), &cs, &ts, &rd, &ln, &ms) && cs >= 0 && cs < 10 && ts >= 0 && ts < 8) hist[cs][ts]++;
        }
        if (s_c3_frames % 1800u == 0u) {
            char b[256]; int k = 0;
            for (int cs = 0; cs < 10; cs++) for (int ts = 0; ts < 8; ts++)
                if (hist[cs][ts] && k < 230) k += snprintf(b + k, sizeof b - (size_t)k, " c%d/t%d:%u", cs, ts, (unsigned)hist[cs][ts]);
            b[k] = 0;
            fprintf(stdout, "driver.chicago: C129 states (car-frames, ctrl/thrust):%s\n", b);
            memset(hist, 0, sizeof hist);
        }
    }
    if (s_c3_frames % 1800u == 0u) {
        int n = 0;
        for (uint32_t i = 0; i < 22u; i++) n += s_c3_mode[i] == 2u;
        unsigned lr, la, lgr;
        c129_light_stats(&lr, &la, &lgr);
        fprintf(stdout, "driver.chicago: C129 driven %d, spawns fed %u / adopted %u, moved %u, again %u, resyncs %u, gave up %u, "
                "light junction entries red %u / amber %u / green %u, horns %u, C184 fed %u, C261 cops %u / re-adopted %u\n", n,
                s_c3_fed, s_c3_adopted, s_c3_pings, s_c3_repings, s_c3_resyncs, s_c3_gaveup, lr, la, lgr, (unsigned)s_c129_honks, (unsigned)s_c184_fed,
                (unsigned)s_c261_cops, (unsigned)s_c261_readopt);
    }
    s_c3_city = city;
}
