/* C268 U1: Driver 2's mission engine core (see u2_core.h). Port of REDRIVER2 src_rebuild/Game/C/mission.c; each function
 * names its Driver 2 original. Integer-only, no libc (builds for host and mipsel). */
#include "u2_core.h"

#define MISSION_IDENT 0x44324D53          /* 'D2MS' (mission.c MISSION_IDENT) */
#define TAIL_GETTINGCLOSE 7000             /* mission.c */
#define TAIL_GETTINGFAR   12900
#define TAIL_TOOCLOSE     4000
#define TAIL_TOOFAR       15900

static void u2_zero(void* p, int32_t n) { uint8_t* b = (uint8_t*)p; while (n-- > 0) *b++ = 0; }
static void u2_copy(void* d, const void* s, int32_t n) { uint8_t* a = (uint8_t*)d; const uint8_t* b = (const uint8_t*)s; while (n-- > 0) *a++ = *b++; }
static int32_t u2_rd32(const uint8_t* p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }

/* overmap.c Long2DDistance: |delta| via ratan2 + rsin / rcos = the 2D length; here an integer square root (same value
 * within Driver 2's own rounding of the table lookup) */
static uint32_t isqrt64(uint64_t v) {
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) { if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; }
    return (uint32_t)r;
}
static uint32_t dist2d(int32_t ax, int32_t az, int32_t bx, int32_t bz) {
    int64_t dx = (int64_t)ax - bx, dz = (int64_t)az - bz;
    return isqrt64((uint64_t)(dx * dx + dz * dz));
}

static int32_t* H(U2State* s) { return (int32_t*)s->data; }
static int32_t* TG(U2State* s, int i) { return (int32_t*)(s->data + H(s)[H_SIZE] + 64 * i); }
static uint32_t* SCRIPT(U2State* s) { return (uint32_t*)(s->data + s->script_off); }
static int32_t script_words(U2State* s) { return H(s)[H_STRINGS]; }

const char* u2_string(const U2State* s, int32_t off) {
    if (off < 0 || s->strings_off + off >= s->data_len) return 0;
    return (const char*)(s->data + s->strings_off + off);
}

/* mission.c LoadMission (data part; the shell part = the binding) + InitialiseMissionDefaults */
int u2_load(U2State* s, const uint8_t* blk, uint32_t blk_len, int n, int32_t unit) {
    u2_zero(s, (int32_t)sizeof *s);
    s->tunit = unit > 0 ? unit : 3000;   /* #76: CHI_U2_TIMESCALE (integer, PS1 path) */
    if (n <= 0 || (uint32_t)(n * 4 + 4) > blk_len) return 0;
    uint32_t hdr = (uint32_t)u2_rd32(blk + 4 * n), off = hdr & 0x7FFFFu, len = hdr >> 19;
    if (!hdr || off + len > blk_len || len > U2_DATA_MAX || len < 132u + 16u * 64u) return 0;
    u2_copy(s->data, blk + off, (int32_t)len);
    s->data_len = (int32_t)len;
    if (H(s)[H_ID] != MISSION_IDENT) return 0;
    s->magic = U2_MAGIC;
    s->mission = n;
    s->script_off = H(s)[H_SIZE] + U2_MAX_TARGETS * 64;
    s->strings_off = s->script_off + 4 * H(s)[H_STRINGS];
    if (s->strings_off > s->data_len) return 0;
    /* InitialiseMissionDefaults */
    s->active = 1;
    s->gameover_delay = -1;
    s->car_target = -1; s->steal_msg = -1; s->chase_target = -1;
    for (int i = 0; i < 2; i++) { s->msg_off[i] = -1; s->msg_prio[i] = 0; s->msg_timer[i] = 0; }
    s->max_damage = H(s)[H_MAXDMG] ? H(s)[H_MAXDMG] : 22000;
    /* LoadMission: timer */
    if (U2_HDR_TIMER(H(s)) || (U2_HDR_TIMERFLAGS(H(s)) & MTF_COUNTER)) {
        int32_t f = TIMER_ACTIVE;
        if (U2_HDR_TIMERFLAGS(H(s)) & MTF_COUNTER) f |= TIMER_COUNTER;
        if (U2_HDR_TIMERFLAGS(H(s)) & MTF_COMPLETE_ON_OUT) f |= TIMER_COMPLETE_ON_OUT;
        if (U2_HDR_TIMERFLAGS(H(s)) & MTF_BOMB_COUNTDOWN) f |= TIMER_BOMB_COUNTDOWN;
        s->timer[0].flags = f;
        s->timer[0].count = U2_HDR_TIMER(H(s)) * s->tunit;
    }
    s->cop_min = H(s)[H_COPMIN]; s->cop_max = H(s)[H_COPMAX];
    s->cop_speed = H(s)[H_COPSPEED]; s->cop_power = H(s)[H_COPPOWER];
    /* PreProcessTargets: boat offsets (the rest = chases / player-2 starts, not in U1) */
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = TG(s, i);
        if (t[T_TYPE] == TGT_POINT && (t[T_FLAGS] & TF_PT_BOAT)) { t[T_D10] = t[T_X]; t[T_D11] = t[T_Z]; }
    }
    /* GameInit: thread 0 runs the script from its start for player 0 */
    s->th[0].active = 1; s->th[0].pc = 0; s->th[0].sp = 0; s->th[0].player = 0;
    return 1;
}

/* mission.c SetPlayerMessage */
static void set_player_message(U2State* s, int pl, int32_t off, int prio, int seconds) {
    if (off < 0 || !u2_string(s, off) || pl < 0 || pl > 1) return;
    if (s->msg_timer[pl] != 0 && s->msg_prio[pl] > prio) return;
    s->msg_off[pl] = off; s->msg_prio[pl] = prio; s->msg_timer[pl] = seconds * 30;
}
/* mission.c SetMissionMessage (NumPlayers = 1) */
static void set_mission_message(U2State* s, int32_t off, int prio, int seconds) {
    if (off < 0 || !u2_string(s, off)) return;
    if (s->msg_timer[0] == 0 || s->msg_prio[0] <= prio) {
        s->msg_off[0] = off; s->msg_prio[0] = prio; s->msg_timer[0] = seconds == 0 ? 5 : seconds * 30;
    }
}
/* mission.c SetMissionOver (+ PauseMissionTimer(1)) */
static void set_mission_over(U2State* s, int mode) {
    s->timer[0].flags |= TIMER_PAUSED; s->timer[1].flags |= TIMER_PAUSED;
    s->gameover_delay = 60;
    s->over = mode;
    s->chase_target = -1;
}
/* mission.c SetMissionComplete (GAME_MISSION) */
static void set_mission_complete(U2State* s, const U2Env* e) {
    /* C791 (#310, CHI_C791 via s->c791_on, default OFF): mission.c SetMissionComplete, GAME_MISSION: a running bomb countdown
     * (MISSIONTIMER_FLAG_BOMB_COUNTDOWN, only M23's header) -> TIMER_FLAG_BOMB_TRIGGERED, DetonatorTimer() and return (the
     * mission is not complete yet). DetonatorTimer's first call (detonator.timer 0, M23 branch): SetSpecialCamera(SET, 0) = the
     * camera one frame later (cameraDelay), timer = 70, then timer-- ; the binding (u2_c791.c) runs the rest every frame and calls
     * this again with the countdown flag cleared */
    if (s->c791_on && s->mission == 23 && (s->timer[0].flags & TIMER_BOMB_COUNTDOWN)) {
        if (!s->c791_t) {
            s->timer[0].flags |= TIMER_BOMB_TRIGGERED;
            s->c791_delay = 1; s->c791_dtype = 1; s->c791_cnt = 0;
            s->c791_t = 70 - 1;
        }
        return;
    }
    set_mission_message(s, H(s)[H_MSG_COMPLETE], 3, 2);
    set_mission_over(s, U2_OVER_COMPLETE);
    if (e->note) e->note(e->u, U2_NOTE_COMPLETE, 0, 0);
}
/* mission.c SetMissionFailed */
static void set_mission_failed(U2State* s, const U2Env* e, int reason) {
    if (reason == U2_FAIL_TIME) set_mission_message(s, H(s)[H_MSG_TIME], 3, 2);
    s->fail_reason = reason;
    set_mission_over(s, U2_OVER_FAILED);
    if (e->note) e->note(e->u, U2_NOTE_FAILED, reason, 0);
}

/* mission.c HandleTimer */
static void handle_timer(U2State* s, const U2Env* e, U2Timer* t) {
    if ((t->flags & TIMER_PAUSED) || !(t->flags & TIMER_ACTIVE)) return;
    if (t->flags & TIMER_COUNTER) { t->count += 100; if (t->count > 10799999) t->count = 10799999; return; }
    t->count -= 100;
    if (t->count < 1) {
        /* #89: BombTimer (MRCommand 0x1000042, M30 / M35): mission.c HandleTimer -> event.c DetonatorTimer at
         * detonator.timer 0: fewer than 3 detonators planted = their explosions and 0 (the timer runs out: failed); all 3 =
         * the big explosion sequence and 1 -> the BOMB_TIMER flag goes, the timer restarts at 9000 (3 s) with flags |= 0x28
         * (complete on out | bomb triggered). det_count = Detonator.count (the binding counts TriggerEvent 1..3) */
        if ((U2_HDR_TIMERFLAGS(H(s)) & MTF_BOMB_TIMER) && s->det_count >= 3) {
            H(s)[H_TIMERW] = (int32_t)((uint32_t)H(s)[H_TIMERW] & ~((uint32_t)MTF_BOMB_TIMER << 16));
            t->count = 3 * s->tunit;
            t->flags |= 0x28;
            if (e->note) e->note(e->u, U2_NOTE_EVENT, 0x100 + 3, -1);   /* binding: the detonators' explosion sequence */
            return;
        }
        if ((U2_HDR_TIMERFLAGS(H(s)) & MTF_BOMB_TIMER) && e->note) e->note(e->u, U2_NOTE_EVENT, 0x100 + s->det_count, -1);
        if (t->flags & TIMER_COMPLETE_ON_OUT) { if (s->gameover_delay == -1) set_mission_complete(s, e); }
        else {
            if (s->gameover_delay == -1) set_mission_failed(s, e, U2_FAIL_TIME);
            if ((t->flags & TIMER_BOMB_COUNTDOWN) && e->note) e->note(e->u, U2_NOTE_BERM, s->bm_berm - 1, 0);   /* #90 */
        }
        t->count = 0;
    }
}

/* mission.c CompleteAllActiveTargets */
static void complete_all_active(U2State* s, int pl) {
    int32_t f1 = pl == 0 ? TF_ACTIVE_P1 : TF_ACTIVE_P2, f2 = pl == 0 ? TF_COMPLETED_P1 : TF_COMPLETED_P2;
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = TG(s, i);
        if (t[T_TYPE] >= TGT_POINT && t[T_TYPE] <= TGT_EVENT && (t[T_FLAGS] & f1)) { t[T_FLAGS] &= ~f1; t[T_FLAGS] |= f2; s->done_mask |= 1 << i; }
    }
}
/* mission.c TargetComplete */
static int target_complete(U2State* s, int i, int pl) {
    int32_t f = pl == 0 ? TF_COMPLETED_P1 : pl == 1 ? TF_COMPLETED_P2 : (TF_COMPLETED_P1 | TF_COMPLETED_P2);
    return (TG(s, i)[T_FLAGS] & f) == f;
}
/* mission.c SetCarToBeStolen */
static void set_car_to_be_stolen(U2State* s, int i, int pl) {
    int32_t* t = TG(s, i);
    if (t[T_D10] & CF_SET_PLAYERCAR) t[T_FLAGS] |= TF_CAR_SAVED;
    t[T_D9] = 1; t[T_D10] = CF_STEAL; t[T_D12] = 0;
    set_player_message(s, pl, s->steal_msg, 2, 2);
}

/* mission.c threads: MRPush / MRPop / MRGetVariable / MRGetParam / MRSetVariable / MRJump / MRStartThread / MRStopThread */
static void push(U2Thread* t, int32_t v) { if (t->sp < U2_STACK) t->stack[t->sp++] = v; }
static int32_t pop(U2Thread* t) { return t->sp > 0 ? t->stack[--t->sp] : 0; }
static int32_t get_var(U2State* s, U2Thread* t, uint32_t v) {
    switch (v) {
    case 0x2000008u: return s->timer[t->player & 1].count / s->tunit;   /* script seconds (#76: scaled) */
    case 0x2000100u: return s->cop_speed;
    case 0x2000101u: return s->cop_power;
    case 0x2000102u: return s->cop_min;
    case 0x2000103u: return s->cop_max;
    }
    return 0;
}
static int32_t get_param(U2State* s, U2Thread* t) {
    int32_t v = pop(t);
    switch ((uint32_t)v & 0xFF000000u) {
    case 0u: case 0xFF000000u: return v;
    case 0x2000000u: return get_var(s, t, (uint32_t)v);
    }
    return 0;
}
static void set_var(U2State* s, const U2Env* e, U2Thread* t, uint32_t var, int32_t v) {
    switch (var) {
    case 0x2000008u: s->timer[t->player & 1].count = v * s->tunit; break;   /* #76: added time scales too */
    case 0x2000100u: s->cop_speed = v; break;
    case 0x2000101u: s->cop_power = v; break;
    case 0x2000102u: s->cop_min = v; break;
    case 0x2000103u: s->cop_max = v; break;
    default: return;
    }
    if (var != 0x2000008u && e->note) e->note(e->u, U2_NOTE_COPS, (int)(var & 0xFFF), v);
}
static int stop_thread(U2Thread* t) { t->active = 0; return 0; }
static int jump(U2Thread* t, int32_t j) {
    if ((uint32_t)(j + 2) < 3u) return stop_thread(t);
    t->pc += j;
    return j >= 0;                          /* ~jump >> 31: backwards jumps end this frame's run of the thread */
}
static void start_thread(U2State* s, U2Thread* caller, int32_t addr, int pl) {
    for (int i = 0; i < U2_MAX_THREADS; i++)
        if (!s->th[i].active) { s->th[i].active = 1; s->th[i].pc = caller->pc + addr; s->th[i].player = pl; s->th[i].sp = 0; break; }
}

/* mission.c MRProcessTarget: point + car targets (U1); chase / lead / event / proximity are reported, not run */
static int process_target(U2State* s, const U2Env* e, const U2Player* p, U2Thread* th, int ti) {
    int32_t* t = TG(s, ti);
    int pl = th->player, ret = 0;
    if (target_complete(s, ti, pl)) return 1;
    t[T_FLAGS] |= pl == 0 ? (TF_VISIBLE_P1 | TF_ACTIVE_P1) : (TF_VISIBLE_P2 | TF_ACTIVE_P2);
    switch (t[T_TYPE]) {
    case TGT_POINT: {
        int32_t tx = t[T_X], tz = t[T_Z];
        if (t[T_FLAGS] & TF_PT_BOAT) {                           /* #89: OffsetTarget (event.c: target - boatOffset) */
            if (s->boat_on) { t[T_X] = t[T_D10]; t[T_Z] = t[T_D11] - s->boat_off_z; tx = t[T_X]; tz = t[T_Z]; }
            else if (e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 3);
        }
        else if (t[T_FLAGS] & TF_PT_STOPCOPS) { t[T_FLAGS] &= ~TF_PT_STOPCOPS; if (e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 9); }   /* gStopCops zone: not ported */
        if (dist2d(tx, tz, p->x, p->z) <= (uint32_t)t[T_D5]) {
            if (t[T_D7] != 0) {                                  /* height target (Train pursuit) */
                int32_t dy = t[T_D6] + p->y; if (dy < 0) dy = -dy;
                if (t[T_D7] < dy) t[T_D9] &= ~0xFFF0;
            }
            int32_t af = t[T_D9];
            if (af && p->tanner_action) {
                /* C530 (#183): Driver 2's own rule (mission.c MRProcessTarget): the counter + message as below, gTannerActionNeeded
                 * = 1 (TRIANGLE = SetupPressButton), done only on TannerActionHappening (the press animation at frame 14) */
                int32_t val = ((af & 0xFFF0) >> 4) + 1;
                if ((af & 0xF) <= val / 30) set_player_message(s, pl, af >> 16, 2, 0);
                t[T_D9] = ((af >> 16) << 16) | (val << 4) | (af & 0xF);
                if (e->action_needed) e->action_needed(e->u);
                if (p->tanner_action == 2) ret = 1;
            } else if (af) {
                /* Tanner action (bombs, garage doors) = U5+: counted as done once he stands there 1 s */
                if (!(af & 0xFFF0) && e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 8);
                int32_t val = ((af & 0xFFF0) >> 4) + 1;
                if ((af & 0xF) <= val / 30) set_player_message(s, pl, af >> 16, 2, 0);
                t[T_D9] = ((af >> 16) << 16) | (val << 4) | (af & 0xF);
                if (val >= 30) ret = 1;
            } else if (t[T_D8] != -1 && p->cops_in_pursuit) {   /* lose tail */
                if (s->msg_timer[0] == 0 && s->prev_cops == 0) {
                    set_player_message(s, pl, t[T_D8], 2, 2);
                    s->prev_cops = p->cops_in_pursuit;
                }
            } else { ret = 1; s->prev_cops = 0; }
            if (!ret) return 0;
            if (t[T_FLAGS] & 0x400000) return 1;
            if ((t[T_FLAGS] & TF_PT_MUSTCAR) && p->type != 1) ret = 0;
        } else t[T_D9] &= ~0xFFF0;
        break;
    }
    case TGT_CAR: {
        /* #77: the car branch as mission.c MRProcessTarget (Target_Car), D2's order; what needs the engine (chase streams,
         * lead AI, vans that drive a bit, escaping drivers, the bars) is reported to the binding as notes */
        int32_t slot = t[T_D6];
        uint32_t d = dist2d(t[T_X], t[T_Z], p->x, p->z);
        if (slot == -1) {
            if (d < 18000u || (t[T_D9] == 3 && !(t[T_D10] & CF_RANDOMCHASE))) { if (s->car_target < 0) s->car_target = ti; }   /* MRRequestCar */
            else if (s->car_target == ti) s->car_target = -1;                                                                 /* MRCancelCarRequest */
            break;
        }
        int32_t cx, cz, dmg;
        if (!e->car_info || !e->car_info(e->u, slot, &cx, &cz, &dmg)) {
            /* the car is gone: target->s.car.slot = -1; a non-parked target fails with its tooFar message */
            t[T_D6] = -1;
            if (s->bm_berm == slot + 1) s->bm_berm = 0;      /* #90: gCarWithABerm = -1 */
            if (t[T_D9] != 1) { set_player_message(s, pl, t[T_D14], 2, 2); set_mission_failed(s, e, U2_FAIL_MESSAGE); }
            break;
        }
        if (t[T_FLAGS] & TF_CAR_PINGED) {
            t[T_X] = cx; t[T_Z] = cz;
            if (t[T_D9] == 1) {
                /* Caine's Compound vans: CreateCivCarWotDrivesABitThenStops once the player is within maxDistance */
                if (t[T_D12] != 0 && d < (uint32_t)t[T_D12]) { t[T_D12] = 0; if (e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 5); }
            } else if (t[T_D9] == 3) {
                if (t[T_D10] & CF_RANDOMCHASE) {
                    if (t[T_D11] == -1) {
                        /* the chase stream ended (gInGameChaseActive 0): the binding reports it (no stream player yet) */
                        if (s->chase_over) {
                            s->chase_target = -1;
                            if ((t[T_D10] & 0xF0) != CF_STEAL) { if (t[T_D10] & CF_TO_BE_STOLEN) set_car_to_be_stolen(s, ti, pl); else ret = 1; }
                        }
                    } else if (d < (uint32_t)t[T_D12] && !(H(s)[H_TYPE] & 4)) {
                        /* TriggerChase(&slot, cutscene): needs the chase stream player (U2b) */
                        if (e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 1);
                        s->chase_wanted = t[T_D11];
                        t[T_D11] = -1;
                        s->chase_target = ti;
                    }
                } else {
                    /* lead AI target (MRCreateCar: CONTROL_TYPE_LEAD_AI; the AI itself = leadai.c, not ported): wreck it */
                    if (e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 2);
                    if (dmg >= t[T_D13]) {
                        if (s->new_lead_delay != 1) {
                            /* C619 (#198): SetConfusedCar(slot) in both branches (the binding stops the lead car: CHI_C619) */
                            if (e->note) e->note(e->u, U2_NOTE_CONFUSED, slot, ti);
                            if (t[T_D10] & CF_TO_BE_STOLEN) { s->dmgbar_pos = t[T_D13]; set_car_to_be_stolen(s, ti, pl); s->new_lead_delay = 1; }
                            else { ret = 0; s->dmgbar_pos = t[T_D13]; s->new_lead_delay = 1; }
                            break;
                        }
                        ret = 1;
                    }
                }
                if ((t[T_D10] & CF_BOMBS) && e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 6);
                if (t[T_D10] & CF_BOMBS) s->bm_car = slot + 1;   /* #90: gBombTargetVehicle = &car_data[slot] */
            }
        }
        /* C449 (#154): Driver 2's far limits (mission.c TAIL_TOOFAR 15900 / TAIL_GETTINGFAR 12900, D2 units = our world / 1.32);
         * e->far_pct > 0 = the user's longer leash (beyond Driver 2; 0 = Driver 2 exactly) */
        const uint32_t tooFar = e->far_pct > 0 ? (uint32_t)((int64_t)TAIL_TOOFAR * e->far_pct / 100) : (uint32_t)TAIL_TOOFAR;
        const int32_t getFar = e->far_pct > 0 ? (int32_t)((int64_t)TAIL_GETTINGFAR * e->far_pct / 100) : TAIL_GETTINGFAR;
        switch (t[T_D10] & 0xF0) {
        case 0:
            if (t[T_D13] > 0) {
                if (!s->dmgbar_max) {                            /* EnablePercentageBar(&DamageBar) (not in M2 / M6) */
                    if (s->mission != 2 && s->mission != 6) s->dmgbar_max = t[T_D13];
                    if (s->mission == 11 || s->mission == 13 || s->mission == 26) t[T_D13] = t[T_D13] * 3 / 4;
                }
            } else {
                s->chase_target = -1;
                if ((t[T_D10] & CF_PED_ESCAPES) && e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 7);
                if (t[T_D10] & CF_TO_BE_STOLEN) {
                    set_car_to_be_stolen(s, ti, pl); s->dmgbar_max = 0;
                    /* U2-B: cp->totalDamage = MaxPlayerDamage[0] * 3 / 4 for M11 / M13 / M26 (the rams' damage must not fail the steal
                     * check below in the same frame); the binding writes it (CHI_U2_STEALDMG). D2 sets MaxPlayerDamage for the others
                     * (only M19 here: its steal check ignores damage) - not passed on */
                    if ((s->mission == 11 || s->mission == 13 || s->mission == 26) && e->note) e->note(e->u, U2_NOTE_CARDAMAGE, slot, s->max_damage * 3 / 4);
                }
                else ret = 1;
            }
            if (d > tooFar) { set_player_message(s, pl, t[T_D14], 2, 2); set_mission_failed(s, e, U2_FAIL_MESSAGE); break; }
            /* C396 (#125): mission.c's chase speech - MissionSay(gettingFarMessage) once when the player falls back */
            if (d > (uint32_t)getFar) {
                if (t[T_D15] != 255 && s->lastsay != TAIL_GETTINGFAR && e->note) { e->note(e->u, U2_NOTE_SAY, t[T_D15], 0); s->lastsay = TAIL_GETTINGFAR; }
                break;
            }
            if (d < (uint32_t)(getFar - 500)) s->lastsay = 0;
            break;
        case CF_PROXIMITY: {
            /* tail rules (proximity bar: ProxyBar.position = dist, the binding draws it) */
            s->proxy_dist = (int32_t)d;
            int32_t cm = t[T_D13], fm = t[T_D14], id;
            if (d < TAIL_TOOCLOSE) { id = (cm >> 12) & 0xFFF; if (id != 0xFFF) set_player_message(s, pl, id, 2, 1); set_mission_failed(s, e, U2_FAIL_MESSAGE); break; }
            if (d < TAIL_GETTINGCLOSE) {
                id = cm & 0xFFF; if (id != 0xFFF) set_player_message(s, pl, id, 2, 1);
                int ph = (int)(((uint32_t)cm >> 24) & 0xFF);          /* C396: MissionSay(phrase) once */
                if (ph != 0xFF && s->lastsay != TAIL_GETTINGCLOSE && e->note) { e->note(e->u, U2_NOTE_SAY, ph, 0); s->lastsay = TAIL_GETTINGCLOSE; }
                break;
            }
            if (d > tooFar) { id = (fm >> 12) & 0xFFF; if (id != 0xFFF) set_player_message(s, pl, id, 2, 1); set_mission_failed(s, e, U2_FAIL_MESSAGE); break; }
            if (d > (uint32_t)getFar) {
                id = fm & 0xFFF; if (id != 0xFFF) set_player_message(s, pl, id, 2, 1);
                int ph = (int)(((uint32_t)fm >> 24) & 0xFF);
                if (ph != 0xFF && s->lastsay != TAIL_GETTINGFAR && e->note) { e->note(e->u, U2_NOTE_SAY, ph, 0); s->lastsay = TAIL_GETTINGFAR; }
                break;
            }
            if (d <= TAIL_GETTINGCLOSE + 500) break;
            if (d < (uint32_t)(getFar - 500)) s->lastsay = 0;
            break;
        }
        case 0x20:
            break;
        case CF_STEAL: {
            /* Find the Clue (14), Pursue Jericho (19), Steal the keys (28) do not fail on damage */
            int fail_dmg = s->mission != 14 && s->mission != 19 && s->mission != 28;
            if (p->type == 1 && p->car == slot) {
                if (!fail_dmg) s->got_in_stolen = 1;
                ret = 1;
            }
            if (fail_dmg && dmg >= s->max_damage) {
                set_player_message(s, pl, H(s)[H_MSG_WRECK], 2, 1);
                set_mission_failed(s, e, U2_FAIL_MESSAGE);
            }
            break;
        }
        case CF_ESCAPE:
            if (p->cops_in_pursuit) ret = 1;
            break;
        case CF_CNR:
            if (dmg >= t[T_D13]) {
                ret = 1;
                if (!(t[T_FLAGS] & TF_CAR_PLAYER) && e->note) e->note(e->u, U2_NOTE_CONFUSED, slot, ti);   /* C619: SetConfusedCar(slot) */
            }
            break;
        }
        break;
    }
    case TGT_EVENT:
        /* mission.c MRProcessTarget Target_Event: the first call TriggerEvent(eventId) (event.c; its return = the event's
         * position, e.g. the mission train's engine); then, with a loseMessage, the mission fails beyond 30000 of it
         * (Long2DDistance(eventPos, player) > 30000: message (prio 2, 2 s) + SetMissionFailed(FAILED_MESSAGESET)). #87: the
         * binding tells the position (e->event_pos; none = no check, as before) */
        if (!(t[T_FLAGS] & TF_EVENT_TRIG)) {
            t[T_FLAGS] |= TF_EVENT_TRIG;
            if (e->note) e->note(e->u, U2_NOTE_EVENT, t[T_X], ti);
            if (!e->event_pos && e->note) e->note(e->u, U2_NOTE_UNSUPPORTED, ti, 3);
        } else if (t[T_D14] != -1 && e->event_pos) {
            int32_t ex, ez;
            if (e->event_pos(e->u, t[T_X], &ex, &ez) && dist2d(ex, ez, p->x, p->z) > 30000u) {
                set_player_message(s, pl, t[T_D14], 2, 2);
                set_mission_failed(s, e, U2_FAIL_MESSAGE);
            }
        }
        break;
    default:
        break;
    }
    if (ret) {
        t[T_FLAGS] &= ~(TF_COMPLETED_P1 | TF_COMPLETED_P2);
        t[T_FLAGS] |= pl == 0 ? TF_COMPLETED_P1 : TF_COMPLETED_P2;
        s->done_mask |= 1 << ti;
        if (e->note) e->note(e->u, U2_NOTE_TARGET_DONE, ti, 0);
    }
    return ret;
}

/* mission.c MRCommand */
static int command(U2State* s, const U2Env* e, U2Thread* th, uint32_t cmd) {
    int32_t a, b;
    s->last_cmd = (int32_t)cmd;
    switch (cmd) {
    case 0x1000051u: a = pop(th); complete_all_active(s, th->player); if (e->note) e->note(e->u, U2_NOTE_CUTSCENE, a, 0); return 1;   /* PlayCutscene: no-op in U1 */
    case 0x1000021u: complete_all_active(s, th->player); return 1;
    case 0x1000010u: a = pop(th); b = pop(th); set_var(s, e, th, (uint32_t)a, b); return 1;
    case 0x1000011u: a = pop(th); return jump(th, a);
    case 0x1000001u: a = pop(th); b = pop(th); if (b != 0) return 1; return jump(th, a);   /* BranchIf */
    case 0x1000022u: a = pop(th); if (e->note) e->note(e->u, U2_NOTE_MULTICAR, a, 0); return 1;
    case 0x1000030u: a = pop(th); s->felony = a; if (e->note) e->note(e->u, U2_NOTE_FELONY, a, 0); return 1;   /* D2 falls through: same */
    case 0x1000050u: a = pop(th); b = pop(th); set_player_message(s, th->player, a, 0, b); return 1;
    case 0x1000070u: a = pop(th); if (e->note) e->note(e->u, U2_NOTE_EVENT, a, -1); return 1;
    case 0x1000080u: a = pop(th); s->lock_doors = a; if (e->note) e->note(e->u, U2_NOTE_DOORS, a, 0); return 1;
    case 0x1000054u: a = pop(th); s->steal_msg = a; return 1;
    case 0x1000055u: set_player_message(s, 1, H(s)[H_MSG_TIME], 2, 2); return 1;
    case 0x1001000u: return stop_thread(th);
    case 0x1001002u: a = pop(th); start_thread(s, th, a, th->player); return 1;
    case 0x1001003u: a = pop(th); start_thread(s, th, a, 1); return 1;
    case 0x1000100u: if (e->note) e->note(e->u, U2_NOTE_CAMERA, 0, 0); return 1;
    case 0x1000071u: a = pop(th); if (e->note) e->note(e->u, U2_NOTE_CHEAT, a, 0); return 1;
    case 0x1000090u: if (e->note) e->note(e->u, U2_NOTE_RAIN, 0, 0); return 1;
    case 0x1000040u: s->timer[th->player & 1].flags |= TIMER_COUNTER; return 1;
    case 0x1000042u: H(s)[H_TIMERW] = (int32_t)((uint32_t)H(s)[H_TIMERW] | ((uint32_t)MTF_BOMB_TIMER << 16)); return 1;
    case 0x1000041u: s->timer[th->player & 1].flags &= ~TIMER_COUNTER; return 1;
    case 0x1001001u: set_mission_complete(s, e); return 1;
    }
    return 1;                               /* 0x1000081 / 0x1000082: ignored, as REDRIVER2 */
}
/* mission.c MROperator */
static int op(U2State* s, U2Thread* th, uint32_t o) {
    int32_t a = get_param(s, th), b = get_param(s, th), r = 0;
    switch (o) {
    case 0x3000003u: r = a != 0 && b != 0; break;
    case 0x3000004u: r = a != 0 || b != 0; break;
    case 0x3000005u: r = a != b; break;
    case 0x3000006u: r = a == b; break;
    case 0x3000007u: r = a > b; break;
    case 0x3000008u: r = a < b; break;
    case 0x3000009u: r = a + b; break;
    default: return stop_thread(th);
    }
    push(th, r);
    return 1;
}

/* mission.c HandleMissionThreads (+ MRHandleCarRequests after each thread) */
static void handle_threads(U2State* s, const U2Env* e, const U2Player* p) {
    for (int i = 0; i < U2_MAX_TARGETS; i++) TG(s, i)[T_FLAGS] &= ~(TF_VISIBLE_P1 | TF_VISIBLE_P2);
    s->n_threads_run = 0;
    for (int i = 0; i < U2_MAX_THREADS; i++) {
        U2Thread* th = &s->th[i];
        int running = th->active, guard = 0;
        while (running && s->gameover_delay == -1 && !s->cut_hold) {   /* #99 C317: a played cutscene stops the threads */
            if (th->pc < 0 || th->pc >= script_words(s) || ++guard > 4096) { stop_thread(th); break; }
            uint32_t v = SCRIPT(s)[th->pc++];
            s->n_threads_run++;
            switch (v & 0xFF000000u) {
            case 0u: case 0x2000000u: case 0xFF000000u: push(th, (int32_t)v); break;
            case 0x1000000u: running = command(s, e, th, v); break;
            case 0x3000000u: running = op(s, th, v); break;
            case 0x4000000u:
                if (v == 0x4000020u) { int32_t t = pop(th); push(th, t >= 0 && t < U2_MAX_TARGETS ? process_target(s, e, p, th, t) : 0); }
                else running = stop_thread(th);
                break;
            default: break;
            }
        }
        /* MRHandleCarRequests / MRCreateCar */
        if (s->car_target >= 0 && e->create_car) {
            int32_t* t = TG(s, s->car_target);
            int32_t x, z;
            int car = e->create_car(e->u, t, &x, &z);
            if (car >= 0) {
                t[T_X] = x; t[T_Z] = z; t[T_D6] = car;
                t[T_FLAGS] |= TF_CAR_PINGED;
                s->car_target = -1;
                /* #90: MRCreateCar for a lead AI car (type 3, no RANDOMCHASE): EnablePercentageBar(&DamageBar, maxDamage),
                 * NewLeadDelay = 0 (M14's four leads: each wrecked one is stolen before the next) */
                if (t[T_D9] == 3 && !(t[T_D10] & CF_RANDOMCHASE)) { s->dmgbar_max = t[T_D13]; s->new_lead_delay = 0; }
                if (t[T_D10] & CF_DETONATOR) s->bm_berm = car + 1;   /* #90: gCarWithABerm = curslot */
            }
        }
    }
}

/* mission.c HandleGameOver: the delay, then the end; death rules for the player (Driver 2's: car damage over the mission's
 * maximum, upside down 180 frames, Tanner 64 frames in deep water) */
static int handle_game_over(U2State* s, const U2Env* e, const U2Player* p) {
    if (s->gameover_delay != -1) {
        if (s->gameover_delay != 0) { s->gameover_delay--; return 1; }
        if (s->msg_timer[0] == 0 && s->msg_timer[1] == 0) s->ended = 1;
        return 1;
    }
    if (p->type == 1 && (!p->d2wreck || (s->timer[0].flags & TIMER_BOMB_COUNTDOWN) || p->stuck)) {   /* C613D2: D2's condition */
        if (p->damage >= s->max_damage && !s->dying) s->dying = 1;
        if (p->upside_down_frames > 180 && s->dying < 30) s->dying = 30;
        s->tanner_death = 0;
    } else if (p->type == 2) {
        if (p->in_water && !s->dying) s->tanner_death++; else s->tanner_death = 0;
    }
    if (s->tanner_death == 64) s->dying = 1;
    if (p->wrecked_by_engine && !s->dying) s->dying = 1;
    if (s->dying && !s->got_in_stolen) {
        if ((s->timer[0].flags & TIMER_BOMB_COUNTDOWN) && e->note) e->note(e->u, U2_NOTE_BERM, s->bm_berm - 1, 1);   /* #90 */
        set_player_message(s, 0, p->type == 2 ? H(s)[H_MSG_DROWN] : H(s)[H_MSG_WRECK], 2, 2);
        s->dying++;
    }
    if (s->dying > 40) {
        s->fail_reason = p->type == 2 ? U2_FAIL_DROWN : U2_FAIL_WRECK;
        set_mission_over(s, U2_OVER_FAILED);
        if (e->note) e->note(e->u, U2_NOTE_FAILED, s->fail_reason, 0);
    }
    return 0;
}

/* mission.c HandleMission */
int u2_frame(U2State* s, const U2Env* e, const U2Player* p) {
    if (s->magic != U2_MAGIC || !s->active) return 0;
    s->frame++;
    if (handle_game_over(s, e, p)) {
        if (s->msg_timer[0]) s->msg_timer[0]--;
        if (s->msg_timer[1]) s->msg_timer[1]--;
        return !s->ended;
    }
    if (s->msg_timer[0]) s->msg_timer[0]--;
    if (s->msg_timer[1]) s->msg_timer[1]--;
    if (s->chase_hit_delay) s->chase_hit_delay--;
    for (int i = 0; i < 2; i++) {
        /* C631 (#204, FREEZE TIMER cheat, beyond Driver 2): a countdown that fails the mission when it runs out stops; timers that
         * complete on running out, count up, or carry M30 / M35's detonator sequence (bomb timer, 3 planted) run as Driver 2 */
        U2Timer* t = &s->timer[i];
        if (p->freeze_timer && !(t->flags & (TIMER_COUNTER | TIMER_COMPLETE_ON_OUT))
            && !((U2_HDR_TIMERFLAGS(H(s)) & MTF_BOMB_TIMER) && s->det_count >= 3)) continue;
        handle_timer(s, e, t);
    }
    handle_threads(s, e, p);
    return 1;
}

int u2_timer_seconds(const U2State* s) {
    if (!(s->timer[0].flags & TIMER_ACTIVE)) return -1;
    if (s->c791_on && s->mission == 23 && (s->timer[0].flags & TIMER_BOMB_TRIGGERED)) return -1;   /* C791: mdraw.c DrawTimer */
    return s->timer[0].count / 3000;
}

int u2_active_target(U2State* s, const U2Env* e, int32_t* x, int32_t* z, int* kind) {
    /* #77: Driver 2's own choice (mdraw.c DrawWorldTarget / DrawOverheadTarget): an active, not completed target is
     * marked by its MS_TARGET display_flags: 0x20 / 0x80 = the 3D arrow over it, 0x10 = minimap blip, 0x40 = minimap
     * arrow (no flag = no marker: the 'blocked route' points of M7, M1's Jones area point). Driver 1 has one marker (arrow +
     * minimap): the first target with an arrow flag, else the first with a minimap flag. */
    (void)e;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < U2_MAX_TARGETS; i++) {
            int32_t* t = TG(s, i);
            if (!(t[T_FLAGS] & TF_VISIBLE_P1) || (t[T_FLAGS] & TF_COMPLETED_P1)) continue;
            if (t[T_TYPE] != TGT_POINT && t[T_TYPE] != TGT_CAR) continue;
            if (!(t[T_DISP] & (pass == 0 ? 0xA0 : 0x50))) continue;
            *x = t[T_X]; *z = t[T_Z]; *kind = t[T_TYPE] | (pass == 0 ? 0x100 : 0);
            return i;
        }
    return -1;
}

/* U2-D (C268 finish): mission.c RegisterChaseHit. Driver 2 calls it from handling.c's car-car collision whenever the player's
 * car is one of the two cars: a contact with Mission.ChaseTarget's car (s.car.slot) while ChaseHitDelay is 0 counts one hit:
 * chasing.maxDamage-- (the chase target's hit budget, e.g. M38 'Run the gunman off the road' 12), ChaseHitDelay = 20 frames,
 * DamageBar.position++. MRProcessTarget's Target_Car case 0 completes the target (or makes it TO_BE_STOLEN) once the budget
 * is 0. (The CTF branch of RegisterChaseHit is multiplayer only: not ported.) */
int u2_register_chase_hit(U2State* s, int32_t slot) {
    if (s->magic != U2_MAGIC || !s->active || s->chase_target < 0 || s->chase_hit_delay) return 0;
    int32_t* t = TG(s, s->chase_target);
    if (t[T_TYPE] != TGT_CAR || t[T_D6] != slot) return 0;
    t[T_D13]--;
    s->chase_hit_delay = 20;
    s->dmgbar_pos++;
    return 1;
}
