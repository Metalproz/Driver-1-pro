/* C204 host harness: checks the Tanner core against Driver 2's numbers (design/C204_ON_FOOT.md section 1) on a
 * synthetic world (flat ground, a wall step, a deep-water strip, a few cars). Prints PASS / FAIL per check. */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "tanner.h"

static c204_s16 tbl[4096 * 2];
static int fails;

#define CHECK(cond, ...) do { if (cond) printf("PASS "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

typedef struct World { int step_x; int water_z; } World;

static c204_s32 w_ground(void* u, c204_s32 x, c204_s32 y, c204_s32 z)
{
    World* w = (World*)u;
    (void)y; (void)z;
    return (w->step_x && x > w->step_x) ? 2000 : 0;           /* a 2000-high step east of step_x */
}
static int w_blocked(void* u, c204_s32 x, c204_s32 y, c204_s32 z) { (void)u; (void)x; (void)y; (void)z; return 0; }
static int w_deep(void* u, c204_s32 x, c204_s32 y, c204_s32 z)
{
    World* w = (World*)u;
    (void)x; (void)y;
    return w->water_z && z > w->water_z;
}
static int w_exit_blocked_left;
static int w_exit(void* u, c204_s32 x, c204_s32 y, c204_s32 z, c204_s16 d) { (void)u; (void)y; (void)z; (void)d; return w_exit_blocked_left && x < 0; }

int main(void)
{
    int i;
    for (i = 0; i < 4096; i++) {
        tbl[i * 2] = (c204_s16)lround(4096.0 * sin(i * 2.0 * M_PI / 4096.0));
        tbl[i * 2 + 1] = (c204_s16)lround(4096.0 * cos(i * 2.0 * M_PI / 4096.0));
    }
    World w = { 0, 0 };
    C204Car cars[6];
    memset(cars, 0, sizeof(cars));
    C204Env e;
    memset(&e, 0, sizeof(e));
    e.user = &w; e.ground = w_ground; e.blocked_surface = w_blocked; e.deep_water = w_deep; e.exit_blocked = w_exit;
    e.rcossin = tbl; e.cars = cars; e.ncars = 4;

    /* 1. TannerStuckInCar */
    CHECK(!c204_stuck_in_car(1, 0, 1, 0, 10239, 4096, 0), "exit allowed at wheel_speed 10239");
    CHECK(c204_stuck_in_car(1, 0, 1, 0, 10240, 4096, 0), "stuck at wheel_speed 10240");
    CHECK(!c204_stuck_in_car(1, 0, 1, 0, -10240, 4096, 0) && c204_stuck_in_car(1, 0, 1, 0, -10241, 4096, 0), "reverse limit -10240");
    CHECK(!c204_stuck_in_car(1, 658, 1, 0, 0, 4096, 0) && c204_stuck_in_car(1, 659, 1, 0, 0, 4096, 0), "felony limit 658 (cops know position)");
    CHECK(!c204_stuck_in_car(1, 4096, 0, 0, 0, 4096, 0), "high felony but position lost: exit allowed");
    CHECK(c204_stuck_in_car(1, 0, 1, 1, 0, 4096, 0), "rear wheels in water: stuck");
    CHECK(c204_stuck_in_car(1, 0, 1, 0, 0, 99, 0) && !c204_stuck_in_car(1, 0, 1, 0, 0, 100, 0), "upside down m11 <= 99: stuck");
    CHECK(c204_stuck_in_car(1, 0, 1, 0, 0, 4096, 1), "doors locked: stuck");

    /* 2. getting out of car 0 (at the origin, heading 0, half width 200) */
    cars[0].kind = C204_CAR_CIV; cars[0].dir = 0; cars[0].half_w = 200; cars[0].half_l = 450; cars[0].m11 = 4096;
    cars[0].y = 160;
    C204Tanner t;
    CHECK(c204_begin_exit(&t, &e, 0) == 1, "begin exit");
    CHECK(t.x == -290 && t.z == 0 && t.y == 130 && t.exit_side == 0, "exit point = car - (half width + 90) on the left: (%d,%d,%d)", t.x, t.y, t.z);
    CHECK(t.dir == -1024 || t.dir == 1024, "faces away from the car: dir %d", t.dir);
    w_exit_blocked_left = 1;
    C204Tanner t2;
    CHECK(c204_begin_exit(&t2, &e, 0) == 1 && t2.x == 290 && t2.exit_side == 1, "left side blocked -> right side (%d)", t2.x);
    w_exit_blocked_left = 0;
    c204_u32 ev = 0;
    int n = 0;
    while (!(ev & C204_EV_EXIT_DONE) && n < 100) { ev = c204_step(&t, &e, 0, 0, 0); n++; }
    CHECK(n == 15 && (ev & C204_EV_DOOR_CLOSE), "exit animation 15 frames (%d), door close at the end", n);
    CHECK((t.dir & 4095) == 2048, "after the exit Tanner faces car dir - 2048 (%d)", t.dir);

    /* 3. run forward (CROSS): first frame sets up, then 40 units / frame along dir - 2048 = the car's heading 0 (+z) */
    c204_s32 z0 = t.z, x0 = t.x;
    ev = c204_step(&t, &e, C204_PAD_CROSS, 0, 0);
    CHECK(t.state == C204_ST_RUNNER && t.z == z0, "run starts (no move on the setup frame)");
    int steps = 0;
    for (i = 0; i < 16; i++) { ev = c204_step(&t, &e, C204_PAD_CROSS, 0, 0); steps += !!(ev & (C204_EV_STEP0 | C204_EV_STEP1)); }
    CHECK(t.z - z0 == 640 && t.x == x0, "16 frames x 40 = 640 units (%d)", t.z - z0);
    CHECK(steps == 2, "footsteps at frames 3 and 11 (%d in one 16-frame cycle)", steps);
    c204_step(&t, &e, 0, 0, 0);
    CHECK(t.state == C204_ST_NONE, "release -> stand");

    /* 4. turn on the spot: ramp 8, 16, ... 64 per frame */
    c204_step(&t, &e, 0, 0, 0);
    int ok = 1, prev = t.dir, rates[10];
    for (i = 0; i < 10; i++) { c204_step(&t, &e, C204_PAD_RIGHT, 0, 0); rates[i] = ((t.dir - prev) + 6144) % 4096 - 2048; prev = t.dir; }
    for (i = 0; i < 10; i++) if (rates[i] != (i < 8 ? 8 * (i + 1) : 64)) ok = 0;
    CHECK(ok, "turn ramp %d %d %d .. %d", rates[0], rates[1], rates[2], rates[9]);

    /* 5. idle watch after 120 still frames, then back to standing */
    for (i = 0; i < 20; i++) c204_step(&t, &e, 0, 0, 0);
    C204Tanner t3 = t;
    t3.interest = 0; t3.doing_turn = 0;
    for (i = 0; i < 119; i++) c204_step(&t3, &e, 0, 0, 0);
    CHECK(t3.state == C204_ST_NONE, "no watch before 120 frames");
    c204_step(&t3, &e, 0, 0, 0);
    CHECK(t3.state == C204_ST_ANIM && t3.action == C204_TIME, "watch animation at 120");
    for (i = 0; i < 100 && t3.state == C204_ST_ANIM; i++) c204_step(&t3, &e, 0, 0, 0);
    CHECK(t3.state == C204_ST_NONE && i > 30, "watch plays, holds 12, plays back (%d frames)", i);

    /* 6. getting in: nearest car, range 2 x half width, speed limit, police */
    C204Tanner t4 = t;
    t4.x = 0; t4.z = 0; t4.y = 130;
    cars[0].kind = C204_CAR_NONE;
    cars[1].kind = C204_CAR_CIV; cars[1].x = 350; cars[1].z = 0; cars[1].y = 160; cars[1].half_w = 200; cars[1].half_l = 450;
    cars[1].m11 = 4096; cars[1].parked = 1;
    int cop;
    CHECK(c204_pick_car(&t4, &e, &cop) == 1, "parked civ car at 350 < 400 = 2 x half width: enterable");
    cars[1].x = 401;
    CHECK(c204_pick_car(&t4, &e, &cop) == -1, "at 401: out of range");
    cars[1].x = 350; cars[1].wheel_speed = 12288;
    CHECK(c204_pick_car(&t4, &e, &cop) == -1, "moving (wheel_speed 12288): not enterable");
    cars[1].wheel_speed = 0;
    cars[2].kind = C204_CAR_COP; cars[2].x = 300; cars[2].y = 160; cars[2].half_w = 200; cars[2].m11 = 4096;
    CHECK(c204_pick_car(&t4, &e, &cop) == -1 && cop == 1, "nearest is a police car: nothing, police message");
    cars[2].kind = C204_CAR_NONE;
    ev = c204_step(&t4, &e, C204_PAD_TRIANGLE, 0, 0);
    CHECK((ev & C204_EV_ENTER_START) && (ev & C204_EV_DOOR_OPEN) && !(ev & C204_EV_HEY) && t4.enter_car == 1, "get in started (parked: no 'Hey')");
    n = 1;
    while (!(ev & C204_EV_ENTER_DONE) && n < 100) { ev = c204_step(&t4, &e, 0, 0, 0); n++; }
    CHECK(n == 16 && !t4.on_foot, "get-in done after %d frames", n);
    C204Tanner t5 = t;
    t5.x = 0; t5.z = 0; t5.y = 130; t5.state = C204_ST_NONE;
    cars[1].parked = 0;
    ev = c204_step(&t5, &e, C204_PAD_TRIANGLE, 0, 0);
    CHECK((ev & C204_EV_HEY), "driven traffic car: driver pulled out ('Hey!')");

    /* 7. slope stop + drowning */
    C204Tanner t6 = t;
    t6.x = 0; t6.z = 0; t6.y = 130; t6.dir = 2048 + 1024; t6.state = C204_ST_NONE; t6.flags = 0;   /* looking +x */
    w.step_x = 30;
    c204_step(&t6, &e, C204_PAD_CROSS, 0, 0);
    c204_step(&t6, &e, C204_PAD_CROSS, 0, 0);
    CHECK(t6.stop && t6.x == 0, "2000-high step 40 ahead: Tanner stops (x %d)", t6.x);
    w.step_x = 0;
    w.water_z = -1000000;
    C204Tanner t7 = t;
    t7.state = C204_ST_NONE;
    c204_u32 all = 0;
    for (i = 0; i < 64; i++) all |= c204_step(&t7, &e, 0, 0, 0);
    CHECK((all & C204_EV_DYING) && t7.dying, "deep water: dying at frame 64");
    all = 0;
    for (i = 0; i < 38; i++) all |= c204_step(&t7, &e, C204_PAD_CROSS, 0, 0);
    CHECK(!(all & C204_EV_GAME_OVER) && t7.dying == 40, "no game over up to dying 40 (%d)", t7.dying);
    all |= c204_step(&t7, &e, 0, 0, 0);
    CHECK((all & C204_EV_GAME_OVER), "game over at dying 41 = 39 frames after drowning (Driver 2: dying > 40)");

    /* 8. door camera (view 5) beside car 1 */
    c204_s32 cx, cy, cz;
    c204_door_camera(&e, &cars[1], 0, &cx, &cy, &cz);
    CHECK(cy == cars[1].y + 200, "door camera 200 above the car (%d,%d,%d)", cx, cy, cz);

    /* 9. C245 door zones: a bus (half 260 x 1000, heading +z) only at its driver door, either side */
    {
        C204Tanner t8 = t;
        t8.y = 130; t8.state = C204_ST_NONE;
        e.ncars = 6;
        for (i = 0; i < e.ncars; i++) cars[i].kind = C204_CAR_NONE;
        cars[3].kind = C204_CAR_CIV; cars[3].x = 0; cars[3].z = 0; cars[3].y = 160; cars[3].dir = 0;
        cars[3].half_w = 260; cars[3].half_l = 1000; cars[3].m11 = 4096; cars[3].wheel_speed = 0;
        cars[3].door_f = 0; cars[3].door_b = 0;
        e.door_zones = 1;
        t8.x = 340; t8.z = 700;
        CHECK(c204_pick_car(&t8, &e, &cop) == 3, "bus: at the door (side 80 out, 300 behind the front): enterable");
        t8.x = -340;
        CHECK(c204_pick_car(&t8, &e, &cop) == 3, "bus: other side door: enterable");
        t8.x = 340; t8.z = 0;
        CHECK(c204_pick_car(&t8, &e, &cop) == -1, "bus: middle of the side: not enterable");
        t8.x = 0; t8.z = 1080;
        CHECK(c204_pick_car(&t8, &e, &cop) == -1, "bus: in front: not enterable");
        t8.x = 340; t8.z = -900;
        CHECK(c204_pick_car(&t8, &e, &cop) == -1, "bus: rear: not enterable");
        t8.x = 500; t8.z = 700;
        CHECK(c204_pick_car(&t8, &e, &cop) == -1, "bus: 240 off the side (> 120 reach): not enterable");
        cars[3].door_f = 990; cars[3].door_b = 700; t8.x = 340; t8.z = 950;
        CHECK(c204_pick_car(&t8, &e, &cop) == 3, "per-car window (flat front 700..990): enterable at 950");
        t8.z = 600;
        CHECK(c204_pick_car(&t8, &e, &cop) == -1, "per-car window: not at 600");
        cars[3].door_f = 0; cars[3].door_b = 0; t8.z = 700;
        cars[4].kind = C204_CAR_CIV; cars[4].x = 600; cars[4].z = 700; cars[4].y = 160; cars[4].dir = 0;
        cars[4].half_w = 186; cars[4].half_l = 520; cars[4].m11 = 4096;
        CHECK(c204_pick_car(&t8, &e, &cop) == 3, "a car parked nearer (centre 260 away) does not steal the bus door");
        cars[3].wheel_speed = 12288;
        CHECK(c204_pick_car(&t8, &e, &cop) == -1, "moving bus: not enterable");
        cars[5].kind = C204_CAR_COP; cars[5].x = 300; cars[5].z = 600; cars[5].y = 160; cars[5].half_w = 186; cars[5].half_l = 520; cars[5].m11 = 4096;
        CHECK(c204_pick_car(&t8, &e, &cop) == -1 && cop == 1, "nearest is a patrol cop: nothing, police flag");
        e.door_zones = 0;
    }

    /* C635 (#404): TRIANGLE at a switch while the idle fidget (TIME) plays backwards: off = Driver 2's loop, on = one press */
    for (int fix = 0; fix < 2; fix++)
        for (int st = 0; st < 3; st++) {
            C204Tanner p; int f, hits = 0, back = -1;
            memset(&p, 0, sizeof(p));
            p.on_foot = 1; p.y = 130; e.collide = 0; e.action_needed = 0; e.press_fix = fix;
            if (st) { p.state = C204_ST_ANIM; p.action = C204_TIME; p.flags = 0x10; }
            for (f = 0; st && f < 200 && !(st == 1 ? (p.flags & 4) && p.frame == 8 : p.frame == 7); f++)
                c204_step(&p, &e, 0, 0, 0);
            e.action_needed = 1;
            c204_step(&p, &e, C204_PAD_ACTION, 0, 0);
            for (f = 0; f < 150; f++) {
                hits += c204_action_happening(&p);
                if (p.state != C204_ST_PRESS && back < 0) back = f;
                c204_step(&p, &e, 0, 0, 0);
            }
            e.action_needed = 0;
            printf("     press fix %d, start %s: action frames %d in 150, press over after %d\n", fix, st == 0 ? "standing" : st == 1 ? "fidget backwards" : "fidget forwards", hits, back);
            if (st == 1 && !fix) CHECK(hits > 5 && back < 0, "C635 off: Driver 2's endless press reproduced");
            else CHECK(hits == 1 && back > 0, "C635: one action, press ends");
        }
    e.press_fix = 0;

    printf("%s (%d failed)\n", fails ? "FAIL" : "ALL PASS", fails);
    return fails != 0;
}
