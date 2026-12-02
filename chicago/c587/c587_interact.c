/* C587 (Infrastructure #195, 20.11., user 20.11.: 'research all interactive things in the Driver 2 maps (garage doors, buttons ...)
 * and make them work in free ride, repeatable where Driver 2 allows it'): the Take a Ride switches / doors / gates that #183's C528 /
 * C529 did not port. #included by driver_chicago.c after chicago/c528/c528_secret.c (uses its mission / string / point / object
 * helpers, the U2 plugin's helpers, C383's SPU helpers). Inventory: devtest/infra195/inventory.md.
 *
 * Switches (runtime getenv, default OFF):
 *   CHI_C587=1      Las Vegas + Rio Take a Ride switches below (+ the door motor sound for C529's Las Vegas gate).
 *   CHI_C587_SND=0  the door sounds off (inside CHI_C587; package asset assets/c587_snd.bin, build_package CHI_C587=1).
 *   Converter CHI_C587_LEV=1 (d2cells.py): keeps Rio's race-track GATE01 pair (rioDoor[2] / [3]) that CHI_C234_LEVEL100 drops.
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C + the disc's MISSIONS.BLK, devtools/u2/disasm.py 54..57; day = night scripts):
 *  - M54 / M55 (Las Vegas): threads 'ProcessTarget Tn; BranchIf; TriggerEvent e; Jump -8' for T1 / T8 (-106472, -216340) -> 5,
 *    T2 / T9 (63272, 500452) -> 6, T3 / T10 (-158702, 646841) -> 7, T0 (-157889, 643805) -> 9; these points carry flag 0x400000:
 *    mission.c MRProcessTarget returns 1 WITHOUT marking them completed, so every TannerActionHappening fires the event again
 *    (repeatable). T4 (200789, -109584) r 1000 (no action) -> ShowPlayerMessage('You've unlocked a secret area', 2 s) once.
 *    event.c TriggerEvent (GameLevel 2): 5..7 = TriggerDoor(&vegasDoor[i - 4], &stage[i], 1) - DOOR01 (-106242, -239, -216960)
 *    flags 0x60 (Z) 800 / 0, DOOR02 (63058, -231, 501184) 0x60 3200 / 4096, DOOR03 (-159356, -176, 647024) 0x40 (X) 3200 / 4096;
 *    8 = C529's gate (TriggerDoor sound 1); 9 = SetMSoundVar(5, NULL) -> mc_snd.c DoMissionSound 54 / 55 'Vegas special garage
 *    door': Start3DSoundVolPitch(-1, SOUND_BANK_MISSION, 0, -157800, -250, 643700, -1000, 4096) (no door moves).
 *  - M56 / M57 (Rio): T0 (-123233, -254304) -> 5, T1 (-125144, -256228) -> 6 (both 0x400000 + Jump: repeatable); T5 (-278387,
 *    -311623) action -> TriggerEvent 4 + AwardPlayerCheat(0x2000) + 'You've unlocked a secret area' + SetCameraEvent (one-shot).
 *    TriggerEvent (GameLevel 3): 4 = TriggerDoor(&rioDoor[2], &stage[4], 0) + TriggerDoor(&rioDoor[3], &stage[4], 0) (race-track
 *    GATE01 (-274000, -17, -321408) 0x50 1748 / 3072 and (-274000, -17, -322432) 2348 / 1024) + cameraEvent rioDoor[2]; 5 / 6 =
 *    TriggerDoor(&rioDoor[i - 5], &stage[i], i == 5): DOOR1 (-123328, -177, -254720) 0x60 3200 / 4096 (sound), DOOR2 (-125248,
 *    -17, -256208) 0x50 1600 / 0 (silent).
 *  - TriggerDoor: stage 0 -> active 2 (to initialRotation = open; X / Z doors flags &= ~0x200 = no EventCop), else active 1 (to
 *    finalRotation, flags |= 0x200), stage = -1; TriggerEvent stage[i]++ -> every second trigger closes the door. StepEvents' door
 *    branch: minSpeed + RSIN(progress) x (max - min) per frame, at the target active 0 + SetMSoundVar(3) (StopChannel) + RESET of
 *    the camera event. Door sound: SetMSoundVar(1, door pos) -> DoMissionSound M54 / 55 sample 1 (gamesnd.c LoadLevelSFX:
 *    SBK_ID_VEGAS_TAKEADRIVE = VOICES2 65; s1 = 12,432 B 12 kHz loop), M56 / 57 sample 0 (SBK_ID_MISSION_11 = VOICES2 49 s0, the
 *    same bytes): Start3DSoundVolPitch(GetFreeChannel(), .., pos, -1000, 4096); StopChannel at bodgevar 3.
 * NOT ported here (user decisions, devtest/infra195/inventory.md Q1-Q3): the cheat / secret-game switches (Vegas T5, Rio T2 / T4 /
 * T8 = AwardPlayerCheat menu unlocks), the Havana lift motor (REDRIVER2 '[A]' bank load), tree leaves / birds. A Driver 2 quirk not
 * copied: after the Vegas main thread's CompleteAllActiveTargets (T4..T7 all done) the old T1..T3 threads see completed targets
 * (TargetComplete -> 1) and would re-trigger their door every frame; the script's T8..T10 copies show the intent (the switches keep
 * working): ours keeps one repeatable switch per door.
 * Ours: state in a guest block (rewind / replay / save states; reset at a new level), stepped after c528_frame; doors = the level's
 * stand-ins exactly like C528 (Y doors: the cell object's yang byte + C240's remainder transform; X / Z doors: C240 transform, no
 * collision while open via u2e2_nocoll); the camera event = C528's fixed-camera method; Tanner's press = C530. Sound: two locked
 * Driver 1 one-shot channels (10..15, C528's rule), samples at the top of the mission block's free middle (Las Vegas / Rio only:
 * C528's crowd uses that spot in Chicago only).
 * M8: integer state + steppers = guest-portable; the camera / draw transform / SPU writes are host hooks like C528 / C235 / C383. */
static int c587_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C587"); v = e && *e == '1'; } return v; }
static int c587_snd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C587_SND"); v = !(e && *e == '0'); } return v; }
/* C723 (#272, user probe 64 29.11.: 'the crash sound isn't playing properly', Havana; CHI_C723=1, runtime, default OFF): the sample
 * upload test below read `at && head differs || tail differs`, so a sample with no slot in this city (at = 0: Havana's special door +
 * motor, Las Vegas / Rio's lift motor) was copied to SPU address 0 whenever SPU 0 + len - 16 did not hold its tail = once per level:
 * SPU 0x0000..0x3090 (Havana: special door 9296 B, then motor 12432 B) / 0x2A80 (lift motor 10880 B) = libspu's 0x1000 silent block
 * + the first 8320 / 6768 B of Driver 1's crash sample (bank 0 s0 at 0x1010, 14096 B): every crash then played the garage door
 * sound and stopped after 0.8 s (end flag of the door sample at block 323). ON: a slot-less sample is never written. */
static int c723_587_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C723"); v = e && *e == '1'; } return v; }

/* ---- per-city data (event.c tables; points from MISSIONS.BLK) ---- */
typedef struct { int32_t x, y, z; int flags, init, fin, vmin, vmax; uint32_t model; } C587Door;
typedef struct { int t, ev, rep, msg, cheat; } C587Thr;       /* target, its TriggerEvent (-1 none), repeatable (0x400000), message (-1),
                                                                 * AwardPlayerCheat -> session cheat (C587_INV / C587_IMM, 0 none) */
#define C587_INV 1                                              /* Driver 1 INVINCIBILITY 0x8009681C (Cheats screen row word) */
#define C587_IMM 2                                              /* Driver 1 IMMUNITY 0x80096820 */
typedef struct {
    int city, nthr; C587Thr thr[7];
    int ndoor; C587Door door[3];
    int ev_door[10][2];                                         /* TriggerEvent i -> door indexes (-1), [1] second door of the same stage */
    int ev_snd[10];                                             /* TriggerDoor's sound argument */
    int ev_cam[10];                                             /* event sets events.cameraEvent = door (-1 none) */
    int32_t cam[3];                                             /* CameraHack x, angle.vy, z */
} C587City;
static const C587City c587_cities[3] = {
    { D2C_VEGAS, 6, { { 1, 5, 1, -1, 0 }, { 2, 6, 1, -1, 0 }, { 3, 7, 1, -1, 0 }, { 0, 9, 1, -1, 0 }, { 4, -1, 0, 145, 0 },
                      { 5, -1, 0, 175, C587_INV } },              /* T5 'Dollar Slots': AwardPlayerCheat(0x10000) = cheat3 Invincibility */
      3, { { -106242, -239, -216960, 0x60, 800, 0, 25, 50, 883u },      /* vegasDoor[1] DOOR01 */
           { 63058, -231, 501184, 0x60, 3200, 4096, 25, 50, 881u },     /* vegasDoor[2] DOOR02 */
           { -159356, -176, 647024, 0x40, 3200, 4096, 25, 50, 902u } }, /* vegasDoor[3] DOOR03 */
      { [5] = { 0, -1 }, [6] = { 1, -1 }, [7] = { 2, -1 }, [0] = { -1, -1 }, [1] = { -1, -1 }, [2] = { -1, -1 }, [3] = { -1, -1 },
        [4] = { -1, -1 }, [8] = { -1, -1 }, [9] = { -1, -1 } },
      { [5] = 1, [6] = 1, [7] = 1 },
      { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
      { 0, 0, 0 } },
    { D2C_RIO, 6, { { 0, 5, 1, -1, 0 }, { 1, 6, 1, -1, 0 }, { 5, 4, 0, 180, 0 },
                    { 2, -1, 0, 96, C587_IMM },                  /* T2: AwardPlayerCheat(0x20000) = cheat4 Immunity */
                    { 4, -1, 0, 150, 0 },                        /* T4: 0x8000 = cheat1 'Mountain track' (message only, user 21.11.) */
                    { 8, -1, 0, 150, 0 } },                      /* T8 (in the race track): 0x4000 = cheat2 'Circuit' (message only) */
      3, { { -123328, -177, -254720, 0x60, 3200, 4096, 25, 50, 1243u },  /* rioDoor[0] DOOR1 */
           { -125248, -17, -256208, 0x50, 1600, 0, 25, 50, 1231u },      /* rioDoor[1] DOOR2 */
           { -274000, -17, -321408, 0x50, 1748, 3072, 25, 50, 1235u } }, /* rioDoor[2] GATE01 (rioDoor[3] = door 3 below) */
      { [4] = { 2, 3 }, [5] = { 0, -1 }, [6] = { 1, -1 }, [0] = { -1, -1 }, [1] = { -1, -1 }, [2] = { -1, -1 }, [3] = { -1, -1 },
        [7] = { -1, -1 }, [8] = { -1, -1 }, [9] = { -1, -1 } },
      { [5] = 1 },
      { -1, -1, -1, -1, 2, -1, -1, -1, -1, -1 },
      { -276620, 3072, -321920 } },                              /* RioCameraHack[0] (camera z < 0 at the race track) */
    { D2C_HAVANA, 0, { { 0, 0, 0, 0, 0 } }, 0, { { 0 } },        /* C590: the lift motor only (C529 runs the lift) */
      { [0] = { -1, -1 }, [1] = { -1, -1 }, [2] = { -1, -1 }, [3] = { -1, -1 }, [4] = { -1, -1 }, [5] = { -1, -1 }, [6] = { -1, -1 },
        [7] = { -1, -1 }, [8] = { -1, -1 }, [9] = { -1, -1 } },
      { 0 }, { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 }, { 0, 0, 0 } },
};
#define C587_NDOOR 4
static const C587Door c587_rio_gate2 = { -274000, -17, -322432, 0x50, 2348, 1024, 25, 50, 1235u };   /* rioDoor[3] GATE01 */
static const C587Door* c587_door(const C587City* c, int d) { return (c->city == D2C_RIO && d == 3) ? &c587_rio_gate2 : &c->door[d]; }
static int c587_ndoor(const C587City* c) { return c->city == D2C_RIO ? 4 : c->ndoor; }
static int c587_cheat_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C587_CHEAT"); v = !(e && *e == '0'); } return v; }
static const C587City* c587_city(void) {
    if (!c587_on() || !chicago_active() || !s_d2sf || s_d2sf_scale <= 0) return NULL;
    for (int i = 0; i < 3; i++) if (c587_cities[i].city == s_assets_city) return &c587_cities[i];
    return NULL;
}

/* ---- guest state ---- */
#define C587_MAGIC 0x37383543u                                  /* "C587" */
typedef struct {
    int32_t magic, last_fc, city, mission;
    int32_t stage[10];                                          /* event.c TriggerEvent's stage[] */
    int32_t done;                                               /* one-shot threads done (bit = thread) */
    int32_t act[16];                                            /* actionFlag counters (frames) */
    int32_t rot[C587_NDOOR], active[C587_NDOOR], flags[C587_NDOOR];
    int32_t cam, cam_door, cam_save[8];                         /* 0 none, 1 delay, 2 on, 3 reset */
    int32_t msg_off, msg_timer;
    int32_t snd_motor, snd_mx, snd_mz;                          /* bodgevar 1 / 2 (0 none): the door motor at D2 (x, z) */
    int32_t snd_special;                                        /* bodgevar 5: the 'special garage door' one-shot request (counter) */
    int32_t presses;                                            /* TriggerEvent count (test aid / log) */
    int32_t was_happening, tri_armed;                           /* one fire per press (see c587_frame) */
    int32_t snd_lift;                                           /* C590 Havana: bodgevar 1 / 2 = the lift motor runs, 3 = stopped */
} C587State;
static uint32_t s587_guest;
static C587State s587;
static void c587_load(void) { uint32_t* w = (uint32_t*)&s587; for (uint32_t k = 0; k < sizeof s587 / 4u; k++) w[k] = psx_mod_read_word(s587_guest + 4u * k); }
static void c587_store(void) {
    const uint32_t* w = (const uint32_t*)&s587;
    for (uint32_t k = 0; k < sizeof s587 / 4u; k++) if (psx_mod_read_word(s587_guest + 4u * k) != w[k]) psx_mod_write_word(s587_guest + 4u * k, w[k]);
}
static int c587_live(void) { return s587_guest && !s_u2_run && c587_city() && psx_mod_read_word(s587_guest) == C587_MAGIC; }

/* C529's Las Vegas gate (event 8, TriggerDoor sound 1) asks for the motor too (called from c528_trigger_door / c528_step_doors) */
static int32_t s587_ext_motor;                                  /* 1 start at (x, z), 3 stop: picked up by c587_frame */
static int32_t s587_ext_x, s587_ext_z;
static void c587_ext_door_sound(int city, int start, int32_t x, int32_t z) {
    if (!c587_on() || city != D2C_VEGAS) return;
    s587_ext_motor = start ? 1 : 3; s587_ext_x = x; s587_ext_z = z;
}

/* C590 (user 21.11.): Havana's lift motor. event.c TriggerEvent(4) GameLevel 1: SetMSoundVar(1, &event[1].position) on both
 * moves; StepFromToEvent at the end (the lift = events.cameraEvent, direction 16384): SetMSoundVar(3). DoMissionSound 52 / 53:
 * bodgevar 1 -> Start3DSoundVolPitch(GetFreeChannel(), SOUND_BANK_MISSION, 0, pos, -1000, 4096) (gamesnd.c LoadLevelSFX
 * SBK_ID_HAVANA_TAKEADRIVE = VOICES2 64, s0 10,880 B loop; REDRIVER2 '[A] load Havana bank again' = an existing Driver 2 asset
 * switched on: C590 rule), bodgevar 2 -> SetChannelPosition3 every frame, 3 -> StopChannel. Called by c528 (CHI_C529's lift). */
static int32_t s587_ext_lift;                                  /* 1 start, 3 stop: picked up by c587_frame */
static void c587_ext_lift_sound(int start) { if (c587_on()) s587_ext_lift = start ? 1 : 3; }

/* ---- doors (event.c TriggerDoor / StepEvents' door branch; = c528_trigger_door / c528_step_doors) ---- */
static void c587_trigger_door(const C587City* c, int d, int i, int snd) {
    const C587Door* dr = c587_door(c, d);
    if (s587.stage[i] == 0) {
        if ((dr->flags & 0x30) != 0x10) s587.flags[d] &= ~0x200;
        s587.active[d] = 2;
    } else {
        s587.active[d] = 1;
        s587.flags[d] |= 0x200;
        s587.stage[i] = -1;
    }
    if (snd) { s587.snd_motor = 1; s587.snd_mx = dr->x; s587.snd_mz = dr->z; }   /* SetMSoundVar(1, &door->position) */
    fprintf(stdout, "driver.chicago: C587 f%d TriggerEvent %d: door %d (model %u) %s%s\n", (int)s587.last_fc, i, d, (unsigned)dr->model,
            s587.active[d] == 2 ? "opens" : "closes", snd ? " + motor sound" : "");
}
static void c587_step_doors(const C587City* c) {
    for (int d = 0; d < c587_ndoor(c); d++) {
        const C587Door* dr = c587_door(c, d);
        if (!s587.active[d]) continue;
        int32_t rot = s587.rot[d], target = s587.active[d] == 1 ? dr->fin : dr->init;
        int32_t ang = u2e2_iabs(rot - dr->init) * 2048 / u2e2_iabs(dr->fin - dr->init);
        int32_t sign = (target - rot) >> 31;
        rot += ((dr->vmin + ((d2sf_rsin(ang) * (dr->vmax - dr->vmin)) >> 12)) ^ sign) - sign;
        if ((((target - rot) ^ sign) - sign) < 0) {
            rot = target; s587.active[d] = 0;
            if (s587.snd_motor) s587.snd_motor = 3;             /* SetMSoundVar(3) (gCurrentMissionNumber != 30) */
            if (s587.cam == 2 && s587.cam_door == d) s587.cam = 3;   /* SetSpecialCamera(SPECIAL_CAMERA_RESET) */
            fprintf(stdout, "driver.chicago: C587 f%d door %d (model %u) stopped at %d (%s)\n", (int)s587.last_fc, d, (unsigned)dr->model,
                    (int)rot, rot == dr->init ? "open" : "closed");
        }
        s587.rot[d] = (int32_t)(int16_t)rot;
    }
}
static uint32_t s587_dobj[C587_NDOOR]; static int s587_nocoll[C587_NDOOR];
static void c587_door_objects(const C587City* c) {
    for (int d = 0; d < c587_ndoor(c); d++) {
        const C587Door* dr = c587_door(c, d);
        if ((dr->flags & 0x30) == 0x10) {                       /* Y door: the cell object's yang (draw + collision = EventCop) */
            uint32_t ob = s587_dobj[d];
            if (!ob || (psx_mod_read_word(ob + 12u) >> 16) != dr->model) {
                ob = s587_dobj[d] = c528_find_obj(dr->model, u2_to_d1(dr->x, 0), u2_to_d1(dr->z, 1));
                static uint32_t told[C587_NDOOR];
                uint32_t key = ob ? ob : 1u;
                if (told[d] != key) { told[d] = key;
                    fprintf(stdout, "driver.chicago: C587 f%d door %d (model %u) stand-in %s%08x\n", (int)s587.last_fc, d, (unsigned)dr->model,
                            ob ? "cell object " : "NOT found in the loaded cells ", (unsigned)ob); }
            }
            if (ob) {
                uint8_t y = (uint8_t)((s587.rot[d] >> 6) & 63);
                if (psx_mod_read_byte(ob + 13u) != y) psx_mod_write_byte(ob + 13u, y);
            }
        } else {                                                /* X / Z door: no collision while open (TriggerDoor clears 0x200) */
            int off = !(s587.flags[d] & 0x200);
            if (off || s587_nocoll[d]) { u2e2_nocoll(dr->model, off); s587_nocoll[d] = off; }
        }
    }
}
/* C240's stand-in transform (c240_xform): a Y door's remainder (yang carries rotation & ~63), an X / Z door's whole angle */
static int c587_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]) {
    if (!s587_guest || s_u2_run) return 0;
    const C587City* c = c587_city();
    if (!c || psx_mod_read_word(s587_guest) != C587_MAGIC) return 0;
    int hit = -1; int64_t bd = -1;
    for (int d = 0; d < c587_ndoor(c); d++) {
        const C587Door* dr = c587_door(c, d);
        if (dr->model != model) continue;
        int64_t ex = x - u2_to_d1(dr->x, 0), ez = z - u2_to_d1(dr->z, 1), dd = ex * ex + ez * ez;
        if (dd < 2000LL * 2000 && (bd < 0 || dd < bd)) { bd = dd; hit = d; }
    }
    if (hit < 0) return 0;
    const C587Door* dr = c587_door(c, hit);
    int32_t rot = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, rot) + 4u * (uint32_t)hit);
    int ax = dr->flags & 0x30;
    int32_t base = ax == 0x10 ? (s587_dobj[hit] ? (rot & ~63) : dr->fin) : 0;
    if (rot == base || (ax != 0x10 && (rot & 4095) == (dr->fin & 4095))) return 0;
    double a = (rot - base) * 6.283185307179586 / 4096.0, cs = cos(a), sn = sin(a);
    if (ax == 0x10) { double t[3][3] = { { cs, 0, sn }, { 0, 1, 0 }, { -sn, 0, cs } }; memcpy(T, t, sizeof t); }
    else if (ax == 0x20) { double t[3][3] = { { cs, -sn, 0 }, { sn, cs, 0 }, { 0, 0, 1 } }; memcpy(T, t, sizeof t); }
    else { double t[3][3] = { { 1, 0, 0 }, { 0, cs, -sn }, { 0, sn, cs } }; memcpy(T, t, sizeof t); }
    np[0] = x; np[1] = y; np[2] = z;
    return 1;
}

/* ---- the camera event (event.c SetSpecialCamera SET / RESET; = c528_camera) ---- */
static int s587_stop_pads;
static void c587_camera(const C587City* c) {
    if (psx_mod_read_byte(0x80096899u) != 0u) {                 /* a replay: Driver 1's replay camera */
        if (s587.cam == 1) s587.cam = 2;
        if (s587.cam == 3) s587.cam = 0;
        return;
    }
    if (s587.cam == 1) {
        s587.cam = 2;
        s587.cam_save[0] = psx_mod_read_byte(KP_MODE); s587.cam_save[1] = psx_mod_read_byte(KP_TRACK);
        for (uint32_t k = 0; k < 3u; k++) s587.cam_save[2 + k] = (int32_t)psx_mod_read_word(KP_POS + 4u * k);
        for (uint32_t k = 0; k < 3u; k++) s587.cam_save[5 + k] = (int16_t)psx_mod_read_half(KP_ANG + 2u * k);
        fprintf(stdout, "driver.chicago: C587 f%d camera event on (door %d): camera at the CameraHack\n", (int)s587.last_fc, s587.cam_door);
    }
    if (s587.cam == 3) {
        psx_mod_write_byte(KP_MODE, (uint8_t)s587.cam_save[0]); psx_mod_write_byte(KP_TRACK, (uint8_t)s587.cam_save[1]);
        psx_mod_write_half(KP_ANG + 2u, (uint16_t)s587.cam_save[6]);
        u2kp_code(0);
        s587.cam = 0;
        fprintf(stdout, "driver.chicago: C587 f%d camera event off (the gate is open): the camera back, pads on\n", (int)s587.last_fc);
        return;
    }
    if (s587.cam != 2) return;
    u2kp_code(1);
    psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
    psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(c->cam[0], 0));
    psx_mod_write_word(KP_POS + 4u, (uint32_t)s587.cam_save[3]);
    psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(c->cam[2], 1));
    psx_mod_write_half(KP_ANG, (uint16_t)s587.cam_save[5]); psx_mod_write_half(KP_ANG + 2u, (uint16_t)(c->cam[1] & 4095));
    psx_mod_write_half(KP_ANG + 4u, (uint16_t)s587.cam_save[7]);
}

/* ---- TriggerEvent ---- */
static void c587_event(const C587City* c, int i) {
    if (i < 0 || i >= 10) return;
    s587.presses++;
    if (c->city == D2C_VEGAS && i == 9) {                       /* SetMSoundVar(5, NULL): the 'special garage door' sound */
        s587.snd_special++;
        fprintf(stdout, "driver.chicago: C587 f%d TriggerEvent 9: the special garage door sound\n", (int)s587.last_fc);
    }
    for (int k = 0; k < 2; k++) {
        int d = c->ev_door[i][k];
        if (d >= 0) c587_trigger_door(c, d, i, c->ev_snd[i]);
    }
    if (c->ev_cam[i] >= 0) s587.cam_door = c->ev_cam[i];       /* events.cameraEvent */
    s587.stage[i]++;
}

static void c587_frame(void) {
    const C587City* c = c587_city();
    s587_stop_pads = 0;
    if (!c || s_u2_run || psx_mod_read_word(0x800967F4u) != 0x17u) return;   /* Take a Ride (Driver 1 game type 0x17) only */
    int len; const uint8_t* m = c528_mission(&len);
    if (!m) { static int told; if (!told++) fprintf(stdout, "driver.chicago: C587 no Take a Ride mission data (u2_missions.blk): off\n"); return; }
    if (!s587_guest) s587_guest = psx_mod_alloc_guest_memory((sizeof(C587State) + 15u) & ~15u, 16u);
    if (!s587_guest) return;
    int32_t fc = (int32_t)psx_mod_read_word(U2_FRAME);
    c587_load();
    int mission = 50 + 2 * c->city + (s_chi_night ? 1 : 0);
    if (s587.magic != C587_MAGIC || fc < s587.last_fc || s587.city != c->city || s587.mission != mission) {   /* a new level */
        memset(&s587, 0, sizeof s587);
        s587.magic = C587_MAGIC; s587.city = c->city; s587.mission = mission;
        for (int d = 0; d < c587_ndoor(c); d++) { s587.rot[d] = c587_door(c, d)->fin; s587.flags[d] = 0x200; }   /* InitDoor */
        memset(s587_dobj, 0, sizeof s587_dobj);
        for (int d = 0; d < C587_NDOOR; d++) if (s587_nocoll[d]) { u2e2_nocoll(c587_door(c, d < c587_ndoor(c) ? d : 0)->model, 0); s587_nocoll[d] = 0; }
        fprintf(stdout, "driver.chicago: C587 f%d Take a Ride mission %d (%s): switches / doors on\n", (int)fc, mission, s_d2c[c->city].name);
    }
    s587.last_fc = fc;
    if (s587.msg_timer > 0) s587.msg_timer--;
    if (s587_ext_motor) {                                       /* C529's gate (TriggerDoor sound 1 / its stop) */
        if (s587_ext_motor == 1) { s587.snd_motor = 1; s587.snd_mx = s587_ext_x; s587.snd_mz = s587_ext_z; }
        else if (s587.snd_motor && s587.snd_mx == s587_ext_x && s587.snd_mz == s587_ext_z) s587.snd_motor = 3;
        s587_ext_motor = 0;
    }
    if (s587_ext_lift) {                                        /* C590: C529's lift (SetMSoundVar 1 / 3) */
        s587.snd_lift = s587_ext_lift;
        fprintf(stdout, "driver.chicago: C587 f%d Havana lift motor %s\n", (int)fc, s587_ext_lift == 1 ? "start" : "stop");
        s587_ext_lift = 0;
    }
    c587_step_doors(c);                                         /* StepEvents (before HandleMission) */
    /* HandleMission: the player in Driver 2 units (as c528_frame) */
    int32_t x1 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), y1 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu), z1 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int32_t px = u2_to_d2(x1, 0), pz = u2_to_d2(z1, 1), py = (int32_t)(((int64_t)y1 << 16) / s_d2sf_scale);
    int32_t tx, tz;
    int st = chi_c204_action_state(&tx, &tz);
    if (st >= 0) { px = u2_to_d2(tx, 0); pz = u2_to_d2(tz, 1); }
    int happening = c530_on() ? st == 1 : 0;
    /* One fire per press: Driver 2's TannerActionHappening (pedest.c frame1 == 14) is true on ONE game frame per PRESSBUTTON
     * and a held TRIANGLE restarts the press every frame (tannerPad = Pads[].mapped), so a press never completes while held.
     * C204's press can show frame 14 on more than one game frame (Tanner's step vs the game frame) and completes again while
     * the button stays down (seen in headless runs: 1 TRIANGLE edge -> 11 completions): a repeatable switch here fires on the
     * rising edge of 'happening' and only once per TRIANGLE press (the pad word 0x8009705C bit 0x10 released in between). */
    {
        int tri = (psx_mod_read_half(0x8009705Cu) & 0x10u) != 0;
        int rise = happening && !s587.was_happening;
        s587.was_happening = happening;
        if (!tri && !happening) s587.tri_armed = 1;
        happening = rise && s587.tri_armed;
        if (happening) s587.tri_armed = 0;
    }
    for (int k = 0; k < c->nthr; k++) {
        const C587Thr* th = &c->thr[k];
        if (!th->rep && (s587.done & (1 << k))) continue;
        int32_t t[16];
        c528_target(m, th->t, t);
        if (t[T_TYPE] != TGT_POINT) continue;
        int was = s587.act[th->t];
        /* c528_point's rule on our own counters (MRProcessTarget point branch) */
        int done;
        if (dist2d(t[T_X], t[T_Z], px, pz) > (uint32_t)t[T_D5]) { s587.act[th->t] = 0; done = 0; }
        else {
            int32_t af = t[T_D9];
            if (t[T_D7] != 0) { int32_t dy = t[T_D6] + py; if (dy < 0) dy = -dy; if (t[T_D7] < dy) s587.act[th->t] = 0; }
            if (!af) done = 1;
            else {
                int32_t val = s587.act[th->t] + 1;
                if (val == 1) fprintf(stdout, "driver.chicago: C587 f%d in the action point T%d (TRIANGLE = the button)\n", (int)fc, th->t);
                s587.act[th->t] = val & 0xFFF;
                s_c530_need = 1;                                /* gTannerActionNeeded */
                done = happening;
                /* without CHI_C530 the old free-roam rule: standing in the point 1 s, once per visit */
                if (!c530_on()) { s_c530_need = 0; done = st >= 0 && was < 30 && s587.act[th->t] >= 30; }
            }
        }
        if (!done) continue;
        if (!th->rep) s587.done |= 1 << k;
        fprintf(stdout, "driver.chicago: C587 f%d target T%d done (%s)%s\n", (int)fc, th->t,
                t[T_D9] ? (c530_on() ? "TRIANGLE: TannerActionHappening" : "stood 1 s") : "reached", th->rep ? ", repeatable" : "");
        if (th->ev >= 0) c587_event(c, th->ev);
        if (th->msg >= 0) { s587.msg_off = th->msg; s587.msg_timer = 2 * 30; }   /* ShowPlayerMessage(string, 2 s) */
        if (th->cheat && c587_cheat_on()) {                     /* AwardPlayerCheat -> the cheat ON for this session (user 21.11., Q2 = B):
                                                                 * Driver 1's own Cheats-screen word (the menu shows it ON; nothing unlocked, no save written) */
            uint32_t w = th->cheat == C587_INV ? 0x8009681Cu : 0x80096820u;
            uint32_t was = psx_mod_read_word(w);
            if (!was) psx_mod_write_word(w, 1u);
            fprintf(stdout, "driver.chicago: C587 f%d %s ON for this session (word %08x %u -> 1)\n", (int)fc,
                    th->cheat == C587_INV ? "INVINCIBILITY" : "IMMUNITY", (unsigned)w, (unsigned)was);
        }
        if (th->ev >= 0 && c->ev_cam[th->ev] >= 0) s587.cam = 1;   /* SetCameraEvent -> SET next frame */
    }
    c587_camera(c);
    s587_stop_pads = s587.cam == 2;
    c587_door_objects(c);
    c587_store();
}
int chi_c587_stop_pads(void) { return s587_stop_pads; }

/* HUD: the message (called first by c528_draw; 1 = drawn) */
static int c587_draw(void) {
    if (!c587_live()) return 0;
    if (psx_mod_read_word(0x800967E8u) != 0u || psx_mod_read_byte(0x80096899u) != 0u) return 0;   /* map screen / replay */
    int32_t t = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, msg_timer));
    int32_t off = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, msg_off));
    const char* s = t > 0 ? c528_string(off) : NULL;
    if (!s || !*s) return 0;
    static uint32_t dfc = 0xFFFFFFFFu, ddb;
    uint32_t fc = psx_mod_read_word(U2_FRAME), db = psx_mod_read_word(0x80097530u);
    if (fc == dfc && db == ddb) return 1;
    dfc = fc; ddb = db;
    u2_c315_message(s);
    return 1;
}

/* ---- sounds (mc_snd.c DoMissionSound 54..57): the door motor (bodgevar 1 -> 3) + the special garage door (bodgevar 5) ----
 * assets/c587_snd.bin = "C587", u32 n (2 or 3), per sample u32 rate, u32 size, u32 loop, VAG (0 = the special door, VOICES2 65 s0;
 * 1 = the motor, VOICES2 65 s1 = 49 s0; 2 = Havana's lift motor, VOICES2 64 s0, C590). One locked Driver 1 one-shot channel per sound (C528's allocator rule), released at the stop. */
static uint8_t* s587_smp[3]; static uint32_t s587_len[3], s587_rate[3]; static int s587_sstate, s587_nsmp;
static const char* const s587_vname[3] = { "special door", "motor", "lift motor" };
typedef struct { int ch; uint32_t voice, adsr, at, left; } C587Voice;
static C587Voice s587_v[3] = { { -1, 0, 0, 0, 0 }, { -1, 0, 0, 0, 0 }, { -1, 0, 0, 0, 0 } };
static int32_t s587_seen_lift;
static uint32_t s587_sfc = 0xFFFFFFFFu; static int32_t s587_seen_special; static int32_t s587_seen_motor_x, s587_seen_motor_z, s587_seen_motor;
static void c587_voice_off(int k, const char* why) {
    C587Voice* v = &s587_v[k];
    if (v->ch < 0) return;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)v->ch;
    if (psx_mod_read_word(ch + 0x1Cu) == v->at) {
        if (v->voice < 16u) spu_write(0x1F801D8Cu, 1u << v->voice); else spu_write(0x1F801D8Eu, 1u << (v->voice - 16u));
        spu_write(0x1F801C08u + 16u * v->voice, v->adsr);
        psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 0);
    }
    fprintf(stdout, "driver.chicago: C587 f%u %s sound off (channel %d, %s)\n", (unsigned)psx_mod_read_word(0x800970D8u), s587_vname[k], v->ch, why);
    v->ch = -1;
}
static void c587_mix(int32_t x2, int32_t z2, uint32_t rate, uint32_t* vl, uint32_t* vr, uint32_t* p) {
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t tx = (int32_t)lround(x2 * sc) + s_d2sf_offx, tz = (int32_t)lround(z2 * sc) + s_d2sf_offz;
    c383_mix(tx, tz, rate, 0, vl, vr, p);                       /* srcvolume -500 ... */
    *vl = *vl * 9000u / 9500u; *vr = *vr * 9000u / 9500u;       /* ... -1000 (Start3DSoundVolPitch(.., -1000, 4096)) */
}
static int c587_voice_on(int k, uint32_t at, int32_t x2, int32_t z2) {
    int c = -1; uint32_t bt = 0;
    for (int j = 10; j < 16; j++) {
        if (s587_v[0].ch == j || s587_v[1].ch == j || s587_v[2].ch == j) continue;
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)j, tm = psx_mod_read_half(ch + 0x42u);
        if (psx_mod_read_byte(ch + 0x41u)) continue;
        if (!tm) { c = j; break; }
        if (!psx_mod_read_byte(ch + 0x40u) && (c < 0 || tm < bt)) { c = j; bt = tm; }
    }
    if (c < 0) return 0;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)c, mask = psx_mod_read_word(ch) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v >= 16u) return 0;
    uint32_t vl, vr, p;
    c587_mix(x2, z2, s587_rate[k], &vl, &vr, &p);
    spu_write(0x1F801D8Cu, 1u << v);
    psx_mod_write_word(ch + 0x5Cu, 0);
    psx_mod_write_byte(ch + 0x40u, 1u);
    psx_mod_write_byte(ch + 0x41u, 1u);                         /* LockChannel */
    psx_mod_write_half(ch + 0x42u, 0);
    psx_mod_write_word(ch + 0x1Cu, at);
    psx_mod_write_word(ch + 0x44u, s587_rate[k]);
    C587Voice* vv = &s587_v[k];
    vv->adsr = spu_read(0x1F801C08u + 16u * v);
    spu_write(0x1F801C00u + 16u * v, vl); spu_write(0x1F801C02u + 16u * v, vr); spu_write(0x1F801C04u + 16u * v, p);
    spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
    spu_write(0x1F801C08u + 16u * v, 0x00FFu); spu_write(0x1F801C0Au + 16u * v, 0x0000u);
    spu_write(0x1F801D88u, 1u << v);
    vv->ch = c; vv->voice = v; vv->at = at;
    /* the one-shot's length in game frames: VAG blocks x 28 samples / rate x 30, +4 */
    vv->left = k == 0 ? (uint32_t)((uint64_t)(s587_len[0] / 16u) * 28u * 30u / (s587_rate[0] ? s587_rate[0] : 1u)) + 4u : 0u;
    fprintf(stdout, "driver.chicago: C587 f%u %s sound on: channel %d voice %u at SPU 0x%05X, D2 (%d, %d), vol %u/%u\n",
            (unsigned)psx_mod_read_word(0x800970D8u), s587_vname[k], c, (unsigned)v, (unsigned)at, (int)x2, (int)z2, (unsigned)vl, (unsigned)vr);
    return 1;
}
static void c587_snd_vblank(void) {
    if (!c587_on()) return;
    if (!c587_snd_on() || !c587_live() || !s_sx_live) { for (int k = 0; k < 3; k++) c587_voice_off(k, "off"); return; }
    if (!s587_sstate) {
        s587_sstate = -1;
        FILE* f = fopen(ASSET_ROOT "c587_snd.bin", "rb");
        uint32_t h[2];
        if (f && fread(h, 4, 2, f) == 2u && h[0] == 0x37383543u && (h[1] == 2u || h[1] == 3u)) {
            int ok = 1;
            s587_nsmp = (int)h[1];
            for (int k = 0; k < s587_nsmp && ok; k++) {
                uint32_t s[3];
                ok = fread(s, 4, 3, f) == 3u && s[1] > 0u && s[1] < 0x8000u;
                if (ok) { s587_smp[k] = (uint8_t*)malloc(s[1]); ok = s587_smp[k] && fread(s587_smp[k], 1, s[1], f) == s[1]; s587_len[k] = s[1]; s587_rate[k] = s[0]; }
            }
            if (ok) s587_sstate = 1;
        }
        if (f) fclose(f);
        fprintf(stdout, "driver.chicago: C587 door sounds %s (special %u B, motor %u B, lift %u B)\n", s587_sstate == 1 ? "loaded" : "missing",
                (unsigned)s587_len[0], (unsigned)s587_len[1], (unsigned)s587_len[2]);
    }
    if (s587_sstate != 1) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s587_sfc) return;                                 /* once per game frame (paused: untouched) */
    s587_sfc = fc;
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu) return;
    /* the samples at the top of the mission block's free middle (motor on top, the special door below it) */
    if (!s_bank4_skip || !s_sx_reg[1][1] || s_sx_reg[1][1] <= s_sx_reg[1][0]) return;
    uint32_t hi = s_sx_pmis ? s_sx_pmis : s_sx_reg[1][1], c383max = 0;
    for (int k = 0; k < 5; k++) if (s383_len[k] > c383max) c383max = s383_len[k];
    /* Havana (C590): only the lift motor; Las Vegas / Rio: motor on top, the special door below it */
    int hav = s_assets_city == D2C_HAVANA;
    if (hav && s587_nsmp < 3) return;
    uint32_t at1 = hav ? 0u : (hi - s587_len[1]) & ~15u, at0 = hav ? 0u : (at1 - s587_len[0]) & ~15u;
    uint32_t at2 = hav ? (hi - s587_len[2]) & ~15u : 0u, lo = hav ? at2 : at0;
    if (hi < (hav ? s587_len[2] : s587_len[0] + s587_len[1]) + 32u || lo < s_sx_reg[1][0] + c383max + 16u) {
        static int told; if (!told++) fprintf(stdout, "driver.chicago: C587 door sounds: no SPU room (block 0x%05X..0x%05X)\n", (unsigned)s_sx_reg[1][0], (unsigned)hi);
        return;
    }
    uint32_t at[3] = { at0, at1, at2 };
    for (int k = 0; k < 3; k++)
        if (c723_587_on() ? at[k] && s587_smp[k] && (memcmp(spu + at[k], s587_smp[k], 16) != 0
                                                    || memcmp(spu + at[k] + s587_len[k] - 16u, s587_smp[k] + s587_len[k] - 16u, 16) != 0)
            : (at[k] && memcmp(spu + at[k], s587_smp[k], 16) != 0 || memcmp(spu + at[k] + s587_len[k] - 16u, s587_smp[k] + s587_len[k] - 16u, 16) != 0)) {
            memcpy(spu + at[k], s587_smp[k], s587_len[k]);
            /* C759 (#286, UBSan array-bounds): Havana's lift sample is k = 2: told[2] wrote past told[2 entries] into the next static
             * (probe 69: c590_foam_flip.flip = the foam stops flipping; any other build: any other static). CHI_C759=1 (runtime,
             * default OFF = as built) uses the 3-entry array. */
            static int c759 = -1; if (c759 < 0) { const char* e = getenv("CHI_C759"); c759 = e && *e == '1'; }
            static uint32_t told2[2], told3[3]; uint32_t* told = c759 ? told3 : told2;
            if (told[k] != at[k]) { told[k] = at[k];
                fprintf(stdout, "driver.chicago: C587 %s sample (%u B) at SPU 0x%05X (block 0x%05X..0x%05X)\n", s587_vname[k],
                        (unsigned)s587_len[k], (unsigned)at[k], (unsigned)s_sx_reg[1][0], (unsigned)hi); }
        }
    for (int k = 0; k < 3; k++) {                               /* a channel Driver 1 took back / a moved sample = gone */
        C587Voice* v = &s587_v[k];
        if (v->ch >= 0 && (v->at != at[k] || psx_mod_read_word(0x800BD498u + 0x84u * (uint32_t)v->ch + 0x1Cu) != at[k]
                           || !psx_mod_read_byte(0x800BD498u + 0x84u * (uint32_t)v->ch + 0x41u))) v->ch = -1;
    }
    /* the requests (guest state: replay / rewind safe) */
    int32_t sp = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, snd_special));
    if (sp != s587_seen_special) {
        if (sp > s587_seen_special && sp - s587_seen_special < 4) {
            c587_voice_off(0, "restart");
            c587_voice_on(0, at0, -157800, 643700);             /* DoMissionSound 54 / 55 bodgevar 5 */
        }
        s587_seen_special = sp;
    }
    if (s587_v[0].ch >= 0 && s587_v[0].left && --s587_v[0].left == 0) c587_voice_off(0, "played");
    int32_t mo = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, snd_motor));
    int32_t mx = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, snd_mx));
    int32_t mz = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, snd_mz));
    if (mo == 1 && (s587_seen_motor != 1 || mx != s587_seen_motor_x || mz != s587_seen_motor_z || s587_v[1].ch < 0)) {
        if (s587_v[1].ch < 0 || s587_seen_motor != 1 || mx != s587_seen_motor_x || mz != s587_seen_motor_z) {
            c587_voice_off(1, "restart");
            c587_voice_on(1, at1, mx, mz);                      /* bodgevar 1 -> Start3DSoundVolPitch(sample 1 / 0, door, -1000) */
        }
    } else if (mo != 1 && s587_v[1].ch >= 0) c587_voice_off(1, "the door stopped");   /* bodgevar 3: StopChannel */
    s587_seen_motor = mo; s587_seen_motor_x = mx; s587_seen_motor_z = mz;
    if (mo == 1 && s587_v[1].ch >= 0) {                         /* the 3D channel follows the listener */
        uint32_t vl, vr, p;
        c587_mix(mx, mz, s587_rate[1], &vl, &vr, &p);
        uint32_t v = s587_v[1].voice;
        spu_write(0x1F801C00u + 16u * v, vl); spu_write(0x1F801C02u + 16u * v, vr); spu_write(0x1F801C04u + 16u * v, p);
    }
    /* C590 Havana: the lift motor (DoMissionSound 52 / 53: bodgevar 1 start at the lift, 2 = SetChannelPosition3 every frame, 3 stop) */
    if (hav) {
        int32_t lf = (int32_t)psx_mod_read_word(s587_guest + (uint32_t)offsetof(C587State, snd_lift));
        if (lf == 1 && (s587_seen_lift != 1 || s587_v[2].ch < 0)) {
            c587_voice_off(2, "restart");
            c587_voice_on(2, at2, -455167, -125439);           /* event[1].position (x / z; the mix ignores y) */
        } else if (lf != 1 && s587_v[2].ch >= 0) c587_voice_off(2, "the lift stopped");
        s587_seen_lift = lf;
        if (lf == 1 && s587_v[2].ch >= 0) {
            uint32_t vl, vr, p;
            c587_mix(-455167, -125439, s587_rate[2], &vl, &vr, &p);
            uint32_t v = s587_v[2].voice;
            spu_write(0x1F801C00u + 16u * v, vl); spu_write(0x1F801C02u + 16u * v, vr); spu_write(0x1F801C04u + 16u * v, p);
        }
    }
}
