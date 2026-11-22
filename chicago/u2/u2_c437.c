/* C437 / C440 (Infrastructure #145, 14.11.): Driver 2's chase variety and the chased car's horn. #included by u2_plugin.c after
 * u2_c353.c (uses s_u2, s_u2_run, u2_chase_force, u2_rec_live, u2_to_d2, s_d2sf_scale, U2_CAR / U2_FRAME).
 *
 * C437 (CHI_C437=1, runtime, default OFF until tested): REDRIVER2 src_rebuild/Game/C glaunch.c GetRandomChase, ported as is:
 *     if (gChaseNumber) gRandomChase = gChaseNumber;                       (debug override = our CHI_U2_CHASE)
 *     else if (!gLoadedReplay) { gRandomChase = VSync(-1) % 13 + 2; bump = 0;
 *                                while (gRandomChase == gLastChase) gRandomChase = (VSync(-1) + bump++) % 13 + 2;
 *                                gLastChase = gRandomChase; }
 *   called by State_GameLaunch (every launch that is not a loaded replay) and State_GameComplete's GAMEMODE_RESTART; a Quick
 *   Replay / Director run keeps gRandomChase (replays.c:209 / cutrecorder.c:546 restore it from a saved replay's header).
 *   cutscene.c TriggerChase -> TriggerInGameCutsceneSystem(gRandomChase): the chase car plays CUT<mission>.R sub gRandomChase,
 *   and C353 (u2_c353.c c353_chase_start) takes that SAME sub's stored PING_PACKETs, so every variant brings its own recorded
 *   traffic (never another variant's).
 *   Ours: u2_level_start (the mission parse = a launch, a Play Again / restart, the next story mission, or a Quick Replay)
 *   rolls with Driver 1's own VSync counter (0x80095250 = libetc VSync(-1), vblanks since boot) unless Driver 1's replay flag
 *   0x80096899 is set; gRandomChase / gLastChase are host statics (= Driver 2's globals: one game session) and the roll is kept
 *   in U2State.c437_chase (guest memory: rewind / save states keep the chase of the running mission). Before C437 the sub was
 *   (game frame at TriggerChase) % 13 + 2, and the trigger comes at mission frame 2 every time (the intro's end), so every
 *   mission always played the SAME sub (logs: M2 sub 8, M4 2, M6 2, M10 13, M11 5, M13 5, M18 3, M19 12, M26 11, M38 9).
 *   Disc facts (D2 CUT files, scratch c437/dist.py): every random-chase mission has 13 valid subs 2..14, but some are
 *   byte-identical copies: distinct chases M2 13, M6 13, M19 11, M11 9, M38 8, M4 / M10 / M13 / M18 4, M26 3 (Driver 2 itself).
 *   PS1 path (M8): the roll is 10 guest instructions over two guest words; nothing host-only.
 *
 * C440 (CHI_C440=1, runtime, default OFF until tested): the chased car honks (Driver 2 retail v1.1 disassembly, SLUS_011.61):
 *   InitLeadHorn 0x800529C0 = 'horn_time = 0' only (called once, by TriggerChase 0x80031514); DoSounds 0x8005009C:
 *   if (gInGameChaseActive) LeadHorn(&car_data[1]) (the chase stream car); LeadHorn 0x800529CC:
 *     if (horn_time == 0) rnd = (where.t[0] ^ where.t[2]) * (FrameCnt ^ where.t[1]) & 0x7f;
 *     if (++horn_time == rnd) { Start3DTrackingSound(-1, SOUND_BANK_CARS, GetCarBankSample(model) * 3 + 2, where, velocity); horn_time = 0; }
 *   No mission exception and no distance gate in the retail game. REDRIVER2's '[A]' additions (gamesnd.c InitLeadHorn: no horn
 *   in M4 / M10 / M18 / M26; LeadHorn: nothing beyond 64 << 8 from the camera; leadai.c InitLead / FreeRoamer: the lead AI car
 *   honks too) = CHI_C440_R2=1 (not Driver 2's own: flagged). Traffic horns stay as they are: retail SetUpCivCollFlags
 *   (0x8002AE4C..) honks only at the player car / Tanner (controlType 1 or the Tanner collider 20) - REDRIVER2's 'horn to
 *   chased cars (except M26 / ProxyBar)' is its own addition, not ported.
 *   Ours: the per-frame part here (state in U2State: rewind / replays honk alike), the horn itself by the sound code's C312
 *   tracked horn on a third slot of its own (driver_chicago.c chi_c440_play: srcvolume 0, no AR 27 / extra time = Start3D-
 *   TrackingSound, the car model's Driver 2 horn as the traffic horns). Host-only (M8): the horn voice (C312's host 3D mix);
 *   the horn timing is plain guest-word code. */
static int c437_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C437"); v = e && *e && *e != '0'; } return v; }
static int c440_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C440"); v = e && *e && *e != '0'; } return v; }
static int c440_r2(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C440_R2"); v = c440_on() && e && *e && *e != '0'; } return v; }
#define C437_VSYNC  0x80095250u     /* Driver 1's VSync counter (libetc VSync(-1)) */
#define C437_REPLAY 0x80096899u     /* Driver 1's replay flag (Quick Replay / Director; Driver 2's gLoadedReplay / NoPlayerControl) */
static int32_t s_c437_rnd, s_c437_last;                   /* glaunch.c gRandomChase, gLastChase (game session globals) */

/* C446 (Infrastructure #150, 15.11.): CHI_C437_SKIP = "mission:chase,..." pairs GetRandomChase never picks (re-rolled like
 * gLastChase). Default empty = inert (Driver 2's pool). Beyond Driver 2 (Strategy): keeps the chase variants whose C386 real car
 * still leaves D2's route (C446) out of the pool until they are fixed. Byte-identical CUT copies are separate subs: list them too
 * (M11 6 = 11, M18 2 = 8 = 10, M38 2 = 13, M38 7 = 14). CHI_U2_CHASE (debug) and a kept replay chase ignore the list.
 * PS1 path (M8): a 13-bit mask per mission (guest data) tested in the roll loop. */
static uint16_t s_c437_skip[64];
static int c437_skip(int m, int32_t s) {
    static int parsed = 0;
    if (!parsed) {
        parsed = 1;
        const char* e = getenv("CHI_C437_SKIP");
        while (e && *e) {
            char* q; long mm = strtol(e, &q, 10);
            if (q == e) { e++; continue; }
            if (*q != ':') { e = q; continue; }
            const char* c = q + 1; long cc = strtol(c, &q, 10);
            if (q != c && mm >= 0 && mm < 64 && cc >= 2 && cc <= 14) s_c437_skip[mm] |= (uint16_t)(1u << cc);
            e = q;
        }
    }
    return m >= 0 && m < 64 && s >= 2 && s <= 14 && (s_c437_skip[m] >> s & 1u);
}

/* State_GameLaunch / GAMEMODE_RESTART -> GetRandomChase (u2_level_start, after u2_load) */
static void c437_launch(void) {
    if (!c437_on()) return;
    int replay = psx_mod_read_byte(C437_REPLAY) != 0u;
    uint32_t v = psx_mod_read_word(C437_VSYNC);
    const char* how = "kept (replay)";
    int skipped = 0, first = 0;
    if (u2_chase_force()) { s_c437_rnd = u2_chase_force(); how = "forced (CHI_U2_CHASE)"; }
    else if (!replay || s_c437_rnd < 2) {
        int m = (int)s_u2.mission;
        int32_t r = (int32_t)(v % 13u) + 2, bump = 0;
        /* D2: while (r == gLastChase) re-roll; C446: also while r is in CHI_C437_SKIP (bump walks all 13 subs; if every sub
         * is skipped, Driver 2's own rule decides) */
        first = r; skipped = c437_skip(m, r);
        while ((r == s_c437_last || c437_skip(m, r)) && bump < 32) { r = (int32_t)((v + (uint32_t)bump) % 13u) + 2; bump++; }
        if (bump >= 32) { r = (int32_t)(v % 13u) + 2; bump = 0; while (r == s_c437_last) { r = (int32_t)((v + (uint32_t)bump) % 13u) + 2; bump++; } }
        s_c437_last = r; s_c437_rnd = r;
        how = replay ? "rolled (replay without a kept chase)" : "rolled";
    }
    s_u2.c437_chase = s_c437_rnd;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C437 mission %d gRandomChase %d %s (VSync %u, replay %d, last %d, first %d%s)\n",
                          (int)s_u2.mission, (int)s_c437_rnd, how, (unsigned)v, replay, (int)s_c437_last, first, skipped ? " skipped (CHI_C437_SKIP)" : "");
}
/* TriggerChase's sub: gRandomChase (0 = C437 off / none: the caller's old rule) */
static int c437_sub(void) {
    if (!c437_on() || s_u2.c437_chase < 2 || s_u2.c437_chase > 14) return 0;
    return s_u2.c437_chase;
}

/* ---- C440 ---- */
static int s_c440_req;                                    /* car slot whose horn the sound code plays next (0 none; host, sound only) */
static uint32_t s_c440_n;
/* InitLeadHorn: retail horn_time = 0; REDRIVER2 (CHI_C440_R2): UINT_MAX in missions 4 / 10 / 18 / 26 */
static void c440_init(void) {
    int m = s_u2.mission;
    s_u2.c440_ht = c440_r2() && (m == 4 || m == 10 || m == 18 || m == 26) ? -1 : 0;
    s_u2.c440_rnd = 0;
}
/* LeadHorn(cp) for Driver 1 car slot k (D2 units) */
static void c440_lead_horn(int k) {
    if (s_u2.c440_ht == -1) return;                           /* (only REDRIVER2's InitLeadHorn sets UINT_MAX) */
    uint32_t car = U2_CAR(k);
    int32_t x = u2_to_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), z = u2_to_d2((int32_t)psx_mod_read_word(car + 0x20u), 1);
    int32_t y = -(int32_t)(((int64_t)(int32_t)psx_mod_read_word(car + 0x1Cu) << 16) / s_d2sf_scale);
    if (c440_r2()) {                                          /* REDRIVER2 [A]: not beyond 64 << 8 from the camera */
        int32_t cx = u2_to_d2((int32_t)psx_mod_read_word(0x8008A8F0u), 0), cz = u2_to_d2((int32_t)psx_mod_read_word(0x8008A8F8u), 1);
        int32_t dx = (x - cx) >> 8, dz = (z - cz) >> 8;
        if (dx > 64 || dx < -64 || dz > 64 || dz < -64) return;
    }
    uint32_t fc = psx_mod_read_word(U2_FRAME);                /* FrameCnt */
    if (s_u2.c440_ht == 0) s_u2.c440_rnd = (int32_t)(((uint32_t)(x ^ z) * (fc ^ (uint32_t)y)) & 0x7Fu);
    s_u2.c440_ht = (int32_t)((uint32_t)s_u2.c440_ht + 1u);
    if (s_u2.c440_ht == s_u2.c440_rnd) {
        s_c440_req = k; s_c440_n++;
        s_u2.c440_ht = 0;
        if (u2_log() && s_c440_n <= 200u) fprintf(stdout, "driver.chicago: U2 C440 f%d horn car %d (rnd %d, #%u)\n", (int)s_u2.frame, k,
                                                 (int)s_u2.c440_rnd, (unsigned)s_c440_n);
    }
}
/* DoSounds: 'do annoying lead car horn' (+ REDRIVER2's FreeRoamer -> LeadHorn for the lead AI car) */
static void c440_frame(void) {
    if (!c440_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    if (s_u2.cs_state == 1 && s_u2.cs_slot >= 1 && s_u2.cs_slot <= U2_NTRAFFIC && u2_rec_live(s_u2.cs_slot)) c440_lead_horn(s_u2.cs_slot);
    else if (c440_r2() && s_u2.ld_on == 1 && s_u2.ld_slot >= 1 && s_u2.ld_slot <= U2_NTRAFFIC && u2_rec_live(s_u2.ld_slot)) c440_lead_horn(s_u2.ld_slot);
}
/* the sound code (driver_chicago.c step 6, every vblank) takes the request */
static int c440_take_req(void) { int k = s_c440_req; s_c440_req = 0; return k; }
