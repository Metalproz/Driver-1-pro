/* C791 (Infrastructure #310, 04.12.; user: 'Car bomb: when parking the car and then getting out of the area (to the last
 * checkpoint) there is supposed to be an animation with bomb explosions; that's missing'). #included by u2_plugin.c after
 * u2_c617.c (uses s_u2, u2e2_bang / s_u2e2_fx_t of u2_events2.c, c6s_play of u2_c617.c, u2kp_code / KP_* of u2_cutplay.c).
 *
 * Driver 2 (REDRIVER2):
 *  - mission.c SetMissionComplete, GAME_MISSION: Mission.timer[0].flags & TIMER_FLAG_BOMB_COUNTDOWN (LoadMission: header
 *    MISSIONTIMER_FLAG_BOMB_COUNTDOWN 0x2000 = only M23 'Car bomb') -> flags |= TIMER_FLAG_BOMB_TRIGGERED (mdraw.c DrawTimer hides
 *    the timer), DetonatorTimer(), return: the mission is NOT complete when the player reaches the alley (T5).
 *  - event.c StepEvents: if (detonator.timer) DetonatorTimer() every frame; then cameraDelay (SetSpecialCamera(type, 0) is applied
 *    at the end of StepEvents: the same frame from inside StepEvents, the next frame from HandleMission).
 *  - event.c DetonatorTimer, gCurrentMissionNumber == 23:
 *      timer 0 (the call from SetMissionComplete): SetSpecialCamera(SPECIAL_CAMERA_SET, 0), timer = 70;
 *        SetSpecialCamera SET, Las Vegas M23: VegasCameraHack[6..8] = camera x -38801, angle 2681, z 273148 (the camera looks at
 *        the parked bomb car, T4), events.cameraEvent = 1 -> gStopPadReads; camera_position.vy / angle vx stay (camera.c InitCamera
 *        leaves the camera alone while cameraEvent is set);
 *      40: BombThePlayerToHellAndBack(gCarWithABerm) (bomberman.c: full damage + 3 bombs on the car, the next car slot becomes
 *        gBombTargetVehicle) and car_data[gCarWithABerm].st.n.linearVelocity[1] += 200000 (the car is thrown up);
 *        rememberCameraAngle = camera_angle;
 *      39..31: ScreenShake(timer - 30, &rememberCameraAngle): eventHaze = n x 4, angle vx = r.vx + Random2(0) % (eventHaze / 2)
 *        - eventHaze, vy = r.vy + Random2(0) % (eventHaze x 2) - eventHaze, eventHaze x= 3 (DrawEvents: add_haze(eventHaze,
 *        eventHaze, 7));
 *      22: SetSpecialCamera(SPECIAL_CAMERA_SET2, 0) -> VegasCameraHack[9..11] = x -36925, angle 2048 (looking south), z 269647;
 *      21 (held while the camera moves): count++, every 8th AddExplosion(camera_position, BIG_BANG); camera z += 150; once z >
 *        VegasCameraHack[12] 273935: AddExplosion((camera x, camera y, 271695), HEY_MOMMA) = the casino, rememberCameraAngle,
 *        Mission.timer[0].flags &= ~TIMER_FLAG_BOMB_COUNTDOWN, SetMissionComplete() (now the real one: "Well done, Vasquez's
 *        casino is badly damaged."); else timer + 1 (stays 21);
 *      19..3: ScreenShake(timer - 2, &rememberCameraAngle).
 *  - gamesnd.c ExplosionSound (job_fx.c HandleExplosion, an explosion's first frame): M13 / M23 = GetMissionSound(12) (M23: mission
 *    lump 54 sample 1), Start3DSoundVolPitch at (pos x sc1 + camera x sc2) / 4 (BIG_BANG 2 / 2, LITTLE_BANG 3 / 1, HEY_MOMMA 1 / 3),
 *    volume 0, pitch ((FrameCnt x pos.vx ^ rnd x pos.vz) & 0x3ff) + 3584.
 *  - (main.c:1205, pedest.c:2672, wheelforces.c:233: M23's in-game cutscene 0 = the INTRO only; C435 / C378 own that.)
 *
 * Ours (CHI_C791=1, runtime, default OFF; OFF = the old instant 'complete' at T5): u2_core.c set_mission_complete = the diversion
 * + DetonatorTimer's first call (U2State c791_*); c791_step = the rest of the M23 branch + cameraDelay, run in StepEvents' slot
 * (u2_frame_entry after u2e2_frame, before the core's frame). Camera = Driver 1's fixed camera (mode 5, tracking off, live-play
 * tracking code word off: C614's way) at the table's x / z / angle, Driver 1's camera height kept (Driver 2 keeps vy), pads off
 * (gStopPadReads 0x80096878 = 1; u2_player ignores that lock while c791_cam is set). The camera stays the event camera until the
 * level ends (Driver 2 never resets it; the end menu follows). BombThePlayerToHellAndBack = #90's u2_bomb_berm + car +0x44 (Driver
 * 1: + = up) += 200000 x 1.32, +0x108 = 1 (awake). Explosions: BIG_BANG = #90's u2_add_explosion (job_fx.c explosion object: the
 * car push of HandleExplosion + #89's particles + C268X's Driver 1 dome / flash); HEY_MOMMA = u2e2_bang(big) (visual; its kill
 * radius 3000 never reaches T5: >= 4659 away). Shake = Driver 1's camera angle words; eventHaze = C268X's flash colour (FXC,
 * c791_post after u2e2_fx_tick, only while a dome runs: both shakes follow a bang). Sound: every M23 explosion (BIG / LITTLE from
 * #90's bombs too) plays Driver 2's sample through C617's c6s_play (one Driver 1 one-shot channel, 3D fade from the camera) and
 * the dome then starts at age 1 (= no Driver 1 crash sound for it); no asset / channel -> Driver 1's sound as before.
 * Not ported: Driver 2's explosion globe (job_fx.c DrawExplosion; Driver 1's dome as for M30 / M35), eventHaze's leftover 12 after
 * the last shake, several explosion samples at once (c6s_play has one channel: a new bang cuts the previous one).
 * M8: the state is integer U2State words + Driver 1 camera / particle / flash words (a guest DetonatorTimer in the U2 core = the PS1
 * path); the Driver 2 sample is host-only like C617 (PS1: Driver 2's mission bank in SPU RAM). */
static int c791_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C791"); v = e && *e == '1'; } return v; }
static void u2_bomb_berm(int k);                                   /* #90 (u2_bombs.c) */
static void u2_add_explosion(int32_t x, int32_t y, int32_t z, int type);
static int32_t u2_random2(int32_t cc);
static const int32_t c791_hack[2][3] = { { -38801, 2681, 273148 }, { -36925, 2048, 269647 } };   /* VegasCameraHack[6..8] / [9..11] */
#define C791_ZEND 273935                                           /* VegasCameraHack[12] */
static int s791_host;                                              /* host: Driver 1's camera words are ours (saved in s791_save) */
static int32_t s791_save[4];
static int c791_active(void) { return c791_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.mission == 23; }
/* gamesnd.c ExplosionSound for M23: 0 = BIG_BANG, 1 = LITTLE_BANG, 2 = HEY_MOMMA at D2 (x, y, z); 1 = Driver 2's sample started */
static int c791_sound(int32_t x, int32_t y, int32_t z, int type) {
    (void)y;
    if (!c791_active() || s396_ch >= 0 || !c396_asset() || !s_bank4_skip || !s_sx_reg[1][1]) return 0;
    static const int sc1[3] = { 2, 3, 1 };
    int32_t cx = u2_to_d2((int32_t)psx_mod_read_word(KP_POS), 0), cz = u2_to_d2((int32_t)psx_mod_read_word(KP_POS + 8u), 1);
    double d = hypot((double)(x - cx), (double)(z - cz)) * sc1[type < 0 || type > 2 ? 0 : type] / 4.0;   /* listener = camera */
    double amp = d >= 16000.0 ? 0.0 : 1.0 - d / 16000.0;
    if (amp <= 0.01) return 1;                                     /* too far: silent (Driver 2's 3D fade), no Driver 1 sound */
    int32_t fc = (int32_t)psx_mod_read_word(0x800970D8u), rnd = u2_random2(s_u2.frame) & 3;
    int pitch = (int)((((uint32_t)fc * (uint32_t)x) ^ ((uint32_t)rnd * (uint32_t)z)) & 0x3FFu) + 3584;
    c6s_play(12, (int)lround(2000.0 * log10(amp)), pitch, 0, 0, 0, type == 2 ? "C791 HEY_MOMMA" : type == 1 ? "C791 LITTLE_BANG" : "C791 BIG_BANG");
    return s6s_ch >= 0;
}
/* a bang of M23 (u2_bomb_visual / our own): Driver 2's sample instead of Driver 1's crash sound (C268X plays it at dome age 0) */
static void c791_bang(int32_t x, int32_t y, int32_t z, int type) {
    if (c791_sound(x, y, z, type) && s_u2e2_fx_t == 0) s_u2e2_fx_t = 1;
}
static void c791_cam_apply(int type) {                             /* SetSpecialCamera(SET / SET2, 1), Las Vegas M23 */
    const int32_t* h = c791_hack[type == 2 ? 1 : 0];
    if (!s_u2.c791_cam) {                                          /* the camera height / pitch it finds stay (camera_position.vy) */
        s_u2.c791_y1 = (int32_t)psx_mod_read_word(KP_POS + 4u);
        s_u2.c791_cy = (int32_t)(((int64_t)s_u2.c791_y1 << 16) / s_d2sf_scale);
        s_u2.c791_pitch = (int16_t)psx_mod_read_half(KP_ANG);
    }
    s_u2.c791_cx = h[0]; s_u2.c791_yaw = h[1]; s_u2.c791_cz = h[2];
    s_u2.c791_cam = type == 2 ? 2 : 1;
    fprintf(stdout, "driver.chicago: U2 C791 f%d SetSpecialCamera(%s): VegasCameraHack (%d, %d, %d), pads off\n", (int)s_u2.frame,
            type == 2 ? "SET2" : "SET", (int)h[0], (int)h[1], (int)h[2]);
}
static void c791_shake(int n) {                                    /* event.c ScreenShake(n, &rememberCameraAngle) */
    int32_t hz = n * 4;
    int32_t r1 = u2_random2(s_u2.frame * 2), r2 = u2_random2(s_u2.frame * 2 + 1);
    s_u2.c791_pitch = s_u2.c791_rax + (hz / 2 > 0 ? r1 % (hz / 2) : 0) - hz;
    s_u2.c791_yaw = s_u2.c791_ray + (hz * 2 > 0 ? r2 % (hz * 2) : 0) - hz;
    s_u2.c791_haze = hz * 3;
}
static void c791_cam_write(void) {                                 /* Driver 1's fixed camera = Driver 2's camera_position / angle */
    if (!s_u2.c791_cam) {
        if (s791_host) {                                           /* (a rewind before the ending: Driver 1's camera back) */
            psx_mod_write_byte(KP_MODE, (uint8_t)s791_save[0]); psx_mod_write_byte(KP_TRACK, (uint8_t)s791_save[1]);
            psx_mod_write_half(KP_ANG, (uint16_t)s791_save[2]); psx_mod_write_half(KP_ANG + 2u, (uint16_t)s791_save[3]);
            u2kp_code(0); s791_host = 0;
        }
        return;
    }
    if (!s791_host) {
        s791_save[0] = psx_mod_read_byte(KP_MODE); s791_save[1] = psx_mod_read_byte(KP_TRACK);
        s791_save[2] = (int16_t)psx_mod_read_half(KP_ANG); s791_save[3] = (int16_t)psx_mod_read_half(KP_ANG + 2u);
        s791_host = 1;
    }
    u2kp_code(1);
    psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
    psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(s_u2.c791_cx, 0)); psx_mod_write_word(KP_POS + 4u, (uint32_t)s_u2.c791_y1);
    psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(s_u2.c791_cz, 1));
    psx_mod_write_half(KP_ANG, (uint16_t)(s_u2.c791_pitch & 4095)); psx_mod_write_half(KP_ANG + 2u, (uint16_t)(s_u2.c791_yaw & 4095));
    psx_mod_write_word(U2_OVERW, 1u);                              /* events.cameraEvent -> gStopPadReads */
}
/* u2_frame_entry, after u2e2_frame (StepEvents) and before the core's frame (HandleMission) */
static void c791_step(const U2Env* e) {
    U2State* s = &s_u2;
    s->c791_on = c791_on() ? 1 : 0;
    if (!s->c791_on || s->mission != 23) return;
    s->c791_haze = 0;
    if (s->c791_t) {                                               /* DetonatorTimer, gCurrentMissionNumber == 23 */
        int32_t t = s->c791_t;
        if ((uint32_t)(t - 3) < 17u) c791_shake(t - 2);
        else if ((uint32_t)(t - 31) > 8u) {
            if (t == 21) {
                s->c791_cnt++;
                if ((s->c791_cnt & 7) == 0) u2_add_explosion(s->c791_cx, s->c791_cy, s->c791_cz, 0);   /* BIG_BANG */
                s->c791_cz += 150;
                if (C791_ZEND < s->c791_cz) {
                    u2e2_bang(s->c791_cx, s->c791_cy, 271695, 1);                                      /* HEY_MOMMA */
                    c791_bang(s->c791_cx, s->c791_cy, 271695, 2);
                    s->c791_rax = s->c791_pitch; s->c791_ray = s->c791_yaw;
                    s->timer[0].flags &= ~TIMER_BOMB_COUNTDOWN;
                    fprintf(stdout, "driver.chicago: U2 C791 f%d HEY_MOMMA at (%d, %d, 271695) -> SetMissionComplete\n", (int)s->frame,
                            (int)s->c791_cx, (int)s->c791_cy);
                    set_mission_complete(s, e);
                } else s->c791_t++;
            } else if (t == 22) { s->c791_delay = 1; s->c791_dtype = 2; }
            else if (t == 40) {
                int k = s->bm_berm - 1;
                fprintf(stdout, "driver.chicago: U2 C791 f%d BombThePlayerToHellAndBack(car %d), thrown up\n", (int)s->frame, k);
                if (k >= 0) {
                    u2_bomb_berm(k);
                    uint32_t a = U2_CAR(k);
                    psx_mod_write_word(a + 0x44u, (uint32_t)((int32_t)psx_mod_read_word(a + 0x44u) + 264000));   /* 200000 x 1.32 */
                    psx_mod_write_word(a + 0x108u, 1u);
                }
                s->c791_rax = s->c791_pitch; s->c791_ray = s->c791_yaw;
            }
        } else c791_shake(t - 30);
        s->c791_t--;
    }
    if (s->c791_delay && --s->c791_delay == 0) c791_cam_apply(s->c791_dtype);
    c791_cam_write();
}
/* u2_post_physics, after u2e2_fx_tick: eventHaze -> the flash colour while C268X's dome runs (add_haze(eventHaze, eventHaze, 7)) */
static void c791_post(void) {
    if (!c791_active() || s_u2.c791_haze <= 0 || !psx_mod_read_word(0x80093E00u)) return;
    uint32_t cur = psx_mod_read_word(0x80093E08u) & 0xFFu, v = s_u2.c791_haze > 255 ? 255u : (uint32_t)s_u2.c791_haze;
    if (v > cur) psx_mod_write_word(0x80093E08u, v * 0x010101u);
}
/* level start: Driver 1's camera words back if the ending held them */
static void c791_level_start(void) {
    if (!s791_host) return;
    psx_mod_write_byte(KP_MODE, (uint8_t)s791_save[0]); psx_mod_write_byte(KP_TRACK, (uint8_t)s791_save[1]);
    u2kp_code(0); s791_host = 0;
}
