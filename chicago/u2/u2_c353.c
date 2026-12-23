/* C353 (Infrastructure #115, 11.11.): the traffic of a Driver 2 chase / tail mission (CHI_C353=1, runtime, default OFF until
 * its build-wip window; inside CHI_U2). #included by u2_plugin.c after the chase section (uses s_u2, s_u2w*, u2_chase_*,
 * u2_rec_live, u2_rec_reserved, c3_box, u2_to_d1 / u2_to_d2).
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C), what it does for the traffic of a stream chase (M2 / 4 / 6 / 10 / 11 / 13 / 18 / 19 /
 * 26 / 38 - the car targets of type 3 with CARTARGET_FLAG_RANDOMCHASE):
 *  - cutscene.c TriggerChase -> TriggerInGameCutsceneSystem(gRandomChase): PingOutAllCivCarsAndCopCars + InitCivCars (civ_ai.c:
 *    frameStart = CameraCnt, cookieCount 0, PingBufferPos 0 - Random2 is RAND((CameraCnt - frameStart)^2), convert.c), the
 *    stationary target car is replaced by the stream car, and `if (player_id == CutsceneStreamIndex)` MainPlayer.spoolXZ /
 *    worldCentreCarId = the CHASE car: players.c then keeps spoolXZ on it every frame (until mission.c SetConfusedCar).
 *  - main.c: while gInGameChaseActive, PingInCivCar(15900) is tried 10 times per frame; civ_ai.c PingInCivCar takes the
 *    position from the CUT sub's stored PingBuffer (replays.c IsPingInfoAvailable: gUseStoredPings && gInGameChaseActive;
 *    GetPingInfo: the next PING_PACKET {frame, carId, cookieCount} once CameraCnt - frameStart >= frame) - the cookie's angle
 *    (cookieCount x 4096 / 44, ring PINGIN_DIST_MULT 8 x 2048) round the world centre = the chase car; lane / model / palette by
 *    Random2 (frame-relative) as every ping-in; the maxCivCars - 1 limit is off during a chase. CheckPingOut: 24000 from the
 *    world centre. So the traffic of a chase is the RECORDED traffic round the chase car, the same in every run (the user's
 *    'always the same traffic', 11.11.) and independent of where the player is.
 *  - handling.c CheckCarToCarCollisions: the stream car (CONTROL_TYPE_CUTSCENE) has infinite mass; civ_ai.c SetUpCivCollFlags
 *    brakes civilians for it like for any car. Driver 2 has NO rule that keeps traffic off the chase car's path: its recorded
 *    pings are only the traffic the chase was recorded with.
 * Ours (port): at TriggerChase (u2_chase_start) PingOutAllCivCarsAndCopCars (u2_ping_out_civs: civilians and the mission's
 * civilian cars, as #87 / #99; Driver 1's cops stay), the frame base = the game frame at the chase start; while the stream
 * runs (cs_state 1) Driver 1's spawn picker gets its point from the ping buffer round the chase car (driver_chicago.c
 * c129_spawn_pick_entry -> u2_c353_spawn, the C129 core's PingIn with the packet's cookie, Random2 frame-relative), C129's
 * ping-out distance is measured from the chase car (u2_c353_centre); no packet due = no spawn (Driver 2: GetPingInfo -1).
 * User rule beyond Driver 2 (11.11.: 'the AI car must NEVER touch a traffic car'): a path guard. The chase car's own future is
 * known (the stream through Driver 2's physics = u2_carsim, deterministic): a host trajectory cache from the live sim state
 * (rebuilt when the live car leaves it: rewind / bridges), and every frame each traffic car's straight-line future (its
 * velocity) and its standing spot are tested against the chase path over the next C353_H frames: a conflict -> the car is
 * pinged out when the player cannot see it (Driver 1's despawn), else it brakes (handbrake, thrust 0; u2_c353_hold from the
 * C129 control writer); a visible car standing in the path within C353_NOW frames goes too (last resort, logged). New spawns
 * inside the path corridor are refused (u2_c353_spawn_ok). Contacts of any traffic car with the chase car are counted
 * (status +0x9C low half; outs / holds in the state) and logged ('C353 contact').
 * Host-only (M8): the trajectory cache and the guard (PS1 path: the same sim stepped ahead in guest code, a short ring);
 * the ping-buffer part is plain integer code over the CUT file the PS1 build already reads. */
int chi_c204_left_car(void);   /* c204_plugin.c */
static int c353_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C353"); v = !(e && *e == '0'); } return v; }
static int c353_guard_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C353_GUARD"); v = !(e && *e == '0'); } return v; }   /* (inside CHI_C353; =0: Driver 2's chase traffic only) */
#define C353_H     120          /* frames of the chase path tested against a moving traffic car */
#define C353_HS    150          /* ... against a standing / slow one (its spot) */
#define C353_NOW   25           /* a visible car standing in the path this close in time goes anyway */
#define C353_R     1250         /* D1: centre distance that counts as a conflict (two half lengths ~700 + margin) */
#define C353_CORR  1500         /* D1: spawn corridor half width round the chase path */
static int32_t* s_c353_tr;      /* the chase car's D2 x / z per sim frame from s_c353_f0 */
static int s_c353_n, s_c353_f0 = -1, s_c353_mis = -1;
static uint32_t s_c353_hold[23];   /* game frame | 1 a car was told to brake */
static uint8_t s_c353_touch[23];

/* C352 (#115, CHI_C352): Driver 1's record pool (free stack 0x80099AF0, in use 0x80096FC4) must never list a live record in
 * its free part: its despawn FUN_80017C50 pushes the record without checking it is in use, so a record freed twice sits on the
 * stack twice and the spawner hands it out while the car still lives - M2's chase car record was handed to a fresh parked
 * spawn (model 2) at stream frame ~400 and the chase writes moved that car on (the drawn car changed under the arrow). Once per
 * frame (after the physics, before Driver 1's next dispatcher; and in the spawn picker): a live record or a duplicate in the
 * free part is taken out of it (logged). */
static int c352_on(void);   /* (u2_cutplay.c) */
static void u2_pool_sanity(const char* where) {
    if (!c352_on() || !s_u2_run) return;
    uint32_t n = psx_mod_read_word(U2_POOL_USED);
    if (n > (uint32_t)U2_NTRAFFIC) return;
    uint32_t seen = 0;
    for (uint32_t j = n; j < (uint32_t)U2_NTRAFFIC; j++) {
        uint32_t r = psx_mod_read_byte(U2_POOL_STACK + j);
        int dup = r < 32u && (seen >> r & 1u);
        int bad = r >= (uint32_t)U2_NTRAFFIC || psx_mod_read_byte(U2_REC(r) + 1u) != 0u || dup;
        if (r < 32u) seen |= 1u << r;
        if (!bad) continue;
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C352 f%u pool: record %u in the free part (state %u%s) taken out (%s)\n",
                              (unsigned)psx_mod_read_word(U2_FRAME), (unsigned)r, r < (uint32_t)U2_NTRAFFIC ? psx_mod_read_byte(U2_REC(r) + 1u) : 0u,
                              dup ? ", twice" : "", where);
        n = psx_mod_read_word(U2_POOL_USED);
        psx_mod_write_byte(U2_POOL_STACK + j, psx_mod_read_byte(U2_POOL_STACK + n));
        psx_mod_write_byte(U2_POOL_STACK + n, (uint8_t)r);
        psx_mod_write_word(U2_POOL_USED, n + 1u);
        return;                                               /* (one per call: the indices moved) */
    }
}
/* TriggerChase (u2_chase_start, after the stream car is set up): InitCivCars + PingOutAllCivCarsAndCopCars + the ping buffer */
static void c353_chase_start(uint32_t off, uint32_t size, int32_t streamsz) {
    s_u2.c353_fc0 = 0; s_u2.c353_ppos = 0; s_u2.c353_poff = 0;
    if (!c353_on() || !s_u2w_cut) return;
    uint32_t p = off + 284u + 56u + (((uint32_t)streamsz + 3u) & ~3u) + 36u * 60u;   /* streams, PLAYBACKCAMERA[60], PING_PACKET[400] */
    if (p + 4u * 400u > off + size || p + 4u * 400u > (uint32_t)s_u2w_cutn) {
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C353 chase sub has no ping buffer (%u + 1600 > %u)\n", (unsigned)(p - off), (unsigned)size);
        return;
    }
    s_u2.c353_poff = (int32_t)p;
    s_u2.c353_fc0 = (int32_t)psx_mod_read_word(U2_FRAME) + 1;
    /* PingOutAllCivCarsAndCopCars: the civilians only - every mission car stays (Driver 2's intro-kept cars are not CIV_AI
     * cars there: SetNullPlayerDontKill; u2_ping_out_civs also pinged out M6's kept cars = Tanner's car, M6 lost at once);
     * Driver 1's cops stay (they pursue the player) */
    int n = 0;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        uint32_t r = U2_REC(k - 1);
        uint8_t st = psx_mod_read_byte(r + 1u), m = psx_mod_read_byte(r + 0x10u) & 7u;
        if (!u2_rec_live(k) || st < 1 || st > 10 || m < 2 || m > 5 || psx_mod_read_byte(r + 5u) || u2_rec_reserved(k - 1)
            || chi_c204_left_car() == k || k == s_u2.cs_slot) continue;
        uint32_t nu = psx_mod_read_word(U2_POOL_USED);
        if (nu == 0u) break;
        chi_d1_free_cop_slot(k - 1);                    /* C417 (#142) */
        psx_mod_write_byte(r + 1u, 0); psx_mod_write_byte(r + 8u, 0);
        psx_mod_write_word(U2_POOL_USED, nu - 1u);
        psx_mod_write_byte(U2_POOL_STACK + nu - 1u, (uint8_t)(k - 1));
        n++;
    }
    s_c353_f0 = -1;                                           /* the path cache is built from the live car */
    memset(s_c353_touch, 0, sizeof s_c353_touch);
    int np = 0;
    for (int i = 0; i < 400; i++) { const uint8_t* q = s_u2w_cut + p + 4u * (uint32_t)i; if (u2w_le16(q) != -1 && (int8_t)q[2] != -1) np++; }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C353 f%d chase traffic: %d civilians pinged out, %d stored pings (world centre = the chase car)\n",
                          (int)s_u2.frame, n, np);
}
static int c353_active(void) {
    return c353_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.c353_fc0 > 0 && s_u2.cs_state == 1 && !s_u2.over
           && s_u2.cs_slot >= 1 && u2_rec_live(s_u2.cs_slot);
}
/* players.c: MainPlayer.spoolXZ = car_data[worldCentreCarId] = the chase car (D2 units) */
int u2_c353_centre(int* x2, int* z2) {
    if (!u2_on() || !s_u2_guest || !c353_active()) return 0;
    uint32_t c = U2_CAR(s_u2.cs_slot);
    *x2 = u2_to_d2((int32_t)psx_mod_read_word(c + 0x18u), 0); *z2 = u2_to_d2((int32_t)psx_mod_read_word(c + 0x20u), 1);
    return 1;
}
/* replays.c GetPingInfo for Driver 1's spawn picker: -1 = no chase (the normal ping-in round the player), 0 = chase, no packet
 * due (no spawn this time), 1 = a packet: the chase car (D2) as the base, its cookie, the frame-relative Random2 frame */
int u2_c353_spawn(int* bx2, int* bz2, int* rel, int* cookie) {
    if (!u2_on() || !s_u2_guest) return -1;
    u2_pool_sanity("spawn picker");
    u2_state_load();
    /* civ_ai.c PingInCivCar: 'if (gInGameCutsceneActive != 0) return 0' - no civilian pings in while an in-game cutscene plays
     * (#99 C317 notes: ours kept spawning through the intro / mid-mission cutscenes, then pinged them out at the end) */
    if (c353_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.kp_state == 2) return 0;
    if (!c353_active()) return -1;
    int32_t fr = (int32_t)psx_mod_read_word(U2_FRAME) - (s_u2.c353_fc0 - 1);
    while (s_u2.c353_ppos < 400) {
        const uint8_t* q = s_u2w_cut + s_u2.c353_poff + 4u * (uint32_t)s_u2.c353_ppos;
        int fq = (uint16_t)u2w_le16(q), car = (int8_t)q[2];
        if (fq != 0xFFFF && fr < fq) return 0;                /* not yet (CameraCnt - frameStart < pp->frame) */
        s_u2.c353_ppos++;
        if (fq == 0xFFFF || car == -1) continue;              /* (an invalid packet: consumed, no car) */
        *cookie = (int8_t)q[3]; *rel = fr;
        u2_state_store();
        return u2_c353_centre(bx2, bz2) ? 1 : 0;
    }
    u2_state_store();
    return 0;                                                 /* the buffer is spent: Driver 2 pings in nothing more */
}

/* ---- the path guard (user rule beyond Driver 2) ------------------------------------------------------------------------ */
static void c353_build(void) {
    const U2SimCar* live = &s_u2.cs_car;
    int left = s_u2.cs_length - live->frames + 60;
    if (left < 2) left = 2;
    if (left > 6000) left = 6000;
    free(s_c353_tr);
    s_c353_tr = (int32_t*)malloc(sizeof(int32_t) * 2u * (size_t)(left + 1));
    s_c353_n = 0; s_c353_f0 = -1;
    if (!s_c353_tr) return;
    static U2SimCar car;
    static int32_t smash[64], nsmash;
    car = *live;
    memcpy(smash, s_u2.cs_smash, sizeof smash); nsmash = s_u2.cs_nsmash;
    U2SimWorld w;
    u2_chase_bridges();
    s_u2w.smash_ids = smash; s_u2w.smash_n = &nsmash; s_u2w.smash_max = 64; s_u2w.smash_ring = c446_ring();   /* C446 */
    u2w_bind(&s_u2w, &w, 1);
    w.wetness = u2_hdr(&s_u2)[H_WEATHER] == 1 ? 7000 : 0;
    U2Stream st = { s_u2w_cut + s_u2.cs_rec_off, s_u2.cs_rec_n, s_u2.cs_length };
    s_c353_f0 = car.frames;
    for (int i = 0; i <= left; i++) {
        if (i) { u2sim_step(&car, &st, &w); u2sim_effects(&car); }
        s_c353_tr[2 * i] = car.where.t[0]; s_c353_tr[2 * i + 1] = car.where.t[2];
        s_c353_n = i + 1;
    }
    s_c353_mis = s_u2.mission;
}
/* the chase car's D1 position i sim frames ahead (0 = now); 0 = beyond the cache */
static int c353_path(int i, int32_t* x1, int32_t* z1) {
    if (c386_active() && s_c386_p) {                         /* C386 (#125): the route ahead of the REAL car (its matched spot) */
        int j = c386_base_frame() - s_c386_f0 + i;
        if (j < 0 || j >= s_c386_n) return 0;
        *x1 = s_c386_p[j].x; *z1 = s_c386_p[j].z;
        return 1;
    }
    int k = s_u2.cs_car.frames - s_c353_f0 + i;
    if (!s_c353_tr || k < 0 || k >= s_c353_n) return 0;
    *x1 = u2_to_d1(s_c353_tr[2 * k], 0); *z1 = u2_to_d1(s_c353_tr[2 * k + 1], 1);
    return 1;
}
static int c353_cache_ok(void) {
    int k = s_u2.cs_car.frames - s_c353_f0;
    if (!s_c353_tr || s_c353_mis != s_u2.mission || k < 0 || k >= s_c353_n) return 0;
    return abs(s_c353_tr[2 * k] - s_u2.cs_car.where.t[0]) < 32 && abs(s_c353_tr[2 * k + 1] - s_u2.cs_car.where.t[2]) < 32;
}
/* 1 = the player could see a car at (x, z) D1: the view from 1600 behind the player's car along its heading (car 0, not the
 * camera words: a Quick Replay / the director move the camera, the decision must replay bit-exact) */
static int c353_visible(int32_t x, int32_t z) {
    double h = (psx_mod_read_word(U2_CAR0 + 0xF8u) & 4095u) * (3.14159265358979 / 2048.0), sh = sin(h), ch = cos(h);
    double cx = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u) - 1600.0 * sh, cz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u) - 1600.0 * ch;
    double dx = x - cx, dz = z - cz;
    double fwd = dx * sh + dz * ch, lat = dx * ch - dz * sh;
    if (fabs(dx) + fabs(dz) > 30000.0) return 0;              /* Driver 1's car draw list: Manhattan < 27000 (+ margin) */
    if (fwd < -800.0) return 0;
    return fabs(lat) < fwd * 0.9 + 1500.0;                    /* the view cone (~42 deg each side) + a car's width */
}
/* C451 (Infrastructure #154, user probe 53 'traffic cars vanish in front of the chased car'; log 19 'pinged out (chase path'):
 * user rule (beyond Driver 2, which has no path guard and pings out by distance from the world centre only): a car the player
 * can see is NEVER deleted, and cars must not be spawned on the chase path in the first place. Causes in #115's guard:
 * (1) c353_visible stops at Manhattan 30000 from the player's car, but with Extra draw Driver 1's car list draws to 44000
 *     (XCAR 0x800939C8 = limit ^ 27000, C300): the cars ahead of a chase car 10-20k in front were 'not visible' and went;
 * (2) the 42-degree cone from 1600 behind the car misses a camera that lags in a turn / swings;
 * (3) 'VISIBLE: last resort' pinged out a visible car standing in the path within 25 frames on purpose;
 * (4) spawns were refused only within 1500 of the next 300 frames of the path; recorded pings further along the route (and
 *     C436's extras) still landed on it and were pinged out later, often in view;
 * (5) C129's world-centre ping-out (24000 D2 from the chase car, D2's CheckPingOut) also took cars next to the player.
 * CHI_C451=1 (runtime, default OFF; inside CHI_C353): c451_visible = Driver 1's own car-list limit (+4000) with a 50-degree cone
 * from 3000 behind the player's car plus everything within 9000 of it (car 0 words only: replay-safe like #115's test); a visible
 * conflicting car is held (braked), never pinged out (no last resort: if it stands in the path the chase car meets it, as in
 * Driver 2, where the stream car shoves it with infinite mass); spawns are refused within CHI_C451_CORR (1500 = #115's corridor;
 * 2000 cost ~15 % of C436's density on M2) of the chase route over the next CHI_C451_H (600, #115: 300) frames (route loops); C129's world-centre ping-out skips a car the player can see (it goes once out of view).
 * Host-only like #115's guard (M8). */
static int c451_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C451"); v = e && *e == '1'; } return v; }
static int s_c451_kept, s_c451_refused;
static int c451_visible(int32_t x, int32_t z) {
    int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int32_t lim = (int32_t)(27000u ^ psx_mod_read_word(0x800939C8u));   /* Driver 1's car-list limit (C300 XCAR) */
    if (lim < 27000 || lim > 60000) lim = 27000;
    double dx = (double)x - px, dz = (double)z - pz;
    if (fabs(dx) + fabs(dz) > lim + 4000.0) return 0;
    if (dx * dx + dz * dz < 9000.0 * 9000.0) return 1;              /* round the player: a swinging / look-back camera */
    double h = (psx_mod_read_word(U2_CAR0 + 0xF8u) & 4095u) * (3.14159265358979 / 2048.0), sh = sin(h), ch = cos(h);
    double ex = dx + 3000.0 * sh, ez = dz + 3000.0 * ch;
    double fwd = ex * sh + ez * ch, lat = ex * ch - ez * sh;
    if (fwd < -800.0) return 0;
    return fabs(lat) < fwd * 1.2 + 2500.0;                           /* ~50 degrees each side + a car's length */
}
/* SAT of two Driver 1 car boxes (u2_lead_contact's test for any pair), margin m */
static int c353_contact(int a_k, int b_k, double m) {
    uint32_t a = U2_CAR(a_k), b = U2_CAR(b_k);
    int32_t ax, az, bx, bz;
    c3_box((uint32_t)a_k, a, &ax, &az); c3_box((uint32_t)b_k, b, &bx, &bz);
    double px = (int32_t)psx_mod_read_word(a + 0x18u), pz = (int32_t)psx_mod_read_word(a + 0x20u);
    double qx = (int32_t)psx_mod_read_word(b + 0x18u), qz = (int32_t)psx_mod_read_word(b + 0x20u);
    if (fabs(qx - px) + fabs(qz - pz) > 4000.0) return 0;
    double ha = (psx_mod_read_word(a + 0xF8u) & 4095u) * (3.14159265358979 / 2048.0), hb = (psx_mod_read_word(b + 0xF8u) & 4095u) * (3.14159265358979 / 2048.0);
    double ex[2] = { ax + m, bx + m }, ez[2] = { az + m, bz + m }, h[2] = { ha, hb }, dx = qx - px, dz = qz - pz;
    for (int i = 0; i < 2; i++)
        for (int ax2 = 0; ax2 < 2; ax2++) {
            double ux = ax2 ? cos(h[i]) : sin(h[i]), uz = ax2 ? -sin(h[i]) : cos(h[i]), r = 0;
            for (int j = 0; j < 2; j++) {
                double lx = sin(h[j]), lz = cos(h[j]), wx = cos(h[j]), wz = -sin(h[j]);
                r += fabs(ux * lx + uz * lz) * ez[j] + fabs(ux * wx + uz * wz) * ex[j];
            }
            if (fabs(ux * dx + uz * dz) > r) return 0;
        }
    return 1;
}
static void c353_ping_out(int k) {                           /* Driver 1's despawn FUN_80017C50 (C204 d1_despawn) */
    uint32_t r = U2_REC(k - 1), n = psx_mod_read_word(U2_POOL_USED);
    if (n == 0u) return;
    chi_d1_free_cop_slot(k - 1);                            /* C417 (#142) */
    psx_mod_write_byte(r + 1u, 0); psx_mod_write_byte(r + 8u, 0);
    psx_mod_write_word(U2_POOL_USED, n - 1u);
    psx_mod_write_byte(U2_POOL_STACK + n - 1u, (uint8_t)(k - 1));
}
/* one game frame (u2_frame_entry, after the chase step and the pre-physics write; before C129's control writer) */
static int c353_count_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C353_COUNT"); v = e && *e == '1'; } return v; }   /* test aid: count contacts with C353 off too */
static void c353_frame(void) {
    if (!c353_active() && !(c353_count_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.cs_state == 1 && !s_u2.over
                             && s_u2.cs_slot >= 1 && u2_rec_live(s_u2.cs_slot))) return;
    uint32_t fc = psx_mod_read_word(U2_FRAME);
    int cs = s_u2.cs_slot;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {                  /* contacts first (the state the last physics step left) */
        if (k == cs || !u2_rec_live(k) || u2_rec_reserved(k - 1)) { s_c353_touch[k] = 0; continue; }
        int t = c353_contact(cs, k, 0.0);
        if (t && !s_c353_touch[k]) {
            int cop = psx_mod_read_byte(U2_REC(k - 1) + 5u) != 0;   /* (a pursuing cop is not traffic: logged, not counted) */
            if (!cop) s_u2.c353_contacts++;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C353 f%d contact: %s car %d (model %d) touched the chase car %d (stream frame %d)\n",
                                  (int)s_u2.frame, cop ? "COP" : "traffic", k, psx_mod_read_byte(U2_REC(k - 1) + 0x10u), cs, (int)s_u2.cs_car.frames);
        }
        s_c353_touch[k] = (uint8_t)t;
    }
    if (s_u2_guest) psx_mod_write_word(s_u2_guest + 0x9Cu, (uint32_t)(s_u2.c353_contacts & 0xFFFF) | (uint32_t)(s_u2.c353_outs & 0xFFF) << 16 | (uint32_t)(s_u2.c353_holds & 0xF) << 28);
    if (u2_log() && s_u2.cs_car.frames % 150 == 75) {         /* test aid: the traffic round the chase car (runs compared) */
        char b[1024]; int n = snprintf(b, sizeof b, "driver.chicago: U2 C353 traffic sf%d:", (int)s_u2.cs_car.frames);
        int32_t ox = (int32_t)psx_mod_read_word(U2_CAR(cs) + 0x18u), oz = (int32_t)psx_mod_read_word(U2_CAR(cs) + 0x20u);
        for (int k = 1; k <= U2_NTRAFFIC && n < 960; k++) {
            if (k == cs || !u2_rec_live(k)) continue;
            int32_t dx = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u) - ox, dz = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u) - oz;
            if (abs(dx) + abs(dz) > 40000) continue;
            n += snprintf(b + n, sizeof b - (size_t)n, " %d:%d,%d,m%d", k, (int)dx, (int)dz, psx_mod_read_byte(U2_REC(k - 1) + 0x10u));
        }
        fprintf(stdout, "%s\n", b);
    }
    if (!c353_active() || !c353_guard_on()) return;
    if (!(c386_active() && s_c386_p) && !c353_cache_ok()) c353_build();   /* (C386: its route serves c353_path) */
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        if (k == cs || !u2_rec_live(k) || u2_rec_reserved(k - 1)) continue;
        /* (the car Tanner left; Driver 1's cops: they pursue the player - pinging them out made Driver 1 send them again and
         * again (M11: 105 ping-outs in 40 s, the pursuit broken); Driver 2's cops ram a chase car the same way) */
        if (chi_c204_left_car() == k || psx_mod_read_byte(U2_REC(k - 1) + 5u)) continue;
        const int cop = 0;
        uint32_t c = U2_CAR(k);
        int32_t qx = (int32_t)psx_mod_read_word(c + 0x18u), qz = (int32_t)psx_mod_read_word(c + 0x20u);
        int32_t vx = (int32_t)psx_mod_read_word(c + 0x40u) >> 12, vz = (int32_t)psx_mod_read_word(c + 0x48u) >> 12;
        int tm = -1, ts = -1;
        for (int i = 0; i <= C353_HS && (tm < 0 || ts < 0); i++) {
            int32_t px, pz;
            if (!c353_path(i, &px, &pz)) break;
            if (ts < 0 && llabs((int64_t)px - qx) < C353_R && llabs((int64_t)pz - qz) < C353_R
                && (int64_t)(px - qx) * (px - qx) + (int64_t)(pz - qz) * (pz - qz) < (int64_t)C353_R * C353_R) ts = i;
            if (tm < 0 && i <= C353_H) {
                int64_t mx = (int64_t)qx + (int64_t)vx * i - px, mz = (int64_t)qz + (int64_t)vz * i - pz;
                if (mx * mx + mz * mz < (int64_t)C353_R * C353_R) tm = i;
            }
        }
        if (tm < 0 && ts < 0) continue;
        int vis = c451_on() ? c451_visible(qx, qz) : c353_visible(qx, qz);
        if (cop && vis) continue;                             /* (Driver 1's pursuit: no hold, no visible pop) */
        if (c451_on() && vis && ts >= 0 && ts <= C353_NOW && !(s_c353_hold[k] & 1u)) {
            s_c451_kept++;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C451 f%d car %d kept (VISIBLE, in the chase path in %d / %d frames): held, not pinged out\n",
                                  (int)s_u2.frame, k, tm, ts);
        }
        if (!vis || (!c451_on() && ts >= 0 && ts <= C353_NOW)) {
            c353_ping_out(k);
            s_u2.c353_outs++;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C353 f%d car %d pinged out (chase path in %d / %d frames%s)\n", (int)s_u2.frame, k,
                                  tm, ts, vis ? ", VISIBLE: last resort" : "");
        } else {
            if (!(s_c353_hold[k] & 1u)) {
                s_u2.c353_holds++;
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 C353 f%d car %d holds (chase path in %d / %d frames)\n", (int)s_u2.frame, k, tm, ts);
            }
            s_c353_hold[k] = fc | 1u;
        }
    }
    for (int k = 1; k <= U2_NTRAFFIC; k++) if ((s_c353_hold[k] & 1u) && (s_c353_hold[k] | 1u) != (fc | 1u)) s_c353_hold[k] = 0;
    if (s_u2_guest) psx_mod_write_word(s_u2_guest + 0x9Cu, (uint32_t)(s_u2.c353_contacts & 0xFFFF) | (uint32_t)(s_u2.c353_outs & 0xFFF) << 16 | (uint32_t)(s_u2.c353_holds & 0xF) << 28);
}
/* C129's control writer (driver_chicago.c): 1 = brake car c this frame (handbrake, no thrust) */
int u2_c353_hold(int c) {
    if (!u2_on() || c < 1 || c > U2_NTRAFFIC || !(s_c353_hold[c] & 1u)) return 0;
    return (s_c353_hold[c] | 1u) == (psx_mod_read_word(U2_FRAME) | 1u);
}
/* the spawn picker: 0 = a ping-in point inside the chase path's corridor (refused; the user's rule), 1 = fine */
int u2_c353_spawn_ok(int x2, int z2) {
    if (!u2_on() || !s_u2_guest || !c353_active() || !c353_guard_on()) return 1;
    if (!(c386_active() && s_c386_p) && !c353_cache_ok()) c353_build();   /* (C386: its route serves c353_path) */
    int32_t x = u2_to_d1(x2, 0), z = u2_to_d1(z2, 1);
    static int h451 = -1, corr451 = 0;                        /* C451 (#154): the whole route ahead, a wider corridor */
    if (h451 < 0) { const char* e = getenv("CHI_C451_H"); h451 = e && atoi(e) > 0 ? atoi(e) : 600; e = getenv("CHI_C451_CORR"); corr451 = e && atoi(e) > 0 ? atoi(e) : C353_CORR; }
    int hz = c451_on() ? h451 : C353_HS * 2, step = c451_on() ? 3 : 2;
    int64_t corr = c451_on() ? corr451 : C353_CORR;
    for (int i = 0; i <= hz; i += step) {
        int32_t px, pz;
        if (!c353_path(i, &px, &pz)) break;
        if ((int64_t)(px - x) * (px - x) + (int64_t)(pz - z) * (pz - z) < corr * corr) {
            if (c451_on()) s_c451_refused++;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C353 f%d spawn at D2 (%d, %d) refused: the chase path in %d frames\n", (int)s_u2.frame, x2, z2, i);
            return 0;
        }
    }
    return 1;
}
/* C451 (#154): C129's world-centre ping-out (driver_chicago.c, D2 CheckPingOut 24000 from the chase car) keeps car c while the
 * player can see it (it goes once out of view) */
int u2_c451_keep(int c) {
    if (!u2_on() || !s_u2_guest || !c451_on() || !c353_active() || c < 1 || c > U2_NTRAFFIC) return 0;
    int v = c451_visible((int32_t)psx_mod_read_word(U2_CAR(c) + 0x18u), (int32_t)psx_mod_read_word(U2_CAR(c) + 0x20u));
    if (v && u2_log()) {
        static uint32_t lastf[23];
        uint32_t fc = psx_mod_read_word(U2_FRAME);
        if (fc - lastf[c] > 60u) { lastf[c] = fc; fprintf(stdout, "driver.chicago: U2 C451 f%d car %d beyond D2's 24000 of the chase car but in view: kept\n", (int)s_u2.frame, c); }
    }
    return v;
}
