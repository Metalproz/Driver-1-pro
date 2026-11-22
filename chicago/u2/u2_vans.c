/* C316 (Infrastructure #98, user probe 46: "during mission 7 there are vans that are supposed to drive up and render when the
 * player gets close to an area where they can drive through - implement that logic from driver 2").
 * #included by u2_plugin.c after u2_trucks.c. CHI_U2_VANS=0 = off (default ON inside CHI_U2 since runner c316_m7, 10.11.).
 *
 * Driver 2 (REDRIVER2 mission.c MRProcessTarget, Target_Car, "make Caine's Compound vans moving"): a pinged-in car target of
 * type 1 with maxDistance != 0 whose 2D distance to the player drops below maxDistance (M7: T1..T7, model 4, 5000 / 6000)
 * is pinged out and re-created by civ_ai.c CreateCivCarWotDrivesABitThenStops(direction, position, model, palette): a
 * civilian at the same place and heading that starts at EVENT_CAR_SPEED 60 (linearVelocity = 60 x RSIN / RCOS), maxSpeed 60,
 * control STOP_AT_NODE at DistanceTriggerCarMoves 5000 ahead: CivAccelTrafficRules' THRUST_STOP_AT_NODE drives at
 * properVel = velRatio x (distToNode - 100 + 100), velRatio = 60 x 4096 / (5000 - 3 x colBox.vz), and stops (thrust STOP)
 * once distToNode < 132. The core (u2_core.c) reports it as U2_NOTE_UNSUPPORTED b = 5 (and clears maxDistance, as D2).
 *
 * Ours: the target's parked Driver 1 car (the binding's record, held parked by u2_rec_reserved) is moved along its heading
 * every game frame by that speed law (no road: the vans stand in Caine's yard, Driver 1's civilian AI only drives lanes), with
 * its velocity words set so collisions see a moving car; at the stop it is left parked at rest. State in U2State (guest
 * mirror: rewind / replays / save states). PS1-native (integer, guest words). */
#define U2_VAN_DIST   5000      /* civ_ai.c DistanceTriggerCarMoves */
#define U2_VAN_SPEED  60        /* civ_ai.c EVENT_CAR_SPEED (D2 units per frame) */
#define U2_VAN_COLVZ  480       /* the van's colBox.vz (D2 car cosmetics; half length, a typical van) */
static int u2_vans_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_U2_VANS"); v = !(e && *e == '0'); }   /* default ON (inside CHI_U2) since #98's runner c316_m7 */
    return v;
}
static int c386_on(void);                 /* C389 (#125, u2_c386.c): CHI_C386 = the vans are real cars driven by controls */
static void c386_van_start(int i);
/* U2_NOTE_UNSUPPORTED (target ti, 5): CreateCivCarWotDrivesABitThenStops for the target's car */
static void u2_van_start(int ti) {
    if (!u2_vans_on() || ti < 0 || ti >= U2_MAX_TARGETS || s_u2.van_n >= 8) return;
    int32_t* t = u2_tgt(&s_u2, ti);
    int k = t[T_D6];
    if (t[T_TYPE] != TGT_CAR || k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return;
    uint32_t car = U2_CAR(k);
    int32_t* v = s_u2.van[s_u2.van_n++];
    v[0] = k;
    v[1] = u2_to_d2((int32_t)psx_mod_read_word(car + 0x18u), 0);
    v[2] = u2_to_d2((int32_t)psx_mod_read_word(car + 0x20u), 1);
    v[3] = (int32_t)(psx_mod_read_word(car + 0xF8u) & 4095u);   /* cp->hd.direction (the parked target's rotation) */
    v[4] = 0;                                                      /* distance driven, D2 units x 16 */
    v[5] = 1;                                                      /* 1 driving, 2 stopped */
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d van T%d (car %d) drives a bit then stops: D2 (%d, %d) dir %d\n",
                          (int)s_u2.frame, ti, k, (int)v[1], (int)v[2], (int)v[3]);
    if (c386_on()) c386_van_start(s_u2.van_n - 1);           /* C389 (#125): a real car with the civilian's controls */
}
/* every game frame after the mission frame (u2_frame_entry) */
static void u2_vans_frame(void) {
    if (!u2_vans_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    for (int i = 0; i < s_u2.van_n && i < 8; i++) {
        int32_t* v = s_u2.van[i];
        int k = v[0];
        if (v[5] != 1) continue;
        if (s_u2.c386_van[i]) continue;                           /* C389 (#125): driven by u2_c386.c */
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) { v[5] = 2; continue; }   /* gone / taken (C204 frees the record) */
        int32_t rem16 = U2_VAN_DIST * 16 - v[4];
        int32_t sp16 = 0;                                         /* this frame's distance, D2 units x 16 */
        if (rem16 >= 132 * 16) {
            /* properVel = velRatio x distToNode, velRatio = 60 x 4096 / (5000 - 3 colBox.vz); capped at maxSpeed 60 */
            sp16 = (int32_t)((int64_t)U2_VAN_SPEED * rem16 / (U2_VAN_DIST - 3 * U2_VAN_COLVZ));
            if (sp16 > U2_VAN_SPEED * 16) sp16 = U2_VAN_SPEED * 16;
            if (sp16 < 16) sp16 = 16;
            if (sp16 > rem16) sp16 = rem16;
        }
        uint32_t car = U2_CAR(k);
        int32_t dir = v[3] & 4095, s = s_d2sf_sin[dir], c = s_d2sf_cos[dir];
        v[4] += sp16;
        int32_t x2 = v[1] + (int32_t)(((int64_t)v[4] * s) >> 16), z2 = v[2] + (int32_t)(((int64_t)v[4] * c) >> 16);   /* /16 /4096 */
        int32_t x1 = u2_to_d1(x2, 0), z1 = u2_to_d1(z2, 1);
        psx_mod_write_word(car + 0x18u, (uint32_t)x1); psx_mod_write_word(car + 0x20u, (uint32_t)z1);
        psx_mod_write_word(car + 0x24u, (uint32_t)(x1 << 4)); psx_mod_write_word(car + 0x2Cu, (uint32_t)(z1 << 4));
        psx_mod_write_word(car + 0xC8u, (uint32_t)x1); psx_mod_write_word(car + 0xD0u, (uint32_t)z1);
        /* linearVelocity (Driver 1: D1 units x 4096 per frame) = speed x RSIN / RCOS x scale */
        int64_t f = (int64_t)s_d2sf_scale;                       /* D2 -> D1 x 65536 */
        psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)((int64_t)sp16 * s / 16 * f / 65536));
        psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)((int64_t)sp16 * c / 16 * f / 65536));
        psx_mod_write_word(car + 0x50u, 0u);
        c129_set_yaw(car, dir);
        if (!sp16) {                                              /* THRUST_STOP: at rest where it stopped */
            v[5] = 2;
            for (uint32_t o = 0x40u; o < 0x58u; o += 4u) psx_mod_write_word(car + o, 0);
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d van car %d stopped after %d D2\n", (int)s_u2.frame, k, (int)(v[4] / 16));
        }
    }
}
