/* C448 (Infrastructure #153, 15.11.; user probe 53): the chased / cutscene / lead mission car's tyre effects as Driver 2.
 * #included by u2_plugin.c after u2_cutplay.c (uses s_u2, s_kp, U2_CAR / U2_REC, u2_rec_live, u2_on, u2_log).
 *
 * Driver 2 (REDRIVER2 main.c GameLoop -> 'stupid_logic'): every frame CheckCarEffects (handling.c: tyre tracks + the
 * AddTyreTrack smoke of shadow.c, every 4th sample of a wheel laying tracks: rear_vel > 15000 or wheelspin) and SwirlLeaves
 * run for MainPlayer.playerCarId, SecondPlayer.playerCarId and gThePlayerCar (a car SilenceThisCar(index) silences is
 * skipped; CheckCarEffects accepts CONTROL_TYPE_PLAYER / LEAD_AI / CUTSCENE). SecondPlayer = the chase stream car
 * (cutscene.c TriggerChase -> TriggerInGameCutsceneSystem: player[CutsceneStreamIndex = 1].playerCarId), the lead AI car
 * (mission.c: InitPlayer(&SecondPlayer, .., CONTROL_TYPE_LEAD_AI)) or an in-game cutscene's first stream (player 1 =
 * car 1); gThePlayerCar = the cutscene's player stream (our car 0). The PS1 source has no [A] 4th entry (targetCarId).
 * Driver 1 has the same block (GameLoop FUN_800230B0 0x80023508): FUN_8002054C(0) (car 0: skid sound + tracks lists 0 / 1)
 * + FUN_80041CE4(0) (= SwirlLeaves), then for game modes 6 / 3 / 7 / 8 only FUN_80020780(0x17) + FUN_80041CE4(0x17) - the
 * second car's tracks (lists 2 / 3, FUN_800299B8 / FUN_80029C00 = GetTyreTrackPositions / AddTyreTrack with its
 * Setup_Smoke every 4th sample, rear_vel +0x10C > 16000 or wheelspin +0x100) - which never runs for our mission cars.
 * Port (CHI_C448 bit 1, runtime, default OFF): while a Driver 2 mission runs, its SecondPlayer has a Driver 1 car (C386's
 * real chase car cs_slot while cs_state 1 and c386_on 1, the lead car ld_slot while ld_on and not FakeMotion, or a played
 * cutscene's stream 0 car kp_car[0] unless SilenceThisCar(1) = C423's 1:1 table), three code words make Driver 1's block
 * run for it: 0x80023514 beq v1, v0 -> b 0x80023530 (the mode test passed) and the two 'addiu a0, zero, 0x17' -> the slot.
 * Every other time (no such car, menus, Driver 1 cities, classic) the words are Driver 1's. Written slot first / branch
 * last on, branch first on off (a frame never runs 0x17's block with our branch or our slot without it).
 * CHI_C448 bit 2 (default OFF): C386's real chase car gets Driver 2's wheelspin (the stream pad's CAR_PAD_WHEELSPIN after
 * ProcessCarPad's > 452952 rule, recorded per route spot by c386_build) at its matched route spot -> Driver 1's back wheel
 * increment (DrawCarWheels: -700, Driver 2 cars.c 700) and its tracks / smoke from rest; without it +0x100 stays 0 (#125).
 * M8: the same three words in guest code with the slot in a zero-block word (no host dependency beyond the slot choice). */
static int c448_on(int bit) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C448"); v = e && *e ? atoi(e) : 0; } return (v & bit) != 0; }
static int c448_silence(int car) {                          /* mc_snd.c SilenceThisCar (REDRIVER2), C423's table without its switch */
    int m = s_u2.mission, id = s_u2.kp_sub, t = s_u2.kp_frame;
    switch (m) {
    case 1: case 14: case 17: return id == 0 && car == 1;
    case 2: if (id != 1) return 0; if (car == 2 && t < 200) return 1; return car == 1 && t < 35;
    case 3: case 25: return id == 0 && car == 2;
    case 6: if (id == 0) return (unsigned)(car - 2) < 2u; return id == 1 && t < 253;
    case 7: case 19: case 21: case 28: case 30: case 31: return id == 0;
    case 10: return id == 0 && car == 3;
    case 16: return id == 0 && car != 1;
    case 18: if (id == 0 && car != 1) return 1; if (id == 1 && car > 2) return 1; return car == 1 && t >= 471;
    case 23: if (id != 0) return 0; if (t < 160) return 1; return car == 1 && t >= 416;
    case 27: if (id != 0) return 0; if ((unsigned)(car - 6) < 2u) return 1; return (unsigned)(car - 2) <= 1u && t >= 681;
    case 29: if (id == 0) return 1; return id == 1 && (unsigned)(car - 4) < 2u;
    case 33: return id == 1 && car != 1;
    case 38: return id == 0 && (unsigned)(car - 2) < 2u;
    case 39: return id == 0;
    }
    return 0;
}
/* the Driver 1 slot of Driver 2's SecondPlayer car now (0 = none) and what it is (for the log) */
static int c448_second(const char** what) {
    if (!u2_on() || !s_u2_run || s_u2.magic != U2_MAGIC || s_u2.over) return 0;
    if (s_u2.kp_state) {                                     /* a played in-game cutscene: stream 0 = player 1 = car 1 */
        int k = s_u2.kp_state == 2 ? s_u2.kp_car[0] : 0;
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k) || c448_silence(1)) return 0;
        *what = "cutscene stream 0"; return k;
    }
    if (s_u2.cs_state == 1 && s_u2.c386_on == 1) {            /* the chase stream car (C386's real car) */
        int k = s_u2.cs_slot;
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return 0;
        *what = "chase car"; return k;
    }
    if (s_u2.ld_on && !s_u2.ld_fake) {                         /* the lead AI car (leadai.c) */
        int k = s_u2.ld_slot;
        if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return 0;
        *what = "lead car"; return k;
    }
    return 0;
}
static int s_c448_cur, s_c448_bad;                          /* (0 = Driver 1's words: nothing is read or written then) */
/* #167 C466 (CHI_C466=1, default OFF): host-only mirrors re-synced after a state load (slot state, rewind; the runtime counts
 * loads, psx_state_load_gen): C448's s_c448_cur no longer matches the restored code words 0x80023514 / 34 / 3C (patched
 * words could stay in Driver 1's block, or the mission car lose them) -> -1 = re-derive and rewrite next vblank; C437's
 * s_c437_rnd (gRandomChase, kept for a replay) = the restored mission's own roll (U2State c437_chase). Host-only. */
extern uint32_t psx_state_load_gen(void);
static int c466_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C466"); v = e && *e == '1'; } return v; }
static void c466_sync(void) {
    static uint32_t s_gen;
    if (!c466_on()) return;
    uint32_t g = psx_state_load_gen();
    if (g == s_gen) return;
    s_gen = g;
    int old448 = s_c448_cur, old437 = (int)s_c437_rnd;
    if (s_c448_cur != 0 || c448_on(1)) s_c448_cur = -1;
    if (s_u2_guest && psx_mod_read_word(s_u2_guest + U2_STATUS_SZ + (uint32_t)offsetof(U2State, magic)) == U2_MAGIC) {
        int32_t c = (int32_t)psx_mod_read_word(s_u2_guest + U2_STATUS_SZ + (uint32_t)offsetof(U2State, c437_chase));
        if (c >= 2 && c <= 14) s_c437_rnd = c;
    }
    fprintf(stdout, "driver.chicago: C466 state load %u: C448 car %d -> re-derive, C437 gRandomChase %d -> %d\n",
            (unsigned)g, old448, old437, (int)s_c437_rnd);
    fflush(stdout);
}
static void c448_vblank(void) {
    c466_sync();
    if (!c448_on(1) && s_c448_cur == 0) return;
    const char* what = "";
    int k = c448_on(1) && psx_mod_read_word(0x800967C8u) == 0u ? c448_second(&what) : 0;   /* (gInFrontend 0 = in the game) */
    if (k == s_c448_cur || s_c448_bad) return;
    static const uint32_t A_BR = 0x80023514u, A_S1 = 0x80023534u, A_S2 = 0x8002353Cu;
    static const uint32_t O_BR = 0x10620006u, O_S = 0x24040017u, N_BR = 0x10000006u;   /* beq v1, v0, +6 / addiu a0, zero, 0x17 / b +6 */
    uint32_t br = psx_mod_read_word(A_BR), s1 = psx_mod_read_word(A_S1), s2 = psx_mod_read_word(A_S2);
    if ((br != O_BR && br != N_BR) || (s1 & 0xFFFFFF00u) != 0x24040000u || (s2 & 0xFFFFFF00u) != 0x24040000u) {
        s_c448_bad = 1;
        fprintf(stdout, "driver.chicago: C448 unexpected words %08x %08x %08x at 0x80023514 / 34 / 3C, left alone\n", (unsigned)br, (unsigned)s1, (unsigned)s2);
        fflush(stdout); return;
    }
    if (k > 0) {
        uint32_t s = 0x24040000u | (uint32_t)k;
        if (s1 != s) psx_mod_write_code_word(A_S1, s);
        if (s2 != s) psx_mod_write_code_word(A_S2, s);
        if (br != N_BR) psx_mod_write_code_word(A_BR, N_BR);
    } else {
        if (br != O_BR) psx_mod_write_code_word(A_BR, O_BR);
        if (s1 != O_S) psx_mod_write_code_word(A_S1, O_S);
        if (s2 != O_S) psx_mod_write_code_word(A_S2, O_S);
    }
    if (k > 0 && s_u2.cs_state == 1 && s_c386_p && s_c386_n > 0) {   /* (log: Driver 2's wheelspin frames on the route) */
        int nw = 0, first = -1;
        for (int i = 0; i < s_c386_n; i++) if (s_c386_p[i].pad2[0]) { nw++; if (first < 0) first = i; }
        fprintf(stdout, "driver.chicago: U2 C448 route: %d of %d spots with Driver 2's wheelspin (first %d)\n", nw, s_c386_n, first);
    }
    {
        fprintf(stdout, "driver.chicago: U2 C448 f%d: tyre tracks / smoke / leaves for %s%s%d\n", (int)s_u2.frame,
                k > 0 ? what : "Driver 1's car 0x17 block (modes 6 / 3 / 7 / 8)", k > 0 ? " car " : "", k > 0 ? k : 0);
        fflush(stdout);
    }
    s_c448_cur = k;
}
/* bit 2: Driver 2's wheelspin of the route spot the real chase car is at (c386 control write) */
static uint32_t c448_wheelspin(int bi) {
    if (!c448_on(2) || !s_c386_p || bi < 0 || bi >= s_c386_n) return 0u;
    return s_c386_p[bi].pad2[0] ? 1u : 0u;
}
/* After the physics (u2_post_physics, before GameLoop's effects block): FUN_800299B8 (the tyre positions) and FUN_80041CE4
 * (SwirlLeaves) place everything at car +0xC8 / +0xD0, which C356's KEEPCAR sets to the PLAYER's (u2_chase_write: the chase
 * car is never Driver 1's farthest record) -> the chase car's smoke / tracks were laid at the player (measured: 2900 D1 =
 * the follow distance). Here they are the car's own x / z = what C401 (default ON) writes at the HUD draw anyway, so the
 * dispatcher's next look at them is unchanged. */
static void c448_post(void) {
    int k = s_c448_cur;
    if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return;
    uint32_t car = U2_CAR(k);
    psx_mod_write_word(car + 0xC8u, psx_mod_read_word(car + 0x18u));
    psx_mod_write_word(car + 0xD0u, psx_mod_read_word(car + 0x20u));
}
