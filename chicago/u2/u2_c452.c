/* C452 / C453 (Infrastructure #155, 15.11.; user probe 53). #included by u2_plugin.c right after u2_c386.c (uses s_u2,
 * s_c386_p / s_c386_n / s_c386_f0, c451_visible (u2_c353.c, used for every 'unseen' test here), c3_place, u2_test, u2_log, U2_CAR*, s_d2sf_sin / cos).
 *
 * C452 (CHI_C452, runtime, default OFF; bit 1 = the watchdog + set-backs out of sight, bit 2 = + the last resort in view):
 * the user's M6 chase sub 5 car stood wedged at a tree planter on the pavement for ~30 s (snap 20261115-194358: car 5 at rest,
 * wheel at lock -511, thrust 3909 = a speed target of ~4 D1 / frame) while the reference ran on (time lag max 987 frames) and
 * nothing fired: C386's 'stuck' counter needs a speed target > 15, but its own off-the-line slow-down (bearing error > 17 deg
 * -> x0.35, C443 (2) > 250 off -> x0.45) brought the target down to ~4 = never 'stuck'; C443's set-back needs > 1200 off the
 * route (the car was <= 475 off: the planter is beside the route) AND the car out of the player's sight (the player stood by
 * it). Driver 2's chase car cannot get stuck at all (its pads reproduce the recorded route in the world it was recorded in,
 * infinite mass), so 'never stuck' is the Driver 2 behaviour; the means below are Driver 2's own rules where it has one:
 *  (1) progress watchdog on the ROUTE, not on the speed: the best route index the car has reached; no gain of 3 route frames
 *      while Driver 2's car is > 8 frames and > 600 D1 of route ahead counts frames without progress;
 *  (2) 45 frames without progress -> C386's unstuck manoeuvre (40 frames reversing with the opposite lock), again every 60
 *      frames while it lasts (leadai.c's reverse idea, as C386's);
 *  (3) 120 frames without progress and the car out of the player's sight -> set back onto Driver 2's route at an unseen spot
 *      ahead of it, at the route's speed = Driver 2's rule for cars nobody sees (civ_ai.c ping-out /
 *      ping-in, leadai.c FakeMotion), as C386's 'stuck 3x' / C443's set-back; every set-back spot lies 3000 (tails 6500) ..12000 D1
 *      from the player (outside a tail's TAIL_TOOCLOSE, inside TAIL_GETTINGFAR: it never ends or warns the mission);
 *  (4) lagging > 90 frames behind Driver 2's car, out of the player's sight and > 3000 away -> the same set-back towards the
 *      reference (FakeMotion: an unseen car is moved along its path; keeps the real car - and the player following it - near
 *      where Driver 2's stream ends: the mid-mission cutscene of C453 happened 122k from the user);
 *  (5) bit 2, beyond Driver 2 (its car is never stuck in view): 240 frames (150 when > 300 frames behind or after 2 failed
 *      reversings at the spot; reversing at most twice per spot) without progress IN the player's sight -> set back
 *      to an unseen route spot ahead anyway (a car that vanishes from a planter beats a chase that cannot end); + 60 frames:
 *      any route spot 1500..7000 D1 from the player (D2's own spot allowed).
 * State: U2State c452_* (rewind / replays identical). Log 'U2 C452 f..' lines + a summary with C386's. Test aid (CHI_U2_TEST):
 * CHI_C452_TEST="x,z,h[,lag]" poses the chase car once at D1 (x, z) heading h, at rest, when Driver 2's car is lag (30) route
 * frames past the route point nearest to (x, z) (the user's planter: -91135,244780,3129).
 * Host-only (M8): none beyond C386's route cache (integer guest-word arithmetic).
 *
 * C453 (CHI_C453, runtime, default OFF): the mid-mission cutscene 1 of the same run (f3440) played with only the sky: the
 * cutscene sets the player's car down at its stream start 122k away (Driver 2's InitPlayer + spoolXZ), Driver 1's ControlMap
 * (0x80039D94 = REDRIVER2 map.c ControlMap) only unpacks the CURRENT region when current_region == -1 (InitMap); every other
 * frame CheckUnpackNewRegions loads NEIGHBOURS only -> after a jump into a region whose barrel slot holds another region,
 * that region is never loaded (the runner's known 'teleport artefact', NOTES 'TELEPORT ARTEFACT'). Fix = Driver 1's / Driver
 * 2's own InitMap rule at the jump: when Driver 1's current_region (ControlMap's own result, its barrel slot = (x & 1) + (z & 1) x 2)
 * is not in that barrel slot (regions_unpacked 0x800A8024) and no load runs into that slot (loading_region 0x8009728C), the slot is cleared as ClearRegion 0x80034204 does and current_region
 * 0x8009732C = -1 -> the next ControlMap unpacks it + the barrel origin, CheckLoadAreaData loads its area. A mid-mission /
 * end cutscene that caused such a reload holds its first frame behind full black bars until the region / area / spool is idle
 * (<= 150 frames; Driver 2 stops the game with the CD icon for missing regions: spool.c CheckValidSpoolData).
 * State: U2State c453_hold / c453_n / c452_pad[0] (the frame of the last reload). Host-only (M8): the check is a few guest
 * words of ControlMap's own maths (PS1 path: the same compare in ControlMap before its -1 test). */
static int c451_visible(int32_t x, int32_t z);   /* (u2_c353.c, #154: Driver 1's car-list range + 4000, a 50-degree cone from 3000
                                                  * behind the player, everything within 9000 of him - stricter than c353_visible's
                                                  * 30000 / 42 deg: Extra draw shows cars to 44000) */
static int c452_mode(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C452"); v = e && *e ? atoi(e) : 0; } return v; }
static int c453_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C453"); v = e && *e && *e != '0'; } return v; }

/* the chase target is a tail (CF_PROXIMITY: TAIL_TOOCLOSE 4000 D2 ends the mission) */
static int c452_tail(void) {
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = u2_tgt(&s_u2, i);
        if (t[T_TYPE] == TGT_CAR && t[T_D6] == s_u2.cs_slot) return (t[T_D10] & 0xF0) == CF_PROXIMITY;
    }
    return 0;
}
static int c452_find(int bi, int tnow, int need_unseen, int ahead) {
    int n = s_c386_n;
    int j0 = need_unseen ? tnow - 10 : tnow, jmin = bi + ahead;   /* (the last resort may use Driver 2's spot itself) */
    if (j0 > n - 2) j0 = n - 2;
    if (jmin > n - 2) jmin = n - 2;
    if (j0 < jmin) j0 = jmin;
    int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int64_t dmin = c452_tail() ? 6500 : need_unseen ? 3000 : 1500;
    for (int j = j0; j >= jmin && j >= 0; j -= 5) {
        int64_t dx = s_c386_p[j].x - px, dz = s_c386_p[j].z - pz;
        int64_t d2 = dx * dx + dz * dz;   /* (3000 (a tail: 6500 = 4900 D2, outside TAIL_TOOCLOSE 4000) .. 12000 D1 from the player =
                                           * inside TAIL_GETTINGFAR 12900 / TAIL_TOOFAR 15900 D2: a set-back never ends or warns the mission) */
        int64_t dmax = need_unseen ? 12000 : 7000;   /* (a spot in view: close - it drives on at the route's speed from there; the
                                                      * 1500..12000 window let M2 sub 8's ram run say 'lost him' 34 frames later) */
        if (d2 > dmin * dmin && d2 < dmax * dmax && (!need_unseen || !c451_visible(s_c386_p[j].x, s_c386_p[j].z))) return j;
    }
    return -1;
}
static void c452_place(int k, uint32_t car, int j, int bi, int32_t lat, const char* why) {
    int32_t d = s_c386_p[j].dir & 4095;
    int32_t sp = j + 1 < s_c386_n ? (int32_t)sqrt((double)(s_c386_p[j + 1].x - s_c386_p[j].x) * (s_c386_p[j + 1].x - s_c386_p[j].x)
                                                  + (double)(s_c386_p[j + 1].z - s_c386_p[j].z) * (s_c386_p[j + 1].z - s_c386_p[j].z)) : 0;
    c3_place(car, s_c386_p[j].x, s_c386_p[j].z, d, s_c386_p[j].y2);
    psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)((int64_t)sp * s_d2sf_sin[d])); psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)((int64_t)sp * s_d2sf_cos[d]));
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C452 f%d chase car %d set back onto the route at %d (was %d, %d off, %d frames without progress, lag %d): %s\n",
                          (int)s_u2.frame, k, j + s_c386_f0, bi + s_c386_f0, (int)lat, (int)s_u2.c452_nf, (int)(s_u2.cs_car.frames - s_c386_f0 - bi), why);
    s_u2.c386_m = (s_c386_f0 + j) << 8; s_u2.c386_rev = 0; s_u2.c386_stuck = 0; s_u2.c386_tries = 0;
    s_u2.c443_lost = s_u2.c443_tilt = 0; s_u2.c443_plat = 0;
    s_u2.c452_best = j; s_u2.c452_nf = 0; s_u2.c452_tries = 0; s_u2.c452_recov++; s_u2.c452_last = s_u2.frame; s_u2.c386_recov++;
}
/* the test aid's pose (CHI_U2_TEST): once per chase */
static void c452_test_pose(int k, uint32_t car, int tnow) {
    static int parsed = 0, on = 0; static int32_t tx, tz, th, tl = 30;
    if (!parsed) {
        parsed = 1;
        const char* e = getenv("CHI_C452_TEST");
        if (e && *e && sscanf(e, "%d,%d,%d,%d", &tx, &tz, &th, &tl) >= 3) on = 1;
    }
    if (!on || !u2_test() || s_u2.c452_pad[1]) return;
    int best = -1; int64_t bd = INT64_MAX;
    for (int i = 0; i < s_c386_n; i++) {
        int64_t dx = s_c386_p[i].x - tx, dz = s_c386_p[i].z - tz, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0 || tnow < best + tl) return;
    s_u2.c452_pad[1] = 1;
    c3_place(car, tx, tz, th & 4095, INT32_MIN);
    psx_mod_write_word(car + 0x40u, 0); psx_mod_write_word(car + 0x48u, 0);
    s_u2.c386_m = (s_c386_f0 + best) << 8;
    fprintf(stdout, "driver.chicago: U2 C452 f%d test aid: chase car %d posed at D1 (%d, %d) heading %d (route %d nearest, %d off; Driver 2's car at %d)\n",
            (int)s_u2.frame, k, (int)tx, (int)tz, (int)th, best + s_c386_f0, (int)sqrt((double)bd), tnow + s_c386_f0);
}
/* one frame of the watchdog (end of c386_chase_frame, before C399 / the writes); may change the pads */
static void c452_chase(int k, uint32_t car, int bi, int tnow, int32_t lat, int32_t x, int32_t z, int32_t* wa, int32_t* thr, int32_t* hb) {
    if (s_u2.cs_state != 1 || s_u2.over || !s_c386_p || s_c386_n < 2) return;
    if (s_u2.c452_fc0 != s_u2.c386_fc0 + 1) {               /* a new chase (TriggerChase's frame): reset */
        s_u2.c452_fc0 = s_u2.c386_fc0 + 1; s_u2.c452_best = bi; s_u2.c452_nf = 0; s_u2.c452_spot = -1000; s_u2.c452_tries = 0;
        s_u2.c452_recov = 0; s_u2.c452_last = -1000; s_u2.c452_pad[1] = 0;
    }
    c452_test_pose(k, car, tnow);
    int m = c452_mode();
    if (!m) return;
    int lag = tnow - bi;
    if (bi >= s_u2.c452_best + 3) {
        s_u2.c452_best = bi; s_u2.c452_nf = 0;
        if (bi > s_u2.c452_spot + 40) s_u2.c452_tries = 0;
    } else {
        /* behind = Driver 2's car more than 600 D1 of ROUTE ahead (frames alone mislead where it stands: M6 sub 5 waits ~500
         * frames at its destination, route 2904 -> 3437) */
        int64_t arc = 0;
        for (int j = bi; j < tnow && j + 1 < s_c386_n && arc <= 600; j++)
            arc += (int64_t)sqrt((double)(s_c386_p[j + 1].x - s_c386_p[j].x) * (s_c386_p[j + 1].x - s_c386_p[j].x)
                                 + (double)(s_c386_p[j + 1].z - s_c386_p[j].z) * (s_c386_p[j + 1].z - s_c386_p[j].z));
        /* C456 (11) (#161, CHI_C456=1, CHI_C456_NEAR=0 off): not 'behind' while the car is within 800 D1 of Driver 2's car now -
         * Driver 2's own car crawls against a wall there (M6 sub 5 route 2316 -> end: 3-10 D1 / frame, wheels spinning): the route
         * frames run on, the distance does not (the watchdog reversed a car standing 400 from it) */
        int near = 0;
        if (c456_part("CHI_C456_NEAR") && tnow < s_c386_n) {
            int64_t ex = s_c386_p[tnow].x - x, ez = s_c386_p[tnow].z - z;
            near = ex * ex + ez * ez < 800LL * 800;
        }
        if (((lag > 8 && arc > 600) || lat > 1500) && !near) s_u2.c452_nf++;   /* (or lost beside the route: M6 sub 5 wandered off 6000) */
        else s_u2.c452_nf = 0;
    }
    int nf = s_u2.c452_nf, vis = c451_visible(x, z);
    int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int64_t pdx = x - px, pdz = z - pz, pd2 = pdx * pdx + pdz * pdz;
    int done = 0;
    {   /* test aid CHI_C452_LOG=n: a state line every n frames */
        static int lg = -1;
        if (lg < 0) { const char* e = getenv("CHI_C452_LOG"); lg = e && *e ? atoi(e) : 0; }
        if (lg > 0 && s_u2.frame % lg == 0)
            fprintf(stdout, "driver.chicago: U2 C452L f%d r %d best %d D2 %d nf %d vis %d lat %d rev %d player %d off, find unseen %d any %d (player to route r+5 %d, D2-10 %d)\n", (int)s_u2.frame,
                    bi + s_c386_f0, (int)s_u2.c452_best + s_c386_f0, tnow + s_c386_f0, nf, vis, (int)lat, (int)s_u2.c386_rev, (int)sqrt((double)pd2),
                    c452_find(bi, tnow, 1, 5), c452_find(bi, tnow, 0, 5),
                    (int)sqrt((double)(s_c386_p[bi + 5 < s_c386_n ? bi + 5 : s_c386_n - 1].x - px) * (s_c386_p[bi + 5 < s_c386_n ? bi + 5 : s_c386_n - 1].x - px)
                              + (double)(s_c386_p[bi + 5 < s_c386_n ? bi + 5 : s_c386_n - 1].z - pz) * (s_c386_p[bi + 5 < s_c386_n ? bi + 5 : s_c386_n - 1].z - pz)),
                    (int)sqrt((double)(s_c386_p[tnow > 10 ? tnow - 10 : 0].x - px) * (s_c386_p[tnow > 10 ? tnow - 10 : 0].x - px)
                              + (double)(s_c386_p[tnow > 10 ? tnow - 10 : 0].z - pz) * (s_c386_p[tnow > 10 ? tnow - 10 : 0].z - pz)));
    }
    if (nf >= 120 && !vis) {                                  /* (3) */
        int j = c452_find(bi, tnow, 1, 5);
        if (j >= 0) { c452_place(k, car, j, bi, lat, "no progress, out of sight"); done = 1; }
    }
    /* (5) sooner when it is already far behind (> 300 frames: a raised bridge / a different world by then, M6 sub 2) or two
     * reversings at this spot did not free it (each pushed it further off: M6 sub 2 293 -> 2583 off) */
    int t5 = (lag > 300 || s_u2.c452_tries >= 2) ? 150 : 240;
    if (!done && (m & 2) && nf >= t5) {                       /* (5) beyond Driver 2: in view */
        int j = c452_find(bi, tnow, 1, 5);
        if (j < 0 && nf >= t5 + 60) j = c452_find(bi, tnow, 0, 5);
        if (j >= 0) { c452_place(k, car, j, bi, lat, vis ? "no progress IN VIEW (last resort)" : "no progress"); done = 1; }
    }
    if (!done && lag > 90 && !vis && pd2 > 3000LL * 3000 && s_u2.frame - s_u2.c452_last >= 60) {   /* (4) */
        int j = c452_find(bi, tnow, 1, 30);
        if (j >= 0) { c452_place(k, car, j, bi, lat, "lagging, out of sight (FakeMotion)"); done = 1; }
    }
    if (done) { *wa = 0; *thr = 0; *hb = 0; return; }
    if (nf >= 45 && (nf - 45) % 60 == 0 && s_u2.c386_rev == 0 && !(s_c386_p[bi].rv)
        && !(abs(bi - s_u2.c452_spot) < 25 && s_u2.c452_tries >= 2)) {   /* (2) (at most 2 tries per spot) */
        s_u2.c386_rev = 40;
        if (abs(bi - s_u2.c452_spot) < 25) s_u2.c452_tries++; else { s_u2.c452_tries = 1; s_u2.c452_spot = bi; }
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C452 f%d chase car %d no progress at route %d for %d frames (lag %d, %d off, %s): reversing (try %d)\n",
                              (int)s_u2.frame, k, bi + s_c386_f0, nf, lag, (int)lat, vis ? "in view" : "unseen", (int)s_u2.c452_tries);
    }
}
static void c452_summary(void) {
    if (!c452_mode() || !u2_log()) return;
    fprintf(stdout, "driver.chicago: U2 C452 f%d summary: set back by C452 %d, frames without progress now %d\n", (int)s_u2.frame, (int)s_u2.c452_recov, (int)s_u2.c452_nf);
}

/* ---- C453 ---------------------------------------------------------------------------------------------------------------- */
#define C453_CURREG   0x8009732Cu      /* current_region */
#define C453_UNPACKED 0x800A8024u      /* regions_unpacked[4] (words) */
#define C453_LOADING  0x8009728Cu      /* loading_region[4] (halves) */
#define C453_CENTRE   0x80096884u      /* the world centre's car id (ControlMap / CheckUnpackNewRegions) */
#define C453_RSIZE    0x8009733Cu      /* cells per region side (32) */
#define C453_AREAFLAG 0x800969E8u
#define C453_SPOOLN   0x800971F8u
/* the barrel slot of region r (ControlMap: (region_x & 1) + (region_z & 1) x 2, regions_across = cells across / 32) */
static int c453_slot_of(int32_t r) {
    int32_t rs = (int32_t)psx_mod_read_word(C453_RSIZE), across = (int32_t)psx_mod_read_word(0x80096A24u);
    int32_t ra = rs > 0 ? across / rs : 0;
    if (ra <= 0 || r < 0) return 0;
    return (int)((r % ra) & 1) + (int)(((r / ra) & 1) * 2);
}
/* ClearRegion 0x80034204 (Driver 1's, word for word): the slot's cell pointers, its two 0xE10 tables and the 900-word block */
static void c453_clear_slot(int s) {
    int32_t rs = (int32_t)psx_mod_read_word(C453_RSIZE);
    uint32_t cp = psx_mod_read_word(0x800970E0u) + (uint32_t)(s * rs * rs * 2);
    for (int i = 0; i < rs * rs; i++) psx_mod_write_half(cp + 2u * (uint32_t)i, 0xFFFFu);
    uint32_t a3 = psx_mod_read_word(0x8009E724u + 4u * (uint32_t)s), a2 = psx_mod_read_word(0x8009D8F4u + 4u * (uint32_t)s);
    for (int i = 0; i < 0xE10; i++) { psx_mod_write_half(a3 + 2u * (uint32_t)i, 0xFFFFu); psx_mod_write_word(a2 + 4u * (uint32_t)i, 0x38000000u); }
    uint32_t b = psx_mod_read_word(0x800AA7E8u + 4u * (uint32_t)s);
    for (int i = 0; i < 900; i++) psx_mod_write_word(b + 4u * (uint32_t)i, 0u);
}
/* every mission frame (and right after a cutscene moves the player): 1 = a reload was started. Driver 1's OWN current_region and
 * the barrel slot ControlMap computed for it (0x80097328) are compared (#155 r2: recomputing the region from the car's map
 * position here ping-ponged between two regions at a region edge - the dispatcher's look-ahead moves +0xC8 / +0xD0 between
 * our read and ControlMap's: M2 sub 3, 144 reloads in one cutscene start). Normal driving never trips it: a region is
 * pre-loaded into its slot as a neighbour before the car enters it (CheckUnpackNewRegions, 17 cells ahead). */
/* ControlMap's region of the world centre car's map position (+0xC8 / +0xD0, 3000 per cell, C196's clamp): only right after OUR
 * placement of the player's car (the cutscene start), before ControlMap has run */
static int32_t c453_region_now(void) {
    int32_t id = (int32_t)psx_mod_read_word(C453_CENTRE), rs = (int32_t)psx_mod_read_word(C453_RSIZE);
    int32_t across = (int32_t)psx_mod_read_word(0x80096A24u), down = (int32_t)psx_mod_read_word(0x80096A28u);
    if (id < 0 || id > 23 || rs <= 0 || across <= 0 || down <= 0) return -1;
    uint32_t car = U2_CAR(id);
    int32_t cx = ((int32_t)psx_mod_read_word(car + 0xC8u) + (int32_t)psx_mod_read_word(0x80097398u)) / 3000;
    int32_t cz = ((int32_t)psx_mod_read_word(car + 0xD0u) + (int32_t)psx_mod_read_word(0x80097368u)) / 3000;
    cx = cx < 0 ? 0 : cx > across - 1 ? across - 1 : cx;
    cz = cz < 0 ? 0 : cz > down - 1 ? down - 1 : cz;
    return cx / rs + cz / rs * (across / rs);
}
/* force = 1: right after a cutscene set the player's car down (the expected region from its new map position, at once) */
static int c453_frame(int force) {
    if (!c453_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return 0;
    int32_t r = force ? c453_region_now() : (int32_t)psx_mod_read_word(C453_CURREG);
    if (r < 0 || (force && (int32_t)psx_mod_read_word(C453_CURREG) < 0)) return 0;   /* (InitMap / our reload pending: ControlMap does it) */
    int s = c453_slot_of(r);
    int32_t have = (int32_t)psx_mod_read_word(C453_UNPACKED + 4u * (uint32_t)s);
    if (have == r) { s_u2.c452_pad[2] = 0; return 0; }
    if ((int16_t)psx_mod_read_half(C453_LOADING + 2u * (uint32_t)s) != -1) return 0;   /* (a load runs into the slot: wait) */
    /* only a STABLE miss: the same current_region for 3 frames in a row (a world centre that flips between two places - a
     * cutscene's posed car 0 at M2 sub 3's start - must not reload every frame), at most one reload per 30 frames */
    if (!force) {
        static uint32_t last_fc = 0xFFFFFFFFu;                /* (counted once per game frame) */
        uint32_t fc = psx_mod_read_word(U2_FRAME);
        int cnt = (s_u2.c452_pad[2] & 0xFFFF) == r + 1 ? (s_u2.c452_pad[2] >> 16) + (fc != last_fc) : 1;
        last_fc = fc;
        s_u2.c452_pad[2] = (r + 1) | (cnt << 16);
        if (cnt < 3) return 0;
        if (s_u2.c452_pad[0] && (int32_t)fc - s_u2.c452_pad[0] < 30) return 0;
    }
    c453_clear_slot(s);
    psx_mod_write_word(C453_CURREG, 0xFFFFFFFFu);
    s_u2.c453_n++; s_u2.c452_pad[0] = (int32_t)psx_mod_read_word(U2_FRAME); s_u2.c452_pad[2] = 0;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C453 f%d world centre (car %d) in region %d, its barrel slot %d holds %d: slot cleared, current_region = -1 (Driver 1's InitMap rule; reload %d)\n",
                          (int)s_u2.frame, (int)psx_mod_read_word(C453_CENTRE), (int)r, s, (int)have, (int)s_u2.c453_n);
    return 1;
}
static int c453_world_ready(void) {
    int32_t r = (int32_t)psx_mod_read_word(C453_CURREG);
    if (r < 0) return 0;
    int s = c453_slot_of(r);
    if ((int32_t)psx_mod_read_word(C453_UNPACKED + 4u * (uint32_t)s) != r) return 0;
    for (int i = 0; i < 4; i++) if ((int16_t)psx_mod_read_half(C453_LOADING + 2u * (uint32_t)i) != -1) return 0;
    if (psx_mod_read_word(C453_AREAFLAG) != 0u || psx_mod_read_word(C453_SPOOLN) != 0u) return 0;
    return 1;
}
/* u2kp_frame (a mid-mission / end cutscene's first frames): 1 = hold this frame behind full black bars */
static int c453_cut_hold(void) {
    {   /* diagnostic (log only, any switch state): the world at a mid-mission / end cutscene's frame 40 */
        static int32_t logged_fc0 = -1;
        if (s_u2.kp_mid && s_u2.kp_state == 2 && s_u2.kp_frame == 40 && logged_fc0 != s_u2.kp_fc0 && u2_log()) {
            int32_t r = (int32_t)psx_mod_read_word(C453_CURREG); int s = c453_slot_of(r);
            logged_fc0 = s_u2.kp_fc0;
            fprintf(stdout, "driver.chicago: U2 C453 f%d cutscene %d frame 40: world centre car %d region %d, slot %d holds %d, current %d -> %s\n",
                    (int)s_u2.frame, (int)s_u2.kp_sub, (int)psx_mod_read_word(C453_CENTRE), (int)r, s,
                    (int)psx_mod_read_word(C453_UNPACKED + 4u * (uint32_t)s), (int)psx_mod_read_word(C453_CURREG),
                    (int32_t)psx_mod_read_word(C453_UNPACKED + 4u * (uint32_t)s) == r && (int32_t)psx_mod_read_word(C453_CURREG) != -1
                        ? (c453_world_ready() ? "world loaded" : "world loaded (spool busy)") : "WORLD NOT LOADED");
        }
    }
    if (!c453_on() || !s_u2.kp_mid || s_u2.kp_state != 2) { s_u2.c453_hold = 0; return 0; }
    if (s_u2.kp_frame > 1 && !s_u2.c453_hold) return 0;
    c453_frame(0);
    int recent = s_u2.c452_pad[0] && (int32_t)psx_mod_read_word(U2_FRAME) - s_u2.c452_pad[0] < 200;
    if (recent && !c453_world_ready() && s_u2.c453_hold < 150) {
        if (!s_u2.c453_hold && u2_log()) fprintf(stdout, "driver.chicago: U2 C453 f%d cutscene %d held at its frame %d behind black until the world is loaded\n",
                                                 (int)s_u2.frame, (int)s_u2.kp_sub, (int)s_u2.kp_frame);
        s_u2.c453_hold++;
        return 1;
    }
    if (s_u2.c453_hold && u2_log()) fprintf(stdout, "driver.chicago: U2 C453 f%d cutscene %d world loaded after %d held frames%s\n", (int)s_u2.frame, (int)s_u2.kp_sub,
                                            (int)s_u2.c453_hold, c453_world_ready() ? "" : " (cap: not idle)");
    int was = s_u2.c453_hold;
    s_u2.c453_hold = 0;
    return was ? -1 : 0;                                      /* -1: the hold just ended (bars back to 28) */
}
