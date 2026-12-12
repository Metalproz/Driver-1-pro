/* C309 (Infrastructure #103, user 10.11. probe 46): Driver 2's attract demos in Driver 1's idle attract-demo pool.
 * #included by driver_chicago.c after chicago/u2/u2_plugin.c (uses its pool / car helpers) and the C287 stamp.
 *
 * Driver 2 (REDRIVER2 FEmain.c 1919, glaunch.c GAME_IDLEDEMO, replays.c LoadAttractReplay): after 1800 idle vblanks the
 * frontend plays REPLAYS\ATTRACT.(400 + gIdleReplay), gIdleReplay 0..3 in turn: 400 Chicago day, 401 Chicago night + rain,
 * 402 Havana day, 403 Havana night (one pad stream = the player; traffic and cops = Driver 2's own civ / cop AI and Random2;
 * camera = the replay's PLAYBACKCAMERA cuts, director.c). Our Driver 2 cities run on Driver 1's physics, so replaying the
 * pads would drive other paths; "identical to Driver 2 (camera positions, traffic, cars' paths)" = PUPPET playback: a
 * track recorded once per demo from REDRIVER2 playing the user's own ATTRACT file (devtest/infra103_r2 tools/r2demo.py ->
 * chicago/c309/make_tracks.py: per drawn frame the camera position / angle / scr_z and every live car's slot, model,
 * palette, position, drawCarMat, wheel / speed / velocity words; deterministic: two REDRIVER2 runs give identical traces)
 * is played back: each game frame every Driver 1 car slot of the demo takes its recorded pose (before and after Driver 1's
 * physics, as #79's chase stream car) and the camera takes the recorded one.
 *
 * Flow (Driver 1 Pro only; CHI_C309 default ON since #103's tests 11.11., =0 off; nothing happens without the package's tracks):
 *  - pool: Driver 1's main menu starts its demo after 1500 idle frames (FRONTEND 0x801C1160: mode 7, demo number 1..4 in
 *    MISSION, rotation 0x800967D0); the dispatcher's demo branch (0x80024CF8) maps it to mission 0xB4..0xB7, sets the demo
 *    word 0x80096844 and shows the loading screen (FUN_800508B0, whose VSync at 0x80050BF4 is our hook point: before
 *    FUN_80022818 loads attract%d.r and the mission script). Every 2nd demo start (CHI_C309_POOL=all: every one) becomes a
 *    Driver 2 demo (400..403 in turn): MISSION 0x7C (Take a Ride, CITY 3) + the level variant in replay header bits 12-15
 *    (the replay flag 0x80096899 is set by the demo branch: variant_parse loads that Driver 2 city before the level). No
 *    attract%d.r is loaded for 0x7C (FUN_80022818 loads only for 0xB4..0xB7): at the mission parse the replay buffer gets
 *    a neutral pad stream (pad 0, runs of 256) and the demo length, the camera records are disabled, the script's start =
 *    the demo's start, cops off ('b 32 26(n)' -> '31 .. 0' as C79), the weather = the demo's (401: rain through C174).
 *    Driver 1's other demos are untouched (classic Driver 1: nothing changes, C61).
 *  - per frame: C129 phase 3 and Driver 1's spawner give no traffic (picker count 0); each Driver 2 car slot in the track
 *    frame gets a Driver 1 traffic record (Driver 1's pool, car 0's struct as the template, parked state 1 so Driver 1's AI
 *    leaves it alone, model = u2_resident_of(Driver 2 resident slot), palette), freed when the slot leaves the track;
 *    pose = position (D2 x 1.32 + the city offset; y = -D2 y x 1.32 + the calibrated car-origin offset), orientation
 *    (drawCarMat with the y axis reflected, Driver 1 cars are y-up; quaternion from it), heading, velocity / speed / wheel
 *    speed x 1.32, wheel angle; camera = tripod mode 5 with tracking off (FUN_8003D4D0 keeps the given angles), position
 *    x 1.32 + offset (y-down like Driver 2), angles and scr_z as recorded.
 *  - end: Driver 1's own demo end (ControlReplay: the demo length word reached, or a pad press) -> ReInitFrontend -> menu.
 * Host-only (M8 list): the track files and the puppet writes. PS1 path: the tracks on the built disc (~0.2 MB each after
 * delta packing) streamed like a replay, the writes by a guest routine at the same two hook points. */
#define C309_CAR_B   80
#define C309_FRM_B   28
#define C309_HDR_B   32
static int c309_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C309"); v = !(e && *e == '0'); } return v; }   /* default ON since #103's tests (11.11.; inert without assets/c309 tracks), =0 off */
static int c309_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C309_LOG"); v = e && *e == '1'; } return v; }
typedef struct { uint8_t* b; long n; int nframes, demo, level, tod, wx, recend; uint32_t* fo; } C309Trk;
static C309Trk s_c309_trk[4];
static int s_c309_rot, s_c309_armed = -1, s_c309_run = -1, s_c309_frame, s_c309_yset, s_c309_wx_save = -1, s_c309_wxmap_save = -1;
static int32_t s_c309_yoff;
static int s_c309_hold_left;
static int s_c309_held;
static int s_c309_pslot = -1;                              /* the player's Driver 2 car slot */
static int s_c309_pal = -1, s_c309_pal_live;
static void c309_pal_off(void);
static void c309_cam_reset(void);
static void c328p_restore(int vram);
static void c328t_restore(int vram);
static int c622_on(void);
static int c621_snd_on(void);
static int c649_log_on(void);
static int c649_cops_live(void);                          /* C649 COPS (#212) */
static int c665_live(void);                               /* C665 (#226, c665_demo.c): the rebuilt demo path (CHI_C665) */
static void c665_begin(int d); static void c665_pre(void); static void c665_post(void); static void c665_end(void);
static int c665_len(void); static int c665_song(void);
extern void c129_set_demo_nopark(int on);                /* C649 DRIVE (#212, chicago/c129/c129_plugin.cpp) */
extern void c129_set_demo_fast(int slot);                 /* C621 round 5 (chicago/c129/c129_plugin.cpp, CHI_C621_CIV only) */
static int c621_cam_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C621_CAM"); v = e && *e == '1'; } return v; }
static int s_c621_ai, s_c621_k;
/* C649 (#212): the C621 rules' state, file scope so a demo start can reset it (was function-local: carried from the last demo) */
static int32_t s_c649_lastd = -1, s_c649_hist[8][3]; static int s_c649_lasti = -1, s_c649_hn, s_c649_offr, s_c649_wait;
/* C649 (Infrastructure #212, user probe 58 23.11.: "the traffic needs a set seed / be scripted the same way every time"; CHI_C649=1,
 * default OFF). Driver 2 starts every game - its attract demos too - from fixed random state: main.c State_GameInit / InitGameVariables (the level start
 * before a replay plays) srand(0x1234) + RandomInit(0xd431, 0x350b1), FrameCnt = 0, CameraCnt = 0 (convert.c Random2 =
 * f(CameraCnt) drives civ_ai.c), and LoadAttractReplay / InitCivCars clear the civ globals. Ours carried state from whatever ran
 * before: the run 'demo 401 three times in one session' (runner c649_demo) diverged from the takeover on - play 1 (after the boot)
 * vs plays 2 / 3: C621's lane-snap wait counter + recover history (function statics), and the C129 core / phase-3 bookkeeping
 * (c129_level_reset only at a city change or a frame-counter restart seen inside phase 3, which in a demo starts only at the
 * takeover). With the switch, at each Driver 2 demo start: Driver 1's rand() seed (BIOS word 0x80009010, whose value at the frame
 * counter restart is C211's per-step seed base) is pinned to Driver 2's 0x1234 at every VSync until the demo's first frame
 * (the level load in between), the C621 state is cleared, and at the takeover the C129 core gets Driver 2's InitCivCars state
 * (c129_level_reset + the phase-3 tables, CameraCnt 0 at the takeover = Driver 2's Random2 sequence from its start). */
static int s_c649_still; static int s_c649_skid_last, s_c649_lasth = -1, s_c649_d2skid; static int s_c649_spin; static int s_c649_crash_lastf; static int32_t s_c649_zsum;                                      /* the recorded player's Driver 2 wheelspin this frame (C649 SND) */
static int c649_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C649"); v = e && *e == '1'; } return v; }
static int s_c649_seeded;
static void c649_demo_reset(void) {
    s_c649_still = 0;
    s_c649_seeded = 0;
    s_c649_crash_lastf = -100; s_c649_zsum = -1;
    s_c649_spin = 0; s_c649_skid_last = -1; s_c649_lasth = -1; s_c649_d2skid = 0;
    s_c649_lastd = -1; s_c649_lasti = -1; s_c649_hn = 0; s_c649_offr = 0; s_c649_wait = 0;
    memset(s_c649_hist, 0, sizeof s_c649_hist);
}
static void c621_car0(void);
static void c621_camera(const uint8_t* f);
static int c328c_on(void);
static int8_t s_c309_map[24];                                /* Driver 2 car slot -> Driver 1 car index (1..22), 0 = none */
static uint32_t s_c309_fc_last = 0xFFFFFFFFu;
static int32_t c309_i32(const uint8_t* p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static int16_t c309_i16(const uint8_t* p) { return (int16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8); }
static int c837_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C837"); v = e && *e == '1'; } return v; }   /* C837 (#355, c837_demo.c): Driver 2's recorded traffic in the C665 demos, default OFF */
static int s_c837_trk[4];                                  /* C837: track d = the forced-path recording (attract40N.c837.trk) */
static int c837_live(void); static void c837_begin(int d);
static const char* c309_path(int d) {
    static char b[512];
    const char* e = getenv("CHI_C309_DIR");                 /* test aid: a track folder (default: the package's assets/c309/) */
    if (c837_on()) {                                         /* C837: the forced-path recording when the package has it */
        snprintf(b, sizeof b, "%s/attract40%d.c837.trk", e && *e ? e : ASSET_ROOT "c309", d);
        FILE* cf = fopen(b, "rb");
        if (cf) { fclose(cf); s_c837_trk[d & 3] = 1; return b; }
    }
    s_c837_trk[d & 3] = 0;
    snprintf(b, sizeof b, "%s%sattract40%d.trk", e && *e ? e : ASSET_ROOT "c309", (e && *e) ? "/" : "/", d);
    return b;
}
static int c309_load(int d) {
    C309Trk* t = &s_c309_trk[d];
    if (t->b) return 1;
    FILE* f = fopen(c309_path(d), "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); t->n = ftell(f); fseek(f, 0, SEEK_SET);
    t->b = t->n > C309_HDR_B && t->n < (32L << 20) ? (uint8_t*)malloc((size_t)t->n) : NULL;
    if (t->b && fread(t->b, 1, (size_t)t->n, f) != (size_t)t->n) { free(t->b); t->b = NULL; }
    fclose(f);
    if (!t->b || memcmp(t->b, "C309TRK1", 8) != 0) { free(t->b); t->b = NULL; return 0; }
    t->demo = c309_i32(t->b + 8); t->level = c309_i32(t->b + 12); t->tod = c309_i32(t->b + 16); t->wx = c309_i32(t->b + 20);
    t->nframes = c309_i32(t->b + 24); t->recend = c309_i32(t->b + 28);
    t->fo = (uint32_t*)calloc((size_t)t->nframes + 1u, sizeof(uint32_t));
    long p = C309_HDR_B;
    for (int i = 0; i < t->nframes; i++) {
        if (p + C309_FRM_B > t->n) { t->nframes = i; break; }
        t->fo[i] = (uint32_t)p;
        p += C309_FRM_B + (long)t->b[p + 26] * C309_CAR_B;
    }
    fprintf(stdout, "driver.chicago: C309 track %d loaded: level %d time %d weather %d, %d frames (recording end %d)\n",
            t->demo, t->level, t->tod, t->wx, t->nframes, t->recend);
    return t->nframes > 0;
}
static const uint8_t* c309_frame_ptr(const C309Trk* t, int i) {   /* i = 1.. (CameraCnt order), clamped */
    if (i < 1) i = 1;
    if (i > t->nframes) i = t->nframes;
    return t->b + t->fo[i - 1];
}
static int c309_running(void) { return s_c309_run >= 0; }
/* the Driver 2 city id of a track level (0 Chicago, 1 Havana, 2 Las Vegas, 3 Rio) and its variant (night = +1) */
static uint32_t c309_variant(const C309Trk* t) { return s_d2c[t->level].variant + (t->tod == 3 ? 1u : 0u); }

/* (1) the loading screen's VSync inside the dispatcher's demo branch: pick the pool's next demo */
static void c309_end(const char* why);
static int c328_on(void);
/* C328 (b) shadows: Driver 1's shadow (FUN_8002ADEC) is drawn through the car's 4 wheel ground points (car +0x88 / 98 / A8 / B8),
 * which the physics step computes after integrating the velocity: with the recorded velocity written before the step the
 * points (= the shadow) sat one frame's travel ahead of the car (up to ~250 units at speed; on grass beside the road, off it).
 * Before the step the puppet stands still (velocity / spin 0), so the points belong to the recorded pose; the velocity words are
 * written after the step (sound, wheels). */
static int c328_p2t(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C328_P2T"); v = c328_on() && !(e && *e == '0'); } return v; }   /* with CHI_C328 (=0 test aid: car 0 drawn) */
static void c328_still(uint32_t k) {
    if (!c328_on()) return;
    uint32_t a = U2_CAR(k);
    for (uint32_t i = 0x40u; i < 0x58u; i += 4u) psx_mod_write_word(a + i, 0);
}
static int s_c309_car_save = -2;                             /* the player's car choice before a Driver 2 demo (-2 = none) */
/* the demo's player car = Driver 2's car of that type in the city (resident slot 0..3 = types 1, 2, 3, 0: missions 400..403
 * residentModels 1 2 3 0 10), as the car select's pack of that city (assets/cars/index.bin: game 2, city, model = type) */
static void c309_player_car(const C309Trk* t) {
    const uint8_t* f = c309_frame_ptr(t, 1);
    int type = -1;
    for (int c = 0; c < f[26]; c++) { const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c; if (q[1] == 1) type = q[2] <= 2 ? q[2] + 1 : q[2] == 3 ? 0 : -1; }
    cars_index_load();
    for (int i = 0; type >= 0 && i < s_cars_n; i++)
        if (s_cars[i].game == 2 && s_cars[i].city == (uint8_t)t->level && s_cars[i].model == (uint8_t)type) {
            s_c309_car_save = s_car_sel;
            if (s_car_sel != i) pack_select(i);
            s_c837p_idx = -1; s_c837p_v = 0;                  /* C837 (#355): the recorded paint (c833_paint.c c837_tex_block) */
            for (int c = 0; c837_on() && c < f[26]; c++) {
                const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c;
                if (q[1] == 1) { s_c837p_idx = i; s_c837p_v = q[3] <= 5 ? q[3] : 0; }
            }
            return;
        }
}
/* C359 (Infrastructure #116): the pool decides ONCE per demo start. The loading screen calls VSync many times (ra 0x80050BFC):
 * a Driver 1 turn (k even) returned without arming, the next loading VSync counted again (k odd) and armed Driver 2's demo, so
 * Driver 1's own four demos never played (runner c359_demos: 8 of 8 starts were Driver 2's) + the rotation step-back below. CHI_C359_POOL=1 (default OFF
 * until its window): one decision per demo (reset when the demo word is 0 again). */
static int s_c359_decided;
static int c359_pool_fix(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C359_POOL"); v = !(e && *e == '0'); }   /* default ON since #116's window */ return v; }
/* C621 round 6 sound (CHI_C621_SND=1): the demo car's ENGINE. C328 P2T draws the player with a traffic record and parks car 0
 * 30000 above for the streaming; Driver 1 places the player's engine / idle channels (0 / 1) at car 0, so from the camera they
 * attenuate to 0 (402 f780-1000: ch0 / ch1 volume 0 while the sirens (ch6) and traffic play). Driver 2's replay (gamesnd.c, the
 * player's engine as a 3D source at the car, the camera as listener) is audible. Every VSync of a running demo the two engine
 * voices get Driver 1's 3D volume (FUN_8004E67C's 0x914000 / (d + 0x514), the master scale 0x80096C7C) from the listener to the
 * VISIBLE player car (the puppet / the AI car); the pitch stays Driver 1's (car 0 carries the puppet's speeds). Host-only (M8: the
 * same distance from the puppet in the guest's sound update). */
static void c621_engine_vol(void) {
    if (!c621_snd_on() || s_c309_run < 0 || c665_live()) return;   /* (C665: car 0 is the demo car, Driver 1's own engine) */
    int k = s_c621_ai ? s_c621_k : (s_c309_pslot >= 0 ? s_c309_map[s_c309_pslot] : 0);
    if (k <= 0) return;
    uint32_t car = U2_CAR((uint32_t)k);
    int32_t lx = (int32_t)psx_mod_read_word(0x800BDCD8u), ly = (int32_t)psx_mod_read_word(0x800BDCDCu), lz = (int32_t)psx_mod_read_word(0x800BDCE0u);
    int64_t dx = (int32_t)psx_mod_read_word(car + 0x18u) - lx, dy = -(int32_t)psx_mod_read_word(car + 0x1Cu) + ly, dz = (int32_t)psx_mod_read_word(car + 0x20u) - lz;
    int32_t d = (int32_t)sqrt((double)(dx * dx + dy * dy + dz * dz));
    if (d < 0x400) d = 0x400;
    int32_t vv = ((0x914000 / (d + 0x514)) * 10000) >> 12;
    if (vv > 10000) vv = 10000;
    uint32_t out = (uint32_t)(((vv + (vv >> 7) + (vv >> 3) + (vv >> 1)) * (int32_t)psx_mod_read_word(0x80096C7Cu)) >> 14);
    if (out > 0x3FFFu) out = 0x3FFFu;
    /* engine (ch 0) vs idle (ch 1): Driver 1 in play (Take a Ride, chase camera): ch 0 ~10400-10900 while driving, ch 1 0;
     * idle when slow -> crossfade on the car's speed (0..40) */
    int32_t sp = (int32_t)psx_mod_read_word(car + 0x108u); if (sp < 0) sp = -sp;
    uint32_t r = sp >= 40 ? 4096u : (uint32_t)(sp * 4096 / 40);
    for (uint32_t ch = 0; ch < 2u; ch++) {
        uint32_t mask = psx_mod_read_word(0x800BD498u + 0x84u * ch) & 0xFFFFFFu, v = 0;
        while (v < 24u && !(mask & (1u << v))) v++;
        if (v >= 24u) continue;
        uint32_t o = (out * (ch == 0u ? r : 4096u - r)) >> 12;
        psx_mod_write_half(0x800BD498u + 0x84u * ch + 8u, (uint16_t)o); psx_mod_write_half(0x800BD498u + 0x84u * ch + 10u, (uint16_t)o);
        spu_write(0x1F801C00u + 16u * v, o); spu_write(0x1F801C02u + 16u * v, o);
    }
}
/* C649 SND (#212, user probe 58: "sounds don't play, e.g. when doing burnouts"; CHI_C649_SND=1, default OFF): the demo car's
 * SKID / burnout sound. Driver 1 keys the player's skid loop on channel 3 from car 0 only (FUN_8002054C(0): any wheel on the
 * ground (+0x78..+0x84) and wheelspin (+0x100) or rear slip |+0x110| > 16000 -> FUN_8004DDA8(3, car 0 +0xC8, .., skid - 10000,
 * 0x1000), else FUN_8004DB84(3, -10000); off while it rains (0x80096AA8 / A9) = Driver 2 handling.c CheckCarEffects: skidsound
 * 13000 with cp->wheelspin, else (rear_vel - 11100) / 2 + 1 over 15000, none in rain (gWeather 1 / 2)). In a demo car 0 is
 * parked 30000 above (C328 P2T) -> its wheels never touch the ground -> channel 3 silent through every burnout / slide.
 * Every VSync of a running demo: the same rule on the VISIBLE player car (the puppet: Driver 1's own slip of the puppet's
 * physics step + Driver 2's recorded wheelspin = revs held at ControlCarRevs' 20160 in gear 0 with thrust; the AI car after the
 * takeover: its own words) -> channel 3's volume = Driver 1's 3D volume (FUN_8004E67C: base = skid, distance from the listener)
 * written like C621's engine (channel + SPU voice). Host-only (M8: the same rule in the guest's sound update, car k for 0). */
static int c649_snd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C649_SND"); v = e && *e == '1'; } return v; }
static int s_c649_skid_last = -1;
static void c649_skid(void) {
    if (!c649_snd_on() || s_c309_run < 0 || s_c309_frame <= 0 || c665_live()) return;   /* (C665: Driver 1's own skid on car 0) */
    int k = s_c621_ai ? s_c621_k : (s_c309_pslot >= 0 ? s_c309_map[s_c309_pslot] : 0);
    if (k <= 0) return;
    uint32_t car = U2_CAR((uint32_t)k);
    int ground = 0;
    for (uint32_t w = 0; w < 4u; w++) ground |= psx_mod_read_byte(car + 0x78u + 4u * w) != 0;
    int spin = s_c621_ai ? psx_mod_read_word(car + 0x100u) != 0u : s_c649_spin;
    int32_t rear = (int32_t)psx_mod_read_word(car + 0x110u); if (rear < 0) rear = -rear;
    int32_t skid = 0;
    if (!s_c621_ai) { if (ground) skid = s_c649_d2skid; }      /* the puppet: Driver 2's rule on the recording (its Driver 1 slip
                                                               * words are not the recorded slide: the pose is written each frame) */
    else if (ground && (spin || rear > 16000)) { skid = spin ? 13000 : (rear - 16000) / 2 + 1; if (skid > 13000) skid = 13000; }
    if (psx_mod_read_byte(0x80096AA8u) || psx_mod_read_byte(0x80096AA9u)) skid = 0;    /* rain / snow: none (D1 + D2) */
    uint32_t cb = 0x800BD498u + 0x84u * 3u;
    uint32_t mask = psx_mod_read_word(cb) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v >= 24u) return;
    uint32_t out = 0;
    if (skid > 0) {                                            /* FUN_8004E67C with base = skid (10000 + (skid - 10000)) */
        int32_t lx = (int32_t)psx_mod_read_word(0x800BDCD8u), ly = (int32_t)psx_mod_read_word(0x800BDCDCu), lz = (int32_t)psx_mod_read_word(0x800BDCE0u);
        int64_t dx = (int32_t)psx_mod_read_word(car + 0x18u) - lx, dy = -(int32_t)psx_mod_read_word(car + 0x1Cu) + ly, dz = (int32_t)psx_mod_read_word(car + 0x20u) - lz;
        int32_t d = (int32_t)sqrt((double)(dx * dx + dy * dy + dz * dz));
        if (d < 0x400) d = 0x400;
        int32_t f = 0x914000 / (d + 0x514), far = d - 9000;
        if (far > 0x1000) far = 0x1000;
        if (far > 0) f = f * (0x1000 - far) >> 12;
        int32_t vv = (f * skid) >> 12;
        if (vv > 10000) vv = 10000;
        if (vv < 0) vv = 0;
        out = (uint32_t)(((vv + (vv >> 7) + (vv >> 3) + (vv >> 1)) * (int32_t)psx_mod_read_word(0x80096C7Cu)) >> 14);
        if (out > 0x3FFFu) out = 0x3FFFu;
    }
    if (skid == 0 && s_c649_skid_last <= 0) { s_c649_skid_last = 0; return; }   /* silent and was silent: Driver 1's own write stays */
    psx_mod_write_half(cb + 8u, (uint16_t)out); psx_mod_write_half(cb + 10u, (uint16_t)out);
    spu_write(0x1F801C00u + 16u * v, out); spu_write(0x1F801C02u + 16u * v, out);
    if (c649_log_on() && (skid > 0) != (s_c649_skid_last > 0))
        fprintf(stdout, "driver.chicago: C649K f%d skid %s car %d (%s, rear %d, vol %u, sample %05X)\n", s_c309_frame, skid > 0 ? "on" : "off", k,
                spin ? "wheelspin" : "slide", (int)rear, (unsigned)out, (unsigned)psx_mod_read_word(cb + 0x1Cu));
    s_c649_skid_last = skid;
}
/* C829 (Infrastructure #345, user 08.12.): Driver 2's demos only in the IDLE attract demo. The main menu's Car Chases rows (Play Chase
 * 1-4) enter the same dispatcher demo branch (mode 7, MISSION 1..4 -> 0xB4..0xB7, demo word 0x80096844 = 1) as the idle start
 * (FRONTEND 0x801C0C74: main-menu idle counter 0x801CDE68 reaches 1500 -> 0x801C1160), so C309's pool replaced every 2nd Car Chases
 * pick too (Play Chase 2 / 4 -> Driver 2 demo, mission 0x7C). FRONTEND's frame present calls VSync with ra & 0x1FFFFFFF = 0x001C1200
 * on every screen: its LAST screen word 0x801CDE5C (1 = main menu) + idle counter are kept here; the pool only takes a start whose last
 * menu frame was the main menu with the idle counter near 1500 (Driver 1's own idle rule), every other demo start (Car Chases) plays
 * Driver 1's own chase untouched (no pool turn, no rotation step). CHI_C829=1 (default OFF until proven); CHI_C829_LOG=1 logs each
 * decision. PS1 path: the same test in the guest pool routine (two FRONTEND words), no host data. */
static int c829_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C829"); v = e && *e == '1'; } return v; }
static int c829_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C829_LOG"); v = e && *e == '1'; } return v; }
static uint32_t s_c829_scr = 0xFFFFFFFFu, s_c829_idle;     /* FRONTEND's last presented frame: screen word + main-menu idle counter */
static void c829_fe_frame(struct CPUState* cpu) {
    if ((cpu->gpr[31] & 0x1FFFFFFFu) != 0x001C1200u || psx_mod_read_word(0x80096844u) != 0u) return;
    s_c829_scr = psx_mod_read_word(0x801CDE5Cu); s_c829_idle = psx_mod_read_word(0x801CDE68u);
}
static int c829_idle_start(void) { return s_c829_scr == 1u && s_c829_idle >= 1400u && s_c829_idle <= 1600u; }
static void c309_vsync_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    c621_engine_vol();                                        /* C621 round 6: the demo car's engine audible (CHI_C621_SND) */
    c649_skid();                                              /* C649: the demo car's skid / burnout sound (CHI_C649_SND) */
    if ((c649_on() || c665_live()) && s_c309_run >= 0 && s_c309_frame == 0 && psx_mod_read_word(0x80096844u) == 1u)
        psx_mod_write_word(0x80009010u, 0x1234u);              /* C649: Driver 2 srand(0x1234) (main.c InitGameVariables) until the first frame */
    if (c829_on() || c829_log()) c829_fe_frame(cpu);              /* C829: remember FRONTEND's last frame (screen + idle) */
    if (psx_mod_read_word(0x80096844u) == 0u) s_c359_decided = 0;
    if ((s_c309_run >= 0 || s_c309_armed >= 0) && psx_mod_read_word(0x80096844u) == 0u) {   /* back in the menus */
        s_c309_armed = -1;
        if (s_c309_run >= 0) c309_end("menu");
        if (s_c309_car_save != -2) { if (s_car_sel != s_c309_car_save) pack_select(s_c309_car_save); s_c309_car_save = -2; }
        s_c837p_idx = -1; s_c837p_v = 0;                       /* C837 (#355): the demo paint ends with the demo */
    }
    if (cpu->gpr[31] != 0x80050BFCu || !c309_on() || !s_slot_enabled || s_classic) return;
    if (psx_mod_read_word(0x80096844u) != 1u || s_c309_armed >= 0 || s_c309_run >= 0) return;
    uint32_t m = psx_mod_read_word(MISSION_NUMBER);
    if (m < 0xB4u || m > 0xB7u) return;                      /* Driver 1's four attract missions only (not the credits) */
    if (c359_pool_fix()) { if (s_c359_decided) return; s_c359_decided = 1; }
    if (c829_on() || c829_log()) {                           /* C829: Car Chases rows keep Driver 1's own chase */
        int idle = c829_idle_start();
        if (c829_log()) { fprintf(stdout, "driver.chicago: C829 demo start mission %u: last menu screen %u idle %u now screen %u idle %u -> %s\n", (unsigned)m,
                (unsigned)s_c829_scr, (unsigned)s_c829_idle, (unsigned)psx_mod_read_word(0x801CDE5Cu), (unsigned)psx_mod_read_word(0x801CDE68u),
                idle ? "idle attract (pool)" : (c829_on() ? "menu pick (Driver 1's own)" : "menu pick (pool, C829 off)")); fflush(stdout); }
        if (c829_on() && !idle) return;
    }
    int k = s_c309_rot++;
    const char* pool = getenv("CHI_C309_POOL");
    const char* force = getenv("CHI_C309_FORCE");          /* test aid: always this Driver 2 demo (0..3) */
    int d;
    if (force && *force) d = atoi(force) & 3;
    else if (pool && !strcmp(pool, "all")) d = k & 3;
    else { if (!(k & 1)) return; d = (k >> 1) & 3; }       /* Driver 1, Driver 2, Driver 1, ... */
    if (!c309_load(d)) { static int told; if (!told++) fprintf(stdout, "driver.chicago: C309 no track %s: Driver 1's demo plays\n", c309_path(d)); return; }
    C309Trk* t = &s_c309_trk[d];
    if (t->level < 0 || t->level > 3 || (t->level > 0 && !s_have_city[t->level])) return;
    psx_mod_write_word(MISSION_NUMBER, 0x7Cu);
    uint32_t h = psx_mod_read_word(REPLAY_HDR);
    psx_mod_write_word(REPLAY_HDR, (h & ~0xF000u) | (c309_variant(t) << 12));
    s_c309_armed = d;
    /* C359 (#116, CHI_C359_POOL): Driver 1's rotation 0x800967D0 (mission = 0xB4 + r at the start, + 1 when the demo ends) is
     * stepped back, so the Driver 1 demo this one replaced plays at the next Driver 1 turn: D1 #1, D2 400, D1 #2, D2 401 ... (all 8;
     * before, Driver 1's #2 / #4 never came) */
    if (c359_pool_fix()) psx_mod_write_word(0x800967D0u, ((m - 0xB4u) + 3u) & 3u);
    c309_player_car(t);
    fprintf(stdout, "driver.chicago: C309 demo start %d -> Driver 2 attract demo %d (%s %s%s), Driver 1 demo %u skipped\n", k, t->demo,
            s_d2c[t->level].name, t->tod == 3 ? "night" : "day", t->wx == 1 ? " rain" : "", (unsigned)(m - 0xB3u));
    fflush(stdout);
}

/* (2) mission parse, before variant_parse: the run starts; the weather of the demo for wx_apply */
static void c309_parse_begin(uint32_t parsed) {
    if (s_c309_armed < 0) return;
    if (parsed != 0x7Cu || psx_mod_read_word(MISSION_NUMBER) != 0x7Cu || psx_mod_read_word(0x80096844u) != 1u) { s_c309_armed = -1; return; }
    s_c309_run = s_c309_armed; s_c309_armed = -1;
    C309Trk* t = &s_c309_trk[s_c309_run];
    c309_cam_reset(); s_c309_held = 0;
    if (c649_on()) c649_demo_reset();                         /* C649: no state from the last demo */
    c665_begin(s_c309_run);                                   /* C665 (#226, CHI_C665): the rebuilt path for this demo */
    s_c309_frame = 0; s_c309_yset = 0; s_c309_fc_last = 0xFFFFFFFFu; s_c309_hold_left = 0;
    memset(s_c309_map, 0, sizeof s_c309_map);
    s_c309_wx_save = s_wx; s_c309_wxmap_save = s_wx_map;
    s_wx = t->wx == 1 ? WX_RAIN : t->tod == 3 ? WX_NIGHT : WX_DAY;
    s_wx_map = 5 + t->level;
    /* the replay buffer (FUN_80058814 laid it out before this parse): stream 0 = pad 0 for 20 x 256 frames, the length word
     * far away until the first frame sets it, every camera record inert (FrameCnt never reached) */
    uint32_t s0 = psx_mod_read_word(0x800BEED4u);
    if ((s0 >> 24) == 0x80u || (s0 >> 24) == 0x00u) {
        s0 |= 0x80000000u;
        for (uint32_t i = 0; i < 20u; i++) { psx_mod_write_byte(s0 + 3u * i, 0); psx_mod_write_byte(s0 + 3u * i + 1u, 0); psx_mod_write_byte(s0 + 3u * i + 2u, 0xFFu); }
    }
    uint32_t lp = psx_mod_read_word(0x80097668u) | 0x80000000u;
    if ((lp >> 24) == 0x80u) psx_mod_write_word(lp, 0x7FFFFFFFu);
    uint32_t cr = psx_mod_read_word(0x80097608u) | 0x80000000u;
    if ((cr >> 24) == 0x80u)
        for (uint32_t i = 0; i < 60u; i++) psx_mod_write_word(cr + 36u * i + 20u, 0x7FFFFFFFu);
}
/* (2a) after wx_apply: the demo's rain (Driver 1's rain byte as C174's Rain row + its sky; wx_apply leaves a level whose
 * city assets are not active yet at this parse) */
static void c309_parse_weather(void) {
    if (s_c309_run < 0) return;
    C309Trk* t = &s_c309_trk[s_c309_run];
    if (t->wx != 1 || s_wx_run == WX_RAIN) return;
    psx_mod_write_byte(0x80096AA8u, 0x80u);
    skm_load();
    int map = 5 + t->level;
    uint32_t sky = s_skm_state == 1 && map < 9 && s_skm_sky[map][WX_RAIN] ? 0x100u | (uint32_t)(s_skm_sky[map][WX_RAIN] - 1u) : 0u;
    psx_mod_write_word(C174_SKYO, sky);
    s_wx_run = WX_RAIN;
    fprintf(stdout, "driver.chicago: C309 demo %d rain (sky %d)%c", t->demo, sky ? (int)(sky & 0xFFu) : -1, 10);
}
/* (2b) the start (Driver 1 coordinates) and heading for the Take a Ride start rewrite (chicago_slot_vblank, C156's copies): the
 * demo's first player position, so the level loads its areas there */
static int c309_start(int32_t* x, int32_t* z, int32_t* rot) {
    if (s_c309_run < 0) return 0;
    const uint8_t* f = c309_frame_ptr(&s_c309_trk[s_c309_run], 1);
    for (int c = 0; c < f[26]; c++) {
        const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c;
        if (q[1] != 1) continue;
        if (!s_d2sf) d2sf_load();
        if (!s_d2sf) return 0;
        *x = u2_to_d1(c309_i32(q + 4), 0); *z = u2_to_d1(c309_i32(q + 12), 1); *rot = c309_i16(q + 66) & 4095;
        static int told = -1;
        if (told != s_c309_run) { told = s_c309_run; fprintf(stdout, "driver.chicago: C309 start D2 (%d, %d) dir %d -> (%d, %d)\n", (int)c309_i32(q + 4), (int)c309_i32(q + 12), (int)*rot, (int)*x, (int)*z); }
        return 1;
    }
    return 0;
}

/* (3) the puppets */
static void c309_free(int k) {
    if (k < 1 || k > U2_NTRAFFIC) return;
    if (psx_mod_read_byte(U2_REC(k - 1) + 1u) && psx_mod_read_byte(U2_REC(k - 1)) + 1 == k) u2_rec_free(k);
}
static int c309_make(int model, int pal) {
    int r = u2_pool_alloc();
    if (r < 0) return 0;
    int k = r + 1;
    uint32_t rec = U2_REC(r), car = U2_CAR(k);
    uint32_t mdl = psx_mod_read_word(0x800A1AB0u + 4u * (uint32_t)model);
    if (mdl && mdl < 0x00200000u) mdl |= 0x80000000u;
    for (uint32_t i = 0; i < U2_CARSZ; i += 4u) psx_mod_write_word(car + i, psx_mod_read_word(U2_CAR0 + i));   /* car 0 = template (#79 / C204) */
    psx_mod_write_byte(car + 0u, (uint8_t)k); psx_mod_write_byte(car + 1u, 0); psx_mod_write_byte(car + 2u, (uint8_t)model);
    psx_mod_write_byte(car + 3u, 0);
    psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 0);
    psx_mod_write_word(car + 0x100u, 0); psx_mod_write_word(car + 0x188u, 0);
    for (uint32_t i = 0x114u; i < 0x12Cu; i += 4u) psx_mod_write_word(car + i, 0);
    psx_mod_write_half(car + 0x17Cu, 0);
    uint32_t nv = 0, vp = 0;
    if (mdl >> 24 == 0x80u || mdl >> 24 == 0x9Fu) { nv = psx_mod_read_half(mdl + 0xCu); vp = psx_mod_read_word(mdl + 0x10u); if (nv > 128u) nv = 128u; }
    if (vp && vp < 0x00200000u) vp |= 0x80000000u;
    for (uint32_t i = 0; i < 128u; i++) {
        uint32_t a = U2_DENT(k) + 8u * i;
        if (i < nv && (vp >> 24 == 0x80u || vp >> 24 == 0x9Fu)) { psx_mod_write_word(a, psx_mod_read_word(vp + 8u * i)); psx_mod_write_word(a + 4u, psx_mod_read_word(vp + 8u * i + 4u)); }
        else { psx_mod_write_word(a, 0); psx_mod_write_word(a + 4u, 0); }
    }
    for (uint32_t i = 0; i < 0x96u; i++) psx_mod_write_byte(U2_PANEL(k) + i, 0);
    for (uint32_t i = 0; i < 0x50u; i += 4u) psx_mod_write_word(rec + i, 0);
    psx_mod_write_byte(rec + 0u, (uint8_t)r); psx_mod_write_byte(rec + 1u, 1u);   /* parked: Driver 1's AI leaves it alone */
    psx_mod_write_byte(rec + 0xBu, 0xFFu);
    psx_mod_write_byte(rec + 0x10u, (uint8_t)model); psx_mod_write_byte(rec + 0x11u, (uint8_t)pal);
    psx_mod_write_word(rec + 0x28u, 0xFFFFFFFFu);
    return k;
}
/* one car's recorded pose into Driver 1 car k (D2 -> D1: x / z x 1.32 + offset, y up = -y x 1.32 + s_c309_yoff,
 * matrix reflected in y, quaternion from it) */
/* C328 round 2 (CHI_C328B, default OFF until tested): the puppets keep their recorded velocity through Driver 1's physics
 * step, so Driver 1's own slip / wheelspin code makes the skid marks and tyre smoke and its collision code the sparks
 * (where Driver 2's cars slid / hit, ours slide / hit the same way); the shadow points (computed after the step at the
 * moved car) are shifted back by the step's travel; Driver 2's damage goes into Driver 1's damage words (dents / damage
 * textures / smoke / fire by Driver 1's own rules; car 0 excluded: a wrecked car 0 ends the demo); pursuing cops (Driver 2
 * control type 3) = Driver 1's lit cop state 9 (FUN_80014A8C draws the light bar for model 1 in state 9; siren sound +0x12E). */
static int c328b_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C328B"); v = !(e && *e == '0'); } return v; }
static void c328b_shift_points(uint32_t k, int32_t x, int32_t y, int32_t z) {
    uint32_t a = U2_CAR(k);
    int32_t dx = x - (int32_t)psx_mod_read_word(a + 0x18u), dy = y - (int32_t)psx_mod_read_word(a + 0x1Cu), dz = z - (int32_t)psx_mod_read_word(a + 0x20u);
    (void)y; dy = 0;                                            /* (the ground probe gives the points' y) */
    if (dx > 4000 || dx < -4000 || dz > 4000 || dz < -4000) return;   /* a fresh record / teleport: nothing to undo */
    for (uint32_t o = 0x88u; o < 0xC8u; o += 0x10u) {
        psx_mod_write_word(a + o, psx_mod_read_word(a + o) + (uint32_t)dx);
        psx_mod_write_word(a + o + 4u, psx_mod_read_word(a + o + 4u) + (uint32_t)dy);
        psx_mod_write_word(a + o + 8u, psx_mod_read_word(a + o + 8u) + (uint32_t)dz);
    }
}
static void c328b_post_shift(uint32_t k, const uint8_t* q) {
    if (!c328b_on()) return;
    c328b_shift_points(k, u2_to_d1(c309_i32(q + 4), 0), 0, u2_to_d1(c309_i32(q + 12), 1));
}
/* C328 round 3 (5): body dents. Driver 1 deforms a car only when its GlobalTimeStep sees the car's dent request byte +0x12F
 * (set by its collision code; GlobalTimeStep 0x8001D328: every 4th frame per car, DentCar(car) then +0x12F = 0). A puppet's
 * damage words come from the track, so its body stayed as Driver 1's own knocks left it. Here the request is set whenever
 * the recorded damage changes (CHI_C328C): Driver 1's own DentCar (0x8003E6A0, with C42D's Driver 2 texture rule) dents the
 * body from Driver 2's zone damage over the converter's zone rows (Driver 2's .DEN data), as Driver 2's DentCar (denting.c)
 * does on its damage. */
static int32_t s_c328d_last[25][6];
static void c328_dentcar(uint32_t k) {
    uint32_t a = U2_CAR(k);
    int same = 1;
    for (uint32_t z = 0; z < 6u; z++) {
        int32_t d = (int32_t)psx_mod_read_word(a + 0x114u + 4u * z);
        same &= d == s_c328d_last[k][z]; s_c328d_last[k][z] = d;
    }
    if (!same) psx_mod_write_byte(a + 0x12Fu, 1u);
}
static void c309_pose(uint32_t k, const uint8_t* q) {
    uint32_t a = U2_CAR(k);
    int32_t x = u2_to_d1(c309_i32(q + 4), 0), z = u2_to_d1(c309_i32(q + 12), 1);
    int32_t y = (int32_t)lround(c309_i32(q + 8) * (s_d2sf_scale / 65536.0)) + s_c309_yoff;
    { int32_t ky = c363_demo_yoff(k); if (ky != INT32_MIN) y += ky - s_c309_yoff; }   /* C363 (#117): K of this puppet's model */
    int32_t p[3] = { x, y, z };
    for (uint32_t i = 0; i < 3u; i++) { psx_mod_write_word(a + 0x18u + 4u * i, (uint32_t)p[i]); psx_mod_write_word(a + 0x24u + 4u * i, (uint32_t)(p[i] << 4)); }
    psx_mod_write_word(a + 0xC8u, (uint32_t)x); psx_mod_write_word(a + 0xD0u, (uint32_t)z);
    double m[9];
    for (int i = 0; i < 9; i++) {
        int r = i / 3, c = i % 3;
        double v = c309_i16(q + 16 + 2 * i) / 4096.0;
        if (r != 1) v = -v;                                   /* drawCarMat = where with rows 0 / 2 negated (handling.c 36-46) */
        m[i] = v;                                             /* Driver 1's car words share Driver 2's axes (y as Driver 2's) */
        psx_mod_write_half(a + 4u + 2u * (uint32_t)i, (uint16_t)(int16_t)lround(m[i] * 4096.0));
    }
    double tr = m[0] + m[4] + m[8], X, Y, Z, W;
    if (tr > 0) { double s = sqrt(tr + 1.0) * 2; W = 0.25 * s; X = (m[7] - m[5]) / s; Y = (m[2] - m[6]) / s; Z = (m[3] - m[1]) / s; }
    else if (m[0] > m[4] && m[0] > m[8]) { double s = sqrt(1.0 + m[0] - m[4] - m[8]) * 2; W = (m[7] - m[5]) / s; X = 0.25 * s; Y = (m[1] + m[3]) / s; Z = (m[2] + m[6]) / s; }
    else if (m[4] > m[8]) { double s = sqrt(1.0 + m[4] - m[0] - m[8]) * 2; W = (m[2] - m[6]) / s; X = (m[1] + m[3]) / s; Y = 0.25 * s; Z = (m[5] + m[7]) / s; }
    else { double s = sqrt(1.0 + m[8] - m[0] - m[4]) * 2; W = (m[3] - m[1]) / s; X = (m[2] + m[6]) / s; Y = (m[5] + m[7]) / s; Z = 0.25 * s; }
    if (W < 0) { X = -X; Y = -Y; Z = -Z; W = -W; }
    int32_t qq[4] = { (int32_t)lround(X * 4096), (int32_t)lround(Y * 4096), (int32_t)lround(Z * 4096), (int32_t)lround(W * 4096) };
    for (uint32_t i = 0; i < 4u; i++) psx_mod_write_word(a + 0x30u + 4u * i, (uint32_t)qq[i]);
    double sc = s_d2sf_scale / 65536.0;
    psx_mod_write_word(a + 0x40u, (uint32_t)(int32_t)lround(c309_i32(q + 68) * sc));
    psx_mod_write_word(a + 0x44u, (uint32_t)(int32_t)lround(c309_i32(q + 72) * sc));
    psx_mod_write_word(a + 0x48u, (uint32_t)(int32_t)lround(c309_i32(q + 76) * sc));
    for (uint32_t i = 0x4Cu; i < 0x58u; i += 4u) psx_mod_write_word(a + i, 0);   /* angular velocity: the pose is given */
    psx_mod_write_word(a + 0xF4u, (uint32_t)(int32_t)c309_i16(q + 34));
    psx_mod_write_word(a + 0xF8u, (uint32_t)(c309_i16(q + 66) & 4095));
    if (c328b_on() && k != 0u) {                                /* round 2: Driver 2's damage (zones 1:1, total scaled to Driver 1's max) */
        for (uint32_t i = 0; i < 6u; i++) psx_mod_write_word(a + 0x114u + 4u * i, (uint32_t)(int32_t)c309_i16(q + 52 + 2 * (int)i));
        uint32_t mx = psx_mod_read_half(U2_MAXDMG), tot = (uint32_t)(uint16_t)c309_i16(q + 50);
        uint32_t d1 = mx ? tot * mx / 20000u : 0u;            /* missions 400..403: maxDamage 20000 */
        psx_mod_write_half(a + 0x17Cu, (uint16_t)(d1 < mx ? d1 : mx));   /* (a full one burns as in Driver 2) */
        if (c328c_on()) c328_dentcar(k);                       /* round 3 (5): Driver 1's DentCar steps on the recorded damage */
    } else {
        for (uint32_t i = 0x114u; i < 0x12Cu; i += 4u) psx_mod_write_word(a + i, 0);   /* no Driver 1 damage: a puppet's knocks */
        psx_mod_write_half(a + 0x17Cu, 0);                    /* never wreck it (a wrecked car 0 = game over = the demo ends) */
    }
    psx_mod_write_word(a + 0x104u, (uint32_t)(int32_t)lround(c309_i32(q + 36) * sc));
    psx_mod_write_word(a + 0x108u, (uint32_t)(int32_t)lround(c309_i32(q + 40) * sc));
}
/* C328 (#103) camera check: at the start of the world draw (world_renderer 0x800307FC, after Driver 1's camera switch) the
 * camera words Driver 1 draws with vs the recorded Driver 2 camera of the track frame on screen. Counted every frame of a
 * demo; the summary line at the demo end (runner c309_demo reads it): frames, exact, and per field the mismatches. Test
 * aid CHI_C309_CAMLOG=1 also prints the first 30 mismatching frames. */
static int s_c309c_n, s_c309c_ok, s_c309c_pos, s_c309c_ang, s_c309c_zoom, s_c309c_mode, s_c309c_logged;
static void c309_cam_reset(void) { s_c309c_n = s_c309c_ok = s_c309c_pos = s_c309c_ang = s_c309c_zoom = s_c309c_mode = s_c309c_logged = 0; }
static void c309_cam_check(void) {
    static int last = -1;
    if (s_c309_run < 0 || s_c309_frame < 1) return;
    if (s_c309_frame == last && s_c309_hold_left == 0) return;      /* world_renderer runs many times per frame: once */
    last = s_c309_frame;
    const uint8_t* f = c309_frame_ptr(&s_c309_trk[s_c309_run], s_c309_frame);
    double sc = s_d2sf_scale / 65536.0;
    int32_t want[3] = { u2_to_d1(c309_i32(f + 4), 0), (int32_t)lround(c309_i32(f + 8) * sc), u2_to_d1(c309_i32(f + 12), 1) };
    int32_t got[3] = { (int32_t)psx_mod_read_word(0x8008A8F0u), (int32_t)psx_mod_read_word(0x8008A8F4u), (int32_t)psx_mod_read_word(0x8008A8F8u) };
    int16_t wa[3] = { c309_i16(f + 16), c309_i16(f + 18), c309_i16(f + 20) };
    int16_t ga[3] = { (int16_t)psx_mod_read_half(0x80096C48u), (int16_t)psx_mod_read_half(0x80096C4Au), (int16_t)psx_mod_read_half(0x80096C4Cu) };
    int wz = c309_i16(f + 22) < 256 ? 256 : c309_i16(f + 22), gz = (int32_t)psx_mod_read_word(0x800970E4u);
    int bp = 0, ba = 0, bz = wz != gz, bm = !c328_on() && psx_mod_read_byte(0x80096897u) != 5u;   /* (C328 sets mode 2 for the draw: hides car 0) */
    for (int i = 0; i < 3; i++) { if (got[i] != want[i]) bp = 1; if (((ga[i] - wa[i]) & 4095) != 0) ba = 1; }
    s_c309c_n++;
    if (!(bp | ba | bz | bm)) { s_c309c_ok++; return; }
    s_c309c_pos += bp; s_c309c_ang += ba; s_c309c_zoom += bz; s_c309c_mode += bm;
    static int lg = -1;
    if (lg < 0) { const char* e = getenv("CHI_C309_CAMLOG"); lg = e && *e == '1'; }
    if (lg && s_c309c_logged++ < 30)
        fprintf(stdout, "driver.chicago: C309CAM f%d view %d pos %d %d %d (want %d %d %d) ang %d %d %d (want %d %d %d) scr_z %d (want %d) mode %d\n",
                s_c309_frame, f[24], (int)got[0], (int)got[1], (int)got[2], (int)want[0], (int)want[1], (int)want[2], ga[0], ga[1], ga[2],
                wa[0], wa[1], wa[2], gz, wz, psx_mod_read_byte(0x80096897u));
}
static void c309_cam_summary(void) {
    if (!s_c309c_n) return;
    fprintf(stdout, "driver.chicago: C309CAM demo %d: %d frames, %d exact (%.1f %%), mismatches pos %d angle %d zoom %d mode %d\n",
            s_c309_trk[s_c309_run].demo, s_c309c_n, s_c309c_ok, 100.0 * s_c309c_ok / s_c309c_n, s_c309c_pos, s_c309c_ang, s_c309c_zoom, s_c309c_mode);
    fflush(stdout);
}
/* C328 fidelity fixes (CHI_C328, default OFF until tested): (a) Driver 2's in-car view (cameraview 2: the camera car's body is
 * not drawn, cars.c 1411 / cosmetic.c 361) = Driver 1's own rule for camera mode 2 with camera car 0 (DrawCar returns before
 * the body / wheels): set for the draw of a view-2 frame after Driver 1's camera switch kept our tripod words (mode 5 again
 * at the next post-physics write) */
static int c328_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C328"); v = !(e && *e == '0'); } return v; }   /* default ON since #103's window (11.11.), =0 = C309 as in probe 47 */
static void c309_draw_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    c335_frame();                                            /* C335: the cop light bar's per-city words (any level) */
    c336_frame();                                            /* C336: Driver 2's traffic-light cycle (D2 cities) */
    if (s_c309_run < 0) return;
    c309_cam_check();
    if (c665_live()) return;                                 /* C665: the camera words are Driver 2's records' (c665_camera) */
    if (c328_on() && s_c309_frame >= 1) {
        const uint8_t* f = c309_frame_ptr(&s_c309_trk[s_c309_run], s_c309_frame);
        if (f[24] == 2) {                              /* view 2: the camera car's body is not drawn (P2T: the player's puppet) */
            uint32_t cc = (c328_p2t() && s_c309_pslot >= 0 && s_c309_map[s_c309_pslot] > 0) ? (uint32_t)s_c309_map[s_c309_pslot] : 0u;
            /* C621 checkup (#197 round 4, CHI_C621_CAM=1): PLAYBACKCAMERA's in-car view can ride ANOTHER car (track camcar = its
             * Driver 2 slot: 401 slot 4 = 109 frames, 403 slot 1 = 260 frames); the hidden body must be that car's puppet, not the
             * player's (else the camera sits inside the other car's body = 'a cinematic camera not working') */
            if (c621_cam_on() && f[25] < 24u && (int)f[25] != s_c309_pslot && s_c309_map[f[25]] > 0) cc = (uint32_t)s_c309_map[f[25]];
            psx_mod_write_byte(0x80096897u, 2u); psx_mod_write_word(0x8009688Cu, cc);
        }
    }
}
static void c309_end(const char* why) {
    if (s_c309_run < 0) return;
    c309_cam_summary();                                      /* C328: the camera score of this run */
    c665_end();                                               /* C665 (#226) */
    for (int s = 0; s < 24; s++) s_c309_map[s] = 0;         /* the level ends: Driver 1 clears its records itself */
    if (s_c309_wx_save >= -1) { s_wx = s_c309_wx_save; s_wx_map = s_c309_wxmap_save; }
    fprintf(stdout, "driver.chicago: C309 demo %d ended at track frame %d (%s)\n", s_c309_trk[s_c309_run].demo, s_c309_frame, why);
    fflush(stdout);
    s_c309_run = -1;
    s_c621_ai = 0;                                            /* C621: the AI car ends with the demo */
    c129_set_demo_fast(-1);
    c129_set_demo_nopark(0);                                  /* C649 DRIVE */
    /* C622 (Infrastructure #197, probe 56 F37, CHI_C622=1, default OFF): the 'menu' end is seen at the first VSync with the demo
     * word 0 = FRONTEND already loaded its pages: the level's saved CLUTs / effect texels written back now land in the
     * frontend's VRAM (the slot-3 CLUT rows of 400's player model at (336..351, 244..246) = the menu picture's texel rows
     * 244..246: C341's 'stray write', runner c622_menu A/B with CHI_C328B=0). The level is gone: nothing to restore in VRAM
     * (the next level load uploads its own pages / CLUTs); only the host copies are dropped. PS1 path: the same rule. */
    int vram_ok = !(c622_on() && !strcmp(why, "menu"));
    if (!vram_ok) { fprintf(stdout, "driver.chicago: C622 demo VRAM restores skipped (level gone: borrowed CLUT rows / effect texels not written back)\n"); fflush(stdout); }
    c328p_restore(vram_ok);                                   /* C328 (1): the borrowed slot-3 CLUTs back */
    c328t_restore(vram_ok);                                   /* C328 round 3: Driver 1's effect textures back */
    memset(s_c328d_last, 0x7F, sizeof s_c328d_last);          /* round 3 (5): the next demo dents from scratch */
    if (c328_p2t()) psx_mod_write_word(0x80096874u, 0u);    /* (the next game start sets it again anyway) */
    c309_pal_off(); s_c309_pal = -1;
}
/* C328 round 2 (1): Driver 2's 5th car palette variant (ap.palette 5: 400's player). Driver 2's PALLET lump has base + 5
 * variants per car texture (civ_clut[..][..][palette], palette 1..5); the converter keeps 4 (polish_cars.palettes: Driver 1's
 * table 0x800BE9FC = base + 4 slots per texture). For a demo whose player uses variant 5 (and no traffic car of the player's
 * model uses variant 4 = Driver 1 palette word 5 - true for 400), the player's model's slot-3 CLUTs are recoloured in VRAM
 * with the 5th variant for the demo (restored at its end): its textures (the clean model's polygons, types 20..23: page /
 * texture), each found in the city's PALLET copy (assets/c309/pallet<level>.bin, made from the user's disc by make_tracks.py
 * pallets) by its 4 kept variants (nearest colours), variant 4 taken from there. The player is drawn with word 5. */
typedef struct { int32_t pal, tex, tp; uint16_t c[16]; } C328Pal;
static C328Pal* s_c328p; static int s_c328p_n = -1, s_c328p_level = -1;
static uint16_t s_c328p_save[64][16], s_c328p_new[64][16]; static uint32_t s_c328p_word[64]; static int s_c328p_k;
static void c328p_load(int level) {
    if (s_c328p_level == level) return;
    free(s_c328p); s_c328p = NULL; s_c328p_n = 0; s_c328p_level = level;
    char b[512]; const char* e = getenv("CHI_C309_DIR");
    snprintf(b, sizeof b, "%s/pallet%d.bin", e && *e ? e : ASSET_ROOT "c309", level);
    FILE* f = fopen(b, "rb");
    if (!f) return;
    char mg[4]; int32_t n = 0;
    if (fread(mg, 1, 4, f) == 4 && !memcmp(mg, "C3PL", 4) && fread(&n, 4, 1, f) == 1 && n > 0 && n < 4096) {
        s_c328p = (C328Pal*)calloc((size_t)n, sizeof(C328Pal));
        for (int i = 0; i < n; i++) {
            uint8_t r[44];
            if (fread(r, 1, 44, f) != 44) break;
            s_c328p[i].pal = c309_i32(r); s_c328p[i].tex = c309_i32(r + 4); s_c328p[i].tp = c309_i32(r + 8);
            for (int k = 0; k < 16; k++) s_c328p[i].c[k] = (uint16_t)c309_i16(r + 12 + 2 * k);
            s_c328p_n = i + 1;
        }
    }
    fclose(f);
}
static void c328p_read(uint32_t w, uint16_t* c) { int x = (int)(w & 0x3Fu) * 16, y = (int)(w >> 6) & 511; for (int k = 0; k < 16; k++) c[k] = gpu_vram_peek(x + k, y); }
static int c328p_dist(const uint16_t* a, const uint16_t* b) {
    int d = 0;
    for (int k = 0; k < 16; k++) for (int s = 0; s < 15; s += 5) { int x = (a[k] >> s) & 31, y = (b[k] >> s) & 31; d += (x - y) * (x - y); }
    return d;
}
/* apply for player model m (once per demo; again if the CLUTs were reloaded) */
static void c328p_apply(int level, int m) {
    c328p_load(level);
    if (s_c328p_n <= 0) return;
    if (s_c328p_k > 0) {                                        /* already: re-assert if VRAM changed */
        for (int i = 0; i < s_c328p_k; i++) {
            uint16_t c[16]; c328p_read(s_c328p_word[i], c);
            if (memcmp(c, s_c328p_new[i], 32)) vram_put((int)(s_c328p_word[i] & 0x3Fu) * 16, (int)(s_c328p_word[i] >> 6) & 511, 16, 1, s_c328p_new[i]);
        }
        return;
    }
    uint32_t mp = psx_mod_read_word(0x800A1AB0u + 4u * (uint32_t)m);
    if (mp && mp < 0x00200000u) mp |= 0x80000000u;
    if (mp >> 24 != 0x80u) return;
    uint32_t polys = psx_mod_read_word(mp + 0x14u), np = psx_mod_read_half(mp + 0xEu), first = psx_mod_read_word(0x800975CCu);
    if (polys && polys < 0x00200000u) polys |= 0x80000000u;
    static const uint8_t psize[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint16_t seen[128]; int ns = 0, done = 0, miss = 0;
    uint32_t q = polys;
    for (uint32_t i = 0; i < np && ns < 128; i++) {
        uint32_t t = psx_mod_read_byte(q) & 31u;
        if (t >= 20u && t <= 23u) {
            uint16_t pt = (uint16_t)(psx_mod_read_byte(q + 1u) | (psx_mod_read_byte(q + 2u) << 8));
            int dup = 0; for (int j = 0; j < ns; j++) dup |= seen[j] == pt;
            if (!dup) seen[ns++] = pt;
        }
        q += psize[t] ? psize[t] : 4u;
    }
    for (int j = 0; j < ns && s_c328p_k < 64; j++) {
        uint32_t page = seen[j] & 0xFFu, tex = seen[j] >> 8;
        if (page < first || page > first + 1u || tex >= 30u) continue;
        uint32_t base = 0x800BE9FCu + 600u * (page - first) + 20u * tex, w[4]; uint16_t v[4][16];
        for (int s = 0; s < 4; s++) { w[s] = psx_mod_read_word(base + 4u * (uint32_t)s) & 0xFFFFu; c328p_read(w[s], v[s]); }
        if (!w[3]) continue;
        int dup = 0; for (int i = 0; i < s_c328p_k; i++) dup |= s_c328p_word[i] == w[3];
        if (dup) continue;
        /* the Driver 2 texture whose variants 0..3 are nearest */
        int best = -1, bd = 1 << 30;
        for (int i = 0; i < s_c328p_n; i++) {
            if (s_c328p[i].pal != 0) continue;
            int d = 0;
            for (int s = 0; s < 4; s++) {
                int f = -1;
                for (int k = 0; k < s_c328p_n; k++) if (s_c328p[k].pal == s && s_c328p[k].tp == s_c328p[i].tp && s_c328p[k].tex == s_c328p[i].tex) { f = k; break; }
                d += f < 0 ? 1 << 20 : c328p_dist(s_c328p[f].c, v[s]);
            }
            if (d < bd) { bd = d; best = i; }
        }
        int v4 = -1;
        for (int k = 0; best >= 0 && k < s_c328p_n; k++) if (s_c328p[k].pal == 4 && s_c328p[k].tp == s_c328p[best].tp && s_c328p[k].tex == s_c328p[best].tex) v4 = k;
        if (v4 < 0 || bd > 16 * 4 * 3) { miss++; continue; }
        s_c328p_word[s_c328p_k] = w[3];
        memcpy(s_c328p_save[s_c328p_k], v[3], 32);
        memcpy(s_c328p_new[s_c328p_k], s_c328p[v4].c, 32);
        vram_put((int)(w[3] & 0x3Fu) * 16, (int)(w[3] >> 6) & 511, 16, 1, s_c328p[v4].c);
        s_c328p_k++; done++;
    }
    fprintf(stdout, "driver.chicago: C328 palette 5 for model %d: %d textures, %d recoloured, %d not found\n", m, ns, done, miss);
    fflush(stdout);
}
static void c328p_restore(int vram) {
    for (int i = 0; vram && i < s_c328p_k; i++) vram_put((int)(s_c328p_word[i] & 0x3Fu) * 16, (int)(s_c328p_word[i] >> 6) & 511, 16, 1, s_c328p_save[i]);
    s_c328p_k = 0;
}
/* C497 (Infrastructure #173 18.11., user probe 54 snapshot 25 = demo 400 f262: "spectator camera too high above the car
 * instead of its centre"): the D2 demos' tripod shots (track view 1 / 5) keep Driver 2's recorded angles (#103: framing =
 * REDRIVER2 every frame), and those replay cameras hold a FIXED pitch: at 400 f262 the camera stands level with the car's origin
 * (139 vs 136 up) and looks 9.6 degrees UP (vx -109), so the car sits in the lower third under a screen of buildings / sky.
 * USER RULE BEYOND DRIVER 2 (Driver 1's camera feel wins): Driver 1's own replay tripods track the car (FUN_8003D4D0 with
 * tracking: aimed at the car's origin). CHI_C497=1: in a tripod frame the pitch is re-aimed at the followed player puppet's
 * origin (Driver 2's own aim formula, camera.c PointAtTarget: vx = 1024 - ratan2(d, dy)), the recorded yaw / position / zoom
 * stay; frames whose recorded yaw looks more than 45 degrees away from the player (a shot of another car / place) are left as
 * recorded. Runtime, default OFF; host-only like C309 (M8 row). */
static int c497_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C497"); v = e && *e == '1'; } return v; }
static void c497_aim(const uint8_t* f) {
    if (!c497_on() || (f[24] != 1 && f[24] != 5)) return;
    uint32_t k = (c328_p2t() && s_c309_pslot >= 0 && s_c309_map[s_c309_pslot] > 0) ? (uint32_t)s_c309_map[s_c309_pslot] : 0u;
    double cx = (int32_t)psx_mod_read_word(0x8008A8F0u), cy = (int32_t)psx_mod_read_word(0x8008A8F4u), cz = (int32_t)psx_mod_read_word(0x8008A8F8u);
    double tx = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u), ty = -(double)(int32_t)psx_mod_read_word(U2_CAR(k) + 0x1Cu),
           tz = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u);   /* car y is up-positive, the camera words y-down */
    double dx = tx - cx, dy = ty - cy, dz = tz - cz, d = sqrt(dx * dx + dz * dz);
    if (d < 1.0) return;
    const double u = 4096.0 / 6.283185307179586;
    int yaw = (int)lround(-atan2(dx, dz) * u) & 4095, ryaw = c309_i16(f + 18) & 4095;
    int dyaw = ((yaw - ryaw + 2048) & 4095) - 2048;
    if (dyaw > 512 || dyaw < -512) return;
    int vx = (1024 - (int)lround(atan2(d, dy) * u)) & 4095;
    psx_mod_write_half(0x80096C48u, (uint16_t)vx);
    static int lg;
    if (lg++ < 6) { fprintf(stdout, "driver.chicago: C497 demo tripod pitch %d -> %d (car %.0f away, %.0f below the camera)\n", c309_i16(f + 16), vx, d, dy); fflush(stdout); }
}
/* C621 round 6 sound (CHI_C621_SND=1, default OFF): the recorded demo's crashes. Driver 2 sounds every impact of the player >= 25
 * (REDRIVER2 gamesnd.c CollisionSound: Start3DSoundVolPitch(chan, SOUND_BANK_SFX, 4 / 5 / 6, car position, -2750,
 * impact % 1024 + 3584)); the puppet never collides in Driver 1's physics, so Driver 1 keys its crash only where car 0's
 * posed motion happens to trip its own threshold (400: 3 crashes of 8 damage steps, 401: 1 of 5 - sound log CHI_C621_SNDLOG).
 * Here: a recorded damage rise >= 100 of the player puppet in one track frame keys Driver 1's crash sample (SFX bank 0 s0) on
 * channel 2's voice at the puppet's position (Driver 1's 3D volume FUN_8004E67C from the listener, Driver 2's -2750 / pitch
 * rule; C581's key-on path, position = the puppet), unless channel 2 was keyed within 2 frames. Host-only like C581 (M8: the
 * same check in guest code at the demo's sound update). */
static int c621_snd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C621_SND"); v = e && *e == '1'; } return v; }
static int s_c649_crash_lastf = -100;                       /* C649: was a function static -> after a demo every crash up to the
                                                               * last demo's last crash frame + 2 was swallowed (reset per demo) */
static void c621_crash(uint32_t car, uint32_t impact) {
#define lastf s_c649_crash_lastf
    if (s_c309_frame - lastf < 3) return;
    uint32_t mask = psx_mod_read_word(0x800BD498u + 0x84u * 2u) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    uint32_t addr = psx_mod_read_word(SFX_TAB), size = psx_mod_read_word(SFX_TAB + 4u), rate = psx_mod_read_word(SFX_TAB + 12u);
    if (!addr || !size || !rate || v >= 24u) return;
    int32_t lx = (int32_t)psx_mod_read_word(0x800BDCD8u), ly = (int32_t)psx_mod_read_word(0x800BDCDCu), lz = (int32_t)psx_mod_read_word(0x800BDCE0u);
    int64_t dx = (int32_t)psx_mod_read_word(car + 0x18u) - lx, dy = -(int32_t)psx_mod_read_word(car + 0x1Cu) + ly, dz = (int32_t)psx_mod_read_word(car + 0x20u) - lz;
    int32_t d = (int32_t)sqrt((double)(dx * dx + dy * dy + dz * dz));
    if (d < 0x400) d = 0x400;
    int32_t f = 0x914000 / (d + 0x514), vv = (f * (10000 - 2750)) >> 12;
    if (vv < 0) vv = 0; else if (vv > 10000) vv = 10000;
    uint32_t out = (uint32_t)(((vv + (vv >> 7) + (vv >> 3) + (vv >> 1)) * (int32_t)psx_mod_read_word(0x80096C7Cu)) >> 14);
    if (out > 0x3FFFu) out = 0x3FFFu;
    uint32_t pitch = impact % 1024u + 3584u, p = rate * pitch / 44100u, per = (rate * pitch >> 12) / 60u;
    if (p > 0x3FFFu) p = 0x3FFFu;
    uint32_t ch2 = 0x800BD498u + 0x84u * 2u;
    spu_write(v < 16u ? 0x1F801D8Cu : 0x1F801D8Eu, 1u << (v & 15u));
    psx_mod_write_word(ch2 + 0x5Cu, 0u); psx_mod_write_byte(ch2 + 0x40u, 0u);
    psx_mod_write_half(ch2 + 0x42u, (uint16_t)(per ? (size * 2u / per > 0xFFFFu ? 0xFFFFu : size * 2u / per) : 60u));
    psx_mod_write_word(ch2 + 0x1Cu, addr);
    uint32_t vr = 0x1F801C00u + 16u * v;
    spu_write(vr + 0u, out); spu_write(vr + 2u, out); spu_write(vr + 4u, p); spu_write(vr + 6u, (addr >> 3) & 0xFFFFu);
    spu_write(v < 16u ? 0x1F801D88u : 0x1F801D8Au, 1u << (v & 15u));
    lastf = s_c309_frame;
#undef lastf
    fprintf(stdout, "driver.chicago: C621 f%d crash sound (damage +%u, vol %u, pitch %u)\n", s_c309_frame, (unsigned)impact, (unsigned)out, (unsigned)pitch);
}
/* C649 SND: the demo car's own crashes after the takeover (Driver 1 keys channel 2 only for car 0's hits; the AI car is a traffic
 * record): a rise of its Driver 1 damage zones (+0x114..+0x128; the total +0x17C is held at 0 by C621) of >= 100 in one frame
 * keys the crash sample like the recorded crashes (Driver 2 CollisionSound rule, c621_crash) */
static int32_t s_c649_zsum = -1;
static void c649_ai_crash(void) {
    if (!c649_snd_on() || !s_c621_ai) { s_c649_zsum = -1; return; }
    uint32_t car = U2_CAR((uint32_t)s_c621_k); int32_t z = 0;
    for (uint32_t o = 0x114u; o < 0x12Cu; o += 4u) z += (int32_t)psx_mod_read_word(car + o) & 0xFFFF;
    if (s_c649_zsum >= 0 && z - s_c649_zsum >= 100) c621_crash(car, (uint32_t)(z - s_c649_zsum));
    s_c649_zsum = z;
}
static void c309_apply(int i, int post) {
    C309Trk* t = &s_c309_trk[s_c309_run];
    const uint8_t* f = c309_frame_ptr(t, i);
    int nc = f[26];
    uint8_t seen[24] = { 0 };
    for (int c = 0; c < nc; c++) {
        const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c;
        int slot = q[0];
        if (slot >= 24) continue;
        seen[slot] = 1;
        if (c649_traffic_live() && q[1] != 1) continue;      /* C649 TRAFFIC: the civ driver has the cars */
        if (q[1] == 1) {                                       /* the player's car = Driver 1's car 0 */
            if (!s_c309_yset) {                               /* car-origin height: Driver 1 y = Driver 2 y x 1.32 + K (K ~ 90 measured:
                                                               * Chicago 400 / 401 95 / 73, Havana 402 / 403 88 at the level start) */
                const char* e = getenv("CHI_C309_YOFF");
                s_c309_yoff = e && *e ? atoi(e) : 90;
                s_c309_yset = 1;
                fprintf(stdout, "driver.chicago: C309 car height offset %d (Driver 1 start y %d, Driver 2 y %d x 1.32 = %d)\n", (int)s_c309_yoff,
                        (int)psx_mod_read_word(U2_CAR0 + 0x1Cu), (int)c309_i32(q + 8), (int)lround(c309_i32(q + 8) * (s_d2sf_scale / 65536.0)));
            }
            s_c309_pal = 1 + q[3];
            if (post) {                                       /* C649 SND: Driver 2's CheckCarEffects skidsound of the recorded player:
                                                               * wheelspin (ControlCarRevs holds revs at 20160 in gear 0 with thrust) ->
                                                               * 13000; else wheelforces.c rear_vel = |oldSpeed / 64 x slidevel / 64| (the
                                                               * rear axle's side velocity: recorded linear velocity across the heading
                                                               * minus the yaw rate x 200) > 15000 -> (rear_vel - 11100) / 2 + 1 */
                int spin = c309_i16(q + 44) == 20160 && q[48] == 0 && c309_i16(q + 46) > 0 && q[49] == 0;
                int dh = c309_i16(q + 66) & 4095;
                double a = dh * 6.283185307179586 / 4096.0, w = 0.0;
                if (s_c649_lasth >= 0) w = (((dh - s_c649_lasth + 2048) & 4095) - 2048) * 6.283185307179586 / 4096.0;
                s_c649_lasth = dh;
                double lat = c309_i32(q + 68) * cos(a) - c309_i32(q + 76) * sin(a) - w * 200.0 * 4096.0;
                int32_t sp = c309_i32(q + 40); if (sp < 0) sp = -sp;
                int32_t os = (sp * 3) >> 1; os = os < 32 ? os * -72 + 3696 : 1424 - os;
                int32_t rv = (int32_t)fabs((double)(os / 64) * (double)((int32_t)lat / 64));
                s_c649_d2skid = spin ? 13000 : rv > 15000 ? (rv - 11100) / 2 + 1 : 0;
                if (s_c649_d2skid > 13000) s_c649_d2skid = 13000;
                s_c649_spin = spin;
            }
            if (post && c621_snd_on() && !s_c621_ai && s_c309_pslot >= 0 && s_c309_map[s_c309_pslot] > 0) {   /* C621: the recorded crash */
                int32_t dm = (uint16_t)c309_i16(q + 50);
                if (s_c649_lasti >= 0 && i == s_c649_lasti + 1 && dm - s_c649_lastd >= 100) c621_crash(U2_CAR((uint32_t)s_c309_map[s_c309_pslot]), (uint32_t)(dm - s_c649_lastd));
                if (i != s_c649_lasti) { s_c649_lastd = dm; s_c649_lasti = i; }
            }
            s_c309_pslot = slot;
            if (s_c621_ai) { c621_car0(); continue; }        /* C621 AI: car 0 follows the AI car (its record = the player slot's) */
            if (post) c328b_post_shift(0, q);
            c309_pose(0, q);
            if (!post && !c328b_on()) c328_still(0);
            if (!c328_p2t()) continue;
            /* C328 (d) test CHI_C328_P2T=1: the player is drawn by a traffic record (its Driver 2 model + paint, like
             * Driver 2's own palettised cars); car 0 stays at its x / z for the streaming but 30000 above, hidden */
            psx_mod_write_word(U2_CAR0 + 0x1Cu, psx_mod_read_word(U2_CAR0 + 0x1Cu) - 30000u);
            psx_mod_write_word(U2_CAR0 + 0x28u, psx_mod_read_word(U2_CAR0 + 0x1Cu) << 4);
        }
        int k = s_c309_map[slot];
        if (k && (psx_mod_read_byte(U2_REC(k - 1) + 1u) == 0 || psx_mod_read_byte(U2_REC(k - 1)) + 1 != k)) {   /* Driver 1 took it */
            if (c649_log_on())                                 /* C649 test aid: Driver 1 freed / re-used a puppet's record */
                fprintf(stdout, "driver.chicago: C649T f%d slot %d car %d taken by Driver 1 (state %u, rec %u) ai %d\n", i, slot, k,
                        (unsigned)psx_mod_read_byte(U2_REC(k - 1) + 1u), (unsigned)psx_mod_read_byte(U2_REC(k - 1)), s_c621_ai);
            k = 0;
        }
        if (!k) {
            static const int8_t type_of[4] = { 1, 2, 3, 0 };   /* resident slot -> car type (missions 400..403: residentModels 1 2 3 0 10) */
            int model = q[2] < 4 ? u2_resident_of(type_of[q[2]]) : 5;   /* type -> Driver 1 model (type + 1; cop = 1), special 5 */
            int pal = (model >= 1 && model <= 4) ? (q[3] < 5 ? 1 + q[3] : 5) : 0;   /* Driver 2 ap.palette 0 base, 1..4 variants = Driver 1 1 / 2..5 (civ_clut[..][..][palette]); a 5th variant (the player's 5) is not in our tables: the 4th */
            k = c309_make(model, pal);
            s_c309_map[slot] = (int8_t)k;
            if (!k) continue;
            if (c309_log()) fprintf(stdout, "driver.chicago: C309 f%d slot %d (ct %d, D2 model %d, palette %d) -> car %d model %d\n", i, slot, q[1], q[2], q[3], k, model);
        }
        if (s_c621_ai && k == s_c621_k) continue;            /* C621: the AI drives it (physics on, lights by Driver 1) */
        if (post) c328b_post_shift((uint32_t)k, q);
        c309_pose((uint32_t)k, q);
        if (post && c328b_on() && q[1] == 1 && q[3] == 5) c328p_apply(t->level, psx_mod_read_byte(U2_CAR(k) + 2u));   /* (1) palette 5 */
        if (c328b_on()) {                                      /* round 2: a pursuing cop (D2 control type 3) = Driver 1's lit cop state 9 */
            uint32_t rec = U2_REC(k - 1); int cop = q[1] == 3 && psx_mod_read_byte(rec + 0x10u) == 1u;
            psx_mod_write_byte(rec + 1u, (uint8_t)(cop ? 9u : 1u));
            psx_mod_write_byte(U2_CAR(k) + 0x12Eu, (uint8_t)(cop ? 1u : 0u));
        }
        if (!post && !c328b_on()) c328_still((uint32_t)k);
        if (c328_on()) {                                       /* C328 (e) Driver 2's lights (track fx: CivCarFX / the player + cop rule)
                                                                * -> Driver 1's AI light fields as C129: +0x15 brake, +0x17 0x10 / 0x20 indicators */
            uint32_t rec = U2_REC(k - 1); int fx = c309_i16(q + 64);
            psx_mod_write_byte(rec + 0x15u, (uint8_t)(fx & 1));
            uint8_t fl = (uint8_t)(psx_mod_read_byte(rec + 0x17u) & ~0x31u);
            if (fx & 2) fl |= 0x10u; else if (fx & 4) fl |= 0x20u;
            if (c328c_on()) {                                  /* round 3 (3): Driver 2's headlights (track fx 16: cars.c gLightsOn rule).
                                                                * Driver 1 draws none for a parked record (state 1: AddFrontLights
                                                                * 0x80046234 returns) -> state 10 (AI handler empty, as C129's cars) */
                uint8_t st = psx_mod_read_byte(rec + 1u);
                if (st == 1u || st == 10u) psx_mod_write_byte(rec + 1u, (fx & 16) ? 10u : 1u);
                fl = (uint8_t)((fl & ~0x40u) | ((fx & 16) ? 0x40u : 0u));
            }
            psx_mod_write_byte(rec + 0x17u, fl);
        }
    }
    for (int s = 0; s < 24; s++)
        if (s_c309_map[s] && !seen[s] && !c649_traffic_live()) {
            if (post && c649_log_on()) {                       /* C649 test aid: a puppet leaving the track near the camera */
                uint32_t vc = U2_CAR((uint32_t)s_c309_map[s]);
                double dx = (int32_t)psx_mod_read_word(vc + 0x18u) - (double)(int32_t)psx_mod_read_word(0x8008A8F0u);
                double dz = (int32_t)psx_mod_read_word(vc + 0x20u) - (double)(int32_t)psx_mod_read_word(0x8008A8F8u);
                if (dx * dx + dz * dz < 8000.0 * 8000.0)
                    fprintf(stdout, "driver.chicago: C649V f%d slot %d car %d freed %.0f from the camera (ai %d)\n", i, s, s_c309_map[s], sqrt(dx * dx + dz * dz), s_c621_ai);
            }
            c309_free(s_c309_map[s]); s_c309_map[s] = 0;
        }
    if (post && c328_p2t() && !s_c621_ai && s_c309_pslot >= 0 && s_c309_map[s_c309_pslot] > 0) {
        /* C328 (f) the player puppet's shadow = the player's: Driver 1 draws a car's shadow through its 4 wheel ground points
         * (+0x88 / 98 / A8 / B8); car 0 (same x / z / heading, hidden above) gets them from the player physics' ground probe
         * with the player car's box; a parked AI record keeps an AI box and points the physics does not refresh every frame
         * (runner: a black trapezoid beside the car, Havana night 403 f572) */
        uint32_t pk = U2_CAR((uint32_t)s_c309_map[s_c309_pslot]);
        for (uint32_t o = 0x88u; o < 0xC8u; o += 4u) psx_mod_write_word(pk + o, psx_mod_read_word(U2_CAR0 + o));
    }
    if (c328_p2t()) psx_mod_write_word(0x80096874u, 1u);    /* C328 P2T: car 0 not drawn (DrawCar body / wheels + its shadow skip car 0
                                                               * while 0x80096874 = 1, Driver 1's flag of the Training levels 0xAA / 0xAD) */
    if (c649_cops_live()) {                                   /* C649 COPS: the recorded pursuit goes on after the takeover */
        psx_mod_write_word(0x800976F8u, 1u); psx_mod_write_word(0x80097760u, 0);
        if ((int32_t)psx_mod_read_word(0x80097708u) < 0x1000) psx_mod_write_word(0x80097708u, 0x1000u);
        psx_mod_write_word(0x80097744u, 0u); psx_mod_write_word(0x8009770Cu, 2u);
    } else {
    psx_mod_write_word(0x800976F8u, 0);                       /* cops off (Driver 2's demos: no felony pursuit of the puppet) */
    psx_mod_write_word(0x80097760u, 0);
    }
    if (post && s_c621_ai) c621_camera(f);                   /* C621: the AI car's tripods */
    else if (post) {                                         /* the camera of this frame (drawn next) */
        double sc = s_d2sf_scale / 65536.0;
        psx_mod_write_word(0x8008A8F0u, (uint32_t)u2_to_d1(c309_i32(f + 4), 0));
        psx_mod_write_word(0x8008A8F4u, (uint32_t)(int32_t)lround(c309_i32(f + 8) * sc));
        psx_mod_write_word(0x8008A8F8u, (uint32_t)u2_to_d1(c309_i32(f + 12), 1));
        psx_mod_write_half(0x80096C48u, (uint16_t)c309_i16(f + 16));
        psx_mod_write_half(0x80096C4Au, (uint16_t)c309_i16(f + 18));
        psx_mod_write_half(0x80096C4Cu, (uint16_t)c309_i16(f + 20));
        psx_mod_write_word(0x800970E4u, (uint32_t)(int32_t)c309_i16(f + 22));
        psx_mod_write_byte(0x80096897u, 5u);                  /* tripod, FUN_8003D4D0(.., 0) */
        psx_mod_write_byte(0x80097658u, 0u);                  /* no tracking: the given angles stay */
        c497_aim(f);
    }
}
static int c309_alive(void) {
    if (s_c309_run < 0) return 0;
    if (psx_mod_read_word(0x80096844u) != 1u || !chicago_active()) { c309_end("demo word / level"); return 0; }
    return 1;
}
/* test aid CHI_C309_HOLD="n1,n2,..": the playback stands at each listed track frame for CHI_C309_HOLDF game frames (default
 * 90; the demo length moves on with it) and logs 'C309 HOLD f<n>' - the runner's screenshot moments (c309_demo) */
static int c309_hold_at(int i) {
    const char* e = getenv("CHI_C309_HOLD");
    while (e && *e) { if (atoi(e) == i) return 1; e = strchr(e, ','); if (e) e++; }
    return 0;
}
/* C328 (6) Chicago's bridge leaves: C235's timers = Driver 2's (event.c SetUpEvents offsets + one tick per frame; the demo's
 * recorded timers equal ours at the same frame: 400 f1239 leaf 0 1015 / leaf 2 5111) when the frame counts agree: Driver 1's
 * frame counter starts one frame behind CameraCnt, and the runner's holds (test aid) let it run on: both taken out here */
static int32_t c309_bridge_shift(void) { return (s_c309_run >= 0 && c328b_on()) ? 1 - s_c309_held : 0; }
/* C621 (Infrastructure #197, probe 56 F36 'demos still get stuck'; CHI_C621_TRIM=1, default OFF, BEYOND DRIVER 2 = user decision):
 * the tracks are REDRIVER2's replay of ATTRACT.40N (#103), and that replay leaves the original pad stream: the recorded player
 * stands against a wall / car with the throttle on for long stretches (track analysis: 400 from f750 (4 runs, 81..212 frames),
 * 401 from f786 (7 runs up to f2216), 402 from f1553, 403 from f906) - a PS1 demo would not (the pads were made for the PS1
 * traffic; REDRIVER2's civ traffic / pings differ: replays.c IsPingInfoAvailable [A] gates the ping buffer, the attract files hold
 * none). With the switch the demo ends 1 s into the first stall of >= 2 s (Driver 1's own end rule: the frame word at frame 1),
 * like a pad press would; the menu comes back as after any demo end. 0 = the whole recording (Driver 2's RecordingEnd). */
static int c621_trim_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C621_TRIM"); v = e && *e == '1'; } return v; }
/* the first track frame of the recorded player's first stall of >= 60 frames (speed <= 2 with the throttle on), else -1 */
static int c621_stall(const C309Trk* t) {
    int run = 0;
    for (int i = 1; i <= t->nframes; i++) {
        const uint8_t* f = c309_frame_ptr(t, i); int stuck = 0;
        for (int c = 0; c < f[26]; c++) {
            const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c;
            if (q[0] != 0) continue;                                  /* Driver 2 slot 0 = the player */
            int32_t sp = c309_i32(q + 40); int16_t th = c309_i16(q + 46);
            stuck = sp >= -2 && sp <= 2 && th != 0;
        }
        run = stuck ? run + 1 : 0;
        if (run >= 60) return i - 59;
    }
    return -1;
}
/* ---- C621 AI (Infrastructure #197 round 2, Strategy / user 21.11.: "have their AI fleshed out like you already fixed in missions";
 * CHI_C621_AI=1, default OFF). Before the recording's first stall the player puppet (C328 P2T: the visible player = a Driver 1
 * traffic record, car 0 hidden above for the streaming) is handed to Driver 2's lead AI - the C129 core that drives the mission
 * chase cars (leadai.c FreeRoamer + ProcessCarPad, u2_plugin.c #90): the record goes to C129_STATE (Driver 1 physics on, its
 * handler empty), leadai.c's controls are written before every physics step, the car starts from the puppet's exact pose and
 * velocity (no jump); car 0 follows it for the streaming and the engine sound; the camera keeps Driver 2's tripod style
 * (the recorded tripod stays and is re-aimed at the car, camera.c PointAtTarget's formula; a new tripod ahead of the car when it
 * leaves the shot). LEAD_PARAMETERS = the city's lead mission's ROUTE_INFO (MISSIONS.BLK: Havana M14 with its junction words;
 * the attract missions 400-403 carry none, Chicago has no lead mission -> M14's values, no junction words). The demo then runs
 * to Driver 2's RecordingEnd. If the AI cannot start (no road data / MISSIONS.BLK / no puppet record) CHI_C621_TRIM's rule ends
 * the demo instead. Host-only parts: as #90's lead AI (the core builds for mipsel, M8). */
static int c621_ai_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C621_AI"); v = e && *e == '1'; } return v; }
static int s_c621_take = -1, s_c621_failed, s_c621_civ;
/* round 4 (Strategy 22.11., D2 functions first): CHI_C621_CIV=1 -> the demo car is driven by C129's civilian lane driver
 * (civ_ai.c, the traffic core) instead of leadai.c: driver_chicago.c's C129 phase-3 frame runs during the demo for this car only
 * (c129_mode SHARED EDIT, inert when off); it is adopted where it stands (c129_resync = InitCivState at its spot) */
static int c621_civ_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C621_CIV"); v = e && *e == '1'; } return v; }
static int c621_civ_live(void) { return s_c621_ai && s_c621_civ; }
static int c621_civ_car(void) { return s_c621_k; }
/* C649 TRAFFIC (#212, user probe 58: "sometimes cars disappear"; CHI_C649_TRAFFIC=1 with CHI_C649 + CHI_C621_AI + CHI_C621_CIV,
 * default OFF). After the takeover the recording no longer fits the scene: its cars keep REDRIVER2's paths around the stalled
 * recorded player, and once the demo car drove off Driver 1's despawner freed those puppet records far from car 0 (which follows
 * the demo car) every frame while c309_apply re-made them (runner c649_demo, 'C649T': 401 / 402 / 403 from f898 / f1138 / f1502,
 * up to 800 frames per slot) = cars blinking out of the picture, and no new traffic ever came where the demo car drives.
 * Driver 2's demos have no recorded traffic at all: civ_ai.c (PingInCivCar / PingOutCar / CivControl) makes it every frame from
 * the fixed seed. With the switch, at the takeover every recorded car is handed to C129's civ driver where it stands
 * (c129_resync = InitCivState at its spot, as the demo car; a car with no lane under it stays a parked Driver 1 car), the
 * recording stops posing cars, and the C129 phase-3 frame runs as in Take a Ride (PingIn round the demo car, Driver 2's ping-out
 * distance, C451's out-of-view rule) - SHARED EDIT driver_chicago.c (two conditions, inert when off). Recorded pursuit cops
 * become patrol cars (their chase target was the recorded car) - flagged. Host-only like C129 (M8: the C129 core builds for mipsel). */
/* C649 DRIVE (#212, user probe 58: "the script just stops"; CHI_C649_DRIVE=1 with CHI_C621_CIV, default OFF): the demo car is
 * Driver 2's PLAYER in the original demo (its pads, no civ rules), but C129's civ driver stopped it like a civilian: 400 stood
 * 300+ frames at a light (C129 ctrl 1 = WAIT_TRAFFIC_LIGHT), and civ_ai.c's 'try parking it' (Random2) can park it for good.
 * With the switch the demo car never parks and does not wait at traffic lights (c129_plugin.cpp c129_set_demo_nopark, SHARED
 * EDIT additive); yields and the obstacle checks stay. Beyond Driver 2's civ rules (= its player), flagged. */
static int c649_drive_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C649_DRIVE"); v = e && *e == '1'; } return v; }
extern void c129_set_demo_nopark(int on);
static int c649_traffic_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C649_TRAFFIC"); v = e && *e == '1'; } return v; }
static int s_c649_traffic;
static uint8_t s_c649_kept[23];                               /* cars with no lane under them at the takeover: retried each frame (90) */
static int c649_traffic_live(void) { return s_c621_ai && s_c621_civ && s_c649_traffic; }
/* C649 COPS (#212 round 2, Strategy 23.11.: "in Driver 2's demos the cops chase"; CHI_C649_COPS=1 with CHI_C649_TRAFFIC, default
 * OFF). Driver 2's attract demos 402 / 403 hold a pursuit (track control type 3 from f598 / f767: cop_ai.c pursuit of the player);
 * after the takeover the recorded chase target (the recorded car) is gone. With the switch every recorded PURSUING cop puppet
 * (the track frame's control type 3) becomes a Driver 1 pursuit cop at the takeover: a cop slot (c261_make_cop = FUN_80063B74 +
 * FUN_8001548C, slots 1..4) and AI state 4 (the pursuit handler 0x80065424, siren +0x12E), which chases car 0 = the demo car's
 * x / z (C621 car 0 follows it). Per frame while the demo runs after that: cops on (0x800976F8 = 1) with the cop cap 0
 * (0x80097760: the director makes no new cops), felony held high and the pursuit 'seen' kept (Nightmare's words: 0x80097708 >=
 * 0x1000, 0x80097744 = 0, 0x8009770C = 2) so the chase never ends. Deterministic like the rest (Driver 1 code, the pinned seed).
 * Driver 2's own pursuit (cop_ai.c) is not ported in C129; Driver 1's pursuit handler is the cops' driver - flagged. Host-only (M8:
 * the same word writes in the guest demo step). */
static int c649_cops_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C649_COPS"); v = e && *e == '1'; } return v; }
static int s_c649_cops;
static int c649_cops_live(void) { return c649_traffic_live() && s_c649_cops > 0; }
/* a recorded car standing in a junction / off a lane at the takeover (c129_resync finds no lane there; 400: the car the recorded
 * player hit at f360, left across the crossing, blocked the demo car for the rest of the demo) is retried every frame for 90
 * frames as it rolls on (Driver 1's physics moves it); then it stays a parked Driver 1 car (Driver 1 despawns it far away) */
static void c649_traffic_retry(void) {
    if (!c649_traffic_live()) return;
    for (int k = 1; k <= 22; k++) {
        if (!s_c649_kept[k]) continue;
        uint32_t rec = U2_REC((uint32_t)k - 1u), car = U2_CAR((uint32_t)k);
        if (psx_mod_read_byte(rec + 1u) != 1u || psx_mod_read_byte(rec) + 1 != k) { s_c649_kept[k] = 0; continue; }
        int pos[3] = { c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), 0, c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1) };
        if (c129_resync(k, pos, (int)(psx_mod_read_word(car + 0xF8u) & 4095u))) {
            psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE); s_c3_mode[k - 1] = 2; s_c649_kept[k] = 0;
            fprintf(stdout, "driver.chicago: C649 f%d traffic: car %d handed to the civ driver (lane reached)\n", s_c309_frame, k); fflush(stdout);
        } else if (++s_c649_kept[k] > 90) s_c649_kept[k] = 0;
    }
}
static void c649_traffic_take(void) {
    int on = 0, kept = 0;
    memset(s_c649_kept, 0, sizeof s_c649_kept);
    s_c649_cops = 0;
    uint8_t pursuer[24] = { 0 };                              /* COPS: the slots Driver 2 drives as pursuit cops (track control type 3) */
    {
        const uint8_t* f = c309_frame_ptr(&s_c309_trk[s_c309_run], s_c309_frame > 0 ? s_c309_frame : 1);
        for (int c = 0; c < f[26]; c++) { const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c; if (q[0] < 24 && q[1] == 3) pursuer[q[0]] = 1; }
    }
    for (int sl = 0; sl < 24; sl++) {
        int k = s_c309_map[sl];
        if (k <= 0 || sl == s_c309_pslot || k == s_c621_k) continue;
        uint32_t rec = U2_REC((uint32_t)k - 1u), car = U2_CAR((uint32_t)k);
        if (!psx_mod_read_byte(rec + 1u) || psx_mod_read_byte(rec) + 1 != k) continue;
        if (c649_cops_on() && pursuer[sl] && psx_mod_read_byte(rec + 5u) == 0u && c261_make_cop(rec, car)) {
            psx_mod_write_byte(rec + 8u, 0u);                 /* COPS: a Driver 1 pursuit cop (state 4, siren) chasing the demo car */
            psx_mod_write_byte(rec + 1u, 4u); psx_mod_write_byte(car + 0x12Eu, 1u);
            s_c3_mode[k - 1] = 3; s_c649_cops++;
            continue;
        }
        psx_mod_write_byte(car + 0x12Eu, 0u);                 /* no siren (a recorded pursuit cop becomes a patrol car) */
        int pos[3] = { c3_d2((int32_t)psx_mod_read_word(car + 0x18u), 0), 0, c3_d2((int32_t)psx_mod_read_word(car + 0x20u), 1) };
        if (c129_resync(k, pos, (int)(psx_mod_read_word(car + 0xF8u) & 4095u))) {
            psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE); s_c3_mode[k - 1] = 2; on++;
        } else { psx_mod_write_byte(rec + 1u, 1u); s_c3_mode[k - 1] = 3; kept++; if (k <= 22) s_c649_kept[k] = 1; }
    }
    int pk = s_c309_pslot >= 0 ? s_c309_map[s_c309_pslot] : 0;
    memset(s_c309_map, 0, sizeof s_c309_map);
    if (s_c309_pslot >= 0) s_c309_map[s_c309_pslot] = (int8_t)pk;
    s_c649_traffic = 1;
    fprintf(stdout, "driver.chicago: C649 f%d traffic: %d recorded cars handed to Driver 2's civ driver, %d parked (no lane), %d pursuit cops chase the demo car; the recording poses no cars from now\n",
            s_c309_frame, on, kept, s_c649_cops);
    fflush(stdout);
}
static LEAD_SAVE s_c621_sv; static LEAD_PARAMETERS s_c621_lv; static const unsigned int* s_c621_jf; static int s_c621_nj;
static U2State s_c621_m;
static int32_t s_c621_cam[3]; static int s_c621_camset, s_c621_cuts;
static int c621_params(int level) {
    u2_blk_load();
    if (s_u2_blk_state != 1) return 0;
    if (s_c621_m.magic != U2_MAGIC && !u2_load(&s_c621_m, s_u2_blk, (uint32_t)s_u2_blk_n, 14, 3000)) return 0;
    int32_t r = u2_hdr(&s_c621_m)[H_ROUTE];
    if (r <= 0 || s_c621_m.strings_off + r + 4 + 4000 + (int32_t)sizeof(LEAD_PARAMETERS) > s_c621_m.data_len) return 0;
    const uint8_t* ri = s_c621_m.data + s_c621_m.strings_off + r;
    int nj; memcpy(&nj, ri, 4);
    if (nj < 0 || nj > 1000) return 0;
    s_c621_jf = level == 1 ? (const unsigned int*)(ri + 4) : NULL; s_c621_nj = level == 1 ? nj : 0;   /* M14 = Havana's junctions */
    memcpy(&s_c621_lv, ri + 4 + 4000, sizeof s_c621_lv);
    return 1;
}
static void c621_env(LEAD_ENV* env, const LEAD_CARDATA* cp) {
    memset(env, 0, sizeof *env);
    env->cell_boxes = u2_lead_cells;
    env->surface_index = c261_on() ? c261_road_in_cell : NULL;
    env->units_across_halved = s_d2sf_halfx; env->units_down_halved = s_d2sf_halfz;
    env->player_x = env->player_car_x = cp->hd.where.t[0]; env->player_z = env->player_car_z = cp->hd.where.t[2];
    env->player_car = -1;                                    /* no player to flee from / ram: the demo car drives on its own */
    env->camera_cnt = s_c309_frame;
    env->region_ok = 1;
    env->junction_flags = s_c621_jf; env->n_junction_flags = s_c621_nj;
    env->mirror_y_neg = 1;
}
static void c621_trim_now(const char* why) {                 /* the fallback: the demo ends 1 s from now (Driver 1's end word) */
    uint32_t lp = psx_mod_read_word(0x80097668u) | 0x80000000u, fc = psx_mod_read_word(0x800970D8u);
    if ((lp >> 24) == 0x80u) psx_mod_write_word(lp, fc + 30u);
    fprintf(stdout, "driver.chicago: C621 AI takeover not possible (%s): the demo ends (CHI_C621_TRIM rule)\n", why); fflush(stdout);
}
static void c621_start(void) {
    C309Trk* t = &s_c309_trk[s_c309_run];
    int k = (s_c309_pslot >= 0) ? s_c309_map[s_c309_pslot] : 0;
    s_c621_failed = 1;
    if (k <= 0 || !c328_p2t()) { c621_trim_now("no player puppet record"); return; }
    if (!s_d2sf) d2sf_load();
    u2_chase_assets(0);
    if (!s_d2sf || c129_city_sync() < 0 || !c621_params(t->level)) { c621_trim_now("no road data / lead parameters"); return; }
    if (c649_on()) {                                         /* C649: Driver 2's InitCivCars state at the takeover (CameraCnt 0) */
        for (int c = 1; c <= 22; c++) c129_release(c);
        c129_level_reset();
        memset(s_c3_mode, 0, sizeof s_c3_mode); memset(s_c3_last, 0, sizeof s_c3_last); memset(s_c3_pend, 0, sizeof s_c3_pend);
        s_c3_fc = 0xFFFFFFFFu; s_c3_seen = 0xFFFFFFFFu; s_c3_cam = 0;
        memset(&s_c621_sv, 0, sizeof s_c621_sv);
        fprintf(stdout, "driver.chicago: C649 demo %d f%d: C129 core reset (Driver 2 InitCivCars, CameraCnt 0), seed %08X\n", t->demo, s_c309_frame,
                (unsigned)psx_mod_read_word(0x80009010u));
    }
    LEAD_CARDATA cp; LEAD_COS cos; LEAD_ENV env;
    memset(&cp, 0, sizeof cp);
    u2_lead_read(k, -1, &cp, &cos);
    c621_env(&env, &cp);
    s_c621_civ = c621_civ_on();
    if (s_c621_civ) c129_set_demo_fast(k);                  /* round 5: D2's top speedLimits class for the demo car (c129_plugin.cpp) */
    c129_set_demo_nopark(s_c621_civ && c649_drive_on());     /* C649 DRIVE: no parking, no light waits for the demo car */
    if (!s_c621_civ) c129_lead_init(&s_c621_sv, &cp, &env, &s_c621_lv);
    uint32_t rec = U2_REC((uint32_t)k - 1u);
    psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
    s_c621_ai = 1; s_c621_k = k; s_c621_failed = 0; s_c621_camset = 0; s_c621_cuts = 0;
    s_c649_traffic = 0;
    if (s_c621_civ && c649_on() && c649_traffic_on()) c649_traffic_take();   /* C649 TRAFFIC: Driver 2's civ traffic from here */
    fprintf(stdout, "driver.chicago: C621 demo %d f%d: the AI takes the player car %d (road %#x, speed %d, %d junction words)\n",
            t->demo, s_c309_frame, k, s_c621_sv.l.currentRoad, cp.hd.speed, s_c621_nj);
    fflush(stdout);
}
/* before the physics step: leadai.c's controls for the demo car (u2_lead_frame's driving branch) */
static void c621_drive(void) {
    int k = s_c621_k;
    uint32_t car = U2_CAR((uint32_t)k), rec = U2_REC((uint32_t)k - 1u);
    LEAD_CARDATA cp; LEAD_COS cos; LEAD_ENV env;
    cp.ai.l = s_c621_sv.l;
    u2_lead_read(k, -1, &cp, &cos);
    c621_env(&env, &cp);
    /* round 3 rule (Strategy 22.11.): never in water / not stuck off the roads. Every 10 frames on Driver 2's road network the
     * pose is kept; a rear wheel in water, or 90 frames off the roads below speed 20 -> back to the on-road pose of >= 1 s ago
     * (heading kept, at rest, the AI re-initialised) under a camera cut (the chase shot restarts behind it), log 'C621 recover' */
    {
        int onroad = !c261_on() || c261_road_in_cell(cp.hd.where.t[0], cp.hd.where.t[2]) >= 0;
        int wet = cp.hd.wheel[1].surface == 1 || cp.hd.wheel[3].surface == 1;
        if (s_c621_camset == 0 && s_c621_cuts == 0) { s_c649_hn = 0; s_c649_offr = 0; }
        s_c649_offr = onroad ? 0 : s_c649_offr + 1;
        if (onroad && !wet && (s_c309_frame % 10) == 0) {
            int32_t* h = s_c649_hist[s_c649_hn++ & 7];
            h[0] = (int32_t)psx_mod_read_word(car + 0x18u); h[1] = (int32_t)psx_mod_read_word(car + 0x20u); h[2] = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u);
        }
        if ((wet || (s_c649_offr >= 90 && cp.hd.speed < 20)) && s_c649_hn >= 3) {
            const int32_t* h = s_c649_hist[(s_c649_hn - 3) & 7];
            c3_place(car, h[0], h[1], h[2], INT32_MIN);
            for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(car + o, 0);
            psx_mod_write_word(car + 0x104u, 0); psx_mod_write_word(car + 0x108u, 0);
            u2_lead_read(k, -1, &cp, &cos);
            memset(&s_c621_sv, 0, sizeof s_c621_sv);
            c621_env(&env, &cp);
            if (s_c621_civ) { c129_release(k); s_c3_mode[k - 1] = 3; }   /* C129 re-adopts it at the new spot next frame */
            else c129_lead_init(&s_c621_sv, &cp, &env, &s_c621_lv);
            s_c621_camset = 0;
            fprintf(stdout, "driver.chicago: C621 f%d recover (%s): car %d back to the road pose (%d, %d)\n", s_c309_frame,
                    wet ? "water" : "off the road", k, (int)h[0], (int)h[1]);
            fflush(stdout);
            s_c649_hn = 0; s_c649_offr = 0;
            return;
        }
    }
    if (s_c621_civ && c649_drive_on()) {                     /* C649 DRIVE: blocked (a ramming pursuit cop pins it, a car across the
                                                               * lane): Driver 2's player would drive off; the civ driver waits behind
                                                               * the obstacle for good (402 + COPS: f949 to the end). Standing 45 frames
                                                               * (at most once per 240 frames) -> the first lane spot 1200..4000 ahead (heading +-22 deg) under a camera
                                                               * cut, as round 5's lane snap (beyond Driver 2, flagged) */
        int32_t sp = (int32_t)psx_mod_read_word(car + 0x108u); if (sp < 0) sp = -sp;
        s_c649_still = sp < 3 ? s_c649_still + 1 : 0;
        if (s_c649_still >= 45) {
            int32_t x0 = (int32_t)psx_mod_read_word(car + 0x18u), z0 = (int32_t)psx_mod_read_word(car + 0x20u);
            int hd = (int)(psx_mod_read_word(car + 0xF8u) & 4095u), ok = 0;
            static const int k_da[5] = { 0, 128, -128, 256, -256 };
            for (int r = 1200; r <= 4000 && !ok; r += 200)
                for (int a = 0; a < 5 && !ok; a++) {
                    double an = ((hd + k_da[a]) & 4095) * 6.283185307179586 / 4096.0;
                    int32_t x = x0 + (int32_t)lround(sin(an) * r), z = z0 + (int32_t)lround(sin(an + 1.5707963267948966) * r);
                    if (c261_on() && c261_road_in_cell(c3_d2(x, 0), c3_d2(z, 1)) < 0) continue;
                    int pos[3] = { c3_d2(x, 0), 0, c3_d2(z, 1) };
                    if (!c129_resync(k, pos, hd)) continue;
                    c3_place(car, x, z, hd, INT32_MIN);
                    for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(car + o, 0);
                    psx_mod_write_byte(U2_REC((uint32_t)k - 1u) + 1u, (uint8_t)C129_STATE); s_c3_mode[k - 1] = 2;
                    s_c621_camset = 0; ok = 1;
                    fprintf(stdout, "driver.chicago: C649 f%d demo car %d blocked %d frames: moved %d ahead to the lane spot (%d, %d) (camera cut)\n",
                            s_c309_frame, k, s_c649_still, r, (int)x, (int)z);
                }
            s_c649_still = -195;                                  /* the next move at the earliest 240 frames later */
            fflush(stdout);
        }
    }
    if (s_c621_civ) {                                         /* C129's lane driver writes the controls */
        if (s_c3_mode[k - 1] == 2u) s_c649_wait = 0;
        else if (++s_c649_wait > 20) {                               /* round 5: not on a Driver 2 lane -> the nearest lane spot under a camera cut */
            s_c649_wait = 0;
            int32_t x0 = (int32_t)psx_mod_read_word(car + 0x18u), z0 = (int32_t)psx_mod_read_word(car + 0x20u);
            int hd = (int)(psx_mod_read_word(car + 0xF8u) & 4095u), ok = 0;
            for (int r = 200; r <= 6000 && !ok; r += 200)
                for (int a = 0; a < 16 && !ok; a++) {
                    double an = a * 6.283185307179586 / 16.0;
                    int32_t x = x0 + (int32_t)lround(sin(an) * r), z = z0 + (int32_t)lround(sin(an + 1.5707963267948966) * r);   /* (cos: shadowed by LEAD_COS cos) */
                    if (c261_on() && c261_road_in_cell(c3_d2(x, 0), c3_d2(z, 1)) < 0) continue;
                    for (int t = 0; t < 2 && !ok; t++) {
                        int dd = (hd + t * 2048) & 4095;
                        int pos[3] = { c3_d2(x, 0), 0, c3_d2(z, 1) };
                        if (!c129_resync(k, pos, dd)) continue;
                        c3_place(car, x, z, dd, INT32_MIN);
                        for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(car + o, 0);
                        psx_mod_write_byte(U2_REC((uint32_t)k - 1u) + 1u, (uint8_t)C129_STATE); s_c3_mode[k - 1] = 2;
                        s_c621_camset = 0; ok = 1;
                        fprintf(stdout, "driver.chicago: C621 f%d car %d on no lane: moved %d to the lane spot (%d, %d) dir %d (camera cut)\n", s_c309_frame, k, r, (int)x, (int)z, dd);
                    }
                }
            if (!ok) { c621_trim_now("no Driver 2 lane within 6000"); s_c621_civ = 0; }
            fflush(stdout);
        }
        if (s_c621_civ) { psx_mod_write_half(car + 0x17Cu, 0); return; }
    }
    int restart = 0;
    uint32_t pad = c129_lead_step(&s_c621_sv, &cp, &env, &s_c621_lv, &restart);
    if (psx_mod_read_byte(rec + 1u) != (uint8_t)C129_STATE) psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
    psx_mod_write_word(car + 0xC8u, psx_mod_read_word(car + 0x18u)); psx_mod_write_word(car + 0xD0u, psx_mod_read_word(car + 0x20u));
    psx_mod_write_word(car + 0xF4u, (uint32_t)cp.wheel_angle);
    if (pad) psx_mod_write_word(car + 0xF0u, (uint32_t)(int32_t)lround(cp.thrust * 1.32));
    psx_mod_write_word(car + 0xFCu, (uint32_t)(int32_t)cp.handbrake);
    psx_mod_write_word(car + 0x100u, (uint32_t)(int32_t)cp.wheelspin);
    psx_mod_write_half(car + 0x17Cu, 0);                     /* never wrecked (a puppet's rule: the demo goes on) */
    if (c309_log() && (s_c309_frame % 60) == 0)
        fprintf(stdout, "driver.chicago: C621 f%d car %d at %d %d speed %d dstate %d thrust %d wheel %d\n", s_c309_frame, k,
                (int)psx_mod_read_word(car + 0x18u), (int)psx_mod_read_word(car + 0x20u), cp.hd.speed, s_c621_sv.l.dstate, cp.thrust, cp.wheel_angle);
}
/* car 0 (hidden 30000 above: P2T) follows the AI car: streaming, engine sound (speed words) */
static void c621_car0(void) {
    uint32_t a = U2_CAR((uint32_t)s_c621_k);
    static const uint32_t w[] = { 0x18u, 0x1Cu, 0x20u, 0x24u, 0x28u, 0x2Cu, 0x30u, 0x34u, 0x38u, 0x3Cu, 0x40u, 0x44u, 0x48u, 0xC8u, 0xD0u, 0xF8u, 0x104u, 0x108u };
    for (uint32_t i = 0; i < sizeof w / sizeof w[0]; i++) psx_mod_write_word(U2_CAR0 + w[i], psx_mod_read_word(a + w[i]));
    for (uint32_t i = 0; i < 9u; i++) psx_mod_write_half(U2_CAR0 + 4u + 2u * i, psx_mod_read_half(a + 4u + 2u * i));
    psx_mod_write_word(U2_CAR0 + 0x1Cu, psx_mod_read_word(U2_CAR0 + 0x1Cu) - 30000u);
    psx_mod_write_word(U2_CAR0 + 0x28u, psx_mod_read_word(U2_CAR0 + 0x1Cu) << 4);
    for (uint32_t i = 0x114u; i < 0x12Cu; i += 4u) psx_mod_write_word(U2_CAR0 + i, 0);   /* car 0 never wrecks (game over = the demo's end) */
    psx_mod_write_half(U2_CAR0 + 0x17Cu, 0);
}
/* the camera after the takeover (Driver 2's replay director style, camera.c / director.c): a chase shot behind the car (CAM_FOLLOW,
 * smoothed heading) alternating with a trailing tripod (a fixed point on the road the car just drove, 350 up, aimed at the car:
 * PointAtTarget) - both stay on driven road, never inside a building. Cuts every 150 frames or when the tripod is > 5000 away. */
static int32_t s_c621_hist[64][3]; static int s_c621_hn, s_c621_phase, s_c621_pf; static double s_c621_hd;
static void c621_aim(double cx, double cy, double cz, double tx, double ty, double tz) {
    double dx = tx - cx, dz = tz - cz, dy = ty - cy, d = sqrt(dx * dx + dz * dz);
    const double u = 4096.0 / 6.283185307179586;
    psx_mod_write_word(0x8008A8F0u, (uint32_t)(int32_t)lround(cx)); psx_mod_write_word(0x8008A8F4u, (uint32_t)(int32_t)lround(cy));
    psx_mod_write_word(0x8008A8F8u, (uint32_t)(int32_t)lround(cz));
    psx_mod_write_half(0x80096C48u, (uint16_t)((1024 - (int)lround(atan2(d, dy) * u)) & 4095));
    psx_mod_write_half(0x80096C4Au, (uint16_t)((int)lround(-atan2(dx, dz) * u) & 4095));
    psx_mod_write_half(0x80096C4Cu, 0);
    psx_mod_write_word(0x800970E4u, 256u);
    psx_mod_write_byte(0x80096897u, 5u);
    psx_mod_write_byte(0x80097658u, 0u);
}
static void c621_camera(const uint8_t* f) {
    (void)f;
    uint32_t a = U2_CAR((uint32_t)s_c621_k);
    double tx = (int32_t)psx_mod_read_word(a + 0x18u), ty = -(double)(int32_t)psx_mod_read_word(a + 0x1Cu), tz = (int32_t)psx_mod_read_word(a + 0x20u);
    double hd = (psx_mod_read_word(a + 0xF8u) & 4095u) * 6.283185307179586 / 4096.0;
    if (!s_c621_camset) { s_c621_camset = 1; s_c621_hd = hd; s_c621_phase = 0; s_c621_pf = 0; s_c621_hn = 0; }
    int32_t* h = s_c621_hist[s_c621_hn++ & 63]; h[0] = (int32_t)tx; h[1] = (int32_t)ty; h[2] = (int32_t)tz;
    double dh = remainder(hd - s_c621_hd, 6.283185307179586);
    s_c621_hd += dh * 0.2;                                    /* the chase camera swings after the car */
    s_c621_pf++;
    if (s_c621_phase == 1) {
        double dx = tx - s_c621_cam[0], dz = tz - s_c621_cam[2];
        if (s_c621_pf > 150 || dx * dx + dz * dz > 5000.0 * 5000.0) { s_c621_phase = 0; s_c621_pf = 0; s_c621_hd = hd; s_c621_cuts++; }
    } else if (s_c621_pf > 150 && s_c621_hn > 40) {
        const int32_t* o = s_c621_hist[(s_c621_hn - 40) & 63];  /* where the car was 40 frames ago: driven road */
        double dx = tx - o[0], dz = tz - o[2];
        if (dx * dx + dz * dz > 900.0 * 900.0) {
            s_c621_cam[0] = o[0]; s_c621_cam[1] = o[1] - 350; s_c621_cam[2] = o[2];
            s_c621_phase = 1; s_c621_pf = 0; s_c621_cuts++;
        }
    }
    if (s_c621_phase == 1) { c621_aim(s_c621_cam[0], s_c621_cam[1], s_c621_cam[2], tx, ty - 80.0, tz); return; }
    double cx = tx - sin(s_c621_hd) * 1000.0, cz = tz - cos(s_c621_hd) * 1000.0;
    c621_aim(cx, ty - 360.0, cz, tx + sin(s_c621_hd) * 400.0, ty - 120.0, tz + cos(s_c621_hd) * 400.0);
}
static int c621_end(const C309Trk* t) {
    int st = (c621_trim_on() || c621_ai_on()) ? c621_stall(t) : -1;
    s_c621_take = -1; s_c621_ai = 0; s_c621_failed = 0;
    if (st < 0) return t->nframes;
    if (c621_ai_on()) {
        /* round 3 (Strategy 22.11.): the AI takes over at the FIRST sign of the desync, 15 frames before it: a crash (damage step
         * > 300), a speed collapse (>= 40 within 20 frames -> <= 10) or 10 frames off Driver 2's road network (sidewalk / grass) */
        int first = st, why = 0, off = 0; int32_t lastd = 0; int32_t win[20] = { 0 };
        int roads = c261_on() && c129_city_sync() >= 0;
        for (int i = 1; i < st && i < first; i++) {
            const uint8_t* f = c309_frame_ptr(t, i);
            for (int c = 0; c < f[26]; c++) {
                const uint8_t* q = f + C309_FRM_B + C309_CAR_B * c;
                if (q[0] != 0) continue;
                int32_t sp = c309_i32(q + 40); if (sp < 0) sp = -sp;
                int32_t dmg = (uint16_t)c309_i16(q + 50);
                int32_t mx = 0; for (int w = 0; w < 20; w++) if (win[w] > mx) mx = win[w];
                win[i % 20] = sp;
                if (i > 20 && dmg - lastd > 300) { first = i; why = 1; }
                else if (i > 20 && mx >= 40 && sp <= 10) { first = i; why = 2; }
                else if (roads && i > 30 && 0) {                 /* (off-road test dropped: c261's lookup misses valid road spots, 400 / 401 starts) */
                    off = c261_road_in_cell(c309_i32(q + 4), c309_i32(q + 12)) < 0 ? off + 1 : 0;
                    if (off >= 10) { first = i - 9; why = 3; }
                }
                lastd = dmg;
            }
        }
        s_c621_take = first > 17 ? first - 15 : 2;
        static const char* const k_why[] = { "stall", "crash", "speed collapse", "off the road" };
        fprintf(stdout, "driver.chicago: C621 demo %d: first desync sign (%s) at track frame %d (stall %d) -> the AI takes over at %d (demo length %d)\n",
                t->demo, k_why[why], first, st, s_c621_take, t->nframes);
        fflush(stdout);
        return t->nframes;
    }
    int end = st + 30;
    fprintf(stdout, "driver.chicago: C621 demo %d trimmed: the recorded player stalls from track frame %d -> ends at %d of %d\n", t->demo, st, end, t->nframes);
    fflush(stdout);
    return end;
}
/* C649: the demo's first game step = Driver 2's InitGameVariables srand(0x1234). The VSync pin above leaves the level init's own
 * rand() calls between the last loading VSync and this step (their count follows the loading's VSync timing: proof run play 2
 * started from another seed), so here C211's per-step base (driver_gameplay.c, captured at the frame-counter restart) is set to
 * 0x1234 and this step's seed re-derived with C211's mix - whichever of the two entry hooks runs first. */
extern uint32_t chi_c211_mem(void);
static int s_c649_seeded;
static void c649_first_step(void) {
    if (!c649_on() || s_c649_seeded || s_c309_frame != 0) return;
    s_c649_seeded = 1;
    uint32_t fc = psx_mod_read_word(0x800970D8u), m = chi_c211_mem(), x = 0x1234u;
    if (m && psx_mod_read_word(m + 8u) == 0x31313243u && psx_mod_read_word(m + 4u) == fc) {   /* C211 ran first this step */
        psx_mod_write_word(m, 0x1234u);
        x = 0x1234u ^ (fc * 0x9E3779B9u); x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15;
    }
    psx_mod_write_word(0x80009010u, x);
}
static void c309_timestep_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (!c309_alive()) { s_c621_ai = 0; return; }
    if (c665_live()) { c665_pre(); if (c665_live()) return; }   /* C665: the demo car / traffic / camera of the rebuilt path */
    c649_first_step();                                        /* C649: Driver 2's fixed seed from the first step */
    if (s_c621_take > 0 && !s_c621_ai && !s_c621_failed && s_c309_frame + 1 >= s_c621_take) c621_start();
    c309_apply(s_c309_hold_left > 0 ? s_c309_frame : s_c309_frame + 1, 0);
    if (s_c621_ai) c621_drive();
}
/* C621 round 6 sound checkup (CHI_C621_SNDLOG=1, test aid): every Driver 1 sample start during a Driver 2 demo - the 16 logical
 * channels' sample address (+0x1C, written by FUN_8004D968 = Driver 2's CompleteSoundSetup) changing (C137's trace rule) ->
 * 'C621SND f<track frame> ch <c> bank <b> sample <s> pitch <p>' (bank / sample = SFX table row; -1 = not in the table) */
static void c621_snd_poll(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C621_SNDLOG"); en = e && *e == '1'; }
    if (!en || s_c309_run < 0) return;
    static uint32_t last[16], lastd[16];
    for (uint32_t ch = 0; ch < 16u; ch++) {
        uint32_t a = psx_mod_read_word(0x800BD498u + 0x84u * ch + 0x1Cu), d = psx_mod_read_half(0x800BD498u + 0x84u * ch + 0x42u);
        int restart = d > lastd[ch] + 1u;                       /* the start's duration count (+0x42) set again: a new start of the same sample */
        lastd[ch] = d;
        if (!a || (a == last[ch] && !restart)) continue;
        last[ch] = a;
        int fb = -1, fk = -1;
        for (uint32_t b = 0; b < 5u && fb < 0; b++)
            for (uint32_t k = 0; k < 32u; k++)
                if (psx_mod_read_word(SFX_TAB + 0x200u * b + 16u * k) == a) { fb = (int)b; fk = (int)k; break; }
        fprintf(stdout, "driver.chicago: C621SND f%d ch %u bank %d sample %d pitch %u addr 0x%05X\n", s_c309_frame, ch, fb, fk,
                (unsigned)psx_mod_read_half(0x800BD498u + 0x84u * ch + 0x14u), a);
    }
}
/* C649 (Infrastructure #212, user probe 58 23.11.: 'every demo identical every time') test aid CHI_C649_LOG=1: every 30th track
 * frame after the physics one line 'C649D f<frame> fc <counter> h <hash> H <hash> ...': h = FNV-1a over every car's record
 * state / model / x / y / z / heading (cars 0..23) + the camera; H = every live car's physics words + its AI record.
 * Two runs of one demo are identical when every line matches. Also 'C649V' (a puppet freed within 8000 of the camera = a car
 * vanishing in view) and 'C649S' (the demo car stands >= 60 frames after the takeover). Log only, no game state written. */
static int c649_log_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C649_LOG"); v = e && *e == '1'; } return v; }
static uint32_t c649_fnv(uint32_t h, uint32_t w) { for (int b = 0; b < 4; b++) { h ^= (w >> (8 * b)) & 0xFFu; h *= 16777619u; } return h; }
static void c649_digest(void) {
    if (!c649_log_on()) return;
    {   /* CHI_C649_DUMP=f1,f2: the car array + records + the whole RAM 0x80010000..0x80200000 at those track frames -> c649_<run>_f<f>.bin (cwd) */
        static int runs = 0, lastrun = -2; static int lastf = -1;
        if (s_c309_frame < lastf || lastrun == -2) { runs++; }
        lastrun = 0; lastf = s_c309_frame;
        const char* e = getenv("CHI_C649_DUMP");
        while (e && *e) {
            if (atoi(e) == s_c309_frame) {
                char p[64]; snprintf(p, sizeof p, "c649_%d_f%d.bin", runs, s_c309_frame);
                FILE* fo = fopen(p, "wb");
                if (fo) { for (uint32_t a = 0x80010000u; a < 0x80200000u; a += 4u) { uint32_t w = psx_mod_read_word(a); fwrite(&w, 4, 1, fo); } fclose(fo); }
            }
            e = strchr(e, ','); if (e) e++;
        }
    }
    if ((s_c309_frame % 30) != 0) return;
    uint32_t h = 2166136261u, H = 2166136261u;
    for (uint32_t k = 0; k < 24u; k++) {
        uint32_t car = U2_CAR(k);
        uint32_t st = k ? psx_mod_read_byte(U2_REC(k - 1u) + 1u) : 0xFFu;
        h = c649_fnv(h, st | (uint32_t)psx_mod_read_byte(car + 2u) << 8);
        if (k && !st) continue;
        h = c649_fnv(h, psx_mod_read_word(car + 0x18u)); h = c649_fnv(h, psx_mod_read_word(car + 0x1Cu));
        h = c649_fnv(h, psx_mod_read_word(car + 0x20u)); h = c649_fnv(h, psx_mod_read_word(car + 0xF8u) & 4095u);
    }
    for (uint32_t a = 0x8008A8F0u; a <= 0x8008A8F8u; a += 4u) h = c649_fnv(h, psx_mod_read_word(a));
    for (uint32_t k = 0; k < 25u; k++) {                      /* H: every live car's physics words (matrix, position, quaternion,
                                                               * velocities, controls, speeds, slip) + its AI record */
        if (k && (k > 22u || !psx_mod_read_byte(U2_REC(k - 1u) + 1u))) continue;
        for (uint32_t o = 0x04u; o < 0x5Cu; o += 4u) H = c649_fnv(H, psx_mod_read_word(U2_CAR(k) + o));
        for (uint32_t o = 0xF0u; o < 0x114u; o += 4u) H = c649_fnv(H, psx_mod_read_word(U2_CAR(k) + o));
        if (k) for (uint32_t o = 0; o < 0x50u; o += 4u) H = c649_fnv(H, psx_mod_read_word(U2_REC(k - 1u) + o));
    }
    int k = s_c621_ai ? s_c621_k : (s_c309_pslot >= 0 ? s_c309_map[s_c309_pslot] : 0), n = 0;
    for (int s = 0; s < 24; s++) n += s_c309_map[s] != 0;
    uint32_t pc = U2_CAR((uint32_t)(k > 0 ? k : 0));
    fprintf(stdout, "driver.chicago: C649D f%d fc %u h %08X H %08X car %d at %d %d sp %d ai %d puppets %d cam %d %d\n", s_c309_frame,
            (unsigned)psx_mod_read_word(0x800970D8u), h, H, k, (int)psx_mod_read_word(pc + 0x18u), (int)psx_mod_read_word(pc + 0x20u),
            (int)psx_mod_read_word(pc + 0x108u), s_c621_ai, n, (int)psx_mod_read_word(0x8008A8F0u), (int)psx_mod_read_word(0x8008A8F8u));
    fflush(stdout);
}
static void c649_watch(void) {                                /* 'C649S': the demo car stands after the takeover */
    static int still, told;
    if (!c649_log_on()) return;
    if (!s_c621_ai) { still = 0; told = 0; return; }
    int32_t sp = (int32_t)psx_mod_read_word(U2_CAR((uint32_t)s_c621_k) + 0x108u); if (sp < 0) sp = -sp;
    still = sp < 3 ? still + 1 : 0;
    if (still == 60 || (still > 60 && still % 300 == 0)) {
        uint32_t car = U2_CAR((uint32_t)s_c621_k);
        int cs = -1, ts = -1, rd = -1, ln = -1, ms = -1;
        if (s_c621_civ) c129_state(s_c621_k, &cs, &ts, &rd, &ln, &ms);
        fprintf(stdout, "driver.chicago: C649S f%d demo car %d stands %d frames at %d %d (rec state %u, C129 ctrl %d thrust %d road %#x lane %d max %d, thrust word %d)\n",
                s_c309_frame, s_c621_k, still, (int)psx_mod_read_word(car + 0x18u), (int)psx_mod_read_word(car + 0x20u),
                (unsigned)psx_mod_read_byte(U2_REC((uint32_t)s_c621_k - 1u) + 1u), cs, ts, rd, ln, ms, (int)psx_mod_read_word(car + 0xF0u));
        fflush(stdout);
    }
    (void)told;
}
static void c309_post_physics_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (!c309_alive()) return;
    c621_snd_poll();
    C309Trk* t = &s_c309_trk[s_c309_run];
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s_c309_fc_last) return;
    s_c309_fc_last = fc;
    if (s_c309_hold_left > 0) {
        uint32_t lp = psx_mod_read_word(0x80097668u) | 0x80000000u;
        if ((lp >> 24) == 0x80u) psx_mod_write_word(lp, psx_mod_read_word(lp) + 1u);
        s_c309_held++;
        if (--s_c309_hold_left == 0) { fprintf(stdout, "driver.chicago: C309 HOLD done f%d\n", s_c309_frame); fflush(stdout); }
        c309_apply(s_c309_frame, 1);
        return;
    }
    s_c309_frame++;
    if (c309_hold_at(s_c309_frame)) {
        const char* h = getenv("CHI_C309_HOLDF");
        s_c309_hold_left = h && *h ? atoi(h) : 90;
        fprintf(stdout, "driver.chicago: C309 HOLD f%d\n", s_c309_frame); fflush(stdout);
    }
    if (s_c309_frame == 1) {                                  /* Driver 1 ends the demo at frame_counter >= this (ControlReplay) */
        uint32_t lp = psx_mod_read_word(0x80097668u) | 0x80000000u;
        if ((lp >> 24) == 0x80u) psx_mod_write_word(lp, fc + (uint32_t)(c665_live() ? c665_len() : c621_end(t)));
    }
    if (c665_live()) { c665_post(); c649_digest(); return; }  /* C665: Driver 2's replay pose / camera (no puppets, no takeover) */
    c309_apply(s_c309_frame, 1);
    c649_traffic_retry();                                     /* C649 TRAFFIC: cars left in a junction at the takeover */
    c649_ai_crash();                                          /* C649 SND: the demo car's own crashes after the takeover */
    c649_digest(); c649_watch();                              /* C649 test aid (CHI_C649_LOG) */
    if (c309_log() && (s_c309_frame % 60) == 1)
        fprintf(stdout, "driver.chicago: C309 f%d fc %u player %d %d %d cam %d %d %d\n", s_c309_frame, (unsigned)fc,
                (int)psx_mod_read_word(U2_CAR0 + 0x18u), (int)psx_mod_read_word(U2_CAR0 + 0x1Cu), (int)psx_mod_read_word(U2_CAR0 + 0x20u),
                (int)psx_mod_read_word(0x8008A8F0u), (int)psx_mod_read_word(0x8008A8F4u), (int)psx_mod_read_word(0x8008A8F8u));
}
/* Driver 1's spawn picker: no candidates while a Driver 2 demo runs (its traffic = the puppets) */
static void c309_pick_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (s_c309_run >= 0 && !c649_traffic_live() && (!c665_live() || c837_live())) psx_mod_write_word(0x80096FD4u, 0u);   /* (C837: the recorded traffic) */   /* (C665: C129's traffic) */   /* (C649 TRAFFIC: Driver 2's PingIn feeds it) */
}
/* the player car's paint (Driver 2 palette 0..4 -> Driver 1's palette word 0x80096990: 1 = base, 2..5 = variants): Driver 1
 * draws car 0 with palette word 0 (base); C204's taken-car way (c204_drawcar_entry): the word around car 0's body draw */
static void c309_pal_off(void) { if (s_c309_pal_live) { psx_mod_write_word(0x80096990u, 0); s_c309_pal_live = 0; } }
static void c309_drawcar_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (s_c309_run < 0 || cpu->gpr[4] != 0u || s_c309_pal < 1) return;
    if (psx_mod_read_byte(0x80096897u) == 2u && psx_mod_read_word(0x8009688Cu) == 0u) { c309_pal_off(); return; }
    psx_mod_write_word(0x80096990u, (uint32_t)s_c309_pal);
    s_c309_pal_live = 1;
}
static void c309_wheels_entry(struct CPUState* cpu, uint32_t address) { (void)address; if (cpu->gpr[4] == 0u) c309_pal_off(); }
static void c309_lowmodel_entry(struct CPUState* cpu, uint32_t address) { (void)address; if (cpu->gpr[31] != 0x8003AB9Cu) c309_pal_off(); }
/* C328 round 3 (1): Driver 2's own effect sprites (debris.c InitDebrisNames: SMOKE, DEBRIS, LITTER, SKID, FLARE) for a
 * Driver 2 demo: assets/c309/fxtex<level>.bin (make_tracks.py fxtex, from the user's disc) written over Driver 1's textures
 * of the same names (InitDebrisNames 0x80041E2C: SMOKE 0x800B91B0, DEBRIS 0x800B9260, LITTER 0x800B90D0, SKID 0x800BBE44,
 * FLARE1 0x800B9130; 4-bit, scaled to Driver 1's rectangle) + their CLUTs, in VRAM, restored at the demo's end. */
typedef struct { char nm[8]; int w, h; uint8_t* px; uint16_t clut[16]; } C328Tex;
static C328Tex s_c328t[8]; static int s_c328t_n = -1, s_c328t_level = -1;
typedef struct { int x, y, w, h; uint16_t* save; uint16_t* now; int cx, cy; uint16_t csave[16], cnow[16]; uint32_t det; uint16_t clw; } C328TexLive;
static C328TexLive s_c328tl[8]; static int s_c328tl_n, s_c328tl_on;
static void c328t_load(int level) {
    if (s_c328t_level == level) return;
    for (int i = 0; i < s_c328t_n; i++) free(s_c328t[i].px);
    s_c328t_n = 0; s_c328t_level = level;
    char b[512]; const char* e = getenv("CHI_C309_DIR");
    snprintf(b, sizeof b, "%s/fxtex%d.bin", e && *e ? e : ASSET_ROOT "c309", level);
    FILE* f = fopen(b, "rb");
    if (!f) return;
    char mg[4]; int32_t n = 0;
    if (fread(mg, 1, 4, f) == 4 && !memcmp(mg, "C3FX", 4) && fread(&n, 4, 1, f) == 1 && n > 0 && n <= 8) {
        for (int i = 0; i < n; i++) {
            C328Tex* t = &s_c328t[i]; uint16_t wh[2];
            if (fread(t->nm, 1, 8, f) != 8 || fread(wh, 2, 2, f) != 2 || wh[0] == 0 || wh[0] > 256 || wh[1] == 0 || wh[1] > 256) break;
            t->w = wh[0]; t->h = wh[1]; t->px = (uint8_t*)malloc((size_t)(t->w * t->h));
            if (fread(t->px, 1, (size_t)(t->w * t->h), f) != (size_t)(t->w * t->h) || fread(t->clut, 2, 16, f) != 16) { free(t->px); break; }
            s_c328t_n = i + 1;
        }
    }
    fclose(f);
}
static void c328t_restore(int vram) {
    for (int i = 0; i < s_c328tl_n; i++) {
        C328TexLive* L = &s_c328tl[i];
        if (vram) { vram_put(L->x, L->y, L->w, L->h, L->save); vram_put(L->cx, L->cy, 16, 1, L->csave); }
        psx_mod_write_half(L->det + 10u, L->clw);                 /* Driver 1's CLUT word back */
        free(L->save); free(L->now);
    }
    s_c328tl_n = 0; s_c328tl_on = 0;
}
static void c328t_apply(int level) {
    static const struct { const char* d2; uint32_t det; } k_map[] = {
        { "SMOKE", 0x800B91B0u }, { "DEBRIS", 0x800B9260u }, { "LITTER", 0x800B90D0u }, { "SKID", 0x800BBE44u }, { "FLARE", 0x800B9130u } };
    if (s_c328tl_on) {                                           /* re-assert when the game re-uploaded a page */
        for (int i = 0; i < s_c328tl_n; i++) {
            C328TexLive* L = &s_c328tl[i]; int dirty = 0;
            for (int x = 0; x < L->w && !dirty; x++) dirty |= gpu_vram_peek(L->x + x, L->y) != L->now[x];
            for (int k = 0; k < 16 && !dirty; k++) dirty |= gpu_vram_peek(L->cx + k, L->cy) != L->cnow[k];
            if (dirty) { vram_put(L->x, L->y, L->w, L->h, L->now); vram_put(L->cx, L->cy, 16, 1, L->cnow); }
        }
        return;
    }
    c328t_load(level);
    s_c328tl_on = 1;
    for (int m = 0; m < (int)(sizeof k_map / sizeof k_map[0]); m++) {
        const C328Tex* t = NULL;
        for (int i = 0; i < s_c328t_n; i++) if (!strncmp(s_c328t[i].nm, k_map[m].d2, 8)) t = &s_c328t[i];
        if (!t) continue;
        uint32_t a = k_map[m].det;
        int umin = 255, umax = 0, vmin = 255, vmax = 0;
        for (uint32_t k = 0; k < 4u; k++) {
            int u = psx_mod_read_byte(a + 2u * k), v = psx_mod_read_byte(a + 2u * k + 1u);
            umin = u < umin ? u : umin; umax = u > umax ? u : umax; vmin = v < vmin ? v : vmin; vmax = v > vmax ? v : vmax;
        }
        uint16_t tp = psx_mod_read_half(a + 8u), cl = psx_mod_read_half(a + 10u);
        int w1 = umax - umin + 1, h1 = vmax - vmin + 1;
        if (((tp >> 7) & 3) != 0 || w1 < 2 || h1 < 2) {
            fprintf(stdout, "driver.chicago: C328 fx texture %s: Driver 1's is not 4-bit (tpage %04x) or empty, kept\n", t->nm, tp);
            continue;
        }
        int xb = (tp & 15) * 64, yb = ((tp >> 4) & 1) * 256;
        C328TexLive* L = &s_c328tl[s_c328tl_n];
        L->x = xb + umin / 4; L->y = yb + vmin; L->w = umax / 4 - umin / 4 + 1; L->h = h1;
        /* Driver 1's CLUTs are shared between textures (the converter's CLUT dedup): Driver 2's CLUT goes to its own spot in
         * the rows under the first frame buffer (C204's area, used only on foot; checked uniform first) and the texture's
         * CLUT word points there for the demo */
        static const int16_t k_spot[5][2] = { { 224, 253 }, { 240, 253 }, { 224, 252 }, { 240, 252 }, { 224, 251 } };
        L->cx = k_spot[s_c328tl_n][0]; L->cy = k_spot[s_c328tl_n][1];
        { int uni = 1; uint16_t c0 = gpu_vram_peek(L->cx, L->cy); for (int k = 1; k < 16; k++) uni &= gpu_vram_peek(L->cx + k, L->cy) == c0;
          if (!uni) { fprintf(stdout, "driver.chicago: C328 fx texture %s: CLUT spot (%d, %d) in use, kept Driver 1's\n", t->nm, L->cx, L->cy); continue; } }
        L->det = a; L->clw = cl;
        L->save = (uint16_t*)malloc(sizeof(uint16_t) * (size_t)(L->w * L->h)); L->now = (uint16_t*)malloc(sizeof(uint16_t) * (size_t)(L->w * L->h));
        for (int y = 0; y < L->h; y++) for (int x = 0; x < L->w; x++) L->save[y * L->w + x] = L->now[y * L->w + x] = gpu_vram_peek(L->x + x, L->y + y);
        for (int k = 0; k < 16; k++) L->csave[k] = gpu_vram_peek(L->cx + k, L->cy);
        memcpy(L->cnow, t->clut, 32);
        for (int j = 0; j < h1; j++)
            for (int i = 0; i < w1; i++) {
                int u = umin + i, sx = i * t->w / w1, sy = j * t->h / h1;
                int hx = u / 4 - umin / 4, sh = (u & 3) * 4;
                uint16_t* p = &L->now[j * L->w + hx];
                *p = (uint16_t)((*p & ~(0xF << sh)) | ((t->px[sy * t->w + sx] & 15) << sh));
            }
        vram_put(L->x, L->y, L->w, L->h, L->now); vram_put(L->cx, L->cy, 16, 1, L->cnow);
        psx_mod_write_half(a + 10u, (uint16_t)((L->cy << 6) | (L->cx >> 4)));
        fprintf(stdout, "driver.chicago: C328 fx texture %s: Driver 2's %dx%d over Driver 1's %dx%d at VRAM (%d, %d), CLUT (%d, %d)\n",
                t->nm, t->w, t->h, w1, h1, L->x, L->y, L->cx, L->cy);
        s_c328tl_n++;
    }
    fflush(stdout);
}
/* ---- C328 round 3 (CHI_C328C, default ON since #103's window 11.11., =0 off): Driver 2's particles and tyre tracks as a recorded channel ------------------
 * The recorder (devtest/infra103_r2: debris.c R2Fx_Debris before HandleDebris, shadow.c R2Fx_Tracks before DrawTyreTracks;
 * tyre-track limits = the original PS1 2 players x 2 rear wheels, not REDRIVER2's [A] front tracks) writes per CameraCnt
 * Driver 2's live smoke[] (all 80, flags & 2), debris[0 .. next_debris) / leaf[0 .. next_leaf) (flags & 2: what Driver 2's
 * HandleDebris walks) and the changed tyre-track entries -> assets/c309/attract40N.fx (disc-derived, never shipped).
 * Driver 1's HandleDebris (FUN_80048660) and DrawTyreTracks (FUN_8002A084) draw them: their arrays are rewritten at those
 * functions' entries with Driver 2's state of this frame (the same structures: Driver 1 SMOKE 0x50 B at 0x800B92A0, DEBRIS
 * 0x28 B at 0x800BABC0, LEAF 0x2C B at 0x800B7584, tracks 4 x 64 x 0x34 B at 0x800A295C; positions / sizes x 1.32 as the
 * cars). Driver 1's own spawns during the demo are overwritten (Driver 2's channel replaces them). */
static int c328c_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C328C"); v = !(e && *e == '0'); } return v; }
typedef struct { uint8_t* b; long n; int nf; uint32_t* fo; } C328Fx;
static C328Fx s_c328fx[4];
static int s_c328fx_load_tried[4];
#define FX_SM 45
#define FX_DB 36
#define FX_LF 42
static int c328fx_load(int d) {
    C328Fx* x = &s_c328fx[d];
    if (x->b || s_c328fx_load_tried[d]) return x->b != NULL;
    s_c328fx_load_tried[d] = 1;
    char p[512]; const char* e = getenv("CHI_C309_DIR");
    snprintf(p, sizeof p, "%s/attract40%d.fx", e && *e ? e : ASSET_ROOT "c309", d);
    FILE* f = fopen(p, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); x->n = ftell(f); fseek(f, 0, SEEK_SET);
    x->b = x->n > 12 && x->n < (64L << 20) ? (uint8_t*)malloc((size_t)x->n) : NULL;
    if (x->b && fread(x->b, 1, (size_t)x->n, f) != (size_t)x->n) { free(x->b); x->b = NULL; }
    fclose(f);
    if (!x->b) return 0;
    int cap = 4096; x->fo = (uint32_t*)calloc((size_t)cap, sizeof(uint32_t)); x->nf = 0;
    long q = 0;
    while (q + 12 <= x->n && !memcmp(x->b + q, "FXF1", 4)) {
        int cnt = c309_i32(x->b + q + 4), ns = x->b[q + 8], nd = x->b[q + 9], nl = x->b[q + 10];
        if (cnt >= 1 && cnt < cap) { x->fo[cnt] = (uint32_t)q + 1u; if (cnt > x->nf) x->nf = cnt; }
        long r = q + 12 + (long)ns * FX_SM + (long)nd * FX_DB + (long)nl * FX_LF;
        if (r + 1 > x->n) break;
        int lists = x->b[r]; r += 1 + 8L * lists;
        if (r + 2 > x->n) break;
        int nch = x->b[r] | x->b[r + 1] << 8; r += 2 + 30L * nch;
        q = r;
    }
    fprintf(stdout, "driver.chicago: C328C fx %d loaded: %d frames, %ld bytes\n", d, x->nf, x->n); fflush(stdout);
    return x->nf > 0;
}
static const uint8_t* c328fx_frame(int d, int cnt) {
    C328Fx* x = &s_c328fx[d];
    if (!x->b || cnt < 1 || cnt > x->nf || !x->fo[cnt]) return NULL;
    return x->b + x->fo[cnt] - 1u;
}
static int32_t c328_sc(int32_t v) { return (int32_t)(((int64_t)v * s_d2sf_scale) >> 16); }
static void c328fx_debris(const uint8_t* q, uint32_t a, int idx, int leaf) {
    psx_mod_write_word(a + 0x00u, (uint32_t)u2_to_d1(c309_i32(q + 1), 0));
    psx_mod_write_word(a + 0x04u, (uint32_t)c328_sc(c309_i32(q + 5)));
    psx_mod_write_word(a + 0x08u, (uint32_t)u2_to_d1(c309_i32(q + 9), 1));
    psx_mod_write_word(a + 0x0Cu, (uint32_t)c328_sc(c309_i32(q + 13)));
    for (uint32_t k = 0; k < 3u; k++) psx_mod_write_half(a + 0x10u + 2u * k, (uint16_t)c328_sc(c309_i16(q + 17 + 2 * k)));
    psx_mod_write_half(a + 0x18u, (uint16_t)c309_i16(q + 23));            /* life */
    psx_mod_write_half(a + 0x1Au, (uint16_t)c309_i16(q + 25));            /* flags */
    psx_mod_write_half(a + 0x1Cu, (uint16_t)idx);                          /* num */
    psx_mod_write_half(a + 0x1Eu, (uint16_t)c309_i16(q + 29));            /* pos */
    psx_mod_write_byte(a + 0x20u, q[31]); psx_mod_write_byte(a + 0x21u, q[32]); psx_mod_write_byte(a + 0x22u, q[33]);
    psx_mod_write_byte(a + 0x24u, q[34]); psx_mod_write_byte(a + 0x25u, q[35]);   /* step, type */
    if (leaf) {
        psx_mod_write_half(a + 0x26u, (uint16_t)c309_i16(q + 36)); psx_mod_write_half(a + 0x28u, (uint16_t)c309_i16(q + 38));
        psx_mod_write_byte(a + 0x2Au, q[40]); psx_mod_write_byte(a + 0x2Bu, q[41]);
    }
}
static void c328fx_alloc(uint32_t tab, uint32_t cntw, int n, const uint8_t* used, int cnt) {
    int k = 0;
    for (int i = 0; i < n; i++) if (used[i]) psx_mod_write_half(tab + 2u * (uint32_t)k++, (uint16_t)i);
    for (int i = 0; i < n; i++) if (!used[i]) psx_mod_write_half(tab + 2u * (uint32_t)k++, (uint16_t)i);
    psx_mod_write_word(cntw, (uint32_t)cnt);
}
/* FUN_80048660 entry: this frame's smoke / sparks, debris, leaves */
static void c328fx_debris_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (s_c309_run < 0 || !c328c_on() || s_c309_frame < 1) return;
    int d = s_c309_trk[s_c309_run].demo - 400;
    if (d < 0 || d > 3 || !c328fx_load(d)) return;
    c328t_apply(s_c309_trk[s_c309_run].level);
    if (c665_live()) return;                                 /* C665: Driver 1's own effects (Driver 2's sprites), no recorded ones */
    const uint8_t* f = c328fx_frame(d, s_c309_frame);
    if (!f) return;
    int ns = f[8], nd = f[9], nl = f[10];
    const uint8_t* q = f + 12;
    uint8_t used[80] = { 0 };
    for (uint32_t i = 0; i < 80u; i++) psx_mod_write_word(0x800B92A0u + 0x50u * i + 0x48u, 0);
    for (int s = 0; s < ns; s++, q += FX_SM) {
        int i = q[0];
        if (i >= 80) continue;
        used[i] = 1;
        uint32_t a = 0x800B92A0u + 0x50u * (uint32_t)i;
        uint32_t fl = (uint16_t)c309_i16(q + 1), d1 = fl & ~0x60u;
        if (fl & 0x20u) d1 |= 0x10000u;                                  /* Driver 2 0x20 / 0x40 = Driver 1 0x10000 / 0x20000 */
        if (fl & 0x40u) d1 |= 0x20000u;
        int spark = (fl & 8u) != 0;
        psx_mod_write_word(a + 0x00u, (uint32_t)u2_to_d1(c309_i32(q + 3), 0));
        psx_mod_write_word(a + 0x04u, (uint32_t)c328_sc(c309_i32(q + 7)));
        psx_mod_write_word(a + 0x08u, (uint32_t)u2_to_d1(c309_i32(q + 11), 1));
        for (uint32_t k = 0; k < 3u; k++) {
            psx_mod_write_word(a + 0x10u + 4u * k, (uint32_t)c328_sc((int8_t)q[15 + k]));
            psx_mod_write_half(a + 0x20u + 2u * k, (uint16_t)c328_sc((int8_t)q[18 + k]));
        }
        psx_mod_write_word(a + 0x28u, (uint32_t)u2_to_d1(c309_i32(q + 21), 0));
        psx_mod_write_word(a + 0x2Cu, (uint32_t)c328_sc(c309_i32(q + 25)));
        psx_mod_write_word(a + 0x30u, (uint32_t)u2_to_d1(c309_i32(q + 29), 1));
        int sw = c309_i16(q + 35);
        psx_mod_write_half(a + 0x38u, (uint16_t)(spark ? sw : c328_sc(sw)));      /* start_w (a spark's: its kind) */
        psx_mod_write_half(a + 0x3Cu, (uint16_t)c309_i16(q + 43));             /* transparency */
        psx_mod_write_half(a + 0x3Eu, q[42]);                                   /* t_step */
        psx_mod_write_half(a + 0x40u, (uint16_t)c328_sc(q[33]));                /* step (growth) */
        psx_mod_write_byte(a + 0x44u, q[39]); psx_mod_write_byte(a + 0x45u, q[40]);   /* life, halflife */
        psx_mod_write_half(a + 0x4Cu, (uint16_t)i);
        psx_mod_write_word(a + 0x48u, d1);
    }
    c328fx_alloc(0x800BB530u, 0x8009742Cu, 80, used, ns);
    uint8_t u2[60] = { 0 };
    for (int s = 0; s < nd && s < 60; s++, q += FX_DB) { c328fx_debris(q, 0x800BABC0u + 0x28u * (uint32_t)s, s, 0); u2[s] = 1; }
    for (int s = 60; s < nd; s++) q += FX_DB;
    c328fx_alloc(0x800B9048u, 0x80097414u, 60, u2, nd < 60 ? nd : 60);
    uint8_t u3[50] = { 0 };
    for (int s = 0; s < nl && s < 50; s++, q += FX_LF) { c328fx_debris(q, 0x800B7584u + 0x2Cu * (uint32_t)s, s, 1); u3[s] = 1; }
    c328fx_alloc(0x800B7EC8u, 0x80097430u, 50, u3, nl < 50 ? nl : 50);
}
/* tyre tracks: Driver 2's 4 lists (2 players x 2 rear wheels) mirrored from the recorded changes up to this frame */
typedef struct { uint8_t type, shade, shtype, surf; int16_t p[12]; } C328Tt;
static C328Tt s_c328tt[4][64];
static int32_t s_c328tt_num[4], s_c328tt_off[4];
static int s_c328tt_at = 0, s_c328tt_demo = -1;
static void c328fx_tracks_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (s_c309_run < 0 || !c328c_on() || s_c309_frame < 1 || c665_live()) return;   /* (C665: no recorded tracks / peds) */
    int d = s_c309_trk[s_c309_run].demo - 400;
    if (d < 0 || d > 3 || !c328fx_load(d)) return;
    if (s_c328tt_demo != d || s_c309_frame < s_c328tt_at) {
        memset(s_c328tt, 0, sizeof s_c328tt); memset(s_c328tt_num, 0, sizeof s_c328tt_num); memset(s_c328tt_off, 0, sizeof s_c328tt_off);
        s_c328tt_at = 0; s_c328tt_demo = d;
    }
    for (int c = s_c328tt_at + 1; c <= s_c309_frame; c++) {
        const uint8_t* f = c328fx_frame(d, c);
        if (!f) continue;
        const uint8_t* q = f + 12 + f[8] * FX_SM + f[9] * FX_DB + f[10] * FX_LF;
        int lists = *q++;
        for (int l = 0; l < lists; l++, q += 8) if (l < 4) { s_c328tt_num[l] = c309_i32(q); s_c328tt_off[l] = c309_i32(q + 4); }
        int nch = q[0] | q[1] << 8; q += 2;
        for (int k = 0; k < nch; k++, q += 30) {
            int l = q[0], i = q[1];
            if (l >= 4 || i >= 64) continue;
            C328Tt* t = &s_c328tt[l][i];
            t->type = q[2]; t->shade = q[3]; t->shtype = q[4]; t->surf = q[5];
            for (int j = 0; j < 12; j++) t->p[j] = c309_i16(q + 6 + 2 * j);
        }
    }
    s_c328tt_at = s_c309_frame;
    const uint8_t* fr = c309_frame_ptr(&s_c309_trk[s_c309_run], s_c309_frame);
    int32_t cx = c309_i32(fr + 4), cz = c309_i32(fr + 12);
    for (uint32_t l = 0; l < 4u; l++) {
        psx_mod_write_word(0x800A1CCCu + 4u * l, (uint32_t)s_c328tt_num[l]);
        psx_mod_write_word(0x800A5D7Cu + 4u * l, (uint32_t)(s_c328tt_off[l] & 63));
        for (uint32_t i = 0; i < 64u; i++) {
            const C328Tt* t = &s_c328tt[l][i];
            uint32_t a = 0x800A295Cu + 0xD00u * l + 0x34u * i;
            psx_mod_write_byte(a, t->type); psx_mod_write_byte(a + 1u, t->shade); psx_mod_write_byte(a + 2u, t->shtype); psx_mod_write_byte(a + 3u, t->surf);
            for (uint32_t v = 0; v < 4u; v++) {
                int32_t x = cx + (int16_t)(uint16_t)(t->p[3 * v] - (int16_t)cx), z = cz + (int16_t)(uint16_t)(t->p[3 * v + 2] - (int16_t)cz);
                int32_t X = t->type == 2 ? 0x40000000 : u2_to_d1(x, 0);       /* Driver 2 skips type 2: out of Driver 1's range */
                psx_mod_write_word(a + 4u + 12u * v, (uint32_t)X);
                psx_mod_write_word(a + 8u + 12u * v, (uint32_t)c328_sc(t->p[3 * v + 1]));
                psx_mod_write_word(a + 12u + 12u * v, (uint32_t)u2_to_d1(z, 1));
            }
        }
    }
}
/* C328 round 3 (2): Driver 2's pedestrians as a recorded channel (CHI_C328C): the recorder's pedest.c R2Fx_Peds (before
 * DrawAllPedestrians) writes per CameraCnt every live ped (pedType, motion type, frame1, pallet, flags, position, dir) ->
 * assets/c309/attract40N.ped. At Driver 1's ped draw list (FUN_8005DB30) its 20 records (0x800BFA7C, 0x58 B) are rewritten
 * with the 20 nearest of them: Driver 1's own ped drawer (FUN_8005DBDC, the ancestor of Driver 2's DrawCiv: limb sprites
 * from a motion block, palette nibbles +0x55 = Driver 2's pallet) with Driver 1's motions (walk / dive / run / idle,
 * 0x800C015C) for Driver 2's (CIVWALK / JUMP / CIVRUN / the rest), the frame scaled to the motion's length. */
typedef struct { uint8_t* b; long n; int nf; uint32_t* fo; int maxfr[16]; } C328Ped;
static C328Ped s_c328ped[4];
static int s_c328ped_tried[4];
#define PED_B 30
static int c328ped_load(int d) {
    C328Ped* x = &s_c328ped[d];
    if (x->b || s_c328ped_tried[d]) return x->b != NULL;
    s_c328ped_tried[d] = 1;
    char p[512]; const char* e = getenv("CHI_C309_DIR");
    snprintf(p, sizeof p, "%s/attract40%d.ped", e && *e ? e : ASSET_ROOT "c309", d);
    FILE* f = fopen(p, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); x->n = ftell(f); fseek(f, 0, SEEK_SET);
    x->b = x->n > 9 && x->n < (32L << 20) ? (uint8_t*)malloc((size_t)x->n) : NULL;
    if (x->b && fread(x->b, 1, (size_t)x->n, f) != (size_t)x->n) { free(x->b); x->b = NULL; }
    fclose(f);
    if (!x->b) return 0;
    x->fo = (uint32_t*)calloc(4096u, sizeof(uint32_t)); x->nf = 0;
    long q = 0;
    while (q + 9 <= x->n && !memcmp(x->b + q, "PEDF", 4)) {
        int cnt = c309_i32(x->b + q + 4), n = x->b[q + 8];
        if (cnt >= 1 && cnt < 4096) { x->fo[cnt] = (uint32_t)q + 1u; if (cnt > x->nf) x->nf = cnt; }
        for (int i = 0; i < n && q + 9 + PED_B * (i + 1) <= x->n; i++) {
            const uint8_t* r = x->b + q + 9 + PED_B * i; int a = r[1] & 15, fr = (int8_t)r[2];
            if (fr > x->maxfr[a]) x->maxfr[a] = fr;
        }
        q += 9 + (long)n * PED_B;
    }
    fprintf(stdout, "driver.chicago: C328C peds %d loaded: %d frames\n", d, x->nf); fflush(stdout);
    return x->nf > 0;
}
static int32_t c328ped_yoff(void) { static int v = -99999; if (v == -99999) { const char* e = getenv("CHI_C328_PEDY"); v = e && *e ? atoi(e) : 172; } return v; }   /* Driver 1 walker y = Driver 2 y x 1.32 + 130 x 1.32 (C204's walker offset; runner 401 f699) */
static void c328ped_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (s_c309_run < 0 || !c328c_on() || s_c309_frame < 1 || c665_live()) return;   /* (C665: no recorded tracks / peds) */
    int d = s_c309_trk[s_c309_run].demo - 400;
    if (d < 0 || d > 3 || !c328ped_load(d)) return;
    C328Ped* x = &s_c328ped[d];
    int cnt = s_c309_frame < x->nf ? s_c309_frame : x->nf;
    if (cnt < 1 || !x->fo[cnt]) return;
    const uint8_t* f = x->b + x->fo[cnt] - 1u;
    int n = f[8];
    /* the 20 nearest to the camera (Driver 2 units) */
    int32_t cx = (int32_t)psx_mod_read_word(0x8008A8F0u), cz = (int32_t)psx_mod_read_word(0x8008A8F8u);
    int idx[64], m = 0;
    for (int i = 0; i < n && m < 64; i++) {
        const uint8_t* q = f + 9 + PED_B * i;
        if ((int8_t)q[0] >= 3 && (int8_t)q[0] != 4) { }       /* all kinds kept (civilians, Tanner-type models drawn as walkers) */
        idx[m++] = i;
    }
    for (int a = 0; a < m; a++)                                 /* sort by distance */
        for (int b = a + 1; b < m; b++) {
            const uint8_t* qa = f + 9 + PED_B * idx[a]; const uint8_t* qb = f + 9 + PED_B * idx[b];
            int64_t da = (int64_t)(u2_to_d1(c309_i32(qa + 8), 0) - cx) * (u2_to_d1(c309_i32(qa + 8), 0) - cx) + (int64_t)(u2_to_d1(c309_i32(qa + 16), 1) - cz) * (u2_to_d1(c309_i32(qa + 16), 1) - cz);
            int64_t db = (int64_t)(u2_to_d1(c309_i32(qb + 8), 0) - cx) * (u2_to_d1(c309_i32(qb + 8), 0) - cx) + (int64_t)(u2_to_d1(c309_i32(qb + 16), 1) - cz) * (u2_to_d1(c309_i32(qb + 16), 1) - cz);
            if (db < da) { int t = idx[a]; idx[a] = idx[b]; idx[b] = t; }
        }
    if (m > 20) m = 20;
    static const uint8_t k_d1m[16] = { 0, 2, 0, 3, 3, 3, 3, 3, 0, 2, 1, 3, 3, 3, 3, 3 };   /* Driver 2 action -> Driver 1 motion */
    uint8_t used[20] = { 0 };
    for (int s = 0; s < m; s++) {
        const uint8_t* q = f + 9 + PED_B * idx[s];
        uint32_t p = 0x800BFA7Cu + 0x58u * (uint32_t)s;
        int act = q[1] & 15, mo = k_d1m[act];
        uint32_t mp = psx_mod_read_word(0x800C015Cu + 4u * (uint32_t)mo), mk = mp | 0x80000000u;
        int nfr = (mk >> 24) == 0x80u ? psx_mod_read_byte(mk) : 0;
        int fr = (int)(int8_t)q[2]; if (fr < 0) fr = 0;
        int mx = x->maxfr[act] > 0 ? x->maxfr[act] : 1;
        int f1 = nfr > 1 ? fr * (2 * nfr - 2) / mx : 0;          /* Driver 2's cycle onto Driver 1's motion length */
        if (f1 > 2 * nfr - 2) f1 = 2 * nfr - 2;
        for (uint32_t k = 0; k < 0x58u; k += 4u) psx_mod_write_word(p + k, 0);
        psx_mod_write_word(p + 0u, (uint32_t)u2_to_d1(c309_i32(q + 8), 0));
        psx_mod_write_word(p + 4u, (uint32_t)(c328_sc(c309_i32(q + 12)) + c328ped_yoff()));
        psx_mod_write_word(p + 8u, (uint32_t)u2_to_d1(c309_i32(q + 16), 1));
        psx_mod_write_half(p + 0x18u, (uint16_t)c309_i16(q + 20)); psx_mod_write_half(p + 0x1Au, (uint16_t)c309_i16(q + 22));
        psx_mod_write_half(p + 0x1Cu, (uint16_t)c309_i16(q + 24));
        psx_mod_write_word(p + 0x38u, 0x0008B8F8u);
        psx_mod_write_word(p + 0x3Cu, 0x10u);
        psx_mod_write_byte(p + 0x48u, (uint8_t)f1);
        psx_mod_write_word(p + 0x4Cu, mp);
        psx_mod_write_byte(p + 0x55u, q[3]);
        used[s] = 1;
    }
    for (int s = m; s < 20; s++) psx_mod_write_word(0x800BFA7Cu + 0x58u * (uint32_t)s + 0x3Cu, 0);
    int k = 0;
    for (int s = 0; s < 20; s++) if (used[s]) psx_mod_write_word(0x800C0340u + 4u * (uint32_t)k++, (uint32_t)s);
    for (int s = 0; s < 20; s++) if (!used[s]) psx_mod_write_word(0x800C0340u + 4u * (uint32_t)k++, (uint32_t)s);
    psx_mod_write_word(0x800976C0u, (uint32_t)m);
}
/* C328 round 3 (3): the Driver 2 demo's own special vehicle (track frame byte 27 = Driver 2's residentModels[4], the
 * recorder's 'C' line) in Driver 1's special slot (driver_chicago.c specials_vblank, like C316's mission override): 401's
 * truck instead of the region's bus */
static uint32_t c309_spc_override(void) {
    if (s_c309_run < 0 || !c328c_on()) return 0;
    const C309Trk* t = &s_c309_trk[s_c309_run];
    if (!t->b || t->nframes < 1) return 0;
    uint32_t m = c309_frame_ptr(t, 1)[27];
    return m >= 4u && m <= 15u ? m : 0u;              /* (4 = Chicago's van: CHI_C316_VAN asset entry) */
}
#include "c665_demo.c"   /* C665 (#226): the rebuilt Driver 2 demos (CHI_C665, default OFF) */
static void c309_register(void) {
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x800307FCu, c309_draw_entry);   /* C328: camera check */
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x8003A698u, c309_drawcar_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x8003B208u, c309_wheels_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x8002E230u, c309_lowmodel_entry);
    psx_mod_register_function_entry_plugin("driver.model-table", 0x80079B00u, c309_vsync_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x8001BAC0u, c309_timestep_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x8004C15Cu, c309_post_physics_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x80016B24u, c309_pick_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x80048660u, c328fx_debris_entry);   /* C328 round 3 */
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x8002A084u, c328fx_tracks_entry);
    psx_mod_register_function_entry_plugin("driver.chicago-slot", 0x8005DB30u, c328ped_entry);
}
