/* C268 #90: Driver 2's bombs (REDRIVER2 bomberman.c HandleThrownBombs / BombCollisionCheck / ExplosionCollisionCheck /
 * BombThePlayerToHellAndBack, job_fx.c AddExplosion / HandleExplosion), #included by u2_plugin.c after the chase section.
 * M13: the chase car (CARTARGET_FLAG_THROWS_BOMBS: mission.c gBombTargetVehicle while the target is processed) drops a bomb
 * every Random2(0) % 45 + 8 frames (the car's position, 200 up; velocity = FIXEDH(car velocity) >> 10, up by the distance to the
 * player >> 7, at most 100); a bomb falls (+10 a frame), bounces once (vy = -vy / 2) and explodes on the second landing
 * (LITTLE_BANG), or on touching any other car (40 x 40 box: BIG_BANG). An explosion (time += speed until 4096; LITTLE 192, BIG
 * 128) pushes and damages every car but the thrower whose box meets its growing square (90 + 400 x time / 4096) in the first
 * frame it meets one (then BANG_USED): the car is moved out by the penetration, DamageCar (moving cars only: speed > 9,
 * strikeVel >= 20480: (strikeVel / 300) x 1024 / 1500, max 2048, x 2 for non-players) and the impulse (strikeVel / 64 along the
 * normal). M23: the DETONATOR car (gCarWithABerm) gets the full damage and 3 bombs when the bomb countdown runs out or the
 * player dies with it (mission.c HandleTimer / CheckPlayerMiscFunctions), then the next car slot throws (gBombTargetVehicle).
 * Ours: Driver 2 units (positions / boxes from the Driver 1 cars as C129's mirror: (D1 - offset) / 1.32, y = -D1 y / 1.32,
 * ground = Driver 2's surface, c3_ground), pushes / damage written into the Driver 1 car (velocity x 1.32, damage scaled to
 * Driver 1's maximum). Not ported: the drawn bombs / explosion globes / smoke / flash / sound (no Driver 1 draw path: log
 * lines + u2_bomb_visual for an event drawer), the angular part of the impulse, bFindCollisionPoint's exact hit point (the
 * normal = explosion -> car centre, penetration = the overlap along it), damage zones / dents. A bomb from the player's own
 * car (a stolen bomb car stays gBombTargetVehicle in Driver 2) is not thrown. CHI_U2_BOMBS (runtime, default ON inside
 * CHI_U2 since #90's tests; =0 off); state in U2State (bm_*, ex_*). M8: integer state + steps (the PS1 path = Driver 2's own functions on the guest). */
static int u2_bombs_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_BOMBS"); v = !(e && *e == '0'); } return v; }   /* default ON inside CHI_U2 since #90's tests (u2_bombs), =0 off */
enum { U2BM_FLAGS, U2BM_ACTIVE, U2BM_ROT, U2BM_X, U2BM_Y, U2BM_Z, U2BM_VX, U2BM_VY, U2BM_VZ };
enum { U2EX_TIME, U2EX_TYPE, U2EX_SPEED, U2EX_X, U2EX_Y, U2EX_Z };
#define U2_BIG_BANG 0
#define U2_LITTLE_BANG 1
#define U2_BANG_USED 999
static int32_t u2_random2(int32_t cc) { return (int32_t)(((uint32_t)(cc * cc) * 0x19660Du + 0x3C6EF35Fu) >> 8) & 65535; }   /* Random2 (C129 compat) */
/* car k's Driver 2 view: centre, half length / width (colBox), direction; 0 = no car */
static int u2_bm_car(int k, int32_t* x, int32_t* y, int32_t* z, int32_t* hl, int32_t* hw, int32_t* dir) {
    if (k == 0) { if (chi_c204_u2_foot()) return 0; }
    else if (!u2_rec_live(k)) return 0;
    uint32_t a = U2_CAR(k);
    *x = c3_d2((int32_t)psx_mod_read_word(a + 0x18u), 0); *z = c3_d2((int32_t)psx_mod_read_word(a + 0x20u), 1);
    *y = (int32_t)lround(-(int32_t)psx_mod_read_word(a + 0x1Cu) / 1.32);
    int32_t bx, bz; c3_box((uint32_t)k, a, &bx, &bz);
    *hw = (int32_t)lround(bx / 1.32); *hl = (int32_t)lround(bz / 1.32);
    *dir = (int32_t)(psx_mod_read_word(a + 0xF8u) & 4095u);
    return 1;
}
/* bcollided2d for an axis-aligned square (centre ex / ez, half size r) and car box: separating axes; *nx / *nz / *pen = the
 * normal (4096, explosion -> car) and the overlap along it (bFindCollisionPoint stand-in) */
static int u2_bm_hit(int32_t ex, int32_t ez, int32_t r, int32_t cx, int32_t cz, int32_t hl, int32_t hw, int32_t dir, int32_t* nx, int32_t* nz, int32_t* pen) {
    double s = s_d2sf_sin[dir & 4095] / 4096.0, c = s_d2sf_cos[dir & 4095] / 4096.0, dx = cx - ex, dz = cz - ez, best = 1e18;
    double ax[4][2] = { { 1, 0 }, { 0, 1 }, { s, c }, { c, -s } };
    for (int i = 0; i < 4; i++) {
        double ux = ax[i][0], uz = ax[i][1];
        double rc = fabs(ux * s + uz * c) * hl + fabs(ux * c - uz * s) * hw, rs = (fabs(ux) + fabs(uz)) * r;
        double ov = rc + rs - fabs(ux * dx + uz * dz);
        if (ov <= 0) return 0;
        if (ov < best) best = ov;
    }
    double d = sqrt(dx * dx + dz * dz);
    if (d < 1) { dx = s; dz = c; d = 1; }
    if (nx) { *nx = (int32_t)lround(dx / d * 4096); *nz = (int32_t)lround(dz / d * 4096); *pen = (int32_t)lround(best); }
    return 1;
}
static void u2_bomb_visual(int what, int32_t x, int32_t y, int32_t z) {   /* hook for an event drawer (#89); log for now */
    static const char* nm[] = { "BIG_BANG", "LITTLE_BANG", "bomb thrown", "bomb bounced" };
    if (u2_log() && what >= 0 && what < 4) fprintf(stdout, "driver.chicago: U2 f%d %s at D2 (%d, %d, %d)\n", (int)s_u2.frame, nm[what], (int)x, (int)y, (int)z);
    if (what == U2_BIG_BANG || what == U2_LITTLE_BANG) {
        u2e2_bang(x, y, z, 0);                               /* #89 r3: Driver 1 fire / smoke / debris particles */
        static int c585 = -1;
        if (c585 < 0) { const char* e = getenv("CHI_C585"); c585 = e && *e == '1'; }
        if (c585) {                                          /* C585 (#184): bomberman.c AddFlash - only within 2500 of the player */
            int32_t px = c3_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), 0), pz = c3_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x20u), 1);
            int32_t d = (int32_t)lround(hypot((double)(x - px), (double)(z - pz)));
            s_u2e2_fx_flash = d < 2500 ? 150 - d / 20 : 0;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C585 f%d bang %d from the player: flash %d\n", (int)s_u2.frame, (int)d, (int)s_u2e2_fx_flash);
        }
        c791_bang(x, y, z, what);                            /* C791 (#310): M23 = gamesnd.c ExplosionSound's mission sample (CHI_C791) */
    }
}
static void u2_add_explosion(int32_t x, int32_t y, int32_t z, int type) {   /* job_fx.c AddExplosion */
    int i = 0;
    while (i < 5 && s_u2.ex[i][U2EX_SPEED] != 0) i++;   /* (InitExObjects: time -1; ours: speed 0 = free, a zeroed state) */
    if (i >= 5) i = 4;                                       /* (Driver 2 writes one past the table; ours: the last) */
    int32_t* e = s_u2.ex[i];
    e[U2EX_TIME] = 0; e[U2EX_TYPE] = type; e[U2EX_X] = x; e[U2EX_Y] = y; e[U2EX_Z] = z;
    e[U2EX_SPEED] = type == U2_LITTLE_BANG ? 192 : 128;
    u2_bomb_visual(type, x, y, z);
}
static int32_t* u2_new_bomb(void) {
    int32_t* b = s_u2.bm[s_u2.bm_cur];
    s_u2.bm_cur = (s_u2.bm_cur + 1) % 5;
    memset(b, 0, 9 * sizeof(int32_t));
    b[U2BM_FLAGS] = 1; b[U2BM_ACTIVE] = 1;
    return b;
}
/* BombThePlayerToHellAndBack(car) */
static void u2_bomb_berm(int k) {
    if (!u2_bombs_on() || k < 0) return;
    int32_t x, y, z, hl, hw, dir;
    if (!u2_bm_car(k, &x, &y, &z, &hl, &hw, &dir)) return;
    psx_mod_write_half(U2_CAR(k) + 0x17Cu, psx_mod_read_half(U2_MAXDMG));   /* totalDamage = MaxPlayerDamage[0] */
    static const int32_t off[3][2] = { { 0, 0 }, { 170, 73 }, { -109, -147 } };
    for (int i = 0; i < 3; i++) { int32_t* b = u2_new_bomb(); b[U2BM_X] = x + off[i][0]; b[U2BM_Y] = y; b[U2BM_Z] = z + off[i][1]; }
    int n = k;                                               /* gBombTargetVehicle = &car_data[(car + 1) % maxCivCars] */
    for (int j = 1; j <= U2_NTRAFFIC; j++) { int q = (k + j) % (U2_NTRAFFIC + 1); if (q >= 1 && u2_rec_live(q)) { n = q; break; } }
    s_u2.bm_car = n + 1;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d bomb car %d blown up (3 bombs), next thrower car %d\n", (int)s_u2.frame, k, n);
}
/* ExplosionCollisionCheck for a car (BIG / LITTLE_BANG): 1 = it met the car */
/* C531 (#184 round 2, user: 'cars slung'): bomberman.c ExplosionCollisionCheck's full impulse. bFindCollisionPoint's contact =
 * the car-box point nearest the explosion centre (normal = explosion -> that point, so an off-centre hit has a lever across the
 * normal), lever = (hit - car, 60, hit - car), displacement = FIXEDH((lever.x^2 + lever.z^2 - (lever.n)^2) x twistRateY) + 4096,
 * denom = (strikeVel x 4096 / displacement) >> 6, pointVel = denom x (n >> 6): linearVelocity += pointVel (x 1.32 for Driver 1's
 * world), aacc += lever x pointVel -> Driver 1's angularVelocity (+0x4C / +0x50 / +0x54; handling.c adds aacc to it once).
 * twistRateY = Driver 2's: regular car 224; Driver 1 model with a C165 TWST entry (0x800937B0, model & 7): (110 + dy) x 224 / 110. */
static int c531_on(void);
static int64_t c531_fx(int64_t v) { return (v + 2048) >> 12; }
static void c531_impulse(int k, uint32_t a, const int32_t* e, int32_t cx, int32_t cz, int32_t hl, int32_t hw, int32_t dir, int32_t strike) {
    double s = s_d2sf_sin[dir & 4095] / 4096.0, c = s_d2sf_cos[dir & 4095] / 4096.0;
    double dx = e[U2EX_X] - cx, dz = e[U2EX_Z] - cz;
    double lf = dx * s + dz * c, ls = dx * c - dz * s;
    if (lf > hl) lf = hl; if (lf < -hl) lf = -hl;
    if (ls > hw) ls = hw; if (ls < -hw) ls = -hw;
    double hx = cx + lf * s + ls * c, hz = cz + lf * c - ls * s;
    double ux = hx - e[U2EX_X], uz = hz - e[U2EX_Z], ul = sqrt(ux * ux + uz * uz);
    if (ul < 1) { ux = cx - e[U2EX_X]; uz = cz - e[U2EX_Z]; ul = sqrt(ux * ux + uz * uz); }
    if (ul < 1) { ux = s; uz = c; ul = 1; }
    int64_t nx = lround(ux / ul * 4096), nz = lround(uz / ul * 4096);
    int64_t l0 = lround(hx - cx), l1 = 60, l2 = lround(hz - cz);
    int m = psx_mod_read_byte(a + 2u) & 7;
    int64_t tw = (110 + (int16_t)psx_mod_read_half(0x800937B0u + 4u * (uint32_t)m)) * 224 / 110;
    if (tw < 16) tw = 16;
    int64_t ldn = c531_fx(l0 * nx + l2 * nz);
    int64_t disp = c531_fx(((l0 * l0 + l2 * l2) - ldn * ldn) * tw) + 4096;
    int64_t denom = strike < 0x7f001 ? ((int64_t)strike * 4096) / disp : ((int64_t)strike / disp) * 4096;
    denom >>= 6;
    int64_t pv0 = denom * (nx >> 6), pv2 = denom * (nz >> 6);
    psx_mod_write_word(a + 0x40u, (uint32_t)((int32_t)psx_mod_read_word(a + 0x40u) + (int32_t)llround(pv0 * 1.32)));
    psx_mod_write_word(a + 0x48u, (uint32_t)((int32_t)psx_mod_read_word(a + 0x48u) + (int32_t)llround(pv2 * 1.32)));
    int64_t aa[3] = { c531_fx(l1 * pv2), c531_fx(l2 * pv0) - c531_fx(l0 * pv2), -c531_fx(l1 * pv0) };
    for (int i = 0; i < 3; i++)
        psx_mod_write_word(a + 0x4Cu + 4u * (uint32_t)i, (uint32_t)((int32_t)psx_mod_read_word(a + 0x4Cu + 4u * (uint32_t)i) + (int32_t)aa[i]));
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C531 f%d car %d slung: strike %d, lever (%d, %d), twist %d, displacement %d, velocity +(%d, %d), spin +(%d, %d, %d)\n",
                          (int)s_u2.frame, k, (int)strike, (int)l0, (int)l2, (int)tw, (int)disp, (int)pv0, (int)pv2, (int)aa[0], (int)aa[1], (int)aa[2]);
}
static int u2_ex_car(int k, const int32_t* e) {
    int32_t x, y, z, hl, hw, dir;
    if (!u2_bm_car(k, &x, &y, &z, &hl, &hw, &dir)) return 0;
    int32_t frames = e[U2EX_TIME] / e[U2EX_SPEED], life = 4096 / e[U2EX_SPEED];
    int32_t r = e[U2EX_TYPE] <= U2_LITTLE_BANG ? 90 + (frames * 400) / life : 0;
    int32_t nx, nz, pen;
    if (!u2_bm_hit(e[U2EX_X], e[U2EX_Z], r, x, z, hl, hw, dir, &nx, &nz, &pen)) return 0;
    uint32_t a = U2_CAR(k);
    /* moved out by the penetration */
    int32_t mx = (int32_t)lround((double)pen * nx / 4096.0 * 1.32), mz = (int32_t)lround((double)pen * nz / 4096.0 * 1.32);
    int32_t x1 = (int32_t)psx_mod_read_word(a + 0x18u) + mx, z1 = (int32_t)psx_mod_read_word(a + 0x20u) + mz;
    psx_mod_write_word(a + 0x18u, (uint32_t)x1); psx_mod_write_word(a + 0x20u, (uint32_t)z1);
    psx_mod_write_word(a + 0x24u, (uint32_t)(x1 << 4)); psx_mod_write_word(a + 0x2Cu, (uint32_t)(z1 << 4));
    int32_t strike = e[U2EX_TYPE] == U2_LITTLE_BANG ? 0x32000 - (frames * 0x32000) / life : e[U2EX_TYPE] == U2_BIG_BANG ? 0x32000 : 0;
    int32_t dmg = 0;
    if (strike > 0) {
        int32_t speed = (int32_t)lround((int32_t)psx_mod_read_word(a + 0x108u) / 1.32);
        if (strike >= 20480 && speed > 9) {                  /* DamageCar -> ApplyDamage */
            int32_t sv = strike > 2048000 ? 2048000 : strike;
            dmg = ((sv / 300) * 1024) / 1500; if (dmg > 2048) dmg = 2048;
            if (k != 0 && !u2_is_lead(k)) dmg *= 2;          /* (player / lead: x gPlayerDamageFactor = 1) */
            uint32_t mxd = psx_mod_read_half(U2_MAXDMG);
            int32_t d1 = (int32_t)psx_mod_read_half(a + 0x17Cu) + (s_u2.max_damage > 0 ? (int32_t)((int64_t)dmg * mxd / s_u2.max_damage) : 0);
            psx_mod_write_half(a + 0x17Cu, (uint16_t)(d1 > 0xFFFF ? 0xFFFF : d1));
        }
        if (c531_on()) { c531_impulse(k, a, e, x, z, hl, hw, dir, strike); }
        else {
        int32_t denom = strike >> 6;                         /* (strikeVel x 4096 / displacement) >> 6, displacement ~ 4096 */
        int32_t pvx = denom * (nx >> 6), pvz = denom * (nz >> 6);
        psx_mod_write_word(a + 0x40u, (uint32_t)((int32_t)psx_mod_read_word(a + 0x40u) + (int32_t)lround(pvx * 1.32)));
        psx_mod_write_word(a + 0x48u, (uint32_t)((int32_t)psx_mod_read_word(a + 0x48u) + (int32_t)lround(pvz * 1.32)));
        }
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d explosion (type %d, r %d) hit car %d: pushed %d, damage +%d\n", (int)s_u2.frame,
                          (int)e[U2EX_TYPE], (int)r, k, (int)pen, (int)dmg);
    return 1;
}
/* C531 (Infrastructure #184, 20.11., user probe 55 'Hijack the truck' = Havana's explosives truck (MISSIONS.BLK: only M13 'Stop
 * the truck' T2 has CARTARGET_FLAG_THROWS_BOMBS; M11's truck has none): 'bombs dropped from the back of the truck, explode after a
 * while, fling nearby cars (not the truck) -> Driver 2's exact behaviour'). #90 ported HandleThrownBombs / ExplosionCollisionCheck
 * but drew no bomb (only the explosion particles): the player saw cars thrown by nothing. CHI_C531=1 (runtime, default OFF):
 * (1) bomberman.c DrawThrownBombs - every live bomb (flags & 1) is drawn with the level's own BOMB model (Havana model 1443 =
 * main.c gBombModel = FindModelPtrWithName("BOMB")) through C240's event records 8..12 (Driver 1's event drawer, as #89's
 * helicopter), turned RotMatrixY(rot_speed x active x 3) and RotMatrixZ(rot_speed x active) as Driver 2; (2) mission.c clears
 * gBombTargetVehicle when the chase ends (gInGameChaseActive 0, line 2241) or its hit budget is used up (2340): ours kept
 * throwing from the released / stolen truck's slot (now: no thrower once the chase stream is no longer running). PS1 path: the
 * records are guest data (C240's block); host-only part = C240's existing record hook (M8 note C240). */
static int c531_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C531"); v = e && *e == '1'; } return v; }
#define C531_REC0 8                                   /* (records 0..7 = u2_trucks.c: hidden every frame outside M7) */
/* C615 (Infrastructure #198 round 3, user probe 56 F29 'the last mission's helicopter has no textures'): C531's loop below
 * cleared records 8..12 every frame in EVERY city while no bomb was live, but those records are shared: u2_events2.c sets
 * Vegas' train (record 8), Rio's detonators / BOAT01 (9..11) and the M40 helicopter (12) there before this runs -> since probe
 * 55 (C531 on) the helicopter and Rio's boat were wiped each frame before Driver 1's DrawEvents saw them (only the helicopter's
 * smoke was left = the grey blob of the user's snap). Bisected: probe-56 env minus #184's switches -> drawn, minus CHI_C531
 * alone -> drawn. CHI_C615=1 (runtime, default OFF): C531 clears only the records it set itself (a bit per slot). */
static int c615_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C615"); v = e && *e == '1'; } return v; }
static uint32_t s531_own;                             /* C615: slots C531 holds a bomb in */
static int c531_wanted(void) {
    if (!c531_on() || !u2_bombs_on() || !s_u2_run || s_u2.magic != U2_MAGIC || !s_u2.active) return 0;
    if (s_u2.bm_car) return 1;
    for (int i = 0; i < 5; i++) if (s_u2.bm[i][U2BM_FLAGS] & 1) return 1;
    return 0;
}
static void c531_draw(void) {
    if (!c531_on()) return;
    if (!s240_installed) {
        static int told0;
        if (u2_log() && c531_wanted() && !told0++) fprintf(stdout, "driver.chicago: U2 C531 f%d C240 records not installed\n", (int)s_u2.frame);
        return;
    }
    uint32_t mdl = u2e2_city() == 1 ? u2e2_model_ok(1443u) : 0;
    static int told;
    if (!mdl && u2_log() && c531_wanted() && !told++) fprintf(stdout, "driver.chicago: U2 C531 f%d no resident BOMB model (1443): bombs not drawn\n", (int)s_u2.frame);
    for (int i = 0; i < 5; i++) {
        const int32_t* b = s_u2.bm[i];
        int slot = C531_REC0 + i;
        if (!mdl || !(b[U2BM_FLAGS] & 1)) {
            if (!c615_on() || (s531_own & (1u << i))) c240_extra_set(slot, 0u, 0, 0, 0, 0, 0u);   /* C615: only its own record */
            s531_own &= ~(1u << i);
            continue;
        }
        s531_own |= 1u << i;
        int32_t ay = (b[U2BM_ROT] * b[U2BM_ACTIVE] * 3) & 4095, az = (b[U2BM_ROT] * b[U2BM_ACTIVE]) & 4095;
        c240_extra_set(slot, mdl, u2_to_d1(b[U2BM_X], 0), (int32_t)(((int64_t)b[U2BM_Y] * s_d2sf_scale) >> 16), u2_to_d1(b[U2BM_Z], 1), ay, 1443u);
        if (slot < s240_nextra) psx_mod_write_half(s240_rec_addr + C240_EV_SIZE * (uint32_t)(s240_nev + slot) + 0x24u, (uint16_t)az);
        if (u2_log() && (b[U2BM_ACTIVE] == 2 || b[U2BM_ACTIVE] == 6))
            fprintf(stdout, "driver.chicago: U2 C531 f%d bomb %d drawn: record %d of %d, model %08x, D1 (%d, %d, %d)\n", (int)s_u2.frame, i, slot,
                    s240_nextra, (unsigned)mdl, (int)u2_to_d1(b[U2BM_X], 0), (int)(((int64_t)b[U2BM_Y] * s_d2sf_scale) >> 16), (int)u2_to_d1(b[U2BM_Z], 1));
    }
}
/* one game frame: HandleThrownBombs + HandleExplosion (after the mission frame, before the physics) */
static void u2_bombs_frame(void) {
    if (!u2_bombs_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    if (u2_test() && psx_mod_read_word(s_u2_guest + 0x94u) == 1u) {   /* test aid (CHI_U2_TEST, runner u2_bombs): a bomb on the */
        int32_t x, y, z, hl, hw, dir;                                     /* player's car (BombCollisionCheck -> BIG_BANG) */
        if (u2_bm_car(0, &x, &y, &z, &hl, &hw, &dir)) { int32_t* b = u2_new_bomb(); b[U2BM_X] = x; b[U2BM_Y] = y - 100; b[U2BM_Z] = z; }
        psx_mod_write_word(s_u2_guest + 0x94u, 0);
        fprintf(stdout, "driver.chicago: U2 test: bomb on the player's car\n");
    }
    if (u2_test() && psx_mod_read_word(s_u2_guest + 0x94u) == 2u) {   /* #184 C531 test aid (photos): a bomb dropped 600 above, */
        int32_t px, py, pz, phl, phw, pdir, best = -1; double bd = 1e18;   /* 260 beside the nearest car ahead of the player */
        if (u2_bm_car(0, &px, &py, &pz, &phl, &phw, &pdir)) {
            double fs = s_d2sf_sin[pdir & 4095] / 4096.0, fc = s_d2sf_cos[pdir & 4095] / 4096.0;
            for (int k = 1; k <= U2_NTRAFFIC; k++) {
                int32_t x, y, z, hl, hw, dir;
                if (k == s_u2.bm_car - 1 || !u2_bm_car(k, &x, &y, &z, &hl, &hw, &dir)) continue;   /* (not the thrower) */
                double dx = x - px, dz = z - pz, ahead = dx * fs + dz * fc, d = dx * dx + dz * dz;
                if (ahead > 600 && d < 3500.0 * 3500.0 && d < bd) { bd = d; best = k; }
            }
            if (best > 0) {
                int32_t x, y, z, hl, hw, dir; u2_bm_car(best, &x, &y, &z, &hl, &hw, &dir);
                int32_t* b = u2_new_bomb(); b[U2BM_X] = x + 260; b[U2BM_Y] = y - 600; b[U2BM_Z] = z; b[U2BM_ROT] = 20;
                fprintf(stdout, "driver.chicago: U2 test: bomb dropped beside car %d (D2 %d, %d)\n", best, (int)x, (int)z);
            } else fprintf(stdout, "driver.chicago: U2 test: no car ahead for the dropped bomb\n");
        }
        psx_mod_write_word(s_u2_guest + 0x94u, best > 0 ? 3u : 0u);   /* (3 = dropped: the runner's ack) */
    }
    if (u2_test() && psx_mod_read_word(s_u2_guest + 0x94u) == 4u) {   /* #184 C531 test aid (photos): a bomb 900 ahead of the */
        int32_t px, py, pz, phl, phw, pdir;                                   /* player's car, 450 up (its own steps from then on) */
        if (u2_bm_car(0, &px, &py, &pz, &phl, &phw, &pdir)) {
            int32_t* b = u2_new_bomb();
            b[U2BM_X] = px + (int32_t)(((int64_t)900 * s_d2sf_sin[pdir & 4095]) >> 12); b[U2BM_Z] = pz + (int32_t)(((int64_t)900 * s_d2sf_cos[pdir & 4095]) >> 12);
            b[U2BM_Y] = py - 450; b[U2BM_ROT] = 20;
            fprintf(stdout, "driver.chicago: U2 test: bomb dropped 900 ahead of the player (D2 %d, %d)\n", (int)b[U2BM_X], (int)b[U2BM_Z]);
        }
        psx_mod_write_word(s_u2_guest + 0x94u, 3u);
    }
    if (c531_on() && s_u2.bm_car && s_u2.bm_car - 1 == s_u2.cs_slot && s_u2.cs_state != 1) {   /* C531: mission.c 2241 / 2340 */
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 C531 f%d chase over: gBombTargetVehicle cleared (car %d)\n", (int)s_u2.frame, (int)s_u2.bm_car - 1);
        s_u2.bm_car = 0;
    }
    int th = s_u2.bm_car - 1;
    int32_t tx, ty, tz, thl, thw, tdir;
    if (th >= 1 && u2_bm_car(th, &tx, &ty, &tz, &thl, &thw, &tdir)) {   /* throw bombs if we have a vehicle */
        s_u2.bm_delay--;
        if (s_u2.bm_delay == -1) {
            s_u2.bm_delay = u2_random2(s_u2.frame) % 45 + 8;
            int32_t* b = u2_new_bomb();
            uint32_t a = U2_CAR(th);
            b[U2BM_X] = tx; b[U2BM_Y] = ty - 200; b[U2BM_Z] = tz;
            int32_t lvx = (int32_t)lround((int32_t)psx_mod_read_word(a + 0x40u) / 1.32), lvz = (int32_t)lround((int32_t)psx_mod_read_word(a + 0x48u) / 1.32);
            b[U2BM_VX] = ((lvx + 2048) >> 12) >> 10; b[U2BM_VZ] = ((lvz + 2048) >> 12) >> 10;
            int32_t px = c3_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), 0), pz = c3_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x20u), 1);
            b[U2BM_VY] = -((int32_t)lround(hypot(b[U2BM_X] - px, b[U2BM_Z] - pz)) >> 7);
            b[U2BM_ROT] = b[U2BM_VY];
            if (b[U2BM_VY] < -100) b[U2BM_VY] = -100;
            u2_bomb_visual(2, b[U2BM_X], b[U2BM_Y], b[U2BM_Z]);
        }
    } else th = -1;
    for (int i = 0; i < 5; i++) {
        int32_t* b = s_u2.bm[i];
        if (!(b[U2BM_FLAGS] & 1)) continue;
        b[U2BM_X] += b[U2BM_VX]; b[U2BM_Y] += b[U2BM_VY]; b[U2BM_Z] += b[U2BM_VZ];
        b[U2BM_VY] += 10;
        b[U2BM_ACTIVE]++;
        int32_t g = c3_ground(b[U2BM_X], b[U2BM_Z], b[U2BM_Y]);
        if (g != INT32_MIN && g < b[U2BM_Y]) {               /* y = -MapHeight: under the ground (y down) */
            if (!(b[U2BM_FLAGS] & 2)) { b[U2BM_FLAGS] |= 2; b[U2BM_Y] = g; b[U2BM_VY] = -b[U2BM_VY] / 2; u2_bomb_visual(3, b[U2BM_X], g, b[U2BM_Z]); }
            else { b[U2BM_FLAGS] = 0; b[U2BM_Y] = g; u2_add_explosion(b[U2BM_X], g, b[U2BM_Z], U2_LITTLE_BANG); }
        }
        {                                                    /* (Driver 2 tests the cars after a landing explosion too) */
            for (int k = 0; k <= U2_NTRAFFIC; k++) {
                int32_t x, y, z, hl, hw, dir;
                if (k == th || !u2_bm_car(k, &x, &y, &z, &hl, &hw, &dir)) continue;
                if (u2_bm_hit(b[U2BM_X], b[U2BM_Z], 40, x, z, hl, hw, dir, NULL, NULL, NULL)) {   /* BombCollisionCheck */
                    b[U2BM_FLAGS] = 0;
                    u2_add_explosion(b[U2BM_X], b[U2BM_Y], b[U2BM_Z], U2_BIG_BANG);
                    break;
                }
            }
        }
    }
    for (int i = 0; i < 5; i++) {                            /* HandleExplosion: the cars (not the thrower), BANG_USED */
        int32_t* e = s_u2.ex[i];
        if (!e[U2EX_SPEED] || e[U2EX_TYPE] == U2_BANG_USED) continue;
        int used = 0;
        for (int k = 0; k <= U2_NTRAFFIC; k++) if (k != th && u2_ex_car(k, e)) used = 1;
        if (used) e[U2EX_TYPE] = U2_BANG_USED;
    }
    for (int i = 0; i < 5; i++) {
        int32_t* e = s_u2.ex[i];
        if (!e[U2EX_SPEED]) continue;
        e[U2EX_TIME] += e[U2EX_SPEED];
        if (e[U2EX_TIME] > 0xFFF) { e[U2EX_TIME] = -1; e[U2EX_SPEED] = 0; }
    }
    c531_draw();                                             /* C531 (#184): DrawThrownBombs through C240's records */
}
