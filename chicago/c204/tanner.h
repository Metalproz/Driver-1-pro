/* C204: Driver 2's Tanner on foot, rules core (Infrastructure #25, 05.11.2026).
 *
 * A self-contained re-implementation of Driver 2's on-foot rules (design/C204_ON_FOOT.md, section 1): getting out,
 * standing / running / walking back / turning, the idle watch animation, the slope / water stop, drowning, choosing and
 * getting into a car. Written from the rules (REDRIVER2 was read as the reference, nothing is copied); integer-only,
 * no libc, so the same file builds for the host plugin and for mipsel (PS1 path, Milestone 8, like C129).
 *
 * The engine is reached only through C204Env (ground / surface probes, car list, sin / cos table), so the core knows
 * nothing about Driver 1's RAM. Units: world units; angles 4096 = 360 deg; heights y-UP (car space); Tanner's 'y' is
 * the height of his pelvis = ground + 130 (Driver 2 keeps -130 - MapHeight in ped space). */
#ifndef C204_TANNER_H
#define C204_TANNER_H

#ifdef __cplusplus
extern "C" {
#endif

typedef signed char c204_s8;
typedef unsigned char c204_u8;
typedef short c204_s16;
typedef unsigned short c204_u16;
typedef int c204_s32;
typedef unsigned int c204_u32;

/* Pad bits: the PS1 pad layout, identical in Driver 1 and Driver 2 (D2 maps buttons 1:1). */
#define C204_PAD_L2       0x0001
#define C204_PAD_R2       0x0002
#define C204_PAD_TRIANGLE 0x0010
#define C204_PAD_CIRCLE   0x0020
#define C204_PAD_CROSS    0x0040
#define C204_PAD_SQUARE   0x0080
#define C204_PAD_UP       0x1000
#define C204_PAD_RIGHT    0x2000
#define C204_PAD_DOWN     0x4000
#define C204_PAD_LEFT     0x8000
#define C204_PAD_LEAVECAR (C204_PAD_UP | C204_PAD_TRIANGLE)   /* both held, in the car */
#define C204_PAD_ACTION   C204_PAD_TRIANGLE                    /* on foot: get in / sit / button */
#define C204_PAD_FORWARD  (C204_PAD_CROSS | C204_PAD_UP)       /* run */
#define C204_PAD_BACK     (C204_PAD_SQUARE | C204_PAD_DOWN)    /* walk backwards */

/* Driver 2 action types (= motion capture lump index). */
enum { C204_WALK = 0, C204_RUN = 1, C204_BACK = 2, C204_GETINCAR = 3, C204_GETOUTCAR = 4, C204_TIME = 5,
       C204_PRESSBUTTON = 6, C204_SIT = 7, C204_STOPPING = 15 };

/* What Tanner is doing (Driver 2's fpAgitatedState; NONE = the rest state "do nothing"). */
enum { C204_ST_NONE = 0, C204_ST_RUNNER, C204_ST_WALKER, C204_ST_ANIM, C204_ST_GETOUT, C204_ST_GETIN,
       C204_ST_PRESS,         /* C530: PedPressButton (Driver 2 PED_ACTION_PRESSBUTTON) */
       C204_ST_SIT };         /* C590 (#195): TannerSitDown (Driver 2 PED_ACTION_SIT; host switch CHI_C590_SIT) */

/* Events of one step (bit mask) for the host: sounds, camera, car hand-over, messages. */
#define C204_EV_STEP0        0x0001   /* Tanner bank s0 (footstep) at Tanner */
#define C204_EV_STEP1        0x0002   /* s1 (footstep) */
#define C204_EV_DOOR_OPEN    0x0004   /* s2 at Tanner */
#define C204_EV_DOOR_CLOSE   0x0008   /* s3 at the car */
#define C204_EV_HEY          0x0010   /* s5 + a walking civilian at Tanner (driver pulled out) */
#define C204_EV_EXIT_DONE    0x0020   /* getting out finished: player is a pedestrian now (D2 ChangeCarPlayerToPed) */
#define C204_EV_ENTER_START  0x0040   /* getting in started: enter_car = car index (camera view 5 at that car) */
#define C204_EV_ENTER_DONE   0x0080   /* getting in finished: player drives enter_car (D2 ChangePedPlayerToCar) */
#define C204_EV_COP_THEFT    0x0100   /* nearest car is a police car: message 'police car' */
#define C204_EV_DYING        0x0200   /* drowned: dying started (message 'drowned') */
#define C204_EV_GAME_OVER    0x0400   /* dying > 40 frames */

/* Car kinds the host reports (Driver 2 controlType / controlFlags). */
enum { C204_CAR_NONE = 0,       /* slot unused */
       C204_CAR_CIV,            /* traffic / parked / empty (incl. the player's abandoned car) / cutscene: enterable */
       C204_CAR_COP,            /* police (CONTROL_FLAG_COP / sleeping cop): never enterable */
       C204_CAR_OTHER };        /* pursuer / lead AI / player: not enterable */

typedef struct C204Car {
    c204_s32 x, y, z;          /* centre (y up) */
    c204_s16 dir;              /* heading (hd.direction) */
    c204_s16 half_w, half_l;   /* collision box half width (colBox.vx) / half length (colBox.vz) */
    c204_s32 wheel_speed;      /* hd.wheel_speed (speed << 12 class units) */
    c204_s16 m11;              /* orientation m[1][1]: > 99 = upright */
    c204_u8 kind;              /* C204_CAR_* */
    c204_u8 special;           /* 1 = Driver 2's special slot (bus, fire engine ...): door-zone rule */
    c204_u8 parked;            /* 1 = stopped and empty / parked (no driver to pull out) */
    c204_u8 was_parked;        /* Driver 2 CONTROL_FLAG_WAS_PARKED (driver already gone) */
    c204_s16 door_f, door_b;   /* C245: driver-door window along the heading from the car origin (front = +), world
                                * units; door_f == door_b == 0 = Driver 2's FindPointOfCollision window
                                * (half_l - 200 .. half_l - 480, Driver 2 units) */
    c204_u8 mini;              /* C272: 1 = Driver 1's MINIS cheat (the car drawn and boxed at 1/4, Tanner full size): the
                                * enter range = scaled + full half width (normal: 2 x), the door window offsets / 4 */
    c204_u8 big;               /* C640 (#207): 1 = the GIANT cheat's car (x 1.5, CHI_C640): door window from its unscaled
                                * box x 1.5 (filled by the host in door_f / door_b), Tanner's door reach (120 / 96) x 1.5 */
} C204Car;

typedef struct C204Env {
    void* user;
    /* ground height (y up) under (x, z) near height y, or (c204_s32)0x80000000 when there is no surface */
    c204_s32 (*ground)(void* user, c204_s32 x, c204_s32 y, c204_s32 z);
    /* 1 = Tanner may not step onto (x, z) (Driver 2: no surface plane, slope > 1100, surface id -32) */
    int (*blocked_surface)(void* user, c204_s32 x, c204_s32 y, c204_s32 z);
    /* 1 = an exit point hits a building or a car box (QuickBuildingCollisionCheck / TannerCarCollisionCheck quick) */
    int (*exit_blocked)(void* user, c204_s32 x, c204_s32 y, c204_s32 z, c204_s16 dir);
    /* 1 = deep water under Tanner (Driver 2 surface index -26 / -23): drowning timer */
    int (*deep_water)(void* user, c204_s32 x, c204_s32 y, c204_s32 z);
    /* 1 = footsteps are silent here (grass, water, sand, deep water) */
    int (*silent_ground)(void* user, c204_s32 x, c204_s32 y, c204_s32 z);
    /* optional: push Tanner out of buildings / cars (TannerCollision); may be NULL */
    void (*collide)(void* user, c204_s32* x, c204_s32* y, c204_s32* z, c204_s16 dir);
    const c204_s16* rcossin;  /* 4096 x (sin, cos), 4096 = 1 (the PsyQ rcossin table) */
    const C204Car* cars;      /* car list (index = host car slot) */
    int ncars;
    int range_x2;             /* Driver 2 cheat 13: entry range doubled */
    int door_zones;           /* C245 (user 08.11.): every car is entered only at its driver door (Driver 2's special-car
                               * FindPointOfCollision window for all cars, per-car window door_f / door_b); 0 = Driver 2
                               * (range 2 x half width, specials by the door window) */
    int scale;                /* world units per 100 Driver 2 units (Driver 1 world: 132); 0 = 100. Car wheel speeds
                               * in C204Car and c204_stuck_in_car are in Driver 2 units (host divides by the scale) */
    int action_needed;        /* C530 (#183): Driver 2 gTannerActionNeeded (mission.c MRProcessTarget: Tanner stands in a
                               * point target with an actionFlag - switch, ticket booth, bomb): TRIANGLE = SetupPressButton
                               * instead of a car. 0 = the old rule (host switch CHI_C530 off) */
    /* C590 (#195): Driver 2's FindTannerASeat - 1 = a seat for Tanner at (x, z) (world units): *sx / *sz / *rot = the seat
     * (Tanner is put there, facing rot); NULL = Tanner never sits (host switch CHI_C590_SIT off) */
    int (*seat)(void* user, c204_s32 x, c204_s32 z, c204_s32* sx, c204_s32* sz, c204_s16* rot);
    int press_fix;            /* C635 (#404): 1 = the button press always plays forwards (host switch CHI_C635); 0 = Driver 2 */
} C204Env;

typedef struct C204Tanner {
    c204_s32 x, y, z;          /* pelvis position, y up (= ground + 130) */
    c204_s16 dir;              /* Driver 2 ped dir.vy: Tanner looks along dir - 2048 */
    c204_s16 lean;             /* dir.vz (running lean) */
    c204_s16 head_rot;
    c204_s16 interest;         /* idle counter (watch at 120) */
    c204_s8 speed;
    c204_s8 doing_turn;        /* turn ramp -16..16 */
    c204_u8 frame;             /* animation frame 0..15 (frame1) */
    c204_u8 action;            /* C204_WALK.. (motion lump) */
    c204_u8 state;             /* C204_ST_* */
    c204_u8 flags;             /* 0x10 = action set up, 0x04 = play backwards */
    c204_u8 stop;              /* bStopTanner this frame */
    c204_u8 freeze;            /* bFreezeAnimation */
    c204_s8 freeze_timer;      /* iFreezeTimer */
    c204_u8 dying;             /* 0 = alive, then counts up */
    c204_s16 death_timer;      /* tannerDeathTimer */
    c204_s16 exit_side;        /* 0 = left of the car, 1 = right */
    c204_s16 car_dir;          /* direction of the car being left / entered */
    int car;                   /* car being left (exit) or entered (get in): host slot */
    int enter_car;             /* event payload: car to drive */
    int on_foot;               /* 1 = Tanner exists (from the exit start until the get-in end) */
} C204Tanner;

/* Driver 2 TannerStuckInCar: 1 = cannot get out. felony 0..4096; position_known = cops know where the player is
 * (D2 player_position_known >= 1); rear_in_water = rear wheels on surface type 1; doors_locked = lockAllTheDoors. */
int c204_stuck_in_car(int speed_check, c204_s32 felony, int position_known, int rear_in_water,
                      c204_s32 wheel_speed, c204_s16 m11, int doors_locked);

/* Start getting out of car 'car' (env->cars[car]); returns 1 when Tanner exists now, 0 when both sides are blocked. */
int c204_begin_exit(C204Tanner* t, const C204Env* env, int car);

/* One game frame on foot: pad = held buttons, steer = analogue steer (-128..127, 0 = none), analog = 1 for an
 * analogue pad. Returns C204_EV_* bits. */
c204_u32 c204_step(C204Tanner* t, const C204Env* env, c204_u32 pad, int steer, int analog);

/* Driver 2 FindClosestCar + TannerCanEnterCar (+ the special-slot door zone): the car Tanner would get into, or -1;
 * *cop = 1 when the nearest car is a police car. */
int c204_pick_car(const C204Tanner* t, const C204Env* env, int* cop);

/* C530: Driver 2 TannerActionHappening (pedest.c): 1 on the frame the button-press animation reaches frame 14 */
int c204_action_happening(const C204Tanner* t);

/* Camera view 5 (fixed camera beside the car while getting in / out): position, y up. */
void c204_door_camera(const C204Env* env, const C204Car* car, int side, c204_s32* cx, c204_s32* cy, c204_s32* cz);

#ifdef __cplusplus
}
#endif
#endif
