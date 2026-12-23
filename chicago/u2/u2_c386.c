/* C386 / C389 (Infrastructure #125, 12.11.): Driver 2's mission AI cars as REAL Driver 1 cars driven by scripted controls
 * (CHI_C386, runtime, default ON inside CHI_U2 since #125's window 13.11.; =0 off). #included by u2_plugin.c before u2_c353.c (uses
 * s_u2, s_u2w*, u2_chase_*, u2_rec_live, u2_to_d1 / u2_to_d2, u2_lead_contact, c3_place, s_d2sf_sin / cos).
 *
 * The user (12.11.): "make the AI car a regular car controlled by controls (scripted still), not just a model being placed
 * there: it seems like a ghost car" / "NEVER use that ghost AI in any mission; use real cars with scripted driving just like
 * Driver 2" / "it has to work like in Driver 2 without special tricks to get around it".
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C):
 *  - cutscene.c TriggerChase -> TriggerInGameCutsceneSystem: the stationary target car is replaced by a stream car
 *    (InitPlayer, CONTROL_TYPE_CUTSCENE) at the stream's start; main.c: every frame replays.c cjpPlay gives it the next pad of
 *    the CUT sub's PADRECORD stream, handling.c ProcessCarPad turns the pad into wheel_angle / thrust / handbrake, and the car
 *    is a normal physics car (wheelforces.c StepOneCar, objcoll.c CheckScenaryCollisions, handling.c CheckCarToCarCollisions;
 *    infinite mass against other cars: c1InfiniteMass = CONTROL_TYPE_CUTSCENE). Same world, same physics as when the route was
 *    recorded -> the pads reproduce the route frame for frame. At the stream's length (or the hit budget, mission.c
 *    RegisterChaseHit -> SetConfusedCar) Get returns the handbrake pad: the car stops and is an ordinary car.
 *  - leadai.c (M14 / M28 / M34) drives its car with pads from the AI (ported by #90 onto a real Driver 1 car already).
 *  - civ_ai.c CreateCivCarWotDrivesABitThenStops (M7 vans): a civilian started at EVENT_CAR_SPEED 60, CivControl
 *    STOP_AT_NODE 5000 ahead (properVel = velRatio x distToNode), i.e. pads from the civilian controller.
 * Ours before (#79 / #98): the chase / tail car's Driver 1 car was MOVED to the Driver 2 sim's pose every frame (x / z / yaw /
 * velocity written before and after Driver 1's physics), the vans moved along their heading by the speed law: models placed,
 * no driving (wheels, suspension, tyre slip, contacts) = the user's 'ghost car'.
 * Why not Driver 2's pads on Driver 1's physics: Driver 1's StepOneCar is Driver 2's handling code (C129), but the world (our
 * converted collision at x1.32, the ground) and the car's numbers are not bit-identical: an open-loop pad stream drifts off its
 * route within seconds (#78 saw 1-unit differences grow into leaving the road). So the ROUTE stays Driver 2's (the stream
 * through Driver 2's physics = u2_carsim, bit-exact to REDRIVER2, #79 / #87: it keeps running as the reference, never drawn)
 * and a closed-loop scripted driver makes the pads for Driver 1's physics:
 *  - steering: pure pursuit on the route (look-ahead 700 + 9 x speed D1), turned into a wheel angle by the route's own steering
 *    response (calibrated from the reference: yaw rate per wheel angle x speed), changed by at most 64 a frame (ProcessCarPad's
 *    fast-steer step), +-511;
 *  - throttle / brake: the route's speed at the car's matched spot (braking ahead for the route's slower parts), plus the time
 *    lag behind Driver 2's car (catch up / wait), as thrust (D2 thrust x 1.32, #90's rule) - forward thrust for the speed,
 *    negative thrust = ProcessCarPad's brake;
 *  - unstuck: standing with throttle for 1.5 s -> reverse with the opposite lock for 1.3 s (leadai.c's reverse idea);
 *  - at the stream's end (or the hit budget) the reference stops on the handbrake pad, the car brakes to rest -> Driver 1's
 *    (cs_state 3), as before.
 * The car is a Driver 1 traffic record in state 10 (C129_STATE: Driver 1's handler empty, physics on), exactly like #90's lead
 * car: its own wheels, suspension, tyre slip, collisions with walls, traffic, cops and the player. Driver 1's car-car response
 * moves it like any car (Driver 2: infinite mass - Driver 1 has no per-car mass: a deviation, flagged in NOTES '#125').
 * Placement: once, at TriggerChase (Driver 2's InitPlayer at the stream start); never afterwards.
 * Everything that read the stream car's pose now reads the real car (the arrow, TAIL_TOOFAR / the ProxyBar distance, the
 * rubber band, C353's world centre and its path guard base, the chase hits).
 * State: U2State c386_* (guest memory: rewind / replays / save states); the reference route = a host cache rebuilt from the
 * live reference whenever it does not match (a pure function of mission / sub / start like C353's).
 * Host-only (M8): the route cache (PS1: the reference stepped ahead in a guest ring, as C353's note) and the steering-gain fit;
 * the controller itself is integer (ratan2, the sin table). */
static int c386_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C386"); v = !(e && *e == '0'); } return v; }   /* default ON inside CHI_U2 since #125's window 13.11. (=0 off) */
static int c386_logn(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C386_LOG"); v = e && *e ? atoi(e) : 0; } return v; }   /* test aid: a line every n frames */
/* Driver 2's steering grip for its hndType-0 / lead cars (Strategy 12.11.: port D2's rule). wheelforces.c GetFrictionScalesDriver1:
 * frontFS += (2 ab + ab) x 15 (ab = autoBrake, capped 13) for every car with hp[3] (hndType 0 = the player AND the chase / cutscene
 * cars, hndType 5 = lead cars) while it steers (handling.c ProcessCarPad: autoBrake++ while left / right is pressed, 0 otherwise).
 * Driver 1's StepOneCar has the same code (0x8001E010..0x8001E0C0) but lets only car ids 0 / 0x17 (the player, Driver 1's own
 * mission car) in. New 23 words in place (no cave): a car id other than 0 / 0x17 goes straight to the wheelspin / autoBrake /
 * wheel-speed tests - Driver 1 never gives such a car autoBrake > 0 (only ProcessCarPad FUN_8001FF24 increments car +0x17E, for
 * the player's car; StepOneCar 0x8001E99C and InitCar 0x8001B500 write -1 / 0), so Driver 1's cars run the exact old path; ids
 * 0 / 0x17 take Driver 1's original tests. The plugin writes autoBrake (+0x17E) only for C386's cars and the lead AI cars, in
 * Driver 2 missions. Exe group c386 (exe_patches.py, CHI_C386_EXE) = these words; test aid CHI_C386_GRIPRT=1 writes them at run
 * time (interpreted page, private tests only). */
static const uint32_t k_c386_grip_old[23] = {
    0x3C030009u, 0x8C6367F4u, 0x24020016u, 0x10620005u, 0x24020017u, 0x92A30000u, 0x00000000u, 0x10620005u, 0x00000000u, 0x8F820014u, 0x00000000u,
    0x10400021u, 0x00000000u, 0x8EA20100u, 0x00000000u, 0x1440001Du, 0x00000000u, 0x92A30000u, 0x00000000u, 0x10600003u, 0x24020017u, 0x14620017u,
    0x00000000u };
static const uint32_t k_c386_grip_new[23] = {
    0x92A30000u, 0x24020017u, 0x10620003u, 0x00000000u, 0x1460000Eu, 0x00000000u, 0x3C030009u, 0x8C6367F4u, 0x24020016u, 0x10620005u, 0x24020017u,
    0x92A30000u, 0x00000000u, 0x10620005u, 0x00000000u, 0x8F820014u, 0x00000000u, 0x1040001Bu, 0x00000000u, 0x8EA20100u, 0x00000000u, 0x14400017u,
    0x00000000u };
#define C386_GRIP_AT 0x8001E010u
static int c386_griprt(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C386_GRIPRT"); v = e && *e == '1'; } return v; }
/* 1 = StepOneCar has the grip words (exe group c386 or the run-time test write) */
static int c386_grip_state(void) {
    int nw = 1;
    for (int i = 0; i < 23; i++) if (psx_mod_read_word(C386_GRIP_AT + 4u * (uint32_t)i) != k_c386_grip_new[i]) { nw = 0; break; }
    return nw;
}
static void c386_grip_rt(int on) {
    if (!c386_griprt()) return;
    int nw = c386_grip_state(), od = 1;
    for (int i = 0; i < 23 && !nw; i++) if (psx_mod_read_word(C386_GRIP_AT + 4u * (uint32_t)i) != k_c386_grip_old[i]) { od = 0; break; }
    if (on && od && !nw) { for (int i = 0; i < 23; i++) psx_mod_write_code_word(C386_GRIP_AT + 4u * (uint32_t)i, k_c386_grip_new[i]);
                           fprintf(stdout, "driver.chicago: U2 C386 grip words written (run-time test)\n"); }
    if (!on && nw) for (int i = 0; i < 23; i++) psx_mod_write_code_word(C386_GRIP_AT + 4u * (uint32_t)i, k_c386_grip_old[i]);
}
/* ProcessCarPad's autoBrake for a Driver 2-driven car: ++ while steering (|wheel angle| >= 64 and not centring), else 0 */
static void c386_autobrake(uint32_t car, int32_t wa_new, int32_t wa_old, int ref_ab) {
    if (!c386_grip_state()) return;
    if (ref_ab >= 0) {                                         /* the route's own autoBrake (Driver 2's driver at this spot) */
        psx_mod_write_byte(car + 0x17Eu, (uint8_t)(ref_ab > 90 ? 90 : ref_ab)); return;
    }
    int32_t ab = (int8_t)psx_mod_read_byte(car + 0x17Eu);
    /* Driver 2's digital pad: a held left / right key keeps the wheel at +-352 and autoBrake climbing; an angle in between is a
     * tapped key (released between taps: autoBrake 0) -> 'steering' = the wheel held at the lock (test CHI_C386_ABLOCK) */
    static int ablock = -1;
    if (ablock < 0) { const char* e = getenv("CHI_C386_ABLOCK"); ablock = e && *e ? atoi(e) : 320; }
    int steer = (wa_new >= ablock && wa_new >= wa_old) || (wa_new <= -ablock && wa_new <= wa_old);
    (void)wa_old;
    ab = steer ? (ab < 0 ? 1 : ab + 1) : 0;
    if (ab > 90) ab = 90;
    psx_mod_write_byte(car + 0x17Eu, (uint8_t)ab);
}
/* Driver 2's infinite mass for the stream chase car (handling.c CheckCarToCarCollisions: c1InfiniteMass = CONTROL_TYPE_CUTSCENE)
 * until mission.c RegisterChaseHit's budget releases it (SetConfusedCar): exe group c386 part 2 (GlobalTimeStep's car-car pair:
 * t2 / a2 = 0 for the car whose id + 1 is IMW). The plugin keeps IMW = the chase car's id + 1 while the stream runs (cs_state 1)
 * and 0 otherwise (also at every level start: the word lives in the exe's R4 cave, never cleared by Driver 1). */
#define C386_IMW 0x80093EFCu
static int c386_mass_exe(void) { return psx_mod_read_word(0x8001C9ECu) == 0x0C024FB1u; }   /* jal MASS present */
static void c386_mass_set(int k) {
    if (!c386_mass_exe()) return;
    uint32_t want = k > 0 ? (uint32_t)k + 1u : 0u;
    if (psx_mod_read_word(C386_IMW) != want) psx_mod_write_word(C386_IMW, want);
}
#define C386_EXTRA 150                                       /* reference frames past the stream's length (the handbrake stop) */
typedef struct { int32_t x, z; int16_t dir, wa, thr; uint8_t hb, rv; int8_t ab, pad2[3]; int32_t y2; int16_t up, pad3; } C386Pt;   /* (+ y2 = Driver 2 y: C443) */   /* D1 x / z, D2 direction, wheel angle, thrust (D2), handbrake, reversing */
static C386Pt* s_c386_p;
static int s_c456_cn, s_c456_cc[8], s_c456_cr[8];              /* C456 (20) (#166): Driver 2's dead-stop crashes on the route (index, recovered) */
static int s_c386_n;
static int32_t s_c386_f0 = -1, s_c386_len = -1, s_c386_mis = -1, s_c386_sub = -1, s_c386_fcb = -1, s_c386_warned;
static double s_c386_g;                                      /* yaw (4096 units / frame) per (wheel angle x D1 speed / frame) */
#define C386_G_DEFAULT 0.0006                                /* (M2 / M4 fits; used when a route has too few steering frames) */

static int c353_visible(int32_t x, int32_t z);   /* (u2_c353.c) the view from behind the player's car */
static void c452_chase(int k, uint32_t car, int bi, int tnow, int32_t lat, int32_t x, int32_t z, int32_t* wa, int32_t* thr, int32_t* hb);   /* C452 (#155, u2_c452.c) */
static void c452_summary(void);
static int c452_mode(void);
static int c456_part(const char* n);                         /* C456 (#159 / #161, below) */
static int c456_mis(int part);                               /* C456 (#166, below) */
static uint32_t c448_wheelspin(int bi);                      /* C448 (#153, u2_c448.c): bit 2 = Driver 2's wheelspin of the route spot */
static int32_t c386_isqrt(int64_t v) {
    if (v <= 0) return 0;
    int64_t r = (int64_t)sqrt((double)v);
    while (r * r > v) r--;
    while ((r + 1) * (r + 1) <= v) r++;
    return (int32_t)r;
}
static int c386_active(void) {
    return c386_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.c386_on == 1 && (s_u2.cs_state == 1 || s_u2.cs_state == 2)
           && s_u2.cs_slot >= 1 && u2_rec_live(s_u2.cs_slot);
}
/* C129 (driver_chicago.c via u2_rec_lead): a car this module drives (never adopted / pinged as traffic) */
static int c386_owns(int k) {
    if (!c386_on() || !s_u2_run || s_u2.magic != U2_MAGIC || k < 1) return 0;
    if (s_u2.c386_on == 1 && (s_u2.cs_state == 1 || s_u2.cs_state == 2) && s_u2.cs_slot == k) return 1;
    for (int i = 0; i < s_u2.van_n && i < 8; i++) if (s_u2.van[i][0] == k && s_u2.c386_van[i]) return 1;
    return 0;
}
/* u2_chase_bridges at game frame fc (Chicago's leaves for the route's step at that frame, as the live chase step sees them) */
static void c386_bridges_at(int32_t fc) {
    s_u2w.bridges = u2_hdr(&s_u2)[H_CITY] == 0; s_u2w.ev_rot = s_u2w_evrot;
    memset(s_u2w_evrot, 0, sizeof s_u2w_evrot);
    if (!s_u2w.bridges || !c235_active()) return;
    for (int n = 0; n < 8; n++) {
        int32_t off = ((0x6EF3 >> (n & 31)) & 255) * 32 % 8000;
        for (int l = 0; l < 2; l++) {
            int32_t t = (int32_t)((((int64_t)off + fc) % 8000 + 8000) % 8000), r = 0;
            u2_bridge_timer_of(&s_u2, 2 * n + l, fc, &t);
            if (t <= 2600) { if (t > 1600) t = 2600 - t; else if (t > 1000) t = 1000; r = (4096 - (int32_t)s_u2w_rcs[(((t * 2048) / 1000) & 4095) * 2 + 1]) * 800 / 8192; }
            s_u2w_evrot[2 * n + l] = l ? -r : r;
        }
    }
}
#include "u2_c446.c"          /* C446 (#403): per-chase route corrections (CHI_C446, default OFF) */
/* the reference route: Driver 2's car through the stream from the live reference to the stream's length + C386_EXTRA */
static void c386_build(void) {
    const U2SimCar* live = &s_u2.c386_car0;                /* (from TriggerChase's state: the same route in every run, replay, rewind) */
    int left = s_u2.cs_length - live->frames + C386_EXTRA;
    if (left < 2) left = 2;
    if (left > 8000) left = 8000;
    free(s_c386_p);
    s_c386_p = (C386Pt*)malloc(sizeof(C386Pt) * (size_t)(left + 1));
    s_c386_n = 0; s_c386_f0 = -1;
    if (!s_c386_p) return;
    static U2SimCar car;
    static int32_t smash[64], nsmash;
    car = *live;
    memset(smash, 0, sizeof smash); nsmash = 0;               /* (TriggerChase: nothing smashed yet) */
    U2SimWorld w;
    c386_bridges_at(s_u2.c386_fc0);
    s_u2w.smash_ids = smash; s_u2w.smash_n = &nsmash; s_u2w.smash_max = 64; s_u2w.smash_ring = c446_ring();   /* C446 */
    u2w_bind(&s_u2w, &w, 1);
    w.wetness = u2_hdr(&s_u2)[H_WEATHER] == 1 ? 7000 : 0;
    U2Stream st = { s_u2w_cut + s_u2.cs_rec_off, s_u2.cs_rec_n, s_u2.cs_length };
    s_c386_f0 = car.frames;
    double num = 0, den = 0;
    for (int i = 0; i <= left; i++) {
        if (i) { c386_bridges_at(s_u2.c386_fc0 + i - 1); u2sim_step(&car, &st, &w); u2sim_effects(&car); }   /* (step i runs at TriggerChase's frame + i - 1) */
        C386Pt* p = &s_c386_p[i];
        p->x = u2_to_d1(car.where.t[0], 0); p->z = u2_to_d1(car.where.t[2], 1);
        p->dir = (int16_t)(car.direction & 4095); p->wa = (int16_t)car.wheel_angle; p->thr = (int16_t)car.thrust; p->hb = (uint8_t)car.handbrake;
        p->ab = (int8_t)car.autoBrake; p->y2 = car.where.t[1]; p->up = car.where.m[1][1];   /* (C443: Driver 2's own tilt here) */
        p->pad2[0] = (int8_t)car.wheelspin;                   /* C448 (#153): ProcessCarPad's wheelspin of this frame */
        p->rv = 0; p->pad2[1] = 0;                            /* (pad2[1]: C456 (17) roll-back = braking) */
        if (i >= 1) {                                         /* Driver 2's car reversing here (3-point turns: M6): moving against its heading */
            C386Pt* b = &s_c386_p[i - 1];
            int64_t mx = p->x - b->x, mz = p->z - b->z;
            int32_t hd = b->dir & 4095;
            b->rv = (uint8_t)(mx * mx + mz * mz > 9 && mx * s_d2sf_sin[hd] + mz * s_d2sf_cos[hd] < 0);
        }
        s_c386_n = i + 1;
        if (i >= 2) {                                         /* steering response of the route (frame i-1: its wheel angle, its yaw step) */
            const C386Pt *a = &s_c386_p[i - 2], *b = &s_c386_p[i - 1];
            double v = sqrt((double)(p->x - b->x) * (p->x - b->x) + (double)(p->z - b->z) * (p->z - b->z));
            int dd = ((p->dir - b->dir + 2048) & 4095) - 2048;
            if (abs(b->wa) >= 96 && v >= 40 && !b->hb && !a->hb) { double u = (double)b->wa * v; num += dd * u; den += u * u; }
        }
    }
    for (int i = 0; i < s_c386_n; ) {                         /* reversing = a run of >= 8 frames below 120 D1 / frame (a crash's
                                                                * bounce back is no reversing) */
        if (!s_c386_p[i].rv) { i++; continue; }
        int j = i, slow = 1;
        while (j < s_c386_n && s_c386_p[j].rv) {
            if (j + 1 < s_c386_n) { int64_t mx = s_c386_p[j + 1].x - s_c386_p[j].x, mz = s_c386_p[j + 1].z - s_c386_p[j].z; if (mx * mx + mz * mz > 120LL * 120) slow = 0; }
            j++;
        }
        int neg = 0;                                          /* C456 (12) (#161): Driver 2's driver held reverse (pad thrust < 0) in >= 1/4 of
                                                               * the run; a spin / slide backwards after a crash is no reversing (M6 sub 13 route
                                                               * 1903-1914: thrust >= 0, the car rocked forward / back at 1903 for 1300 frames) */
        for (int q = i; q < j; q++) if (s_c386_p[q].thr < 0) neg++;
        if (c456_part("CHI_C456_REV") && neg * 4 < j - i) slow = 0;
        if (j - i < 8 || !slow) for (int q = i; q < j; q++) s_c386_p[q].rv = 0;
        else if (c456_part("CHI_C456_WAIT") && c456_mis(17)) {             /* C456 (17) (#166): a short straight roll-back on Driver 2's reverse pad (<= 350 D1,
                                                               * heading kept within 20 deg) is its BRAKING at a stop, not a 3-point turn: part of a
                                                               * wait run, never reversed by our car (M4 sub 2 route 1101-1141: brake, back 200 D1,
                                                               * wait; ours rocked 1100 <-> 1104 forward / back for 100 frames) */
            int64_t ex = s_c386_p[j < s_c386_n ? j : s_c386_n - 1].x - s_c386_p[i].x, ez = s_c386_p[j < s_c386_n ? j : s_c386_n - 1].z - s_c386_p[i].z;
            int32_t tu = ((s_c386_p[j < s_c386_n ? j : s_c386_n - 1].dir - s_c386_p[i].dir + 2048) & 4095) - 2048;
            if (ex * ex + ez * ez <= 350LL * 350 && tu < 230 && tu > -230)
                for (int q = i; q < j; q++) { s_c386_p[q].rv = 0; s_c386_p[q].pad2[1] = 1; }
        }
        i = j;
    }
    {   /* C456 (17) (#166): Driver 2's car WAITS here (a stop at its destination, a roll-back on its brake pad, a crawl against a
         * wall to the stream's end): runs of >= 30 route frames below 16 D1 / frame (up to 2 faster frames in any 4), all within
         * 600 D1 (M4 sub 4 2435-2601: brakes, rolls back 240 D1 on the reverse pad, waits, drives on; M6 sub 5 2312-2890 /
         * 2918-end and sub 13 2256-end: crawls against a wall). pad3 = the run's end index + 1 (0: none) */
        for (int q = 0; q < s_c386_n; q++) s_c386_p[q].pad3 = 0;
        #define C456_VQ(q) ((q) + 1 < s_c386_n && s_c386_p[(q)].pad2[1] ? 0 : (q) + 1 < s_c386_n ? c386_isqrt((int64_t)(s_c386_p[(q) + 1].x - s_c386_p[(q)].x) * (s_c386_p[(q) + 1].x - s_c386_p[(q)].x) \
                                               + (int64_t)(s_c386_p[(q) + 1].z - s_c386_p[(q)].z) * (s_c386_p[(q) + 1].z - s_c386_p[(q)].z)) : 0)
        for (int a = 0; a < s_c386_n; ) {
            if (C456_VQ(a) >= 16) { a++; continue; }
            int b = a;
            while (b < s_c386_n) {
                if (C456_VQ(b) < 16) { b++; continue; }
                int fast = 0, slow = 0;
                for (int q = b; q < b + 4 && q < s_c386_n; q++) { if (C456_VQ(q) < 16) slow++; else fast++; }
                if (slow && fast <= 2) { b++; continue; }
                break;
            }
            int32_t x0 = INT32_MAX, x1 = INT32_MIN, z0 = INT32_MAX, z1 = INT32_MIN;
            for (int q = a; q < b; q++) { if (s_c386_p[q].x < x0) x0 = s_c386_p[q].x; if (s_c386_p[q].x > x1) x1 = s_c386_p[q].x;
                                          if (s_c386_p[q].z < z0) z0 = s_c386_p[q].z; if (s_c386_p[q].z > z1) z1 = s_c386_p[q].z; }
            if (b - a >= 30 && (int64_t)(x1 - x0) * (x1 - x0) + (int64_t)(z1 - z0) * (z1 - z0) <= 600LL * 600 && b < 32767)
                for (int q = a; q < b; q++) s_c386_p[q].pad3 = (int16_t)b;
            a = b > a ? b : a + 1;
        }
        s_c456_cn = 0;                                        /* C456 (20) (#166): dead-stop crashes - Driver 2's car from > 60 to <= 13 D1 / frame
                                                               * within 2 frames: by >= 40 to <= 35 % (M2 sub 10 1389: 206 -> 25 D2), moving again
                                                               * (>= 25) 5..60 frames later (M6 sub 3 route 2817: 96 -> 4 D2 into the wall, it pivots off on
                                                               * the impact and drives on at 2835; 2983: 90 -> 30 -> 9, on at 2999) */
        for (int c = 2; c + 1 < s_c386_n && s_c456_cn < 8; c++) {
            if (!(C456_VQ(c - 2) > 60 && C456_VQ(c - 2) - C456_VQ(c) >= 40 && C456_VQ(c) * 100 <= C456_VQ(c - 2) * 35)) continue;
            int r = -1;                                       /* (moving again >= 25 D1 / frame from 5 frames after the impact on) */
            for (int j = c + 5; j < s_c386_n - 1 && j <= c + 60; j++) if (C456_VQ(j) >= 25) { r = j; break; }
            int wz = 0;                                       /* (#166: not when Driver 2's car crawls into one of (17)'s wait runs after it
                                                               * - nothing to drive round: M6 sub 13 route 2229 -> wait run 2256-end, the
                                                               * plain pursuit at route r + 10 ran into the wall it crawls along, 1 of 5 runs) */
            for (int j = r; j <= r + 25 && j < s_c386_n && r >= c + 5; j++) if (s_c386_p[j].pad3) wz = 1;
            if (r >= c + 5 && !wz) { s_c456_cc[s_c456_cn] = c; s_c456_cr[s_c456_cn] = r; s_c456_cn++; c = r; }
        }
        #undef C456_VQ
    }
    c446_apply();                                             /* C446 (CHI_C446, default OFF) */
    double gfit = den > 1e6 ? num / den : 0;
    s_c386_g = gfit;
    if (fabs(s_c386_g) < 0.1 * C386_G_DEFAULT || fabs(s_c386_g) > 10 * C386_G_DEFAULT) s_c386_g = (s_c386_g < 0 ? -1 : 1) * C386_G_DEFAULT;
    s_c386_mis = s_u2.mission; s_c386_len = s_u2.cs_length; s_c386_sub = s_u2.cs_sub; s_c386_fcb = s_u2.c386_fc0; s_c386_warned = 0;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d route built: CUT%d sub %d from sim frame %d, %d frames, steer gain %.3g (fit %.3g, den %.3g)\n",
                          (int)s_u2.frame, (int)s_u2.mission, (int)s_u2.cs_sub, (int)s_c386_f0, s_c386_n, s_c386_g, gfit, den);
    {   /* test aid CHI_C386_DUMP=a,b: the route points a..b */
        const char* e = getenv("CHI_C386_DUMP");
        int a0 = e ? atoi(e) : 0, b0 = e && strchr(e, ',') ? atoi(strchr(e, ',') + 1) : 0;
        for (int i = a0; e && i <= b0 && i < s_c386_n; i++)
            fprintf(stdout, "driver.chicago: U2 C386 route %d: D1 (%d, %d) dir %d wa %d thr %d hb %d rv %d\n", i, (int)s_c386_p[i].x, (int)s_c386_p[i].z,
                    (int)s_c386_p[i].dir, (int)s_c386_p[i].wa, (int)s_c386_p[i].thr, (int)s_c386_p[i].hb, (int)s_c386_p[i].rv);
    }
}
static int c386_cache_ok(void) {
    if (c446_on() && s_c446_gen >= 0 && c446_editf_gen() != s_c446_gen) return 0;   /* (C446 test aid) */
    int k = s_u2.cs_car.frames - s_c386_f0;
    if (!s_c386_p || s_c386_mis != s_u2.mission || s_c386_sub != s_u2.cs_sub || s_c386_len != s_u2.cs_length || s_c386_fcb != s_u2.c386_fc0) return 0;
    if (k >= 0 && k < s_c386_n && !s_c386_warned && !s_c446_n && (abs(s_c386_p[k].x - u2_to_d1(s_u2.cs_car.where.t[0], 0)) >= 40 || abs(s_c386_p[k].z - u2_to_d1(s_u2.cs_car.where.t[2], 1)) >= 40)) {
        s_c386_warned = 1;                                    /* (diagnostic: the live reference left the route - should not happen) */
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d the live reference left the route at sim frame %d\n", (int)s_u2.frame, (int)s_u2.cs_car.frames);
    }
    return 1;
}
/* C353's path base (u2_c353.c c353_path): the sim frame the real car has reached on the route (C386 on), else the reference's */
static int32_t c386_base_frame(void) {
    if (c386_active() && s_u2.c386_m > 0) return (s_u2.c386_m >> 8);
    return s_u2.cs_car.frames;
}
/* the car's speed along its heading (D1 units per frame; Driver 1's linearVelocity is D1 x 4096 per frame) */
static int32_t c386_vfwd(uint32_t car) {
    int32_t h = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u);
    int64_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
    return (int32_t)((vx * s_d2sf_sin[h] + vz * s_d2sf_cos[h]) >> 24);
}
/* C443 (Infrastructure #145, 15.11., CHI_C443 runtime, default OFF until reviewed): the real chase car on the chase variants
 * nobody had played before C437 left Driver 2's route: on Rio's cliff roads (M38) it ran wide at full lock (Driver 1's traffic
 * car has less front grip than Driver 2's chase car: ProcessCarPad's autoBrake bonus, the grip exe stays OFF), dropped off the
 * edge and lay below in the player's view (the unseen set-back never fired); over crests it rolled / pitched over where Driver
 * 2's car stays on its wheels (M11 sub 9's truck, Rio). Parts (all inside CHI_C443):
 *  (1) corner grip learnt per run (wheel near lock in a real bend, still drifting off: the bends' grip speed limit x c443_aq,
 *      -1 % a frame, floor 45 %; +0.1 % a frame back while on the route);  (2) > 250 D1 off the route: slower (45 % at 1850);
 *  (3) lost (> 1200 off for 30 frames) or tilted beyond Driver 2's own tilt here (the route cache keeps Driver 2's up m11:
 *      its car runs on two wheels at some spots, M38 sub 2 route 1117-1162) for 20 frames: out of the player's sight (car AND
 *      spot) set back onto Driver 2's route at the reference's spot (its height / heading / speed) = Driver 2's own rule for
 *      unseen cars (civ_ai.c ping-out / ping-in, leadai.c FakeMotion), as C386's 'stuck 3x';
 *      CHI_C443_FLIPVIEW=1 (beyond Driver 2, default OFF): on its side / roof (m11 < 2000) for 150 frames -> also in view;
 *  (4) the pursuit's look-ahead never across a bend of > 67 deg (it cut the corner over the cliff edge);
 *  (5) braking ahead at 3 D1 / frame^2, no catch-up into a > 45 deg bend, at lock lift (brake <= full / 8: locked fronts
 *      understeer);  (6) Driver 2's cornering grip: wheel >= 300 and > 120 off the line -> the velocity turns towards the
 *      pursuit point by <= 16 / 4096 a frame (32 beyond 600 off; magnitude kept; CHI_C443_ASSIST=n / 0 off);
 *  (7) roll / pitch damper: tipping further (m11 falling, < 3800, beyond Driver 2's tilt) -> angular velocity x / z halved a
 *      frame, yaw and righting free (CHI_C443_ROLL=0 off).
 * State: U2State c443_* (rewind / replays identical). Test aid CHI_C443_LOG=n; a 'C443 f.. summary:' line at the stream's end.
 * Host-only (M8): none beyond C386's route cache (the parts are integer guest-word arithmetic but for cos / sin of (6), a table
 * on PS1). */
static int c443_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C443"); v = e && *e && *e != '0'; } return v; }
/* C456 (Infrastructure #159, 16.11., CHI_C456 runtime, default OFF until reviewed): M6's real chase car ran 350-700 frames behind
 * Driver 2's car (M2 150-430). Causes (CHI_C386_LOG detail lines, M6 sub 5): (a) Driver 2's driver takes the 90-degree street corners
 * with the HANDBRAKE (the route's pad: hb 1, thrust 0, wheel at lock, then countersteer while the rear slides: replays.c cjpPlay ->
 * handling.c ProcessCarPad cp->handbrake); C386 never pulled it, drove Driver 2's countersteer without the slide = ran wide (300-475 off),
 * full lock, ~100 D1 / frame instead of ~140; (b) after each corner the pure pursuit weaved on the straight (heading +-10 deg, period ~25
 * frames: full-lock swings + the turn brake = no acceleration at full throttle for 60+ frames); (c) where Driver 2's car STANDS (waits
 * at its destination / mid-route) the matched spot stuck at the first point of the stand: 'lag' grew by 1 a frame although the car was
 * at Driver 2's car, the catch-up drove it on past the spot and C397 backed it away (M6 sub 5 end: 2.7k off); (d) C397's thrust factor
 * learnt too slowly (only |wheel| < 100) to give the car Driver 2's acceleration out of corners. Parts (CHI_C456=1; test switches
 * CHI_C456_HB / _KD (percent, 0 off) / _MATCH / _TF):
 *  (1) Driver 2's handbrake turns: where the route's own pad has the handbrake (point bi + 1 = the pad that moved Driver 2's car from
 *      this spot), the pad is Driver 2's (handbrake, its thrust, its wheel angle) - closed loop on Driver 2's rotation: only while the
 *      car's heading (predicted 8 frames on) lags Driver 2's in the turn's direction by > 5 deg and the car runs >= 4/5 of the route's
 *      speed (open loop, Driver 1's car rotated twice as fast and spun: M6 sub 5 route 433); the slide countersteer / turn brake stay
 *      off in those frames (CHI_C456_HB=0 off);
 *  (2) yaw damper: the wheel angle minus Kd x (the car's yaw rate - the route's yaw rate at the car's speed) / (g x v) (CHI_C456_KD, 50);
 *  (3) matching: on a standing stretch of the route = its latest point not after Driver 2's car now (lag 0 while both stand); never a
 *      spot more than 15 route frames ahead of Driver 2's car (across a stand the window jumped to the route's second pass, M6 sub 5
 *      2694 -> 2899, and the car then backed away waiting) (CHI_C456_MATCH=0: the stand part off);
 *  (4) the thrust factor learns on every moving, unblocked full-throttle frame up to |wheel| 200, +6 / frame, cap 1.6 (still only while
 *      Driver 1's car accelerates slower than Driver 2's at the same spot: Driver 2's car's performance, never more) (CHI_C456_TF=0);
 *  (5) facing against the route after a spin: a K-turn (C386's 40-frame reverse with the opposite lock) instead of C397's 'back up
 *      along the route' at the route's speed (it circled backwards at 190, or - capped - drove the whole route backwards at 40);
 *  (6) Driver 2's car parked for good at its destination: ours drives to that spot and stops (it circled 1.5-2k off round it);
 *  (7) against a wall: C386's reverse after 15 frames (not 45), 30 frames, ended as soon as the nose points at the route (+-22 deg);
 *  (8) the corner-speed plan for Driver 1's grip: A = 4.0 D1 / frame^2 instead of 5.5 without the grip exe (M6 sub 5 route 185: into
 *      the wall at Driver 2's 120 in every run; CHI_C386_ALAT still overrides);
 *  (9) #161: the REFERENCE itself was wrong on M6: its sim world kept the level-100 LORRY placement D2 (-267466, 247134) that Driver 2
 *      never collides (objcoll.c CollisionCopList level -1; Driver 1's world already drops it, C316) -> Driver 2's car crashed into
 *      it in 11 of 13 M6 variants (route 2304..3065; the 'bridge jumps' of #159 (g)) and crawled along it, the real car (no lorry
 *      in its world) could not follow that = every M6 in-view set-back. u2_simworld.h u2w_drop_lorry at the world load
 *      (u2_plugin.c; CHI_C456_LORRY=0 off); M6 sub 2 now equals REDRIVER2's trace (devtest/infra79_r2 m6_c2) to its end;
 *  (10) #161, TEST ONLY (off unless CHI_C456_VDIR=n percent, 1 = 50): the pursuit in the travel frame (car: heading turned n % towards
 *      its velocity direction, route: path tangent) - fixed M6 sub 3's first corner but spun the car out of handbrake turns and slowed M2;
 *  (11) #161: C452's watchdog does not count 'no progress' within 800 D1 of Driver 2's car now (u2_c452.c; CHI_C456_NEAR=0 off);
 *  (12) #161: a 'reversing' stretch of the route needs Driver 2's pad in reverse (thrust < 0) in >= 1/4 of it (CHI_C456_REV=0 off);
 *  (13) #161: (5)'s 'facing against the route' test had the wrong sign (hrel kept + 2048): fixed (inside CHI_C456);
 *  (14) #161: after an unstuck reverse, 90 frames back onto the line first: look-ahead 500, <= 80 D1 / frame (CHI_C456_RECOV=0 off);
 *  (15) #166: the route's pursuit wheel (wpath) from the geometry, body frame on both sides (CHI_C456_WPG=0 off);
 *  (16) #166, TEST ONLY (CHI_C456_HBP=1): handbrake prediction on both sides 8 frames on - spun the car;
 *  (17) #166: wait runs (Driver 2's car stops / rolls back on its brake pad / crawls against a wall >= 30 frames within 600 D1; a
 *       short straight roll-back = braking): ours drives to where its car is now and stops, never reverses (CHI_C456_WAIT=0 off);
 *  (18) #166, BEYOND Driver 2: the line keeper - the travel direction turned towards Driver 2's line (CHI_C456_LINE=0 off);
 *  (19) #166, BEYOND Driver 2: the yaw keeper in Driver 2's corners (CHI_C456_YAW=0 off);
 *  (20) #166: Driver 2's own crash stops - no braking for them, plain pursuit round them (CHI_C456_CRASH=0 off).
 * NOTES '#166'.
 * Root cause of the remaining loss (measured with CHI_C386_GRIPRT=1 = exe group c386's grip words at run time): Driver 2's chase car
 * corners on ProcessCarPad's autoBrake front grip (wheelforces.c GetFrictionScalesDriver1, hndType 0 = InitPlayer's cars); Driver 1's
 * StepOneCar gives it only to ids 0 / 0x17. With those words + C456 the car follows Driver 2's car within ~10-25 frames.
 * Map scale: speeds / distances are consistent (route = Driver 2's positions x 1.32 per frame, thrust x 1.32 (#90), gravity C267
 * -9842 = Driver 2 x 1.32, the player car's acceleration = Driver 2 x 1.32 within 1.5 %: NOTES 'C294'); not a cause.
 * State: U2State c456_* (rewind / replays identical). Host-only (M8): none beyond C386's route cache (integer guest-word maths but the
 * damper's division, a reciprocal table on PS1). */
static int c456_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C456"); v = e && *e && *e != '0'; } return v; }
static int c456_part(const char* n) { const char* e = getenv(n); return c456_on() && !(e && *e == '0'); }
/* #166: where (17) / (20) apply. Driver 2's tails (M4 / M10 / M18) creep through traffic: their 'crash stops' are bumps the
 * real car meets differently (M10 sub 4 route 1063: (20)'s aim pinned it on an object of Driver 1's world, 6 reverses every
 * run); the ram-to-stop chases (M11 / M13 / M19 / M26 / M38, RegisterChaseHit budget) are stopped by the player long before
 * the route's waits, and (17)'s stop broke M13 sub 2's ram rhythm (out of time 3 / 3). Both clean there as in #161 without. */
static int c456_mis(int part) {
    int m = s_u2.mission;
    if (part == 20) return !(m == 4 || m == 10 || m == 18);
    if (part == 17) return !(m == 11 || m == 13 || m == 19 || m == 26 || m == 38);
    return 1;
}
static int c456_incrash(int j) {                             /* (20) #166: route point j lies in one of Driver 2's crash stops (no braking plan for it) */
    if (!c456_part("CHI_C456_CRASH") || !c456_mis(20)) return 0;
    for (int q = 0; q < s_c456_cn; q++) if (j >= s_c456_cc[q] - 2 && j <= s_c456_cr[q]) return 1;
    return 0;
}
static int c456_kd(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C456_KD"); v = e && *e ? atoi(e) : 50; } return c456_on() ? v : 0; }
static double s_c456_dwa;                                    /* (2): the damper's wheel-angle term for c386_steer this frame */
static int32_t s_c456_hv = -1;                              /* (10) #161: the pursuit's heading = the car's travel direction (-1: its body heading) */
static int c397_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C397"); v = !(e && *e == '0'); } return v; }   /* default ON inside CHI_U2 since #125's window 13.11. (=0 off) */
/* C397: the steering response the pursuit converts with = the REAL car's own (yaw per wheel angle x speed, measured every frame,
 * EMA 1/24; a long Driver 1 car such as M26's ambulance answers its wheel differently from Driver 2's: the route's g rocked it) */
static int c397_part(const char* n, int def) { const char* e = getenv(n); return e && *e ? *e == '1' : def; }
static double c386_geff(void) {
    double g = s_c386_g != 0 ? s_c386_g : C386_G_DEFAULT;
    if (c397_on() && c397_part("CHI_C397_G", 0) && s_u2.c397_gq > 0) g = (g < 0 ? -1.0 : 1.0) * (double)s_u2.c397_gq / 268435456.0;
    return g;
}
static void c397_learn(uint32_t car, int32_t vf) {
    if (!c397_on()) return;
    double g0 = fabs(s_c386_g != 0 ? s_c386_g : C386_G_DEFAULT);
    if (s_u2.c397_gq <= 0) s_u2.c397_gq = (int32_t)(g0 * 268435456.0);
    int32_t h = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u), dh = ((h - s_u2.c397_ph + 2048) & 4095) - 2048;
    int32_t pw = s_u2.c397_pw, pv = s_u2.c397_pv;
    if ((pw >= 96 || pw <= -96) && pv >= 40) {
        double smp = (double)dh / ((double)pw * (double)pv) * (s_c386_g < 0 ? -1.0 : 1.0);
        if (smp > 0) {
            double gq = s_u2.c397_gq / 268435456.0;
            gq += (smp - gq) / 24.0;
            if (gq < 0.3 * g0) gq = 0.3 * g0;
            if (gq > 3.0 * g0) gq = 3.0 * g0;
            s_u2.c397_gq = (int32_t)(gq * 268435456.0);
        }
    }
    s_u2.c397_ph = h; (void)vf;
}
/* pure pursuit towards (tx, tz) D1 at look-ahead ld: the wheel angle (rate-limited, +-511) and the bearing error (4096 units) */
static int32_t c386_steer(uint32_t car, int32_t tx, int32_t tz, int32_t ld, double ff, double wpath, int32_t* alpha_out, int rev) {
    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
    int32_t h = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u);
    if (!rev && s_c456_hv >= 0) h = s_c456_hv;               /* C456 (10): the travel direction (a sliding car's nose points inside) */
    if (rev) { h = (h + 2048) & 4095; ff = 0; wpath = 0; }   /* reversing: the pursuit from the rear, the wheels turn the other way */
    int32_t brg = u2w_ratan2(&s_u2w, tx - x, tz - z);
    int32_t al = ((brg - h + 2048) & 4095) - 2048;
    if (alpha_out) *alpha_out = al;
    double g = c386_geff();
    if (ld < 300) ld = 300;
    /* yaw rate wanted = 2 v sin(al) / ld (rad / frame) = g x wa x v (4096 units / frame) -> wa = 2 sin(al) / ld x 4096 / (2 pi) / g */
    double wa = 2.0 * (s_d2sf_sin[al & 4095] / 4096.0) / (double)ld * (4096.0 / 6.283185307179586) / g;
    /* feed-forward: the route's own wheel angle here (Driver 2's input at this spot, D1's handling = D2's) + the pursuit's
     * correction beyond the route's own bend over the look-ahead (wpath = the pursuit's wheel angle for the route itself) */
    wa = ff + (wa - wpath);
    if (!rev) wa += s_c456_dwa;                               /* C456 (2): the yaw damper (0 unless CHI_C456) */
    if (al > 1024 || al < -1024) wa = ((al > 0) == (g > 0)) ? 511 : -511;   /* beside / behind: full lock towards it */
    if (rev) wa = -wa;
    int32_t w = (int32_t)lround(wa);
    {   /* with Driver 2's grip rule: ProcessCarPad's steering range (+-352; 511 only with the fast-steer pad, which the chase
         * streams use for a few frames) - full lock + the full autoBrake bonus spins Driver 1's car */
        static int wmax = -1;
        if (wmax < 0) { const char* e = getenv("CHI_C386_WMAX"); wmax = e && *e ? atoi(e) : 352; }
        int32_t m = c386_grip_state() ? wmax : 511;
        if (w > m) w = m;
        if (w < -m) w = -m;
    }
    int32_t w0 = (int32_t)psx_mod_read_word(car + 0xF4u);
    if (w > w0 + 64) w = w0 + 64;
    if (w < w0 - 64) w = w0 - 64;
    return w;
}
/* throttle / brake for speed vt (D1 / frame): thrust (D1) and handbrake */
static void c386_throttle(uint32_t car, int32_t vt, int32_t full, int32_t* thr, int32_t* hb) {
    int32_t vf = c386_vfwd(car), e = vt - vf;
    *hb = 0;
    if (vt < 0) {                                             /* reversing (the route backs up): negative thrust = reverse gear */
        if (vf > 3) { *thr = -full; return; }                 /* (still rolling forward: brake first) */
        int32_t want = -vt, back = -vf, er = want - back;
        if (er >= -3) { int64_t t = (int64_t)full * want / 268 + (int64_t)full * er / 6; if (t > full) t = full; if (t < 0) t = 0; *thr = -(int32_t)t; }
        else *thr = full * (-er >= 15 ? 15 : -er) / 15;     /* (backing too fast: forward thrust brakes) */
        return;
    }
    if (vt <= 0 && vf < 4 && vf > -4) { *thr = 0; *hb = 1; return; }   /* at rest: Driver 2's handbrake pad */
    if (e >= -3) {
        int64_t t = (int64_t)full * vt / 268 + (int64_t)full * e / 6;   /* (268 D1 / frame = full thrust's top speed, linear drag) */
        if (t > full) t = full;                          /* (Driver 2's full throttle: never stronger than its car) */
        if (t < 0) t = 0;
        *thr = (int32_t)t;
    } else {
        int32_t b = -e >= 15 ? full : full * (-e) / 15;
        *thr = vf > 3 ? -b : 0;
    }
}
static int c386_c399(void) { const char* e = getenv("CHI_C399"); return !(e && *e == '0'); }
/* the car's thrust at full throttle (D1): ProcessCarPad's FIXEDH(powerRatio x 4915) x 1.32 */
static int32_t c386_full(int32_t pr) {
    if (pr <= 0) pr = 4096;
    return (int32_t)(((int64_t)pr * 4915 >> 12) * 132 / 100);
}
/* TriggerChase (u2_chase_start, after the reference is set up): the target's Driver 1 car = Driver 2's InitPlayer at the stream
 * start (one placement), record state 10 (Driver 1's handler empty, physics on) */
static void c386_chase_start(int k, int32_t x2, int32_t z2, int32_t rot) {
    s_u2.c386_on = 0;
    if (!c386_on() || k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return;
    uint32_t car = U2_CAR(k), rec = U2_REC(k - 1);
    c3_place(car, u2_to_d1(x2, 0), u2_to_d1(z2, 1), rot & 4095, INT32_MIN);
    psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
    psx_mod_write_word(car + 0xFCu, 0u);
    s_u2.c386_on = 1; s_u2.c386_m = (s_u2.cs_car.frames) << 8; s_u2.c386_stuck = 0; s_u2.c386_rev = 0;
    s_u2.c386_car0 = s_u2.cs_car; s_u2.c386_fc0 = (int32_t)psx_mod_read_word(U2_FRAME);
    s_u2.c386_n = 0; s_u2.c386_lat_sum = s_u2.c386_lat_max = s_u2.c386_lag_sum = s_u2.c386_lag_max = 0;
    s_u2.c386_dev_sum = s_u2.c386_dev_max = s_u2.c386_hits = s_u2.c386_phits = 0; s_u2.c386_done = 0;
    s_u2.c386_tries = s_u2.c386_tryspot = s_u2.c386_recov = 0;
    s_u2.c397_gq = s_u2.c397_ph = s_u2.c397_pw = s_u2.c397_pv = s_u2.c397_pt = 0; s_u2.c397_tf = 1000;
    s_u2.c443_lost = s_u2.c443_tilt = s_u2.c443_recov = s_u2.c443_plat = 0; s_u2.c443_aq = 1000;
    s_u2.c443_pad[0] = s_u2.c443_pad[1] = s_u2.c443_pad[2] = 0; s_u2.c443_pup = 4096;
    s_u2.c456_ph = rot & 4095; s_u2.c456_hb = s_u2.c456_dmp = 0; s_u2.c456_pad[0] = -100000; s_u2.c456_pad[1] = -100000;   /* C456 (#159; pad[1] #161 (14)) */
    s_u2.c456_pad[2] = s_u2.c456_pad[3] = s_u2.c456_pad[4] = 0;   /* (#166: line keeper / wait / yaw keeper frames) */
    s_u2.c386_dmg = (int32_t)psx_mod_read_half(car + 0x17Cu);
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d chase car %d is a real Driver 1 car (state 10) at the stream start D2 (%d, %d) dir %d\n",
                          (int)s_u2.frame, k, (int)x2, (int)z2, (int)(rot & 4095));
}
/* the stream car released at rest (u2_chase_hits: cs_state 3): an ordinary parked car */
static void c386_release(int k) {
    if (!c386_on() || s_u2.c386_on != 1) return;
    s_u2.c386_on = 2;
    if (k >= 1 && k <= U2_NTRAFFIC && u2_rec_live(k)) {
        psx_mod_write_byte(U2_REC(k - 1) + 1u, 1u); psx_mod_write_word(U2_REC(k - 1) + 0x28u, 0xFFFFFFFFu);
        uint32_t car = U2_CAR(k);
        psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 1); psx_mod_write_word(car + 0x100u, 0);
    }
}
static void c386_summary(const char* why) {
    if (s_u2.c386_done || !s_u2.c386_n) return;
    s_u2.c386_done = 1;
    int n = s_u2.c386_n;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d summary (%s): %d frames, route deviation avg %d max %d, time lag avg %d max %d frames, "
                          "distance to Driver 2's car avg %d max %d (D1), hits %d (by the player %d), set back out of sight %d\n", (int)s_u2.frame, why, n,
                          s_u2.c386_lat_sum / n, s_u2.c386_lat_max, s_u2.c386_lag_sum / n, s_u2.c386_lag_max, s_u2.c386_dev_sum / n,
                          s_u2.c386_dev_max, s_u2.c386_hits, s_u2.c386_phits, s_u2.c386_recov);
    c452_summary();                                           /* C452 (#155) */
    if (u2_log() && c456_on()) fprintf(stdout, "driver.chicago: U2 C456 f%d summary: handbrake frames %d, damper frames %d, line keeper frames %d, wait frames %d, yaw keeper frames %d\n",
                                       (int)s_u2.frame, (int)s_u2.c456_hb, (int)s_u2.c456_dmp, (int)s_u2.c456_pad[2], (int)s_u2.c456_pad[3], (int)s_u2.c456_pad[4]);
    if (u2_log() && c443_on()) fprintf(stdout, "driver.chicago: U2 C443 f%d summary: grip assist frames %d, roll damper frames %d, tilted frames %d (beyond Driver 2's own tilt %d), set back by C443 %d, corner grip %d / 1000\n",
                                       (int)s_u2.frame, (int)(s_u2.c443_pad[0] & 0xFFFF), (int)((uint32_t)s_u2.c443_pad[0] >> 16), (int)s_u2.c443_pad[2], (int)s_u2.c443_pad[1], (int)s_u2.c443_recov, (int)s_u2.c443_aq);
}
/* (runner: the statistics are U2State c386_* (status block + 256 + offsetof); the status block has no free word left - +0xC0..
 * +0xCC hold the arrow's position vector) */
/* one game frame of the chase car's driver (u2_frame_entry, after the reference step; before C129's control writer and the
 * physics: Driver 1's FUN_80013D88 has already cleared the AI thrust) */
static void c386_chase_frame(void) {
    if (!c386_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    if (!c386_active() || s_u2.cs_state != 1) c386_mass_set(0);   /* (released / gone / no chase: normal mass) */
    if (s_u2.c386_on == 1 && !c386_active()) { c386_summary(s_u2.cs_state == 3 ? "released" : "car gone"); return; }
    if (c443_on() && s_u2.c386_on == 1 && (s_u2.cs_state == 2 || s_u2.over)) c386_summary(s_u2.over ? "mission over" : "stream end");   /* C443: the numbers at the stream's end */
    if (!c386_active() || !u2_chase_assets(s_u2.mission)) return;
    if (!c386_cache_ok()) c386_build();
    if (!s_c386_p || s_c386_n < 2) return;
    int k = s_u2.cs_slot;
    uint32_t car = U2_CAR(k);
    if (psx_mod_read_byte(U2_REC(k - 1) + 1u) != (uint8_t)C129_STATE) psx_mod_write_byte(U2_REC(k - 1) + 1u, (uint8_t)C129_STATE);
    int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
    int32_t tnow = s_u2.cs_car.frames - s_c386_f0;           /* Driver 2's car on the route now (index) */
    if (tnow >= s_c386_n) tnow = s_c386_n - 1;
    /* the matched spot: the nearest route segment in a window round the last match */
    int m0 = (s_u2.c386_m >> 8) - s_c386_f0;
    if (m0 < 0) m0 = 0;
    if (m0 > s_c386_n - 2) m0 = s_c386_n - 2;
    /* window: 10 segments back, forward only as far as the car can have driven (its speed + 400 D1 of route: no jump to a later
     * pass of the route nearby, standing parts of the route are skipped by length); lost (> 2000 off) -> 6000 of route */
    int32_t vf0 = c386_vfwd(car), reach = (vf0 < 0 ? -vf0 : vf0) + 400;
    int64_t best = INT64_MAX; int bi = m0; int32_t bf = 0, blat = 0;
    for (int pass = 0; pass < 2; pass++) {
        int lo = m0 - 10;
        if (lo < 0) lo = 0;
        int64_t arc = 0;
        for (int i = lo; i <= s_c386_n - 2; i++) {
            const C386Pt *a = &s_c386_p[i], *b = &s_c386_p[i + 1];
            int64_t sx = b->x - a->x, sz = b->z - a->z, l2 = sx * sx + sz * sz;
            if (i > m0 && arc > reach) break;
            if ((pass == 1 && c452_mode() && i > tnow + 15) || (c456_on() && i > tnow + 15)) break;   /* (C456 (3): never a spot ahead of Driver 2's car: across a
                                                                * standing stretch the window jumped to the route's second pass, M6 sub 5 2694 -> 2899) */   /* C452 (#155): a lost car never matches a LATER pass of the route
                                                                * ahead of Driver 2's car (it then waited there for the reference: M6 sub 5) */
            if (i >= m0) arc += c386_isqrt(l2);
            int64_t px = x - a->x, pz = z - a->z;
            int32_t f = l2 > 0 ? (int32_t)((px * sx + pz * sz) * 256 / l2) : 0;   /* 0..256 along the segment */
            if (f < 0) f = 0;
            if (f > 256) f = 256;
            int64_t qx = a->x + sx * f / 256 - x, qz = a->z + sz * f / 256 - z, d2 = qx * qx + qz * qz;
            if (d2 < best) { best = d2; bi = i; bf = f; blat = l2 > 0 ? (int32_t)((px * sz - pz * sx) / (int64_t)c386_isqrt(l2)) : 0; }
        }
        if (best <= 2000LL * 2000LL) break;
        reach = 6000;
    }
    /* C456 (3) (+ the 'lt' statistic in every mode): a standing stretch of the route (Driver 2's car waits there) -> its latest
     * point not after Driver 2's car now */
    #define C456_SAME(a, b) (abs(s_c386_p[a].x - s_c386_p[b].x) + abs(s_c386_p[a].z - s_c386_p[b].z) <= 6)   /* (a parked car settles a few units) */
    int bst = bi;
    {
        int bf2 = bf;
        while (bst < tnow && bst + 2 < s_c386_n && C456_SAME(bst + 2, bst + 1) && (bf2 >= 250 || C456_SAME(bst + 1, bst))) { bst++; bf2 = 0; }
    }
    if (c456_part("CHI_C456_MATCH") && bst != bi) { bi = bst; bf = 0; }
    int32_t lt = tnow - bst;                                  /* (lag statistic: 0 while the car is where Driver 2's car stands) */
    int32_t m256 = (bi << 8) + bf;
    s_u2.c386_m = ((s_c386_f0 + bi) << 8) + bf;
    int32_t lat = c386_isqrt(best);
    int32_t lag = tnow - bi;                                 /* frames behind Driver 2's car (negative: ahead) */
    /* speed (D1 / frame) and the look-ahead point */
    int32_t vf = c386_vfwd(car), av = vf < 0 ? -vf : vf;
    c397_learn(car, vf);                                      /* C397: the real car's own steering response */
    int32_t ld = 700 + 9 * av;
    if (ld < 1200) ld = 1200;                                /* (short look-ahead at low speed rocked the steering: M26) */
    /* C456 (14) (#161): for 90 frames after an unstuck reverse and while still > 120 off the line: back onto the route first -
     * look-ahead 500 (the 1200+ point lay round the building corner the car had just hit: M6 sub 5 route 2070, the same corner
     * Driver 2's car scrapes at 2065, 26 reversings / 900 frames), at most 80 D1 / frame (CHI_C456_RECOV=0 off) */
    int rec456 = c456_part("CHI_C456_RECOV") && s_u2.cs_state == 1 && s_u2.frame - s_u2.c456_pad[1] < 90 && lat > 120;
    if (rec456) ld = 500;
    int i = bi; int32_t acc = 0, tx = s_c386_p[s_c386_n - 1].x, tz = s_c386_p[s_c386_n - 1].z;
    /* C443 (4): the look-ahead point never across a hairpin (pure pursuit cut the corner over the cliff edge: M38) and close to
     * (a shorter look-ahead while off the route made the car weave: dropped) */
    int c4 = c443_on() && s_u2.cs_state == 1;
    int32_t d0 = s_c386_p[bi].dir;
    {   /* walk ld along the route from the matched spot */
        int32_t sx = s_c386_p[i + 1].x - s_c386_p[i].x, sz = s_c386_p[i + 1].z - s_c386_p[i].z;
        int32_t cx = s_c386_p[i].x + sx * bf / 256, cz = s_c386_p[i].z + sz * bf / 256;
        for (; i < s_c386_n - 1; i++) {
            int32_t nx = s_c386_p[i + 1].x, nz = s_c386_p[i + 1].z;
            if (c4 && acc >= 400) {
                int32_t dd = ((s_c386_p[i + 1].dir - d0 + 2048) & 4095) - 2048;
                if (dd > 768 || dd < -768) { tx = cx; tz = cz; ld = acc; break; }   /* (> 67 deg of bend: aim at its near side) */
            }
            int32_t sl = c386_isqrt((int64_t)(nx - cx) * (nx - cx) + (int64_t)(nz - cz) * (nz - cz));
            if (acc + sl >= ld && sl > 0) { int32_t r = ld - acc; tx = cx + (int32_t)((int64_t)(nx - cx) * r / sl); tz = cz + (int32_t)((int64_t)(nz - cz) * r / sl); break; }
            acc += sl; cx = nx; cz = nz;
        }
        if (i >= s_c386_n - 1) {                             /* (route end: on along its last heading) */
            int32_t d = s_c386_p[s_c386_n - 1].dir & 4095, r = ld - acc;
            tx = cx + ((s_d2sf_sin[d] * r) >> 12); tz = cz + ((s_d2sf_cos[d] * r) >> 12);
        }
    }
    /* the route's speed here and the braking it needs ahead (Driver 2's car did it: same spot, its speed) */
    #define C386_V(j) ((j) + 1 < s_c386_n ? c386_isqrt((int64_t)(s_c386_p[(j) + 1].x - s_c386_p[(j)].x) * (s_c386_p[(j) + 1].x - s_c386_p[(j)].x) \
                                         + (int64_t)(s_c386_p[(j) + 1].z - s_c386_p[(j)].z) * (s_c386_p[(j) + 1].z - s_c386_p[(j)].z)) : 0)
    int32_t vh = C386_V(bi), vmax = vh;
    if (bi + 2 < s_c386_n) { int32_t v2 = C386_V(bi + 2); if (v2 > vh) vh = v2; vmax = vh; }
    int32_t vb = 0x7FFFFFFF;
    int dcl = c443_on() ? 3 : 4;                             /* C443 (5): braking ahead at 3 D1 / frame^2 (Driver 1's car brakes weaker in a turn-in) */
    for (int j = 1; j <= 40 && bi + j < s_c386_n - 1; j++) { int32_t v = (c456_incrash(bi + j) ? 60 : C386_V(bi + j)) + dcl * j; if (v < vb) vb = v; }   /* (C456 (20): a crash stop = (20)'s 60 D1 / frame) */   /* (j 0 = here: a standing start) */
    /* Driver 1's grip: its StepOneCar gives the steering grip bonus (autoBrake, car +0x17E: front friction + up to 585) only to
     * car ids 0 / 0x17 (the player, Driver 1's own mission car); Driver 2 gives it to every hndType-0 car incl. the chase car.
     * A traffic record turns at about half Driver 2's yaw rate for the same input, so the route's bends get a speed limit
     * for Driver 1's lateral grip: v <= sqrt(A / curvature), braking (4 / frame) ahead of them */
    {
        static int alat = -1;
        if (alat < 0) { const char* e = getenv("CHI_C386_ALAT"); alat = e && *e ? atoi(e) : 55; }   /* A x 10 (D1 / frame^2) */
        static int alatg = -1;
        if (alatg < 0) { const char* e = getenv("CHI_C386_ALATG"); alatg = e && *e ? atoi(e) : 70; }   /* (with Driver 2's grip rule) */
        int al10 = c386_grip_state() ? alatg : alat;
        if (c456_on() && !c386_grip_state() && !getenv("CHI_C386_ALAT")) al10 = 40;   /* C456 (8): Driver 1's traffic car without Driver 2's autoBrake grip holds ~4 D1 / frame^2, not 5.5 (M6 sub 5 route 185: into the wall at Driver 2's 120 every run) */
        if (c443_on() && s_u2.c443_aq > 0 && s_u2.c443_aq < 1000) al10 = al10 * s_u2.c443_aq / 1000;   /* C443 (1): the grip this car really has */
        for (int j = 0; j <= 60 && bi + j + 4 < s_c386_n; j++) {
            int32_t dd = ((s_c386_p[bi + j + 4].dir - s_c386_p[bi + j].dir + 2048) & 4095) - 2048;
            int64_t sl = 0;
            for (int q = 0; q < 4; q++) sl += C386_V(bi + j + q);
            if (dd < 0) dd = -dd;
            if (dd < 8 || sl < 40 || c456_incrash(bi + j)) continue;   /* (C456 (20): a crash's spin is no bend) */
            double kap = dd * (6.283185307179586 / 4096.0) / (double)sl;    /* rad per D1 unit */
            int32_t vl = (int32_t)sqrt(al10 / 10.0 / kap);
            int32_t v = vl + dcl * j;
            if (v < vb) vb = v;
        }
    }
    for (int j = 0; s_c446_n && j <= 60 && bi + j < s_c386_n; j++) { int32_t c = c446_cap(bi + j); if (c && c + dcl * j < vb) vb = c + dcl * j; }   /* C446 */
    int32_t vt = vh;
    int32_t cu = lag;                                        /* catch up (behind) / wait (ahead) */
    if (cu > 30) cu = 30;
    if (c443_on() && cu > 0) {                               /* C443 (5): no catching up into a sharp bend (> 45 deg within 40 route frames) */
        for (int j = 4; j <= 40 && bi + j < s_c386_n; j += 4) {
            int32_t dd = ((s_c386_p[bi + j].dir - s_c386_p[bi].dir + 2048) & 4095) - 2048;
            if (dd > 512 || dd < -512) { cu = 0; break; }
        }
    }
    if (cu < -60) cu = -60;
    vt += cu;
    if (vt > vb + vb / 10) vt = vb + vb / 10;
    if (vt > vmax + 40) vt = vmax + 40;
    if (rec456 && vt > 80) vt = 80;                           /* (C456 (14)) */
    if (vt < 0) vt = 0;
    if (s_u2.cs_state == 2 && bi >= s_u2.cs_length - s_c386_f0) vt = vh < vt ? vh : vt;   /* released: Driver 2's car brakes to rest */
    {   /* off the route (pushed / slid wide): slower until back on it (bearing error > 200 = 17 deg) */
        int32_t brg = u2w_ratan2(&s_u2w, tx - x, tz - z), al0 = ((brg - (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u) + 2048) & 4095) - 2048;
        int32_t aa = al0 < 0 ? -al0 : al0;
        if (aa > 200) { int32_t f = 1000 - (aa - 200) * 1000 / 800; if (f < 350) f = 350; vt = vt * f / 1000; }
        if (c443_on() && lat > 250) { int32_t f = 1000 - (lat - 250) * 1000 / 2900; if (f < 450) f = 450; vt = vt * f / 1000; }   /* C443 (2) */
    }
    /* C456 (6): Driver 2's car parked for good at its destination (the route's last standing stretch, reached by Driver 2's car):
     * ours drives to that spot and stops there (the look-ahead ran on past the route's end, the catch-up / C397's back-up rule
     * then circled it 1.5-2k off round the spot: M6 sub 5 route 2905) */
    int fin = 0;
    if (c456_part("CHI_C456_WAIT") && c456_mis(17) && s_u2.cs_state == 1) {
        /* C456 (17) (#166): Driver 2's car waits / rolls back / crawls in a 'wait' run of the route (c386_build) and ours has
         * reached it: drive to where Driver 2's car is NOW and stop there; a roll-back behind the car = brake, never reverse; the
         * match follows Driver 2's car (lag 0) until it drives on. Before: M4 sub 4 drove on along the look-ahead past the stop,
         * then rocked forward / back 500 off for 800 frames (C397's back-up rule); M6 sub 5 sat at full lock against the wall
         * Driver 2's car crawls along (route 2331, 1100 frames, an unstuck reverse at the end) (CHI_C456_WAIT=0 off) */
        int zq = -1;
        for (int q = bi; q <= bi + 5 && q < s_c386_n; q++) if (s_c386_p[q].pad3) { zq = q; break; }
        if (zq >= 0) {
            int zb = s_c386_p[zq].pad3, za = zq;
            while (za > 0 && s_c386_p[za - 1].pad3 == zb) za--;
            if (tnow >= za && tnow < zb) {
                int64_t ex = s_c386_p[tnow].x - x, ez = s_c386_p[tnow].z - z;
                int32_t d = c386_isqrt(ex * ex + ez * ez);
                if (d < 1500) {
                    fin = 1; tx = s_c386_p[tnow].x; tz = s_c386_p[tnow].z; ld = d > 300 ? d : 300; s_u2.c456_pad[3]++;
                    int32_t a0 = ((u2w_ratan2(&s_u2w, (int32_t)ex, (int32_t)ez) - (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u) + 2048) & 4095) - 2048;
                    int32_t va = d < 200 ? 0 : d / 8;
                    if (va > 100) va = 100;
                    if (a0 > 1024 || a0 < -1024) va = 0;      /* (Driver 2's car rolled back behind ours: brake, stay) */
                    vt = va;
                    if (d < 600 && tnow > bi) { bi = tnow; bf = 0; lag = 0; lt = 0; s_u2.c386_m = (s_c386_f0 + tnow) << 8; }
                    if (bi + 2 >= s_c386_n) bi = s_c386_n - 3 > 0 ? s_c386_n - 3 : 0;
                }
            }
        }
    }
    int crz = 0;
    if (c456_part("CHI_C456_CRASH") && c456_mis(20) && s_u2.cs_state == 1 && !fin) {
        /* C456 (20) (#166): Driver 2's own dead-stop crash (c386_build): its car hit the wall at full speed and pivoted off on the
         * impact. Ours braked ahead for the stop (route speed 4), crept onto the same wall at 10 D1 / frame and pinned there at
         * full lock (M6 sub 3 route 2816-2838: 2 unstuck reverses every run; Driver 2's car is REDRIVER2-identical here). From 15
         * route frames before the crash until Driver 2's car moves again: no braking for the stop (60 D1 / frame), aim at the
         * route 10 frames after the recovery (round the crash, not into it), no line / yaw keeper on Driver 2's crash line
         * (CHI_C456_CRASH=0 off) */
        for (int q = 0; q < s_c456_cn; q++) {
            if (bi < s_c456_cc[q] - 15 || bi >= s_c456_cr[q]) continue;
            if (s_u2.c386_tries > 0 && s_u2.c386_tryspot >= s_c456_cc[q] - 15 && s_u2.c386_tryspot <= s_c456_cr[q]) break;   /* (#166: the car got
                                                               * stuck inside the zone once - something of Driver 1's world stands on that
                                                               * line (M10 sub 4 route 1063, a hit at 60, 14 reverses with the zone's aim):
                                                               * back to the normal controller there) */
            int j = s_c456_cr[q] + 10 < s_c386_n - 1 ? s_c456_cr[q] + 10 : s_c386_n - 1;
            int64_t ex = s_c386_p[j].x - x, ez = s_c386_p[j].z - z;
            int32_t d = c386_isqrt(ex * ex + ez * ez);
            if (d > 3000) break;
            crz = 1; fin = 1; tx = s_c386_p[j].x; tz = s_c386_p[j].z; ld = d > 300 ? d : 300;
            vt = 60;
            break;
        }
    }
    (void)crz;
    if (c456_on() && s_u2.cs_state == 1 && !fin) {
        static int sfin = -1, sfn = -1; static const C386Pt* sfp = NULL;
        if (sfp != s_c386_p || sfn != s_c386_n) { sfp = s_c386_p; sfn = s_c386_n; sfin = s_c386_n - 1; while (sfin > 0 && C456_SAME(sfin - 1, sfin)) sfin--; }
        if (sfin < s_c386_n - 30 && tnow >= sfin) {
            int64_t ex = s_c386_p[sfin].x - x, ez = s_c386_p[sfin].z - z;
            int32_t dfin = c386_isqrt(ex * ex + ez * ez);
            if (bi >= sfin - 150 || dfin < 4000) {
                fin = 1; tx = s_c386_p[sfin].x; tz = s_c386_p[sfin].z; ld = dfin > 300 ? dfin : 300;
                int32_t va = dfin < 250 ? 0 : dfin / 10;
                if (va > 120) va = 120;
                vt = va;
            }
        }
    }
    int32_t full = c386_full(s_u2.cs_car.cos.powerRatio);
    if (c397_on() && c397_part("CHI_C397_TF", 1)) {   /* C397: Driver 1's version of the car (another model's mass / drag) may accelerate slower than Driver 2's car on the
                        * same thrust: on straights at full throttle the factor follows the route's own acceleration (x 1.0 .. 1.35) */
        if (s_u2.c397_tf < 1000) s_u2.c397_tf = 1000;
        int tf4 = c456_part("CHI_C456_TF");                   /* C456 (4): every full-throttle frame up to |wheel| 200, +6, cap 1.6 */
        int32_t pwl = tf4 ? 200 : 100, tfmax = tf4 ? 1600 : 1350;
        if (bi + 2 < s_c386_n && s_u2.c397_pt >= full * s_u2.c397_tf / 1000 - 1 && s_u2.c397_pw < pwl && s_u2.c397_pw > -pwl && lat < 300
            && (!tf4 || (vf > 30 && s_u2.c386_stuck == 0))) {   /* (C456: not while blocked: it learnt to 1.6 against a wall) */
            int32_t ra = C386_V(bi + 1) - C386_V(bi), oa = vf - s_u2.c397_pv;
            if (ra > 0 && oa < ra) s_u2.c397_tf += tf4 ? 6 : 3; else if (oa > ra + 1 && s_u2.c397_tf > 1000) s_u2.c397_tf -= 1;
            if (s_u2.c397_tf > tfmax) s_u2.c397_tf = tfmax;
        }
        full = (int32_t)((int64_t)full * s_u2.c397_tf / 1000);
    }
    /* feed-forward (#125): Driver 2's wheel angle a few frames ahead of the matched spot (the response delay) and the route's
     * own heading change over the look-ahead arc as a pursuit wheel angle */
    double ff = 0, wpath = 0;
    {
        int j = bi + 4 < s_c386_n ? bi + 4 : s_c386_n - 1;
        ff = s_c386_p[j].wa;
        int ia = i < s_c386_n ? i : s_c386_n - 1;
        int32_t dpsi = ((s_c386_p[ia].dir - s_c386_p[bi].dir + 2048) & 4095) - 2048;   /* heading change over the arc */
        double g = c386_geff();
        if (ld > 300) wpath = 2.0 * sin(dpsi * 6.283185307179586 / 8192.0) / (double)ld * (4096.0 / 6.283185307179586) / g;
        /* C456 (15) (#166): the route's own pursuit wheel from the GEOMETRY - the bearing from the matched spot to the look-ahead
         * point against Driver 2's body heading there - not 'half the body's heading change over the arc'. In Driver 2's handbrake
         * turns its body runs 150-250 units ahead of its path: the old estimate made wpath far larger than the pursuit's own wheel
         * and the controller steered OUT of the bend (M6 sub 14 route 682-689: wheel -192 while Driver 2 held +64..+160, then
         * 135 D1 wide into the lamp post at 701; sub 3 route 160, sub 11 1200 the same). Body frame on both sides, so a car
         * that slides less than Driver 2's steers further in (CHI_C456_WPG=0 off) */
        if (ld > 300 && c456_part("CHI_C456_WPG")) {
            int32_t mx = s_c386_p[bi].x + (int32_t)((int64_t)(s_c386_p[bi + 1].x - s_c386_p[bi].x) * bf / 256);
            int32_t mz = s_c386_p[bi].z + (int32_t)((int64_t)(s_c386_p[bi + 1].z - s_c386_p[bi].z) * bf / 256);
            int32_t alr = ((u2w_ratan2(&s_u2w, tx - mx, tz - mz) - s_c386_p[bi].dir + 2048) & 4095) - 2048;
            if (alr > 1024) alr = 1024;
            if (alr < -1024) alr = -1024;
            wpath = 2.0 * (s_d2sf_sin[alr & 4095] / 4096.0) / (double)ld * (4096.0 / 6.283185307179586) / g;
        }
    }
    /* C456 (10) (#161): the pursuit in the TRAVEL frame. Driver 2's car slides through corners (its nose 10-15 deg inside its path:
     * 'dir' is the body, not the path), and so does ours with the grip words: the bearing from the body heading looked small and the
     * route's own turn from the body directions (dpsi) looked large -> the pursuit's correction steered OUT of the bend (M6 sub 3
     * route 150-190: wheel -28 / -1 where Driver 2 held -352 / -288, 400 D1 wide into a post, wedged; every run). Now: the car's
     * bearing from its velocity direction, the route's from its path tangent (route point bi -> bi + 2) to the same target point
     * (CHI_C456_VDIR=0 off) */
    s_c456_hv = -1;
    if (c456_on() && getenv("CHI_C456_VDIR") && atoi(getenv("CHI_C456_VDIR")) > 0 && av > 40 && vf > 0 && bi + 2 < s_c386_n && ld > 300) {
        int64_t ex = s_c386_p[bi + 2].x - s_c386_p[bi].x, ez = s_c386_p[bi + 2].z - s_c386_p[bi].z;
        if (ex * ex + ez * ez > 40 * 40) {
            int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
            int32_t rt = u2w_ratan2(&s_u2w, (int32_t)ex, (int32_t)ez) & 4095;
            int32_t mx = s_c386_p[bi].x + (int32_t)((int64_t)(s_c386_p[bi + 1].x - s_c386_p[bi].x) * bf / 256);
            int32_t mz = s_c386_p[bi].z + (int32_t)((int64_t)(s_c386_p[bi + 1].z - s_c386_p[bi].z) * bf / 256);
            int32_t alr = ((u2w_ratan2(&s_u2w, tx - mx, tz - mz) - rt + 2048) & 4095) - 2048;
            wpath = 2.0 * (s_d2sf_sin[alr & 4095] / 4096.0) / (double)ld * (4096.0 / 6.283185307179586) / c386_geff();
            /* the car's pursuit heading: body heading turned towards the travel direction by CHI_C456_VDIR percent (default 50; all of
             * it spun the car out of two handbrake turns and slowed M2: lag 0 -> 26 frames), only while the slide is < 45 deg */
            static int vk = -1;
            if (vk < 0) { const char* e2 = getenv("CHI_C456_VDIR"); vk = e2 && *e2 ? atoi(e2) : 50; if (vk == 1) vk = 50; }
            int32_t hb0 = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u), hv = u2w_ratan2(&s_u2w, vx >> 8, vz >> 8) & 4095;
            int32_t sd = ((hv - hb0 + 2048) & 4095) - 2048;
            if (sd > -512 && sd < 512) s_c456_hv = (hb0 + sd * vk / 100) & 4095;
        }
    }
    if (crz) { ff = 0; wpath = 0; }                           /* C456 (20): not Driver 2's steering into / off its crash: plain pursuit */
    /* the route reverses here (Driver 2's driver backed up: 3-point turns): drive backwards along it */
    int rev = s_c386_p[bi].rv || (bi + 1 < s_c386_n && s_c386_p[bi + 1].rv && s_c386_p[bi].thr < 0);
    if (fin) rev = 0;                                         /* (C456 (6)) */
    if (rev) vt = -(vh > 4 ? vh : 4);
    {   /* C397: the route point is behind the car (it overshot a tight turn / the route doubles back) and close: back up towards
         * it (a 3-point turn) instead of circling at the route's crawl speed; off the route: at least a manoeuvring speed */
        int32_t brg = u2w_ratan2(&s_u2w, tx - x, tz - z), al0 = ((brg - (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u) + 2048) & 4095) - 2048;
        int32_t aa = al0 < 0 ? -al0 : al0;
        static int c397 = -1;
        if (c397 < 0) c397 = c397_on();
        int32_t hrel = ((int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u) - s_c386_p[bi].dir + 2048) & 4095;
        hrel = hrel > 2048 ? hrel - 4096 : hrel;
        if (c456_on()) hrel = (((int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u) - s_c386_p[bi].dir + 2048) & 4095) - 2048;   /* C456 (13) (#161): #159's
                                                               * hrel kept the +2048 (0 = facing BACKWARDS): its K-turn fired for a car facing the route and
                                                               * the 'back up along the route at 40' rule for a car facing against it -> M6 sub 3 drove 2000
                                                               * frames backwards after a spin (f960 -> end) */
        if (fin) {}                                           /* (C456 (6): parking at Driver 2's destination) */
        else if (c397 && !rev && aa > 1150 && lat < 3000 && av < 60 && c456_on() && (hrel > 1100 || hrel < -1100)) {
            /* C456: facing against the route (after a spin): a K-turn (C386's reverse with the opposite lock, 40 frames), not
             * backing along the route for good (M6 sub 5: 2700 frames backwards at 40 - a fixed point of the rule below) */
            if (s_u2.c386_rev == 0 && vf < 20) { s_u2.c386_rev = 40; s_u2.c386_stuck = 0;
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d chase car %d facing against the route (route %d): K-turn\n", (int)s_u2.frame, k, bi + s_c386_f0); }
        }
        else if (c397 && !rev && aa > 1150 && lat < 3000 && av < 60) { rev = 1; vt = -(vh > 40 && !c456_on() ? vh : 40); }   /* (C456: backing up at 40, not at the route's speed: M6 sub 5 circled backwards at 190) */
        else if (c397 && !rev && lat > 400 && vt < 40) vt = 40;
    }
    /* C399 (#125): released (mission.c RegisterChaseHit's budget -> SetConfusedCar = CIV_AI_THRUST_STOP, or the stream's length ->
     * Get's handbrake pad): Driver 2's car stops at once where it is - ours too, not where the reference stopped (a lagging car
     * drove on: M13 ~180 frames, out of time). CHI_C399=0 = the old 'brake at the reference's stop' */
    {
        static int c399 = -1;
        if (c399 < 0) { const char* e = getenv("CHI_C399"); c399 = !(e && *e == '0'); }   /* default ON since #125's window 13.11. (=0 off) */
        if (c399 && s_u2.cs_state == 2) { vt = 0; rev = 0; }
    }
    int c399stop = s_u2.cs_state == 2 && c386_c399();
    /* C456 (1) / (2): Driver 2's handbrake turn here (its pad at bi + 1) or just after one (24 route frames: its countersteer) */
    int hbnow = 0, hbzone = 0;
    s_c456_dwa = 0;
    if (c456_on()) {
        int32_t hcar = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u), dh = ((hcar - s_u2.c456_ph + 2048) & 4095) - 2048;
        s_u2.c456_ph = hcar;
        if (c456_part("CHI_C456_HB") && s_u2.cs_state == 1 && !rev && s_u2.c386_rev == 0) {
            /* closed loop on Driver 2's own rotation: the handbrake only while the car's heading lags Driver 2's heading (3 route
             * frames ahead) in the turn's direction by > 60 (5 deg): Driver 1's car rotates faster on the handbrake (a first open-loop
             * version spun it: M6 sub 5 route 433) */
            int hz = 0;
            for (int q = -6; q <= 2; q++) { int jq = bi + q; if (jq >= 0 && jq < s_c386_n && s_c386_p[jq].hb) hz = 1; }
            if (hz && av > 50 && lat < 400 && bi + 15 < s_c386_n) {
                int32_t rd = s_c386_p[bi + 3].dir, herr = ((rd - hcar + 2048) & 4095) - 2048;
                int32_t turn = ((s_c386_p[bi + 15].dir - s_c386_p[bi].dir + 2048) & 4095) - 2048;
                int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
                int32_t vd = u2w_ratan2(&s_u2w, vx >> 8, vz >> 8), sl = ((vd - hcar + 2048) & 4095) - 2048;
                if (sl < 0) sl = -sl;
                int32_t hp = herr - 8 * dh;                   /* (predicted 8 frames on: the yaw keeps going after the release) */
                if (c456_on() && getenv("CHI_C456_HBP") && *getenv("CHI_C456_HBP") == '1' && bi + 11 < s_c386_n)   /* C456 (16) (#166): both sides 8 frames on - Driver 2's body keeps
                                                               * rotating too (30-35 / frame in M6 sub 14's turn at route 670): against its
                                                               * heading 3 frames on, ours (15 / frame) looked on time and the handbrake
                                                               * stopped after 2 frames; the car under-rotated by 400 and ran wide.
                                                               * TEST ONLY (CHI_C456_HBP=1): it over-rotated and spun the car out of M6
                                                               * sub 14's turns at route 136 / 770 (snap oversteer) -> (19) instead */
                    hp = (((s_c386_p[bi + 11].dir - hcar + 2048) & 4095) - 2048) - 8 * dh;
                if (((turn > 0 && hp > 60) || (turn < 0 && hp < -60)) && sl < 700 && av >= C386_V(bi) * 4 / 5) hbnow = 1;
            }
            if (hbnow) s_u2.c456_pad[0] = s_u2.frame;
            hbzone = hbnow;
        }
        int kd = c456_kd();
        if (kd > 0 && !rev && !hbnow && av > 40 && dh > -300 && dh < 300 && s_u2.cs_state == 1) {   /* (2) (|dh| >= 300: a set-back frame) */
            int32_t vr = C386_V(bi), dr = bi + 1 < s_c386_n ? ((s_c386_p[bi + 1].dir - s_c386_p[bi].dir + 2048) & 4095) - 2048 : 0;
            double wref = vr > 5 ? (double)dr * av / vr : 0;  /* (the route's yaw rate at the car's speed) */
            double g = c386_geff();
            double d = -(kd / 100.0) * ((double)dh - wref) / (g * av);
            if (d > 200) d = 200;
            if (d < -200) d = -200;
            s_c456_dwa = d;
            if (d > 16 || d < -16) s_u2.c456_dmp++;
        }
    }
    int32_t alpha = 0, wa = c386_steer(car, tx, tz, ld, ff, wpath, &alpha, rev), thr = 0, hb = 0;
    s_c456_dwa = 0; s_c456_hv = -1;
    c386_throttle(car, vt, full, &thr, &hb);
    {   /* turning hard: Driver 1's StepOneCar moves the friction split to the front wheels while braking (0x5AD of 0x780, against
         * 0x334 under throttle): a touch of brake (thrust -1) = ProcessCarPad's autoBrake effect the record does not get
         * (test switch CHI_C386_TURNBRAKE, default on) */
        static int tb = -1;
        if (tb < 0) { const char* e = getenv("CHI_C386_TURNBRAKE"); tb = e && *e ? atoi(e) : 200; }
        int32_t aw = wa < 0 ? -wa : wa;
        static int tbg = -1;
        if (tbg < 0) { const char* e = getenv("CHI_C386_TBGRIP"); tbg = e && *e == '1'; }
        if (tb > 0 && aw >= tb && vf > 120 && thr >= 0 && (tbg || !c386_grip_state()) && !hbzone) thr = -1;   /* (C456: not in Driver 2's handbrake turn) */
          /* (fast corners only: at low speed it starved the car, M26) */   /* (with Driver 2's grip rule: test CHI_C386_TBGRIP) */
        if (aw >= 256 && thr < -full / (c443_on() ? 8 : 4) && vf > 60) thr = -full / (c443_on() ? 8 : 4);   /* (C443: braking at lock = front lock-up = understeer off the cliff road (M38): lift, brake 1/8) */   /* (hard braking on full lock spins Driver 1's car: locked wheels) */
    }
    int yz = 0;                                               /* C456 (19) (#166): a corner of the route where the yaw keeper acts */
    if (c456_part("CHI_C456_YAW") && s_u2.cs_state == 1 && !s_u2.over && !rev && s_u2.c386_rev == 0 && !fin && av > 40 && lat < 600 && bi + 4 < s_c386_n) {
        for (int q = -6; q <= 2 && !yz; q++) { int jq = bi + q; if (jq >= 0 && jq < s_c386_n && s_c386_p[jq].hb) yz = 1; }
        for (int q = 0; q <= 3 && !yz; q++) { int32_t rr = ((s_c386_p[bi + q + 1].dir - s_c386_p[bi + q].dir + 2048) & 4095) - 2048; if (rr >= 12 || rr <= -12) yz = 1; }
    }
    if (!rev && !hbzone && !yz) {   /* (C456 (19): not against the yaw keeper) */   /* (C456: in / after Driver 2's handbrake turn its own countersteer = the feed-forward) */   /* sliding (heading 18+ deg off the direction of travel): countersteer towards the travel direction, no throttle / brake
                   * (a spin otherwise ends in a wall: M26 / M38 runs) */
        int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
        int32_t hh = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u);
        if (av > 100) {                                       /* (low speed: no countersteer - it rocked M26's long car) */
            int32_t vd = u2w_ratan2(&s_u2w, vx >> 8, vz >> 8), sl = ((vd - hh + 2048) & 4095) - 2048, as = sl < 0 ? -sl : sl;
            if (as > (c386_grip_state() ? 320 : 200) && as < 1500) {
                int32_t w0 = (int32_t)psx_mod_read_word(car + 0xF4u), want = (sl > 0) == (s_c386_g > 0) ? 511 : -511;
                wa = want > w0 + 64 ? w0 + 64 : want < w0 - 64 ? w0 - 64 : want;
                thr = 0; hb = 0;
            }
        }
    }
    if (hbnow) {                                              /* C456 (1): Driver 2's pad of this spot - handbrake, its thrust, its wheel */
        const C386Pt* q = &s_c386_p[bi + 1];
        int32_t w0 = (int32_t)psx_mod_read_word(car + 0xF4u), want = q->wa;
        wa = want > w0 + 128 ? w0 + 128 : want < w0 - 128 ? w0 - 128 : want;
        hb = 1; thr = q->thr > 0 ? (int32_t)((int64_t)q->thr * 132 / 100) : q->thr < 0 ? -full : 0;
        s_u2.c456_hb++;
    }
    {   /* traction: the driven wheels spinning far faster than the car (a steep climb, loose ground) -> less throttle, as a driver
         * feathers it (test CHI_C386_TC=0 off) */
        static int tc = -1;
        if (tc < 0) { const char* e = getenv("CHI_C386_TC"); tc = !(e && *e == '0'); }
        int32_t ws = (int32_t)psx_mod_read_word(car + 0x104u);
        if (tc && thr > 0 && ws > 0 && (int64_t)ws > (int64_t)(av + 40) * 4096 * 3 / 2) thr = thr * 2 / 5;
    }
    /* unstuck: throttle on, not moving for 45 frames -> 40 frames reversing with the opposite lock */
    if (s_u2.c386_rev > 0) {
        s_u2.c386_rev--;
        thr = -full * 6 / 10; hb = 0;
        int32_t w0 = (int32_t)psx_mod_read_word(car + 0xF4u), want = alpha >= 0 ? -400 : 400;
        if (s_c386_g < 0) want = -want;
        wa = want > w0 + 64 ? w0 + 64 : want < w0 - 64 ? w0 - 64 : want;
        if (c456_on() && av > 15 && alpha < 250 && alpha > -250) s_u2.c386_rev = 0;   /* C456 (7): the nose points at the route again -> forward (the
                                                                * full 30 + 40 frames backed it 900 off the route: M6 sub 5 route 2069) */
        if (!s_u2.c386_rev) { s_u2.c386_stuck = 0; s_u2.c456_pad[1] = s_u2.frame; }   /* (C456 (14): the manoeuvre's end) */
    } else if (!rev && vt > 15 && ((av < 3 && thr > 0) || (av < 40 && vt > av + 30 && lat > 600))) {   /* (standing, or crawling against a wall off the route) */
        if (++s_u2.c386_stuck > (c456_on() ? 15 : 45)) {   /* (C456 (7): against a wall 15 frames -> back off at once, 30 frames) */
            s_u2.c386_rev = c456_on() ? 30 : 40;
            if (abs(bi - s_u2.c386_tryspot) < 25) s_u2.c386_tries++; else { s_u2.c386_tries = 1; s_u2.c386_tryspot = bi; }
            /* stuck at the same route spot for the 3rd time (a wall our world has and Driver 2's had not, a car wedged):
             * out of the player's sight, the car is set back onto Driver 2's route 25 frames on, at the route's speed - the
             * rule Driver 2 itself uses for cars nobody sees (civ_ai.c ping-out / ping-in, leadai.c FakeMotion); never in view.
             * CHI_C386_UNSEEN=0 = off */
            static int un = -1;
            if (un < 0) { const char* e = getenv("CHI_C386_UNSEEN"); un = !(e && *e == '0'); }
            int j = bi + 25 < s_c386_n - 1 ? bi + 25 : s_c386_n - 2;
            if (un && s_u2.c386_tries >= 3 && j > bi && !c353_visible(x, z) && !c353_visible(s_c386_p[j].x, s_c386_p[j].z)) {
                int32_t d = s_c386_p[j].dir & 4095, sp = C386_V(j);
                c3_place(car, s_c386_p[j].x, s_c386_p[j].z, d, c443_on() ? s_c386_p[j].y2 : INT32_MIN);   /* (C443: on the route's level) */
                psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)(((int64_t)sp * s_d2sf_sin[d]) )); psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)(((int64_t)sp * s_d2sf_cos[d])));
                s_u2.c386_m = ((s_c386_f0 + j) << 8); s_u2.c386_rev = 0; s_u2.c386_stuck = 0; s_u2.c386_tries = 0; s_u2.c386_recov++;
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d chase car %d set back onto the route at %d out of sight (stuck 3x)\n", (int)s_u2.frame, k, j + s_c386_f0);
            }
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d chase car %d stuck (route %d.%03d, deviation %d): reversing\n", (int)s_u2.frame, k,
                                  bi + s_c386_f0, bf * 1000 / 256, (int)lat);
        }
    } else if (s_u2.c386_stuck > 0) s_u2.c386_stuck--;
    int lk = 0;
    if (c456_part("CHI_C456_LINE") && s_u2.cs_state == 1 && !s_u2.over && !rev && s_u2.c386_rev == 0 && !fin && vf > 20 && lat < 800) {
        /* C456 (18) (#166, BEYOND Driver 2 - its car needs none: it replays its pads in its own world): the line keeper. Driver
         * 1's version of the chase car leaves Driver 2's corners 100-400 D1 wide (less grip / another slide) and hits the lamp
         * posts / building corners Driver 2's car only glances (M6 sub 3 route 190, 5 2069, 11 1164, 14 701). Closed loop on
         * POSITION: the car's direction of travel turns towards Driver 2's line 300 + 2 x speed D1 ahead of the matched spot by
         * at most 8 + lat / 8 (<= 32) / 4096 a frame (0.7-2.8 deg; the speed is kept) - C443 (6)'s grip assist on every frame
         * of the stream, not only at full lock. The body follows on its own tyres. CHI_C456_LINE=0 off, CHI_C456_LINEK=n the
         * step cap */
        static int lkc = -1;
        if (lkc < 0) { const char* e = getenv("CHI_C456_LINEK"); lkc = e && *e ? atoi(e) : 32; }
        int32_t L = 300 + 2 * av, acc2 = 0, px2 = s_c386_p[bi].x + (int32_t)((int64_t)(s_c386_p[bi + 1].x - s_c386_p[bi].x) * bf / 256);
        int32_t pz2 = s_c386_p[bi].z + (int32_t)((int64_t)(s_c386_p[bi + 1].z - s_c386_p[bi].z) * bf / 256), qx = px2, qz = pz2;
        for (int j = bi + 1; j < s_c386_n; j++) {
            int32_t sl = c386_isqrt((int64_t)(s_c386_p[j].x - px2) * (s_c386_p[j].x - px2) + (int64_t)(s_c386_p[j].z - pz2) * (s_c386_p[j].z - pz2));
            if (acc2 + sl >= L && sl > 0) { int32_t r = L - acc2; qx = px2 + (int32_t)((int64_t)(s_c386_p[j].x - px2) * r / sl); qz = pz2 + (int32_t)((int64_t)(s_c386_p[j].z - pz2) * r / sl); break; }
            acc2 += sl; px2 = s_c386_p[j].x; pz2 = s_c386_p[j].z; qx = px2; qz = pz2;
        }
        int lz = yz;                                          /* (a corner of Driver 2's path: (19)'s zone or its body turned >= 12 a frame within
                                                               * the last 10 route frames - our path still lags it after the turn, M6 sub 9 route 1007-1020) */
        for (int q = -10; q <= 3 && !lz; q++) { int jq = bi + q; if (jq >= 0 && jq + 1 < s_c386_n) { int32_t rr = ((s_c386_p[jq + 1].dir - s_c386_p[jq].dir + 2048) & 4095) - 2048; if (rr >= 12 || rr <= -12) lz = 1; } }
        int64_t ex = qx - x, ez = qz - z;
        if (ex * ex + ez * ez > 150LL * 150) {
            int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
            int32_t vd = u2w_ratan2(&s_u2w, vx >> 8, vz >> 8), brg = u2w_ratan2(&s_u2w, (int32_t)ex, (int32_t)ez);
            int32_t df = ((brg - vd + 2048) & 4095) - 2048, st = lz ? 24 + lat / 3 : 8 + lat / 8;   /* (in / just after a corner: 24 + lat / 3, <= 48: Driver 2's path turns 37 / frame in M6 sub 9's
                                                               * handbrake turn at route 990, ours 13 on its own tyres) */
            if (st > (lz ? lkc * 3 / 2 : lkc)) st = lz ? lkc * 3 / 2 : lkc;
            if (df > 1024 || df < -1024) df = 0;               /* (the point behind: not this rule's business) */
            if (df > st) df = st;
            if (df < -st) df = -st;
            if (df > 1 || df < -1) {
                double a = df * (6.283185307179586 / 4096.0), c = cos(a), sn = sin(a);
                int32_t nx = (int32_t)lround(vx * c + vz * sn), nz = (int32_t)lround(vz * c - vx * sn);
                psx_mod_write_word(car + 0x40u, (uint32_t)nx); psx_mod_write_word(car + 0x48u, (uint32_t)nz);
                s_u2.c456_pad[2]++; lk = 1;
            }
        }
    }
    if (c456_part("CHI_C456_YAW") && s_u2.cs_state == 1 && !s_u2.over && !rev && s_u2.c386_rev == 0 && !fin && av > 40 && lat < 600 && bi + 4 < s_c386_n) {
        /* C456 (19) (#166, BEYOND Driver 2 like (18)): the yaw keeper in Driver 2's corners. Its car rotates 30-35 / 4096 a frame
         * through a handbrake turn (the rear slides; M6 sub 14 route 670-707: 1972 -> 3030); Driver 1's version on the same pad
         * either under-rotates (15 / frame, 400 behind, wide into the lamp post at 701) or - on more handbrake - snaps round
         * (route 136 / 770 with (16)). In a corner of the route (Driver 2's handbrake within 6 frames, or its body turning >= 12 a
         * frame within 3) the car's yaw rate (+0x50; 25947 per unit a frame, fitted on M6 sub 14) is steered towards Driver 2's
         * at the car's speed + 0.15 x the heading error to (its own travel direction + Driver 2's slide angle there), at most 4 units / frame of change
         * a frame, |rate| <= 60. The car then turns like Driver 2's car turned there. CHI_C456_YAW=0 off */
        if (yz) {
            int32_t hcar = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u), vr = C386_V(bi);
            int32_t rr = ((s_c386_p[bi + 1].dir - s_c386_p[bi].dir + 2048) & 4095) - 2048;
            int32_t herr = ((s_c386_p[bi + 1].dir - hcar + 2048) & 4095) - 2048;
            {   /* the body's target = our own direction of travel + Driver 2's slide angle at the spot (its body vs its path): a
                 * body on Driver 2's heading while our path still lagged it spun the car (M6 sub 5 route 1100: body 3829 = Driver 2's,
                 * travel 3364, countersteer, 300 wide, K-turn) */
                int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
                int64_t ex = s_c386_p[bi + 2].x - s_c386_p[bi].x, ez = s_c386_p[bi + 2].z - s_c386_p[bi].z;
                if (ex * ex + ez * ez > 30 * 30) {
                    int32_t pt = u2w_ratan2(&s_u2w, (int32_t)ex, (int32_t)ez), sl2 = ((s_c386_p[bi + 1].dir - pt + 2048) & 4095) - 2048;
                    int32_t vd = u2w_ratan2(&s_u2w, vx >> 8, vz >> 8);
                    herr = ((vd + sl2 - hcar + 2048) & 4095) - 2048;
                }
            }
            if (herr > 400) herr = 400;
            if (herr < -400) herr = -400;
            double wdes = (vr > 5 ? (double)rr * av / vr : (double)rr) + 0.15 * herr;
            if (wdes > 60) wdes = 60;
            if (wdes < -60) wdes = -60;
            int32_t sp = (int32_t)psx_mod_read_word(car + 0x50u);
            double wnow = sp / 25947.0, dw = wdes - wnow;
            if (dw > 4) dw = 4;
            if (dw < -4) dw = -4;
            psx_mod_write_word(car + 0x50u, (uint32_t)(int32_t)lround((wnow + dw) * 25947.0));
            s_u2.c456_pad[4]++;
        }
    }
    if (c443_on() && s_u2.cs_state == 1 && !rev && s_u2.c386_rev == 0 && !hbnow && !lk) {   /* C443 (6): Driver 2's cornering grip (C456: not during its handbrake pad; not when (18) acted) */
        /* Driver 2's chase car corners on ProcessCarPad's autoBrake front grip, Driver 1's traffic car cannot hold the same line
         * (M38's cliff roads: full lock and still drifting off the edge at the route's speed). While the controller's wheel is at
         * its lock and the car is off the line, the missing side grip is added: the car's velocity turns towards the pursuit
         * point by at most 16 / 4096 a frame (1.4 deg; magnitude kept) - the tyres then pull the body round as with more grip.
         * CHI_C443_ASSIST=0 off, =n the step. */
        static int as = -1;
        if (as < 0) { const char* e = getenv("CHI_C443_ASSIST"); as = e && *e ? atoi(e) : 16; }
        int32_t aw0 = wa < 0 ? -wa : wa;
        if (as > 0 && aw0 >= 300 && av > 30 && lat > 120) {
            int32_t vx = (int32_t)psx_mod_read_word(car + 0x40u), vz = (int32_t)psx_mod_read_word(car + 0x48u);
            int32_t vd = u2w_ratan2(&s_u2w, vx >> 8, vz >> 8), brg = u2w_ratan2(&s_u2w, tx - x, tz - z);
            int32_t df = ((brg - vd + 2048) & 4095) - 2048;
            int32_t st = as * (lat > 600 ? 2 : 1);
            if (df > st) df = st;
            if (df < -st) df = -st;
            if (df) {
                double a = df * (6.283185307179586 / 4096.0), c = cos(a), sn = sin(a);
                /* (ratan2(x, z): angle from +z towards +x; rotating the bearing by a: x' = x cos + z sin, z' = z cos - x sin) */
                int32_t nx = (int32_t)lround(vx * c + vz * sn), nz = (int32_t)lround(vz * c - vx * sn);
                psx_mod_write_word(car + 0x40u, (uint32_t)nx); psx_mod_write_word(car + 0x48u, (uint32_t)nz);
                s_u2.c443_pad[0]++;
            }
        }
    }
    if (c443_on() && s_u2.cs_state == 1 && !s_u2.over) {      /* C443 (1) + (3) (not after the mission's end) */
        if (s_u2.c443_aq <= 0) s_u2.c443_aq = 1000;
        int32_t pw = s_u2.c397_pw < 0 ? -s_u2.c397_pw : s_u2.c397_pw;
        int jb = bi + 10 < s_c386_n ? bi + 10 : s_c386_n - 1;
        int32_t rb = ((s_c386_p[jb].dir - s_c386_p[bi].dir + 2048) & 4095) - 2048;   /* (only in a real bend of the route: not a weave) */
        if (pw >= 440 && (rb > 200 || rb < -200) && lat > 150 && lat > s_u2.c443_plat + 1 && av > 50 && !rev) { s_u2.c443_aq -= 10; if (s_u2.c443_aq < 450) s_u2.c443_aq = 450; }
        else if (lat < 150 && s_u2.c443_aq < 1000) s_u2.c443_aq += 1;
        s_u2.c443_plat = lat;
        {   /* test aid CHI_C443_LOG=n: a line every n frames */
            static int lg = -1;
            if (lg < 0) { const char* e = getenv("CHI_C443_LOG"); lg = e && *e ? atoi(e) : 0; }
            if (lg > 0 && s_u2.frame % lg == 0)
                fprintf(stdout, "driver.chicago: U2 C443L f%d r %d lat %d car %d %d %d rt %d %d %d up %d v %d vt %d wa %d thr %d aq %d vis %d lost %d tilt %d\n", (int)s_u2.frame, bi + s_c386_f0, (int)lat,
                        (int)x, (int)(int32_t)psx_mod_read_word(car + 0x1Cu), (int)z, (int)s_c386_p[bi].x, (int)(-(int64_t)s_c386_p[bi].y2 * s_d2sf_scale / 65536), (int)s_c386_p[bi].z,
                        (int)(int16_t)psx_mod_read_half(car + 0xCu), (int)vf, (int)vt, (int)wa, (int)thr, (int)s_u2.c443_aq, c353_visible(x, z), (int)s_u2.c443_lost, (int)s_u2.c443_tilt);
        }
        int32_t up = (int16_t)psx_mod_read_half(car + 0xCu);
        s_u2.c443_lost = lat > 1200 ? s_u2.c443_lost + 1 : 0;
        int32_t rup = s_c386_p[bi].up < 0 ? -s_c386_p[bi].up : s_c386_p[bi].up;   /* Driver 2's car tilts on its own at some spots (M38 sub 2 route
                                                                              * 1117-1162: two wheels, up 1720): only a tilt beyond its counts */
        for (int q = -15; q <= 15; q += 5) { int jq = bi + q; if (jq >= 0 && jq < s_c386_n) { int32_t u2 = s_c386_p[jq].up < 0 ? -s_c386_p[jq].up : s_c386_p[jq].up; if (u2 < rup) rup = u2; } }
        int beyond = up < 2900 && up < rup - 400;
        int32_t pup_now = up;
        {   /* C443 (7): Driver 1's version of the car rolls / pitches over where Driver 2's car stays on its wheels (M11 sub 9's
             * truck over a crest at route 166-180, M38's Rio crests): tilted > 22 deg and beyond Driver 2's own tilt here -> the
             * roll / pitch rates (angular velocity x / z, car +0x4C / +0x54) halved a frame, the yaw rate kept (an anti-roll
             * damper: Driver 2's car has the grip / mass that keeps it upright). CHI_C443_ROLL=0 off */
            static int rl = -1;
            if (rl < 0) { const char* e = getenv("CHI_C443_ROLL"); rl = !(e && *e == '0'); }
            if (rl && up < 3800 && up < rup - 300 && up < s_u2.c443_pup) {   /* (only while tipping further: righting stays free) */
                int32_t wx = (int32_t)psx_mod_read_word(car + 0x4Cu), wz = (int32_t)psx_mod_read_word(car + 0x54u);
                psx_mod_write_word(car + 0x4Cu, (uint32_t)(wx / 2)); psx_mod_write_word(car + 0x54u, (uint32_t)(wz / 2));
                s_u2.c443_pad[0] += 0x10000;                         /* (statistics: damped frames in the high half) */
            }
        }
        s_u2.c443_tilt = beyond ? s_u2.c443_tilt + 1 : (s_u2.c443_tilt > 0 ? s_u2.c443_tilt - 1 : 0);
        if (up < 3600 && up < rup - 400) s_u2.c443_pad[1]++;                /* (statistics: frames tilted beyond Driver 2's car) */
        if (up < 3600) s_u2.c443_pad[2]++;                                 /* (frames tilted at all) */
        s_u2.c443_pup = pup_now;
        static int fv = -1;                                   /* CHI_C443_FLIPVIEW=1 (beyond Driver 2's unseen rule, default OFF): a car on its
                                                               * roof for 5 s is set back even in view (Driver 2's chase car never lies there) */
        if (fv < 0) { const char* e = getenv("CHI_C443_FLIPVIEW"); fv = e && *e == '1'; }
        int roof = fv && up < 2000 && s_u2.c443_tilt >= 150;   /* (on its roof or its side) */
        if ((s_u2.c443_lost >= 30 || s_u2.c443_tilt >= 20) && (!c353_visible(x, z) || roof)) {
            int j0 = tnow - 10, jmin = bi + 10 < s_c386_n - 2 ? bi + 10 : s_c386_n - 2, jj = -1;
            if (j0 > s_c386_n - 2) j0 = s_c386_n - 2;
            if (j0 < jmin) j0 = jmin;
            int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
            for (int j = j0; j >= jmin && j >= 0; j -= 10) {
                int64_t dx = s_c386_p[j].x - px, dz = s_c386_p[j].z - pz;
                if (dx * dx + dz * dz > 2500LL * 2500 && (roof || !c353_visible(s_c386_p[j].x, s_c386_p[j].z))
                    && (!c452_mode() || dx * dx + dz * dz < 12000LL * 12000)) { jj = j; break; }   /* C452 (#155): never beyond 12000 D1 of the player
                                                               * (M6 sub 8: 2971 -> 3265 = 21592 away = 'lost him' the next frame) */
            }
            if (jj >= 0) {
                int32_t d = s_c386_p[jj].dir & 4095, sp = C386_V(jj);
                c3_place(car, s_c386_p[jj].x, s_c386_p[jj].z, d, s_c386_p[jj].y2);
                psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)((int64_t)sp * s_d2sf_sin[d])); psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)((int64_t)sp * s_d2sf_cos[d]));
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 C443 f%d chase car %d set back onto the route at %d (was %d.%02d, %d off, tilt %d / up %d) out of sight\n",
                                      (int)s_u2.frame, k, jj + s_c386_f0, bi + s_c386_f0, bf * 100 / 256, (int)lat, (int)s_u2.c443_tilt, (int)up);
                s_u2.c386_m = (s_c386_f0 + jj) << 8; s_u2.c386_rev = 0; s_u2.c386_stuck = 0; s_u2.c386_tries = 0;
                s_u2.c443_lost = s_u2.c443_tilt = 0; s_u2.c443_plat = 0; s_u2.c443_recov++; s_u2.c386_recov++;
                wa = 0; thr = 0; hb = 0;
                lat = 0;
            }
        }
    }
    c452_chase(k, car, bi, tnow, lat, x, z, &wa, &thr, &hb);   /* C452 (#155): route-progress watchdog (CHI_C452, default OFF) */
    if (c399stop) {                                           /* C399: SetConfusedCar - thrust STOP, the wheel straightens (no more route
                                                               * steering: the confused car scraped walls on full lock, M26) */
        int32_t w0 = (int32_t)psx_mod_read_word(car + 0xF4u);
        wa = w0 > 64 ? w0 - 64 : w0 < -64 ? w0 + 64 : 0;
        if (vf > 3) { thr = -full; hb = 0; } else { thr = 0; hb = 1; }
        if (c535_hold()) { thr = 0; hb = 1; }                 /* C535 (#184, CHI_C535): the mission is over complete - the handbrake held (user rule) */
    }
    c386_grip_rt(1);                                         /* (test aid CHI_C386_GRIPRT: the exe group's words at run time) */
    c386_mass_set(s_u2.cs_state == 1 ? (int)psx_mod_read_byte(car) : 0);   /* Driver 2's infinite mass while the stream runs (exe group c386) */
    {   /* (test CHI_C386_ABREF=0: the heuristic instead of the route's autoBrake) */
        static int abref = -1;
        if (abref < 0) { const char* e = getenv("CHI_C386_ABREF"); abref = !(e && *e == '0'); }
        c386_autobrake(car, wa, (int32_t)psx_mod_read_word(car + 0xF4u), abref && !rev ? s_c386_p[bi].ab : -1);
    }   /* ProcessCarPad's autoBrake (Driver 2's grip rule, exe group c386) */
    s_u2.c397_pw = wa;                                        /* (C397: the wheel angle this frame's yaw answers) */
    s_u2.c397_pt = thr; s_u2.c397_pv = vf;
    psx_mod_write_word(car + 0xF4u, (uint32_t)wa);
    psx_mod_write_word(car + 0xF0u, (uint32_t)thr);
    psx_mod_write_word(car + 0xFCu, (uint32_t)hb);
    psx_mod_write_word(car + 0x100u, c448_wheelspin(bi));      /* (0 unless CHI_C448 bit 2, #153) */
    /* statistics: route (lateral) deviation, time lag, distance to Driver 2's car now; hits (damage word steps) */
    if (s_u2.cs_state == 1 && !s_u2.over) {
        const C386Pt* r = &s_c386_p[tnow];
        int32_t dev = c386_isqrt((int64_t)(r->x - x) * (r->x - x) + (int64_t)(r->z - z) * (r->z - z));
        s_u2.c386_n++;
        s_u2.c386_lat_sum += lat; if (lat > s_u2.c386_lat_max) s_u2.c386_lat_max = lat;
        s_u2.c386_lag_sum += lag; if ((lag < 0 ? -lag : lag) > s_u2.c386_lag_max) s_u2.c386_lag_max = lag < 0 ? -lag : lag;
        s_u2.c386_dev_sum += dev; if (dev > s_u2.c386_dev_max) s_u2.c386_dev_max = dev;
        int32_t d1 = (int32_t)psx_mod_read_half(car + 0x17Cu);
        if (d1 > s_u2.c386_dmg) {
            int byp = !chi_c204_u2_foot() && u2_lead_contact(k);
            s_u2.c386_hits++; if (byp) s_u2.c386_phits++;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d chase car %d hit (+%d damage, %s)\n", (int)s_u2.frame, k, (int)(d1 - s_u2.c386_dmg),
                                  byp ? "the player's car" : "wall / object / another car");
        }
        s_u2.c386_dmg = d1;
        if (c386_logn() > 0 && s_u2.frame % c386_logn() == 0)
            fprintf(stdout, "driver.chicago: U2 C386 f%d car %d route %d.%02d D2 now %d lag %d lat %d dev %d v %d vt %d wa %d thr %d hb %d al %d rev %d ff %d wp %d rhb %d rthr %d h %d vdir %d rdir %d spin %d ws %d vr %d lt %d hbn %d tf %d\n",
                    (int)s_u2.frame, k, bi + s_c386_f0, bf * 100 / 256, (int)(tnow + s_c386_f0), (int)lag, (int)lat, (int)dev, (int)vf, (int)vt,
                    (int)wa, (int)thr, (int)hb, (int)alpha, (int)s_u2.c386_rev, (int)ff, (int)wpath, (int)s_c386_p[bi].hb, (int)s_c386_p[bi].thr,
                    (int)(psx_mod_read_word(car + 0xF8u) & 4095u), (int)u2w_ratan2(&s_u2w, (int32_t)psx_mod_read_word(car + 0x40u) >> 8, (int32_t)psx_mod_read_word(car + 0x48u) >> 8),
                    (int)s_c386_p[bi].dir, (int)(int32_t)psx_mod_read_word(car + 0x50u), (int)(int32_t)psx_mod_read_word(car + 0x104u),
                    (int)C386_V(bi), (int)lt, (int)hbnow, (int)s_u2.c397_tf);
    }
    (void)m256;
    #undef C386_V
    #undef C456_SAME
}

/* ---- C389: M7's vans (civ_ai.c CreateCivCarWotDrivesABitThenStops) driven, not moved ------------------------------------- */
/* EVENT_CAR_SPEED 60 at the start (InitCar's linearVelocity), STOP_AT_NODE at DistanceTriggerCarMoves 5000 ahead: properVel =
 * velRatio x distToNode, velRatio = 60 x 4096 / (5000 - 3 colBox.vz); stop below 132 (u2_vans.c's law): the van's speed target,
 * its line the steering target; the car is a real Driver 1 car (state 10) */
static void c386_van_start(int i) {
    if (!c386_on() || i < 0 || i >= 8) return;
    int32_t* v = s_u2.van[i];
    int k = v[0];
    if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return;
    uint32_t car = U2_CAR(k);
    psx_mod_write_byte(U2_REC(k - 1) + 1u, (uint8_t)C129_STATE);
    psx_mod_write_word(car + 0xFCu, 0u);
    /* InitCar(..., speed EVENT_CAR_SPEED): linearVelocity = 60 x (RSIN, RCOS) (D2 x 4096 per frame) -> D1 */
    int32_t dir = v[3] & 4095;
    int64_t f = (int64_t)s_d2sf_scale;
    psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)((int64_t)U2_VAN_SPEED * s_d2sf_sin[dir] * f / 65536));
    psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)((int64_t)U2_VAN_SPEED * s_d2sf_cos[dir] * f / 65536));
    s_u2.c386_van[i] = 1;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d van car %d drives (real car, state 10)\n", (int)s_u2.frame, k);
}
/* C425 (Infrastructure #144, user probe 52 M7: 'the vans drive too far instead of stopping across the gap'; CHI_C425 runtime,
 * default OFF until tested; bit 1 = Driver 2's coast, bit 2 = the heavy blocker (beyond Driver 2)).
 * Driver 2 (REDRIVER2 civ_ai.c CreateCivCarWotDrivesABitThenStops): civDat.thrustState = CIV_AI_THRUST_STOP, ctrlState
 * STOP_AT_NODE, linearVelocity = EVENT_CAR_SPEED 60 x (RSIN, RCOS). With THRUST_STOP, CivControl keeps wheel_angle (0, no
 * CivSteerAngle) and CivAccel -> CivAccelTrafficRules' THRUST_STOP case returns 0 thrust (distToNode = -1: the velRatio /
 * stop-node law of STOP_AT_NODE never runs; CivAccel's obstacle braking only runs when thrustState != STOP). The van COASTS:
 * Driver 2's physics (u2_carsim, pad 0 from 60: v = 60 x 0.98694^t, about 4590 D2 on open ground) until it hits something -
 * M7's T2 / T5 start 2331 apart on one line facing each other and crash head-on into a block, T1 / T4 run into the compound's
 * walls ~1000 out (u2_carsim with Driver 2's boxes: devtest/infra144/sim). #98 / #125 (C389) used the stop-node law (stop at
 * 5000 - 132) plus SetUpCivCollFlags' braking for another car ahead (T2 / T5 stopped ~900 + 15 v apart = the open gap).
 * On: no steering, no throttle, no braking for others; brake only down to the D2 coast profile (Driver 1's rolling drag is
 * smaller); parked where it comes to rest. */
static int c425_on(int bit) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C425"); v = e && *e ? atoi(e) : 0; } return (v & bit) != 0; }
/* C425 bit 2 (user rule 14.11., beyond Driver 2: D2's vans are ordinary CIV_AI cars of normal mass; only CONTROL_TYPE_CUTSCENE
 * cars get infinite mass in handling.c CheckCarToCarCollisions): a van parked across the way is very heavy but not immovable.
 * Driver 1's car-car response (GlobalTimeStep pair loop, equal treatment) is scaled after the physics: the van keeps 1 / M of
 * its push (position, linear velocity; no turn), car 0 that hit it gets the impulse a mass ratio M gives (Delta v_player x
 * 2M / (M + 1) instead of x 1). M = CHI_C425_MASS (default 30). Only parked M7 vans (C389's), never other cars; Driver 1
 * cities / classic never run this (Driver 2 missions only). Host state: the pre-physics pose (re-taken every frame). */
static struct { int32_t k, pos[3], pos4[3], q[4], v0p[3]; int16_t m[9]; uint32_t head; int ok; } s_c425[8];
static int32_t c425_mass(void) { static int32_t v = -1; if (v < 0) { const char* e = getenv("CHI_C425_MASS"); v = e && *e ? atoi(e) : 30; if (v < 2) v = 2; } return v; }
static void c425_pre(void) {
    for (int i = 0; i < 8; i++) s_c425[i].ok = 0;
    if (!c425_on(2) || !c386_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    for (int i = 0; i < s_u2.van_n && i < 8; i++) {
        int k = s_u2.van[i][0];
        if (s_u2.c386_van[i] != 2 || k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k) || psx_mod_read_byte(U2_REC(k - 1) + 1u) != 1u) continue;
        uint32_t car = U2_CAR(k);
        s_c425[i].k = k; s_c425[i].ok = 1;
        for (int a = 0; a < 3; a++) { s_c425[i].pos[a] = (int32_t)psx_mod_read_word(car + 0x18u + 4u * a); s_c425[i].pos4[a] = (int32_t)psx_mod_read_word(car + 0x24u + 4u * a); }
        for (int a = 0; a < 4; a++) s_c425[i].q[a] = (int32_t)psx_mod_read_word(car + 0x30u + 4u * a);
        for (int a = 0; a < 9; a++) s_c425[i].m[a] = (int16_t)psx_mod_read_half(car + 4u + 2u * a);
        s_c425[i].head = psx_mod_read_word(car + 0xF8u);
        for (int a = 0; a < 3; a++) s_c425[i].v0p[a] = (int32_t)psx_mod_read_word(U2_CAR0 + 0x40u + 4u * a);
    }
}
static void c425_post(void) {
    if (!c425_on(2)) return;
    int32_t M = c425_mass();
    for (int i = 0; i < 8; i++) {
        if (!s_c425[i].ok) continue;
        int k = s_c425[i].k;
        if (!u2_rec_live(k)) continue;
        uint32_t car = U2_CAR(k);
        int32_t d[3], dv[3]; int moved = 0;
        for (int a = 0; a < 3; a++) {
            d[a] = (int32_t)psx_mod_read_word(car + 0x18u + 4u * a) - s_c425[i].pos[a];
            dv[a] = (int32_t)psx_mod_read_word(car + 0x40u + 4u * a);
            if (a != 1 && (d[a] || dv[a])) moved = 1;
        }
        if (!moved) continue;
        /* the van: 1 / M of the push (x / z), its pose otherwise kept (Driver 1's parked y / tilt as before the hit) */
        for (int a = 0; a < 3; a += 2) {
            int32_t p = s_c425[i].pos[a] + d[a] / M;
            psx_mod_write_word(car + 0x18u + 4u * a, (uint32_t)p);
            psx_mod_write_word(car + 0x24u + 4u * a, (uint32_t)(s_c425[i].pos4[a] + (d[a] / M) * 16));
            psx_mod_write_word(car + 0x40u + 4u * a, (uint32_t)(dv[a] / M));
        }
        psx_mod_write_word(car + 0x1Cu, (uint32_t)s_c425[i].pos[1]); psx_mod_write_word(car + 0x28u, (uint32_t)s_c425[i].pos4[1]);
        psx_mod_write_word(car + 0x44u, 0u);
        for (int a = 0; a < 4; a++) psx_mod_write_word(car + 0x30u + 4u * a, (uint32_t)s_c425[i].q[a]);
        for (int a = 0; a < 9; a++) psx_mod_write_half(car + 4u + 2u * a, (uint16_t)s_c425[i].m[a]);
        psx_mod_write_word(car + 0xF8u, s_c425[i].head);
        for (uint32_t o = 0x4Cu; o <= 0x54u; o += 4u) psx_mod_write_word(car + o, 0u);
        psx_mod_write_word(car + 0xC8u, psx_mod_read_word(car + 0x18u)); psx_mod_write_word(car + 0xD0u, psx_mod_read_word(car + 0x20u));
        /* car 0 that hit it: the heavy body's impulse (Driver 1 gave both the same: Delta v_0 = -Delta v_van) */
        int32_t x0 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), z0 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
        int64_t ddx = x0 - s_c425[i].pos[0], ddz = z0 - s_c425[i].pos[2];
        int extra = 0;
        if (ddx * ddx + ddz * ddz < 1600LL * 1600LL && !chi_c204_u2_foot()) {
            for (int a = 0; a < 3; a += 2) {
                int32_t add = (int32_t)(-(int64_t)dv[a] * (M - 1) / (M + 1));
                psx_mod_write_word(U2_CAR0 + 0x40u + 4u * a, (uint32_t)((int32_t)psx_mod_read_word(U2_CAR0 + 0x40u + 4u * a) + add));
            }
            extra = 1;
        }
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C425 f%d heavy van car %d pushed (%d, %d) -> kept 1/%d%s, player v (%d, %d)\n", (int)s_u2.frame, k,
                              (int)d[0], (int)d[2], (int)M, extra ? ", player bounced" : "",
                              (int)psx_mod_read_word(U2_CAR0 + 0x40u), (int)psx_mod_read_word(U2_CAR0 + 0x48u));
    }
}
/* C536 (Infrastructure #184, 20.11., user probe 55 M7 snaps 57 / 58: 'the blocking vans drive too far and never stop at their
 * places'; Strategy: measure Driver 2's rest points in REDRIVER2 itself). REDRIVER2 trace build (devtest/infra184_r2, mission 7,
 * Tanner posed beside each van inside its maxDistance, R2_CIVTRACE): every van made by civ_ai.c CreateCivCarWotDrivesABitThenStops
 * (EVENT_CAR_SPEED 60, THRUST_STOP) rolls 848 D2 along its start direction in 34 frames and stands (T1 848, T4 851, T7 848, T2 805,
 * T5 834, T3 894, T6 890; lateral <= 56; T2 / T5 stop 692 apart, no contact) - Driver 2's civ car on thrust 0 sheds its speed far
 * faster than #144's u2_carsim coast (4310-4590 D2) assumed. CHI_C536=1 (runtime, default OFF; also without CHI_C425 bit 1): the
 * van follows REDRIVER2's per-frame speed curve (T1, frames 201..234: 57 56 53 .. 1) as a function of the distance rolled and is
 * parked at 848 D2 (its rest point 2 s after the stop). The heavy parked van (C425 bit 2) is unchanged. */
static int c536_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C536"); v = e && *e == '1'; } return v; }
#define C536_REST 848
static int32_t c536_profile(int32_t along) {                  /* REDRIVER2 T1: speed (D2 / frame) in the frame that starts at 'along' */
    static const uint8_t d[34] = { 57, 56, 53, 51, 48, 47, 44, 42, 41, 38, 36, 34, 32, 30, 28, 26, 25, 22, 21, 19, 17, 16, 13, 12, 10, 9, 7, 5, 4, 2, 1, 1, 1, 1 };
    int32_t cum = 0;
    for (int i = 0; i < 34; i++) { if (along < cum + d[i]) return d[i]; cum += d[i]; }
    return 0;
}
static void c386_vans_frame(void) {
    if (!c386_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    for (int i = 0; i < s_u2.van_n && i < 8; i++) {
        int32_t* v = s_u2.van[i];
        int k = v[0];
        if (!s_u2.c386_van[i]) continue;
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k) || psx_mod_read_byte(U2_REC(k - 1) + 1u) == 0u) { s_u2.c386_van[i] = 0; v[5] = 2; continue; }
        if (s_u2.c386_van[i] == 2) continue;                  /* at rest: parked */
        uint32_t car = U2_CAR(k);
        if (psx_mod_read_byte(U2_REC(k - 1) + 1u) != (uint8_t)C129_STATE) psx_mod_write_byte(U2_REC(k - 1) + 1u, (uint8_t)C129_STATE);
        psx_mod_write_word(car + 0xC8u, psx_mod_read_word(car + 0x18u)); psx_mod_write_word(car + 0xD0u, psx_mod_read_word(car + 0x20u));
        int32_t dir = v[3] & 4095, s = s_d2sf_sin[dir], c = s_d2sf_cos[dir];
        int32_t x1 = (int32_t)psx_mod_read_word(car + 0x18u), z1 = (int32_t)psx_mod_read_word(car + 0x20u);
        int32_t x2 = u2_to_d2(x1, 0), z2 = u2_to_d2(z1, 1);
        int32_t along = (int32_t)(((int64_t)(x2 - v[1]) * s + (int64_t)(z2 - v[2]) * c) >> 12);   /* D2 driven along the line */
        v[4] = along * 16;
        int32_t rem = U2_VAN_DIST - along;
        int32_t sp = 0;                                       /* properVel (D2 / frame) */
        if (rem >= 132) {
            sp = (int32_t)((int64_t)U2_VAN_SPEED * rem / (U2_VAN_DIST - 3 * U2_VAN_COLVZ));
            if (sp > U2_VAN_SPEED) sp = U2_VAN_SPEED;
        }
        int32_t vt = sp * 132 / 100, vf = c386_vfwd(car), av = vf < 0 ? -vf : vf;
        if (c425_on(1) || c536_on()) {                        /* C425 (#144): Driver 2's van coasts (see c425_on); C536 (#184): measured profile */
            int32_t vd2 = 60 - along * 1306 / 100000;         /* D2 coast: v = 60 x 0.98694^t = 60 - 0.01306 x s (u2_carsim, pad 0) */
            if (c536_on()) vd2 = c536_profile(along);         /* C536: REDRIVER2's own vans: 848 D2 in 34 frames, then standing */
            if (c536_on() && along >= C536_REST - 2) {        /* C536: Driver 2's rest point reached -> parked there (no roll-on) */
                for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(car + o, 0u);
                s_u2.c386_van[i] = 2; v[5] = 2;
                psx_mod_write_byte(U2_REC(k - 1) + 1u, 1u); psx_mod_write_word(U2_REC(k - 1) + 0x28u, 0xFFFFFFFFu);
                psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 1);
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 C536 f%d van car %d at Driver 2's rest point: %d D2 along (D2 (%d, %d))\n", (int)s_u2.frame, k,
                                      (int)along, (int)x2, (int)z2);
                continue;
            }
            int32_t vtc = vd2 > 0 ? vd2 * 132 / 100 : 0;
            int32_t thr = 0;
            if (vf > vtc + 2) {                               /* (Driver 1's own rolling drag is smaller: brake down to the profile) */
                int32_t full = c386_full(4096), e = vf - vtc;
                thr = -(e >= 15 ? full : full * e / 15);
            }
            psx_mod_write_word(car + 0xF4u, 0u); psx_mod_write_word(car + 0xF0u, (uint32_t)thr);   /* wheel_angle stays 0 (THRUST_STOP: no CivSteerAngle) */
            psx_mod_write_word(car + 0xFCu, 0u); psx_mod_write_word(car + 0x100u, 0u);
            /* a hit (another van head-on: T2 / T5, a wall, a car): Driver 1's car-car response threw M7's head-on pair ~1700 D2 back
             * each (runner i144_m7: the gap 5784 D2 wide open); Driver 2's crash leaves them where they meet. Approximation (the
             * two-car crash of Driver 2 is not simulated): the van stops where the hit happens (speed below half the coast profile
             * or rolling back) */
            int hit = along > 50 && (vf < vtc / 2 || vf < -2);
            if (hit) for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(car + o, 0u);
            if (along > 50 && (av < 4 || hit)) {               /* at rest (the profile's end, another van, a wall): parked */
                s_u2.c386_van[i] = 2; v[5] = 2;
                psx_mod_write_byte(U2_REC(k - 1) + 1u, 1u); psx_mod_write_word(U2_REC(k - 1) + 0x28u, 0xFFFFFFFFu);
                psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 1);
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 C425 f%d van car %d at rest after %d D2 (coasted, D2 (%d, %d))\n", (int)s_u2.frame, k,
                                      (int)along, (int)x2, (int)z2);
            } else if (u2_log() && (s_u2.frame % 15) == 0)
                fprintf(stdout, "driver.chicago: U2 C425 f%d van car %d along %d v %d (profile %d) thr %d\n", (int)s_u2.frame, k, (int)along, (int)vf, (int)vtc, (int)thr);
            continue;
        }
        {   /* civ_ai.c CivControl -> SetUpCivCollFlags: a civilian brakes for a car in its way (the vans of M7 meet head-on:
             * T2 / T5); ahead 0 .. 900 + 15 x speed along its heading, within 500 to the side (D1) */
            for (int o = 0; o <= U2_NTRAFFIC && vt > 0; o++) {
                if (o == k || (o > 0 && !u2_rec_live(o))) continue;
                uint32_t oc = o ? U2_CAR(o) : U2_CAR0;
                int64_t dx = (int32_t)psx_mod_read_word(oc + 0x18u) - x1, dz = (int32_t)psx_mod_read_word(oc + 0x20u) - z1;
                int64_t fw = (dx * s + dz * c) >> 12, sd = (dx * c - dz * s) >> 12;
                if (fw > 0 && fw < 900 + 15 * av && sd > -500 && sd < 500) vt = 0;
            }
        }
        int32_t ld = 700 + 9 * av, la = along * 132 / 100 + ld;   /* the look-ahead point on the van's line (D1) */
        int32_t lx = u2_to_d1(v[1], 0) + (int32_t)(((int64_t)la * s) >> 12), lz = u2_to_d1(v[2], 1) + (int32_t)(((int64_t)la * c) >> 12);
        int32_t full = c386_full(4096), thr, hb, wa = c386_steer(car, lx, lz, ld, 0, 0, NULL, 0);
        c386_throttle(car, vt, full, &thr, &hb);
        psx_mod_write_word(car + 0xF4u, (uint32_t)wa); psx_mod_write_word(car + 0xF0u, (uint32_t)thr);
        psx_mod_write_word(car + 0xFCu, (uint32_t)hb); psx_mod_write_word(car + 0x100u, 0u);
        if (!sp && av < 4) {                                  /* THRUST_STOP: at rest -> parked */
            s_u2.c386_van[i] = 2; v[5] = 2;
            psx_mod_write_byte(U2_REC(k - 1) + 1u, 1u); psx_mod_write_word(U2_REC(k - 1) + 0x28u, 0xFFFFFFFFu);
            psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 1);
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C386 f%d van car %d stopped after %d D2 (real car)\n", (int)s_u2.frame, k, (int)along);
        }
    }
}
