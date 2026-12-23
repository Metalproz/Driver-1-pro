/* C204: Driver 2's Tanner on foot, rules core. See tanner.h and design/C204_ON_FOOT.md section 1.
 * Integer-only, no libc: builds for the host plugin and for mipsel (PS1 path). */
#include "tanner.h"

#define NO_GROUND ((c204_s32)0x80000000)

/* Driver 2 constants (design doc 1.1-1.3) */
#define TURN_MAX        16      /* tannerTurnMax */
#define TURN_STEP       4       /* tannerTurnStep */
#define RUN_SPEED       40
#define BACK_SPEED      (-10)
#define WALK_SPEED      14
#define PELVIS          130     /* ped y = ground + 130 */
#define SLOPE_STEP_MAX  1010    /* |height step| to the probe point */
#define IDLE_WATCH      120     /* frames standing still before the watch animation */
#define EXIT_FRAMES     14      /* frame1 > 14 ends getting out */
#define ENTER_FRAMES    15      /* frame1 >= 15 ends getting in */
#define DROWN_FRAMES    64      /* tannerDeathTimer */
#define DYING_OVER      40
#define FELONY_PURSUIT  658     /* FELONY_PURSUIT_MIN_VALUE */
#define ENTER_RANGE_MAX 5000
#define NEAR_BOX        4096    /* FindClosestCar |dx|, |dz| */
#define NEAR_DY         800

static c204_s32 rsin(const C204Env* e, c204_s32 a) { return e->rcossin[(a & 4095) * 2]; }
static c204_s32 rcos(const C204Env* e, c204_s32 a) { return e->rcossin[(a & 4095) * 2 + 1]; }
static c204_s32 fixedh(c204_s32 v) { return (v + 2048) >> 12; }
/* Driver 2 distances in the host's world units (Driver 1 = Driver 2 x 1.32: scale 132) */
static c204_s32 sc(const C204Env* e, c204_s32 v) { c204_s32 k = e->scale ? e->scale : 100; return v * k / 100; }
static c204_s32 iabs(c204_s32 v) { return v < 0 ? -v : v; }

int c204_stuck_in_car(int speed_check, c204_s32 felony, int position_known, int rear_in_water,
                      c204_s32 wheel_speed, c204_s16 m11, int doors_locked)
{
    if ((felony <= FELONY_PURSUIT || !position_known) && !rear_in_water) {
        if (speed_check && iabs(fixedh(wheel_speed)) > 2)
            return 1;
        if (m11 > 99 && !doors_locked)
            return 0;
    }
    return 1;
}

static c204_s32 ground_or(const C204Env* e, c204_s32 x, c204_s32 y, c204_s32 z, c204_s32 fallback)
{
    c204_s32 g = e->ground ? e->ground(e->user, x, y, z) : NO_GROUND;
    return g == NO_GROUND ? fallback : g;
}

static void set_action(C204Tanner* t, int action)   /* SetupPedMotionData */
{
    t->action = (c204_u8)action;
}

/* ---- animation / movement (AnimatePed) ---- */
static c204_u32 animate(C204Tanner* t, const C204Env* e)
{
    c204_u32 ev = 0;
    c204_s32 g;
    if (t->action != C204_SIT) {
        g = ground_or(e, t->x, t->y, t->z, t->y - sc(e, PELVIS));
        t->y = g + sc(e, PELVIS);
    }
    if (t->speed < 0) {
        t->x -= (t->speed * rsin(e, t->dir)) >> 12;
        t->z -= (t->speed * rcos(e, -t->dir)) >> 12;
    } else {
        c204_s32 d = t->dir - 2048;
        t->x += (t->speed * rsin(e, d)) >> 12;
        t->z += (t->speed * rcos(e, d)) >> 12;
    }
    if (t->flags & 4) {
        if (t->frame == 0)
            t->frame = 15;
        t->frame--;
    } else {
        t->frame++;
        if (t->frame >= 16)
            t->frame = 0;
    }
    if (t->action < C204_BACK && !(e->silent_ground && e->silent_ground(e->user, t->x, t->y, t->z))) {
        if (t->frame == 3)
            ev |= C204_EV_STEP0;
        if (t->frame == 11)
            ev |= C204_EV_STEP1;
    }
    return ev;
}

/* turn ramp shared by standing and running (PedDoNothing / PedUserRunner) */
static void turn_right(C204Tanner* t)
{
    t->doing_turn -= 2;
    if (t->doing_turn < -TURN_MAX)
        t->doing_turn = -TURN_MAX;
    t->dir = (c204_s16)(t->dir + 64 - (t->doing_turn + TURN_MAX) * TURN_STEP);
}
static void turn_left(C204Tanner* t)
{
    t->doing_turn += 2;
    if (t->doing_turn > TURN_MAX)
        t->doing_turn = TURN_MAX;
    t->dir = (c204_s16)(t->dir - 64 + (TURN_MAX - t->doing_turn) * TURN_STEP);
}
static void turn_decay(C204Tanner* t)
{
    if (t->doing_turn < 0) {
        t->doing_turn += 2;
        if (t->doing_turn > 0)
            t->doing_turn = 0;
    }
    if (t->doing_turn > 0) {
        t->doing_turn -= 2;
        if (t->doing_turn < 0)
            t->doing_turn = 0;
    }
}

static void setup_runner(C204Tanner* t, const C204Env* e)
{
    set_action(t, C204_RUN);
    t->frame = 0;
    t->speed = (c204_s8)sc(e, RUN_SPEED);
    t->flags |= 0x10;
}

/* ---- states ---- */
static c204_u32 st_none(C204Tanner* t, const C204Env* e, c204_u32 pad)      /* PedDoNothing */
{
    t->speed = 0;
    if (!(t->flags & 0x10)) {                               /* SetupDoNowt */
        t->speed = 0;
        t->lean = 0;
        set_action(t, C204_BACK);
        t->flags |= 0x10;
    }
    if (pad & C204_PAD_FORWARD) {
        t->interest = 0;
        t->flags &= ~0x10;
        t->state = C204_ST_RUNNER;
        setup_runner(t, e);
    } else if (pad & C204_PAD_BACK) {
        t->interest = 0;
        t->flags &= ~0x10;
        t->state = C204_ST_WALKER;
        set_action(t, C204_WALK);                             /* SetupBack */
        t->frame = 0;
        t->speed = (c204_s8)sc(e, BACK_SPEED);
        t->flags |= 0x10;
    } else if (pad & C204_PAD_RIGHT) {
        t->interest = 0;
        turn_right(t);
        if (t->frame == 0)
            t->frame = 15;
        else
            t->frame--;
        t->head_rot = 0;
    } else if (pad & C204_PAD_LEFT) {
        t->interest = 0;
        turn_left(t);
        if (t->frame > 14)
            t->frame = 0;
        else
            t->frame++;
        t->head_rot = 0;
    } else {
        t->frame = 0;
        t->interest++;
        turn_decay(t);
        if (t->doing_turn < 0)
            t->dir = (c204_s16)(t->dir + 64 - (t->doing_turn + TURN_MAX) * TURN_STEP);
        else if (t->doing_turn > 0)
            t->dir = (c204_s16)(t->dir - 64 + (TURN_MAX - t->doing_turn) * TURN_STEP);
    }
    if (t->interest > IDLE_WATCH - 1) {                       /* look at the watch */
        t->frame = 0;
        set_action(t, C204_TIME);
        t->flags |= 0x10;
        t->state = C204_ST_ANIM;
        t->interest = -2;
    }
    return 0;
}

static c204_u32 st_runner(C204Tanner* t, const C204Env* e, c204_u32 pad)   /* PedUserRunner */
{
    if (!(t->flags & 0x10))
        setup_runner(t, e);
    if (pad & C204_PAD_FORWARD) {
        t->speed = t->stop ? 0 : (c204_s8)sc(e, RUN_SPEED - (t->death_timer >> 1));
    } else {
        t->lean = 0;
        t->speed = 0;
        t->state = C204_ST_NONE;
        t->flags &= ~0x10;
    }
    if (pad & C204_PAD_RIGHT) {
        if (t->lean > -80)
            t->lean -= 20;
        t->head_rot = 0;
        turn_right(t);
    } else if (pad & C204_PAD_LEFT) {
        if (t->lean < 80)
            t->lean += 20;
        t->head_rot = 0;
        turn_left(t);
    } else {
        if (t->lean < 0)
            t->lean += 40;
        if (t->lean > 0)
            t->lean -= 40;
        turn_decay(t);
        t->dir = (c204_s16)(t->dir - 64 + (TURN_MAX - t->doing_turn) * TURN_STEP);
    }
    return animate(t, e);
}

static c204_u32 st_walker(C204Tanner* t, const C204Env* e, c204_u32 pad)   /* PedUserWalker */
{
    if (!(t->flags & 0x10)) {                                 /* SetupWalker */
        set_action(t, C204_WALK);
        t->speed = (c204_s8)sc(e, WALK_SPEED);
        t->flags |= 0x10;
    }
    if (pad & C204_PAD_BACK) {
        t->speed = (c204_s8)sc(e, BACK_SPEED);
    } else {
        set_action(t, C204_STOPPING);
        t->frame = 0;
        t->speed = 0;
        t->state = C204_ST_NONE;
        t->flags &= ~0x10;
    }
    if (pad & C204_PAD_RIGHT) {
        t->head_rot = 0;
        t->dir += 20;
    }
    if (pad & C204_PAD_LEFT) {
        t->head_rot = 0;
        t->dir -= 20;
    }
    return animate(t, e);
}

static c204_u32 st_anim(C204Tanner* t, const C204Env* e, c204_u32 pad)     /* PedCarryOutAnimation */
{
    c204_u32 ev = 0;
    t->speed = 0;
    if (pad) {
        t->frame = 0;
        t->state = C204_ST_NONE;
        t->flags &= ~0x10;
        t->freeze = 0;
        t->flags &= ~4;
    }
    if (!t->freeze) {
        ev |= animate(t, e);
    } else {
        if (t->freeze_timer == 0) {
            t->freeze = 0;
            t->flags |= 4;
            t->freeze_timer = 0;
        }
        t->freeze_timer--;
    }
    if (!(t->flags & 4)) {
        if (t->frame > 14 && !t->freeze) {
            if (t->action == C204_TIME) {
                t->freeze = 1;
                t->freeze_timer = 12;
            } else {
                t->frame = 0;
                t->state = C204_ST_NONE;
                t->flags &= ~0x10;
            }
        }
    } else if (t->frame == 0) {
        t->state = C204_ST_NONE;
        t->flags &= ~0x10;
        t->freeze = 0;
        t->flags &= ~4;
    }
    return ev;
}

/* C530: TannerActionHappening */
int c204_action_happening(const C204Tanner* t)
{
    return t->on_foot && t->state == C204_ST_PRESS && t->action == C204_PRESSBUTTON && t->frame == 14;
}

/* ---- cars ---- */
void c204_door_camera(const C204Env* e, const C204Car* car, int side, c204_s32* cx, c204_s32* cy, c204_s32* cz)
{
    c204_s32 xofs = sc(e, side == 1 ? -400 : 400);
    c204_s32 cd = car->dir + 2048;
    *cx = car->x - (((xofs * rcos(e, cd)) >> 12) - ((rsin(e, cd) * sc(e, 800)) >> 12));
    *cy = car->y + sc(e, 200);
    *cz = car->z + (((xofs * rsin(e, cd)) >> 12) + ((rcos(e, cd) * sc(e, 800)) >> 12));
}

/* C245 (Infrastructure #63, user 08.11.): Driver 2's FindPointOfCollision door test for any car. Tanner (Driver 2: a
 * 120 x 12 box along his facing) must reach the car's side and the contact point must lie in the driver-door window
 * (Driver 2: colBox.vz - 480 .. colBox.vz - 200 from the car origin, sideways colBox.vx +- 96). Here the contact is taken
 * at Tanner's own position along the car (his 12-wide box), sideways within his 120 reach of the box side (no facing
 * needed: user rule 'enter at the door'), either side. Window per car: door_f / door_b (0 = Driver 2's). */
static int door_hit(const C204Tanner* t, const C204Env* e, const C204Car* c)
{
    c204_s32 rx = t->x - c->x, rz = t->z - c->z;
    c204_s32 dx = ((rx * rcos(e, c->dir)) >> 12) - ((rz * rsin(e, c->dir)) >> 12);
    c204_s32 dz = ((rx * rsin(e, c->dir)) >> 12) + ((rz * rcos(e, c->dir)) >> 12);
    c204_s32 f = c->door_f, b = c->door_b, w = sc(e, 12);
    if (f == 0 && b == 0) {
        f = c->half_l - (c->mini ? sc(e, 200) / 4 : sc(e, 200));   /* C272 MINIS: the 1/4 car's door */
        b = c->half_l - (c->mini ? sc(e, 480) / 4 : sc(e, 480));
    }
    {   /* C640 (#207): the GIANT car (big): Tanner's door reach / inner band x 1.5 with the car (0 = as before) */
        c204_s32 ro = c->big ? sc(e, 120) * 3 / 2 : sc(e, 120), ri = c->big ? sc(e, 96) * 3 / 2 : sc(e, 96);
        if (c->big) w = w * 3 / 2;
        if (iabs(dx) > c->half_w + ro || iabs(dx) < c->half_w - ri)
            return 0;
    }
    return dz > b - w && dz < f + w;
}

static int can_enter(const C204Car* c)      /* TannerCanEnterCar without the range */
{
    return c->kind == C204_CAR_CIV && c->m11 > 99 && iabs(fixedh(c->wheel_speed)) < 3;
}

int c204_pick_car(const C204Tanner* t, const C204Env* e, int* cop)
{
    if (e->door_zones) {
        /* FindClosestCar, then the nearest car whose driver door Tanner stands at (a car parked beside a bus door
         * does not steal the bus); nearest = a police car: Driver 2's gCopCarTheftAttempted */
        int i, best = -1, near = -1;
        c204_u32 best_d = 0xFFFFFFFFu, near_d = 0xFFFFFFFFu;
        *cop = 0;
        for (i = 0; i < e->ncars; i++) {
            const C204Car* c = &e->cars[i];
            c204_s32 dx, dz;
            c204_u32 d;
            if (c->kind == C204_CAR_NONE || iabs(t->y - c->y) >= sc(e, NEAR_DY))
                continue;
            dx = t->x - c->x;
            dz = t->z - c->z;
            if (iabs(dx) >= sc(e, NEAR_BOX) || iabs(dz) >= sc(e, NEAR_BOX))
                continue;
            d = (c204_u32)(dx * dx + dz * dz);
            if (d < near_d) { near_d = d; near = i; }
            if (d < best_d && can_enter(c) && door_hit(t, e, c)) { best_d = d; best = i; }
        }
        if (best < 0 && near >= 0 && e->cars[near].kind == C204_CAR_COP)
            *cop = 1;
        return best;
    }
    {
    int i, best = -1;
    c204_u32 best_d = 0xFFFFFFFFu;
    const C204Car* c;
    *cop = 0;
    for (i = 0; i < e->ncars; i++) {                          /* FindClosestCar */
        c204_s32 dx, dz;
        c = &e->cars[i];
        if (c->kind == C204_CAR_NONE || iabs(t->y - c->y) >= sc(e, NEAR_DY))
            continue;
        dx = t->x - c->x;
        dz = t->z - c->z;
        if (iabs(dx) < sc(e, NEAR_BOX) && iabs(dz) < sc(e, NEAR_BOX) && (c204_u32)(dx * dx + dz * dz) < best_d) {
            best_d = (c204_u32)(dx * dx + dz * dz);
            best = i;
        }
    }
    if (best < 0)
        return -1;
    c = &e->cars[best];
    if (c->kind == C204_CAR_COP)
        *cop = 1;
    if (c->special) {
        /* FindPointOfCollision: Tanner (a 120 x 12 box) touches the special car's door zone. The contact point is
         * taken as Tanner's position clamped onto the car box (Driver 2 uses the box-box contact point). */
        c204_s32 rx = t->x - c->x, rz = t->z - c->z;
        c204_s32 dx = ((rx * rcos(e, c->dir)) >> 12) - ((rz * rsin(e, c->dir)) >> 12);
        c204_s32 dz = ((rx * rsin(e, c->dir)) >> 12) + ((rz * rcos(e, c->dir)) >> 12);
        if (iabs(dx) > c->half_w + sc(e, 60) || iabs(dz) > c->half_l + sc(e, 60))
            return -1;
        if (dx > c->half_w) dx = c->half_w;
        if (dx < -c->half_w) dx = -c->half_w;
        if (dz > c->half_l) dz = c->half_l;
        if (dz < -c->half_l) dz = -c->half_l;
        c204_s32 k96 = sc(e, 96);
        if (dz > c->half_l - sc(e, 480) && dz < c->half_l - sc(e, 200) &&
            ((dx > c->half_w - k96 && dx < c->half_w + k96) || (dx < -(c->half_w - k96) && dx > -(c->half_w + k96))))
            return best;
        return -1;
    }
    if (c->kind == C204_CAR_CIV && c->m11 > 99 && iabs(fixedh(c->wheel_speed)) < 3) {   /* TannerCanEnterCar */
        c204_s32 range = c->half_w * (c->mini ? 5 : 2);   /* C272 MINIS: scaled + full half width (Tanner keeps his size) */
        if (e->range_x2)
            range <<= 1;
        if (range > sc(e, ENTER_RANGE_MAX))
            range = sc(e, ENTER_RANGE_MAX);
        if (!((c204_u32)(range * range) < best_d))
            return best;
    }
    return -1;
    }
}

int c204_begin_exit(C204Tanner* t, const C204Env* e, int car)
{
    const C204Car* c = &e->cars[car];
    c204_s32 wbody = c->half_w + sc(e, 90), d = c->dir, vx, vz, sn, cs, g;
    int side = 0;
    vx = c->x - ((wbody * rcos(e, d)) >> 12);
    vz = c->z + ((wbody * rsin(e, d)) >> 12);
    if (e->exit_blocked && e->exit_blocked(e->user, vx, c->y, vz, (c204_s16)d)) {
        side = 1;
        vx = c->x - ((-wbody * rcos(e, d)) >> 12);
        vz = c->z + ((-wbody * rsin(e, d)) >> 12);
        if (e->exit_blocked(e->user, vx, c->y, vz, (c204_s16)d))
            return 0;
    }
    {   /* fresh ped (CreatePedestrian + ActivatePlayerPedestrian) */
        c204_u8* p = (c204_u8*)t;
        unsigned i;
        for (i = 0; i < sizeof(*t); i++)
            p[i] = 0;
    }
    t->on_foot = 1;
    t->x = vx;
    t->z = vz;
    g = ground_or(e, vx, c->y, vz, c->y - 160);
    t->y = g + sc(e, PELVIS);
    t->dir = (c204_s16)(d - 2048);
    t->car = car;
    t->car_dir = (c204_s16)d;
    t->exit_side = (c204_s16)side;
    t->enter_car = -1;
    set_action(t, C204_GETOUTCAR);
    t->state = C204_ST_GETOUT;
    /* SetupGetOutCar: face away from the door side */
    sn = rsin(e, d);
    cs = rcos(e, d);
    if (cs * (c->x - t->x) - sn * (c->z - t->z) + 0x800 > -1)
        t->dir = (c204_s16)(d - 1024);
    else
        t->dir = (c204_s16)(d + 1024);
    t->speed = 0;
    t->frame = 0;
    return 1;
}

static void begin_get_in(C204Tanner* t, const C204Env* e, int car, c204_u32* ev)
{
    const C204Car* c = &e->cars[car];
    c204_s32 sn = rsin(e, c->dir), cs = rcos(e, c->dir);
    t->car = car;
    t->car_dir = c->dir;
    set_action(t, C204_GETINCAR);
    t->state = C204_ST_GETIN;
    *ev |= C204_EV_DOOR_OPEN | C204_EV_ENTER_START;
    t->enter_car = car;
    /* SetupPedestrian + SetupGetInCar */
    t->lean = 0;
    t->flags &= ~4;
    t->speed = 0;
    t->frame = 0;
    if (cs * (c->x - t->x) - sn * (c->z - t->z) + 2048 < 0)
        t->dir = (c204_s16)(c->dir + 1024);
    else
        t->dir = (c204_s16)(c->dir - 1024);
    t->exit_side = (c204_s16)(t->dir > c->dir ? 1 : 0);     /* camera xOfs: -400 when dir > car dir */
    if (!c->was_parked && !(c->kind == C204_CAR_CIV && c->parked))
        *ev |= C204_EV_HEY;                                  /* driver pulled out, walks off */
}

c204_u32 c204_step(C204Tanner* t, const C204Env* e, c204_u32 pad, int steer, int analog)
{
    c204_u32 ev = 0, tpad;
    c204_s32 d, tx, tz, h0, h1;
    if (!t->on_foot)
        return 0;
    tpad = t->dying ? 0 : pad;
    if (analog) {
        tpad = pad;
        if (steer)
            tpad |= steer < 0 ? C204_PAD_LEFT : C204_PAD_RIGHT;
    }
    /* drowning (mission.c, checked before the pad in Driver 2's frame) */
    if (e->deep_water && e->deep_water(e->user, t->x, t->y, t->z) && !t->dying)
        t->death_timer++;
    else
        t->death_timer = 0;
    if (t->death_timer == DROWN_FRAMES) {
        t->dying = 1;
        ev |= C204_EV_DYING;
    }
    if (t->dying) {                                           /* counts from the drowning frame on */
        t->dying++;
        if (t->dying > DYING_OVER)
            ev |= C204_EV_GAME_OVER;
    }
    /* slope / surface probe 40 units ahead */
    d = t->dir - 2048;
    tx = t->x + ((rsin(e, d) * sc(e, 5 * 8)) >> 12);         /* 40 units ahead (Driver 2: sin x 5 >> 9) */
    tz = t->z + ((rcos(e, d) * sc(e, 5 * 8)) >> 12);
    h0 = e->ground ? e->ground(e->user, t->x, t->y, t->z) : NO_GROUND;
    h1 = e->ground ? e->ground(e->user, tx, t->y, tz) : NO_GROUND;
    t->stop = 1;
    if (h0 != NO_GROUND && h1 != NO_GROUND && iabs(h1 - h0) <= sc(e, SLOPE_STEP_MAX) &&
        !(e->blocked_surface && e->blocked_surface(e->user, tx, t->y, tz)))
        t->stop = 0;
    if (t->action != C204_SIT && !t->stop)
        t->y = h0 + sc(e, PELVIS);
    /* TRIANGLE: the nearest car first (seats: later stage) */
    if ((tpad & C204_PAD_ACTION) && t->state != C204_ST_GETIN && t->state != C204_ST_GETOUT && t->state != C204_ST_SIT && e->action_needed) {
        set_action(t, C204_PRESSBUTTON);                       /* C530: SetupPressButton (gTannerActionNeeded) */
        t->lean = 0;
        t->speed = 0;
        t->frame = 0;
        t->state = C204_ST_PRESS;
        if (e->press_fix) {                                    /* C635 (#404), beyond Driver 2: its SetupPressButton (pedest.c 1244) keeps */
            t->flags &= ~4;                                    /* 'play backwards' of the idle fidget (PedCarryOutAnimation) too: frames */
            t->freeze = 0;                                     /* 0, 14, 13 .. 0, 14 .. never reach 15, frame 14 = the switch every 15 */
        }
    } else if ((tpad & C204_PAD_ACTION) && t->state != C204_ST_GETIN && t->state != C204_ST_GETOUT && t->state != C204_ST_SIT) {   /* C590: seated = the stand-up below */
        int cop = 0, car = c204_pick_car(t, e, &cop);
        if (cop)
            ev |= C204_EV_COP_THEFT;
        if (car >= 0)
            begin_get_in(t, e, car, &ev);
        else if (e->seat && t->state != C204_ST_SIT) {        /* C590: 'attempt to sit down' (FindTannerASeat -> SetupTannerSitDown) */
            c204_s32 sx, sz; c204_s16 rot;
            if (e->seat(e->user, t->x, t->z, &sx, &sz, &rot)) {
                t->x = sx; t->z = sz; t->dir = rot;
                set_action(t, C204_SIT);
                t->lean = 0;
                t->speed = 0;
                t->frame = 0;
                t->flags &= ~4;
                t->state = C204_ST_SIT;
            }
        }
    }
    switch (t->state) {
    case C204_ST_RUNNER: ev |= st_runner(t, e, tpad); break;
    case C204_ST_WALKER: ev |= st_walker(t, e, tpad); break;
    case C204_ST_ANIM:   ev |= st_anim(t, e, tpad); break;
    case C204_ST_SIT:                                         /* C590: TannerSitDown (frame 15 = seated, held; TRIANGLE = stand up) */
        if (t->flags & 4) {                                   /* the stand-up (the sit animation backwards) */
            if (t->frame == 0) {
                t->flags &= ~4;
                set_action(t, C204_BACK);                     /* fpAgitatedState NULL: the rest state */
                t->state = C204_ST_NONE;
                break;
            }
            t->y += sc(e, 3);                                 /* position.vy -= 3 (y up here) */
        } else {
            if (t->frame == 15) {                             /* bFreezeAnimation */
                if (tpad & C204_PAD_ACTION) t->flags |= 4;    /* 'new reverse animation flag' */
                break;
            }
            t->y -= sc(e, 3);                                 /* position.vy += 3 */
        }
        ev |= animate(t, e);
        break;
    case C204_ST_PRESS:                                       /* C530: PedPressButton */
        if (t->frame < 15) {
            ev |= animate(t, e);
        } else {
            set_action(t, C204_BACK);                         /* type PED_ACTION_BACK, fpAgitatedState NULL */
            t->state = C204_ST_NONE;
            t->frame = 0;
        }
        break;
    case C204_ST_GETOUT:                                      /* PedGetOutCar */
        t->speed = 0;
        t->frame++;
        if (t->frame > EXIT_FRAMES) {
            t->speed = 0;
            t->state = C204_ST_NONE;
            t->flags &= ~0x10;
            t->dir = (c204_s16)(t->car_dir - 2048);
            ev |= C204_EV_EXIT_DONE | C204_EV_DOOR_CLOSE;
        }
        break;
    case C204_ST_GETIN:                                       /* PedGetInCar */
        t->speed = 0;
        if (t->frame < ENTER_FRAMES) {
            ev |= animate(t, e);
        } else {
            t->state = C204_ST_NONE;
            t->flags &= ~0x10;
            t->on_foot = 0;
            ev |= C204_EV_ENTER_DONE | C204_EV_DOOR_CLOSE;
        }
        break;
    default: ev |= st_none(t, e, tpad); break;
    }
    if (t->on_foot && t->action != C204_SIT && e->collide)
        e->collide(e->user, &t->x, &t->y, &t->z, t->dir);
    t->dir &= 4095;
    return ev;
}
