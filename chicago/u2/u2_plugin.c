/* C268 U1 (Infrastructure #75, 08.11.): "Undercover (Driver 2)" - the Driver 1 binding of Driver 2's mission core.
 * #included by driver_chicago.c (after the menu / variant code: uses d2sf, select_virtual, s_chi_night, s_wx ...).
 *
 * CHI_U2=1 (runtime getenv, default OFF): nothing below writes a guest word while it is off or no D2 mission is armed.
 *
 * Shell: a mission is armed by its menu row (u2_menu_*: Take a Ride pages "Undercover (Driver 2)") or the test switch
 * CHI_U2_MISSION=n (any D2 city row of Take a Ride). At the mission parse the D2 city's Take a Ride runs with the mission's
 * start (MISSIONS.BLK playerStartPosition / rotation via the C156 start rewrite), time of day (day / night level; dawn /
 * dusk / rain = the C174 weather), no car select (the city's own car), cops capped to the mission's max (0x80097760).
 * Core: chicago/u2/u2_core.c (REDRIVER2 mission.c), one game frame per Driver 1 game frame at GlobalTimeStep's entry
 * (0x8001BAC0), its state block in guest memory (rewind / save states / replays re-run it: no host time, no host rand).
 * Cars: MRCreateCar = a live Driver 1 civilian of the target's model (else any) made parked at the target (Driver 2's
 * CreateStationaryCivCar), tracked by record + position; C204 reports getting into / out of it (u2_c204_took / _left).
 * On foot: C204 (Driver 2's Tanner); an on-foot start = C204's chi_c204_start_on_foot() at the first game frame.
 * HUD (ped drawer entry 0x8005DB30, once per frame): messages + timer in Driver 1's own font (port of FUN_8005CC68: one SPRT per glyph + the
 * tpage POLY_FT3, same OT slot), the target = Driver 1's own mission target marker (table 0x800C7034, flag word
 * 0x800C71C0), which its HUD draws as the flashing arrow (and the minimap marks).
 * End: D2's 60-frame game-over delay with the reason text, then Driver 1's end of a game (0x80096878 = 1, 0x8009709C = 1,
 * as C236) = Driver 1's game over menu: Play Again = Retry (the parse re-arms the mission), Exit = Quit.
 * Status block for the runner: pointer U2_PTR 0x800939FC, 'U2S1' at its +0 while valid, layout in u2_status_write.
 * Host-only (M8 list): this binding (assets read from the package, menu tables, HUD writes); the core builds for mipsel. */
#include <stddef.h>
#include <time.h>
#include "u2_core.c"
#include "u2_carsim.c"     /* #79: Driver 2 car sim for the chase stream cars */
#include "u2_simworld.h"   /* #79: its world (d2sf surface, collision boxes, smash list) */

#define U2_PTR      0x800939FCu     /* zero-block word (beside C213's BLNKW / marker / LISTW): guest address of the status block */
#define U2_MARK_V   0x31533255u
#define U2_STATUS_SZ 256u
#define U2_CAR0     0x8009B0A4u
#define U2_CARSZ    0x18Cu
#define U2_CAR(i)   (U2_CAR0 + (uint32_t)(i) * U2_CARSZ)
#define U2_REC(i)   (0x80098950u + (uint32_t)(i) * 0x50u)
#define U2_POOL_STACK 0x80099AF0u
#define U2_POOL_USED  0x80096FC4u
#define U2_NTRAFFIC 22
#define U2_FRAME    0x800970D8u
#define U2_EXIT     0x8009709Cu
#define U2_OVERW    0x80096878u
#define U2_COPCAP   0x80097760u
#define U2_PURSUIT  0x8009770Cu
#define U2_MAXDMG   0x80096E7Cu
#define U2_TGT_TAB  0x800C7034u     /* Driver 1 mission target markers: 6 x 0x2C, +0xC flags (1 shown), +0x10 -> (x, y, z) */
#define U2_TGT_ON   0x800C71C0u

int chi_c204_start_on_foot(void);   /* c204_plugin.c */
int chi_c204_u2_foot(void);         /* c204_plugin.c: 1 = Tanner on foot */
int chi_c204_u2_doors(int v);       /* c204_plugin.c (#77): SetDoorsLocked -> no getting out */
int chi_c204_test_tanner_at(int32_t x, int32_t z, int32_t look);   /* c204_plugin.c test aid */
int chi_c204_u2_foot_cam(void);     /* c204_plugin.c (C401): Driver 2's on-foot camera (850 / 220) */
/* C401 (#131, CHI_C401_CAM, runtime, default ON since #131's window 13.11.; =0 off): an on-foot mission start gets Driver 2's pedestrian
 * camera (camera.c PlaceCameraFollowCar, cameraCarId -1: 850 / 220) when the player gets control - at the played intro's release
 * (u2kp_release), else at the on-foot start itself */
static int c401_cam_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C401_CAM"); v = !(e && *e == '0'); } return v; }   /* default ON since #131's window 13.11. */
static int u2_test(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_TEST"); v = e && *e == '1'; } return v; }

static int u2_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2"); v = e && *e == '1'; } return v; }
static int u2_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_LOG"); v = !(e && *e == '0'); } return v; }
/* #114 C349: the on-foot start during a played intro keeps the player's camera for the next car (default ON since #114 window, =0 off) */
static int u2_c349_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_C349"); v = !(e && *e == '0'); } return v; }

static uint8_t* s_u2_blk; static long s_u2_blk_n; static int s_u2_blk_state;   /* MISSIONS.BLK from the package */
static int s_u2_armed;            /* mission number armed by the menu / test switch (0 = none) */
static int s_u2_run;              /* mission running in this level (0 = none) */
static void u2_cops_restore(void);       /* #78 (defined at the cop settings below) */
static uint32_t u2_story_end(void);       /* #86 C288 (menu section): the story goes on after a completed mission */
static void c619e_end(void);              /* C619E (#198, u2_story2.c) */
static void s2_level_start(void);         /* #114 C351 (u2_story2.c) */
static void c372_restore(void);           /* #115 C372 (u2_c372.c) */
static void c371_level_start(void);       /* #115 C371 (u2_c371.c) */
static void c372_apply(int city, int night, int m, int p);
static void u2_story_parse(void);         /* #86 C288: the pending next story mission, armed at the level's parse */
static void u2_test_win_apply(void);      /* #86 C288 test aid CHI_U2_TEST_WIN */
static uint32_t s_u2_guest;       /* status block (U2_STATUS_SZ) + U2State */
static U2State s_u2;              /* host working copy (loaded from / stored to the guest every frame) */
static uint32_t s_u2_last_fc = 0xFFFFFFFFu;
static int s_u2_ended_done, s_u2_foot_done, s_u2_marker;
static int32_t s_u2_tpos[3];      /* the marker's position vector lives in the status block (+0xC0) */
static void u2_c315_targets(const struct U2Player* p);   /* C315 (#98, HUD section): the targets Driver 2 marks */
static int s_c315_n, s_c315_arrow, s_c315_written;        /* C315: markers this frame, minimap pointer on, D1 words written */
#define U2_D1_MAPARR  0x800975ECu   /* C315: Driver 1's minimap pointer word (Driver 1 itself only ever writes 0) */

static void u2_blk_load(void) {
    if (s_u2_blk_state) return;
    s_u2_blk_state = -1;
    FILE* f = fopen(ASSET_ROOT "u2_missions.blk", "rb");
    if (!f) { fprintf(stdout, "driver.chicago: U2 no assets/u2_missions.blk (package built without CHI_U2=1)\n"); return; }
    fseek(f, 0, SEEK_END); s_u2_blk_n = ftell(f); fseek(f, 0, SEEK_SET);
    if (s_u2_blk_n > 4096 && s_u2_blk_n < (1 << 20) && (s_u2_blk = (uint8_t*)malloc((size_t)s_u2_blk_n)) != NULL
        && fread(s_u2_blk, 1, (size_t)s_u2_blk_n, f) == (size_t)s_u2_blk_n) s_u2_blk_state = 1;
    fclose(f);
    if (s_u2_blk_state == 1) fprintf(stdout, "driver.chicago: U2 MISSIONS.BLK %ld bytes\n", s_u2_blk_n);
}

/* the mission list (glaunch.c MissionLadder order; names = mission.c MissionName / the D2 disc text) */
typedef struct { int n, city; const char* name; } U2Mission;
static const U2Mission s_u2_list[] = {
    { 1, 0, "Surveillance tip off" }, { 2, 0, "Chase the witness" }, { 3, 0, "Train pursuit" }, { 4, 0, "Tailing the drop" },
    { 5, 0, "Escape to the safehouse" }, { 6, 0, "Chase the intruder" }, { 7, 0, "Caine's compound" }, { 9, 0, "Leaving Chicago" },
    { 10, 1, "Follow up the lead" }, { 11, 1, "Hijack the truck" }, { 13, 1, "Stop the truck" }, { 14, 1, "Find the clue" },
    { 15, 1, "Escape to ferry" }, { 16, 1, "To the docks" }, { 17, 1, "Back to Jones" }, { 18, 1, "Tail Jericho" },
    { 19, 1, "Pursue Jericho" }, { 20, 1, "Escape the Brazilians" },
    { 21, 2, "Casino getaway" }, { 22, 2, "Beat the train" }, { 23, 2, "Car bomb" }, { 24, 2, "Car bomb getaway" },
    { 25, 2, "Bank job" }, { 26, 2, "Steal the ambulance" }, { 27, 2, "Stake out" }, { 28, 2, "Steal the keys" },
    { 29, 2, "C4 deal" }, { 30, 2, "Destroy the yard" },
    { 31, 3, "Bus crash" }, { 32, 3, "Steal the cop car" }, { 33, 3, "Caine's cash" }, { 34, 3, "Save Jones" },
    { 35, 3, "Boat jump" }, { 37, 3, "Jones in trouble" }, { 38, 3, "Chase the gunman" }, { 39, 3, "Lenny escaping" },
    { 40, 3, "Lenny gets caught" },
};
#define U2_N_MISSIONS ((int)(sizeof s_u2_list / sizeof s_u2_list[0]))
static const char* u2_mission_name(int n) { for (int i = 0; i < U2_N_MISSIONS; i++) if (s_u2_list[i].n == n) return s_u2_list[i].name; return NULL; }   /* C431 (#144) */

/* D2 <-> D1 world (the d2sf asset's transform: D1 = D2 x scale / 65536 + offset) */
static int32_t u2_to_d1(int32_t v, int z) { return (int32_t)(((int64_t)v * s_d2sf_scale) >> 16) + (z ? s_d2sf_offz : s_d2sf_offx); }
static int32_t u2_to_d2(int32_t v, int z) { return (int32_t)((((int64_t)(v - (z ? s_d2sf_offz : s_d2sf_offx))) << 16) / s_d2sf_scale); }

/* the armed mission's header (from the BLK, before the core runs): city, time, weather, start, rotation, type */
static int u2_header(int n, int32_t* h) {
    u2_blk_load();
    if (s_u2_blk_state != 1 || n <= 0 || n * 4 + 4 > s_u2_blk_n) return 0;
    uint32_t hdr = (uint32_t)le32(s_u2_blk + 4 * n), off = hdr & 0x7FFFFu;
    if (!hdr || off + 132u > (uint32_t)s_u2_blk_n) return 0;
    for (int i = 0; i < H_WORDS; i++) h[i] = le32(s_u2_blk + off + 4u * (uint32_t)i);
    return h[H_ID] == MISSION_IDENT;
}

/* ---- arming (menu row / test switch) ------------------------------------------------------------------------------ */
static int u2_test_mission(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_MISSION"); v = e && *e ? atoi(e) : 0; } return v; }
static const int s_u2_city_virt[4] = { V_CHICAGO, V_HAVANA, V_VEGAS, V_RIO };
/* the shell's time / weather: Driver 2 TIME_DAWN 0 / DAY 1 / DUSK 2 / NIGHT 3, WEATHER clear 0 / rain 1 / wet 2 */
/* C441 (#141, user probe 52: Havana's dawn mission M20 'way too black'): Driver 2 loads the NIGHT city only for TIME_NIGHT
 * (REDRIVER2 main.c LoadGameLevel: gTimeOfDay == TIME_NIGHT -> SetCityType(CITYTYPE_NIGHT)); dawn and dusk run on the DAY
 * level with NightAmbient = (DawnCount >> 7) + 26 .. 96 (main.c, = Driver 1's dawn ramp, C174). Ours ran dawn on the night
 * level (night CLUTs, lit windows) AND the ramp = darkened twice. CHI_C441=1: dawn on the day level as Driver 2 (level,
 * civilian set, C372 paint, same-level restart test); default ON since #141's window 14.11., =0 = the old rule. */
static int c441_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C441"); v = !(e && *e == '0'); } return v; }
static int u2_night_level(int32_t t) { return t == 3 || (t == 0 && !c441_on()); }
static void u2_arm(int n) {
    int32_t h[H_WORDS];
    if (!u2_on() || !u2_header(n, h) || h[H_CITY] < 0 || h[H_CITY] > 3) { s_u2_armed = 0; return; }
    if (s_u2_armed != n && u2_log())
        fprintf(stdout, "driver.chicago: U2 armed mission %d (%s, time %d, weather %d, start %d %d, rot %d, type %#x, timer %d s)\n",
                n, s_d2c[h[H_CITY]].name, (int)h[H_TIME], (int)h[H_WEATHER], (int)h[H_STARTX], (int)h[H_STARTZ], (int)h[H_ROT],
                (unsigned)h[H_TYPE], (int)U2_HDR_TIMER(h));
    s_u2_armed = n;
    int night = u2_night_level(h[H_TIME]);                   /* dawn: night level + Driver 1's dawn (C174), day level with C441 */
    int virt = s_u2_city_virt[h[H_CITY]];
    if (s_virtual != virt) select_virtual(virt);
    s_chi_night = night;
    /* C174 weather of the shell: rain / dawn / dusk (night and day are the levels themselves) */
    s_wx = h[H_WEATHER] == 1 ? WX_RAIN : h[H_TIME] == 0 ? WX_DAWN : h[H_TIME] == 2 ? WX_DUSK : night ? WX_NIGHT : WX_DAY;
    s_wx_map = 5 + h[H_CITY];
    /* car select is off in story missions. #77: the mission's OWN car (MS_MISSION playerCarModel = the D2 city's model
     * slot; Chicago 1 = Oldsmobile 442, Las Vegas / Rio 1 = the city's own car) through its C157 pack (game 2, city,
     * model); the city's own car (pack row flag 0x80) or no pack packaged = the city's car. Always through pack_select (review
     * 1: setting s_car_sel = -1 alone left an earlier pick's pack loaded and in use); only when the wanted car differs, so
     * the per-vblank arming does not reload the city's rows every frame (a pack that fails to load is tried once) */
    if (c561_keep(n)) { s_pick_d1 = -1; return; }             /* C561 (#189): the car the player picked for this mission stays */
    int want = -1;
    for (int i = 0; i < s_cars_n; i++)
        if (s_cars[i].game == 2u && s_cars[i].city == (uint8_t)h[H_CITY] && s_cars[i].model == (uint8_t)h[H_PCAR]
            && !(s_cars[i].flags & 0x80u) && !s_car_miss[i]) { want = i; break; }
    static int tried_n = -1, tried_want = -2;
    if (want != s_car_sel || (want < 0 && s_pack)) {
        if (!(tried_n == n && tried_want == want && want >= 0)) { tried_n = n; tried_want = want; pack_select(want); }
    }
    s_pick_d1 = -1;                                           /* a Driver 2 pick (C177: not a Driver 1 map's) */
}
/* start override for the C156 rewrite: 1 = a mission start applies (D1 units) */
static int u2_cut_player_start(int n, const int32_t* h, int32_t* x, int32_t* z, int32_t* rot);
static int u2_start(int32_t* x, int32_t* z, int32_t* rot) {
    int n = s_u2_run ? s_u2_run : s_u2_armed;
    int32_t h[H_WORDS];
    if (!n || !u2_on() || !u2_header(n, h)) return 0;
    if (!s_d2sf) d2sf_load();                                 /* the first start rewrite can come before the city's surface */
    if (!s_d2sf || s_d2sf_scale <= 0) return 0;
    *x = u2_to_d1(h[H_STARTX], 0); *z = u2_to_d1(h[H_STARTZ], 1); *rot = h[H_ROT] & 4095;
    if (!(h[H_TYPE] & 2)) u2_cut_player_start(n, h, x, z, rot);   /* #87: where the skipped intro leaves the player's car */
    return 1;
}

/* ---- guest block ---------------------------------------------------------------------------------------------- */
static void u2_guest_alloc(void) {
    if (s_u2_guest) return;
    s_u2_guest = psx_mod_alloc_guest_memory(U2_STATUS_SZ + (uint32_t)((sizeof(U2State) + 15u) & ~15u), 16u);
}
/* #77 (review 7): the state (~7.6 KB) was read word by word from the guest and compared word by word on every store (~3.8k
 * runtime calls per frame). Now a host shadow = the guest image as last stored, plus a store sequence word in the status
 * block (+0xF0): load = the shadow while the guest still holds our last sequence (no rewind / save state / replay restore
 * since), else the full read; store = only the words that differ from the shadow (host compare), then a new sequence. The
 * guest block stays the source of truth (a rewound or loaded state carries an older sequence -> full read). Host-only. */
#define U2_SEQ_OFF 0xF0u
static U2State s_u2_shadow;
static int s_u2_shadow_ok;
static uint32_t s_u2_seq;
/* C788 (Infrastructure #306, user probe 70 03.12.: 'after using rewind, the mission doesn't end'). s_u2_ended_done is a host
 * latch (the end was handed to Driver 1: gStopPadReads 0x80096878 + exit word 0x8009709C written once) cleared only at the next
 * level start. A rewind out of the end menu back into the mission restores the guest U2State (ended 0) and the guest words, but
 * not the latch: the next SetMissionComplete / Failed ran the core's 60-frame delay and set ended, the binding never wrote the
 * end (control on, no end menu; user log: M3 'ended: failed' -> rewinds -> 3 x 'mission complete', no end; M15 the same).
 * Driver 2 has no such latch: mission.c HandleGameOver sets gStopPadReads and calls EnablePause from Mission.gameover_delay /
 * message_timer every frame (guest state). CHI_C788=1 (runtime, default OFF): when the full read sees a restored state (the
 * guest's store sequence is not ours), the latch is re-derived from it: ended_done = the restored state's ended (the end was
 * written in the same frame that stored ended = 1, so the restored exit / pad words match). Host-only (rewind / save states). */
static int c788_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C788"); v = e && *e == '1'; } return v; }
static void u2_state_load(void) {
    if (s_u2_shadow_ok && psx_mod_read_word(s_u2_guest + U2_SEQ_OFF) == s_u2_seq) { memcpy(&s_u2, &s_u2_shadow, sizeof s_u2); return; }
    int restored = s_u2_shadow_ok;                            /* C788: a full read after our own store = a restored state */
    uint32_t* w = (uint32_t*)&s_u2;
    for (uint32_t k = 0; k < sizeof(U2State) / 4u; k++) w[k] = psx_mod_read_word(s_u2_guest + U2_STATUS_SZ + 4u * k);
    memcpy(&s_u2_shadow, &s_u2, sizeof s_u2);
    s_u2_shadow_ok = 1;                                       /* (s_u2_seq stays the host's: never a value from the guest) */
    if (restored && c788_on() && s_u2.magic == U2_MAGIC) {
        int ed = s_u2.ended != 0;
        if (ed != s_u2_ended_done)
            fprintf(stdout, "driver.chicago: U2 C788 restored state (core f%d, over %d, delay %d, ended %d): end latch %d -> %d\n",
                    (int)s_u2.frame, (int)s_u2.over, (int)s_u2.gameover_delay, (int)s_u2.ended, s_u2_ended_done, ed);
        s_u2_ended_done = ed;
    }
}
static void u2_state_store(void) {
    const uint32_t* w = (const uint32_t*)&s_u2;
    const uint32_t* o = (const uint32_t*)&s_u2_shadow;
    for (uint32_t k = 0; k < sizeof(U2State) / 4u; k++) {
        uint32_t a = s_u2_guest + U2_STATUS_SZ + 4u * k;
        if (s_u2_shadow_ok ? o[k] != w[k] : psx_mod_read_word(a) != w[k]) psx_mod_write_word(a, w[k]);
    }
    memcpy(&s_u2_shadow, &s_u2, sizeof s_u2);
    s_u2_shadow_ok = 1;
    if (!s_u2_seq) s_u2_seq = 0x55320000u ^ (uint32_t)time(NULL);   /* a start value no old guest image is likely to hold */
    s_u2_seq++;
    psx_mod_write_word(s_u2_guest + U2_SEQ_OFF, s_u2_seq);
}
/* status block (runner): +0 'U2S1', +4 mission, +8 state (1 running, 2 failed-delay, 3 complete-delay, 4 failed, 5 complete),
 * +12 fail reason, +16 timer s (-1 none), +20 message offset, +24 targets done mask, +28 core frame, +32 player D2 x, +36 z,
 * +40 player type (1 car, 2 foot), +44 player car id, +48 HUD target (-1 none), +52 its D2 x, +56 z, +60 cars created,
 * +64..+127 message text, +0xC0 the marker's (x, y, z) vector, +0xD0 guest address of the mission data (header, targets) */
static int s_u2_cars_made;
static void u2_status_write(const U2Player* p, int tgt, int32_t tx, int32_t tz) {
    uint32_t b = s_u2_guest;
    int st = !s_u2.active ? 0 : s_u2.ended ? (s_u2.over == U2_OVER_COMPLETE ? 5 : 4)
           : s_u2.over == U2_OVER_FAILED ? 2 : s_u2.over == U2_OVER_COMPLETE ? 3 : 1;
    int32_t v[16] = { (int32_t)U2_MARK_V, s_u2.mission, st, s_u2.fail_reason, u2_timer_seconds(&s_u2),
                      s_u2.msg_timer[0] ? s_u2.msg_off[0] : -1, s_u2.done_mask, s_u2.frame, p->x, p->z, p->type, p->car,
                      tgt, tx, tz, s_u2_cars_made };
    for (int k = 0; k < 16; k++) psx_mod_write_word(b + 4u * (uint32_t)k, (uint32_t)v[k]);
    const char* m = s_u2.msg_timer[0] ? u2_string(&s_u2, s_u2.msg_off[0]) : NULL;
    uint8_t txt[64]; memset(txt, 0, sizeof txt);
    for (int k = 0; m && k < 63 && m[k]; k++) txt[k] = (uint8_t)m[k];
    for (uint32_t k = 0; k < 64u; k += 4u)
        psx_mod_write_word(b + 64u + k, (uint32_t)txt[k] | (uint32_t)txt[k + 1] << 8 | (uint32_t)txt[k + 2] << 16 | (uint32_t)txt[k + 3] << 24);
    psx_mod_write_word(b + 0xD0u, s_u2_guest + U2_STATUS_SZ + (uint32_t)offsetof(U2State, data));   /* +0xD0: the mission data */
    /* #79: +0xD4 = the chase stream car: state (0 none, 1 running, 2 released, -1 no stream) | sub << 8 | slot << 16;
     * +0xD8 = its sim frames | the chase target index << 24 (0xFF = none); +0xDC = proximity distance (D2, 0 = no bar) */
    psx_mod_write_word(b + 0xD4u, (uint32_t)(s_u2.cs_state & 0xFF) | (uint32_t)(s_u2.cs_sub & 0xFF) << 8 | (uint32_t)(s_u2.cs_slot & 0xFF) << 16);
    psx_mod_write_word(b + 0xD8u, (uint32_t)(s_u2.cs_car.frames & 0xFFFFFF) | (uint32_t)(s_u2.chase_target & 0xFF) << 24);
    psx_mod_write_word(b + 0xDCu, (uint32_t)s_u2.proxy_dist);
    /* #87 round 5 (moved to +0xA0 in round 6: +0xF0 is U2_SEQ_OFF, the state-store sequence word): +0xA0 = the script's cop limits now (mission.c MRSetVariable copMin / copMax = gMinimumCops / maxCopCars;
     * the scripts change the header's values in their first threads: M21 / M23 / M32 / M37) */
    psx_mod_write_word(b + 0xA0u, (uint32_t)(s_u2.cop_max & 0xFF) | (uint32_t)(s_u2.cop_min & 0xFF) << 8);
    /* #77 (runner load sweep): +0xE8 = the shell the level runs with: night level | C174 weather << 8 | virtual city << 16 */
    psx_mod_write_word(b + 0xE8u, (uint32_t)(s_chi_night & 0xFF) | (uint32_t)(s_wx & 0xFF) << 8 | (uint32_t)(s_virtual & 0xFF) << 16);
    /* +0xEC = the player's car pack: model | city << 8 | game << 16 (0xFFFFFFFF = the city's own car) */
    psx_mod_write_word(b + 0xECu, s_car_sel >= 0 && s_pack ? (uint32_t)s_cars[s_car_sel].model | (uint32_t)s_cars[s_car_sel].city << 8
                                                            | (uint32_t)s_cars[s_car_sel].game << 16 : 0xFFFFFFFFu);
    psx_mod_write_word(U2_PTR, b);
}

/* ---- cars (MRCreateCar / car_info) ------------------------------------------------------------------------------ */
/* a target's car id = Driver 1 car slot 1..22 (a parked traffic record k - 1), or 0 = car 0 (the player drives it) */
/* C354 (#115, CHI_C354, default OFF until its window): the converted levels' civilian slots follow Driver 2's Take a Drive set
 * (polish_cars CHI_POLISH_D2TRAFFIC=1, setup_chicago's recipe; lump slot s = resident s + 1): Chicago / Havana / Rio {0, 1, 2, 3}
 * = D2 model m -> resident m + 1, Las Vegas day {0, 1, 3, 4} / night {0, 1, 2, 4} (MISSIONS.BLK 50-57 residentModels). #75's
 * m + 1 drew Las Vegas mission cars of model 3 as model 4 (day). A model the level has no civilian slot for -> the special
 * slot 5 (C316 loads it there when it has the asset). Palette: Driver 2 ap.palette 0 base / 1..4 variants = Driver 1 1 / 2..5
 * (c309_demo's rule: civ_clut[..][..][palette]); the 5th variant is not in our tables -> the 4th. #75's 1 + (pal & 3) showed
 * palettes 4 / 5 as base / variant 1 (M11 T0, M25 / M29-M31 cars). Specials keep #75's byte. */
static int c354_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C354"); v = !(e && *e == '0'); } return v; }
static int u2_resident_of(int d2model) {
    if (c354_on() && s_u2.magic == U2_MAGIC && u2_hdr(&s_u2)[H_CITY] == 2) {   /* Las Vegas: D2's day / night civilian set */
        int night = u2_night_level(u2_hdr(&s_u2)[H_TIME]);  /* (dawn: the night level, day level with C441) */
        if (d2model == 0) return 1;
        if (d2model == 1) return 2;
        if (d2model == (night ? 2 : 3)) return 3;
        if (d2model == 4) return 4;
        return 5;
    }
    return d2model >= 0 && d2model <= 3 ? d2model + 1 : 5;
}
static int u2_d1_palette(int resident, int d2pal) {
    if (!c354_on() || resident < 1 || resident > 4) return 1 + (d2pal & 3);
    return d2pal >= 0 && d2pal < 5 ? 1 + d2pal : 5;
}
static int u2_rec_live(int k) { return k >= 1 && k <= U2_NTRAFFIC && psx_mod_read_byte(U2_REC(k - 1) + 1u) != 0 && psx_mod_read_byte(U2_REC(k - 1)) + 1 == k; }
static void u2_place(int k, int32_t x, int32_t y, int32_t z, int32_t my, int32_t h) {
    uint32_t a = U2_CAR(k);
    h &= 4095;
    int32_t s = s_d2sf_sin[h], c = s_d2sf_cos[h], hs = s_d2sf_sin[(h / 2) & 4095], hc = s_d2sf_cos[(h / 2) & 4095];
    int32_t p[3] = { x, y, z };
    for (uint32_t i = 0; i < 3u; i++) { psx_mod_write_word(a + 0x18u + 4u * i, (uint32_t)p[i]); psx_mod_write_word(a + 0x24u + 4u * i, (uint32_t)(p[i] << 4)); }
    psx_mod_write_word(a + 0xC8u, (uint32_t)x); psx_mod_write_word(a + 0xCCu, (uint32_t)my); psx_mod_write_word(a + 0xD0u, (uint32_t)z);
    psx_mod_write_word(a + 0xF8u, (uint32_t)h);
    int16_t m[9] = { (int16_t)c, 0, (int16_t)s, 0, 4096, 0, (int16_t)-s, 0, (int16_t)c };
    for (int i = 0; i < 9; i++) psx_mod_write_half(a + 4u + 2u * (uint32_t)i, (uint16_t)m[i]);
    psx_mod_write_word(a + 0x30u, 0); psx_mod_write_word(a + 0x34u, (uint32_t)hs); psx_mod_write_word(a + 0x38u, 0); psx_mod_write_word(a + 0x3Cu, (uint32_t)hc);
    for (uint32_t i = 0x40u; i < 0x58u; i += 4u) psx_mod_write_word(a + i, 0);
    for (uint32_t i = 0xD8u; i < 0xE4u; i += 4u) psx_mod_write_word(a + i, 0);
    psx_mod_write_word(a + 0xF0u, 0); psx_mod_write_word(a + 0xF4u, 0); psx_mod_write_word(a + 0x104u, 0); psx_mod_write_word(a + 0x108u, 0);
}
/* CreateStationaryCivCar (civ_ai.c): a new parked civilian in a free Driver 1 traffic record (pool full: the farthest
 * civilian is pinged out first, Driver 2's budget rule as C204 leave_taken), car struct from car 0's as the template
 * (C204 leave_taken), model / palette / rotation of the target, undamaged: dent vertices = the model's clean vertices,
 * no damage bytes, damage zones 0 */
#define U2_DENT(k)  (0x800B09BCu + 0x400u * (uint32_t)(k))
#define U2_PANEL(k) (0x800AF97Au + 0x96u * (uint32_t)(k))
static int u2_pool_alloc(void) {
    uint32_t n = psx_mod_read_word(U2_POOL_USED);
    if (n >= (uint32_t)U2_NTRAFFIC) {                       /* full: ping out the farthest civilian */
        int64_t best = -1; int bi = -1;
        for (int k = 1; k <= U2_NTRAFFIC; k++) {
            uint32_t r = U2_REC(k - 1);
            uint8_t st = psx_mod_read_byte(r + 1u), m = psx_mod_read_byte(r + 0x10u) & 7u;
            if (!u2_rec_live(k) || st < 1 || st > 10 || m < 2 || m > 5 || psx_mod_read_byte(r + 5u)) continue;
            int skip = 0;
            for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* q = u2_tgt(&s_u2, i); if (q[T_TYPE] == TGT_CAR && q[T_D6] == k) skip = 1; }
            if (skip) continue;
            int64_t dx = (int64_t)(int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u) - (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u);
            int64_t dz = (int64_t)(int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u) - (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
            if (dx * dx + dz * dz > best) { best = dx * dx + dz * dz; bi = k - 1; }
        }
        if (bi < 0) return -1;
        chi_d1_free_cop_slot(bi);                        /* C417 (#142): FUN_80017C50's cop part (CHI_C417) */
        psx_mod_write_byte(U2_REC(bi) + 1u, 0); psx_mod_write_byte(U2_REC(bi) + 8u, 0);   /* C204 d1_despawn */
        n = psx_mod_read_word(U2_POOL_USED);
        if (n == 0u) return -1;
        psx_mod_write_word(U2_POOL_USED, n - 1u);
        psx_mod_write_byte(U2_POOL_STACK + n - 1u, (uint8_t)bi);
        n--;
    }
    int r = psx_mod_read_byte(U2_POOL_STACK + n);
    if (r < 0 || r >= U2_NTRAFFIC || psx_mod_read_byte(U2_REC(r) + 1u)) return -1;
    psx_mod_write_word(U2_POOL_USED, n + 1u);
    return r;
}
/* #87 round 5: mission.c MRCreateCar for a car target of type 2 (M33 Caine's Cash) = PingInCivCar(666) (civ_ai.c): the
 * limo pings in as a DRIVING civilian on lane 1 of a road on the ping-in ring round the player, drives Driver 2's lanes
 * (C129 core) and pulls over when the player in a police car sounds the siren within 4000 (CreateNewNode:
 * makeLimoPullOver -> CheckChangeLanes / CIV_AI_CTRL_STOP_AT_NODE). Needs C129 phase 3 (Driver 2 cities, default on);
 * without it the limo stays a parked car at the target as before */
extern void c129_set_limo(int mission, int limo, int siren, int horn);
extern void c129_set_limo_ping(int on);
/* C769 (Infrastructure #291): with Driver 1 Pro's Extra draw on, C300's forward ping ring (14 x 2048) also took the limo's
 * PingInCivCar(666): it pinged in 30.0k D2 ahead of the player's start, past Driver 2's CheckPingOut 24000 (civ_ai.c), and
 * KEEPCAR let it go at core f96 -> 'Failed, you let him get away.' in every start. Driver 2 pings the limo in on its own ring
 * (PingInCivCar: 8 x 2048, lane 1): CHI_C769=1 keeps C300 / C436 off this one ping (runtime, default OFF) */
extern void c129_set_c769(int on);
static int c769_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C769"); v = (e && *e == '1'); } return v; }
extern void c129_limo_taken(void);
extern int c129_limo_pullover(void);
static int u2_is_limo(int k) {
    if (k < 1 || k > U2_NTRAFFIC || !s_u2_run || s_u2.magic != U2_MAGIC) return 0;
    for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* t = u2_tgt(&s_u2, i); if (t[T_TYPE] == TGT_CAR && t[T_D9] == 2 && t[T_D6] == k) return 1; }
    return 0;
}
static void u2_rec_free(int k) {                            /* the record back on Driver 1's free stack (C204 d1_despawn) */
    uint32_t r = U2_REC(k - 1), n = psx_mod_read_word(U2_POOL_USED);
    chi_d1_free_cop_slot(k - 1);                            /* C417 (#142): FUN_80017C50's cop part (CHI_C417) */
    psx_mod_write_byte(r + 1u, 0); psx_mod_write_byte(r + 8u, 0);
    if (n) { psx_mod_write_word(U2_POOL_USED, n - 1u); psx_mod_write_byte(U2_POOL_STACK + n - 1u, (uint8_t)(k - 1)); }
}
static int u2_limo_pingin(int k, int32_t* ox, int32_t* oz) {
    if (c129_mode() != 1 || c129_city_sync() < 0) return -1;      /* no Driver 2 traffic core: the parked fallback */
    uint32_t c = (uint32_t)k, car = U2_CAR(k), rec = U2_REC(k - 1);
    int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int32_t py = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu), hx, hz;
    c3_box(c, car, &hx, &hz);
    int pos[3], dir, parked, road, lane;
    c129_set_limo_ping(1);
    c129_set_c769(c769_on());
    int ok = c129_pingin(k, c3_d2(px, 0), (int)lround(py / 1.32), c3_d2(pz, 1), (int)lround(hx / 1.32), (int)lround(hz / 1.32),
                         pos, &dir, &parked, &road, &lane);
    c129_set_limo_ping(0);
    c129_set_c769(0);
    if (!ok) return 0;
    c3_place(car, c3_d1(pos[0], 0), c3_d1(pos[2], 1), dir, c285_on() ? pos[1] : INT32_MIN);
    psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
    s_c3_mode[k - 1] = 2;
    s_c3_last[k - 1] = (uint8_t)C129_STATE;
    c3_mirror(c, 2);
    *ox = u2_to_d2(c3_d1(pos[0], 0), 0); *oz = u2_to_d2(c3_d1(pos[2], 1), 1);
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d limo pinged in (PingInCivCar(666)): car %d road %#x lane %d dir %d%s at D2 (%d, %d)\n",
                          (int)s_u2.frame, k, road, lane, dir, parked ? " parked" : "", (int)*ox, (int)*oz);
    return 1;
}
static int u2_lead_start(int k, const int32_t* t);        /* #90 (lead AI section below) */
static void u2_bomb_berm(int k);                          /* #90 (u2_bombs.c) */
static void u2_bombs_frame(void);
static int u2_is_lead(int k);
static int u2_c388_awake(int k);                       /* C388 (#126, u2_c388.c): a woken mission cop (Driver 1's pursuit owns it) */
static int u2_c388_slotted(int k);                     /* C388: a mission cop with its Driver 1 cop slot (sleeping or awake) */
static void u2_c388_made(int k, const int32_t* t);    /* C388: CreateStationaryCivCar(.., CONTROL_FLAG_COP) */
/* C316 (Infrastructure #98): Driver 2 draws a mission car target with its own external model (civ_ai.c CreateStationaryCivCar
 * matches residentCarModels[i] == model; the mission's residentModels load it). Ours: D2 models >= 4 use resident 5 = the
 * special slot (C42), which the plugin swaps only while no model-5 car exists. u2_spc_override = the special the running
 * mission's car targets need (driver_chicago.c specials_vblank loads it when the level's asset has it: Chicago's van with
 * CHI_C316_VAN, the cities' specials 8..12); u2_create_car waits (the core retries every frame) until it is the loaded special,
 * at most 15 s of game frames. CHI_C316_SPC=0 off (default ON since #98's window 11.11.: c316_m7, special_swap, M11 / M16). Host-only like C42 (M8: a guest spool). */
/* C793 (Infrastructure #311, 04.12., user probe 70 M22: 'the rescued car shouldn't be an ambulance, it's a different car'): Driver 2
 * M22's T0 = model 2 (MISSIONS.BLK residentModels {4, 2, 3, 0, 10}, civ_ai.c CreateStationaryCivCar draws residentCarModels[1] = 2,
 * a civilian sedan). Our Las Vegas day slots hold D2 {0, 1, 3, 4} (C354) -> u2_resident_of(2) = 5 = the special slot, which C316's
 * override only fills for models >= 4 -> the slot kept the area's special, the ambulance (model 9). CHI_C793=1 (runtime, with
 * the levels converted with CHI_C793=1: models 2 / 3 in the Las Vegas specials asset): a civilian model the level's slots lack
 * is loaded into the special slot like a special (u2_spc_override / u2_spc_wait). Host-only like C316 / C42 (M8: a guest spool). */
static int c793_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C793"); v = e && *e == '1'; } return v; }
static int u2_spc_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C316_SPC"); v = !(e && *e == '0'); } return v; }   /* default ON since #98's window 11.11. */
static uint32_t u2_spc_override(void) {
    if (!u2_spc_on() || !s_u2_run || s_u2.magic != U2_MAGIC || !s_u2.active || s_u2.ended) return 0;
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = u2_tgt(&s_u2, i);
        if (t[T_TYPE] != TGT_CAR || t[T_D7] < (c793_on() ? 0 : 4) || t[T_D7] > 15) continue;   /* C793: + civilians in slot 5 */
        if ((t[T_FLAGS] & (TF_COMPLETED_P1 | TF_COMPLETED_P2)) == (TF_COMPLETED_P1 | TF_COMPLETED_P2)) continue;
        if (c354_on() && u2_resident_of(t[T_D7]) < 5) continue;   /* C354: a civilian slot holds it (Las Vegas model 4) */
        if (t[T_D7] < 4 && u2_resident_of(t[T_D7]) < 5) continue;   /* (C793: only a civilian model the level's slots lack) */
        if (t[T_D7] < 4) { static int32_t told = -1;
            if (told != t[T_D7] && u2_log()) { told = t[T_D7]; fprintf(stdout, "driver.chicago: C793 U2 f%d target %d: Driver 2 model %d wants the special slot (loaded %u, asset %s)\n",
                (int)s_u2.frame, i, (int)t[T_D7], (unsigned)s_spc_cur, c316_spc_has((uint32_t)t[T_D7]) ? "has it" : "LACKS it"); } }
        return (uint32_t)t[T_D7];
    }
    return 0;
}
static int u2_spc_wait(const int32_t* t) {
    if (!u2_spc_on() || t[T_D7] < (c793_on() && u2_resident_of(t[T_D7]) == 5 ? 0 : 4) || t[T_D7] > 15 || s_u2.frame > 450) return 0;
    if (s_spc_cur == (uint32_t)t[T_D7] || !c316_spc_has((uint32_t)t[T_D7])) return 0;
    static int32_t told = -1;
    if (u2_log() && told != t[T_D7]) { told = t[T_D7]; fprintf(stdout, "driver.chicago: C316 U2 f%d car target model %d waits for its special (loaded %u)\n", (int)s_u2.frame, (int)t[T_D7], (unsigned)s_spc_cur); }
    return 1;
}
static int c561r_create(const int32_t* t, int32_t* ox, int32_t* oz, int* k);   /* C561 r2 (#198, chicago/c562/c562_spawn.c) */
static int u2_create_car(void* u, const int32_t* t, int32_t* ox, int32_t* oz) {
    (void)u;
    { int k; if (c561r_create(t, ox, oz, &k)) return k; }    /* C561 r2 (#198, CHI_C561R): the picked car is the mission's own car */
    int want = u2_resident_of(t[T_D7]);
    if (want == 5 && u2_spc_wait(t)) return -1;                /* C316: the special slot first holds the target's model */
    uint32_t mdl = psx_mod_read_word(0x800A1AB0u + 4u * (uint32_t)want);   /* clean model by resident model (runner c204_take dents) */
    if (mdl && mdl < 0x00200000u) mdl |= 0x80000000u;          /* stored as a KUSEG address */
    int r = u2_pool_alloc();
    if (r < 0) {
        static int told; if (!told++) fprintf(stdout, "driver.chicago: U2 no free traffic record for a mission car (retrying)\n");
        return -1;
    }
    int k = r + 1;
    uint32_t rec = U2_REC(r), car = U2_CAR(k);
    /* template: car 0 (C204 leave_taken); a traffic car's struct was tried and drove off on its own */
    uint32_t tpl = U2_CAR0;                                  /* a traffic car's struct keeps driving (AI fields): car 0's, as C204 */
    for (uint32_t i = 0; i < U2_CARSZ; i += 4u) psx_mod_write_word(car + i, psx_mod_read_word(tpl + i));
    psx_mod_write_byte(car + 0u, (uint8_t)k); psx_mod_write_byte(car + 1u, 0); psx_mod_write_byte(car + 2u, (uint8_t)want);
    psx_mod_write_byte(car + 3u, 0);
    psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 1);
    psx_mod_write_word(car + 0x100u, 0); psx_mod_write_word(car + 0x188u, 0);
    for (uint32_t i = 0x114u; i < 0x12Cu; i += 4u) psx_mod_write_word(car + i, 0);   /* damage zones */
    psx_mod_write_half(car + 0x17Cu, 0);
    uint32_t nv = 0, vp = 0;
    if (mdl >> 24 == 0x80u || mdl >> 24 == 0x9Fu) { nv = psx_mod_read_half(mdl + 0xCu); vp = psx_mod_read_word(mdl + 0x10u); if (nv > 128u) nv = 128u; }
    for (uint32_t i = 0; i < 128u; i++) {                   /* dents: the clean vertices (128 per car) */
        uint32_t a = U2_DENT(k) + 8u * i;
        if (vp && vp < 0x00200000u) vp |= 0x80000000u;
        if (i < nv && (vp >> 24 == 0x80u || vp >> 24 == 0x9Fu)) { psx_mod_write_word(a, psx_mod_read_word(vp + 8u * i)); psx_mod_write_word(a + 4u, psx_mod_read_word(vp + 8u * i + 4u)); }
        else { psx_mod_write_word(a, 0); psx_mod_write_word(a + 4u, 0); }
    }
    for (uint32_t i = 0; i < 0x96u; i++) psx_mod_write_byte(U2_PANEL(k) + i, 0);
    for (uint32_t i = 0; i < 0x50u; i += 4u) psx_mod_write_word(rec + i, 0);
    psx_mod_write_byte(rec + 0u, (uint8_t)r); psx_mod_write_byte(rec + 1u, 1u);   /* parked: Driver 1's AI leaves it alone */
    psx_mod_write_byte(rec + 0xBu, 0xFFu);
    psx_mod_write_byte(rec + 0x10u, (uint8_t)want); psx_mod_write_byte(rec + 0x11u, (uint8_t)u2_d1_palette(want, t[T_D8]));   /* C354: Driver 2's palette 4 / 5 too */
    psx_mod_write_word(rec + 0x28u, 0xFFFFFFFFu);             /* no road: never pulls out */
    int32_t x = u2_to_d1(t[T_X], 0), z = u2_to_d1(t[T_Z], 1);
    /* on the ground at the target (Driver 2 pos.vy 10000 = find the ground): car 0's height relation moved to the target's ground */
    int32_t y = (int32_t)psx_mod_read_word(tpl + 0x1Cu), my = (int32_t)psx_mod_read_word(tpl + 0xCCu);
    int32_t g0, gt;
    if (chi_c204_d2_height((int32_t)psx_mod_read_word(tpl + 0x18u), y, (int32_t)psx_mod_read_word(tpl + 0x20u), &g0)
        && chi_c204_d2_height(x, y, z, &gt)) { y += gt - g0; my += gt - g0; }
    u2_place(k, x, y, z, my, t[T_D5]);
    /* #87 round 5: MRCreateCar CARTARGET_FLAG_FLIPPED -> CreateStationaryCivCar(rotation, 0, 1024, ...): after InitCar the
     * orientation quaternion is turned by orientZ = 1024 (a quarter turn about the car's long axis: a crashed car on its
     * side; M25's T4 / T8 beside the player's cutscene end) - civ_ai.c's own quaternion steps, matrix from the quaternion */
    if (t[T_D10] & CF_FLIPPED) {
        uint32_t a = U2_CAR(k);
        int32_t o[4], q[4];
        for (int i = 0; i < 4; i++) o[i] = (int32_t)psx_mod_read_word(a + 0x30u + 4u * (uint32_t)i);
        int32_t dx = s_d2sf_sin[512], dz = s_d2sf_cos[512];          /* RSIN / RCOS(orientZ / 2) */
        q[0] = (o[1] * dx + o[0] * dz) >> 12; q[1] = (o[1] * dz - o[0] * dx) >> 12;
        q[2] = (o[3] * dx + o[2] * dz) >> 12; q[3] = (o[3] * dz - o[2] * dx) >> 12;   /* orientX = 0: as is */
        for (int i = 0; i < 4; i++) psx_mod_write_word(a + 0x30u + 4u * (uint32_t)i, (uint32_t)q[i]);
        double X = q[0] / 4096.0, Y = q[1] / 4096.0, Z = q[2] / 4096.0, W = q[3] / 4096.0;
        double m[9] = { 1 - 2 * (Y * Y + Z * Z), 2 * (X * Y - Z * W), 2 * (X * Z + Y * W),
                        2 * (X * Y + Z * W), 1 - 2 * (X * X + Z * Z), 2 * (Y * Z - X * W),
                        2 * (X * Z - Y * W), 2 * (Y * Z + X * W), 1 - 2 * (X * X + Y * Y) };
        for (int i = 0; i < 9; i++) psx_mod_write_half(a + 4u + 2u * (uint32_t)i, (uint16_t)(int16_t)lround(4096.0 * m[i]));
    }
    /* #77: MRCreateCar CARTARGET_FLAG_DAMAGED ('make fully damaged', Car bomb escape): totalDamage = the maximum */
    if (t[T_D10] & CF_DAMAGED) psx_mod_write_half(car + 0x17Cu, psx_mod_read_half(U2_MAXDMG));
    *ox = t[T_X]; *oz = t[T_Z];
    if (t[T_D9] == 3 && !(t[T_D10] & CF_RANDOMCHASE)) u2_lead_start(k, t);   /* #90: InitPlayer(CONTROL_TYPE_LEAD_AI) */
    if (t[T_D9] == 2) {                                       /* #87 round 5: PingInCivCar(666) */
        int lp = u2_limo_pingin(k, ox, oz);
        if (lp == 0) { u2_rec_free(k); return -1; }          /* no lane this frame: requestStationaryCivCar = retry */
    }
    s_u2_cars_made++;
    u2_c388_made(k, t);                                     /* C388 (#126): an ISCOP target = a cop (CHI_C388) */
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d car target -> car %d (record %d, model %d, palette %d, %u verts) at D2 (%d, %d) rot %d\n",
                          (int)s_u2.frame, k, r, want, (int)t[T_D8], (unsigned)nv, (int)t[T_X], (int)t[T_Z], (int)t[T_D5]);
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 car %d placed at %d %d %d (map %d), model ptr %08x verts %08x\n", k, (int)x, (int)y, (int)z, (int)my,
                          (unsigned)mdl, (unsigned)vp);
    return k;
}
/* C354 (#115, CHI_C354): mission.c LoadMission -> PlayerStartInfo[0] model = playerCarModel, palette = playerCarColour;
 * players.c InitPlayer draws it as the resident model with that civilian palette. #77 loads the model's C157 pack (base paint
 * only: M2-M5 showed the Olds 442 yellow where Driver 2 has palette 3). When the mission's car is one of the level's civilian
 * models and its palette is not the base, car 0 becomes that resident model + palette the way C204 takes a car
 * (chi_c204_u2_start_car): Driver 2's paint, and getting out leaves a civilian car of that model / paint. Base palette or a
 * model without a civilian slot (M22's model 4 in day Las Vegas is one; M33's police car): #77's pack, unchanged. Called once
 * per level at game frame >= 2 (the intro plays the player's & 4 stream on car 0: the paint shows from its start). */
extern int chi_c204_u2_start_car(int m, int pal);
static int s_c354_done, s_c354_m, s_c354_p;                 /* (C372: the start car's resident model + Driver 2 palette) */
static void u2_c354_start_car(const int32_t* h) {
    s_c354_done = 1;
    if (!c354_on() || (h[H_TYPE] & 2) || h[H_PCOL] <= 0) return;
    if (c561_keep(s_u2_run)) return;                          /* C561 (#189): the player picked another car for this mission */
    int m = u2_resident_of(h[H_PCAR]);
    if (m < 2 || m > 4) return;                               /* (civilian slots only: 1 = the police model) */
    uint32_t mdl = psx_mod_read_word(0x800A1AB0u + 4u * (uint32_t)m), nv = 0, vp = 0;
    if (mdl && mdl < 0x00200000u) mdl |= 0x80000000u;
    if (mdl >> 24 == 0x80u || mdl >> 24 == 0x9Fu) { nv = psx_mod_read_half(mdl + 0xCu); vp = psx_mod_read_word(mdl + 0x10u); if (nv > 128u) nv = 128u; }
    if (vp && vp < 0x00200000u) vp |= 0x80000000u;
    if (!nv || !(vp >> 24 == 0x80u || vp >> 24 == 0x9Fu)) return;
    for (uint32_t i = 0; i < 128u; i++) {                    /* car 0's dents = model m's clean vertices (as u2_create_car) */
        uint32_t a = U2_DENT(0) + 8u * i;
        if (i < nv) { psx_mod_write_word(a, psx_mod_read_word(vp + 8u * i)); psx_mod_write_word(a + 4u, psx_mod_read_word(vp + 8u * i + 4u)); }
        else { psx_mod_write_word(a, 0); psx_mod_write_word(a + 4u, 0); }
    }
    int pal = u2_d1_palette(m, h[H_PCOL]);
    if (u2_test()) { const char* e = getenv("CHI_C354_TESTPAL"); if (e && *e) pal = atoi(e); }   /* test aid: force a palette byte */
    int ok = chi_c204_u2_start_car(m, pal);
    if (ok) { s_c354_m = m; s_c354_p = h[H_PCOL]; }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C354 start car: Driver 2 model %d palette %d -> resident %d palette byte %d: %s\n",
                          (int)h[H_PCAR], (int)h[H_PCOL], m, pal, ok ? "car 0 set" : "not possible (C204 taking off?)");
}
static int u2_keepcar_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_KEEPCAR"); v = !(e && *e == '0'); } return v; }   /* #120 C356: default ON inside CHI_U2 since #120's window 12.11. (=0 off) */
static int c386_owns(int k);                               /* C386 (#125, u2_c386.c) */
static int c561r_own24(void);                              /* C561 r2 (#198, chicago/c562/c562_spawn.c) */
static int u2_car_info(void* u, int k, int32_t* x, int32_t* z, int32_t* dmg) {
    (void)u;
    uint32_t c;
    if (k >= 1 && k <= U2_NTRAFFIC && u2_log()) {               /* test aid: the record's state as it changes */
        static uint8_t last[23];
        uint8_t st = psx_mod_read_byte(U2_REC(k - 1) + 1u);
        if (st != last[k]) { fprintf(stdout, "driver.chicago: U2 f%d car %d record state %d -> %d\n", (int)s_u2.frame, k, last[k], st); last[k] = st; }
    }
    /* Driver 1's traffic manager pings a parked record out (state 0, back on its free stack) while the car still stands
     * at the target: Driver 2 keeps a mission car the script still needs (it pings out only beyond its range), so the
     * record is taken back off the free stack in the same frame (this runs after Driver 1's dispatcher and spawns) */
    if (k >= 1 && k <= U2_NTRAFFIC && psx_mod_read_byte(U2_REC(k - 1) + 1u) == 0u && psx_mod_read_byte(U2_REC(k - 1)) + 1 == k) {
        int32_t cx = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u), cz = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u);
        for (int i = 0; i < U2_MAX_TARGETS; i++) {
            int32_t* t = u2_tgt(&s_u2, i);
            if (t[T_TYPE] != TGT_CAR || t[T_D6] != k) continue;
            int64_t dx = cx - u2_to_d1(t[T_X], 0), dz = cz - u2_to_d1(t[T_Z], 1);
            uint32_t n = psx_mod_read_word(U2_POOL_USED);
            if ((dx * dx + dz * dz > 600LL * 600LL && !u2_is_lead(k)) || n >= (uint32_t)U2_NTRAFFIC) break;   /* #90: the lead moves */
            if (u2_keepcar_on() && !u2_is_lead(k)) {   /* #120 C356: D2 CheckPingOut - beyond 24000 of the world centre the
                                                          * car really goes (PingOutCar: the target's slot -1, MRRequestCar makes
                                                          * it again near); undoing it far away let Driver 1's spawner hand the
                                                          * record to a cop in a later frame (M26: the steal target became a cop) */
                int32_t wx = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), wz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
                if (k == s_u2.cs_slot && (s_u2.cs_state == 1 || s_u2.cs_state == 2)) { wx = cx; wz = cz; }   /* chase car = the centre */
                int64_t ex = (int64_t)cx - wx, ez = (int64_t)cz - wz, r = 24000LL * 132 / 100;
                if (ex * ex + ez * ez > r * r) {
                    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d car %d pinged out beyond D2's 24000 (mission car, as D2)\n", (int)s_u2.frame, k);
                    break;
                }
            }
            for (uint32_t j = n; j < (uint32_t)U2_NTRAFFIC; j++)
                if (psx_mod_read_byte(U2_POOL_STACK + j) == (uint8_t)(k - 1)) {
                    psx_mod_write_byte(U2_POOL_STACK + j, psx_mod_read_byte(U2_POOL_STACK + n));
                    psx_mod_write_byte(U2_POOL_STACK + n, (uint8_t)(k - 1));
                    psx_mod_write_word(U2_POOL_USED, n + 1u);
                    psx_mod_write_byte(U2_REC(k - 1) + 1u, (u2_is_limo(k) || (u2_is_lead(k) && !s_u2.ld_fake)) ? (uint8_t)C129_STATE : 1u);   /* #87: the limo drives on; #90: the lead too */
                    psx_mod_write_word(U2_REC(k - 1) + 0x28u, 0xFFFFFFFFu);
                    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d car %d: ping-out undone (mission car)\n", (int)s_u2.frame, k);
                    break;
                }
            break;
        }
    }
    /* C417 (Infrastructure #142, user probe 50 M5 'a bus chases me'; runner c417_watch: f344 car 3 model 1 -> 4, f516 car 2
     * model 1 -> 5 = the school bus, both woken as cops): Driver 1's spawner, pool full, drops the FARTHEST record and hands it
     * to a new car in the same call (FUN_80017AA0 -> FUN_80017C50 + spawn; a woken C388 cop far behind is such a record), so
     * no state-0 frame is seen; the block below then held the NEW car (a C208 civilian / the special) parked as the target's
     * car and u2_c388_frame gave it the target's cop slot + pursuit. Driver 2 (civ_ai.c PingOutCar): the pinged-out car informs
     * its target (TARGET_FLAG_CAR_PINGED_IN off, slot gone) and a later car in that car_data slot is unrelated; MRRequestCar
     * makes the target's car again when the script needs it. Here: a target's record whose model is no longer the target's
     * resident model was handed to another car -> the target is informed (as u2_ping_out_civs: flag off, slot -1), the record
     * stays the new car's. Stateless (guest words only: replays / rewind identical). CHI_C417 (default OFF until tested). */
    if (c417_on() && k >= 1 && k <= U2_NTRAFFIC && u2_rec_live(k)) {
        uint8_t m = psx_mod_read_byte(U2_REC(k - 1) + 0x10u);
        int gone = 0;
        for (int i = 0; i < U2_MAX_TARGETS; i++) {
            int32_t* t = u2_tgt(&s_u2, i);
            if (t[T_TYPE] != TGT_CAR || t[T_D6] != k || t[T_D9] != 1 || m == (uint8_t)u2_resident_of(t[T_D7])) continue;   /* (stationary targets: the ones Driver 1 can hand over) */
            if (u2_log()) fprintf(stdout, "driver.chicago: C417 U2 f%d target %d: car %d is now another car (model %u, target model %d): pinged out (PingOutCar inform)\n",
                                  (int)s_u2.frame, i, k, (unsigned)m, u2_resident_of(t[T_D7]));
            t[T_FLAGS] &= ~TF_CAR_PINGED; t[T_D6] = -1; gone = 1;
        }
        if (gone) return 0;
    }
    /* Driver 2's stationary mission car stays parked: Driver 1's / C129's traffic code must not take the record over
     * (state 1 = parked, no road); a record that left for another car (id / model changed) is gone */
    if (k >= 1 && k <= U2_NTRAFFIC && u2_rec_live(k) && psx_mod_read_byte(U2_REC(k - 1) + 1u) != 1u
        && !(u2_is_limo(k) && psx_mod_read_byte(U2_REC(k - 1) + 1u) == (uint8_t)C129_STATE)   /* #87: the limo drives */
        && !(u2_is_lead(k) && psx_mod_read_byte(U2_REC(k - 1) + 1u) == (uint8_t)C129_STATE)   /* #90: the lead drives */
        && !u2_c388_awake(k)                                                                     /* C388 (#126): a woken mission cop */
        && !c386_owns(k)) {                                                                      /* C386 (#125): a real car driven by u2_c386.c */
        psx_mod_write_byte(U2_REC(k - 1) + 1u, 1u);
        psx_mod_write_word(U2_REC(k - 1) + 0x28u, 0xFFFFFFFFu);
    }
    /* #120 C356 (CHI_U2_KEEPCAR, runtime, default OFF until tested): Driver 2 pings a mission car out only beyond 24000 of the
     * world centre (civ_ai.c CheckPingOut / PingOutCar: cp->inform tells the target). Driver 1's spawner, when its pool is full
     * (cops joining a pursuit), drops the FARTHEST record (FUN_80017AA0: 3D distance FUN_800612FC of the probe +0xC8/+0xCC/+0xD0
     * to car 0's probe, int32 squares) and hands it to the new car in the same call (FUN_80017C50 + spawn): the undo above
     * never sees a state-0 frame -> M26's stopped ambulance became a cop car (U2 f225 'car 5 spawned as police', 2 of 3 runs;
     * the steal target gone). A parked mission record within D2's range gets car 0's probe as its own (distance 0: never the
     * farthest, never 'far'; state 1 = no AI look-ahead reads it; #90 does the same for a parked FakeMotion lead); beyond it
     * its own position (Driver 1's distance rule then pings it, as D2). The chase car: u2_keepcar_chase (u2_chase_write). */
    if (u2_keepcar_on() && k >= 1 && k <= U2_NTRAFFIC && u2_rec_live(k) && psx_mod_read_byte(U2_REC(k - 1) + 1u) == 1u
        && !u2_is_lead(k) && !(k == s_u2.cs_slot && (s_u2.cs_state == 1 || s_u2.cs_state == 2))
        && !u2_c388_slotted(k)) {                       /* C388 (#126): a mission cop's slot reads its own probe (FUN_80064FE0) */
        int32_t cx = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u), cz = (int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u);
        int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
        int64_t dx = (int64_t)cx - px, dz = (int64_t)cz - pz, r = 24000LL * 132 / 100;
        if (dx * dx + dz * dz <= r * r) for (uint32_t o = 0xC8u; o <= 0xD0u; o += 8u) psx_mod_write_word(U2_CAR(k) + o, psx_mod_read_word(U2_CAR0 + o));   /* x, z (+0xCC map height kept) */
        else { psx_mod_write_word(U2_CAR(k) + 0xC8u, (uint32_t)cx); psx_mod_write_word(U2_CAR(k) + 0xD0u, (uint32_t)cz); }
    }
    if (k == 0) c = U2_CAR0;
    else if (u2_rec_live(k)) c = U2_CAR(k);
    else if (k == 24 && c561r_own24()) c = U2_CAR(24);       /* C561 r2 (#198, CHI_C561R): the picked car parked as the own car */
    else return 0;
    *x = u2_to_d2((int32_t)psx_mod_read_word(c + 0x18u), 0); *z = u2_to_d2((int32_t)psx_mod_read_word(c + 0x20u), 1);
    uint32_t mx = psx_mod_read_half(U2_MAXDMG);
    int32_t d = (int32_t)psx_mod_read_half(c + 0x17Cu);
    *dmg = mx ? (int32_t)((int64_t)d * s_u2.max_damage / (int64_t)mx) : 0;   /* Driver 1 damage scaled to the mission's maximum */
    return 1;
}
/* #79: event.c TriggerEvent, the Chicago lifting-bridge cases (2 / 3 / 4; GameLevel 0): stage 0 = the 10 leaves of
 * firstMissionEvent (event 2.., bridges 2..6 = leaves 2..11) get flag 0x100 and timer 1000 (2 / 3: raised and held) or 2600
 * (4: down and held); event 2 keeps firstMissionEvent[8] / [9] (leaves 10 / 11) down; a later stage ("raise bridges") sets
 * those two to timer 0 (they rise and hold). The other events (trains, doors, ...) are not ported. stage[i]++ for i < 10.
 * C235 asks u2_bridge_timer for the held leaves (the state lives in U2State: rewind / replays restore it). */
/* CHI_U2_BRIDGES=1 (runtime, default OFF since #79's last test: with D2's holds M7's verified bot route runs into the raised
 * bridge 5 / gets out of time; on again once the bot handles M7's bridges) */
static int u2_bridges_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_BRIDGES"); v = e && *e == '1'; } return v; }
/* #87: CHI_U2_TRAIN (runtime, inside CHI_U2; =0 off): event.c TriggerEvent(0 / 1) in Chicago = the mission El train
 * (C240 c240_mission_train) + the event target's lose check (core: Long2DDistance(train, player) > 30000) */
static int u2_train_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_TRAIN"); v = !(e && *e == '0'); } return v; }
static int u2e2_trigger(int i);             /* #89 (u2_events2.c): Havana / Las Vegas / Rio events */
static void u2_trigger_event(int i) {
    if (u2e2_trigger(i)) return;
    if ((i == 0 || i == 1) && u2_train_on() && s_u2_run && s_u2.magic == U2_MAGIC && u2_hdr(&s_u2)[H_CITY] == 0) {
        if (!s_u2.train_id) {
            s_u2.train_id = i + 1; s_u2.train_f = (int32_t)psx_mod_read_word(U2_FRAME);
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d TriggerEvent %d: the mission El train (game frame %d)\n",
                                  (int)s_u2.frame, i, (int)s_u2.train_f);
        } else if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d TriggerEvent %d again: leave-the-station stage not ported\n", (int)s_u2.frame, i);
        if (i < 10) s_u2.ev_stage[i]++;
        return;
    }
    if (!u2_bridges_on()) return;
    if (!s_u2_run || s_u2.magic != U2_MAGIC || u2_hdr(&s_u2)[H_CITY] != 0 || i < 0 || i >= 10) return;
    int32_t fc = (int32_t)psx_mod_read_word(U2_FRAME);
    if (i >= 2 && i <= 4) {
        if (s_u2.ev_stage[i] == 0) {
            for (int l = 2; l < 12; l++) { s_u2.ev_bt[l] = (i == 4 ? 2600 : 1000) + 1; s_u2.ev_bf[l] = fc; }
            if (i == 2) { s_u2.ev_bt[11] = 2600 + 1; s_u2.ev_bt[10] = 2600 + 1; }
        } else {
            s_u2.ev_bt[10] = 0 + 1; s_u2.ev_bf[10] = fc; s_u2.ev_bt[11] = 0 + 1; s_u2.ev_bf[11] = fc;
        }
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d TriggerEvent %d stage %d: Chicago bridges %s\n", (int)s_u2.frame, i,
                              (int)s_u2.ev_stage[i], s_u2.ev_stage[i] ? "10 / 11 raised" : i == 4 ? "held down" : "held up");
    }
    s_u2.ev_stage[i]++;
}
/* C240 (c240_events.c): the mission train trigger of the running mission (id 1 / 2 = TriggerEvent 0 / 1, game frame) */
static int u2_train_trigger(int* id, int32_t* frame, int32_t* adv) {
    if (!u2_on() || !s_u2_run || !s_u2_guest) return 0;
    u2_state_load();
    if (s_u2.magic != U2_MAGIC || !s_u2.train_id) return 0;
    *id = s_u2.train_id; *frame = s_u2.train_f; *adv = s_u2.train_adv;
    return 1;
}
/* core U2Env.event_pos: TriggerEvent's returned position = the mission train's engine (C240's state, D2 units) */
static int u2e2_event_pos(int id, int32_t* x, int32_t* z);   /* #89 */
static int u2_event_pos(void* u, int id, int32_t* x, int32_t* z) {
    (void)u;
    if (s_u2.magic == U2_MAGIC && u2_hdr(&s_u2)[H_CITY] != 0) return u2e2_event_pos(id, x, z);
    if ((id != 0 && id != 1) || s_u2.train_id != id + 1 || s240_mt_id != id + 1 || s240_nev <= 0 || s240_cam < 0) return 0;
    *x = s240_ev[0].x; *z = s240_ev[0].z;
    return 1;
}
/* C235 (driver_chicago.c c235_frame): the timer of leaf l at game frame fc while a mission holds it (1), else 0 */
static int u2_bridge_timer_of(const U2State* st, int l, int32_t fc, int32_t* t) {
    if (st->magic != U2_MAGIC || l < 0 || l >= 16 || st->ev_bt[l] <= 0) return 0;
    int32_t t0 = st->ev_bt[l] - 1, k = fc - st->ev_bf[l] - 1;   /* StepEvents runs before HandleMission: from the next frame */
    if (k < 0) k = 0;
    *t = t0 > 1000 ? t0 : (t0 + k > 1001 ? 1001 : t0 + k);
    return 1;
}
int u2_bridge_timer(int l, int32_t fc, int32_t* t) {      /* C235 calls it before the mission frame: the stored state */
    if (!u2_on() || !s_u2_run || !s_u2_guest) return 0;
    u2_state_load();
    return u2_bridge_timer_of(&s_u2, l, fc, t);
}
#include "u2_trucks.c"   /* #87: event.c MultiCarEvent (M7's LORRY trucks; CHI_U2_BRIDGES=1, CHI_U2_TRUCKS=0 = off) */
#include "u2_vans.c"     /* #98 C316: M7's vans drive a bit then stop (civ_ai.c CreateCivCarWotDrivesABitThenStops; CHI_U2_VANS) */
#include "u2_events2.c"  /* #89: Havana / Las Vegas / Rio mission events (doors, ferry / boat, detonators, helicopter; CHI_U2_EVENTS2) */
#include "u2_c789.c"     /* C789 (#307): gStopCops + ferry 1's deck / ramps sail with the mission ferry (CHI_C789, default OFF) */
#include "u2_music.c"    /* #102 C319: Driver 2's mission music (song by mission, chase start / pursuit / lost; CHI_C319) */
#include "u2_c388.c"     /* C388 (#126): mission cop targets wake into Driver 1's pursuit (PassiveCopTasks; CHI_C388, default OFF) */
/* #87: a skipped in-game cutscene's state (CHI_U2_CUTCARS, runtime, default ON inside CHI_U2; =0 off). Our PlayCutscene is a
 * no-op; Driver 2 (REDRIVER2 cutscene.c) plays the streams with the mission paused (mission.c HandleMission returns while
 * gInGameCutsceneActive) and leaves behind (offline audit: devtools/u2/cutaudit.py, every mission):
 *  - TriggerInGameCutsceneSystem: REPLAY_SAVE_HEADER.CutsceneEvent != 0 -> TriggerEvent(CutsceneEvent) at its start (M3:
 *    event 1 = the mission train, which then runs for the whole cutscene; Havana M16: event 1 - Chicago only here);
 *  - ReleaseInGameCutscene: the stream with STREAM_SOURCE.flags & 4 becomes the player where it ended (M3 18.8k, M5 4.7k,
 *    M27 34.8k from the header start; mid-mission cutscenes of M21 / M25 / M33 move the player 110-380k: not ported);
 *    every other stream: DestroyPlayer(i, 1) = flags & 2 -> SetNullPlayerDontKill (the car STAYS where it ended), else
 *    pinged out. Kept cars: M6 (Tanner's own car + one), M19 (5), M27 (6 cop cars), M33 (2 + a ped), M38 (2).
 * Ported: the CutsceneEvent (u2_trigger_event; the train is advanced by the cutscene's length), the kept cars (simulated to
 * their stream end with u2_carsim, created as parked cars in unused target slots = protected like mission cars; skipped
 * where a mission car target already stands within 800), the start-cutscene player relocation for car streams (u2_start:
 * the level starts at the stream's end, D2 direction; at rest - D2 keeps its speed). Peds are not ported. */
static int u2_chase_assets(int mission);
static int u2_create_car(void* u, const int32_t* t, int32_t* ox, int32_t* oz);
static uint8_t* s_u2w_cut; static long s_u2w_cutn;          /* (defined with the chase assets below) */
static uint8_t* s_u2w_lcf; static long s_u2w_lcfn;
static int u2_cutcars_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CUTCARS"); v = !(e && *e == '0'); } return v; }   /* default ON since #87 round 3 (runner u2_cutcars), =0 off */
static void u2_side_world(U2SimWorld* w, int rain, int city, int32_t fc);
/* the start-cutscene player relocation + the CutsceneEvent's head start + the mid-mission cutscenes' player move
 * (CHI_U2_CUTSTART, default ON inside CHI_U2 since #87 round 4, =0 off): M3 / M5 / M27 start = the offline sim exactly
 * (M5's 5.4k was the stale d2sf surface pointer, fixed in u2_chase_assets), 37-mission sweep without a crash, runner
 * u2_midcut M21 / M25 at the stream end */
static int u2_cutstart_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CUTSTART"); v = !(e && *e == '0'); } return v; }
static int s_u2_cut_phase;   /* #99 C317: 0 = a skipped cutscene (#87), 1 = a played one's start (event, ping-out), 2 = its end (ping-out, kept cars) */
/* CUT sub `sub` of the mission's CUT file: header (stream count, CutsceneEvent) and the longest stream */
static const uint8_t* u2_cut_sub(int sub, int* nst, int* event, int* maxlen) {
    if (!s_u2w_cut || sub < 0 || sub > 14) return NULL;
    uint32_t off = (uint32_t)(uint16_t)u2w_le16(s_u2w_cut + 4 + 4 * sub) * 4u, size = (uint16_t)u2w_le16(s_u2w_cut + 6 + 4 * sub);
    if (off == 0xFFFFu * 4u || !size || off + 284u > (uint32_t)s_u2w_cutn) return NULL;
    const uint8_t* b = s_u2w_cut + off;
    *nst = b[7]; *event = b[10];                              /* NumReplayStreams, CutsceneEvent */
    int mx = 0; uint32_t p = 284u;
    for (int k = 0; k < *nst && off + p + 56u <= (uint32_t)s_u2w_cutn; k++) {
        int32_t sz = u2w_le32(b + p + 48), len = u2w_le32(b + p + 52);
        if (len > mx) mx = len;
        p += 56u + (((uint32_t)sz + 3u) & ~3u);
    }
    *maxlen = mx;
    return b;
}
/* a car stream simulated to the cutscene's end (cutscene.c: ReleaseInGameCutscene at CutsceneFrameCnt == CutsceneLength =
 * the longest stream's length; a shorter stream's car gets Get's handbrake pad after its records) - u2_carsim = Driver 2's
 * physics, its own smash list */
static int32_t s_u2_end_y;                                   /* the last u2_stream_end's car y (D2) */
static int u2_stream_end(const uint8_t* b, uint32_t p, int rain, int city, int32_t fc, int32_t steps, int32_t* ex, int32_t* ez, int32_t* edir) {
    int model = b[p + 1];
    int32_t rot = (uint16_t)u2w_le16(b + p + 6), x = u2w_le32(b + p + 8), y = u2w_le32(b + p + 12), z = u2w_le32(b + p + 16);
    int32_t sz = u2w_le32(b + p + 48), len = u2w_le32(b + p + 52);
    if (!s_u2w_lcf || 4 * model + 4 > s_u2w_lcfn || sz <= 0) return 0;
    int32_t co = u2w_le32(s_u2w_lcf + 4 * model);
    if (co <= 0 || co + (long)sizeof(U2Cos) > s_u2w_lcfn) return 0;
    U2Cos cos; memcpy(&cos, s_u2w_lcf + co, sizeof cos);
    U2SimWorld w; u2_side_world(&w, rain, city, fc);
    w.cutscene = s_u2_cut_phase != 0;                        /* #99 C317: a played cutscene's sim = gInGameCutsceneActive (u2_cutplay.c) */
    static U2SimCar car;
    u2sim_init(&car, &cos, model, x, y, z, rot, &w);
    U2Stream st = { b + p + 56, sz / 3, len };
    (void)len;
    for (int32_t f = 0; f < steps && f < 6000; f++) u2sim_step(&car, &st, &w);
    *ex = car.where.t[0]; *ez = car.where.t[2]; *edir = car.direction & 4095; s_u2_end_y = car.where.t[1];
    return 1;
}
/* #87 round 4: the player's car set down at (D2 x, z, direction) where a mid-mission cutscene leaves it, at rest. Inside
 * the mission frame (GlobalTimeStep entry): deterministic */
static void u2_place_player_car(int32_t x2, int32_t y2, int32_t z2, int32_t dir) {
    (void)y2;
    const uint32_t B = U2_CAR0;
    int32_t x = u2_to_d1(x2, 0), z = u2_to_d1(z2, 1);
    /* height as u2_create_car (the car's ground relation moved to the new spot); u2_place = position + <<4 copies + map
     * position (+0xC8) + matrix / quaternion / heading, linear + angular velocity and the drive words 0 */
    int32_t y = (int32_t)psx_mod_read_word(B + 0x1Cu), my = (int32_t)psx_mod_read_word(B + 0xCCu), g0, gt;
    if (chi_c204_d2_height((int32_t)psx_mod_read_word(B + 0x18u), y, (int32_t)psx_mod_read_word(B + 0x20u), &g0)
        && chi_c204_d2_height(x, y, z, &gt)) { y += gt - g0; my += gt - g0; }
    u2_place(0, x, y, z, my, dir);
}
/* PingOutAllCivCarsAndCopCars (civ_ai.c; TriggerInGameCutscene / ReleaseInGameCutscene call it, then InitCivCars): every
 * CONTROL_TYPE_CIV_AI car leaves when an in-game cutscene starts and ends - the player's car set down at the stream end
 * must not land in a parked car (M25: a Driver 1 parked car 729 away flung it 3.6k). Driver 1's cops keep their pursuit
 * state. #87 round 5: the mission's stationary cars (CreateStationaryCivCar, car targets of type 1) and the limo (type 2)
 * are CIV_AI cars too: they go as well (PingOutCar: target flag TARGET_FLAG_CAR_PINGED_IN toggled, slot gone -> the
 * script re-requests a car it still needs; M25 makes T8-T10 anew on the T4-T6 spots after its cutscene, and our kept T4
 * under the new T8 pushed the player 0.4-0.8k). Lead / chase cars (type 3) and the player's own car stay. The record
 * goes back to the pool as u2_pool_alloc's ping-out */
static int u2_ping_out_civs(void) {
    int n_out = 0;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        uint32_t r = U2_REC(k - 1);
        uint8_t st = psx_mod_read_byte(r + 1u), m = psx_mod_read_byte(r + 0x10u) & 7u;
        if (!u2_rec_live(k) || st < 1 || st > 10) continue;
        int skip = 0, tgt = 0;
        for (int i = 0; i < U2_MAX_TARGETS; i++) {
            int32_t* q = u2_tgt(&s_u2, i);
            if (q[T_TYPE] != TGT_CAR || q[T_D6] != k) continue;
            if (q[T_D9] == 1 || q[T_D9] == 2) { q[T_FLAGS] &= ~TF_CAR_PINGED; q[T_D6] = -1; tgt = 1; }   /* PingOutCar: inform */
            else skip = 1;
        }
        if (skip) continue;
        /* (a mission car goes whatever its model - M25's T5 / T6 are police models; other cops stay Driver 1's) */
        if (!tgt && (m < 2 || m > 5 || psx_mod_read_byte(r + 5u))) continue;
        uint32_t n = psx_mod_read_word(U2_POOL_USED);
        if (n == 0u) break;
        chi_d1_free_cop_slot(k - 1);                    /* C417 (#142): a mission cop (C388 ISCOP 'inform' target) frees its slot */
        psx_mod_write_byte(r + 1u, 0); psx_mod_write_byte(r + 8u, 0);   /* C204 d1_despawn */
        psx_mod_write_word(U2_POOL_USED, n - 1u);
        psx_mod_write_byte(U2_POOL_STACK + n - 1u, (uint8_t)(k - 1));
        n_out++;
    }
    return n_out;
}
static void u2_trigger_event(int i);
static void u2_cutscene_cars(int sub) {
    if ((!u2_cutcars_on() && !s_u2_cut_phase) || !s_u2_run || s_u2.magic != U2_MAGIC || s_u2.over || sub < 0 || sub > 14) return;
    if (!u2_chase_assets(s_u2.mission)) return;
    int nst = 0, event = 0, maxlen = 0;
    const uint8_t* b = u2_cut_sub(sub, &nst, &event, &maxlen);
    if (!b) return;
    if (event && s_u2_cut_phase != 2) {                      /* TriggerInGameCutsceneSystem: TriggerEvent(CutsceneEvent) */
        s_u2.train_adv = u2_cutstart_on() && !s_u2_cut_phase ? maxlen : 0;   /* (#99: a played cutscene runs it in real time) */     /* (it runs during the cutscene: the train ahead by its length,
                                                                * with the player moved to the cutscene's end) */
        u2_trigger_event(event);
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d cutscene %d: CutsceneEvent %d (cutscene %d frames)\n", (int)s_u2.frame, sub, event, maxlen);
    }
    int rain = u2_hdr(&s_u2)[H_WEATHER] == 1;
    /* a mid-mission cutscene: ReleaseInGameCutscene pings every civilian out BEFORE its streams' cars stay / the player is
     * set down (intro cutscenes: as rounds 3 / 4, nothing to clear yet) */
    int np = (s_u2_cut_phase || (s_u2.frame > 3 && u2_cutstart_on())) ? u2_ping_out_civs() : -1;   /* #99: played = at its start and end */
    if (np >= 0 && u2_log()) fprintf(stdout, "driver.chicago: U2 f%d cutscene %d: %d civilians pinged out (PingOutAllCivCarsAndCopCars)\n", (int)s_u2.frame, sub, np);
    uint32_t p = 284u;
    for (int k = 0; k < nst && (uint32_t)(b - s_u2w_cut) + p + 56u <= (uint32_t)s_u2w_cutn; k++) {
        int type = b[p], model = b[p + 1], pal = b[p + 2];
        int flags = (uint16_t)u2w_le16(b + p + 4);
        int32_t sz = u2w_le32(b + p + 48);
        int32_t x, z, dir;
        if (s_u2_cut_phase != 1 && type == 1 && (flags & 2) && !(flags & 4) && u2_stream_end(b, p, rain, u2_hdr(&s_u2)[H_CITY], s_u2_cut_phase == 2 ? s_u2.kp_fc0 : (int32_t)psx_mod_read_word(U2_FRAME), maxlen, &x, &z, &dir)) {
            int dup = 0, slot = -1;
            for (int i = 0; i < U2_MAX_TARGETS; i++) {
                int32_t* t = u2_tgt(&s_u2, i);
                if (t[T_TYPE] == TGT_CAR && t[T_D6] != -1   /* (#87 r5: a target car pinged out above is no duplicate) */
                    && (int64_t)(t[T_X] - x) * (t[T_X] - x) + (int64_t)(t[T_Z] - z) * (t[T_Z] - z) < 800LL * 800LL) dup = 1;
                if (t[T_TYPE] == 0 && i >= 1 && slot < 0) slot = i;
            }
            if (!dup && slot >= 0) {
                int32_t* t = u2_tgt(&s_u2, slot);
                for (int q = 0; q < 16; q++) t[q] = 0;
                t[T_TYPE] = TGT_CAR; t[T_X] = x; t[T_Z] = z; t[T_D5] = dir; t[T_D7] = model; t[T_D8] = pal; t[T_D9] = 1;
                int32_t cx, cz;
                int car = u2_create_car(NULL, t, &cx, &cz);
                if (car >= 0) { t[T_X] = cx; t[T_Z] = cz; t[T_D6] = car; t[T_FLAGS] |= TF_CAR_PINGED; }
                else t[T_TYPE] = 0;
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d cutscene %d stream %d (flags %#x): kept car model %d at D2 (%d, %d) dir %d -> target %d car %d\n",
                                      (int)s_u2.frame, sub, k, flags, model, (int)x, (int)z, (int)dir, slot, car);
            } else if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d cutscene %d stream %d: kept car %s\n", (int)s_u2.frame, sub, k,
                                         dup ? "= a mission car (skipped)" : "(no free target slot)");
        }
        /* a mid-mission cutscene (TriggerInGameCutscene with CameraCnt >= 3: gCutsceneAtEnd = the player's own car model /
         * damage in the & 4 stream, InitPlayer at its start; ReleaseInGameCutscene: MainPlayer at the stream's end): the
         * player's car is set down where the cutscene leaves it (M21 / M25 / M33). On foot: not ported (logged) */
        if (!s_u2_cut_phase && type == 1 && (flags & 4) && s_u2.frame > 3 && u2_cutstart_on()) {   /* (#99: a played one drove it there) */
            if (chi_c204_u2_foot()) {
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d cutscene %d: the player is on foot - not moved (D2 puts him in the stream car)\n", (int)s_u2.frame, sub);
            } else if (u2_stream_end(b, p, rain, u2_hdr(&s_u2)[H_CITY], (int32_t)psx_mod_read_word(U2_FRAME), maxlen, &x, &z, &dir)) {
                u2_place_player_car(x, s_u2_end_y, z, dir);
                if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d cutscene %d: player car set where the cutscene leaves it, D2 (%d, %d) dir %d\n",
                                      (int)s_u2.frame, sub, (int)x, (int)z, (int)dir);
            }
        }
        p += 56u + (((uint32_t)sz + 3u) & ~3u);
    }
}
/* the level start of a mission whose script opens with PlayCutscene(n): Driver 2's player = the stream with flags & 4 at
 * its end (car streams only), computed once per mission (u2_start) */
static int u2_cutplay_on(void);
static int u2_cut_player_start(int n, const int32_t* h, int32_t* x, int32_t* z, int32_t* rot) {
    static int cached_n = -1, cached_ok; static int32_t cx, cz, cr;
    if ((!u2_cutcars_on() || !u2_cutstart_on()) && !u2_cutplay_on()) return 0;
    if (cached_n == n) { if (cached_ok) { *x = cx; *z = cz; *rot = cr; } return cached_ok; }
    /* only inside the mission's own city level (never from the menus, where an older city's world is loaded) */
    if (psx_mod_read_word(0x800967C8u) != 0u || s_assets_city != h[H_CITY] || s_u2_blk_state != 1) return 0;
    if (!u2_chase_assets(n)) return 0;                        /* (not cached: retried once the world is there) */
    cached_n = n; cached_ok = 0;
    uint32_t hdr = (uint32_t)le32(s_u2_blk + 4 * n), off = hdr & 0x7FFFFu;
    const uint8_t* d = s_u2_blk + off;
    uint32_t so = (uint32_t)h[H_SIZE] + 16u * 64u;
    if (off + so + 8u > (uint32_t)s_u2_blk_n || (uint32_t)le32(d + so + 4) != 0x1000051u) return 0;   /* push n, PlayCutscene */
    int sub = le32(d + so);
    if (!u2_chase_assets(n)) return 0;
    int nst = 0, event = 0, maxlen = 0;
    const uint8_t* b = u2_cut_sub(sub, &nst, &event, &maxlen);
    if (!b) return 0;
    uint32_t p = 284u;
    for (int k = 0; k < nst; k++) {
        int type = b[p], flags = (uint16_t)u2w_le16(b + p + 4);
        int32_t sz = u2w_le32(b + p + 48), ex, ez, ed;
        if ((flags & 4) && type == 1 && u2_cutplay_on()) {   /* #99 C317: a played intro starts where its player stream starts */
            cx = u2_to_d1(u2w_le32(b + p + 8), 0); cz = u2_to_d1(u2w_le32(b + p + 16), 1); cr = (uint16_t)u2w_le16(b + p + 6) & 4095;
            cached_ok = 1; *x = cx; *z = cz; *rot = cr;
            fprintf(stdout, "driver.chicago: U2 M%d starts where its intro cutscene %d's player stream starts (played): D2 (%d, %d) dir %d\n",
                    n, sub, (int)u2w_le32(b + p + 8), (int)u2w_le32(b + p + 16), (int)cr);
            break;
        }
        if ((flags & 4) && type == 1 && u2_stream_end(b, p, h[H_WEATHER] == 1, h[H_CITY], 0, maxlen, &ex, &ez, &ed)) {
            int64_t dx = ex - h[H_STARTX], dz = ez - h[H_STARTZ];
            if (dx * dx + dz * dz > 500LL * 500LL) {
                cx = u2_to_d1(ex, 0); cz = u2_to_d1(ez, 1); cr = ed; cached_ok = 1;
                fprintf(stdout, "driver.chicago: U2 M%d starts where its intro cutscene %d leaves the player: D2 (%d, %d) dir %d (header (%d, %d))\n",
                        n, sub, (int)ex, (int)ez, (int)ed, (int)h[H_STARTX], (int)h[H_STARTZ]);
                *x = cx; *z = cz; *rot = cr;
            }
            break;
        }
        p += 56u + (((uint32_t)sz + 3u) & ~3u);
    }
    return cached_ok;
}
#define U2_FELONY 0x80097708u   /* Driver 1's felony word (c204_plugin.c FELONY; 0..4096 as Driver 2's) */
/* U2-B (C268 finish): mission.c MRProcessTarget case 0 -> SetCarToBeStolen sets the rammed chase car's totalDamage to
 * MaxPlayerDamage x 3 / 4 (M11 / M13 / M26); without it the Driver 1 damage the rams put on the car (D2 counts hits, not
 * damage, for the chase) fails the steal check ('Your vehicle's wrecked') in the same frame. Written as Driver 1 damage
 * (car +0x17C scaled by the mission's maximum, u2_car_info's rule). CHI_U2_STEALDMG (default ON since the U2-B / U2-C runs, =0 off). */
static int u2b_stealdmg_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_STEALDMG"); v = !(e && *e == '0'); } return v; }   /* default ON inside CHI_U2 since U2-B's M11 / M13 / M26 runs; =0 off */
static void u2b_car_damage(int k, int32_t d2) {
    if (!u2b_stealdmg_on() || s_u2.max_damage <= 0) return;
    uint32_t c = k == 0 ? U2_CAR0 : u2_rec_live(k) ? U2_CAR(k) : 0u, mx = psx_mod_read_half(U2_MAXDMG);
    if (!c || !mx) return;
    int32_t d1 = (int32_t)((int64_t)d2 * mx / s_u2.max_damage);
    psx_mod_write_half(c + 0x17Cu, (uint16_t)d1);
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d car %d totalDamage set to %d (D2) = %d (D1)\n", (int)s_u2.frame, k, (int)d2, (int)d1);
}
static int u2kp_trigger(int sub);                         /* #99 C317 (u2_cutplay.c) */
static void u2kp_post(void);
static void u2kp_reset(void);
static void u2kp_draw(void);
static void u2kp_xa_stop(const char* why);
static void u2kp_xa_vblank(void);
static int u2_cutplay_on(void);
static void c396_say(int phrase);                         /* C396 (#125, u2_c396.c): Driver 2's MissionSay */
static void c619_confused(int k, int ti);                 /* C619 (#198): mission.c SetConfusedCar for the lead car */
static void u2_note(void* u, int what, int a, int b) {
    (void)u;
    if (what == U2_NOTE_SAY) { c396_say(a); return; }
    if (what == U2_NOTE_CONFUSED) { c619_confused(a, b); return; }   /* C619 (#198; inert unless CHI_C619) */
    /* #77: mission.c SetPlayerFelony -> player felony (Driver 1's one felony word, same 0..4096 scale); deterministic (the
     * core's frame = game frames + pad), so replays re-run it */
    if (what == U2_NOTE_FELONY) psx_mod_write_word(U2_FELONY, (uint32_t)(a < 0 ? 0 : a > 4096 ? 4096 : a));
    if (what == U2_NOTE_EVENT) u2_trigger_event(a);   /* #79: MRCommand TriggerEvent; #87: + an event target's first ProcessTarget */
    if (what == U2_NOTE_MULTICAR) u2_multicar(a);               /* #87: MRCommand MultiCarEvent */
    if (what == U2_NOTE_CUTSCENE && !u2kp_trigger(a)) u2_cutscene_cars(a);   /* #87: the skipped cutscene's standing cars; #99 C317: played (CHI_U2_CUTPLAY) */
    if (what == U2_NOTE_BERM) u2_bomb_berm(a);                  /* #90: BombThePlayerToHellAndBack(gCarWithABerm) */
    if (what == U2_NOTE_CARDAMAGE) u2b_car_damage(a, b);        /* U2-B: a released chase car's totalDamage (CHI_U2_STEALDMG) */
    static const char* nm[] = { "", "cutscene (not in U1)", "event", "felony", "doors locked", "camera event", "multi-car event",
                                "unsupported", "cops", "target done", "complete", "failed", "award cheat", "rain" };
    if (what == U2_NOTE_UNSUPPORTED && b == 5) u2_van_start(a);   /* #98 C316: Caine's Compound vans */
    if (what == U2_NOTE_UNSUPPORTED && b == 9) c789_stopcops_set(a);   /* C789 (#307): gStopCops zone (CHI_C789) */
    if (what == U2_NOTE_UNSUPPORTED) { static int seen[16]; if (a >= 0 && a < 16 && seen[a] == b) return; if (a >= 0 && a < 16) seen[a] = b; }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d %s %d %d\n", (int)s_u2.frame, what > 0 && what <= 13 ? nm[what] : "?", a, b);
}
/* C129 (driver_chicago.c): record r holds a car of the running mission's targets (it is not Driver 2 traffic) */
static int c528_rec_reserved(int r);          /* C528 (#183, chicago/c528/c528_secret.c): the Take a Ride secret car's record */
static int u2_rec_reserved(int r) {
    if (c528_rec_reserved(r)) return 1;
    if (!s_u2_run || s_u2.magic != U2_MAGIC) return 0;
    for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* t = u2_tgt(&s_u2, i); if (t[T_TYPE] == TGT_CAR && t[T_D6] == r + 1) return 1; }
    if (s_u2.kp_state == 2) for (int k = 0; k < 8; k++) if (s_u2.kp_car[k] == r + 1) return 1;   /* #99 C317: a played cutscene's stream car */
    return 0;
}
/* C204: the player got into car slot k / left the taken car into slot k (the target follows its car) */
void u2_c204_took(int k) {
    if (!s_u2_run || !s_u2_guest) return;
    u2_state_load();
    if (u2_is_limo(k)) c129_limo_taken();                     /* players.c: makeLimoPullOver = 0 in the limo */
    for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* t = u2_tgt(&s_u2, i); if (t[T_TYPE] == TGT_CAR && t[T_D6] == k) t[T_D6] = 0; }
    if (s_u2.bm_berm == k + 1) s_u2.bm_berm = 1;               /* #90: gCarWithABerm = the same car (now the player's) */
    u2_state_store();
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 player got into car %d\n", k);
}
void u2_c204_left(int k) {
    if (!s_u2_run || !s_u2_guest) return;
    u2_state_load();
    for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* t = u2_tgt(&s_u2, i); if (t[T_TYPE] == TGT_CAR && t[T_D6] == 0) t[T_D6] = k; }
    if (s_u2.bm_berm == 1) s_u2.bm_berm = k + 1;               /* #90: the bomb car left parked in slot k */
    u2_state_store();
}

/* ---- level start / frame ------------------------------------------------------------------------------------------ */
/* #76 CHI_U2_TIMESCALE (runtime, default 1.0 = Driver 2's timers until the user answers Q112): every mission timer, the
 * header's and every one the script sets or adds, runs this factor longer (the x1.32 world). Read once here (host), handed
 * to the core as an integer unit (timer counts per script second, 3000 x factor); the core stays integer-only (M8). */
static int32_t u2_tunit(void) {
    static int32_t u = 0;
    if (!u) {
        const char* e = getenv("CHI_U2_TIMESCALE");
        double f = e && *e ? atof(e) : 1.0;
        if (!(f >= 0.25 && f <= 4.0)) f = 1.0;
        u = (int32_t)(3000.0 * f + 0.5);
        fprintf(stdout, "driver.chicago: U2 timescale %.3f (unit %d)\n", u / 3000.0, (int)u);
    }
    return u;
}
/* mission parse (MISSION_PARSE entry): Take a Ride 0x7C in a D2 city with an armed mission -> the mission runs this level */
/* #77 (review 5): the parse hook fires for every MISSION_PARSE, also for in-game script parses (s0 = the parsed script
 * differs from the mission word; variant_parse filters them the same way): those leave a running mission alone (the
 * reset below restarted / stopped it). The level's own parse: s0 is the mission (C140: the menu routing can rewrite the
 * word while s0 holds the level's script, so s0 decides). */
static void c437_launch(void);                             /* C437 (#145, u2_c437.c) */
static void c561_level_log(uint32_t parsed);               /* C561 r2 (#198, chicago/c562/c562_spawn.c) */
static void c791_level_start(void);                       /* C791 (#310, u2_c791.c) */
static void u2_level_start(uint32_t parsed, uint32_t mission_word) {
    if (parsed != mission_word && s_u2_run) {
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 in-game parse %#x (mission word %#x): mission %d keeps running\n",
                              (unsigned)parsed, (unsigned)mission_word, s_u2_run);
        return;
    }
    mission_word = parsed;
    c561_level_log(parsed);                                   /* C561 r2 (#198): the pick's state at the parse (CHI_C561 log only) */
    {   /* C419 (#142, load audit): the Havana / Rio boat stand-in's relinked cell entry (u2_events2.c) and its object caches
         * belong to the level they were found in: a new level / Quick Replay rebuilds the cell lists, so they are looked up
         * again (no guest write here: the lists are the level's own). CHI_C419 (runtime, default OFF until tested). */
        static int c419 = -1;
        if (c419 < 0) { const char* e = getenv("CHI_C419"); c419 = e && *e == '1'; }
        if (c419) { memset(&s_u2e2_rel, 0, sizeof s_u2e2_rel); memset(s_u2e2_dobj, 0, sizeof s_u2e2_dobj); }
    }
    c789_level_reset();                                       /* C789 (#307): the deck / ramp objects belong to this level (host cache only) */
    u2_story_parse();                                         /* #86 C288: the story's next mission (city / time / car) */
    s2_level_start();                                         /* #114 C351: no end-menu table words left from the last level */
    s_u2_run = 0;
    c129_set_limo(-1, 0, 0, 0);                               /* #87 round 5: InitCivCars (no limo) */
    chi_c204_u2_doors(0);
    u2_cops_restore();                                        /* #78: Driver 1's cop words back (a mission ran before) */
    u2_c540_restore();                                        /* C540 (#185): bank 3's rate words back */
    s_u2_ended_done = 0; s_u2_foot_done = 0; s_u2_last_fc = 0xFFFFFFFFu; s_u2_cars_made = 0;
    c791_level_start();                                       /* C791 (#310): Driver 1's camera words back after M23's ending */
    s_c354_done = 0; s_c354_m = 0;                            /* C354 (#115): the start car again in this level */
    c372_restore();                                           /* C372 (#115): Driver 1's CLUTs back (a quit level's recolour) */
    c371_level_start();                                       /* C371 (#115): the DamageBar words are Driver 1's again */
    if (u2_on() && u2_cutplay_on()) { u2kp_reset(); u2kp_xa_stop("level start"); }   /* #99 C317: no cutscene code word / HUD byte / speech left from a quit level */
    if (s_c315_written) {                                     /* C315 (#98): the level init clears Driver 1's mission block */
        psx_mod_write_word(U2_D1_MAPARR, 0);                  /* (memset); the minimap pointer word is outside it: Driver 1's 0 */
        s_c315_written = 0; s_u2_marker = 0;
    }
    if (!u2_on()) return;
    if (!s_u2_armed && u2_test_mission()) u2_arm(u2_test_mission());
    int32_t h[H_WORDS];
    if (!s_u2_armed || mission_word != 0x7Cu || psx_mod_read_word(CITY_WORD) != 3u || !u2_header(s_u2_armed, h)
        || d2_id_of(s_virtual) != h[H_CITY]) {
        if (s_u2_guest) psx_mod_write_word(s_u2_guest, 0);     /* no mission this level */
        return;
    }
    u2_guest_alloc();
    if (!s_u2_guest || !u2_load(&s_u2, s_u2_blk, (uint32_t)s_u2_blk_n, s_u2_armed, u2_tunit())) return;
    s_u2_run = s_u2_armed;
    c437_launch();                                            /* C437 (#145): glaunch.c GetRandomChase at the launch (CHI_C437) */
    s_u2_shadow_ok = 0;                                       /* #77: the first store compares against the guest itself */
    u2_state_store();
    U2Player p; memset(&p, 0, sizeof p);
    u2_status_write(&p, -1, 0, 0);
    fprintf(stdout, "driver.chicago: U2 mission %d starts (%s)\n", s_u2_run, s_d2c[h[H_CITY]].name);
}
static int c530_on(void);                     /* C530 (#183, chicago/c528/c528_secret.c): Driver 2's Tanner button press */
static void u2_c530_needed(void* u);         /* C530: the core's gTannerActionNeeded = 1 this frame */
int chi_c204_action_state(int32_t* x, int32_t* z);   /* C530 (c204_plugin.c): TannerActionHappening, -1 = not on foot */
static void c613_player(U2Player* p);                    /* C613D2 (#198, u2_c613.c) */
static int s614_cam;                                          /* C614 (#198, u2_c617.c): 1 while the M30 detonation camera holds the pads */
static void u2_player(U2Player* p) {
    memset(p, 0, sizeof *p);
    if (c530_on()) p->tanner_action = chi_c204_action_state(NULL, NULL) == 1 ? 2 : 1;   /* C530: Driver 2's rule */
    int32_t x = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), y = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu), z = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    p->x = u2_to_d2(x, 0); p->z = u2_to_d2(z, 1); p->y = -(int32_t)(((int64_t)y << 16) / s_d2sf_scale);
    p->type = chi_c204_u2_foot() ? 2 : 1;
    p->car = p->type == 1 ? 0 : -1;
    if (p->type == 1) {
        uint32_t mx = psx_mod_read_half(U2_MAXDMG);
        p->damage = mx ? (int32_t)((int64_t)psx_mod_read_half(U2_CAR0 + 0x17Cu) * s_u2.max_damage / (int64_t)mx) : 0;
    }
    p->cops_in_pursuit = (int32_t)psx_mod_read_word(U2_PURSUIT) >= 1;
    /* Driver 1 / C204 / C236 ended the game themselves (wreck, drowning): Driver 2's death message */
    p->wrecked_by_engine = !s_u2_ended_done && (psx_mod_read_word(U2_EXIT) != 0u || psx_mod_read_word(U2_OVERW) != 0u)
                           && s_u2.gameover_delay == -1
                           && s614_cam != 1                   /* C614 (#198 r3): the detonation camera's pad lock is no death */
                           && !(s_u2.c791_on && s_u2.c791_cam);   /* C791 (#310): nor M23's ending camera's */
    c613_player(p);                                           /* C613D2 (#198): Driver 2's wreck rule (CHI_C613D2) */
    p->freeze_timer = chi_c631_frozen();                      /* C631 (#204): FREEZE TIMER cheat (CHI_C631 + the menu bit) */
}
/* #78 (C268 U2): Driver 2's mission cop settings. Driver 1's pursuit driver (0x80065BD0..0x80066000) is Driver 2's cop_ai.c
 * CopControl1: max thrust ((diff + 8) << 10 [+ (diff + 4) << 10]) x (0x80097700 + felony x [0x800C4C7C] >> 12) >> 12, desired
 * speed x (0x80097740 + felony x [0x800C4C80] >> 12) -> 0x80097700 = gCopMaxPowerScale, 0x80097740 = gCopDesiredSpeedScale,
 * [0x800C4C7C] / [0x800C4C80] = gCopData.autoMaxPowerScaleLimit / autoDesiredSpeedScaleLimit, 0x80096870 = gCopDifficultyLevel
 * (both games default 1). Driver 2 (mission.c LoadMission + MRCommand SetVariable: copSpeed / copPower; cop_ai.c InitCops:
 * the auto limits 0 outside Survival); Driver 1's Take a Ride: 4096 / 4096 and auto limits 819 (measured, #78) -> with the
 * felony a mission sets (M5 2000, M9 1500, wrecks / hits add) Driver 1's cops got up to +20 % power and speed over Driver 2's.
 * Applied every mission frame (the script changes speed / power: M9 3569 / 3561), Driver 1's words put back when the
 * mission stops (level start / menus). CHI_U2_D2COPS=0 = Driver 1's cop words in D2 missions. */
#define U2_COP_POWER 0x80097700u
#define U2_COP_SPEED 0x80097740u
#define U2_COP_AUTOP 0x800C4C7Cu
#define U2_COP_AUTOS 0x800C4C80u
static int u2_d2cops_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_D2COPS"); v = !(e && *e == '0'); } return v; }
static uint32_t s_u2_cops_saved[4];
static int s_u2_cops_have;
/* C537 / C541 (Infrastructure #184, 20.11., user probe 55: M7 'the chasing van behaves like a low-felony cop -> high AI level /
 * speed like high felony'; M9 'Leaving Chicago' and similar: 'traffic chasers must chase aggressively regardless of the felony').
 * Driver 2 (REDRIVER2): cop_ai.c CopControl1 rams the player ('batter') only while gBatterPlayer is set or the felony is above
 * gCopData.autoBatterPlayerTrigger (2048); mission.c LoadMission / MRSetVariable(copMax) set gBatterPlayer only for Survival
 * (copMax 4). Speed / power = MissionHeader->cops (+ felony x auto limits, 0 in missions). The gang-chaser missions set felony
 * 1000 (M7) / 1500 (M9): below 2048 -> no batter in Driver 2 either. Driver 1 = the same code: ControlCops FUN_80064A64 sets
 * gBatterPlayer 0x80096E68 = 1 when felony >= [0x800C4C88] (the trigger); the pursuit driver reads it at 0x80065740 / 0x80065804
 * / 0x80065DE8 / 0x80065E94 (gp + 0x6F8). CHI_C537 (runtime, default OFF; beyond Driver 2 = the user's rule, Driver 2's own
 * mechanism): in a Driver 2 mission whose chasers are gang cars (MissionHeader residentModels[3] != 0: M7 / M9 / M11 / M20 / M40)
 * and that allows cops, bit 1 = gBatterPlayer held at 1 (Driver 2's Survival ramming at any felony), bit 2 = speed / power at
 * Driver 1's top felony level (the mission's value + 4096 x Driver 1's own auto limit = +20 %). Driver 1's word goes back to 0
 * when the mission stops. */
static int c537_mode(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C537"); v = e && *e ? atoi(e) & 3 : 0; } return v; }
#define C537_BATTER 0x80096E68u
static int s_c537_set;
static int c537_scope(void) { return c537_mode() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.active && !s_u2.over && u2_hdr(&s_u2)[H_RES3] != 0 && s_u2.cop_max > 0; }
static void u2_cops_restore(void) {
    if (s_c537_set) { psx_mod_write_word(C537_BATTER, 0u); s_c537_set = 0; }
    if (!s_u2_cops_have) return;
    psx_mod_write_word(U2_COP_POWER, s_u2_cops_saved[0]); psx_mod_write_word(U2_COP_SPEED, s_u2_cops_saved[1]);
    psx_mod_write_word(U2_COP_AUTOP, s_u2_cops_saved[2]); psx_mod_write_word(U2_COP_AUTOS, s_u2_cops_saved[3]);
    s_u2_cops_have = 0;
}
static void u2_cops_apply(void) {
    if (!u2_d2cops_on()) return;
    if (!s_u2_cops_have) {
        s_u2_cops_saved[0] = psx_mod_read_word(U2_COP_POWER); s_u2_cops_saved[1] = psx_mod_read_word(U2_COP_SPEED);
        s_u2_cops_saved[2] = psx_mod_read_word(U2_COP_AUTOP); s_u2_cops_saved[3] = psx_mod_read_word(U2_COP_AUTOS);
        s_u2_cops_have = 1;
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 cops: Driver 1 power %d speed %d auto %d / %d -> Driver 2 %d / %d, auto 0\n",
                              (int)s_u2_cops_saved[0], (int)s_u2_cops_saved[1], (int)s_u2_cops_saved[2], (int)s_u2_cops_saved[3],
                              (int)s_u2.cop_power, (int)s_u2.cop_speed);
    }
    int32_t c537p = 0, c537s = 0;                             /* C537 bit 2: + 4096 x Driver 1's auto limits (its top felony level) */
    if (c537_scope() && (c537_mode() & 2)) { c537p = (int32_t)s_u2_cops_saved[2]; c537s = (int32_t)s_u2_cops_saved[3]; }
    if (psx_mod_read_word(U2_COP_POWER) != (uint32_t)(s_u2.cop_power + c537p)) psx_mod_write_word(U2_COP_POWER, (uint32_t)(s_u2.cop_power + c537p));
    if (psx_mod_read_word(U2_COP_SPEED) != (uint32_t)(s_u2.cop_speed + c537s)) psx_mod_write_word(U2_COP_SPEED, (uint32_t)(s_u2.cop_speed + c537s));
    if (c537_scope() && (c537_mode() & 1)) {                  /* C537 bit 1: gBatterPlayer (CopControl1 rams the player) */
        if (!s_c537_set && u2_log()) fprintf(stdout, "driver.chicago: U2 C537 f%d mission %d: gang chasers batter the player (gBatterPlayer 1), power %d speed %d\n",
                                             (int)s_u2.frame, s_u2.mission, (int)(s_u2.cop_power + c537p), (int)(s_u2.cop_speed + c537s));
        if (psx_mod_read_word(C537_BATTER) != 1u) psx_mod_write_word(C537_BATTER, 1u);
        s_c537_set = 1;
    } else if (s_c537_set) { psx_mod_write_word(C537_BATTER, 0u); s_c537_set = 0; }
    if (psx_mod_read_word(U2_COP_AUTOP) != 0u) psx_mod_write_word(U2_COP_AUTOP, 0u);
    if (psx_mod_read_word(U2_COP_AUTOS) != 0u) psx_mod_write_word(U2_COP_AUTOS, 0u);
}
/* ---- #79 chase streams (plan 3.2; cutscene.c TriggerChase / ReleaseInGameCutscene, replays.c, u2_carsim.c) ----------
 * TriggerChase: the chase target's car becomes the stream car of REPLAYS\CUT<mission>.R sub gRandomChase (2..14; Driver 2
 * picks VSync(-1) % 13 + 2 at the launch and never the last one: here (game frame at the trigger) % 13 + 2, deterministic
 * for replays; CHI_U2_CHASE=n forces sub n), started at the stream's own start (InitCar: MapHeight - wheelDisp) and driven
 * by its pad stream through Driver 2's car physics (u2_carsim.c, verified bit-exact against a REDRIVER2 trace, NOTES #79)
 * over Driver 2's world (the d2sf surface + the u2_world collision boxes); Mission.timer[0] = (length / 30) x 3000 +- 15000
 * (missions 2 / 4 / 6 / 10 / 18: + 15000) and active. At the stream's length ReleaseInGameCutscene drops the stream (Get
 * gives the handbrake pad from then on) and gInGameChaseActive = 0 (the core's chase_over). The Driver 1 car (the target's
 * traffic record, parked state) follows the sim kinematically (C129's way): x / z (+ the << 4 copies), velocity and yaw
 * written before and after Driver 1's physics (y, pitch, roll = Driver 1's physics); Driver 1's car-car response cannot
 * move it (Driver 2: a cutscene car has infinite mass). CHI_U2_TIMESCALE: one sim step per timescale game frames
 * (interpolated), the timer scaled alike (the chase as fast as in Driver 2 relative to the x1.32 world's other timers).
 * CHI_U2_CHASESIM=0 = off (the chase stays unsupported, #78). Host binding; the sim core builds for mipsel (M8). */
static int u2_chase_sim_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CHASESIM"); v = !(e && *e == '0'); } return v; }
static int u2_chase_force(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CHASE"); v = e && *e ? atoi(e) : 0; if (v < 2 || v > 14) v = 0; } return v; }
static U2WCtx s_u2w;
static int16_t s_u2w_rcs[8192], s_u2w_rat[1025];
static uint8_t *s_u2w_world, *s_u2w_lcf, *s_u2w_cut;
static long s_u2w_cutn, s_u2w_lcfn;
static int s_u2w_city = -1, s_u2w_cutm = -1, s_u2w_ok;
static uint8_t* u2_file(const char* name, long* n) {
    FILE* f = fopen(apath(name), "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = *n > 0 && *n < (16 << 20) ? (uint8_t*)malloc((size_t)*n) : NULL;
    if (b && fread(b, 1, (size_t)*n, f) != (size_t)*n) { free(b); b = NULL; }
    fclose(f);
    return b;
}
/* the city's sim world + the mission's CUT file (package assets, CHI_U2=1 at package time; disc-derived, never git) */
/* #87 round 4: the surface asset the sim world points at (d2sf_unload frees it on a city change and d2sf_load reads it
 * again later: a world bound before that kept a freed pointer = wrong surfaces (M5's start 5.4k off) / a crash) */
static const uint8_t* s_u2w_sfptr; static int s_u2w_okw;
static int u2_chase_assets(int mission) {
    if (s_u2w_city != s_assets_city) {
        s_u2w_city = s_assets_city; s_u2w_ok = 0;
        free(s_u2w_world); free(s_u2w_lcf); s_u2w_world = s_u2w_lcf = NULL; u2w_world_free(&s_u2w);
        free(s_u2w_cut); s_u2w_cut = NULL; s_u2w_cutm = -1;
        for (uint32_t i = 0; i < 4096u * 2u; i += 2) {         /* libgte rcossin_tbl / ratan_tbl from the exe's own copies */
            uint32_t w = psx_mod_read_word(0x8008EAA8u + 2u * i);
            s_u2w_rcs[i] = (int16_t)(w & 0xFFFFu); s_u2w_rcs[i + 1] = (int16_t)(w >> 16);
        }
        for (uint32_t i = 0; i < 1025u; i++) s_u2w_rat[i] = (int16_t)psx_mod_read_half(0x80092AA8u + 2u * i);
        s_u2w.rcossin = s_u2w_rcs; s_u2w.ratan = s_u2w_rat;
        long n = 0;
        if (!s_d2sf) d2sf_load();
        s_u2w_world = u2_file("u2_world.bin", &n);
        int okw = s_u2w_world && u2w_world_init(&s_u2w, s_u2w_world, n);
        {   /* #161 C456 part 9 (CHI_C456=1, CHI_C456_LORRY=0 off): the reference world without the level-100 LORRY placement Driver 2
             * never collides (u2_simworld.h u2w_drop_lorry; the M6 reference crashed into it in 11 of 13 variants) */
            const char *e = getenv("CHI_C456"), *e2 = getenv("CHI_C456_LORRY");
            if (okw && e && *e && *e != '0' && !(e2 && *e2 == '0') && u2w_drop_lorry(&s_u2w, s_assets_city))
                fprintf(stdout, "driver.chicago: U2 C456 the reference world without the level-100 LORRY (Driver 2 never collides it)\n");
        }
        s_u2w_okw = okw;
        s_u2w_lcf = u2_file("u2_cars.lcf", &s_u2w_lcfn);
        int oks = s_d2sf && u2w_surface_init(&s_u2w, s_d2sf, s_d2sf_size);
        s_u2w_sfptr = s_d2sf;
        s_u2w_ok = okw && oks && s_u2w_lcf;
        fprintf(stdout, "driver.chicago: U2 chase world %s (boxes %d objects, surface %d, cosmetics %ld bytes)\n",
                s_u2w_ok ? "loaded" : "MISSING", s_u2w.nobj, oks, s_u2w_lcfn);
    }
    if (s_u2w_city == s_assets_city && s_u2w_sfptr != s_d2sf) {   /* the surface asset was (re)loaded since: bind it again */
        if (!s_d2sf) d2sf_load();
        int oks = s_d2sf && u2w_surface_init(&s_u2w, s_d2sf, s_d2sf_size);
        s_u2w_sfptr = s_d2sf;
        s_u2w_ok = s_u2w_okw && oks && s_u2w_lcf;
    }
    if (s_u2w_cutm != mission) {
        char nm[32]; snprintf(nm, sizeof nm, "u2_cut%d.R", mission);
        free(s_u2w_cut); s_u2w_cut = u2_file(nm, &s_u2w_cutn); s_u2w_cutm = mission;
        if (!s_u2w_cut) fprintf(stdout, "driver.chicago: U2 no asset %s (package built without CHI_U2=1?)\n", nm);
    }
    return s_u2w_ok && s_u2w_cut;
}
/* the Chicago bridge leaves for the sim's EventSurface: C235's timers (free-roam loop, a mission's TriggerEvent holds),
 * event.c GetBridgeRotation with libgte's rcos (C235 = off: all down, as Driver 1's physics sees them) */
static int32_t s_u2w_evrot[16];
static void u2_chase_bridges(void) {
    s_u2w.bridges = u2_hdr(&s_u2)[H_CITY] == 0; s_u2w.ev_rot = s_u2w_evrot;
    memset(s_u2w_evrot, 0, sizeof s_u2w_evrot);
    if (!s_u2w.bridges || !c235_active()) return;
    int32_t fc = (int32_t)psx_mod_read_word(U2_FRAME);
    for (int n = 0; n < 8; n++) {
        int32_t off = ((0x6EF3 >> (n & 31)) & 255) * 32 % 8000;
        for (int l = 0; l < 2; l++) {
            int32_t t = (int32_t)((((int64_t)off + fc) % 8000 + 8000) % 8000), r = 0;
            u2_bridge_timer_of(&s_u2, 2 * n + l, fc, &t);   /* (inside the mission frame: never reload the state) */
            if (t <= 2600) { if (t > 1600) t = 2600 - t; else if (t > 1000) t = 1000; r = (4096 - (int32_t)s_u2w_rcs[(((t * 2048) / 1000) & 4095) * 2 + 1]) * 800 / 8192; }
            s_u2w_evrot[2 * n + l] = l ? -r : r;
        }
    }
}
static int c446_ring(void);                                /* C446 (#403, u2_c446.c): the stream car's smash list as a ring */
static void u2_chase_world(U2SimWorld* w) {
    s_u2w.smash_ids = s_u2.cs_smash; s_u2w.smash_n = &s_u2.cs_nsmash; s_u2w.smash_max = 64; s_u2w.smash_ring = c446_ring();   /* C446 */
    u2_chase_bridges();
    u2w_bind(&s_u2w, w, 1);
    w->wetness = u2_hdr(&s_u2)[H_WEATHER] == 1 ? 7000 : 0;   /* main.c: wetness 7000 while it rains (gWeather) */
}
/* #87: a world for side simulations (a skipped cutscene's streams): its own smash list, no effect on the chase's */
static void u2_side_world(U2SimWorld* w, int rain, int city, int32_t fc) {
    static int32_t smash[64], rots[16]; static int32_t nsmash;
    nsmash = 0;
    s_u2w.smash_ids = smash; s_u2w.smash_n = &nsmash; s_u2w.smash_max = 64; s_u2w.smash_ring = 0;
    s_u2w.bridges = city == 0; s_u2w.ev_rot = rots;            /* Chicago's leaves in free roam at game frame fc (D2 runs */
    memset(rots, 0, sizeof rots);                             /* the intro from the level start: fc 0) - deterministic */
    if (s_u2w.bridges) u2w_bridge_rots(&s_u2w, fc, rots);
    u2w_bind(&s_u2w, w, 1);
    w->wetness = rain ? 7000 : 0;
}
static void c353_chase_start(uint32_t off, uint32_t size, int32_t streamsz);   /* C353 (#115, below) */
static int c352_on(void);                                  /* C352 (#115, u2_cutplay.c) */
static int c386_on(void);                                  /* C386 (#125, u2_c386.c): the stream car as a real Driver 1 car */
static int c386_active(void);
static void c386_chase_start(int k, int32_t x2, int32_t z2, int32_t rot);
static void c386_release(int k);
static int32_t c386_vfwd(uint32_t car);
static int c386_grip_state(void);
static int c437_sub(void);                                 /* C437 (#145, u2_c437.c): gRandomChase of this launch (CHI_C437) */
static void c440_init(void);                               /* C440 (#145): InitLeadHorn (CHI_C440) */

/* TriggerChase(&target->s.car.slot, cutscene) */
static void u2_chase_start(int ti) {
    int32_t* t = u2_tgt(&s_u2, ti);
    int k = t[T_D6];
    if (!u2_chase_assets(s_u2.mission)) { s_u2.cs_state = -1; return; }
    int sub = u2_chase_force() ? u2_chase_force() : c437_sub() ? c437_sub() : (int)(psx_mod_read_word(U2_FRAME) % 13u) + 2;
    const uint8_t* cut = s_u2w_cut;
    uint32_t off = (uint32_t)(uint16_t)u2w_le16(cut + 4 + 4 * sub) * 4u, size = (uint16_t)u2w_le16(cut + 6 + 4 * sub);
    if (off == 0xFFFFu * 4u || !size || off + 284u + 56u > (uint32_t)s_u2w_cutn) { s_u2.cs_state = -1; return; }
    const uint8_t* b = cut + off;
    /* REPLAY_SAVE_HEADER (284) + STREAM_SOURCE (type, model, palette, controlType, flags, rotation, pos[3], ...) +
     * REPLAY_STREAM_HEADER (Size, Length) + PADRECORDs: a chase sub = one car stream */
    int type = b[284], model = b[285];
    int32_t rot = (uint16_t)u2w_le16(b + 284 + 6), x = u2w_le32(b + 284 + 8), y = u2w_le32(b + 284 + 12), z = u2w_le32(b + 284 + 16);
    int32_t sz = u2w_le32(b + 284 + 48), length = u2w_le32(b + 284 + 52);
    if (type != 1 || sz <= 0 || off + 284u + 56u + (uint32_t)sz > (uint32_t)s_u2w_cutn || 4 * model + 4 > s_u2w_lcfn) { s_u2.cs_state = -1; return; }
    int32_t co = u2w_le32(s_u2w_lcf + 4 * model);
    if (co <= 0 || co + (long)sizeof(U2Cos) > s_u2w_lcfn) { s_u2.cs_state = -1; return; }
    U2Cos cos; memcpy(&cos, s_u2w_lcf + co, sizeof cos);
    U2SimWorld w; u2_chase_world(&w);
    s_u2.cs_nsmash = 0;
    u2sim_init(&s_u2.cs_car, &cos, model, x, y, z, rot, &w);
    s_u2.cs_state = 1; s_u2.cs_sub = sub; s_u2.cs_slot = k; s_u2.cs_length = length; s_u2.cs_acc = 0; s_u2.cs_model = model;
    s_u2.cs_rec_off = (int32_t)(off + 284u + 56u); s_u2.cs_rec_n = sz / 3;
    s_u2.cs_prev[0] = x; s_u2.cs_prev[1] = z; s_u2.cs_prev[2] = s_u2.cs_car.direction;
    int32_t cnt = (length / 30) * 3000, m = s_u2.mission;
    cnt += (m == 2 || m == 4 || m == 6 || m == 10 || m == 18) ? 15000 : -15000;
    s_u2.timer[0].count = (int32_t)((int64_t)cnt * s_u2.tunit / 3000);
    s_u2.timer[0].flags = TIMER_ACTIVE;
    c353_chase_start(off, (uint32_t)size, sz);                /* C353 (#115): Driver 2's chase traffic (CHI_C353) */
    c386_chase_start(k, x, z, rot);                           /* C386 (#125): InitPlayer at the stream start, a real car from now (CHI_C386) */
    c440_init();                                              /* C440 (#145): cutscene.c TriggerChase -> InitLeadHorn (CHI_C440) */
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d chase: target %d car %d = CUT%d sub %d (model %d, %d frames, start D2 (%d, %d) rot %d), timer %d s\n",
                          (int)s_u2.frame, ti, k, (int)m, sub, model, (int)length, (int)x, (int)z, (int)rot, (int)(s_u2.timer[0].count / 3000));
}
/* one game frame of the chase: cs_acc += 3000, a sim step per tunit (x1.0: every frame) */
static void u2_chase_frame(void) {
    if (!u2_chase_sim_on() || !s_u2_run) return;
    if (s_u2.cs_state == 0 && s_u2.chase_target >= 0 && !s_u2.over) {
        int32_t* t = u2_tgt(&s_u2, s_u2.chase_target);
        if (t[T_TYPE] == TGT_CAR && t[T_D11] == -1 && t[T_D6] >= 1 && u2_rec_live(t[T_D6])) u2_chase_start(s_u2.chase_target);
    }
    if (s_u2.cs_state < 1 || s_u2.cs_state == 3 || !u2_chase_assets(s_u2.mission)) return;   /* (3 = U2-D: handed to Driver 1) */
    U2SimWorld w; u2_chase_world(&w);
    U2Stream st = { s_u2w_cut + s_u2.cs_rec_off, s_u2.cs_rec_n, s_u2.cs_length };
    s_u2.cs_acc += 3000;
    while (s_u2.cs_acc >= s_u2.tunit) {
        s_u2.cs_acc -= s_u2.tunit;
        if (s_u2.cs_state == 1 && s_u2.cs_car.frames + 1 >= s_u2.cs_length) {   /* CutsceneFrameCnt == CutsceneLength */
            s_u2.cs_state = 2; s_u2.chase_over = 1;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d chase stream ended (%d frames, %d smashed)\n", (int)s_u2.frame,
                                  (int)s_u2.cs_car.frames, (int)s_u2.cs_nsmash);
        }
        s_u2.cs_prev[0] = s_u2.cs_car.where.t[0]; s_u2.cs_prev[1] = s_u2.cs_car.where.t[2]; s_u2.cs_prev[2] = s_u2.cs_car.direction;
        u2sim_step(&s_u2.cs_car, &st, &w);
        u2sim_effects(&s_u2.cs_car);                         /* #87: CheckCarEffects' nose_down (the target car) */
    }
}
/* the Driver 1 car follows the sim (pre = before Driver 1's physics: + velocity; post = after it: position / yaw again) */
static void u2_chase_write(int pre) {
    if (!s_u2_run || s_u2.cs_state < 1 || s_u2.cs_state == 3) return;
    int k = s_u2.cs_slot;
    if (k < 1 || k > U2_NTRAFFIC || !u2_rec_live(k)) return;
    uint32_t car = U2_CAR(k);
    const U2SimCar* c = &s_u2.cs_car;
    if (c386_active()) {                                      /* C386 (#125): a real car - Driver 1's physics moves it (u2_c386.c drives) */
        /* (C352's probe rule: Driver 1's dispatcher adds its look-ahead to +0xC8 / +0xD0 of a non-parked record every frame) */
        psx_mod_write_word(car + 0xC8u, psx_mod_read_word(car + 0x18u)); psx_mod_write_word(car + 0xD0u, psx_mod_read_word(car + 0x20u));
        if (u2_keepcar_on()) for (uint32_t o = 0xC8u; o <= 0xD0u; o += 8u) psx_mod_write_word(car + o, psx_mod_read_word(U2_CAR0 + o));
        return;
    }
    /* shown one sim step behind: prev + (cur - prev) x acc / tunit (sim time = steps - 1 + acc / tunit; x1.0: acc is
     * always 0 after the step = the previous step's pose, a constant one-frame lag) */
    int32_t u = s_u2.tunit, a = s_u2.cs_acc;
    int32_t x2 = s_u2.cs_prev[0] + (int32_t)((int64_t)(c->where.t[0] - s_u2.cs_prev[0]) * a / u);
    int32_t z2 = s_u2.cs_prev[1] + (int32_t)((int64_t)(c->where.t[2] - s_u2.cs_prev[1]) * a / u);
    int32_t dd = ((c->direction - s_u2.cs_prev[2] + 2048) & 4095) - 2048;
    int32_t dir = (s_u2.cs_prev[2] + (int32_t)((int64_t)dd * a / u)) & 4095;
    int32_t x1 = u2_to_d1(x2, 0), z1 = u2_to_d1(z2, 1);
    psx_mod_write_word(car + 0x18u, (uint32_t)x1); psx_mod_write_word(car + 0x20u, (uint32_t)z1);
    psx_mod_write_word(car + 0x24u, (uint32_t)(x1 << 4)); psx_mod_write_word(car + 0x2Cu, (uint32_t)(z1 << 4));
    /* C352 (#115, CHI_C352): Driver 1's map / probe position +0xC8 / +0xD0 follows the car (#90 r2's limo rule). It stayed at
     * the target spot where u2_create_car parked the record: Driver 1's dispatcher despawned the parked chase car as 'far from
     * the player' and its spawner handed the record to a fresh car in the same frame (no state-0 frame for u2_car_info's
     * undo): the drawn car changed model under the AI (M2 at stream frame ~400, user probe 48) */
    if (c352_on()) { psx_mod_write_word(car + 0xC8u, (uint32_t)x1); psx_mod_write_word(car + 0xD0u, (uint32_t)z1); }
    /* #120 C356 (CHI_U2_KEEPCAR): Driver 2's chase car is the world centre (never pinged out) -> car 0's probe, never the
     * farthest record for Driver 1's pool-full drop (u2_car_info's note) */
    if (u2_keepcar_on()) for (uint32_t o = 0xC8u; o <= 0xD0u; o += 8u) psx_mod_write_word(car + o, psx_mod_read_word(U2_CAR0 + o));
    if (pre) {
        int64_t f = (int64_t)s_d2sf_scale * 3000;            /* D2 velocity x scale / 65536, x 3000 / tunit (the timescale) */
        psx_mod_write_word(car + 0x40u, (uint32_t)(int32_t)((int64_t)c->linearVelocity[0] * f / ((int64_t)65536 * u)));
        psx_mod_write_word(car + 0x48u, (uint32_t)(int32_t)((int64_t)c->linearVelocity[2] * f / ((int64_t)65536 * u)));
        psx_mod_write_word(car + 0x50u, 0u);                 /* no yaw spin from physics: the sim sets the heading */
    }
    c129_set_yaw(car, dir);
}
/* handling.c ProcessCarPad (CONTROL_TYPE_PLAYER with a targetCarId): the player's thrust while chasing - if the player's
 * powerRatio > 3050 the target's powerRatio x 4915 instead; then x 8000 / 7000 beyond (dx >> 10)^2 + (dz >> 10)^2 > 20,
 * x 7400 / 7000 beyond 6, else x 6700 / 7000 (D2 units). Ours: the player's thrust scale THRS 0x800933B8 (C35T: D2
 * powerRatio x 4915 x 1.32 / 7200 per 4096), set frame-synchronously here; the vblank's THRS writer asks u2_thrs_adjust. */
/* C449 (Infrastructure #154, user probe 53 'M6: you lost him too quickly'). Driver 2 (mission.c MRProcessTarget, Target_Car): every
 * chase target (flags & 0xF0 == 0) fails beyond TAIL_TOOFAR 15900 (Long2DDistance target car - player, D2 units; MissionSay
 * gettingFarMessage beyond TAIL_GETTINGFAR 12900); a tail target (CATTARGET_FLAG_PROXIMITY_TARGET) fails below TAIL_TOOCLOSE 4000
 * and beyond TAIL_TOOFAR, messages below TAIL_GETTINGCLOSE 7000 / beyond TAIL_GETTINGFAR; a car target whose car is gone fails with
 * its tooFarMessage. Constants for every mission (MISSIONS.BLK carries only the messages). Ours: u2_core.c compares in D2 units
 * (u2_to_d2: our world / 1.32, the city scale), i.e. 15900 D2 = 20988 D1 = Driver 2's distance in world terms.
 * CHI_C449=<percent> (runtime, default OFF = Driver 2): the user's longer leash (beyond Driver 2): TAIL_TOOFAR / GETTINGFAR and
 * the car target's 3D arrow range x percent / 100 (TOOCLOSE / GETTINGCLOSE unchanged). The fail line is a log only (always). */
static int c449_pct(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C449"); v = e && atoi(e) > 100 ? atoi(e) : 0; if (v > 400) v = 400; } return v; }
static void c449_fail_note(const U2Player* p) {
    if (!u2_log()) return;
    for (int i = 0; i < U2_MAX_TARGETS; i++) {
        int32_t* t = TG(&s_u2, i);
        if (t[T_TYPE] != TGT_CAR || t[T_D9] != 3 || (t[T_D10] & 0xE0) || !(t[T_FLAGS] & TF_ACTIVE_P1)) continue;   /* (chase 0x00 / tail 0x10) */
        int32_t k = t[T_D6], cx = t[T_X], cz = t[T_Z], dmg = 0;
        int live = k >= 1 && u2_rec_live(k);
        if (live) { cx = u2_to_d2((int32_t)psx_mod_read_word(U2_CAR(k) + 0x18u), 0); cz = u2_to_d2((int32_t)psx_mod_read_word(U2_CAR(k) + 0x20u), 1); }
        (void)dmg;
        uint32_t d = dist2d(cx, cz, p->x, p->z);
        fprintf(stdout, "driver.chicago: U2 C449 f%d fail: target %d car %d %s, distance to the player D2 %u = D1 %u (TAIL_TOOFAR %u%s)\n",
                (int)s_u2.frame, i, (int)k, live ? "live" : "GONE (pinged out / record lost)", (unsigned)d, (unsigned)(d * 132u / 100u),
                c449_pct() ? 15900u * (uint32_t)c449_pct() / 100u : 15900u, c449_pct() ? ", CHI_C449 leash" : ", Driver 2");
    }
}
static void u2_rubber_band(const U2Player* p) {
    s_u2.rb_num = 0; s_u2.rb_pow = 0;
    if (s_u2.cs_state < 1 || s_u2.cs_state == 3 || p->type != 1) return;
    int32_t wx = s_u2.cs_car.where.t[0], wz = s_u2.cs_car.where.t[2];
    if (c386_active()) {                                      /* C386 (#125): car_data[targetCarId] = the real car */
        wx = u2_to_d2((int32_t)psx_mod_read_word(U2_CAR(s_u2.cs_slot) + 0x18u), 0); wz = u2_to_d2((int32_t)psx_mod_read_word(U2_CAR(s_u2.cs_slot) + 0x20u), 1);
    }
    int32_t cx = (p->x - wx) >> 10, cz = (p->z - wz) >> 10, d = cx * cx + cz * cz;
    s_u2.rb_num = d > 20 ? 8000 : d > 6 ? 7400 : 6700;
    int32_t thrs = (int32_t)s_u2_thrs_base, spd2 = (int32_t)(psx_mod_read_word(0x800933CCu) & 3u);   /* (the vblank's, before the band; #191: bits 2-5 = other cheats) */
    if (thrs > 0 && !spd2) {
        int32_t pr = (int32_t)((int64_t)thrs * 7200 * 100 / (4915LL * 132));           /* the player's D2 powerRatio */
        if (pr > 3050) s_u2.rb_pow = (int32_t)((int64_t)s_u2.cs_car.cos.powerRatio * 4915 * 132 / (7200LL * 100));
    }
}
uint32_t u2_thrs_adjust(uint32_t want) {
    if (!u2_on() || !s_u2_run || s_u2.magic != U2_MAGIC || !s_u2.rb_num) return want;
    uint32_t base = s_u2.rb_pow > 0 ? (uint32_t)s_u2.rb_pow : want ? want : 4096u;
    return (uint32_t)((uint64_t)base * (uint32_t)s_u2.rb_num / 7000u);
}
/* called from c129_post_physics_entry (driver_chicago.c: FUN_8004C15C's entry, once per frame after GlobalTimeStep) */
static void u2_lead_damage(void);                         /* #90 */
static int u2_lead_contact(int k);
/* U2-D (C268 finish): handling.c CarCarCollision -> mission.c RegisterChaseHit: the player's car touching the chase target's
 * car (the #90 contact test: both Driver 1 boxes + 60) counts a hit (core: 20-frame delay, chasing.maxDamage--). Missions with
 * the '- 15000' chase timer (M11 / M13 / M19 / M26 / M38) can only be won this way. Budget 0 = the core completes the target
 * (or TO_BE_STOLEN) and drops chase_target; the binding then does ReleaseInGameCutscene (stream released, handbrake pad =
 * SetConfusedCar). CHI_U2_CHASEHIT (default ON inside CHI_U2 since U2-D's M38 2/2 runs, 10.11.; =0 off). Host binding (contact test in doubles); core part integer. */
static int u2_chasehit_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_CHASEHIT"); v = !(e && *e == '0'); } return v; }
/* C535 (Infrastructure #184, 20.11., user probe 55 M38 'Chase the gunman': 'when the chased car reaches full damage and the mission
 * ends, it stops its script and holds the handbrake like the player car'). Cause: a ram target whose last hit COMPLETES the mission
 * (M38: T0 -> CompleteAllActiveTargets -> SetMissionComplete in the same frame) sets s_u2.over before this binding runs, and the
 * release below returned early on 'over': cs_state stayed 1, so C386 kept driving the gunman's car along its recorded route while
 * the end delay ran. Driver 2 (mission.c MRProcessTarget case 0, maxDamage 0): ReleaseInGameCutscene + SetConfusedCar(slot) =
 * CIV_AI_THRUST_STOP (no thrust, wheel kept) BEFORE the script completes. CHI_C535=1 (runtime, default OFF): the release also runs
 * when the mission is over complete (cs_state 2, Get's handbrake pad for the sim), and C386's released car holds the handbrake
 * (thrust 0, handbrake on, wheel straightening) instead of braking - the handbrake part is the user's rule (beyond Driver 2,
 * which coasts the confused car). */
static int c535_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C535"); v = e && *e == '1'; } return v; }
static int c535_hold(void) { return c535_on() && s_u2.over == U2_OVER_COMPLETE && s_u2.cs_state == 2; }   /* (u2_c386.c) */
static void u2_chase_hits(void) {
    if (!u2_chasehit_on()) return;
    u2_state_load();
    if (s_u2.magic != U2_MAGIC) return;
    if (s_u2.over) {
        if (c535_on() && s_u2.over == U2_OVER_COMPLETE && s_u2.cs_state == 1) {   /* C535: SetConfusedCar also when the hit ended the mission */
            s_u2.cs_state = 2;
            s_u2.cs_length = s_u2.cs_car.frames + 1;
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C535 f%d mission complete: chase car %d released (handbrake held)\n", (int)s_u2.frame, (int)s_u2.cs_slot);
            u2_state_store();
        }
        return;
    }
    if (s_u2.cs_state == 1 && s_u2.chase_target < 0) {        /* the core completed the target by hits: ReleaseInGameCutscene */
        s_u2.cs_state = 2;                                    /* (the sim runs on with the handbrake pad = SetConfusedCar) */
        s_u2.cs_length = s_u2.cs_car.frames + 1;             /* U2-B: Get's handbrake pad from now on (it kept playing the recorded route) */
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d chase released (hit budget used up)\n", (int)s_u2.frame);
        u2_state_store();
        return;
    }
    int c386r = c386_active();                                /* C386 (#125): the real car's own speed decides (D1 / frame) */
    int32_t c386v = c386r ? c386_vfwd(U2_CAR(s_u2.cs_slot)) : 0;
    if (s_u2.cs_state == 2 && (c386r ? (c386v < 11 && c386v > -11) : (s_u2.cs_car.speed < 8 && s_u2.cs_car.speed > -8))) {
        /* a released stream car that has come to rest is handed to Driver 1 (cs_state 3: no more sim / writes / rubber band),
         * so taking it (TO_BE_STOLEN: M11 / M13 / M19) is not fought by the kinematic writes (Driver 2: a released car is a
         * normal car_data car) */
        s_u2.cs_state = 3;
        if (c386r) c386_release(s_u2.cs_slot);               /* C386 (#125): parked, an ordinary car */
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d chase car %d at rest: handed to Driver 1\n", (int)s_u2.frame, (int)s_u2.cs_slot);
        u2_state_store();
        return;
    }
    if (s_u2.chase_target < 0 || s_u2.chase_hit_delay || s_u2.cs_state != 1 || chi_c204_u2_foot()) return;
    int32_t* t = u2_tgt(&s_u2, s_u2.chase_target);
    int k = t[T_D6];
    if (t[T_TYPE] != TGT_CAR || !u2_rec_live(k) || !u2_lead_contact(k)) return;
    if (u2_register_chase_hit(&s_u2, k)) {
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d chase hit: car %d, budget left %d\n", (int)s_u2.frame, k, (int)t[T_D13]);
        u2_state_store();
    }
}
#include "u2_c386.c"       /* C386 / C389 (#125): the stream car / M7's vans as real Driver 1 cars, scripted controls (CHI_C386, default OFF) */
#include "u2_c452.c"       /* C452 / C453 (#155): chase-car progress watchdog + world reload after a jump (CHI_C452 / CHI_C453, default OFF) */
#include "u2_c353.c"       /* C353 (#115): Driver 2's chase traffic + the user's path guard (CHI_C353, default OFF) */
#include "u2_c450.c"       /* C450 (#154): chase / lead cars run Driver 1's scenery test = smash smashables (CHI_C450, default OFF) */
#include "u2_c437.c"       /* C437 / C440 (#145): GetRandomChase (chase variety) + LeadHorn (CHI_C437 / CHI_C440, default OFF) */
#include "u2_c372.c"       /* C372 (#115): the start car's exact Driver 2 paint (CHI_C372) */
#include "u2_c371.c"       /* C371 (#115): Driver 2's Damage / Proximity bars in Driver 1's look (CHI_C371) */
#include "u2_c796d.c"      /* C796 (a) (#318): Driver 2's car physics for the player on Rio's M35 ship + its jump (CHI_C796_D2PHYS, default OFF) */
static void c448_post(void);                               /* C448 (#153, u2_c448.c) */
static void c791_post(void);                               /* C791 (#310, u2_c791.c) */
static void u2_post_physics(void) {
    u2e2_fx_tick();                                           /* #89 r4: detonation dome / flash / sound (also after a mission end) */
    c791_post();                                              /* C791 (#310): M23 ending's eventHaze through the flash (CHI_C791) */
    if (!u2_on() || !s_u2_run || !s_u2_guest || !psx_mod_game_started()) return;
    u2e2_post();                                              /* #89 r4: cars / Tanner carried by the moving ferry / boat */
    u2_chase_write(0);
    u2_pool_sanity("after the physics");                      /* C352 (#115): no live record on Driver 1's free stack */
    u2kp_post();                                              /* #99 C317: a played cutscene's stream cars (CHI_U2_CUTPLAY) */
    c425_post();                                              /* C425 (#144): heavy parked vans (CHI_C425 bit 2, beyond D2) */
    c457_steal_hold();                                        /* C457 (#158): the releasing ram's impact under the 3 / 4 (CHI_C450 / C451) */
    u2_chase_hits();                                          /* U2-D: RegisterChaseHit (CHI_U2_CHASEHIT) */
    u2_lead_damage();                                         /* #90: bcollide.c's lead damage rules, before the core reads it */
    c448_post();                                              /* C448 (#153): the effects car's +0xC8 / +0xD0 = where it stands */
}

static void c620_request(void);                            /* C620 (#198, u2_c620.c) */
static void c617_frame(void);                              /* C617 / C614 (#198, u2_c617.c) */
#include "u2_cutplay.c"    /* #99 C317: Driver 2's in-game cutscenes played (CHI_U2_CUTPLAY, default OFF) */
#include "u2_c396.c"       /* C396 (#125): Driver 2's MissionSay speech (CHI_C396, default OFF) */
#include "u2_c378.c"       /* C378 (#121): the cutscenes' pedestrians, recorded from REDRIVER2 (CHI_C378, default OFF) */
#include "u2_c617.c"       /* C617 / C614 (#198): Driver 2's bomb-mission sounds + the M30 detonation camera (CHI_C617 / CHI_C614, default OFF) */
#include "u2_c791.c"       /* C791 (#310): M23 'Car bomb' ending = event.c DetonatorTimer's M23 branch (CHI_C791, default OFF) */
#include "u2_c139.c"       /* C139 (#198 r3): Driver 2's cop phrases per city on Driver 1's police radio (CHI_C139, default OFF) */
#include "u2_aids_b.c"     /* U2-B (C268 finish): runner test aids (chase follow / ram, pose with heading; CHI_U2_TEST only) */
#include "u2_c448.c"       /* C448 (#153): the chase / lead / cutscene SecondPlayer car's tyre tracks + smoke (CHI_C448, default OFF) */

/* GlobalTimeStep entry: one Driver 2 mission frame per game frame */
static int c534_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C534"); v = e && *e == '1'; } return v; }
static int32_t s_c534_y, s_c534_y4; static int s_c534_have;
static void c534_restore(void) {
    if (!s_c534_have) return;
    psx_mod_write_word(U2_CAR0 + 0x1Cu, (uint32_t)s_c534_y); psx_mod_write_word(U2_CAR0 + 0x28u, (uint32_t)s_c534_y4);
    for (uint32_t o = 0x40u; o <= 0x54u; o += 4u) psx_mod_write_word(U2_CAR0 + o, 0u);
    s_c534_have = 0;
}
static void c534_lift(uint32_t fc) {                         /* end of the mission frame, before Driver 1's physics */
    if (!c534_on() || !s_u2_run || s_u2.magic != U2_MAGIC || !(u2_hdr(&s_u2)[H_TYPE] & 2) || s_u2_foot_done || fc >= 2u) return;
    static uint32_t told = 0xFFFFFFFFu;
    s_c534_y = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu); s_c534_y4 = (int32_t)psx_mod_read_word(U2_CAR0 + 0x28u); s_c534_have = 1;
    psx_mod_write_word(U2_CAR0 + 0x1Cu, (uint32_t)(s_c534_y + 4000)); psx_mod_write_word(U2_CAR0 + 0x28u, (uint32_t)(s_c534_y4 + 4000 * 16));
    for (uint32_t o = 0x40u; o <= 0x54u; o += 4u) psx_mod_write_word(U2_CAR0 + o, 0u);
    if (u2_log() && told != fc) { told = fc; fprintf(stdout, "driver.chicago: U2 C534 f%u on-foot start pending: player car held out of the intro cars' way\n", (unsigned)fc); }
}
static void c619_pre_core(void);                          /* C619 (#198, u2_c619.c) */
static void c561r_foot_start(void);                       /* C561 r2 (#198, chicago/c562/c562_spawn.c) */
static void c561r_frame(void);
static void u2_frame_entry(void) {
    if (!s_u2_run || !s_u2_guest || !psx_mod_game_started()) return;
    uint32_t fc = psx_mod_read_word(U2_FRAME);
    if (fc == s_u2_last_fc) return;
    s_u2_last_fc = fc;
    u2_state_load();                                          /* (the zero-block words are cleared by Driver 1's level start) */
    if (s_u2.magic != U2_MAGIC) return;
    c619_pre_core();                                          /* C619 (#198): the lead's damage rules before the core reads it (CHI_C619) */
    c561r_frame();                                            /* C561 r2 (#198, CHI_C561R): the own-car target follows the picked car */
    int32_t* h = u2_hdr(&s_u2);
    /* C534 (Infrastructure #184, 20.11., user probe 55 M38 'Chase the gunman': 'damage sound at the mission start, spawned cars placed
     * badly'). Cause (runner i184_start, M38 with CHI_C457_WATCH): an on-foot start keeps Driver 1's player CAR 0 at the start point
     * until C204's on-foot start at game frame 2, but the intro's kept / stream cars are made at core frame 1 - M38's target-2 car
     * (model 4) is placed 460 D1 from car 0 = boxes overlapping -> Driver 1's car-car response hits it (damage 917 at the first
     * sample) and plays the crash sound. Driver 2 (mission.c LoadMission: type & 2 -> PlayerStartInfo type 2 = Tanner, no player
     * car exists; handling.c CheckCarToCarCollisions skips CONTROL_TYPE_NONE). CHI_C534=1 (runtime, default OFF): until the on-foot
     * start, car 0 is held 4000 above its start during Driver 1's physics only (y boxes apart: CheckCarToCarCollisions' y0 / y1 test),
     * velocity 0: lifted at the end of the mission frame, its own height back at the next frame's entry (the core's car placement
     * and C204's on-foot start read the real height). */
    c534_restore();                                          /* C534 (#184): car 0 back at its own height before the core / C204 read it */
    if ((h[H_TYPE] & 2) && !s_u2_foot_done && fc >= 2u) {   /* LoadMission: type & 2 = start on foot (PlayerStartInfo type 2) */
        /* #114 C349 (CHI_U2_C349, default OFF): C204 keeps the camera view it finds at the on-foot start as the view for
         * the next car (Driver 2 lastCarCameraView, pedest.c SetupGetOutCar / players.c ChangePedPlayerToCar). The intro
         * cutscene (#99, triggered at core frame 1) already drives the camera then (fixed mode 5): M1's car camera stayed
         * the cutscene's. Driver 2 sets the player on foot in LoadMission BEFORE the intro and its cutscene camera never
         * touches lastCarCameraView: C204 is given the player's camera from before the cutscene (u2kp_start's save) */
        int c349 = u2_c349_on() && u2_cutplay_on() && s_u2.kp_state == 2;
        uint8_t m349 = c349 ? psx_mod_read_byte(0x80096897u) : 0;
        if (c349) psx_mod_write_byte(0x80096897u, (uint8_t)s_u2.kp_save[0]);
        c561r_foot_start();                                   /* C561 r2 (#198, CHI_C561R): C204 parks the picked car as the own car */
        int ok349 = chi_c204_start_on_foot();
        if (c349) {
            psx_mod_write_byte(0x80096897u, m349);           /* (the cutscene camera of this frame stays) */
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 C349 on-foot start during the intro: car camera view %d (cutscene %d)\n",
                                  (int)s_u2.kp_save[0], (int)m349);
        }
        if (ok349) s_u2_foot_done = 1;
        if (ok349 && c401_cam_on() && !(u2_cutplay_on() && s_u2.kp_state)) chi_c204_u2_foot_cam();   /* C401: no intro playing */
        else if (fc > 60u && !s_u2_foot_done) { s_u2_foot_done = 1; fprintf(stdout, "driver.chicago: U2 on-foot start failed (on foot option off?)\n"); }
    }
    if (!s_c354_done && fc >= 2u) u2_c354_start_car(h);      /* C354 (#115): Driver 2's playerCarModel / playerCarColour */
    if (s_c354_m && (fc % 30u) == 2u)                         /* C372 (#115): its exact Driver 2 paint (CHI_C372) */
        c372_apply(h[H_CITY], u2_night_level(h[H_TIME]), s_c354_m, s_c354_p);
    if (psx_mod_read_word(U2_COPCAP) != (uint32_t)s_u2.cop_max) psx_mod_write_word(U2_COPCAP, (uint32_t)s_u2.cop_max);   /* maxCopCars */
    u2_cops_apply();                                          /* #78: gCopMaxPowerScale / gCopDesiredSpeedScale / auto limits */
    u2_c518_frame();                                          /* C518 (#176): gang missions' cops = resident model slot 3 (CHI_C518) */
    u2_c540_frame();                                          /* C540 (#185): no police radio in D2's no-cop-speech missions (CHI_C540) */
    /* test aid (CHI_U2_TEST=1, runner logic tier; never in a probe): status +0xE0 = car k -> Tanner stands at its left door */
    if (u2_test()) {
        int k = (int)psx_mod_read_word(s_u2_guest + 0xE0u);
        if (k >= 1 && k <= U2_NTRAFFIC) {
            uint32_t c = U2_CAR(k);
            int32_t cx = (int32_t)psx_mod_read_word(c + 0x18u), cz = (int32_t)psx_mod_read_word(c + 0x20u);
            int32_t hd = (int32_t)(psx_mod_read_word(c + 0xF8u) & 4095u), sd = (hd + 3072) & 4095;
            int32_t side = (int32_t)psx_mod_read_word(s_u2_guest + 0xE4u);   /* +0xE4: distance from the centre (0 = 260) */
            if (side <= 0 || side > 2000) side = 260;
            int32_t tx = cx + ((s_d2sf_sin[sd] * side) >> 12) + ((s_d2sf_sin[hd] * (side * 80 / 260)) >> 12);
            int32_t tz = cz + ((s_d2sf_cos[sd] * side) >> 12) + ((s_d2sf_cos[hd] * (side * 80 / 260)) >> 12);
            int ok = chi_c204_test_tanner_at(tx, tz, (sd + 2048) & 4095);
            fprintf(stdout, "driver.chicago: U2 test: Tanner at car %d's door (%d, %d): %d\n", k, (int)tx, (int)tz, ok);
            psx_mod_write_word(s_u2_guest + 0xE0u, 0);
        }
        /* #87 round 5 test aid: status +0xB8 = 1 -> the player's car hops to (+0xB0, +0xB4) (D1 x / z) in one go at the mission
         * frame's entry (the runner's byte writes would race the cutscene move); height and heading kept */
        if (psx_mod_read_word(s_u2_guest + 0xB8u) == 1u) {
            int32_t hx = (int32_t)psx_mod_read_word(s_u2_guest + 0xB0u), hz = (int32_t)psx_mod_read_word(s_u2_guest + 0xB4u);
            const uint32_t B0 = U2_CAR0;
            psx_mod_write_word(B0 + 0x18u, (uint32_t)hx); psx_mod_write_word(B0 + 0x20u, (uint32_t)hz);
            psx_mod_write_word(B0 + 0x24u, (uint32_t)(hx << 4)); psx_mod_write_word(B0 + 0x2Cu, (uint32_t)(hz << 4));
            psx_mod_write_word(B0 + 0xC8u, (uint32_t)hx); psx_mod_write_word(B0 + 0xD0u, (uint32_t)hz);
            psx_mod_write_word(s_u2_guest + 0xB8u, 0);
            fprintf(stdout, "driver.chicago: U2 test: player car hop to %d %d\n", (int)hx, (int)hz);
        }
    }
    U2Player p;
    u2_player(&p);
    c453_frame(0);                                             /* C453 (#155): the world centre's region reloaded after a jump (CHI_C453) */
    if (u2_cutplay_on()) {                                    /* #99 C317: a played cutscene pauses the mission (HandleMission returns) */
        if (s_u2.kp_state) {
            u2e2_frame();                                     /* (StepEvents runs on: M3's train, ferries) */
            u2kp_frame();
            u2_c388_cut_frame();                          /* C388 (#126): DoCutsceneSound's forced sirens (M5 intro) */
            u2_trucks_frame();
            u2kp_status();
            u2_state_store();
            u2_status_write(&p, -1, 0, 0);
            c534_lift(fc);                                    /* C534 (#184): also while the intro plays */
            return;
        }
        u2kp_reset();                                        /* (rewound out of a cutscene: nothing stays patched) */
    }
    U2Env e = { NULL, u2_create_car, u2_car_info, u2_note, (u2_train_on() || u2e2_city()) ? u2_event_pos : NULL, c449_pct(),
                u2_c530_needed };
    int was_over = s_u2.over, msg0 = s_u2.msg_timer[0] ? s_u2.msg_off[0] : -1;
    {   /* #87 round 5: M33's limo (civ_ai.c CreateNewNode): limoId, the player's siren (Driver 1 player cop mode 0x80096840,
         * siren word 0x80097080 toggled by R1 = Driver 2's horn.on of a siren car) */
        int lk = 0;
        for (int i = 0; i < U2_MAX_TARGETS; i++) { int32_t* t = u2_tgt(&s_u2, i); if (t[T_TYPE] == TGT_CAR && t[T_D9] == 2 && t[T_D6] > 0) lk = t[T_D6]; }
        /* #90 r2: the limo (record state 10) had the lead car's probe drift: Driver 1's dispatcher adds its 500 look-ahead to
         * car +0xC8 / +0xD0 every frame of a non-parked record and only a placement resets it -> after ~65 s of driving it was
         * despawned + taken back (u2_car_info's undo) every frame (u2_limo: 684 times). Probe = the car's position each frame */
        if (lk >= 1 && lk <= U2_NTRAFFIC && u2_rec_live(lk) && psx_mod_read_byte(U2_REC(lk - 1) + 1u) == (uint8_t)C129_STATE) {
            psx_mod_write_word(U2_CAR(lk) + 0xC8u, psx_mod_read_word(U2_CAR(lk) + 0x18u));
            psx_mod_write_word(U2_CAR(lk) + 0xD0u, psx_mod_read_word(U2_CAR(lk) + 0x20u));
        }
        /* #87 round 6: Driver 2's siren starts OFF (main.c player[i].horn.on = 0 at the game start, players.c InitPlayer
         * horn.on = 0) and the horn button toggles it on a siren car (handling.c ProcessCarPad: horn.on ^= 8 on a press;
         * Driver 1's FUN_8001FF24 has the same rule on 0x80097080), but Driver 1's player cop mode keys it ON at the level
         * start: inside a D2 mission it is set off at the mission's first frames (Driver 1's own cop modes / Take a Ride
         * keep Driver 1's start) */
        if (s_u2.frame <= 3 && psx_mod_read_word(0x80096840u) != 0u && psx_mod_read_word(0x80097080u) != 0u) {
            psx_mod_write_word(0x80097080u, 0u);
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d player cop siren off at the start (Driver 2 horn.on = 0)\n", (int)s_u2.frame);
        }
        int sir = !chi_c204_u2_foot() && psx_mod_read_word(0x80096840u) != 0u;
        int horn = sir && psx_mod_read_word(0x80097080u) != 0u;
        {   /* C400 test aid CHI_U2_M33_PO=N: the siren counts as on from core frame N (exact pull-over timing; off by default) */
            static int pof = -2;
            if (pof == -2) { const char* e = getenv("CHI_U2_M33_PO"); pof = e && *e ? atoi(e) : -1; }
            if (pof > 0 && (int)s_u2.frame >= pof && !chi_c204_u2_foot()) sir = horn = 1;
        }
        static int was_po;
        c129_set_limo(s_u2.mission == 33 ? 33 : -1, lk, sir, horn);
        int po = c129_limo_pullover();
        if (po != was_po && u2_log()) fprintf(stdout, "driver.chicago: U2 f%d limo pull-over %d (siren %d, horn %d)\n",(int)s_u2.frame, po, sir, horn);
        was_po = po;
    }
    p.wrecked_by_engine |= u2e2_tanner_killed();              /* #89 r2: Tanner hit by M22's Vegas train (objcoll.c pad) */
    u2e2_frame();                                             /* #89: StepEvents (doors, ferry / boat, helicopter) */
    c791_step(&e);                                            /* C791 (#310): StepEvents' DetonatorTimer, M23 (CHI_C791) */
    u2_frame(&s_u2, &e, &p);
    c789_stopcops_frame();                                    /* C789 (#307): CopControl1's gStopCops (CHI_C789) */
    c617_frame();                                             /* C617 / C614 (#198): bomb-car beep, C4 plant / ticks / detonation camera */
    u2e2_after();                                             /* #89: door collision (shape flag 0x10 while open) */
    u2_test_win_apply();                                      /* #86 test aid CHI_U2_TEST_WIN (off by default) */
    u2_chase_frame();                                         /* #79: TriggerChase + one stream-car frame */
    u2_chase_write(1);
    c386_chase_frame();                                       /* C386 (#125): the stream car's scripted driver (CHI_C386) */
    c353_frame();                                             /* C353 (#115): contacts + the chase path guard (CHI_C353) */
    c450_frame();                                             /* C450 (#154): chase / lead cars smash smashables (CHI_C450) */
    c440_frame();                                             /* C440 (#145): DoSounds' 'annoying lead car horn' (CHI_C440) */
    c371_frame();                                             /* C371 (#115): Driver 2's DamageBar through Driver 1's bar */
    u2b_frame(&p);                                            /* U2-B: test aids (CHI_U2_TEST only) */
    u2_bombs_frame();                                         /* #90: HandleThrownBombs + HandleExplosion (CHI_U2_BOMBS) */
    u2_trucks_frame();                                        /* #87: M7's trucks: EventCop collision + C240 draw records */
    u2_vans_frame();                                          /* #98 C316: M7's vans drive a bit then stop */
    c386_vans_frame();                                        /* C389 (#125): ... as real cars (CHI_C386) */
    c425_pre();                                               /* C425 (#144): the heavy parked vans' pose before Driver 1's physics (CHI_C425 bit 2) */
    u2_rubber_band(&p);                                       /* #79: ProcessCarPad's chase rubber band (player thrust) */
    u2_c388_frame();                                          /* C388 (#126): PassiveCopTasks for the mission's cop targets */
    u2_music_frame();                                         /* #102 C319: FunkUpDaBGMTunez (mission start / pursuit / lost) */
    if (s_u2.rb_num) psx_mod_write_word(0x800933B8u, u2_thrs_adjust(s_u2_thrs_base));
    if (u2_log() && s_u2.msg_timer[0] && s_u2.msg_off[0] != msg0 && u2_string(&s_u2, s_u2.msg_off[0]))
        fprintf(stdout, "driver.chicago: U2 f%d message '%s'\n", (int)s_u2.frame, u2_string(&s_u2, s_u2.msg_off[0]));
    if (s_u2.over && !was_over && c452_mode() && s_u2.c386_on == 1) c386_summary("mission over");   /* C452 (#155): the chase numbers when the mission ends first */
    if (s_u2.over && !was_over && u2_log())
        fprintf(stdout, "driver.chicago: U2 f%d mission %s (reason %d, timer %d s)\n", (int)s_u2.frame,
                s_u2.over == U2_OVER_COMPLETE ? "complete" : "failed", (int)s_u2.fail_reason, u2_timer_seconds(&s_u2));
    if (s_u2.over && !was_over && s_u2.over != U2_OVER_COMPLETE) c449_fail_note(&p);   /* C449 (#154): the chase / tail distance at a fail (log) */
    chi_c204_u2_doors(s_u2.lock_doors);                      /* #77: SetDoorsLocked (TannerStuckInCar) */
    if (s_u2.over && !s_u2_ended_done) psx_mod_write_word(U2_OVERW, 1u);   /* gStopPadReads: control off during the delay */
    if (s_u2.ended && !s_u2_ended_done) {                   /* EnablePause(gameover / complete) = Driver 1's end of a game */
        s_u2_ended_done = 1;
        psx_mod_write_word(U2_OVERW, 1u);
        psx_mod_write_word(U2_EXIT, u2_story_end());   /* #86 C288: 1 = Driver 1's game over menu; story + complete: 3 = next mission */
        fprintf(stdout, "driver.chicago: U2 mission %d ended: %s\n", s_u2.mission, s_u2.over == U2_OVER_COMPLETE ? "complete" : "failed");
    }
    int32_t tx = 0, tz = 0; int kind = 0;
    int tg = u2_active_target(&s_u2, &e, &tx, &tz, &kind);
    s_u2_tpos[0] = tg >= 0 ? u2_to_d1(tx, 0) : 0; s_u2_tpos[1] = 0x7FFFFFFF; s_u2_tpos[2] = tg >= 0 ? u2_to_d1(tz, 1) : 0;
    u2_c315_targets(&p);                                      /* C315 (#98): every marked target, Driver 2's rules */
    u2_state_store();
    u2_status_write(&p, tg, tx, tz);
    c534_lift(fc);                                            /* C534 (#184): on-foot start pending -> car 0 out of the cars' way */
}

#include "u2_bombs.c"      /* #90: Driver 2's thrown bombs / explosions (CHI_U2_BOMBS) */

/* ---- #90: Driver 2's lead AI (M14 / M28 / M34: the car to chase and wreck) ------------------------------------------ */
/* mission.c MRCreateCar for a car target of type 3 without RANDOMCHASE: CreateStationaryCivCar, then InitPlayer(&SecondPlayer,
 * car, CONTROL_TYPE_LEAD_AI) -> InitLead (hndType 5); every frame main.c's CONTROL_TYPE_LEAD_AI case runs leadai.c FreeRoamer
 * (a random road route: junction exit weights from the mission's ROUTE_INFO, an obstacle map of the cell objects' collision
 * boxes and the cars ahead, handbrake turns, panic swerves, unstuck reversing, FakeMotion along the roads while > 15900 from
 * the player) and ProcessCarPad (hndType 5: thrust 3000 / 4000 / 4900 / 6000 the CLOSER the player). Port: the AI = the C129
 * core (chicago/c129/d2lead.cpp, host + mipsel), the car = Driver 1's (record state 10 = C129_STATE: Driver 1's handler empty,
 * physics on; Driver 1's StepOneCar = Driver 2's handling code, C129) with Driver 2's controls written into it (+0xF4 wheel
 * angle, +0xF0 thrust x 1.32, +0xFC handbrake, +0x100 wheelspin) before the physics (c129_timestep_entry, after C129's frame);
 * FakeMotion = the record parked (state 1) and placed on the road each frame, InitCarPhysics at targetDir when the player gets
 * within 15900 again. bcollide.c's lead damage rules (only a hit by the player car counts; walls / other cars only within 50
 * frames of one, halved) = a filter on the Driver 1 damage word; FreeRoamer's flipped / sinking damage (+100 a frame).
 * Wrecked (totalDamage >= maxDamage: the core's NewLeadDelay / SetConfusedCar) = no thrust, handbrake, wheel straight.
 * State in U2State (ld_*: guest memory, rewind / replays / save states restore it). Not ported: LeadHorn (sound), the
 * DamageBar drawing. CHI_U2_LEADAI (runtime, default ON inside CHI_U2 since #90's tests; =0 off); host binding, the AI core builds for mipsel (M8). */
#include "../c129/d2lead.h"
typedef char u2_lead_save_fits[(sizeof(LEAD_SAVE) <= sizeof(((U2State*)0)->ld_save)) ? 1 : -1];   /* the guest slot holds it */
static int u2_leadai_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_LEADAI"); v = !(e && *e == '0'); } return v; }   /* default ON inside CHI_U2 since #90's tests (u2_lead), =0 off */
static int u2_leadlog(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_LEADLOG"); v = e && *e ? atoi(e) : 0; } return v; }
static int u2_is_lead(int k) { return k >= 1 && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.ld_on && s_u2.ld_slot == k; }
static int c422_owns(int k);                              /* C422 (#144, u2_cutplay.c): a played cutscene's sounding stream car */
static int u2_rec_lead(int r) { return u2_on() && s_u2_guest && (u2_is_lead(r + 1) || c386_owns(r + 1) || c422_owns(r + 1)); }   /* C129 (driver_chicago.c): leave it alone (+ C386's cars) */
static LEAD_PARAMETERS s_ld_lv;
static const unsigned int* s_ld_jf;
static int s_ld_nj;
/* mission.c LoadMission: ROUTE_INFO at MissionStrings + header->route (nJunctions, the junction words, LEAD_PARAMETERS) */
static int u2_lead_route(void) {
    int32_t r = u2_hdr(&s_u2)[H_ROUTE];
    if (r <= 0 || s_u2.strings_off + r + 4 + 4000 + (int32_t)sizeof(LEAD_PARAMETERS) > s_u2.data_len) return 0;
    const uint8_t* ri = s_u2.data + s_u2.strings_off + r;
    memcpy(&s_ld_nj, ri, 4);
    if (s_ld_nj < 0 || s_ld_nj > 1000) return 0;
    s_ld_jf = (const unsigned int*)(ri + 4);
    memcpy(&s_ld_lv, ri + 4 + 4000, sizeof s_ld_lv);
    return 1;
}
/* the cell objects of Driver 2 map cell (cx, cz) with their collision boxes (the u2_world asset, as UpdateRoadPosition's
 * GetFirstPackedCop / QuickUnpackCellObject loop sees them) */
static int u2_lead_cells(void* u, int cx, int cz, LEAD_BOX* out, int max) {
    (void)u;
    const U2WCtx* c = &s_u2w;
    if (!c->cellhead) return 0;
    int n = 0;
    int32_t x0 = cx * 2048 - s_d2sf_halfx, z0 = cz * 2048 - s_d2sf_halfz;
    for (int32_t gx = x0 >> 11; gx <= (x0 + 2047) >> 11; gx++)
        for (int32_t gz = z0 >> 11; gz <= (z0 + 2047) >> 11; gz++)
            for (int i = c->cellhead[u2w_cell_of(gx << 11, gz << 11)]; i >= 0; i = c->next[i]) {
                const U2WObj* o = &c->obj[i];
                if ((o->x >> 11) != gx || (o->z >> 11) != gz) continue;
                if ((o->x + s_d2sf_halfx) >> 11 != cx || (o->z + s_d2sf_halfz) >> 11 != cz) continue;
                const U2WMdl* m = &c->mdl[o->model];
                for (int k = 0; k < m->n && n < max; k++) {
                    const int16_t* cp = m->box + 10 * k;      /* type, xpos, ypos, zpos, flags, yang, empty, xsize, ysize, zsize */
                    LEAD_BOX* b = &out[n++];
                    b->x = o->x; b->y = o->y; b->z = o->z; b->yang = o->yang;
                    b->type = cp[0]; b->xpos = cp[1]; b->ypos = cp[2]; b->zpos = cp[3]; b->cyang = cp[5];
                    b->xsize = cp[7]; b->ysize = cp[8]; b->zsize = cp[9]; b->flags2 = m->flags2;
                }
            }
    return n;
}
/* hd.wheel[i].surface & 7 (wheelforces.c: 1 water / deep water, 3 sand) at a D2 point */
static int u2_lead_surf(int32_t x2, int32_t y2, int32_t z2) {
    const uint8_t* pl = s_d2sf ? d2sf_cell(x2, z2, y2) : NULL;
    if (!pl) return 0;
    int s = le16(pl);
    return (s == 6 || s == 9) ? 1 : s == 11 ? 3 : 0;
}
/* the Driver 1 car k as leadai.c's CAR_DATA view (D2 units: x / z as C129's mirror, y = -D1 y / 1.32 as c3_place) */
static void u2_lead_read(int k, int d2model, LEAD_CARDATA* cp, LEAD_COS* cos) {
    uint32_t a = U2_CAR(k);
    LEAD_CAR keep = cp->ai.l;
    memset(cp, 0, sizeof *cp);
    cp->ai.l = keep;
    cp->id = k;
    int32_t x1 = (int32_t)psx_mod_read_word(a + 0x18u), y1 = (int32_t)psx_mod_read_word(a + 0x1Cu), z1 = (int32_t)psx_mod_read_word(a + 0x20u);
    cp->hd.where.t[0] = c3_d2(x1, 0); cp->hd.where.t[1] = (int32_t)lround(-y1 / 1.32); cp->hd.where.t[2] = c3_d2(z1, 1);
    for (uint32_t i = 0; i < 9u; i++) cp->hd.where.m[i / 3u][i % 3u] = (short)psx_mod_read_half(a + 4u + 2u * i);
    cp->hd.direction = (int)(psx_mod_read_word(a + 0xF8u) & 4095u);
    cp->hd.speed = (int)lround((int32_t)psx_mod_read_word(a + 0x108u) / 1.32);
    cp->hd.wheel_speed = (int)lround((int32_t)psx_mod_read_word(a + 0x104u) / 1.32);
    cp->st.n.linearVelocity[0] = (int)lround((int32_t)psx_mod_read_word(a + 0x40u) / 1.32);
    cp->st.n.linearVelocity[1] = (int)lround((int32_t)psx_mod_read_word(a + 0x44u) / 1.32);
    cp->st.n.linearVelocity[2] = (int)lround((int32_t)psx_mod_read_word(a + 0x48u) / 1.32);
    cp->st.n.angularVelocity[1] = (int32_t)psx_mod_read_word(a + 0x50u);
    cp->wheel_angle = (int32_t)psx_mod_read_word(a + 0xF4u);
    cp->thrust = (int)lround((int32_t)psx_mod_read_word(a + 0xF0u) / 1.32);
    cp->handbrake = (char)psx_mod_read_word(a + 0xFCu);
    { int ab = (int8_t)psx_mod_read_byte(a + 0x17Cu + 2u); cp->hd.autoBrake = (char)(ab > 0 && c386_grip_state() ? ab : 0); }   /* C386 (#125): ProcessCarPad's autoBrake carried in car +0x17E */
    cp->wheelspin = (char)psx_mod_read_word(a + 0x100u);
    uint32_t mx = psx_mod_read_half(U2_MAXDMG);
    cp->totalDamage = mx ? (int)((int64_t)psx_mod_read_half(a + 0x17Cu) * s_u2.max_damage / (int64_t)mx) : 0;
    /* car_cosmetics[model]: the mission model's colBox / powerRatio (LEVELS/<CITY>.LCF), else Driver 1's box */
    int32_t bx, bz;
    c3_box((uint32_t)k, a, &bx, &bz);
    cos->colBox.vx = (short)lround(bx / 1.32); cos->colBox.vy = 120; cos->colBox.vz = (short)lround(bz / 1.32); cos->powerRatio = 4096;
    if (s_u2w_lcf && d2model >= 0 && 4 * d2model + 4 <= s_u2w_lcfn) {
        int32_t co = u2w_le32(s_u2w_lcf + 4 * d2model);
        if (co > 0 && co + (long)sizeof(U2Cos) <= s_u2w_lcfn) {
            U2Cos uc; memcpy(&uc, s_u2w_lcf + co, sizeof uc);
            cos->colBox.vx = uc.colBox.vx; cos->colBox.vy = uc.colBox.vy; cos->colBox.vz = uc.colBox.vz; cos->powerRatio = uc.powerRatio;
        }
    }
    cp->ap.carCos = cos;
    /* wheels 1 / 3 (the rear pair): Driver 2's surface under them */
    int32_t hd = cp->hd.direction, s = s_d2sf_sin[hd], c = s_d2sf_cos[hd];
    for (int w = 1; w <= 3; w += 2) {
        int32_t side = (w == 1 ? -1 : 1) * cos->colBox.vx * 3 / 4, back = -cos->colBox.vz * 3 / 4;
        int32_t wx = cp->hd.where.t[0] + ((s * back + c * side) >> 12), wz = cp->hd.where.t[2] + ((c * back - s * side) >> 12);
        cp->hd.wheel[w].surface = u2_lead_surf(wx, cp->hd.where.t[1], wz);
    }
}
/* valid_region (replays.c) at InitLead: the region of (x, z) is one of the 2 x 2 regions Driver 2 keeps round the player
 * (map.c ControlMap: the player's region + its neighbours on the player's side) */
static int u2_lead_region_ok(int32_t x, int32_t z, int32_t px, int32_t pz) {
    int32_t rx = x >> 16, rz = z >> 16, prx = px >> 16, prz = pz >> 16;
    int32_t ox = (px & 0xFFFF) < 0x8000 ? -1 : 1, oz = (pz & 0xFFFF) < 0x8000 ? -1 : 1;
    return (rx == prx || rx == prx + ox) && (rz == prz || rz == prz + oz);
}
static void u2_lead_env(LEAD_ENV* env, const LEAD_CARDATA* cp) {
    memset(env, 0, sizeof *env);
    env->cell_boxes = u2_lead_cells;
    env->surface_index = c261_on() ? c261_road_in_cell : NULL;   /* Driver 2's own road lookup (junctions included) */
    env->units_across_halved = s_d2sf_halfx; env->units_down_halved = s_d2sf_halfz;
    int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    env->player_x = c3_d2(px, 0); env->player_z = c3_d2(pz, 1);
    env->player_car = chi_c204_u2_foot() ? -1 : 0;
    env->player_car_x = env->player_x; env->player_car_z = env->player_z;
    env->player_car_speed = (int)lround((int32_t)psx_mod_read_word(U2_CAR0 + 0x108u) / 1.32);
    env->camera_cnt = s_u2.frame;
    env->region_ok = u2_lead_region_ok(cp->hd.where.t[0], cp->hd.where.t[2], env->player_x, env->player_z);
    env->junction_flags = s_ld_jf; env->n_junction_flags = s_ld_nj;
    env->mirror_y_neg = 1;                                   /* c3_mirror_as: y = +D1 y / 1.32 (Driver 2 y is down) */
}
static int u2_lead_start(int k, const int32_t* t) {
    if (!u2_leadai_on() || c129_mode() != 1 || c129_city_sync() < 0 || !u2_lead_route()) return 0;
    u2_chase_assets(s_u2.mission);                           /* the u2 world (cell boxes) + the city's car cosmetics */
    if (!s_d2sf) d2sf_load();
    LEAD_CARDATA cp; LEAD_COS cos; LEAD_ENV env; LEAD_SAVE sv;
    memset(&cp, 0, sizeof cp);
    u2_lead_read(k, t[T_D7], &cp, &cos);
    u2_lead_env(&env, &cp);
    c129_lead_init(&sv, &cp, &env, &s_ld_lv);
    s_u2.ld_on = 1; s_u2.ld_slot = k; s_u2.ld_ti = (int32_t)((t - u2_tgt(&s_u2, 0)) / 16); s_u2.ld_fake = 0;
    s_u2.ld_dmg = (int32_t)psx_mod_read_half(U2_CAR(k) + 0x17Cu);
    if (c440_r2()) c440_init();                              /* C440 (#145): REDRIVER2's InitLead -> InitLeadHorn (CHI_C440_R2 only) */
    memcpy(s_u2.ld_save, &sv, sizeof sv);
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d lead AI: target %d car %d road %#x (region %d, %d junction words, colBox %d/%d/%d power %d)\n",
                          (int)s_u2.frame, (int)s_u2.ld_ti, k, sv.l.currentRoad, env.region_ok, s_ld_nj, cos.colBox.vx, cos.colBox.vy,
                          cos.colBox.vz, cos.powerRatio);
    return 1;
}
/* the player's car touches car k (both Driver 1 boxes + a margin; separating axes) */
static int u2_lead_contact(int k) {
    uint32_t a = U2_CAR0, b = U2_CAR(k);
    int32_t ax, az, bx, bz;
    c3_box(0u, a, &ax, &az); c3_box((uint32_t)k, b, &bx, &bz);
    double px = (int32_t)psx_mod_read_word(a + 0x18u), pz = (int32_t)psx_mod_read_word(a + 0x20u);
    double qx = (int32_t)psx_mod_read_word(b + 0x18u), qz = (int32_t)psx_mod_read_word(b + 0x20u);
    double ha = (psx_mod_read_word(a + 0xF8u) & 4095u) * (3.14159265358979 / 2048.0), hb = (psx_mod_read_word(b + 0xF8u) & 4095u) * (3.14159265358979 / 2048.0);
    double ex[2] = { ax + 60.0, bx + 60.0 }, ez[2] = { az + 60.0, bz + 60.0 }, h[2] = { ha, hb }, dx = qx - px, dz = qz - pz;
    for (int i = 0; i < 2; i++)
        for (int ax2 = 0; ax2 < 2; ax2++) {   /* axis: car i's length (sin, cos) or width (cos, -sin) */
            double ux = ax2 ? cos(h[i]) : sin(h[i]), uz = ax2 ? -sin(h[i]) : cos(h[i]), r = 0;
            for (int j = 0; j < 2; j++) {
                double lx = sin(h[j]), lz = cos(h[j]), wx = cos(h[j]), wz = -sin(h[j]);
                r += fabs(ux * lx + uz * lz) * ez[j] + fabs(ux * wx + uz * wz) * ex[j];
            }
            if (fabs(ux * dx + uz * dz) > r) return 0;
        }
    return 1;
}
/* bcollide.c (DamageCar / CarBuildingCollision for CONTROL_TYPE_LEAD_AI): a hit by the player car counts and opens a 50 frame
 * window (takeDamage = 50); otherwise the damage is 0, or halved inside the window. Right after Driver 1's physics (c129
 * post-physics entry), so the core's next car_info never sees a wall hit. Test aid (CHI_U2_TEST): status +0x98 = 0xA5 << 24 | a
 * D2 damage value -> the lead's damage set to it (its baseline, not filtered) */
static void u2_lead_damage(void) {
    if (!s_u2_guest) return;
    u2_state_load();
    if (s_u2.magic != U2_MAGIC || s_u2.ld_on != 1) return;
    int k = s_u2.ld_slot;
    if (!u2_rec_live(k)) return;
    uint32_t car = U2_CAR(k), mx = psx_mod_read_half(U2_MAXDMG);
    LEAD_SAVE sv; memcpy(&sv, s_u2.ld_save, sizeof sv);
    int32_t d1 = (int32_t)psx_mod_read_half(car + 0x17Cu);
    if (u2_test() && (psx_mod_read_word(s_u2_guest + 0x98u) >> 24) == 0xA5u && s_u2.max_damage > 0) {   /* (0xA5 << 24 | value: */
        d1 = (int32_t)((int64_t)(int32_t)(psx_mod_read_word(s_u2_guest + 0x98u) & 0xFFFFFFu) * mx / s_u2.max_damage);   /* tear-proof) */
        psx_mod_write_half(car + 0x17Cu, (uint16_t)d1); s_u2.ld_dmg = d1;
        psx_mod_write_word(s_u2_guest + 0x98u, 0);
        fprintf(stdout, "driver.chicago: U2 test: lead damage set to %d (D1)\n", (int)d1);
    }
    if (d1 > s_u2.ld_dmg) {
        int32_t inc = d1 - s_u2.ld_dmg;
        if (!chi_c204_u2_foot() && u2_lead_contact(k)) sv.l.takeDamage = 50;
        else if (sv.l.takeDamage == 0) inc = 0;
        else inc >>= 1;
        int32_t nd = s_u2.ld_dmg + inc;
        if (nd != d1) psx_mod_write_half(car + 0x17Cu, (uint16_t)nd);
        if (u2_leadlog()) fprintf(stdout, "driver.chicago: U2 f%d lead damage +%d -> +%d (window %d) = %d\n", (int)s_u2.frame, (int)(d1 - s_u2.ld_dmg),
                                  (int)inc, (int)sv.l.takeDamage, (int)nd);
        d1 = nd;
    }
    s_u2.ld_dmg = d1;
    memcpy(s_u2.ld_save, &sv, sizeof sv);
    u2_state_store();
}
/* one game frame (driver_chicago.c c129_timestep_entry, after C129's frame: the mirror is fresh; before the physics) */
static void u2_lead_frame(void) {
    if (!u2_on() || !s_u2_run || !s_u2_guest || !psx_mod_game_started()) return;
    u2_state_load();
    if (s_u2.magic != U2_MAGIC || !s_u2.ld_on) return;
    int k = s_u2.ld_slot;
    int32_t* t = u2_tgt(&s_u2, s_u2.ld_ti);
    uint32_t car = U2_CAR(k), rec = U2_REC(k - 1);
    if (t[T_TYPE] != TGT_CAR || t[T_D6] != k || !u2_rec_live(k) || s_u2.over || c129_mode() != 1 || c129_city_sync() < 0) {
        if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d lead AI off (car %d: slot %d, live %d, over %d)\n", (int)s_u2.frame, k,
                              (int)t[T_D6], u2_rec_live(k), (int)s_u2.over);
        if (t[T_D6] == k && u2_rec_live(k)) { psx_mod_write_byte(rec + 1u, 1u); psx_mod_write_word(rec + 0x28u, 0xFFFFFFFFu); }   /* parked again */
        s_u2.ld_on = 0;
        u2_state_store();
        return;
    }
    LEAD_SAVE sv; memcpy(&sv, s_u2.ld_save, sizeof sv);
    /* test aid (CHI_U2_TEST=1, runner u2_lead; never in a probe): status +0x90 = 1 -> the lead car hops 3000 ahead of the player's
     * car (his heading, height by Driver 2's ground), its road there; it leaves FakeMotion next frame (the runner's poses take
     * seconds while the fast copy's FakeMotion runs ~3x) */
    uint32_t hopw = u2_test() ? psx_mod_read_word(s_u2_guest + 0x90u) : 0u;   /* (2 = facing the player) */
    if (hopw == 1u || hopw == 2u) {
        int32_t px = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), py = (int32_t)psx_mod_read_word(U2_CAR0 + 0x1Cu), pz = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
        int32_t ph = (int32_t)(psx_mod_read_word(U2_CAR0 + 0xF8u) & 4095u);
        int32_t hx = px + ((s_d2sf_sin[ph] * 3000) >> 12), hz = pz + ((s_d2sf_cos[ph] * 3000) >> 12);
        for (int dd = 3000; dd >= 1500 && c261_on(); dd -= 500) {   /* an on-road spot ahead (else the player's own road below) */
            int32_t qx = px + ((s_d2sf_sin[ph] * dd) >> 12), qz = pz + ((s_d2sf_cos[ph] * dd) >> 12);
            if (c261_road_in_cell(c3_d2(qx, 0), c3_d2(qz, 1)) >= 0) { hx = qx; hz = qz; break; }
        }
        int32_t hd = hopw == 2u ? (ph + 2048) & 4095 : ph;
        c3_place(car, hx, hz, hd, INT32_MIN);
        int32_t vy = (int32_t)lround(-py / 1.32), g0 = c3_ground(c3_d2(px, 0), c3_d2(pz, 1), vy), g1 = c3_ground(c3_d2(hx, 0), c3_d2(hz, 1), vy);
        int32_t hy = py - (g0 != INT32_MIN && g1 != INT32_MIN ? (int32_t)lround((g1 - g0) * 1.32) : 0);
        psx_mod_write_word(car + 0x1Cu, (uint32_t)hy); psx_mod_write_word(car + 0x28u, (uint32_t)(hy << 4));
        psx_mod_write_word(car + 0xC8u, (uint32_t)hx); psx_mod_write_word(car + 0xD0u, (uint32_t)hz);
        int r = c261_on() ? c261_road_in_cell(c3_d2(hx, 0), c3_d2(hz, 1)) : -1;
        if (r < 0 && c261_on()) r = c261_road_in_cell(c3_d2(px, 0), c3_d2(pz, 1));   /* (a stale far road would snap FakeMotion there) */
        if (r >= 0) sv.l.currentRoad = r;
        sv.l.targetDir = (short)hd; sv.l.direction = 0;
        psx_mod_write_word(s_u2_guest + 0x90u, 0);
        fprintf(stdout, "driver.chicago: U2 test: lead car %d hops ahead of the player (D1 %d, %d, road %#x)\n", k, (int)hx, (int)hz, r);
    }
    uint32_t mx = psx_mod_read_half(U2_MAXDMG);
    int32_t d1 = (int32_t)psx_mod_read_half(car + 0x17Cu);
    /* bcollide.c (DamageCar / CarBuildingCollision for CONTROL_TYPE_LEAD_AI): a hit by the player car counts and opens a 50
     * frame window (takeDamage = 50); otherwise the damage is 0, or halved inside the window */
    if (d1 > s_u2.ld_dmg) {
        int32_t inc = d1 - s_u2.ld_dmg;
        if (!chi_c204_u2_foot() && u2_lead_contact(k)) sv.l.takeDamage = 50;
        else if (sv.l.takeDamage == 0) inc = 0;
        else inc >>= 1;
        int32_t nd = s_u2.ld_dmg + inc;
        if (nd != d1) psx_mod_write_half(car + 0x17Cu, (uint16_t)nd);
        if (u2_leadlog()) fprintf(stdout, "driver.chicago: U2 f%d lead damage +%d -> +%d (window %d) = %d\n", (int)s_u2.frame, (int)(d1 - s_u2.ld_dmg),
                                  (int)inc, (int)sv.l.takeDamage, (int)nd);
        d1 = nd;
    }
    s_u2.ld_dmg = d1;
    int32_t d2 = mx ? (int32_t)((int64_t)d1 * s_u2.max_damage / (int64_t)mx) : 0;
    if (s_u2.ld_on == 2 || d2 >= t[T_D13]) {                 /* wrecked: SetConfusedCar (stops) */
        if (s_u2.ld_on != 2 && u2_log()) fprintf(stdout, "driver.chicago: U2 f%d lead car %d wrecked (damage %d of %d): confused\n", (int)s_u2.frame, k, (int)d2, (int)t[T_D13]);
        s_u2.ld_on = 2;
        if (s_u2.ld_fake) { psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE); s_u2.ld_fake = 0; }
        psx_mod_write_word(car + 0xF0u, 0); psx_mod_write_word(car + 0xF4u, 0); psx_mod_write_word(car + 0xFCu, 1); psx_mod_write_word(car + 0x100u, 0);
        memcpy(s_u2.ld_save, &sv, sizeof sv);
        u2_state_store();
        return;
    }
    u2_chase_assets(s_u2.mission);
    if (!u2_lead_route()) return;
    LEAD_CARDATA cp; LEAD_COS cos; LEAD_ENV env;
    cp.ai.l = sv.l;
    u2_lead_read(k, t[T_D7], &cp, &cos);
    u2_lead_env(&env, &cp);
    /* FreeRoamer: flipped or sinking (both rear wheels in water) -> totalDamage += 100 */
    if (sv.l.dstate != 8 && (cp.hd.where.m[1][1] < 100 || (cp.hd.wheel[1].surface == 1 && cp.hd.wheel[3].surface == 1)) && s_u2.max_damage > 0) {
        d1 += (int32_t)(100LL * mx / s_u2.max_damage);
        if (d1 > 0xFFFF) d1 = 0xFFFF;
        psx_mod_write_half(car + 0x17Cu, (uint16_t)d1);
        s_u2.ld_dmg = d1;
    }
    int restart = 0;
    uint32_t pad = c129_lead_step(&sv, &cp, &env, &s_ld_lv, &restart);
    if (sv.l.dstate == 8) {                                  /* FakeMotion: parked, moved along the road */
        c3_place(car, c3_d1(cp.hd.where.t[0], 0), c3_d1(cp.hd.where.t[2], 1), sv.l.targetDir & 4095, INT32_MIN);
        psx_mod_write_word(car + 0xFCu, 1u);
        /* Driver 1's dispatcher (FUN_8001A30C) despawns a record whose car +0xC8 / +0xD0 (its probe position) is beyond
         * ~40500 of the player, and its pool-full rule (FUN_80017AA0) drops the farthest by the same words: Driver 2 never
         * pings a lead car out (mission.c fails the target only when it is gone) -> the probe position stays at the player */
        psx_mod_write_word(car + 0xC8u, psx_mod_read_word(U2_CAR0 + 0x18u)); psx_mod_write_word(car + 0xD0u, psx_mod_read_word(U2_CAR0 + 0x20u));
        if (!s_u2.ld_fake && u2_log()) fprintf(stdout, "driver.chicago: U2 f%d lead car %d far (FakeMotion)\n", (int)s_u2.frame, k);
        s_u2.ld_fake = 1;
        psx_mod_write_byte(rec + 1u, 1u);
        psx_mod_write_word(rec + 0x28u, 0xFFFFFFFFu);
    } else {
        if (restart || s_u2.ld_fake) {                       /* InitCarPhysics(cp, pos, targetDir): at rest on the ground */
            c3_place(car, (int32_t)psx_mod_read_word(car + 0x18u), (int32_t)psx_mod_read_word(car + 0x20u), sv.l.targetDir & 4095, INT32_MIN);
            if (u2_log()) fprintf(stdout, "driver.chicago: U2 f%d lead car %d near: drives (dir %d)\n", (int)s_u2.frame, k, sv.l.targetDir & 4095);
            s_u2.ld_fake = 0;
        }
        if (psx_mod_read_byte(rec + 1u) != (uint8_t)C129_STATE) psx_mod_write_byte(rec + 1u, (uint8_t)C129_STATE);
        /* the dispatcher adds its 500 look-ahead to +0xC8 / +0xD0 every frame of a non-parked record and nothing resets it
         * for state 10: it drifted out of the despawn range after ~80 frames (despawn + undo every 2 frames) */
        psx_mod_write_word(car + 0xC8u, psx_mod_read_word(car + 0x18u)); psx_mod_write_word(car + 0xD0u, psx_mod_read_word(car + 0x20u));
        psx_mod_write_word(car + 0xF4u, (uint32_t)cp.wheel_angle);
        if (pad) psx_mod_write_word(car + 0xF0u, (uint32_t)(int32_t)lround(cp.thrust * 1.32));   /* (no pad: thrust kept, main.c) */
        psx_mod_write_word(car + 0xFCu, (uint32_t)(int32_t)cp.handbrake);
        psx_mod_write_word(car + 0x100u, (uint32_t)(int32_t)cp.wheelspin);
        if (c386_on() && c386_grip_state()) psx_mod_write_byte(car + 0x17Eu, (uint8_t)(cp.hd.autoBrake > 0 ? cp.hd.autoBrake : 0));   /* C386 (#125): D2's grip rule for the lead car */
    }
    if (u2_leadlog() > 0 && s_u2.frame % u2_leadlog() == 0)
        fprintf(stdout, "driver.chicago: U2 f%d lead car %d D2 (%d, %d) dir %d spd %d road %#x st %d pad %#x wa %d thr %d hb %d ws %d tgt (%d, %d) rf %d rp %d panic %d dmg %d/%d dist %d\n",
                (int)s_u2.frame, k, cp.hd.where.t[0], cp.hd.where.t[2], cp.hd.direction, cp.hd.speed, sv.l.currentRoad, sv.l.dstate, (unsigned)pad,
                cp.wheel_angle, cp.thrust, cp.handbrake, cp.wheelspin, sv.l.targetX, sv.l.targetZ, sv.l.roadForward, sv.l.roadPosition,
                sv.l.panicCount, (int)d2, (int)t[T_D13], (int)lround(hypot(cp.hd.where.t[0] - env.player_x, cp.hd.where.t[2] - env.player_z)));
    /* runner status words (+0x80 on | dstate << 8 | fake << 16, +0x84 car, +0x88 D2 damage, +0x8C speed) */
    psx_mod_write_word(s_u2_guest + 0x80u, (uint32_t)(s_u2.ld_on | (sv.l.dstate << 8) | (s_u2.ld_fake << 16)));
    psx_mod_write_word(s_u2_guest + 0x84u, (uint32_t)k);
    psx_mod_write_word(s_u2_guest + 0x88u, (uint32_t)d2);
    psx_mod_write_word(s_u2_guest + 0x8Cu, (uint32_t)cp.hd.speed);
    memcpy(s_u2.ld_save, &sv, sizeof sv);
    u2_state_store();
}

#include "u2_c613.c"       /* C613D2 (#198): Driver 2's wreck rule (CHI_C613D2, default OFF) */
#include "u2_c619.c"       /* C619 (#198): SetConfusedCar for the lead car + its damage rules before the core reads (CHI_C619, default OFF) */
/* ---- HUD (ped drawer entry 0x8005DB30, once per game frame) ------------------------------------------------------------------------------------- */
/* port of Driver 1's FUN_8005CC68 (print at x, y; font tables 0x800BF6EC char -> glyph, 0x800BF2EC glyph records {u, v,
 * _, yoff, w, h}, clut 0x80097684, tpage 0x80097694): one SPRT per glyph + one POLY_FT3 for the tpage, OT slot draw_buffer[1] */
static int u2_text_width(const char* s) {
    int w = 0;
    for (; *s; s++) {
        uint8_t c = (uint8_t)*s;
        if (c == ' ') { w += 6; continue; }
        uint8_t g = psx_mod_read_byte(0x800BF6ECu + c);
        if (g != 0xFFu) w += psx_mod_read_byte(0x800BF2F0u + 8u * g);
    }
    return w;
}
static void u2_print(const char* s, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    /* Driver 1 keeps these pointers as KUSEG addresses (0x000BE024): used as KSEG0, written back in their own form.
     * C315 (#98): with Extra draw distance the primitive buffers are the big ones in the GPU-DMA aperture (KUSEG 0x00F00000..,
     * guest 0x80F00000.., driver_gameplay.c dp_big_prim_buffers): the old < 0x00200000 test left them unmapped and every print
     * returned (probe 46: no message / timer in any D2 mission with Extra draw on) */
#define U2_K0(a) ((a) && (a) < 0x01000000u ? (a) | 0x80000000u : (a))
    uint32_t db = U2_K0(psx_mod_read_word(0x80097530u));
    static int nfail;                                          /* C315 test aid: why a print was dropped (CHI_U2_LOG, 20 lines) */
    if (!db || (db >> 24) != 0x80u) { if (u2_log() && nfail++ < 20) fprintf(stdout, "driver.chicago: C315 print '%s' dropped: db %08x\n", s, (unsigned)db); return; }
    uint32_t prim_raw = psx_mod_read_word(db);
    uint32_t prim = U2_K0(prim_raw), ot = U2_K0(psx_mod_read_word(db + 4u)), start = U2_K0(psx_mod_read_word(db + 8u));
    uint32_t need = 20u * (uint32_t)strlen(s) + 32u;
    uint32_t pb_size = dp_big_prim_buffers_active() ? 0x50000u : 0x1E000u;   /* C315: the buffer the level draws into (XPBN) */
    if ((prim >> 24) != 0x80u || (ot >> 24) != 0x80u || (start && prim + need > start + pb_size - 0x400u)) {   /* keep the tail for Driver 1 */
        if (u2_log() && nfail++ < 20) fprintf(stdout, "driver.chicago: C315 print '%s' dropped: prim %08x ot %08x start %08x size %x\n", s,
                                              (unsigned)prim, (unsigned)ot, (unsigned)start, (unsigned)pb_size);
        return;
    }
    uint16_t clut = psx_mod_read_half(0x80097684u), tpage = psx_mod_read_half(0x80097694u);
    for (; *s; s++) {
        uint8_t c = (uint8_t)*s;
        if (c == ' ') { x += 6; continue; }
        uint8_t gi = psx_mod_read_byte(0x800BF6ECu + c);
        if (gi == 0xFFu) gi = psx_mod_read_byte(0x800BF72Bu);
        uint32_t gr = 0x800BF2ECu + 8u * gi;
        uint8_t w = psx_mod_read_byte(gr + 4u), hh = psx_mod_read_byte(gr + 5u);
        int yo = (int8_t)psx_mod_read_byte(gr + 3u);
        psx_mod_write_word(prim + 4u, (uint32_t)r | (uint32_t)g << 8 | (uint32_t)b << 16 | 0x66u << 24);
        psx_mod_write_word(prim + 8u, (uint32_t)(uint16_t)x | (uint32_t)(uint16_t)(yo + y) << 16);
        psx_mod_write_word(prim + 12u, (uint32_t)psx_mod_read_byte(gr) | (uint32_t)(uint8_t)(psx_mod_read_byte(gr + 1u) - 0x35u) << 8 | (uint32_t)clut << 16);
        psx_mod_write_word(prim + 16u, (uint32_t)w | (uint32_t)hh << 16);
        uint32_t o = psx_mod_read_word(ot);
        psx_mod_write_word(prim, 0x04000000u | (o & 0xFFFFFFu));
        psx_mod_write_word(ot, (o & 0xFF000000u) | (prim & 0xFFFFFFu));
        prim += 20u; x += w;
    }
    /* the tpage (POLY_FT3 with every vertex off screen, semi-transparent) linked last = drawn first */
    psx_mod_write_word(prim + 4u, 0x26000000u);
    psx_mod_write_word(prim + 8u, 0xFFFFFFFFu); psx_mod_write_word(prim + 12u, 0);
    psx_mod_write_word(prim + 16u, 0xFFFFFFFFu); psx_mod_write_word(prim + 20u, (uint32_t)tpage << 16);
    psx_mod_write_word(prim + 24u, 0xFFFFFFFFu); psx_mod_write_word(prim + 28u, 0);
    uint32_t o = psx_mod_read_word(ot);
    psx_mod_write_word(prim, 0x07000000u | (o & 0xFFFFFFu));
    psx_mod_write_word(ot, (o & 0xFF000000u) | (prim & 0xFFFFFFu));
    psx_mod_write_word(db, (prim_raw & 0xFF000000u) | ((prim + 32u) & 0x00FFFFFFu));
}
/* ---- C315 (Infrastructure #98, user probe 46: "objective text / the arrow on the map / the mission timer do not show - use
 * Driver 1's fonts, arrow, dot, shadow, timer; Driver 2's objectives / logic") --------------------------------------------
 * Cause in probe 46: Extra draw distance (the user's setting) puts the primitive buffers into the GPU-DMA aperture; #75's
 * print (u2_print) only mapped KUSEG < 2 MB and gave up (fixed above too). C315 instead hands everything to Driver 1's own
 * mission HUD, the code that draws Driver 1's missions (it runs in Take a Ride too: game mode 0x17 > 0x10):
 *  - message: FUN_8006B4AC prints mission block +0x124 (text pointer) while +0x114 (frames) is non-zero, centred at y 84 in
 *    Driver 1's mission colour (FUN_8005C8F4 / FUN_8005C7D0(0xFF, 0xFF, 0x40)) = Driver 2's DrawMessage(96, message_string[0])
 *    while message_timer[0] (mdraw.c DrawMissionInfo); the text is the mission's own string in the core's guest mirror.
 *  - timer: FUN_8006B4AC draws +0x2A0 (1/16384 s) when +0x29C bit 4 is set: Driver 1's big digits 'MM:SS' at (187, 24) + the
 *    small ':hh' = Driver 2's DrawTimer ('%02d:%02d' PrintDigit + '.%02d'); bit 8 (Driver 1 counts / fails at 0) is never set:
 *    the core's timer is written every frame.
 *  - targets (mdraw.c DrawWorldTarget / DrawOverheadTarget, per target): the 3D arrow for display_flags 0x20 / 0x80 while
 *    the target is active and within 15900 (Long2DDistance) = Driver 1's bouncing arrow with its shadow (FUN_80056A18 over
 *    marker table 0x800C7034, 6 entries, HUD FUN_800543D8); the minimap blip 0x10 while visible = Driver 1's minimap target
 *    dot (FUN_80057458: entries with flags & 0x11 == 1); the minimap arrow 0x40 = Driver 1's minimap pointer to the nearest
 *    marked target (FUN_80055CA0 at 0x800BE9B4, word 0x800975EC; FUN_8006A318 picks the nearest entry; the full map
 *    FUN_80057AE4 uses the same words). Entry flags: 1 = on, | 0x20 = no 3D arrow, | 0x10 = no minimap dot.
 * PS1-native: guest words only (M8: the mission core sets them on PS1). CHI_C315=0 = #75's own prints (default ON). */
#define U2_D1M        0x800C6F04u            /* Driver 1's mission block (FUN_8006A934 / FUN_8006B4AC argument; memset at level init) */
#define U2_D1M_MSGT   (U2_D1M + 0x114u)      /* 0x800C7018 message frames left */
#define U2_D1M_MSG    (U2_D1M + 0x124u)      /* 0x800C7028 message text pointer */
#define U2_D1M_TFL    (U2_D1M + 0x29Cu)      /* 0x800C71A0 timer flags: 4 shown, 8 counted by Driver 1, 0x80 counts up */
#define U2_D1M_TIME   (U2_D1M + 0x2A0u)      /* 0x800C71A4 time, 1/16384 s */
#define U2_D1_TGTSET  0x800975DCu            /* a marker exists (FUN_8006A318 sets it + 0x800BE9B4 / 0x800977AC) */
#define U2_C315_N     6
/* C489 (Infrastructure #172, 18.11., user probe 54: 'the red mission arrow casts a shadow in D2 missions -> no shadow'): Driver 1's
 * marker flag 0x80 = FUN_80056A18 passes 'no shadow' to FUN_80056754 (FUN_80057734 skipped). CHI_C489=1 (runtime, default OFF)
 * sets it on every Driver 2 mission marker entry. Beyond Driver 2 (Draw3DTarget draws DrawStopZone under its arrow): user rule. */
static int u2_c489_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C489"); v = e && *e == '1'; } return v; }
static int u2_c315_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C315"); on = !(e && *e == '0'); }
    return on;
}
static struct { int32_t x, z; uint32_t fl; } s_c315_mk[U2_C315_N];   /* D1 position, entry flags (0 = off) */
static uint32_t s_c315_vec;                  /* guest: 6 x (x, y, z, pad) for the entries' position pointers */
#include "u2_c383.c"         /* C383 (#126): Driver 2's Draw3DTarget heights / flipped arrow / motion (CHI_C383_ARROW, default OFF) */
#include "u2_c426.c"         /* C426 (#146): Driver 2's DrawTargetArrow on the minimap instead of Driver 1's pointer band (CHI_C426, default OFF) */
/* C542 (Infrastructure #185, 20.11., user probe 55 M40: 'the mission arrow stays in place instead of following the moving
 * minimap dot (the helicopter)'; CHI_C542, runtime, default OFF). Driver 1's minimap pointer FUN_80055CA0 points at the copy
 * 0x800BE9B4 (x, y, z, pad) that FUN_8006A318 takes from the nearest marker's vector ONLY when no copy exists yet or the
 * nearest entry changed (second - nearest > 400): its own targets never move. A Driver 2 target that moves (M40's helicopter =
 * event 7, M3's train) gets a second marker entry at the same spot (C383's flipped arrow: distances equal), so the copy stayed
 * where the target was first marked while the 3D arrow and the minimap dot moved on. Driver 2 (overmap.c DrawOverheadTarget ->
 * DrawTargetArrow) aims at every 0x40 target's position of this frame. With the switch the copy = the nearest 0x40 target of
 * this frame (x / z; y kept) whenever the pointer is on. Guest words only (PS1-native: the same copy in the mission core). */
static int c542_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C542"); v = e && *e == '1'; } return v; }
static int32_t s542_x, s542_z; static uint32_t s542_d; static int s542_have;
static void u2_c315_targets(const struct U2Player* p) {
    s_c315_n = 0; s_c315_arrow = 0; s_c426_n = 0; s542_have = 0;
    if (!s_u2.active || s_u2.ended) return;
    for (int i = 0; i < U2_MAX_TARGETS && s_c315_n < U2_C315_N; i++) {
        int32_t* t = TG(&s_u2, i);
        int32_t fl = t[T_FLAGS], disp = t[T_DISP], x = t[T_X], z = t[T_Z];
        if (t[T_TYPE] != TGT_POINT && t[T_TYPE] != TGT_CAR && t[T_TYPE] != TGT_EVENT) continue;
        if (!(disp & 0xF0)) continue;
        if (t[T_TYPE] == TGT_EVENT && !u2_event_pos(NULL, t[T_X], &x, &z)) continue;   /* event.c eventPos (train, helicopter) */
        int w3d = (fl & TF_ACTIVE_P1) && !(fl & TF_COMPLETED_P1) && (disp & 0xA0)
                  && dist2d(x, z, p->x, p->z) <= (t[T_TYPE] == TGT_CAR && c449_pct() > 0 ? 15900u * (uint32_t)c449_pct() / 100u : 15900u);   /* DrawWorldTarget (C449: a car target's arrow as far as its leash) */
        int ovh = (fl & (TF_VISIBLE_P1 | TF_VISIBLE_P2)) && (fl & (TF_COMPLETED_P1 | TF_COMPLETED_P2)) != (TF_COMPLETED_P1 | TF_COMPLETED_P2);
        int dot = ovh && (disp & 0x10), arr = ovh && (disp & 0x40);               /* DrawOverheadTarget */
        if (!w3d && !dot && !arr) continue;
        if (arr && u2_c426_on()) u2_c426_add(x, z);
        if (arr && c542_on()) {                                  /* C542 (#185): the nearest 0x40 target of this frame */
            uint32_t d = dist2d(x, z, p->x, p->z);
            if (!s542_have || d < s542_d) { s542_have = 1; s542_d = d; s542_x = u2_to_d1(x, 0); s542_z = u2_to_d1(z, 1); }
        }              /* C426 (#146): every 0x40 target (DrawOverheadTarget) */
        if (u2_c383_arrow()) { u2_c383_add(t, x, z, w3d, dot); if (arr) s_c315_arrow = 1; continue; }   /* C383 (#126) */
        s_c315_mk[s_c315_n].x = u2_to_d1(x, 0); s_c315_mk[s_c315_n].z = u2_to_d1(z, 1);
        s_c315_mk[s_c315_n].fl = 1u | (w3d ? 0u : 0x20u) | (dot ? 0u : 0x10u);
        s_c315_n++;
        if (arr) s_c315_arrow = 1;
    }
}
static void u2_c315_clear(void) {
    u2_c383_restore();                                        /* C383 (#126): Driver 1's flag-8 model back */
    if (!s_c315_written) return;
    psx_mod_write_word(U2_D1M_MSGT, 0); psx_mod_write_word(U2_D1M_MSG, 0);
    psx_mod_write_word(U2_D1M_TFL, psx_mod_read_word(U2_D1M_TFL) & ~4u);
    for (uint32_t k = 0; k < U2_C315_N; k++) { psx_mod_write_word(U2_TGT_TAB + 0x2Cu * k + 0xCu, 0); psx_mod_write_word(U2_TGT_TAB + 0x2Cu * k + 0x10u, 0); }
    psx_mod_write_word(U2_TGT_ON, 0); psx_mod_write_word(U2_D1_TGTSET, 0); psx_mod_write_word(U2_D1_MAPARR, 0);
    s_c315_written = 0; s_u2_marker = 0;
}
/* C315: the mission message in Driver 1's mission-message look (see u2_c315_write), long ones wrapped by words */
static int u2_c315_lines(const char* m, int draw, int y) {
    char line[128]; int n = 0, lines = 0;
    for (const char* q = m; ; ) {
        const char* w = q; while (*w == ' ') w++;
        const char* e = w; while (*e && *e != ' ') e++;
        if (e == w || n + 1 + (e - w) >= 127) break;
        char t[128]; int l = n; memcpy(t, line, (size_t)n);
        if (l) t[l++] = ' ';
        memcpy(t + l, w, (size_t)(e - w)); l += (int)(e - w); t[l] = 0;
        if (n && u2_text_width(t) >= 437) {                  /* the word goes to the next line */
            line[n] = 0; lines++;
            if (draw) { u2_print(line, (512 - u2_text_width(line)) / 2, y, 0xFF, 0xFF, 0x40); y += 14; }
            memcpy(line, w, (size_t)(e - w)); n = (int)(e - w);
        } else { memcpy(line, t, (size_t)l); n = l; }
        q = e;
    }
    if (n) { line[n] = 0; lines++; if (draw) u2_print(line, (512 - u2_text_width(line)) / 2, y, 0xFF, 0xFF, 0x40); }
    return lines;
}
static void u2_c315_message(const char* m) {
    int lines = u2_c315_lines(m, 0, 0);                       /* the block stays centred on y 84 */
    u2_c315_lines(m, 1, 84 - 7 * (lines - 1));
}
static void u2_c315_write(void) {
    if (!s_c315_vec) s_c315_vec = psx_mod_alloc_guest_memory(16u * U2_C315_N, 16u);
    s_c315_written = 1;
    /* message: Driver 2 shows message_string[0] while message_timer[0] (mdraw.c DrawMission -> DrawMessage(96, ..)). Drawn here
     * exactly as Driver 1's mission message FUN_8005C8F4(text, 84) after FUN_8005C7D0(0xFF, 0xFF, 0x40): its font (u2_print =
     * the FUN_8005CC68 port), centred, y 84, that yellow. Not through Driver 1's own message words (+0x114 / +0x124): FUN_8006B4AC
     * prints one unwrapped line (Driver 2's long briefs ran off both screen edges). Driver 2's long messages
     * (StringWidth >= 273 of 320: PrintStringBoxed, words wrapped, 14 lines apart) wrap the same way here (width >= 437 of 512),
     * each line centred as Driver 1's. */
    if (psx_mod_read_word(U2_D1M_MSGT) || psx_mod_read_word(U2_D1M_MSG)) { psx_mod_write_word(U2_D1M_MSGT, 0); psx_mod_write_word(U2_D1M_MSG, 0); }
    const char* m = s_u2.msg_timer[0] && s_u2.msg_off[0] >= 0 ? u2_string(&s_u2, s_u2.msg_off[0]) : NULL;
    if (m && psx_mod_read_word(0x800967E8u) == 0u) {
        u2_c315_message(m);
    }
    /* timer (count: 3000 per second, real time; Driver 1: 1/16384 s) */
    uint32_t tf = psx_mod_read_word(U2_D1M_TFL) & ~(4u | 8u);
    if (s_u2.active && !s_u2.ended && (s_u2.timer[0].flags & TIMER_ACTIVE)
        && !(s_u2.c791_on && s_u2.mission == 23 && (s_u2.timer[0].flags & TIMER_BOMB_TRIGGERED))) {   /* C791: mdraw.c DrawTimer */
        int64_t c = s_u2.timer[0].count < 0 ? 0 : s_u2.timer[0].count;
        psx_mod_write_word(U2_D1M_TIME, (uint32_t)(c * 16384 / 3000));
        tf |= 4u;
    }
    if (psx_mod_read_word(U2_D1M_TFL) != tf) psx_mod_write_word(U2_D1M_TFL, tf);
    /* targets */
    int n = s_c315_vec ? s_c315_n : 0;
    for (int k = 0; k < U2_C315_N; k++) {
        uint32_t e = U2_TGT_TAB + 0x2Cu * (uint32_t)k;
        if (k < n) {
            uint32_t v = s_c315_vec + 16u * (uint32_t)k;
            psx_mod_write_word(v, (uint32_t)s_c315_mk[k].x);
            psx_mod_write_word(v + 4u, u2_c383_arrow() ? (uint32_t)s383_y[k] : 0x7FFFFFFFu);   /* y: MapHeight (C383: D2's tv.vy) */
            psx_mod_write_word(v + 8u, (uint32_t)s_c315_mk[k].z);
            if (psx_mod_read_word(e + 0x10u) != v) {             /* a fresh entry: Driver 1's own defaults (FUN_8006A934) */
                psx_mod_write_word(e, 0x2EEu); psx_mod_write_word(e + 4u, 0x5DC0u); psx_mod_write_word(e + 8u, 0x1C2u);
                psx_mod_write_word(e + 0x14u, 10u); psx_mod_write_word(e + 0x18u, 0); psx_mod_write_word(e + 0x1Cu, 1000u);
                for (uint32_t o = 0x20u; o < 0x2Cu; o += 4u) psx_mod_write_word(e + o, 0);
                psx_mod_write_word(e + 0x10u, v);
            }
            psx_mod_write_word(e + 0xCu, s_c315_mk[k].fl | (u2_c489_on() ? 0x80u : 0u));   /* C489: no arrow shadow */
            if (u2_c383_arrow()) u2_c383_entry(e, k);           /* C383 (#126): D2's tip height + motion, flipped model */
        } else if (psx_mod_read_word(e + 0xCu) || psx_mod_read_word(e + 0x10u)) {
            psx_mod_write_word(e + 0xCu, 0); psx_mod_write_word(e + 0x10u, 0);
        }
    }
    psx_mod_write_word(U2_TGT_ON, n ? 1u : 0u);
    if (!n && psx_mod_read_word(U2_D1_TGTSET)) psx_mod_write_word(U2_D1_TGTSET, 0);   /* no stale arrow at 0x800977AC */
    psx_mod_write_word(U2_D1_MAPARR, n && s_c315_arrow && !(u2_c426_on() && psx_mod_read_word(0x800967E8u) == 0u) ? 1u : 0u);   /* C426: D2's arrow instead */
    if (c542_on() && n && s_c315_arrow && s542_have && psx_mod_read_word(U2_D1_TGTSET)) {   /* C542 (#185): follow a moving target */
        if (psx_mod_read_word(0x800BE9B4u) != (uint32_t)s542_x) psx_mod_write_word(0x800BE9B4u, (uint32_t)s542_x);
        if (psx_mod_read_word(0x800BE9BCu) != (uint32_t)s542_z) psx_mod_write_word(0x800BE9BCu, (uint32_t)s542_z);
    }
    s_u2_marker = n != 0;
}
/* C401 (Infrastructure #131, 13.11.; CHI_C401, runtime, default ON since #131's window 13.11.; =0 off): Driver 1 DRAWS a car at its
 * +0xC8 / +0xCC / +0xD0 (DrawCar FUN_8003A698: the model's translation = car[+0xC8] - camera; the traffic drawer FUN_80014A8C
 * sorts / culls by the same words). #120's C356 KEEPCAR (u2_car_info, u2_chase_write) and #90's FakeMotion lead write car 0's
 * x / z there as a 'probe' (distance 0 for Driver 1's pool-full drop FUN_80017AA0 / the dispatcher's despawn FUN_8001A30C), so
 * those mission cars were DRAWN at the player: on foot around Tanner (M6 the chase car, M7 the parked targets: Tanner hidden
 * after the intro, C401), in a car inside the player's car, and missing where they stand. Driver 2 draws every car where it is
 * (cars.c DrawCar: cp->hd.where). Driver 1's main loop (FUN_8002360C): draw (FUN_80025748: the ped drawer 0x8005DB30 = this
 * hook, the traffic cars FUN_80014A8C last) -> game step (FUN_800230B0: dispatcher, GlobalTimeStep = the mission frame that
 * writes the probes, post physics) -> spawner (FUN_8006A934 -> FUN_80017AA0). The probes stay for the spawner; the draw position
 * is put back here, before any car is drawn: the car's own x / z (+0x18 / +0x20); beyond 36000 (D1) of car 0 a point 36000 away
 * towards it (Driver 1's despawn reach ~40500 never fires for it; the drawer's range is 27000, so it is not drawn either, as
 * Driver 1 would not). Stateless: every live record whose draw x / z equals car 0's (+0xC8 or +0x18 pair) while the car itself
 * stands elsewhere (> 200) - replays, rewinds and save states included. Height (+0xCC) is the car's own already. */
static int c401_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C401"); v = !(e && *e == '0'); } return v; }   /* default ON since #131's window 13.11. */
/* C404 (Infrastructure #134, 13.11.; CHI_C404, runtime, default ON since #134 tested 13.11.; =0 off): C401's 'draw x / z EQUALS car 0's' test
 * only held while the player stood still. The probes are written in the mission frame from car 0's words BEFORE Driver 1 moves
 * car 0 for that frame (u2_car_info / u2_chase_write pre / the FakeMotion lead), so at the next draw a moving player (driving, or
 * Tanner walking: C204 moves car 0 with him) is a few units to a few hundred away from the copied probe -> no match -> the parked
 * mission cars / chase car stayed drawn on the player (probe 50, user 13.11.: M7's tan vans through the player's car ~11 s after
 * the intro, snapshots 20261113-213325 / 213334: cars 9-11 (state 1) drawn 13 / 73 from car 0, really 1.9k-16k away; 'cars on
 * Tanner while walking'). Now: a record our probe writers own (parked state 1 = KEEPCAR / FakeMotion lead, the chase slot, the
 * lead, a C388 mission cop) whose draw x / z lies within C404_NEAR of car 0 while the car itself stands > 200 from it is put back the same way. Only
 * those records: Driver 1's own AI records keep their dispatcher look-ahead in +0xC8 / +0xD0 untouched. */
static int c404_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C404"); v = !(e && *e == '0'); } return v; }   /* default ON since #134 tested 13.11. (=0 off) */
#define C404_NEAR 6000                                          /* D1: > a probe's lag at any speed (one frame ~ <= 400) */
static int c404_owned(int k) {
    return psx_mod_read_byte(U2_REC(k - 1) + 1u) == 1u || u2_is_lead(k)
        || (k == s_u2.cs_slot && (s_u2.cs_state == 1 || s_u2.cs_state == 2))
        || u2_c388_slotted(k);   /* a mission cop woken in the frame KEEPCAR parked it (M5 f314: state 1 -> pursuit, one draw at the player) */
}
static void c401_draw_pos(void) {
    if (!c401_on()) return;
    int32_t p0x = (int32_t)psx_mod_read_word(U2_CAR0 + 0xC8u), p0z = (int32_t)psx_mod_read_word(U2_CAR0 + 0xD0u);
    int32_t q0x = (int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), q0z = (int32_t)psx_mod_read_word(U2_CAR0 + 0x20u);
    int n = 0;
    for (int k = 1; k <= U2_NTRAFFIC; k++) {
        if (!u2_rec_live(k)) continue;
        uint32_t car = U2_CAR(k);
        int32_t mx = (int32_t)psx_mod_read_word(car + 0xC8u), mz = (int32_t)psx_mod_read_word(car + 0xD0u);
        if (!((mx == p0x && mz == p0z) || (mx == q0x && mz == q0z))) {
            if (!c404_on() || !c404_owned(k)) continue;
            int64_t ax = (int64_t)mx - p0x, az = (int64_t)mz - p0z, bx = (int64_t)mx - q0x, bz = (int64_t)mz - q0z;
            const int64_t r2 = (int64_t)C404_NEAR * C404_NEAR;
            if (ax * ax + az * az > r2 && bx * bx + bz * bz > r2) continue;
        }
        int32_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
        int64_t dx = (int64_t)x - mx, dz = (int64_t)z - mz;
        if (dx * dx + dz * dz <= 200LL * 200LL) continue;   /* (it really stands there) */
        int64_t ex = (int64_t)x - q0x, ez = (int64_t)z - q0z;
        double d = sqrt((double)(ex * ex + ez * ez));
        if (d > 36000.0) { x = q0x + (int32_t)((double)ex * 36000.0 / d); z = q0z + (int32_t)((double)ez * 36000.0 / d); }
        psx_mod_write_word(car + 0xC8u, (uint32_t)x); psx_mod_write_word(car + 0xD0u, (uint32_t)z);
        n++;
    }
    static int logged = -1;
    if (u2_log() && n != logged) {
        fprintf(stdout, "driver.chicago: U2 C401 f%d: %d mission car(s) drawn where they stand (draw position was the player's)\n", (int)s_u2.frame, n);
        logged = n;
    }
    if (u2_log()) {                                           /* C404 test aid: what the drawers get now (runner i134_ghost / c404_ghost) */
        int g = 0;
        for (int k = 1; k <= U2_NTRAFFIC; k++) {
            if (!u2_rec_live(k)) continue;
            uint32_t car = U2_CAR(k);
            int64_t mx = (int32_t)psx_mod_read_word(car + 0xC8u), mz = (int32_t)psx_mod_read_word(car + 0xD0u);
            int64_t x = (int32_t)psx_mod_read_word(car + 0x18u), z = (int32_t)psx_mod_read_word(car + 0x20u);
            if ((mx - q0x) * (mx - q0x) + (mz - q0z) * (mz - q0z) < 1500LL * 1500 && (x - mx) * (x - mx) + (z - mz) * (z - mz) > 400LL * 400) g++;
        }
        static int glog = -1;
        if (g != glog) { fprintf(stdout, "driver.chicago: U2 C404 f%d: %d car(s) drawn on the player\n", (int)s_u2.frame, g); glog = g; }
    }
}
static void c528_draw(void);                                 /* C528 (#183, chicago/c528/c528_secret.c): Take a Ride messages */
#include "u2_c609.c"       /* C609 / C612 (#198): per-car camera after a taken car / the map screen keeps the level (CHI_C609 / CHI_C612, default OFF) */
#include "u2_c620.c"       /* C620 (#198): D2 InitOverheadMap after a played cutscene (CHI_C620, default OFF) */
#include "u2_c611.c"       /* C611 / C613 (#198): Driver 1's own HUD failure texts off in Driver 2 missions (CHI_C611, default OFF) */
static void u2_hud_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    c528_draw();                                              /* C528 / C529 (#183): free roam only (no-op in a mission / off) */
    {   static uint32_t n;                                    /* test aid: the hook fires (one line per 300 calls) */
        if (u2_log() && s_u2_run && (n++ % 300u) == 0u) {
            uint32_t db = psx_mod_read_word(0x80097530u);
            fprintf(stdout, "driver.chicago: U2 HUD call %u: db %08x prim %08x ot %08x start %08x 67e8 %u 6899 %u magic %d\n", (unsigned)n, (unsigned)db,
                    (unsigned)(db >> 24 == 0x80u ? psx_mod_read_word(db) : 0u), (unsigned)(db >> 24 == 0x80u ? psx_mod_read_word(db + 4u) : 0u),
                    (unsigned)(db >> 24 == 0x80u ? psx_mod_read_word(db + 8u) : 0u), (unsigned)psx_mod_read_word(0x800967E8u),
                    (unsigned)psx_mod_read_byte(0x80096899u), s_u2.magic == U2_MAGIC);
        }
    }
    c620_frame();                                             /* C620 (#198, CHI_C620): the minimap re-init switch (any level: restores) */
    c611_sync(s_u2_run && s_u2_guest && s_u2.magic == U2_MAGIC);   /* C611 / C613 (#198): one mission message (CHI_C611) */
    if (!s_u2_run || !s_u2_guest || s_u2.magic != U2_MAGIC) { u2_c315_clear(); return; }   /* C315: same level only (parse resets) */
    c401_draw_pos();                                          /* C401 (#131): mission cars drawn where they stand (CHI_C401) */
    {   static uint32_t hud_fc = 0xFFFFFFFFu, hud_db;         /* once per drawn frame (the drawer may run more than once) */
        uint32_t fc = psx_mod_read_word(U2_FRAME), db = psx_mod_read_word(0x80097530u);
        if (fc == hud_fc && db == hud_db) return;
        hud_fc = fc; hud_db = db;
    }
    c431_draw();                                              /* C431 (#144): D2's mission-start fade from black + title (CHI_C431) */
    c378_draw();                                              /* C378 (#121): cutscene pedestrians (CHI_C378; no-op when off) */
    if (u2_cutplay_on() && s_u2.kp_state) {                  /* #99 C317: DrawInGameCutscene; DrawMission / DrawOverlay hidden */
        u2kp_draw();
        u2_c315_clear();
        if (s_u2_marker) { psx_mod_write_word(U2_TGT_TAB + 0xCu, 0); psx_mod_write_word(U2_TGT_ON, 0); s_u2_marker = 0; }
        return;
    }
    if (u2_c315_on()) {                                       /* C315 (#98): Driver 1's own mission HUD shows everything */
        if (psx_mod_read_byte(0x80096899u) != 0u) { u2_c315_clear(); return; }   /* replay: Driver 1 draws no mission HUD */
        u2_c315_write();                                       /* (map screen 0x800967E8: Driver 1's full map reads them too) */
        u2_c426_draw();                                        /* C426 (#146): Driver 2's minimap target arrows (CHI_C426) */
        if (psx_mod_read_word(0x800967E8u) == 0u) c371_draw();   /* C371 (#115): Driver 2's ProxyBar */
        if (psx_mod_read_word(0x800967E8u) == 0u) u2e2_draw_rotor(cpu);   /* #89 r3: Rio's helicopter rotor (event.c DrawRotor) */
        return;
    }
    if (psx_mod_read_word(0x800967E8u) != 0u || psx_mod_read_byte(0x80096899u) != 0u) {   /* map screen / replay: Driver 1's own */
        if (s_u2_marker) { psx_mod_write_word(U2_TGT_TAB + 0xCu, 0); psx_mod_write_word(U2_TGT_ON, 0); s_u2_marker = 0; }
        return;
    }
    /* overlay.c DisplayMissionMessage / DrawTimer, in Driver 1's font: the message centred under the top HUD, the timer */
    if (s_u2.msg_timer[0] && s_u2.msg_off[0] >= 0) {
        const char* m = u2_string(&s_u2, s_u2.msg_off[0]);
        if (m) u2_print(m, (512 - u2_text_width(m)) / 2, 56, 128, 128, 128);
    }
    int t = u2_timer_seconds(&s_u2);
    if (t >= 0) {
        char b[16];
        snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
        int low = t < 10 && !(s_u2.timer[0].flags & TIMER_COUNTER);
        u2_print(b, (512 - u2_text_width(b)) / 2, 30, 128, low ? 40 : 128, low ? 40 : 128);
    }
    u2e2_draw_rotor(cpu);                                     /* #89 r3: Rio's helicopter rotor (event.c DrawRotor) */
    /* the target: Driver 1's mission marker (entry 0) on the target position (vector in the status block) */
    uint32_t vec = s_u2_guest + 0xC0u;
    if (s_u2_tpos[0] || s_u2_tpos[2]) {
        for (int k = 0; k < 3; k++) psx_mod_write_word(vec + 4u * (uint32_t)k, (uint32_t)s_u2_tpos[k]);
        psx_mod_write_word(U2_TGT_TAB + 0x10u, vec);
        for (uint32_t k = 0x20u; k < 0x2Cu; k += 4u) psx_mod_write_word(U2_TGT_TAB + k, 0);
        psx_mod_write_word(U2_TGT_TAB + 0xCu, 1u);
        psx_mod_write_word(U2_TGT_ON, 1u);
        s_u2_marker = 1;
    } else if (s_u2_marker) {
        psx_mod_write_word(U2_TGT_TAB + 0xCu, 0); psx_mod_write_word(U2_TGT_ON, 0); s_u2_marker = 0;
    }
}

/* ---- hooks -------------------------------------------------------------------------------------------------------- */
/* NOTE (#75, regression found by #72): the runtime keeps only the FIRST hook per (plugin id, address); a second
 * 'driver.model-table' hook at 0x8001BAC0 dropped c129_timestep_entry. The mission frame is called from
 * c129_timestep_entry (driver_chicago.c); only the HUD has its own address (no other driver.model-table hook there). */
static void u2_register(void) {
    /* the HUD runs at the ped drawer's entry (0x8005DB30, a generated hook address; Driver 1's HUD FUN_800543D8 has no
     * entry hook in the generated code): the text goes into the front OT slot, drawn over the world and Driver 1's HUD */
    /* registered only with CHI_U2=1 (the environment is set at process start): with the switch off no U2 hook exists */
    if (u2_on()) psx_mod_register_function_entry_plugin("driver.model-table", 0x8005DB30u, u2_hud_entry);   /* C268 U1 HUD */
}

/* ---- menu: the Driver 2 mission pages in the Take a Ride list (C213 pages; C238 cursor rules) -------------------------
 * The mission pages (page 2 ..): the missions in Driver 2's order, up to 8 per page, one city per page (Havana / Las Vegas /
 * Rio continue on a second page), the last row turns to the next page ('More missions') or back ('First page'; inside
 * Select Mission 'Back to the lists'). A mission row = LA's highlight + LA's confirm (the level loads straight away: no
 * weather / car screen, Q111 = A: the mission's own time, weather and car); while the cursor is on it the row's city is
 * selected and the mission armed (u2_arm). #86 (C288, Q109): the pages are the dev option 'Select Mission' (Mods > Unlock
 * All > Select Mission) only; players get the story through Undercover > New Game (Driver 2). Status (devtools/u2/
 * status.json via the package's assets/u2_status.txt: 'n verified'): a verified mission's label ends in ' - ready'.
 * Labels / titles live in a guest string block (mod memory). */
#define U2_PAGE_ROWS 8
typedef struct { int first, count, city; } U2Page;
static U2Page s_u2_pages[12]; static int s_u2_npages = -1;
static uint32_t s_u2_str;                       /* guest strings: names, titles, row labels */
static uint32_t s_u2_name_ptr[U2_N_MISSIONS], s_u2_title_ptr[12], s_u2_more_ptr, s_u2_back_ptr, s_u2_row_ptr;
static uint8_t s_u2_verified[41];
static MenuRow s_u2_rows[MENU_MAX_ROWS], s_u2_page0[MENU_MAX_ROWS];
static uint32_t u2_str_put(uint32_t* at, const char* s) {
    uint32_t a = *at; size_t n = strlen(s) + 1;
    for (size_t k = 0; k < n; k += 4) {
        uint32_t w = 0;
        for (size_t j = 0; j < 4 && k + j < n; j++) w |= (uint32_t)(uint8_t)s[k + j] << (8 * j);
        psx_mod_write_word(a + (uint32_t)k, w);
    }
    *at = a + (uint32_t)((n + 3) & ~3u);
    return a;
}
static void u2_status_load(void) {
    memset(s_u2_verified, 0, sizeof s_u2_verified);
    FILE* f = fopen(ASSET_ROOT "u2_status.txt", "rb");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        int n; char st[32];
        if (sscanf(line, "%d %31s", &n, st) == 2 && n > 0 && n <= 40 && !strcmp(st, "verified")) s_u2_verified[n] = 1;
    }
    fclose(f);
}
static int u2_verified_count(void) {             /* #77 (review 9): the log's 'n verified' = the sum over all missions */
    int n = 0;
    for (int i = 0; i < 41; i++) n += s_u2_verified[i];
    return n;
}
static int u2_pages(void) {
    if (s_u2_npages >= 0) return s_u2_npages;
    s_u2_npages = 0;
    if (!u2_on()) return 0;
    u2_blk_load();
    if (s_u2_blk_state != 1) return 0;
    u2_status_load();
    s_u2_str = psx_mod_alloc_guest_memory(4096u, 16u);
    if (!s_u2_str) return 0;
    uint32_t at = s_u2_str;
    static const char* ct[4] = { "Chicago", "Havana", "Las Vegas", "Rio" };
    char b[96];
    for (int i = 0; i < U2_N_MISSIONS; i++) {
        snprintf(b, sizeof b, "%s%s", s_u2_list[i].name, s_u2_verified[s_u2_list[i].n] ? " - ready" : "");
        s_u2_name_ptr[i] = u2_str_put(&at, b);
    }
    for (int i = 0; i < U2_N_MISSIONS; ) {             /* pages: one city each, 8 rows + the page row */
        int c = s_u2_list[i].city, j = i, part = 0;
        while (j < U2_N_MISSIONS && s_u2_list[j].city == c) j++;
        for (int k = i; k < j; k += U2_PAGE_ROWS, part++) {
            U2Page* p = &s_u2_pages[s_u2_npages];
            p->first = k; p->count = j - k < U2_PAGE_ROWS ? j - k : U2_PAGE_ROWS; p->city = c;
            int ready = 0;
            for (int q = i; q < j; q++) ready += s_u2_verified[s_u2_list[q].n];
            snprintf(b, sizeof b, "%s%s (%d of %d ready)", ct[c], part ? " 2" : "", ready, j - i);
            s_u2_title_ptr[s_u2_npages++] = u2_str_put(&at, b);
        }
        i = j;
    }
    s_u2_more_ptr = u2_str_put(&at, "More missions");
    s_u2_back_ptr = u2_str_put(&at, "First page");
    s_u2_row_ptr = u2_str_put(&at, "Undercover (Driver 2)");
    fprintf(stdout, "driver.chicago: U2 menu: %d missions on %d pages, %d verified\n", U2_N_MISSIONS, s_u2_npages,
            u2_verified_count());
    return s_u2_npages;
}
/* page 0 with the extra row (city 102 = 'go to page 2') */
static const MenuRow* u2_page0(const MenuRow* base, int nbase, int* n) {
    /* #76: the entry is the main-menu row (u2_mainmenu_vblank); Take a Ride page 0 keeps Driver 1's rows. CHI_U2_TAKERIDE=1
     * brings #75's page-0 row back (test fallback; #86: the player's entry is Undercover > New Game (Driver 2)) */
    static int tr = -1;
    if (tr < 0) { const char* e = getenv("CHI_U2_TAKERIDE"); tr = e && *e == '1'; }
    if (!tr || !u2_pages() || nbase >= MENU_MAX_ROWS) { *n = nbase; return base; }
    for (int i = 0; i < nbase; i++) s_u2_page0[i] = base[i];
    MenuRow r = { { NOP_FN, NOP_FN, NOP_FN }, 0, s_u2_row_ptr, R_PAGE, -1, 102 };
    s_u2_page0[nbase] = r;
    *n = nbase + 1;
    return s_u2_page0;
}

/* ---- C288 (Infrastructure #86, user 09.11., Q109 / Q113): Select Mission (dev option) -----------------------------------
 * Mods > Unlock All > 'Select Mission' (driver.personal option select-mission, boolean, default off) adds the row 'Select
 * Mission' to the Undercover screen (u2_uc_vblank). Its confirm is Take a Ride's (0x801C0E64: the row-list selector, then
 * the game) opening on page C288_SM_ROOT: 'Driver 1 Missions' / 'Driver 2 Missions'. Driver 1: the story missions of
 * Driver 1's ladder (DATA\MLADDER.PSX type-2 steps in ladder order; cities from its type-0 steps; titles = each mission's
 * own title text in MISSIONS\MISSION.BLK, title-cased; the untitled follow-on parts 53..64 as '(2)' / '(3)' of the mission
 * before them), one city per page as the Driver 2 pages. A Driver 1 row = LA's highlight + LA's confirm (CITY 3, MISSION
 * 0x7C); the plugin then puts the row's mission number into MISSION (c288_mission_vblank) before GameStart reads it, the
 * mission script's own CITY step picks the city (variant_parse keeps LA's level for an LA mission). Runs in Take a Ride's
 * game mode 0x17 (Driver 1's game over menu at the end; no ladder). Driver 2: the mission pages above. Host-only (M8 list):
 * the pages, strings and the MISSION rewrite (PS1: FRONTEND tables + a confirm stub that stores the row's mission). */
#define C288_SM_ROOT 40
#define C288_D1P0    41
typedef struct { int n, city; const char* name; } C288D1;   /* city: 0 Miami, 1 San Francisco, 2 Los Angeles, 3 New York */
static const C288D1 s_c288_d1m[] = {
    { 1, 0, "The Bank Job" }, { 2, 0, "Hide The Evidence" }, { 4, 0, "Case For A Key" }, { 55, 0, "Case For A Key (2)" },
    { 56, 0, "Case For A Key (3)" }, { 3, 0, "Ticco's Ride" }, { 5, 0, "The Clean Up" }, { 53, 0, "The Clean Up (2)" },
    { 6, 0, "Tanner Meets Rufus" }, { 7, 0, "Bust Out Jean Paul" }, { 54, 0, "Bust Out Jean Paul (2)" }, { 8, 0, "Payback" },
    { 10, 0, "A Shipment's Coming In" }, { 9, 0, "Superfly Drive" }, { 11, 0, "Bait For A Trap" },
    { 12, 0, "Take Out Di'Angio's Car" }, { 13, 0, "The Informant" },
    { 14, 1, "The Casino Job" }, { 15, 1, "The Briefcase" }, { 57, 1, "The Briefcase (2)" }, { 16, 1, "Guns In The Trunk" },
    { 58, 1, "Guns In The Trunk (2)" }, { 17, 1, "Visit To The Mall" }, { 18, 1, "Taxi!" }, { 20, 1, "Cosy To The Chopper" },
    { 19, 1, "In The Pickup" }, { 21, 1, "The Chinatown Pick Up" }, { 22, 1, "The Mercy Mission" },
    { 59, 1, "The Mercy Mission (2)" }, { 60, 1, "The Mercy Mission (3)" }, { 23, 1, "The Set Up" },
    { 24, 1, "The Hyde Street Pick Up" }, { 25, 1, "Tanner And Slater" },
    { 26, 2, "Steal A Cop Car" }, { 28, 2, "The Chase" }, { 27, 2, "Lucky To The Doc's" }, { 29, 2, "Maya" },
    { 30, 2, "The Maddox Hit" }, { 62, 2, "The Maddox Hit (2)" }, { 31, 2, "Lucky To The Crib" },
    { 32, 2, "Beverly Hills Getaway" }, { 33, 2, "The Test Run" },
    { 34, 3, "Grand Central Switch" }, { 63, 3, "Grand Central Switch (2)" }, { 64, 3, "Grand Central Switch (3)" },
    { 36, 3, "The Accident" }, { 35, 3, "Luther's Heap O' Junk" }, { 37, 3, "The Rescue" }, { 38, 3, "Take A Cab" },
    { 40, 3, "Take Out Granger's Boys" }, { 39, 3, "Trash Granger's Wheels" }, { 41, 3, "The Negatives" },
    { 43, 3, "The Ali Situation" }, { 42, 3, "Rite Of Passage" }, { 44, 3, "The President's Run" },
};
#define C288_ND1 ((int)(sizeof s_c288_d1m / sizeof s_c288_d1m[0]))
static U2Page s_c288_pages[12]; static int s_c288_npages = -1;
static uint32_t s_c288_name_ptr[C288_ND1], s_c288_title_ptr[12], s_c288_root_ptr, s_c288_d1l_ptr, s_c288_d2l_ptr, s_c288_back_ptr;
static uint32_t s_c288_uc_ptr[5];                  /* the Undercover screen's row labels */
static MenuRow s_c288_rows[MENU_MAX_ROWS];
static int s_c288_sm;                              /* 1 = the list was opened through Select Mission */
static int s_c288_d1;                              /* armed Driver 1 mission number (0 = none) */
static int c288_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C288"); v = !(e && *e == '0'); } return v; }   /* default ON inside CHI_U2 (#86 tests) */
static int c288_pages(void) {
    if (s_c288_npages >= 0) return s_c288_npages;
    s_c288_npages = 0;
    if (!u2_on()) return 0;
    uint32_t blk = psx_mod_alloc_guest_memory(4096u, 16u);
    if (!blk) return 0;
    uint32_t at = blk;
    static const char* ct[4] = { "Miami", "San Francisco", "Los Angeles", "New York" };
    char b[96];
    for (int i = 0; i < C288_ND1; i++) s_c288_name_ptr[i] = u2_str_put(&at, s_c288_d1m[i].name);
    for (int i = 0; i < C288_ND1; ) {
        int c = s_c288_d1m[i].city, j = i, part = 0;
        while (j < C288_ND1 && s_c288_d1m[j].city == c) j++;
        for (int k = i; k < j && s_c288_npages < 12; k += U2_PAGE_ROWS, part++) {
            U2Page* p = &s_c288_pages[s_c288_npages];
            p->first = k; p->count = j - k < U2_PAGE_ROWS ? j - k : U2_PAGE_ROWS; p->city = c;
            if (part) snprintf(b, sizeof b, "%s %d (Driver 1)", ct[c], part + 1); else snprintf(b, sizeof b, "%s (Driver 1)", ct[c]);
            s_c288_title_ptr[s_c288_npages++] = u2_str_put(&at, b);
        }
        i = j;
    }
    s_c288_root_ptr = u2_str_put(&at, "Select Mission");
    s_c288_d1l_ptr = u2_str_put(&at, "Driver 1 Missions");
    s_c288_d2l_ptr = u2_str_put(&at, "Driver 2 Missions");
    s_c288_back_ptr = u2_str_put(&at, "Back to the lists");
    static const char* uc[5] = { "New Game (Driver 1)", "New Game (Driver 2)", "Load Saved Game (Driver 1)",
                                 "Load Saved Game (Driver 2)", "Select Mission" };
    for (int i = 0; i < 5; i++) s_c288_uc_ptr[i] = u2_str_put(&at, uc[i]);
    fprintf(stdout, "driver.chicago: C288 Select Mission: %d Driver 1 missions on %d pages (strings %u B)\n", C288_ND1,
            s_c288_npages, (unsigned)(at - blk));
    return s_c288_npages;
}
static int c288_is_d1page(int page) { return page >= C288_D1P0 && page < C288_D1P0 + c288_pages(); }
static const MenuRow* u2_page_rows(int page, int* n) {
    if (page == C288_SM_ROOT && c288_pages()) {                         /* #86: Select Mission's two lists */
        MenuRow a = { { NOP_FN, NOP_FN, NOP_FN }, 0, s_c288_d1l_ptr, R_PAGE, -1, 100 + C288_D1P0 };
        MenuRow b = { { NOP_FN, NOP_FN, NOP_FN }, 0, s_c288_d2l_ptr, R_PAGE, -1, 102 };
        s_c288_rows[0] = a; s_c288_rows[1] = b;
        *n = u2_pages() ? 2 : 1;
        return s_c288_rows;
    }
    if (c288_is_d1page(page)) {                                         /* #86: a Driver 1 mission page */
        int pi = page - C288_D1P0;
        const U2Page* p = &s_c288_pages[pi];
        for (int i = 0; i < p->count; i++) {
            MenuRow r = { { 0x001C4610u, 0x001C4668u, 0x001C4674u }, 0, s_c288_name_ptr[p->first + i], R_CITY, -1, 3 };
            s_c288_rows[i] = r;
        }
        int last = pi + 1 >= s_c288_npages;
        MenuRow pr = { { NOP_FN, NOP_FN, NOP_FN }, 0, last ? s_c288_back_ptr : s_u2_more_ptr, R_PAGE, -1,
                       last ? 100 + C288_SM_ROOT : 100 + page + 1 };
        s_c288_rows[p->count] = pr;
        *n = p->count + 1;
        return s_c288_rows;
    }
    int pi = page - 2;
    if (pi < 0 || pi >= u2_pages()) { *n = 0; return s_u2_rows; }
    const U2Page* p = &s_u2_pages[pi];
    for (int i = 0; i < p->count; i++) {
        MenuRow r = { { 0x001C4610u, 0x001C4668u, 0x001C4674u }, 0, s_u2_name_ptr[p->first + i], R_CITY,
                      s_u2_city_virt[p->city], 3 };
        if (!s_have_city[p->city] && p->city != 0) { r.kind = R_GREY; r.fn[0] = r.fn[1] = r.fn[2] = NOP_FN; }
        s_u2_rows[i] = r;
    }
    int last = pi + 1 >= s_u2_npages;
    int back = last && s_c288_sm && c288_pages();                       /* #86: inside Select Mission: back to its lists */
    MenuRow pr = { { NOP_FN, NOP_FN, NOP_FN }, 0, back ? s_c288_back_ptr : last ? s_u2_back_ptr : s_u2_more_ptr, R_PAGE, -1,
                   back ? 100 + C288_SM_ROOT : last ? 102 : 100 + page + 1 };
    s_u2_rows[p->count] = pr;
    *n = p->count + 1;
    return s_u2_rows;
}
/* C340 (Infrastructure #109, user 11.11. probe 48: "in the Driver 2 Missions select, the Driver 2 preview (like Free Ride
 * Driver 2 cities) should be displayed instead of the Driver 1 preview"). The page rows of the mission pages carry no host
 * label (label_ptr only), so C206's picture choice fell back to D1CITIES on every page >= 2. Which game a page row belongs
 * to, as Free Ride's covers: Select Mission's 'Driver 2 Missions' and every Driver 2 mission page's More / Back row = 2
 * (D2CITIES = Driver 2's own FELOAD picture), 'Driver 1 Missions' and the Driver 1 mission pages' rows = 1 (D1CITIES); 0 =
 * not a mission page. The mission rows themselves already show their city's picture (Chicago / Havana / Las Vegas / Rio
 * = Free Ride's D2 city rows, by the row's virt). Host-only (M8 list, as C206: FRNT page + per-row quad words). */
static int u2_page_row_game(int page, uint32_t label_ptr) {
    if (page == C288_SM_ROOT && c288_pages()) return label_ptr && label_ptr == s_c288_d2l_ptr ? 2 : 1;
    if (c288_is_d1page(page)) return 1;
    int pi = page - 2;
    return pi >= 0 && pi < u2_pages() ? 2 : 0;
}
static uint32_t u2_page_title(int page) {
    if (page == C288_SM_ROOT && c288_pages()) return s_c288_root_ptr;
    if (c288_is_d1page(page)) return s_c288_title_ptr[page - C288_D1P0];
    int pi = page - 2;
    return pi >= 0 && pi < u2_pages() ? s_u2_title_ptr[pi] : 0;
}
/* #86: Select Mission's first page has page rows only (its row 0 is a page row): the cross that confirmed 'Select Mission'
 * on the Undercover screen is still a new press when the list's first frames run and turned the page at once. No page
 * turn for 20 vblanks after the row list opened on that page. */
static uint32_t s_c288_scr_prev; static int s_c288_scr_age;
static void c288_turn_track(void) {                    /* every vblank (u2_uc_vblank) */
    uint32_t scr = psx_mod_read_word(CH_SCREEN);
    if (scr != s_c288_scr_prev) { s_c288_scr_prev = scr; s_c288_scr_age = 0; } else if (s_c288_scr_age < 1000) s_c288_scr_age++;
}
static int c288_block_turn(void) {
    return s_page == C288_SM_ROOT && (s_c288_scr_prev != 2u || s_c288_scr_age < 20);   /* (also the Undercover screen: the
                                                        * Take a Ride block runs on every frontend screen with its rows) */
}
/* the page a page row turns to (city >= 100 = page city - 100; else Driver 1 / Driver 2 cities toggle) */
static int u2_next_page(int page, int city) { return city >= 100 ? city - 100 : page == 0 ? 1 : 0; }
static int s_u2_story;                 /* #86: 1 = the Driver 2 story runs (New Game / Load Saved Game (Driver 2)) */
static void c288_arm_d1(int n) {
    if (s_c288_d1 != n && u2_log()) fprintf(stdout, "driver.chicago: C288 armed Driver 1 mission %d\n", n);
    s_c288_d1 = n;
    if (s_virtual != V_LA) select_virtual(V_LA);                        /* LA's index 3 plays Los Angeles (an LA mission) */
    s_slot_chicago = 0; s_la_day = 0; s_la_day_sel = 0;
}
/* every frontend vblank with the cursor on row cur of page: arm the mission of a mission row, else disarm */
/* #77 (review 4) / #86: only on the row-list screen (CH_SCREEN 2); the Undercover screen (6) arms its own rows
 * (u2_uc_vblank), the main menu (1) disarms everything */
static void u2_menu_cursor(int page, int cur) {
    if (psx_mod_read_word(CH_SCREEN) != 2u) return;
    if (c288_is_d1page(page)) {
        if (s_u2_armed && !u2_test_mission()) s_u2_armed = 0;
        s_u2_story = 0;
        const U2Page* p = &s_c288_pages[page - C288_D1P0];
        if (cur >= 0 && cur < p->count) c288_arm_d1(s_c288_d1m[p->first + cur].n);
        return;
    }
    s_c288_d1 = 0;
    int pi = page - 2;
    if (pi < 0 || pi >= u2_pages()) { if (s_u2_armed && !u2_test_mission()) s_u2_armed = 0; s_u2_story = 0; return; }
    const U2Page* p = &s_u2_pages[pi];
    if (cur >= 0 && cur < p->count) { u2_arm(s_u2_list[p->first + cur].n); s_u2_story = 0; }
}
/* every vblank: a Driver 1 row's confirm (LA's) left MISSION 0x7C with CITY 3 -> the row's mission, before GameStart's
 * level init reads it (GameStart waits one VSync first; gInFrontend is still 1 then) */
static void c288_mission_vblank(void) {
    if (!s_c288_d1 || !s_slot_enabled) return;
    if (psx_mod_read_word(IN_FRONTEND) == 0u || psx_mod_read_word(MISSION_NUMBER) != 0x7Cu || psx_mod_read_word(CITY_WORD) != 3u) return;
    psx_mod_write_word(MISSION_NUMBER, (uint32_t)s_c288_d1);
    fprintf(stdout, "driver.chicago: C288 Select Mission: Driver 1 mission %d\n", s_c288_d1); fflush(stdout);
}

/* ---- C288: the Driver 2 story save (Q110 = A: its own save) ---------------------------------------------------------------
 * Driver 1 keeps its story on the memory card (Undercover > Load Saved Game: MCARD.BIN's card screen). The Driver 2 story
 * gets its own small save file 'driver2_story.sav' beside the memory card files (the copy's --memcard-dir, else
 * settings.toml [memcard] dir, else the exe's folder): 'U2SAVE1 <next mission> <finished>'. Written after each completed
 * story mission (Driver 2 offers its save there too); 'Load Saved Game (Driver 2)' continues at that mission (grey without
 * a save). Host-only (M8 list; PS1 path: an own memory card file 'Undercover (Driver 2)' through MCARD.BIN's routines). */
#ifdef _WIN32
__declspec(dllimport) char* __stdcall GetCommandLineA(void);
#endif
static const char* c288_save_path(void) {
    static char path[1024];
    if (path[0]) return path;
    char dir[900] = "";
#ifdef _WIN32
    const char* cl = GetCommandLineA();
    const char* m = cl ? strstr(cl, "--memcard-dir") : NULL;
    if (m) {
        m += strlen("--memcard-dir");
        while (*m == ' ' || *m == '=') m++;
        char end = ' ';
        if (*m == '"') { end = '"'; m++; }
        size_t k = 0;
        while (*m && *m != end && k + 1 < sizeof dir) dir[k++] = *m++;
        dir[k] = 0;
    }
#endif
    if (!dir[0]) {
        FILE* f = fopen("settings.toml", "rb");
        if (f) {
            char line[1024]; int sec = 0;
            while (fgets(line, sizeof line, f)) {
                if (line[0] == '[') sec = !strncmp(line, "[memcard]", 9);
                else if (sec && !strncmp(line, "dir", 3)) {
                    char* q = strchr(line, '"'); char* q2 = q ? strchr(q + 1, '"') : NULL;
                    if (q && q2 && (size_t)(q2 - q - 1) < sizeof dir) { memcpy(dir, q + 1, (size_t)(q2 - q - 1)); dir[q2 - q - 1] = 0; }
                }
            }
            fclose(f);
        }
    }
    if (!dir[0]) strcpy(dir, ".");
    snprintf(path, sizeof path, "%s/driver2_story.sav", dir);
    return path;
}
static int c288_save_read(void) {                  /* the saved next mission, 0 = no save */
    FILE* f = fopen(c288_save_path(), "rb");
    if (!f) return 0;
    int n = 0, fin = 0;
    char tag[16] = "";
    if (fscanf(f, "%15s %d %d", tag, &n, &fin) < 2 || strcmp(tag, "U2SAVE1")) n = 0;
    fclose(f);
    for (int i = 0; i < U2_N_MISSIONS; i++) if (s_u2_list[i].n == n) return n;
    return 0;
}
static void c288_save_write(int n, int finished) {
    FILE* f = fopen(c288_save_path(), "wb");
    if (!f) { fprintf(stdout, "driver.chicago: C288 Driver 2 story save: cannot write %s\n", c288_save_path()); return; }
    fprintf(f, "U2SAVE1 %d %d\n", n, finished);
    fclose(f);
    fprintf(stdout, "driver.chicago: C288 Driver 2 story saved: next mission %d%s (%s)\n", n, finished ? " (story finished)" : "",
            c288_save_path());
    fflush(stdout);
}

#include "u2_story2.c"     /* #114 C351 / C355: Driver 2's end menus + the story ladder with its FMVs (CHI_U2_C351 / CHI_U2_FMV, default OFF) */

/* ---- C288: the Undercover screen (Infrastructure #86) ------------------------------------------------------------------
 * Driver 1's Undercover screen (FRONTEND 0x801C6DE0, screen word 6): rows New Game / Load Saved Game, row table 0x801CEA18
 * (2 x 16 B: highlight, leave, confirm, bytes left / right / up / down; init 0x801C2644(table, 2, cursor), handler
 * 0x801C26E4), cursor 0x801CEA38, drawn list 0x801CE9E8 (16 B entries: x | y << 16, font byte (+4, 1 = highlight) | 0x200
 * centred, label, colour; FFFFFFFF ends it). With Driver 1 Pro + CHI_U2 + CHI_C288 the rows are:
 *   New Game (Driver 1)          Driver 1's New Game confirm 0x801C6EC8 (its story, unchanged)
 *   New Game (Driver 2)          stub: Take a Ride's game (mode 0x17, CITY 3, MISSION 0x7C) with Driver 2's mission 1 armed
 *   Load Saved Game (Driver 1)   Driver 1's Load Saved Game confirm 0x801C6F40 (memory card screen, unchanged)
 *   Load Saved Game (Driver 2)   the same stub with the saved mission armed (grey without a save)
 *   Select Mission               Mods > Unlock All > Select Mission only: Take a Ride's confirm 0x801C0E64 on page C288_SM_ROOT
 * The list and table move to mod memory (5 rows); 13 FRONTEND words read them through two pointer words that take the old
 * list's place (0x801CE9E8 list, 0x801CE9EC table): the sites' 'addiu rX, base, lo' become 'lw rX, lo(base)' (base holds
 * 0x001D0000), the two row counts 2 -> 5. The old list / table space holds the stub's first 18 words, the freed label text
 * 'Load Saved Game' / 'New Game' (0x801C06F0, only that list pointed at it) its last 4. Highlight / leave = NOP (the
 * plugin draws the highlight from the cursor every vblank; Driver 1's row highlight / leave wrote the old list's bytes).
 * The story: a completed mission goes on to the next (u2_story_end: save, arm at the next level parse, full level load +
 * restart, exit 3); a failed one ends in Driver 1's game over menu (Play Again = retry) as before.
 * Written every frontend vblank only while every word is Driver 1's or ours (FRONTEND loaded); CHI_U2 off / Pro off /
 * CHI_C288=0 = no word written (Driver 1 bit-exact). Host-only (M8: the same words as FRONTEND.BIN patches; the stub in the
 * same place; the tables in FRONTEND's own space). */
#define UC_PL     0x801CE9E8u
#define UC_PT     0x801CE9ECu
#define UC_STUB   0x801CE9F0u
#define UC_STUB2  0x801C06F0u
#define UC_CUR    0x801CEA38u
#define UC_NROWS  5
enum { UC_D1NEW, UC_D2NEW, UC_D1LOAD, UC_D2LOAD, UC_SM };
static const uint32_t s_uc_old[20] = {         /* FRONTEND.BIN 0xE9E8: the list (2 rows + terminator) and the row table */
    0x00C80140u, 0x00000200u, 0x001C0700u, 0xFFFFFFFFu, 0x00F00140u, 0x00000200u, 0x001C06F0u, 0xFFFFFFFFu,
    0xFFFFFFFFu, 0x00000000u, 0x00000000u, 0xFFFFFFFFu, 0x001C6EA4u, 0x001C6EBCu, 0x001C6EC8u, 0x01010000u,
    0x001C6F24u, 0x001C6F34u, 0x001C6F40u, 0x00000101u };
static const uint32_t s_uc_oldstr[4] = { 0x64616F4Cu, 0x76615320u, 0x47206465u, 0x00656D61u };   /* "Load Saved Game" */
static const uint32_t s_uc_site[13][3] = {     /* address, Driver 1's word, ours */
    { 0x801C6DF4u, 0x2624EA18u, 0x8E24E9ECu },   /* addiu a0, s1, -0x15e8 -> lw a0, -0x1614(s1): the table */
    { 0x801C6DF8u, 0x24050002u, 0x24050005u },   /* li a1, 2 -> 5 (init: rows) */
    { 0x801C6E1Cu, 0x2605E9E8u, 0x8E05E9E8u },   /* addiu a1, s0, -0x1618 -> lw a1, -0x1618(s0): the list */
    { 0x801C6E38u, 0x2664EA18u, 0x8E64E9ECu },   /* handler's table (s3) */
    { 0x801C6E5Cu, 0x2624E9E8u, 0x8E24E9E8u },   /* list draw (s1; jal delay slot, a0 used after the callee's 2nd word) */
    { 0x801C6E74u, 0x24A5E9E8u, 0x8CA5E9E8u },   /* the exit wipe */
    { 0x801C6EF4u, 0x24A5E9E8u, 0x8CA5E9E8u },   /* New Game's wipe */
    { 0x801C6F4Cu, 0x24A5E9E8u, 0x8CA5E9E8u },   /* Load Saved Game's wipes / re-init */
    { 0x801C7004u, 0x2484EA18u, 0x8C84E9ECu },
    { 0x801C7014u, 0x24050002u, 0x24050005u },
    { 0x801C7064u, 0x24A5E9E8u, 0x8CA5E9E8u },
    { 0x801C7094u, 0x24A5E9E8u, 0x8CA5E9E8u },
    { 0x801C70CCu, 0x24A5E9E8u, 0x8CA5E9E8u } };
/* 'New Game (Driver 2)' / 'Load Saved Game (Driver 2)' confirm: as Driver 1's New Game (0x800741F0(0), 0x80079B00(0),
 * 0x801C11E4, the wipe of our list) but MISSION 0x7C, CITY 3, game mode 0x17 (Take a Ride's game); then New Game's own
 * tail 0x801C6F04 (0x80074158(0), GameStart, return 1; same 0x18 frame, ra at 0x10) */
static const uint32_t s_uc_stub[18] = {
    0x27BDFFE8u,   /* addiu sp, sp, -0x18 */
    0xAFBF0010u,   /* sw ra, 0x10(sp) */
    0x0C01D07Cu,   /* jal 0x800741F0 */
    0x00002021u,   /*  move a0, zero */
    0x0C01E6C0u,   /* jal 0x80079B00 */
    0x00002021u,   /*  move a0, zero */
    0x0C070479u,   /* jal 0x801C11E4 */
    0x3C05001Du,   /*  lui a1, 0x1d */
    0x8CA5E9E8u,   /* lw a1, -0x1618(a1): our list */
    0x00002021u,   /* move a0, zero */
    0x0C070845u,   /* jal 0x801C2114 (wipe out) */
    0x00003021u,   /*  move a2, zero */
    0x3C030009u,   /* lui v1, 9 */
    0x2402007Cu,   /* li v0, 0x7c */
    0xAC626808u,   /* sw v0, 0x6808(v1): MISSION = 0x7C */
    0x24020003u,   /* li v0, 3 */
    0x080701BCu,   /* j 0x801C06F0 (part 2) */
    0xAC626834u }; /*  sw v0, 0x6834(v1): CITY = 3 */
static const uint32_t s_uc_stub2[4] = {
    0x24020017u,   /* li v0, 0x17 */
    0x08071BC1u,   /* j 0x801C6F04 (New Game's tail: GameStart) */
    0xAC6267F4u,   /*  sw v0, 0x67f4(v1): game mode = Take a Ride */
    0x00000000u };
static uint32_t s_uc_tab, s_uc_list;
static int s_uc_logged, s_uc_kind = -1, s_uc_screen_prev;   /* (#114: s_uc_save is declared in u2_story2.c) */
static int s_uc_active;              /* 1 = the Undercover screen is up (not Take a Ride's screen 6) */
static uint32_t s_ua_last; static int s_ua_age = 1000;
/* Mods > Unlock All on (its vblank runs: driver_gameplay.c counter) with its option 'Select Mission' */
static int c288_sm_on(void) {
    uint32_t c = dp_unlock_all_calls();
    if (c != s_ua_last) { s_ua_last = c; s_ua_age = 0; } else if (s_ua_age < 1000) s_ua_age++;
    return s_ua_age < 8 && dp_option_enabled("unlock-all", "select-mission");
}
static int uc_build(void) {
    if (s_uc_tab) return 1;
    if (!c288_pages()) return 0;
    s_uc_tab = psx_mod_alloc_guest_memory(UC_NROWS * 16u, 16u);
    s_uc_list = psx_mod_alloc_guest_memory((UC_NROWS + 1u) * 16u, 16u);
    return s_uc_tab && s_uc_list;
}
/* the visible rows (kinds) in screen order */
static int uc_rows(int* kind) {
    int n = 0;
    kind[n++] = UC_D1NEW; kind[n++] = UC_D2NEW; kind[n++] = UC_D1LOAD; kind[n++] = UC_D2LOAD;
    if (c288_sm_on()) kind[n++] = UC_SM;
    return n;
}
static void uc_tables(const int* kind, int n, uint32_t cur) {
    int grey[UC_NROWS] = { 0 }, order[UC_NROWS], k = 0;
    for (int i = 0; i < n; i++) { grey[i] = kind[i] == UC_D2LOAD && !s_uc_save && !s2_c351_on(); if (!grey[i]) order[k++] = i; }
    for (int r = 0; r < UC_NROWS; r++) {
        uint32_t conf = NOP_FN;
        if (r < n && !grey[r])
            conf = kind[r] == UC_D1NEW ? 0x001C6EC8u : kind[r] == UC_D1LOAD ? 0x001C6F40u : kind[r] == UC_SM ? 0x001C0E64u
                 : (kind[r] == UC_D2LOAD && s2_c351_on()) ? (s2_code_in && s2_h_load ? (s2_h_load & 0x1FFFFFFFu) : NOP_FN)   /* #114: card */
                 : (UC_STUB & 0x00FFFFFFu);
        uint32_t w[4] = { NOP_FN, NOP_FN, conf, 0 };
        int up = r, down = r;
        for (int i = 0; i < k; i++) if (order[i] == r) { up = order[(i + k - 1) % k]; down = order[(i + 1) % k]; }
        w[3] = (uint32_t)r | ((uint32_t)r << 8) | ((uint32_t)up << 16) | ((uint32_t)down << 24);
        for (int j = 0; j < 4; j++)
            if (psx_mod_read_word(s_uc_tab + 16u * (uint32_t)r + 4u * (uint32_t)j) != w[j]) psx_mod_write_word(s_uc_tab + 16u * (uint32_t)r + 4u * (uint32_t)j, w[j]);
    }
    int y0 = n > 4 ? 184 : 200, step = n > 4 ? 36 : 40;                /* Driver 1: y 200 / 240 */
    for (int r = 0; r <= n; r++) {
        uint32_t w[4] = { 0xFFFFFFFFu, 0u, 0u, 0xFFFFFFFFu };
        if (r < n) {
            w[0] = ((uint32_t)(y0 + step * r) << 16) | 320u;
            w[1] = 0x200u | ((uint32_t)r == cur && !grey[r] ? 1u : 0u);
            w[2] = s_c288_uc_ptr[kind[r]];
            w[3] = grey[r] ? 0x00606060u : 0xFFFFFFFFu;                 /* grey: the rows' font, dim (C293's way) */
        }
        for (int j = 0; j < 4; j++)
            if (psx_mod_read_word(s_uc_list + 16u * (uint32_t)r + 4u * (uint32_t)j) != w[j]) psx_mod_write_word(s_uc_list + 16u * (uint32_t)r + 4u * (uint32_t)j, w[j]);
    }
}
static void uc_disarm(void) {
    if (s_u2_armed && !u2_test_mission()) s_u2_armed = 0;
    s_u2_story = 0;
}
static void u2_uc_vblank(void) {
    c288_mission_vblank();
    c288_turn_track();
    if (!c288_on() || !u2_on() || !s_menu || !s_slot_enabled || s_classic || !fe_mark()) return;
    if (psx_mod_read_word(IN_FRONTEND) == 0u || !u2_pages() || !uc_build()) return;
    /* every site / old word must be Driver 1's or ours (FRONTEND resident and loaded), else leave everything */
    int todo = 0;
    for (int i = 0; i < 13; i++) {
        uint32_t w = psx_mod_read_word(s_uc_site[i][0]);
        if (w != s_uc_site[i][1] && w != s_uc_site[i][2]) return;
        todo |= w != s_uc_site[i][2];
    }
    for (int i = 0; i < 20; i++) {
        uint32_t a = UC_PL + 4u * (uint32_t)i, w = psx_mod_read_word(a);
        uint32_t want = i == 0 ? s_uc_list : i == 1 ? s_uc_tab : s_uc_stub[i - 2];
        if (w != s_uc_old[i] && w != want) return;
        todo |= w != want;
    }
    for (int i = 0; i < 4; i++) {
        uint32_t a = UC_STUB2 + 4u * (uint32_t)i, w = psx_mod_read_word(a);
        if (w != s_uc_oldstr[i] && w != s_uc_stub2[i]) return;
        todo |= w != s_uc_stub2[i];
    }
    int kind[UC_NROWS], n = uc_rows(kind);
    uint32_t cur = psx_mod_read_word(UC_CUR);
    if (cur >= (uint32_t)n) cur = 0;
    uint32_t screen = psx_mod_read_word(CH_SCREEN);
    /* screen word 6 is also Take a Ride's Day / Night + car screen (from the row list, screen 2): the Undercover screen is 6
     * entered from the main menu (1) with its cursor on Undercover (row 0); Load Saved Game's card screens keep 6 */
    if (screen == 6u && s_uc_screen_prev == 1 && psx_mod_read_word(0x801CDE60u) == 0u) { s_uc_active = 1; s_uc_save = s2_c351_on() ? 0 : c288_save_read(); }   /* #114 C351: the card */
    if (screen != 6u) s_uc_active = 0;
    s_uc_screen_prev = (int)screen;
    uc_tables(kind, n, cur);                                            /* tables before the code reads them */
    if (todo) {                                                         /* pointers + stub first, then the sites (one vblank) */
        psx_mod_write_word(UC_PL, s_uc_list);
        psx_mod_write_word(UC_PT, s_uc_tab);
        for (int i = 0; i < 18; i++)
            if (psx_mod_read_word(UC_STUB + 4u * (uint32_t)i) != s_uc_stub[i]) psx_mod_write_code_word(UC_STUB + 4u * (uint32_t)i, s_uc_stub[i]);
        for (int i = 0; i < 4; i++)
            if (psx_mod_read_word(UC_STUB2 + 4u * (uint32_t)i) != s_uc_stub2[i]) psx_mod_write_code_word(UC_STUB2 + 4u * (uint32_t)i, s_uc_stub2[i]);
        for (int i = 0; i < 13; i++)
            if (psx_mod_read_word(s_uc_site[i][0]) != s_uc_site[i][2]) psx_mod_write_code_word(s_uc_site[i][0], s_uc_site[i][2]);
        if (s_uc_logged++ < 3) { fprintf(stdout, "driver.chicago: C288 Undercover screen in place (rows %d, list %08X, table %08X, save %d)\n",
                                          n, s_uc_list, s_uc_tab, s_uc_save); fflush(stdout); }
    }
    if (screen == 1u) {                                                 /* the main menu: nothing armed, Take a Ride's own pages */
        if (s_uc_kind != -1 || s_c288_sm || s_c288_d1) { uc_disarm(); s_c288_d1 = 0; }
        s_uc_kind = -1; s_c288_sm = 0;
        if (s_page >= 2) { s_page = 0; psx_mod_write_word(MENU_CURSOR, 0); }
        return;
    }
    if (screen != 6u || !s_uc_active) { s2_uc_load = 0; return; }
    int k = kind[cur];
    s2_uc_load = s2_c351_on() && k == UC_D2LOAD;                        /* #114 C351: the card load stub in place */
    if (k == UC_D2NEW || (k == UC_D2LOAD && s_uc_save)) {               /* the story's first / saved mission */
        int m = k == UC_D2NEW ? s_u2_list[0].n : s_uc_save;
        s_c288_d1 = 0; s_c288_sm = 0;
        /* the Take a Ride block (chicago_slot_vblank) selects the city of the list row under MENU_CURSOR on every frontend
         * screen: point it at this mission's own row (page / row), else it re-selects another city after u2_arm */
        int idx = 0;
        while (idx < U2_N_MISSIONS && s_u2_list[idx].n != m) idx++;
        for (int pi = 0; pi < s_u2_npages; pi++)
            if (idx >= s_u2_pages[pi].first && idx < s_u2_pages[pi].first + s_u2_pages[pi].count) {
                s_page = 2 + pi;
                if (psx_mod_read_word(MENU_CURSOR) != (uint32_t)(idx - s_u2_pages[pi].first))
                    psx_mod_write_word(MENU_CURSOR, (uint32_t)(idx - s_u2_pages[pi].first));
            }
        u2_arm(m);
        s_u2_story = s_u2_armed == m;
        if (s_u2_story) s2_arm_run(m, k == UC_D2NEW);                  /* #114 C351: the run GameStart begins (ladder place) */
        if (k != s_uc_kind && u2_log()) fprintf(stdout, "driver.chicago: C288 Undercover: %s (mission %d)\n",
                                                 k == UC_D2NEW ? "New Game (Driver 2)" : "Load Saved Game (Driver 2)", m);
    } else if (k == UC_SM) {                                            /* Select Mission: Take a Ride's list on its page */
        if (s_uc_kind != UC_SM) { uc_disarm(); s_page = C288_SM_ROOT; psx_mod_write_word(MENU_CURSOR, 0); }
        s_c288_sm = 1;
    } else if (k != s_uc_kind) {                                        /* Driver 1's rows: nothing of ours armed */
        uc_disarm(); s_c288_d1 = 0; s_c288_sm = 0;
        if (s_page >= 2) s_page = 0;
    }
    s_uc_kind = k;
}

/* ---- C288: the Driver 2 story goes on (called at a mission's end and at the next level's parse) ------------------------
 * Driver 2 (glaunch.c MissionLadder): a completed mission goes on to the next one in the ladder (FMVs between them are U4).
 * Here: the save is written, the next mission is armed at the next level's mission parse (u2_level_start; the city / time /
 * car of the next mission may differ), and the game restarts with a full level load: Driver 1's restart exit code 3
 * (FUN_80024F1C case 3: fade, the level init again) with 0x800967BC = 1 (the init then loads the level + mission like a
 * new game: GLOAD screen, FUN_800212F0, the city of the mission's CITY step). A failed mission: Driver 1's game over menu as
 * before (exit 1). The last mission: the save says 'finished', the game over menu. */
static int s_u2_story_pend;
static uint32_t u2_story_end(void) {
    if (s2_story_end()) return 1u;                                     /* #114 C351: Driver 2's end menus + the ladder */
    c619e_end();                                                       /* C619E (#198): Select Mission: 'Mission Complete' / 'Mission Failed' */
    if (!s_u2_story || s_u2.over != U2_OVER_COMPLETE) return 1u;
    int i = 0;
    while (i < U2_N_MISSIONS && s_u2_list[i].n != s_u2.mission) i++;
    if (i >= U2_N_MISSIONS) return 1u;
    if (i + 1 >= U2_N_MISSIONS) { c288_save_write(s_u2.mission, 1); s_u2_story = 0; return 1u; }
    int nx = s_u2_list[i + 1].n;
    c288_save_write(nx, 0);
    int32_t hn[H_WORDS], *hc = u2_hdr(&s_u2);
    int same = u2_header(nx, hn) && hn[H_CITY] == hc[H_CITY]
               && u2_night_level(hn[H_TIME]) == u2_night_level(hc[H_TIME]);
    if (!same) {
        /* another city or the other day / night level: the in-game restart froze after loading Havana (#86 test M9 -> M10;
         * the plugin's level state is set up for a level start from the frontend): back to the menus instead, the save
         * holds the next mission (Undercover > Load Saved Game (Driver 2) continues). Exit 2 = Driver 1's Quit. */
        fprintf(stdout, "driver.chicago: C288 story: mission %d complete -> mission %d is in another level: back to the menu (saved)\n",
                s_u2.mission, nx); fflush(stdout);
        s_u2_story = 0;
        return 2u;
    }
    s_u2_story_pend = nx;
    psx_mod_write_byte(0x800967BCu, 1u);                               /* full level load in the restart */
    fprintf(stdout, "driver.chicago: C288 story: mission %d complete -> mission %d\n", s_u2.mission, nx); fflush(stdout);
    return 3u;
}
static void u2_story_parse(void) {                                     /* u2_level_start: the pending next mission */
    if (!s_u2_story_pend) return;
    int n = s_u2_story_pend;
    s_u2_story_pend = 0;
    u2_arm(n);
    s_u2_story = s_u2_armed == n;
}
/* test aid (runner, never in a probe): CHI_U2_TEST_WIN=n = a running mission is complete at core frame n (D2's
 * SetMissionComplete: timers paused, the 60-frame delay), for the story flow without playing each mission */
static int u2_test_win(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_TEST_WIN"); v = e && *e ? atoi(e) : 0; } return v; }
static void u2_test_win_apply(void) {
    if (!u2_test_win() || s_u2.over || s_u2.frame < u2_test_win()) return;
    s_u2.timer[0].flags |= TIMER_PAUSED; s_u2.timer[1].flags |= TIMER_PAUSED;
    s_u2.gameover_delay = 60; s_u2.over = U2_OVER_COMPLETE; s_u2.chase_target = -1;
    fprintf(stdout, "driver.chicago: U2 test: mission %d complete (CHI_U2_TEST_WIN)\n", s_u2.mission);
}

/* ---- main menu row "Undercover (Driver 2)" (Infrastructure #76, C268 U1 step 2) ------------------------------------------
 * #86 (C288, Q113 = remove it, user 09.11.): OFF by default now (CHI_U2_MAINMENU=1 = back, test fallback only): the main
 * menu is Driver 1's again; Driver 2's story starts at Undercover > New Game (Driver 2), the mission pages are Select
 * Mission's. Original notes:
 * Driver 1's main menu (FRONTEND 0x801C0AE8) = 8 rows in a 16-byte row table 0x801CDDDC (highlight, leave, confirm, bytes
 * left / right / up / down; handler 0x801C26E4, init 0x801C2644(table, count, cursor) calls every row's leave, then the
 * cursor row's highlight), cursor 0x801CDE60; a highlight lights its icon (element +8 short in the drawn list 0x801CDCD8)
 * and puts its label (table 0x801CDCB8) into the caption 0x801CDC8C. Left / right walk the ring Undercover, Car Chases,
 * Training, Cheats, Driving Games, Take a Ride, Options, High Scores. The 9th row goes right of Undercover (ring order
 * Undercover, Undercover (Driver 2), Car Chases ..): Tanner's icon (as Undercover; Options shares Take a Ride's car too),
 * caption "Undercover (Driver 2)", leave = Undercover's 0x801C0F10, confirm = Take a Ride's 0x801C0E64 (its wipe + the
 * Take a Ride selector) opening on the first Driver 2 mission page (s_page 2, set while the row is highlighted).
 * The table moves to mod memory (9 rows); its address sits in the old table's last word P (0x801CDE58) and the loop reads
 * it each frame: 8 FRONTEND words (entry 0x801C0B3C / 40, loop 0x801C0BA8 / C0 / C8 / E0, attract return 0x801C11B0 / BC:
 * 'lw a0, P' + count 9; the loop's base registers hold 0x001D0000). The old table's space holds the highlight stub (11 words).
 * Only with CHI_U2=1 and the paged menu (no word written otherwise = Driver 1 bit-exact); CHI_U2_MAINMENU=0 = no row.
 * Host-only (M8: the same words as FRONTEND.BIN patches + the table / stub in FRONTEND's own free space). */
#define U2MM_OLD   0x801CDDDCu
#define U2MM_P     0x801CDE58u
#define U2MM_CUR   0x801CDE60u
#define U2MM_NSTUB 11
static const uint32_t s_u2mm_orig[32] = {   /* Driver 1's row table (FRONTEND.BIN 0xDDDC) */
    0x001C0EE8u, 0x001C0F10u, 0x001C0F1Cu, 0x00000107u,   0x001C0CCCu, 0x001C0CECu, 0x001C0CF8u, 0x01010200u,
    0x001C0DA4u, 0x001C0DD0u, 0x001C0DDCu, 0x02020301u,   0x001C106Cu, 0x001C108Cu, 0x001C1098u, 0x03030402u,
    0x001C0FE8u, 0x001C1008u, 0x001C1014u, 0x04040503u,   0x001C0E2Cu, 0x001C0E58u, 0x001C0E64u, 0x05050604u,
    0x001C0F6Cu, 0x001C0F8Cu, 0x001C0F98u, 0x06060705u,   0x001C10E4u, 0x001C1104u, 0x001C1110u, 0x07070006u };
static const uint32_t s_u2mm_site[8][3] = {   /* address, Driver 1's word, ours */
    { 0x801C0B3Cu, 0x2484DDDCu, 0x8C84DE58u },   /* addiu a0, a0, -0x2224 -> lw a0, -0x21a8(a0) */
    { 0x801C0B40u, 0x24050008u, 0x24050009u },   /* li a1, 8 -> 9 */
    { 0x801C0BA8u, 0x02602021u, 0x8E44DE58u },   /* move a0, s3 -> lw a0, -0x21a8(s2) */
    { 0x801C0BC0u, 0x02602021u, 0x8E44DE58u },
    { 0x801C0BC8u, 0x24050008u, 0x24050009u },
    { 0x801C0BE0u, 0x24050008u, 0x24050009u },
    { 0x801C11B0u, 0x2484DDDCu, 0x8C84DE58u },
    { 0x801C11BCu, 0x24050008u, 0x24050009u } };
static uint32_t s_u2mm_tab, s_u2mm_stub[U2MM_NSTUB];
static int s_u2mm_logged;
static int u2mm_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_U2_MAINMENU"); v = e && *e == '1'; } return v; }
static int u2mm_build(void) {
    if (s_u2mm_tab) return 1;
    if (!s_u2_row_ptr) return 0;
    uint32_t t = psx_mod_alloc_guest_memory(9u * 16u, 16u);
    if (!t) return 0;
    for (int i = 0; i < 32; i++) psx_mod_write_word(t + 4u * (uint32_t)i, s_u2mm_orig[i]);
    psx_mod_write_word(t + 12u, 0x00000807u);              /* Undercover: left High Scores, right row 8 */
    psx_mod_write_word(t + 16u + 12u, 0x01010208u);        /* Car Chases: left row 8 */
    psx_mod_write_word(t + 128u + 0u, U2MM_OLD & 0x00FFFFFFu);   /* row 8: the stub (KUSEG like Driver 1's pointers) */
    psx_mod_write_word(t + 128u + 4u, 0x001C0F10u);        /* Undercover's leave (Tanner's icon off) */
    psx_mod_write_word(t + 128u + 8u, 0x001C0E64u);        /* Take a Ride's confirm */
    psx_mod_write_word(t + 128u + 12u, 0x08080100u);       /* left Undercover, right Car Chases, up / down itself */
    uint32_t lab = s_u2_row_ptr, hi = ((lab + 0x8000u) >> 16) & 0xFFFFu, lo = lab & 0xFFFFu;
    const uint32_t stub[U2MM_NSTUB] = {
        0x3C03001Du,              /* lui v1, 0x1d */
        0x24020001u,              /* li v0, 1 */
        0xA462DD08u,              /* sh v0, -0x22f8(v1): Tanner's icon on (as Undercover's highlight 0x801C0EE8) */
        0x3C020009u,              /* lui v0, 9 */
        0x24030004u,              /* li v1, 4 */
        0xAC4367F4u,              /* sw v1, 0x67f4(v0): the mode word as Take a Ride's highlight (its confirm follows) */
        0x3C020000u | hi,         /* lui v0, hi(label) */
        0x24420000u | lo,         /* addiu v0, v0, lo(label) */
        0x3C03001Du,              /* lui v1, 0x1d */
        0x03E00008u,              /* jr ra */
        0xAC62DC8Cu };            /* sw v0, -0x2374(v1): caption = "Undercover (Driver 2)" */
    memcpy(s_u2mm_stub, stub, sizeof stub);
    s_u2mm_tab = t;
    return 1;
}
static void c561r_vblank(void);                           /* C561 r2 (#198, chicago/c562/c562_spawn.c) */
static void u2_mainmenu_vblank(void) {
    c561r_vblank();                                           /* C561 r2 (#198, CHI_C561R): a Driver 1 mission's pick = car choice 0 */
    c448_vblank();                                            /* C448 (#153): Driver 1's second-car tyre effects block for the mission car */
    c396_vblank();                                            /* C396 (#125): Driver 2's MissionSay queue */
    c139_vblank();                                            /* C139 (#198 r3): Driver 2's cop speech on Driver 1's radio (CHI_C139) */
    if (u2_on() && u2_cutplay_on()) u2kp_xa_vblank();         /* #99 C317: the cutscene speech (one vblank of XA into the SPU CD input) */
    if (u2_on()) c431_vblank();                               /* C431 (#144): no stale VRAM shown before the level's first frame (CHI_C431) */
    if (u2_on()) c431_dump_vblank();                          /* C431 (#144) test aid: the first displayed frames (CHI_U2_TEST + CHI_C431_DUMP) */
    s2_vblank();                                              /* #114 C351 / C355: the story ladder stub + its answers, end menu tables */
    if (u2_on() && s_u2_run && fe_mark()) { s_u2_run = 0; chi_c204_u2_doors(0); u2_cops_restore(); }   /* #77: back in the menus = no mission runs (a later level's
                                                            * parse with s0 != the word must not find a stale run) */
    u2_uc_vblank();                                        /* #86 C288: the Undercover screen + Select Mission's MISSION word */
    if (!u2_on() || !u2mm_on() || !s_menu || !s_slot_enabled || s_classic || !fe_mark()) return;
    /* #77 (review 3, false): gInFrontend is already 1 when the title first shows: the boot path FUN_80024754 case 0
     * (intro FMV, attract level, FRONTEND.BIN) ends at 0x80024CE4 'jal 0x80025638' = ReInitFrontend (sets it 1) before the
     * menus; fresh-boot poll: FRONTEND up at frame 424 with gInFrontend 1, row 8 caption present */
    if (psx_mod_read_word(IN_FRONTEND) == 0u || !u2_pages() || !u2mm_build()) return;
    /* every site / old-table word must be Driver 1's or ours (FRONTEND resident and loaded), else leave everything */
    int todo = 0;
    for (int i = 0; i < 8; i++) {
        uint32_t w = psx_mod_read_word(s_u2mm_site[i][0]);
        if (w != s_u2mm_site[i][1] && w != s_u2mm_site[i][2]) return;
        todo |= w != s_u2mm_site[i][2];
    }
    for (int i = 0; i < 32; i++) {
        uint32_t a = U2MM_OLD + 4u * (uint32_t)i, w = psx_mod_read_word(a);
        uint32_t want = i < U2MM_NSTUB ? s_u2mm_stub[i] : a == U2MM_P ? s_u2mm_tab : s_u2mm_orig[i];
        if (w != s_u2mm_orig[i] && w != want) return;
        todo |= w != want;
    }
    if (todo) {                                            /* the table address + stub first, then the sites (one vblank) */
        psx_mod_write_word(U2MM_P, s_u2mm_tab);
        for (int i = 0; i < U2MM_NSTUB; i++)
            if (psx_mod_read_word(U2MM_OLD + 4u * (uint32_t)i) != s_u2mm_stub[i]) psx_mod_write_code_word(U2MM_OLD + 4u * (uint32_t)i, s_u2mm_stub[i]);
        for (int i = 0; i < 8; i++)
            if (psx_mod_read_word(s_u2mm_site[i][0]) != s_u2mm_site[i][2]) psx_mod_write_code_word(s_u2mm_site[i][0], s_u2mm_site[i][2]);
        if (s_u2mm_logged++ < 3) { fprintf(stdout, "driver.chicago: U2 main menu row in place (table %08X)\n", s_u2mm_tab); fflush(stdout); }
    }
    /* on the main menu (screen 1): our row highlighted -> Take a Ride opens on the first mission page; Take a Ride / Driving
     * Games highlighted while a mission page is set -> back to page 0 (Driver 1 cities) */
    if (psx_mod_read_word(CH_SCREEN) == 1u) {
        uint32_t mc = psx_mod_read_word(U2MM_CUR);
        if (mc == 8u && s_page < 2) { s_page = 2; psx_mod_write_word(MENU_CURSOR, 0); }
        else if (mc != 8u && mc < 9u && s_page >= 2) {   /* #77 (review 4): any other row (was only 4 / 5) -> page 0 */
            s_page = 0; psx_mod_write_word(MENU_CURSOR, 0);
            if (s_u2_armed && !u2_test_mission()) s_u2_armed = 0;
        }
    }
}
