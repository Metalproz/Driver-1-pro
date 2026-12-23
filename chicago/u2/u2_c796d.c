/* C796 (a) (Infrastructure #318, 04.12.; user decision 04.12.: Driver 2's own car physics for the player while on Rio's M35
 * 'Boat jump' ship and in the jump off its stern ramp; USER RULE: only on the ship / its ramp and in the flight off it, never
 * the general feel of the map or the cars). CHI_C796_D2PHYS=1 (runtime, default OFF; needs CHI_C796=1). Test log
 * CHI_C796_D2LOG=1.
 *
 * Why: Driver 1's car on the ramp (one physics step a frame, every body point's impulse + friction) leaves the lip with
 * vy 13-17 (D2 units) vs Driver 2's 21.5 and flies ~3000-3600 D2 instead of Driver 2's ~4000-4800 (#314, devtest/infra314/sim
 * m35sim = u2_carsim + REDRIVER2 event.c): at the user's timing the car splashed short of the quay.
 *
 * What: while the switch-over holds, the player's car is stepped by u2_carsim (C268 #78/#79: REDRIVER2 handling.c
 * ProcessCarPad / StepCarPhysics / GlobalTimeStep (4 sub frames x RK midpoint) / RebuildCarMatrix / LongQuaternion2Matrix /
 * initOBox, wheelforces.c StepOneCar / AddWheelForcesDriver1 / GetFrictionScalesDriver1 / ConvertTorqueToAngularAcceleration
 * (GRAVITY_FORCE -7456), gamesnd.c ControlCarRevs / GetEngineRevs, objcoll.c CheckScenaryCollisions, bcollide.c
 * CarBuildingCollision, handling.c jump_debris (u2sim_effects); bit-exact to a REDRIVER2 trace for stream cars, #79) over
 * Driver 2's Rio surface (d2sf, dr2roads.c FindSurfaceD2) + event.c EventSurface for the ship (GameLevel 3: deck plane +
 * stern ramp 160 - pitch, OnBoat 1600 x 5376, sea plane off it) + event.c StepEvents' carsOnBoat (pos += the ship's z step;
 * vel -= / += step x 4096 on boarding / leaving). The pad is the one Driver 1's ProcessCarPad (FUN_8001FF24 = Driver 2's
 * ancestor, same pad bits) gets for car 0 (FUN_800230B0's pad words 0x8009705C / 0x80097060 / 0x80097061). After Driver 1's physics
 * (c129_post_physics_entry, first) the Driver 1 car gets the sim's state: position (x / z u2_to_d1, y x scale + k),
 * quaternion + matrix, linear velocity x scale, angular velocity 1:1 (Driver 1's GlobalTimeStep integrates both like Driver 2),
 * heading, wheel speed x scale. u2e2_carry leaves car 0 alone while it is ours (the carry is inside the sim step).
 *
 * Switch-over (the area rule):
 *  - STARTS in the first frame where ALL hold: Rio M35 running (mission 35, city 3, boat on), the player in a car (not on
 *    foot, no played cutscene), car 0 on the ship in Driver 2's own OnBoat test (|x - ship x| < 1600, |z - ship z| < 5376,
 *    D2 units) since at least the previous frame (in the ship's carsOnBoat mask), all four Driver 1 wheels on the ground.
 *    That frame stays Driver 1's (its physics + the ship carry); the sim starts from that state (k = Driver 1 y - scale x the
 *    sim's InitCar rest y on the deck: the car's height over the deck is kept, no pop).
 *  - ENDS (car handed back to Driver 1 after the frame's write, state continuous) at the first of: once off the ship
 *    (any side: stern ramp jump, quay at the berth, overboard): landed and settled (>= 3 wheels down for 6 frames in a row, all 4 down, |vy| < 3 D2 a frame; or 20 frames
 *    down: quay / anywhere); off the ship and y < -120 D2
 *    (falling into the sea: Driver 1's / C236's water rules take it); 300 frames off the ship (timeout). ABORT (handed back
 *    without a write): on foot, a cutscene, mission / city / ship gone, the frame counter not +1 (rewind / load), the car
 *    moved by something else (> 3000 D1 from the last write after Driver 1's step = a teleport; Driver 1's own wall push at
 *    the quay edge (~570, run on11) is overruled: Driver 2's collision decides, no pop).
 * Everything else (other missions, cities, free roam, other cars) never enters this path: bit-identical.
 * M8: host-only now (host hook + host sim). PS1 path: u2_carsim is integer C without libc (builds for mipsel, C268 note) ->
 * a guest port of the same step in dead space, called from the car-0 branch of GlobalTimeStep while the same test holds. */
static int c796d_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C796_D2PHYS"); v = e && *e == '1'; }
    return v && c796_on();
}
static int c796d_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C796_D2LOG"); v = e && *e == '1'; } return v; }
#define C796D_SIN(a) ((int32_t)s_u2w_rcs[((a) & 4095) * 2])
#define C796D_COS(a) ((int32_t)s_u2w_rcs[((a) & 4095) * 2 + 1])
typedef struct {
    int active, onlast, left, ground, model, air;
    uint32_t fc;                                   /* the last frame stepped */
    int32_t k;                                     /* Driver 1 y - scale x sim y */
    int32_t lx, lz;                                /* the last written Driver 1 x / z */
    int32_t lipz, lipvy, lipf, peak, landz, n;
    U2SimCar car;
} C796D;
static C796D s_c796d;
static int32_t s_c796d_smash[64], s_c796d_nsmash;
/* u2e2_carry: car 0 belongs to the sim (its carry is inside the step); *on = its OnBoat state for the carsOnBoat mask */
static int c796d_owns(int* on) { if (!s_c796d.active) return 0; *on = s_c796d.onlast; return 1; }
/* FindSurfaceD2 + event.c EventSurface (GameLevel 3, event 0 = the ship, flags 0x800) with the live ship (u2e2: z, bob) */
static int c796d_surface(void* u, const int32_t pos[3], int32_t normal[3], int32_t point[3]) {
    U2WCtx* c = (U2WCtx*)u;
    const uint8_t* pl = u2w_cell(c, pos[0], pos[2], pos[1]);
    if (pl) {
        int32_t surf = u2w_le16(pl), i = surf & 0xFFEF;
        if (surf >= 16 && surf < 32 && i == 0) {
            int32_t dist;
            point[0] = pos[0]; point[2] = pos[2];
            if (!u2e2_onboat(3, pos[0], pos[2], &dist)) { point[1] = -2048; normal[0] = 0; normal[1] = 4096; normal[2] = 0; return 9; }
            int32_t cam = (int32_t)psx_mod_read_word(U2_FRAME);
            int32_t d = u2e2_bob_pitch(cam), lift = u2e2_bob_lift(cam), sn = C796D_SIN(d), cs = C796D_COS(d), h, b, cc;
            int32_t offset = dist * -4096 + cs * -3328;
            if (offset > 0) {
                int32_t d2 = 160 - d, cs2 = C796D_COS(d2), sn2 = C796D_SIN(d2);
                if (offset > cs2 * 2048) { point[1] = -2048; normal[0] = 0; normal[1] = 4096; normal[2] = 0; return 9; }
                h = 256 - ((int32_t)(((int64_t)sn * 3328 + 2048) >> 12) + lift + 256) + ((int32_t)(((int64_t)offset + 2048) >> 12) * sn2 / cs2);
                b = cs2 * 4; cc = sn2 * 4;
            } else {
                b = cs * 4; cc = sn * 4;
                h = 256 + (sn * dist / cs - lift - 256);
            }
            point[1] = h;                                       /* d ^ 0x40000000: sdHeightOnPlane returns it direct */
            normal[0] = 0; normal[1] = (int16_t)b >> 2; normal[2] = (int16_t)cc >> 2;
            return surf;
        }
    }
    return u2w_surface_cb(u, pos, normal, point);
}
/* objcoll.c CollisionCopList: cellLevel = events.camera ? events.draw : -1 -> GetFirstPackedCop stops at the first sub-list
 * header: the ship's level-0 sub-list objects (BOAT01 1229, hull 1228, stern ramp 1227, CRATE 1234; u2_world flattens the
 * sub-lists and keeps them at the berth) are never collided in Driver 2 (the car would hit the berth's hull boxes on the
 * sailing deck). Same rule as #161's level-100 LORRY (u2w_drop_lorry), here as a filter round the ship's route */
static int c796d_boxes(void* u, int32_t x, int32_t z, int32_t speed, U2Box* out, int max) {
    const U2WCtx* c = (const U2WCtx*)u;
    int n = u2w_boxes_cb(u, x, z, speed, out, max), m = 0;
    for (int i = 0; i < n; i++) {
        const U2WObj* o = &c->obj[out[i].obj];
        if ((o->model == 1227 || o->model == 1228 || o->model == 1229 || o->model == 1234) && o->x > 196000 && o->x < 205000 && o->z > 380000 && o->z < 400000) continue;
        out[m++] = out[i];
    }
    return m;
}
static void c796d_world(U2SimWorld* w) {
    s_u2w.smash_ids = s_c796d_smash; s_u2w.smash_n = &s_c796d_nsmash; s_u2w.smash_max = 64; s_u2w.smash_ring = 0;
    s_u2w.bridges = 0; s_u2w.ev_rot = NULL;
    u2w_bind(&s_u2w, w, 1);
    w->surface = c796d_surface;
    w->boxes = c796d_boxes;
    w->wetness = u2_hdr(&s_u2)[H_WEATHER] == 1 ? 7000 : 0;     /* main.c: wetness 7000 while it rains */
}
/* the player's car as a Driver 2 model: a car target of the same Driver 1 resident model, else resident - 1, else the
 * mission's player car (MS_MISSION playerCarModel) */
static int c796d_model(void) {
    int r = psx_mod_read_byte(U2_CAR0 + 2u);
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = u2_tgt(&s_u2, i);
        if (t[T_TYPE] == TGT_CAR && t[T_D7] >= 0 && t[T_D7] < 13 && u2_resident_of(t[T_D7]) == r) return t[T_D7];
    }
    if (r >= 1 && r <= 4) return r - 1;
    return u2_hdr(&s_u2)[H_PCAR];
}
static int c796d_cos(int model, U2Cos* cos) {
    if (!s_u2w_lcf || model < 0 || 4 * model + 4 > s_u2w_lcfn) return 0;
    int32_t co = u2w_le32(s_u2w_lcf + 4 * model);
    if (co <= 0 || co + (long)sizeof(U2Cos) > s_u2w_lcfn) return 0;
    memcpy(cos, s_u2w_lcf + co, sizeof *cos);
    return 1;
}
static int s_c796d_after;                                     /* (test log: frames of Driver 1's own state after a release) */
static void c796d_release(const char* why, int wrote) {
    s_c796d_after = 20;
    if (c796d_log())
        fprintf(stdout, "driver.chicago: U2 C796D f%u release (%s%s) after %d frames: D2 (%d, %d, %d) v (%d, %d, %d) | lip f%d z %d vy %d | land z %d flight %d | peak %d\n",
                (unsigned)s_c796d.fc, why, wrote ? "" : ", no write", (int)s_c796d.n, (int)s_c796d.car.where.t[0], (int)s_c796d.car.where.t[1],
                (int)s_c796d.car.where.t[2], (int)(s_c796d.car.linearVelocity[0] / 4096), (int)(s_c796d.car.linearVelocity[1] / 4096),
                (int)(s_c796d.car.linearVelocity[2] / 4096), (int)s_c796d.lipf, (int)s_c796d.lipz, (int)s_c796d.lipvy, (int)s_c796d.landz,
                s_c796d.lipf >= 0 && s_c796d.landz ? (int)(s_c796d.lipz - s_c796d.landz) : -1, (int)s_c796d.peak);
    s_c796d.active = 0;
}
/* the sim's state -> the Driver 1 car (after Driver 1's physics of the frame) */
static void c796d_write(void) {
    const U2SimCar* cp = &s_c796d.car;
    uint32_t a = U2_CAR0;
    int64_t fs = (int64_t)s_d2sf_scale;
    int32_t x1 = u2_to_d1(cp->where.t[0], 0), z1 = u2_to_d1(cp->where.t[2], 1), y1 = (int32_t)(((int64_t)cp->where.t[1] * fs) >> 16) + s_c796d.k;
    int32_t ox = (int32_t)psx_mod_read_word(a + 0x18u), oz = (int32_t)psx_mod_read_word(a + 0x20u);
    psx_mod_write_word(a + 0x18u, (uint32_t)x1); psx_mod_write_word(a + 0x1Cu, (uint32_t)y1); psx_mod_write_word(a + 0x20u, (uint32_t)z1);
    psx_mod_write_word(a + 0x24u, (uint32_t)(x1 << 4)); psx_mod_write_word(a + 0x28u, (uint32_t)(y1 << 4)); psx_mod_write_word(a + 0x2Cu, (uint32_t)(z1 << 4));
    psx_mod_write_word(a + 0xC8u, psx_mod_read_word(a + 0xC8u) + (uint32_t)(x1 - ox));   /* Driver 1's map / probe position along */
    psx_mod_write_word(a + 0xD0u, psx_mod_read_word(a + 0xD0u) + (uint32_t)(z1 - oz));
    for (uint32_t i = 0; i < 4u; i++) psx_mod_write_word(a + 0x30u + 4u * i, (uint32_t)cp->orientation[i]);
    for (uint32_t i = 0; i < 9u; i++) psx_mod_write_half(a + 4u + 2u * i, (uint16_t)cp->where.m[i / 3u][i % 3u]);
    for (uint32_t i = 0; i < 3u; i++) {
        psx_mod_write_word(a + 0x40u + 4u * i, (uint32_t)(int32_t)((int64_t)cp->linearVelocity[i] * fs / 65536));
        psx_mod_write_word(a + 0x4Cu + 4u * i, (uint32_t)cp->angularVelocity[i]);
    }
    psx_mod_write_word(a + 0xF8u, (uint32_t)(cp->direction & 4095));
    psx_mod_write_word(a + 0x104u, (uint32_t)(int32_t)((int64_t)cp->wheel_speed * fs / 65536));
    if (!psx_mod_read_word(a + 0x108u)) psx_mod_write_word(a + 0x108u, 1u);   /* awake (GlobalTimeStep's rest flag) */
    s_c796d.lx = x1; s_c796d.lz = z1;
}
/* the start: the sim from Driver 1's state after this frame's physics; this frame's ship carry applied here (D1 units, as
 * u2e2_carry would) */
static int c796d_enter(uint32_t fc, int32_t sp) {
    uint32_t a = U2_CAR0;
    int model = c796d_model();
    U2Cos cos;
    if (!c796d_cos(model, &cos)) return 0;
    U2SimWorld w; c796d_world(&w);
    int64_t fs = (int64_t)s_d2sf_scale;
    int32_t y1 = (int32_t)psx_mod_read_word(a + 0x1Cu);
    int32_t x2 = u2_to_d2((int32_t)psx_mod_read_word(a + 0x18u), 0), z2 = u2_to_d2((int32_t)psx_mod_read_word(a + 0x20u), 1);
    int32_t dir = (int32_t)(psx_mod_read_word(a + 0xF8u) & 4095u);
    C796D* s = &s_c796d;
    s_c796d_nsmash = 0;
    u2sim_init(&s->car, &cos, model, x2, 0, z2, dir, &w);       /* civ_ai.c InitCar: y = the deck under it - wheelDisp */
    U2SimCar* cp = &s->car;
    for (int i = 0; i < 4; i++) cp->orientation[i] = (int32_t)psx_mod_read_word(a + 0x30u + 4u * (uint32_t)i);
    W = &w; rebuild(cp);
    for (int i = 0; i < 3; i++) {
        cp->linearVelocity[i] = (int32_t)((int64_t)(int32_t)psx_mod_read_word(a + 0x40u + 4u * (uint32_t)i) * 65536 / fs);
        cp->angularVelocity[i] = (int32_t)psx_mod_read_word(a + 0x4Cu + 4u * (uint32_t)i);
    }
    cp->direction = dir;
    cp->wheel_angle = (int32_t)psx_mod_read_word(a + 0xF4u);
    cp->autoBrake = (int8_t)psx_mod_read_byte(a + 0x17Eu);
    cp->gear = (int8_t)psx_mod_read_byte(a + 0x184u);
    cp->revs = (int16_t)psx_mod_read_half(a + 0x180u);
    cp->handbrake = (int8_t)(psx_mod_read_word(a + 0xFCu) != 0);
    cp->wheelspin = (int8_t)(psx_mod_read_word(a + 0x100u) != 0);
    cp->wheel_speed = (int32_t)((int64_t)(int32_t)psx_mod_read_word(a + 0x104u) * 65536 / fs);
    s->k = y1 - (int32_t)(((int64_t)cp->where.t[1] * fs) >> 16);
    if (s->k < -400 || s->k > 400) {
        if (c796d_log()) fprintf(stdout, "driver.chicago: U2 C796D f%u no start: k %d out of range\n", (unsigned)fc, (int)s->k);
        return 0;
    }
    cp->where.t[2] += sp;                                      /* this frame's carsOnBoat carry (the car is on board) */
    cp->fposition[2] += sp * 16;
    s->active = 1; s->onlast = 1; s->left = 0; s->ground = 0; s->model = model; s->fc = fc; s->n = 0;
    s->lipf = -1; s->lipz = 0; s->lipvy = 0; s->peak = -99999; s->landz = 0; s->air = 0;
    c796d_write();
    if (c796d_log())
        fprintf(stdout, "driver.chicago: U2 C796D f%u start: model %d (resident %d) D2 (%d, %d, %d) dir %d v (%d, %d, %d) k %d ship z %d (dist %d)\n",
                (unsigned)fc, model, psx_mod_read_byte(a + 2u), (int)cp->where.t[0], (int)cp->where.t[1], (int)cp->where.t[2], (int)dir,
                (int)(cp->linearVelocity[0] / 4096), (int)(cp->linearVelocity[1] / 4096), (int)(cp->linearVelocity[2] / 4096), (int)s->k,
                (int)s_u2.boat_z, (int)(cp->where.t[2] - s_u2.boat_z));
    return 1;
}
/* one Driver 2 frame of the player's car (m35sim's order = Driver 2's: StepEvents' carsOnBoat, then the car) */
static void c796d_step(uint32_t fc, int32_t z0b, int32_t sp) {
    C796D* s = &s_c796d;
    U2SimCar* cp = &s->car;
    U2SimWorld w; c796d_world(&w);
    W = &w;
    int32_t dist, bz = s_u2.boat_z;
    s_u2.boat_z = z0b;                                         /* OnBoat against the ship before its step */
    int on = u2e2_onboat(3, cp->where.t[0], cp->where.t[2], &dist);
    s_u2.boat_z = bz;
    if (sp) {
        if (on) { cp->where.t[2] += sp; if (!s->onlast) cp->linearVelocity[2] -= sp * 4096; }
        else if (s->onlast) cp->linearVelocity[2] += sp * 4096;
    }
    s->onlast = on;
    /* the player's pad of this frame as FUN_800230B0 hands it to ProcessCarPad (FUN_8001FF24, Driver 2's ancestor, same pad
     * bits): 0x8009705C pad, 0x80097060 analogue steer, 0x80097061 use-analogue (player car index 0x80096888 = 0) */
    uint32_t pad = 0; int32_t steer = 0, analog = 0;
    if (psx_mod_read_word(0x80096888u) == 0u) {
        pad = psx_mod_read_word(0x8009705Cu) & 0xFFFFu; steer = (int8_t)psx_mod_read_byte(0x80097060u); analog = psx_mod_read_byte(0x80097061u) != 0;
    }
    process_car_pad(cp, pad, steer, analog);                    /* handling.c ProcessCarPad */
    s_aggr[cp->hndType] = cp->hndType == 1 ? 0 : 1;           /* handling.c StepCarPhysics */
    step_one_car(cp);                                          /* wheelforces.c StepOneCar */
    control_revs(cp);                                          /* gamesnd.c ControlCarRevs */
    time_step(cp);                                             /* handling.c GlobalTimeStep */
    scenery_collisions(cp);                                    /* objcoll.c CheckScenaryCollisions */
    cp->frames++;
    u2sim_effects(cp);                                         /* handling.c CheckCarEffects -> jump_debris */
    s->fc = fc; s->n++;
    int32_t d2 = cp->where.t[2] - s_u2.boat_z;
    if (s->lipf < 0 && d2 < -5315) {
        s->lipf = s->n; s->lipz = cp->where.t[2]; s->lipvy = cp->linearVelocity[1] / 4096;
        if (c796d_log()) fprintf(stdout, "driver.chicago: U2 C796D f%u lip: ship %d (%d out) vz %d vy %d bob phase %u\n", (unsigned)fc, (int)s_u2.boat_z,
                                 (int)(s_u2.boat_z - 387424), (int)(cp->linearVelocity[2] / 4096), (int)(cp->linearVelocity[1] / 4096), (unsigned)(fc & 255u));
    }
    if (s->lipf >= 0 && cp->where.t[1] > s->peak) s->peak = cp->where.t[1];
    int wheels = 0; for (int i = 0; i < 4; i++) wheels += cp->wheel[i].susCompression != 0;
    if (c796d_log())
        fprintf(stdout, "driver.chicago: U2 C796D f%u n%d ship %d dist %d pos (%d %d %d) v (%d %d %d) spd %d gear %d wheels %d on %d pad %04x d1y %d\n",
                (unsigned)fc, (int)s->n, (int)s_u2.boat_z, (int)d2, (int)cp->where.t[0], (int)cp->where.t[1], (int)cp->where.t[2],
                (int)(cp->linearVelocity[0] / 4096), (int)(cp->linearVelocity[1] / 4096), (int)(cp->linearVelocity[2] / 4096), (int)cp->speed,
                (int)cp->gear, wheels, on, (unsigned)(pad & 0xFFFFu), (int)((((int64_t)cp->where.t[1] * s_d2sf_scale) >> 16) + s->k));
    if (on) { s->left = 0; s->ground = 0; c796d_write(); return; }
    s->left++;
    s->ground = wheels >= 3 ? s->ground + 1 : 0;
    c796d_write();
    if (!wheels) s->air = 1;
    else if (s->air && !s->landz) s->landz = cp->where.t[2];  /* first touch-down after the flight */
    if ((s->ground >= 6 && wheels == 4 && cp->linearVelocity[1] < 3 * 4096 && cp->linearVelocity[1] > -3 * 4096) || s->ground >= 20)
        c796d_release("landed", 1);                            /* settled on its wheels: Driver 1 takes the same state */
    else if (cp->where.t[1] < -120) { if (!s->landz) s->landz = cp->where.t[2]; c796d_release("into the sea", 1); }
    else if (s->left >= 300) c796d_release("timeout", 1);
}
/* c129_post_physics_entry, first: after Driver 1's GlobalTimeStep, before C718 / C236 / the ship carry (u2_post_physics) */
static void c796d_post(void) {
    if (!c796d_on()) return;
    if (s_c796d_after > 0 && !s_c796d.active && c796d_log()) {
        s_c796d_after--;
        fprintf(stdout, "driver.chicago: U2 C796D f%u after: D1 (%d %d %d) v (%d %d %d)\n", (unsigned)psx_mod_read_word(U2_FRAME),
                (int)psx_mod_read_word(U2_CAR0 + 0x18u), (int)psx_mod_read_word(U2_CAR0 + 0x1Cu), (int)psx_mod_read_word(U2_CAR0 + 0x20u),
                (int)psx_mod_read_word(U2_CAR0 + 0x40u) / 4096, (int)psx_mod_read_word(U2_CAR0 + 0x44u) / 4096, (int)psx_mod_read_word(U2_CAR0 + 0x48u) / 4096);
    }
    if (!u2_on() || !s_u2_run || !s_u2_guest || !psx_mod_game_started()) { if (s_c796d.active) c796d_release("no mission", 0); return; }
    u2_state_load();
    uint32_t fc = psx_mod_read_word(U2_FRAME);
    int ok = s_u2.magic == U2_MAGIC && s_u2.mission == 35 && u2e2_city() == 3 && s_u2.boat_on && !s_u2.over && !chi_c204_u2_foot()
             && s_u2.kp_state != 2;
    if (s_c796d.active) {
        if (!ok) { c796d_release("mission / foot / cutscene", 0); return; }
        if (fc != s_c796d.fc + 1u) { c796d_release("frame jump", 0); return; }
        int32_t x = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), z = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
        if (x - s_c796d.lx > 3000 || s_c796d.lx - x > 3000 || z - s_c796d.lz > 3000 || s_c796d.lz - z > 3000) { c796d_release("moved", 0); return; }   /* a teleport; smaller = Driver 1's own wall push (quay edge, on11 ~570): the sim's collision rules */
    }
    if (!ok) return;
    int32_t z0b = s_u2.boat_z, sp = 0;
    if (s_u2e2_pend && s_u2.boat_z == s_u2e2_pend_z1) { z0b = s_u2e2_pend_z0; sp = s_u2.boat_z - z0b; }
    if (s_c796d.active) { c796d_step(fc, z0b, sp); return; }
    /* the start test (Driver 2's OnBoat against the ship before its step, as u2e2_carry; in its mask since the last frame) */
    if (!(s_u2.boat_mask & 1)) return;
    uint32_t a = U2_CAR0;
    int32_t x = (int32_t)psx_mod_read_word(a + 0x18u), z = (int32_t)psx_mod_read_word(a + 0x20u), dist;
    if (!x && !z) return;
    s_u2.boat_z = z0b;
    int on = u2e2_onboat(3, u2_to_d2(x, 0), u2_to_d2(z, 1), &dist);
    s_u2.boat_z = z0b + sp;
    if (!on) return;
    for (uint32_t i = 0; i < 4u; i++) if (!psx_mod_read_byte(a + 0x78u + 4u * i)) return;   /* all four wheels down */
    u2_chase_assets(s_u2.mission);                            /* the sim world (d2sf, u2_world, LCF; loaded once per city) */
    if (!s_u2w_ok) return;
    c796d_enter(fc, sp);
}
