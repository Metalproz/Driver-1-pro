/* C268 U1 (Infrastructure #75, 08.11.): Driver 2's mission engine core, ported from REDRIVER2 src_rebuild/Game/C/mission.c
 * (LoadMission, HandleMission, HandleMissionThreads, MRCommand / MROperator / MRFunction, MRProcessTarget, MRRequestCar /
 * MRHandleCarRequests, HandleTimer, SetPlayerMessage / SetMissionMessage, CompleteAllActiveTargets, SetMissionComplete /
 * SetMissionFailed / SetMissionOver, HandleGameOver's death rules, SetCarToBeStolen).
 *
 * One C core, two builds (as C129 / C204): integer-only, no libc, no pointers inside the state (offsets / indices), so the
 * whole state is one flat block the Driver 1 binding keeps in guest memory (rewind, save states and replays re-run it) and
 * a mipsel build can place in guest RAM (M8). All positions / radii / distances are Driver 2 units (the binding converts
 * the Driver 1 world, x1.32, to Driver 2 units): the mission rules stay exactly Driver 2's.
 *
 * Not in U1 (logged as 'note' events, see U2_NOTE_*): in-game cutscenes (PlayCutscene = no-op), chases / lead AI / mission
 * events / bombs / multi-car events, proximity bar, cops settings (recorded only). */
#ifndef U2_CORE_H
#define U2_CORE_H
#include <stdint.h>
#include "u2_carsim.h"   /* #79: U2SimCar (the chase stream car in the state) */

#define U2_MAGIC        0x31455532u      /* "2UE1" */
#define U2_MAX_TARGETS  16
#define U2_MAX_THREADS  16
#define U2_STACK        16
#define U2_DATA_MAX     6144             /* the largest story mission is 5.8 KB */

/* MS_MISSION header words (dr2types.h; 132 bytes; word 9 = short timer | short timerFlags << 16) */
enum {
    H_ID = 0, H_SIZE, H_CITY, H_TIME, H_WEATHER, H_STARTX, H_STARTZ, H_ROT, H_TYPE, H_TIMERW, H_STRINGS,
    H_COPSPEED, H_COPPOWER, H_COPMIN, H_COPMAX, H_MSG_WRECK, H_MSG_TIME, H_MSG_COMPLETE, H_REGION, H_ROUTE, H_MSG_DROWN,
    H_PCAR, H_PCOL, H_MAXDMG, H_RES0, H_RES1, H_RES2, H_RES3, H_RES4, H_NCUT, H_MSG_TITLE, H_MSG_POLICE, H_MSG_DOORS,
    H_WORDS
};
#define U2_HDR_TIMER(h)      ((int32_t)(int16_t)((uint32_t)(h)[H_TIMERW] & 0xFFFFu))
#define U2_HDR_TIMERFLAGS(h) ((int32_t)(((uint32_t)(h)[H_TIMERW] >> 16) & 0xFFFFu))
/* MS_TARGET words (64 bytes) */
enum { T_TYPE = 0, T_FLAGS, T_DISP, T_X, T_Z, T_D5, T_D6, T_D7, T_D8, T_D9, T_D10, T_D11, T_D12, T_D13, T_D14, T_D15 };
/* point: T_D5 radius, T_D6 posY, T_D7 height, T_D8 loseTailMessage, T_D9 actionFlag
 * car:   T_D5 rotation, T_D6 slot, T_D7 model, T_D8 palette, T_D9 type, T_D10 flags, T_D11 cutscene, T_D12 maxDistance,
 *        T_D13 maxDamage / closeMessages, T_D14 tooFarMessage / farMessages, T_D15 gettingFarMessage */
enum { TGT_POINT = 1, TGT_CAR = 2, TGT_EVENT = 3, TGT_P2START = 4, TGT_MULTICAR = 5 };

#define TF_ACTIVE_P1     0x1
#define TF_COMPLETED_P1  0x2
#define TF_COMPLETED_P2  0x100
#define TF_VISIBLE_P1    0x200
#define TF_VISIBLE_P2    0x400
#define TF_ACTIVE_P2     0x800
#define TF_CAR_SAVED     0x10
#define TF_CAR_PLAYER    0x20
#define TF_EVENT_TRIG    0x1000
#define TF_PT_BOAT       0x100000
#define TF_PT_STOPCOPS   0x200000
#define TF_PT_MUSTCAR    0x800000
#define TF_CAR_PINGED    0x40000000
#define CF_RANDOMCHASE   0x1
#define CF_BOMBS         0x4
#define CF_ISCOP         0x8
#define CF_PROXIMITY     0x10
#define CF_STEAL         0x30
#define CF_ESCAPE        0x40
#define CF_CNR           0x50
#define CF_TO_BE_STOLEN  0x10000
#define CF_FLIPPED       0x40000
#define CF_DAMAGED       0x80000
#define CF_PED_ESCAPES   0x100000
#define CF_DETONATOR     0x200000
#define CF_SET_PLAYERCAR 0x800000

#define TIMER_ACTIVE     0x1
#define TIMER_COUNTER    0x2
#define TIMER_PAUSED     0x4
#define TIMER_COMPLETE_ON_OUT 0x8
#define TIMER_BOMB_COUNTDOWN  0x10
#define TIMER_BOMB_TRIGGERED  0x20       /* C791: dr2types.h TIMER_FLAG_BOMB_TRIGGERED (mdraw.c DrawTimer hides the timer) */
#define MTF_BOMB_TIMER   0x1000
#define MTF_BOMB_COUNTDOWN 0x2000
#define MTF_COMPLETE_ON_OUT 0x4000
#define MTF_COUNTER      0x8000

/* end state */
enum { U2_RUNNING = 0, U2_OVER_FAILED = 1, U2_OVER_COMPLETE = 2 };
enum { U2_FAIL_NONE = 0, U2_FAIL_TIME = 1, U2_FAIL_WRECK = 2, U2_FAIL_DROWN = 3, U2_FAIL_MESSAGE = 4 };

/* notes to the binding (events the core does not implement itself in U1, or that need the engine) */
enum {
    U2_NOTE_CUTSCENE = 1,      /* a = cutscene index (no-op in U1) */
    U2_NOTE_EVENT,             /* a = event id */
    U2_NOTE_FELONY,            /* a = value */
    U2_NOTE_DOORS,             /* a = 0 / 1 */
    U2_NOTE_CAMERA,
    U2_NOTE_MULTICAR,          /* a = target */
    U2_NOTE_UNSUPPORTED,       /* a = target, b = what (1 chase stream, 2 lead AI, 3 event target / boat point, 5 van drives
                                * a bit, 6 bomb thrower, 7 escaping driver, 8 Tanner action, 9 stop-cops zone) */
    U2_NOTE_COPS,              /* a = variable id, b = value */
    U2_NOTE_TARGET_DONE,       /* a = target */
    U2_NOTE_COMPLETE,
    U2_NOTE_FAILED,            /* a = reason */
    U2_NOTE_CHEAT,             /* a = bits (AwardPlayerCheat) */
    U2_NOTE_RAIN,
    U2_NOTE_BERM,              /* #90: a = car id (BombThePlayerToHellAndBack(gCarWithABerm): bomb countdown out / the player dying) */
    U2_NOTE_CARDAMAGE,         /* U2-B: a = car id, b = its new totalDamage (D2 units; mission.c case 0 SetCarToBeStolen) */
    U2_NOTE_SAY,               /* C396 (#125): a = phrase (gamesnd.c MissionSay) */
    U2_NOTE_CONFUSED           /* C619 (#198): a = car id, b = target (mission.c SetConfusedCar: the lead / CnR car stops, CIV_AI) */
};

typedef struct U2Thread { int32_t active, pc, sp, player; int32_t stack[U2_STACK]; } U2Thread;
typedef struct U2Timer { int32_t flags, count; } U2Timer;

/* the whole mission state: flat, little-endian ints only (guest memory image) */
typedef struct U2State {
    uint32_t magic;
    int32_t mission, active, frame;
    int32_t over, fail_reason, gameover_delay;      /* gameover_delay: -1 running, 60 .. 0 (D2 SetMissionOver), then over */
    int32_t ended;                                   /* 1 = the delay ran out: the binding shows the end menu */
    int32_t msg_off[2], msg_prio[2], msg_timer[2];   /* string offset into the strings block (-1 none) */
    U2Timer timer[2];
    int32_t car_target;                              /* MRRequestCar: target index or -1 */
    int32_t steal_msg, chase_target, chase_hit_delay;
    int32_t lock_doors, felony, cop_min, cop_max, cop_speed, cop_power;
    int32_t prev_cops, got_in_stolen, dying, tanner_death, upside;
    int32_t max_damage;
    int32_t script_off, strings_off;                 /* byte offsets inside data[] */
    int32_t n_threads_run, last_cmd;                 /* test aids: thread steps this frame, last command word */
    int32_t done_mask;                               /* targets completed (bit per target), for the status block */
    int32_t tunit;                                   /* #76 CHI_U2_TIMESCALE: timer counts per script second (3000 = Driver 2) */
    int32_t chase_over, chase_wanted;                /* #77: chase stream ended (binding) / the cutscene index TriggerChase wanted */
    int32_t new_lead_delay, dmgbar_max, dmgbar_pos;  /* #77: NewLeadDelay, DamageBar (max / position) */
    int32_t proxy_dist;                              /* #77: ProxyBar.position (tail distance), 0 = no bar */
    U2Thread th[U2_MAX_THREADS];
    int32_t data_len;
    uint8_t data[U2_DATA_MAX];                       /* header + 16 targets + script + strings (mutable copy) */
    /* #79: the chase stream car (the binding runs it: cutscene.c TriggerChase / ReleaseInGameCutscene + u2_carsim.c);
     * kept in the state so rewind / save states / replays restore it with the mission. cs_state 0 none, 1 running,
     * 2 released (the stream's length reached: Get gives the handbrake pad, chase_over set; or the hit budget used up),
     * 3 (CHI_U2_CHASEHIT) a released car at rest handed to Driver 1 (no sim / writes); cs_acc = timescale phase
     * (one sim step per tunit / 3000 game frames); cs_prev = the previous step's D2 x, z, direction (interpolation) */
    int32_t cs_state, cs_sub, cs_slot, cs_length, cs_acc, cs_prev[4], cs_nsmash, cs_model, cs_rec_off, cs_rec_n;
    int32_t cs_smash[64];
    U2SimCar cs_car;
    /* #79: event.c TriggerEvent (Chicago 2 / 3 / 4: the lifting bridges a mission holds): stage[10] and per leaf the held
     * timer (ev_bt = timer + 1, 0 = the free-roam loop) from game frame ev_bf (flag 0x100: counts up to 1001 and holds) */
    int32_t ev_stage[10], ev_bt[16], ev_bf[16];
    /* #79: handling.c ProcessCarPad's chase rubber band for the player (MainPlayer.targetCarId = the chase car since
     * TriggerChase): thrust x rb_num / 7000 by the distance band; rb_pow = the thrust scale from the target's powerRatio
     * when the player's is above 3050 (0 = the player's own) */
    int32_t rb_num, rb_pow;
    /* #87: event.c MultiCarEvent (M7's LORRY trucks T10 / T11): the static truck events placed so far (D2 x, z, rotation);
     * the binding draws them and adds them to Driver 1's EventCop collision list (u2_trucks.c) */
    int32_t mc_n, mc[7][3];
    /* #87: event.c TriggerEvent(0 / 1) in Chicago = the mission El train (missionTrain[i]): id + 1 and the game frame of
     * the trigger (C240 re-simulates the trains from the level start and applies it at that frame) */
    int32_t train_id, train_f;
    int32_t train_adv;                               /* #87: frames the train ran before (a skipped cutscene's CutsceneEvent) */
    /* #89 (CHI_U2_EVENTS2): Havana / Las Vegas / Rio mission events (event.c), the binding's state (chicago/u2/u2_events2.c).
     * dr_*: FixedEvent doors (rotation, active 0 / 1 closing / 2 opening, flags 0x200 = collides) per city door slot;
     * det_count: Detonator.count (TriggerEvent 1..3 in Vegas / Rio; the core's bomb timer reads it); boat_*: the ferry /
     * boat EVENT (StepFromToEvent: position, timer, node set) and boatOffset (D2); heli_*: Rio's helicopter (StepHelicopter) */
    int32_t dr_rot[6], dr_active[6], dr_flags[6];
    int32_t det_count;
    int32_t boat_on, boat_x, boat_z, boat_timer, boat_set, boat_moved, boat_off_z;
    int32_t heli_on, heli_x, heli_y, heli_z, heli_rot, heli_timer, heli_node, heli_lx, heli_lz, heli_dead;
    int32_t vt_on, vt_z[9];                          /* #89 r2: M22's Vegas train (9 carriages, D2 z; x fixed -68855) */
    int32_t boat_mask;                               /* #89 r2: carsOnBoat of the last frame (bit per Driver 1 car slot) */
    int32_t det_t, det_n;                            /* #89 r2: frames since the bomb timer ran out (DetonatorTimer), planted then */
    int32_t det_kill;                                /* #89 r3: the player was within 3000 of a HEY_MOMMA (ExplosionCollisionCheck) */
    /* #90 (CHI_U2_LEADAI): Driver 2's lead AI car (leadai.c via chicago/c129/d2lead.cpp): on (1 driving, 2 wrecked = confused),
     * Driver 1 car, target, FakeMotion (record parked), last Driver 1 damage (bcollide.c lead damage rules), LEAD_SAVE image */
    int32_t ld_on, ld_slot, ld_ti, ld_fake, ld_dmg, ld_save[64];
    /* #90 (CHI_U2_BOMBS): bomberman.c. Core: bm_car = gBombTargetVehicle (a THROWS_BOMBS target's car while processed), bm_berm =
     * gCarWithABerm (the DETONATOR car), car id + 1 (0 none). Binding: the throw delay / ring index, ThrownBombs[5] (flags, active,
     * rot, x, y, z, vx, vy, vz; D2 units, y down), job_fx.c explosion[5] (time, type, speed, x, y, z) */
    int32_t bm_car, bm_berm, bm_delay, bm_cur, bm[5][9], ex[5][6];
    int32_t boat_burnt;                              /* #89 r4: Rio's boat after its HEY_MOMMA (event.c flags 0x20: burnt colours) */
    /* #99 C317 (CHI_U2_CUTPLAY): an in-game cutscene played (cutscene.c). cut_hold: the binding sets it on PlayCutscene, the
     * thread loop stops (mission.c HandleMissionThreads: while (... !gInGameCutsceneActive && gInGameCutsceneDelay == 0)).
     * kp_*: the binding's cutscene state (u2_cutplay.c): state 0 none / 1 delay (bars grow, gInGameCutsceneDelay) / 2 playing,
     * sub, CutsceneFrameCnt, CutsceneLength, BlackBorderHeight, delay count, game frame at the trigger, mid-mission flag,
     * per stream its Driver 1 car (-1 none, 0 = the player's car), the camera words saved at the start */
    int32_t cut_hold;
    int32_t kp_state, kp_sub, kp_frame, kp_len, kp_border, kp_delay, kp_fc0, kp_mid, kp_scrz;
    int32_t kp_car[8], kp_save[8], kp_k[8];              /* kp_k: Driver 1 y - Driver 2 y x scale of each stream car (set at its start) */
    /* #98 C316 (CHI_U2_VANS, u2_vans.c): Caine's Compound vans (civ_ai.c CreateCivCarWotDrivesABitThenStops), per van: car id,
     * D2 start x / z, direction, distance driven (D2 x 16), state (1 driving, 2 stopped) */
    int32_t van_n, van[8][6];
    /* C353 (#115, CHI_C353): Driver 2's chase traffic (cutscene.c TriggerChase -> TriggerInGameCutsceneSystem: PingOutAllCivCars
     * AndCopCars + InitCivCars, MainPlayer.worldCentreCarId = the chase car; civ_ai.c PingInCivCar from the CUT sub's stored
     * PingBuffer, replays.c GetPingInfo): c353_fc0 = game frame at the chase start + 1 (0 = none; frameStart), c353_ppos =
     * PingBufferPos, c353_poff = the ping buffer's offset in the CUT file; counters for the runner (contacts of a traffic car
     * with the chase car, path-guard ping-outs / holds) */
    int32_t c353_fc0, c353_ppos, c353_poff, c353_contacts, c353_outs, c353_holds;
    /* C386 / C389 (#125, CHI_C386): the chase / tail stream car and M7's vans as REAL Driver 1 cars driven by scripted controls
     * (u2_c386.c): c386_on 1 = the chase car (cs_slot) is driven, 2 = released to Driver 1; c386_m = the matched route spot
     * (sim frame x 256); unstuck counters; statistics (frames, route deviation sum / max, time lag sum / max, distance to Driver
     * 2's car sum / max, hits, hits by the player, last damage word, summary logged); c386_van = per van 1 driving / 2 parked */
    int32_t c386_on, c386_m, c386_stuck, c386_rev, c386_n, c386_lat_sum, c386_lat_max, c386_lag_sum, c386_lag_max,
            c386_dev_sum, c386_dev_max, c386_hits, c386_phits, c386_dmg, c386_done, c386_van[8];
    int32_t c386_fc0;                                /* C386: the game frame of TriggerChase (the route's bridge states per step) */
    U2SimCar c386_car0;                              /* C386: the stream car at TriggerChase (the route is always built from it) */
    int32_t c386_tries, c386_tryspot, c386_recov;   /* C386: unstuck attempts at one route spot, re-placements out of sight */
    int32_t lastsay;                                 /* C396 (#125): mission.c lastsay (TAIL_GETTINGCLOSE / FAR said last; 0 = -1) */
    int32_t c397_gq, c397_ph, c397_pw, c397_pv, c397_tf, c397_pt;    /* C397 (#125): the real car's own steering response (g x 2^28, EMA) + last heading / wheel / speed; tf = thrust factor x 1000 matching Driver 2's acceleration, pt = last thrust */
    /* C437 / C440 (#145, u2_c437.c; appended: every offset above unchanged): c437_chase = gRandomChase of this launch (glaunch.c
     * GetRandomChase, 2..14; 0 = none), c440_ht / c440_rnd = gamesnd.c LeadHorn's horn_time / static rnd (-1 = UINT_MAX) */
    int32_t c437_chase, c440_ht, c440_rnd, c437_pad;
    /* C443 (#145, u2_c386.c; appended): the real chase car kept on Driver 2's route - frames lost (> 1200 off) / tilted, set-backs
     * out of sight, the learnt corner-grip factor (x 1000), the last frame's route deviation */
    int32_t c443_lost, c443_tilt, c443_recov, c443_aq, c443_plat, c443_pad[3];
    int32_t c443_pup, c443_pad2[3];                  /* C443: last frame's up (m11) of the chase car */
    /* C452 / C453 (#155, u2_c452.c; appended): the chase car's route-progress watchdog (chase id, best route index reached,
     * frames without progress, unstuck spot / tries, set-backs, frame of the last one), C453's cutscene hold frames, region reloads */
    int32_t c452_fc0, c452_best, c452_nf, c452_spot, c452_tries, c452_recov, c452_last, c453_hold, c453_n, c452_pad[3];
    /* C456 (#159, u2_c386.c; appended): the chase car's last heading (yaw damper), handbrake-turn frames / damped frames
     * (statistics), the thrust factor's learnt value (x 1000) */
    int32_t c456_ph, c456_hb, c456_dmp, c456_pad[5];
    /* C791 (#310, u2_c791.c; appended): M23's bomb-car ending (mission.c SetMissionComplete with TIMER_FLAG_BOMB_COUNTDOWN ->
     * event.c DetonatorTimer's gCurrentMissionNumber == 23 branch). c791_on = CHI_C791 (the binding sets it before every core frame);
     * c791_t = detonator.timer (0 idle), c791_cnt = its static count, cameraDelay (delay / type), the special camera (0 none, 1 SET,
     * 2 SET2) with camera_position x / y / z and camera_angle vx / vy (D2), rememberCameraAngle, eventHaze, Driver 1's camera height */
    int32_t c791_on, c791_t, c791_cnt, c791_delay, c791_dtype, c791_cam, c791_cx, c791_cy, c791_cz, c791_pitch, c791_yaw,
            c791_rax, c791_ray, c791_haze, c791_y1, c791_pad[3];
    /* C789 (#307, u2_c789.c; appended): mission.c gStopCops {radius, pos.vx, pos.vz} (D2 units; radius 0 = none), set by a point
     * target's TARGET_FLAG_POINT_STOP_COPS_TRIGGER (CHI_C789); u2_load zeroes it (= InitialiseMissionDefaults) */
    int32_t c789_stop[3], c789_pad;
} U2State;

/* what the binding tells the core every frame (Driver 2 units) */
typedef struct U2Player {
    int32_t x, y, z;          /* y: Driver 2 'up is negative'; only height targets use it */
    int32_t type;             /* 1 = in a car, 2 = on foot */
    int32_t car;              /* binding car id of the player's car (-1 on foot) */
    int32_t damage, upside_down_frames;
    int32_t in_water;         /* on foot: Tanner stands in deep water (Driver 2 GetSurfaceIndex -26 / -23) */
    int32_t wrecked_by_engine;/* 1 = the engine itself ended the game (Driver 1's drowning / wreck sequence) */
    int32_t cops_in_pursuit;
    int32_t tanner_action;    /* C530 (#183): 0 = the old Tanner-action rule (counted done after 1 s in the point); 1 = Driver 2's
                               * (mission.c: gTannerActionNeeded, done only on TannerActionHappening), not happening; 2 = the
                               * button-press animation is at frame 14 this frame (pedest.c TannerActionHappening) */
    int32_t d2wreck;          /* C613D2 (#198): 1 = Driver 2's wreck rule (mission.c HandleGameOver: car damage / upside down kill only
                               * with a bomb countdown or TannerStuckInCar(0)); 0 = the old rule (always) */
    int32_t stuck;            /* C613D2: ai.c TannerStuckInCar(0, player) of the player's car this frame */
    int32_t freeze_timer;     /* C631 (#204): 1 = the FREEZE TIMER cheat is on: a countdown that fails on running out stops (beyond D2) */
} U2Player;

typedef struct U2Env {
    void* u;
    /* MRCreateCar: make a stationary car for target t (D2 pos / rotation / model / palette / flags); return the binding
     * car id or -1 (no free slot this frame: retried next frame, as D2's requestStationaryCivCar) */
    int (*create_car)(void* u, const int32_t* target, int32_t* out_x, int32_t* out_z);
    /* 0 = the car is gone (pinged out); else its D2 position and total damage */
    int (*car_info)(void* u, int car, int32_t* x, int32_t* z, int32_t* damage);
    void (*note)(void* u, int what, int a, int b);
    /* #87: event.c TriggerEvent's returned position (D2 x, z) of event `id` once triggered (Chicago 0 / 1 = the mission
     * train's engine); 0 = unknown. NULL = event targets have no lose check (host tests) */
    int (*event_pos)(void* u, int id, int32_t* x, int32_t* z);
    /* C449 (#154, user rule beyond Driver 2, CHI_C449 = percent, binding default 0): 0 = Driver 2's TAIL_GETTINGFAR /
     * TAIL_TOOFAR; > 0 = both x far_pct / 100 (chase tooFar rule and the tail far rules; TAIL_TOOCLOSE / GETTINGCLOSE stay) */
    int32_t far_pct;
    /* C530 (#183): mission.c gTannerActionNeeded = 1 (Tanner stands in an action point this frame; only with
     * p->tanner_action != 0). NULL = none */
    void (*action_needed)(void* u);
} U2Env;

/* load mission `n` from a MISSIONS.BLK image; 0 = not a mission. unit = timer counts per script second (Driver 2: 3000 =
 * 100 per frame at 30 frames; <= 0 -> 3000): every timer the header or the script sets runs unit / 3000 times longer */
int u2_load(U2State* s, const uint8_t* blk, uint32_t blk_len, int n, int32_t unit);
/* one Driver 2 game frame (HandleMission); returns 1 while the mission runs */
int u2_frame(U2State* s, const U2Env* e, const U2Player* p);
/* helpers for the binding / HUD */
static inline int32_t* u2_hdr(U2State* s) { return (int32_t*)s->data; }
static inline int32_t* u2_tgt(U2State* s, int i) { return (int32_t*)(s->data + u2_hdr(s)[H_SIZE] + 64 * i); }
const char* u2_string(const U2State* s, int32_t off);      /* NULL for -1 / out of range */
int u2_timer_seconds(const U2State* s);                     /* -1 = no timer shown */
/* the active target the HUD points at (first visible point / car target), -1 none; *x / *z in D2 units */
int u2_active_target(U2State* s, const U2Env* e, int32_t* x, int32_t* z, int* kind);
/* U2-D (C268 finish): mission.c RegisterChaseHit - the player car touched car `slot` (handling.c CarCarCollision); 1 = counted */
int u2_register_chase_hit(U2State* s, int32_t slot);

#endif
