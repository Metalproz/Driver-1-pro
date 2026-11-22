/* C268 U2 (Infrastructure #78): Driver 2's car simulation for stream cars - see u2_carsim.h. Every function below is a
 * port of the REDRIVER2 function named in its comment (src_rebuild/Game/C/<file>.c); the code keeps Driver 2's integer
 * order of operations. PS1 MIPS 'mult' + 'mflo' wraps a product to 32 bits; M() does the same without C's signed-overflow
 * undefined behaviour (int64 product, truncated). */
#include "u2_carsim.h"

#define M(a, b)        ((int32_t)((int64_t)(a) * (int64_t)(b)))
#define FIXHR(x, bits) ((int32_t)(((int64_t)(x) + (1 << ((bits) - 1))) >> (bits)))
#define FIXEDH(x)      FIXHR((x), 12)
#define ABS_(a)        ((a) < 0 ? -(a) : (a))
#define ONE            4096

#define CAR_PAD_FASTSTEER 0x4
#define CAR_PAD_HANDBRAKE 0x10
#define CAR_PAD_WHEELSPIN 0x20
#define CAR_PAD_ACCEL     0x40
#define CAR_PAD_BRAKE     0x80
#define CAR_PAD_RIGHT     0x2000
#define CAR_PAD_LEFT      0x8000
#define SURF_GRASS 4
#define SURF_WATER 6
#define SURF_ALLEY 8
#define SURF_DEEPWATER 9
#define SURF_SAND 11
#define GRAVITY_FORCE (-7456)          /* wheelforces.c (Driver 1 has -10922) */

static const U2SimWorld* W;            /* the world of the current step (set by u2sim_init / u2_sim_step) */
#define RSIN(a) ((int32_t)W->rcossin[((a) & 4095) * 2])
#define RCOS(a) ((int32_t)W->rcossin[((a) & 4095) * 2 + 1])

/* libgte ratan2 (Driver 1's exe 0x80077564, the same library Driver 2 links) */
static int32_t ratan2(int32_t y, int32_t x) {
    int xs = 0, ys = 0;
    int32_t c;
    if (x < 0) { xs = 1; x = -x; }
    if (y < 0) { ys = 1; y = -y; }
    if (x == 0 && y == 0) return 0;
    if (y < x) {
        if (y & 0x7FE00000) c = y / (x >> 10); else c = (y << 10) / x;
        c = W->ratan[c];
    } else {
        if (x & 0x7FE00000) c = x / (y >> 10); else c = (x << 10) / y;
        c = 1024 - W->ratan[c];
    }
    if (xs) c = 2048 - c;
    if (ys) c = -c;
    return c;
}

/* gte_rtv0tr: MAC = TR + (R x V) >> 12 (sf = 1) */
static void rtv0tr(const U2MAT* m, const U2SV* v, int32_t out[3]) {
    for (int i = 0; i < 3; i++)
        out[i] = m->t[i] + ((M(m->m[i][0], v->vx) + M(m->m[i][1], v->vy) + M(m->m[i][2], v->vz)) >> 12);
}
/* gte_rtir: IR = (R x IR) >> 12, saturated to 16 bits (lm = 0) */
static void rtir(const U2MAT* m, int32_t vx, int32_t vy, int32_t vz, int16_t out[3]) {
    for (int i = 0; i < 3; i++) {
        int32_t r = (M(m->m[i][0], vx) + M(m->m[i][1], vy) + M(m->m[i][2], vz)) >> 12;
        out[i] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
}

/* wheelforces.c handlingType */
static const int8_t s_hnd[7][4] = {   /* frictionScaleRatio, aggressiveBraking, fourWheelDrive, autoBrakeOn */
    { 32, 1, 0, 1 }, { 29, 0, 0, 0 }, { 45, 1, 1, 0 }, { 55, 1, 1, 0 }, { 68, 1, 1, 0 }, { 32, 1, 0, 1 }, { 29, 0, 0, 0 } };
static int8_t s_aggr[7] = { 1, 0, 1, 1, 1, 1, 0 };   /* hp->aggressiveBraking as StepCarPhysics rewrites it */

/* handling.c LongQuaternion2Matrix */
static void quat2mat(const int32_t* q, U2MAT* m) {
    int32_t qx = q[0], qy = q[1], qz = q[2], qw = q[3];
    int32_t yy = FIXHR(M(qy, qy), 11), zz = FIXHR(M(qz, qz), 11), xx = FIXHR(M(qx, qx), 11);
    int32_t zw = FIXHR(M(qz, qw), 11), xy = FIXHR(M(qx, qy), 11), xz = FIXHR(M(qx, qz), 11);
    int32_t yw = FIXHR(M(qy, qw), 11), xw = FIXHR(M(qx, qw), 11), yz = FIXHR(M(qy, qz), 11);
    m->m[0][0] = (int16_t)(ONE - (yy + zz)); m->m[1][1] = (int16_t)(ONE - (xx + zz)); m->m[2][2] = (int16_t)(ONE - (xx + yy));
    m->m[0][1] = (int16_t)(xy - zw); m->m[0][2] = (int16_t)(xz + yw); m->m[1][0] = (int16_t)(xy + zw);
    m->m[2][0] = (int16_t)(xz - yw); m->m[1][2] = (int16_t)(yz - xw); m->m[2][1] = (int16_t)(yz + xw);
}

/* handling.c initOBox (not a pursuer) */
static void init_obox(U2SimCar* cp) {
    U2SV d = { (int16_t)-cp->cos.cog.vx, (int16_t)-cp->cos.cog.vy, (int16_t)-cp->cos.cog.vz, 0 };
    rtv0tr(&cp->where, &d, cp->obox_loc);
    cp->obox_len[0] = cp->cos.colBox.vx;
    rtir(&cp->where, cp->cos.colBox.vx, 0, 0, cp->obox_radii[0]);
    cp->obox_len[1] = cp->cos.colBox.vy;
    rtir(&cp->where, 0, cp->cos.colBox.vy, 0, cp->obox_radii[1]);
    cp->obox_len[2] = cp->cos.colBox.vz;
    rtir(&cp->where, 0, 0, cp->cos.colBox.vz, cp->obox_radii[2]);
}

/* handling.c RebuildCarMatrix (st = a RigidBodyState: fposition[3], orientation[4], linearVelocity[3], angularVelocity[3];
 * the car's own or GlobalTimeStep's RK midpoint state _tp) */
static void rebuild_st(U2SimCar* cp, int32_t* st) {
    int32_t* o = st + 3;
    cp->where.t[0] = st[0] >> 4;
    cp->where.t[1] = st[1] >> 4;
    cp->where.t[2] = st[2] >> 4;
    int32_t qx = o[0], qy = o[1], qz = o[2], qw = o[3];
    int32_t osm = M(qx, qx) + M(qy, qy) + M(qz, qz) + M(qw, qw), sm = 4096;
    if (osm < 1024) { o[2] = o[1] = o[0] = 0; }
    else {
        sm = 0x1800 - (osm >> 13);
        o[0] = FIXEDH(M(sm, qx)); o[1] = FIXEDH(M(sm, qy)); o[2] = FIXEDH(M(sm, qz));
        sm = FIXEDH(M(sm, qw));
    }
    o[3] = sm;
    quat2mat(o, &cp->where);
    init_obox(cp);
}
static void rebuild(U2SimCar* cp) { rebuild_st(cp, cp->fposition); }

/* cosmetic.c FixCarCos (+ handling.c UpdateCarPoints with doWheels = 1); the cheats / Caine's vans are the caller's */
static void fix_car_cos(U2Cos* c) {
    int32_t dz = -(c->wheelDisp[0].vz + c->wheelDisp[1].vz - 14) / 2;
    for (int i = 0; i < 12; i++) c->cPoints[i].vz = (int16_t)(c->cPoints[i].vz + dz);
    for (int i = 0; i < 4; i++) c->wheelDisp[i].vz = (int16_t)(c->wheelDisp[i].vz + dz);
    c->cog.vz = (int16_t)(c->cog.vz - dz);
}

/* civ_ai.c InitCar (CONTROL_TYPE_CUTSCENE: hndType 0, start y = MapHeight - wheelDisp[0].vy) + handling.c InitCarPhysics */
void u2sim_init(U2SimCar* cp, const U2Cos* cos, int ext_model, int32_t x, int32_t y, int32_t z, int32_t direction,
                const U2SimWorld* w) {
    (void)y; (void)ext_model;
    W = w;
    uint8_t* p = (uint8_t*)cp;
    for (unsigned i = 0; i < sizeof *cp; i++) p[i] = 0;
    cp->cos = *cos;
    cp->was_on_ground = 1;                                /* civ_ai.c InitCar: cp->wasOnGround = 1 */
    fix_car_cos(&cp->cos);
    int32_t pos[3] = { x, 0, z }, nrm[3], pt[3];
    w->surface(w->u, pos, nrm, pt);                       /* MapHeight = sdHeightOnPlane(sdGetCell) */
    int32_t sy = pt[1] - cp->cos.wheelDisp[0].vy;
    int32_t dz = cp->cos.wheelDisp[0].vz + cp->cos.wheelDisp[1].vz, ty = dz / 5, odz = dz / 32;
    cp->direction = direction;
    cp->autoBrake = 0;
    int32_t sn = RSIN(direction / 2), cs = RCOS(direction / 2);
    cp->orientation[0] = FIXEDH(M(-cs, ty));
    cp->orientation[1] = sn;
    cp->orientation[2] = FIXEDH(M(sn, ty));
    cp->orientation[3] = cs;
    cp->fposition[0] = x << 4; cp->fposition[1] = sy << 4; cp->fposition[2] = z << 4;
    rebuild(cp);
    cp->wheel[0].susCompression = (int8_t)(14 - odz); cp->wheel[1].susCompression = (int8_t)(odz + 14);
    cp->wheel[2].susCompression = (int8_t)(14 - odz); cp->wheel[3].susCompression = (int8_t)(odz + 14);
    cp->thrust = 0; cp->wheel_angle = 0; cp->wheel_speed = 0;
    cp->hndType = 0;
}

/* replays.c Get + cjpPlay (AnalogueUnpack) */
static const int8_t s_analogue[16] = { 0, -51, -63, -75, -87, -99, -111, -123, 0, 51, 63, 75, 87, 99, 111, 123 };
static int cjp_play(U2SimCar* cp, const U2Stream* st, uint32_t* pad, int32_t* steer, int32_t* type) {
    uint32_t t0; int ret = 0;
    if (cp->rec < st->n && (st->length <= 0 || cp->frames + 1 < st->length)) {                                /* PadRecordBuffer + 1 <= PadRecordBufferEnd (Size / 3 records) */
        const uint8_t* r = st->rec + 3 * cp->rec;
        t0 = ((uint32_t)r[0] << 8) | r[1];
        if (cp->run < r[2]) cp->run++; else { cp->rec++; cp->run = 0; }
        ret = 1;
    } else t0 = 0x10;
    uint32_t t1 = (t0 >> 8) & 0xF;
    *pad = t0 & 0xF0FC;
    if (t1 == 0) { *steer = 0; *type = 0; } else { *steer = s_analogue[t1]; *type = 4; }
    return ret;
}

/* handling.c ProcessCarPad (a cutscene car: no leave / horn / rubber band; hndType 0) */
static void process_car_pad(U2SimCar* cp, uint32_t pad, int32_t padSteer, int32_t use_analogue) {
    int32_t int_steer = (int8_t)padSteer, analog_angle;
    if (cp->autoBrake > 90) cp->autoBrake = 90;
    if (pad & CAR_PAD_HANDBRAKE) cp->handbrake = 1;
    else {
        cp->handbrake = 0;
        cp->wheelspin = (pad & CAR_PAD_WHEELSPIN) ? 1 : 0;
        if (cp->wheelspin && cp->wheel_speed > 452952) { cp->wheelspin = 0; pad |= CAR_PAD_ACCEL; }
    }
    if (use_analogue == 0) {
        if (pad & CAR_PAD_FASTSTEER) {
            if (pad & CAR_PAD_RIGHT) { cp->wheel_angle += 64; if (cp->wheel_angle > 511) cp->wheel_angle = 511; }
            if (pad & CAR_PAD_LEFT) { cp->wheel_angle -= 64; if (cp->wheel_angle < -511) cp->wheel_angle = -511; }
        } else {
            if (pad & CAR_PAD_RIGHT) { cp->wheel_angle += 32; if (cp->wheel_angle > 352) cp->wheel_angle = 352; }
            if (pad & CAR_PAD_LEFT) { cp->wheel_angle -= 32; if (cp->wheel_angle < -352) cp->wheel_angle = -352; }
        }
        if (pad & (CAR_PAD_LEFT | CAR_PAD_RIGHT)) cp->autoBrake++; else cp->autoBrake = 0;
    } else {
        if (pad & CAR_PAD_FASTSTEER) {
            int_steer *= (int_steer * int_steer) / 60;
            analog_angle = (int32_t)(((int64_t)int_steer * 0x88888889LL) >> 32);   /* REDRIVER2: (long long) x unsigned 0x88888889 */
        } else {
            int_steer *= (int_steer * int_steer) / 80;
            analog_angle = (int32_t)(((int64_t)int_steer * (int64_t)0x66666667) >> 32);
        }
        analog_angle = (analog_angle >> 5) - (int_steer >> 31);
        cp->wheel_angle = (int16_t)(analog_angle & 0xFFFC);
        if ((uint32_t)(analog_angle + 270) < 541u) cp->autoBrake = 0; else cp->autoBrake++;
    }
    if ((pad & (CAR_PAD_LEFT | CAR_PAD_RIGHT)) == 0) {
        if (cp->wheel_angle < -64) cp->wheel_angle += 64;
        else if (cp->wheel_angle < 65) cp->wheel_angle = 0;
        else cp->wheel_angle -= 64;
    }
    cp->thrust = 0;
    if (pad & CAR_PAD_BRAKE) {
        int32_t rws = FIXEDH(M(cp->wheel_speed, 1500) / 1024);
        if (-rws < 23) rws = -5000; else rws = M(rws + 278, -4778) >> 8;
        cp->thrust = (int16_t)FIXEDH(M(cp->cos.powerRatio, rws));
    } else if (pad & CAR_PAD_ACCEL) {
        cp->thrust = (int16_t)FIXEDH(M(cp->cos.powerRatio, 4915));
        if (cp->hndType == 0 && cp->changingGear) cp->thrust = 1;
    }
    cp->lastPad = (int32_t)pad;
}

typedef struct { int32_t vel[4], avel[4], extraangulardamping, aggressive; } CarLocals;

/* wheelforces.c GetFrictionScalesDriver1 */
static void friction_scales(U2SimCar* cp, CarLocals* cl, int32_t* frontFS, int32_t* rearFS) {
    const int8_t* hp = s_hnd[cp->hndType];
    if (cp->thrust < 0) *frontFS = 1453; else if (cp->thrust < 1) *frontFS = 937; else *frontFS = 820;
    int32_t autoBrake = cp->autoBrake, q;
    if (cp->wheelspin == 0 && hp[3] != 0 && autoBrake > 0 && cp->wheel_speed > 0) {
        q = autoBrake << 1;
        if (autoBrake > 13) { autoBrake = 13; q = 26; }
        *frontFS += (q + autoBrake) * 15;
    }
    int lock = (cp->thrust < 0 && cp->wheel_speed > 41943 && cp->hndType == 0);
    for (int i = 0; i < 4; i++) cp->wheel[i].locked = (int8_t)lock;
    if (cp->handbrake == 0) { if (cp->wheelspin) *frontFS += 600; }
    else {
        if (cp->thrust > -1) cp->thrust = 0;
        if (cp->wheel_speed < 1) *frontFS -= 375; else *frontFS += 656;
        cp->wheel[1].locked = 1; cp->wheel[3].locked = 1;
        cp->wheelspin = 0;
    }
    if (cp->wheel_speed < 0 && cp->thrust > -1 && cp->handbrake == 0) *frontFS -= 400;
    *rearFS = 0x780 - *frontFS;
    if (cp->wheelspin) cp->thrust = (int16_t)FIXEDH(M(cp->cos.powerRatio, 5000));
    if (cp->thrust < 0 && cp->wheel_speed > 41943 && cl->aggressive) {
        *frontFS = (*frontFS * 10) / 8; *rearFS = (*rearFS * 10) / 8;
    } else {
        if (cp->wheel[0].onGrass == 0) *frontFS = (*frontFS * 36 - *frontFS) / 32;
        else *frontFS = (*frontFS * 40 - *frontFS) / 32;
    }
    *frontFS = (*frontFS * hp[0]) / 32;
    *rearFS = (*rearFS * hp[0]) / 32;
    int32_t traction = cp->cos.traction;
    if (traction != 4096) { *frontFS = FIXEDH(M(*frontFS, traction)); *rearFS = FIXEDH(M(*rearFS, traction)); }
}

/* wheelforces.c ConvertTorqueToAngularAcceleration */
static void torque_to_aacc(U2SimCar* cp, CarLocals* cl) {
    int32_t twistY = cp->cos.twistRateY, twistZ = cp->cos.twistRateZ;
    int32_t zd = M(twistZ - twistY, FIXEDH(M(cp->where.m[0][2], cp->aacc[0]) + M(cp->where.m[1][2], cp->aacc[1]) + M(cp->where.m[2][2], cp->aacc[2])));
    for (int i = 0; i < 3; i++) {
        cp->aacc[i] = M(cp->aacc[i], twistY) + FIXEDH(M(cp->where.m[i][2], zd) - M(cl->avel[i], 128));
        if (cl->extraangulardamping == 1) cp->aacc[i] -= cl->avel[i] / 8;
    }
}

/* wheelforces.c AddWheelForcesDriver1 (a cutscene car: no sounds / pad vibration, not a pursuer) */
static void add_wheel_forces(U2SimCar* cp, CarLocals* cl) {
    int32_t oldSpeed = cp->speed * 3 >> 1, dir, cdx, cdz, sdx, sdz, frontFS, rearFS;
    if (oldSpeed < 32) oldSpeed = oldSpeed * -72 + 3696; else oldSpeed = 1424 - oldSpeed;
    dir = cp->direction; cdx = RSIN(dir); cdz = RCOS(dir);
    dir += cp->wheel_angle; sdx = RSIN(dir); sdz = RCOS(dir);
    friction_scales(cp, cl, &frontFS, &rearFS);
    cp->front_vel = 0; cp->rear_vel = 0;
    if (oldSpeed > 3300) oldSpeed = 3300;
    for (int i = 3; i >= 0; i--) {
        U2Wheel* wheel = &cp->wheel[i];
        int32_t wheelPos[3], surfacePoint[3], surfaceNormal[3], forcefac, friction_coef, lfx, lfz;
        rtv0tr(&cp->where, &cp->cos.wheelDisp[i], wheelPos);
        int surf = W->surface(W->u, wheelPos, surfaceNormal, surfacePoint);
        if (surf == SURF_GRASS) {
            int32_t roughness = RSIN((surfacePoint[0] + surfacePoint[2]) * 2) >> 8;
            surfacePoint[1] += roughness / 3;
            forcefac = 2048;
        } else forcefac = 4096;
        friction_coef = (M(forcefac, 32400 - W->wetness) >> 15) + 500;
        wheel->onGrass = (int8_t)(surf == SURF_GRASS);
        if (surf >= 0) {
            wheel->surface = (surf == SURF_GRASS || surf == SURF_WATER || surf == SURF_DEEPWATER || surf == SURF_SAND) ? 0x80 : 0;
            if ((unsigned)(surf - 16) < 16u) wheel->surface |= 0x8;
            if (surf == SURF_ALLEY) wheel->surface |= 0x2;
            else if (surf == SURF_WATER || surf == SURF_DEEPWATER) wheel->surface |= 0x1;
            else if (surf == SURF_SAND) wheel->surface |= 0x3;
        } else wheel->surface = 0x80 | 0x1;              /* the sea default plane: SURF_DEEPWATER */
        int32_t oldCompression = wheel->susCompression;
        int32_t newCompression = FIXEDH(M(surfacePoint[1] - wheelPos[1], surfaceNormal[1])) + 14;
        if (newCompression < 0) newCompression = 0;
        if (newCompression > 800) newCompression = 12;
        if (newCompression > 42) newCompression = 42;
        if (newCompression == 0 && oldCompression == 0) { wheel->susCompression = 0; continue; }
        wheelPos[0] -= cp->where.t[0]; wheelPos[1] -= cp->where.t[1]; wheelPos[2] -= cp->where.t[2];
        int32_t fx = 0, fz = 0, fy;
        int32_t pv0 = FIXEDH(M(cl->avel[1], wheelPos[2]) - M(cl->avel[2], wheelPos[1])) + cl->vel[0];
        int32_t pv2 = FIXEDH(M(cl->avel[0], wheelPos[1]) - M(cl->avel[1], wheelPos[0])) + cl->vel[2];
        int32_t susForce = newCompression * 230 - oldCompression * 100;
        if (wheel->locked) {
            int32_t d = ratan2(pv0 >> 6, pv2 >> 6);
            lfx = RSIN(d); lfz = RCOS(d);
            if (ABS_(pv0) + ABS_(pv2) < 8000) { surfaceNormal[0] = 0; surfaceNormal[1] = ONE; surfaceNormal[2] = 0; }
        } else if (i & 1) { lfz = -cdx; lfx = cdz; }
        else { lfz = -sdx; lfx = sdz; }
        int32_t slidevel = M(pv0 / 64, lfx / 64) + M(pv2 / 64, lfz / 64);
        int32_t wheelspd = ABS_(M(oldSpeed / 64, slidevel / 64)), sidevel;
        if (slidevel > 50000) slidevel = 12500;
        else if (slidevel < -50000) slidevel = -12500;
        else {
            slidevel = FIXEDH(M(oldSpeed, slidevel));
            if (slidevel > 12500) slidevel = 12500;
            if (slidevel < -12500) slidevel = -12500;
        }
        if (i & 1) {
            if (wheel->locked == 0) {
                sidevel = FIXEDH(M(rearFS, slidevel));
                if (s_hnd[cp->hndType][3] != 0 && 0 < M(sidevel, cp->wheel_angle)) cp->autoBrake = -1;
                fx = M(-lfz, cp->thrust); fz = M(lfx, cp->thrust);
            } else sidevel = FIXHR(M(frontFS, slidevel), 14);
            if (cp->rear_vel < wheelspd) cp->rear_vel = wheelspd;
        } else {
            sidevel = (M(frontFS, slidevel) + 2048) >> 12;
            if (wheel->locked) {
                sidevel = (((M(frontFS, slidevel) + 2048) >> 13) + sidevel) >> 1;
                forcefac = FIXHR(M(FIXEDH(M(-sidevel, lfx)), sdz) - M(FIXEDH(M(-sidevel, lfz)), sdx), 11);
                fx = M(forcefac, sdz); fz = M(-forcefac, sdx);
            }
            if (cp->front_vel < wheelspd) cp->front_vel = wheelspd;
        }
        fx += (M(susForce, surfaceNormal[0]) - M(sidevel, lfx)) - M(cl->vel[0], 12);
        fz += (M(susForce, surfaceNormal[2]) - M(sidevel, lfz)) - M(cl->vel[2], 12);
        if ((wheel->surface & 7) == 1) { fx -= M(cl->vel[0], 75); fz -= M(cl->vel[2], 75); }
        int32_t angle = cp->where.m[1][1];
        if (angle < 2048) {
            angle = 4096 - angle;
            if (angle <= 4096) angle = 4096 - FIXEDH(M(angle, angle)); else angle = 0;
            friction_coef = FIXEDH(M(friction_coef, angle));
        }
        if (surfaceNormal[1] < 3276) friction_coef = M(M(friction_coef, surfaceNormal[1]), 5) >> 14;
        fy = FIXEDH(M(susForce, surfaceNormal[1]) - M(cl->vel[1], 12));
        fx = M(FIXEDH(fx), friction_coef) >> 12;
        fz = M(FIXEDH(fz), friction_coef) >> 12;
        cp->acc[0] += fx; cp->acc[1] += fy; cp->acc[2] += fz;
        cp->aacc[0] += FIXEDH(M(wheelPos[1], fz) - M(wheelPos[2], fy));
        cp->aacc[1] += FIXEDH(M(wheelPos[2], fx) - M(wheelPos[0], fz));
        cp->aacc[2] += FIXEDH(M(wheelPos[0], fy) - M(wheelPos[1], fx));
        wheel->susCompression = (int8_t)newCompression;
    }
    if (cp->wheel[1].susCompression == 0 && cp->wheel[3].susCompression == 0) {
        if (cp->thrust >= 1) cp->wheel_speed = 1703936 + 0x4000;
        else if (cp->thrust <= -1) cp->wheel_speed = -1245184 + 0x4000;
        else cp->wheel_speed = 0;
    } else cp->wheel_speed = M(cdz / 64, cl->vel[2] / 64) + M(cdx / 64, cl->vel[0] / 64);
}

/* wheelforces.c StepOneCar (no sparks / debris / collision sounds) */
static void step_one_car(U2SimCar* cp) {
    static const int32_t frictionLimit[6] = { 1005 * ONE, 6030 * ONE, 1005 * ONE, 5025 * ONE, 1884 * ONE, 5025 * ONE };
    CarLocals cl;
    int32_t friToUse = 0, lift = 0, count, deepestNormal[3] = { 0 }, deepestLever[3] = { 0 }, lever[3], reaction[3];
    cl.aggressive = s_aggr[cp->hndType];
    cl.extraangulardamping = 0;
    for (int i = 0; i < 3; i++) {
        cl.vel[i] = cp->linearVelocity[i];
        cl.avel[i] = cp->angularVelocity[i];
        cp->fposition[i] = (cp->fposition[i] & 0xF) + cp->where.t[i] * 16;
    }
    cp->acc[0] = 0; cp->acc[1] = GRAVITY_FORCE; cp->acc[2] = 0;
    int32_t a = ABS_(FIXEDH(cl.vel[0])), b = ABS_(FIXEDH(cl.vel[2]));
    cp->speed = a < b ? b + a / 2 : a + b / 2;
    count = 12;
    if (cp->where.m[1][1] > 2048) count = 4;
    for (count--; count >= 0; count--) {
        int32_t pointPos[3], surfacePoint[3], surfaceNormal[3];
        rtv0tr(&cp->where, &cp->cos.cPoints[count], pointPos);
        int32_t lv[3] = { pointPos[0] - cp->where.t[0], pointPos[1] - cp->where.t[1], pointPos[2] - cp->where.t[2] };
        int surf = W->surface(W->u, pointPos, surfaceNormal, surfacePoint);
        if (surf == SURF_GRASS) surfacePoint[1] += (RSIN((surfacePoint[0] + surfacePoint[2]) * 2) >> 8) / 3;
        if ((uint32_t)((surfacePoint[1] - pointPos[1]) - 1) < 799u) {
            int32_t newLift = FIXEDH(M(surfacePoint[1] - pointPos[1], surfaceNormal[1]));
            if (lift < newLift) {
                friToUse = 0;
                for (int k = 0; k < 3; k++) { deepestNormal[k] = surfaceNormal[k]; deepestLever[k] = lv[k]; }
                lift = newLift;
                if (count > 3) friToUse = 3;
            }
        }
    }
    if (lift != 0) {
        lever[0] = FIXEDH(M(cl.avel[1], deepestLever[2]) - M(cl.avel[2], deepestLever[1])) + cl.vel[0];
        lever[1] = FIXEDH(M(cl.avel[2], deepestLever[0]) - M(cl.avel[0], deepestLever[2])) + cl.vel[1];
        lever[2] = FIXEDH(M(cl.avel[0], deepestLever[1]) - M(cl.avel[1], deepestLever[0])) + cl.vel[2];
        int32_t twistY = cp->cos.twistRateY;
        int32_t lever_dot_n = FIXEDH(M(deepestLever[0], deepestNormal[0]) + M(deepestLever[1], deepestNormal[1]) + M(deepestLever[2], deepestNormal[2]));
        int32_t displacementsquared = FIXEDH(M((M(deepestLever[0], deepestLever[0]) + M(deepestLever[1], deepestLever[1]) + M(deepestLever[2], deepestLever[2])) - M(lever_dot_n, lever_dot_n), twistY)) + 4096;
        int32_t strikeVel = M(lever[0] >> 6, deepestNormal[0] >> 6) + M(lever[1] >> 6, deepestNormal[1] >> 6) + M(lever[2] >> 6, deepestNormal[2] >> 6);
        int32_t impulse = M(strikeVel / displacementsquared, -2048);
        for (int componant = 2; componant >= 0; componant--) {
            int32_t limit = frictionLimit[friToUse + 2 - componant], loss = M(lever[componant], 67);
            if (loss <= limit) { if (loss < -limit) limit = -limit; else limit = loss; }
            reaction[componant] = FIXEDH(M(impulse, deepestNormal[componant]) - limit);
        }
        cp->acc[0] += reaction[0]; cp->acc[1] += reaction[1]; cp->acc[2] += reaction[2];
        cp->aacc[0] += FIXEDH(M(deepestLever[1], reaction[2]) - M(deepestLever[2], reaction[1]));
        cp->aacc[1] += FIXEDH(M(deepestLever[2], reaction[0]) - M(deepestLever[0], reaction[2]));
        cp->aacc[2] += FIXEDH(M(deepestLever[0], reaction[1]) - M(deepestLever[1], reaction[0]));
        for (int k = 0; k < 3; k++) {
            int32_t l = FIXEDH(M(lift, deepestNormal[k]));
            cp->where.t[k] += l;
            cp->fposition[k] += l * 16;
        }
        cl.extraangulardamping = 1;
        if (lift > 120) cp->linearVelocity[1] = 0;
    }
    add_wheel_forces(cp, &cl);
    torque_to_aacc(cp, &cl);
    cp->mayBeColliding = 0;
}

/* gamesnd.c GetEngineRevs / ControlCarRevs (the gear logic only: a gear change = changingGear, ProcessCarPad's thrust 1) */
static const int16_t s_geard[4][5] = { { 0, 0, 163, 144, 135 }, { 86, 133, 260, 90, 85 }, { 186, 233, 360, 60, 57 }, { 286, 326, 9999, 48, 45 } };
static uint16_t engine_revs(U2SimCar* cp) {
    int32_t gear = cp->gear, ws = cp->wheel_speed, acc = cp->thrust, lastgear, lws;
    if (ws > 0) {
        ws >>= 11;
        if (gear > 3) gear = 3;
        int g = gear;
        for (int guard = 0; guard < 8; guard++) {
            lws = acc < 1 ? s_geard[g][0] : s_geard[g][1];
            lastgear = gear;
            if (ws < lws) { g--; lastgear = gear - 1; }
            if (s_geard[g][2] < ws) { g++; lastgear++; }
            if (gear == lastgear) break;
            gear = lastgear;
        }
        cp->gear = (int8_t)lastgear;
    } else { ws = -ws / 2048; lastgear = 0; cp->gear = 0; }
    return (uint16_t)(acc != 0 ? ws * s_geard[lastgear][3] : ws * s_geard[lastgear][4]);
}
static void control_revs(U2SimCar* cp) {
    int32_t acc = cp->thrust;
    int16_t oldRevs = cp->revs, newRevs, desired;
    cp->changingGear = 0;
    if (cp->wheelspin == 0 && (cp->wheel[1].susCompression || cp->wheel[3].susCompression || acc == 0)) desired = (int16_t)engine_revs(cp);
    else {
        desired = 20160;
        if (cp->wheel[1].susCompression == 0 && cp->wheel[3].susCompression == 0) desired = 30719;
        if (oldRevs < 8000) oldRevs = 8000;
        cp->gear = 0;
    }
    newRevs = desired;
    if (1440 < (int16_t)(oldRevs - newRevs)) { cp->changingGear = 1; newRevs = (int16_t)(oldRevs - 1440); }
    if (1600 < (int16_t)(newRevs - oldRevs)) newRevs = (int16_t)(oldRevs + 1600);
    cp->revs = newRevs;
}

/* handling.c GlobalTimeStep collision loop: one RK delta (thisDelta) of a state without car-car contacts */
static void rk_delta(const int32_t* st, int32_t* d) {
    const int32_t* o = st + 3; int32_t AV[3];
    for (int i = 0; i < 3; i++) d[i] = st[7 + i] >> 8;
    for (int i = 0; i < 3; i++) AV[i] = FIXHR(st[10 + i], 13);
    d[3] = FIXEDH(-M(o[1], AV[2]) + M(o[2], AV[1]) + M(o[3], AV[0]));
    d[4] = FIXEDH(M(o[0], AV[2]) - M(o[2], AV[0]) + M(o[3], AV[1]));
    d[5] = FIXEDH(-M(o[0], AV[1]) + M(o[1], AV[0]) + M(o[3], AV[2]));
    d[6] = FIXEDH(-M(o[0], AV[0]) - M(o[1], AV[1]) - M(o[2], AV[2]));
    for (int i = 7; i < 13; i++) d[i] = 0;
}

/* handling.c GlobalTimeStep, the part a car with no car-car contact runs ("step car forces (when no collisions)") */
static void time_step(U2SimCar* cp) {
    for (int i = 0; i < 3; i++) { cp->linearVelocity[i] += cp->acc[i]; cp->angularVelocity[i] += cp->aacc[i]; cp->aacc[i] = 0; }
    if (cp->linearVelocity[1] > 200000) cp->linearVelocity[1] = (cp->linearVelocity[1] * 3) / 4;
    if (cp->speed == 0) {
        if (ABS_(cp->linearVelocity[0]) + ABS_(cp->linearVelocity[1]) + ABS_(cp->linearVelocity[2]) < 1000) {
            for (int i = 0; i < 3; i++) cp->linearVelocity[i] = cp->angularVelocity[i] = 0;
        } else cp->speed = 1;
    }
    for (int i = 0; i < 3; i++) {
        if (cp->angularVelocity[i] > 0x800000) cp->angularVelocity[i] = 0x800000;
        else if (cp->angularVelocity[i] < -0x800000) cp->angularVelocity[i] = -0x800000;
    }
    /* #79: CheckCarToCarCollisions sets mayBeColliding = 1 << 31 for every hndType 0 car ("make player handled cars always
     * processed with precision") -> a stream car never takes the one-step Euler path above the collision loop; it is
     * integrated by the collision loop's 4 sub frames x 2 RK steps (midpoint: tp = st + d0 / 4, st += (d0 + d1) / 8).
     * Without contacts (a stream car has infinite mass) the velocity deltas stay 0. Verified frame by frame against a
     * REDRIVER2 trace of M2's chase (#79). The Euler path is kept for hndType != 0 (not used by stream cars). */
    if (cp->hndType != 0) {
        int32_t* o = cp->orientation, AV[3];
        for (int i = 0; i < 3; i++) cp->fposition[i] += cp->linearVelocity[i] >> 8;
        for (int i = 0; i < 3; i++) AV[i] = FIXHR(cp->angularVelocity[i], 13);
        int32_t d0 = -M(o[1], AV[2]) + M(o[2], AV[1]) + M(o[3], AV[0]);
        int32_t d1 = M(o[0], AV[2]) - M(o[2], AV[0]) + M(o[3], AV[1]);
        int32_t d2 = -M(o[0], AV[1]) + M(o[1], AV[0]) + M(o[3], AV[2]);
        int32_t d3 = -M(o[0], AV[0]) - M(o[1], AV[1]) - M(o[2], AV[2]);
        o[0] += FIXEDH(d0); o[1] += FIXEDH(d1); o[2] += FIXEDH(d2); o[3] += FIXEDH(d3);
        rebuild(cp);
    } else {
        int32_t* st = cp->fposition, tp[13], d0[13], d1[13];
        for (int subframe = 0; subframe < 4; subframe++) {
            rk_delta(st, d0);
            for (int j = 0; j < 13; j++) tp[j] = st[j] + (d0[j] >> 2);
            rebuild_st(cp, tp);
            rk_delta(tp, d1);
            for (int j = 0; j < 13; j++) st[j] += (d0[j] + d1[j]) >> 3;
            rebuild_st(cp, st);
        }
    }
    /* the tail of GlobalTimeStep for every car: direction from the matrix (handling.c, after the collision loop) */
    cp->direction = ratan2(cp->where.m[0][2], cp->where.m[2][2]);
}

/* ---- bcollide.c 2D box collision (car vs building box) ---------------------------------------------------------- */
typedef struct {
    int32_t x[3], vel[3], theta, avel, length[2], dist[2], limit[2], axis[2][3], isCameraOrTanner;
} CData2D;
typedef struct { int32_t hit[3], surfNormal[3], penetration, neverfree; } CRet2D;

/* bcollide.c bcollided2d (no boxOverlap: only the camera asks) */
static int bcollided2d(CData2D* body) {
    int32_t dtheta = body[1].theta - body[0].theta, as, ac, dx, dz;
    for (int i = 0; i < 2; i++) {
        as = RSIN(body[i].theta); ac = RCOS(body[i].theta);
        body[i].axis[0][0] = as; body[i].axis[0][2] = ac;
        body[i].axis[1][2] = -as; body[i].axis[1][0] = ac;
    }
    as = RSIN(dtheta & 2047);
    ac = RSIN((dtheta + 1024) & 2047);
    dx = body[0].x[0] - body[1].x[0]; dz = body[0].x[2] - body[1].x[2];
    int k = 0;
    for (int i = 1; i >= 0; i--, k++) {
        for (int j = 1; j >= 0; j--) {
            body[i].dist[j] = FIXEDH(M(body[i].axis[j][0], dx) + M(body[i].axis[j][2], dz));
            body[i].limit[j] = body[i].length[j] + FIXEDH(M(body[k].length[j], ac) + M(body[k].length[1 - j], as));
            if (body[i].dist[j] < -body[i].limit[j] || body[i].dist[j] > body[i].limit[j]) return 0;
        }
    }
    return 1;
}

/* bcollide.c bFindCollisionPoint */
static void bfind_point(CData2D* body, CRet2D* res) {
    int besti = 0, bestk = 0, sign = 0, sign0, sign1, carBarrier = 0;
    int32_t smallest = body[0].limit[0] + 1, upper, lower;
    if (!body[0].isCameraOrTanner && !body[1].isCameraOrTanner &&
        (body[1].length[1] >= body[1].length[0] * 4 || body[1].length[0] >= body[1].length[1] * 4)) carBarrier = 1;
    for (int i = 1; i >= 0; i--)
        for (int k = 1; k >= 0; k--) {
            upper = body[i].limit[k] - body[i].dist[k];
            lower = body[i].dist[k] + body[i].limit[k];
            if (smallest > upper) { sign = (i == 1) ? 1 : -1; smallest = upper; besti = i; bestk = k; }
            if (smallest > lower) { sign = (i == 1) ? -1 : 1; smallest = lower; besti = i; bestk = k; }
        }
    if (carBarrier)
        for (int k = 1; k >= 0; k--) {
            upper = body[1].limit[k] - body[1].dist[k];
            lower = body[1].dist[k] + body[1].limit[k];
            if (upper < lower && (body[1].length[k] < body[1].length[1 - k] * 4)) { besti = 1; sign = 1; bestk = k; }
            if (lower < upper && (body[1].length[k] < body[1].length[1 - k] * 4)) { besti = 1; sign = -1; bestk = k; }
        }
    CData2D* cd = &body[besti ^ 1];
    int32_t* ax = body[besti].axis[bestk];
    sign0 = (M(cd->axis[0][0], ax[0]) + M(cd->axis[0][2], ax[2]) + 2048 > -1) ? -sign : sign;
    sign1 = (M(cd->axis[1][0], ax[0]) + M(cd->axis[1][2], ax[2]) + 2048 > -1) ? -sign : sign;
    res->penetration = smallest;
    res->hit[0] = cd->x[0] + FIXEDH(M(M(cd->axis[0][0], cd->length[0]), sign0) + M(M(cd->axis[1][0], cd->length[1]), sign1));
    res->hit[2] = cd->x[2] + FIXEDH(M(M(cd->axis[0][2], cd->length[0]), sign0) + M(M(cd->axis[1][2], cd->length[1]), sign1));
    if (besti != 0) sign = -sign;
    res->surfNormal[1] = 0;
    res->surfNormal[0] = ax[0] * sign;
    res->surfNormal[2] = ax[2] * sign;
}

/* bcollide.c bFindCollisionTime */
static int32_t bfind_time(CData2D* cd, CRet2D* res) {
    int hit = 1, neverfree = 1;
    int32_t time = 4096, step = 2048;
    CData2D original[2] = { cd[0], cd[1] };
    for (int i = 7; i >= 0; i--) {
        for (int q = 0; q < 2; q++) {
            cd[q].vel[0] >>= 1; cd[q].vel[2] >>= 1; cd[q].avel >>= 1;
            if (hit) { cd[q].x[0] -= cd[q].vel[0]; cd[q].x[2] -= cd[q].vel[2]; cd[q].theta -= cd[q].avel; }
            else { cd[q].x[0] += cd[q].vel[0]; cd[q].x[2] += cd[q].vel[2]; cd[q].theta += cd[q].avel; }
        }
        if (hit) time -= step; else { neverfree = 0; time += step; }
        hit = bcollided2d(cd);
        if (i != 0) step >>= 1;
    }
    if (hit == 0) {
        for (int i = 0; i < 2; i++) { cd[i].x[0] += cd[i].vel[0]; cd[i].x[2] += cd[i].vel[2]; cd[i].theta += cd[i].avel; }
        bcollided2d(cd);
        time += step;
    } else if (neverfree) {
        for (int i = 0; i < 2; i++) { cd[i] = original[i]; bcollided2d(cd); }
        time = ONE;
    }
    res->neverfree = neverfree;
    return time;
}

/* bcollide.c CarBuildingCollision (an ordinary car; smashables as Driver 2: error correction outside cutscenes, a strike
 * smashes the object through the world's callback and leaves the car's state as it was; no damage / denting / debris /
 * felony / leaves / lamps) */
void (*u2sim_dbg)(const U2SimCar* cp, const U2Box* b, int strike);   /* test aid (harness only) */
static int car_building_collision(U2SimCar* cp, const U2Box* b) {
    if (b->smashed || (b->shape_flags & 0x10)) return 0;     /* OBJECT_SMASHED_MARK / SHAPE_FLAG_NOCOLLIDE */
    int32_t boxDiffY = ABS_(cp->obox_loc[1] + b->y);
    if (boxDiffY > (b->height >> 1) + (cp->obox_len[1] >> 1)) return 0;
    CData2D cd[2]; CRet2D res;
    uint8_t* z = (uint8_t*)cd; for (unsigned i = 0; i < sizeof cd; i++) z[i] = 0;
    z = (uint8_t*)&res; for (unsigned i = 0; i < sizeof res; i++) z[i] = 0;
    cd[1].isCameraOrTanner = 1;                            /* (flags & CollisionCheckFlag_MightBeABarrier) == 0 */
    if (b->flags2 & 0x400) cd[1].isCameraOrTanner = 0;    /* MODEL_FLAG_BARRIER (mdl.h): CollisionCheckFlag_MightBeABarrier */
    U2SV d = { (int16_t)-cp->cos.cog.vx, (int16_t)-cp->cos.cog.vy, (int16_t)-cp->cos.cog.vz, 0 };
    rtv0tr(&cp->where, &d, cd[0].x);
    cd[0].vel[0] = FIXEDH(cp->linearVelocity[0]);
    cd[0].vel[2] = FIXEDH(cp->linearVelocity[2]);
    cd[0].length[0] = cp->cos.colBox.vz + 15;
    cd[0].length[1] = cp->cos.colBox.vx + 15;
    if (s_hnd[cp->hndType][2] == 1 || cp->hndType == 5) cd[0].length[1] = (cd[0].length[1] * 13) / 16;
    cd[0].theta = cp->direction;
    cd[0].avel = FIXEDH(cp->angularVelocity[1]) * 5 >> 5;
    int32_t tx = cp->where.t[0], tz = cp->where.t[2];
    cp->where.t[0] += cd[0].vel[0];
    cp->where.t[2] += cd[0].vel[2];
    cd[1].x[0] = cp->where.t[0] + (int16_t)(b->x - cp->where.t[0]);
    cd[1].x[2] = cp->where.t[2] + (int16_t)(b->z - cp->where.t[2]);
    cd[1].theta = b->theta;
    cd[1].length[0] = b->xsize;
    cd[1].length[1] = b->zsize;
    int collided = bcollided2d(cd);
    if (collided) {
        bfind_time(cd, &res);
        bfind_point(cd, &res);
        res.surfNormal[0] = -res.surfNormal[0]; res.surfNormal[1] = 0; res.surfNormal[2] = -res.surfNormal[2];
        res.hit[1] = cp->where.t[1] + 41;
        /* "perform error correction": not for a SMASHABLE (0x800) while an in-game cutscene runs */
        if ((b->flags2 & 0x800) == 0 || W->cutscene == 0) {
            cp->where.t[0] += FIXEDH(M(res.penetration, res.surfNormal[0]));
            cp->where.t[2] += FIXEDH(M(res.penetration, res.surfNormal[2]));
        }
        int32_t lever[3] = { res.hit[0] - cp->where.t[0], res.hit[1] - cp->where.t[1], res.hit[2] - cp->where.t[2] };
        int32_t pv[3];
        pv[0] = FIXEDH(M(cp->angularVelocity[1], lever[2]) - M(cp->angularVelocity[2], lever[1])) + cp->linearVelocity[0];
        pv[1] = FIXEDH(M(cp->angularVelocity[2], lever[0]) - M(cp->angularVelocity[0], lever[2])) + cp->linearVelocity[1];
        pv[2] = FIXEDH(M(cp->angularVelocity[0], lever[1]) - M(cp->angularVelocity[1], lever[0])) + cp->linearVelocity[2];
        int32_t strikeVel = -(M(pv[0] / 256, res.surfNormal[0] / 16) + M(pv[1] / 256, res.surfNormal[1] / 16) + M(pv[2] / 256, res.surfNormal[2] / 16));
        if (u2sim_dbg) u2sim_dbg(cp, b, strikeVel);
        if (strikeVel > 0 && (b->flags2 & 0x800)) {
            /* smash it (damage_object) and leave: the position as before the test (tempwhere), no impulse */
            if (W->smash) W->smash(W->u, b->obj);
            cp->where.t[0] = tx; cp->where.t[2] = tz;
            return 0;
        }
        if (strikeVel > 0) {
            int32_t displacement = FIXEDH(M(lever[0], res.surfNormal[0]) + M(lever[1], res.surfNormal[1]) + M(lever[2], res.surfNormal[2]));
            displacement = FIXEDH(M((M(lever[0], lever[0]) + M(lever[2], lever[2])) - M(displacement, displacement), cp->cos.twistRateY)) + 4096;
            int32_t denom = strikeVel < 0x7F001 ? M(strikeVel, 4096) / displacement : M(strikeVel / displacement, 4096);
            denom /= 64;
            int32_t r0 = M(denom, res.surfNormal[0] / 64), r1 = M(denom, res.surfNormal[1] / 64), r2 = M(denom, res.surfNormal[2] / 64);
            cp->aacc[1] += FIXEDH(M(lever[2], r0)) - FIXEDH(M(lever[0], r2));
            cp->aacc[0] += FIXEDH(M(lever[1], r2));
            cp->aacc[0] -= FIXEDH(M(lever[2], r1));
            cp->aacc[2] += FIXEDH(M(lever[0], r1));
            cp->aacc[2] -= FIXEDH(M(lever[1], r0));
            cp->linearVelocity[1] += r1;
            cp->linearVelocity[0] += r0;
            cp->linearVelocity[2] += r2;
        }
    }
    cp->where.t[0] -= FIXEDH(cp->linearVelocity[0]);
    cp->where.t[2] -= FIXEDH(cp->linearVelocity[2]);
    return collided;
}

/* objcoll.c CheckScenaryCollisions (car part: boxes from the caller in cop-list order) */
#define U2SIM_MAXBOX 400
static U2Box s_boxes[U2SIM_MAXBOX];
static void scenery_collisions(U2SimCar* cp) {
    int n = W->boxes ? W->boxes(W->u, cp->where.t[0], cp->where.t[2], cp->speed, s_boxes, U2SIM_MAXBOX) : 0;
    for (int i = 0; i < n; i++) car_building_collision(cp, &s_boxes[i]);
}

int u2sim_step(U2SimCar* cp, const U2Stream* st, const U2SimWorld* w) {
    W = w;
    uint32_t pad; int32_t steer, type;
    int more = cjp_play(cp, st, &pad, &steer, &type);
    process_car_pad(cp, pad, steer, type);
    s_aggr[cp->hndType] = cp->hndType == 1 ? 0 : 1;          /* handling.c StepCarPhysics */
    step_one_car(cp);
    control_revs(cp);                                        /* wheelforces.c StepCars: StepOneCar + ControlCarRevs */
    time_step(cp);
    scenery_collisions(cp);
    cp->frames++;
    return more;
}

/* #87: handling.c jump_debris (from CheckCarEffects, main.c: for MainPlayer.playerCarId, SecondPlayer, gThePlayerCar and
 * MainPlayer.targetCarId - REDRIVER2 marks the target line [A]) - its physics part: a car whose 4 wheels all leave the
 * ground gets nose_down once (angularVelocity += where.m[i][0] x 50); the debris is cosmetic (not ported). Found by the
 * M4 / M6 / M2 traces: with it every sampled M4 chase (5 / 5), M2 sub 10 and M6 sub 11 are bit-exact to the end. */
void u2sim_effects(U2SimCar* cp) {
    for (int i = 0; i < 4; i++)
        if (cp->wheel[i].susCompression != 0) { cp->was_on_ground = 1; return; }
    if (cp->was_on_ground == 1) {
        cp->was_on_ground = 0;
        cp->angularVelocity[0] += cp->where.m[0][0] * 50;
        cp->angularVelocity[1] += cp->where.m[1][0] * 50;
        cp->angularVelocity[2] += cp->where.m[2][0] * 50;
    }
}
