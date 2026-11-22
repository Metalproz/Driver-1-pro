/* C239 (Infrastructure #91 10.11.) ROADBLOCK part, CHI_C239_RB (runtime, default OFF until tested): Driver 2's police
 * roadblocks in the Driver 2 cities. #included by driver_chicago.c after the C129 phase-3 code and chicago/u2/u2_plugin.c
 * (it reads s_u2_run / s_u2.mission for Driver 2's mission rule).
 *
 * Driver 2 (REDRIVER2 src_rebuild/Game/C):
 *   - main.c StepSim 'control cop roadblocks': felony <= FELONY_ROADBLOCK_MIN_VALUE (1318) or a roadblock standing ->
 *     roadblockCount counts down; else at 0 -> requestRoadblock while copsAreInPursuit (and not mission 26); every frame a
 *     roadblock car stands roadblockCount = roadblockDelay; CreateRoadblock when requested, no roadblock car and
 *     maxCivCars - numCivCars > 4;
 *   - civ_ai.c InitCivCars / felony.c NoteFelony: roadblockDelay = roadblockDelayDiff[gCopDifficultyLevel] {1500, 1000, 800}
 *     + (Random2(0) & 0xFF) frames at the level start, and again when the felony first rises above 1318;
 *   - civ_ai.c CreateRoadblock: the road part = c129_roadblock (chicago/c129/c129_plugin.cpp); per car
 *     CreateStationaryCivCar (cop model, CONTROL_FLAG_COP_SLEEPING), QuickBuildingCollisionCheck -> PingOutCar, every other
 *     car within 600 pinged out; a new delay; PlaceRoadBlockCops (cop pedestrians: not ported, Driver 1 has none);
 *   - handling.c: a roadblock car the player hits wakes as a pursuer (InitCopState); cop_ai.c ControlCopDetection: a
 *     standing roadblock in view (PVS, distance < ~10.4k) means CopsCanSeePlayer.
 * Driver 1 binding: Driver 1 keeps its own roadblock machinery (struct 0x80099120: +0/+8 position, +0x1A junction, +0x1E
 * request timer, +0x20 cop respawn time while it stands, +0x24..27 counts / direction, +0x28 status 2 = standing, +0x29..
 * car record list; cars = AI records in state 9). Its state-9 handler FUN_80018550 wakes a car once it is damaged
 * (FUN_80063B74 = Driver 1's cop conversion, state 2, list count - 1, struct cleared at 0), its detection FUN_800635C0
 * treats a standing roadblock in view as CopsCanSeePlayer, and every ping-out of a state-9 car clears the struct
 * (FUN_8001A008). So the cars Driver 2 places here are made as Driver 1 roadblock cars (FUN_80016760's param 1 set-up:
 * state 9, +2 = 1, handbrake, the police model 1 / palette 1) and registered in that struct (status 2); Driver 1's own
 * request (FUN_80019314 from the felony code, on Driver 1's road map) is held off in the Driver 2 cities while this is on.
 * Host-only today (M8: NOTES 'C239'). */

#define C239_RB_ST   0x80099120u
#define C239_FREC(i) (0x80098950u + 0x50u * (uint32_t)(i))
#define C239_FCAR(k) (0x8009B0A4u + 0x18Cu * (uint32_t)(k))
#define C239_COP_MODEL 1u

struct C129Rb { int x, z, dir, row; };
extern int c129_roadblock(int px, int pz, int pdir, int reqcop, int lbody, int diff, int spare, int rnd,
                          int (*empty)(int x, int z, int r), int* locx, int* locz, struct C129Rb* out, int max);

static int c239_rb_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C239_RB"); on = !(e && *e == '0'); }   /* default ON since #91's tests (10.11.); =0 off */
    return on;
}
/* C539 (Infrastructure #185, 20.11., user probe 55: 'missions where traffic AND police chase: roadblock cop cars turn into
 * normal cars once touched'; CHI_C539, runtime, default OFF). Driver 2 main.c StepSim 'control cop roadblocks' requests a
 * roadblock only while 'copsAreInPursuit != 0 && residentCarModels[3] == 0 && gCurrentMissionNumber != 26': a mission whose
 * cop model slot 3 holds a gang / traffic model (MissionHeader->residentModels[3] != 0: M7, M9, M11, M20, M31, M33, M40) has
 * NO roadblocks in Driver 2. #91's port kept only the mission-26 half, so Driver 1 roadblock cars (police model 1) stood in
 * those missions and C518 turned each into the gang model once it woke as a pursuer. With the switch the request follows
 * Driver 2's full rule. Guest words only (PS1-native). */
static int c539_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C539"); v = e && *e == '1'; } return v; }
static int c239_log(void) { static int on = -1; if (on < 0) { const char* e = getenv("CHI_C239_LOG"); on = e && *e == '1'; } return on; }
static int32_t s239_rbCount, s239_rbDelay, s239_rbReq, s239_prevFel, s239_rbY;
static uint32_t s239_rb_fc = 0xFFFFFFFFu, s239_rb_made, s239_rb_cars, s239_rb_fail;

static int c239_empty(int x, int z, int r) {           /* objcoll.c CellEmpty at the player's level (D2 units) */
    return c237_cell_empty(x, s239_rbY, z, r);
}
/* the record back on Driver 1's free stack (as FUN_80017C50 for a car without a cop slot / roadblock state) */
static void c239_rec_free(uint32_t r) {
    uint32_t rec = C239_FREC(r), n = psx_mod_read_word(0x80096FC4u);
    psx_mod_write_byte(rec + 1u, 0); psx_mod_write_byte(rec + 8u, 0);
    if (n) { psx_mod_write_word(0x80096FC4u, n - 1u); psx_mod_write_byte(0x80099AF0u + n - 1u, (uint8_t)r); }
}
/* CreateStationaryCivCar for a roadblock car (FUN_80016760 with param 1): a free record from Driver 1's stack (none -> -1,
 * as Driver 2's slot search), car struct from car 0's as the template (u2_create_car, C204 leave_taken), clean dents,
 * placed by c3_place on the road's Driver 2 level (C285), record state 9. Returns the record index. */
static int c239_make_car(int32_t x2, int32_t z2, int32_t dir, int32_t vy2) {
    uint32_t n = psx_mod_read_word(0x80096FC4u);
    if (n >= 22u) return -1;
    uint32_t r = psx_mod_read_byte(0x80099AF0u + n);
    if (r >= 22u || psx_mod_read_byte(C239_FREC(r) + 1u)) return -1;
    psx_mod_write_word(0x80096FC4u, n + 1u);
    uint32_t k = r + 1u, rec = C239_FREC(r), car = C239_FCAR(k), tpl = C239_FCAR(0);
    for (uint32_t i = 0; i < 0x18Cu; i += 4u) psx_mod_write_word(car + i, psx_mod_read_word(tpl + i));
    psx_mod_write_byte(car + 0u, (uint8_t)k); psx_mod_write_byte(car + 1u, 0); psx_mod_write_byte(car + 2u, (uint8_t)C239_COP_MODEL);
    psx_mod_write_byte(car + 3u, 0);
    psx_mod_write_word(car + 0x100u, 0); psx_mod_write_word(car + 0x188u, 0);
    for (uint32_t i = 0x114u; i < 0x12Cu; i += 4u) psx_mod_write_word(car + i, 0);   /* damage zones */
    psx_mod_write_half(car + 0x17Cu, 0);                                               /* totalDamage: asleep */
    uint32_t mdl = psx_mod_read_word(0x800A1AB0u + 4u * C239_COP_MODEL), nv = 0, vp = 0;
    if (mdl && mdl < 0x00200000u) mdl |= 0x80000000u;
    if (mdl >> 24 == 0x80u || mdl >> 24 == 0x9Fu) { nv = psx_mod_read_half(mdl + 0xCu); vp = psx_mod_read_word(mdl + 0x10u); if (nv > 128u) nv = 128u; }
    if (vp && vp < 0x00200000u) vp |= 0x80000000u;
    for (uint32_t i = 0; i < 128u; i++) {                   /* dents: the clean vertices */
        uint32_t a = 0x800B09BCu + 0x400u * k + 8u * i;
        if (i < nv && (vp >> 24 == 0x80u || vp >> 24 == 0x9Fu)) { psx_mod_write_word(a, psx_mod_read_word(vp + 8u * i)); psx_mod_write_word(a + 4u, psx_mod_read_word(vp + 8u * i + 4u)); }
        else { psx_mod_write_word(a, 0); psx_mod_write_word(a + 4u, 0); }
    }
    for (uint32_t i = 0; i < 0x96u; i++) psx_mod_write_byte(0x800AF97Au + 0x96u * k + i, 0);
    for (uint32_t i = 0; i < 0x50u; i += 4u) psx_mod_write_word(rec + i, 0);
    psx_mod_write_byte(rec + 0u, (uint8_t)r);
    psx_mod_write_byte(rec + 0xBu, 0xFFu);
    psx_mod_write_byte(rec + 0x10u, (uint8_t)C239_COP_MODEL); psx_mod_write_byte(rec + 0x11u, 1u);
    psx_mod_write_word(rec + 0x28u, 0xFFFFFFFFu);
    psx_mod_write_word(rec + 0x40u, 0x7FFFFFFFu); psx_mod_write_word(rec + 0x44u, 0x7FFFFFFFu);
    c3_place(car, c3_d1(x2, 0), c3_d1(z2, 1), dir, vy2);
    psx_mod_write_word(car + 0xFCu, 1u);                    /* handbrake (FUN_80016760: +0xFC = 1) */
    psx_mod_write_word(rec + 0x48u, (uint32_t)((int32_t)psx_mod_read_word(car + 0x18u) / 1500));
    psx_mod_write_word(rec + 0x4Cu, (uint32_t)((int32_t)psx_mod_read_word(car + 0x20u) / 1500));
    psx_mod_write_byte(rec + 2u, 1u);
    psx_mod_write_byte(rec + 1u, 9u);                       /* Driver 1's roadblock car (FUN_80018550) */
    return (int)r;
}
/* QuickBuildingCollisionCheck (approximation): the car's four corners + centre against the scenery boxes (CellEmpty) */
static int c239_car_clear(uint32_t r, int32_t x2, int32_t z2, int32_t dir) {
    int32_t hx = 186, hz = 520;
    c3_box(r + 1u, C239_FCAR(r + 1u), &hx, &hz);
    double sx = hx / 1.32, sz = hz / 1.32, s = s_d2sf_sin[dir & 4095] / 4096.0, c = s_d2sf_cos[dir & 4095] / 4096.0;
    static const int8_t cn[5][2] = { { 0, 0 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    for (int i = 0; i < 5; i++) {
        double ax = cn[i][0] * sx, az = cn[i][1] * sz;
        int32_t px = x2 + (int32_t)lround(ax * c + az * s), pz = z2 + (int32_t)lround(-ax * s + az * c);
        if (!c237_cell_empty(px, s239_rbY, pz, 20)) return 0;
    }
    return 1;
}
static void c239_rb_struct_clear(void) {               /* FUN_8001A008 */
    psx_mod_write_byte(C239_RB_ST + 0x28u, 0); psx_mod_write_half(C239_RB_ST + 0x1Au, 0xFFFFu);
    psx_mod_write_byte(C239_RB_ST + 0x24u, 0); psx_mod_write_byte(C239_RB_ST + 0x25u, 0); psx_mod_write_byte(C239_RB_ST + 0x26u, 0);
}
static void c239_create_roadblock(int32_t px2, int32_t pz2, int32_t pdir, int diff, uint32_t fc) {
    int32_t hz = 520;                                       /* the police model's car-car box half length (CBXT) */
    {   int16_t bz = (int16_t)psx_mod_read_half(CBXT + 8u * C239_COP_MODEL + 2u); if (bz > 0) hz = bz; }
    int lbody = (int)lround(hz / 1.32);                     /* car_cosmetics[3].colBox.vz (D2 units) */
    uint32_t used = psx_mod_read_word(0x80096FC4u);
    int spare = (int)(22u - used) + 2, rnd = c129_random2(s_c3_cam), lx = 0, lz = 0;
    struct C129Rb cars[16];
    int n = c129_roadblock(px2, pz2, pdir, 0, lbody, diff, spare, rnd, c239_empty, &lx, &lz, cars, 16);
    if (n <= 0) {                                         /* no road / too short: Driver 2 tries again next frame */
        if (c239_log() && (fc % 30u) == 0u)
            fprintf(stdout, "driver.chicago: C239 rb f%u no spot (%d) at D2 (%d %d)\n", (unsigned)fc, n, lx, lz);
        s239_rb_fail++;
        if (n < 0) return;
    }
    uint8_t list[16]; int nl = 0;
    for (int i = 0; i < n; i++) {
        int vy = INT32_MIN, t = 0;
        if (c285_ric_y(cars[i].x, cars[i].z, &t) >= 0) vy = t;
        int r = c239_make_car(cars[i].x, cars[i].z, cars[i].dir, vy);
        if (r < 0) break;                                   /* no free record: noMoreCars */
        if (!c239_car_clear((uint32_t)r, cars[i].x, cars[i].z, cars[i].dir)) {   /* QuickBuildingCollisionCheck -> PingOutCar */
            c239_rec_free((uint32_t)r);
            continue;
        }
        list[nl++] = (uint8_t)r;
        /* PingOutCar every other car within 600 (traffic without a cop slot; mission / parked cars and the player stay) */
        int32_t cx = c3_d1(cars[i].x, 0), cz = c3_d1(cars[i].z, 1);
        for (uint32_t j = 0; j < 22u; j++) {
            uint32_t rj = C239_FREC(j), st = psx_mod_read_byte(rj + 1u);
            if ((int)j == r || (st != 2u && st != 3u && st != 10u) || psx_mod_read_byte(rj + 5u) || psx_mod_read_byte(rj) != j) continue;
            int64_t dx = (int32_t)psx_mod_read_word(C239_FCAR(j + 1u) + 0x18u) - cx, dz = (int32_t)psx_mod_read_word(C239_FCAR(j + 1u) + 0x20u) - cz;
            if (dx * dx + dz * dz < 792LL * 792LL) c239_rec_free(j);
        }
    }
    s239_rbReq = 0;
    s239_rbDelay = (int32_t)((diff == 0 ? 1500 : diff == 1 ? 1000 : 800) + (rnd & 0xFF));
    s239_rbCount = s239_rbDelay;
    if (nl) {                                               /* Driver 1's roadblock struct: standing (status 2) */
        psx_mod_write_word(C239_RB_ST + 0u, (uint32_t)c3_d1(lx, 0)); psx_mod_write_word(C239_RB_ST + 8u, (uint32_t)c3_d1(lz, 1));
        psx_mod_write_half(C239_RB_ST + 0x1Au, 0u);
        psx_mod_write_half(C239_RB_ST + 0x1Eu, 0x1C2u);
        psx_mod_write_word(C239_RB_ST + 0x20u, psx_mod_read_word(0x80096E64u));   /* Driver 2: the normal cop respawn time */
        psx_mod_write_byte(C239_RB_ST + 0x24u, (uint8_t)nl); psx_mod_write_byte(C239_RB_ST + 0x25u, 0);
        psx_mod_write_byte(C239_RB_ST + 0x26u, (uint8_t)nl); psx_mod_write_byte(C239_RB_ST + 0x27u, 0);
        for (int i = 0; i < nl; i++) psx_mod_write_byte(C239_RB_ST + 0x29u + (uint32_t)i, list[i]);
        psx_mod_write_byte(C239_RB_ST + 0x28u, 2u);
        s239_rb_made++; s239_rb_cars += (uint32_t)nl;
    }
    if (c239_log())
        fprintf(stdout, "driver.chicago: C239 rb made f%u: %d of %d cars at D2 (%d %d), player D2 (%d %d) dir %d, next delay %d\n",
                (unsigned)fc, nl, n, lx, lz, (int)px2, (int)pz2, (int)pdir, (int)s239_rbDelay);
}
/* once per game frame from c129_timestep_entry (after the spawns, before the physics) */
static void c239_rb_frame(void) {
    if (!c239_rb_on()) return;
    int city = c129_mode() == 1 ? c129_city_sync() : -1;
    if (city < 0 || !s_d2sf || s_d2sf_scale <= 0 || !chicago_active()) { s239_rb_fc = 0xFFFFFFFFu; return; }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s239_rb_fc) return;
    int diff = (int)psx_mod_read_word(0x80096870u); if (diff < 0 || diff > 2) diff = 1;
    if (s239_rb_fc == 0xFFFFFFFFu || fc < s239_rb_fc) {   /* level (re)start / replay / rewind: InitCivCars */
        s239_rbReq = 0;
        s239_rbDelay = (int32_t)((diff == 0 ? 1500 : diff == 1 ? 1000 : 800) + (c129_random2(s_c3_cam) & 0xFF));
        s239_rbCount = s239_rbDelay;
        s239_prevFel = (int16_t)psx_mod_read_half(0x80097708u);
    }
    s239_rb_fc = fc;
    {   /* test aid CHI_C239_TESTFEL=N: the felony held at N from the level's first frame (replay-safe, unlike a runner poke) */
        static int tf = -1; if (tf < 0) { const char* e = getenv("CHI_C239_TESTFEL"); tf = e ? (int)strtol(e, NULL, 0) : 0; }
        if (tf > 0 && psx_mod_read_half(0x80097708u) != (uint16_t)tf) psx_mod_write_half(0x80097708u, (uint16_t)tf);
    }
    int32_t fel = (int16_t)psx_mod_read_half(0x80097708u);
    if (s239_prevFel <= 1318 && fel > 1318)                 /* NoteFelony: the felony rose above the roadblock minimum */
        s239_rbCount = (int32_t)((diff == 0 ? 1500 : diff == 1 ? 1000 : 800) + (c129_random2(s_c3_cam) & 0xFF));
    s239_prevFel = fel;
    /* Driver 1's own request (FUN_80019314 on Driver 1's road map) held off: its timer kept running while none stands */
    if ((int16_t)psx_mod_read_half(C239_RB_ST + 0x1Au) == -1) psx_mod_write_half(C239_RB_ST + 0x1Eu, 0x1C2u);
    int nrb = 0;
    for (uint32_t r = 0; r < 22u; r++) if (psx_mod_read_byte(C239_FREC(r) + 1u) == 9u) nrb++;
    int inpursuit = (int32_t)psx_mod_read_word(0x8009770Cu) > 0 && fel > 658;
    int mission26 = s_u2_run && s_u2.magic == U2_MAGIC && s_u2.mission == 26;
    if (fel <= 1318 || nrb) { if (s239_rbCount) s239_rbCount--; }
    else if (s239_rbCount) s239_rbCount--;
    else if (inpursuit && !mission26 &&
             !(c539_on() && s_u2_run && s_u2.magic == U2_MAGIC && u2_hdr(&s_u2)[H_RES3] > 0)) s239_rbReq = 1;   /* C539: D2's residentCarModels[3] == 0 */
    if (nrb) s239_rbCount = s239_rbDelay;
    uint32_t used = psx_mod_read_word(0x80096FC4u);
    if (s239_rbReq && !nrb && 22 - (int)used > 4 && psx_mod_read_word(0x800976F8u)) {
        uint32_t pc = C239_FCAR(0);
        int32_t px2 = c3_d2((int32_t)psx_mod_read_word(pc + 0x18u), 0), pz2 = c3_d2((int32_t)psx_mod_read_word(pc + 0x20u), 1);
        s239_rbY = (int32_t)lround((int32_t)psx_mod_read_word(pc + 0x1Cu) * 65536.0 / (double)s_d2sf_scale);
        c239_create_roadblock(px2, pz2, (int32_t)(psx_mod_read_word(pc + 0xF8u) & 4095u), diff, fc);
    }
    if (c239_log() && (fc % 150u) == 0u)
        fprintf(stdout, "driver.chicago: C239 rb f%u fel %d count %d delay %d req %d standing %d pursuit %d used %u made %u cars %u\n",
                (unsigned)fc, (int)fel, (int)s239_rbCount, (int)s239_rbDelay, (int)s239_rbReq, nrb, inpursuit, (unsigned)used,
                (unsigned)s239_rb_made, (unsigned)s239_rb_cars);
}
