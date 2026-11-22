/* C317 (Infrastructure #99, 10.11.): Driver 2's in-game cutscenes PLAYED (CHI_U2_CUTPLAY=1, runtime, default OFF; inside
 * CHI_U2). #included by u2_plugin.c after the chase section (uses s_u2, s_u2w, u2_cut_sub, u2_side_world, u2_create_car,
 * u2_rec_free, u2_cutscene_cars, c129_set_yaw, u2_to_d1).
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C):
 *  - mission.c MRCommand PlayCutscene(n): CompleteAllActiveTargets + cutscene.c TriggerInGameCutscene(n); HandleMissionThreads
 *    stops while gInGameCutsceneActive / gInGameCutsceneDelay, HandleMission returns at once (the mission is paused: no
 *    timers, no targets).
 *  - TriggerInGameCutscene: CameraCnt < 3 (the mission's first frames = an intro) -> TriggerInGameCutsceneSystem at once;
 *    later (mid-mission / end) -> gCutsceneAtEnd = 1 and gInGameCutsceneDelay counts 1..27 (HandleInGameCutscene:
 *    BlackBorderHeight = the delay: the bars grow while the player still drives), then the system starts with bars 28.
 *  - TriggerInGameCutsceneSystem: PingOutAllCivCarsAndCopCars, TriggerEvent(CutsceneEvent), every stream of CUT<m>.R sub n
 *    InitPlayer'd at its start (flags & 1 cars = CreateStationaryCivCar: they stand), the & 4 stream = the player
 *    (gCSDestroyPlayer; mid-mission it gets the player's own car model / palette / damage = gCutsceneAtEnd), gStopPadReads = 1
 *    (main.c: the player's pad = brake / handbrake), scr_z = 256; every stream car plays its pad stream through Driver 2's
 *    physics (CONTROL_TYPE_CUTSCENE: infinite mass against other cars).
 *  - HandleInGameCutscene: CameraCnt < 2 -> bars 28; bars grow to 28 and shrink in the last 28 frames; CutsceneFrameCnt++;
 *    at CutsceneLength (the longest stream) ReleaseInGameCutscene: PingOutAllCivCarsAndCopCars, the & 4 stream -> MainPlayer
 *    where it ended (with its speed), & 2 streams stay (SetNullPlayerDontKill), the rest pinged out; camera view restored,
 *    cameraAngle 0, cameraDist 1000 (the follow camera swings round behind the car); gStopPadReads = 0.
 *  - DrawInGameCutscene: two black TILEs, 0..BlackBorderHeight and SCREEN_H - BlackBorderHeight.. (over everything);
 *    mdraw.c DrawMission (messages / timer) hidden while gInGameCutsceneActive, overlay.c DrawOverlay (map, bars) also
 *    during the delay.
 *  - main.c: CutsceneCameraChange(CameraCnt) each frame: the cutscene's PLAYBACKCAMERA[60] (after the streams; FrameCnt
 *    relative to the trigger) -> director.c SetPlaybackCamera (camera position, angle, view & 7, tracking_car = view & 8,
 *    cameraCarId = angle.pad + CutsceneStreamIndex) / IsMovingCamera (a view 1 / 5 camera glides to a next record of view
 *    & 0x87 = 0x81 / 0x85: position on t = (RCOS(3s) - 9 RCOS(s) >> 4) + 2048, angles linear) -> camera.c InitCamera: view
 *    1 / 5 = PlaceCameraAtLocation (tracking: PointAtTarget to the car's CalcCameraBasePos = where + R (-cog), view 1 zooms
 *    scr_z = d / 16 + 256 (<= 800), view 5 = 256; > VIEW_DRAW_DISTANCE 16000 -> view 0), view 0 = PlaceCameraFollowCar,
 *    view 2 = PlaceCameraInCar.
 *  - Skip: none in the PS1 original (main.c: START is ignored while gInGameCutsceneActive; REDRIVER2 added Pause > Skip).
 *
 * Ours: the streams are simulated once per cutscene with u2_carsim (Driver 2's physics, verified bit-exact for chase
 * streams, #79) into a host trajectory cache (a pure function of mission, sub, the trigger frame: rewind / Quick Replay
 * re-derive it); each game frame the Driver 1 cars follow it kinematically like the chase car (x / z / yaw / velocity
 * written before and after Driver 1's physics; height, pitch, roll = Driver 1's physics): the & 4 car stream on the
 * player's car 0 (on foot: a temporary car), every other car stream on a temporary parked traffic car (u2_create_car,
 * freed at the end; the & 2 kept cars are then created by #87's u2_cutscene_cars at the same stream ends). Camera: the
 * record at the cutscene frame computed on the host as Driver 2 does, drawn through Driver 1's own fixed camera (mode 5,
 * FUN_8003D4D0 = PlaceCameraAtLocation) with its tracking off (position 0x8008A8F0, angle 0x80096C48, scr_z 0x800970E4);
 * Driver 1 forces tracking car 0 in live play (0x800239B4 sb s0, 0x7658(at)): that code word is a nop while a cutscene
 * plays (a written code page runs in the interpreter; restored at the end). View 0 = Driver 1's follow camera on the
 * stream's car (0x80096888), view 2 = its in-car camera (0x8009688C). Bars: two TILE prims in the HUD hook's OT slot.
 * Pad off = 0x80096878 (U2_OVERW). Not ported: pedestrian streams (Tanner / peds stand), the PingBuffer traffic (Driver
 * 1's traffic keeps spawning), the XA speech (RequestXA / InitializeCutsceneSound), the mission-specific cutscene sounds
 * (mc_snd.c DoCutsceneSound: forced idles / sirens).
 * Host-only (M8): the trajectory cache + camera maths are host code over the PS1-portable sim core; a PS1 path = the same
 * sim per stream per frame in guest code (u2_carsim builds for mipsel) + the camera maths (integer already). */
static int u2_cutplay_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CUTPLAY"); v = e && *e == '1'; } return v; }
static int c357_camidx(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C357_CAMIDX"); v = e && *e ? atoi(e) : 7; }   /* (default ON since #121's window 12.11.; 7 = + C392's bit 4 since #121's 2nd window; =0 off) */ return v; }   /* C357 (#121) */
static int c357_shift(void) { return (c357_camidx() & (s_u2.kp_mid ? 2 : 1)) ? 1 : 0; }
/* C392 (#121, CHI_C357_CAMIDX bit 4, default OFF until #121's window): the stream cars (+ the tracking camera's target) at row
 * kp_frame, only the camera RECORD one back. The tracked shots (view & 8) proved it: with the cars shifted too, our PointAtTarget
 * angle trailed REDRIVER2's by exactly one frame (M6 / M38 / M2 end, mean |yaw| 21-31 -> 0 at f - 1), unshifted they were exact
 * (pre-C357 runs: M4 / M6 / M9 end / M10 / M26 / M38 = REDRIVER2 at f); D2 draws and tracks the same hd.where */
static int c357_carshift(void) { return (c357_camidx() & 4) ? 0 : c357_shift(); }
static int u2kp_diag(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CUTDIAG"); v = e && *e == '1'; } return v; }   /* test aid: per-30-frame car / bar lines */

#define KP_MAXS   8
#define KP_W      25                /* per frame (D2): x, y, z, direction, vx, vz, base x, y, z, orientation q[4], matrix m[9], vy,
                                     * #157 C448 bit 4: wheel_speed, wheel[0].locked | wheel[3].locked << 1 | wheelspin << 2 */
#define KP_CAMS   60
#define KP_MODE   0x80096897u       /* Driver 1 camera mode byte */
#define KP_TRACK  0x80097658u       /* byte: the fixed camera turns to its target */
#define KP_TARGET 0x80096890u
#define KP_FOLLOW 0x80096888u       /* follow camera's car */
#define KP_INCAR  0x8009688Cu       /* in-car camera's car */
#define KP_POS    0x8008A8F0u       /* camera position x, y (up negative), z */
#define KP_ANG    0x80096C48u       /* camera_angle vx, vy, vz (shorts) */
#define KP_SCRZ   0x800970E4u
#define KP_YAW    0x80096A58u       /* follow camera angle (lp->cameraAngle) */
#define KP_CURD   0x80096A60u       /* follow camera current distance */
#define KP_W_TRK  0x800239B4u       /* sb s0, 0x7658(at): mode 5 in live play = tracking car 0 */
#define KP_W_TRK_ORIG 0xA0307658u

typedef struct { int32_t pos[3], ang[3], frame, view, pad; } KpCam;
static struct {
    int mission, sub, ok; int32_t fc0;
    int n, len, ncam;
    int type[KP_MAXS], flags[KP_MAXS], model[KP_MAXS], pal[KP_MAXS];
    int32_t sx[KP_MAXS], sz[KP_MAXS], srot[KP_MAXS];
    int32_t* tr[KP_MAXS];
    int still[KP_MAXS];             /* the stream car never moves (> 64 D2 from its start): left to Driver 1 (a ferry deck carries it) */
    KpCam cam[KP_CAMS];
} s_kp = { -1, -1, 0, 0 };
static int s_kp_patched;            /* the code word is a nop */

static int32_t kp_isqrt(int64_t v) { if (v <= 0) return 0; int64_t r = (int64_t)sqrt((double)v); while (r * r > v) r--; while ((r + 1) * (r + 1) <= v) r++; return (int32_t)r; }

/* C357 (#121, CHI_C357_CARREC, default OFF; package CHI_U2_CUTPED=1): an intro's car streams as REDRIVER2 played them
 * (devtools/u2/cutcars.py -> u2_cutcar_<m>_0.bin, disc-derived; only intros where the sim drifts: M23). Overwrites the sim's
 * trajectory frame by frame (position, direction, orientation + its matrix, velocity, CalcCameraBasePos); frames after the
 * recording keep its last state. Host-only (M8): Driver 2's own replay of the pad streams is the PS1 path. */
static int c357_carrec(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C357_CARREC"); v = !(e && *e == '0'); }   /* (default ON since #121's window 12.11.) */ return v; }
static void c357_carrec_apply(int sub, int k, int32_t* t, int maxlen, const U2Cos* cos) {
    static int m0 = -1; static uint8_t* b; static long n;
    if (sub != 0) return;
    if (m0 != (int)s_u2.mission) {
        free(b); b = NULL; n = 0; m0 = (int)s_u2.mission;
        char nm[40]; snprintf(nm, sizeof nm, "u2_cutcar_%d_0.bin", m0);
        b = u2_file(nm, &n);
        if (b && (n < 20 || memcmp(b, "U2CC", 4) || u2w_le32(b + 4) != 1)) { free(b); b = NULL; }
    }
    if (!b) return;
    long q = 20; int ns = (int)u2w_le32(b + 16);
    for (int i = 0; i < ns && q + 8 <= n; i++) {
        int sk = (int)u2w_le32(b + q), nf = (int)u2w_le32(b + q + 4);
        const uint8_t* r = b + q + 8;
        q += 8 + 44L * nf;
        if (sk != k || nf <= 0 || q > n) continue;
        for (int f = 0; f <= maxlen; f++) {
            int fe = (c357_camidx() & 4) ? (f > 0 ? f - 1 : 0) : f;   /* C392: REDRIVER2's F line of CameraCnt c = sim row c + 1 (the
                                                                       * tracked M23 shots: exact with this, one frame ahead without) */
            const uint8_t* e = r + 44L * (fe < nf ? fe : nf - 1);
            int32_t* o = t + KP_W * f;
            int32_t v[11];
            for (int j = 0; j < 11; j++) v[j] = (int32_t)u2w_le32(e + 4 * j);
            o[0] = v[0]; o[1] = v[1]; o[2] = v[2]; o[3] = v[3] & 4095;
            for (int j = 0; j < 4; j++) o[9 + j] = v[4 + j];
            U2MAT mm; quat2mat(v + 4, &mm);
            for (int j = 0; j < 9; j++) o[13 + j] = mm.m[j / 3][j % 3];
            o[4] = v[8]; o[22] = v[9]; o[5] = v[10];
            int32_t c[3] = { -cos->cog.vx, -cos->cog.vy, -cos->cog.vz };
            for (int a = 0; a < 3; a++) o[6 + a] = v[a] + ((mm.m[a][0] * c[0] + mm.m[a][1] * c[1] + mm.m[a][2] * c[2]) >> 12);
        }
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C357 cutscene %d stream %d: REDRIVER2's recorded run (%d frames)\n", sub, k, nf);
        return;
    }
}

/* C435 (Infrastructure #144, user probe 52: 'cinematic cars drive through cones / smashables'; CHI_C435, runtime, default OFF).
 * Driver 2: a CONTROL_TYPE_CUTSCENE car is a normal car_data car: bcollide.c CarBuildingCollision -> damage_object for a SMASHABLE
 * (flags2 0x800) box it strikes (debris.c: the object flies, spins and falls; sparks / sound by the caller). u2_carsim does the same
 * for the stream (its smash list, u2sim_dbg sees every strike); our NPC stream cars are posed records Driver 1 never collides, so
 * nothing broke (the player-car streams are Driver 1's car 0 and break things themselves). On: the strikes of every non-player
 * stream are recorded while u2kp_build simulates it (frame, box D2 x / z), and at that cutscene frame the Driver 1 cell object of a
 * smashable model at that spot is smashed exactly as Driver 1's damage_object FUN_80043270 does (ring 0x800B7F3C, 8 entries of
 * 0x18: cop, 0, spin, vx >> 10, height speed, vz >> 10, the old x; count 0x8009745C, index 0x8009741C; cop x = 0xFD46FEC0 =
 * smashed; its rand() bit = the cutscene frame's parity: deterministic, Driver 1's rand untouched). Driver 1's MoveSmashable /
 * DrawSmashable then fly it (C249). Not ported: the hit sound / sparks of the caller. Host-only (M8): the guest call. */
static int c435_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C435"); v = e && *e == '1'; } return v; }
static struct { int32_t f, k, x2, z2; } s_c435_ev[64];
static int s_c435_n, c435_k;
static void c435_dbg(const U2SimCar* cp, const U2Box* b, int strike) {
    if (!(b->flags2 & 0x800) || b->smashed || s_c435_n >= 64) return;
    for (int i = 0; i < s_c435_n; i++) if (s_c435_ev[i].x2 == b->x && s_c435_ev[i].z2 == b->z) return;
    s_c435_ev[s_c435_n].f = cp->frames; s_c435_ev[s_c435_n].k = c435_k; s_c435_ev[s_c435_n].x2 = b->x; s_c435_ev[s_c435_n].z2 = b->z; s_c435_n++;
    (void)strike;
}
static int c435_smash(int32_t x1, int32_t z1, int32_t vx, int32_t vz, int f) {
    uint32_t best = 0; int64_t bd = 600LL * 600LL;
    for (uint32_t a = CELL_OBJECTS_ADDR; a < CELL_OBJECTS_ADDR + 512u * 1024u; a += 16u) {
        uint32_t w0 = psx_mod_read_word(a);
        if (!w0 || w0 == 0xFD46FEC0u) continue;
        int64_t dx = (int32_t)w0 - x1, dz = (int32_t)psx_mod_read_word(a + 8u) - z1;
        if (dx * dx + dz * dz >= bd) continue;
        uint32_t type = psx_mod_read_half(a + 14u);
        if (type >= MODEL_TABLE_ENTRIES) continue;
        uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type);
        if (!mdl || !(psx_mod_read_half(mdl + 2u) & 0x800u)) continue;
        best = a; bd = dx * dx + dz * dz;
    }
    if (!best) return 0;
    uint32_t idx = psx_mod_read_word(0x8009741Cu) & 7u, e = 0x800B7F3Cu + 0x18u * idx;
    psx_mod_write_word(0x8009741Cu, idx + 1u > 7u ? 0u : idx + 1u);
    psx_mod_write_word(0x8009745Cu, psx_mod_read_word(0x8009745Cu) + 1u);
    psx_mod_write_word(e, best); psx_mod_write_word(e + 4u, 0u);
    psx_mod_write_word(e + 0x14u, psx_mod_read_word(best));
    int16_t sx = (int16_t)(vx >> 10), sz = (int16_t)(vz >> 10);
    int16_t h = (int16_t)(sx < 0 ? (int16_t)vx : (int16_t)-vx);
    h = (int16_t)(sz < 0 ? h + (int16_t)vz : h - (int16_t)vz);
    h = (int16_t)(h >> 1);
    psx_mod_write_half(e + 0x0Cu, (uint16_t)sx); psx_mod_write_half(e + 0x10u, (uint16_t)sz);
    psx_mod_write_word(e + 8u, (uint32_t)((f & 1) ? (int32_t)h : -(int32_t)h));
    if (h < -100) h = -100;
    psx_mod_write_half(e + 0x0Eu, (uint16_t)h);
    psx_mod_write_word(best, 0xFD46FEC0u);
    return 1;
}
static void c435_frame(int f) {
    if (!c435_on() || s_u2.kp_state != 2) return;
    for (int i = 0; i < s_c435_n; i++) {
        int k = s_c435_ev[i].k;
        if (s_c435_ev[i].f != f || k < 0 || k >= KP_MAXS) continue;
        int slot = s_u2.kp_car[k];
        if (slot < 1) continue;                                   /* (car 0 = the player's stream: Driver 1 smashes itself) */
        uint32_t car = U2_CAR(slot);
        int ok = c435_smash(u2_to_d1(s_c435_ev[i].x2, 0), u2_to_d1(s_c435_ev[i].z2, 1), (int32_t)psx_mod_read_word(car + 0x40u),
                            (int32_t)psx_mod_read_word(car + 0x48u), f);
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C435 cut %d frame %d stream %d (car %d): smashable at D2 (%d, %d) %s\n", s_u2.kp_sub, f, k, slot,
                              (int)s_c435_ev[i].x2, (int)s_c435_ev[i].z2, ok ? "smashed" : "no Driver 1 object found");
    }
}

/* the stream trajectories + camera records of CUT<mission> sub `sub` (simulated from the trigger frame fc0) */
static int u2kp_build(int sub, int32_t fc0) {
    if (s_kp.ok && s_kp.mission == s_u2.mission && s_kp.sub == sub && s_kp.fc0 == fc0) return 1;
    s_kp.ok = 0; s_kp.mission = s_u2.mission; s_kp.sub = sub; s_kp.fc0 = fc0;
    if (!u2_chase_assets(s_u2.mission)) return 0;
    int nst = 0, event = 0, maxlen = 0;
    const uint8_t* b = u2_cut_sub(sub, &nst, &event, &maxlen);
    if (!b || maxlen <= 0 || maxlen > 6000) return 0;
    uint32_t lim = (uint32_t)(s_u2w_cutn - (long)(b - s_u2w_cut));
    int rain = u2_hdr(&s_u2)[H_WEATHER] == 1, city = u2_hdr(&s_u2)[H_CITY];
    s_kp.n = nst < KP_MAXS ? nst : KP_MAXS; s_kp.len = maxlen; s_c435_n = 0;
    uint32_t p = 284u;
    for (int k = 0; k < nst; k++) {
        if (p + 56u > lim) return 0;
        int32_t sz = u2w_le32(b + p + 48);
        if (k < KP_MAXS) {
            s_kp.type[k] = b[p]; s_kp.model[k] = b[p + 1]; s_kp.pal[k] = b[p + 2]; s_kp.flags[k] = (uint16_t)u2w_le16(b + p + 4);
            s_kp.srot[k] = (uint16_t)u2w_le16(b + p + 6) & 4095; s_kp.sx[k] = u2w_le32(b + p + 8); s_kp.sz[k] = u2w_le32(b + p + 16);
            free(s_kp.tr[k]); s_kp.tr[k] = NULL; s_kp.still[k] = 0;
            int model = b[p + 1];
            if (s_kp.type[k] == 1 && 4 * model + 4 <= s_u2w_lcfn && sz > 0 && p + 56u + (uint32_t)sz <= lim) {
                int32_t co = u2w_le32(s_u2w_lcf + 4 * model);
                if (co > 0 && co + (long)sizeof(U2Cos) <= s_u2w_lcfn) {
                    U2Cos cos; memcpy(&cos, s_u2w_lcf + co, sizeof cos);
                    U2SimWorld w; u2_side_world(&w, rain, city, fc0);
                    w.cutscene = 1;                           /* gInGameCutsceneActive */
                    c435_k = k; if (c435_on()) u2sim_dbg = c435_dbg;   /* C435: the stream's smashable strikes */
                    static U2SimCar car;
                    u2sim_init(&car, &cos, model, u2w_le32(b + p + 8), u2w_le32(b + p + 12), u2w_le32(b + p + 16), s_kp.srot[k], &w);
                    U2Stream st = { b + p + 56, sz / 3, u2w_le32(b + p + 52) };
                    int32_t* t = (int32_t*)malloc(sizeof(int32_t) * KP_W * (size_t)(maxlen + 1));
                    if (!t) return 0;
                    int air = 0, air_max = 0; int64_t dmax = 0;
                    for (int f = 0; f <= maxlen; f++) {
                        if (f) u2sim_step(&car, &st, &w);
                        if (!car.wheel[0].susCompression && !car.wheel[1].susCompression && !car.wheel[2].susCompression
                            && !car.wheel[3].susCompression) { if (++air > air_max) air_max = air; } else air = 0;
                        int32_t* o = t + KP_W * f;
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
                    }
                    u2sim_dbg = NULL;
                    if (c357_carrec()) c357_carrec_apply(sub, k, t, maxlen, &car.cos);   /* C357: REDRIVER2's own run where the sim drifts */
                    /* a stream car that leaves the sim world's ground for > 2 s fell where Driver 2 has an event surface the sim
                     * lacks (M16: Havana's ferry deck, the car sank -> Driver 1 drowned the player = game over): not played */
                    for (int f = 0; f <= maxlen; f++) {
                        int64_t dx = t[KP_W * f] - t[0], dz = t[KP_W * f + 2] - t[2];
                        if (dx * dx + dz * dz > dmax) dmax = dx * dx + dz * dz;
                    }
                    s_kp.still[k] = dmax < 64 * 64;
                    if (air_max > 60) {
                        free(t); t = NULL;
                        if (u2_log()) fprintf(stdout, "driver.chicago: U2 cutscene %d stream %d: no ground under it in the sim world for %d frames (an event surface?) - not played\n", sub, k, air_max);
                    }
                    s_kp.tr[k] = t;
                }
            }
        }
        p += 56u + (((uint32_t)sz + 3u) & ~3u);
    }
    /* PLAYBACKCAMERA[60] (36 bytes: position, angle (+ pad = cameraCarId), FrameCnt, CameraPosvy, scr_z, gCameraMaxDistance,
     * gCameraAngle, cameraview, next, prev, idx) */
    s_kp.ncam = 0;
    for (int i = 0; i < KP_CAMS && p + 36u * (uint32_t)(i + 1) <= lim; i++) {
        const uint8_t* c = b + p + 36u * (uint32_t)i;
        int32_t fc = u2w_le32(c + 20);
        if (fc < 0 || fc >= 100000 || (fc == 0 && c[32] == 0 && u2w_le32(c) == 0 && c[33] == 0xFF)) continue;
        KpCam* k = &s_kp.cam[s_kp.ncam++];
        for (int j = 0; j < 3; j++) { k->pos[j] = u2w_le32(c + 4 * j); k->ang[j] = u2w_le16(c + 12 + 2 * j); }
        k->pad = u2w_le16(c + 18); k->frame = fc; k->view = c[32];
    }
    s_kp.ok = 1;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 cutscene %d played: %d streams, %d frames, %d camera records (from game frame %d)\n",
                          sub, nst, maxlen, s_kp.ncam, (int)fc0);
    return 1;
}

/* a temporary stream car pinged out by Driver 1's traffic manager (record state 0, back on the free stack) is taken back
 * in the same frame (u2_car_info's rule for mission cars) */
static void u2kp_keep(int slot) {
    if (slot < 1 || slot > U2_NTRAFFIC || u2_rec_live(slot) || psx_mod_read_byte(U2_REC(slot - 1)) + 1 != slot) return;
    uint32_t n = psx_mod_read_word(U2_POOL_USED);
    if (n >= (uint32_t)U2_NTRAFFIC) return;
    for (uint32_t j = n; j < (uint32_t)U2_NTRAFFIC; j++)
        if (psx_mod_read_byte(U2_POOL_STACK + j) == (uint8_t)(slot - 1)) {
            psx_mod_write_byte(U2_POOL_STACK + j, psx_mod_read_byte(U2_POOL_STACK + n));
            psx_mod_write_byte(U2_POOL_STACK + n, (uint8_t)(slot - 1));
            psx_mod_write_word(U2_POOL_USED, n + 1u);
            psx_mod_write_byte(U2_REC(slot - 1) + 1u, 1u);
            psx_mod_write_word(U2_REC(slot - 1) + 0x28u, 0xFFFFFFFFu);
            return;
        }
}
/* status +0xA8 (runner): state | sub << 8 | frame << 16 */
static void u2kp_status(void) {
    if (s_u2_guest) psx_mod_write_word(s_u2_guest + 0xA8u, (uint32_t)(s_u2.kp_state & 0xFF) | (uint32_t)(s_u2.kp_sub & 0xFF) << 8 | (uint32_t)(s_u2.kp_frame & 0xFFFF) << 16);
}
static int c352_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C352"); v = !(e && *e == '0'); } return v; }   /* C352 (#115): default ON inside CHI_U2 since #115's window 11.11. (=0 off) */
/* C448 bit 4 (Infrastructure #157, CHI_C448 & 4, runtime, default OFF): the stream car's WHEELS as Driver 2 draws them. Driver 2
 * (cars.c DrawCarWheels): Front/BackWheelIncrement = hd.wheel_speed >> 8, wheelspin -> back 700, hd.wheel[0].locked -> front 0,
 * hd.wheel[3].locked -> back 0, and those come from the stream's pad through the car's own physics (wheelforces.c: handbrake
 * -> wheel[1] / [3] locked, CIV STOP / hard reverse -> all four; handling.c wheel_speed). Ours: the stream car is a Driver 1 parked
 * traffic record posed kinematically, so its wheel words were Driver 1's physics' guess: M6 intro stream 0 (car 5) kept the
 * rear-locked byte +0x85 = 1 for the whole cutscene -> the rear rotation word 0x800AB6C4 never moved (front turned). With the bit:
 * +0x104 wheel_speed, +0x79 front locked, +0x85 rear locked, +0x100 wheelspin = the sim's (u2_carsim = Driver 2's physics) at the
 * frame, before and after Driver 1's physics (DrawCarWheels reads them; Driver 1's own -700 wheelspin sign kept). PS1-native
 * (guest stores of 4 sim values). */
static int c448w_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C448"); v = e && *e ? (atoi(e) & 4) != 0 : 0; } return v; }
/* the Driver 1 car of stream k follows its trajectory at frame f (pre = before Driver 1's physics: + velocity) */
/* C538 (Infrastructure #184, 20.11., user probe 55 snap 12 205426 = M10 'Follow up the lead' end cutscene: 'the player car does a
 * burnout during the cutscene; keep the burnout capability, find why it triggers / hangs there'). Snapshot: car 0 (the pink
 * player car = cutscene 1's stream 0, posed by the sim every frame) has thrust -6511 (Driver 1's brake / reverse from the
 * player's controls, which Driver 1 still reads while the cutscene's kinematic pose moves the car), rear wheels locked, speed 18:
 * the wheels fight the pose -> skid / wheelspin smoke in place. Driver 2 (REDRIVER2 cutscene.c / main.c): during an in-game
 * cutscene the player's car is a CONTROL_TYPE_CUTSCENE car driven by its stream pad only (the pad is not read). CHI_C538=1
 * (runtime, default OFF): before Driver 1's physics the played stream's car 0 gets no Driver 1 thrust / handbrake (the stream's
 * own wheel state from the sim stays: C448 bit 4 = Driver 2's recorded wheelspin / burnouts are kept). */
static int c538_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C538"); v = e && *e == '1'; } return v; }
static void u2kp_pose(int k, int f, int pre) {
    int slot = s_u2.kp_car[k];
    /* C352 (#115, CHI_C352, default OFF until its window): a standing (still) stream car that is NOT the player's is posed by
     * the sim too (Driver 2: a CONTROL_TYPE_CUTSCENE car playing a standing stream, infinite mass on Driver 2's ground). Left to
     * Driver 1's physics, M2's intro witness car (created at T1 against a traffic-light pole) was launched up to y ~1600 and
     * tilted (user probe 48, 161122); the chase car then started from T1 while the user had seen the witness fly. M16's still
     * player stays Driver 1's (the leaving ferry); still cars with no sim ground were already not played (air rule). */
    if (slot < 0 || !s_kp.tr[k] || (s_kp.flags[k] & 1) || (s_kp.still[k] && (slot == 0 || !c352_on()))) return;   /* (M16: the player stands on the leaving ferry) */
    if (slot > 0 && !u2_rec_live(slot)) return;
    if (slot == 0 && chi_c204_u2_foot()) return;
    if (slot == 0 && pre && c538_on()) {                       /* C538 (#184): the player's car belongs to the stream - no Driver 1 controls */
        if (u2_log() && (int32_t)psx_mod_read_word(U2_CAR0 + 0xF0u) != 0 && (f % 30) == 1)
            fprintf(stdout, "driver.chicago: U2 C538 cut f%d: player car thrust %d handbrake %d dropped (Driver 2 plays its stream pad)\n", f,
                    (int)(int32_t)psx_mod_read_word(U2_CAR0 + 0xF0u), (int)psx_mod_read_word(U2_CAR0 + 0xFCu));
        psx_mod_write_word(U2_CAR0 + 0xF0u, 0u); psx_mod_write_word(U2_CAR0 + 0xFCu, 0u);
    }
    if (f > s_kp.len) f = s_kp.len;
    if (f < 0) f = 0;   /* #119 C390: u2kp_start sets kp_frame 0 and u2kp_post runs in the same frame: with C357's shift (CHI_C357_CAMIDX) f = -1 read
                         * the record BEFORE the trajectory array (host heap out of bounds: a garbage pose, or an access violation = the
                         * fatal at the start of a mission intro, 4 of 21 FMV runs) */
    const int32_t* o = s_kp.tr[k] + KP_W * f;
    uint32_t car = U2_CAR(slot);
    /* the whole pose is Driver 2's (cutscene cars: infinite mass; Driver 1's physics on a freshly made parked record dropped
     * it through the ground and rolled it, M2 run 1): position (y = Driver 2's x scale + the car's own offset kp_k), the
     * orientation quaternion + matrix, linear velocity (scaled), no spin, the heading */
    int64_t fs = (int64_t)s_d2sf_scale;
    int32_t x1 = u2_to_d1(o[0], 0), z1 = u2_to_d1(o[2], 1), y1 = (int32_t)(((int64_t)o[1] * fs) >> 16) + s_u2.kp_k[k];
    if (pre && u2kp_diag() && (f % 30) == 1)                    /* (diagnostic: where Driver 1 left it since the last write) */
        fprintf(stdout, "driver.chicago: U2 cutscene f%d stream %d car %d before: D1 (%d, %d) want (%d, %d) rec state %d model %d\n", f, k, slot,
                (int)psx_mod_read_word(car + 0x18u), (int)psx_mod_read_word(car + 0x20u), (int)x1, (int)z1,
                slot ? psx_mod_read_byte(U2_REC(slot - 1) + 1u) : -1, slot ? psx_mod_read_byte(U2_REC(slot - 1) + 0x10u) : -1);
    psx_mod_write_word(car + 0x18u, (uint32_t)x1); psx_mod_write_word(car + 0x1Cu, (uint32_t)y1); psx_mod_write_word(car + 0x20u, (uint32_t)z1);
    psx_mod_write_word(car + 0x24u, (uint32_t)(x1 << 4)); psx_mod_write_word(car + 0x28u, (uint32_t)(y1 << 4)); psx_mod_write_word(car + 0x2Cu, (uint32_t)(z1 << 4));
    if (slot > 0 && c352_on()) { psx_mod_write_word(car + 0xC8u, (uint32_t)x1); psx_mod_write_word(car + 0xD0u, (uint32_t)z1); }   /* C352: Driver 1's map / probe position too */
    for (uint32_t i = 0; i < 4u; i++) psx_mod_write_word(car + 0x30u + 4u * i, (uint32_t)o[9 + i]);
    for (uint32_t i = 0; i < 9u; i++) psx_mod_write_half(car + 4u + 2u * i, (uint16_t)(int16_t)o[13 + i]);
    psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)((int64_t)o[4] * fs / 65536));
    psx_mod_write_word(car + 0x44u, (uint32_t)(int32_t)((int64_t)o[22] * fs / 65536));
    psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)((int64_t)o[5] * fs / 65536));
    psx_mod_write_word(car + 0x4Cu, 0u); psx_mod_write_word(car + 0x50u, 0u); psx_mod_write_word(car + 0x54u, 0u);
    psx_mod_write_word(car + 0xF8u, (uint32_t)(o[3] & 4095));
    if (!pre && (f % 30) == 1 && (u2kp_diag() || c448w_on()))  /* (#157: Driver 2's wheel state vs Driver 1's) */
        fprintf(stdout, "driver.chicago: U2 C448 wheels f%d stream %d car %d: D2 ws %d lock %d/%d spin %d | D1 ws %d lock %d/%d spin %d%s\n", f, k, slot,
                (int)o[23], o[24] & 1, (o[24] >> 1) & 1, (o[24] >> 2) & 1, (int)psx_mod_read_word(car + 0x104u), psx_mod_read_byte(car + 0x79u),
                psx_mod_read_byte(car + 0x85u), (int)psx_mod_read_word(car + 0x100u), c448w_on() ? " (before the C448 write)" : "");
    if (c448w_on()) {
        psx_mod_write_word(car + 0x104u, (uint32_t)o[23]);
        psx_mod_write_byte(car + 0x79u, (uint8_t)(o[24] & 1));
        psx_mod_write_byte(car + 0x85u, (uint8_t)((o[24] >> 1) & 1));
        psx_mod_write_word(car + 0x100u, (uint32_t)((o[24] >> 2) & 1));
    }
    if (!pre && u2kp_diag() && (f % 30) == 1) {                 /* (diagnostic: height / tilt of the stream cars) */
        int32_t g = 0; int okg = chi_c204_d2_height(x1, (int32_t)psx_mod_read_word(car + 0x1Cu), z1, &g);
        fprintf(stdout, "driver.chicago: U2 cutscene f%d stream %d car %d: D2 (%d, %d) y %d (sim %d, ground %s%d) up %d vel y %d\n", f, k, slot,
                (int)o[0], (int)o[2], (int)psx_mod_read_word(car + 0x1Cu), (int)(((int64_t)o[1] * s_d2sf_scale) >> 16), okg ? "" : "?", (int)g,
                (int)(int16_t)psx_mod_read_half(car + 4u + 8u), (int)psx_mod_read_word(car + 0x44u));
    }
}

/* the camera at cutscene camera frame c (CutsceneCameraChange + SetPlaybackCamera / IsMovingCamera + InitCamera) */
static void u2kp_camera(int c) {
    if (!s_kp.ncam) return;
    const KpCam *last = NULL, *next = NULL;
    for (int i = 0; i < s_kp.ncam; i++) {
        const KpCam* k = &s_kp.cam[i];
        if (k->frame <= c && (!last || k->frame > last->frame)) last = k;
        if (k->frame > c && (!next || k->frame < next->frame)) next = k;
    }
    if (!last) return;
    KpCam cam = *last;
    int view = last->view & 7;
    if (next && (view == 5 || view == 1) && ((next->view & 0x87) == 0x85 || (next->view & 0x87) == 0x81)) {   /* IsMovingCamera */
        int32_t cc = c - last->frame, f = next->frame - last->frame;
        if (f > 0) {
            int32_t s = (cc * 2048) / f;
            int32_t t = ((U2W_COS(&s_u2w, s * 3) - U2W_COS(&s_u2w, s) * 9) >> 4) + 2048;
            for (int j = 0; j < 3; j++) cam.pos[j] = last->pos[j] + (int32_t)((((int64_t)(next->pos[j] - last->pos[j]) * 64 * t) + (1 << 17)) >> 18);
            for (int j = 0; j < 3; j++) {
                int32_t d = next->ang[j] - last->ang[j];
                if (d < -2048) d += 4096;
                if (d > 2048) d -= 4096;
                cam.ang[j] = last->ang[j] + ((((d << 6) / f) * cc) >> 6);
            }
        }
    }
    int track = (last->view & 8) != 0, sk = cam.pad >= 0 && cam.pad < s_kp.n ? cam.pad : 0;
    int ff = s_u2.kp_frame - c357_carshift() < s_kp.len ? s_u2.kp_frame - c357_carshift() : s_kp.len;
    if (ff < 0) ff = 0;                                  /* #119 C390: the same bound for the camera's base car */
    int slot = s_u2.kp_car[sk] >= 0 ? s_u2.kp_car[sk] : 0;
    if (view == 1 || view == 5) {
        int32_t scrz = 256, ax = cam.ang[0] & 4095, ay = cam.ang[1] & 4095, az = cam.ang[2] & 4095;
        if (track) {                                          /* PlaceCameraAtLocation: PointAtTarget(cameraPos, basePos) */
            int32_t bx, by, bz;
            if (s_kp.tr[sk]) { const int32_t* o = s_kp.tr[sk] + KP_W * ff; bx = o[6]; by = o[7]; bz = o[8]; }
            else { bx = s_kp.sx[sk]; by = 0; bz = s_kp.sz[sk]; }
            int32_t dx = bx - cam.pos[0], dy = -by - cam.pos[1], dz = bz - cam.pos[2];
            int32_t d = kp_isqrt((int64_t)dx * dx + (int64_t)dz * dz);
            if (d > 16000) view = 0;                          /* d > VIEW_DRAW_DISTANCE: cameraView 0 */
            ax = (1024 - u2w_ratan2(&s_u2w, d, dy)) & 4095; ay = -u2w_ratan2(&s_u2w, dx, dz) & 4095; az = 0;
            if (view == 1) { scrz = (d >> 4) + 256; if (scrz > 800) scrz = 800; }
        }
        if (view == 1 || view == 5) {
            psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
            psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(cam.pos[0], 0));
            psx_mod_write_word(KP_POS + 4u, (uint32_t)(int32_t)(((int64_t)cam.pos[1] * s_d2sf_scale) >> 16));
            psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(cam.pos[2], 1));
            psx_mod_write_half(KP_ANG, (uint16_t)ax); psx_mod_write_half(KP_ANG + 2u, (uint16_t)ay); psx_mod_write_half(KP_ANG + 4u, (uint16_t)az);
            psx_mod_write_word(KP_SCRZ, (uint32_t)scrz);
            return;
        }
    }
    if (view == 2) { psx_mod_write_byte(KP_MODE, 2); psx_mod_write_word(KP_INCAR, (uint32_t)slot); return; }
    psx_mod_write_byte(KP_MODE, 0); psx_mod_write_word(KP_FOLLOW, (uint32_t)slot);   /* view 0: PlaceCameraFollowCar */
}

static void u2kp_code(int on) {                             /* the live-play forced tracking off while a cutscene plays */
    uint32_t w = psx_mod_read_word(KP_W_TRK);                 /* (read back: a rewind / save state restores guest memory) */
    if (on && w == KP_W_TRK_ORIG) psx_mod_write_code_word(KP_W_TRK, 0u);
    else if (!on && w == 0u) psx_mod_write_code_word(KP_W_TRK, KP_W_TRK_ORIG);
    s_kp_patched = on;
}

/* D1's HUD while a cutscene plays (overlay.c DrawOverlay / mdraw.c DrawMission hidden): bytes set to 1 while hidden, 0 after
 * (CHI_U2_CUTHUD="addr[,addr]" overrides): 0x80096896 gates the frame draw's damage-bar block (0x80025A28; Driver 1's code
 * never writes it), 0x800967DD gates the target markers (FUN_800543D8) and the game-mode HUD FUN_8006B4AC (felony bar,
 * minimap, timers, mission text = C315's) - verified in game (M3): none of Driver 1's HUD is drawn */
static void u2kp_hud(int hide) {
    static int n = -1; static uint32_t a[4]; static int was;
    if (n < 0) {
        n = 0; const char* e = getenv("CHI_U2_CUTHUD");
        if (!e || !*e) e = "0x80096896,0x800967DD";
        while (e && *e && n < 4) { a[n++] = (uint32_t)strtoul(e, NULL, 0); e = strchr(e, ','); if (e) e++; }
    }
    if (hide == was) return;
    for (int i = 0; i < n; i++) if (a[i]) psx_mod_write_byte(a[i], hide ? 1u : 0u);
    was = hide;
}

/* C422 (Infrastructure #144, user probe 50 M2 end: 'the blue sedan crashes into a traffic car'; CHI_C422, runtime, default OFF
 * until tested; bits: 1 = the cutscene's world is cleared as Driver 2 clears it, 2 = the stream cars' engines sound).
 * Driver 2 (REDRIVER2 cutscene.c TriggerInGameCutsceneSystem): PingOutAllCivCarsAndCopCars (civ_ai.c: every CONTROL_TYPE_CIV_AI
 * car - driving, parked, any model, the released chase car SetConfusedCar made a civilian too - and every PURSUER_AI car),
 * InitCivCars, DestroyCivPedestrians; the cutscene's streams are InitPlayer'd into the player slots from CutsceneStreamIndex,
 * the slots the ended chase stream used (its car is overwritten: one witness car, never two); civ_ai.c PingInCivCar returns
 * 0 while gInGameCutsceneActive (no civilian pings in until ReleaseInGameCutscene). Ours before: #87's u2_ping_out_civs took
 * only civilian models 2-5 (parked police-model cars stayed), the ended chase car (C386's real car / the sim's record) stayed
 * where the chase left it beside the cutscene's own new copy of it (M2 end: 'chase hit: car 7' during the cutscene = the
 * player's stream car ran into it), and Driver 1's own road spawns (the cop-wanted / Nightmare paths of the C129 picker) went on.
 * Driver 1's pursuit cops (record state 4 / a cop slot) stay: a cop slot is Driver 1's own bookkeeping (no ping-out path of ours
 * frees it); none of them is spawned during the cutscene any more. PS1 path: the same record writes in guest code (integer). */
static int c422_on(int bit) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C422"); v = e && *e ? atoi(e) : 0; } return (v & bit) != 0; }
/* the C129 spawn picker (driver_chicago.c c129_spawn_pick_entry): 1 = no spawn this frame (PingInCivCar: gInGameCutsceneActive) */
int u2_c422_nospawn(void) {
    if (!u2_on() || !s_u2_guest || !c422_on(1)) return 0;
    u2_state_load();
    return s_u2_run && s_u2.magic == U2_MAGIC && !s_u2.over && s_u2.kp_state == 2;
}
static int c422_stream_car(int k) {
    for (int i = 0; i < KP_MAXS; i++) if (s_u2.kp_car[i] == k) return 1;
    return 0;
}
/* the record leaves as a ping-out (PingOutCar: a target bound to it is informed, the script re-requests it if still needed) */
static void c422_ping_out(int k, const char* why) {
    if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return;
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* q = u2_tgt(&s_u2, i);
        if (q[T_TYPE] == TGT_CAR && q[T_D6] == k) { q[T_FLAGS] &= ~TF_CAR_PINGED; q[T_D6] = -1; }
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C422 f%d car %d pinged out for the cutscene (%s, state %d, model %d)\n", (int)s_u2.frame, k, why,
                          psx_mod_read_byte(U2_REC(k - 1) + 1u), psx_mod_read_byte(U2_REC(k - 1) + 0x10u) & 7u);
    u2_rec_free(k);
}
static void c422_clear(void) {
    if (!c422_on(1)) return;
    /* the ended chase: its stream car is replaced by the cutscene's streams (D2: the same player slots) */
    /* (M2's end: the script's PlayCutscene comes while our chase state is still 1 - D2's PlayCutscene does CompleteAllActiveTargets
     * and the cutscene's InitPlayer takes the chase's player slots in every case; ours then counted 'chase hits' of the player's
     * stream car on the old chase car during the cutscene) */
    if (s_u2.kp_mid && s_u2.cs_state >= 1 && s_u2.cs_slot >= 1 && u2_rec_live(s_u2.cs_slot) && !c422_stream_car(s_u2.cs_slot)) {
        int k = s_u2.cs_slot;
        if (c386_on() && s_u2.c386_on == 1) s_u2.c386_on = 2;   /* (C386 drives it no more) */
        s_u2.cs_state = 3;
        s_u2.chase_target = -1;                               /* (Mission.ChaseTarget = NULL) */
        c422_ping_out(k, "the ended chase's car");
    }
    /* every other civilian (any model, parked too): CIV_AI */
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        if (!u2_rec_live(k) || c422_stream_car(k) || u2_is_lead(k) || c386_owns(k)) continue;
        uint32_t r = U2_REC(k - 1);
        uint8_t st = psx_mod_read_byte(r + 1u);
        if (st < 1 || st > 10 || st == 4 || psx_mod_read_byte(r + 5u)) continue;   /* (Driver 1's cops stay, see above) */
        int keep = 0;
        for (int i = 0; i < U2_MAX_TARGETS; i++) {
            int32_t* q = u2_tgt(&s_u2, i);
            if (q[T_TYPE] == TGT_CAR && q[T_D6] == k && q[T_D9] != 1 && q[T_D9] != 2) keep = 1;   /* lead / chase targets: their own cars */
        }
        if (!keep) c422_ping_out(k, "civilian");
    }
}
/* C423 bit 2 (#144, CHI_C423, default OFF): mc_snd.c SilenceThisCar while gInGameCutsceneActive - per mission / cutscene /
 * car slot (cutscene stream j = car 1 + j: CutsceneStreamIndex = NumReplayStreams = 1 after the mission's player stream) /
 * cutscene_timer (= kp_frame) a cutscene car makes no engine noise (DoDopplerSFX skips it); ported 1:1 (REDRIVER2 mc_snd.c). */
static int c423_on(int bit);
static int c423_silent(int car) {
    if (!c423_on(2)) return 0;
    int m = s_u2.mission, id = s_u2.kp_sub, t = s_u2.kp_frame;
    switch (m) {
    case 1: case 14: case 17: return id == 0 && car == 1;
    case 2: if (id != 1) return 0; if (car == 2 && t < 200) return 1; return car == 1 && t < 35;
    case 3: case 25: return id == 0 && car == 2;
    case 6: if (id == 0) return (unsigned)(car - 2) < 2u; return id == 1 && t < 253;
    case 7: case 19: case 21: case 28: case 30: case 31: return id == 0;
    case 10: return id == 0 && car == 3;
    case 16: return id == 0 && car != 1;
    case 18: if (id == 0 && car != 1) return 1; if (id == 1 && car > 2) return 1; return car == 1 && t >= 471;
    case 23: if (id != 0) return 0; if (t < 160) return 1; return car == 1 && t >= 416;
    case 27: if (id != 0) return 0; if ((unsigned)(car - 6) < 2u) return 1; return (unsigned)(car - 2) <= 1u && t >= 681;
    case 29: if (id == 0) return 1; return id == 1 && (unsigned)(car - 4) < 2u;
    case 33: return id == 1 && car != 1;
    case 38: return id == 0 && (unsigned)(car - 2) < 2u;
    case 39: return id == 0;
    }
    return 0;
}
/* C422 bit 2: Driver 2's DoDopplerSFX gives every CONTROL_TYPE_CUTSCENE car within 16384 of the camera its engine noise (idle
 * below speed 17, else the rev loop; pitch from its revs). Driver 1 plays engines on channels 6 / 7 for the two nearest
 * non-parked AI cars whose car +3 = 1 (FUN_8004CA5C: record state not 0 / 1, distance from the camera 0x8008A8F0, pitch from
 * +0x180 / +0x182); our stream cars were parked records (state 1, +3 = 0): silent. On: state 10 (Driver 1's handler empty,
 * physics on; C129 leaves them alone via u2_rec_lead) + engine flag while the cutscene plays; the record is freed at the end. */
static void c422_engines(void) {
    if (!c422_on(2) || s_u2.kp_state != 2) return;
    for (int i = 0; i < s_kp.n && i < KP_MAXS; i++) {
        int k = s_u2.kp_car[i];
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k) || !s_kp.tr[i] || s_kp.still[i] || psx_mod_read_byte(U2_CAR(k) + 0x12Eu) == 1u) continue;
        if (psx_mod_read_byte(U2_REC(k - 1) + 1u) != 10u) psx_mod_write_byte(U2_REC(k - 1) + 1u, 10u);
        uint8_t eng = c423_silent(1 + i) ? 0u : 1u;            /* C423 bit 2: mc_snd.c SilenceThisCar (car = stream + 1) */
        if (psx_mod_read_byte(U2_CAR(k) + 3u) != eng) psx_mod_write_byte(U2_CAR(k) + 3u, eng);
    }
}
/* C423 (#144, CHI_C423 bit 1, runtime, default OFF): mc_snd.c DoCutsceneSound's mission cues beyond #126's M5 sirens (u2_c388.c):
 * (M18 / M27's MissionSay cues: already #125's C396) force_siren[2..7] from 460 of M27's intro and force_siren[3] after 640 of M29's end cutscene (cutscene stream j =
 * car / player slot 1 + j, the u2_c388.c mapping) -> Driver 1's lit siren state 9 + car +0x12E on police-model stream cars.
 * cutscene_timer = DoCutsceneSound's own count (++ every SoundTasks while active = our kp_frame). Not ported: the forced idles
 * (force_idle: Driver 1's engine channel has no idle / rev split), M18's Start3DSoundVolPitch Tanner sound at 206, M27's
 * Start3DTrackingSound(GetMissionSound(24)) at 460, M29's GetMissionSound(26) at 180, M33's alarm env sound at 960. */
static int c423_on(int bit) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C423"); v = e && *e ? atoi(e) : 0; } return (v & bit) != 0; }
static void c396_say(int phrase);
static void c423_cut_sound(void) {
    if (!c423_on(1) || s_u2.kp_state != 2) return;
    int m = s_u2.mission, c = s_u2.kp_sub, t = s_u2.kp_frame;
    /* Start3DTrackingSound(SOUND_BANK_MISSION, GetMissionSound(24)) at 460 of M27's intro / (26) at 180 of M29's end, at car 2:
     * the same mission-bank sample through C396's queue (centred, full volume: an approximation of the 3D placement) */
    if (m == 27 && c == 0 && t == 460) c396_say(24);
    if (m == 29 && c == 1 && t == 180) c396_say(26);
    for (int j = 0; j < KP_MAXS && j < s_kp.n; j++) {
        int want = (m == 27 && c == 0 && t >= 460 && j >= 1 && j <= 6) || (m == 29 && c == 1 && t > 640 && j == 2);
        if (!(m == 27 && c == 0) && !(m == 29 && c == 1)) break;
        int k = s_u2.kp_car[j];
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) continue;
        uint32_t rec = U2_REC(k - 1), car = U2_CAR(k);
        if (psx_mod_read_byte(rec + 0x10u) != 1u || psx_mod_read_byte(rec + 5u)) continue;   /* CarHasSiren: the police model */
        want = want && t + 2 < s_u2.kp_len;
        if (want && psx_mod_read_byte(car + 0x12Eu) != 1u) {
            psx_mod_write_byte(rec + 1u, 9u); psx_mod_write_byte(car + 0x12Eu, 1u);
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C423 M%d cut %d frame %d: stream %d (car %d) siren on (DoCutsceneSound force_siren)\n", m, c, t, j, k);
        } else if (!want && psx_mod_read_byte(car + 0x12Eu) == 1u) { psx_mod_write_byte(rec + 1u, 1u); psx_mod_write_byte(car + 0x12Eu, 0u); }
    }
}
static int c422_owns(int k) { return c422_on(2) && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.kp_state == 2 && k >= 1 && c422_stream_car(k); }

/* TriggerInGameCutsceneSystem (state 2 from now) */
static void u2kp_start(void) {
    int32_t fc0 = s_u2.kp_fc0;
    if (!u2kp_build(s_u2.kp_sub, fc0)) {
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 cutscene %d: no data - skipped as #87 does\n", s_u2.kp_sub);
        s_u2.kp_state = 0; s_u2.cut_hold = 0;
        u2_cutscene_cars(s_u2.kp_sub);                        /* the skipped cutscene's state (phase 0) */
        return;
    }
    s_u2_cut_phase = 1; u2_cutscene_cars(s_u2.kp_sub); s_u2_cut_phase = 0;   /* CutsceneEvent + PingOutAllCivCarsAndCopCars */
    s_u2.kp_state = 2; s_u2.kp_frame = 0; s_u2.kp_len = s_kp.len; s_u2.kp_border = s_u2.kp_mid ? 28 : 0;
    s_u2.kp_save[0] = psx_mod_read_byte(KP_MODE); s_u2.kp_save[1] = psx_mod_read_byte(KP_TRACK);
    s_u2.kp_save[2] = (int32_t)psx_mod_read_word(KP_TARGET); s_u2.kp_save[3] = (int32_t)psx_mod_read_word(KP_FOLLOW);
    s_u2.kp_save[4] = (int32_t)psx_mod_read_word(KP_INCAR); s_u2.kp_save[5] = (int32_t)psx_mod_read_word(KP_SCRZ);
    s_u2.kp_save[6] = (int32_t)psx_mod_read_word(U2_OVERW);
    int foot = chi_c204_u2_foot();
    for (int k = 0; k < KP_MAXS; k++) s_u2.kp_car[k] = -1;
    c422_clear();                                             /* C422: PingOutAllCivCarsAndCopCars + the ended chase's car (CHI_C422 bit 1) */
    for (int k = 0; k < s_kp.n; k++) {
        if (s_kp.type[k] != 1) continue;                      /* pedestrian streams: not ported */
        if ((s_kp.flags[k] & 4) && !foot) {                   /* the player's car plays the & 4 stream (InitPlayer at its start) */
            s_u2.kp_car[k] = 0;
            if (s_u2.kp_mid && s_kp.tr[k]) { const int32_t* o = s_kp.tr[k]; u2_place_player_car(o[0], o[1], o[2], o[3]); }
            if (s_kp.tr[k]) s_u2.kp_k[k] = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu) - (int32_t)(((int64_t)s_kp.tr[k][1] * s_d2sf_scale) >> 16);
            continue;
        }
        int32_t t[16]; memset(t, 0, sizeof t);
        t[T_TYPE] = TGT_CAR; t[T_X] = s_kp.sx[k]; t[T_Z] = s_kp.sz[k]; t[T_D5] = s_kp.srot[k]; t[T_D7] = s_kp.model[k]; t[T_D8] = s_kp.pal[k]; t[T_D9] = 1;
        int32_t cx, cz;
        s_u2.kp_car[k] = u2_create_car(NULL, t, &cx, &cz);
        if (s_u2.kp_car[k] > 0 && s_kp.tr[k])               /* (u2_create_car's height: car 0's ground relation moved to the start) */
            s_u2.kp_k[k] = (int32_t)psx_mod_read_word(U2_CAR(s_u2.kp_car[k]) + 0x1Cu) - (int32_t)(((int64_t)s_kp.tr[k][1] * s_d2sf_scale) >> 16);
    }
    psx_mod_write_word(U2_OVERW, 1u);                         /* gStopPadReads */
    if (u2_test() && !s_u2.kp_mid && s_u2_guest) {           /* test aid: CHI_U2_CUTHOLD=f holds an intro at frame f from its start */
        const char* e = getenv("CHI_U2_CUTHOLD");             /* (the runner's first poke comes too late for a fast headless copy) */
        if (e && *e) psx_mod_write_word(s_u2_guest + 0xACu, (uint32_t)(atoi(e) + 1));
    }
    if (u2_log()) {
        char b[96]; int m = 0;
        for (int k = 0; k < s_kp.n && m < 80; k++) m += snprintf(b + m, sizeof b - (size_t)m, " %d", (int)s_u2.kp_car[k]);
        fprintf(stdout, "driver.chicago: U2 f%d cutscene %d starts (%s, %d frames), stream cars%s\n", (int)s_u2.frame, s_u2.kp_sub,
                s_u2.kp_mid ? "mid-mission" : "intro", s_kp.len, b);
    }
}

static void u2kp_xa_release(void);
/* ReleaseInGameCutscene */
static void u2kp_release(void) {
    c620_request();                                           /* C620 (#198): cutscene.c ReleaseInGameCutscene + InitOverheadMap */
    for (int k = 0; k < KP_MAXS; k++)
        if (s_u2.kp_car[k] > 0 && u2_rec_live(s_u2.kp_car[k])) u2_rec_free(s_u2.kp_car[k]);
    s_u2_cut_phase = 2; u2_cutscene_cars(s_u2.kp_sub); s_u2_cut_phase = 0;   /* ping-out + the & 2 cars stay */
    psx_mod_write_byte(KP_MODE, (uint8_t)s_u2.kp_save[0]); psx_mod_write_byte(KP_TRACK, (uint8_t)s_u2.kp_save[1]);
    psx_mod_write_word(KP_TARGET, (uint32_t)s_u2.kp_save[2]); psx_mod_write_word(KP_FOLLOW, (uint32_t)s_u2.kp_save[3]);
    psx_mod_write_word(KP_INCAR, (uint32_t)s_u2.kp_save[4]); psx_mod_write_word(KP_SCRZ, 256u);
    psx_mod_write_word(KP_YAW, 0u);                           /* MainPlayer.cameraAngle = 0, cameraDist = 1000 (x 1.32) */
    psx_mod_write_word(KP_CURD, 1320u);
    if (c401_cam_on() && chi_c204_u2_foot()) chi_c204_u2_foot_cam();   /* C401 (#131): Driver 2's pedestrian camera (850 / 220) */
    if (!s_u2.over) psx_mod_write_word(U2_OVERW, (uint32_t)s_u2.kp_save[6]);
    u2kp_code(0); u2kp_hud(0);
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d cutscene %d released (player D2 %d, %d) dir %d\n", (int)s_u2.frame, s_u2.kp_sub,
                          (int)u2_to_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), 0), (int)u2_to_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x20u), 1),
                          (int)(psx_mod_read_word(U2_CAR0 + 0xF8u) & 4095u));
    s_u2.kp_state = 0; s_u2.kp_border = 0; s_u2.cut_hold = 0; s_u2.kp_mid = 0;
    u2kp_xa_release();                                        /* xa_timeout: the speech runs on up to 120 frames */
}

static void u2kp_xa_request(int sub);                    /* (the speech section below) */
/* PlayCutscene (the core's note, inside u2_frame): 1 = played (the threads stop: cut_hold) */
static int u2kp_trigger(int sub) {
    if (!u2_cutplay_on() || s_u2.over || sub < 0 || sub > 14 || s_u2.kp_state) return 0;
    if (!u2_chase_assets(s_u2.mission)) return 0;
    int nst = 0, event = 0, maxlen = 0;
    if (!u2_cut_sub(sub, &nst, &event, &maxlen) || maxlen <= 0) return 0;
    s_u2.cut_hold = 1; s_u2.kp_sub = sub; s_u2.kp_fc0 = (int32_t)psx_mod_read_word(U2_FRAME);
    s_u2.kp_mid = s_u2.frame > 3;                             /* CameraCnt < 3: at once; later: gCutsceneAtEnd + the 27-frame delay */
    if (s_u2.kp_mid) { s_u2.kp_state = 1; s_u2.kp_delay = 1; s_u2.kp_border = 0; }
    else u2kp_start();
    u2kp_xa_request(sub);                                     /* MRCommand PlayCutscene: RequestXA */
    return 1;
}

/* one game frame (GlobalTimeStep entry, instead of the mission frame while state != 0): HandleInGameCutscene */
static void u2kp_frame(void) {
    if (s_u2.kp_state == 1) {                                 /* gInGameCutsceneDelay */
        s_u2.kp_border = s_u2.kp_delay;
        if (++s_u2.kp_delay > 27) {
            s_u2.kp_fc0 = (int32_t)psx_mod_read_word(U2_FRAME); u2kp_start(); s_u2.kp_border = 28;
            if (c453_on() && c453_frame(1)) s_u2.kp_border = 120;   /* C453 (#155): the player's car set down far away -> reload at once */
            /* C357 (#121, CHI_C357_CAMIDX bit 2): HandleInGameCutscene triggers the delayed cutscene and counts its frame 1 in the
             * same call (CutsceneFrameCnt++ right after TriggerInGameCutscene): ours counted it one call later */
            if ((c357_camidx() & 2) && s_u2.kp_state == 2) { s_u2.kp_frame = 1; u2kp_status(); }
        }
        u2kp_hud(1);
        return;
    }
    if (s_u2.kp_state != 2) return;
    if (!u2kp_build(s_u2.kp_sub, s_u2.kp_fc0)) { u2kp_release(); return; }   /* (rewound into a cutscene: rebuilt; data gone: end) */
    /* test aid (CHI_U2_TEST): status +0xAC = frame + 1: hold the cutscene at that frame (runner screenshots; 0 = none).
     * #135 C350: a held frame keeps its bar height too (before, the last 28 frames' shrink ran on while held -> 0) */
    int hold = u2_test() && (int32_t)psx_mod_read_word(s_u2_guest + 0xACu) == s_u2.kp_frame + 1;
    {   /* C453 (#155, CHI_C453): a jump reloaded the world -> the first frame waits behind full black bars until it is in */
        int h453 = c453_cut_hold();
        if (h453 > 0) { hold = 1; s_u2.kp_border = 120; }
        else if (h453 < 0) s_u2.kp_border = 28;
    }
    if (!hold) {
        if (s_u2.kp_frame < 2 && !s_u2.kp_mid) s_u2.kp_border = 28;
        if (s_u2.kp_len - 28 < s_u2.kp_frame) { if (s_u2.kp_border > 0) s_u2.kp_border--; }
        else if (s_u2.kp_border < 28) s_u2.kp_border++;
    }
    if (!hold) s_u2.kp_frame++;
    if (u2kp_diag() && (s_u2.kp_frame < 3 || s_u2.kp_frame + 32 > s_u2.kp_len))   /* #114 C350 test aid: the bar heights */
        fprintf(stdout, "driver.chicago: U2 C350 bars frame %d of %d: %d\n", (int)s_u2.kp_frame, (int)s_u2.kp_len, (int)s_u2.kp_border);
    if (s_u2.kp_frame >= s_u2.kp_len) { u2kp_release(); return; }
    u2kp_code(1); u2kp_hud(1);
    psx_mod_write_word(U2_OVERW, 1u);
    for (int k = 0; k < s_kp.n; k++) { u2kp_keep(s_u2.kp_car[k]); u2kp_pose(k, s_u2.kp_frame - c357_carshift(), 1); }
    c423_cut_sound();                                         /* C423: DoCutsceneSound's mission cues (CHI_C423 bit 1) */
    c435_frame(s_u2.kp_frame - c357_carshift());             /* C435: the NPC streams' smashable strikes */
    c422_engines();                                           /* C422 bit 2: the stream cars' engines (DoDopplerSFX) */
    if (u2kp_diag() && (s_u2.kp_frame % 30) == 1) {          /* #144 C422 test aid: the cars of the cutscene's world */
        char b[400]; int m = 0, nl = 0;
        int32_t cx = (int32_t)psx_mod_read_word(KP_POS), cz = (int32_t)psx_mod_read_word(KP_POS + 8u);
        for (int k = 1; k <= U2_NTRAFFIC && m < 360; k++) {
            if (!u2_rec_live(k)) continue;
            uint32_t c = U2_CAR(k); nl++;
            int64_t dx = (int32_t)psx_mod_read_word(c + 0x18u) - cx, dz = (int32_t)psx_mod_read_word(c + 0x20u) - cz;
            m += snprintf(b + m, sizeof b - (size_t)m, " %d:%s%d/%d/%d", k, c422_stream_car(k) ? "S" : "", psx_mod_read_byte(U2_REC(k - 1) + 1u),
                          psx_mod_read_byte(c + 3u), (int)kp_isqrt(dx * dx + dz * dz));
        }
        fprintf(stdout, "driver.chicago: U2 C422 cut f%d: %d live records (k:[S]state/engine/dist from camera)%s\n", (int)s_u2.kp_frame, nl, b);
    }
    /* C357 (#121, CHI_C357_CAMIDX, default OFF; bit 1 intros, bit 2 mid / end cutscenes): Driver 2's frame index (c357_shift).
     * TriggerInGameCutsceneSystem sets CutsceneCameraOffset = CameraCnt + 1 and CutsceneCameraChange(CameraCnt) runs before
     * StepSim, so cutscene frame n (CutsceneFrameCnt after HandleInGameCutscene) shows record n - 2 (REDRIVER2 trace: every
     * shot change one frame after ours). The stream cars too: Driver 2's cut frame n shows the cars after n - 1 steps (InitPlayer
     * at the trigger frame; REDRIVER2 F lines = sim step n - 1), ours showed step n: both one frame back with the switch */
    u2kp_camera(s_u2.kp_frame - 1 - c357_shift());
}
static void u2kp_post(void) {                               /* after Driver 1's physics: positions / yaw again */
    if (!u2_cutplay_on() || s_u2.kp_state != 2 || !s_kp.ok) return;
    for (int k = 0; k < s_kp.n; k++) u2kp_pose(k, s_u2.kp_frame - c357_carshift(), 0);
}
/* C350 (#135, CHI_C350_XD): with Extra draw distance / Nightmare Driver 1 draws into the big primitive buffers in the GPU-DMA
 * aperture (KUSEG 0x00F00000.., driver_gameplay.c dp_big_prim_buffers): the KSEG0 map below took only < 0x00200000, so
 * the prim pointer stayed 0x00Fxxxxx and the bars were never written (user probe 50: "no black bars"; C315 #98 fixed the
 * same for u2_print). On: < 0x01000000 + the buffer size in use (0x50000 / 0x1E000). C371's ProxyBar: CHI_C371_XD (u2_c371.c). */
static int c350_xd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C350_XD"); v = !(e && *e == '0'); } return v; }   /* default ON since #135's window 13.11. (=0 off) */
/* DrawInGameCutscene: the black borders (TILE 0x60, front OT slot of the HUD hook = over the world and Driver 1's HUD) */
static void u2kp_draw(void) {
    if (!u2_cutplay_on() || !s_u2.kp_state || s_u2.kp_border <= 0) return;
    uint32_t kmax = c350_xd_on() ? 0x01000000u : 0x00200000u;
#define KP_K0(a) ((a) && (a) < kmax ? (a) | 0x80000000u : (a))   /* (Driver 1 keeps these as KUSEG, see u2_print) */
    uint32_t db = KP_K0(psx_mod_read_word(0x80097530u));
    if (!db || (db >> 24) != 0x80u) return;
    uint32_t prim_raw = psx_mod_read_word(db);
    uint32_t prim = KP_K0(prim_raw), ot = KP_K0(psx_mod_read_word(db + 4u)), start = KP_K0(psx_mod_read_word(db + 8u));
    if ((prim >> 24) != 0x80u || (ot >> 24) != 0x80u) return;
    uint32_t pbsz = c350_xd_on() && dp_big_prim_buffers_active() ? 0x50000u : 0x1E000u;
    if (start && prim + 64u > start + pbsz - 0x400u) return;
    int h = s_u2.kp_border;
    {   static unsigned n; if (u2kp_diag() && (n++ % 120u) == 0u)
            fprintf(stdout, "driver.chicago: U2 cutscene bars %d: db %08x prim %08x ot %08x start %08x\n", h, (unsigned)db, (unsigned)prim, (unsigned)ot, (unsigned)start); }
    for (int i = 0; i < 2; i++) {
        uint32_t y = i ? (uint32_t)(240 - h) : 0u;
        static int dbg = -1; if (dbg < 0) { const char* e = getenv("CHI_U2_CUTBARDBG"); dbg = e && *e ? atoi(e) : 0; }
        if (dbg == 1) y += 80u;                               /* test aid: red bars (1 = mid screen, 2 = in place) */
        psx_mod_write_word(prim + 4u, dbg ? 0x600000FFu : 0x60010101u);   /* TILE, black (1, 1, 1: an all-zero colour word was not drawn) */
        psx_mod_write_word(prim + 8u, y << 16);
        psx_mod_write_word(prim + 12u, (uint32_t)h << 16 | 512u);
        uint32_t o = psx_mod_read_word(ot);
        psx_mod_write_word(prim, 0x03000000u | (o & 0xFFFFFFu));
        psx_mod_write_word(ot, (o & 0xFF000000u) | (prim & 0xFFFFFFu));
        prim += 16u;
    }
    psx_mod_write_word(db, (prim_raw & 0xFF000000u) | (prim & 0x00FFFFFFu));
}
/* C431 (Infrastructure #144, user probe 52: 'the very first frames of every mission start show a random view'; CHI_C431,
 * runtime, default OFF until tested). Driver 2 (REDRIVER2): main.c GameInit -> loadview.c SetupFadePolys for GAME_MISSION
 * (fadeVal 255, bWantFade, gStopPadReads 1); the display stays masked until FrameCnt == 5 (main.c: SetDispMask(1)); from
 * CameraCnt 1 loadview.c DisplayMissionTitle (RenderGame2, every drawn frame, before DrawInGameCutscene) counts fadeVal -= 6
 * and DrawFadePoly lays a subtractive (tpage abr 2) POLY_G4 of fadeVal over the screen, with gMissionTitle (mission.c LoadMission:
 * MissionName[] of the story mission) PrintStringCentred at y 120 in (124, 108, 40) while it fades: ~43 frames from black,
 * title on top. Ours before: no fade, no title; the first drawn frames showed Driver 1's level-start camera (car 0's follow
 * camera at the header start) before the intro's first camera record was applied (Driver 1 draws before it steps).
 * On: black until D2's frame 5 and until a playing intro has applied its camera (kp_frame >= 2), then the subtractive fade
 * from 255 - 6 x 5 with the title. Not ported: the pad lock during the fade (gStopPadReads; our intros lock the pad anyway).
 * Host-only (M8): two prims in the HUD hook (the PS1 path = D2's own DrawFadePoly in the guest HUD code). */
static int c431_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C431"); v = e && *e == '1'; } return v; }
static const char* u2_mission_name(int n);
static int u2_text_width(const char* s);
static void u2_print(const char* s, int x, int y, uint8_t r, uint8_t g, uint8_t b);
static int32_t s_c431_drawn_f = -1;                         /* the game frame of the last fade / black draw (C431 vblank blank) */
static void c431_draw(void) {
    static int32_t ready_f = -1, last_f = 0x7FFFFFFF;
    if (!c431_on() || s_u2.mission < 1 || s_u2.mission > 40) return;
    int32_t f = (int32_t)psx_mod_read_word(U2_FRAME);          /* Driver 1's game frame since the level start = D2's CameraCnt (runs
                                                                * through the intro, unlike the mission core's frame) */
    if (f < last_f) ready_f = -1;                              /* a (re)start of the mission */
    last_f = f;
    if (ready_f < 0 && f >= 5 && !(s_u2.kp_state == 2 && !s_u2.kp_mid && s_u2.kp_frame < 2)) ready_f = f;
    int32_t fv = ready_f < 0 ? 256 : 255 - 6 * (5 + f - ready_f);
    s_c431_drawn_f = f;
    if (fv < 0) return;
    uint32_t kmax = 0x01000000u;
#define C431_K0(a) ((a) && (a) < kmax ? (a) | 0x80000000u : (a))
    uint32_t db = C431_K0(psx_mod_read_word(0x80097530u));
    if (!db || (db >> 24) != 0x80u) return;
    if (fv < 256) {                                           /* the title (on top: added before the fade, OT heads draw first) */
        const char* t = u2_mission_name(s_u2.mission);
        if (t) u2_print(t, (512 - u2_text_width(t)) / 2, 120, 124, 108, 40);
    }
    uint32_t prim_raw = psx_mod_read_word(db);
    uint32_t prim = C431_K0(prim_raw), ot = C431_K0(psx_mod_read_word(db + 4u)), start = C431_K0(psx_mod_read_word(db + 8u));
    if ((prim >> 24) != 0x80u || (ot >> 24) != 0x80u) return;
    uint32_t pbsz = dp_big_prim_buffers_active() ? 0x50000u : 0x1E000u;
    if (start && prim + 64u > start + pbsz - 0x400u) return;
    uint32_t o = psx_mod_read_word(ot);
    /* TILE 512 x 240: opaque black (1, 1, 1) while hidden, else semi-transparent subtract (abr 2) of fadeVal */
    psx_mod_write_word(prim + 4u, fv >= 256 ? 0x60010101u : 0x62000000u | (uint32_t)fv << 16 | (uint32_t)fv << 8 | (uint32_t)fv);
    psx_mod_write_word(prim + 8u, 0u);
    psx_mod_write_word(prim + 12u, 240u << 16 | 512u);
    psx_mod_write_word(prim, 0x03000000u | (o & 0xFFFFFFu));
    uint32_t tile = prim; prim += 16u;
    /* DR_MODE before it (drawn first: at the OT head): abr 2, dither, drawing to the display area allowed */
    uint16_t tp = psx_mod_read_half(0x80097694u);
    psx_mod_write_word(prim + 4u, 0xE1000000u | (uint32_t)(tp & 0x1Fu) | (2u << 5) | 0x600u);
    psx_mod_write_word(prim, 0x01000000u | (tile & 0xFFFFFFu));
    psx_mod_write_word(ot, (o & 0xFF000000u) | (prim & 0xFFFFFFu));
    prim += 8u;
    psx_mod_write_word(db, (prim_raw & 0xFF000000u) | (prim & 0x00FFFFFFu));
#undef C431_K0
}
#include "gpu.h"
/* C431: Driver 2 keeps the display masked until FrameCnt 5 (SetDispMask(1)); Driver 1 shows its game display area for ~3 vblanks
 * before the level's first frame is drawn into it (stale VRAM: texture pages = noise; runner dumps f000 / f001). While the
 * mission's level has drawn no C431 frame yet, the displayed area is written black (VRAM + the renderer's mirror, vram_put). */
static void c431_vblank(void) {
    static int32_t last_g = 0x7FFFFFFF; static int armed, done_x = -1, done_y = -1;
    if (!c431_on() || !s_u2_run || s_u2.magic != U2_MAGIC || s_u2.mission < 1 || s_u2.mission > 40) { armed = 0; return; }
    int32_t g = (int32_t)psx_mod_read_word(U2_FRAME);
    if (g < last_g) { armed = 1; s_c431_drawn_f = -1; done_x = done_y = -1; }   /* a new level start */
    last_g = g;
    if (!armed || g > 3) { armed = 0; return; }
    /* (every vblank to game frame 3: Driver 1 double-buffers, the buffer shown first is not the one drawn first; the game display
     * only - the loading screen is the 480-line interlaced one and stays) */
    GpuDisplayInfo di; gpu_get_display_info(&di);
    if (di.width == 0 || di.height == 0 || di.width > 640 || di.height > 256 || di.display_x + di.width > 1024 || di.display_y + di.height > 512) return;
    static uint16_t black[640 * 2];
    (void)done_x; (void)done_y;
    for (uint32_t y = 0; y < di.height; y += 2) vram_put((int)di.display_x, (int)(di.display_y + y), (int)di.width, (int)(di.height - y < 2 ? 1 : 2), black);
    done_x = (int)di.display_x; done_y = (int)di.display_y;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C431 game frame %d: display area (%u, %u) %ux%u blanked before the first drawn frame\n", (int)g,
                          (unsigned)di.display_x, (unsigned)di.display_y, (unsigned)di.width, (unsigned)di.height);
}
/* C431 test aid (CHI_U2_TEST + CHI_C431_DUMP=dir): every displayed vblank from the mission's level start until D2 frame 60 is
 * written as dir/c431_<vblank>_f<frame>.rgb (u32 width, height, then RGB888 of the display area): the frame-by-frame proof of
 * what the player sees first (the runner's screenshots cannot step frames). */
static void c431_dump_vblank(void) {
    static const char* dir = (const char*)1; static int n;
    if (dir == (const char*)1) { dir = u2_test() ? getenv("CHI_C431_DUMP") : NULL; if (dir && !*dir) dir = NULL; }
    if (!dir || n >= 400 || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    /* + CHI_C144_CUTDUMP="sub,f0,f1,step": the played cutscene sub's displayed frames f0..f1 every step (one file per cut frame; sub 99 = any mid-mission / end cutscene, #155) */
    static int cs = -2, c0, c1, cstep, clast = -1;
    if (cs == -2) { const char* e = getenv("CHI_C144_CUTDUMP"); cs = -1; if (e && sscanf(e, "%d,%d,%d,%d", &cs, &c0, &c1, &cstep) != 4) cs = -1; if (cstep < 1) cstep = 1; }
    int kf = s_u2.kp_state == 2 ? s_u2.kp_frame : s_u2.kp_state == 1 ? s_u2.kp_delay - 30 : -9999;   /* (the delay's frames: -29..-3) */
    int cut = cs >= 0 && s_u2.kp_state && (s_u2.kp_sub == cs || (cs == 99 && s_u2.kp_mid)) && kf >= c0 && kf <= c1 && (kf - c0) % cstep == 0 && kf != clast;
    int32_t gfr = (int32_t)psx_mod_read_word(U2_FRAME);
    /* + CHI_C144_ENDDUMP=step: once the mission is over (complete / failed) every step-th vblank, 16 files at most (the end
     * sequence: message, delay, Driver 1's end); CHI_C144_NOSTART=1: no level-start window */
    static int estep = -1, en = 0, ns = -1; static uint32_t elast;
    if (estep < 0) { const char* e = getenv("CHI_C144_ENDDUMP"); estep = e && *e ? atoi(e) : 0; const char* q = getenv("CHI_C144_NOSTART"); ns = q && *q == '1'; }
    uint32_t vbn = psx_mod_read_word(0x80095250u);
    int endd = estep > 0 && s_u2.over && en < 16 && vbn - elast >= (uint32_t)estep;
    if (!s_u2.over) en = 0;
    if (endd) { elast = vbn; en++; cut = 0; }
    if (((gfr > 90 || ns) && !cut) && !endd) return;
    if (cut) clast = kf;
    GpuDisplayInfo di; gpu_get_display_info(&di);
    if (di.width == 0 || di.height == 0 || di.width > 1024 || di.height > 512) return;
    /* the level-start frames: while D2's frame is 0 (the loading screen too) only the last 16 vblanks are kept in memory, written
     * once the mission's frame 1 runs (the loading screen's hundreds of vblanks are not the proof) */
    static uint8_t* ring[16]; static uint32_t ringv[16], ringw[16], ringh[16]; static int ringn, flushed;
    uint32_t vb = psx_mod_read_word(0x80095250u);
    size_t sz = (size_t)di.width * di.height * 3u;
    uint8_t* img = (uint8_t*)malloc(sz);
    if (!img) return;
    for (uint32_t y = 0; y < di.height; y++)
        for (uint32_t x = 0; x < di.width; x++) { uint32_t a = gpu_display_pixel_argb(&di, x, y); uint8_t* q = img + 3u * (y * di.width + x); q[0] = (uint8_t)(a >> 16); q[1] = (uint8_t)(a >> 8); q[2] = (uint8_t)a; }
    if (!cut && !endd && gfr == 0) {
        int i = ringn++ % 16; free(ring[i]); ring[i] = img; ringv[i] = vb; ringw[i] = di.width; ringh[i] = di.height;
        flushed = 0; return;
    }
    char path[600];
    if (!cut && !endd && !flushed) {                                    /* the 16 vblanks before frame 1 */
        flushed = 1;
        for (int j = ringn > 16 ? ringn - 16 : 0; j < ringn; j++) {
            int i = j % 16; if (!ring[i]) continue;
            snprintf(path, sizeof path, "%s/c431_%06u_f000.rgb", dir, (unsigned)ringv[i]);
            FILE* f0 = fopen(path, "wb");
            if (f0) { uint32_t h0[2] = { ringw[i], ringh[i] }; fwrite(h0, 4, 2, f0); fwrite(ring[i], 1, (size_t)ringw[i] * ringh[i] * 3u, f0); fclose(f0); n++; }
            free(ring[i]); ring[i] = NULL;
        }
        ringn = 0;
    }
    if (cut) snprintf(path, sizeof path, "%s/cut%d_%06u_k%+05d.rgb", dir, cs == 99 ? (int)s_u2.kp_sub : cs, (unsigned)vb, kf);
    else if (endd) snprintf(path, sizeof path, "%s/end_%06u_%s.rgb", dir, (unsigned)vb, s_u2.over == U2_OVER_COMPLETE ? "complete" : "failed");
    else snprintf(path, sizeof path, "%s/c431_%06u_f%03d.rgb", dir, (unsigned)vb, (int)gfr);
    FILE* fo = fopen(path, "wb");
    if (fo) { uint32_t hd[2] = { di.width, di.height }; fwrite(hd, 4, 2, fo); fwrite(img, 1, sz, fo); fclose(fo); n++; }
    free(img);
}
/* ---- the cutscene speech (REDRIVER2 mc_snd.c xa_data / RequestXA / HandleRequestedXA, xaplay.c PlayXA / StopXA) -----------
 * Driver 2: MRCommand PlayCutscene -> RequestXA: the xa_data entry of (mission, gInGameCutsceneID) = XA\XABNK0<bank+1>.XA
 * channel `track` after `delay` game frames (HandleRequestedXA each frame), streamed from the disc into the SPU's CD input
 * (SsSetSerialVol (10000 + gMasterVolume) / 79 ~ full); it runs on past the cutscene until xa_timeout (120 frames after
 * ReleaseInGameCutscene) -> StopXA. Ours (CHI_U2_CUTXA, runtime, default ON inside CHI_U2_CUTPLAY; =0 off): the channel's
 * ADPCM sound groups come from the package (assets u2_xa_<m>_<cut>.bin, devtools/u2/xaspeech.py from the player's D2
 * disc; package switch CHI_U2_XA=1), decoded here as the runtime's cdrom.c decodes XA (4-bit stereo 37800 Hz), resampled
 * to 44100 and pushed into the runtime's SPU CD input ring (spu_cd_audio_push) one vblank's worth at a time while the game
 * runs (paused game = no push); the SPU's CD input must be on (SPUCNT bit 0, CD volume 0x1F801DB0 / B2): switched on while
 * the speech plays if Driver 1 has it off, restored after. Not pushed while the CD itself streams XA (Driver 1 music).
 * Host-only (M8): the PS1 path is Driver 2's own (CdlSetfilter + CdlReadS on the D2 disc's XA file). */
uint32_t spu_read(uint32_t addr);
void spu_write(uint32_t addr, uint32_t value);
void spu_cd_audio_push(const int16_t* stereo, int frames);
int cdrom_xa_stream_active(void);
static int u2kp_xa_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CUTXA"); v = !(e && *e == '0'); } return v; }
static struct {
    uint8_t* buf; long n;
    int state;                     /* 0 none, 1 waiting (delay), 2 playing, 3 after the cutscene (xa_timeout) */
    int32_t delay, timeout, sector, nsec, pos, frames;   /* pos = 44100 Hz output frames done; frames = decoded in cur */
    int32_t hist[4], last_fc, idle, rate;
    int16_t pcm[2016 * 2];
    int32_t pcm_base;              /* source frame index of pcm[0] */
    int restore; uint32_t cnt0, vl0, vr0;
    uint32_t vb_acc;
} s_xa;
static void u2kp_xa_stop(const char* why) {
    if (s_xa.state && u2_log()) fprintf(stdout, "driver.chicago: U2 cutscene speech stops (%s)\n", why);
    if (s_xa.restore) { spu_write(0x1F801DB0u, s_xa.vl0); spu_write(0x1F801DB2u, s_xa.vr0); spu_write(0x1F801DAAu, s_xa.cnt0); s_xa.restore = 0; }
    free(s_xa.buf); s_xa.buf = NULL; s_xa.state = 0;
}
/* RequestXA (at PlayCutscene) */
static void u2kp_xa_request(int sub) {
    u2kp_xa_stop("new request");
    if (!u2kp_xa_on()) return;
    char nm[32]; snprintf(nm, sizeof nm, "u2_xa_%d_%d.bin", (int)s_u2.mission, sub);
    long n = 0; uint8_t* b = u2_file(nm, &n);
    if (!b || n < 24 || memcmp(b, "U2XA", 4) != 0 || u2w_le32(b + 8) != 2 || (u2w_le32(b + 4) != 37800 && u2w_le32(b + 4) != 18900)
        || 24 + 2304L * u2w_le32(b + 12) > n) { free(b); return; }
    memset(&s_xa, 0, sizeof s_xa);
    s_xa.buf = b; s_xa.n = n; s_xa.rate = u2w_le32(b + 4); s_xa.nsec = u2w_le32(b + 12); s_xa.delay = u2w_le32(b + 16);
    s_xa.state = 1; s_xa.last_fc = (int32_t)psx_mod_read_word(U2_FRAME); s_xa.pcm_base = 0; s_xa.frames = 0; s_xa.sector = 0;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 cutscene %d speech: %s (%d sectors, %.1f s) after %d frames\n", sub, nm,
                          (int)s_xa.nsec, s_xa.nsec * 2016.0 / s_xa.rate, (int)s_xa.delay);
}
/* the next sector's 2016 stereo frames (cdrom.c xa_decode_sector_4bit_stereo) */
static int u2kp_xa_decode(void) {
    static const int k0[5] = { 0, 60, 115, 98, 122 }, k1[5] = { 0, 0, -52, -55, -60 };
    if (s_xa.sector >= s_xa.nsec) return 0;
    const uint8_t* d = s_xa.buf + 24 + 2304L * s_xa.sector++;
    int pair = 0;
    for (int g = 0; g < 18; g++) {
        const uint8_t* grp = d + g * 128;
        for (int blk = 0; blk < 4; blk++) {
            uint8_t hl = grp[4 + blk * 2], hr = grp[5 + blk * 2];
            int sl = 12 - (hl & 15), sr = 12 - (hr & 15), fl = (hl >> 4) & 3, fr = (hr >> 4) & 3;
            if (sl < 0) sl = 0;
            if (sr < 0) sr = 0;
            for (int i = 0; i < 28; i++) {
                uint8_t bb = grp[16 + blk + i * 4];
                int32_t nl = bb & 15, nr = bb >> 4;
                if (nl >= 8) nl -= 16;
                if (nr >= 8) nr -= 16;
                int32_t a = (nl << sl) + ((k0[fl] * s_xa.hist[0] + k1[fl] * s_xa.hist[1] + 32) >> 6);
                int32_t c = (nr << sr) + ((k0[fr] * s_xa.hist[2] + k1[fr] * s_xa.hist[3] + 32) >> 6);
                a = a < -32768 ? -32768 : a > 32767 ? 32767 : a; c = c < -32768 ? -32768 : c > 32767 ? 32767 : c;
                s_xa.hist[1] = s_xa.hist[0]; s_xa.hist[0] = a; s_xa.hist[3] = s_xa.hist[2]; s_xa.hist[2] = c;
                s_xa.pcm[pair * 2] = (int16_t)a; s_xa.pcm[pair * 2 + 1] = (int16_t)c; pair++;
            }
        }
    }
    s_xa.pcm_base += s_xa.frames; s_xa.frames = pair;
    return pair;
}
static void u2kp_xa_release(void) { if (s_xa.state == 2) { s_xa.state = 3; s_xa.timeout = 120; } }
/* every vblank (u2_mainmenu_vblank): HandleRequestedXA's delay in game frames, then one vblank of 44100 Hz output */
static void u2kp_xa_vblank(void) {
    if (!s_xa.state) return;
    if (!s_u2_run || s_u2.magic != U2_MAGIC) { u2kp_xa_stop("no mission"); return; }
    int32_t fc = (int32_t)psx_mod_read_word(U2_FRAME), dfc = fc - s_xa.last_fc;
    s_xa.last_fc = fc;
    if (dfc < 0 || dfc > 60) { u2kp_xa_stop("game frames jumped (rewind / load)"); return; }
    s_xa.idle = dfc ? 0 : s_xa.idle + 1;
    if (s_xa.state == 1) {
        s_xa.delay -= dfc;
        if (s_xa.delay > 0) return;
        if (cdrom_xa_stream_active()) { u2kp_xa_stop("the CD streams XA itself"); return; }
        uint32_t cnt = spu_read(0x1F801DAAu), vl = spu_read(0x1F801DB0u), vr = spu_read(0x1F801DB2u);
        if (!(cnt & 1u) || !vl || !vr) {                     /* the SPU's CD input on (SsSetSerialVol ~ full) */
            s_xa.restore = 1; s_xa.cnt0 = cnt; s_xa.vl0 = vl; s_xa.vr0 = vr;
            spu_write(0x1F801DB0u, 0x7800u); spu_write(0x1F801DB2u, 0x7800u); spu_write(0x1F801DAAu, cnt | 1u);
        }
        s_xa.state = 2;
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 cutscene speech plays (SPUCNT %04x, CD volume %04x / %04x%s)\n", (unsigned)cnt,
                              (unsigned)vl, (unsigned)vr, s_xa.restore ? " -> on" : "");
    }
    if (s_xa.state == 3 && (s_xa.timeout -= dfc) <= 0) { u2kp_xa_stop("xa_timeout after the cutscene"); return; }
    if (s_xa.idle > 3) return;                                 /* paused game: no audio */
    s_xa.vb_acc += 44100u * 1001u;                            /* NTSC vblank 59.94 Hz: 735.7 frames each */
    int out = (int)(s_xa.vb_acc / 60000u); s_xa.vb_acc %= 60000u;
    int16_t o[800 * 2];
    if (out > 800) out = 800;
    int k = 0;
    for (; k < out; k++) {
        int64_t sp = (int64_t)(s_xa.pos + k) * s_xa.rate;       /* source position x 44100 */
        int32_t si = (int32_t)(sp / 44100), fr = (int32_t)(sp % 44100);
        while (si >= s_xa.pcm_base + s_xa.frames) { if (!u2kp_xa_decode()) break; }
        if (si >= s_xa.pcm_base + s_xa.frames || si < s_xa.pcm_base) break;
        const int16_t* a = s_xa.pcm + 2 * (si - s_xa.pcm_base);
        const int16_t* b = si + 1 - s_xa.pcm_base < s_xa.frames ? a + 2 : a;
        o[2 * k] = (int16_t)(a[0] + (int32_t)((int64_t)(b[0] - a[0]) * fr / 44100));
        o[2 * k + 1] = (int16_t)(a[1] + (int32_t)((int64_t)(b[1] - a[1]) * fr / 44100));
    }
    if (k > 0) spu_cd_audio_push(o, k);
    s_xa.pos += k;
    if (k < out) u2kp_xa_stop("the channel ended");
}
/* the level start: nothing of an earlier cutscene stays patched */
static void u2kp_reset(void) { u2kp_code(0); u2kp_hud(0); }
