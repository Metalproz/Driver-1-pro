/* C268 #89 (Infrastructure #89, 10.11.): Driver 2's mission events in Havana, Las Vegas and Rio (#included by u2_plugin.c
 * after u2_trucks.c; uses s_u2, u2_log, u2_to_d1 / u2_to_d2, d2sf_rsin, c240_atan, MODEL_TABLE_ADDR).
 * CHI_U2_EVENTS2 (runtime, inside CHI_U2; default ON since #89's tests, =0 off): nothing here runs outside a Driver 2 mission in these cities.
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C/event.c):
 *  - SetUpEvents: the FixedEvent doors (havanaFixed / vegasDoor / rioDoor: position, flags 0x40 | axis (0x30: 0 = X,
 *    0x10 = Y, 0x20 = Z), initialRotation = open, finalRotation = closed, min / max speed) via InitDoor (rotation = final,
 *    flags |= 0x200 = an EventCop object = collides); Havana's ferry / Rio's boat (EVENT 0: HavanaFerryData / RioFerryData,
 *    flags 0x8853, timer -1 = idle); M40 = Lenny's helicopter (flags 0xC0 | 0x100, node = MissionTargets + 4 = the file
 *    MISSIONS/PATH40.0 that mission.c LoadMission loads there; rotation -1, timer 0, y -1000); M30 / M35: three DETONATOR
 *    events (firstMissionEvent).
 *  - TriggerEvent(i): Havana 0 = event->timer 1 (ferry 1 leaves), 1 = the ferry moves to HavanaFerryData ferry 2 (130740 ->
 *    135960, speed 25) and leaves, 2 = TriggerDoor(havanaFixed[0]); Vegas 1..3 / Rio 1..3 = a detonator appears
 *    (detonator.count++), Vegas 4..7 = TriggerDoor(vegasDoor[i - 4]); Rio 0 = the boat leaves, 5 / 6 = TriggerDoor(rioDoor[i - 5]),
 *    7 = stage 0: returns the helicopter's position (the event target's 'lose him' check), later stages: the helicopter
 *    crashed at (-241619, -17, -212638), timer -2, CHOPPERDAM. stage[i]++ (i < 10).
 *  - TriggerDoor: stage 0 = open (active 2; a non-Y door stops colliding: flags &= ~0x200), else close (active 1, flags |=
 *    0x200, stage = -1).
 *  - StepEvents (before HandleMission each frame): the door rotation (sine-eased between min and max speed),
 *    StepFromToEvent (ferry / boat: data[0] per frame, eased within 2048 of either end, timer -1 at the end),
 *    StepHelicopter (Catmull-Rom over the path's x / z pairs, timer += 400 per frame as a short: a new segment when it
 *    wraps; heading turns toward the velocity).
 * Ours: the state lives in U2State (guest memory: rewind / replays / save states restore it), stepped at GlobalTimeStep's
 * entry before the mission frame. Doors are the closed stand-ins in our cells (level-100 objects, each = its event's
 * position and finalRotation): drawn turned by C240's stand-in transform (c240_xform -> u2e2_xform, the C235 draw hooks) and
 * made non-colliding (model shape flag 0x10, as C235's GATEs) while not closed. Deviation: Driver 2 keeps an opened Y-axis
 * door (Vegas DOOR, Rio DOOR2) colliding in its turned pose; ours does not collide while open.
 * M8: integer state + 3 small steppers (guest code); the draw transform is C235's host hook (host-only, as C235 / C240). */
static int u2e2_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_U2_EVENTS2"); v = !(e && *e == '0'); }   /* default ON inside CHI_U2 since #89's tests (10.11.); =0 off */
    return v;
}
static int u2e2_city(void) {                       /* 1 / 2 / 3 while a mission runs there, else 0 */
    if (!u2e2_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return 0;
    int c = u2_hdr(&s_u2)[H_CITY];
    return c >= 1 && c <= 3 ? c : 0;
}
typedef struct { int city, ev, slot; int32_t x, y, z; int flags, init, fin, vmin, vmax; uint32_t model; } U2Door;
static const U2Door u2e2_doors[] = {               /* event.c tables (D2); model = the stand-in's model (converter keeps D2 ids) */
    { 1, 2, 0, -183296, -273, -41720, 0x40, 800, 0, 25, 50, 1485u },        /* havanaFixed[0] DOOR */
    { 2, 4, 0, -11851, 0, 844163, 0x50, 1700, 3072, 25, 50, 929u },         /* vegasDoor[0] DOOR */
    { 2, 5, 1, -106242, -239, -216960, 0x60, 800, 0, 25, 50, 883u },        /* vegasDoor[1] DOOR01 */
    { 2, 6, 2, 63058, -231, 501184, 0x60, 3200, 4096, 25, 50, 881u },       /* vegasDoor[2] DOOR02 */
    { 2, 7, 3, -159356, -176, 647024, 0x40, 3200, 4096, 25, 50, 902u },     /* vegasDoor[3] DOOR03 */
    { 3, 5, 0, -123328, -177, -254720, 0x60, 3200, 4096, 25, 50, 1243u },   /* rioDoor[0] DOOR1 */
    { 3, 6, 1, -125248, -17, -256208, 0x50, 1600, 0, 25, 50, 1231u },       /* rioDoor[1] DOOR2 */
};
#define U2E2_NDOORS ((int)(sizeof u2e2_doors / sizeof u2e2_doors[0]))
static int k_door_ix(const U2Door* d) { return (int)(d - u2e2_doors); }
static int32_t c_boat_start_z(void);
static int32_t u2e2_iabs(int32_t v) { return v < 0 ? -v : v; }
static int32_t u2e2_rd(uint32_t a);
static void c789_deck_frame(void);                 /* C789 (#307, u2_c789.c): ferry 1's deck / ramps sail with it (CHI_C789) */
static int c789_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]);
static int c796d_owns(int* on);                    /* C796 (a) (#318, u2_c796d.c): car 0 stepped by Driver 2's physics (CHI_C796_D2PHYS) */
/* the door slots start closed (InitDoor): rot = final, flags 0x200; called when a mission's state is new (rot 0 + flags 0) */
static void u2e2_init_doors(void) {
    int c = u2e2_city();
    for (int k = 0; k < U2E2_NDOORS; k++) {
        const U2Door* d = &u2e2_doors[k];
        if (d->city != c || (s_u2.dr_flags[d->slot] & 0x10000)) continue;
        s_u2.dr_rot[d->slot] = d->fin; s_u2.dr_active[d->slot] = 0; s_u2.dr_flags[d->slot] = 0x10000 | 0x200;
    }
}
static void u2e2_trigger_door(const U2Door* d, int i) {   /* event.c TriggerDoor */
    int s = d->slot;
    {   static int nd = -1; if (nd < 0) { const char* e = getenv("CHI_U2E2_NODOORS"); nd = e && *e == '1'; }   /* test aid: doors stay */
        if (nd) { if (u2_log()) fprintf(stdout, "driver.chicago: U2E2 f%d TriggerEvent %d: door kept shut (test aid)\n", (int)s_u2.frame, i); return; } }
    if (s_u2.ev_stage[i] == 0) {
        if ((d->flags & 0x30) != 0x10) s_u2.dr_flags[s] &= ~0x200;
        s_u2.dr_active[s] = 2;
    } else {
        s_u2.dr_active[s] = 1;
        s_u2.dr_flags[s] |= 0x200;
        s_u2.ev_stage[i] = -1;
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2E2 f%d TriggerEvent %d: door %d (model %u) %s\n", (int)s_u2.frame, i, k_door_ix(d),
                          (unsigned)d->model, s_u2.dr_active[s] == 2 ? "opens" : "closes");
}
static void u2e2_step_doors(void) {                /* StepEvents' door branch (flags & 0xcc0 == 0x40) */
    int c = u2e2_city();
    for (int k = 0; k < U2E2_NDOORS; k++) {
        const U2Door* d = &u2e2_doors[k];
        int s = d->slot;
        if (d->city != c || !s_u2.dr_active[s]) continue;
        int32_t rot = s_u2.dr_rot[s];
        int32_t target = s_u2.dr_active[s] == 1 ? d->fin : d->init;
        int32_t ang = u2e2_iabs(rot - d->init) * 2048 / u2e2_iabs(d->fin - d->init);
        int32_t sign = (target - rot) >> 31;
        rot += ((d->vmin + ((d2sf_rsin(ang) * (d->vmax - d->vmin)) >> 12)) ^ sign) - sign;
        if ((((target - rot) ^ sign) - sign) < 0) { rot = target; s_u2.dr_active[s] = 0; }
        s_u2.dr_rot[s] = (int32_t)(int16_t)rot;
    }
}

/* ---- ferry / boat: event.c StepFromToEvent over HavanaFerryData / RioFerryData (z axis: flags 0x8000) ---- */
static const int32_t u2e2_havana_ferry[12] = { 40, 0, 64, 425555, -452, 20000, 25, 0, 64, 315750, 130740, 135960 };
static const int32_t u2e2_rio_ferry[6] = { 6, 0, 0, 200384, 387424, 410000 };
static const int32_t* u2e2_boat_data(int* node) {  /* data (speed at [0]) and the index of node[0] (from) */
    int c = u2e2_city();
    if (c == 1) { if (s_u2.boat_set == 1) { *node = 10; return u2e2_havana_ferry + 6; } *node = 4; return u2e2_havana_ferry; }
    if (c == 3) { *node = 4; return u2e2_rio_ferry; }
    return NULL;
}
static void u2e2_boat_init(void) {                 /* SetUpEvents: the event at its first node, timer -1 */
    int c = u2e2_city();
    if (s_u2.boat_on || (c != 1 && c != 3)) return;
    const int32_t* base = c == 1 ? u2e2_havana_ferry : u2e2_rio_ferry;
    s_u2.boat_on = 1; s_u2.boat_x = base[3]; s_u2.boat_z = base[4]; s_u2.boat_timer = -1; s_u2.boat_set = 0;
    s_u2.boat_moved = 0; s_u2.boat_off_z = 0;
}
static void u2e2_step_boat(void) {
    int n;
    const int32_t* data = u2e2_boat_data(&n);
    if (!data || !s_u2.boat_on) return;
    const int32_t* tab = u2e2_city() == 1 ? u2e2_havana_ferry : u2e2_rio_ferry;
    const int32_t* node = tab + n;
    if (s_u2.boat_timer > 0) { s_u2.boat_timer--; return; }
    if (s_u2.boat_timer != 0) return;
    int32_t cur = s_u2.boat_z, to = node[1];
    int32_t d = cur - node[0], d2 = to - cur;
    int32_t md = u2e2_iabs(d2) < u2e2_iabs(d) ? u2e2_iabs(d2) : u2e2_iabs(d);
    int32_t df = (to - node[0]) >> 31;
    if (md > 2048) md = data[0] ^ df;
    else md = (((data[0] - 1) * d2sf_rsin(md >> 1)) / 4096 + 1) ^ df;
    cur += md - df;
    if ((d2 ^ (to - cur)) < 0) { cur = to; s_u2.boat_timer = -1; }
    s_u2.boat_moved += cur - s_u2.boat_z;
    s_u2.boat_z = cur;
    s_u2.boat_off_z = (c_boat_start_z()) - cur;    /* BoatOffset: data[4] - position.vz */
}
static int32_t c_boat_start_z(void) { int n; const int32_t* d = u2e2_boat_data(&n); return d ? d[4] : 0; }

/* ---- Rio M40: Lenny's helicopter (StepHelicopter's flight; MISSIONS/PATH40.0 from the package) ---- */
static int32_t s_u2e2_path[160]; static int s_u2e2_path_state;   /* 0 not read, 1 ok, -1 none */
static void u2e2_path_load(void) {
    if (s_u2e2_path_state) return;
    s_u2e2_path_state = -1;
    FILE* f = fopen(ASSET_ROOT "u2_path40.bin", "rb");
    if (!f) { fprintf(stdout, "driver.chicago: U2E2 no u2_path40.bin (helicopter path): M40's helicopter not flown\n"); return; }
    uint8_t b[640];
    size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n != sizeof b) return;
    for (int k = 0; k < 160; k++) s_u2e2_path[k] = (int32_t)le32(b + 4 * k);
    s_u2e2_path_state = 1;
}
static int32_t u2e2_fixedh(int32_t a) { return (a + 2048) >> 12; }
/* C517 (Infrastructure #175, user probe 54: 'last mission (Lenny caught): the helicopter must tilt and its rotor blades animate';
 * CHI_C517=1, runtime, default OFF): event.c StepHelicopter's HelicopterData pitch / roll (a second-order swing toward
 * -RSIN(forward speed) >> 3 / RSIN(side speed) >> 3, rate +-5 per frame) and the rotor spin (rotorrot += rotorvel, rotorvel
 * += +-1, reversing at |256|); DrawEvents draws the clean model with RotMatrixZ(roll), X(pitch), Y(rotation) = here the C240
 * record's x / z angles (+0x20 / +0x24: Driver 1's event matrix FUN_8004E948 = Ry Rz Rx, Driver 2's = Ry Rx Rz: equal to
 * first order, the rotor uses Driver 1's order so it sits on the drawn body); DrawRotor's two quads with Driver 2's vertex /
 * UV order. Drawing-only state (host statics, not in U2State: a rewind restarts the swing from 0). */
static int c517_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C517"); v = e && *e == '1'; } return v; }
static int32_t s517_pitch, s517_dp, s517_roll, s517_dr, s517_rrot, s517_rvel = 1, s517_rdir = 1;
static void u2e2_heli_init(void) {                 /* SetUpEvents, gCurrentMissionNumber 40 */
    if (s_u2.heli_on || s_u2.mission != 40 || u2e2_city() != 3) return;
    u2e2_path_load();
    if (s_u2e2_path_state != 1) return;
    s_u2.heli_on = 1; s_u2.heli_y = -1000; s_u2.heli_rot = -1; s_u2.heli_timer = 0; s_u2.heli_node = 0;
    s_u2.heli_x = s_u2e2_path[0]; s_u2.heli_z = s_u2e2_path[1]; s_u2.heli_lx = s_u2.heli_x; s_u2.heli_lz = s_u2.heli_z;
    s_u2.heli_dead = 0;
    s517_pitch = s517_dp = s517_roll = s517_dr = 0;
    s517_rrot = (int32_t)((psx_mod_read_word(0x800970D8u) * 2654435761u) >> 24); s517_rvel = 1; s517_rdir = 1;   /* D2: Random2(0) & 0xff (any start) */
}
static void u2e2_step_heli(void) {
    if (!s_u2.heli_on || s_u2.heli_timer < 0 || s_u2e2_path_state != 1) return;
    int nb = s_u2.heli_node;
    if (nb < 0 || nb + 10 > 160) return;
    const int32_t* node = s_u2e2_path + nb;
    int32_t t = (int32_t)(int16_t)s_u2.heli_timer >> 3;
    int32_t tt1 = u2e2_fixedh(t * t), tt2 = u2e2_fixedh(tt1 * t);
    int32_t b = (tt2 * 3 - tt1 * 5) / 2 + 4096, c = tt1 * 2 + (t - tt2 * 3) / 2, dd = (tt2 - tt1) / 2;
    s_u2.heli_x = node[0] + u2e2_fixedh((node[2] - node[0]) * b + (node[4] - node[0]) * c + (node[6] - node[0]) * dd);
    s_u2.heli_z = node[1] + u2e2_fixedh((node[3] - node[1]) * b + (node[5] - node[1]) * c + (node[7] - node[1]) * dd);
    int32_t tm = (int32_t)(int16_t)(s_u2.heli_timer + 400);           /* EVENT.timer is a short */
    if (tm < 0) {
        if (node[9] == (node[8] == 0)) tm = -1;
        else { tm = 0; s_u2.heli_node += 2; }
    }
    s_u2.heli_timer = tm;
    int32_t vx, vz;
    if (s_u2.heli_rot == -1) { vx = (node[4] - node[0]) / 2; vz = (node[5] - node[1]) / 2; s_u2.heli_rot = c240_atan(vx, vz);
                               s517_pitch = s517_roll = s517_dp = s517_dr = 0; }
    else { vx = s_u2.heli_x - s_u2.heli_lx; vz = s_u2.heli_z - s_u2.heli_lz; }
    if (c517_on()) {                               /* C517: StepHelicopter's pitch / roll (literal port) */
        int32_t ro = s_u2.heli_rot;
        int32_t fz = vz * d2sf_rcos(ro) + vx * d2sf_rsin(ro), fx = vx * d2sf_rcos(ro) - vz * d2sf_rsin(ro);
        int32_t p = s517_pitch, r = s517_roll, d;
        if (u2e2_iabs(fz) <= 900000) p = -s517_pitch - (d2sf_rsin((fz * 1024) / 900000) >> 3);
        else if (fz < 1) p = 512 - p;
        else p = -512 - p;
        if (u2e2_iabs(fx) <= 150000) r = (d2sf_rsin((fx * 1024) / 150000) >> 3) - r;
        else if (fx < 1) r = -512 - r;
        else r = 512 - r;
        d = p - s517_dp; if (u2e2_iabs(d) < 5) s517_dp = p; else s517_dp += d < 0 ? -5 : 5;
        d = r - s517_dr; if (u2e2_iabs(d) < 5) s517_dr = r; else s517_dr += d < 0 ? -5 : 5;
        s517_pitch = ((s517_pitch + s517_dp + 2048) & 4095) - 2048;   /* DIFF_ANGLES(-dp, pitch) */
        s517_roll = ((s517_roll + s517_dr + 2048) & 4095) - 2048;
        if (!s_u2.heli_dead) {                     /* the rotor spin (StepHelicopter's tail, not for the dead model) */
            s517_rrot = (int16_t)(s517_rrot + s517_rvel);
            s517_rvel += s517_rdir;
            if (u2e2_iabs(s517_rvel) > 256) s517_rdir = -s517_rdir;
        }
    }
    int32_t r = ((c240_atan(vx, vz) - s_u2.heli_rot + 2048) & 4095) - 2048, dir;   /* DIFF_ANGLES(rotation, ratan2) */
    if (u2e2_iabs(r) > 512) dir = r > 0 ? 1024 : -1024;
    else dir = d2sf_rsin(r * 2) >> 2;
    s_u2.heli_rot = (s_u2.heli_rot + u2e2_fixedh(u2e2_fixedh(dir * dir) * dir)) & 4095;
    if (s_u2.heli_y > -1000) s_u2.heli_y -= 10;                      /* (the sea dip near -23 surfaces: drawing only) */
    s_u2.heli_lx = s_u2.heli_x; s_u2.heli_lz = s_u2.heli_z;
}

/* ---- the ferry / boat as a platform (event.c EventSurface + StepEvents' carsOnBoat + DrawEvents' boat) ---- */
int chi_c204_u2_carry(int32_t dx, int32_t dz, int32_t* x, int32_t* z);   /* chicago/c204/c204_plugin.c */
/* StepEvents (flags 0x800) bob; #89 r3: + the detonation rock (Rio, detonator.timer 1..159: data[1] -= RSIN(t 64) t^2 >> 18,
 * data[2] -= RSIN(t 64) t^2 >> 16); timer = 200 - det_t (the 3-detonator sequence) */
static int32_t u2e2_det_timer(void) {
    if (u2e2_city() != 3 || !s_u2.det_t || s_u2.det_n < 3) return 0;
    int32_t t = 200 - s_u2.det_t;
    return t > 0 && t < 160 ? t : 0;
}
static int32_t u2e2_bob_pitch(int32_t cam) {                                                    /* data[1] */
    int32_t t = u2e2_det_timer();
    return (d2sf_rsin(cam * 32) >> 9) - (t ? (d2sf_rsin(t * 64) * t * t) >> 18 : 0);
}
static int32_t u2e2_bob_lift(int32_t cam) {                                                     /* data[2] */
    int32_t t = u2e2_det_timer();
    return ((d2sf_rcos(cam * 16) + 4096) >> 7) - (t ? (d2sf_rsin(t * 64) * t * t) >> 16 : 0);
}
static int u2e2_onboat(int c, int32_t x2, int32_t z2, int32_t* dist) {   /* event.c OnBoat (D2 units) */
    int32_t hw = c == 1 ? 853 : 1600, hl = c == 1 ? 2431 : 5376;
    if (s_u2.boat_x - hw < x2 && s_u2.boat_x + hw > x2) {
        *dist = z2 - s_u2.boat_z;
        if (*dist > -hl && *dist < hl) return 1;
    }
    return 0;
}
/* event.c EventSurface, GameLevel 1 / 3, the boat event (surface 16 + 0 in Driver 2's planes along the ferry / boat routes):
 * off the boat = the sea plane; on it a plane through the deck: height 200 (Havana) / 256 (Rio) - lift - position.vy +
 * tan(pitch) x dist; Rio's stern ramp (offset > 0) tilts by 160 - pitch up to its end. Written in d2sf_height's tilted form
 * (as C235's leaves) so the hook's slope is the deck's. Returns the plane (pl unchanged when not ours). */
static int32_t s_u2e2_zb[3];
static int s_u2e2_pdbg[3];
static uint8_t s_u2e2_ring[16][12]; static unsigned s_u2e2_rk;   /* the answered boat planes (a ring: a query's plane stays valid) */
static const uint8_t* u2e2_plane(const uint8_t* pl, int32_t x2, int32_t z2, int32_t vy2) {
    (void)vy2;
    int c = u2e2_city();
    if (!pl || (c != 1 && c != 3) || !s_u2.boat_on) return pl;
    int s = le16(pl);
    int32_t dist;
    if (s < 16 || s >= 32 || (s & 0xFFEF) != 0) {                   /* only event 0 (the boat); Havana's lift: as before */
        if (u2e2_onboat(c, x2, z2, &dist)) s_u2e2_pdbg[0]++;        /* (test log: over the boat, no event surface) */
        return pl;
    }
    if (!u2e2_onboat(c, x2, z2, &dist)) { s_u2e2_pdbg[1]++; return c236_sea; }
    s_u2e2_pdbg[2]++;
    int32_t cam = (int32_t)psx_mod_read_word(0x800970D8u);
    int32_t p = u2e2_bob_pitch(cam), lift = u2e2_bob_lift(cam);
    int32_t height = c == 3 ? 256 : 200, vy = c == 3 ? 256 : 111;
    int32_t sn = d2sf_rsin(p), cs = d2sf_rcos(p);
    int32_t h, b, cc;
    int32_t off = dist * -4096 + cs * -3328;
    if (c == 3 && off > 0) {
        int32_t d = 160 - p, cs2 = d2sf_rcos(d), sn2 = d2sf_rsin(d);
        if (off > cs2 * 2048) return c236_sea;
        h = height - ((((sn * 3328) + 2048) >> 12) + lift + vy) + ((off + 2048) >> 12) * sn2 / cs2;
        b = cs2 * 4; cc = sn2 * 4;                               /* height falls with dist: -(cc lz) / b */
    } else {
        h = height + sn * dist / cs - lift - vy;
        b = cs * 4; cc = -sn * 4;                                /* height rises with dist */
    }
    uint8_t* o = s_u2e2_ring[s_u2e2_rk++ & 15u];       /* C796 (#307): file scope (c796_boat_plane) */
    /* #89 r4: D2's own form - the deck height direct (d ^ 0x40000000, sdHeightOnPlane returns it as is). Round 1-3 wrote a
     * tilted plane in local coordinates ((z - 512) & 0xFFFF) + 512: at a 65536 wrap (Rio's boat crosses z 393728) the
     * hook's +32 finite difference jumped by tan(pitch) x 65536 (~1000): the cars bounced */
    int32_t d = h ^ 0x40000000;
    o[0] = (uint8_t)s; o[1] = 0; o[2] = 0; o[3] = 0;
    o[4] = (uint8_t)b; o[5] = (uint8_t)(b >> 8); o[6] = (uint8_t)cc; o[7] = (uint8_t)(cc >> 8);
    o[8] = (uint8_t)d; o[9] = (uint8_t)(d >> 8); o[10] = (uint8_t)(d >> 16); o[11] = (uint8_t)(d >> 24);
    return o;
}
/* StepEvents (flags 0x40): every car whose x / z is on the boat (OnBoat) and Tanner on foot move with the boat's step.
 * Ours: the step in Driver 1 units (the boat's D1 position before / after: no rounding drift); car records +0x20 / +0x2C
 * (z, z << 4) / +0xD0. Not ported: the velocity hand-over when a car drives on / off (vel -= / += speed x 4096; the boat
 * makes 6 (Rio) / 25 / 40 (Havana) D2 units a frame) */
static void u2e2_carry(int32_t z2_before) {
    int c = u2e2_city();
    if ((c != 1 && c != 3) || !s_u2.boat_on) return;
    int32_t dz = u2_to_d1(s_u2.boat_z, 1) - u2_to_d1(z2_before, 1);
    int32_t bz = s_u2.boat_z; s_u2.boat_z = z2_before;           /* OnBoat against the position before the step */
    int n = 0, tanner = 0, foot = chi_c204_u2_foot();
    int32_t last = s_u2.boat_mask, now = 0;
    for (int k = 0; k <= U2_NTRAFFIC && k < 31; k++) {
        uint32_t a = U2_CAR(k);
        int32_t x = (int32_t)psx_mod_read_word(a + 0x18u), z = (int32_t)psx_mod_read_word(a + 0x20u), dist;
        int32_t bit = 1 << k;
        {   int on0; if (k == 0 && c796d_owns(&on0)) { if (on0) now |= bit; continue; } }   /* C796 (a) (#318): its carry is inside the sim step */
        int on = (x || z) && !(k == 0 && foot) && u2e2_onboat(c, u2_to_d2(x, 0), u2_to_d2(z, 1), &dist);
        if (on) {
            now |= bit;
            /* #89 r4: Driver 1's GlobalTimeStep holds a car at rest (+0x108 = 0 and |v| < 1000: velocity zeroed, not moved):
             * it stayed behind while the deck moved under it, then fell when it woke. A moving boat keeps its cars awake */
            if (dz && !psx_mod_read_word(a + 0x108u)) psx_mod_write_word(a + 0x108u, 1u);   /* awake (GlobalTimeStep's rest flag) */
            if (k == 0 && dz) s_u2e2_zb[0] = u2e2_rd(a + 0x20u), s_u2e2_zb[1] = u2e2_rd(a + 0x2Cu), s_u2e2_zb[2] = u2e2_rd(a + 0xD0u);
            if (dz) {
                psx_mod_write_word(a + 0x20u, (uint32_t)(z + dz));
                psx_mod_write_word(a + 0x2Cu, psx_mod_read_word(a + 0x2Cu) + (uint32_t)(dz * 16));
                psx_mod_write_word(a + 0xD0u, psx_mod_read_word(a + 0xD0u) + (uint32_t)dz);
            }
            /* #89 r2: boarding a moving boat: the car's own velocity becomes relative to it (vel -= speed x 4096) */
            if (!(last & bit) && dz) psx_mod_write_word(a + 0x48u, psx_mod_read_word(a + 0x48u) - (uint32_t)(dz * 4096));
            n++;
        } else if ((last & bit) && dz && (x || z)) {
            psx_mod_write_word(a + 0x48u, psx_mod_read_word(a + 0x48u) + (uint32_t)(dz * 4096));   /* leaving: += speed x 4096 */
        }
    }
    s_u2.boat_mask = now;
    {   static int tr = -1; if (tr < 0) { const char* e = getenv("CHI_U2E2_TRACE"); tr = e && *e == '1'; }   /* test aid: deck trace */
        if (tr) {
            uint32_t a = U2_CAR(0);
            int32_t x = u2e2_rd(a + 0x18u), y = u2e2_rd(a + 0x1Cu), z = u2e2_rd(a + 0x20u), dist = 0;
            int on = u2e2_onboat(c, u2_to_d2(x, 0), u2_to_d2(z, 1), &dist);
            fprintf(stdout, "driver.chicago: U2E2T f%d car y %d vy %d vz %d dist %d on %d step %d boat %d | z %d before %d %d %d after %d %d\n",
                    (int)s_u2.frame, (int)y, (int)u2e2_rd(a + 0x44u), (int)u2e2_rd(a + 0x48u), (int)dist, on, (int)dz, (int)s_u2.boat_z, (int)z,
                    (int)s_u2e2_zb[0], (int)s_u2e2_zb[1], (int)s_u2e2_zb[2], (int)u2e2_rd(a + 0x2Cu), (int)u2e2_rd(a + 0xD0u));
        }
    }
    int32_t tx, tz, dist;
    if (dz && foot && chi_c204_u2_carry(0, 0, &tx, &tz) && u2e2_onboat(c, u2_to_d2(tx, 0), u2_to_d2(tz, 1), &dist)) {
        chi_c204_u2_carry(0, dz, &tx, &tz); tanner = 1;
    }
    s_u2.boat_z = bz;
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_U2E2_LOG"); lg = e && *e == '1'; }
    if (lg && dz && (s_u2.frame % 30) == 0)
        fprintf(stdout, "driver.chicago: U2E2 f%d boat step %d D1: %d car(s)%s on board\n", (int)s_u2.frame, (int)dz, n, tanner ? " + Tanner" : "");
}
/* Drawing (DrawEvents' boat), round 2: the boat's stand-in in our cells (a level-100 / sub-list object: Havana FERRY,
 * Rio BOAT01) IS the boat: its Driver 1 cell object (16 bytes at 0x80097108 + 16 o: x, y, z, yang | model << 16) is set to
 * the event's position every frame and its cell-list entry (0x800970D4 + 4 e: object, next) is relinked into the list of
 * the cell under the boat (heads 0x800970E0[q N N + cx + cz N], cell = (x + 0x80097398) / 3000, region slot q by parity,
 * RoadMapRegions 0x8009E734 = the loaded region; = CheckScenaryCollisions' walk), so Driver 1's own cell loop draws it
 * wherever it is (a moved object in its home cell vanished once that cell was behind the camera). The model is never moved
 * (#88's C277 lesson). The entry stays inside its home region's slot (an entry linked into another slot's list would dangle
 * when either region reloads): beyond the region edge it waits in the edge cell (drawn at its true position while that cell
 * is drawn). A region reload rebuilds the lists from the level (the entry is found again). Other listings of the object and
 * the other stand-ins of the model are hidden (drawn far below by the C235 hook); the C235 hook adds C240's bob. Guest data
 * writes only (PS1-native). Shape flag 0x10 (u2e2_boat_models): no collision, as Driver 2's boats. */
typedef struct { int ok; uint32_t e, o, next, mdl, nv; int32_t c, reg, q; int32_t hx, hz; } U2E2Rel;
static U2E2Rel s_u2e2_rel;
static int s_u2e2_dbg[2];
static int32_t u2e2_rd(uint32_t a) { return (int32_t)psx_mod_read_word(a); }
static int32_t u2e2_cell_of(int32_t x, int32_t z, int* q, int32_t* reg, int* loaded) {
    int32_t N = u2e2_rd(0x8009733Cu), W = u2e2_rd(0x80096A24u);
    if (N <= 0 || W <= 0) return -1;
    int32_t cx = (x + u2e2_rd(0x80097398u)) / 3000, cz = (z + u2e2_rd(0x80097368u)) / 3000;
    if (cx < 0 || cz < 0) return -1;
    int32_t rx = cx / N, rz = cz / N;
    *q = (int)((rx & 1) + (rz & 1) * 2);
    *reg = rx + rz * (W / N);
    *loaded = u2e2_rd(0x8009E734u + 4u * (uint32_t)*q) == *reg;
    return *q * N * N + (cx - rx * N) + (cz - rz * N) * N;
}
static int u2e2_list_has(int32_t c, uint32_t e) {
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u);
    uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
    for (int g = 0; k != 0xFFFFu && g < 0x400; g++) { if (k == e) return 1; k = psx_mod_read_half(lst + 4u * k + 2u); }
    return 0;
}
static void u2e2_unlink(int32_t c, uint32_t e) {
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u);
    uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c), prev = 0xFFFFu;
    for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
        uint32_t nx = psx_mod_read_half(lst + 4u * k + 2u);
        if (k == e) {
            if (prev == 0xFFFFu) psx_mod_write_half(heads + 2u * (uint32_t)c, (uint16_t)nx);
            else psx_mod_write_half(lst + 4u * prev + 2u, (uint16_t)nx);
            return;
        }
        prev = k; k = nx;
    }
}
static void u2e2_link(int32_t c, uint32_t e) {
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u);
    psx_mod_write_half(lst + 4u * e + 2u, psx_mod_read_half(heads + 2u * (uint32_t)c));
    psx_mod_write_half(heads + 2u * (uint32_t)c, (uint16_t)e);
}
/* find the stand-in of model id at home (D1): its object and every listing of it in the 3 x 3 cells around; keeps one */
static int u2e2_rel_find(uint32_t id, int32_t hx, int32_t hz) {
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
    int found = 0;
    for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++) {
        int q, ld; int32_t reg, c = u2e2_cell_of(hx + 3000 * dx, hz + 3000 * dz, &q, &reg, &ld);
        if (c < 0 || !ld) continue;
        uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
        for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
            uint32_t nx = psx_mod_read_half(lst + 4u * k + 2u), o = psx_mod_read_half(lst + 4u * k);
            uint32_t ob = objs + 16u * o;
            if ((psx_mod_read_word(ob + 12u) >> 16) == id && labs(u2e2_rd(ob) - hx) < 3000 && labs(u2e2_rd(ob + 8u) - hz) < 3000) {
                if (!found) { s_u2e2_rel.e = k; s_u2e2_rel.o = o; s_u2e2_rel.c = c; s_u2e2_rel.q = q; s_u2e2_rel.reg = reg; found = 1; }
                else if (o == s_u2e2_rel.o) u2e2_unlink(c, k);           /* a second listing of the same object */
            }
            k = nx;
        }
    }
    s_u2e2_rel.ok = found; s_u2e2_rel.hx = hx; s_u2e2_rel.hz = hz;
    return found;
}
static void u2e2_boat_relink(void) {
    int c = u2e2_city();
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_U2E2_LOG"); lg = e && *e == '1'; }
    if ((c != 1 && c != 3) || !s_u2.boat_on) { s_u2e2_rel.ok = 0; return; }
    uint32_t id = c == 1 ? 1476u : 1229u;
    int n;
    if (!u2e2_boat_data(&n)) return;
    const int32_t* tab = c == 1 ? u2e2_havana_ferry : u2e2_rio_ferry;
    int32_t hx = u2_to_d1(c == 1 && s_u2.boat_set == 1 ? tab[9] : tab[3], 0), hz = u2_to_d1(tab[n], 1);
    int32_t bx = u2_to_d1(s_u2.boat_x, 0), bz = u2_to_d1(s_u2.boat_z, 1);
    uint32_t objs = psx_mod_read_word(0x80097108u), lst = psx_mod_read_word(0x800970D4u), heads = psx_mod_read_word(0x800970E0u);
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * id);
    {   /* C616 (2): after a rewind the entry sits in the cell of the restored boat position, not in .c: linked a second time = the cell's
         * list ran in a circle and lost the rest of its objects. Found again at home / at the boat below */
        static uint32_t g616; if (c616_new(&g616, 2)) s_u2e2_rel.ok = 0;
    }
    if (s_u2e2_rel.ok) {
        int alive = psx_mod_read_half(lst + 4u * s_u2e2_rel.e) == s_u2e2_rel.o &&
                    (psx_mod_read_word(objs + 16u * s_u2e2_rel.o + 12u) >> 16) == id && s_u2e2_rel.hx == hx && s_u2e2_rel.hz == hz;
        if (!alive) {                                 /* its home region reloaded: the entry is another one now */
            if (s_u2e2_rel.c >= 0 && psx_mod_read_half(heads + 2u * (uint32_t)s_u2e2_rel.c) == s_u2e2_rel.e)
                psx_mod_write_half(heads + 2u * (uint32_t)s_u2e2_rel.c, (uint16_t)s_u2e2_rel.next);   /* the cell's own head back */
            s_u2e2_rel.ok = 0;
        } else if (s_u2e2_rel.c >= 0 && !u2e2_list_has(s_u2e2_rel.c, s_u2e2_rel.e)) s_u2e2_rel.c = -1;   /* that cell's region reloaded */
    }
    if (!s_u2e2_rel.ok) {
        if (bz == hz && bx == hx) return;                          /* idle at home: nothing to move */
        if (!u2e2_rel_find(id, hx, hz)) {
            if (!u2e2_rel_find(id, bx, bz)) {                    /* moved earlier in this level: its object is at the boat */
                if (lg && (s_u2.frame % 60) == 0) {
                    int q, ld; int32_t reg, cc = u2e2_cell_of(hx, hz, &q, &reg, &ld);
                    int pq, pl; int32_t preg, pc = u2e2_cell_of(u2e2_rd(U2_CAR(0) + 0x18u), u2e2_rd(U2_CAR(0) + 0x20u), &pq, &preg, &pl);
                    fprintf(stdout, "driver.chicago: U2E2 f%d boat stand-in not found: home %d %d cell %d region %d loaded %d (slot %d = %d); "
                            "player %d %d cell %d region %d loaded %d; N %d W %d slots %d %d %d %d\n",
                            (int)s_u2.frame, (int)hx, (int)hz, (int)cc, (int)reg, ld, q, (int)u2e2_rd(0x8009E734u + 4u * (uint32_t)q),
                            (int)u2e2_rd(U2_CAR(0) + 0x18u), (int)u2e2_rd(U2_CAR(0) + 0x20u), (int)pc, (int)preg, pl,
                            (int)u2e2_rd(0x8009733Cu), (int)u2e2_rd(0x80096A24u), (int)u2e2_rd(0x8009E734u),
                            (int)u2e2_rd(0x8009E738u), (int)u2e2_rd(0x8009E73Cu), (int)u2e2_rd(0x8009E740u));
                }
                return;
            }
            s_u2e2_rel.hx = hx; s_u2e2_rel.hz = hz;
        }
        s_u2e2_rel.mdl = mdl; s_u2e2_rel.nv = (mdl & 0x1FFFFFFFu) >= 0x10000u ? psx_mod_read_half(mdl + 0xCu) : 0;
        s_u2e2_rel.next = psx_mod_read_half(lst + 4u * s_u2e2_rel.e + 2u);
        if (lg) fprintf(stdout, "driver.chicago: U2E2 f%d boat stand-in: object %u entry %u cell %d (slot %d region %d) model %08x %u verts\n",
                        (int)s_u2.frame, (unsigned)s_u2e2_rel.o, (unsigned)s_u2e2_rel.e, (int)s_u2e2_rel.c, s_u2e2_rel.q, (int)s_u2e2_rel.reg,
                        (unsigned)mdl, (unsigned)s_u2e2_rel.nv);
    }
    /* the model must still be the one found at home (an area model of another area must never be drawn) */
    int model_ok = mdl == s_u2e2_rel.mdl && s_u2e2_rel.nv && psx_mod_read_half(mdl + 0xCu) == s_u2e2_rel.nv;
    int q, ld; int32_t reg, t = u2e2_cell_of(bx, bz, &q, &reg, &ld);
    if (!model_ok || t < 0 || !ld) t = -1;
    if (t != s_u2e2_rel.c) {
        if (s_u2e2_rel.c >= 0) u2e2_unlink(s_u2e2_rel.c, s_u2e2_rel.e);
        if (t >= 0) {
            s_u2e2_rel.next = psx_mod_read_half(heads + 2u * (uint32_t)t);
            u2e2_link(t, s_u2e2_rel.e);
        }
        s_u2e2_rel.c = t;
    }
    uint32_t ob = objs + 16u * s_u2e2_rel.o;
    psx_mod_write_word(ob, (uint32_t)bx);
    psx_mod_write_word(ob + 8u, (uint32_t)bz);
    if (lg && (s_u2.frame % 60) == 0) {
        fprintf(stdout, "driver.chicago: U2E2 f%d boat rel: cell %d (region %d loaded %d, model ok %d) obj %d %d %d draws %d hidden %d\n",
                (int)s_u2.frame, (int)s_u2e2_rel.c, (int)reg, ld, model_ok, (int)u2e2_rd(ob), (int)u2e2_rd(ob + 4u), (int)u2e2_rd(ob + 8u),
                s_u2e2_dbg[0], s_u2e2_dbg[1]);
        fprintf(stdout, "driver.chicago: U2E2 planes over the boat: no event surface %d, off %d, deck %d\n", s_u2e2_pdbg[0], s_u2e2_pdbg[1], s_u2e2_pdbg[2]);
        s_u2e2_dbg[0] = s_u2e2_dbg[1] = 0; s_u2e2_pdbg[0] = s_u2e2_pdbg[1] = s_u2e2_pdbg[2] = 0;
    }
}
/* #89 r4: the burnt boat (event.c DrawEvents: flags 0x20 -> SetupPlaneColours(0x80a0c) for the boat model only). Driver 1's
 * world_renderer (0x800307FC, entry-hooked per object: c235_draw_entry -> c240_xform -> here) shades every face with one of the
 * 8 facing colours in the scratchpad 0x1F800024..43 (FUN_8002D0F4, once per cell pass). For the boat they are scaled by D2's
 * ambient 0x080A0C / 0x80 per channel (R 12, G 10, B 8 of 128: a D1 facing colour = ambient x facing factor, as D2's planes),
 * and put back at the next draw entry (u2e2_colour_restore from c235_draw_entry, as C235's own put-back). CHI_U2_BURN=0: off.
 * PS1-native in form (8 scratchpad words around one model; M8: the same swap from a guest draw hook). */
static uint32_t s_u2e2_pc[8];
static int s_u2e2_pc_on;
static void u2e2_colour_restore(void) {
    if (!s_u2e2_pc_on) return;
    for (uint32_t k = 0; k < 8u; k++) psx_mod_write_word(0x1F800024u + 4u * k, s_u2e2_pc[k]);
    s_u2e2_pc_on = 0;
}
static void u2e2_burn_colours(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_U2_BURN"); on = !(e && *e == '0'); }
    if (!on || s_u2e2_pc_on) return;
    static const uint32_t amb[3] = { 12u, 10u, 8u };   /* byte 0 / 1 / 2 of the GPU colour word (D2's b / g / r names) */
    for (uint32_t k = 0; k < 8u; k++) {
        uint32_t v = psx_mod_read_word(0x1F800024u + 4u * k), n = v & 0xFF000000u;
        s_u2e2_pc[k] = v;
        for (uint32_t b = 0; b < 3u; b++) n |= ((((v >> (8u * b)) & 255u) * amb[b]) >> 7) << (8u * b);
        psx_mod_write_word(0x1F800024u + 4u * k, n);
    }
    s_u2e2_pc_on = 1;
}
static int u2e2_boat_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]) {
    int c = u2e2_city();
    if (!((c == 1 && model == 1476u) || (c == 3 && model == 1229u)) || !s_u2.boat_on) return 0;
    int n;
    if (!u2e2_boat_data(&n)) return 0;
    const int32_t* tab = c == 1 ? u2e2_havana_ferry : u2e2_rio_ferry;
    int32_t bx = u2_to_d1(s_u2.boat_x, 0), bz = u2_to_d1(s_u2.boat_z, 1);
    int32_t hx = u2_to_d1(c == 1 && s_u2.boat_set == 1 ? tab[9] : tab[3], 0), hz = u2_to_d1(tab[n], 1);
    double I[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    /* the boat = the stand-in at the event's position (moved: the relinked object; idle: the one at home) */
    int boat = (x == bx && z == bz) || (bx == hx && bz == hz && labs(x - hx) <= 3000 && labs(z - hz) <= 3000);
    s_u2e2_dbg[boat ? 0 : 1]++;
    if (!boat) { memcpy(T, I, sizeof I); np[0] = x; np[1] = y + 30000; np[2] = z; return 1; }   /* another: hidden */
    if (c == 3 && s_u2.boat_burnt) u2e2_burn_colours();
    int32_t cam = (int32_t)psx_mod_read_word(0x800970D8u);
    double sc = (double)s_d2sf_scale / 65536.0;
    double r = u2e2_bob_pitch(cam) * 6.283185307179586 / 4096.0, cc = cos(r), ss = sin(r);
    double R[3][3] = { { 1, 0, 0 }, { 0, cc, -ss }, { 0, ss, cc } };
    memcpy(T, R, sizeof R);
    np[0] = x; np[1] = y - (int32_t)lround(u2e2_bob_lift(cam) * sc); np[2] = z;
    return 1;
}
/* #89 r2: a model's collision off / back on = its collision block word +0x20 (CheckScenaryCollisions 0x8004AD94 and C204's
 * walk skip a model without one). NOT the shape flag 0x10: Driver 1's cell draw loop FUN_8002C8FC also skips 0x10 models
 * (round 1 used it: open doors and the moved boat were not drawn at all). The word is saved and put back; an area reload
 * rewrites the model (re-applied the next frame). Guest data only (PS1-native); the model is never moved (C277 lesson). */
typedef struct { uint32_t id, mdl, blk; } U2E2Coll;
static U2E2Coll s_u2e2_coll[8];
static void u2e2_nocoll(uint32_t id, int off) {
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * id), a = mdl & 0x1FFFFFFFu;
    if (a < 0x10000u || a >= 0x200000u || !c999_real(id, mdl)) return;
    U2E2Coll* sl = NULL;
    for (int k = 0; k < 8; k++) if (s_u2e2_coll[k].id == id) { sl = &s_u2e2_coll[k]; break; }
    if (!sl) for (int k = 0; k < 8; k++) if (!s_u2e2_coll[k].id) { sl = &s_u2e2_coll[k]; sl->id = id; sl->blk = 0; break; }
    if (!sl) return;
    uint32_t b = psx_mod_read_word(mdl + 0x20u);
    if (off) {
        if (b) { sl->mdl = mdl; sl->blk = b; psx_mod_write_word(mdl + 0x20u, 0u); }
    } else if (sl->blk && sl->mdl == mdl && !b) {
        psx_mod_write_word(mdl + 0x20u, sl->blk); sl->blk = 0;
    }
}
static void u2e2_boat_models(void) {                 /* the boat stand-in: drawn, no collision (Driver 2: no EventCop boat) */
    int c = u2e2_city();
    if ((c != 1 && c != 3) || !s_u2.boat_on) return;
    u2e2_nocoll(c == 1 ? 1476u : 1229u, 1);
    if (c == 3) u2e2_nocoll(1244u, 1);             /* #89 r3: the kept DETONATOR stand-ins (CHI_U2_KEEPDET) on the boat's deck */
}
/* a door's cell object (the stand-in) near its D1 position; cached per door slot, checked every frame */
static uint32_t s_u2e2_dobj[6]; static int s_u2e2_dyaw[6];
static uint32_t u2e2_find_obj(uint32_t id, int32_t x, int32_t z) {
    uint32_t heads = psx_mod_read_word(0x800970E0u), lst = psx_mod_read_word(0x800970D4u), objs = psx_mod_read_word(0x80097108u);
    for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++) {
        int q, ld; int32_t reg, c = u2e2_cell_of(x + 3000 * dx, z + 3000 * dz, &q, &reg, &ld);
        if (c < 0 || !ld) continue;
        uint32_t k = psx_mod_read_half(heads + 2u * (uint32_t)c);
        for (int g = 0; k != 0xFFFFu && g < 0x400; g++) {
            uint32_t ob = objs + 16u * psx_mod_read_half(lst + 4u * k);
            if ((psx_mod_read_word(ob + 12u) >> 16) == id && labs(u2e2_rd(ob) - x) < 1500 && labs(u2e2_rd(ob + 8u) - z) < 1500) return ob;
            k = psx_mod_read_half(lst + 4u * k + 2u);
        }
    }
    return 0;
}
/* ---- #89 r2: Las Vegas M22 'Beat the train' + the event models drawn as Driver 1 event records ----
 * event.c SetUpEvents (GameLevel 2): mission 22 sets up 9 TRAIN carriages (else 2 parked); TriggerEvent(0): every carriage
 * data = VegasTrainData {0, 123, 0x8000, 982000, -68855, 762717, WRAP}, InitTrain(ev, k, 1) (length 3700, height -734,
 * z = 982000 - k x 3700, x = -68855, rotation 0), flags |= 0x200 (an EventCop object), the first |= 0x500; StepPathEvent:
 * no station, the lead's speed data[1] = 123 a frame toward 762717, past it InitTrain(ev, 0) = back to 982000 (WRAP).
 * StepEvents: EventCop for the visible carriages with pad 1 = the moving Vegas train; objcoll.c CheckScenaryCollisions:
 * Tanner touching a pad != 0 object dies (MainPlayer.dying = 1); cars collide with it as with a building (REDRIVER2's
 * '[A] Vegas train velocity' is its own addition: not ported). Ours: U2State.vt_on / vt_z[9]; Driver 1's EventCop list
 * (0x800971D0 count, 0x800A7ABC + 16 n, room for 8: the carriages nearest the player), C240's extra records for drawing
 * (TRAIN 48 vertices: within Driver 1's event drawer's limit). */
#define U2E2_VT_X (-68855)
static const int32_t u2e2_dets[2][3][4] = {           /* x, y, z, rotation (event.c SetUpEvents mission 30 / 35) */
    { { -12283, -275, 841243, 2048 }, { -13482, -250, 841184, 2048 }, { -14380, -276, 840579, 0 } },
    { { 201520, -177, 385248, 1024 }, { 201392, -177, 389200, 1024 }, { 199376, -177, 389200, 3072 } } };
static void u2e2_train_trigger(void) {
    s_u2.vt_on = 1;
    for (int k = 0; k < 9; k++) s_u2.vt_z[k] = 982000 - 3700 * k;
}
static void u2e2_step_train(void) {
    if (!s_u2.vt_on) return;
    for (int k = 0; k < 9; k++) {
        s_u2.vt_z[k] -= 123;
        if (s_u2.vt_z[k] < 762717) s_u2.vt_z[k] = 982000;
    }
    static int vv = -1; if (vv < 0) { const char* e = getenv("CHI_U2E2_VTVIEW"); vv = e && *e == '1'; }
    if (vv && u2_test()) {                         /* test aid (runner only): car 0 held beside the track ahead of the train */
        uint32_t a = U2_CAR(0);
        int32_t x = u2_to_d1(U2E2_VT_X + 2200, 0), z = u2_to_d1(s_u2.vt_z[0] - 14000, 1);
        psx_mod_write_word(a + 0x18u, (uint32_t)x); psx_mod_write_word(a + 0x20u, (uint32_t)z);
        psx_mod_write_word(a + 0x24u, (uint32_t)(x * 16)); psx_mod_write_word(a + 0x2Cu, (uint32_t)(z * 16));
        for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(a + o, 0);
    }
}
static uint32_t u2e2_model_ok(uint32_t id) {               /* a resident model pointer (or 0) */
    uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * id), a = m & 0x1FFFFFFFu;
    if (a < 0x10000u || a >= 0x200000u || !c999_real(id, m) || psx_mod_read_half(m + 0xCu) == 0 || psx_mod_read_half(m + 0xCu) > 120u) return 0;
    return m;
}
/* Tanner touching a carriage (its box: TRAIN's collision box 985 x 4831 D1, centred) = killed (objcoll.c pad != 0) */
static int s_u2e2_killed;
/* C794 (Infrastructure #311, 04.12., user probe 70 M22: 'once the train crashes with a car, they are supposed to be swung like
 * crashed from the train'): Driver 2 (REDRIVER2 objcoll.c CheckScenaryCollisions, original path ENABLE_GAME_FIXES 0): a car
 * box-touching an EventCop entry with pad != 0 (the moving Vegas train) runs CarBuildingCollision and then gets
 * linearVelocity[2] -= 700000 (ExBoxDamage = 0 before it), every frame of contact = the car is thrown along the train's travel
 * (-z); REDRIVER2's ENABLE_GAME_FIXES moves the same 700000 into bcollide.c's strike velocity ('[A] Vegas train velocity').
 * Ours: Driver 1 collides with the carriages as buildings (EventCop pad 1) and nothing more - cars just stop / block. CHI_C794=1
 * (runtime, default OFF): every live car (slots 0..24, Tanner on foot excluded: he dies on contact) whose box (D1 car-car box
 * half 186 x 520 + 40, turned by its matrix) overlaps a carriage box (TRAIN colBox half 492 x 2415 D1) gets velocity z
 * (+0x48, same unit as D2's linearVelocity) -= 700000 x 1.32 (D1 = D2 x 1.32; not below -2 x that while still touching) and
 * is woken (+0x108; a parked record's physics counter +10 reset, as a hit does). PS1 path: the same word
 * writes in the guest (box test + one add per car), nothing host-only. */
static int c794_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C794"); v = e && *e == '1'; } return v; }
static void c794_push(int32_t tx) {
    if (!c794_on() || !s_u2.vt_on) return;
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C794_LOG"); lg = e && *e == '1'; }
    int foot = chi_c204_u2_foot();
    for (int k = 0; k < 25; k++) {
        if (k == 0 && foot) continue;
        uint32_t a = U2_CAR(k);
        int32_t cx = u2e2_rd(a + 0x18u), cz = u2e2_rd(a + 0x20u);
        if (!(cx | cz)) continue;
        int32_t fx = (int16_t)psx_mod_read_half(a + 8u), fz = (int16_t)psx_mod_read_half(a + 20u);   /* forward (x, z) x 4096 */
        int32_t ex = (labs(fx) * 560 + labs(fz) * 226) >> 12, ez = (labs(fz) * 560 + labs(fx) * 226) >> 12;   /* its half extents */
        if (labs(cx - tx) >= 492 + ex) continue;
        for (int c = 0; c < 9; c++) {
            if (labs(cz - u2_to_d1(s_u2.vt_z[c], 1)) >= 2415 + ez) continue;
            /* a parked record (state 1, Driver 1's dispatcher 0x8001A30C) gets physics only for 20 frames after its counter
             * (record +10) was reset (a hit does that): reset it, so the train's shove moves it like a car it hit */
            if (k >= 1 && k <= U2_NTRAFFIC && psx_mod_read_byte(U2_REC(k - 1) + 1u) == 1u) psx_mod_write_byte(U2_REC(k - 1) + 10u, 0);
            if (u2e2_rd(a + 0x48u) > -2 * 924000)        /* (a car still held in contact is not shoved past twice D2's kick) */
                psx_mod_write_word(a + 0x48u, (uint32_t)(u2e2_rd(a + 0x48u) - 924000));
            if (!psx_mod_read_word(a + 0x108u)) psx_mod_write_word(a + 0x108u, 1u);
            if (lg) fprintf(stdout, "driver.chicago: C794 f%d car %d hit by carriage %d at (%d, %d): vz -> %d\n", (int)s_u2.frame, k, c,
                            (int)cx, (int)cz, (int)u2e2_rd(a + 0x48u));
            break;
        }
    }
}
static int u2e2_tanner_killed(void) { return s_u2e2_killed || (s_u2.magic == U2_MAGIC && s_u2.det_kill); }   /* #89 r3: + HEY_MOMMA */
static void u2e2_train_cop(void) {
    s_u2e2_killed = 0;
    if (!s_u2.vt_on || u2e2_city() != 2) return;
    uint32_t mdl = u2e2_model_ok(672u);
    if (!mdl) return;
    int32_t px = u2e2_rd(U2_CAR(0) + 0x18u), pz = u2e2_rd(U2_CAR(0) + 0x20u), x = u2_to_d1(U2E2_VT_X, 0);
    int32_t y = (int32_t)(((int64_t)-734 * s_d2sf_scale) >> 16);
    int used[9] = { 0 };
    uint32_t cnt = psx_mod_read_word(0x800971D0u);
    for (int n = 0; n < 9 && cnt < 8u; n++) {                   /* nearest carriages first */
        int best = -1; int64_t bd = 0;
        for (int k = 0; k < 9; k++) {
            if (used[k]) continue;
            int64_t d = (int64_t)(u2_to_d1(s_u2.vt_z[k], 1) - pz) * (u2_to_d1(s_u2.vt_z[k], 1) - pz) + (int64_t)(x - px) * (x - px);
            if (best < 0 || d < bd) { best = k; bd = d; }
        }
        used[best] = 1;
        if (bd > (int64_t)30000 * 30000) break;
        uint32_t e = 0x800A7ABCu + 16u * cnt;
        psx_mod_write_word(e, (uint32_t)x); psx_mod_write_word(e + 4u, (uint32_t)y); psx_mod_write_word(e + 8u, (uint32_t)u2_to_d1(s_u2.vt_z[best], 1));
        psx_mod_write_word(e + 12u, 1u | (uint32_t)672 << 16);   /* pad 1 (the moving Vegas train), yang 0, type */
        cnt++;
    }
    psx_mod_write_word(0x800971D0u, cnt);
    c794_push(x);                                          /* C794 (#311): cars touching the moving train are flung along it */
    if (chi_c204_u2_foot())
        for (int k = 0; k < 9; k++)
            if (labs(px - x) < 492 + 119 && labs(pz - u2_to_d1(s_u2.vt_z[k], 1)) < 2415 + 119) s_u2e2_killed = 1;
}
static int u2e2_vegas_train_moving(void) {               /* C512 (#177): M22's train runs (its 9 records + EventCop entries) */
    return u2e2_city() == 2 && s_u2.vt_on;
}
static int c531_wanted(void);                              /* C531 (#184, u2_bombs.c): Havana's thrown bombs drawn as records 8..12 */
static int u2e2_records_wanted(void) {
    int c = u2e2_city();
    return (c == 2 && (s_u2.vt_on || s_u2.mission == 30)) || (c == 3 && (s_u2.mission == 35 || s_u2.heli_on)) || (c == 1 && c531_wanted());
}
/* the records (C240's extras, written after the mission frame): 0..8 train, 9..11 detonators, 12 helicopter */
static void u2e2_records(void) {
    int c = u2e2_city();
    if (!c || !u2e2_records_wanted()) return;
    int32_t sc = s_d2sf_scale;
    if (c == 2) {
        uint32_t mdl = s_u2.vt_on ? u2e2_model_ok(672u) : 0;
        for (int k = 0; k < 9; k++) {
            if (!mdl && k < 2 && c512_on()) continue;     /* C512 (#177): records 0 / 1 = the parked carriages (c240_events.c) */
            if (!mdl) { c240_extra_set(k, 0u, 0, 0, 0, 0, 0u); continue; }
            c240_extra_set(k, mdl, u2_to_d1(U2E2_VT_X, 0), (int32_t)(((int64_t)-734 * sc) >> 16), u2_to_d1(s_u2.vt_z[k], 1), 3072, 672u);
        }
        static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_U2E2_LOG"); lg = e && *e == '1'; }
        if (lg && (s_u2.frame % 60) == 0)
            fprintf(stdout, "driver.chicago: U2E2 f%d train: on %d z %d .. %d, TRAIN %08x, C240 installed %d extras %d list %08x\n", (int)s_u2.frame,
                    (int)s_u2.vt_on, (int)s_u2.vt_z[0], (int)s_u2.vt_z[8], (unsigned)mdl, s240_installed, s240_nextra,
                    (unsigned)psx_mod_read_word(0x80089E84u + 12u));
    }
    int dset = c == 2 && s_u2.mission == 30 ? 0 : c == 3 && s_u2.mission == 35 ? 1 : -1;
    uint32_t did = c == 2 ? 767u : 1244u, dm = dset >= 0 ? u2e2_model_ok(did) : 0;
    for (int k = 0; k < 3; k++) {
        if (!dm || s_u2.ev_stage[k + 1] <= 0) { c240_extra_set(9 + k, 0u, 0, 0, 0, 0, 0u); continue; }   /* TriggerEvent(k + 1) shows it */
        const int32_t* d = u2e2_dets[dset][k];
        int32_t z = d[2] + (dset == 1 && s_u2.boat_on ? s_u2.boat_z - u2e2_rio_ferry[4] : 0);   /* Rio: on the boat (OffsetTarget) */
        c240_extra_set(9 + k, dm, u2_to_d1(d[0], 0), (int32_t)(((int64_t)d[1] * sc) >> 16), u2_to_d1(z, 1), (d[3] + 3072) & 4095, (uint16_t)did);
    }
    if (c == 3) {
        uint32_t hid = s_u2.heli_dead ? 1232u : 1230u, hm = s_u2.heli_on ? u2e2_model_ok(hid) : 0;
        if (!hm) c240_extra_set(12, 0u, 0, 0, 0, 0, 0u);
        else c240_extra_set(12, hm, u2_to_d1(s_u2.heli_x, 0), (int32_t)(((int64_t)s_u2.heli_y * sc) >> 16), u2_to_d1(s_u2.heli_z, 1),
                            (s_u2.heli_rot + 3072) & 4095, (uint16_t)hid);
        {   static int l615 = -1; if (l615 < 0) { const char* e = getenv("CHI_C615_LOG"); l615 = e && *e == '1'; }
            if (l615 && (s_u2.frame % 60) == 0)
                fprintf(stdout, "driver.chicago: C615 f%d heli hm %08x installed %d nev %d nextra %d rec %08x model word %08x flags %08x list %08x\n",
                        (int)s_u2.frame, (unsigned)hm, s240_installed, s240_nev, s240_nextra, (unsigned)(s240_rec_addr + C240_EV_SIZE * (uint32_t)(s240_nev + 12)),
                        (unsigned)psx_mod_read_word(s240_rec_addr + C240_EV_SIZE * (uint32_t)(s240_nev + 12) + 0x10u),
                        (unsigned)psx_mod_read_word(s240_rec_addr + C240_EV_SIZE * (uint32_t)(s240_nev + 12) + 4u), (unsigned)psx_mod_read_word(0x80089E84u + 12u));
        }
        {   /* C615 (#198) test aid CHI_C615_HOLD=d (CHI_U2_TEST only, never in a probe): the helicopter drawn d D1 ahead of the
             * player's car, 700 above it (close-up frames of its textures; the flight itself runs on) */
            static int nh = -1, hv[4];                     /* (a list 'd1,d2,..' = each for 200 core frames, in turn) */
            if (nh < 0) {
                nh = 0; const char* e = getenv("CHI_C615_HOLD");
                while (e && *e && u2_test() && nh < 4) { hv[nh++] = atoi(e); e = strchr(e, ','); if (e) e++; }
            }
            int hold = nh ? hv[(s_u2.frame / 200) % nh] : 0;
            static int hmid = -1; if (hmid < 0) { const char* e = getenv("CHI_C615_HOLDMDL"); hmid = e && *e ? atoi(e) : 0; }
            if (hold > 0 && hmid > 0 && u2e2_model_ok((uint32_t)hmid)) { hm = u2e2_model_ok((uint32_t)hmid); hid = (uint32_t)hmid; }   /* (another model at the spot) */
            if (hm && hold > 0) {
                int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), py = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
                int32_t ph = (int32_t)(psx_mod_read_word(U2_CAR0 + 0xF8u) & 4095u);
                c240_extra_set(12, hm, px + ((s_d2sf_sin[ph] * hold) >> 12), -py - 700, pz + ((s_d2sf_cos[ph] * hold) >> 12),
                               (ph + 1024 + (int32_t)(s_u2.frame * 8)) & 4095, (uint16_t)hid);
            }
        }
        if (hm && c517_on()) {
            /* C517: CHOPPERCLEAN / CHOPPERDAM carry flat untextured triangles (type 16: the rotor-disc placeholder at y -375, 1006
             * wide; 2 / 3 polys) that Driver 1 draws as a black square; Driver 2's RenderModel (draw.c PlotModelSubdivNxN) plots only
             * textured quads (types 11 / 21 / 23) and skips them. Here they are made zero-area (vertex 2 / 3 = vertex 1) in the
             * resident model (idempotent; the level load restores the data and this frame's pass patches it again). */
            static const uint8_t sz[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24 };
            uint32_t np = psx_mod_read_half(hm + 14u), q = psx_mod_read_word(hm + 20u);
            if (np && np < 512u && (q & 0x1FFFFFFFu) >= 0x10000u && (q & 0x1FFFFFFFu) < 0x200000u)
                for (uint32_t k = 0; k < np; k++) {
                    uint32_t t = psx_mod_read_byte(q) & 31u;
                    if (!sz[t]) break;
                    if (t == 16u) {
                        uint8_t v1 = psx_mod_read_byte(q + 1u);
                        if (psx_mod_read_byte(q + 2u) != v1) psx_mod_write_byte(q + 2u, v1);
                        if (psx_mod_read_byte(q + 3u) != v1) psx_mod_write_byte(q + 3u, v1);
                    }
                    q += sz[t];
                }
        }
        if (hm && c517_on() && !s_u2.heli_dead && s240_installed && 12 < s240_nextra) {   /* C517: Driver 1's event x / z angles */
            uint32_t r = s240_rec_addr + C240_EV_SIZE * (uint32_t)(s240_nev + 12);
            psx_mod_write_half(r + 0x20u, (uint16_t)(s517_pitch & 4095));
            psx_mod_write_half(r + 0x24u, (uint16_t)(s517_roll & 4095));
            static int l5 = -1; if (l5 < 0) { const char* e = getenv("CHI_U2E2_LOG"); l5 = e && *e == '1'; }
            if (l5 && (s_u2.frame % 15) == 0)
                fprintf(stdout, "driver.chicago: C517 f%d helicopter rot %d pitch %d roll %d rotor %d vel %d\n", (int)s_u2.frame,
                        (int)s_u2.heli_rot, (int)s517_pitch, (int)s517_roll, (int)s517_rrot, (int)s517_rvel);
        }
    }
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_U2E2_LOG"); lg = e && *e == '1'; }
    if (lg && (s_u2.frame % 60) == 0 && (dset >= 0 || c == 3))
        fprintf(stdout, "driver.chicago: U2E2 f%d records: detonator model %08x shown %d%d%d, helicopter %d model %08x at %d %d %d\n",
                (int)s_u2.frame, (unsigned)dm, s_u2.ev_stage[1] > 0, s_u2.ev_stage[2] > 0, s_u2.ev_stage[3] > 0, (int)s_u2.heli_on,
                (unsigned)(c == 3 ? u2e2_model_ok(s_u2.heli_dead ? 1232u : 1230u) : 0u), (int)s_u2.heli_x, (int)s_u2.heli_y, (int)s_u2.heli_z);
}

/* ---- #89 r2: the detonations (event.c DetonatorTimer + AddExplosion BIG_BANG / HEY_MOMMA) as Driver 1 particles ----
 * Driver 1 has no world-position explosion object (its one explosion is the bomb-car mission's, tied to the player car:
 * FUN_80066224 / FUN_800669B8). Its particle pools can be filled from RAM (static analysis, #89 r2): smoke / fire 80 x 0x50 at
 * 0x800B92A0 (count 0x8009742C, free list s16 0x800BB530; Setup_Smoke 0x80047A90: fire = type 4, black smoke = type 1) and
 * debris 60 x 0x28 at 0x800BABC0 (count 0x80097414, free list s16 0x800B9048; Setup_Debris). Allocation as the game:
 * idx = free[count++]; the game's own step / draw frees them. Each explosion = fire + black smoke + debris at the spot.
 * Not ported: Driver 1's fireball dome / flash / sound (draw-pass code FUN_80066FF0 / FUN_800493CC / sound 0x8004D8B0: a
 * guest hook would be needed), explosion damage to cars / Tanner (event.c's AddExplosion -> HandleExplosion), the boat
 * sinking (detonator.timer 160 in Rio), the screen shake. Deterministic (no host random): the spread is a function of the
 * frame and the particle number. */
static uint32_t u2e2_take(uint32_t cnt, uint32_t freel, uint32_t base, uint32_t stride, int32_t max) {
    int32_t n = (int32_t)psx_mod_read_word(cnt);
    if (n < 0 || n >= max) return 0;
    int32_t idx = (int16_t)psx_mod_read_half(freel + 2u * (uint32_t)n);
    if (idx < 0 || idx >= max) return 0;
    psx_mod_write_word(cnt, (uint32_t)(n + 1));
    return base + stride * (uint32_t)idx;
}
static void u2e2_smoke(int32_t x, int32_t y, int32_t z, int fire, int w0, int w1) {
    uint32_t p = u2e2_take(0x8009742Cu, 0x800BB530u, 0x800B92A0u, 0x50u, 80);
    if (!p) return;
    psx_mod_write_word(p, (uint32_t)x); psx_mod_write_word(p + 4u, (uint32_t)y); psx_mod_write_word(p + 8u, (uint32_t)z);
    for (uint32_t o = 0x10u; o < 0x1Cu; o += 4u) psx_mod_write_word(p + o, 0);
    psx_mod_write_half(p + 0x20u, 0); psx_mod_write_half(p + 0x22u, fire ? 1u : (uint16_t)-2); psx_mod_write_half(p + 0x24u, 0);
    psx_mod_write_half(p + 0x38u, (uint16_t)w0); psx_mod_write_half(p + 0x3Au, (uint16_t)w1);
    psx_mod_write_half(p + 0x3Cu, 0xFFu);
    psx_mod_write_half(p + 0x3Eu, (uint16_t)(fire ? (w1 - w0) >> 2 : (w1 - w0) >> 5));
    psx_mod_write_word(p + 0x40u, (uint32_t)(((w1 - w0) >> 7) << 2));
    psx_mod_write_byte(p + 0x44u, fire ? 0x14u : 0x28u); psx_mod_write_byte(p + 0x45u, fire ? 10u : 0x14u);
    psx_mod_write_word(p + 0x48u, fire ? 0x1006u : 0x2006u);
}
static void u2e2_debris(int32_t x, int32_t y, int32_t z, int k, int32_t fc) {
    uint32_t p = u2e2_take(0x80097414u, 0x800B9048u, 0x800BABC0u, 0x28u, 60);
    if (!p) return;
    int32_t a = (k * 677 + fc * 131) & 4095, sp = 30 + ((k * 53 + fc) & 31);
    psx_mod_write_word(p, (uint32_t)x); psx_mod_write_word(p + 4u, (uint32_t)y); psx_mod_write_word(p + 8u, (uint32_t)z);
    psx_mod_write_half(p + 0x10u, (uint16_t)((d2sf_rsin(a) * sp) >> 12));
    psx_mod_write_half(p + 0x12u, (uint16_t)-(60 + ((k * 29 + fc) & 63)));
    psx_mod_write_half(p + 0x14u, (uint16_t)((d2sf_rcos(a) * sp) >> 12));
    psx_mod_write_half(p + 0x18u, 0x80u); psx_mod_write_half(p + 0x1Au, 2u);
    psx_mod_write_half(p + 0x1Eu, (uint16_t)a);
    psx_mod_write_byte(p + 0x20u, 90); psx_mod_write_byte(p + 0x21u, 80); psx_mod_write_byte(p + 0x22u, 70);
    psx_mod_write_byte(p + 0x24u, (uint8_t)(8 + (k & 7))); psx_mod_write_byte(p + 0x25u, 0);
}
/* #89 r4 (C268X): Driver 1's bomb-car fireball dome / screen flash / explosion sound for every AddExplosion, drawn by the exe
 * group c268x (exe_patches.py: FUN_80025748's bomb-car draw call -> cave FX). The plugin owns the age (frames since the bang,
 * 0..31 = Driver 1's 32-frame dome, 0x80097778 there) and writes FX's arguments: FXG 0x80093E00 (1 = draw), FXA 0x80093E04 =
 * (age & 31) << 7 (the dome; 0 = the sound frame), FXC 0x80093E08 = (9 - age) * 0x181818 for age < 8 (the flash, 0 = none) and
 * the dome position 0x800C6CD8 / 0x800C6CE8 (the particles' convention, FUN_80047A90 copies it). Never while Driver 1's own bomb
 * car runs (0x800970EC). A new bang restarts the dome at its point (Driver 1 has one). CHI_U2_FX=0: off. Host-side (M8: the
 * same writes from the guest U2 core). */
static int32_t s_u2e2_fx_t = -1, s_u2e2_fx_x, s_u2e2_fx_y, s_u2e2_fx_z;
/* C585 (Infrastructure #184, 20.11., Strategy: 'every bomb bang whites out the whole screen even far away'). Driver 2 (REDRIVER2
 * bomberman.c AddFlash, called by HandleThrownBombs for every LITTLE_BANG / BIG_BANG): only within 2500 (Long2DDistance from the
 * player, the camera when NoPlayerControl): gWantFlash, flashval = 150 - dist / 20; DrawThrownBombs then add_haze(flashval,
 * flashval, 7) and flashval -= 10 per frame (add_haze draws nothing below 10). #89's fx gave EVERY bang the full 8-frame flash
 * ((9 - age) x 0x18 grey). CHI_C585=1 (runtime, default OFF): a thrown bomb's bang (u2_bombs.c u2_bomb_visual) sets
 * s_u2e2_fx_flash = Driver 2's flashval (0 beyond 2500) and the flash colour per frame = flashval - 10 x age (none below 10);
 * the dome / sound / particles and every other bang (detonators: event.c's own eventHaze, HEY_MOMMA, the bomb car) unchanged. */
static int32_t s_u2e2_fx_flash = -1;   /* -1 = #89's flash; >= 0 = C585's flashval for the current bang */
static uint32_t s_u2e2_fx_fc;
static void u2e2_fx_tick(void) {
    if (s_u2e2_fx_t < 0) return;
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_U2_FX"); on = !(e && *e == '0'); }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int32_t t = s_u2e2_fx_t;
    if (!on || t >= 32 || !psx_mod_game_started() || psx_mod_read_word(0x800970ECu)
        || (t > 0 && fc - s_u2e2_fx_fc > 4u)) {         /* a new game / replay since the bang: drop the dome */
        psx_mod_write_word(0x80093E00u, 0); s_u2e2_fx_t = -1;
        return;
    }
    s_u2e2_fx_fc = fc;
    for (uint32_t o = 0; o < 0x20u; o += 0x10u) {
        psx_mod_write_word(0x800C6CD8u + o, (uint32_t)s_u2e2_fx_x); psx_mod_write_word(0x800C6CDCu + o, (uint32_t)s_u2e2_fx_y);
        psx_mod_write_word(0x800C6CE0u + o, (uint32_t)s_u2e2_fx_z);
    }
    psx_mod_write_word(0x80093E04u, (uint32_t)((t & 31) << 7));
    if (s_u2e2_fx_flash >= 0) {                                /* C585: Driver 2's AddFlash / add_haze */
        int32_t v = s_u2e2_fx_flash - 10 * t;
        psx_mod_write_word(0x80093E08u, v > 9 ? (uint32_t)v * 0x010101u : 0u);
    } else
    psx_mod_write_word(0x80093E08u, t < 8 ? (uint32_t)(9 - t) * 0x181818u : 0u);
    psx_mod_write_word(0x80093E00u, 1u);
    if (u2_log() && t == 0) fprintf(stdout, "driver.chicago: U2E2 fx: dome / flash / sound at %d %d %d\n", (int)s_u2e2_fx_x, (int)s_u2e2_fx_y, (int)s_u2e2_fx_z);
    s_u2e2_fx_t = t + 1;
}
static void u2e2_bang(int32_t x2, int32_t y2, int32_t z2, int big) {   /* AddExplosion(BIG_BANG / HEY_MOMMA) at a D2 point */
    int32_t x = u2_to_d1(x2, 0), y = (int32_t)(((int64_t)y2 * s_d2sf_scale) >> 16), z = u2_to_d1(z2, 1);
    int32_t fc = (int32_t)psx_mod_read_word(0x800970D8u);
    s_u2e2_fx_t = 0; s_u2e2_fx_x = x; s_u2e2_fx_y = y - 100; s_u2e2_fx_z = z; s_u2e2_fx_fc = (uint32_t)fc;
    s_u2e2_fx_flash = -1;                                      /* (C585: a thrown bomb's caller sets its own flashval after this) */
    int nf = big ? 10 : 5, nd = big ? 14 : 8;
    for (int k = 0; k < nf; k++) {
        int32_t a = (k * 410 + fc * 7) & 4095, r = big ? 500 : 250;
        u2e2_smoke(x + ((d2sf_rsin(a) * r) >> 12), y - 100 * (k & 3), z + ((d2sf_rcos(a) * r) >> 12), 1, big ? 120 : 60, big ? 600 : 300);
    }
    for (int k = 0; k < (big ? 4 : 2); k++) u2e2_smoke(x, y - 200, z, 0, 100, big ? 900 : 500);
    for (int k = 0; k < nd; k++) u2e2_debris(x, y - 50, z, k, fc);
}
static void u2e2_det_pos(int k, int32_t* x, int32_t* y, int32_t* z) {
    int set = u2e2_city() == 2 ? 0 : 1;
    const int32_t* d = u2e2_dets[set][k];
    *x = d[0]; *y = d[1]; *z = d[2] + (set == 1 && s_u2.boat_on ? s_u2.boat_z - u2e2_rio_ferry[4] : 0);
}
/* one frame of the detonation timeline (det_t = frames since the bomb timer ran out = 200 - detonator.timer) */
static void u2e2_det_step(void) {
    if (!s_u2.det_t) return;
    int32_t t = s_u2.det_t++, x, y, z;
    if (s_u2.det_n < 3) {                          /* DetonatorTimer timer 0, count < 3: every planted one at once */
        if (t == 1) for (int k = 0; k < s_u2.det_n; k++) { u2e2_det_pos(k, &x, &y, &z); u2e2_bang(x, y, z, 0); }
        if (t > 2) s_u2.det_t = 0;
        return;
    }
    if (t == 10 || t == 20 || t == 33) { u2e2_det_pos(t == 10 ? 0 : t == 20 ? 1 : 2, &x, &y, &z); u2e2_bang(x, y, z, 0); }
    if (t == 40) {                                 /* HEY_MOMMA: Las Vegas at detonator 2, Rio the boat */
        if (u2e2_city() == 3 && s_u2.boat_on) { x = s_u2.boat_x; y = -400; z = s_u2.boat_z; s_u2.boat_burnt = 1; }   /* flags |= 0x20 */
        else u2e2_det_pos(1, &x, &y, &z);
        u2e2_bang(x, y, z, 1);
        /* bomberman.c ExplosionCollisionCheck, HEY_MOMMA: the player's car (totalDamage = max, dying) or Tanner (dying) within
         * 3000 (the larger of |dx| / |dz|) of the blast; Driver 1: the core's dying via U2Player.wrecked_by_engine */
        int32_t px, pz;
        if (!(chi_c204_u2_foot() && chi_c204_u2_carry(0, 0, &px, &pz))) { px = u2e2_rd(U2_CAR(0) + 0x18u); pz = u2e2_rd(U2_CAR(0) + 0x20u); }
        int32_t dx = u2e2_iabs(u2_to_d2(px, 0) - x), dz = u2e2_iabs(u2_to_d2(pz, 1) - z);
        if ((dx > dz ? dx : dz) < 3000) {
            s_u2.det_kill = 1;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2E2 f%d HEY_MOMMA: the player %d from the blast -> killed\n", (int)s_u2.frame, (int)(dx > dz ? dx : dz));
        }
    }
    if (t > 40 && t < 60 && (t & 1)) { u2e2_det_pos(0, &x, &y, &z); u2e2_smoke(u2_to_d1(x, 0), (int32_t)(((int64_t)y * s_d2sf_scale) >> 16) - 300, u2_to_d1(z, 1), 0, 100, 500); }
    if (t >= 200) s_u2.det_t = 0;
}
/* the helicopter's smoke (StepHelicopter: flags 0x100 = damaged, black smoke on (Random2 & 3) == (CameraCnt & 3); the dead
 * one burns: fire + smoke every frame) */
static void u2e2_heli_smoke(void) {
    if (!s_u2.heli_on) return;
    int32_t fc = (int32_t)psx_mod_read_word(0x800970D8u);
    int32_t x = u2_to_d1(s_u2.heli_x, 0), y = (int32_t)(((int64_t)s_u2.heli_y * s_d2sf_scale) >> 16), z = u2_to_d1(s_u2.heli_z, 1);
    if (s_u2.heli_dead) { if (!(fc & 1)) u2e2_smoke(x, y - 260, z, 1, 50, 100); if (!(fc & 3)) u2e2_smoke(x, y - 300, z, 0, 100, 500); }
    else if ((fc & 3) == 0) u2e2_smoke(x, y, z, 0, 100, 500);
}

/* ---- #89 r3: the helicopter's rotor (event.c DrawRotor) ----
 * Driver 2: two semi-transparent POLY_FT4 (ROTOR texture, colour 127) spinning (HelicopterData.rotorrot) on the hub at
 * (0, -470, -120) of the helicopter's matrix: corners hub, hub + a, hub + b, hub - b (a / b = RotY(rotorrot) (1024, 0, 0) /
 * (0, 0, 1024)), the second quad's x1 = hub - a. Ours: drawn from the U2 HUD hook (ped drawer entry, once per drawn frame;
 * the GTE's screen registers H / OFX / OFY come from cpu), projected with Driver 1's camera (matrix 0x800BBE84, position
 * 0x8008A8F0, view = M (world - camera)); the ROTOR texture from Driver 1's tables by name (resident with CHI_U2_EVTEX):
 * page / details 0x800BE508 + 8 tx {id, name offset, u, v, w, h}, tpage 0x80086F30[page], clut 0x80087030[page x 32 + tx].
 * Simplifications: the helicopter's yaw only (no pitch / roll), a constant spin (D2's spin speed oscillates). Since #89 r4
 * the quads are z-sorted into Driver 1's OT like its own polygons (Driver 2: (z + 1000) >> 3). Host-only (M8: a guest DrawRotor in the event drawer). */
static int u2e2_rotor_tex(uint32_t* uv, uint16_t* tpage, uint16_t* clut) {
    uint32_t names = psx_mod_read_word(0x80097568u), npages = psx_mod_read_word(0x8009755Cu);
    if (!names || npages > 64u) return 0;
    for (uint32_t pg = 0; pg < npages; pg++) {
        uint32_t n = psx_mod_read_word(0x800BE2F8u + 4u * pg), det = psx_mod_read_word(0x800BE508u + 4u * pg);
        if (n > 256u || (det & 0x1FFFFFFFu) < 0x10000u) continue;
        for (uint32_t tx = 0; tx < n; tx++) {
            uint32_t no = psx_mod_read_half(det + 8u * tx + 2u);
            char nm[6];
            for (uint32_t c = 0; c < 6u; c++) nm[c] = (char)psx_mod_read_byte(names + no + c);
            if (memcmp(nm, "ROTOR", 6) != 0) continue;
            uint32_t u = psx_mod_read_byte(det + 8u * tx + 4u), v = psx_mod_read_byte(det + 8u * tx + 5u);
            uint32_t w = psx_mod_read_byte(det + 8u * tx + 6u), h = psx_mod_read_byte(det + 8u * tx + 7u);
            uv[0] = u | v << 8; uv[1] = (u + w - 1u) | v << 8; uv[2] = u | (v + h - 1u) << 8; uv[3] = (u + w - 1u) | (v + h - 1u) << 8;
            *tpage = psx_mod_read_half(0x80086F30u + 2u * pg);
            *clut = psx_mod_read_half(0x80087030u + 2u * (pg * 32u + tx));
            return 1;
        }
    }
    return 0;
}
static int u2e2_project(struct CPUState* cpu, const double w[3], int32_t* sx, int32_t* sy, int32_t* sz) {
    int16_t m[9];
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * (uint32_t)k);
    double d[3] = { w[0] - (int32_t)psx_mod_read_word(0x8008A8F0u), w[1] - (int32_t)psx_mod_read_word(0x8008A8F4u),
                    w[2] - (int32_t)psx_mod_read_word(0x8008A8F8u) };
    double v[3];
    for (int i = 0; i < 3; i++) v[i] = (m[3 * i] * d[0] + m[3 * i + 1] * d[1] + m[3 * i + 2] * d[2]) / 4096.0;
    if (v[2] < 64.0) return 0;
    double H = (double)(cpu->gte_ctrl[26] & 0xFFFFu), ofx = (int32_t)cpu->gte_ctrl[24] / 65536.0, ofy = (int32_t)cpu->gte_ctrl[25] / 65536.0;
    *sx = (int32_t)lround(ofx + H * v[0] / v[2]); *sy = (int32_t)lround(ofy + H * v[1] / v[2]); *sz = (int32_t)v[2];
    return *sx > -1000 && *sx < 1500 && *sy > -1000 && *sy < 1000;
}
static void c517_draw_rotor(struct CPUState* cpu, const uint32_t uv[4], uint16_t tpage, uint16_t clut);
/* C543 (#272, user probe 65 29.11.: 'the cars are not showing up in the last mission (M40 Lenny), invisible ... whenever the
 * helicopter is in sight'; CHI_C543=1, runtime, default OFF): the rotor drawers below read Driver 1's free-primitive pointer
 * (draw buffer +0) through U2_K0R (0x00Fxxxxx GPU-DMA aperture of the big / Extra draw buffers -> 0x80Fxxxxx) and wrote it back
 * in that KSEG0 form while +8 (buffer start) stays 0x00F50000. Driver 1's AI car pass FUN_80014A8C (drawn after DrawEvents, at
 * the end of FUN_80025748) checks the room as start - (ptr - size) - 3000 < 0 -> return: with the mixed segments that is always
 * 'full' -> no traffic / chaser drawn in any frame the rotor was drawn (user RAM 040012 / 040018: ptr 0x80F61FF8, start
 * 0x00F50000). ON: the pointer goes back in the segment it was read in (as u2_plugin / u2_c371 / u2_c426 / u2_cutplay already do).
 * Host-only drawer (M8: the rotor PS1 path writes the guest pointer as the game does). */
static int c543_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C543"); v = e && *e == '1'; } return v; }
static void u2e2_draw_rotor(struct CPUState* cpu) {
    if (u2e2_city() != 3 || !s_u2.heli_on || s_u2.heli_dead || !cpu) return;
    uint32_t uv[4]; uint16_t tpage, clut;
    if (!u2e2_rotor_tex(uv, &tpage, &clut)) return;
    if (c517_on()) { c517_draw_rotor(cpu, uv, tpage, clut); return; }
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t fc = (int32_t)psx_mod_read_word(0x800970D8u);
    double hr = s_u2.heli_rot * 6.283185307179586 / 4096.0, rr = ((fc * 200) & 4095) * 6.283185307179586 / 4096.0;
    double ch = cos(hr), sh = sin(hr);
    /* hub: (0, -470, -120) through RotY(rotation); world D1 = D2 x scale (y: cell sign, up negative) */
    double hub[3] = { u2_to_d1(s_u2.heli_x, 0) + (-120.0 * sh) * sc, (s_u2.heli_y - 470.0) * sc, u2_to_d1(s_u2.heli_z, 1) + (-120.0 * ch) * sc };
    double ca = cos(hr + rr), sa = sin(hr + rr);
    double a[3] = { 1024.0 * ca * sc, 0, -1024.0 * sa * sc }, b[3] = { 1024.0 * sa * sc, 0, 1024.0 * ca * sc };
    double P[5][3];
    for (int i = 0; i < 3; i++) { P[0][i] = hub[i]; P[1][i] = hub[i] + a[i]; P[2][i] = hub[i] + b[i]; P[3][i] = hub[i] - b[i]; P[4][i] = hub[i] - a[i]; }
    int32_t sx[5], sy[5], sz[5];
    for (int k = 0; k < 5; k++) if (!u2e2_project(cpu, P[k], &sx[k], &sy[k], &sz[k])) return;
    #define U2_K0R(x) ((x) && (x) < 0x01000000u ? (x) | 0x80000000u : (x))   /* C315 (#98): + the GPU-DMA aperture (Extra draw) */
    uint32_t db = U2_K0R(psx_mod_read_word(0x80097530u));
    uint32_t prim_raw = psx_mod_read_word(db);       /* C543 (#272): the segment the game keeps the pointer in */
    uint32_t prim = U2_K0R(prim_raw), ot = U2_K0R(psx_mod_read_word(db + 4u)), start = U2_K0R(psx_mod_read_word(db + 8u));
    if ((prim >> 24) != 0x80u || (ot >> 24) != 0x80u) return;
    if (start && prim + 80u > start + (dp_big_prim_buffers_active() ? 0x50000u : 0x1E000u) - 0x400u) return;
    for (int q = 0; q < 2; q++) {                  /* POLY_FT4, semi-transparent (code 0x2E) */
        int i1 = q ? 4 : 1;
        psx_mod_write_word(prim + 4u, 0x7F7F7Fu | 0x2Eu << 24);
        psx_mod_write_word(prim + 8u, (uint32_t)(uint16_t)sx[0] | (uint32_t)(uint16_t)sy[0] << 16);
        psx_mod_write_word(prim + 12u, uv[0] | (uint32_t)clut << 16);
        psx_mod_write_word(prim + 16u, (uint32_t)(uint16_t)sx[i1] | (uint32_t)(uint16_t)sy[i1] << 16);
        psx_mod_write_word(prim + 20u, (q ? uv[2] : uv[1]) | (uint32_t)(tpage | 0x40u) << 16);   /* D2: tpageid | 0x40 (semi-transparency mode 2) */
        psx_mod_write_word(prim + 24u, (uint32_t)(uint16_t)sx[2] | (uint32_t)(uint16_t)sy[2] << 16);
        psx_mod_write_word(prim + 28u, uv[2]);
        psx_mod_write_word(prim + 32u, (uint32_t)(uint16_t)sx[3] | (uint32_t)(uint16_t)sy[3] << 16);
        psx_mod_write_word(prim + 36u, uv[3]);
        /* #89 r4: z-sorted like Driver 1's own polygon handlers (0x80037C00..: OT entry = draw_buffer +4 + 4 x mean(sz >> 3),
         * nothing drawn from mean 0x12D9 on) instead of the HUD's front entry */
        int32_t otz = ((sz[0] + sz[i1] + sz[2] + sz[3]) / 4) >> 3;
        if (otz <= 0 || otz >= 0x12D9) { continue; }
        uint32_t ote = ot + 4u * (uint32_t)otz;
        uint32_t o = psx_mod_read_word(ote);
        psx_mod_write_word(prim, 0x09000000u | (o & 0xFFFFFFu));
        psx_mod_write_word(ote, (o & 0xFF000000u) | (prim & 0xFFFFFFu));
        prim += 40u;
    }
    psx_mod_write_word(db, c543_on() ? (prim_raw & 0xFF000000u) | (prim & 0x00FFFFFFu) : prim);   /* C543 (#272) */
}

/* C517: event.c DrawRotor with the helicopter's full matrix (Driver 1's event order Ry(rotation) Rz(roll) Rx(pitch), see
 * c517_on) and the rotor angle HelicopterData.rotorrot: hub v0 = M (0, -470, -120), a / b = M RotY(rotorrot) (1024, 0, 0) /
 * (0, 0, 1024); quad 1 = (v0 + b, v0 + a, v0, v0 - b) with UVs (u0, u1, centre of u0 / u3, u3), quad 2 = the same with
 * v0 - a / u2 as its second corner; colour 127, semi-transparent mode 2 (tpage | 0x40); OT slot (mean z + 1000 D2) >> 3. */
static void c517_mat(int32_t ang, int ax, double R[3][3]) {      /* PSX RotMatrixX / Y / Z (left factor) */
    double a = ang * 6.283185307179586 / 4096.0, c = cos(a), s = sin(a);
    double X[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } }, Y[3][3] = { { c, 0, s }, { 0, 1, 0 }, { -s, 0, c } },
           Z[3][3] = { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } };
    memcpy(R, ax == 0 ? X : ax == 1 ? Y : Z, sizeof X);
}
static void c517_mul(double A[3][3], double B[3][3], double O[3][3]) {
    double T[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) T[i][j] = A[i][0] * B[0][j] + A[i][1] * B[1][j] + A[i][2] * B[2][j];
    memcpy(O, T, sizeof T);
}
static void c517_draw_rotor(struct CPUState* cpu, const uint32_t uv[4], uint16_t tpage, uint16_t clut) {
    double sc = (double)s_d2sf_scale / 65536.0, M[3][3], R[3][3], L[3][3];
    c517_mat(s517_pitch, 0, M);                    /* Driver 1's FUN_8004E948: I, X, then Z, then Y (each from the left) */
    c517_mat(s517_roll, 2, R); c517_mul(R, M, M);
    c517_mat(s_u2.heli_rot, 1, R); c517_mul(R, M, M);
    c517_mat(s517_rrot, 1, R); c517_mul(M, R, L);   /* MulMatrix0(matrix, RotY(rotorrot)) */
    double pos[3] = { (double)u2_to_d1(s_u2.heli_x, 0), s_u2.heli_y * sc, (double)u2_to_d1(s_u2.heli_z, 1) };
    double P[5][3];                                /* 0 hub, 1 hub + a, 2 hub + b, 3 hub - b, 4 hub - a */
    for (int i = 0; i < 3; i++) {
        double hub = pos[i] + (M[i][1] * -470.0 + M[i][2] * -120.0) * sc, a = L[i][0] * 1024.0 * sc, b = L[i][2] * 1024.0 * sc;
        P[0][i] = hub; P[1][i] = hub + a; P[2][i] = hub + b; P[3][i] = hub - b; P[4][i] = hub - a;
    }
    int32_t sx[5], sy[5], sz[5];
    for (int k = 0; k < 5; k++) if (!u2e2_project(cpu, P[k], &sx[k], &sy[k], &sz[k])) return;
    uint32_t mid = ((uv[0] & 0xFEFEu) >> 1) + ((uv[3] & 0xFEFEu) >> 1);
    {   static int l5 = -1; static uint32_t n5; if (l5 < 0) { const char* e = getenv("CHI_U2E2_LOG"); l5 = e && *e == '1'; }
        if (l5 && (n5++ % 120u) == 0u)
            fprintf(stdout, "driver.chicago: C517 rotor tex tpage %04x clut %04x uv %04x %04x %04x %04x\n", (unsigned)tpage, (unsigned)clut,
                    (unsigned)uv[0], (unsigned)uv[1], (unsigned)uv[2], (unsigned)uv[3]);
    }
    uint32_t db = U2_K0R(psx_mod_read_word(0x80097530u));
    uint32_t prim_raw = psx_mod_read_word(db);       /* C543 (#272): the segment the game keeps the pointer in */
    uint32_t prim = U2_K0R(prim_raw), ot = U2_K0R(psx_mod_read_word(db + 4u)), start = U2_K0R(psx_mod_read_word(db + 8u));
    if ((prim >> 24) != 0x80u || (ot >> 24) != 0x80u) return;
    if (start && prim + 80u > start + (dp_big_prim_buffers_active() ? 0x50000u : 0x1E000u) - 0x400u) return;
    int32_t otz = ((sz[0] + sz[1] + sz[2]) / 3 + (int32_t)lround(1000.0 * sc)) >> 3;   /* gte_avsz3 of v0..v2, + 1000 */
    if (otz <= 0 || otz >= 0x12D9) return;
    for (int q = 0; q < 2; q++) {                  /* POLY_FT4, semi-transparent (code 0x2E) */
        static const int vi[2][4] = { { 2, 1, 0, 3 }, { 2, 4, 0, 3 } };
        uint32_t u[4] = { uv[0], q ? uv[2] : uv[1], mid, uv[3] };
        psx_mod_write_word(prim + 4u, 0x7F7F7Fu | 0x2Eu << 24);
        for (int k = 0; k < 4; k++) {
            int v = vi[q][k];
            psx_mod_write_word(prim + 8u + 8u * (uint32_t)k, (uint32_t)(uint16_t)sx[v] | (uint32_t)(uint16_t)sy[v] << 16);
            uint32_t hi = k == 0 ? (uint32_t)clut << 16 : k == 1 ? (uint32_t)(tpage | 0x40u) << 16 : 0u;   /* D2: tpageid | 0x40 */
            psx_mod_write_word(prim + 12u + 8u * (uint32_t)k, u[k] | hi);
        }
        uint32_t ote = ot + 4u * (uint32_t)otz;
        uint32_t o = psx_mod_read_word(ote);
        psx_mod_write_word(prim, 0x09000000u | (o & 0xFFFFFFu));
        psx_mod_write_word(ote, (o & 0xFF000000u) | (prim & 0xFFFFFFu));
        prim += 40u;
    }
    psx_mod_write_word(db, c543_on() ? (prim_raw & 0xFF000000u) | (prim & 0x00FFFFFFu) : prim);   /* C543 (#272) */
}

/* ---- TriggerEvent for GameLevel 1..3 (u2_trigger_event hands these over; stage[i]++ is done here) ---- */
static int u2e2_trigger(int i) {
    int c = u2e2_city();
    if (!c) return 0;
    if (i >= 0x100) {                              /* core: the bomb timer ran out with det_count detonators */
        if (!s_u2.det_t) { s_u2.det_t = 1; s_u2.det_n = i - 0x100; }   /* #89 r2: the detonation timeline (explosions) */
        if (u2_log()) fprintf(stdout, "driver.chicago: U2E2 f%d bomb timer out: %d detonator(s) %s\n", (int)s_u2.frame, i - 0x100,
                              i - 0x100 >= 3 ? "-> big explosion, complete in 3 s (DetonatorTimer)" : "explode -> out of time");
        return 1;
    }
    if (i < 0 || i >= 10) return 1;
    const char* what = "not ported";
    if (c >= 2 && i >= 1 && i <= 3) {              /* detonators */
        if (s_u2.ev_stage[i] == 0) s_u2.det_count++;
        what = "detonator planted (count)";
    } else {
        int done = 0;
        for (int k = 0; k < U2E2_NDOORS; k++)
            if (u2e2_doors[k].city == c && u2e2_doors[k].ev == i) { u2e2_trigger_door(&u2e2_doors[k], i); done = 1; what = "door"; }
        if (!done && c == 2 && i == 0) { u2e2_train_trigger(); what = "the Vegas train starts (9 carriages)"; done = 1; }
        if (!done && (c == 1 || c == 3) && i == 0) {          /* the ferry / boat leaves */
            u2e2_boat_init(); s_u2.boat_timer = 1; what = c == 1 ? "ferry 1 leaves" : "boat leaves";
        } else if (!done && c == 1 && i == 1) {               /* ferry 2 */
            u2e2_boat_init();
            s_u2.boat_set = 1; s_u2.boat_x = u2e2_havana_ferry[9]; s_u2.boat_z = u2e2_havana_ferry[10]; s_u2.boat_timer = 1;
            what = "ferry 2 leaves";
        } else if (!done && c == 3 && i == 7) {
            if (s_u2.ev_stage[i] != 0) {
                s_u2.heli_x = -241619; s_u2.heli_y = -17; s_u2.heli_z = -212638; s_u2.heli_timer = -2; s_u2.heli_dead = 1;
                what = "helicopter crashed";
            } else what = "helicopter position (event target)";
        }
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2E2 f%d TriggerEvent %d (city %d) stage %d: %s\n", (int)s_u2.frame, i, c,
                          (int)s_u2.ev_stage[i], what);
    s_u2.ev_stage[i]++;
    return 1;
}
/* core U2Env.event_pos for these cities (Rio 7 = the helicopter) */
static int u2e2_event_pos(int id, int32_t* x, int32_t* z) {
    if (u2e2_city() == 3 && id == 7 && s_u2.heli_on) { *x = s_u2.heli_x; *z = s_u2.heli_z; return 1; }
    return 0;
}
/* #89 r4: the carry runs after the physics (c129_post_physics_entry -> u2_post_physics): at GlobalTimeStep's entry Driver 1's
 * step put a resting car back to where it rested (its position is re-derived inside the step), so a car standing on the
 * boat stayed behind until the deck dropped away under it and it fell (the 'bounce'); after the step the move sticks */
static int s_u2e2_pend; static int32_t s_u2e2_pend_z0, s_u2e2_pend_z1;
static void u2e2_post(void) {
    if (!s_u2e2_pend || !u2e2_city()) { s_u2e2_pend = 0; return; }
    s_u2e2_pend = 0;
    u2_state_load();
    if (s_u2.boat_z != s_u2e2_pend_z1) return;     /* (a rewind / load in between) */
    u2e2_carry(s_u2e2_pend_z0);
    u2_state_store();
}
/* GlobalTimeStep entry, before the mission frame (StepEvents runs before HandleMission) */
static void u2e2_frame(void) {
    if (!u2e2_city()) return;
    if (u2_test()) {                               /* test aid (CHI_U2_TEST=1, runner only): status +0xF8 = event + 1 -> TriggerEvent */
        uint32_t v = psx_mod_read_word(s_u2_guest + 0xF8u);
        if (v && v <= 10u) { psx_mod_write_word(s_u2_guest + 0xF8u, 0); u2e2_trigger((int)v - 1); }   /* one byte: never torn */
        else if ((v >> 24) == 0xB0u && (v & 0xFFu) >= 0x80u && (v & 0xFFu) <= 0x83u) {   /* C614 (#198) aid: 0xB0 << 24 | 0x80 + n = the
                                                    * bomb timer ran out with n detonators (magic byte written last: a torn word never matches) */
            psx_mod_write_word(s_u2_guest + 0xF8u, 0); u2e2_trigger(0x100 + (int)(v & 0xFu));
        }
        else if ((v >> 24) == 0xA5u && (v & 0xF0u) == 0xF0u) {   /* 0xA5 << 24 | look << 8 | 0xF0 | target: Tanner set down
                                                    * at that target (C204 aid; the magic byte is written last: no torn word) */
            int32_t* t = u2_tgt(&s_u2, (int)(v & 15u));
            int ok = chi_c204_test_tanner_at(u2_to_d1(t[T_X], 0), u2_to_d1(t[T_Z], 1), (int32_t)(v >> 8) & 4095);
            fprintf(stdout, "driver.chicago: U2E2 test: Tanner at target %u: %d\n", (unsigned)(v & 15u), ok);
            psx_mod_write_word(s_u2_guest + 0xF8u, 0);
        }
    }
    u2e2_init_doors();
    u2e2_heli_init();
    u2e2_boat_init();                              /* SetUpEvents: the ferry / boat exists from the level start (idle) */
    u2e2_step_doors();
    {   int32_t z0 = s_u2.boat_z;
        u2e2_step_boat();
        s_u2e2_pend = 1; s_u2e2_pend_z0 = z0; s_u2e2_pend_z1 = s_u2.boat_z; }   /* #89 r4: carried after the physics */
    u2e2_boat_models();
    u2e2_boat_relink();                            /* #89 r2: the stand-in's cell object follows the boat */
    c789_deck_frame();                             /* C789 (#307): ferry 1's deck / ramps follow it too (CHI_C789) */
    u2e2_step_heli();
    u2e2_step_train();
    {   static int fo = -1; if (fo < 0) { const char* e = getenv("CHI_U2E2_FOLLOW"); fo = e && *e == '1'; }
        if (fo && u2_test() && s_u2.heli_on) {     /* test aid (runner only): the player car kept 3000 (D2) south of the helicopter */
            uint32_t a = U2_CAR(0);
            int32_t x = u2_to_d1(s_u2.heli_x, 0), z = u2_to_d1(s_u2.heli_z - 3000, 1);
            psx_mod_write_word(a + 0x18u, (uint32_t)x); psx_mod_write_word(a + 0x20u, (uint32_t)z);
            psx_mod_write_word(a + 0x24u, (uint32_t)(x * 16)); psx_mod_write_word(a + 0x2Cu, (uint32_t)(z * 16));
            for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(a + o, 0);
            psx_mod_write_half(a + 0x17Cu, 0);                           /* repaired, never drowning (Driver 1's words) */
            static const int16_t idm[9] = { 4096, 0, 0, 0, 4096, 0, 0, 0, 4096 };   /* facing north (+z): the helicopter in view */
            for (int k = 0; k < 9; k++) psx_mod_write_half(a + 4u + 2u * (uint32_t)k, (uint16_t)idm[k]);
            psx_mod_write_word(a + 0x30u, 0); psx_mod_write_word(a + 0x34u, 0); psx_mod_write_word(a + 0x38u, 0);
            psx_mod_write_word(a + 0x3Cu, 4096u); psx_mod_write_word(a + 0xF8u, 0);
            psx_mod_write_word(0x80097004u, 25u); psx_mod_write_word(0x800970DCu, 100u);
        } }
}
/* after the mission frame: the doors' collision (model shape flag 0x10 while a door is not closed) */
static void u2e2_after(void) {
    int c = u2e2_city();
    if (!c) return;
    u2e2_records();                                /* #89 r2: train / detonators / helicopter as C240 records */
    u2e2_det_step();                               /* #89 r2: DetonatorTimer's explosions (Driver 1 particles) */
    u2e2_heli_smoke();                             /* #89 r2: the damaged / crashed helicopter's smoke */
    u2e2_train_cop();                              /* #89 r2: the train's EventCop entries + Tanner's death on contact */
    for (int k = 0; k < U2E2_NDOORS; k++) {
        const U2Door* d = &u2e2_doors[k];
        if (d->city != c) continue;
        int s = d->slot;
        if ((d->flags & 0x30) == 0x10) {
            /* a Y-axis door keeps colliding in its swung pose (event.c: TriggerDoor keeps 0x200 for (flags & 0x30) == 0x10,
             * StepEvents' EventCop yang = rotation >> 6): its cell object's yang byte (+0xD, the yaw both the draw loop and
             * CheckScenaryCollisions use) = rotation >> 6; the C235 hook adds the remainder (rotation & 63) */
            uint32_t ob = s_u2e2_dobj[s];
            if (!ob || (psx_mod_read_word(ob + 12u) >> 16) != d->model) ob = s_u2e2_dobj[s] = u2e2_find_obj(d->model, u2_to_d1(d->x, 0), u2_to_d1(d->z, 1));
            s_u2e2_dyaw[s] = ob != 0;
            if (ob) {
                uint8_t y = (uint8_t)((s_u2.dr_rot[s] >> 6) & 63);
                if (psx_mod_read_byte(ob + 13u) != y) {
                    if (u2_log() && (y & 7) == 0)
                        fprintf(stdout, "driver.chicago: U2E2 f%d door %d (model %u) object %08x yang %u\n", (int)s_u2.frame, k,
                                (unsigned)d->model, (unsigned)ob, (unsigned)y);
                    psx_mod_write_byte(ob + 13u, y);
                }
            }
            u2e2_nocoll(d->model, 0);
        } else u2e2_nocoll(d->model, !(s_u2.dr_flags[s] & 0x200));   /* X / Z doors: no collision from the open trigger */
    }
    /* runner: status +0xF4 = door slot 0 rot | active << 13 | slot 1 rot << 16 | active << 29 (rot & 0x1FFF), or the
     * helicopter's D2 z while it flies; +0xFC = the boat's D2 z / the helicopter's D2 x */
    if (s_u2.heli_on) psx_mod_write_word(s_u2_guest + 0xF4u, (uint32_t)s_u2.heli_z);
    else psx_mod_write_word(s_u2_guest + 0xF4u, (uint32_t)(s_u2.dr_rot[0] & 0x1FFF) | (uint32_t)(s_u2.dr_active[0] & 3) << 13 |
                            (uint32_t)(s_u2.dr_rot[1] & 0x1FFF) << 16 | (uint32_t)(s_u2.dr_active[1] & 3) << 29);
    psx_mod_write_word(s_u2_guest + 0xFCu, (uint32_t)(s_u2.heli_on ? s_u2.heli_x : s_u2.boat_z));
    static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_U2E2_LOG"); lg = e && *e == '1'; }
    if (lg && (s_u2.frame % 30) == 0)
        fprintf(stdout, "driver.chicago: U2E2 f%d doors %d/%d %d/%d %d/%d %d/%d boat %d z %d t %d heli %d (%d %d) t %d n %d det %d\n", (int)s_u2.frame,
                (int)s_u2.dr_rot[0], (int)s_u2.dr_active[0], (int)s_u2.dr_rot[1], (int)s_u2.dr_active[1],
                (int)s_u2.dr_rot[2], (int)s_u2.dr_active[2], (int)s_u2.dr_rot[3], (int)s_u2.dr_active[3], (int)s_u2.boat_on,
                (int)s_u2.boat_z, (int)s_u2.boat_timer, (int)s_u2.heli_on, (int)s_u2.heli_x, (int)s_u2.heli_z,
                (int)s_u2.heli_timer, (int)s_u2.heli_node, (int)s_u2.det_count);
}
/* C240's stand-in transform (c240_xform): a door stand-in turned to its event rotation about its own origin (DrawEvents:
 * RotMatrixX / Y / Z(rotation) by flags & 0x30; the stand-in is drawn with yang = finalRotation / 64 already) */
static int u2e2_xform(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]) {
    if (!u2e2_on() || !s_u2_run || !u2_on() || !s_u2_guest) return 0;
    if (model == 1484u || model == 1468u || model == 1469u || model == 1227u || model == 1228u || model == 1234u) { u2_state_load(); return c789_xform(model, x, y, z, T, np); }   /* C789 / C796 (#307) */
    int hit = -1;
    for (int k = 0; k < U2E2_NDOORS; k++) if (u2e2_doors[k].model == model) { hit = k; break; }
    if (hit < 0) {
        if ((model == 1476u || model == 1229u) && s_u2_run) { u2_state_load(); return u2e2_boat_xform(model, x, y, z, T, np); }
        return 0;
    }
    u2_state_load();
    const U2Door* d = &u2e2_doors[hit];
    if (u2e2_city() != d->city) return 0;
    int32_t dx = u2_to_d1(d->x, 0), dz = u2_to_d1(d->z, 1);
    if (labs(x - dx) > 2000 || labs(z - dz) > 2000) return 0;
    int32_t rot = s_u2.dr_rot[d->slot];
    if (rot == d->fin) return 0;
    static int sg = 0; if (!sg) { const char* e = getenv("CHI_U2E2_SIGN"); sg = e && *e == '-' ? -1 : 1; }   /* test aid */
    int ax = d->flags & 0x30;
    int32_t base = ax != 0x10 ? 0 : s_u2e2_dyaw[d->slot] ? (rot & ~63) : d->fin;   /* Y: the object's own yaw already turned */
    if (rot == base) return 0;
    double a = (rot - base) * sg * 6.283185307179586 / 4096.0, c = cos(a), s = sin(a);
    double R[3][3];
    if (ax == 0x10) { double t[3][3] = { { c, 0, s }, { 0, 1, 0 }, { -s, 0, c } }; memcpy(R, t, sizeof R); }   /* RotMatrixY */
    else if (ax == 0x20) { double t[3][3] = { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } }; memcpy(R, t, sizeof R); }   /* Z */
    else { double t[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } }; memcpy(R, t, sizeof R); }   /* X */
    memcpy(T, R, sizeof R);
    np[0] = x; np[1] = y; np[2] = z;
    return 1;
}
