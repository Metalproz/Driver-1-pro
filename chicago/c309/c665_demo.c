/* C665 (Infrastructure #226, user probe-60 verdict 25.11.: "sound correct now, but each demo falls apart after ~5 s; the
 * music is wrong; traffic cars and even the driven car are missing (camera on top of the car)" -> rebuild the Driver 2 attract
 * demos from scratch on the machinery our missions / cutscenes use). #included at the end of c309_demo.c. CHI_C665=1 (runtime,
 * default OFF); when on it replaces C309's puppets / C621's takeover / C649's traffic hand-over for every Driver 2 demo.
 *
 * Driver 2 (REDRIVER2 FEmain.c / glaunch.c GAME_IDLEDEMO -> replays.c LoadAttractReplay -> LoadReplayFromBuffer): an attract
 * demo IS a replay: ATTRACT.40N = REPLAY_SAVE_HEADER + ONE pad stream (the player; STREAM_SOURCE = the mission's start, rotation
 * 0) + REPLAY_PARAMETER_BLOCK (RecordingEnd) + 150 way points (unused garbage here) + PLAYBACKCAMERA[60] + no pings (all 0xFFFF).
 * glaunch.c State_LaunchGame: AttractMode 1, NoPlayerControl 1; main.c: the player car = cjpPlay over the stream through Driver
 * 2's physics (handling.c / wheelforces.c), traffic = civ_ai.c + Random2 from InitGameVariables' fixed seed (no pings), the
 * camera = director.c CheckCameraChange / SetPlaybackCamera / IsMovingCamera over the records (camera.c PlaceCameraAtLocation:
 * tracking = PointAtTarget(CalcCameraBasePos - gCameraOffset.vy), view 1 zoom (d >> 4) + 256 <= 800, d > 16000 -> view 0;
 * view 0 = PlaceCameraFollowCar, view 2 = PlaceCameraInCar), music = main.c GameInit musicType (Chicago 2 / odd 6, Havana 1 /
 * odd 5) = our music.bin slots 8 / 9 / 10 / 11 (C155 / C319), end = main.c 'AttractMode && (paddp || RecordingEnd <= CameraCnt)'
 * -> EndGame(GAMEMODE_QUIT) -> the frontend.
 *
 * Ours = the cutscene machinery (u2_cutplay.c, #99 C317): the pad stream is simulated ONCE at the demo start with u2_carsim
 * (Driver 2's own car physics + the D2 world, bit-exact vs REDRIVER2 per #79) into a host trajectory cache (a pure function of
 * the demo: the same every run), Driver 1's car 0 = the demo car takes the whole pose every frame before and after Driver 1's
 * physics (infinite mass, as Driver 2's replay player against traffic), the camera follows the demo's own PLAYBACKCAMERA records
 * (u2kp_camera's port of SetPlaybackCamera / IsMovingCamera / PlaceCameraAtLocation, plus the replay-only rules: record scr_z,
 * gCameraOffset.vy on the tracking target), the traffic = C129's Driver 2 civ traffic round car 0 as in Take a Ride, reset to
 * Driver 2's InitCivCars state and seeded (srand 0x1234, C211 base) at the demo start (C649's rules), cops off, the music =
 * Driver 2's musicType of the demo, the end = Driver 1's own demo end at RecordingEnd -> menu (C309 / C622 as before).
 *
 * Why the 'contacts' table: the pad stream was recorded on a PS1 with the PS1's traffic; without that traffic the stream drives
 * the same path only until the recorded driver's first car contact (offline, devtest/infra226/tools c665_sim.c: the sim = the
 * REDRIVER2 trace of the same demo to the unit up to f361 / 503 / 631 / 870 = REDRIVER2's first traffic contact). After it both
 * drift: REDRIVER2 and the bare sim end against walls (400: stuck from f751 for 600 frames, 402 from f1597). The demo's own
 * camera records prove where the PS1 car really drove (Driver 2's AutoDirect put every tripod on the recorded path; the in-car
 * records sit on the car): c665_guide.c searches, per demo, the smallest yaw / speed nudges at the moments of those contacts
 * that put the simulated car back on the recorded path through every later camera record (400 13 / 13, 401 26 / 26, 402 21 / 21,
 * 403 26 / 27 records; 0 stuck frames). The table below is that result (BEYOND Driver 2: a modelled traffic contact, flagged).
 * Host-only (M8 list): the trajectory cache + pose writes, camera maths (PS1 path: Driver 2's own replay of the stream +
 * director.c in guest code, the u2_carsim core is mipsel-buildable). */
static int c665_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C665"); v = e && *e == '1'; } return v; }
static int c665_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C665_LOG"); v = e && *e == '1'; } return v; }
#define C665_W 29                  /* per frame: x, y, z, direction, vx, vz, base x y z, q[4], m[9], vy, wheel_speed, flags, wheel_angle, speed, revs, gear */
typedef struct { int32_t pos[3], ang[3], frame, view, car, scrz, posvy; } C665Cam;
static struct {
    int live, demo, built, len, ncam, kset, cuts, view, inview0;
    int32_t k;
    int32_t* tr;
    C665Cam cam[60];
    uint8_t* rpl; long rpln; int rpl_demo;
    int cam_n, cam_ok, cam_bad[8];    /* test aid: camera vs the REDRIVER2 track where the paths are the same */
} s_c665 = { 0, -1, 0, 0, 0, 0, 0, -1, 0, 0, NULL, { { { 0 } } }, NULL, 0, -1, 0, 0, { 0 } };
/* the contacts (offline c665_guide.c result): game frame (sim step index), yaw-rate kick (x 0x4000), speed x slow / 16 */
static const int16_t k_c665_pert[4][6][3] = {
    { { 568, -30, 16 }, { 984, -24, 16 }, { -1, 0, 0 } },
    { { 387, 16, 16 }, { 660, 12, 11 }, { 1048, -28, 16 }, { 1664, 26, 16 }, { 1849, -32, 16 }, { -1, 0, 0 } },
    { { 1430, -3, 11 }, { -1, 0, 0 } },
    { { 1987, 26, 16 }, { -1, 0, 0 } },
};
static int c665_live(void) { return s_c665.live && s_c309_run >= 0; }
static struct { int slot, fa, fp, fh, k, live, leashes, music; } s_c665c = { -1, 0, 0, 0, 0, 0, 0, 0 };   /* C665 COPS (below) */
static int c665_pert_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C665_PERT"); v = !(e && *e == '0'); } return v; }   /* test aid =0: the bare pad stream */
static const char* c665_path(int d) {
    static char b[512];
    const char* e = getenv("CHI_C309_DIR");
    snprintf(b, sizeof b, "%s/attract40%d.rpl", e && *e ? e : ASSET_ROOT "c309", d);
    return b;
}
/* the demo's ATTRACT file (assets/c309/attract40N.rpl = REPLAYS/ATTRACT.40N of the user's Driver 2 disc, build_package.py) */
static int c665_load(int d) {
    if (s_c665.rpl && s_c665.rpl_demo == d) return 1;
    free(s_c665.rpl); s_c665.rpl = NULL; s_c665.rpl_demo = -1;
    FILE* f = fopen(c665_path(d), "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = n > 400 && n < (1L << 20) ? (uint8_t*)malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (!b) return 0;
    s_c665.rpl = b; s_c665.rpln = n; s_c665.rpl_demo = d;
    return 1;
}
/* (1) the demo starts (c309_parse_begin, before the level loads) */
static void c665_begin(int d) {
    s_c665.live = 0; s_c665.built = 0; s_c665.kset = 0; s_c665.cuts = 0; s_c665.view = -1; s_c665.inview0 = 0;
    s_c665.cam_n = s_c665.cam_ok = 0; memset(s_c665.cam_bad, 0, sizeof s_c665.cam_bad);
    s_c665c.slot = -1; s_c665c.k = 0; s_c665c.live = 0; s_c665c.leashes = 0; s_c665c.music = 0;   /* C665 COPS */
    if (!c665_on()) return;
    if (!c665_load(d)) { fprintf(stdout, "driver.chicago: C665 no %s: the C309 path plays\n", c665_path(d)); fflush(stdout); return; }
    s_c665.live = 1; s_c665.demo = d;
    c837_begin(d);                                            /* C837 (#355): Driver 2's recorded traffic */
    s_c309_pslot = -1;
    psx_mod_write_word(0x80096874u, 0u);                      /* car 0 drawn (C328 P2T's hide flag from an earlier demo) */
    fprintf(stdout, "driver.chicago: C665 demo %d: Driver 2's replay of ATTRACT.%d (pad stream sim + camera records)\n", 400 + d, 400 + d);
    fflush(stdout);
}
/* (2) the trajectory: Driver 2's physics over the pad stream in Driver 2's world (u2_carsim; the city's assets are in now) */
static int c665_build(void) {
    if (s_c665.built) return s_c665.built > 0;
    s_c665.built = -1;
    const uint8_t* b = s_c665.rpl; long n = s_c665.rpln;
    C309Trk* t = &s_c309_trk[s_c309_run];
    if (!b || n < 284 + 56 || u2w_le32(b) == 0 || b[7] < 1) return 0;
    if (!s_d2sf) d2sf_load();
    u2_chase_assets(0);                                      /* the city's sim world + cosmetics (mission 0: no CUT file wanted) */
    if (!s_u2w_okw || !s_u2w_lcf || !s_d2sf) { fprintf(stdout, "driver.chicago: C665 demo %d: no Driver 2 sim world (package without CHI_U2?)\n", t->demo); return 0; }
    if (s_u2w_sfptr != s_d2sf) { u2w_surface_init(&s_u2w, s_d2sf, s_d2sf_size); s_u2w_sfptr = s_d2sf; }
    uint32_t p = 284u;
    int model = b[p + 1];
    int32_t sx = u2w_le32(b + p + 8), sy = u2w_le32(b + p + 12), sz = u2w_le32(b + p + 16), srot = (uint16_t)u2w_le16(b + p + 6) & 4095;
    int32_t ssz = u2w_le32(b + p + 48);
    if (ssz <= 0 || p + 56u + (uint32_t)ssz > (uint32_t)n || 4 * model + 4 > s_u2w_lcfn) return 0;
    const uint8_t* recs = b + p + 56;
    uint32_t q = p + 56u + (((uint32_t)ssz + 3u) & ~3u);
    if (q + 20u + 600u + 36u * 60u > (uint32_t)n) return 0;
    int len = u2w_le32(b + q);                                /* REPLAY_PARAMETER_BLOCK RecordingEnd */
    if (len <= 0 || len > 6000) return 0;
    const uint8_t* cr = b + q + 20u + 600u;                   /* + PlayerWayRecord[150] -> PLAYBACKCAMERA[60] */
    s_c665.ncam = 0;
    for (int i = 0; i < 60; i++) {
        const uint8_t* c = cr + 36 * i;
        int32_t fc = u2w_le32(c + 20);
        if (fc < 0 || fc >= 100000 || (i > 0 && fc == 0)) continue;
        C665Cam* k = &s_c665.cam[s_c665.ncam++];
        for (int j = 0; j < 3; j++) { k->pos[j] = u2w_le32(c + 4 * j); k->ang[j] = u2w_le16(c + 12 + 2 * j); }
        k->car = u2w_le16(c + 18); k->frame = fc; k->posvy = u2w_le16(c + 24); k->scrz = u2w_le16(c + 26); k->view = c[32];
    }
    int32_t co = u2w_le32(s_u2w_lcf + 4 * model);
    if (co <= 0 || co + (long)sizeof(U2Cos) > s_u2w_lcfn) return 0;
    U2Cos cos; memcpy(&cos, s_u2w_lcf + co, sizeof cos);
    /* the world exactly as the offline search saw it: own smash list, Chicago's lifting bridges from CameraCnt 0, rain wetness */
    static int32_t smash[64], rots[16]; static int32_t nsmash;
    nsmash = 0; memset(rots, 0, sizeof rots);
    s_u2w.smash_ids = smash; s_u2w.smash_n = &nsmash; s_u2w.smash_max = 64; s_u2w.smash_ring = 0;
    s_u2w.bridges = t->level == 0; s_u2w.ev_rot = rots;
    U2SimWorld w; u2w_bind(&s_u2w, &w, 1);
    w.wetness = t->wx == 1 ? 7000 : 0;                        /* main.c: wetness 7000 while it rains */
    w.cutscene = 0;
    u2sim_dbg = NULL;
    static U2SimCar car;
    u2sim_init(&car, &cos, model, sx, sy, sz, srot, &w);
    U2Stream st = { recs, ssz / 3, 0 };
    free(s_c665.tr);
    s_c665.tr = (int32_t*)malloc(sizeof(int32_t) * C665_W * (size_t)(len + 1));
    if (!s_c665.tr) return 0;
    const int16_t (*pt)[3] = k_c665_pert[s_c665.demo & 3];
    int32_t lx = car.where.t[0], lz = car.where.t[2]; int run = 0, stuck = 0;
    for (int f = 0; f <= len; f++) {
        if (f) {
            int g = f - 1;                                     /* sim step index (the offline tools' frame) */
            for (int i = 0; c665_pert_on() && i < 6 && pt[i][0] >= 0; i++)
                if (pt[i][0] == g) {
                    car.angularVelocity[1] += pt[i][1] * 0x4000;
                    if (pt[i][2] != 16) { car.linearVelocity[0] = car.linearVelocity[0] / 16 * pt[i][2]; car.linearVelocity[2] = car.linearVelocity[2] / 16 * pt[i][2]; }
                }
            if (s_u2w.bridges) u2w_bridge_rots(&s_u2w, g, rots);
            u2sim_step(&car, &st, &w); u2sim_effects(&car);
            int32_t dx = car.where.t[0] - lx, dz = car.where.t[2] - lz; lx = car.where.t[0]; lz = car.where.t[2];
            if (dx * dx + dz * dz < 16 && car.thrust != 0) { if (++run == 12) stuck += 12; else if (run > 12) stuck++; } else run = 0;
        }
        int32_t* o = s_c665.tr + C665_W * f;
        o[0] = car.where.t[0]; o[1] = car.where.t[1]; o[2] = car.where.t[2]; o[3] = car.direction & 4095;
        o[4] = car.linearVelocity[0]; o[5] = car.linearVelocity[2];
        int32_t c[3] = { -car.cos.cog.vx, -car.cos.cog.vy, -car.cos.cog.vz };   /* CalcCameraBasePos: where x (-cog) */
        for (int i = 0; i < 3; i++)
            o[6 + i] = car.where.t[i] + ((car.where.m[i][0] * c[0] + car.where.m[i][1] * c[1] + car.where.m[i][2] * c[2]) >> 12);
        for (int i = 0; i < 4; i++) o[9 + i] = car.orientation[i];
        for (int i = 0; i < 9; i++) o[13 + i] = car.where.m[i / 3][i % 3];
        o[22] = car.linearVelocity[1];
        o[23] = car.wheel_speed;
        o[24] = (car.wheel[0].locked ? 1 : 0) | (car.wheel[3].locked ? 2 : 0) | (car.wheelspin ? 4 : 0);
        o[25] = car.wheel_angle; o[26] = car.speed; o[27] = car.revs; o[28] = car.gear;
    }
    s_c665.len = len;
    /* the self-check: the demo's camera records on the path (a tripod within 5000 of the car during its shot, an in-car record
     * within 4000 at its frame) = the recorded PS1 path (offline: 13 / 26 / 21 / 26) */
    int ok = 0, nc = 0, worst = 0;
    for (int i = 0; i < s_c665.ncam; i++) {
        const C665Cam* k = &s_c665.cam[i]; int v = k->view & 7;
        if (k->car != 0 || !(v == 1 || v == 2 || v == 5)) continue;
        int end = len;
        for (int j = 0; j < s_c665.ncam; j++) if (s_c665.cam[j].frame > k->frame && s_c665.cam[j].frame < end) end = s_c665.cam[j].frame;
        if (v == 2) end = k->frame + 2;
        int64_t best = INT64_MAX;
        for (int f = k->frame + 1; f <= end && f <= len; f++) {
            int64_t dx = s_c665.tr[C665_W * f] - k->pos[0], dz = s_c665.tr[C665_W * f + 2] - k->pos[2];
            if (dx * dx + dz * dz < best) best = dx * dx + dz * dz;
        }
        int32_t d = (int32_t)kp_isqrt(best);
        nc++; if (d <= (v == 2 ? 4000 : 5000)) ok++;
        if (d > worst) worst = d;
    }
    s_c665.built = 1;
    fprintf(stdout, "driver.chicago: C665 demo %d built: %d frames, model %d, start D2 (%d, %d), end D2 (%d, %d) dir %d; camera records %d, on the "
            "recorded path %d of %d (worst %d); stuck frames %d%s\n", t->demo, len, model, (int)sx, (int)sz, (int)s_c665.tr[C665_W * len],
            (int)s_c665.tr[C665_W * len + 2], (int)s_c665.tr[C665_W * len + 3], s_c665.ncam, ok, nc, (int)worst, stuck, c665_pert_on() ? "" : " (no contacts: test aid)");
    fflush(stdout);
    return 1;
}
/* (3) car 0 = the demo car: the whole pose (Driver 2's units -> Driver 1's: x / z through the city offset, y x scale + K) */
static void c665_pose(int f, int pre) {
    if (f < 0) f = 0;
    if (f > s_c665.len) f = s_c665.len;
    const int32_t* o = s_c665.tr + C665_W * f;
    uint32_t car = U2_CAR0;
    int64_t fs = (int64_t)s_d2sf_scale;
    if (!s_c665.kset) {                                       /* K: Driver 1's start height of this car vs Driver 2's (the cutscene rule) */
        int32_t k = (int32_t)psx_mod_read_word(car + 0x1Cu) - (int32_t)((o[1] * fs) >> 16);
        if (k < -300 || k > 400) k = 90;                       /* (C309's measured K ~90 if the start was not placed yet) */
        s_c665.k = k; s_c665.kset = 1;
        fprintf(stdout, "driver.chicago: C665 car height offset %d\n", (int)k); fflush(stdout);
    }
    int32_t x1 = u2_to_d1(o[0], 0), z1 = u2_to_d1(o[2], 1), y1 = (int32_t)((o[1] * fs) >> 16) + s_c665.k;
    psx_mod_write_word(car + 0x18u, (uint32_t)x1); psx_mod_write_word(car + 0x1Cu, (uint32_t)y1); psx_mod_write_word(car + 0x20u, (uint32_t)z1);
    psx_mod_write_word(car + 0x24u, (uint32_t)(x1 << 4)); psx_mod_write_word(car + 0x28u, (uint32_t)(y1 << 4)); psx_mod_write_word(car + 0x2Cu, (uint32_t)(z1 << 4));
    psx_mod_write_word(car + 0xC8u, (uint32_t)x1); psx_mod_write_word(car + 0xD0u, (uint32_t)z1);
    for (uint32_t i = 0; i < 4u; i++) psx_mod_write_word(car + 0x30u + 4u * i, (uint32_t)o[9 + i]);
    for (uint32_t i = 0; i < 9u; i++) psx_mod_write_half(car + 4u + 2u * i, (uint16_t)(int16_t)o[13 + i]);
    psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)(o[4] * fs / 65536));
    psx_mod_write_word(car + 0x44u, (uint32_t)(int32_t)(o[22] * fs / 65536));
    psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)(o[5] * fs / 65536));
    psx_mod_write_word(car + 0x4Cu, 0u); psx_mod_write_word(car + 0x50u, 0u); psx_mod_write_word(car + 0x54u, 0u);
    psx_mod_write_word(car + 0xF4u, (uint32_t)o[25]);
    psx_mod_write_word(car + 0xF8u, (uint32_t)(o[3] & 4095));
    psx_mod_write_word(car + 0x104u, (uint32_t)(int32_t)(o[23] * fs / 65536));
    psx_mod_write_word(car + 0x108u, (uint32_t)(int32_t)(o[26] * fs / 65536));
    if (pre) { psx_mod_write_word(car + 0xF0u, 0u); psx_mod_write_word(car + 0xFCu, 0u); }   /* no Driver 1 controls (C538's rule) */
    for (uint32_t i = 0x114u; i < 0x12Cu; i += 4u) psx_mod_write_word(car + i, 0);   /* never wrecked (a wrecked car 0 = game over = the end) */
    psx_mod_write_half(car + 0x17Cu, 0);
}
/* C844 (#355, CHI_C844, default OFF): a camera record on a traffic car (director.c setCamera: MainPlayer.cameraCarId =
 * angle.pad; 401 cars 2 / 4, 403 car 1) follows that car as Driver 2 does once C837 replays the recorded cars: the slot = Driver
 * 2's car_data index = the C837 puppet s_c309_map[slot]; the tracking target = camera.c CalcCameraBasePos (where.t + where.m *
 * -cog, minus gCameraOffset.vy) from the track's pose of that slot. No such car in the frame -> the demo car (C665's rule). */
static int c844_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C844"); v = e && *e == '1'; } return v; }
static const uint8_t* c844_slot(int car, int ff) {         /* the track's record of Driver 2 car slot 'car' in frame ff (NULL = none) */
    C309Trk* t = &s_c309_trk[s_c309_run];
    if (t->nframes < 1) return NULL;
    if (ff < 1) ff = 1;
    if (ff > t->nframes) ff = t->nframes;
    const uint8_t* f = c309_frame_ptr(t, ff);
    for (int c = 0; c < f[26]; c++) { const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c; if (q[0] == car && q[1] != 1) return q; }
    return NULL;
}
/* BEYOND Driver 2 (flagged): our recorded traffic is REDRIVER2's, not the PS1's, so slot N is not always the PS1's car N; the record
 * keeps its car only when that slot's car plays the PS1 car's part at the record's frame: near the demo car (whose path is the PS1's)
 * as the PS1's was (an in-car record's position = the PS1 camera car's: within max(1.5 x that distance, 2000); a tracking tripod's car
 * within 6000), else the demo car (402's / 403's pursuit-cop in-car records pass) */
static const C665Cam* s_c844_rec; static int s_c844_ok, s_c844_f = -1, s_c844_d = -1;
static int c844_camcar(const C665Cam* rec, int ff, int32_t* b) {
    int car = rec->car, view = rec->view & 7;
    if (!c844_on() || car <= 0 || car >= 24 || !c837_live()) return 0;
    if (rec != s_c844_rec || rec->frame != s_c844_f || s_c665.demo != s_c844_d) {
        s_c844_rec = rec; s_c844_f = rec->frame; s_c844_d = s_c665.demo; s_c844_ok = 0;
        const uint8_t* q0 = c844_slot(car, rec->frame + 1);
        int fr = rec->frame + 1 < s_c665.len ? rec->frame + 1 : s_c665.len;
        if (q0 && fr >= 0) {                                  /* the demo car's path = the PS1's: the PS1 camera car's distance to it */
            const int32_t* o = s_c665.tr + C665_W * fr;
            double px = (double)rec->pos[0] - o[0], pz = (double)rec->pos[2] - o[2];
            double sx = (double)c309_i32(q0 + 4) - o[0], sz = (double)c309_i32(q0 + 12) - o[2];
            double ps1 = (view == 1 || view == 5) ? 0.0 : sqrt(px * px + pz * pz);   /* (a tripod's position is not its car's) */
            double lim = 1.5 * ps1 > 2000.0 ? 1.5 * ps1 : 2000.0;
            if (view == 1 || view == 5) lim = 6000.0;
            s_c844_ok = sqrt(sx * sx + sz * sz) <= lim;
        }
        if (c665_log()) { fprintf(stdout, "driver.chicago: C844 record f%d view %d car %d -> %s\n", rec->frame, view, car, s_c844_ok ? "that car" : "the demo car (slot car not near the demo car)"); fflush(stdout); }
    }
    int k = s_c309_map[car];
    if (!s_c844_ok || !k) return 0;
    const uint8_t* q = c844_slot(car, ff);
    if (q) {
        static const int8_t d2m[5] = { 1, 2, 3, 0, 10 };     /* resident slot -> Driver 2 model (missions 400..403 residentModels) */
        int32_t cog[3] = { 0, 0, 0 };
        int m = q[2] < 5 ? d2m[q[2]] : -1;
        if (m >= 0 && s_u2w_lcf && 4 * m + 4 <= s_u2w_lcfn) {
            int32_t co = u2w_le32(s_u2w_lcf + 4 * m);
            if (co > 0 && co + (long)sizeof(U2Cos) <= s_u2w_lcfn) { U2Cos cs; memcpy(&cs, s_u2w_lcf + co, sizeof cs); cog[0] = -cs.cog.vx; cog[1] = -cs.cog.vy; cog[2] = -cs.cog.vz; }
        }
        for (int r = 0; r < 3; r++) {                         /* where.m = drawCarMat with rows 0 / 2 negated (handling.c RebuildCarMatrix) */
            int64_t a = 0;
            for (int j = 0; j < 3; j++) { int32_t w = c309_i16(q + 16 + 2 * (3 * r + j)); if (r != 1) w = -w; a += (int64_t)w * cog[j]; }
            b[r] = c309_i32(q + 4 + 4 * r) + (int32_t)(a >> 12);
        }
        b[1] -= rec->posvy;
        return k;
    }
    return 0;
}
static int s_c844_k;                                          /* the follow camera's car (a change = PlaceCameraFollowCar's reset) */
/* (4) the camera of track frame i (director.c CheckCameraChange(CameraCnt = i - 1) / SetPlaybackCamera / IsMovingCamera,
 * camera.c PlaceCameraAtLocation / InitCamera) */
static int c665_camt(void) { static int v = -99; if (v == -99) { const char* e = getenv("CHI_C665_CAMT"); v = e && *e ? atoi(e) : 0; } return v; }    /* test aid: target frame offset */
static int c665_camc(void) { static int v = -99; if (v == -99) { const char* e = getenv("CHI_C665_CAMC"); v = e && *e ? atoi(e) : -1; } return v; }   /* test aid: camera count offset */
static void c665_camera(int i) {
    int c = i + c665_camc();
    const C665Cam *last = NULL, *next = NULL;
    for (int j = 0; j < s_c665.ncam; j++) {
        const C665Cam* k = &s_c665.cam[j];
        if (k->frame <= c && (!last || k->frame > last->frame)) last = k;
        if (k->frame > c && (!next || k->frame < next->frame)) next = k;
    }
    if (!last) return;
    C665Cam cam = *last;
    int view = last->view & 7, track = (last->view & 8) != 0;
    if (next && (view == 5 || view == 1) && ((next->view & 0x87) == 0x85 || (next->view & 0x87) == 0x81)) {   /* IsMovingCamera */
        int32_t cc = c - last->frame, f = next->frame - last->frame;
        if (f > 0) {
            int32_t s = (cc * 2048) / f;
            int32_t tt = ((U2W_COS(&s_u2w, s * 3) - U2W_COS(&s_u2w, s) * 9) >> 4) + 2048;
            for (int j = 0; j < 3; j++) cam.pos[j] = last->pos[j] + (int32_t)((((int64_t)(next->pos[j] - last->pos[j]) * 64 * tt) + (1 << 17)) >> 18);
            for (int j = 0; j < 3; j++) {
                int32_t d = next->ang[j] - last->ang[j];
                if (d < -2048) d += 4096;
                if (d > 2048) d -= 4096;
                cam.ang[j] = last->ang[j] + ((((d << 6) / f) * cc) >> 6);
            }
        }
    }
    /* cameraCarId = angle.pad: a traffic car of Driver 2's recording (401 car 4, 403 car 1) is not in our traffic -> the demo car */
    int ff = i + c665_camt(); if (ff > s_c665.len) ff = s_c665.len; if (ff < 0) ff = 0;
    int32_t cb[3] = { 0, 0, 0 };
    int kc = c844_camcar(last, ff, cb);        /* C844: the record's camera car (0 = the demo car) */
    int32_t scrz = cam.scrz;                                  /* SetPlaybackCamera: scr_z = the record's (a replay, not a cutscene) */
    if (view == 1 || view == 5) {
        int32_t ax = cam.ang[0] & 4095, ay = cam.ang[1] & 4095, az = cam.ang[2] & 4095;
        if (track) {                                          /* PlaceCameraAtLocation: PointAtTarget(cameraPos, basePos - gCameraOffset.vy) */
            const int32_t* o = s_c665.tr + C665_W * ff;
            int32_t bx = o[6], by = o[7] - cam.posvy, bz = o[8];
            if (kc) { bx = cb[0]; by = cb[1]; bz = cb[2]; }    /* C844 */
            int32_t dx = bx - cam.pos[0], dy = -by - cam.pos[1], dz = bz - cam.pos[2];
            int32_t d = kp_isqrt((int64_t)dx * dx + (int64_t)dz * dz);
            if (d > 16000) view = 0;                          /* VIEW_DRAW_DISTANCE: cameraView 0 */
            ax = (1024 - u2w_ratan2(&s_u2w, d, dy)) & 4095; ay = -u2w_ratan2(&s_u2w, dx, dz) & 4095; az = 0;
            if (view == 1) { scrz = (d >> 4) + 256; if (scrz > 800) scrz = 800; } else scrz = 256;
        }
        if (scrz < 256) scrz = 256;
        if (view == 1 || view == 5) {
            psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
            psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(cam.pos[0], 0));
            psx_mod_write_word(KP_POS + 4u, (uint32_t)(int32_t)lround(cam.pos[1] * (s_d2sf_scale / 65536.0)));   /* (C309's rounding) */
            psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(cam.pos[2], 1));
            psx_mod_write_half(KP_ANG, (uint16_t)ax); psx_mod_write_half(KP_ANG + 2u, (uint16_t)ay); psx_mod_write_half(KP_ANG + 4u, (uint16_t)az);
            psx_mod_write_word(KP_SCRZ, (uint32_t)scrz);
            if (s_c665.view != 5) s_c665.cuts++;
            s_c665.view = 5; s_c665.inview0 = 0;
            return;
        }
    }
    psx_mod_write_word(KP_SCRZ, 256u);
    if (view == 2) {                                          /* PlaceCameraInCar: Driver 1's in-car camera (its body not drawn) */
        psx_mod_write_byte(KP_MODE, 2); psx_mod_write_word(KP_INCAR, (uint32_t)kc);   /* C844: kc (0 = the demo car) */
        if (s_c665.view != 2) s_c665.cuts++;
        s_c665.view = 2; s_c665.inview0 = 0;
        return;
    }
    if (s_c665.view != 0 || kc != s_c844_k) {                 /* into PlaceCameraFollowCar: behind the car at 1000 (x 1.32) */
        psx_mod_write_word(KP_YAW, 0u); psx_mod_write_word(KP_CURD, 1320u);
        s_c665.cuts++;
    }
    s_c844_k = kc;
    psx_mod_write_byte(KP_MODE, 0); psx_mod_write_word(KP_FOLLOW, (uint32_t)kc);
    s_c665.view = 0; s_c665.inview0++;
}
/* test aid (CHI_C665_LOG): the camera words vs the REDRIVER2 track's camera on frames where REDRIVER2's player = ours (the
 * paths are the same: Driver 2's camera must be the same too) */
static void c665_cam_check(int i) {
    if (!c665_log() || i < 1) return;
    const uint8_t* f = c309_frame_ptr(&s_c309_trk[s_c309_run], i);
    const int32_t* o = s_c665.tr + C665_W * (i < s_c665.len ? i : s_c665.len);
    for (int c = 0; c < f[26]; c++) {
        const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c;
        if (q[1] != 1) continue;
        if (abs(c309_i32(q + 4) - o[0]) > 2 || abs(c309_i32(q + 12) - o[2]) > 2) return;
        int view = f[24];
        if (view == 0) return;                                /* (Driver 2's follow camera = Driver 1's own here: not compared) */
        double sc = s_d2sf_scale / 65536.0;
        int32_t want[3] = { u2_to_d1(c309_i32(f + 4), 0), (int32_t)lround(c309_i32(f + 8) * sc), u2_to_d1(c309_i32(f + 12), 1) };
        int bad = 0;
        if (view == 2) bad = psx_mod_read_byte(KP_MODE) != 2u;
        else {
            for (int j = 0; j < 3; j++) if ((int32_t)psx_mod_read_word(KP_POS + 4u * (uint32_t)j) != want[j]) bad |= 1;
            for (int j = 0; j < 3; j++) { int da = (((int16_t)psx_mod_read_half(KP_ANG + 2u * (uint32_t)j) - c309_i16(f + 16 + 2 * j)) + 2048) & 4095; if (da < 2047 || da > 2049) bad |= 2; }   /* (+-1 = 1/4096 turn: rounding) */
            int wz = c309_i16(f + 22) < 256 ? 256 : c309_i16(f + 22);
            if (abs((int32_t)psx_mod_read_word(KP_SCRZ) - wz) > 2) bad |= 4;
        }
        s_c665.cam_n++;
        if (!bad) s_c665.cam_ok++; else s_c665.cam_bad[bad & 7]++;
        if (bad && s_c665.cam_n - s_c665.cam_ok <= 60)
            fprintf(stdout, "driver.chicago: C665CAM f%d view %d bad %d pos %d %d %d (want %d %d %d) ang %d %d (want %d %d) scr_z %d (want %d)\n", i, view, bad,
                    (int)psx_mod_read_word(KP_POS), (int)psx_mod_read_word(KP_POS + 4u), (int)psx_mod_read_word(KP_POS + 8u), want[0], want[1], want[2],
                    (int16_t)psx_mod_read_half(KP_ANG), (int16_t)psx_mod_read_half(KP_ANG + 2u), c309_i16(f + 16), c309_i16(f + 18),
                    (int)psx_mod_read_word(KP_SCRZ), (int)c309_i16(f + 22));
        return;
    }
}
/* (5) the demo's first game step: Driver 2's InitGameVariables / InitCivCars state (C649's rules: srand 0x1234 via C211's
 * per-step base, the C129 core + phase-3 tables reset) */
static void c665_first_step(void) {
    uint32_t fc = psx_mod_read_word(0x800970D8u), m = chi_c211_mem(), x = 0x1234u;
    if (m && psx_mod_read_word(m + 8u) == 0x31313243u && psx_mod_read_word(m + 4u) == fc) {
        psx_mod_write_word(m, 0x1234u);
        x = 0x1234u ^ (fc * 0x9E3779B9u); x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15;
    }
    psx_mod_write_word(0x80009010u, x);
    for (int c = 1; c <= 22; c++) c129_release(c);
    c129_level_reset();
    memset(s_c3_mode, 0, sizeof s_c3_mode); memset(s_c3_last, 0, sizeof s_c3_last); memset(s_c3_pend, 0, sizeof s_c3_pend);
    s_c3_fc = 0xFFFFFFFFu; s_c3_seen = 0xFFFFFFFFu; s_c3_cam = 0;
}
#include "c665_cops.c"   /* C665 COPS (CHI_C665_COPS): Driver 2's pursuit cop of 402 / 403 */
#include "c837_demo.c"   /* C837 (#355, CHI_C837): Driver 2's recorded traffic round the C665 path */
/* GlobalTimeStep entry (C309's timestep hook): before Driver 1's physics of track frame s_c309_frame + 1 */
static void c665_pre(void) {
    if (s_c309_frame == 0) {
        if (!c665_build()) { s_c665.live = 0; fprintf(stdout, "driver.chicago: C665 demo build failed: the C309 path plays\n"); fflush(stdout); return; }
        c665_first_step();
        c665_cops_find();                                     /* C665 COPS */
        fprintf(stdout, "driver.chicago: C665 demo %d f0: C129 traffic reset (Driver 2 InitCivCars) + seed 0x1234\n", s_c309_trk[s_c309_run].demo);
        fflush(stdout);
    }
    if (s_c665.built <= 0) return;
    c665_pose(s_c309_frame, 1);                               /* the last frame's state with its velocity: the step moves it on */
    psx_mod_write_word(0x800976F8u, 0); psx_mod_write_word(0x80097760u, 0);   /* cops off (C309's rule) */
    c665_cops_frame(s_c309_frame + 1, 0);                     /* C665 COPS (CHI_C665_COPS): the recorded cop / the chase words */
    c837_frame(s_c309_frame + 1, 0);                          /* C837: the recorded traffic */
}
/* C309's post-physics hook, after the frame count: the pose of this frame, the camera, the music state */
static void c665_post(void) {
    if (s_c665.built <= 0) return;
    int i = s_c309_frame;
    c665_pose(i, 0);
    c665_camera(i);
    c665_cam_check(i);
    psx_mod_write_word(0x800976F8u, 0); psx_mod_write_word(0x80097760u, 0);
    c665_cops_frame(i, 1);                                    /* C665 COPS */
    c837_frame(i, 1);                                         /* C837 */
    if (psx_mod_read_word(0x80096C70u) != 1u) psx_mod_write_word(0x80096C70u, 2u);   /* copmusic held (C319): no felony-only chase cue */
    if (c665_log() && (i % 150) == 1) {                      /* (+ the running song and the music voices' summed volume, C319's log) */
        uint32_t vs = 0;
        for (uint32_t v = 16; v < 24; v++) vs += spu_read(0x1F801C00u + 16u * v) & 0x7FFFu;
        fprintf(stdout, "driver.chicago: C665 f%d car D1 (%d, %d, %d) view %d cuts %d traffic %d song %u music voices %u\n", i, (int)psx_mod_read_word(U2_CAR0 + 0x18u),
                (int)psx_mod_read_word(U2_CAR0 + 0x1Cu), (int)psx_mod_read_word(U2_CAR0 + 0x20u), s_c665.view, s_c665.cuts,
                (int)psx_mod_read_word(U2_POOL_USED), (unsigned)psx_mod_read_word(0x80097298u), (unsigned)vs);
    }
}
/* the demo length for Driver 1's end word (ControlReplay): Driver 2's RecordingEnd */
static int c665_len(void) { return s_c665.built > 0 ? s_c665.len : s_c309_trk[s_c309_run].nframes; }
/* the song (mission parse): Driver 2's musicType of the demo (main.c GameInit) = the city's song_base + (mission & 1) */
static int c665_song(void) {
    if (!c665_live()) return -1;
    const C309Trk* t = &s_c309_trk[s_c309_run];
    if (t->level < 0 || t->level >= D2C_N) return -1;
    return (int)s_d2c[t->level].song_base + (t->demo & 1);
}
static void c665_end(void) {
    if (!s_c665.live) return;
    if (c665_log() && s_c665.cam_n)
        fprintf(stdout, "driver.chicago: C665CAM demo %d: %d compared frames (same path as REDRIVER2), %d exact, bad pos %d ang %d zoom %d mode %d\n",
                400 + s_c665.demo, s_c665.cam_n, s_c665.cam_ok, s_c665.cam_bad[1] + s_c665.cam_bad[3] + s_c665.cam_bad[5] + s_c665.cam_bad[7],
                s_c665.cam_bad[2] + s_c665.cam_bad[3] + s_c665.cam_bad[6] + s_c665.cam_bad[7], s_c665.cam_bad[4] + s_c665.cam_bad[5] + s_c665.cam_bad[6] + s_c665.cam_bad[7], 0);
    if (s_c665c.slot >= 0 || s_c665c.leashes)
        fprintf(stdout, "driver.chicago: C665 COPS demo %d: cop car %d, chase %d, %d leash moves\n", 400 + s_c665.demo, s_c665c.k, s_c665c.live, s_c665c.leashes);
    c837_end();                                               /* C837 */
    fprintf(stdout, "driver.chicago: C665 demo %d ended at frame %d (%d camera cuts)\n", 400 + s_c665.demo, s_c309_frame, s_c665.cuts);
    fflush(stdout);
    s_c665.live = 0;
}
