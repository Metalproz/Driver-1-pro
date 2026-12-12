/* C528 / C529 / C530 (Infrastructure #183, 20.11., user probe-55 feedback; brief devtest/_strategy/brief56.md): Driver 2's
 * Take a Ride secret cars and Tanner's button press. #included by driver_chicago.c after C383 (uses the U2 plugin's blk /
 * car / print helpers, u2e2_find_obj / u2e2_nocoll, C383's SPU helpers, the specials' s_spc_cur).
 *
 * Switches (runtime getenv, all default OFF):
 *   CHI_C528=1  Chicago: the stadium secret area + secret car (Take a Ride / free roam only).
 *   CHI_C529=1  Las Vegas + Rio: their secret cars the same way (in-session trigger only, no menu / car-select unlock).
 *   CHI_C530=1  Driver 2's button press: in a Tanner-action point TRIANGLE plays PED_ACTION_PRESSBUTTON and the action
 *               counts only at its frame 14 (free-roam points above + every Driver 2 story-mission action point via the
 *               U2 core: switches, garage doors, bombs). Off = the old rule (missions: done after standing 1 s).
 *   CHI_C528_CROWD=0  the stadium crowd off (inside CHI_C528; package asset assets/c528_env.bin, build_package CHI_C528=1).
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C + the disc's MISSIONS.BLK Take a Ride scripts, glaunch.c: mission 50 + 2 x city +
 * night; devtools/u2/disasm.py 50..57):
 *  - M50 / M51 (Chicago): thread T0 = point (-224184, 673865) r 200, actionFlag 0x5F0003 (the ticket booth) -> TriggerEvent(5),
 *    ShowPlayerMessage('You've unlocked a secret area', 2 s), SetCameraEvent; thread T3 = point (-209154, 671794) r 500 (inside
 *    the tunnel, by the car) -> TriggerEvent(6), AwardPlayerCheat(1), 'You've unlocked a secret car'; T2 = car target model 12
 *    (the Buick GSX) at (-210081, 673292) rot 1024, type 1 (parked), flags 0x30 (steal). T1 = a dummy point (never reached).
 *  - event.c TriggerEvent (GameLevel 0): 5 = PrepareSecretCar() + events.cameraEvent = chicagoDoor[0] + TriggerDoor(chicagoDoor[0]
 *    'WRGFLDDOOR' (-207616, 0, 659706) flags 0x50 (Y axis), open 800, closed 0, speed 25..50); 6 = TriggerDoor(chicagoDoor[1]
 *    'DOOR01' (-209152, -512, 668928) flags 0x40 (X axis), open 2496, closed 4096). Las Vegas (M54 / M55): T7 (129505, 5667)
 *    r 500 action -> TriggerEvent(8) = cameraEvent vegasDoor[4] + PrepareSecretCar + TriggerDoor(vegasDoor[4] 'GATE01' (123936,
 *    -170, 4928) 0x50, 3200 / 4096), 'You've unlocked a secret car', SetCameraEvent; car T6 (124604, 14316). Rio (M56 / M57): T3
 *    (-34983, 382653) r 500 action -> TriggerEvent(8) = PrepareSecretCar + TriggerDoor(rioDoor[4] / [5] 'GATE03' (-40432 / -39424,
 *    -17, 383328) 0x50, 700 / 2048 and 900 / 0) + cameraEvent rioDoor[4], 'You've unlocked a secret car', SetCameraEvent; car T6
 *    (-69914, 385231). Havana (M52: BASEDOOR + the LIFT event down to the secret base) is not ported (plan in NOTES '#183').
 *  - mission.c MRProcessTarget point: Long2DDistance <= radius (height targets: |posY + y| <= height); actionFlag: counter
 *    (actionFlag & 0xFFF0) >> 4 frames, SetPlayerMessage(string, 2, 0 s) when counter / 30 >= (actionFlag & 15),
 *    gTannerActionNeeded = 1, done on TannerActionHappening() (pedest.c: PED_ACTION_PRESSBUTTON at frame1 14); outside the
 *    radius the counter is cleared. MRCommand ShowPlayerMessage = SetPlayerMessage(string, priority 0, seconds).
 *  - pedest.c ControlTannerPed: TRIANGLE with gTannerActionNeeded -> SetupPressButton (type PRESSBUTTON, speed 0, frame1 0),
 *    PedPressButton = AnimatePed until frame1 15, then PED_ACTION_BACK + the rest state (tanner.c C204_ST_PRESS).
 *  - spool.c PrepareSecretCar: PingOutAllSpecialCivCars (civ_ai.c: every CIV_AI car of a special model), residentCarModels
 *    [SPECIAL] = 12, spool it; civ_ai.c CreateStationaryCivCar refuses model 12 until it is valid (the car target waits).
 *  - event.c SetSpecialCamera(SPECIAL_CAMERA_SET) one frame after SetCameraEvent (cameraDelay 1): camera x / z = the city's
 *    CameraHack (Chicago (-208006, 657039) angle.vy 198; Las Vegas (124092, 3494) 3988; Rio (camera z > 0) (-40920, 382170)
 *    3623), camera y and the other angles kept, gStopPadReads = 1; StepEvents' door branch: when the cameraEvent door reaches
 *    its target, SetSpecialCamera(SPECIAL_CAMERA_RESET) = camera x / z / angle.vy back, pads on.
 *  - envsound.c AddEnvSounds GameLevel 0 by day (not the night level): AddEnvSnd(1, 0, SOUND_BANK_ENVIRONMENT, 2, 0, -225275, 674800,
 *    -207350, 657910) (the ballpark) and (73730, -359430, 88070, -387080): type 1 = a box; gamesnd.c IdentifyZone: active while
 *    the camera is within min((0 + 7500) x 4, 22000) = 22000 of the box, CalcEffPos = the camera clamped into the box,
 *    UpdateEnvSnd: Start3DSoundVolPitch + LockChannel, SetChannelPosition3(vol - 2500, no velocity, flags 0x20 = proximity).
 *    Sample 2 of VOICES2 lump 21 (Chicago day effects: 8,576 B, 11025 Hz, looped).
 * Ours: state in a guest block (rewind / replays / save states restore it; reset when a new level starts), stepped at
 * GlobalTimeStep's entry after the U2 mission frame; doors = the level-100 stand-ins in our cells (Y doors: the cell object's
 * yang byte + the C240 draw remainder, colliding in their pose like Driver 2's EventCop; X doors: no collision while open, as
 * u2_events2.c); the secret car = u2_create_car (a parked model-5 record) once the special slot holds model 12 (specials_vblank
 * override); camera = Driver 1's fixed camera (mode 5, tracking off: the C317 code word) at the hack; messages in Driver 1's
 * mission-message look (u2_c315_message). AwardPlayerCheat (the menu's secret car) is NOT ported: in-session only (user).
 * M8: integer state + steppers (guest-portable); the camera / draw / SPU writes are host hooks like C235 / C240 / C383. */
static int c528_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C528"); v = e && *e == '1'; } return v; }
static int c529_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C529"); v = e && *e == '1'; } return v; }
static int c530_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C530"); v = e && *e == '1'; } return v; }
/* C605 (Infrastructure #198, 21.11., user probe 56 F17: 'Havana secret car: on entering, player controls disabled at once + the
 * cutscene camera POV, as in Driver 2'). REDRIVER2 event.c TriggerEvent(4) (GameLevel 1, stage != 0 = the player got into the
 * Mini on the lift): SetSpecialCamera(SPECIAL_CAMERA_WAIT) = cameraDelay 100 frames, cameraDelay.type = 1 and gStopPadReads = 1
 * AT ONCE; type 1 is SPECIAL_CAMERA_SET2 (event.h: SET 0, SET2 1, RESET 2, WAIT 3) -> HavanaCameraHack[6] (-453975, 429,
 * -127175) with camera_position.vy = -500 (doneFirstHavanaCameraHack untouched); the lift's stop -> SPECIAL_CAMERA_RESET.
 * #183's port read type 1 as SET (HavanaCameraHack[3], camera y kept) and its gStopPadReads only held Tanner's pad (C204):
 * in the Mini the player drove on for the 100 frames. CHI_C605=1 (runtime, default OFF): the delayed camera is SET2 with
 * HavanaCameraHack[6] / y -500 (x 1.32), and while a camera event (WAIT / SET) holds the pads the player's CAR pad is off
 * too (0x80096878 = U2's gStopPadReads word, as u2_cutplay.c; put back when the event ends). PS1 (M8): guest words. */
static int c605_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C605"); v = e && *e == '1'; } return v; }
static const int32_t c605_hack6[3] = { -453975, 429, -127175 };   /* HavanaCameraHack[6] */
/* C784 (Infrastructure #303, 03.12., user probe 70 snap 230137: 'once I got into the car there is supposed to be a camera position at
 * the bottom before transitioning to the next one; the first one is missing'): Take a Ride M53's main thread runs TriggerEvent(4)
 * alone (no SetCameraEvent) once the player is in the Mini; event.c TriggerEvent case 4 (GameLevel 1, stage != 0) =
 * SetSpecialCamera(SPECIAL_CAMERA_WAIT, 0) + event[1].node++ + events.cameraEvent = &event[1] AT ONCE. camera.c InitCamera places
 * no camera while events.cameraEvent != NULL (only BuildWorldMatrix): Driver 2's camera stays where it was at the bottom of the
 * shaft for cameraDelay's 100 frames and watches the Mini rise; StepEvents then runs SetSpecialCamera(type 1 = SET2, 1) =
 * HavanaCameraHack[6] / y -500 at the top (C605), and StepFromToEvent's stop runs RESET. Ours (C605) let Driver 1's chase camera
 * follow the Mini up for the 100 frames (the first view missing) and fired SET2 one frame early (the WAIT counted down on its own
 * trigger frame). CHI_C784=1 (runtime, default OFF, with CHI_C529 / CHI_C605): the WAIT holds Driver 1's camera (mode 5, no
 * tracking) at its position and angles of the trigger frame, SET2 after 100 whole frames, and SET2 / RESET keep the camera saved
 * at the WAIT (RESET puts back the chase mode the player had). Once per level like Driver 2 (the main thread passes once).
 * PS1 (M8): guest words (the C528 state block). With C784 the C604 lair (CHI_C604_LAIR, run earlier in the frame from the old
 * camera) is evaluated again after a camera-event write, as Driver 2's Havana3DOcclusion reads the frame's own camera: at the cut
 * from the bottom (deep: no sky) to SET2 at the top the first frame kept the hall's old pixels where the sky goes (seq +103). */
static int c784_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C784"); v = e && *e == '1'; } return v; }
static void c604_lair_frame(void);                              /* chicago/c604/c604_lair.c (same unit, included after) */
static int c528_crowd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C528_CROWD"); v = !(e && *e == '0'); } return v; }

/* ---- C530: gTannerActionNeeded of this game frame (the U2 core's mission points + the free-roam points below) ---- */
static int s_c530_need;
static void c530_begin(void) { s_c530_need = 0; }                     /* GlobalTimeStep entry, before the mission frame */
static void u2_c530_needed(void* u) { (void)u; if (c530_on()) s_c530_need = 1; }
int chi_c530_action_needed(void) { return c530_on() && s_c530_need; }

/* ---- per-city data (event.c tables; targets come from MISSIONS.BLK) ---- */
typedef struct { int32_t x, y, z; int flags, init, fin, vmin, vmax; uint32_t model; } C528Door;
typedef struct {
    int city, act_t, ev, msg_ev;            /* the Tanner-action target, its TriggerEvent, the message string's offset */
    int car_t;                              /* the model-12 car target */
    int pt_t, pt_ev, pt_msg;                /* a plain point that fires a second event (Chicago T3 -> 6), -1 none */
    int ndoor; C528Door door[2];            /* door 0 = the cameraEvent door of ev; Chicago: door 1 = pt_ev's */
    int32_t cam[2][3];                      /* CameraHack x, angle.vy, z (Rio: [1] when the camera z > 0) */
} C528City;
#define C528_PIVOT 0x10000                                      /* door flag (ours): the stand-in is turned about the event position */
#define C528_YOFS180 0x20000                                    /* door flag (ours): the stand-in's yang = (rotation + 2048) >> 6 (Rio's
                                                                 * rioDoor[5]: the level holds the mirrored leaf GATE04 at yang 32) */
#define C528_LIFT  9                                            /* cam_door: Havana's LIFT event (event[1]) */
static const C528City c528_cities[4] = {
    { D2C_CHICAGO, 0, 5, 97, 2, 3, 6, 127, 2,
      { { -207616, 0, 659706, 0x50, 800, 0, 25, 50, 1187u },          /* chicagoDoor[0] WRGFLDDOOR */
        { -209152, -512, 668928, 0x40, 2496, 4096, 25, 50, 1151u } }, /* chicagoDoor[1] DOOR01 */
      { { -208006, 198, 657039 }, { -208006, 198, 657039 } } },
    { D2C_VEGAS, 7, 8, 200, 6, -1, -1, -1, 1,
      { { 123936, -170, 4928, 0x50, 3200, 4096, 25, 50, 905u },       /* vegasDoor[4] GATE01 */
        { 0, 0, 0, 0, 0, 0, 0, 0, 0u } },
      { { 124092, 3988, 3494 }, { 124092, 3988, 3494 } } },
    { D2C_RIO, 3, 8, 121, 6, -1, -1, -1, 2,
      { { -40432, -17, 383328, 0x50, 700, 2048, 25, 50, 1236u },      /* rioDoor[4] GATE03 */
        { -39424, -17, 383328, 0x50 | C528_YOFS180, 900, 0, 25, 50, 1237u } },   /* rioDoor[5] GATE03: our stand-in = GATE04 */
      { { -276620, 3072, -321920 }, { -40920, 3623, 382170 } } },
    { D2C_HAVANA, 0, 3, 100, 2, -1, -1, -1, 1,                     /* M52 / M53: T0 = the base door switch, T1 = the lift switch */
      { { -487936, 0, -136689, 0x50 | C528_PIVOT, 1152, 0, 10, 20, 1493u },   /* havanaFixed[2] BASEDOOR */
        { 0, 0, 0, 0, 0, 0, 0, 0, 0u } },
      { { -491431, 3568, -139048 }, { -453981, 409, -128009 } } },   /* HavanaCameraHack[0] / [3] */
};
static const C528City* c528_city(void) {
    if (!chicago_active() || !s_d2sf || s_d2sf_scale <= 0) return NULL;
    for (int i = 0; i < 4; i++)
        if (c528_cities[i].city == s_assets_city) return (i == 0 ? c528_on() : c529_on()) ? &c528_cities[i] : NULL;
    return NULL;
}

/* ---- guest state ---- */
#define C528_MAGIC 0x38323543u                                  /* "C528" */
typedef struct {
    int32_t magic, last_fc, city, mission;
    int32_t stage[10];                                          /* event.c TriggerEvent's stage[] */
    int32_t done;                                               /* completed targets (bit = target index) */
    int32_t act[16];                                            /* actionFlag counters (frames) */
    int32_t rot[2], active[2], flags[2];                        /* the doors (FixedEvent rotation / active / flags 0x200) */
    int32_t cam, cam_door, cam_save[8];                         /* 0 none, 1 delay (SetCameraEvent), 2 on; door; remembered camera */
    int32_t prepared, car_k, car_x, car_z, taken;               /* PrepareSecretCar; the car target's record; taken by the player */
    int32_t msg_off, msg_timer, msg_prio;                       /* SetPlayerMessage (string offset in the mission, frames, priority) */
    int32_t pinged;                                             /* PingOutAllSpecialCivCars done */
    int32_t lift_y, lift_node, lift_timer;                      /* Havana: event[1] LIFT (position.vy, node index, timer) */
    int32_t cam_wait, hav_first;                                /* SPECIAL_CAMERA_WAIT delay; doneFirstHavanaCameraHack */
    int32_t c605_set2, c605_pads;                               /* C605: the delayed SET is SET2; 0x80096878 set by us */
    int32_t c784_frz;                                           /* C784: the WAIT's frozen camera saved in cam_save (1) */
} C528State;
static uint32_t s528_guest;
static C528State s528;
static void c528_load(void) { uint32_t* w = (uint32_t*)&s528; for (uint32_t k = 0; k < sizeof s528 / 4u; k++) w[k] = psx_mod_read_word(s528_guest + 4u * k); }
static void c528_store(void) {
    const uint32_t* w = (const uint32_t*)&s528;
    for (uint32_t k = 0; k < sizeof s528 / 4u; k++) if (psx_mod_read_word(s528_guest + 4u * k) != w[k]) psx_mod_write_word(s528_guest + 4u * k, w[k]);
}

/* the Take a Ride mission's data (MISSIONS.BLK 50 + 2 x city + night; the U2 plugin's blk) */
static const uint8_t* c528_mission(int* len) {
    u2_blk_load();
    int n = 50 + 2 * s_assets_city + (s_chi_night ? 1 : 0);
    if (s_u2_blk_state != 1 || n * 4 + 4 > s_u2_blk_n) return NULL;
    uint32_t hdr = (uint32_t)le32(s_u2_blk + 4 * n), off = hdr & 0x7FFFFu, ln = hdr >> 19;
    if (!hdr || off + ln > (uint32_t)s_u2_blk_n || ln < 132u + 16u * 64u || le32(s_u2_blk + off) != MISSION_IDENT) return NULL;
    *len = (int)ln;
    return s_u2_blk + off;
}
static void c528_target(const uint8_t* m, int i, int32_t* t) { int32_t size = le32(m + 4); for (int k = 0; k < 16; k++) t[k] = le32(m + size + 64 * i + 4 * k); }
static const char* c528_string(int off) {
    int len; const uint8_t* m = c528_mission(&len);
    if (!m || off < 0) return NULL;
    int32_t size = le32(m + 4), nstr = le32(m + 40), so = size + 16 * 64 + 4 * nstr;
    if (so + off >= len) return NULL;
    return (const char*)m + so + off;
}
static void c528_message(int off, int prio, int secs) {        /* SetPlayerMessage */
    if (s528.msg_timer && s528.msg_prio > prio) return;
    s528.msg_off = off; s528.msg_timer = secs * 30; s528.msg_prio = prio;
}

/* ---- doors (event.c TriggerDoor / StepEvents' door branch, as u2_events2.c) ---- */
static void c587_ext_door_sound(int city, int start, int32_t x, int32_t z);   /* C587 (#195): TriggerDoor's motor sound (CHI_C587 only) */
static void c528_trigger_door(const C528City* c, int d, int i) {
    if (c->city == D2C_VEGAS) c587_ext_door_sound(c->city, 1, c->door[d].x, c->door[d].z);   /* C587: event 8 = TriggerDoor(.., 1) */
    if (s528.stage[i] == 0) {
        if ((c->door[d].flags & 0x30) != 0x10) s528.flags[d] &= ~0x200;
        s528.active[d] = 2;
    } else {
        s528.active[d] = 1;
        s528.flags[d] |= 0x200;
        s528.stage[i] = -1;
    }
    fprintf(stdout, "driver.chicago: C528 f%d TriggerEvent %d: door %d (model %u) %s\n", (int)s528.last_fc, i, d,
            (unsigned)c->door[d].model, s528.active[d] == 2 ? "opens" : "closes");
}
static void c528_step_doors(const C528City* c) {
    for (int d = 0; d < c->ndoor; d++) {
        const C528Door* dr = &c->door[d];
        if (!s528.active[d]) continue;
        int32_t rot = s528.rot[d], target = s528.active[d] == 1 ? dr->fin : dr->init;
        int32_t ang = u2e2_iabs(rot - dr->init) * 2048 / u2e2_iabs(dr->fin - dr->init);
        int32_t sign = (target - rot) >> 31;
        rot += ((dr->vmin + ((d2sf_rsin(ang) * (dr->vmax - dr->vmin)) >> 12)) ^ sign) - sign;
        if ((((target - rot) ^ sign) - sign) < 0) {
            rot = target; s528.active[d] = 0;
            c587_ext_door_sound(c->city, 0, dr->x, dr->z);         /* C587 (#195): SetMSoundVar(3) (CHI_C587 only) */
            if (s528.cam == 2 && s528.cam_door == d) s528.cam = 3;    /* SetSpecialCamera(SPECIAL_CAMERA_RESET) */
        }
        s528.rot[d] = (int32_t)(int16_t)rot;
    }
}
/* ---- Havana: event[1] = the LIFT (event.c SetUpEvents GameLevel 1: flags 0x4212 = from-to (0x10) along y (0x4000), an EventCop
 * (0x200), node = HavanaMiniData + 1 = {3995, 4605, 0}, speed data[0] 50, position (-455167, 3995, -125439), timer -1; StepFromToEvent;
 * EventSurface: the lift's surface (surface index 16 | 1) is a flat plane at the event's height (sdHeightOnPlane -d, d = position.vy).
 * Our stand-in (level-100 LIFT, model 1507) stands at (-455168, 4741, -125440). ---- */
static const int32_t c528_lift_nodes[3] = { 3995, 4605, 0 };
static void c587_ext_lift_sound(int start);                    /* C590 (#195, chicago/c587/c587_interact.c): the lift motor */
#define C528_LIFT_X (-455167)
#define C528_LIFT_Z (-125439)
#define C528_LIFT_STANDIN_Y 4741
static int32_t s528_lift_h = 0x7FFFFFFF;                        /* host copy for the surface hook (height, y up), none = 0x7FFFFFFF */
static void c528_step_lift(void) {                              /* StepFromToEvent (direction 0x4000: y, eased within 1024) */
    if (s528.lift_timer > 0) { s528.lift_timer--; return; }
    if (s528.lift_timer != 0) return;
    const int32_t* node = &c528_lift_nodes[s528.lift_node];
    int32_t cur = s528.lift_y, to = node[1];
    int32_t d = cur - node[0], d2 = to - cur;
    int32_t md = u2e2_iabs(d2) < u2e2_iabs(d) ? u2e2_iabs(d2) : u2e2_iabs(d);
    int32_t df = (to - node[0]) >> 31;
    if (md > 1024) md = 50 ^ df;
    else md = (((50 - 1) * d2sf_rsin(md)) / 4096 + 1) ^ df;
    cur += md - df;
    if ((d2 ^ (to - cur)) < 0) {
        cur = to; s528.lift_timer = -1;
        c587_ext_lift_sound(0);                                 /* C590 (#195): StepFromToEvent's SetMSoundVar(3) (CHI_C587 only) */
        if (s528.cam_door == C528_LIFT && (s528.cam == 2 || s528.cam == 1)) s528.cam = 3;   /* SetSpecialCamera(RESET) */
        else if (s528.cam_door == C528_LIFT && s528.cam == 4) s528.cam = 0;
        fprintf(stdout, "driver.chicago: C528 f%d the lift stopped at %d\n", (int)s528.last_fc, (int)cur);
    }
    s528.lift_y = cur;
}
/* c235_event_plane (city 1): the lift's surface at its current height (EventSurface: plane->d = position.vy) */
static const uint8_t* c528_lift_plane(const uint8_t* pl) {
    if (s528_lift_h == 0x7FFFFFFF || !pl) return NULL;
    int sid = le16(pl);
    if (sid < 16 || sid >= 32 || (sid & 0xFFEF) != 1) return NULL;
    static uint8_t ring[8][12]; static unsigned rk;
    uint8_t* o = ring[rk++ & 7u];
    int32_t d = s528_lift_h ^ 0x40000000;                       /* sdHeightOnPlane: (d >> 1 ^ d) & 0x40000000 -> d ^ 0x40000000 */
    memset(o, 0, 12);
    o[0] = (uint8_t)sid; o[1] = (uint8_t)(sid >> 8); o[4] = 0x00; o[5] = 0x40;   /* b = 0x4000 (flat) */
    o[8] = (uint8_t)d; o[9] = (uint8_t)(d >> 8); o[10] = (uint8_t)(d >> 16); o[11] = (uint8_t)(d >> 24);
    return o;
}
/* Driver 2 lifts / lowers the cars on it by physics (4 sub-steps); Driver 1 does not step a parked record and its single step
 * lets a car hang above a sinking floor: every car standing on the lift (its D2 surface 17, within 300 of the floor) moves with
 * it (beyond Driver 2's code, its result). Car 0 too (the player in the Mini, Tanner on foot as C204's body). */
static void c528_carry_lift(int32_t old_y, int32_t new_y) {
    if (old_y == new_y) return;
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t dy = (int32_t)lround(-(new_y - old_y) * sc);       /* D1 y up */
    for (int k = 0; k <= U2_NTRAFFIC; k++) {
        if (k > 0 && !u2_rec_live(k)) continue;
        uint32_t a = U2_CAR(k);
        int32_t x = (int32_t)psx_mod_read_word(a + 0x18u), y = (int32_t)psx_mod_read_word(a + 0x1Cu), z = (int32_t)psx_mod_read_word(a + 0x20u);
        int32_t x2 = u2_to_d2(x, 0), z2 = u2_to_d2(z, 1);
        const uint8_t* pl = d2sf_cell(x2, z2, 0);
        if (!pl || (le16(pl) & 0xFFEF) != 1) continue;
        int32_t floor1 = (int32_t)lround(-old_y * sc);
        if (labs(y - floor1) > 400) continue;
        psx_mod_write_word(a + 0x1Cu, (uint32_t)(y + dy));
        psx_mod_write_word(a + 0x28u, (uint32_t)((int32_t)psx_mod_read_word(a + 0x28u) + dy * 16));
        psx_mod_write_word(a + 0xCCu, (uint32_t)((int32_t)psx_mod_read_word(a + 0xCCu) + dy));
    }
}

/* the door's cell object (the stand-in): the NEAREST object of its model (Rio's two GATE03 stand 1008 apart; u2e2_find_obj
 * takes the first within 1500) */
static uint32_t c528_find_obj(uint32_t id, int32_t x, int32_t z) {
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u), best = 0;
    int64_t bd = -1;
    for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++) {
        int q, ld; int32_t reg, c = u2e2_cell_of(x + 3000 * dx, z + 3000 * dz, &q, &reg, &ld);
        if (c < 0 || !ld) continue;
        uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
        for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
            uint32_t ob = objs + 16u * psx_mod_read_half(lst + 4u * k);
            if ((psx_mod_read_word(ob + 12u) >> 16) == id) {
                int64_t ex = u2e2_rd(ob) - x, ez = u2e2_rd(ob + 8u) - z, d = ex * ex + ez * ez;
                if (d < 1500LL * 1500 && (bd < 0 || d < bd)) { bd = d; best = ob; }
            }
            k = psx_mod_read_half(lst + 4u * k + 2u);
        }
    }
    return best;
}
/* the doors' cell objects: Y doors turned by the object's yang byte (draw + collision: Driver 2's EventCop yang = rotation >> 6),
 * X doors without collision while open (TriggerDoor clears 0x200) - u2_events2.c's rules */
static uint32_t s528_dobj[2]; static int s528_nocoll[2];
static void c528_door_objects(const C528City* c) {
    if (c->city == D2C_RIO) {                                   /* #183 r3: CHI_C529_LEV (20.11.) added a GATE03 copy at rioDoor[5], but */
        int32_t cx = u2_to_d1(-39424, 0), cz = u2_to_d1(383328, 1);   /* the level already holds that leaf (GATE04, kept by */
        uint32_t ob = c528_find_obj(1236u, cx, cz);              /* C234): the copy stood closed in the opening -> moved off the map */
        if (ob && labs(u2e2_rd(ob) - cx) < 300 && labs(u2e2_rd(ob + 8u) - cz) < 300) {
            psx_mod_write_word(ob, (uint32_t)(u2e2_rd(ob) + 2000000));
            fprintf(stdout, "driver.chicago: C529 f%d Rio: the extra GATE03 copy at rioDoor[5] moved off the map (GATE04 is the leaf)\n", (int)s528.last_fc);
        }
    }
    for (int d = 0; d < c->ndoor; d++) {
        const C528Door* dr = &c->door[d];
        if ((dr->flags & 0x30) == 0x10 && !(dr->flags & C528_PIVOT)) {
            uint32_t ob = s528_dobj[d];
            if (!ob || (psx_mod_read_word(ob + 12u) >> 16) != dr->model) ob = s528_dobj[d] = c528_find_obj(dr->model, u2_to_d1(dr->x, 0), u2_to_d1(dr->z, 1));
            {   static uint32_t told[2];                      /* one line per door and find result change */
                uint32_t key = ob ? ob : 1u;
                if (s528.rot[d] != dr->fin && told[d] != key) {
                    told[d] = key;
                    fprintf(stdout, "driver.chicago: C528 f%d door %d (model %u) stand-in %s%08x\n", (int)s528.last_fc, d, (unsigned)dr->model,
                            ob ? "cell object " : "NOT found in the loaded cells ", (unsigned)ob);
                }
            }
            if (ob) {
                uint8_t y = (uint8_t)(((s528.rot[d] + ((dr->flags & C528_YOFS180) ? 2048 : 0)) >> 6) & 63);
                if (psx_mod_read_byte(ob + 13u) != y) psx_mod_write_byte(ob + 13u, y);
            }
            {   /* test aid CHI_C529_YNOCOLL=1 (diagnosis): a Y door without collision while not shut */
                static int yn = -1; if (yn < 0) { const char* e = getenv("CHI_C529_YNOCOLL"); yn = e && *e == '1'; }
                int off = yn && s528.rot[d] != dr->fin;
                if (off || s528_nocoll[d]) { u2e2_nocoll(dr->model, off); s528_nocoll[d] = off; }
            }
        } else {
            int off = (dr->flags & C528_PIVOT) ? s528.rot[d] != dr->fin : !(s528.flags[d] & 0x200);
            if (off || s528_nocoll[d]) { u2e2_nocoll(dr->model, off); s528_nocoll[d] = off; }
        }
    }
}
/* C240's stand-in transform: the remainder of a Y door's rotation (yang carries rotation & ~63), an X door's whole angle */
static int c528_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]) {
    if (!s528_guest || s_u2_run) return 0;
    const C528City* c = c528_city();
    if (!c) return 0;
    if (c->city == D2C_HAVANA && model == 1507u && labs(x - u2_to_d1(C528_LIFT_X, 0)) < 1500 && labs(z - u2_to_d1(C528_LIFT_Z, 1)) < 1500) {
        if (psx_mod_read_word(s528_guest) != C528_MAGIC) return 0;   /* the LIFT drawn at the event's height (DrawEvents) */
        int32_t ly = (int32_t)psx_mod_read_word(s528_guest + (uint32_t)offsetof(C528State, lift_y));
        double I[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        memcpy(T, I, sizeof I);
        np[0] = x; np[1] = y + (int32_t)lround((ly - C528_LIFT_STANDIN_Y) * (double)s_d2sf_scale / 65536.0); np[2] = z;
        return 1;
    }
    int hit = -1; int64_t bd = -1;
    for (int d = 0; d < c->ndoor; d++) {                       /* the nearest door of this model */
        const C528Door* dr = &c->door[d];
        if (dr->model != model) continue;
        int64_t ex = x - u2_to_d1(dr->x, 0), ez = z - u2_to_d1(dr->z, 1), dd = ex * ex + ez * ez;
        if (dd < 2000LL * 2000 && (bd < 0 || dd < bd)) { bd = dd; hit = d; }
    }
    for (int d = hit; d >= 0; d = -1) {
        const C528Door* dr = &c->door[d];
        if (psx_mod_read_word(s528_guest) != C528_MAGIC) return 0;
        int32_t rot = (int32_t)psx_mod_read_word(s528_guest + (uint32_t)offsetof(C528State, rot) + 4u * (uint32_t)d);
        int ax = dr->flags & 0x30, piv = (dr->flags & C528_PIVOT) != 0;
        int32_t base = piv ? dr->fin : ax == 0x10 ? (s528_dobj[d] ? (rot & ~63) : dr->fin) : 0;
        if (rot == base || (ax != 0x10 && rot == dr->fin)) return 0;
        double a = (rot - base) * 6.283185307179586 / 4096.0, cs = cos(a), sn = sin(a);
        if (ax == 0x10) { double t[3][3] = { { cs, 0, sn }, { 0, 1, 0 }, { -sn, 0, cs } }; memcpy(T, t, sizeof t); }
        else if (ax == 0x20) { double t[3][3] = { { cs, -sn, 0 }, { sn, cs, 0 }, { 0, 0, 1 } }; memcpy(T, t, sizeof t); }
        else { double t[3][3] = { { 1, 0, 0 }, { 0, cs, -sn }, { 0, sn, cs } }; memcpy(T, t, sizeof t); }
        np[0] = x; np[1] = y; np[2] = z;
        if (piv) {                                              /* turned about the event position (DrawEvents' pivot) */
            double px = u2_to_d1(dr->x, 0), pz = u2_to_d1(dr->z, 1), dx = x - px, dz = z - pz;
            np[0] = (int32_t)lround(px + T[0][0] * dx + T[0][2] * dz);
            np[2] = (int32_t)lround(pz + T[2][0] * dx + T[2][2] * dz);
        }
        return 1;
    }
    return 0;
}

/* ---- the camera event (event.c SetSpecialCamera SET / RESET; Driver 1's fixed camera, as u2_cutplay.c) ---- */
static const int32_t* c528_hack(const C528City* c) {          /* SetSpecialCamera's hackCamera for this city */
    if (c->city == D2C_RIO) return u2_to_d2(s528.cam_save[4], 1) > 0 ? c->cam[1] : c->cam[0];
    if (c->city == D2C_HAVANA) return s528.hav_first == 2 ? c->cam[1] : c->cam[0];   /* doneFirstHavanaCameraHack */
    return c->cam[0];
}
static void c528_camera(const C528City* c) {
    if (s528.cam == 4 && --s528.cam_wait <= 0) { s528.cam = 1; s528.c605_set2 = c605_on() && c->city == D2C_HAVANA; }   /* SPECIAL_CAMERA_WAIT: cameraDelay 100 -> type 1 (C605: = SET2) */
    if (psx_mod_read_byte(0x80096899u) != 0u) {                 /* a replay: Driver 1's replay camera (Driver 2 NoPlayerControl) */
        if (s528.cam == 1) { s528.cam = 2; if (c->city == D2C_HAVANA && !s528.c605_set2) s528.hav_first = s528.hav_first ? 2 : 1; }
        if (s528.cam == 3) { s528.cam = 0; s528.c784_frz = 0; }
        return;
    }
    if (s528.cam == 4 && c784_on() && c->city == D2C_HAVANA) {  /* C784: events.cameraEvent set, InitCamera idle = the camera stays */
        if (!s528.c784_frz) {
            s528.c784_frz = 1;
            s528.cam_save[0] = psx_mod_read_byte(KP_MODE); s528.cam_save[1] = psx_mod_read_byte(KP_TRACK);
            for (uint32_t k = 0; k < 3u; k++) s528.cam_save[2 + k] = (int32_t)psx_mod_read_word(KP_POS + 4u * k);
            for (uint32_t k = 0; k < 3u; k++) s528.cam_save[5 + k] = (int16_t)psx_mod_read_half(KP_ANG + 2u * k);
            fprintf(stdout, "driver.chicago: C784 f%d SPECIAL_CAMERA_WAIT: camera held at the bottom (%d %d %d, angle %d %d) for %d frames\n",
                    (int)s528.last_fc, (int)s528.cam_save[2], (int)s528.cam_save[3], (int)s528.cam_save[4], (int)s528.cam_save[5],
                    (int)s528.cam_save[6], (int)s528.cam_wait);
        }
        u2kp_code(1);                                           /* mode 5 at the saved spot, no tracking (BuildWorldMatrix only) */
        psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
        for (uint32_t k = 0; k < 3u; k++) psx_mod_write_word(KP_POS + 4u * k, (uint32_t)s528.cam_save[2 + k]);
        for (uint32_t k = 0; k < 3u; k++) psx_mod_write_half(KP_ANG + 2u * k, (uint16_t)s528.cam_save[5 + k]);
        return;
    }
    if (s528.cam == 1) {
        if (c->city == D2C_HAVANA && !s528.c605_set2) s528.hav_first = s528.hav_first ? 2 : 1;                     /* cameraDelay: SET on the next frame (C605: SET2 leaves doneFirst) */
        s528.cam = 2;
        if (!s528.c784_frz) {                                   /* C784: SET2 after the WAIT keeps the camera saved at the WAIT */
            s528.cam_save[0] = psx_mod_read_byte(KP_MODE); s528.cam_save[1] = psx_mod_read_byte(KP_TRACK);
            for (uint32_t k = 0; k < 3u; k++) s528.cam_save[2 + k] = (int32_t)psx_mod_read_word(KP_POS + 4u * k);
            for (uint32_t k = 0; k < 3u; k++) s528.cam_save[5 + k] = (int16_t)psx_mod_read_half(KP_ANG + 2u * k);
        }
        fprintf(stdout, "driver.chicago: C528 f%d camera event on (door %d): camera at the CameraHack\n", (int)s528.last_fc, s528.cam_door);
    }
    if (s528.cam == 3) {                                        /* SPECIAL_CAMERA_RESET */
        psx_mod_write_byte(KP_MODE, (uint8_t)s528.cam_save[0]); psx_mod_write_byte(KP_TRACK, (uint8_t)s528.cam_save[1]);
        psx_mod_write_half(KP_ANG + 2u, (uint16_t)s528.cam_save[6]);
        u2kp_code(0);
        s528.cam = 0; s528.c605_set2 = 0; s528.c784_frz = 0;
        fprintf(stdout, "driver.chicago: C528 f%d camera event off (the door is open): the camera back, pads on\n", (int)s528.last_fc);
        return;
    }
    if (s528.cam != 2) return;
    const int32_t* h = s528.c605_set2 ? c605_hack6 : c528_hack(c);   /* C605: SET2 = HavanaCameraHack[6] */
    u2kp_code(1);                                               /* Driver 1's live-play mode 5 tracks car 0: off */
    psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
    psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(h[0], 0));
    psx_mod_write_word(KP_POS + 4u, (uint32_t)(s528.c605_set2 ? (int32_t)((-500LL * s_d2sf_scale) >> 16) : s528.cam_save[3]));   /* camera_position.vy kept (C605 SET2: -500) */
    psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(h[2], 1));
    psx_mod_write_half(KP_ANG, (uint16_t)s528.cam_save[5]); psx_mod_write_half(KP_ANG + 2u, (uint16_t)(h[1] & 4095));
    psx_mod_write_half(KP_ANG + 4u, (uint16_t)s528.cam_save[7]);
}
static int s528_stop_pads;                                      /* gStopPadReads (host copy of s528.cam == 2) */
int chi_c587_stop_pads(void);                                   /* C587 (#195): its camera event (CHI_C587 only) */
int chi_c528_stop_pads(void) { return s528_stop_pads || chi_c587_stop_pads(); }

/* ---- PrepareSecretCar / the car target ---- */
static uint32_t c528_spc_override(void) {                       /* specials_vblank: residentCarModels[SPECIAL] = 12 */
    if (!s528_guest || s_u2_run || !c528_city() || psx_mod_read_word(s528_guest) != C528_MAGIC) return 0;
    return psx_mod_read_word(s528_guest + (uint32_t)offsetof(C528State, prepared)) ? 12u : 0u;
}
static void c528_prepare(void) {
    if (s528.prepared) return;
    s528.prepared = 1;
    int n = 0;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {                    /* PingOutAllSpecialCivCars */
        uint32_t r = U2_REC(k - 1);
        if (!u2_rec_live(k) || psx_mod_read_byte(r + 0x10u) != 5u || k == chi_c204_left_car()) continue;
        u2_rec_free(k); n++;
    }
    fprintf(stdout, "driver.chicago: C528 f%d PrepareSecretCar: model 12 %s in the specials asset, %d special civilian(s) pinged out\n",
            (int)s528.last_fc, c316_spc_has(12u) ? "is" : "is NOT", n);
}
static int c528_rec_reserved(int r) {            /* u2_rec_reserved: C129 / C204 leave the secret car's record parked */
    if (!s528_guest || s_u2_run || psx_mod_read_word(s528_guest) != C528_MAGIC) return 0;
    int32_t k = (int32_t)psx_mod_read_word(s528_guest + (uint32_t)offsetof(C528State, car_k));
    return k > 0 && k == r + 1 && !psx_mod_read_word(s528_guest + (uint32_t)offsetof(C528State, taken));
}
static void c528_car(const C528City* c, const uint8_t* m, int32_t px, int32_t pz) {
    if (!s528.prepared || s528.taken) return;
    int k = s528.car_k;
    if (k > 0 && chi_c204_player_model() == 5 && psx_mod_read_byte(U2_REC(k - 1) + 1u) != 1u) {   /* C204 took it (record freed) */
        s528.car_k = 0; s528.taken = 1;
        fprintf(stdout, "driver.chicago: C528 f%d the player drives the secret car\n", (int)s528.last_fc);
        return;
    }
    /* Driver 1's traffic manager pings a parked record out (state 0, back on its free stack) while the car still stands where
     * it was made: Driver 2 pings a car out only beyond 24000 of the player (civ_ai.c CheckPingOut), so the record is taken
     * back as u2_car_info does for mission cars (same frame, after Driver 1's dispatcher) */
    if (k > 0 && psx_mod_read_byte(U2_REC(k - 1) + 1u) == 0u && psx_mod_read_byte(U2_REC(k - 1)) + 1 == k
        && psx_mod_read_byte(U2_CAR(k) + 2u) == 5u) {
        int32_t cx = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u), cz = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u);
        int32_t wx = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), wz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
        int64_t dx = cx - u2_to_d1(s528.car_x, 0), dz = cz - u2_to_d1(s528.car_z, 1), ex = cx - wx, ez = cz - wz, r = 24000LL * 132 / 100;
        uint32_t n = psx_mod_read_word(U2_POOL_USED);
        if (dx * dx + dz * dz <= 600LL * 600LL && ex * ex + ez * ez <= r * r && n < (uint32_t)U2_NTRAFFIC) {
            for (uint32_t j = n; j < (uint32_t)U2_NTRAFFIC; j++)
                if (psx_mod_read_byte(U2_POOL_STACK + j) == (uint8_t)(k - 1)) {
                    psx_mod_write_byte(U2_POOL_STACK + j, psx_mod_read_byte(U2_POOL_STACK + n));
                    psx_mod_write_byte(U2_POOL_STACK + n, (uint8_t)(k - 1));
                    psx_mod_write_word(U2_POOL_USED, n + 1u);
                    psx_mod_write_byte(U2_REC(k - 1) + 1u, 1u);
                    psx_mod_write_word(U2_REC(k - 1) + 0x28u, 0xFFFFFFFFu);
                    static uint32_t told; if (told != (uint32_t)s528.last_fc / 300u) { told = (uint32_t)s528.last_fc / 300u;
                        fprintf(stdout, "driver.chicago: C528 f%d secret car %d: Driver 1's ping-out undone (Driver 2 keeps it within 24000)\n", (int)s528.last_fc, k); }
                    break;
                }
        }
    }
    if (k > 0 && u2_rec_live(k) && psx_mod_read_byte(U2_CAR(k) + 2u) == 5u && psx_mod_read_byte(U2_REC(k - 1) + 1u) == 1u) {
        int32_t cx = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u), cz = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u);
        int64_t dx = cx - u2_to_d1(s528.car_x, 0), dz = cz - u2_to_d1(s528.car_z, 1);
        if (dx * dx + dz * dz < 3000LL * 3000LL) {             /* the target's car (pushed around at most): its position */
            s528.car_x = u2_to_d2(cx, 0); s528.car_z = u2_to_d2(cz, 1);
            return;
        }
        /* C417's case: Driver 1's spawner dropped the farthest record and handed it to a new car in the same call */
    }
    if (k > 0) {                                                /* gone: taken by the player, or pinged out (slot -1) */
        s528.car_k = 0;
        fprintf(stdout, "driver.chicago: C528 f%d secret car %d gone (record state %u, model %u)\n", (int)s528.last_fc, k,
                (unsigned)psx_mod_read_byte(U2_REC(k - 1) + 1u), (unsigned)psx_mod_read_byte(U2_CAR(k) + 2u));
        if (chi_c204_player_model() == 5) {
            s528.taken = 1;
            fprintf(stdout, "driver.chicago: C528 f%d the player drives the secret car\n", (int)s528.last_fc);
            return;
        }
    }
    int32_t t[16];
    c528_target(m, c->car_t, t);
    if (t[T_TYPE] != TGT_CAR || t[T_D7] != 12) return;
    if (s528.car_x || s528.car_z) { t[T_X] = s528.car_x; t[T_Z] = s528.car_z; }
    if (dist2d(t[T_X], t[T_Z], px, pz) >= 18000u || s_spc_cur != 12u) return;   /* MRRequestCar; CreateStationaryCivCar: specModelValid */
    int32_t ox, oz;
    k = u2_create_car(NULL, t, &ox, &oz);
    if (k <= 0) return;
    s528.car_k = k; s528.car_x = t[T_X]; s528.car_z = t[T_Z];
    fprintf(stdout, "driver.chicago: C528 f%d secret car (model 12) -> car %d at D2 (%d, %d) rot %d\n", (int)s528.last_fc, k,
            (int)t[T_X], (int)t[T_Z], (int)t[T_D5]);
}

/* ---- TriggerEvent (the ported events only) ---- */
static void c528_event(const C528City* c, int i) {
    if (i < 0 || i >= 10) return;
    if (c->city == D2C_HAVANA && i == 4) {                      /* event.c TriggerEvent(4), GameLevel 1: the lift */
        if (s528.stage[4] != 0) {                               /* SetSpecialCamera(SPECIAL_CAMERA_WAIT) + node++ */
            s528.cam = 4; s528.cam_wait = c784_on() ? 101 : 100;   /* C784: StepEvents counts from the next frame (100 whole frames) */
            s528.lift_node = 1;
        }
        s528.lift_timer = 0;
        c587_ext_lift_sound(1);                                 /* C590 (#195): SetMSoundVar(1, &event[1].position) (CHI_C587 only) */
        s528.cam_door = C528_LIFT;                              /* events.cameraEvent = &event[1] */
        fprintf(stdout, "driver.chicago: C528 f%d TriggerEvent 4 stage %d: the lift moves %d -> %d\n", (int)s528.last_fc,
                (int)s528.stage[4], (int)c528_lift_nodes[s528.lift_node], (int)c528_lift_nodes[s528.lift_node + 1]);
        s528.stage[4]++;
        return;
    }
    if (i == c->ev) {
        c528_prepare();
        s528.cam_door = 0;                                      /* events.cameraEvent = door 0 */
        for (int d = 0; d < (c->city == D2C_RIO ? 2 : 1); d++) c528_trigger_door(c, d, i);
    } else if (i == c->pt_ev && c->ndoor > 1) {
        c528_trigger_door(c, 1, i);
    }
    s528.stage[i]++;
}

/* mission.c MRProcessTarget, point branch: 1 = done this frame */
static int c528_point(const uint8_t* m, int ti, int32_t px, int32_t py, int32_t pz, int happening) {
    int32_t t[16];
    c528_target(m, ti, t);
    if (t[T_TYPE] != TGT_POINT) return 0;
    if (dist2d(t[T_X], t[T_Z], px, pz) > (uint32_t)t[T_D5]) { s528.act[ti] = 0; return 0; }
    int32_t af = t[T_D9];
    if (t[T_D7] != 0) { int32_t dy = t[T_D6] + py; if (dy < 0) dy = -dy; if (t[T_D7] < dy) s528.act[ti] = 0; }
    if (!af) return 1;
    int32_t val = s528.act[ti] + 1;                             /* ((actionFlag & 0xFFF0) >> 4) + 1 */
    static int32_t lastlog = -100000;
    if (val == 1 && s528.last_fc - lastlog > 300) lastlog = s528.last_fc, fprintf(stdout, "driver.chicago: C528 f%d in the action point T%d (TRIANGLE = the button)\n", (int)s528.last_fc, ti);
    if ((af & 15) <= val / 30) c528_message(af >> 16, 2, 0);
    s528.act[ti] = val & 0xFFF;
    s_c530_need = 1;                                            /* gTannerActionNeeded */
    return happening;
}

static uint32_t s528_level_vb;
static void c528_frame(void) {
    const C528City* c = c528_city();
    s528_stop_pads = 0;
    s528_lift_h = 0x7FFFFFFF;
    if (!c || s_u2_run || psx_mod_read_word(0x800967F4u) != 0x17u) return;   /* Take a Ride (Driver 1 game type 0x17) only */
    int len; const uint8_t* m = c528_mission(&len);
    if (!m) { static int told; if (!told++) fprintf(stdout, "driver.chicago: C528 no Take a Ride mission data (u2_missions.blk): off\n"); return; }
    if (!s528_guest) s528_guest = psx_mod_alloc_guest_memory((sizeof(C528State) + 15u) & ~15u, 16u);
    if (!s528_guest) return;
    int32_t fc = (int32_t)psx_mod_read_word(U2_FRAME);
    c528_load();
    int mission = 50 + 2 * c->city + (s_chi_night ? 1 : 0);
    if (s528.magic != C528_MAGIC || fc < s528.last_fc || s528.city != c->city || s528.mission != mission) {   /* a new level */
        memset(&s528, 0, sizeof s528);
        s528.magic = C528_MAGIC; s528.city = c->city; s528.mission = mission;
        for (int d = 0; d < c->ndoor; d++) { s528.rot[d] = c->door[d].fin; s528.flags[d] = 0x200; }   /* InitDoor */
        s528.lift_y = c528_lift_nodes[0]; s528.lift_timer = -1;  /* Havana event[1] (SetUpEvents) */
        memset(s528_dobj, 0, sizeof s528_dobj);
        for (int d = 0; d < 2; d++) if (s528_nocoll[d]) { u2e2_nocoll(c->door[d].model, 0); s528_nocoll[d] = 0; }
        fprintf(stdout, "driver.chicago: C528 f%d Take a Ride mission %d (%s): secret-car script on\n", (int)fc, mission, s_d2c[c->city].name);
    }
    s528.last_fc = fc;
    if (s528.msg_timer > 0) s528.msg_timer--;
    /* StepEvents (before HandleMission): doors, the camera delay, Havana's lift */
    c528_step_doors(c);
    if (c->city == D2C_HAVANA) {
        int32_t was = s528.lift_y;
        c528_step_lift();
        c528_carry_lift(was, s528.lift_y);
        s528_lift_h = -s528.lift_y;
        u2e2_nocoll(1507u, 1);                                  /* the LIFT stand-in: its surface carries, not its box */
    }
    /* HandleMission: the player (car 0 = Tanner on foot) in Driver 2 units, as u2_player */
    int32_t x1 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), y1 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu), z1 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int32_t px = u2_to_d2(x1, 0), pz = u2_to_d2(z1, 1), py = (int32_t)(((int64_t)y1 << 16) / s_d2sf_scale);   /* y up: players.c pos[1] = -ped vy */
    int32_t tx, tz;
    int st = chi_c204_action_state(&tx, &tz);
    if (st >= 0) { px = u2_to_d2(tx, 0); pz = u2_to_d2(tz, 1); }   /* on foot: player[].pos = Tanner (his block, as C204 keeps it) */
    int happening = c530_on() ? st == 1 : 0;
    /* the action thread: without CHI_C530 the old free-roam rule = standing in the point 1 s (as the U2 core's old rule) */
    if (!(s528.done & (1 << c->act_t))) {
        int done = c528_point(m, c->act_t, px, py, pz, happening);
        if (!c530_on()) { s_c530_need = 0; done = st >= 0 && s528.act[c->act_t] >= 30; }
        if (done) {
            s528.done |= 1 << c->act_t;
            fprintf(stdout, "driver.chicago: C528 f%d target T%d done (%s)\n", (int)fc, c->act_t, c530_on() ? "TRIANGLE: TannerActionHappening" : "stood 1 s");
            c528_event(c, c->ev);
            c528_message(c->msg_ev, 0, 2);                      /* ShowPlayerMessage(string, 2 s) */
            s528.cam = 1;                                       /* SetCameraEvent: SetSpecialCamera(SET, 0) -> next frame */
        }
    }
    if (c->city == D2C_HAVANA) {                               /* M52 / M53: the lift thread (T1) and the main thread */
        if (!(s528.done & 2)) {
            int done = c528_point(m, 1, px, py, pz, happening);
            if (!c530_on()) { s_c530_need = 0; done = st >= 0 && s528.act[1] >= 30; }
            if (done) {
                s528.done |= 2;
                fprintf(stdout, "driver.chicago: C528 f%d target T1 done (the lift switch)\n", (int)fc);
                c528_event(c, 4);                               /* TriggerEvent(4), AwardPlayerCheat(16) not ported */
                c528_message(130, 0, 2);                        /* 'You've unlocked a secret car' */
                s528.cam = 1;                                   /* SetCameraEvent */
            }
        }
        if ((s528.done & 3) == 3 && s528.taken && !(s528.done & 0x100)) {   /* ProcessTarget 0 & 1 & 2 (the player in the Mini) */
            s528.done |= 0x100;
            fprintf(stdout, "driver.chicago: C528 f%d T0 + T1 + T2 done: the lift takes the Mini up\n", (int)fc);
            c528_event(c, 4);
        }
    }
    if (c->pt_t >= 0 && !(s528.done & (1 << c->pt_t)) && c528_point(m, c->pt_t, px, py, pz, 0)) {
        s528.done |= 1 << c->pt_t;
        fprintf(stdout, "driver.chicago: C528 f%d target T%d reached: TriggerEvent %d (AwardPlayerCheat not ported: in-session)\n", (int)fc, c->pt_t, c->pt_ev);
        c528_event(c, c->pt_ev);
        c528_message(c->pt_msg, 0, 2);
    }
    c528_car(c, m, px, pz);
    c528_camera(c);
    if (c784_on() && s528.cam) c604_lair_frame();              /* C784: the lair from this frame's camera (Havana3DOcclusion) */
    {   /* test aid CHI_C528_TEST_CAM=1 (runner only, never in a probe): Driver 1's camera held at the city's CameraHack the whole
         * time (the camera event's own view before / after the trigger); its door's object logged once */
        static int tc = -1; if (tc < 0) { const char* e = getenv("CHI_C528_TEST_CAM"); tc = e && *e == '1'; }
        if (tc && s528.cam == 0) {
            static int32_t y0, ax0; static int have;
            if (!have) { y0 = (int32_t)psx_mod_read_word(KP_POS + 4u); ax0 = (int16_t)psx_mod_read_half(KP_ANG); have = 1; }
            const int32_t* h = c->cam[c->city == D2C_RIO ? 1 : 0];
            u2kp_code(1);
            psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
            psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(h[0], 0)); psx_mod_write_word(KP_POS + 4u, (uint32_t)(y0 < -200 ? y0 : -420));
            psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(h[2], 1));
            psx_mod_write_half(KP_ANG, (uint16_t)ax0); psx_mod_write_half(KP_ANG + 2u, (uint16_t)(h[1] & 4095)); psx_mod_write_half(KP_ANG + 4u, 0);
            static uint32_t lob;
            uint32_t ob = s528_dobj[0] ? s528_dobj[0] : c528_find_obj(c->door[0].model, u2_to_d1(c->door[0].x, 0), u2_to_d1(c->door[0].z, 1));
            if (ob && ob != lob) {
                lob = ob;
                fprintf(stdout, "driver.chicago: C528 test cam: door 0 object %08x at %d %d %d word3 %08x (D2 door at D1 %d %d)\n", (unsigned)ob,
                        (int)psx_mod_read_word(ob), (int)psx_mod_read_word(ob + 4u), (int)psx_mod_read_word(ob + 8u), (unsigned)psx_mod_read_word(ob + 12u),
                        (int)u2_to_d1(c->door[0].x, 0), (int)u2_to_d1(c->door[0].z, 1));
            }
        }
    }
    s528_stop_pads = s528.cam == 2 || s528.cam == 4;
    if (c605_on()) {                                            /* C605: gStopPadReads holds the car's pad too */
        int want = s528_stop_pads && !chi_c204_u2_foot() && psx_mod_read_byte(0x80096899u) == 0u;
        if (want && !s528.c605_pads) {
            s528.c605_pads = 1; psx_mod_write_word(U2_OVERW, 1u);
            fprintf(stdout, "driver.chicago: C605 f%d gStopPadReads: the player's car pad off (camera event %d)\n", (int)s528.last_fc, (int)s528.cam);
        } else if (!want && s528.c605_pads) {
            s528.c605_pads = 0; psx_mod_write_word(U2_OVERW, 0u);
            fprintf(stdout, "driver.chicago: C605 f%d gStopPadReads off: pads on\n", (int)s528.last_fc);
        }
    }
    c528_door_objects(c);
    c528_store();
}

/* HUD (u2_hud_entry, before its mission check): the message in Driver 1's mission-message look */
static int c587_draw(void);                                     /* C587 (#195): its message (CHI_C587 only; 1 = drawn) */
static void c528_draw(void) {
    if (c587_draw()) return;
    if (!s528_guest || s_u2_run || !c528_city() || psx_mod_read_word(s528_guest) != C528_MAGIC) return;
    if (psx_mod_read_word(0x800967E8u) != 0u || psx_mod_read_byte(0x80096899u) != 0u) return;   /* map screen / replay */
    static uint32_t dfc = 0xFFFFFFFFu, ddb;
    uint32_t fc = psx_mod_read_word(U2_FRAME), db = psx_mod_read_word(0x80097530u);
    if (fc == dfc && db == ddb) return;
    dfc = fc; ddb = db;
    int32_t t = (int32_t)psx_mod_read_word(s528_guest + (uint32_t)offsetof(C528State, msg_timer));
    int32_t off = (int32_t)psx_mod_read_word(s528_guest + (uint32_t)offsetof(C528State, msg_off));
    const char* s = t > 0 ? c528_string(off) : NULL;
    if (s && *s) u2_c315_message(s);
}

/* ---- the ballpark crowd (envsound.c type-1 boxes, one locked channel of our own) ---- */
static uint8_t* s528_smp; static uint32_t s528_len, s528_rate; static int s528_state;
static uint32_t s528_at; static int s528_ch = -1; static uint32_t s528_voice, s528_adsr, s528_fc = 0xFFFFFFFFu;
static void c528_crowd_release(const char* why) {
    if (s528_ch < 0) return;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)s528_ch;
    if (psx_mod_read_word(ch + 0x1Cu) == s528_at) {
        if (s528_voice < 16u) spu_write(0x1F801D8Cu, 1u << s528_voice); else spu_write(0x1F801D8Eu, 1u << (s528_voice - 16u));
        spu_write(0x1F801C08u + 16u * s528_voice, s528_adsr);
        psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 0);
    }
    fprintf(stdout, "driver.chicago: C528 f%u crowd off (channel %d, %s)\n", (unsigned)psx_mod_read_word(0x800970D8u), s528_ch, why);
    s528_ch = -1;
}
static void c528_crowd_vblank(void) {
    if (!c528_on() || !c528_crowd_on()) return;
    if (!s528_state) {
        s528_state = -1;
        FILE* f = fopen(ASSET_ROOT "c528_env.bin", "rb");
        uint32_t h[4];
        if (f && fread(h, 4, 4, f) == 4u && h[0] == 0x31453843u && h[1] == 1u && h[3] > 0u && h[3] < 0x8000u) {   /* "C8E1" (build_package c528_env_asset) */
            s528_smp = (uint8_t*)malloc(h[3]);
            if (s528_smp && fread(s528_smp, 1, h[3], f) == h[3]) { s528_len = h[3]; s528_rate = h[2]; s528_state = 1; }
        }
        if (f) fclose(f);
        fprintf(stdout, "driver.chicago: C528 crowd sound %s (%u B, %u Hz)\n", s528_state == 1 ? "loaded" : "missing", (unsigned)s528_len, (unsigned)s528_rate);
    }
    int city = chicago_active() && s_d2sf && s_d2sf_scale > 0 ? s_assets_city : -1;
    if (s528_state != 1 || !s_sx_live || city != D2C_CHICAGO || s_chi_night) { c528_crowd_release("no Chicago day level"); return; }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s528_fc) return;                                  /* once per game frame (paused: untouched) */
    s528_fc = fc;
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu) return;
    static const int32_t box[2][4] = { { -225275, 674800, -207350, 657910 }, { 73730, -359430, 88070, -387080 } };
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t cx = (int32_t)lround((fr32(0x800BDCD8u) - s_d2sf_offx) / sc), cz = (int32_t)lround((fr32(0x800BDCE0u) - s_d2sf_offz) / sc);
    int hit = -1; int32_t ex = 0, ez = 0;
    for (int k = 0; k < 2 && hit < 0; k++) {                    /* IdentifyZone (vol 0: 22000 around the box) + CalcEffPos */
        int32_t x0 = box[k][0] < box[k][2] ? box[k][0] : box[k][2], x1 = box[k][0] < box[k][2] ? box[k][2] : box[k][0];
        int32_t z0 = box[k][1] < box[k][3] ? box[k][1] : box[k][3], z1 = box[k][1] < box[k][3] ? box[k][3] : box[k][1];
        if (x0 - 22000 < cx && x1 + 22000 > cx && z0 - 22000 < cz && z1 + 22000 > cz) {
            hit = k; ex = cx < x0 ? x0 : cx > x1 ? x1 : cx; ez = cz < z0 ? z0 : cz > z1 ? z1 : cz;
        }
    }
    if (hit < 0) { c528_crowd_release("out of the zone"); return; }
    /* the sample at the top of the mission block's free middle (C383's El rumble / church sit at its bottom) */
    if (!s_bank4_skip || !s_sx_reg[1][1] || s_sx_reg[1][1] <= s_sx_reg[1][0]) { c528_crowd_release("no SPU layout"); return; }
    uint32_t hi = s_sx_pmis ? s_sx_pmis : s_sx_reg[1][1], c383max = 0;
    for (int k = 0; k < 5; k++) if (s383_len[k] > c383max) c383max = s383_len[k];
    uint32_t at = (hi - s528_len) & ~15u;
    if (hi < s528_len + 16u || at < s_sx_reg[1][0] + c383max + 16u || at + s528_len > 0x80000u) {
        static int told; if (!told++) fprintf(stdout, "driver.chicago: C528 crowd: no SPU room (block 0x%05X..0x%05X, El rumble up to %u B)\n",
                                               (unsigned)s_sx_reg[1][0], (unsigned)hi, (unsigned)c383max);
        c528_crowd_release("no SPU room"); return;
    }
    if (s528_at != at || memcmp(spu + at, s528_smp, 16) != 0) {
        memcpy(spu + at, s528_smp, s528_len);
        if (s528_at != at) fprintf(stdout, "driver.chicago: C528 crowd sample (%u B) at SPU 0x%05X (block 0x%05X..0x%05X)\n", (unsigned)s528_len,
                                   (unsigned)at, (unsigned)s_sx_reg[1][0], (unsigned)hi);
    }
    if (s528_ch >= 0 && (at != s528_at || psx_mod_read_word(0x800BD498u + 0x84u * (uint32_t)s528_ch + 0x1Cu) != at
                         || !psx_mod_read_byte(0x800BD498u + 0x84u * (uint32_t)s528_ch + 0x41u))) s528_ch = -1;
    s528_at = at;
    int32_t tx = (int32_t)lround(ex * sc) + s_d2sf_offx, tz = (int32_t)lround(ez * sc) + s_d2sf_offz;
    uint32_t vl, vr, p;
    c383_mix(tx, tz, s528_rate, 1, &vl, &vr, &p);               /* CalculateVolume etc. at srcvolume -500 ... */
    vl = vl * 7500u / 9500u; vr = vr * 7500u / 9500u;           /* ... -2500 here (vol 0) */
    p = (uint32_t)((uint64_t)s528_rate * 4096u / 44100u);       /* no velocity (flags & 0x10 == 0): no Doppler */
    if (s528_ch < 0) {
        int c = -1; uint32_t bt = 0;
        for (int k = 10; k < 16; k++) {
            uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)k, tm = psx_mod_read_half(ch + 0x42u);
            if (psx_mod_read_byte(ch + 0x41u)) continue;
            if (!tm) { c = k; break; }
            if (!psx_mod_read_byte(ch + 0x40u) && (c < 0 || tm < bt)) { c = k; bt = tm; }
        }
        if (c < 0) return;
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)c, mask = psx_mod_read_word(ch) & 0xFFFFFFu, v = 0;
        while (v < 24u && !(mask & (1u << v))) v++;
        if (v >= 16u) return;
        spu_write(0x1F801D8Cu, 1u << v);
        psx_mod_write_word(ch + 0x5Cu, 0);
        psx_mod_write_byte(ch + 0x40u, 1u);
        psx_mod_write_byte(ch + 0x41u, 1u);                     /* LockChannel */
        psx_mod_write_half(ch + 0x42u, 0);
        psx_mod_write_word(ch + 0x1Cu, at);
        psx_mod_write_word(ch + 0x44u, s528_rate);
        s528_adsr = spu_read(0x1F801C08u + 16u * v);
        spu_write(0x1F801C00u + 16u * v, vl); spu_write(0x1F801C02u + 16u * v, vr); spu_write(0x1F801C04u + 16u * v, p);
        spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
        spu_write(0x1F801C08u + 16u * v, 0x00FFu); spu_write(0x1F801C0Au + 16u * v, 0x0000u);
        spu_write(0x1F801D88u, 1u << v);
        s528_ch = c; s528_voice = v;
        fprintf(stdout, "driver.chicago: C528 f%u crowd on: channel %d voice %u, box %d, camera D2 (%d, %d) -> (%d, %d), vol %u/%u\n",
                (unsigned)fc, c, (unsigned)v, hit, (int)cx, (int)cz, (int)ex, (int)ez, (unsigned)vl, (unsigned)vr);
        return;
    }
    spu_write(0x1F801C00u + 16u * s528_voice, vl); spu_write(0x1F801C02u + 16u * s528_voice, vr); spu_write(0x1F801C04u + 16u * s528_voice, p);
}

/* ---- the secret car's model in the specials slot (Driver 1's AI car buffers) ----
 * Driver 1 keeps 150 damage-UV bytes per AI car (0x800AF97A + car x 0x96, one per polygon; C58 / polish_specials.usable), so
 * specials_vblank never loads a special above 150 polygons. Chicago's model 12 (the Buick) fits to 152 (Las Vegas 145, Rio 147,
 * Havana 146). With CHI_C528 the asset's model-12 entry (clean + damage, same polygon order) gets its two smallest polygons
 * (by area: ~345 / ~470 square units of a ~1000-long car) moved to the end of its polygon block and the count set to 150:
 * every other polygon draws as before, those two are not drawn. BEYOND Driver 2 (a Driver 1 buffer limit). Host copy of the
 * asset only (M8: the converter would write the same 150-polygon entry). */
static int32_t c528_parea(const uint8_t* m, uint32_t msz, const uint8_t* p) {   /* polygon area x 2 (Driver 2 units), -1 unknown */
    static const int8_t vi[32][4] = { [0] = { 1, 2, 3, -1 }, [20] = { 4, 5, 6, -1 }, [22] = { 4, 5, 6, -1 },
                                      [1] = { 4, 5, 6, 7 }, [21] = { 4, 5, 6, 7 }, [23] = { 4, 5, 6, 7 } };
    int t = p[0] & 31;
    if (vi[t][0] == 0 && vi[t][1] == 0) return -1;
    uint32_t vo; memcpy(&vo, m + 0x10, 4);
    uint16_t nv; memcpy(&nv, m + 0xC, 2);
    double q[4][3]; int n = vi[t][3] < 0 ? 3 : 4;
    for (int k = 0; k < n; k++) {
        uint32_t ix = p[vi[t][k]];
        if (ix >= nv || vo + 8u * ix + 6u > msz) return -1;
        int16_t c[3]; memcpy(c, m + vo + 8u * ix, 6);
        q[k][0] = c[0]; q[k][1] = c[1]; q[k][2] = c[2];
    }
    double a = 0;
    for (int k = 1; k + 1 < n; k++) {
        double u[3] = { q[k][0] - q[0][0], q[k][1] - q[0][1], q[k][2] - q[0][2] }, w[3] = { q[k + 1][0] - q[0][0], q[k + 1][1] - q[0][1], q[k + 1][2] - q[0][2] };
        double cx = u[1] * w[2] - u[2] * w[1], cy = u[2] * w[0] - u[0] * w[2], cz = u[0] * w[1] - u[1] * w[0];
        a += sqrt(cx * cx + cy * cy + cz * cz);
    }
    return (int32_t)a;
}
static int c528_poly_offs(const uint8_t* m, uint32_t msz, uint32_t* off, int max) {   /* each polygon's offset; count or -1 */
    static const uint8_t psize[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint16_t np; memcpy(&np, m + 0xE, 2);
    uint32_t po; memcpy(&po, m + 0x14, 4);
    if (np > max) return -1;
    for (int i = 0; i < np; i++) {
        if (po >= msz || !psize[m[po] & 31]) return -1;
        off[i] = po; po += psize[m[po] & 31];
    }
    return po <= msz ? np : -1;
}
static int c528_reorder(uint8_t* m, uint32_t msz, const int* pick, int npick, int keep) {
    uint32_t off[256]; int n = c528_poly_offs(m, msz, off, 256);
    if (n <= keep) return 0;
    uint32_t po; memcpy(&po, m + 0x14, 4);
    uint32_t end = off[n - 1] + (uint32_t)((uint8_t[32]){ 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24 })[m[off[n - 1]] & 31];
    uint8_t* tmp = (uint8_t*)malloc(end - po);
    if (!tmp) return 0;
    uint32_t w = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++) {
            int is = 0; for (int k = 0; k < npick; k++) if (pick[k] == i) is = 1;
            if (is != pass) continue;
            uint32_t sz = (i + 1 < n ? off[i + 1] : end) - off[i];
            memcpy(tmp + w, m + off[i], sz); w += sz;
        }
    memcpy(m + po, tmp, w);
    free(tmp);
    uint16_t k16 = (uint16_t)keep; memcpy(m + 0xE, &k16, 2);
    return 1;
}
static void c528_fit_spc(uint8_t* a, uint32_t n) {
    if (!a || n < 28u || (!c528_on() && !c529_on())) return;
    uint32_t mask, sizes[3]; int32_t wheel; const uint8_t *parts[3], *cosr, *zones;
    int32_t box[2] = { s_spc_box[0], s_spc_box[1] }; const uint8_t* blk = s_spc_blk;
    int ok = spc_entry(a, n, 12u, &mask, parts, sizes, &wheel, &cosr, &zones);
    s_spc_box[0] = box[0]; s_spc_box[1] = box[1]; s_spc_blk = blk;
    if (!ok || sizes[0] < 0x24u) return;
    uint8_t* clean = (uint8_t*)parts[0]; uint8_t* dam = (uint8_t*)parts[1];
    uint16_t np; memcpy(&np, clean + 0xE, 2);
    if (np <= 150u) return;
    uint32_t off[256]; int pn = c528_poly_offs(clean, sizes[0], off, 256);
    if (pn != np) { fprintf(stdout, "driver.chicago: C528 special 12: %u polygons, block unreadable: kept\n", (unsigned)np); return; }
    int pick[8], npick = np - 150; int32_t pa[8];
    for (int k = 0; k < npick && k < 8; k++) pick[k] = -1;
    for (int i = 0; i < pn; i++) {
        int32_t ar = c528_parea(clean, sizes[0], clean + off[i]);
        if (ar < 0) continue;
        for (int k = 0; k < npick; k++)
            if (pick[k] < 0 || ar < pa[k]) {
                for (int j = npick - 1; j > k; j--) { pick[j] = pick[j - 1]; pa[j] = pa[j - 1]; }
                pick[k] = i; pa[k] = ar; break;
            }
    }
    if (npick > 8 || pick[npick - 1] < 0) return;
    uint16_t nd = 0; if (sizes[1] >= 0x24u) memcpy(&nd, dam + 0xE, 2);
    int okc = c528_reorder(clean, sizes[0], pick, npick, 150);
    int okd = nd == np ? c528_reorder(dam, sizes[1], pick, npick, 150) : 0;
    if (okc) c596_reordered(s596_cur_t, pick, npick, np, (uint8_t*)zones);   /* C596 (#199, CHI_C596): spd row + zone lists follow */
    fprintf(stdout, "driver.chicago: C528 special 12: %u -> 150 polygons (clean %d, damage %d of %u): polygons %d / %d (area x2 %d / %d) not drawn\n",
            (unsigned)np, okc, okd, (unsigned)nd, pick[0], npick > 1 ? pick[1] : -1, (int)pa[0], npick > 1 ? (int)pa[1] : -1);
}
