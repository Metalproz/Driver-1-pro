/* C204 On foot (Driver 2's Tanner), stage 1a: the rules core (tanner.c) bound to Driver 1 (Infrastructure #25, 06.11.).
 *
 * Mods option driver.personal "on-foot" (plugin id driver.on-foot), default off; CHI_C204=1 forces it on (tests).
 * Off: nothing below runs, no guest word is written (Driver 1 bit-exact).
 *
 * How Tanner lives in Driver 1 (design/C204_ON_FOOT.md section 3):
 * - Car 0 stays "the player" for every engine reader (camera, streaming, minimap, cops, peds, scripts): while Tanner is on
 *   foot car 0 is his invisible body: position / map position / heading written every game frame, upright, no velocity,
 *   out of the physics (StepSim's pad join 0x80023244 jumps over ProcessCarPad + the active-list add) and not drawn (the
 *   car-0 draw call 0x800258A0 is a nop). Both are code words the plugin writes only while Tanner exists.
 * - The car he left is copied into car 24 / AI record 23 (not dispatched outside cop modes) as a parked car (state 1,
 *   no road), added to the active list at GlobalTimeStep's entry each frame (physics, collisions), drawn by the AI car
 *   loop; dent vertices copied with it. Getting back in copies it back into car 0.
 * - The stand-in figure is one of Driver 1's own pedestrian slots (personality 7 = no behaviour), written after the ped
 *   control (post-physics hook) and drawn by Driver 1's ped renderer (user Q92 = A; Driver 2's 3D Tanner = stage 1c).
 * - Input: the recorded / replayed pad (0x8009705C), so replays re-run Tanner. The replay entries keep UP / DOWN
 *   (mask 0xA0FC -> 0xF0FC at 0x8005BF98 / 0x8005C0D4 / 0x8005C2B8, written at every level start while the option is on).
 * - All state is in guest memory (a mod-memory block + guest structs): rewind / save states / replays stay consistent.
 * - Exit allowed in Take a Ride only (user Q91 = A); exit = UP + TRIANGLE (Q90 = A).
 * Host-only (M8 list): this binding; the core builds for mipsel too. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../c895/c895_env.h"   /* C895 (#392) */

#include "mod_plugins.h"
#include "cpu_state.h"
#include "tanner.c"
#include "tanner_draw.c"          /* 1c: Driver 2's 3D Tanner (TPK1 parser + skeleton) */

#define CAR0          0x8009B0A4u
#define CAR_SZ        0x18Cu
#define CAR_OF(i)     (CAR0 + (uint32_t)(i) * CAR_SZ)
#define PARK_CAR      24
#define PARK_REC      23
#define AI_REC        0x80098950u
#define REC_OF(i)     (AI_REC + (uint32_t)(i) * 0x50u)
#define N_TRAFFIC     22
#define ACTIVE_LIST   0x8009AC48u
#define ACTIVE_N      0x80097030u
#define PAD_REC       0x8009705Cu      /* the frame's pad as recorded / replayed */
#define STEER_REC     0x80097060u
#define ANALOG_REC    0x80097061u
#define FRAME_CTR     0x800970D8u
#define FELONY        0x80097708u
static int s_u2_doors;                                  /* #77 C268: a D2 mission locked the doors (chi_c204_u2_doors) */
#define PURSUIT       0x8009770Cu
#define CITY          0x80096834u
#define MISSION_NO    0x80096808u
#define EXIT_CODE     0x8009709Cu
#define MISSION_OVER  0x80096878u
#define MAX_DAMAGE    0x80096E7Cu
#define CAM_HEIGHT    0x8008A1E0u
#define CAM_MAXD      0x80096A64u
#define CAM_CURD      0x80096A60u
#define CAM_MODE      0x80096897u
#define DENT_VERTS    0x800B09BCu      /* + car * 0x400 */
#define PEDS          0x800BFA7Cu
#define PED_SZ        0x58u
#define PED_FREE      0x800C0340u
#define PED_USED      0x800976C0u
#define PED_MOTIONS   0x800C015Cu      /* [0] walk, [1] dive, [2] run, [3] idle */
#define PED_LIMBS     0x0008B8F8u      /* a walker's limb table, stored as the game stores it */
#define RCOSSIN       0x8008EAA8u
#define MODEL_TABLE   0x80115600u      /* = driver_chicago.c MODEL_TABLE_ADDR */
#define RM_HEADER     0x8009E714u
#define RM_TABLES     0x8009D8F4u
#define RM_PARITY     0x80097374u
#define SURF_PTRS     0x8009D904u
/* code words */
#define W_JOIN        0x80023244u      /* jal ProcessCarPad -> j 0x80023278 (skip the pad + active add) */
#define W_JOIN_ORIG   0x0C007FC9u
#define W_JOIN_FOOT   0x08008C9Eu
#define W_DRAW        0x800258A0u      /* jal DrawCar(0, 0) -> nop */
#define W_DRAW_ORIG   0x0C00E9A6u
#define W_RULES       0x80023404u      /* jal FUN_8001A9BC (road-rule felonies of car 0) -> nop: Driver 2's
                                         CheckPlayerMiscFelonies returns at once for a pedestrian */
#define W_RULES_ORIG  0x0C006A6Fu
/* (e) the player's engine (FUN_8004CF50 every frame: channel 1 idle volume = car +0x182 - 12000, channel 0 engine
 * volume = -2000 - car +0x182): Driver 2 MakeTheCarShutUp / playerCarId -1 = volume -10000 (silent) */
#define W_IDLE_VOL    0x8004D05Cu      /* addiu a3, a3, -12000 */
#define W_IDLE_ORIG   0x24E7D120u
#define W_REVS_VOL    0x8004D080u      /* addiu a3, a3, -2000 */
#define W_REVS_ORIG   0x24E7F830u
#define W_VOL_OFF     0x2407D8F0u      /* addiu a3, zero, -10000 */
#define CAM_YAW       0x80096A58u      /* follow camera angle (Driver 2 lp->cameraAngle) */
#define CAM_POSW      0x8008A8F0u      /* camera position x, y (down), z */
#define CAM_TRACK     0x80097658u      /* byte: the fixed camera (mode 5) turns to its target */
#define CAM_TARGET    0x80096890u      /* word: target car of the fixed camera */
static const uint32_t k_mask_sites[3] = { 0x8005BF98u, 0x8005C0D4u, 0x8005C2B8u };

#define SCALE         132              /* Driver 1 world = Driver 2 x 1.32 */
#define CAR_HALF_W    186              /* Driver 1 car-car box half width (NOTES C42) */
#define CAR_HALF_L    520
#define PING_OUT      31680            /* Driver 2 CheckPingOut 24000 x 1.32 */
#define CAM_FOOT_H    (-290)           /* Driver 2 on foot: 220 above Tanner, x 1.32 */
#define CAM_FOOT_D    1122             /* 850 x 1.32 */

#define F_FOOT   1u
#define F_PARKED 2u
#define F_PED    4u
#define F_TAKEN  8u                    /* 1b: car 0 drives a taken traffic car (model take_m) */
#define F_CIV    16u                   /* 1b: the pulled-out driver walks off (Driver 1 ped slot civ_ped) */
static int s735_cop;                   /* C735 (#276): the player-cop flag belongs to a taken police car (defined below) */
#define C204_MAGIC 0x34303243u        /* "C204" */

typedef struct Block {
    uint32_t magic, flags;
    int32_t ped, cam_h, cam_d, cam_cur, cam_mode, felony;
    int32_t snd, snd_timer;            /* (e) player engine: 0 on, 1 idle off (getting out), 2 both off; restart timer */
    int32_t door, door_x, door_y, door_z, door_track;   /* (d) Driver 2 view-5 door camera: on, position (y down), 0x80097658 */
    C204Tanner t;
    /* 1b (Infrastructure #32): the taken car and what it replaced */
    int32_t take_m, take_pal;          /* resident model (1..5) + palette byte of the taken car */
    int32_t left_car;                  /* car slot of the car just left (door-close sound) */
    int32_t sfx_ok;                    /* 1 = sfx_save holds the own car's sound entries (taken car plays its model's) */
    uint32_t sfx_save[12];             /* bank 0 table entries 1 / 2 / 27 (engine, idle, horn) of the own car */
    uint32_t own_panel[65];            /* the own car's polygon damage bytes 0x800B08B8 (260 B, Driver 1's player buffer) */
    int32_t civ_ped, civ_t, civ_x, civ_z, civ_dir;   /* the driver pulled out: ped slot, frames, position, heading */
    int32_t test_n, test_prev;         /* test aid CHI_C204_TEST_BRING: presses used, TRIANGLE held last frame */
    /* (g)/(i) Infrastructure #37 (CHI_C204_TRAFFIC=1): Driver 2's carPauseCnt + the horn frame per Driver 1 traffic record */
    int16_t pause[22];
    uint32_t horn_f[22];
    /* (m) Infrastructure #37 (CHI_C204_CARFELONY=1; user rule 06.11., Driver 2 car_data[].felonyRating): felony per car slot
     * (1..22 traffic records + 1, 24 = the own parked car) and the 'spawned as police' flag per traffic slot */
    int16_t car_fel[26];
    uint8_t car_cop[26];
    int32_t take_fel;                  /* (m) the rating of the car being taken (set by take_car) */
    /* (h) Infrastructure #41 (CHI_C204_LEFTCAR=1): 1 = car slot k is a car Tanner left = Driver 2's empty civilian car
     * (CIV_AI + THRUST_STOP + CTRL_EMPTY): in the physics, no thrust / steer / brake, all four wheels locked. Read by the
     * StepOneCar lock words (code_lock) as a byte array indexed by the car's id byte (+0). */
    uint8_t empty[32];
    /* (n) Infrastructure #43 (CHI_C204_EXIT=1): Driver 1's player-cop flag 0x80096840 of the own car while Tanner is out of
     * it (0 = not a police car), restored when he gets back in */
    int32_t cop_flag;
    /* C221 Infrastructure #53 (CHI_C204_LEFTBOX, within LEFTCAR): the own car's car-car box half x / half z (PBX / PBZ) and
     * broad-phase reach (car +0x16) at the moment it was parked in car 24 (the exe gives PBX / PBZ to car 0 only) */
    int32_t own_bx, own_bz, own_reach;
    /* C246 Infrastructure #63 (CHI_C246): chase music held after getting out (1 = held, waiting for a car without a pursuit;
     * 2 = armed: the next pursuit in this car starts the chase music) */
    int32_t mus;
    /* C245 test aid (CHI_C245_TEST=1, runner c245_door; never in a probe): car slot (0 = none), spot (0 door left, 1 door
     * right, 2 middle of the side, 3 front, 4 rear), model / state / cop slot to force (-1 = keep), frames to hold */
    int32_t test_chase;                /* Q105 test aid (CHI_C245_TEST=1): 1 = treat as a pursuit on (block size - 28) */
    int32_t t245[6];
} Block;

extern int chi_c204_d2_height(int32_t x, int32_t y, int32_t z, int32_t* out);
extern int chi_c889_tanner_ground(int32_t x, int32_t y, int32_t z, int32_t* out);   /* C889 (#372): driver_chicago.c */
int chi_u2_c613d2(void);                                   /* C613D2 (#198, chicago/u2/u2_c613.c): a wrecked car may be left (D2) */

static int s_opt;                  /* Mods option */
static uint32_t s_blk;             /* guest address of the block (mod memory) */
/* C226 / C228 / C229 (Infrastructure #57 07.11., user review of probe 43): one runtime getenv switch per item ('0' = off) */
static int sw_on(const char* name, int* cache) {
    if (*cache < 0) { const char* e = getenv(name); *cache = !(e && *e == '0'); }
    return *cache;
}
static int c226a_on(void) { static int v = -1; return sw_on("CHI_C226A", &v); }   /* Tanner's channel: no stale tracking */
static int c226b_on(void) { static int v = -1; return sw_on("CHI_C226B", &v); }   /* the left own car's damage textures */
static int c226c_on(void) { static int v = -1; return sw_on("CHI_C226C", &v); }   /* Driver 1 traffic stops for empty cars */
static int c226d_on(void) { static int v = -1; return sw_on("CHI_C226D", &v); }   /* the taken car's damage bytes */
static int c228_on(void)  { static int v = -1; return sw_on("CHI_C228", &v); }    /* the pulled-out driver: run, then a ped */
/* C245 / C248 (Infrastructure #63 08.11., user review of probe 44): runtime getenv, '0' = off / '1' = on, default C63_DEF */
#define C63_DEF 1                        /* tested 08.11. (runner c245_door / c246_music / c247_horn) */
static int sw_def(const char* name, int* cache) {
    if (*cache < 0) { const char* e = getenv(name); *cache = e && *e ? *e != '0' : C63_DEF; }
    return *cache;
}
static int c245_on(void) { static int v = -1; return sw_def("CHI_C245", &v); }    /* enter every car only at its driver door */
static int c248_on(void) { static int v = -1; return sw_def("CHI_C248", &v); }    /* only patrol / pursuit cops are locked */
static int16_t s_rcs[4096 * 2];
static int s_rcs_ok, s_bad;

static uint32_t rd(uint32_t a) { return psx_mod_read_word(a); }
static int32_t rds(uint32_t a) { return (int32_t)psx_mod_read_word(a); }
static int16_t rdh(uint32_t a) { return (int16_t)psx_mod_read_half(a); }
static uint8_t rdb(uint32_t a) { return psx_mod_read_byte(a); }
static void wr(uint32_t a, uint32_t v) { psx_mod_write_word(a, v); }
static void wrh(uint32_t a, uint16_t v) { psx_mod_write_half(a, v); }
static void wrb(uint32_t a, uint8_t v) { psx_mod_write_byte(a, v); }
static void copy_guest(uint32_t to, uint32_t from, uint32_t n) { for (uint32_t k = 0; k < n; k += 4) wr(to + k, rd(from + k)); }
static void copy_bytes(uint32_t to, uint32_t from, uint32_t n) { for (uint32_t k = 0; k < n; k++) wrb(to + k, rdb(from + k)); }
static void zero_guest(uint32_t to, uint32_t n) { for (uint32_t k = 0; k < n; k += 4) wr(to + k, 0); }

static int logging(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_LOG"); v = e && *e == '1'; }
    return v;
}

int c204_enabled(void) {
    static int env = -1;
    /* C895 (#392; CHI_C895_ENV=1, default OFF; found by #348): -2 (= not set) also is < 0, so every call searched the whole environment
     * again (per car and per draw call, ~4 % of the emulation thread in a Rio chase). Asked once with the switch on. */
    extern int g_c895_env;                               /* c895_env.c */
    if (env == -1 || (env < 0 && g_c895_env <= 0)) { const char* e = getenv("CHI_C204"); env = e ? (*e == '1' ? 1 : 0) : -2; }
    if (env == 1) return !s_bad;
    if (env == 0) return 0;
    return s_opt && !s_bad;
}
static void on_foot_activate(void) { s_opt = 1; }

/* ---- block ---------------------------------------------------------------------------------------------------- */
/* (l) Infrastructure #37: the block goes through a word buffer + memcpy. Writing the struct through a uint32_t pointer and
 * then reading its 16 / 8-bit fields broke strict aliasing: the compiler folded the drawer's reads of dir / action / frame
 * to the memset's zeros (Tanner drawn frozen in one pose, always facing one way) while the logic kept working. */
static int carfel_on(void);
static void left_mark(Block* b, int k, int on);    /* (h) */
static void blk_load(Block* b) {
    uint32_t w[(sizeof(Block) + 3u) / 4u];
    memset(b, 0, sizeof *b);
    if (!s_blk) return;
    for (uint32_t k = 0; k < sizeof w / 4u; k++) w[k] = rd(s_blk + 4u * k);
    memcpy(b, w, sizeof *b);
    if (b->magic != C204_MAGIC) memset(b, 0, sizeof *b);
}
static void blk_store(const Block* b) {
    if (!s_blk) {
        if (!b->flags && !carfel_on()) return;         /* nothing to keep: no allocation (option on, never left the car) */
        s_blk = psx_mod_alloc_guest_memory((uint32_t)((sizeof *b + 15u) & ~15u), 16u);
        if (!s_blk) { s_bad = 1; fprintf(stdout, "driver.personal: C204 no guest memory, on foot off\n"); return; }
        if (logging()) fprintf(stdout, "driver.personal: C204 block at %08x (%u B)\n", (unsigned)s_blk, (unsigned)sizeof *b);
    }
    Block c = *b;
    c.magic = C204_MAGIC;
    uint32_t w[(sizeof(Block) + 3u) / 4u];
    memset(w, 0, sizeof w);
    memcpy(w, &c, sizeof c);
    for (uint32_t k = 0; k < sizeof c / 4; k++) wr(s_blk + 4u * k, w[k]);
}

/* ---- code words ----------------------------------------------------------------------------------------------- */
static void set_code(uint32_t a, uint32_t want, uint32_t alt) {
    uint32_t w = rd(a);
    if (w == want) return;
    if (w != alt) {                                   /* not the code we know: never touch it */
        fprintf(stdout, "driver.personal: C204 code word %08x is %08x (expected %08x / %08x), on foot off\n",
                (unsigned)a, (unsigned)w, (unsigned)want, (unsigned)alt);
        s_bad = 1;
        return;
    }
    psx_mod_write_code_word(a, want);
}
/* C714 (Infrastructure #263, CHI_C714=1, runtime getenv, default OFF): first-person view on foot. Driver 2 (camera.c
 * PlaceCameraInCar, cameraCarId < 0 = the pedestrian player): eye = Tanner's position + head_pos - 25 (head_pos = the NECK
 * joint height, motion_c.c), viewer_position.vz = 0 (no forward offset), BuildWorldMatrix from camera_angle (level: vx = the
 * analog look pitch, 0 on a pad, vy = TurnHead look - baseDir, vz 0). Driver 1's in-car camera FUN_8003D810 (modes 2 / 4)
 * on foot took the eye from car 0 = Tanner's pelvis + 50, 500 ahead (0x80096A84, the car model's eye) + 250 along the
 * look, and the orientation from car 0's DRAW matrix 0x800AF6A0, which DrawCar no longer refreshes on foot (W_DRAW nop):
 * stale heading / tilt of the moment he got out, eye at waist height in front of him (user probe 62 snapshot, C714).
 * On foot (live play only): car 0's draw matrix 0x800AF6A0 is rebuilt from car 0 +4 (the level heading matrix write_body
 * keeps every frame) with DrawCar's own formula (c714_drawmat), and 4 immediates of FUN_8003D810 are swapped: forward
 * 0x80096A84 -> 0, the y base 10 -> -98 (eye = pelvis + 158 = Tanner's neck
 * 125 + Driver 2's 25 (x 1.32); ground + 329), the look-turn z offsets -250 / +250 -> 0 (the eye stays on Tanner when
 * looking left / right / back, = Driver 2 vz 0). FOV / look-turn smoothing = Driver 1's in-car code (SetGeomScreen 256,
 * the 0x80096A74 / 78 head turn = Driver 2 TurnHead). Tanner is not drawn in mode 2 (c204_draw_entry 'eyes', Driver 2).
 * M8: plain code words (a guest patcher sets / restores them with the on-foot flag). */
static int c714_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C714"); v = e && *e == '1'; } return v; }
static int s_c714_bad;
static void c714_words(int want) {
    static const uint32_t a[4]  = { 0x8003D85Cu, 0x8003D874u, 0x8003DA80u, 0x8003DA84u };
    static const uint32_t o[4]  = { 0x8F820314u, 0x2402000Au, 0x2402FF06u, 0x240200FAu };
    static const uint32_t nw[4] = { 0x24020000u, 0x2402FF9Eu, 0x24020000u, 0x24020000u };
    if (s_c714_bad) return;
    for (int i = 0; i < 4; i++) {
        uint32_t w = rd(a[i]);
        if (w != o[i] && w != nw[i]) {
            fprintf(stdout, "driver.personal: C714 code word %08x is %08x (expected %08x / %08x), C714 off\n",
                    (unsigned)a[i], (unsigned)w, (unsigned)o[i], (unsigned)nw[i]);
            s_c714_bad = 1;
            for (int k = 0; k < i; k++) if (rd(a[k]) == nw[k]) psx_mod_write_code_word(a[k], o[k]);
            return;
        }
    }
    for (int i = 0; i < 4; i++) {
        uint32_t t = want ? nw[i] : o[i];
        if (rd(a[i]) != t) psx_mod_write_code_word(a[i], t);
    }
}
static void code_on_foot(int foot) {
    if (c714_on()) c714_words(foot && rdb(0x80096899u) == 0u);   /* C714: live play only (replay cameras: Driver 1's) */
    set_code(W_JOIN, foot ? W_JOIN_FOOT : W_JOIN_ORIG, foot ? W_JOIN_ORIG : W_JOIN_FOOT);
    set_code(W_DRAW, foot ? 0u : W_DRAW_ORIG, foot ? W_DRAW_ORIG : 0u);
    set_code(W_RULES, foot ? 0u : W_RULES_ORIG, foot ? W_RULES_ORIG : 0u);
}
int chi_c726_garage_mute(void);    /* C726 (#271, c701_garage.c): 1 = the Undercover garage runs (CHI_C726): engine silent */
static void code_sound(int snd) {
    if (chi_c726_garage_mute()) snd = 2;                 /* C726: the held garage car makes no engine sound (V4.11's garage) */
    set_code(W_IDLE_VOL, snd >= 1 ? W_VOL_OFF : W_IDLE_ORIG, snd >= 1 ? W_IDLE_ORIG : W_VOL_OFF);
    set_code(W_REVS_VOL, snd >= 2 ? W_VOL_OFF : W_REVS_ORIG, snd >= 2 ? W_REVS_ORIG : W_VOL_OFF);
}
static int door_cam_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_DOORCAM"); v = !(e && *e == '0'); }
    return v;
}
/* (h) Driver 2 wheelforces.c GetFrictionScalesDriver1: 'controlType == CIV_AI && thrustState == CIV_AI_THRUST_STOP (&&
 * ctrlState != DIED_WITH_MUSIC) -> wheel[0..3].locked = 1'. Driver 1's StepOneCar has the same block without that clause
 * (0x8001E0C4..0x8001E118: all four locked only while braking hard: thrust < 0 && wheel speed > 0xF000 && a1). The 22 words
 * are rewritten to the same logic + 'else locked = empty[car id]' (the block's byte array): every other car stores what it
 * stored before (0 / 1), a car Tanner left gets all four wheels locked = Driver 2's empty car. Written only while such a
 * car exists (CHI_C204_LEFTCAR=1); the original words otherwise. */
#define W_LOCK        0x8001E0C4u
static const uint32_t k_lock_orig[22] = {
    0x8EA200F0u, 0x00000000u, 0x0441000Fu, 0x3402F000u, 0x8EA30104u, 0x00000000u, 0x0043102Au, 0x1040000Au, 0x00000000u,
    0x8FAF0174u, 0x00000000u, 0x11E00006u, 0x24020001u, 0xA2A20085u, 0xA2A20081u, 0xA2A2007Du, 0x08007847u, 0xA2A20079u,
    0xA2A00085u, 0xA2A00081u, 0xA2A0007Du, 0xA2A00079u };
static void lock_words(uint32_t flags, uint32_t* w) {
    static const uint32_t k[22] = {
        0x8EA200F0u,             /* lw    v0, 0xF0(s5)        thrust                                   */
        0x00000000u,             /* nop                                                                */
        0x0441000Au,             /* bgez  v0, chk                                                      */
        0x3402F000u,             /* ori   v0, zero, 0xF000                                             */
        0x8EA30104u,             /* lw    v1, 0x104(s5)       wheel speed                              */
        0x00000000u,             /* nop                                                                */
        0x0043102Au,             /* slt   v0, v0, v1                                                   */
        0x10400005u,             /* beqz  v0, chk                                                      */
        0x00000000u,             /* nop                                                                */
        0x8FAF0174u,             /* lw    t7, 0x174(sp)                                                */
        0x00000000u,             /* nop                                                                */
        0x15E00006u,             /* bnez  t7, store           (Driver 1's hard-brake lock)             */
        0x24020001u,             /* li    v0, 1                                                        */
        0x92AF0000u,             /* chk: lbu t7, 0(s5)        car id                                   */
        0x3C020000u,             /* lui   v0, hi(empty)                                                */
        0x004F1021u,             /* addu  v0, v0, t7                                                   */
        0x90420000u,             /* lbu   v0, lo(empty)(v0)   Driver 2: an empty car's wheels lock     */
        0x00000000u,             /* nop                                                                */
        0xA2A20085u, 0xA2A20081u, 0xA2A2007Du, 0xA2A20079u };   /* store: wheel[3..0].locked = v0      */
    memcpy(w, k, sizeof k);
    w[14] |= ((flags + 0x8000u) >> 16) & 0xFFFFu;
    w[16] |= flags & 0xFFFFu;
}
/* C220 (Infrastructure #52, CHI_C204_LEFTHOLD, default ON within LEFTCAR; =0 off): Driver 2 wheelforces.c
 * AddWheelForcesDriver1, locked wheel: 'if (ABS(pointVel[0]) + ABS(pointVel[2]) < 8000) surfaceNormal = (0, ONE, 0)'.
 * Driver 1's wheel loop has the same locked branch (ratan2 of the wheel's point velocity -> friction along it) without that
 * clause, so on a slope the suspension force keeps its downhill part and the locked wheels' friction (proportional to the
 * slide speed) only balances it at a steady creep: the empty car slid down Havana's start street and turned on Chicago's.
 * The 48 words 0x8001E698..0x8001E754 (spring 230 x new - 100 x old compression, the locked byte test, the locked branch
 * (ratan2 + sin / cos lookup) and the unlocked branch) are rewritten more compactly (the two shift-add multiplies -> mult,
 * the table lookup / move-before-branch nops folded) with room for that clause; it applies only to a wheel whose locked byte
 * is 2 = a car Tanner left (the lock words store empty[car id], 2 with this switch; Driver 1's hard-brake lock stores 1;
 * every reader of the locked bytes tests nonzero only). Every other wheel computes exactly what it computed before (same
 * values in s3 / a2 / a3 / sp+0xC0; t0 / t1 / v0 / v1 / a0 / a1 / t7 / HI / LO are written before they are read again).
 * Written only while a left car exists, the original words otherwise. */
#define W_FLAT        0x8001E698u
static const uint32_t k_flat_orig[48] = {
    0x001618C0u, 0x00761823u, 0x00031880u, 0x00761821u, 0x00031880u, 0x00761823u, 0x8E220028u, 0x00031840u, 0x00822821u,
    0x00131040u, 0x00531021u, 0x000210C0u, 0x00531021u, 0x00021080u, 0xAFA500C0u, 0x91E40001u, 0x00000000u, 0x10800014u,
    0x00629823u, 0x00C02021u, 0x04810002u, 0x00000000u, 0x2484003Fu, 0x04A10002u, 0x00042183u, 0x24A5003Fu, 0x0C01DD59u,
    0x00052983u, 0x30420FFFu, 0x3C040009u, 0x2484EAAAu, 0x00021080u, 0x00441821u, 0x00822021u, 0x84670000u, 0x8486FFFEu,
    0x080079D6u, 0x00000000u, 0x32E20001u, 0x14400005u, 0x00000000u, 0x8FAF0124u, 0x8FA60128u, 0x080079D6u, 0x000F3823u,
    0x8FAF011Cu, 0x8FA60120u, 0x000F3823u };
static const uint32_t k_flat[48] = {
    0x240300E6u,   /* addiu v1, zero, 230                                                 */
    0x02C30018u,   /* mult  s6, v1               230 x new compression                    */
    0x8E220028u,   /* lw    v0, 0x28(s1)                                                  */
    0x91E80001u,   /* lbu   t0, 1(t7)            wheel locked (2 = a car Tanner left)     */
    0x00822821u,   /* addu  a1, a0, v0           point velocity z                         */
    0x00001812u,   /* mflo  v1                                                            */
    0x24020064u,   /* addiu v0, zero, 100                                                 */
    0xAFA500C0u,   /* sw    a1, 0xC0(sp)                                                  */
    0x02620018u,   /* mult  s3, v0               100 x old compression (2 after mflo)     */
    0x00001012u,   /* mflo  v0                                                            */
    0x1100001Eu,   /* beqz  t0, UNL                                                       */
    0x00629823u,   /* subu  s3, v1, v0           spring force                             */
    0x2502FFFEu,   /* addiu v0, t0, -2                                                    */
    0x1440000Cu,   /* bnez  v0, RAT              not an empty car: Driver 1               */
    0x00C51821u,   /* addu  v1, a2, a1                                                    */
    0x24631F3Fu,   /* addiu v1, v1, 7999                                                  */
    0x2C633E7Fu,   /* sltiu v1, v1, 15999        |x + z| < 8000                           */
    0x00C54823u,   /* subu  t1, a2, a1                                                    */
    0x25291F3Fu,   /* addiu t1, t1, 7999                                                  */
    0x2D293E7Fu,   /* sltiu t1, t1, 15999        |x - z| < 8000 (both <=> |x| + |z| < 8000) */
    0x00691824u,   /* and   v1, v1, t1                                                    */
    0x10600004u,   /* beqz  v1, RAT                                                       */
    0x24091000u,   /* addiu t1, zero, 0x1000                                              */
    0xAFA000A8u,   /* sw    zero, 0xA8(sp)       Driver 2: surfaceNormal = (0, ONE, 0)    */
    0xAFA900ACu,   /* sw    t1, 0xAC(sp)                                                  */
    0xAFA000B0u,   /* sw    zero, 0xB0(sp)                                                */
    0x04C10002u,   /* RAT: bgez a2, R1                                                    */
    0x00C02021u,   /* move  a0, a2                                                        */
    0x24C4003Fu,   /* addiu a0, a2, 0x3F                                                  */
    0x04A10002u,   /* R1: bgez a1, R2                                                     */
    0x00042183u,   /* sra   a0, a0, 6                                                     */
    0x24A5003Fu,   /* addiu a1, a1, 0x3F                                                  */
    0x0C01DD59u,   /* R2: jal ratan2                                                      */
    0x00052983u,   /* sra   a1, a1, 6                                                     */
    0x30420FFFu,   /* andi  v0, v0, 0xFFF                                                 */
    0x00021080u,   /* sll   v0, v0, 2                                                     */
    0x3C040009u,   /* lui   a0, 9                                                         */
    0x00822021u,   /* addu  a0, a0, v0                                                    */
    0x8487EAAAu,   /* lh    a3, -0x1556(a0)                                               */
    0x080079D6u,   /* j     0x8001E758                                                    */
    0x8486EAA8u,   /* lh    a2, -0x1558(a0)                                               */
    0x32E20001u,   /* UNL: andi v0, s7, 1                                                 */
    0x000210C0u,   /* sll   v0, v0, 3                                                     */
    0x03A21023u,   /* subu  v0, sp, v0           rear 0x11C / 0x120, front 0x124 / 0x128  */
    0x8C4F0124u,   /* lw    t7, 0x124(v0)                                                 */
    0x8C460128u,   /* lw    a2, 0x128(v0)                                                 */
    0x000F3823u,   /* negu  a3, t7                                                        */
    0x00000000u }; /* nop (falls into 0x8001E758)                                         */
static int lefthold_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_LEFTHOLD"); v = !(e && *e == '0'); }   /* default on (tested 07.11.) */
    return v;
}
static void code_flat(int on) {
    for (int i = 0; i < 48 && !s_bad; i++)
        set_code(W_FLAT + 4u * (uint32_t)i, on ? k_flat[i] : k_flat_orig[i], on ? k_flat_orig[i] : k_flat[i]);
}
/* C220 part 2: Driver 2 handling.c GlobalTimeStep, 'if (cp->hd.speed == 0) { if (|linearVelocity| < 1000) { linear AND
 * angularVelocity = 0 } else speed = 1 }'. Driver 1's copy (0x8001BD40..0x8001BD94) zeroes only the linear velocity, so a
 * car at rest keeps turning on its leftover angular velocity (Havana: position held by part 1, heading still turning ~2 per
 * frame for 15 s). The rest test + the following angular clamp (+-0x800000, 0x8001BD98..0x8001BE0C, three unrolled copies)
 * are rewritten: the clamp as a 3-step loop (same compares / stores; BD38's 'speed != 0' branch still enters it at
 * 0x8001BD98), the freed words take the angular zero for a car whose wheel[0].locked (+0x79) is 2 (a car Tanner left; see
 * code_flat; the clamp of 0 is a no-op, skipped). Every other car computes / stores exactly what it did; a0 / a1 / v0 / v1
 * are dead after 0x8001BE10. Turned ON only from the post-physics hook (GlobalTimeStep is running natively during the
 * timestep hook), off from anywhere. */
#define W_REST        0x8001BD40u
static const uint32_t k_rest_orig[52] = {
    0x8D220040u, 0x8D240044u, 0x8D230048u, 0x04410002u, 0x00000000u, 0x00021023u, 0x04810002u, 0x00000000u, 0x00042023u,
    0x00441021u, 0x04610002u, 0x00000000u, 0x00031823u, 0x00431021u, 0x284203E8u, 0x10400005u, 0x24020001u, 0xAD200040u,
    0xAD200044u, 0x08006F66u, 0xAD200048u, 0xAD220108u, 0x8CE30028u, 0x00000000u, 0x0223102Au, 0x10400003u, 0x0070102Au,
    0x08006F70u, 0xACF10028u, 0x10400002u, 0x00000000u, 0xACF00028u, 0x8CE3002Cu, 0x00000000u, 0x0223102Au, 0x10400003u,
    0x0070102Au, 0x08006F7Au, 0xACF1002Cu, 0x10400002u, 0x00000000u, 0xACF0002Cu, 0x8CE30030u, 0x00000000u, 0x0223102Au,
    0x10400003u, 0x0070102Au, 0x08006F84u, 0xACF10030u, 0x10400002u, 0x00000000u, 0xACF00030u };
/* C222 (Infrastructure #54, CHI_C222): the same rule for every Driver 2-driven traffic car (C129 phase 3, record state 10).
 * A civ car stopped for an obstacle (SetUpCivCollFlags -> CivAccel thrust 0) with its wheels turned on a slope kept
 * turning on the spot (Driver 1 zeroes only the linear velocity at rest): Havana's start special swung its body ~75 deg
 * into the car Tanner left (overlap 133 after ~500 still frames), then Driver 1's car-car push-out launched the left car
 * 3600. Driver 2's GlobalTimeStep zeroes every car's angular velocity at rest. The words below = #52's rule, rearranged
 * to take a second test: 'rest table[car id] != 0' (32 bytes of guest memory; chi_c222_rest_frame writes 1 for the cars
 * whose traffic record is in state 10 at GlobalTimeStep's entry, else 0; with CHI_C222=0 the table stays 0 = #52's rule
 * exactly). Slow path (speed = 1) falls into the clamp; at rest: linear 0, then the angular zero for a table car or a
 * locked-2 car, else Driver 1's clamp. Same entry (0x8001BD98 = the only outside branch target, from BD38) and dead
 * registers (a0 / a1 / v0 / v1). rest_words(tab): tab = the table's guest address (lui / lbu halves). */
static void rest_words(uint32_t tab, uint32_t* w) {
    static const uint32_t k[52] = {
        0x8D220040u,   /* lw    v0, 0x40(t1)          linear velocity x                        */
        0x8D240044u,   /* lw    a0, 0x44(t1)                                                   */
        0x8D230048u,   /* lw    v1, 0x48(t1)                                                   */
        0x04410002u,   /* bgez  v0, L1                                                         */
        0x91250000u,   /* lbu   a1, 0(t1)             car id                                   */
        0x00021023u,   /* negu  v0, v0                                                         */
        0x04810002u,   /* L1: bgez a0, L2                                                      */
        0x00000000u,   /* nop                                                                  */
        0x00042023u,   /* negu  a0, a0                                                         */
        0x04610002u,   /* L2: bgez v1, L3                                                      */
        0x00441021u,   /* addu  v0, v0, a0                                                     */
        0x00031823u,   /* negu  v1, v1                                                         */
        0x00431021u,   /* L3: addu v0, v0, v1                                                  */
        0x284203E8u,   /* slti  v0, v0, 1000                                                   */
        0x14400017u,   /* bnez  v0, REST                                                       */
        0x3C040000u,   /* lui   a0, hi(rest table)                                             */
        0x24020001u,   /* li    v0, 1                                                          */
        0xAD220108u,   /* sw    v0, 0x108(t1)         speed = 1 (Driver 1), into the clamp     */
        0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
        0x24E40028u,   /* CLAMP (0x8001BD98): addiu a0, a3, 0x28   angular velocity [0]        */
        0x24E50034u,   /* addiu a1, a3, 0x34                                                   */
        0x8C830000u,   /* LOOP: lw v1, 0(a0)                                                   */
        0x24840004u,   /* addiu a0, a0, 4                                                      */
        0x0223102Au,   /* slt   v0, s1, v1            > 0x800000                               */
        0x10400003u,   /* beqz  v0, LO                                                         */
        0x0070102Au,   /* slt   v0, v1, s0            < -0x800000                              */
        0x10000004u,   /* b     NEXT                                                           */
        0xAC91FFFCu,   /* sw    s1, -4(a0)                                                     */
        0x10400002u,   /* LO: beqz v0, NEXT                                                    */
        0x00000000u,   /* nop                                                                  */
        0xAC90FFFCu,   /* sw    s0, -4(a0)                                                     */
        0x1485FFF5u,   /* NEXT: bne a0, a1, LOOP                                               */
        0x00000000u,   /* nop                                                                  */
        0x08006F84u,   /* j     0x8001BE10                                                     */
        0x00000000u,   /* nop                                                                  */
        0x00852021u,   /* REST: addu a0, a0, a1                                                */
        0x90840000u,   /* lbu   a0, lo(rest table)(a0)   C222: a Driver 2-driven car           */
        0x91230079u,   /* lbu   v1, 0x79(t1)          wheel[0].locked (2 = a car Tanner left)  */
        0xAD200040u,   /* sw    zero, 0x40(t1)        at rest: linear velocity 0               */
        0xAD200044u,   /* sw    zero, 0x44(t1)                                                 */
        0x14800004u,   /* bnez  a0, ANG                                                        */
        0xAD200048u,   /* sw    zero, 0x48(t1)                                                 */
        0x2463FFFEu,   /* addiu v1, v1, -2                                                     */
        0x1460FFE7u,   /* bnez  v1, CLAMP             neither: Driver 1                        */
        0x00000000u,   /* nop                                                                  */
        0xAD20004Cu,   /* ANG: sw zero, 0x4C(t1)      Driver 2: angular velocity 0 as well     */
        0xAD200050u,   /* sw    zero, 0x50(t1)                                                 */
        0x08006F84u,   /* j     0x8001BE10                                                     */
        0xAD200054u }; /* sw    zero, 0x54(t1)                                                 */
    memcpy(w, k, sizeof k);
    w[15] |= ((tab + 0x8000u) >> 16) & 0xFFFFu;
    w[39] |= tab & 0xFFFFu;
}
static uint32_t s_rest_tab;        /* C222: guest address of the 32-byte rest table (allocated on first use) */
static int s_c222_live;            /* C222: the table was written for a C129 frame (the words stay on) */
static int c222_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C222"); v = !(e && *e == '0'); }   /* default ON (tested 07.11., #54); =0 off */
    return v;
}
static int s_left_any;             /* C220: a left car existed at this frame's timestep (left_cars_step) */
static void code_rest(int on) {
    if (on && !s_rest_tab) {
        s_rest_tab = psx_mod_alloc_guest_memory(32u, 16u);
        if (!s_rest_tab) { fprintf(stdout, "driver.personal: C222 no guest memory for the rest table\n"); return; }
        for (uint32_t k = 0; k < 32u; k++) wrb(s_rest_tab + k, 0u);
    }
    uint32_t w[52];
    rest_words(s_rest_tab, w);
    for (int i = 0; i < 52 && !s_bad; i++)
        set_code(W_REST + 4u * (uint32_t)i, on ? w[i] : k_rest_orig[i], on ? k_rest_orig[i] : w[i]);
}
/* C222: GlobalTimeStep entry, every frame (driver_chicago.c c129_timestep_entry, after C129 phase 3): active = phase 3 ran
 * this frame (a Driver 2 city). Table byte k = 1 for a car whose traffic record (k - 1) is in state 10 (Driver 2-driven),
 * read from guest RAM at a fixed point of the frame (replay-exact). Host-only binding (M8: the same loop as guest code). */
void chi_c222_rest_frame(int active) {
    int live = active && c222_on();
    if (s_rest_tab && (live || s_c222_live))
        for (uint32_t k = 0; k < 32u; k++)
            wrb(s_rest_tab + k, (uint8_t)(live && k >= 1u && k <= (uint32_t)N_TRAFFIC && rdb(REC_OF(k - 1u)) == (uint8_t)(k - 1u)
                                          && rdb(REC_OF(k - 1u) + 1u) == 10u));
    s_c222_live = live;
}
static void code_lock(int on) {
    uint32_t w[22];
    lock_words(s_blk + (uint32_t)offsetof(Block, empty), w);
    for (int i = 0; i < 22 && !s_bad; i++)
        set_code(W_LOCK + 4u * (uint32_t)i, on ? w[i] : k_lock_orig[i], on ? k_lock_orig[i] : w[i]);
    code_flat(on && lefthold_on());
    s_left_any = on;
    if (!(on && lefthold_on()) && !s_c222_live) code_rest(0);   /* on: only from c204_post_physics (C222: kept on) */
}
static void code_masks(int wide) {
    for (int i = 0; i < 3; i++) {
        uint32_t w = rd(k_mask_sites[i]), base = w & 0xFFFF0000u;
        set_code(k_mask_sites[i], base | (wide ? 0xF0FCu : 0xA0FCu), base | (wide ? 0xA0FCu : 0xF0FCu));
    }
}

/* ---- Driver 1 ground (MapHeight 0x8001F5B0 as patched, read from guest RAM) ------------------------------------ */
static int in_tri(int32_t u, int32_t v, uint32_t p) {           /* FUN_80024370 */
    int32_t x0 = rds(p), z0 = rds(p + 4), x1 = rds(p + 8), z1 = rds(p + 12), x2 = rds(p + 16), z2 = rds(p + 20);
    if ((u - x0) * (z1 - z0) - (v - z0) * (x1 - x0) < 0) return 0;
    if ((u - x1) * (z2 - z1) - (v - z1) * (x2 - x1) < 0) return 0;
    return (u - x2) * (z0 - z2) - (v - z2) * (x0 - x2) >= 0;
}
static int in_rect(int32_t u, int32_t v, uint32_t p) {          /* FUN_80024418 */
    int32_t a = rds(p), b = rds(p + 16), lo = a < b ? a : b, hi = a < b ? b : a;
    if (u < lo || u > hi) return 0;
    a = rds(p + 4); b = rds(p + 20); lo = a < b ? a : b; hi = a < b ? b : a;
    return v >= lo && v <= hi;
}
/* road-map word under (x, z) + MapHeight's local coordinates; 0 = off the map */
static uint32_t d1_cell(int32_t x, int32_t z, int32_t* lx, int32_t* lz) {
    int32_t w = rds(RM_HEADER), h = rds(RM_HEADER + 4u);
    int32_t sx = rds(RM_HEADER + 8u) + x, sz = rds(RM_HEADER + 12u) - (z - 750);
    int32_t col = sx / 1500, row = sz / 1500;
    if (rd(CITY) == 2u || w <= 0 || h <= 0 || (uint32_t)col >= (uint32_t)w || (uint32_t)row >= (uint32_t)h || sx < 0 || sz < 0) return 0;
    *lx = sx % 1500 - 750;
    *lz = sz % 1500 - 750;
    int32_t ca = (col & 0x7F) + ((col & ~0x7F) >> 4), ra = (row & 0x7F) + ((row & ~0x7F) >> 4);
    if (ca >= 120) ca -= 120;
    if (ra >= 120) ra -= 120;
    int32_t q = 0, par = rds(RM_PARITY) & 1;
    if (ca >= 60) { ca -= 60; q = 1; }
    if (ra >= 60) { ra -= 60; if (!par) q += 2; }
    else if (par) q += 2;
    uint32_t table = rd(RM_TABLES + 4u * (uint32_t)q);
    if ((table & 0x1FFFFFFFu) < 0x10000u || (table & 0x1FFFFFFFu) >= 0x200000u) return 0;
    return rd(table + 4u * (uint32_t)ca + 240u * (uint32_t)ra);
}
static uint16_t cell_model_flags(uint32_t cell, int second) {
    uint32_t mdl = rd(MODEL_TABLE + ((cell >> 14) & 0xFFCu));
    return mdl ? (uint16_t)psx_mod_read_half(mdl + (second ? 2u : 0u)) : 0;
}
static int32_t d1_mapheight(int32_t x, int32_t z, int* ok) {
    int32_t lx, lz;
    uint32_t cell = d1_cell(x, z, &lx, &lz);
    *ok = cell != 0;
    if (!cell) return 0;
    int32_t ch = (int16_t)(rd(0x80096858u) ? (cell & 0xFFFFu) : (cell & 0xFFF8u));
    uint32_t type = (cell >> 16) & 0x3FFu, surf = type < 900u ? rd(SURF_PTRS + 4u * type) : 0u;
    if (surf && (surf & 0x1FFFFFFFu) >= 0x10000u && (surf & 0x1FFFFFFFu) < 0x200000u) {
        int32_t u, v;
        if (cell & 0x40000000u) { u = lz; v = lx; } else { u = lx; v = -lz; }
        if ((int32_t)cell < 0) { u = -u; v = -v; }
        int32_t n = rdh(surf + 6u);
        uint32_t p = surf + 8u;
        for (; n > 0; n--, p += 0x34u) {
            int hit = rdh(p + 0x30u) == 4 ? in_rect(u, v, p) : in_tri(u, v, p);
            if (!hit) continue;
            int32_t div = (int32_t)(((uint32_t)(rds(p + 0x24u) - 0x1000) & rd(0x80097880u)) + 0x1000u);
            if (!div) div = 0x1000;
            int32_t hgt = (int32_t)(((int64_t)u * rds(p + 0x20u) + (int64_t)v * rds(p + 0x28u)) / div) - rds(p + 0x2Cu) - ch;
            if (cell_model_flags(cell, 1) & 0x4000u)
                hgt += (int32_t)((uint32_t)psx_mod_read_half(RCOSSIN + (((uint32_t)(u + v) * 8u) & 0x3FF8u)) << 16) >> 25;
            return hgt;
        }
    }
    if (rd(CITY) == 1u && x > -0x543A8 && x < -0x50334 && z < 0x412F8 && z > 0x3D284) return -1500;
    return -ch;
}

/* ---- env ------------------------------------------------------------------------------------------------------ */
/* C861 (#370) NO DROWNING (driver_chicago.c / chicago/c861/c861_nodrown.c): with the cheat on Tanner walks on water = the ground on
 * a drowning water spot is at least the water's surface (SEA_LEVEL for deep water, Driver 2's plane for shallow), and deep_water is 0 */
int chi_c861_now(void);
int chi_c861_water(int32_t x, int32_t y, int32_t z, int32_t* h);
static int32_t env_ground_c204(int32_t x, int32_t y, int32_t z) {
    int32_t h;
    if (chi_c204_d2_height(x, y, z, &h)) return h;
    if (chi_c889_tanner_ground(x, y, z, &h)) return h;   /* C889 (#372): the tunnel road under our water (CHI_C889=1) */
    int ok;
    h = d1_mapheight(x, z, &ok);
    return ok ? h : (int32_t)0x80000000;
}
static int32_t env_ground(void* u, int32_t x, int32_t y, int32_t z) {
    (void)u;
    int32_t g = env_ground_c204(x, y, z), w;
    if (chi_c861_water(x, y, z, &w) && (g == (int32_t)0x80000000 || g < w)) return w;   /* C861 (#370) */
    return g;
}
static int env_blocked(void* u, int32_t x, int32_t y, int32_t z) {
    (void)u; (void)y;
    int32_t a, b;
    return d1_cell(x, z, &a, &b) == 0;                /* off the road map = no surface (Driver 2: sdGetCell NULL) */
}
static int sea_at(int32_t x, int32_t z) {
    int32_t a, b;
    uint32_t cell = d1_cell(x, z, &a, &b);
    return cell && (cell_model_flags(cell, 0) & 0x80u);
}
/* C770 (Infrastructure #308 03.12., user: 'Tanner walking on water must end the game: You have drowned.'; CHI_C770=1, runtime,
 * default OFF): in the Driver 2 cities the deep-water test is Driver 2's (driver_chicago.c chi_c770_d2_deep = mission.c surface
 * index -26 / -23), Driver 1's sea flag only in Driver 1's cities (C236 clears that flag in the Driver 2 cities: Tanner never
 * drowned there, C770). The message + the end: c770_frame below. */
static int c770_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C770"); v = e && *e == '1'; } return v; }
int chi_c770_d2_deep(int32_t x, int32_t y, int32_t z);    /* driver_chicago.c: -1 = not a Driver 2 city */
static int c770_deep(int32_t x, int32_t y, int32_t z) {
    if (c770_on()) { int d = chi_c770_d2_deep(x, y, z); if (d >= 0) return d; }
    return sea_at(x, z);
}
static int env_deep(void* u, int32_t x, int32_t y, int32_t z) { (void)u; return !chi_c861_now() && c770_deep(x, y, z); }   /* C861 (#370) */
static int env_silent(void* u, int32_t x, int32_t y, int32_t z) { (void)u; return c770_deep(x, y, z); }
/* C770 the end after drowning (tanner.c: dying = 1 at tannerDeathTimer 64, +1 per frame, C204_EV_GAME_OVER while > 40).
 * Driver 2 (mission.c HandleGameOver): SetPlayerMessage(msgDrowned, priority 2, 2 seconds = 60 frames) from the drowning frame,
 * dying > 40 -> TannerStuckInCar(0, 0) is 1 for a pedestrian -> SetMissionOver(PAUSEMODE_GAMEOVER) = gameover_delay 60, then
 * the game-over pause. Here, outside a Driver 2 story mission (Take a Ride / free roam, all 8 cities):
 *  - the text 'You have drowned.' (user wording 03.12.; Driver 2's msgDrowned reads 'You drowned.') through Driver 1's own
 *    mission-message path: mission block 0x800C6F04 +0x124 = text pointer, +0x114 = frames (non-zero = shown), drawn by
 *    FUN_8006B4AC = FUN_8005C8F4(text, 84) in Driver 1's font, centred, yellow (0xFF, 0xFF, 0x40) = Driver 1's mission look;
 *    written every frame while dying 2..61 (60 frames; frames word = 2 because the mission engine FUN_8006A934 decrements
 *    +0x114 between this write and the HUD, and the HUD clears the pointer once it reads 0), cleared after (only if the
 *    pointer is still ours);
 *  - the end at dying 101 (40 + Driver 2's gameover_delay 60): exit code 0x8009709C = 1 = Driver 1's end after a drowning
 *    (the Game Over menu: Play Again / Quit).
 * In a Driver 2 story mission the old path stays: exit at dying 41 -> u2_plugin.c wrecked_by_engine -> the core's msgDrowned
 * (the mission's own Driver 2 text) + mission failed. dying lives in the C204 block (guest memory): rewind / replay consistent.
 * The text is 18 bytes of guest memory (allocated at the first drowning). PS1 (M8): the string in the exe's data, two word
 * writes from the on-foot code. */
int chi_u2_running(void);                                  /* u2_c613.c: a Driver 2 story mission runs */
#define C770_MB_MSGT   0x800C7018u      /* Driver 1 mission block 0x800C6F04 + 0x114: message frames */
#define C770_MB_MSG    0x800C7028u      /* + 0x124: message text pointer */
#define C770_MSG_LAST  61               /* dying 2..61 = Driver 2's 2 seconds */
#define C770_END       100              /* exit once dying > 40 + 60 */
static uint32_t s_c770_txt;
static void c770_frame(const Block* b, uint32_t ev, uint32_t fc) {
    if (!c770_on() || chi_u2_running()) { if (ev & C204_EV_GAME_OVER) wr(EXIT_CODE, 1u); return; }
    int dy = b->t.dying;
    if (dy >= 2 && dy <= C770_MSG_LAST) {
        if (!s_c770_txt) {
            static const char k_txt[] = "You have drowned.";
            s_c770_txt = psx_mod_alloc_guest_memory(32u, 16u);
            if (s_c770_txt) for (uint32_t k = 0; k < sizeof k_txt; k++) wrb(s_c770_txt + k, (uint8_t)k_txt[k]);
        }
        if (s_c770_txt) { wr(C770_MB_MSG, s_c770_txt); wr(C770_MB_MSGT, 2u); }   /* 2: FUN_8006A934 counts it down before the HUD reads it */
    } else if (s_c770_txt && rd(C770_MB_MSG) == s_c770_txt) {
        wr(C770_MB_MSGT, 0u); wr(C770_MB_MSG, 0u);
    }
    if (logging() && (ev & C204_EV_DYING)) fprintf(stdout, "driver.personal: C770 f%u Tanner drowned at %d %d %d\n", (unsigned)fc, (int)b->t.x, (int)b->t.y, (int)b->t.z);
    if ((ev & C204_EV_GAME_OVER) && dy > C770_END) {
        if (logging() && !rd(EXIT_CODE)) fprintf(stdout, "driver.personal: C770 f%u game over after drowning\n", (unsigned)fc);
        wr(EXIT_CODE, 1u);
    }
}

/* ---- (d) Driver 2's TannerCollision on Driver 1's scenery and cars (Infrastructure #30) ------------------------
 * Driver 1's cell objects around (x, z) exactly as Driver 1's CheckScenaryCollisions 0x8004AD94 lists them (2 x 2 cells
 * of 3000 at (x + 0x80097398 - 1500) / 3000, region quadrants 0x8009E734, cell heads 0x800970E0, list 0x800970D4, objects
 * 0x80097108 (16 bytes: x, y, z, +0xD yang, +0xE model) + the event objects 0x800A7ABC (count 0x800971D0)), the same model
 * filters (collision block +0x20, vertex / poly counts < 300, smashed mark, NOCOLLIDE) and box decoding (type 0: offset
 * turned by the yang matrix 0x800A6E8C; type 1: GTE-turned 3D offset, square), then Driver 2's per-box Tanner rules
 * (tanner_coll.c). CHI_C204_COLL=0: off (1a behaviour: walks through walls). Host-only (M8: the same loop in guest code). */
#include "tanner_coll.c"
#define CELL_XOFS     0x80097398u
#define CELL_ZOFS     0x80097368u
#define CELL_N        0x8009733Cu
#define CELL_HEADS    0x800970E0u
#define CELL_W        0x80096A24u
#define CELL_REGIONS  0x8009E734u
#define CELL_LIST     0x800970D4u
#define CELL_OBJS     0x80097108u
#define EVENT_OBJS    0x800A7ABCu
#define EVENT_N       0x800971D0u
#define YANG_MATRIX   0x800A6E8Cu
#define SMASHED_X     ((int32_t)0xFD46FEC0)
/* C210 (Infrastructure #29 06.11., user Q93 = B): in the Driver 1 maps Tanner is drawn and collides x 1.11 (Driver 1's world is
 * ~1.465 x Driver 2's, ours 1.32), package CHI_C210=1 (assets/c210.bin, driver_chicago.c chi_c210_tanner_permille: 1000 in the
 * Driver 2 maps / without it); speeds and the camera unchanged */
extern int chi_c210_tanner_permille(void);
/* C210 audit (Infrastructure #33): the car's own box half width / length (driver_chicago.c; 0 = no C210: keep 186 / 520) */
extern int chi_c210_car_box(int car, int32_t* half_w, int32_t* half_l);
#define C210K(v)      ((v) * chi_c210_tanner_permille() / 1000)
#define TANNER_HALF   119              /* Driver 2 Tanner collider 90 x 90 (half), x 1.32 */
#define TANNER_CAR_HALF 79             /* TannerCarCollisionCheck 60 x 60, x 1.32 */
#define TANNER_EXTRA  132              /* CheckScenaryCollisions extraDist for Tanner 100, x 1.32 */
#define CAR_DY        660              /* |car y - Tanner| < 500, x 1.32 */

typedef struct SBox { int32_t x, y, z, theta, xs, zs, h; } SBox;
typedef int (*BoxFn)(const SBox* b, void* u);

static int c272_box(int idx, int32_t* hw, int32_t* hl);   /* C272 (below, with fill_car) */
extern int chi_c640_giant_box(int idx, int32_t* hw, int32_t* hl);   /* #207 C640 (c627_cheats.c): the GIANT car's unscaled box */
static int coll_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_COLL"); v = !(e && *e == '0'); }
    return v;
}
static uint32_t s_box_mflags;                     /* C384: the current object's model flags2 (obj_boxes) */
extern int chi_c590_sit_on(void);                 /* C590 (#195, chicago/c590/c590_dormant.c): Tanner sits (CHI_C590_SIT) */
static int s_dbg_rej[8];                          /* test aid: objects rejected per reason (CHI_C204_LOG) */
static int guest_ptr_ok(uint32_t a) { a &= 0x1FFFFFFFu; return a >= 0x10000u && a < 0x200000u; }
/* cell objects may live in expansion region 1 (S4: 0x9F002000, the runtime's extra memory) */
static int guest_obj_ptr_ok(uint32_t a) { uint32_t p = a & 0x1FFFFFFFu; return guest_ptr_ok(a) || (p >= 0x1F000000u && p < 0x1F800000u); }

/* one object: Driver 1's model filters, sphere test (radius + extra), then each collision box -> fn (stop on != 0) */
static int obj_boxes(uint32_t obj, int32_t px, int32_t pz, int32_t extra, BoxFn fn, void* u) {
    int32_t ox = rds(obj), oy = rds(obj + 4u), oz = rds(obj + 8u);
    uint32_t yang = rdb(obj + 0xDu), mdl = rd(MODEL_TABLE + 4u * (uint32_t)psx_mod_read_half(obj + 0xEu));
    if (!guest_ptr_ok(mdl) || ox == SMASHED_X) { s_dbg_rej[0]++; return 0; }
    uint32_t coll = rd(mdl + 0x20u);
    if (!coll || !guest_ptr_ok(coll)) { s_dbg_rej[1]++; return 0; }
    if ((uint16_t)(psx_mod_read_half(mdl + 0xCu) - 3u) >= 300u || psx_mod_read_half(mdl + 0xAu) >= 300u ||
        psx_mod_read_half(mdl + 0xEu) >= 300u) { s_dbg_rej[2]++; return 0; }
    if (psx_mod_read_half(mdl) & 0x10u) { s_dbg_rej[3]++; return 0; }                 /* NOCOLLIDE */
    int64_t r = (int64_t)rdh(mdl + 8u) + extra, dx = ox - px, dz = oz - pz;
    if (dx * dx + dz * dz >= r * r) { s_dbg_rej[4]++; return 0; }
    s_box_mflags = psx_mod_read_half(mdl + 2u);                                    /* C384: flags2 (chair / smashable) */
    int32_t n = rds(coll);
    if (n <= 0 || n > 64) { s_dbg_rej[5]++; return 0; }
    uint32_t m = YANG_MATRIX + ((0u - yang) & 0x3Fu) * 0x20u;
    for (int32_t i = 0; i < n; i++) {
        uint32_t b = coll + 4u + 20u * (uint32_t)i;
        int16_t type = rdh(b), bxp = rdh(b + 2u), byp = rdh(b + 4u), bzp = rdh(b + 6u), byang = rdh(b + 10u);
        int16_t s7 = rdh(b + 14u), s8 = rdh(b + 16u), s9 = rdh(b + 18u);
        SBox s;
        if (type == 0) {
            s.x = ox + (int32_t)(((int32_t)bxp * rdh(m) + (int32_t)bzp * rdh(m + 0xCu)) / 4096);
            s.z = oz + (int32_t)(((int32_t)bxp * rdh(m + 4u) + (int32_t)bzp * rdh(m + 0x10u)) / 4096);
            s.y = oy + byp;
            s.xs = s9 / 2; s.zs = s7 / 2;
            s.theta = (int32_t)(((yang + (uint32_t)byang) & 0x3Fu) << 6);
        } else if (type == 1) {
            int32_t v[3] = { bxp, byp, bzp }, o[3];
            for (int k = 0; k < 3; k++) o[k] = (rdh(m + 6u * k) * v[0] + rdh(m + 6u * k + 2u) * v[1] + rdh(m + 6u * k + 4u) * v[2]) >> 12;
            s.x = ox + o[0]; s.y = oy + o[1]; s.z = oz + o[2];
            s.xs = s7 / 2; s.zs = s7 / 2;
            s.theta = (int32_t)((yang & 0x3Fu) << 6);
        } else continue;
        s.h = s8;
        if (fn(&s, u)) return 1;
    }
    return 0;
}
/* every scenery box near (x, z), Driver 1's cell walk; returns 1 when fn stopped it */
static int scenery_boxes(int32_t x, int32_t z, int32_t extra, BoxFn fn, void* u) {
    int32_t N = rds(CELL_N), W = rds(CELL_W);
    uint32_t heads = rd(CELL_HEADS), list = rd(CELL_LIST), objs = rd(CELL_OBJS);
    if (N <= 0 || !guest_ptr_ok(heads) || !guest_ptr_ok(list) || !guest_obj_ptr_ok(objs)) { s_dbg_rej[6] = (int)heads; s_dbg_rej[7] = N; return 0; }
    int32_t cx0 = (x + rds(CELL_XOFS) - 1500) / 3000, cz0 = (z + rds(CELL_ZOFS) - 1500) / 3000;
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++) {
            int32_t cx = cx0 + i, cz = cz0 + j, rx = cx / N, rz = cz / N;
            int32_t q = (rx & 1) + (rz & 1) * 2;
            uint32_t idx = (uint32_t)(q * N * N + (cx - rx * N) + (cz - rz * N) * N);
            uint32_t e = psx_mod_read_half(heads + 2u * idx);
            if (rds(CELL_REGIONS + 4u * (uint32_t)q) != rx + rz * (W / N) || e == 0xFFFFu) continue;
            for (int guard = 0; e != 0xFFFFu && guard < 0x128; guard++) {
                uint32_t le = list + 4u * e;
                if (obj_boxes(objs + 16u * psx_mod_read_half(le), x, z, extra, fn, u)) return 1;
                e = psx_mod_read_half(le + 2u);
            }
        }
    int32_t ne = rds(EVENT_N);
    for (int32_t k = 0; k < ne && k < 64; k++)
        if (obj_boxes(EVENT_OBJS + 16u * (uint32_t)k, x, z, extra, fn, u)) return 1;
    return 0;
}

/* C237 (Infrastructure #60 07.11., additive): Driver 2's CellAtPositionEmpty for the cop map (objcoll.c CellEmpty: a
 * point inside a collision box grown by the radius, |y + box y| < ysize / 2) over Driver 1's loaded scenery; 1 = blocked.
 * y = height (up, as Tanner's). Used by driver_chicago.c's chicago/c237/c237_pathfind.c. */
typedef struct C237Q { int32_t x, y, z, r; } C237Q;
static int c237_box_fn(const SBox* b, void* u) {
    const C237Q* q = (const C237Q*)u;
    if (labs((long)q->y + b->y) > (b->h >> 1)) return 0;
    double th = b->theta * 6.283185307179586 / 4096.0, cs = cos(th), sn = sin(th);
    double xd = (double)(b->x - q->x), zd = (double)(b->z - q->z);
    /* SBox: xs = packet zsize / 2, zs = packet xsize / 2 (Tanner's bcollided2d order, length[0] = zsize). CellEmpty pairs
     * the x term with xsize and the z term with zsize, each + 10 (Infrastructure #63 08.11., found by #67: x / z were swapped
     * here, long thin walls turned 90 degrees for the cops) */
    return fabs(xd * cs - zd * sn) < (double)(b->zs + 5 + q->r) && fabs(zd * cs + xd * sn) < (double)(b->xs + 5 + q->r);
}
int chi_c237_cell_blocked(int32_t x, int32_t y, int32_t z, int32_t r) {
    C237Q q = { x, y, z, r };
    return scenery_boxes(x, z, r, c237_box_fn, &q);
}

/* C912 (#416, chicago/c912/c912_wall.c): 1 = a solid wall Driver 1 stops a car with (CarBuildingCollision's height test |car y + box y|
 * <= height / 2, not smashable, longer than 200) lies between the car's centre and the point (box + 32 all round) */
typedef struct C912Q { double cx, cz, px, pz; int32_t y; } C912Q;
static int c912_box_fn(const SBox* b, void* u) {
    const C912Q* q = (const C912Q*)u;
    if ((s_box_mflags & 0x800u) || labs((long)q->y + b->y) > (b->h >> 1) || (b->xs < 200 && b->zs < 200)) return 0;
    double th = b->theta * 6.283185307179586 / 4096.0, cs = cos(th), sn = sin(th), t0 = 0.0, t1 = 1.0;
    double a[2] = { (q->cx - b->x) * sn + (q->cz - b->z) * cs, (q->cx - b->x) * cs - (q->cz - b->z) * sn };   /* the centre, box frame */
    double d[2] = { (q->px - q->cx) * sn + (q->pz - q->cz) * cs, (q->px - q->cx) * cs - (q->pz - q->cz) * sn };
    double l[2] = { b->xs + 32.0, b->zs + 32.0 };
    for (int k = 0; k < 2; k++) {
        if (fabs(d[k]) < 1e-6) { if (fabs(a[k]) > l[k]) return 0; continue; }
        double u0 = (-l[k] - a[k]) / d[k], u1 = (l[k] - a[k]) / d[k];
        if (u0 > u1) { double t = u0; u0 = u1; u1 = t; }
        if (u0 > t0) t0 = u0;
        if (u1 < t1) t1 = u1;
        if (t0 > t1) return 0;
    }
    return 1;
}
int chi_c912_wall(int32_t cx, int32_t cy, int32_t cz, int32_t px, int32_t pz) {
    C912Q q = { cx, cz, px, pz, cy };
    return scenery_boxes(cx, cz, 700, c912_box_fn, &q);
}

typedef struct CollCtx { int32_t x, y, z, dir; int hits; } CollCtx;
static int s_dbg_boxes, s_dbg_hits;               /* test aid (CHI_C204_LOG): boxes tested / pushes, last frame */
static int push_fn(const SBox* b, void* u) {
    CollCtx* c = (CollCtx*)u;
    s_dbg_boxes++;
    int32_t xs = b->xs, zs = b->zs;
    if ((s_box_mflags & 0x200u) && chi_c590_sit_on()) {          /* C590 (#195): REDRIVER2 objcoll.c '[A] purposely make chair box smaller
                                                                   * for Tanner' (half sizes - 20): Driver 2's seats (FindTannerASeat
                                                                   * < ~156) are reachable; MODEL_FLAG_CHAIR = 0x200 */
        xs = xs > 26 ? xs - 26 : 1; zs = zs > 26 ? zs - 26 : 1;   /* 20 Driver 2 units x 1.32 */
    }
    c->hits += c204_push_building(&c->x, &c->z, c->y, c->dir, C210K(TANNER_HALF), b->x, b->y, b->z, b->theta, xs, zs, b->h, s_rcs);
    return 0;
}
static int quick_fn(const SBox* b, void* u) {
    CollCtx* c = (CollCtx*)u;
    return c204_quick_building(c->x, c->y, c->z, c->dir, 13, 13, 132, b->x, b->y, b->z, b->theta, b->xs, b->zs, b->h, s_rcs);
}
/* the cars Driver 2's TannerCarCollisionCheck walks (controlType != NONE): AI cars with a record + the parked car (+ car 0
 * while it is still the car being left); Driver 2 order: highest slot first */
static int s_coll_parked, s_coll_car0;
/* C347 (Infrastructure #113 11.11., user probe 48 'wall left of the car -> he exits to the right; walls on both sides -> he
 * can't leave the car'; CHI_C347, runtime getenv, default ON since #113's window, =0 off): Driver 2 pedest.c ActivatePlayerPedestrian = c204_begin_exit
 * (door side first: car - (colBox.vx + 90) x (cos d, -sin d); QuickBuildingCollisionCheck(10, 10, 10) or TannerCarCollision-
 * Check(quick) -> the other side; both -> no exit, already ported by #30). Gaps to Driver 2 closed here: (1) every car with a
 * controlType counts, also the player's own empty car (car 24) when he leaves a TAKEN car (s_coll_parked was 0 at the exit);
 * (2) each car's own box (Driver 2 car_cosmetics colBox) when no C210 box table is loaded (before: 186 x 520 for every model). */
static int c347_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C347"); v = !(e && *e == '0'); }   /* default ON since #113's window */
    return v;
}
static int c347_model_box(uint32_t m, int32_t* hw, int32_t* hl);
static int coll_car_live(int i) {
    if (i == 0) return s_coll_car0;
    if (i == PARK_CAR) return s_coll_parked && rdb(REC_OF(PARK_REC) + 1u) == 1;
    if (i >= 25) return 0;
    for (int r = 0; r < N_TRAFFIC; r++)
        if (rdb(REC_OF(r) + 1u) && rdb(REC_OF(r)) + 1 == i) return 1;
    return 0;
}
static int cars_check(int32_t tx, int32_t ty, int32_t tz, int32_t dir, int32_t* px, int32_t* pz, int quick) {
    for (int i = PARK_CAR; i >= 0; i--) {
        if (!coll_car_live(i)) continue;
        uint32_t a = CAR_OF(i);
        int32_t cy = rds(a + 0x1Cu);
        if ((cy - ty < 0 ? ty - cy : cy - ty) >= CAR_DY) continue;
        int32_t hw = CAR_HALF_W, hl = CAR_HALF_L;
        if (!chi_c210_car_box(i, &hw, &hl) && quick && c347_on() && i > 0)   /* C347: Driver 2's per-model colBox (no C210) */
            c347_model_box(rdb(a + 2u) & 7u, &hw, &hl);
        c272_box(i, &hw, &hl);                            /* C272: MINIS - the same scaled box as the enter range */
        if (!c204_push_car(tx, tz, dir, C210K(TANNER_CAR_HALF), px, pz, rds(a + 0x18u), rds(a + 0x20u), rds(a + 0xF8u) & 4095,
                           hl, hw, quick, s_rcs)) continue;
        if (quick) return 1;
        if (((rds(a + 0x104u) * 100 / SCALE) + 2048) >> 12 > 50) return 1;   /* a fast car: Driver 2 stops checking */
    }
    return 0;
}
static void env_collide(void* u, int32_t* x, int32_t* y, int32_t* z, int16_t dir) {
    (void)u;
    if (!coll_on()) return;
    CollCtx c = { *x, *y, *z, (dir - 2048) & 4095, 0 };      /* the collider's heading = dir.vy - 2048 */
    s_dbg_boxes = 0;
    memset(s_dbg_rej, 0, sizeof s_dbg_rej);
    scenery_boxes(c.x, c.z, TANNER_EXTRA, push_fn, &c);
    cars_check(*x, *y, *z, dir, &c.x, &c.z, 0);               /* tested at the ped's position, pushes the collider */
    s_dbg_hits = c.hits + (c.x != *x || c.z != *z ? 100 : 0);
    *x = c.x; *z = c.z;
}
/* C384 (Infrastructure #113 12.11., user probe 48 'at mission 3's end, going up the train station stairs the camera glitches
 * weirdly; also at other stations, even in free ride'; CHI_C384, runtime getenv, default ON since #113's window, =0 off): the on-foot follow camera in the
 * Driver 2 cities runs Driver 2's own camera collider instead of Driver 1's.
 * Driver 2 camera.c PlaceCameraFollowCar (cameraCarId < 0 = Tanner) + objcoll.c CheckScenaryCollisions (CAMERACOLLIDER):
 * gCameraDistance = maxCameraDist (850); a 5 wide collider from Tanner along the camera direction, centred at half that
 * distance, y = the camera height; every scenery box of a model that is no chair / smashable with a half size > 100, grown by
 * 100, |y + box y| <= ysize / 2, SAT bcollided2d with Driver 2's overlap: up to 2 pulls per box, gCameraDistance -= overlap
 * (min lbody / 2 = 180), the collider moves back by half the pull; then lp->cameraDist += 10, capped at gCameraDistance.
 * Driver 1's FUN_8003CFE8 has the same placement but its own collider pass (CheckScenaryCollisions(0x19) at 0x8003D3C0):
 * boxes grown by an UNSCALED 100 (Driver 2 cities are x 1.32: Driver 2's 100 = 132), min 260, 5 pulls, boxes merged pairwise,
 * growth reverted into walls. Measured on Chicago's El stairs (runner c384_stairs vs REDRIVER2 tools/r2foot.py, same pads):
 * Driver 2 keeps the camera tucked in at its minimum the whole climb (the stair side walls are within 100 of Tanner); ours never
 * touched them (Tanner 133 from the wall, grown wall 118) and stayed 1122 behind outside the stairway, then pumped 260 <-> 600
 * at the top. Fix: while on foot in a Driver 2 city the jal at 0x8003D3C0 is a nop and this pass (x 1.32: grow 132, min 238,
 * width 7, step 13, sphere extra 766) sets the distance word 0x80096A60 before the camera is placed; Driver 1's code places the
 * camera from it as before. Guest words only (replay / rewind safe). PS1 (M8): the same loop in guest code (integer-only). */
#define W_CAMCOLL       0x8003D3C0u
#define W_CAMCOLL_ORIG  0x0C012B65u    /* jal 0x8004AD94 CheckScenaryCollisions (a0 = 0x19) */
#define C384_GROW       132            /* Driver 2 100 */
#define C384_MIND       238            /* lbody 360 / 2 */
#define C384_HALFW      7              /* 5 */
#define C384_STEP       13             /* camExpandSpeed 10 */
#define C384_EXTRA      766            /* extraDist 580 */
#define CAM_HEADPOS     0x80096A78u    /* look-around word (Driver 2 lp->headPos) */
extern int chi_c204_d2_city(void);
static int c384_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C384"); v = !(e && *e == '0'); }   /* default ON since #113's window */
    return v;
}
typedef struct C384Q { int32_t x, z, y, dir, dist; int pulls, seen, ytest, size; } C384Q;
/* C384 ease (#113 13.11., Strategy 'no stair or turn worse than before'; CHI_C384_EASE, runtime getenv, default ON since
 * #113's window 13.11., =0 off). BEYOND Driver 2 (user rule 'pleasant to walk up'): Driver 2's collider pulls the camera in at once when a box
 * enters the collider at Tanner's end (he walks past the stair head on an El platform) or the collider sweeps over a wall while
 * the camera turns (REDRIVER2 at the M3 station's east stair: 810 -> 180 in one frame; ours 1122 -> 524 = jump 611, Driver 1's
 * own camera before C384: 320). Two more passes of the same collider: (a) from where Tanner will be C384_LOOK frames ahead (his
 * speed along his heading; the path stops where a wall would be within the collider's reach in front, C384_FRONT, so walking at a
 * wall does not pull it in), (b) from Tanner along his heading (where the camera yaw is turning to); the camera eases toward the
 * shorter of them by a quarter of the gap per frame (at least C384_EASE). Driver 2's own result stays the hard limit (a box it did
 * not see coming still pulls in at once). Guest words only (Tanner block, distance word): replay safe. PS1 (M8): two more passes
 * of the same guest loop. */
#define C384_LOOK       16
#define C384_EASE       64
#define C384_FRONT      139            /* grow 132 + half width 7: the collider's reach in front of its base */
static int c384_path_fn(const SBox* b, void* u) {          /* C384 ease: would Tanner's centre enter this box (no growth) */
    CollCtx* c = (CollCtx*)u;
    return c204_quick_building(c->x, c->y, c->z, c->dir, 13, 13, 0, b->x, b->y, b->z, b->theta, b->xs, b->zs, b->h, s_rcs);
}
static int c384_ease_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C384_EASE"); v = !(e && *e == '0'); }   /* default ON since #113's window */
    return v;
}
static int c384_box(const SBox* b, void* u) {
    C384Q* q = (C384Q*)u;
    q->seen++;
    if (s_box_mflags & 0xA00u) return 0;                          /* MODEL_FLAG_CHAIR | MODEL_FLAG_SMASHABLE */
    if (!(b->xs > 132 || b->zs > 132)) { q->size++; return 0; }   /* bbox.xsize > 100 || zsize > 100 (half sizes) */
    if (labs((long)q->y + b->y) > (b->h >> 1)) { q->ytest++; return 0; }   /* CarBuildingCollision: boxDiffY > height / 2 */
    int32_t prev = q->dist;
    for (int tests = 2; tests > 0 && q->dist > C384_MIND; tests--) {
        C204Box2 bx[2];
        c204_s32 ov = -1;
        bx[0].x = q->x; bx[0].z = q->z; bx[0].theta = q->dir & 4095; bx[0].len[0] = q->dist / 2; bx[0].len[1] = C384_HALFW;
        bx[0].tanner = 1;
        bx[1].x = b->x; bx[1].z = b->z; bx[1].theta = b->theta & 4095; bx[1].len[0] = b->xs + C384_GROW; bx[1].len[1] = b->zs + C384_GROW;
        bx[1].tanner = 0;
        if (!c204_bcollided2d(bx, s_rcs, &ov)) break;
        q->dist -= ov;
        if (q->dist < C384_MIND) q->dist = C384_MIND;
        int32_t diff = prev - q->dist;
        prev = q->dist;
        q->x -= ((diff * s_rcs[(q->dir & 4095) * 2]) / 2 + 2048) >> 12;
        q->z -= ((diff * s_rcs[(q->dir & 4095) * 2 + 1]) / 2 + 2048) >> 12;
        q->pulls++;
    }
    return 0;
}
/* every game frame (post-physics): the code word + whether the camera entry hook runs this frame's pass */
/* one Driver 2 collider pass from (bx, bz) along dir: the camera distance it allows (C384 ease) */
static int32_t c384_pass(int32_t bx, int32_t bz, int32_t y, int32_t dir, int32_t maxd, int32_t extra) {
    C384Q a;
    a.dir = dir; a.dist = maxd; a.y = y; a.pulls = a.seen = a.ytest = a.size = 0;
    a.x = bx + ((maxd * s_rcs[dir * 2] + 2048) >> 13);
    a.z = bz + ((maxd * s_rcs[dir * 2 + 1] + 2048) >> 13);
    scenery_boxes(a.x, a.z, extra, c384_box, &a);
    return a.dist;
}
static int s_c384_live;
static int c384_frame(int foot) {
    int want = foot && c384_on() && coll_on() && chi_c204_d2_city() >= 0 && rdb(CAM_MODE) == 0;
    static int bad;
    uint32_t w = rd(W_CAMCOLL), need = want && !bad ? 0u : W_CAMCOLL_ORIG;
    if (w != need) {
        if (w != 0u && w != W_CAMCOLL_ORIG) {                      /* not the code we know: C384 stays off */
            if (!bad) fprintf(stdout, "driver.personal: C384 code word %08x is %08x, C384 off\n", (unsigned)W_CAMCOLL, (unsigned)w);
            bad = 1;
            s_c384_live = 0;
            return 0;
        }
        psx_mod_write_code_word(W_CAMCOLL, need);
    }
    s_c384_live = want && !bad;
    return s_c384_live;
}
/* entry of Driver 1's follow camera FUN_8003CFE8 (after Tanner's body = car 0 was written): Driver 2's collider pass with
 * exactly the inputs Driver 1 places the camera from (base = car 0, direction = the camera angle - the look-around, as
 * uVar12 there; y = the camera height without the ground lift) -> the distance word */
static void c384_cam_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (!s_c384_live || rd(W_CAMCOLL) != 0u) return;
    int32_t maxd = rds(CAM_MAXD);
    if (maxd <= 0 || maxd > 4000) maxd = CAM_FOOT_D;
    int32_t dir = (int32_t)((rd(CAM_YAW) - (uint32_t)(int16_t)(rd(CAM_HEADPOS) >> 16)) & 4095u);
    C384Q q;
    q.dir = dir; q.dist = maxd; q.pulls = q.seen = q.ytest = q.size = 0;
    Block bk;
    blk_load(&bk);                                                 /* Driver 2 basePos = lp->pos = Tanner (car 0 can be pushed */
    if (bk.magic != C204_MAGIC) return;                            /* by Driver 1's car physics between his frames) */
    /* guest state only (a Quick Replay / restart starts before post-physics refreshed s_c384_live): on foot right now? */
    if (!(bk.flags & F_FOOT) || bk.t.state == C204_ST_GETIN || bk.t.state == C204_ST_GETOUT || rdb(CAM_MODE) != 0 ||
        rd(W_JOIN) != W_JOIN_FOOT) return;
    q.x = bk.t.x + ((maxd * s_rcs[dir * 2] + 2048) >> 13);         /* jcam at half the distance */
    q.z = bk.t.z + ((maxd * s_rcs[dir * 2 + 1] + 2048) >> 13);
    q.y = bk.t.y - rds(CAM_HEIGHT);                                /* camera height (y up) = Tanner + 290 */
    if (logging() && (rd(FRAME_CTR) & 7u) == 0u && (rds(CAR0 + 0x18u) != bk.t.x || rds(CAR0 + 0x20u) != bk.t.z))
        fprintf(stdout, "driver.personal: C384 f%u camera base car 0 %d %d -> Tanner %d %d\n", (unsigned)rd(FRAME_CTR),
                (int)rds(CAR0 + 0x18u), (int)rds(CAR0 + 0x20u), (int)bk.t.x, (int)bk.t.z);
    wr(CAR0 + 0x18u, (uint32_t)bk.t.x); wr(CAR0 + 0x20u, (uint32_t)bk.t.z);   /* the camera's base = Tanner (Driver 2) */
    scenery_boxes(q.x, q.z, C384_EXTRA, c384_box, &q);
    if (logging() && (rd(FRAME_CTR) & 7u) == 0u)
        fprintf(stdout, "driver.personal: C384 f%u jcam %d %d y %d dir %d: boxes %d (size %d, y %d) pulls %d -> %d\n", (unsigned)rd(FRAME_CTR),
                (int)q.x, (int)q.z, (int)q.y, (int)dir, q.seen, q.size, q.ytest, q.pulls, (int)q.dist);
    int32_t was = rds(CAM_CURD), cur = was + C384_STEP;
    if (cur > q.dist) cur = q.dist;
    if (c384_ease_on()) {                                          /* C384 ease (beyond Driver 2, see C384_LOOK) */
        int32_t soft = maxd, why = 0;
        if (bk.t.speed) {                                          /* (a) from where Tanner will be: speed x (sin, cos)(dir - 2048) */
            int32_t hd = (bk.t.dir - 2048) & 4095;
            int32_t vx = (bk.t.speed * s_rcs[hd * 2]) >> 12, vz = (bk.t.speed * s_rcs[hd * 2 + 1]) >> 12;
            int32_t sp = bk.t.speed < 0 ? -bk.t.speed : bk.t.speed, fx = 0, fz = 0;
            if (sp) { fx = vx * C384_FRONT / sp; fz = vz * C384_FRONT / sp; }
            int32_t px = bk.t.x, pz = bk.t.z;
            for (int i = 1; i <= C384_LOOK / 4; i++) {             /* his path, stopped where a wall is within the camera */
                CollCtx c = { bk.t.x + vx * 4 * i + fx, bk.t.y, bk.t.z + vz * 4 * i + fz, hd, 0 };   /* collider's reach ahead */
                if (scenery_boxes(c.x, c.z, 13, c384_path_fn, &c)) break;
                px = bk.t.x + vx * 4 * i; pz = bk.t.z + vz * 4 * i;
            }
            if (px != bk.t.x || pz != bk.t.z) {
                int32_t ax = px - bk.t.x, az = pz - bk.t.z;
                int32_t d = c384_pass(px, pz, q.y, dir, maxd, C384_EXTRA + (ax < 0 ? -ax : ax) + (az < 0 ? -az : az));
                if (d < soft) { soft = d; why = 1; }
            }
        }
        {                                                          /* (b) from Tanner along the way the camera is turning to */
            int32_t td = (int32_t)(((uint32_t)bk.t.dir - (uint32_t)(int16_t)(rd(CAM_HEADPOS) >> 16)) & 4095u);
            int32_t dd = ((td - dir + 2048) & 4095) - 2048;
            if (dd > 64 || dd < -64) {
                int32_t d = c384_pass(bk.t.x, bk.t.z, q.y, td, maxd, C384_EXTRA);
                if (d < soft) { soft = d; why = 2; }
            }
        }
        if (soft < cur) {                                          /* ease in: a quarter of the gap, at least C384_EASE */
            int32_t step = (was - soft) / 4;
            if (step < C384_EASE) step = C384_EASE;
            int32_t e = was - step < soft ? soft : was - step;
            if (logging() && e < cur)
                fprintf(stdout, "driver.personal: C384 f%u ease %s -> %d: %d -> %d\n", (unsigned)rd(FRAME_CTR), why == 1 ? "ahead" : "turn",
                        (int)soft, (int)cur, (int)e);
            if (e < cur) cur = e;
        }
    }
    wr(CAM_CURD, (uint32_t)cur);
}
static int s_c347_n, s_c347_why[2], s_c347_diag[2];   /* C347 (#113): per exit side tested: 0 free, 1 scenery, 2 car (log) */
static int quick_noy_fn(const SBox* b, void* u) {     /* C347 log diagnosis: the same box test without the height test */
    CollCtx* c = (CollCtx*)u;
    return c204_quick_building(c->x, -b->y, c->z, c->dir, 13, 13, 132, b->x, b->y, b->z, b->theta, b->xs, b->zs, b->h + 2, s_rcs);
}
static int env_exit_blocked(void* u, int32_t x, int32_t y, int32_t z, int16_t dir) {
    (void)u;
    if (!coll_on()) return 0;
    CollCtx c = { x, y, z, (dir - 2048) & 4095, 0 };
    int why = 0;
    if (scenery_boxes(x, z, 13, quick_fn, &c)) why = 1;
    else {
        int32_t px = x, pz = z;
        if (cars_check(x, y, z, dir, &px, &pz, 1)) why = 2;
    }
    if (s_c347_n < 2) {
        s_c347_why[s_c347_n] = why;
        s_c347_diag[s_c347_n] = 0;
        if (!why && logging()) {                      /* diagnosis: a box beyond the model's sphere / at another height */
            if (scenery_boxes(x, z, 3000, quick_fn, &c)) s_c347_diag[s_c347_n] |= 1;
            if (scenery_boxes(x, z, 3000, quick_noy_fn, &c)) s_c347_diag[s_c347_n] |= 2;
        }
    }
    s_c347_n++;
    return why != 0;
}

/* ---- 1b: getting into any car (Infrastructure #32; CHI_C204_TAKE=1, default off) ------------------------------
 * Driver 2 (pedest.c FindClosestCar / TannerCanEnterCar / SetupGetInCar, players.c ChangePedPlayerToCar /
 * ChangeCarPlayerToPed): the nearest car; civilian traffic (driving, stopped or parked) and empty / abandoned cars are
 * enterable, cops never; |speed| < 3, range 2 x half width (the model's colBox), the special (bus ...) by its door zone.
 * Taking: the car keeps its model, paint, damage and dents and becomes the player's (car 0 drawn and driven as that
 * resident model: route B, no car-pack swap), its traffic record leaves traffic (Driver 1's despawn). Leaving it: it
 * stays as an empty parked civilian car (Driver 1 parked record, no road) until Driver 1 / C208 pings it out by distance
 * (Driver 2 CheckPingOut); the own car stays parked in car 24 as in 1a. Host-only binding (M8: guest code). */
extern int chi_c204_d2_city(void);
#define CBXT_TAB      0x80093770u      /* C150: {half x, half z, cz, 0} int16 per resident model (D2 cities) */
#define SPBX_W        0x800933ACu      /* the special's half x / half z (D2 cities) */
#define SPBZ_W        0x800933B0u
#define PANEL_PL      0x800B08B8u      /* Driver 1's player polygon damage bytes (model 0 draw path) */
#define PANEL_AI      0x800AF97Au      /* + car x 0x96: AI polygon damage bytes */
#define PALETTE_W     0x80096990u      /* the palette offset the AI car loop sets around DrawCar */
#define SFX_TAB0      0x800BCA74u      /* bank 0 sample table, 16 B per slot */
static int onfoot_allowed(void);
static void c683_mission_start(void);                    /* C683 (#237) */
static int c683_may_leave(void);
static void c683_timestep(void);
static int take_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_TAKE"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
static int model_box(uint32_t m, int32_t* hw, int32_t* hl) {
    int32_t w = 0, l = 0;
    if (chi_c204_d2_city() >= 0) {
        if (m >= 1u && m <= 4u) { w = rdh(CBXT_TAB + 8u * m); l = rdh(CBXT_TAB + 8u * m + 2u); }
        else if (m == 5u) { w = rdh(SPBX_W); l = rdh(SPBZ_W); }
    }
    *hw = w > 40 && w < 600 ? w : CAR_HALF_W;
    *hl = l > 100 && l < 2000 ? l : CAR_HALF_L;
    return 1;
}
static int c347_model_box(uint32_t m, int32_t* hw, int32_t* hl) { return model_box(m, hw, hl); }
/* a traffic record Tanner may take: Driver 2 CIV_AI (driving / stopped / parked: Driver 1 states 1 / 2 / 3, C129's
 * Driver 2-driven 10), not the cop model, no siren / chase slot (+5) */
static int rec_is_civ(uint32_t r);
/* C248 (user 08.11.): 'ONLY police cars that are on patrol (separate from normal traffic cars) can not be entered, as well
 * as other cars in missions that have a pursuit function (also police cars in roadblocks); every other car can'. Driver 1
 * records: a cop / chaser holds a cop slot (+5 = slot + 1: patrol cops, pursuers, Nightmare chasers), pursuit = state 4,
 * a patrol cop = the police model (1) driving (state != 1). Driver 2 TannerCanEnterCar refuses CONTROL_FLAG_COP /
 * COP_SLEEPING (patrol + pursuit + roadblock cops) and lets every other CIV_AI car in, specials (ambulance, fire truck,
 * bus) via FindPointOfCollision without a control check. Roadblocks: none in Driver 1's Take a Ride; Driver 2's (not
 * ported) / future mission pursuers must set a cop slot or state 4. Parked police-model cars are plain traffic. */
/* C699 (Infrastructure #239 27.11.; CHI_C699, runtime, default OFF): a C682 parked police car (Driver 2 PingInCivCar slot 12:
 * the police body on a plain parked civ car, controlFlags 0) is no patrol cop: Driver 2 TannerCanEnterCar lets Tanner in
 * (players.c ChangePedPlayerToCar then notes felony 11 for the police model; ours: CARFELONY). chicago/c682/c682_parkcop.c */
int chi_c682_parked_police(int c);
static int c699_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C699"); v = e && *e == '1'; } return v; }
static int rec_is_patrol(uint32_t r) {
    uint8_t st = rdb(r + 1u), m = rdb(r + 0x10u) & 7u;
    if (c699_on() && st != 4u && rdb(r + 5u) == 0 && m == 1u && chi_c682_parked_police((int)((r - 0x80098950u) / 0x50u) + 1)) return 0;
    return st == 4 || rdb(r + 5u) != 0 || (m == 1u && st != 1u);
}
/* Q105 (user 08.11.: 'it shouldn't be possible to get into a car while a chase happens'; Driver 2 lets him): a pursuit is on
 * = a cop runs Driver 1's pursuit handler (record state 4; it drops back to patrol by Driver 1's own rule once the player is
 * lost) or the cops know the position with a pursuit felony (Driver 2 player_position_known + FELONY_PURSUIT_MIN_VALUE; on
 * foot the felony is 0, so a patrol cop that merely sees Tanner does not count). Lost: cars can be entered again. */
static int c245_test(void) { static int on = -1; if (on < 0) { const char* e = getenv("CHI_C245_TEST"); on = e && *e == '1'; } return on; }
/* C474 (Infrastructure #169 17.11.; CHI_C474, runtime, default OFF; =1 on): 'works again once lost' by Driver 2's meaning of
 * lost. Driver 1's detection FUN_800635C0 (= Driver 2 cop_ai.c ControlCopDetection) drops a pursuer (record 4 -> 2) only
 * while player_position_known 0x8009770C < 1 AND its own cell has been hidden from the player for > 50 frames
 * (hiddenTimer, cop slot + 0x44); a pursuer that stays in a visible cell (stopped, wrecked against a wall, searching
 * lastKnownPosition right next to Tanner) keeps state 4 for good once the position is lost. Driver 2 never asks the
 * pursuers either: its pursuit (cop_ai.c ControlCops copsAreInPursuit, the chase music, TannerStuckInCar) = the cops know
 * the position (player_position_known > 0) with a pursuit felony. On foot the felony is 0 (players.c
 * ChangeCarPlayerToPed pedestrianFelony = 0, felony.c NoteFelony), so the user rule Q105 (beyond Driver 2) keeps the
 * state-4 test but only while the cops know where Tanner is AND that pursuer is on him (close-pursuit flag, or Tanner within
 * the cops' front sight distance of it); a state-4 record without a live cop slot pointing at its car (Driver 1's drop loop
 * walks the cop slots, never the records) is no pursuer at all. */
static int c474_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C474"); v = e && *e == '1'; } return v; }
/* C877 (#369 13.12.; CHI_C877, runtime, default OFF; =1 on): user 13.12. 'when Tanner is chased by the police on foot he
 * can't get into the cars he normally could; it has to work' = Driver 2's rule again: ai.c:20-47 TannerCanEnterCar (called by
 * pedest.c:3003 DeActivatePlayerPedestrian <- pedest.c:2713 on TRIANGLE, gated only by the mission flag gCantDrive) has no
 * pursuit or felony test: CIV_AI / CUTSCENE cars without CONTROL_FLAG_COP / COP_SLEEPING, not flipped, |wheel_speed| < 3, range
 * 2 x colBox.vx (cap 5000). On: the Q105 refusal below (user rule 08.11., beyond Driver 2) is skipped; cops stay locked
 * (rec_is_patrol / C248), moving cars stay refused (the rules core's speed test), the chase music rule Q105 (2) is unchanged. */
static int c877_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C877"); v = e && *e == '1'; } return v; }
#define COP_SLOT_SZ   0x7A8u           /* cop slot: +0x1C mode, +0x44 hiddenTimer, +0x78C active, +0x798 dying, +0x7A0 close */
#define COP_SLOTS     24               /* pursuit, +0x7A4 the car (record = car - 1). C88: the exe reads its slots from SLOT0 */
static uint32_t cop_slot(int s) {      /* 0x800933D4 (24-slot array in mod memory, driver_chicago.c cop_slots_vblank) */
    uint32_t b = rd(0x800933D4u);
    if (b < 0x80000000u) b = 0x800C4E38u;                 /* not set yet: Driver 1's own array */
    return b + (uint32_t)s * COP_SLOT_SZ;
}
static int c474_live_slot(int rec) {   /* the cop slot (+5 = slot + 1) is active, not dying and drives this record's car */
    int s = (int)rdb(REC_OF(rec) + 5u) - 1;
    if (s < 0 || s >= COP_SLOTS) return 0;
    uint32_t sl = cop_slot(s);
    return rd(sl + 0x78Cu) != 0 && rd(sl + 0x798u) == 0 && (rd(sl + 0x7A4u) | 0x80000000u) == CAR_OF(rec + 1);
}
static int chase_on_tanner(const Block* b) {
    if (c245_test() && b->test_chase) return 1;
    if (rds(PURSUIT) > 0 && rds(FELONY) >= 0x293) return 1;   /* in a car: Driver 2's pursuit (on foot the felony is 0) */
    if (c474_on() && rds(PURSUIT) < 1) return 0;              /* C474: lost (Driver 2 player_position_known < 1) */
    for (int i = 0; i < N_TRAFFIC; i++) {
        if (rdb(REC_OF(i) + 1u) != 4u) continue;
        if (!c474_on()) return 1;
        /* C474: the pursuer itself must be on him: its close-pursuit flag, or Tanner within the cops' front sight distance
         * (0x8009775A, Driver 2 UpdateCopSightData's frontViewDistance as written for this frame) of it. A patrol cop
         * that merely sees Tanner keeps 0x8009770C at 2 (Driver 2: no pursuit with felony 0) while a stopped pursuer far
         * off keeps its state 4 (M26 run 135550: 37000 away, refused 7 x). */
        if (!c474_live_slot(i)) continue;
        if (rd(cop_slot((int)rdb(REC_OF(i) + 5u) - 1) + 0x7A0u)) return 1;
        int64_t dx = rds(CAR_OF(i + 1) + 0x18u) - b->t.x, dz = rds(CAR_OF(i + 1) + 0x20u) - b->t.z;
        int64_t r = (uint16_t)rdh(0x8009775Au);
        if (dx * dx + dz * dz < r * r) return 1;
    }
    return 0;
}
/* C474 diagnosis (CHI_C474_LOG=1 with CHI_C204_LOG=1; also with the switch off): on foot, every 60 frames while a record is
 * in state 4 (and at a refusal): Driver 1's detection words + per state-4 record its cop slot fields and distance. */
static void c474_diag(const Block* b, uint32_t fc, int force) {
    static int v = -1; static uint32_t last;
    if (v < 0) { const char* e = getenv("CHI_C474_LOG"); v = e && *e == '1'; }
    if (!v || !logging() || (!force && fc - last < 60u)) return;
    char buf[640]; int n = 0, any = 0;
    for (int i = 0; i < N_TRAFFIC && n < 560; i++) {
        uint32_t r = REC_OF(i);
        if (rdb(r + 1u) != 4u) continue;
        any = 1;
        int s = (int)rdb(r + 5u) - 1;
        int64_t dx = rds(CAR_OF(i + 1) + 0x18u) - b->t.x, dz = rds(CAR_OF(i + 1) + 0x20u) - b->t.z;
        int d = (int)sqrt((double)(dx * dx + dz * dz));
        if (s >= 0 && s < COP_SLOTS) {
            uint32_t sl = cop_slot(s);
            n += snprintf(buf + n, sizeof buf - (size_t)n, " | rec %d m%d slot %d act %u mode %d dying %u close %u hid %d car %s dist %d dmg %d",
                          i, rdb(r + 0x10u) & 7, s, rd(sl + 0x78Cu), rds(sl + 0x1Cu), rd(sl + 0x798u), rd(sl + 0x7A0u), rds(sl + 0x44u),
                          (rd(sl + 0x7A4u) | 0x80000000u) == CAR_OF(i + 1) ? "own" : "OTHER", d, (int)(uint16_t)rdh(CAR_OF(i + 1) + 0x17Cu));
        } else {
            n += snprintf(buf + n, sizeof buf - (size_t)n, " | rec %d m%d NO SLOT (+5 %u) dist %d", i, rdb(r + 0x10u) & 7, rdb(r + 5u), d);
        }
    }
    if (!any && !force) return;
    last = fc;
    fprintf(stdout, "driver.personal: C474 f%u on foot: known %d see %d oos %d felony %d%s%s\n", (unsigned)fc, (int)rds(PURSUIT),
            (int)rds(0x80097704u), (int)rds(0x80097744u), (int)rds(FELONY), any ? buf : " | no record in state 4", force ? " (refusal)" : "");
}
static int rec_is_civ(uint32_t r) {
    uint8_t st = rdb(r + 1u), m = rdb(r + 0x10u) & 7u;
    if (c248_on())        /* every live traffic state (1 parked, 2 driving, 3 stopped, 5 / 6 turning, 7-9, 10 C129) */
        return st != 0u && st <= 10u && m >= 1u && m <= 5u && !rec_is_patrol(r);
    return (st == 1 || st == 2 || st == 3 || st == 10) && m >= 2 && m <= 5 && rdb(r + 5u) == 0;
}
/* C245 (Infrastructure #63, lev-analyst table design/C245_DOOR_ZONES.md): Driver 2's door window (half_l - 200 .. - 480
 * Driver 2 units from the car origin) lands on the driver door of 136 / 149 models; the short / flat-front / cab-over
 * ones get their measured window (door +- 30, from the origin, Driver 1 units), keyed by the car's own box (half w, half l:
 * unique to these models, also their C210 _x twins). */
static const int16_t k_c245_door[][4] = {        /* half w, half l, back, front */
    { 124,  277,  -61,  159 },   /* Austin Mini (Havana) */
    { 138,  307,  -71,  173 },   /* Austin Mini _x */
    { 162,  451,  184,  464 },   /* VW Combi (Havana special) */
    { 180,  501,  232,  512 },   /* VW Combi _x */
    { 263,  891,  525,  805 },   /* Ward LaFrance fire truck (Chicago) */
    { 292,  989,  611,  891 },   /* Ward LaFrance _x */
    { 238,  920,  523,  803 },   /* GM TDH 5303 bus (Havana) */
    { 264, 1021,  608,  888 },   /* GM TDH _x */
    { 261, 1059,  641,  921 },   /* Flxible New Look bus (Rio) */
    { 290, 1175,  739, 1019 },   /* Flxible _x */
    { 191,  467,  -10,  310 },   /* Dodge Tradesman van (Chicago pack) */
};
static void c245_door(C204Car* c) {
    c->door_f = c->door_b = 0;
    for (unsigned k = 0; k < sizeof k_c245_door / sizeof k_c245_door[0]; k++)
        if (c->half_w == k_c245_door[k][0] && c->half_l == k_c245_door[k][1]) {   /* exact: a cop box (182 x 500) sits 2 off the Combi twin */
            c->door_b = k_c245_door[k][2]; c->door_f = k_c245_door[k][3]; return;
        }
}

/* C272 (Infrastructure #76, found by #75): under Driver 1's MINIS cheat (C252 scales the box words / 4) the enter range
 * shrank with the car (fill_car: the scaled model box) while the push-out box (cars_check) kept 186 x 520 in the Driver 2
 * cities (C210's box is off there), so Tanner stood ~265 from a car whose range was 86. Now, while MINIS is on, both take
 * the car's scaled box (C252's words: car 0 / model 0 PBX / PBZ, models 1-4 CBXT, the special SPBX / SPBZ), the range
 * adds Tanner's own size (scaled + full half width = 5 x the scaled one; normal size: 2 x, unchanged) and Driver 2's door
 * window offsets shrink with the car (tanner.c C204Car.mini). MINIS off: nothing changes. */
extern int chi_minis_now(void);
static int c272_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C272"); v = !(e && *e == '0'); } return v; }
static int c272_box(int idx, int32_t* hw, int32_t* hl) {
    if (!c272_on() || !chi_minis_now()) return 0;
    uint32_t a = CAR_OF(idx), m = rdb(a + 2u) & 7u;
    int32_t w = 0, l = 0;
    if (idx == 0 || m == 0u) { w = (int32_t)rd(0x80093384u); l = (int32_t)rd(0x80093388u); }
    else if (m <= 4u) { w = rdh(CBXT_TAB + 8u * m); l = rdh(CBXT_TAB + 8u * m + 2u); }
    else if (m == 5u) { w = (int32_t)rd(SPBX_W); l = (int32_t)(rd(SPBZ_W) & 0xFFFFu); }
    *hw = w > 4 && w < 150 ? w : (CAR_HALF_W + 2) / 4;
    *hl = l > 10 && l < 500 ? l : (CAR_HALF_L + 2) / 4;
    return 1;
}
static C204Car s_cars[26];
/* C599 (Infrastructure #199 21.11., user probe 56 F10: 'spawned PARKED cars must have no driver: no GET OUT! and no fleeing
 * pedestrian; only cars that are actively driving in traffic'; CHI_C599=1 runtime, default OFF). Driver 2 pedest.c
 * SetupGetInCar: no CreatePedAtLocation(.., 8) / 'Hey' when the car is CIV_AI with thrustState STOP + ctrlState PARKED (it
 * only sets CONTROL_FLAG_WAS_PARKED). Ours counted only Driver 1's own parked records (state 1) as parked; a Driver 2-driven
 * parked car (C129, record state 10: a PingIn parked car or an adopted Driver 1 parked spawn) got a driver pulled out. Here
 * such a car is 'parked' for tanner.c's SetupGetInCar too (C129 core state; replay-exact: the core re-runs per frame).
 * Host-only binding (M8: C129 is host-only already). */
extern int c129_state(int i, int* ctrl, int* thr, int* road, int* lane, int* maxspd);
static int c599_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C599"); v = e && *e == '1'; } return v; }
static int c599_parked(int car, int st) {
    if (!c599_on() || st != 10 || car < 1 || car > N_TRAFFIC) return 0;
    int ctrl = 0, thr = 0, road = 0, lane = 0, ms = 0;
    return c129_state(car, &ctrl, &thr, &road, &lane, &ms) && thr == 3 && ctrl == 5;   /* CIV_AI_THRUST_STOP + CIV_AI_CTRL_PARKED */
}
static void fill_car(C204Car* c, int idx, int kind, int parked) {
    uint32_t a = CAR_OF(idx);
    c->x = rds(a + 0x18u); c->y = rds(a + 0x1Cu); c->z = rds(a + 0x20u);
    c->dir = (int16_t)(rds(a + 0xF8u) & 4095);
    c->half_w = CAR_HALF_W; c->half_l = CAR_HALF_L;
    {   /* C210 audit: door zone / exit spot of the car's own size (a C210 twin, a pack, a Driver 2 model) */
        int32_t hw, hl;
        if (chi_c210_car_box(idx, &hw, &hl)) { c->half_w = (c204_s16)hw; c->half_l = (c204_s16)hl; }
        else if (take_on() && idx > 0 && model_box(rdb(a + 2u) & 7u, &hw, &hl)) { c->half_w = (c204_s16)hw; c->half_l = (c204_s16)hl; }
    }
    if (c245_on()) {    /* C245: the door window needs the car's own box also without C204_TAKE (own car, left cars) */
        int32_t hw, hl;
        if (!chi_c210_car_box(idx, &hw, &hl) && idx > 0 && model_box(rdb(a + 2u) & 7u, &hw, &hl)) {
            c->half_w = (c204_s16)hw; c->half_l = (c204_s16)hl;
        }
        c245_door(c);
    }
    c->mini = 0;
    {   /* C272: MINIS - the scaled box for the range / door window too (same box as the push-out) */
        int32_t hw, hl;
        if (c272_box(idx, &hw, &hl)) { c->half_w = (c204_s16)hw; c->half_l = (c204_s16)hl; c->mini = 1; c->door_f = c->door_b = 0; }
    }
    c->big = 0;
    {   /* C640 (#207, CHI_C640): the GIANT car (car 0 / the own car parked in car 24 while GIANT is on): the door window of its
         * UNSCALED box (C245 table or Driver 2's half_l - 200 .. - 480) x 1.5 and the box x 1.5 (also without C210), Tanner's
         * reach x 1.5 (tanner.c door_hit 'big'). Before, the C245 lookup missed the scaled box and Driver 2's window sat at the
         * giant's front (half_l 741 - 264 .. - 634: past its door). Off / not giant: nothing changes. */
        int32_t hw0, hl0;
        if (chi_c640_giant_box(idx, &hw0, &hl0)) {
            C204Car u = *c;
            u.half_w = (c204_s16)hw0; u.half_l = (c204_s16)hl0;
            c245_door(&u);
            int32_t f = u.door_f, bk = u.door_b;
            if (!f && !bk) { f = hl0 - 200 * SCALE / 100; bk = hl0 - 480 * SCALE / 100; }
            c->half_w = (c204_s16)((hw0 * 3 + 1) / 2); c->half_l = (c204_s16)((hl0 * 3 + 1) / 2);
            c->door_f = (c204_s16)(f * 3 / 2); c->door_b = (c204_s16)(bk * 3 / 2);
            if (!c->door_f && !c->door_b) c->door_f = 1;   /* (never 0 / 0: that means Driver 2's window in tanner.c) */
            c->big = 1; c->mini = 0;
        }
    }
    c->wheel_speed = rds(a + 0x104u) * 100 / SCALE;   /* Driver 2 units */
    c->m11 = rdh(a + 0xCu);
    c->kind = (uint8_t)kind; c->special = 0; c->parked = (uint8_t)parked; c->was_parked = (uint8_t)parked;
}
static void env_init(C204Env* e) {
    memset(e, 0, sizeof *e);
    e->ground = env_ground; e->blocked_surface = env_blocked; e->deep_water = env_deep; e->silent_ground = env_silent;
    e->rcossin = s_rcs; e->cars = s_cars; e->ncars = 26; e->scale = SCALE;
    e->collide = env_collide; e->exit_blocked = env_exit_blocked;      /* (d) Driver 2's TannerCollision */
    e->door_zones = c245_on();
}
static int c886_now(void);                             /* C886 (#369) LEAVE CAR (block 'C886' below) */
static int c886_moving(int k, const C204Car* c);
static void c886_hud_reset(void);                     /* C886 r3 (CHI_C886_HUD) */
static void cars_for_foot(const Block* b) {
    memset(s_cars, 0, sizeof s_cars);
    if (b->flags & F_PARKED) fill_car(&s_cars[PARK_CAR], PARK_CAR, C204_CAR_CIV, 1);
    for (int i = 0; i < N_TRAFFIC; i++) {               /* stage 1a: traffic is not enterable yet (1b), cops never */
        uint32_t r = REC_OF(i);
        uint8_t st = rdb(r + 1u), id = rdb(r);
        if (!st || id + 1 >= 26 || id + 1 == PARK_CAR) continue;
        int cop = c248_on() ? rec_is_patrol(r) : (rdb(r + 0x10u) == 1 || st == 4);
        if (take_on() && onfoot_allowed() && !cop && id + 1 <= N_TRAFFIC && rec_is_civ(r)) {        /* 1b: Driver 2 CIV_AI */
            fill_car(&s_cars[id + 1], id + 1, C204_CAR_CIV, st == 1 || c599_parked(id + 1, st));
            s_cars[id + 1].special = (uint8_t)((rdb(r + 0x10u) & 7u) == 5u && chi_c204_d2_city() >= 0);
            continue;
        }
        fill_car(&s_cars[id + 1], id + 1, cop ? C204_CAR_COP : C204_CAR_OTHER, 0);
    }
    if (c886_now())                                       /* C886 (#369) LEAVE CAR: a left car still sliding / flying is not enterable */
        for (int k = 1; k <= PARK_CAR; k++)
            if (s_cars[k].kind == C204_CAR_CIV && b->empty[k] && c886_moving(k, &s_cars[k])) s_cars[k].kind = C204_CAR_OTHER;
}

/* ---- car 0 as Tanner's body, the stand-in ped ------------------------------------------------------------------ */
static void write_body(const C204Tanner* t) {
    int32_t h = (t->dir - 2048) & 4095, s = s_rcs[h * 2], c = s_rcs[h * 2 + 1];
    int32_t hs = s_rcs[(h / 2) * 2], hc = s_rcs[(h / 2) * 2 + 1];
    wr(CAR0 + 0x18u, (uint32_t)t->x); wr(CAR0 + 0x1Cu, (uint32_t)t->y); wr(CAR0 + 0x20u, (uint32_t)t->z);
    wr(CAR0 + 0x24u, (uint32_t)(t->x << 4)); wr(CAR0 + 0x28u, (uint32_t)(t->y << 4)); wr(CAR0 + 0x2Cu, (uint32_t)(t->z << 4));
    wr(CAR0 + 0xC8u, (uint32_t)t->x); wr(CAR0 + 0xCCu, (uint32_t)t->y); wr(CAR0 + 0xD0u, (uint32_t)t->z);
    wr(CAR0 + 0xF8u, (uint32_t)h);
    int16_t m[9] = { (int16_t)c, 0, (int16_t)s, 0, 4096, 0, (int16_t)-s, 0, (int16_t)c };
    for (int k = 0; k < 9; k++) wrh(CAR0 + 4u + 2u * (uint32_t)k, (uint16_t)m[k]);
    wr(CAR0 + 0x30u, 0); wr(CAR0 + 0x34u, (uint32_t)hs); wr(CAR0 + 0x38u, 0); wr(CAR0 + 0x3Cu, (uint32_t)hc);
    for (uint32_t k = 0x40u; k < 0x58u; k += 4u) wr(CAR0 + k, 0);       /* velocity, angular velocity */
    for (uint32_t k = 0xD8u; k < 0xE4u; k += 4u) wr(CAR0 + k, 0);
    wr(CAR0 + 0xF0u, 0); wr(CAR0 + 0xF4u, 0); wr(CAR0 + 0x104u, 0); wr(CAR0 + 0x108u, 0);
}

static int ped_alloc(const C204Tanner* t) {
    int32_t used = rds(PED_USED);
    if (used >= 20) {                                   /* all 20 slots busy: the farthest walker makes room */
        int best = -1; int64_t bd = -1;
        for (int i = 0; i < 20; i++) {
            uint32_t p = PEDS + PED_SZ * (uint32_t)i;
            if (!(rd(p + 0x3Cu) & 0x10u) || rdb(p + 0x56u) == 7) continue;
            int64_t dx = rds(p) - t->x, dz = rds(p + 8u) - t->z, d = dx * dx + dz * dz;
            if (d > bd) { bd = d; best = i; }
        }
        if (best < 0) return -1;
        uint32_t p = PEDS + PED_SZ * (uint32_t)best;
        wr(p + 0x3Cu, 0);
        used--;
        wr(PED_USED, (uint32_t)used);
        wr(PED_FREE + 4u * (uint32_t)used, (uint32_t)best);
    }
    int slot = rds(PED_FREE + 4u * (uint32_t)used);
    if (slot < 0 || slot >= 20) return -1;
    wr(PED_USED, (uint32_t)(used + 1));
    uint32_t p = PEDS + PED_SZ * (uint32_t)slot;
    uint16_t keep = (uint16_t)rdh(p + 0x42u);
    zero_guest(p, PED_SZ);
    wrh(p + 0x42u, keep);
    return slot;
}
static void ped_free(int slot) {
    if (slot < 0 || slot >= 20) return;
    uint32_t p = PEDS + PED_SZ * (uint32_t)slot;
    wr(p + 0x3Cu, 0);
    int32_t used = rds(PED_USED);
    if (used <= 0) return;
    used--;
    wr(PED_USED, (uint32_t)used);
    wr(PED_FREE + 4u * (uint32_t)used, (uint32_t)slot);
}
/* C394 (#121, CHI_C394, default OFF until #121's window): a slot of ours that Driver 1 pinged out (FUN_8005F3F8: flag 0x10
 * cleared, count 0x800976C0 - 1, the slot pushed on the free list) is taken back before we flag it again. Re-flagging it
 * without that left a live record outside the count: Driver 1 pinged it out every frame, the count ran negative (M33's mid
 * cutscene: -118) and its free-list push 0x800C0340[count] walked down through the motion table 0x800C015C.. -> the ped
 * drawer's AddPrim hit code (0x80070418, Driver 1's music parser) -> address-error hang. */
static int c394_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C394"); v = !(e && *e == '0'); } return v; }   /* default ON since #121's window 13.11. (=0 off) */
static void ped_reclaim(int slot) {
    uint32_t p = PEDS + PED_SZ * (uint32_t)slot;
    if (rd(p + 0x3Cu) & 0x10u) return;                    /* still live (counted) */
    int32_t used = rds(PED_USED);
    if (used < 0 || used >= 20) return;
    for (int i = used; i < 20; i++) {
        if (rds(PED_FREE + 4u * (uint32_t)i) != slot) continue;
        if (i != used) { wr(PED_FREE + 4u * (uint32_t)i, rd(PED_FREE + 4u * (uint32_t)used)); wr(PED_FREE + 4u * (uint32_t)used, (uint32_t)slot); }
        wr(PED_USED, (uint32_t)(used + 1));
        return;
    }
}
static void ped_write(int slot, const C204Tanner* t) {
    if (slot < 0 || slot >= 20) return;
    uint32_t p = PEDS + PED_SZ * (uint32_t)slot;
    if (c394_on()) ped_reclaim(slot);
    int32_t ground = t->y - 130 * SCALE / 100;
    int motion = 3, half;
    if (t->action == C204_RUN) motion = 2;
    else if (t->action == C204_WALK) motion = 0;
    if (motion == 3) half = (t->frame * 11 / 15) * 2;   /* idle: 12 frames */
    else half = (t->frame & 15) * 2;                    /* walk / run: 17 frames, 16 steps */
    if (t->state == C204_ST_NONE && t->action != C204_RUN) half = 0;
    wr(p + 0u, (uint32_t)t->x); wr(p + 4u, (uint32_t)(-ground)); wr(p + 8u, (uint32_t)t->z);
    wrh(p + 0x18u, 0); wrh(p + 0x1Au, (uint16_t)(t->dir & 4095)); wrh(p + 0x1Cu, 0);
    wr(p + 0x20u, 0); wr(p + 0x24u, 0);
    wr(p + 0x38u, PED_LIMBS);
    wr(p + 0x3Cu, 0x10u);
    wrh(p + 0x40u, 0);
    wrh(p + 0x48u, (uint16_t)half);
    wr(p + 0x4Cu, rd(PED_MOTIONS + 4u * (uint32_t)motion));
    wrb(p + 0x50u, 0); wrb(p + 0x51u, 0); wrb(p + 0x52u, 0);
    wrb(p + 0x55u, 0x11u); wrb(p + 0x56u, 7u);
}

/* ---- park / unpark -------------------------------------------------------------------------------------------- */
/* C803 (Infrastructure #322 05.12., user probe 73 Miami: 'I ram my car, its sprites get damaged, but once I sit in another
 * car the default non-destroyed sprites show again'; CHI_C803=1, runtime getenv, default OFF). Cause: Driver 1's DrawCar
 * (0x8003A698) picks the polygon damage bytes by MODEL, not by car: 0x8003AD70 'bnez s5 (model)' -> model 0 takes Driver 1's
 * ONE player buffer 0x800B08B8 (0x8003AEAC..B8), every other model its car's AI row 0x800AF97A + car x 0x96. The own car
 * parked in car 24 is model 0, so it is drawn with 0x800B08B8 = whatever car 0 holds: on foot still the own car's bytes
 * (from driving), but in a taken car the TAKEN car's bytes (C226d keeps them there) -> the own car showed the taken car's
 * (clean) look; its dents (0x800B09BC + 24 x 0x400, by car) stayed. C226b's own_dent wrote the parked car's player-coded
 * bytes into car 24's AI row, which no draw reads (and with up to 260 polygons 110 B past that 150 B row). Driver 2 keeps
 * both per car whoever drives it: denting.c DentCar(cp) -> gTempHDCarUVDump[cp->id] / gTempCarVertDump[cp->id], cars.c
 * DrawCar(cp) -> gTempCarUVPtr = gTempHDCarUVDump[cp->id]. Fix: while the own car stands parked, DrawCar's player-pointer
 * store (6 words 0x8003AEAC..C0) loads the pointer from a by-car table (C803 block: 25 words, all 0x800B08B8 but car 24 =
 * the own car's bytes in the block, kept by own_dent every frame and seeded from 0x800B08B8 when parking); getting back in
 * copies them to 0x800B08B8 (unpark_car, as before). Car 0 / every other car: unchanged pointer. Also while taken: car 24's
 * env pass reads model 0's normals (C273T points FUN_8003BA7C's header word at the taken model for car 0's draw). Left
 * taken cars already keep their bytes in their AI row (leave_taken). M8: guest code words + a 25-word table and 260 B in
 * a PS1 RAM cave; the plugin binding (park / own_dent / table entry) = a few guest stores in the exit routine. */
static int own_dent(int write);
extern int chi_c409_now(void);                         /* C409 (#404): chicago/c409/c409_dent.c */
static int c803_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C803"); v = e && *e == '1'; } return v; }
static uint32_t s_c803;                /* guest: +0 25 pointer words by car, +100 the own car's damage bytes (260 B) */
static int s_c803_bad;
#define C803_OWNB     (s_c803 + 100u)
#define C803_W0       0x8003AEACu
static const uint32_t k_c803_orig[6] = { 0x3C02000Bu, 0x244208B8u, 0x3C010009u, 0xAC2272F0u, 0x0800EBBFu, 0x3C04000Cu };
static int c803_buf(void) {            /* the own car's bytes live in the C803 block (allocated on the first park) */
    if (!c803_on() || s_c803_bad) return 0;
    if (!s_c803) {
        s_c803 = psx_mod_alloc_guest_memory(368u, 16u);
        if (!s_c803) { s_c803_bad = 1; fprintf(stdout, "driver.personal: C803 no guest memory, off\n"); return 0; }
        for (uint32_t k = 0; k < 25u; k++) wr(s_c803 + 4u * k, PANEL_PL);
        zero_guest(C803_OWNB, 268u);
        if (logging()) fprintf(stdout, "driver.personal: C803 block at %08x (table + own car bytes at +100)\n", (unsigned)s_c803);
    }
    return 1;
}
/* want: the own car stands parked in car 24 -> the table words; else Driver 1's six words, car 24's entry = 0x800B08B8 */
static void c803_words(int want) {
    if (!c803_on() || s_c803_bad || (!want && !s_c803)) return;
    if (want && !c803_buf()) return;
    uint32_t t = s_c803, lo = t & 0xFFFFu, hi = (t >> 16) + (lo >= 0x8000u ? 1u : 0u);
    const uint32_t nw[6] = { 0x00121080u,              /* sll   v0, s2, 2          (s2 = the car) */
                             0x3C010000u | (hi & 0xFFFFu),   /* lui at, hi(table) */
                             0x00220821u,              /* addu  at, at, v0 */
                             0x8C220000u | lo,         /* lw    v0, lo(table)(at)  = the car's damage bytes */
                             0x0800EBBEu,              /* j     0x8003AEF8         (lui a0, 0xC there, as the AI path) */
                             0xAF820B80u };            /* sw    v0, 0xB80(gp)      = 0x800972F0 (gp 0x80096770) */
    for (int i = 0; i < 6; i++) {
        uint32_t w = rd(C803_W0 + 4u * (uint32_t)i);
        if (w != k_c803_orig[i] && w != nw[i]) {
            fprintf(stdout, "driver.personal: C803 code word %08x is %08x (expected %08x / %08x), C803 off\n",
                    (unsigned)(C803_W0 + 4u * (uint32_t)i), (unsigned)w, (unsigned)k_c803_orig[i], (unsigned)nw[i]);
            s_c803_bad = 1;
            for (int k = 0; k < 6; k++) if (rd(C803_W0 + 4u * (uint32_t)k) == nw[k]) psx_mod_write_code_word(C803_W0 + 4u * (uint32_t)k, k_c803_orig[k]);
            return;
        }
    }
    uint32_t e24 = want ? C803_OWNB : PANEL_PL;
    if (rd(s_c803 + 4u * PARK_CAR) != e24) wr(s_c803 + 4u * PARK_CAR, e24);
    for (int i = 0; i < 6; i++) {
        uint32_t v = want ? nw[i] : k_c803_orig[i];
        if (rd(C803_W0 + 4u * (uint32_t)i) != v) psx_mod_write_code_word(C803_W0 + 4u * (uint32_t)i, v);
    }
}
static void park_car(void) {
    uint32_t to = CAR_OF(PARK_CAR);
    copy_guest(to, CAR0, CAR_SZ);
    wrb(to + 0u, PARK_CAR); wrb(to + 1u, 0); wrb(to + 3u, 0);
    wr(to + 0xF0u, 0); wr(to + 0xF4u, 0); wr(to + 0xFCu, 1); wr(to + 0x100u, 0); wr(to + 0x188u, 0);
    copy_guest(DENT_VERTS + 0x400u * PARK_CAR, DENT_VERTS, 0x400u);
    uint32_t r = REC_OF(PARK_REC);
    zero_guest(r, 0x50u);
    wrb(r + 0u, PARK_REC); wrb(r + 1u, 1);              /* parked */
    wrb(r + 0xBu, 0xFF);
    wrb(r + 0x10u, 0);                                   /* resident model 0 = the player's car */
    wr(r + 0x28u, 0xFFFFFFFFu);                          /* no road: never pulls out */
    if (c803_buf()) {                                    /* C803: the own car's bytes go with it (own_dent keeps them) */
        copy_bytes(C803_OWNB, PANEL_PL, 260u);
        if (logging()) { int d = own_dent(0); fprintf(stdout, "driver.personal: C803 parked: own_dent %s the player buffer (%d)\n", d > 0 ? "DIFFERS from" : "= ", d); }
    }
}
/* C226b (Infrastructure #57 07.11., user probe 43: 'when damaging the original car I got out, the damage sprites don't
 * appear; the damage bar works'): the own car parked in car 24 is model 0 = a PLAYER body, but Driver 1's DentCar treats
 * every car but 0 as an AI car: AI zone tables row 0 (none: the hits landed on polygon 0 / vertex 0 only), AI cap 1 and
 * shift 7, written to the AI bytes 0x800AF97A + 24 x 0x96 that car 24's near draw reads. Driver 2 keeps one damage model
 * per car whoever drives it (denting.c DentCar(cp) by the car's model). Every game frame while the own car stands parked,
 * DentCar's PLAYER branch is re-run for car 24 from its own hit zones (+0x114, 6 ints), exactly as Driver 1 computes it for
 * car 0 (player zone tables 0x800973E4 / 0x800973D4 row = choice, clean / damaged model 0, cap PDMG ^ 3, shift 6 or the
 * C42 DCAVE2 row 0 of LTAB): dent vertices of car 24 + its damage bytes (player-coded, as its model's groups expect).
 * Getting back in: 0x800B08B8 = those bytes (the player draw path). Only bytes that differ are written. M8: the same loop
 * as guest code (or DentCar's car test 'car == 0' -> 'model == 0'). */
#define ZONES_V_PL    0x800973E4u
#define ZONES_P_PL    0x800973D4u
#define DMG_PDMG      0x80093380u
#define DMG_LTAB      0x8009339Cu
static int own_dent(int write) {
    if (!c226b_on() || rdb(REC_OF(PARK_REC) + 1u) != 1u || rdb(REC_OF(PARK_REC) + 0x10u) != 0u) return 0;
    uint32_t car = CAR_OF(PARK_CAR);
    if (rdb(car + 2u) != 0u) return 0;
    uint32_t choice = rd(0x8009683Cu), clean = rd(0x800A1AB0u), dmg = rd(0x800A11E0u);
    if (!clean || !dmg || choice > 7u) return 0;
    uint32_t nv = (uint16_t)rdh(clean + 0xCu), np = (uint16_t)rdh(clean + 0xEu);
    uint32_t vc = rd(clean + 0x10u), vd = rd(dmg + 0x10u), zv = rd(ZONES_V_PL), zp = rd(ZONES_P_PL), lt = rd(DMG_LTAB);
    if (!nv || nv > 128u || np > 260u || !vc || !vd || !zv || !zp) return 0;
    int32_t imp[6];
    for (uint32_t z = 0; z < 6u; z++) imp[z] = rds(car + 0x114u + 4u * z);
    int16_t w[128]; memset(w, 0, sizeof w);
    const int d2 = chi_c409_now();                         /* C409 (#404): DentCar's Driver 2 arithmetic here too */
    for (uint32_t z = 0; z < 6u; z++)
        for (uint32_t i = 0; i < 50u; i++) {
            uint32_t v = rdb(zv + choice * 300u + z * 50u + i);
            if (v == 0xFFu) break;
            if (v < 128u) w[v] = w[v] == 0 ? (int16_t)imp[z] : d2 ? (int16_t)(w[v] + (imp[z] >> 1)) : (int16_t)(((int32_t)w[v] + imp[z]) >> 1);
        }
    uint32_t dent = DENT_VERTS + 0x400u * PARK_CAR, changed = 0;
    for (uint32_t i = 0; i < nv; i++) {
        int16_t out[4];
        for (uint32_t j = 0; j < 3u; j++) {
            int32_t c = rdh(vc + 8u * i + 2u * j), d = rdh(vd + 8u * i + 2u * j);
            out[j] = d2 ? (int16_t)(c + (((d - c) * (int32_t)w[i] + 4096) >> 13)) : (int16_t)(c + (((d - c) * (int32_t)w[i]) >> 12));
        }
        out[3] = w[i];
        for (uint32_t j = 0; j < 4u; j++)
            if (rdh(dent + 8u * i + 2u * j) != out[j]) { changed = 1; if (write) wrh(dent + 8u * i + 2u * j, (uint16_t)out[j]); }
    }
    uint8_t buf[260]; memset(buf, 0, sizeof buf);
    uint32_t cap = (rd(DMG_PDMG) ^ 3u) & 0xFFu;
    for (uint32_t z = 0; z < 6u; z++)
        for (uint32_t i = 0; i < 0x46u; i++) {
            uint32_t p = rdb(zp + choice * 0x1A4u + z * 0x46u + i);
            if (p == 0xFFu) break;
            if (p >= 260u) continue;
            uint8_t v = (uint8_t)(buf[p] + (imp[z] >> 10));
            buf[p] = v > cap ? (uint8_t)cap : v;
        }
    uint32_t pb = c803_buf() ? C803_OWNB : PANEL_AI + 0x96u * PARK_CAR;   /* C803: the bytes car 24's draw reads */
    for (uint32_t i = 0; i < np; i++) {
        uint8_t v = buf[i], L = lt ? rdb(lt + i) : 0;
        uint8_t o = (uint8_t)((lt ? ((L | v) ^ L) : v) << 6);
        if (rdb(pb + i) != o) { changed = 1; if (write) wrb(pb + i, o); }
    }
    return changed ? (int)np : -(int)np;
}
static void unpark_car(void) {
    uint32_t from = CAR_OF(PARK_CAR);
    int np = own_dent(1);                                   /* C226b: the parked car's own player-coded damage */
    if (np < 0) np = -np;
    copy_guest(CAR0, from, CAR_SZ);
    wrb(CAR0 + 0u, 0); wrb(CAR0 + 3u, 1);
    wr(CAR0 + 0xFCu, 0);
    copy_guest(DENT_VERTS, DENT_VERTS + 0x400u * PARK_CAR, 0x400u);
    if (np > 0) copy_bytes(PANEL_PL, c803_buf() ? C803_OWNB : PANEL_AI + 0x96u * PARK_CAR, (uint32_t)np);   /* C226b: player draw bytes = them (C803: its block) */
    zero_guest(REC_OF(PARK_REC), 0x50u);
}

/* ---- 1b: the taken car as car 0 ---------------------------------------------------------------------------------
 * Code words while car 0 drives a taken model m (all identical for every AI car, so only car 0 changes):
 * - DrawCar 0x8003A698: the call stays DrawCar(0, 0) (Driver 1's player path: drowning check, shadow, player damage
 *   bytes), only the geometry index 'if (car == 0) model = 0' (0x8003A970 move s3, s4) becomes m: the resident model's
 *   polygon groups, wheels and low model with car 0's own dent vertices;
 * - DentCar 0x8003E6A0: car 0 takes the AI branch for model m (clean / damaged model, zone tables, AI damage bytes at
 *   0x800AF97A + 0, cap and shift; the C42 DCAVE row = model m);
 * - cosmetics rows (lights 0x80046234, damage smoke 0x80046A1C, fire 0x80046C58, exhaust 0x800467DC) and StepOneCar's
 *   wheel / handling row (0x8001D724): 'car == 0 ? row 0 : row of car +2' -> always the car's +2 byte (= m for car 0).
 * Row 0 stays the own car's (driver_chicago.c keeps writing it; the parked own car in car 24 draws with it). */
typedef struct TakeWord { uint32_t a, orig, taken; int kind; } TakeWord;   /* kind 0 fixed, 1 low half = m, 2 + 4 m */
static const TakeWord k_take[] = {
    { 0x8003A970u, 0x02809821u, 0x24130000u, 1 },   /* move s3, s4 -> addiu s3, zero, m (DrawCar geometry) */
    { 0x8003E728u, 0x3C100009u, 0x24100000u, 1 },   /* lui s0, 9 -> addiu s0, zero, m (DentCar model) */
    { 0x8003E72Cu, 0x8E10683Cu, 0x00000000u, 0 },   /* lw s0, choice -> nop */
    { 0x8003E730u, 0x8C4211E0u, 0x8C4211E0u, 2 },   /* damaged model [0] -> [m] */
    { 0x8003E734u, 0x8C631AB0u, 0x8C631AB0u, 2 },   /* clean model [0] -> [m] */
    { 0x8003E744u, 0x11E00003u, 0x00000000u, 0 },   /* beqz t7 -> nop (vertex / polygon counts of model m) */
    { 0x8003E804u, 0x15E00002u, 0x10000002u, 0 },   /* bnez t7 -> b (AI zone table) */
    { 0x8003E934u, 0x11E00009u, 0x00000000u, 0 },   /* beqz t7 -> nop (AI damage bytes 0x800AF97A + 0) */
    { 0x8003E9D8u, 0x15E00004u, 0x10000004u, 0 },   /* bnez t7 -> b (AI vertex zones) */
    { 0x8003EA28u, 0x15E00004u, 0x10000004u, 0 },   /* bnez t7 -> b (AI damage cap) */
    { 0x80011BBCu, 0x000F282Bu, 0x24050001u, 0 },   /* DCAVE1 sltu a1, zero, t7 -> addiu a1, zero, 1 (AI shift / row) */
    { 0x80046288u, 0x16400004u, 0x10000004u, 0 },   /* lights: row of +2 */
    { 0x80046A54u, 0x16000004u, 0x10000004u, 0 },   /* damage smoke */
    { 0x80046C7Cu, 0x16000004u, 0x10000004u, 0 },   /* fire */
    { 0x80046814u, 0x14E00004u, 0x10000004u, 0 },   /* exhaust */
    { 0x8001D724u, 0x16A20005u, 0x10000005u, 0 },   /* StepOneCar: wheel / handling row */
    { 0x8003B278u, 0x16E00004u, 0x10000004u, 3 },   /* C282 DrawCarWheels: wheel row of the model (CHI_C282) */
    { 0x8003BAE8u, 0x8E031AB0u, 0x8E031ACCu, 4 },   /* C273T FUN_8003BA7C env normals: model 0's -> the taken car's */
    { 0x8003BB08u, 0x8E021AB0u, 0x8E021ACCu, 4 },   /*   (lw *0x800A1AB0 = clean[0] -> *0x800A1ACC = the plugin's */
    { 0x8003BBB0u, 0x8D021AB0u, 0x8D021ACCu, 4 },   /*    normals header of the taken model) */
    { 0x800438B4u, 0x16000004u, 0x10000004u, 5 },   /* C606 AddReverseLight: row of +2 (CHI_C606) */
    { 0x80043AE4u, 0x16200003u, 0x10000003u, 5 },   /* C606 AddIndicatorLight: row of +2 */
    { 0x80043D54u, 0x16000004u, 0x10000004u, 5 },   /* C606 AddBrakeLight: row of +2 */
};
#define N_TAKE (int)(sizeof k_take / sizeof k_take[0])
static int s_take_bad;                 /* an unexpected word: taking cars stays off (on foot keeps working) */
/* C282 (Infrastructure #83, user probe 45 snapshots 165316 / 165407 / 165729: 'tyres detached below the body after getting
 * into another car'): DrawCarWheels 0x8003B208 has its own 'car == 0 ? row 0 : row of the model' (0x8003B278 bnez s7):
 * car 0 driving a taken model m kept the OWN car's wheel points (row 0, e.g. the Loadstar box truck: track 222, wheel y
 * -272, base 403 / -383) under model m's body (track 172, y -151). Kind 3 = like kind 0, only while CHI_C282 is on. */
static int c279_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C279"); v = !(e && *e == '0'); }   /* default ON (#83 test 09.11.), =0 off */
    return v;
}
/* C273T (Infrastructure #83 round 3, user rule beyond Driver 2: 'reflections on every car the player drives'): a taken car
 * (car 0 drawing AI model m, C204 1b) gets the player car's environment pass. AI groups are built without env lists
 * (FUN_8003BDC8 param_5 = 0: the GT polygons sit in the palette lists 4-7 or, unpalettised, among the FT ones in 0-3) and
 * the env UV builder FUN_8003BA7C reads model 0's normals (*0x800A1AB0 + 0x1C / + 0xA). At the take (and whenever the model /
 * palette / group changes) the plugin builds in mod memory a VARIANT of model m's group (C42M structs 0x800A1078 + m x
 * 0x3C): every GT entry (lists 4-7, and entries with normal indices in 0-3) moves to the env lists 8-9 (triangles) / 10-11
 * (quads) with the palette CLUT baked in (0x800BE9FC + 0x10 / (pal - 2) x 4 + index x 4 = the draw-time lookup of
 * FUN_8003DF94 / FUN_8003E244) and its normal indices = its vertex indices; a per-VERTEX normal table (face normals of the
 * model's triangles / quads, pointing away from the model centre, 4096) behind a fake header (+0xA count, +0x1C pointer)
 * whose address sits in the free word 0x800A1ACC (old table gap, no references). While car 0 is drawn the variant replaces
 * model m's group (DrawCar entry -> DrawCarWheels entry of car 0; any other car's DrawCar restores) and the three k_take
 * words above point FUN_8003BA7C at the header. Strength = Driver 1's (0x800BC7AC by polygon index); the env picture = the
 * map's (C273R sky / Driver 1's BIGSKY). Traffic of model m keeps its own group. Host-only (M8: a guest group build at the
 * take + the same swap in a DrawCar cave). Default ON after c273_cars + c282_take (10.11.), =0 off. */
static int c273t_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C273T"); v = !(e && *e == '0'); }   /* default ON (#83 test 10.11.), =0 off */
    return v;
}
/* C606 (Infrastructure #199 21.11., user probe 56 F18: 'car lights don't fit the car'; p56 snap 184445: the Havana secret Mini
 * (taken, model 5) with its brake glows far behind / beside the body): the k_take light word (0x80046288) covers only the night
 * lights; Driver 1's PlayerCarFX glows AddBrakeLight 0x80043D0C, AddReverseLight 0x8004388C and AddIndicatorLight 0x800439E4
 * each pick 'car == 0 ? row 0 : row of the car's +2' -> a taken car drew its brake / reverse / indicator glows at the OWN car's
 * points (row 0: Havana (144, 0, 459) vs the Mini's (107, 33, 244)). Driver 2 cosmetic.c AddBrakeLight / AddReverseLight /
 * AddIndicatorLight take car_cosmetics[cp->ap.model] for every car. Kind 5 = these three branches, only with CHI_C606=1
 * (runtime, default OFF). The tyre-track / burnout smoke wheel row (SKC) follows in driver_chicago.c (same switch).
 * Host-only binding like the other k_take words (M8: the same three words from the guest take routine). */
static int c606_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C606"); v = e && *e == '1'; } return v; }
static int c282_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C282"); v = !(e && *e == '0'); }   /* default ON (#83 test 09.11.), =0 off */
    return v;
}
static uint32_t take_word(const TakeWord* w, int m) {
    if (m < 0) return w->orig;
    if (w->kind == 3 && !c282_on()) return w->orig;
    if (w->kind == 4 && !c273t_on()) return w->orig;
    if (w->kind == 5 && !c606_on()) return w->orig;
    /* C226d (#57, user probe 43: 'every car he gets into has glitched sprites, the own car not'): DentCar's AI damage bytes
     * of car 0 = 0x800AF97A + 0, and that range is also the draw matrices of cars 23 / 24 (0x800AF6A0 + car x 32 up to
     * 0x800AF9C0): DrawCar rewrote them every frame and the taken car (drawn with them via 0x800B08B8) showed matrix bytes
     * as damage textures whenever car 24 / 23 was drawn. Now car 0 keeps Driver 1's player pointer (0x800B08B8, 260 B, the
     * bytes car 0's draw reads anyway): DentCar writes the taken model's AI-coded bytes straight there. */
    if (w->a == 0x8003E934u && c226d_on()) return w->orig;
    return w->kind == 1 ? (w->taken | (uint32_t)m) : w->kind == 2 ? w->taken + 4u * (uint32_t)m : w->taken;
}
/* m < 0: Driver 1's words; otherwise the taken model's. A word that is neither (another mod / exe) -> never touched. */
static void code_taken(int m) {
    if (s_take_bad || !take_on()) return;
    for (int i = 0; i < N_TAKE; i++) {
        uint32_t w = rd(k_take[i].a), want = take_word(&k_take[i], m);
        if (w == want) continue;
        int known = w == k_take[i].orig;
        for (int k = 0; k < 8 && !known; k++) known = w == take_word(&k_take[i], k);
        if (!known) {
            fprintf(stdout, "driver.personal: C204 1b code word %08x is %08x (expected %08x): taking cars off\n",
                    (unsigned)k_take[i].a, (unsigned)w, (unsigned)k_take[i].orig);
            s_take_bad = 1;
            for (int j = 0; j < i; j++) if (rd(k_take[j].a) != k_take[j].orig) psx_mod_write_code_word(k_take[j].a, k_take[j].orig);
            return;
        }
        psx_mod_write_code_word(k_take[i].a, want);
    }
}
static int taken_m(const Block* b) { return (b->flags & F_TAKEN) && !(b->flags & F_FOOT) ? b->take_m : -1; }

/* ---- (m) felony per car (Infrastructure #37; CHI_C204_CARFELONY=1, default off) ---------------------------------------
 * Driver 2 keeps the felony in the car (car_data[].felonyRating; GetPlayerFelony = the player car's rating, on foot
 * pedestrianFelony = 0: ChangeCarPlayerToPed / ChangePedPlayerToCar) and shows the damage bar 0 on foot (main.c:
 * PlayerDamageBar.position = 0 when the player has no car). Driver 1 has one felony word (0x80097708): the plugin keeps a
 * rating per car slot instead (car_fel), stores the felony into the car Tanner leaves and loads the entered car's rating;
 * a fresh traffic car = 0. User rule beyond Driver 2: a car that SPAWNS as a police car (traffic slot with the cop model /
 * cop state) is flagged (car_cop) and rated max (4096); the player's own car (car select) is never flagged, also when it is
 * a police model. Flags / ratings are cleared when Driver 1 frees the slot. Cops stay non-enterable (Driver 2's police-model
 * rule NoteFelony(11) on ChangePedPlayerToCar is noted, not used). Host-only binding (M8: the same table in the guest block). */
#define FELONY_MAX 4096
static int carfel_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_CARFELONY"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
/* every game frame: slots Driver 1 freed / reused lose their rating and flag; new cops get the flag + max */
static int carfel_scan(Block* b) {
    int dirty = 0;
    for (int i = 0; i < N_TRAFFIC; i++) {
        uint32_t r = REC_OF(i);
        int k = i + 1;
        uint8_t st = rdb(r + 1u), m = rdb(r + 0x10u) & 7u;
        int cop = st && rdb(r) == i && (m == 1 || st == 4);
        if (!st || rdb(r) != i) {
            if (b->car_fel[k] || b->car_cop[k]) { b->car_fel[k] = 0; b->car_cop[k] = 0; dirty = 1; }
            continue;
        }
        if (cop && !b->car_cop[k]) {
            b->car_cop[k] = 1; b->car_fel[k] = FELONY_MAX; dirty = 1;
            if (logging()) fprintf(stdout, "driver.personal: C204 f%u car %d spawned as police: flag set, felony %d\n", (unsigned)rd(FRAME_CTR), k, FELONY_MAX);
        } else if (!cop && b->car_cop[k]) {                  /* the slot holds another car now */
            b->car_cop[k] = 0; b->car_fel[k] = 0; dirty = 1;
        }
    }
    return dirty;
}
/* driver_chicago.c / tests: the 'spawned police' flag of car slot c */
int chi_c204_car_police(int c) {
    if (!s_blk || !c204_enabled() || !carfel_on() || c < 1 || c > N_TRAFFIC || rd(s_blk) != C204_MAGIC) return 0;
    return rdb(s_blk + (uint32_t)offsetof(Block, car_cop) + (uint32_t)c) != 0;
}

/* driver_chicago.c: the taken model (1..5) while car 0 drives one, else 0 (its per-player writers use it) */
int chi_c204_player_model(void) {
    if (!s_blk || !c204_enabled()) return 0;
    if (rd(s_blk) != C204_MAGIC) return 0;
    uint32_t f = rd(s_blk + (uint32_t)offsetof(Block, flags));
    return (f & F_TAKEN) && !(f & F_FOOT) ? rds(s_blk + (uint32_t)offsetof(Block, take_m)) : 0;
}

/* driver_chicago.c (C129): the traffic car slot Tanner left last (it stays a Driver 1 parked car), else 0 */
int chi_c204_left_car(void) {
    if (!s_blk || !c204_enabled() || !take_on() || rd(s_blk) != C204_MAGIC) return 0;
    int k = rds(s_blk + (uint32_t)offsetof(Block, left_car));
    return k >= 1 && k <= N_TRAFFIC ? k : 0;
}

/* C229 (Infrastructure #57 07.11., user probe 43: 'a yellow truck ... jumps when getting out after driving it'):
 * driver_chicago.c's C162 spawn lift (a FRESH AI car of model m = record model changed / moved > 3000 in a frame gets
 * y += COS row 0 - row m, because Driver 1's spawn FUN_80020A64 placed it at the player's ride height) also caught a taken
 * car Tanner left: leave_taken puts car 0 (which drove on row m, k_take 0x8001D724) into a traffic record = 'model
 * changed' -> lifted by the player car's row minus the truck's (-165 vs -207..-331: up to ~166 too high) -> it dropped and
 * bounced. 1 = car slot k is a car Tanner left (placed at its own height, no lift). CHI_C229=0: off. */
int chi_c229_left_slot(int k) {
    static int v = -1;
    if (!sw_on("CHI_C229", &v) || !s_blk || !c204_enabled() || rd(s_blk) != C204_MAGIC || k < 1 || k > PARK_CAR) return 0;
    if (rdb(s_blk + (uint32_t)offsetof(Block, empty) + (uint32_t)k)) return 1;
    if (k == PARK_CAR) return 0;
    uint32_t r = REC_OF(k - 1);
    return rds(s_blk + (uint32_t)offsetof(Block, left_car)) == k && rdb(r + 1u) == 1 && rd(r + 0x28u) == 0xFFFFFFFFu;
}
/* driver_chicago.c (C129, (u) Infrastructure #43): 1 = the own car stands parked / empty in car 24 (record 23) while Tanner is
 * out of it or drives another car */
int chi_c204_own_parked(void) {
    if (!s_blk || !c204_enabled() || rd(s_blk) != C204_MAGIC) return 0;
    return (rd(s_blk + (uint32_t)offsetof(Block, flags)) & F_PARKED) && rdb(REC_OF(PARK_REC) + 1u) == 1;
}

/* sounds: the taken car plays its model's resident engine / idle / horn (Driver 2 StartPlayerCarSounds with the car's
 * model; our Driver 2 cities keep every civilian bank in SPU RAM) = bank 0 table slots 1 / 2 / 27 pointed at them,
 * voices 0 / 1 restarted; the own car's entries come back on leaving. Driver 1 cities: one engine for every car. */
extern int chi_c204_model_sfx(int m, uint32_t* eng, uint32_t* horn);
extern void chi_c204_sx_restart(uint32_t ch, uint32_t slot);
static const uint32_t k_sfx_slots[3] = { 1u, 2u, 27u };
static int s_c292;
static void c292_end(const Block* b);
static void take_sound(Block* b, int m) {
    uint32_t eng = 0, horn = 0;
    if (s_c292) c292_end(b);                             /* C292: a pending own-horn restore first */
    b->sfx_ok = 0;
    if (!chi_c204_model_sfx(m, &eng, &horn)) return;
    for (int s = 0; s < 3; s++)
        for (uint32_t w = 0; w < 4u; w++) b->sfx_save[4 * s + (int)w] = rd(SFX_TAB0 + 16u * k_sfx_slots[s] + 4u * w);
    uint32_t src[3] = { eng, eng + 1u, horn };
    for (int s = 0; s < 3; s++)
        if (src[s]) for (uint32_t w = 0; w < 4u; w++) wr(SFX_TAB0 + 16u * k_sfx_slots[s] + 4u * w, rd(SFX_TAB0 + 16u * src[s] + 4u * w));
    b->sfx_ok = 1;
    chi_c204_sx_restart(0u, 1u); chi_c204_sx_restart(1u, 2u);
}
extern int chi_c216_on(void);
/* C216 (Infrastructure #44): bank 0 entries 1 / 2 still hold the taken car's engine / idle (the same level restarted or
 * replayed), not a new map's table (quitting in a taken car, then another map: driver_chicago.c chi_c216_on) */
static int taken_sound_live(const Block* b) {
    uint32_t eng = 0, horn = 0;
    if (!b->sfx_ok || !chi_c204_model_sfx(b->take_m, &eng, &horn)) return 0;
    for (uint32_t k = 0; k < 2u; k++)
        if (rd(SFX_TAB0 + 16u * (1u + k)) != rd(SFX_TAB0 + 16u * (eng + k))) return 0;
    return 1;
}
static void own_sound(Block* b) {
    if (!b->sfx_ok) return;
    for (int s = 0; s < 3; s++)
        for (uint32_t w = 0; w < 4u; w++) wr(SFX_TAB0 + 16u * k_sfx_slots[s] + 4u * w, b->sfx_save[4 * s + (int)w]);
    b->sfx_ok = 0;
    chi_c204_sx_restart(0u, 1u); chi_c204_sx_restart(1u, 2u);
}
/* C292 (Infrastructure #84 09.11., user probe 45: 'holding the horn while getting out plays the start car's horn (fire truck);
 * always the current car's horn'): leaving a taken car put the own car's horn back into slot 27 (own_sound) at the START of
 * the get-out animation, so the held R1 horn (Driver 1 re-keys it every 11 frames, C191 restarts it on slot 27) and, in a
 * Driver 1 city, the pack-horn retarget (driver_chicago.c d1pack_sound_vblank) played the OWN car's horn from the taken car.
 * Driver 2 (main.c horn loop / DealWithHorn): the horn is the player car's model sample (GetCarBankSample(car->ap.model))
 * while pPed == NULL, i.e. the car being left until ChangeCarPlayerToPed at the animation's end; on foot no horn. Now slot 27
 * keeps the taken car's horn until the animation ends (then the own car's entry comes back, as Driver 2's player becomes the
 * ped; restored on foot once R1 is let go: a horn held through the exit re-keys the left car's sample, never the own
 * car's), and the pack retarget waits (chi_c204_horn_hold). Runtime CHI_C292 (default ON since #84 10.11., =0 off). Host-only binding
 * (M8: the same table writes from the guest exit routine). s_c292: 1 = slot 27 to restore at the end, 2 = Driver 1 city
 * (nothing swapped, only the retarget held). */
static int c292_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C292"); v = !(e && *e == '0'); }   /* default ON since #84 10.11. */
    return v;
}
static void own_sound_leaving(Block* b) {
    if (!c292_on()) { own_sound(b); return; }
    if (!b->sfx_ok) { own_sound(b); s_c292 = 2; return; }
    uint32_t keep[4];
    for (uint32_t w = 0; w < 4u; w++) keep[w] = rd(SFX_TAB0 + 16u * 27u + 4u * w);
    own_sound(b);
    for (uint32_t w = 0; w < 4u; w++) wr(SFX_TAB0 + 16u * 27u + 4u * w, keep[w]);
    s_c292 = 1;
}
static void c292_end(const Block* b) {                     /* the animation's end (or a restart): the own car's horn entry */
    if (s_c292 == 1)
        for (uint32_t w = 0; w < 4u; w++) wr(SFX_TAB0 + 16u * 27u + 4u * w, b->sfx_save[8 + (int)w]);
    if (s_c292 == 2 && rd(0x800BD498u + 0x84u * 4u + 0x1Cu) == rd(SFX_TAB0 + 16u * 8u))   /* Driver 1 city: channel 4's last horn
        wr(0x800BD498u + 0x84u * 4u + 0x1Cu, 0);       /* (sample 8) is spent: the pack retarget must not restart it */
    if (s_c292 && logging()) fprintf(stdout, "driver.personal: C292 f%u horn slot back to the own car (%d)\n", (unsigned)rd(FRAME_CTR), s_c292);
    s_c292 = 0;
}
int chi_c204_horn_hold(void) { return s_c292 != 0; }

/* Driver 1's record pool (free stack 0x80099AF0, in use 0x80096FC4, 22 records): FUN_80017C50 (despawn) / 80017A64 */
#define POOL_STACK    0x80099AF0u
#define POOL_USED     0x80096FC4u
int chi_d1_free_cop_slot(int r);    /* driver_chicago.c C417 (#142): FUN_80063AB4 for a host despawn (CHI_C417) */
static void d1_despawn(int r) {
    uint32_t rec = REC_OF(r), n = rd(POOL_USED);
    if (n == 0u || n > (uint32_t)N_TRAFFIC) return;
    chi_d1_free_cop_slot(r);                                /* C417: a taken / removed cop car frees its cop slot (FUN_80017C50) */
    if (rdb(rec + 1u) && rd(0x8009677Cu) && (rd(FRAME_CTR) != rd(0x80096FD0u) || (uint32_t)r != rd(0x80096FF0u))) {
        wr(0x80096FD0u, rd(FRAME_CTR)); wr(0x80096FF0u, (uint32_t)r);
    }
    wrb(rec + 1u, 0); wrb(rec + 8u, 0);
    wr(POOL_USED, n - 1u);
    wrb(POOL_STACK + n - 1u, (uint8_t)r);
}
static int d1_alloc(void) {
    uint32_t n = rd(POOL_USED);
    if (n >= (uint32_t)N_TRAFFIC) return -1;
    int r = rdb(POOL_STACK + n);
    if (r < 0 || r >= N_TRAFFIC || rdb(REC_OF(r) + 1u)) return -1;
    wr(POOL_USED, n + 1u);
    return r;
}

/* ChangePedPlayerToCar for traffic car k: the car becomes car 0 (model, paint, damage, dents, position / speed), its
 * record leaves traffic. 0 = the car is gone (pinged out while Tanner opened the door). */
void u2_c204_took(int k);
void u2_c204_left(int k);
static int take_car(Block* b, int k) {
    if (k < 1 || k > N_TRAFFIC) return 0;
    uint32_t rec = REC_OF(k - 1);
    if (!rdb(rec + 1u) || rdb(rec) + 1 != k) return 0;
    int m = rdb(rec + 0x10u) & 7, pal = rdb(rec + 0x11u);
    if (m < (c248_on() ? 1 : 2) || m > 5) return 0;      /* C248: a parked police-model car is plain traffic */
    for (uint32_t i = 0; i < 65u; i++) b->own_panel[i] = rd(PANEL_PL + 4u * i);
    copy_guest(CAR0, CAR_OF(k), CAR_SZ);
    wrb(CAR0 + 0u, 0); wrb(CAR0 + 1u, 0); wrb(CAR0 + 2u, (uint8_t)m); wrb(CAR0 + 3u, 1);
    wr(CAR0 + 0xF0u, 0); wr(CAR0 + 0xF4u, 0); wr(CAR0 + 0xFCu, 0); wr(CAR0 + 0x100u, 0);
    copy_guest(DENT_VERTS, DENT_VERTS + 0x400u * (uint32_t)k, 0x400u);
    if (c226d_on()) {                                       /* C226d: the taken car's bytes live in the player buffer */
        copy_bytes(PANEL_PL, PANEL_AI + 0x96u * (uint32_t)k, 0x96u);
        for (uint32_t i = 0x96u; i < 260u; i++) wrb(PANEL_PL + i, 0);
    } else copy_bytes(PANEL_AI, PANEL_AI + 0x96u * (uint32_t)k, 0x96u);
    d1_despawn(k - 1);
    left_mark(b, k, 0);                                     /* (h) a driven car again */
    b->pause[k - 1] = 0; b->horn_f[k - 1] = 0;
    if (carfel_on()) { b->take_fel = b->car_fel[k]; b->car_fel[k] = 0; b->car_cop[k] = 0; }   /* (m): the car's own rating */             /* (g): the slot's next car starts fresh */
    b->take_m = m; b->take_pal = pal;
    b->flags |= F_TAKEN;
    take_sound(b, m);
    return 1;
}
/* ChangeCarPlayerToPed for a taken car: it stays as an empty parked civilian car in a free traffic record (Driver 1's
 * pool; full -> the farthest civilian is pinged out first, Driver 2's budget rule) */
static int leave_taken(Block* b) {
    int r = d1_alloc();
    if (r < 0) {
        int64_t best = -1; int bi = -1;
        for (int i = 0; i < N_TRAFFIC; i++) {
            if (!rec_is_civ(REC_OF(i))) continue;
            int64_t dx = rds(CAR_OF(i + 1) + 0x18u) - rds(CAR0 + 0x18u), dz = rds(CAR_OF(i + 1) + 0x20u) - rds(CAR0 + 0x20u);
            if (dx * dx + dz * dz > best) { best = dx * dx + dz * dz; bi = i; }
        }
        if (bi >= 0) { d1_despawn(bi); r = d1_alloc(); }
    }
    if (r < 0) return 0;
    int k = r + 1;
    b->pause[r] = 0; b->horn_f[r] = 0;
    if (carfel_on()) { b->car_fel[k] = (int16_t)rds(FELONY); b->car_cop[k] = 0; }   /* (m): the felony stays with the car */
    uint32_t to = CAR_OF(k), rec = REC_OF(r);
    copy_guest(to, CAR0, CAR_SZ);
    wrb(to + 0u, (uint8_t)k); wrb(to + 1u, 0); wrb(to + 2u, (uint8_t)b->take_m); wrb(to + 3u, 0);
    wr(to + 0xF0u, 0); wr(to + 0xF4u, 0); wr(to + 0xFCu, 1); wr(to + 0x100u, 0); wr(to + 0x188u, 0);
    copy_guest(DENT_VERTS + 0x400u * (uint32_t)k, DENT_VERTS, 0x400u);
    copy_bytes(PANEL_AI + 0x96u * (uint32_t)k, c226d_on() ? PANEL_PL : PANEL_AI, 0x96u);   /* C226d: from the player buffer */
    zero_guest(rec, 0x50u);
    wrb(rec + 0u, (uint8_t)r); wrb(rec + 1u, 1);           /* parked: Driver 1's AI handler leaves it alone */
    wrb(rec + 0xBu, 0xFF);
    wrb(rec + 0x10u, (uint8_t)b->take_m); wrb(rec + 0x11u, (uint8_t)b->take_pal);
    wr(rec + 0x28u, 0xFFFFFFFFu);                           /* no road: never pulls out */
    for (uint32_t i = 0; i < 65u; i++) wr(PANEL_PL + 4u * i, b->own_panel[i]);
    wrb(CAR0 + 2u, 0);
    own_sound_leaving(b);                                   /* C292: the taken car's horn stays until the animation ends */
    b->flags &= ~F_TAKEN;
    b->left_car = k;
    left_mark(b, k, 1);                                     /* (h) Driver 2: CIV_AI + THRUST_STOP + CTRL_EMPTY */
    u2_c204_left(k);                                        /* C268 U1: a mission target car stays a target in its new slot */
    return 1;
}

/* the driver pulled out (Driver 2 CreatePedAtLocation(.., 8) = CIVWALK): a Driver 1 ped slot walking away from the car
 * at walking pace, freed after 150 frames (plugin-driven, deterministic: replays re-run it) */
#define CIV_FRAMES 150
#define CIV_SPEED  13                  /* ~10 Driver 2 units per frame (walk) x 1.32 */
/* C228 (Infrastructure #57 07.11., user probe 43: 'after 2 seconds of running it turns into a normal pedestrian, so it
 * doesn't just despawn'): Driver 2 pedest.c CreatePedAtLocation(.., 8) makes the pulled-out driver a CIVILIAN pedestrian
 * with fpRestState = CivPedWalk (personality 7): a normal walker from then on, removed only by the ped ping-out. Here: he
 * runs away for 60 frames at Driver 2's civilian run speed (SetupCivJump / CivPedJump: speed 30 x 1.32), then the slot
 * is handed to Driver 1's own pedestrian AI as a walker: the fields of a live Driver 1 walker (personality byte +0x56 2,
 * speed byte +0x50, motion, flags) with his own position / heading / palette; Driver 1 walks him along the pavement and
 * removes him like its other pedestrians. No live walker to copy (no pedestrians in that area): the old walk + free. */
#define CIV_RUN_FRAMES 60
#define CIV_RUN_SPEED  40              /* Driver 2 PED_ACTION_CIVRUN 30 x 1.32 */
static int civ_handover(Block* b) {
    /* the fields Driver 1's spawner FUN_8005F0EC + FUN_8005FFB0 give a walker (live walkers hold the same values): flags
     * 0x10, personality 2, speed 10, finished-turn byte 9 (FUN_8005F3F8: dir + 0x800 when 9 = Driver 2 CivPedWalk's
     * 'finished_turn == 9 ? dir + 2048 : dir + 1850'), size words, the walk motion; position / heading / palette kept */
    uint32_t p = PEDS + PED_SZ * (uint32_t)b->civ_ped;
    if (!(rd(p + 0x3Cu) & 0x10u) || rd(p + 0x38u) != PED_LIMBS) return 0;   /* the slot is not ours any more */
    wr(p + 0x0Cu, 0x802u); wr(p + 0x10u, 0xFFFFF830u); wr(p + 0x14u, 0x384u);
    wr(p + 0x20u, 0); wr(p + 0x24u, 0);
    wr(p + 0x28u, rd(p)); wr(p + 0x2Cu, 0); wr(p + 0x30u, rd(p + 8u)); wr(p + 0x34u, 0);
    wr(p + 0x3Cu, 0x10u | ((b->civ_ped & 3) == 0 ? 0x4000u : 0u));
    wrh(p + 0x40u, (uint16_t)((b->civ_dir + 0x800) & 4095)); wrh(p + 0x44u, 2); wrh(p + 0x46u, 3000);
    wrh(p + 0x1Au, (uint16_t)(b->civ_dir & 4095)); wrh(p + 0x48u, 0);
    wr(p + 0x4Cu, rd(PED_MOTIONS));
    wrb(p + 0x50u, 10); wrb(p + 0x51u, 0); wrb(p + 0x52u, 9); wrb(p + 0x53u, 0); wrb(p + 0x54u, 0); wrb(p + 0x56u, 2); wrb(p + 0x57u, 0);
    if (logging()) fprintf(stdout, "driver.personal: C204 f%u pulled-out driver: ped slot %d now a Driver 1 walker\n",
                           (unsigned)rd(FRAME_CTR), b->civ_ped);
    return 1;
}
static void civ_step(Block* b) {
    if (!(b->flags & F_CIV)) return;
    if (c228_on() && b->civ_ped >= 0 && b->civ_t + 1 > CIV_RUN_FRAMES && b->civ_t < CIV_FRAMES && civ_handover(b)) {
        b->flags &= ~F_CIV; b->civ_ped = -1;                /* Driver 1's ped AI owns the slot now */
        return;
    }
    if (++b->civ_t > CIV_FRAMES || b->civ_ped < 0) {
        ped_free(b->civ_ped);
        b->flags &= ~F_CIV; b->civ_ped = -1;
        return;
    }
    int32_t d = (b->civ_dir - 2048) & 4095;
    int run = c228_on() && b->civ_t <= CIV_RUN_FRAMES, sp = run ? CIV_RUN_SPEED : CIV_SPEED;
    b->civ_x += (s_rcs[d * 2] * sp) >> 12;
    b->civ_z += (s_rcs[d * 2 + 1] * sp) >> 12;
    C204Tanner p;
    memset(&p, 0, sizeof p);
    p.x = b->civ_x; p.z = b->civ_z; p.dir = (int16_t)b->civ_dir;
    int32_t g = env_ground(NULL, p.x, b->t.y, p.z);
    p.y = (g == (int32_t)0x80000000 ? b->t.y : g + 130 * SCALE / 100);
    p.action = run ? C204_RUN : C204_WALK; p.state = run ? C204_ST_RUNNER : C204_ST_WALKER; p.frame = (uint8_t)(b->civ_t & 15);
    ped_write(b->civ_ped, &p);
}
static void civ_start(Block* b) {
    if (b->flags & F_CIV) { ped_free(b->civ_ped); b->flags &= ~F_CIV; }
    b->civ_ped = ped_alloc(&b->t);
    if (b->civ_ped < 0) return;
    b->flags |= F_CIV;
    b->civ_t = 0; b->civ_x = b->t.x; b->civ_z = b->t.z;
    b->civ_dir = (b->t.dir + 2048) & 4095;                  /* turns away from the car Tanner faces */
}

/* test aid (runner c204_take; never in a probe): CHI_C204_TEST_BRING = a string of modes, one per TRIANGLE press on foot:
 * '2' the nearest civilian traffic car (keeps its driver / state: Driver 2's 'Hey!' case), '1' the same made parked (empty),
 * '0' the own parked car (car 24), '-' nothing; the car is set down still beside Tanner, broadside, in front of him.
 * Guest state only (the press counter lives in the block): a replay re-runs it identically. */
static const char* test_bring(void) {
    static const char* v = (const char*)1;
    if (v == (const char*)1) { v = getenv("CHI_C204_TEST_BRING"); if (v && !*v) v = NULL; }
    return v;
}
static void place_car(int idx, int32_t x, int32_t y, int32_t z, int32_t my, int32_t h) {
    uint32_t a = CAR_OF(idx);
    h &= 4095;
    int32_t s = s_rcs[h * 2], c = s_rcs[h * 2 + 1], hs = s_rcs[(h / 2) * 2], hc = s_rcs[(h / 2) * 2 + 1];
    int32_t p[3] = { x, y, z };
    for (uint32_t k = 0; k < 3u; k++) { wr(a + 0x18u + 4u * k, (uint32_t)p[k]); wr(a + 0x24u + 4u * k, (uint32_t)(p[k] << 4)); }
    wr(a + 0xC8u, (uint32_t)x); wr(a + 0xCCu, (uint32_t)my); wr(a + 0xD0u, (uint32_t)z);
    wr(a + 0xF8u, (uint32_t)h);
    int16_t m[9] = { (int16_t)c, 0, (int16_t)s, 0, 4096, 0, (int16_t)-s, 0, (int16_t)c };
    for (int k = 0; k < 9; k++) wrh(a + 4u + 2u * (uint32_t)k, (uint16_t)m[k]);
    wr(a + 0x30u, 0); wr(a + 0x34u, (uint32_t)hs); wr(a + 0x38u, 0); wr(a + 0x3Cu, (uint32_t)hc);
    for (uint32_t k = 0x40u; k < 0x58u; k += 4u) wr(a + k, 0);
    for (uint32_t k = 0xD8u; k < 0xE4u; k += 4u) wr(a + k, 0);
    wr(a + 0xF0u, 0); wr(a + 0xF4u, 0); wr(a + 0x104u, 0); wr(a + 0x108u, 0);
}
static void test_aid(Block* b, uint32_t pad) {
    const char* tb = test_bring();
    int down = (pad & C204_PAD_ACTION) != 0, edge = down && !b->test_prev;
    b->test_prev = down;
    if (!tb || !edge || b->t.state == C204_ST_GETIN || b->t.state == C204_ST_GETOUT || b->test_n >= (int)strlen(tb)) return;
    char mode = tb[b->test_n++];
    int k = -1;
    if (mode == '0' && (b->flags & F_PARKED)) k = PARK_CAR;
    else if (mode == '1' || mode == '2') {
        int64_t best = -1;
        for (int i = 0; i < N_TRAFFIC; i++) {
            if (!rec_is_civ(REC_OF(i))) continue;
            int64_t dx = rds(CAR_OF(i + 1) + 0x18u) - b->t.x, dz = rds(CAR_OF(i + 1) + 0x20u) - b->t.z;
            if (best < 0 || dx * dx + dz * dz < best) { best = dx * dx + dz * dz; k = i + 1; }
        }
    }
    if (k < 0) return;
    int32_t hw, hl;
    model_box(rdb(CAR_OF(k) + 2u) & 7u, &hw, &hl);
    if (k == PARK_CAR) hw = CAR_HALF_W;
    /* beside Tanner, parallel to where he looks (= along the street after getting out), on the side away from the own car */
    int32_t f = (b->t.dir - 2048) & 4095, dist = hw + 60, best_x = 0, best_z = 0;
    int64_t far = -1;
    for (int side = -1; side <= 1; side += 2) {
        int32_t g = (f + side * 1024) & 4095;
        int32_t x = b->t.x + ((s_rcs[g * 2] * dist) >> 12), z = b->t.z + ((s_rcs[g * 2 + 1] * dist) >> 12);
        int64_t d = -1;                                                       /* the side whose nearest other car is farthest */
        for (int i = 1; i <= PARK_CAR; i++) {
            if (i == k || (i < PARK_CAR && !rdb(REC_OF(i - 1) + 1u)) || (i == PARK_CAR && !(b->flags & F_PARKED))) continue;
            int64_t dx = x - rds(CAR_OF(i) + 0x18u), dz = z - rds(CAR_OF(i) + 0x20u);
            if (d < 0 || dx * dx + dz * dz < d) d = dx * dx + dz * dz;
        }
        if (d < 0) d = side;
        if (d > far) { far = d; best_x = x; best_z = z; }
    }
    uint32_t ref = (b->flags & F_PARKED) ? CAR_OF(PARK_CAR) : CAR_OF(k);
    place_car(k, best_x, rds(ref + 0x1Cu), best_z, rds(ref + 0xCCu),
              (b->flags & F_PARKED) && k != PARK_CAR ? (int32_t)(rds(CAR_OF(PARK_CAR) + 0xF8u) & 4095) : f);   /* the own car's street */
    if (mode == '1') { wrb(REC_OF(k - 1) + 1u, 1); wr(REC_OF(k - 1) + 0x28u, 0xFFFFFFFFu); wr(CAR_OF(k) + 0xFCu, 1); }
    if (logging()) fprintf(stdout, "driver.personal: C204 f%u test: car %d (model %d, state %d) set down beside Tanner\n",
                           (unsigned)rd(FRAME_CTR), k, (int)rdb(CAR_OF(k) + 2u), k <= 24 ? (int)rdb(REC_OF(k - 1) + 1u) : -1);
}

/* C245 test aid (Infrastructure #63; CHI_C245_TEST=1 only, runner c245_door): the runner writes t245 = {car, spot, model,
 * state, slot, frames}; the car is set down at rest so that Tanner stands at that spot of its box / door window (heading =
 * the street Tanner looks along), optionally turned into another resident model / record state / cop slot, and held there
 * for the given frames (the TRIANGLE press is judged on the real rules). */
static int c245_test_aid(Block* b) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C245_TEST"); on = e && *e == '1'; }
    if (!on || b->t245[0] <= 0 || b->t245[0] > N_TRAFFIC || b->t245[5] <= 0) return 0;
    int k = b->t245[0];
    uint32_t r = REC_OF(k - 1), a = CAR_OF(k);
    if (b->t245[2] >= 0) { wrb(r + 0x10u, (uint8_t)b->t245[2]); wrb(a + 2u, (uint8_t)b->t245[2]); }
    if (b->t245[3] >= 0) { wrb(r + 1u, (uint8_t)b->t245[3]); if (b->t245[3] == 1) wr(r + 0x28u, 0xFFFFFFFFu); }
    if (b->t245[4] >= 0) wrb(r + 5u, (uint8_t)b->t245[4]);
    C204Car c;
    memset(&c, 0, sizeof c);
    fill_car(&c, k, C204_CAR_CIV, 0);
    int32_t f = c.door_f, bk = c.door_b;
    if (!f && !bk) { f = c.half_l - 200 * SCALE / 100; bk = c.half_l - 480 * SCALE / 100; }
    int32_t dx = 0, dz = 0, sp = b->t245[1];
    if (sp == 0 || sp == 1) { dx = (c.half_w + 100) * (sp ? 1 : -1); dz = (bk + f) / 2; }
    else if (sp == 2) { dx = -(c.half_w + 100); dz = c.half_l > 700 ? -c.half_l / 3 : bk - 200; }
    else if (sp == 3) dz = c.half_l + 150;
    else dz = -c.half_l - 150;
    int32_t h = (b->t.dir - 2048) & 4095, sn = s_rcs[h * 2], cs = s_rcs[h * 2 + 1];
    int32_t rx = (dx * cs + dz * sn) >> 12, rz = (-dx * sn + dz * cs) >> 12;
    uint32_t ref = (b->flags & F_PARKED) ? CAR_OF(PARK_CAR) : a;
    place_car(k, b->t.x - rx, rds(ref + 0x1Cu), b->t.z - rz, rds(ref + 0xCCu), h);
    if (logging() && b->t245[5] > 0)
        fprintf(stdout, "driver.personal: C245 f%u test: car %d (model %d state %d slot %d) box %d x %d door %d..%d, Tanner at dx %d dz %d (%d frames)\n",
                (unsigned)rd(FRAME_CTR), k, (int)rdb(a + 2u), (int)rdb(r + 1u), (int)rdb(r + 5u), c.half_w, c.half_l, bk, f, dx, dz, b->t245[5]);
    if (--b->t245[5] <= 0) b->t245[0] = 0;
    return 1;
}

/* DrawCar entry (a0 = car): the taken car draws with its own paint and damage bytes; the parked own car with its own */
static int s_pal_live;
static void pal_off(void);
#define C273T_STRUCTS 0x800A1078u      /* C42M group structs, 6 x 0x3C */
#define C273T_HDRW    0x800A1ACCu      /* free word: the normals header pointer FUN_8003BA7C reads while taken */
static uint32_t s_t_mem, s_t_hdr, s_t_grp[15], s_t_key[17], s_t_saved[15];
static int s_t_m = -1, s_t_swapped;
/* C407 (Infrastructure #137, user probe 50 Las Vegas: a taken ambulance / sedan drawn as spiky shards, a slab, while its
 * dent vertices in RAM were right): the swap writes group words 0..13, but the restore wrote 15 words back, i.e. also +0x38
 * = the VERTEX pointer DrawCar sets per drawn car (0x8003AD.. '(&DAT_000af5e8)[slot * 0xf] = 0x800B09BC + car x 0x400').
 * s_t_saved[14] is taken at car 0's DrawCar ENTRY, before DrawCar points +0x38 at car 0's dent vertices, so it held the
 * last traffic car of model m drawn earlier; every restore put that pointer back and the next swap saved it again (a stale
 * pointer kept alive forever). C364's host body drawer reads +0x38 at the DrawCarWheels entry; when c204_wheels_entry's
 * restore ran first it drew car 0's polygons over THAT car's vertices: identical while it was an undented car of the same
 * model, a slab when it was dented, shards once its slot respawned as another model (user dumps: group 5 +0x38 = car 6, a
 * model 3; group 3 +0x38 = car 11, a model 4). Driver 1 / Driver 2 never restore the vertex pointer (DrawCar sets it per
 * car; Driver 2 plotNewCarModel takes gTempCarVertDump[cp->id] of the drawn car). CHI_C407=1: restore words 0..13 only
 * (= what the swap wrote). Default ON since #137's window 14.11. (=0 off). Host-only like C273T (M8: the guest swap cave restores 14 words). */
static int c407_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C407"); v = !(e && *e == '0'); }   /* default ON (#137 tests 14.11.), =0 off */
    return v;
}
static void c273t_restore(void) {
    if (!s_t_swapped) return;
    for (int k = 0; k < (c407_on() ? 14 : 15); k++) wr(C273T_STRUCTS + 0x3Cu * (uint32_t)s_t_m + 4u * (uint32_t)k, s_t_saved[k]);
    s_t_swapped = 0;
}
/* build the variant of model m's group for palette pal; 0 = not possible (Driver 1's draw stays) */
static int c273t_build(int m, uint32_t pal) {
    uint32_t g = C273T_STRUCTS + 0x3Cu * (uint32_t)m, key[17];
    for (int k = 0; k < 15; k++) key[k] = rd(g + 4u * (uint32_t)k);
    key[14] = 0; key[15] = (uint32_t)m; key[16] = pal;
    if (s_t_m == m && !memcmp(key, s_t_key, sizeof key)) return s_t_hdr != 0;
    memcpy(s_t_key, key, sizeof key); s_t_m = m; s_t_hdr = 0;
    uint32_t cm = rd(0x800A1AB0u + 4u * (uint32_t)m);
    if (!cm) { fprintf(stdout, "driver.personal: C273T model %d: no clean model\n", m); return 0; }
    uint32_t nv = (uint32_t)(uint16_t)rdh(cm + 0xCu), vp = rd(cm + 0x10u);
    if (nv == 0u || nv > 255u || !vp) { fprintf(stdout, "driver.personal: C273T model %d: %u vertices / %08x\n", m, (unsigned)nv, (unsigned)vp); return 0; }
    uint32_t total = 0;
    for (int l = 0; l < 7; l++) { uint32_t n = key[2 * l]; if (n > 700u) { fprintf(stdout, "driver.personal: C273T model %d: list %d count %u\n", m, l, (unsigned)n); return 0; } total += n; }
    uint32_t need = 0x40u + 8u * nv + 24u * total + 64u;
    if (!s_t_mem) s_t_mem = psx_mod_alloc_guest_memory(0x2000u, 16u);   /* mod memory is tight: 8 KB (~4.8 KB used) */
    if (!s_t_mem || need > 0x2000u) { fprintf(stdout, "driver.personal: C273T model %d: memory %08x need %u\n", m, (unsigned)s_t_mem, (unsigned)need); return 0; }
    /* per-vertex normals: sum of the face normals of every entry (triangles: lists 0 / 4 / 8, quads: 2 / 6 / 10) */
    static double nx[256], ny[256], nz[256], px[256], py[256], pz[256];
    double cx = 0, cy = 0, cz = 0;
    for (uint32_t i = 0; i < nv; i++) {
        px[i] = rdh(vp + 8u * i); py[i] = rdh(vp + 8u * i + 2u); pz[i] = rdh(vp + 8u * i + 4u);
        cx += px[i]; cy += py[i]; cz += pz[i]; nx[i] = ny[i] = nz[i] = 0;
    }
    cx /= nv; cy /= nv; cz /= nv;
    for (int l = 0; l < 6; l++) {                        /* lists 0, 2, 4, 6, 8, 10 (12 = flat: skipped) */
        int quad = l & 1;
        uint32_t n = key[2 * l], e = key[2 * l + 1];
        for (uint32_t i = 0; i < n; i++) {
            uint32_t w0 = rd(e + 24u * i);
            int nvx = quad ? 4 : 3, ix[4] = { 0, 0, 0, 0 };
            for (int c = 0; c < nvx; c++) ix[c] = (int)((w0 >> (8 * c)) & 0xFFu);
            if (ix[0] >= (int)nv || ix[1] >= (int)nv || ix[2] >= (int)nv || (quad && ix[3] >= (int)nv)) continue;
            double ax = px[ix[1]] - px[ix[0]], ay = py[ix[1]] - py[ix[0]], az = pz[ix[1]] - pz[ix[0]];
            double bx = px[ix[2]] - px[ix[0]], by = py[ix[2]] - py[ix[0]], bz = pz[ix[2]] - pz[ix[0]];
            double fx = ay * bz - az * by, fy = az * bx - ax * bz, fz = ax * by - ay * bx;
            double mx = (px[ix[0]] + px[ix[1]] + px[ix[2]]) / 3 - cx, my = (py[ix[0]] + py[ix[1]] + py[ix[2]]) / 3 - cy,
                   mz = (pz[ix[0]] + pz[ix[1]] + pz[ix[2]]) / 3 - cz;
            if (fx * mx + fy * my + fz * mz < 0) { fx = -fx; fy = -fy; fz = -fz; }
            double len = sqrt(fx * fx + fy * fy + fz * fz);
            if (len < 1e-6) continue;
            for (int c = 0; c < nvx; c++) { nx[ix[c]] += fx / len; ny[ix[c]] += fy / len; nz[ix[c]] += fz / len; }
        }
    }
    uint32_t hdr = s_t_mem, nrm = s_t_mem + 0x40u, ent = nrm + 8u * nv;
    zero_guest(hdr, 0x40u);
    wrh(hdr + 0xAu, (uint16_t)nv); wr(hdr + 0x1Cu, nrm);
    for (uint32_t i = 0; i < nv; i++) {
        double len = sqrt(nx[i] * nx[i] + ny[i] * ny[i] + nz[i] * nz[i]);
        int16_t v[3] = { 0, -4096, 0 };
        if (len > 1e-6) { v[0] = (int16_t)lround(4096 * nx[i] / len); v[1] = (int16_t)lround(4096 * ny[i] / len); v[2] = (int16_t)lround(4096 * nz[i] / len); }
        wrh(nrm + 8u * i, (uint16_t)v[0]); wrh(nrm + 8u * i + 2u, (uint16_t)v[1]); wrh(nrm + 8u * i + 4u, (uint16_t)v[2]); wrh(nrm + 8u * i + 6u, 0);
    }
    /* variant: group slot 0 / 1 (FT3 / FT4 + plain), 2 / 3 empty, 4 / 5 env GT3 / GT4, 6 flat as is (group words 2 x slot) */
    uint32_t base = pal <= 1u ? 0x800BE9FCu + 0x10u : 0x800BE9FCu + 4u * ((pal - 2u) & 3u);
    uint32_t cnt[7] = { 0 }, ptr[7] = { 0 };
    for (int pass = 0; pass < 4; pass++) {               /* 0 plain tris, 1 plain quads, 2 env tris, 3 env quads */
        int quad = pass & 1, env = pass >= 2, slot = env ? (quad ? 5 : 4) : (quad ? 1 : 0);
        ptr[slot] = ent;
        for (int l = 0; l < 4; l++) {                    /* source group slots 0 / 1 (plain), 2 / 3 (palette) */
            if ((l & 1) != quad) continue;
            int pl = l >= 2;
            uint32_t n = key[2 * l], e = key[2 * l + 1];
            for (uint32_t i = 0; i < n; i++) {
                uint32_t q = e + 24u * i, w0 = rd(q), w1 = rd(q + 4u), w2 = rd(q + 8u);
                int gt = pl || w1 != 0u;
                if (gt != env) continue;
                for (uint32_t k = 0; k < 6u; k++) wr(ent + 4u * k, rd(q + 4u * k));
                if (env) {
                    wr(ent + 4u, quad ? w0 : (w0 & 0xFFFFFFu));
                    if (pl) wr(ent + 8u, (w2 & 0xFFFFu) | ((rd(base + 4u * (w2 >> 16)) & 0xFFFFu) << 16));
                }
                ent += 24u;
                cnt[slot]++;
            }
        }
    }
    cnt[6] = key[12]; ptr[6] = key[13];
    ptr[2] = ptr[3] = ptr[0];
    for (int l = 0; l < 7; l++) { s_t_grp[2 * l] = cnt[l]; s_t_grp[2 * l + 1] = ptr[l]; }
    s_t_hdr = hdr;
    if (logging()) fprintf(stdout, "driver.personal: C273T model %d palette %u: %u verts, env %u + %u, plain %u + %u\n", m,
                           (unsigned)pal, (unsigned)nv, (unsigned)cnt[4], (unsigned)cnt[5], (unsigned)cnt[0], (unsigned)cnt[1]);
    return 1;
}
static void c204_drawcar_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    c273t_restore();                                     /* C273T: model m's own group back for every other draw */
    if (!s_blk || !take_on() || !c204_enabled() || rd(s_blk) != C204_MAGIC) return;
    uint32_t f = rd(s_blk + (uint32_t)offsetof(Block, flags)), car = cpu->gpr[4];
    if (!(f & F_TAKEN) || (f & F_FOOT)) return;
    if (car == PARK_CAR && c803_on() && (f & F_PARKED) && cpu->gpr[5] == 0u && c273t_on() && rd(C273T_HDRW) != rd(0x800A1AB0u))
        wr(C273T_HDRW, rd(0x800A1AB0u));                 /* C803: car 24 (model 0): its env pass reads model 0's normals */
    if (car == 0u && c273t_on()) {
        int m = rds(s_blk + (uint32_t)offsetof(Block, take_m));
        uint32_t pal = rd(s_blk + (uint32_t)offsetof(Block, take_pal)) & 0xFFu;
        int cam2 = rdb(CAM_MODE) == 2u && rd(0x8009688Cu) == 0u;
        if (cam2 || m < 1 || m > 5 || !c273t_build(m, pal)) {
            if (rd(C273T_HDRW) != rd(0x800A1AB0u)) wr(C273T_HDRW, rd(0x800A1AB0u));   /* never a null header: model 0's */
        } else {
            for (int k = 0; k < 15; k++) s_t_saved[k] = rd(C273T_STRUCTS + 0x3Cu * (uint32_t)m + 4u * (uint32_t)k);
            for (int k = 0; k < 14; k++) wr(C273T_STRUCTS + 0x3Cu * (uint32_t)m + 4u * (uint32_t)k, s_t_grp[k]);
            s_t_swapped = 1;
            if (rd(C273T_HDRW) != s_t_hdr) wr(C273T_HDRW, s_t_hdr);
        }
    }
    if (car == 0u) {
        /* (p) Infrastructure #43: in the in-car view (camera mode 2, car 0 = the camera car) DrawCar returns before the
         * body / wheels: the palette word set here stayed on (runner c204_round3 MODE=cam: 3 after the frame) for every
         * draw up to the ped list. No body is drawn there, so no palette either. */
        if (rdb(CAM_MODE) == 2u && rd(0x8009688Cu) == 0u) { pal_off(); return; }
        if (!c226d_on()) copy_bytes(PANEL_PL, PANEL_AI, 0x96u);   /* C226d: DentCar writes 0x800B08B8 itself */
        wr(PALETTE_W, rd(s_blk + (uint32_t)offsetof(Block, take_pal)) & 0xFFu);
        s_pal_live = 1;
    } else if (car == PARK_CAR && (f & F_PARKED) && !c226d_on() && !c226b_on()) {
        /* (#32; off with C226b / C226d: car 24's near draw reads its AI bytes 0x800AF97A + 24 x 0x96 (DrawCar sets
         * 0x800972F0 to them for every car but 0), not 0x800B08B8, which now holds the taken car's live bytes) */
        copy_guest(PANEL_PL, s_blk + (uint32_t)offsetof(Block, own_panel), 260u);
    }
}
/* the palette word back to 0 once car 0's body is drawn (Driver 1's AI loop does the same after each car) */
static void pal_off(void) { if (s_pal_live) { wr(PALETTE_W, 0); s_pal_live = 0; } }
static void c204_wheels_entry(struct CPUState* cpu, uint32_t address) { (void)address; if (cpu->gpr[4] == 0u) { pal_off(); c273t_restore(); } }
/* C393 (Infrastructure #123, M2's start car = a taken palettised civilian: garbled windscreen / roof with C364 on, clean
 * with CHI_C364=0): C364's host body drawer emits car 0's body at the DrawCarWheels entry, i.e. AFTER c204_drawcar_entry's
 * C273T group swap + palette word and, depending on the hook order, after c204_wheels_entry has already restored the swap
 * and cleared the palette word: the palettised records were then drawn with their raw table-index CLUT fields (CLUT words
 * 10 / 105..130 / 175..190 = 5 x texture: VRAM rows 0..2, frame-buffer pixels). The drawer calls these around car 0's
 * body (CHI_C393, default ON since #123's window; =0 off): the same swap + palette word as c204_drawcar_entry, then restored. */
void chi_c204_body_begin(uint32_t car) {
    if (car != 0u || !s_blk || !take_on() || !c204_enabled() || rd(s_blk) != C204_MAGIC) return;
    uint32_t f = rd(s_blk + (uint32_t)offsetof(Block, flags));
    if (!(f & F_TAKEN) || (f & F_FOOT)) return;
    if (rdb(CAM_MODE) == 2u && rd(0x8009688Cu) == 0u) return;
    if (c273t_on() && !s_t_swapped) {
        int m = rds(s_blk + (uint32_t)offsetof(Block, take_m));
        uint32_t pal = rd(s_blk + (uint32_t)offsetof(Block, take_pal)) & 0xFFu;
        if (m >= 1 && m <= 5 && c273t_build(m, pal)) {
            for (int k = 0; k < 15; k++) s_t_saved[k] = rd(C273T_STRUCTS + 0x3Cu * (uint32_t)m + 4u * (uint32_t)k);
            for (int k = 0; k < 14; k++) wr(C273T_STRUCTS + 0x3Cu * (uint32_t)m + 4u * (uint32_t)k, s_t_grp[k]);
            s_t_swapped = 1;
            if (rd(C273T_HDRW) != s_t_hdr) wr(C273T_HDRW, s_t_hdr);
        }
    }
    wr(PALETTE_W, rd(s_blk + (uint32_t)offsetof(Block, take_pal)) & 0xFFu);
    s_pal_live = 1;
}
void chi_c204_body_end(uint32_t car) { if (car == 0u) { pal_off(); c273t_restore(); } }
static void c204_lowmodel_entry(struct CPUState* cpu, uint32_t address) { (void)address; if (cpu->gpr[31] != 0x8003AB9Cu) pal_off(); }

/* ---- 1c: Driver 2's 3D Tanner ----------------------------------------------------------------------------------
 * assets/tanner.tpk (package CHI_TANNER=1, tanner_asset.py from the player's Driver 2 disc) -> the skeleton of tanner_draw.c
 * (Driver 2 motion_c.c logic) -> textured polygons emitted into Driver 1's own primitive buffer / ordering table at the
 * entry of the pedestrian draw list FUN_8005DB30 (after the camera, inside the frame draw; Driver 2's DrawAllPedestrians
 * place), the way Driver 1's model emitters do it (0x80037C9C / 0x80037A04): OT index = mean of (SZ >> 3) per polygon,
 * colour = the frame's model colour word 0x800971A0 (Driver 1's day / night intensity = Driver 2's combointensity),
 * NCLIP > 0 drawn. Projection by the runtime's own GTE (gte_execute on the hook's CPU state, all GTE registers and the
 * GTE timing word restored afterwards: no guest-visible change besides the primitives). Texture: the 128 x 64 4-bit
 * TAN8F / TANFLIP3 block + 2 CLUT rows uploaded to a VRAM spot unused in all 8 cities (survey NOTES C204 1c), re-checked
 * every 64 draws. Without the TPK (no D2 disc / CHI_TANNER off) the Driver 1 pedestrian stand-in of 1a stays.
 * CHI_TANNER_3D=0: stand-in even with the TPK (test). Host-only (M8): the drawer; tanner_draw.c builds for mipsel. */
int chi_c642_mirr(void);   /* #215 C642 (driver_chicago.c c642_mirror.c): MIRROR in effect */
#define TPK_PATH      "mods/packages/driver.chicago/0.1.0/assets/tanner.tpk"
#define PED_DRAW_FN   0x8005DB30u
#define CAM_MATRIX    0x800BBE84u
#define CAM_POS       0x8008A8F0u
#define DRAW_DB       0x80097530u      /* -> {+0 free primitive pointer, +4 OT base, +8 buffer start} */
#define MODEL_COLOUR  0x800971A0u
#define OT_ENTRIES    4224
#define PRIM_RESERVE  0x5A00u          /* cars' and the HUD's share after the peds (NOTES: ~0x5A00 per frame) */
/* Tanner's VRAM spots per city (runner c204_vram survey 06.11.: 16 x 64 halfword blocks uniform in every sample of the
 * city's day + night runs): one block per texture (TAN8F, TANFLIP3; 64 x 64 4-bit each) at full width, or in Chicago (one
 * free 16 x 64 column only) both textures at half width side by side in one block. CLUTs: rows 240 / 241 at x 0 (under
 * the 240-line frame buffer; uniform in every city). Before the first upload the spot must still be uniform; if the game
 * ever writes into it later, Tanner switches to flat colours (no texture) for the rest of the level: never a fight over
 * VRAM the game uses. */
typedef struct TexSpot { int16_t x[2], y[2]; uint8_t half; } TexSpot;
/* (k) Infrastructure #41: full Tanner in Chicago. Chicago has one free 16 x 64 column (survey #28) -> before, both textures
 * shared it at half width. The rows under the first 512 x 240 frame buffer, y 240..253, x 16..319, are zero in every city
 * day / night (14 rows; 254 / 255 hold CLUTs): a texture there is stored as TEX_BANDS bands of 13 texture rows + 1 overlap
 * row (band b = rows 13b .. 13b + 13, 16 halfwords wide, side by side from x = STRIP_X + 80 k), and the drawer splits each
 * polygon along v = 13b (affine texturing: the pieces draw what the whole polygon would). Nothing of the game is moved.
 * TexSpot x = TEX_STRIP marks such a texture. PS1-native: the same clip in the guest drawer (M8). */
#define TEX_STRIP     (-1)
#define TEX_BANDS     5
#define BAND_ROWS     13
#define STRIP_X       64
#define STRIP_Y       240
static const TexSpot k_spot_d1 = { { 992, 1008 }, { 320, 320 }, 0 };          /* Miami / SF / LA / NY (+ Newtown) */
static const TexSpot k_spot_d2[4] = {
    { { 896, TEX_STRIP }, { 192, 240 }, 0 },                                    /* Chicago (CHI_C204_STRIP: both in the strip) */
    { { 832, 848 }, { 188, 192 }, 0 },                                          /* Havana */
    { { 640, 640 }, { 348, 412 }, 0 },                                          /* Las Vegas */
    { { 576, 576 }, { 356, 420 }, 0 } };                                        /* Rio */
#define CLUT_VX       0
#define CLUT_VY       240
extern int chi_c204_d2_city(void);

uint16_t* gpu_get_vram_ptr(void);
void gr_vram_transfer_in(int x, int y, int w, int h, const uint16_t* data);
void gpu_vram_dirty_mark_rows(uint32_t y0, uint32_t h);
uint16_t gpu_vram_peek(int x, int y);

static unsigned char* s_tpk_raw;
static C204Tpk s_tpk;
static int s_tpk_state;                /* 0 not tried, 1 loaded, -1 none (stand-in) */
static uint16_t s_tex_px[2][16 * 64], s_half_px[16 * 64], s_clut_px[2][16];
static uint16_t s_band_px[2][TEX_BANDS][16 * (BAND_ROWS + 1)];     /* (k) strip bands per texture */
/* C378 (Infrastructure #121): Jericho's three 16-texel textures (TPK JTEX) in the strip's free right part (one tpage, x 256..291),
 * 4-halfword bands: JERICOAT 5 bands at x 256, SIDEFACE 2 at 276, FRNTFACE 2 at 284; their CLUTs at (304, 240 + k - 2) */
#define JERI_STRIP_X  256
#define JERI_CLUT_X   304
static const int k_jeri_bx[3] = { 256, 276, 284 };
static int band_x(int k, int b) { return k >= 2 ? k_jeri_bx[k - 2] + 4 * b : STRIP_X + 80 * k + 16 * b; }
static int strip_on(void) {                                         /* CHI_C204_STRIP (runtime getenv) */
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_STRIP"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
/* C677 (#236): the guarded 12-row bands (see c677_emit) */
#define C677_ROWS     12
#define C677_BANDS    6
static int c677_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C677"); v = e && *e == '1'; } return v; }
static int c677_x(int k, int b) { return 16 + 96 * k + 16 * b; }
static uint16_t s_c677_px[2][C677_BANDS][16 * (C677_ROWS + 2)];
static uint32_t s_draws;
static TexSpot s_spot;
static int s_spot_key = -99, s_tex_state;      /* 0 not placed yet, 1 ours, -1 taken by the game (flat colours) */
static uint32_t s_flat[2][64][64];             /* flat colour per texel (fallback): RGB of the CLUT entry */

static void tpk_load(void) {
    if (s_tpk_state) return;
    s_tpk_state = -1;
    const char* e = getenv("CHI_TANNER_3D");
    if (e && *e == '0') return;
    FILE* f = fopen(TPK_PATH, "rb");
    if (!f) { fprintf(stdout, "driver.personal: C204 no %s: Driver 1 pedestrian stands in for Tanner\n", TPK_PATH); return; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > 8 && n < (1L << 20)) {
        s_tpk_raw = (unsigned char*)malloc((size_t)n);
        if (s_tpk_raw && fread(s_tpk_raw, 1, (size_t)n, f) == (size_t)n && c204t_parse(&s_tpk, s_tpk_raw, (unsigned)n)) {
            memcpy(s_clut_px[0], s_tpk.clut[0], 32); memcpy(s_clut_px[1], s_tpk.clut[1], 32);
            for (int t = 0; t < 2; t++)                 /* the 128 x 64 block -> one 64 x 64 texture each */
                for (int r = 0; r < 64; r++) memcpy(&s_tex_px[t][16 * r], s_tpk.texels + 64 * r + 32 * t, 32);
            for (int r = 0; r < 64; r++)                /* Chicago: both at half width (every 2nd texel) */
                for (int u = 0; u < 64; u++) {
                    int t = u >= 32, su = (u & 31) * 2;
                    int ix = (s_tpk.texels[64 * r + 32 * t + su / 2] >> ((su & 1) * 4)) & 15;
                    uint16_t* w = &s_half_px[16 * r + u / 4];
                    *w = (uint16_t)((*w & ~(15u << ((u & 3) * 4))) | ((unsigned)ix << ((u & 3) * 4)));
                }
            for (int t = 0; t < 2; t++)
                for (int r = 0; r < 64; r++)
                    for (int u = 0; u < 64; u++) {
                        int ix = (s_tpk.texels[64 * r + 32 * t + u / 2] >> ((u & 1) * 4)) & 15;
                        uint16_t c = s_clut_px[t][ix];
                        s_flat[t][r][u] = (uint32_t)((c & 31) << 3) | ((uint32_t)((c >> 5) & 31) << 11) | ((uint32_t)((c >> 10) & 31) << 19);
                    }
            s_tpk_state = 1;
        }
    }
    fclose(f);
    fprintf(stdout, "driver.personal: C204 Tanner %s (%ld bytes)\n", s_tpk_state == 1 ? "3D model loaded" : "TPK unreadable, stand-in", n);
}
static int tanner_3d(void) { return s_tpk_state == 1; }

static void vram_block(int x, int y, int w, int h, const uint16_t* px) {
    uint16_t* v = gpu_get_vram_ptr();
    if (!v || x < 0 || y < 0 || x + w > 1024 || y + h > 512) return;
    for (int r = 0; r < h; r++) memcpy(v + (size_t)(y + r) * 1024u + (size_t)x, px + (size_t)r * (size_t)w, (size_t)w * 2u);
    gpu_vram_dirty_mark_rows((uint32_t)y, (uint32_t)h);
    gr_vram_transfer_in(x, y, w, h, px);
}
static int block_is(int x, int y, int w, int h, const uint16_t* px) {   /* px NULL: uniform */
    uint16_t v0 = gpu_vram_peek(x, y);
    for (int i = 0; i < w * h; i += (px ? 7 : 1))
        if (gpu_vram_peek(x + i % w, y + i / w) != (px ? px[i] : v0)) return 0;
    return 1;
}
static int block_is_all(int x, int y, int w, int h, const uint16_t* px) {   /* C348: every texel */
    for (int i = 0; i < w * h; i++)
        if (gpu_vram_peek(x + i % w, y + i / w) != px[i]) return 0;
    return 1;
}
static int clut_ours(void) {
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 16; i++) if (gpu_vram_peek(CLUT_VX + i, CLUT_VY + k) != s_clut_px[k][i]) return 0;
    return 1;
}
/* per draw: pick the city's spot (new level / city), place the texture once (only into a still-uniform spot), re-check
 * every 64 draws; a spot the game wrote into -> flat colours for the rest of the level */
/* (k) CHI_C204_STRIP: a city spot the game uses / overwrote -> both textures go to the strip (full size) instead of flat
 * colours; 0 = already in the strip (or switch off): the caller falls back to flat colours */
static int test_clash(void) {                                       /* CHI_C204_TEST_CLASH=1 (test aid) */
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_TEST_CLASH"); v = e && *e == '1'; }
    return v;
}
static int to_strip(int x, int y) {
    if (!strip_on() || (s_spot.x[0] == TEX_STRIP && s_spot.x[1] == TEX_STRIP)) return 0;
    s_spot.x[0] = s_spot.x[1] = TEX_STRIP; s_spot.y[0] = s_spot.y[1] = STRIP_Y; s_spot.half = 0;
    s_tex_state = 0;
    fprintf(stdout, "driver.personal: C204 Tanner VRAM spot (%d,%d) used by the game: textures moved to the strip y 240\n", x, y);
    return 1;
}
/* C348 (Infrastructure #113 11.11., user probe 48 'Tanner's sprites striped after getting out, e.g. near the end of mission 1';
 * CHI_C348, runtime getenv, default ON since #113's window, =0 off): cause = the Driver 2 cities' Tanner spots (k_spot_d2) are free at the level start
 * but Driver 1's area streaming loads textures there later; while Tanner is in the car nothing is drawn and nothing checked,
 * and the check ran only every 64th draw on every 7th texel -> after getting out (M1 at Jones: Chicago area 3) up to 63
 * frames (~2 s) drew Tanner with the area's texels in his texture (white / black stripes), then the textures moved to the
 * strip. Runner c348_m1 (Vulkan SS2, probe-48 env): frame 0 after the exit striped, moved 0.5 s later. Fix: (a) in a Driver 2
 * city both textures go to the strip at once (y 240..253 under the frame buffer: zero in every city, never streamed; the
 * spot was abandoned in every logged D2 run anyway); (b) every draw compares every texel of the placed blocks + the CLUT
 * rows (not every 64th draw, every 7th texel): a cleared block is placed again, a used city spot moves to the strip, both
 * in the SAME draw (never one frame drawn from foreign texels); (c) flat colours are left again once the strip / CLUT
 * rows read clear (checked every 32 draws). PS1 (M8): (a) needs no check (the strip is free); (b) / (c) = StoreImage reads,
 * guest-codable, or just (a). */
static int c348_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C348"); v = !(e && *e == '0'); }   /* default ON since #113's window */
    return v;
}
static void tex_keep_once(void);
static void tex_keep(void) {
    tex_keep_once();
    if (c348_on() && s_tex_state == 0) tex_keep_once();   /* C348: moved / cleared in this draw -> placed in this draw */
}
static void tex_keep_once(void) {
    int key = chi_c204_d2_city();
    if (key != s_spot_key) {
        s_tex_state = 0;
        s_spot_key = key;
        s_spot = key >= 0 && key < 4 ? k_spot_d2[key] : k_spot_d1;
        if (!strip_on() && s_spot.x[1] == TEX_STRIP) {      /* CHI_C204_STRIP=0: before (k), Chicago at half width */
            s_spot.x[1] = s_spot.x[0]; s_spot.y[1] = s_spot.y[0]; s_spot.half = 1;
        }
        if (c348_on() && strip_on() && key >= 0 && key < 4) {   /* C348 (a): Driver 2 city -> the strip at once */
            s_spot.x[0] = s_spot.x[1] = TEX_STRIP; s_spot.y[0] = s_spot.y[1] = STRIP_Y; s_spot.half = 0;
        }
    }
    int nb = s_spot.half ? 1 : 2;
    /* blocks to place: a 16 x 64 column per texture, or TEX_BANDS 16 x 14 bands in the strip (k) */
    int bx[2 * 8], by[2 * 8], bh[2 * 8], n = 0;                     /* (C677: 6 bands per texture) */
    const uint16_t* bp[2 * 8];
    for (int k = 0; k < nb; k++) {
        if (s_spot.x[k] == TEX_STRIP && c677_on()) {   /* C677: 12-row bands + a guard row above and below */
            for (int b = 0; b < C677_BANDS; b++) {
                for (int r = 0; r < C677_ROWS + 2; r++) {
                    int src = C677_ROWS * b - 1 + r;
                    src = src < 0 ? 0 : src > 63 ? 63 : src;
                    memcpy(&s_c677_px[k][b][16 * r], &s_tex_px[k][16 * src], 32);
                }
                bx[n] = c677_x(k, b); by[n] = STRIP_Y; bh[n] = C677_ROWS + 2; bp[n++] = s_c677_px[k][b];
            }
        } else if (s_spot.x[k] == TEX_STRIP) {
            for (int b = 0; b < TEX_BANDS; b++) {
                for (int r = 0; r <= BAND_ROWS; r++) {
                    int src = BAND_ROWS * b + r;
                    if (src < 64) memcpy(&s_band_px[k][b][16 * r], &s_tex_px[k][16 * src], 32);
                    else memset(&s_band_px[k][b][16 * r], 0, 32);
                }
                bx[n] = band_x(k, b); by[n] = STRIP_Y; bh[n] = BAND_ROWS + 1; bp[n++] = s_band_px[k][b];
            }
        } else {
            bx[n] = s_spot.x[k]; by[n] = s_spot.y[k]; bh[n] = 64; bp[n++] = k == 0 && s_spot.half ? s_half_px : s_tex_px[k];
        }
    }
    if (s_tex_state == 0) {
        for (int k = 0; k < n; k++)
            if ((test_clash() && s_spot.x[0] != TEX_STRIP) ||    /* test aid: the city spot counts as used */
                (!block_is(bx[k], by[k], 16, bh[k], NULL) && !block_is(bx[k], by[k], 16, bh[k], bp[k]))) {
                if (to_strip(bx[k], by[k])) return;
                s_tex_state = -1;
                fprintf(stdout, "driver.personal: C204 Tanner VRAM spot (%d,%d) in use (city %d): flat colours\n", bx[k], by[k], key);
                return;
            }
        if (!clut_ours() && !(block_is(CLUT_VX, CLUT_VY, 16, 2, NULL))) {
            s_tex_state = -1;
            fprintf(stdout, "driver.personal: C204 Tanner CLUT rows in use: flat colours\n");
            return;
        }
        for (int k = 0; k < n; k++) vram_block(bx[k], by[k], 16, bh[k], bp[k]);
        vram_block(CLUT_VX, CLUT_VY, 16, 1, s_clut_px[0]);
        vram_block(CLUT_VX, CLUT_VY + 1, 16, 1, s_clut_px[1]);
        s_tex_state = 1;
        s_draws = 1;
        fprintf(stdout, "driver.personal: C204 Tanner texture uploaded (city %d: VRAM %d,%d%s%s)\n", key, s_spot.x[0], s_spot.y[0],
                s_spot.half ? ", half width" : "", s_spot.x[1] == TEX_STRIP ? ", second texture in the strip y 240, full size" : "");
        return;
    }
    if (c348_on()) {                                   /* C348 (b) / (c): every draw, every texel */
        if (s_tex_state < 0) {
            if ((s_draws++ & 31u) != 0u) return;
            for (int k = 0; k < n; k++)
                if (!block_is(bx[k], by[k], 16, bh[k], NULL) && !block_is_all(bx[k], by[k], 16, bh[k], bp[k])) return;
            if (!clut_ours() && !block_is(CLUT_VX, CLUT_VY, 16, 2, NULL)) return;
            s_tex_state = 0;
            fprintf(stdout, "driver.personal: C348 Tanner VRAM free again: textures placed again\n");
            return;
        }
        for (int k = 0; k < n; k++)
            if (!block_is_all(bx[k], by[k], 16, bh[k], bp[k])) {
                if (block_is(bx[k], by[k], 16, bh[k], NULL)) { s_tex_state = 0; return; }
                if (to_strip(bx[k], by[k])) return;
                s_tex_state = -1;
                fprintf(stdout, "driver.personal: C348 Tanner strip (%d,%d) written by the game: flat colours until it is free\n", bx[k], by[k]);
                return;
            }
        if (!clut_ours()) {
            s_tex_state = block_is(CLUT_VX, CLUT_VY, 16, 2, NULL) ? 0 : -1;
            if (s_tex_state < 0) fprintf(stdout, "driver.personal: C348 Tanner CLUT rows written by the game: flat colours until free\n");
        }
        return;
    }
    if (s_tex_state < 0 || (s_draws++ & 63u) != 0u) return;
    for (int k = 0; k < n; k++)
        if (!block_is(bx[k], by[k], 16, bh[k], bp[k])) {
            if (block_is(bx[k], by[k], 16, bh[k], NULL)) { s_tex_state = 0; return; }   /* cleared (reload): place again */
            if (to_strip(bx[k], by[k])) return;          /* (k) the game wrote there: move to the strip */
            s_tex_state = -1;                           /* the game wrote there: leave it alone */
            fprintf(stdout, "driver.personal: C204 Tanner VRAM spot (%d,%d) overwritten by the game: flat colours\n", bx[k], by[k]);
            return;
        }
    if (!clut_ours()) { s_tex_state = -1; fprintf(stdout, "driver.personal: C204 Tanner CLUT rows overwritten: flat colours\n"); }
}

static C204TPose s_pose;
/* C378: Jericho's textures + CLUTs into the strip (y 240..253, x 256..291 / CLUTs (304, 240..242): zero in every city, never
 * streamed; Tanner's bands use x 64..223). Placed once per level when a Jericho puppet is drawn, re-checked every 32 draws
 * (a block the game wrote = no Jericho textures: his parts are skipped, as Tanner's flat fallback would be wrong) */
static uint16_t s_jband[3][TEX_BANDS][4 * (BAND_ROWS + 1)], s_jclut[3][16];
static int s_jeri_state, s_jeri_key = -99;
static uint32_t s_jeri_n;
static int jeri_place(void) {
    int key = s_spot_key;
    if (key != s_jeri_key) { s_jeri_key = key; s_jeri_state = 0; }
    if (!strip_on() || s_jeri_state < 0) return 0;
    int nb[3];
    for (int k = 0; k < 3; k++) {
        nb[k] = (s_tpk.jh[k] + BAND_ROWS - 1) / BAND_ROWS;
        if (nb[k] > TEX_BANDS) nb[k] = TEX_BANDS;
    }
    if (s_jeri_state == 0) {
        for (int k = 0; k < 3; k++) {
            for (int b = 0; b < nb[k]; b++)
                for (int r = 0; r <= BAND_ROWS; r++) {
                    int src = BAND_ROWS * b + r;
                    for (int w = 0; w < 4; w++)
                        s_jband[k][b][4 * r + w] = src < s_tpk.jh[k] ? (uint16_t)(s_tpk.jtex[k][8 * src + 2 * w] | s_tpk.jtex[k][8 * src + 2 * w + 1] << 8) : 0u;
                }
            for (int i = 0; i < 16; i++) s_jclut[k][i] = (uint16_t)(s_tpk.jclut[k][2 * i] | s_tpk.jclut[k][2 * i + 1] << 8);
        }
        for (int k = 0; k < 3; k++) {
            for (int b = 0; b < nb[k]; b++)
                if (!block_is(band_x(2 + k, b), STRIP_Y, 4, BAND_ROWS + 1, NULL) && !block_is_all(band_x(2 + k, b), STRIP_Y, 4, BAND_ROWS + 1, s_jband[k][b])) {
                    s_jeri_state = -1;
                    fprintf(stdout, "driver.personal: C378 Jericho strip (%d,%d) in use: Tanner's parts\n", band_x(2 + k, b), STRIP_Y);
                    return 0;
                }
            if (!block_is(JERI_CLUT_X, CLUT_VY + k, 16, 1, NULL) && !block_is_all(JERI_CLUT_X, CLUT_VY + k, 16, 1, s_jclut[k])) {
                s_jeri_state = -1;
                fprintf(stdout, "driver.personal: C378 Jericho CLUT row %d in use: Tanner's parts\n", CLUT_VY + k);
                return 0;
            }
        }
        for (int k = 0; k < 3; k++) {
            for (int b = 0; b < nb[k]; b++) vram_block(band_x(2 + k, b), STRIP_Y, 4, BAND_ROWS + 1, s_jband[k][b]);
            vram_block(JERI_CLUT_X, CLUT_VY + k, 16, 1, s_jclut[k]);
        }
        s_jeri_state = 1; s_jeri_n = 0;
        fprintf(stdout, "driver.personal: C378 Jericho textures placed in the strip (x %d..%d, CLUTs %d,%d..%d)\n", JERI_STRIP_X,
                k_jeri_bx[2] + 4 * nb[2] - 1, JERI_CLUT_X, CLUT_VY, CLUT_VY + 2);
        return 1;
    }
    if ((s_jeri_n++ & 31u) == 0u)                            /* (the game cleared / reused it: place again / give up) */
        for (int k = 0; k < 3; k++)
            for (int b = 0; b < nb[k]; b++)
                if (!block_is_all(band_x(2 + k, b), STRIP_Y, 4, BAND_ROWS + 1, s_jband[k][b])) { s_jeri_state = 0; return jeri_place(); }
    return 1;
}
static int16_t s_sx[C204T_MAXVERT], s_sy[C204T_MAXVERT];
static int32_t s_sz[C204T_MAXVERT];

/* Driver 2 keeps the motion of the last SetupPedMotionData: STOPPING (no setup) still shows WALK */
static int tanner_motion(const C204Tanner* t) {
    if (t->action < C204T_MOTIONS) return t->action;
    return t->action == C204_STOPPING ? C204_WALK : C204_BACK;
}

/* (k) one polygon of a strip texture: clipped per band (v in [13b, 13b + 13]), each piece fanned into POLY_FT3s with the
 * band's tpage / u offset. xs / ys screen, us / vs texture-local (0..63), n cyclic vertices. Returns primitives written,
 * -1 = the primitive buffer is full. */
/* (s) Infrastructure #41 (CHI_C204_PGXP=1, runtime, default off): with the GPU renderer + PGXP on, the world's vertices are
 * sub-pixel (and carry depth for perspective texturing) while Tanner's host-written primitives were plain integer screen
 * words: snapped / affine next to everything else. The runtime's GTE keeps a precise shadow of each RTPT result; the drawer
 * copies it into the RAM shadow of every vertex word it writes (as a guest SWC2 store would), so the GPU reads Tanner like
 * Driver 2's own RenderModel output (RTPT + stsxy). Rendering only (no guest state). */
void pgxp_store_gte_reg(uint32_t addr, uint8_t reg);
int  pgxp_enabled(void);
void pgxp_test_seed_gte_sxy(uint32_t index, uint32_t packed, int32_t x16, int32_t y16, uint16_t z, int valid);
void pgxp_test_get_gte_sxy(uint32_t index, uint32_t* packed, int32_t* x16, int32_t* y16, uint16_t* z, uint8_t* valid);
static int c204_pgxp_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_PGXP"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v && pgxp_enabled();
}
static int32_t s_px16[C204T_MAXVERT], s_py16[C204T_MAXVERT];
static uint16_t s_pz[C204T_MAXVERT];
static uint8_t s_pok[C204T_MAXVERT];
static int s_pgxp_live, s_pgxp_tags;
static void pgxp_tag(uint32_t addr, uint32_t xyword, int32_t x16, int32_t y16, uint16_t z) {
    pgxp_test_seed_gte_sxy(0, xyword, x16, y16, z, 1);
    pgxp_store_gte_reg(addr, 12);
    s_pgxp_tags++;
}
typedef struct BandV { float x, y, u, v, z; int precise; } BandV;
static int band_clip(const BandV* in, int n, float lim, int keep_ge, BandV* out) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const BandV* a = &in[i]; const BandV* c = &in[(i + 1) % n];
        int ia = keep_ge ? a->v >= lim : a->v <= lim, ic = keep_ge ? c->v >= lim : c->v <= lim;
        if (ia) out[m++] = *a;
        if (ia != ic) {
            float t = (lim - a->v) / (c->v - a->v);
            BandV r = { a->x + t * (c->x - a->x), a->y + t * (c->y - a->y), a->u + t * (c->u - a->u), lim,
                        a->z + t * (c->z - a->z), a->precise && c->precise };
            out[m++] = r;
        }
    }
    return m;
}
static int emit_banded(uint32_t* pptr, uint32_t limit, uint32_t ots, uint32_t colour, uint16_t clut, int k,
                       const BandV* poly, int n) {
    int prims = 0;
    for (int b = 0; b < TEX_BANDS; b++) {
        float lo = (float)(BAND_ROWS * b), hi = lo + (float)BAND_ROWS;
        BandV t1[8], t2[10];
        int m = band_clip(poly, n, lo, 1, t1);
        if (m < 3) continue;
        m = band_clip(t1, m, hi, 0, t2);
        if (m < 3) continue;
        int bx = band_x(k, b);
        uint16_t tpage = (uint16_t)(((STRIP_Y >> 8) & 1) << 4 | (bx >> 6));
        int u0 = (bx & 63) * 4;
        for (int j = 1; j + 1 < m; j++) {
            if (*pptr + 32u > limit) return -1;
            const BandV* tv[3] = { &t2[0], &t2[j], &t2[j + 1] };
            uint32_t xy[3], uv[3];
            for (int q = 0; q < 3; q++) {
                int x = (int)floorf(tv[q]->x), y = (int)floorf(tv[q]->y);   /* floor: = the precise value's integer part */
                int u = (int)lrintf(tv[q]->u), v = (int)lrintf(tv[q]->v - lo);
                if (u < 0) u = 0;
                if (u > (k >= 2 ? 15 : 63)) u = k >= 2 ? 15 : 63;
                if (v < 0) v = 0;
                if (v > BAND_ROWS) v = BAND_ROWS;
                xy[q] = (uint16_t)x | ((uint32_t)(uint16_t)y << 16);
                uv[q] = (uint32_t)((u0 + u) | ((STRIP_Y + v) << 8));
            }
            uint32_t ptr = *pptr;
            wr(ptr + 4u, colour | 0x24000000u);
            wr(ptr + 8u, xy[0]); wr(ptr + 12u, uv[0] | ((uint32_t)clut << 16));
            wr(ptr + 16u, xy[1]); wr(ptr + 20u, uv[1] | ((uint32_t)tpage << 16));
            wr(ptr + 24u, xy[2]); wr(ptr + 28u, uv[2]);
            if (s_pgxp_live)
                for (int q = 0; q < 3; q++)
                    if (tv[q]->precise)
                        pgxp_tag(ptr + 8u + 8u * (uint32_t)q, xy[q], (int32_t)lrintf(tv[q]->x * 65536.0f),
                                 (int32_t)lrintf(tv[q]->y * 65536.0f), (uint16_t)lrintf(tv[q]->z));
            uint32_t link = rd(ots);
            wr(ptr, (7u << 24) | (link & 0xFFFFFFu));
            wr(ots, (link & 0xFF000000u) | (ptr & 0xFFFFFFu));
            *pptr = ptr + 32u;
            prims++;
        }
    }
    return prims;
}

/* C677 (Infrastructure #236 26.11., user probe 61: 'Tanner shows gaps between his parts, lines and see-through bits'; CHI_C677=1
 * on, runtime getenv, default OFF). In the Driver 2 cities both Tanner textures live in the strip (C348 (a)) and every polygon
 * was cut at v = 13b (emit_banded). Three faults of that cut, none in Driver 2 (one POLY_FT4 per polygon, plot.c
 * PlotModelSubdivNxN):
 *  (1) a quad was clipped as one 4-gon and re-fanned from its first clip vertex: the GPU maps a POLY_FT4 as the triangles
 *      (v0, v1, v3) + (v1, v3, v2) (prim order 0 1 2 / 1 2 3), the fan used other diagonals -> the texture jumps along the
 *      band lines ('lines');
 *  (2) a band held 13 rows + 1 row below, nothing above: any sample a hair above the cut (sub-pixel / PGXP / perspective
 *      interpolation, supersampling) read the row above the band = frame-buffer row 239 or the band's neighbour -> 'see-through
 *      bits' and dark specks on the cut lines;
 *  (3) with PGXP + perspective texturing the cut point was placed linearly in screen space, while the GPU interpolates the
 *      texture perspective-correctly: the pieces did not meet the texture at the same v ('gaps').
 * Fix: each quad is split into the GPU's own two triangles first; bands are 12 texture rows with a guard row above and below
 * (14 VRAM rows: texture rows 12b-1 .. 12b+12, clamped), 6 per texture at x 16 + 96k + 16b (y 240..253: zero in every
 * city, below the C204 (t) shadow area x 256 and C378's Jericho x 256..291); a triangle whose v range fits one band's 14
 * rows is drawn uncut; a cut point on a PGXP-precise edge is placed where the PERSPECTIVE-correct v reaches the cut (1 / z
 * weights) and its u / depth follow the same weights. PS1 (M8): the same clipper in the guest drawer (integer form). */
static int s_c677_tris, s_c677_cut;
static int c677_clip(const BandV* in, int n, float lim, int keep_ge, BandV* out) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const BandV* a = &in[i]; const BandV* c = &in[(i + 1) % n];
        int ia = keep_ge ? a->v >= lim : a->v <= lim, ic = keep_ge ? c->v >= lim : c->v <= lim;
        if (ia) out[m++] = *a;
        if (ia != ic) {
            float t = (lim - a->v) / (c->v - a->v);
            BandV r;
            if (a->precise && c->precise && a->z > 0.5f && c->z > 0.5f) {   /* perspective-correct cut: v(s) = lim with 1/z weights */
                float wa = (a->v - lim) / a->z, wc = (c->v - lim) / c->z;
                float s = wa / (wa - wc), ia2 = (1.0f - s) / a->z, ic2 = s / c->z;
                r.x = a->x + s * (c->x - a->x); r.y = a->y + s * (c->y - a->y);
                r.u = ((1.0f - s) * a->u / a->z + s * c->u / c->z) / (ia2 + ic2);
                r.z = 1.0f / (ia2 + ic2);
                r.precise = 1;
            } else {
                r.x = a->x + t * (c->x - a->x); r.y = a->y + t * (c->y - a->y); r.u = a->u + t * (c->u - a->u);
                r.z = a->z + t * (c->z - a->z); r.precise = 0;
            }
            r.v = lim;
            out[m++] = r;
        }
    }
    return m;
}
static int c677_emit_piece(uint32_t* pptr, uint32_t limit, uint32_t ots, uint32_t colour, uint16_t clut, int k, int b,
                           const BandV* pc, int m) {
    int prims = 0, bx = c677_x(k, b);
    uint16_t tpage = (uint16_t)(((STRIP_Y >> 8) & 1) << 4 | (bx >> 6));
    int u0 = (bx & 63) * 4;
    float vbase = (float)(C677_ROWS * b - 1);                       /* VRAM row 0 of the band = texture row 12b - 1 */
    for (int j = 1; j + 1 < m; j++) {
        if (*pptr + 32u > limit) return -1;
        const BandV* tv[3] = { &pc[0], &pc[j], &pc[j + 1] };
        uint32_t xy[3], uv[3];
        for (int q = 0; q < 3; q++) {
            int x = (int)floorf(tv[q]->x), y = (int)floorf(tv[q]->y);
            int u = (int)lrintf(tv[q]->u), v = (int)lrintf(tv[q]->v - vbase);
            if (u < 0) u = 0;
            if (u > 63) u = 63;
            if (v < 0) v = 0;
            if (v > C677_ROWS + 1) v = C677_ROWS + 1;
            xy[q] = (uint16_t)x | ((uint32_t)(uint16_t)y << 16);
            uv[q] = (uint32_t)((u0 + u) | ((STRIP_Y + v) << 8));
        }
        uint32_t ptr = *pptr;
        wr(ptr + 4u, colour | 0x24000000u);
        wr(ptr + 8u, xy[0]); wr(ptr + 12u, uv[0] | ((uint32_t)clut << 16));
        wr(ptr + 16u, xy[1]); wr(ptr + 20u, uv[1] | ((uint32_t)tpage << 16));
        wr(ptr + 24u, xy[2]); wr(ptr + 28u, uv[2]);
        if (s_pgxp_live)
            for (int q = 0; q < 3; q++)
                if (tv[q]->precise)
                    pgxp_tag(ptr + 8u + 8u * (uint32_t)q, xy[q], (int32_t)lrintf(tv[q]->x * 65536.0f),
                             (int32_t)lrintf(tv[q]->y * 65536.0f), (uint16_t)lrintf(tv[q]->z));
        uint32_t link = rd(ots);
        wr(ptr, (7u << 24) | (link & 0xFFFFFFu));
        wr(ots, (link & 0xFF000000u) | (ptr & 0xFFFFFFu));
        *pptr = ptr + 32u;
        prims++;
    }
    return prims;
}
static int c677_emit(uint32_t* pptr, uint32_t limit, uint32_t ots, uint32_t colour, uint16_t clut, int k, const BandV* poly, int n) {
    static const int tri_q[2][3] = { { 0, 1, 3 }, { 1, 2, 3 } };     /* the GPU's POLY_FT4 triangles in model order */
    static const int tri_t[1][3] = { { 0, 1, 2 } };
    int prims = 0;
    for (int t = 0; t < (n == 4 ? 2 : 1); t++) {
        BandV tri[3];
        for (int q = 0; q < 3; q++) tri[q] = poly[n == 4 ? tri_q[t][q] : tri_t[0][q]];
        float vmin = tri[0].v, vmax = tri[0].v;
        for (int q = 1; q < 3; q++) { if (tri[q].v < vmin) vmin = tri[q].v; if (tri[q].v > vmax) vmax = tri[q].v; }
        s_c677_tris++;
        int b0 = (int)floorf(vmin / (float)C677_ROWS);              /* inside one band's core rows (guards kept for the slop)? */
        if (b0 >= C677_BANDS) b0 = C677_BANDS - 1;
        if (b0 >= 0 && vmax <= (float)(C677_ROWS * b0 + C677_ROWS)) {
            int r = c677_emit_piece(pptr, limit, ots, colour, clut, k, b0, tri, 3);
            if (r < 0) return -1;
            prims += r;
            continue;
        }
        s_c677_cut++;
        for (int b = 0; b < C677_BANDS; b++) {
            float lo = (float)(C677_ROWS * b), hi = lo + (float)C677_ROWS;
            if (vmax <= lo || vmin >= hi) continue;
            BandV t1[8], t2[10];
            int m = b == 0 ? (memcpy(t1, tri, sizeof tri), 3) : c677_clip(tri, 3, lo, 1, t1);
            if (m < 3) continue;
            if (b < C677_BANDS - 1) m = c677_clip(t1, m, hi, 0, t2);
            else { memcpy(t2, t1, sizeof(BandV) * (size_t)m); }
            if (m < 3) continue;
            int r = c677_emit_piece(pptr, limit, ots, colour, clut, k, b, t2, m);
            if (r < 0) return -1;
            prims += r;
        }
    }
    return prims;
}

/* ---- (t) Driver 2's TannerShadow (Infrastructure #48; CHI_C204_SHADOW=1, runtime getenv, default on since C262, =0 off) ---------------
 * Driver 2 motion_c.c DrawTanner -> TannerShadow (InitTannerShadow; newShowTanner -> DrawSprite / DrawBodySprite with
 * bDoingShadow): Tanner's limbs are drawn again as CARSHAD sprites (additive semi-transparency, colour 254) seen from a
 * camera at the sun (night: the moon) into a black-cleared 64 x 128 15-bit window in VRAM (geometry offset 32, 60, screen
 * distance 200), and the window is laid on the ground under him as ONE semi-transparent POLY_FT4 (abr 0, brightness 32 by
 * day, 12 at night) 256 wide, 360 long (-320..40 along the light), turned away from the light, depth z - 20. Driver 2 uses
 * the same sun / moon vector in all four cities (sky.c sun_position / moon_position) and draws the shadow day and night
 * (only the brightness changes; no fade, no size change); Driver 1's own sun vector is the same (-32000, -11000, -5000).
 * It is drawn whenever Tanner is (also in the eyes view: newShowTanner draws the shadow sprites even in cameraView 2).
 *
 * VRAM: no 64 x 128 block is free in every city (C204 1c / C177 surveys: Chicago has no free 32 x 64 block at all). The
 * window is therefore rendered in bands into ONE 64 x 14 area of the free rows under the first frame buffer (x 256..319,
 * y 240..253; #41's STRIP textures use x 64..223): per band the draw area / offset move (E3 / E4 / E5) so that window rows
 * 13b..13b+13 land there, the area is cleared (TILE, black), the sprites are drawn, the frame's draw environment is
 * restored (+ GP0 01 texture-cache flush, as the PS1 needs before sampling freshly drawn texels), and the piece of the
 * ground quad that samples those rows is drawn. All bands sit in ONE ordering-table slot (the quad's), in that order, so
 * each band is used before the next one overwrites the area: the picture is Driver 2's single window, no game content
 * moved. The ground quad is cut across the light direction in 3D (it is axis-aligned in its own space), so every piece is
 * a POLY_FT4 and the PGXP / perspective path sees exact vertices.
 * Units: the window pass runs in Driver 2 units (joints / 1.32) with Driver 2's numbers; the ground quad and the depth
 * bias are x 1.32 (C210 rule) and x the C210 Tanner scale. Driver 1 draws the OT under the OTHER buffer's DRAWENV
 * (FUN_800513D4: PutDrawEnv(new draw_buffer) then DrawOTag(the OT just built)): the restore uses *(0x80097524) + 0x10.
 * Rendering only: no guest state besides the primitive pointer (replays unchanged). PS1-native: the same packets from a
 * guest drawer (M8); host-only now (the drawer). */
#define SH_X          256              /* the band area in VRAM (15-bit tpage x 4) */
#define SH_Y          240
#define SH_W          64
#define SH_ROWS       14               /* VRAM rows per band */
#define SH_STEP       13               /* window rows per band (+ 1 overlap row) */
#define SH_VMAX       109              /* window rows the ground quad samples: TSHADOW (0,128 256x128) v 128 .. 255 - 18 */
#define SH_TPAGE      0x104u           /* 15-bit, abr 0, x 256, y 0 */
#define DB_OTHER      0x80097524u      /* the other draw buffer struct (its DRAWENV at +0x10 draws this frame's OT) */
#define CARSHAD_PRIM  0x800A216Cu      /* Driver 1's car shadow POLY_FT4s (CARSHAD tpage / CLUT / uv), 0x28 per car */
extern int chi_c204_night(void);      /* driver_chicago.c: Driver 2 slot night variant / Driver 1 night flag */
static const int16_t k_sun[3] = { -32000, -11000, -5000 }, k_moon[3] = { -32000, -11500, -18000 };
/* Driver 2 MainPed[bone] { cWidth, cAdj } */
static const uint8_t k_cwidth[C204T_BONES] = { 0, 1, 17, 6, 8, 6, 8, 7, 3, 6, 8, 7, 3, 1, 6, 13, 11, 6, 6, 13, 11, 6, 2 };
static const uint8_t k_cadj[C204T_BONES] = { 68, 68, 36, 68, 22, 68, 36, 68, 244, 68, 36, 68, 244, 68, 68, 100, 244, 63, 68, 100, 244, 63, 68 };

static int shadow_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_SHADOW"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
/* C716 (Infrastructure #263, user probe 62 'standing Tanner wobbles'; CHI_C716=1, runtime getenv, default OFF): Tanner's
 * primitives are identical frame to frame (pose / screen hashes, runner i263_fp + CHI_C716_LOG) and the native frame is
 * steady; only the upscaled Vulkan picture alternated between a bold / spiky and a thin Tanner. Cause: the band packets
 * set the band's draw area as E3 (top-left 256,240) THEN E4. The renderer sees each command on its own: in frames drawn
 * into the lower buffer (y 256..495) E3 (256,240) + the frame's old E4 (511,495) = a 255 x 255 'frame-sized' area at a new
 * origin = its C648 frame-flip test (vkb_set_draw_area): coverage cleared + edge table renewed mid-frame, then again at the
 * restore -> Tanner's C547 seam-grown copies (PSX_C547_SEAM / PSX_C648_COVER, probe run_env) pass over the already drawn
 * ground = a bolder Tanner with spikes at sharp corners every other frame (upper-buffer frames: E3 + old E4 is empty ->
 * no flip -> thin). Fix: E4 before E3 when entering the band (the restore already sends E3 first): no intermediate area
 * is frame-sized at a new origin in either buffer. Same GPU state on a PS1 (E3 / E4 order is free). */
static int c716_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C716"); v = e && *e == '1'; } return v; }
static int s_sh_state;                 /* 0 not checked this level, 1 band area ok, -1 not usable (in use by the game) */
static int s_sh_used;                  /* the band area holds our pixels (since the last clear) */
static int s_sh_tex_ok;                /* CARSHAD: 0 not looked up this level, 1 found, -1 none */
static uint32_t s_sh_uv[4];            /* Driver 2 shadowuv corners 0..3 as uv words (u | v << 8) */
static uint16_t s_sh_clut, s_sh_tpage;
static int s_sh_bands, s_sh_sprites, s_sh_slot, s_sh_night;   /* last frame (log) */

static int sh_ratan2(int y, int x) { return (int)lrint(atan2((double)y, (double)x) * 2048.0 / 3.14159265358979323846); }
static int sh_sin(int a) { return s_rcs[(a & 4095) * 2]; }
static int sh_cos(int a) { return s_rcs[(a & 4095) * 2 + 1]; }
static int sh_fixedh(int64_t a) { return (int)((a + 2048) >> 12); }

typedef struct ShCam { int16_t m[9]; int off[3]; int ay, tangle; } ShCam;
/* TannerShadow's light camera: position = ped + light x 90 >> 12, PointAtTarget(ped), BuildWorldMatrix (NTSC aspect =
 * identity): RotMatrixY(ay), RotMatrixZ(0), RotMatrixX(ax), each premultiplied -> Rx . Ry. */
static void sh_cam(const int16_t* L, ShCam* c) {
    for (int i = 0; i < 3; i++) c->off[i] = (L[i] * 90) >> 12;
    int dx = -c->off[0], dy = -c->off[1], dz = -c->off[2];
    int d = (int)sqrt((double)dx * dx + (double)dz * dz);
    int ax = (1024 - sh_ratan2(d, dy)) & 0xFFF, ay = (-sh_ratan2(dx, dz)) & 0xFFF;
    int sx = sh_sin(ax), cx = sh_cos(ax), sy = sh_sin(ay), cy = sh_cos(ay);
    c->m[0] = (int16_t)cy;                   c->m[1] = 0;            c->m[2] = (int16_t)sy;
    c->m[3] = (int16_t)((sx * sy) >> 12);    c->m[4] = (int16_t)cx;  c->m[5] = (int16_t)(-((sx * cy) >> 12));
    c->m[6] = (int16_t)(-((cx * sy) >> 12)); c->m[7] = (int16_t)sx;  c->m[8] = (int16_t)((cx * cy) >> 12);
    c->ay = ay;
    c->tangle = sh_ratan2(-L[0], L[2]);
}
/* Driver 1's car shadow primitive holds Driver 2's CARSHAD (InitShadow: shadowuv = the texture's corners: u0 / u2 left,
 * u1 / u3 right, v0 / v1 top, v2 / v3 bottom; Rio (Driver 2 GameLevel 3): top + 1). */
static int sh_find_carshad(void) {
    for (uint32_t c = 0; c < 24u; c++) {
        uint32_t p = CARSHAD_PRIM + 0x28u * c, code = rd(p + 4u) >> 24;
        if ((code & 0xFCu) != 0x2Cu) continue;
        uint32_t w3 = rd(p + 12u), w5 = rd(p + 20u);
        uint16_t clut = (uint16_t)(w3 >> 16), tpage = (uint16_t)(w5 >> 16);
        if (!clut || !tpage) continue;
        int umin = 255, umax = 0, vmin = 255, vmax = 0;
        static const uint32_t uvo[4] = { 12u, 20u, 28u, 36u };
        for (int k = 0; k < 4; k++) {
            uint32_t uv = rd(p + uvo[k]);
            int u = (int)(uv & 0xFFu), v = (int)((uv >> 8) & 0xFFu);
            if (u < umin) umin = u;
            if (u > umax) umax = u;
            if (v < vmin) vmin = v;
            if (v > vmax) vmax = v;
        }
        if (umax <= umin || vmax <= vmin) continue;
        int top = vmin + (chi_c204_d2_city() == 3 ? 1 : 0);
        s_sh_uv[0] = (uint32_t)(umin | top << 8);  s_sh_uv[1] = (uint32_t)(umax | top << 8);
        s_sh_uv[2] = (uint32_t)(umin | vmax << 8); s_sh_uv[3] = (uint32_t)(umax | vmax << 8);
        s_sh_clut = clut;
        s_sh_tpage = (uint16_t)((tpage & ~0x60u) | 0x20u);   /* texture_pages[page] | 0x20: additive */
        fprintf(stdout, "driver.personal: C204 shadow: CARSHAD from car %u's shadow (tpage %04x clut %04x, u %d..%d v %d..%d)\n",
                (unsigned)c, tpage, clut, umin, umax, vmin, vmax);
        return 1;
    }
    return 0;
}
static int sh_area_check(void) {
    if (s_sh_state) return s_sh_state > 0;
    if (!s_sh_used && !block_is(SH_X, SH_Y, SH_W, SH_ROWS, NULL)) {
        s_sh_state = -1;
        fprintf(stdout, "driver.personal: C204 shadow: VRAM %d,%d 64 x 14 in use (city %d): no shadow in this level\n",
                SH_X, SH_Y, chi_c204_d2_city());
        return 0;
    }
    s_sh_state = 1;
    return 1;
}
static void sh_level_start(void) {
    s_sh_state = 0; s_sh_tex_ok = 0;
    if (s_sh_used) {                     /* leave the rows as the game had them (zero) */
        static const uint16_t z[SH_W * SH_ROWS];
        vram_block(SH_X, SH_Y, SH_W, SH_ROWS, z);
        s_sh_used = 0;
    }
}
/* the frame's draw environment words (E2 texture window, E3 / E4 draw area, E5 offset) of the DRAWENV that draws this OT */
static int sh_env_words(uint32_t* w) {
    uint32_t db = rd(DRAW_DB), other = rd(DB_OTHER);
    uint32_t env = ((other & 0x1FFFFFFFu) >= 0x10000u && other != db ? other : db) + 0x10u;
    int cx = rdh(env), cy = rdh(env + 2u), cw = rdh(env + 4u), ch = rdh(env + 6u), ox = rdh(env + 8u), oy = rdh(env + 10u);
    int tx = rdh(env + 12u), ty = rdh(env + 14u), tw = rdh(env + 16u), th = rdh(env + 18u);
    if (cw <= 0 || ch <= 0 || cw > 1024 || ch > 512) return 0;
    w[0] = 0xE2000000u | ((tw || th) ? ((uint32_t)((ty >> 3) & 31) << 15) | ((uint32_t)((tx >> 3) & 31) << 10)
                                       | ((uint32_t)(((-th) >> 3) & 31) << 5) | (uint32_t)(((-tw) >> 3) & 31) : 0u);
    w[1] = 0xE3000000u | ((uint32_t)(cy & 0x3FF) << 10) | (uint32_t)(cx & 0x3FF);
    w[2] = 0xE4000000u | ((uint32_t)((cy + ch - 1) & 0x3FF) << 10) | (uint32_t)((cx + cw - 1) & 0x3FF);
    w[3] = 0xE5000000u | ((uint32_t)(oy & 0x7FF) << 11) | (uint32_t)(ox & 0x7FF);
    return 1;
}

typedef struct ShSpr { int x[4], y[4], ymin, ymax; } ShSpr;
/* Draws the shadow. s_pose = this frame's pose (offsets x 1.32 from the ped point, y down, BEFORE the C210 scale); m = the
 * camera matrix. Returns the primitives written (log), -1 = not drawn. GTE registers / timing restored. */
static int sh_draw(struct CPUState* cpu, const C204Tanner* t, const int16_t* m, uint32_t* pptr, uint32_t limit, uint32_t ot) {
    if (!sh_area_check()) return -1;
    if (!s_sh_tex_ok) {
        s_sh_tex_ok = sh_find_carshad() ? 1 : -1;
        if (s_sh_tex_ok < 0) fprintf(stdout, "driver.personal: C204 shadow: no CARSHAD primitive: no shadow\n");
    }
    if (s_sh_tex_ok < 0) return -1;
    uint32_t envw[4];
    if (!sh_env_words(envw)) return -1;
    int night = chi_c204_night();
    ShCam lc;
    sh_cam(night ? k_moon : k_sun, &lc);
    int bright = night ? 12 : 32;
    /* C279 (Infrastructure #83, user probe 45: 'Tanner's night shadow looks grey'; runner c273_cars Havana dusk: a grey
     * silhouette LIGHTER than the dusk road, the night variant dark): Driver 2 (InitTannerShadow) lays the window with
     * brightness 32 for every time but night (12): the quad adds window x 32 / 256 (up to +32) to half the ground, which only
     * darkens ground brighter than ~64 (Driver 2's dusk / dawn ground; our converted dusk roads are ~56/48/40 -> grey).
     * CHI_C279 (default ON, =0 off): outside the night the brightness follows the scene light like Driver 2's day / night pair does (32 at
     * full light 0x80, 12 at Driver 2's night level ~0x2A..0x30): 32 x the car light level 0x800971A0 / 128, 12..32. The
     * day (0x80) keeps 32 exactly, the night keeps 12. Default ON since the #83 test (09.11.), =0 off. */
    if (!night && c279_on()) {
        int lv = (int)(rd(0x800971A0u) & 0xFFu);
        if (lv > 0 && lv < 128) { bright = (32 * lv + 64) / 128; if (bright < 12) bright = 12; }
    }
    int k = chi_c210_tanner_permille();
    /* the ground point (D2 TannerShadow: ped x / z + the root's x / z, MapHeight there), camera-space translation */
    int32_t gy = env_ground(NULL, t->x, t->y, t->z);
    if (gy == (int32_t)0x80000000) gy = t->y - 130 * SCALE / 100 * k / 1000;
    int64_t dG[3] = { (int64_t)t->x + s_pose.joint[0][0] * k / 1000 - rds(CAM_POS), -(int64_t)gy - rds(CAM_POS + 4u),
                      (int64_t)t->z + s_pose.joint[0][2] * k / 1000 - rds(CAM_POS + 8u) };
    if (dG[0] > 30000 || dG[0] < -30000 || dG[1] > 30000 || dG[1] < -30000 || dG[2] > 30000 || dG[2] < -30000) return -1;
    int32_t tr[3];
    for (int i = 0; i < 3; i++) tr[i] = (int32_t)((m[3 * i] * dG[0] + m[3 * i + 1] * dG[1] + m[3 * i + 2] * dG[2]) >> 12);
    uint32_t gd[32], gc[32];
    memcpy(gd, cpu->gte_data, sizeof gd); memcpy(gc, cpu->gte_ctrl, sizeof gc);
    uint64_t ts = cpu->gte_ts_done;
    /* ---- window pass: joints in Driver 2 units from the light camera (TR 0, OFX 32, OFY 60, H 200) */
    int jx[C204T_BONES], jy[C204T_BONES], jz[C204T_BONES];
    cpu->gte_ctrl[0] = (uint16_t)lc.m[0] | ((uint32_t)(uint16_t)lc.m[1] << 16);
    cpu->gte_ctrl[1] = (uint16_t)lc.m[2] | ((uint32_t)(uint16_t)lc.m[3] << 16);
    cpu->gte_ctrl[2] = (uint16_t)lc.m[4] | ((uint32_t)(uint16_t)lc.m[5] << 16);
    cpu->gte_ctrl[3] = (uint16_t)lc.m[6] | ((uint32_t)(uint16_t)lc.m[7] << 16);
    cpu->gte_ctrl[4] = (uint32_t)(int32_t)lc.m[8];
    cpu->gte_ctrl[5] = cpu->gte_ctrl[6] = cpu->gte_ctrl[7] = 0;
    cpu->gte_ctrl[24] = 32u << 16; cpu->gte_ctrl[25] = 60u << 16; cpu->gte_ctrl[26] = 200u;
    for (int i = 0; i < C204T_BONES; i += 3) {
        for (int q = 0; q < 3; q++) {
            int j = i + q < C204T_BONES ? i + q : i, v[3];
            for (int a = 0; a < 3; a++) v[a] = (int)lrint(s_pose.joint[j][a] * 100.0 / SCALE) - lc.off[a];
            cpu->gte_data[2 * q] = (uint16_t)v[0] | ((uint32_t)(uint16_t)v[1] << 16);
            cpu->gte_data[2 * q + 1] = (uint32_t)(int32_t)(int16_t)v[2];
        }
        cpu->gte_ts_done = 0;
        gte_execute(cpu, 0x4A280030u);                  /* RTPT */
        for (int q = 0; q < 3 && i + q < C204T_BONES; q++) {
            uint32_t sxy = cpu->gte_data[12 + q];
            jx[i + q] = (int16_t)(sxy & 0xFFFFu); jy[i + q] = (int16_t)(sxy >> 16);
            jz[i + q] = (int)(cpu->gte_data[17 + q] & 0xFFFFu);
        }
    }
    /* ---- ground quad: piece 0 = the whole quad (depth), pieces 1.. = window rows lo..hi; corner c: c & 1 = local x +128
     * (u 1) else -128 (u 62), c & 2 = row hi else row lo (Driver 2 corner order 0..3); local z -320 + row x 360 / 109 */
    memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ctrl[0] = (uint16_t)m[0] | ((uint32_t)(uint16_t)m[1] << 16);
    cpu->gte_ctrl[1] = (uint16_t)m[2] | ((uint32_t)(uint16_t)m[3] << 16);
    cpu->gte_ctrl[2] = (uint16_t)m[4] | ((uint32_t)(uint16_t)m[5] << 16);
    cpu->gte_ctrl[3] = (uint16_t)m[6] | ((uint32_t)(uint16_t)m[7] << 16);
    cpu->gte_ctrl[4] = (uint32_t)(int32_t)m[8];
    cpu->gte_ctrl[5] = (uint32_t)tr[0]; cpu->gte_ctrl[6] = (uint32_t)tr[1]; cpu->gte_ctrl[7] = (uint32_t)tr[2];
    int pgxp = c204_pgxp_on();
    enum { NPC = 1 + (SH_VMAX + SH_STEP - 1) / SH_STEP };
    int px[NPC][4], py[NPC][4], pz[NPC][4], pok[NPC][4], rlo[NPC], rhi[NPC], npc = 0;
    int32_t p16x[NPC][4], p16y[NPC][4];
    uint16_t p16z[NPC][4];
    rlo[npc] = 0; rhi[npc] = SH_VMAX; npc++;
    for (int lo = 0; lo < SH_VMAX && npc < NPC; lo += SH_STEP) { rlo[npc] = lo; rhi[npc] = lo + SH_STEP < SH_VMAX ? lo + SH_STEP : SH_VMAX; npc++; }
    double sc = SCALE / 100.0 * k / 1000.0, cn = sh_cos(lc.tangle) / 4096.0, sn = sh_sin(lc.tangle) / 4096.0;
    for (int p = 0; p < npc; p++) {
        int vv[4][3];
        for (int c = 0; c < 4; c++) {
            double lx = (c & 1) ? 128.0 : -128.0, lz = -320.0 + ((c & 2) ? rhi[p] : rlo[p]) * 360.0 / SH_VMAX;
            vv[c][0] = (int)lrint((lx * cn - lz * sn) * sc); vv[c][1] = 0; vv[c][2] = (int)lrint((lx * sn + lz * cn) * sc);
        }
        for (int half = 0; half < 2; half++) {
            for (int q = 0; q < 3; q++) {
                int c = half ? 3 : q;
                cpu->gte_data[2 * q] = (uint16_t)vv[c][0] | ((uint32_t)(uint16_t)vv[c][1] << 16);
                cpu->gte_data[2 * q + 1] = (uint32_t)(int32_t)(int16_t)vv[c][2];
            }
            cpu->gte_ts_done = 0;
            gte_execute(cpu, 0x4A280030u);              /* RTPT: corners 0..2, then 3 */
            for (int q = 0; q < (half ? 1 : 3); q++) {
                int c = half ? 3 : q;
                uint32_t sxy = cpu->gte_data[12 + q];
                px[p][c] = (int16_t)(sxy & 0xFFFFu); py[p][c] = (int16_t)(sxy >> 16);
                pz[p][c] = (int)(cpu->gte_data[17 + q] & 0xFFFFu);
                pok[p][c] = 0;
                if (pgxp) {                             /* (s) the GTE's precise shadow of this projection */
                    uint32_t pk = 0; int32_t x16 = 0, y16 = 0; uint16_t z = 0; uint8_t ok = 0;
                    pgxp_test_get_gte_sxy((uint32_t)q, &pk, &x16, &y16, &z, &ok);
                    if (ok && pk == sxy) { p16x[p][c] = x16; p16y[p][c] = y16; p16z[p][c] = z; pok[p][c] = 1; }
                }
            }
        }
    }
    memcpy(cpu->gte_data, gd, sizeof gd); memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ts_done = ts;
    for (int p = 0; p < npc; p++)
        for (int c = 0; c < 4; c++)
            if (pz[p][c] < 16 || px[p][c] < -1000 || px[p][c] > 1300 || py[p][c] < -500 || py[p][c] > 740) return -1;
    /* Driver 2's depth: per pair (0, 1) / (2, 3) the far one takes the mean, - 20 (x 1.32, floor 8), OT (z0 x 2 + z3 x 6) >> 6 */
    int z0 = pz[0][0], z1 = pz[0][1], z2 = pz[0][2], z3 = pz[0][3];
    if (z0 < z1) z0 = (z0 + z1) / 2;
    if (z2 >= z3) z3 = (z2 + z3) / 2;
    const int zb = 20 * SCALE / 100, zmin = 28 * SCALE / 100, zfl = 8 * SCALE / 100;
    z0 = z0 > zmin ? z0 - zb : zfl;
    z3 = z3 > zmin ? z3 - zb : zfl;
    int slot = (z0 * 2 + z3 * 6) >> 6;
    if (slot <= 0) slot = 1;
    if (slot >= OT_ENTRIES) slot = OT_ENTRIES - 1;
    /* ---- sprites (DrawSprite -> DrawBodySprite, bDoingShadow) in window coordinates: every bone 1..21 but the shoulders,
     * hips, lower back; from the bone's joint (v1) to its parent's (v2) */
    ShSpr spr[C204T_BONES];
    int nspr = 0, wymin = 9999, wymax = -9999;
    for (int bone = 2; bone < C204T_BONES - 1; bone++) {
        if (bone == 5 || bone == 9 || bone == 13 || bone == 14 || bone == 18) continue;
        int par = k_parent[bone];
        int z = jz[bone] + 200 / 2;                     /* sz + scr_z / 2 */
        int z2w = ((200 * 4096) / z) * 25 >> 5;
        if (bone == 2) z2w += sh_cos((t->dir + lc.ay) * 2) >> 6;      /* JOINT_1: thinner from the side */
        int width = k_cwidth[bone] + 3;                               /* Tanner: flags 0, never jumping */
        if (bone == 15 || bone == 19 || bone == 16 || bone == 20) width -= 5;   /* knees / feet in the shadow */
        int x = jx[bone] - jx[par], y = jy[bone] - jy[par];
        int angle = -sh_ratan2(y, x);
        int cs = sh_fixedh((int64_t)z2w * sh_sin(angle) * (width & 0x3F) * 2);
        int sn2 = sh_fixedh((int64_t)z2w * sh_cos(angle) * (width & 0x3F) * 2);
        int tmp = k_cadj[bone] & 15, tmp2 = k_cadj[bone] >> 4;
        int dx2 = x >> tmp, dy2 = y >> tmp, dx1 = x >> tmp2, dy1 = y >> tmp2;
        int fc = sh_fixedh(cs), fs = sh_fixedh(sn2);
        ShSpr* s = &spr[nspr];
        s->x[0] = jx[bone] + fc + dx2; s->y[0] = jy[bone] + fs + dy2;
        s->x[1] = jx[bone] - fc + dx2; s->y[1] = jy[bone] - fs + dy2;
        s->x[2] = jx[par] + fc - dx1;  s->y[2] = jy[par] + fs - dy1;
        s->x[3] = jx[par] - fc - dx1;  s->y[3] = jy[par] - fs - dy1;
        int bad = 0;
        s->ymin = 9999; s->ymax = -9999;
        for (int c = 0; c < 4; c++) {
            if (s->x[c] < -512 || s->x[c] > 512 || s->y[c] < -512 || s->y[c] > 512) bad = 1;
            if (s->y[c] < s->ymin) s->ymin = s->y[c];
            if (s->y[c] > s->ymax) s->ymax = s->y[c];
        }
        if (bad) continue;
        if (s->ymin < wymin) wymin = s->ymin;
        if (s->ymax > wymax) wymax = s->ymax;
        nspr++;
    }
    if (!nspr) return -1;
    /* ---- packets, linked into OT slot 'slot' in this order */
    enum { MAXPK = (NPC - 1) * (4 + C204T_BONES) };
    uint32_t pk_at[MAXPK];
    uint8_t pk_len[MAXPK];
    int npk = 0, prims = 0, nb = 0;
    uint32_t ptr = *pptr;
    const uint32_t uvw[4] = { s_sh_uv[0] | ((uint32_t)s_sh_clut << 16), s_sh_uv[1] | ((uint32_t)s_sh_tpage << 16), s_sh_uv[2], s_sh_uv[3] };
    for (int p = 1; p < npc; p++) {
        int lo = rlo[p], hi = rhi[p], last = lo + SH_ROWS - 1;
        if (wymax < lo || wymin > last) continue;       /* nothing of him in these rows: all black = transparent */
        uint32_t need = 5u + 4u + 6u + 10u;
        for (int i = 0; i < nspr; i++) if (spr[i].ymax >= lo && spr[i].ymin <= last) need += 10u;
        if (ptr + 4u * need > limit) break;
        /* window environment: texture window off, draw area = the band, offset so that window row lo = VRAM row SH_Y */
        pk_at[npk] = ptr; pk_len[npk++] = 4;
        wr(ptr + 4u, 0xE2000000u);
        if (c716_on()) {   /* C716: E4 before E3 (see c716_on): no frame-sized intermediate area at a new origin */
            wr(ptr + 8u, 0xE4000000u | ((uint32_t)(SH_Y + SH_ROWS - 1) << 10) | (SH_X + SH_W - 1));
            wr(ptr + 12u, 0xE3000000u | ((uint32_t)SH_Y << 10) | SH_X);
        } else {
        wr(ptr + 8u, 0xE3000000u | ((uint32_t)SH_Y << 10) | SH_X);
        wr(ptr + 12u, 0xE4000000u | ((uint32_t)(SH_Y + SH_ROWS - 1) << 10) | (SH_X + SH_W - 1));
        }
        wr(ptr + 16u, 0xE5000000u | ((uint32_t)((SH_Y - lo) & 0x7FF) << 11) | SH_X);
        ptr += 20u;
        /* tileTannerClear: TILE 64 x 128 at 0, 0, black (clipped to the band) */
        pk_at[npk] = ptr; pk_len[npk++] = 3;
        wr(ptr + 4u, 0x60000000u); wr(ptr + 8u, 0u); wr(ptr + 12u, (128u << 16) | 64u);
        ptr += 16u;
        for (int i = 0; i < nspr; i++) {
            const ShSpr* s = &spr[i];
            if (s->ymax < lo || s->ymin > last) continue;
            pk_at[npk] = ptr; pk_len[npk++] = 9;
            wr(ptr + 4u, 0x2EFEFEFEu);                  /* POLY_FT4, semi-transparent, colour 254 */
            for (int c = 0; c < 4; c++) {
                wr(ptr + 8u + 8u * (uint32_t)c, (uint16_t)s->x[c] | ((uint32_t)(uint16_t)s->y[c] << 16));
                wr(ptr + 12u + 8u * (uint32_t)c, uvw[c]);
            }
            ptr += 40u;
            prims++;
        }
        /* the frame's environment again + texture cache flush */
        pk_at[npk] = ptr; pk_len[npk++] = 5;
        for (int i = 0; i < 4; i++) wr(ptr + 4u + 4u * (uint32_t)i, envw[i]);
        wr(ptr + 20u, 0x01000000u);
        ptr += 24u;
        /* the ground quad's piece for rows lo..hi (ft4TannerShadow: semi-transparent, u 62 left .. 1 right) */
        pk_at[npk] = ptr; pk_len[npk++] = 9;
        wr(ptr + 4u, 0x2E000000u | (uint32_t)bright * 0x010101u);
        for (int c = 0; c < 4; c++) {
            uint32_t xy = (uint16_t)px[p][c] | ((uint32_t)(uint16_t)py[p][c] << 16);
            uint32_t uv = ((c & 1) ? 1u : 62u) | ((uint32_t)(SH_Y + ((c & 2) ? hi - lo : 0)) << 8);
            if (c == 1) uv |= SH_TPAGE << 16;
            wr(ptr + 8u + 8u * (uint32_t)c, xy);
            wr(ptr + 12u + 8u * (uint32_t)c, uv);
            if (pgxp && pok[p][c]) pgxp_tag(ptr + 8u + 8u * (uint32_t)c, xy, p16x[p][c], p16y[p][c], p16z[p][c]);
        }
        ptr += 40u;
        prims++;
        nb++;
    }
    if (!npk) return -1;
    uint32_t ots = ot + 4u * (uint32_t)slot, link = rd(ots);
    for (int i = 0; i < npk; i++)
        wr(pk_at[i], ((uint32_t)pk_len[i] << 24) | (i + 1 < npk ? (pk_at[i + 1] & 0xFFFFFFu) : (link & 0xFFFFFFu)));
    wr(ots, (link & 0xFF000000u) | (pk_at[0] & 0xFFFFFFu));
    *pptr = ptr;
    s_sh_used = 1;
    s_sh_bands = nb; s_sh_sprites = nspr; s_sh_slot = slot; s_sh_night = night;
    return prims;
}

static void c204_draw_one(struct CPUState* cpu, const C204Tanner* t, int eyes);
static int jeri_place(void);
/* C378 (Infrastructure #121, CHI_C378 in chicago/u2/u2_c378.c): extra Tanner-skeleton characters of a played Driver 2 cutscene
 * (REDRIVER2-recorded pedest.c poses: Driver 2's OTHER_MODEL characters and a Tanner who is not the player), drawn by the
 * same drawer after the player's Tanner. Set every frame by the u2 plugin; kept for 2 game frames (hook order). Nothing
 * changes while nobody calls chi_c204_u2_puppets. Host-only (M8): the guest drawer would take the same list. */
#define C204_PUPPETS 4
static C204Tanner s_pup[C204_PUPPETS];
static int s_npup;
static uint32_t s_pup_fc;
static uint32_t s_cut_pose_fc;                    /* C378: frame of the last cutscene pose (the pad is ignored) */
int chi_c204_u2_puppets(const C204Tanner* p, int n) {
    if (n < 0) n = 0;
    if (n > C204_PUPPETS) n = C204_PUPPETS;
    for (int i = 0; i < n; i++) s_pup[i] = p[i];
    s_npup = n; s_pup_fc = rd(FRAME_CTR);
    return n;
}
/* C680 (Infrastructure #236 26.11., user probe 61: 'at night, out of the car the pedestrians get bright, back in they are dark
 * again'; CHI_C680=1 on, runtime getenv, default OFF): Driver 1 draws the peds (FUN_8005DB30) right after the player's car, and
 * DrawCar (FUN_8003A698) starts with 'LOOK_CITY 0x8009789C == 3 -> model colour word 0x800971A0 = 0x282828' (LA's night car
 * colour; C132 makes it Driver 2's 0x242323 in a D2 night). The D2 cities run their nights with Driver 1's night flag 0, so the
 * frame sets 0x800971A0 to the DAY level 0x808080 and only that DrawCar(0) line darkens it before the peds read it (ped sprites
 * + Tanner: 0x8005E4C4 / the drawer's colour). On foot the car-0 jal 0x800258A0 is the C204 nop -> the peds (and Tanner) kept
 * 0x808080. Fix: on foot, here at the ped-list entry (= where DrawCar(0) has just run in the car), do DrawCar's colour line
 * itself, with the immediates read from DrawCar's own code words (0x8003A6D0 lui / 0x8003A6D4 ori: C132's value follows).
 * Same state for everything drawn between car 0 and the AI cars as in the car; the AI cars' DrawCar sets it again anyway.
 * Rendering only (no game logic reads the word). PS1 (M8): the same 3 instructions in the guest on-foot draw path. */
static int c680_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C680"); v = e && *e == '1'; } return v; }
static void c680_colour(struct CPUState* cpu) {
    if (logging() && (rd(FRAME_CTR) & 127u) == 64u)                          /* test aid: the lighting state the peds inherit */
        fprintf(stdout, "driver.personal: C680 f%u ped entry: car0 %s, look %u, colour 0x%06X, GTE BK %X %X %X LCM %08X %08X %08X %08X %X\n",
                (unsigned)rd(FRAME_CTR), rd(W_DRAW) ? "drawn" : "not drawn", (unsigned)rd(0x8009789Cu),
                (unsigned)(rd(MODEL_COLOUR) & 0xFFFFFFu), (unsigned)cpu->gte_ctrl[13], (unsigned)cpu->gte_ctrl[14],
                (unsigned)cpu->gte_ctrl[15], (unsigned)cpu->gte_ctrl[16], (unsigned)cpu->gte_ctrl[17], (unsigned)cpu->gte_ctrl[18],
                (unsigned)cpu->gte_ctrl[19], (unsigned)cpu->gte_ctrl[20]);
    if (!c680_on() || rd(W_DRAW) != 0u || rd(0x8009789Cu) != 3u) return;    /* car 0 drawn this frame / not a LOOK_CITY 3 frame */
    uint32_t lui = rd(0x8003A6D0u), ori = rd(0x8003A6D4u);
    if ((lui >> 16) != 0x3C02u || (ori >> 16) != 0x3442u) return;           /* lui v0 / ori v0, v0 as expected (else leave it) */
    uint32_t want = ((lui & 0xFFFFu) << 16) | (ori & 0xFFFFu), was = rd(MODEL_COLOUR);
    if (was != want) wr(MODEL_COLOUR, want);
    if (logging() && (rd(FRAME_CTR) & 255u) == 0u)
        fprintf(stdout, "driver.personal: C680 f%u on foot: ped colour 0x%06X -> 0x%06X (DrawCar(0)'s night line)\n",
                (unsigned)rd(FRAME_CTR), (unsigned)(was & 0xFFFFFFu), (unsigned)want);
}
/* C680_TANNER (Infrastructure #239 27.11., user choice (a) on C680: 'at night peds and Tanner take the car's night colour, but
 * Tanner on foot a little lifted so he stays easy to see'; CHI_C680_TANNER=1, runtime, default OFF, needs CHI_C680; beyond
 * Driver 2, which draws Tanner and the peds with one combointensity): only while the player's own Tanner model is emitted
 * (host drawer c204_draw_one; the peds and cutscene characters keep the word), each colour channel below 0x80 moves
 * C680T_LIFT % of the way to 0x80 (0x242323 -> 0x52 0x51 0x51 at 50 %). Day (0x808080) and every other model unchanged; the
 * guest word is not written (rendering only, replay-neutral). M8: the same blend in the guest drawer. */
#define C680T_LIFT 50                                     /* percent of the way from the night colour to 0x808080 */
static int s_c680t_player;                                /* 1 while the player's Tanner is drawn */
static uint32_t c680t_lift(uint32_t colour) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C680_TANNER"); v = e && *e == '1'; }
    if (!v || !s_c680t_player || !c680_on() || rd(0x8009789Cu) != 3u) return colour;   /* not a night frame / not Tanner */
    uint32_t out = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        uint32_t c = (colour >> sh) & 0xFFu;
        if (c < 0x80u) c += (0x80u - c) * C680T_LIFT / 100u;
        out |= c << sh;
    }
    return out;
}
void chi_c701_garage_draw(void);   /* #255 C701 part B (driver_chicago.c, c701_garage.c): the garage arrows */
static void c204_draw_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    chi_c701_garage_draw();                              /* #255: the beta garage's arrows (only while it runs) */
    pal_off();                                           /* 1b: the peds draw right after car 0 */
    if (c204_enabled()) c680_colour(cpu);                /* C680: DrawCar(0)'s colour line when car 0 is not drawn */
    if (!c204_enabled() || s_bad || !tanner_3d() || !s_blk || !s_rcs_ok) return;
    Block b;
    blk_load(&b);
    int eyes = rdb(CAM_MODE) == 2;                       /* Driver 2: Tanner is not drawn in the eyes view (his shadow is, t) */
    if ((b.flags & F_FOOT) && b.t.on_foot && !(eyes && !shadow_on())) {
        s_c680t_player = 1;
        c204_draw_one(cpu, &b.t, eyes);
        s_c680t_player = 0;
        uint32_t fc = rd(FRAME_CTR);                     /* C405 test aid: the drawn pose while a cutscene stream drives him */
        if (logging() && s_cut_pose_fc && fc - s_cut_pose_fc <= 2u && (fc & 3u) == 0u)
            fprintf(stdout, "driver.personal: C405 f%u cutscene Tanner drawn: action %d frame %d state %d at %d %d\n", (unsigned)fc,
                    b.t.action, b.t.frame, b.t.state, (int)b.t.x, (int)b.t.z);
    }
    if (s_npup && rd(FRAME_CTR) - s_pup_fc <= 2u)        /* C378: cutscene characters (never in the eyes view's own body) */
        for (int i = 0; i < s_npup; i++) c204_draw_one(cpu, &s_pup[i], 0);
}
static C204Tpk s_jtpk;                     /* C378: Tanner's TPK with Jericho's parts (motion_c.c SetSkelModelPointers OTHER_MODEL) */
static void c204_draw_one(struct CPUState* cpu, const C204Tanner* t, int eyes) {
    const C204Tpk* tp = &s_tpk;
    if ((t->flags & 0x40) && s_tpk.has_jeri == 3 && jeri_place()) {   /* C378: a Jericho puppet */
        s_jtpk = s_tpk;
        s_jtpk.part[0] = s_tpk.jpart[0]; s_jtpk.part[1] = s_tpk.jpart[1];   /* JOINT_1, HEAD */
        s_jtpk.part[8] = s_tpk.jpart[2]; s_jtpk.part[9] = s_tpk.jpart[3];   /* LELBOW, LHAND */
        s_jtpk.part[2] = s_tpk.jpart[4]; s_jtpk.part[3] = s_tpk.jpart[5];   /* RELBOW, RHAND */
        s_jtpk.part[15].nverts = 0;                                          /* LHIP: none */
        s_jtpk.body_shift = 8 + 6; s_jtpk.torso_shift = -2 - 5;            /* BODY_OFFSET + JERICHO_BODY_OFFSET, TORSO_ ... */
        tp = &s_jtpk;
    }
    int64_t d[3] = { (int64_t)t->x - rds(CAM_POS), (int64_t)(-t->y) - rds(CAM_POS + 4u), (int64_t)t->z - rds(CAM_POS + 8u) };
    if (d[0] > 30000 || d[0] < -30000 || d[2] > 30000 || d[2] < -30000 || d[1] > 30000 || d[1] < -30000) return;
    int reverse = t->state == C204_ST_GETOUT && ((t->dir - t->car_dir) & 4095) == 1024;
    c204t_pose(tp, s_rcs, tanner_motion(t), t->frame, 0, t->dir, t->lean, t->head_rot, reverse, 0, &s_pose);
    if (s_pose.nverts <= 0) return;
    {   /* C210: x k about the ground under Tanner (offsets y down; the ground is 130 Driver 2 units below the ped point) */
        int k = chi_c210_tanner_permille(), g = 130 * SCALE / 100;
        if (k != 1000)
            for (int i = 0; i < s_pose.nverts; i++) {
                s_pose.v[i][0] = s_pose.v[i][0] * k / 1000; s_pose.v[i][2] = s_pose.v[i][2] * k / 1000;
                s_pose.v[i][1] = (s_pose.v[i][1] - g) * k / 1000 + g;
            }
    }
    int16_t m[9];
    for (int k = 0; k < 9; k++) m[k] = rdh(CAM_MATRIX + 2u * (uint32_t)k);
    int32_t tr[3];
    for (int i = 0; i < 3; i++) tr[i] = (int32_t)((m[3 * i] * d[0] + m[3 * i + 1] * d[1] + m[3 * i + 2] * d[2]) >> 12);
    if (tr[2] < 64 && !eyes) return;                     /* behind the camera */
    /* project every vertex with the runtime's GTE (RTPT), registers restored */
    uint32_t gd[32], gc[32];
    memcpy(gd, cpu->gte_data, sizeof gd); memcpy(gc, cpu->gte_ctrl, sizeof gc);
    uint64_t ts = cpu->gte_ts_done;
    cpu->gte_ctrl[0] = (uint16_t)m[0] | ((uint32_t)(uint16_t)m[1] << 16);
    cpu->gte_ctrl[1] = (uint16_t)m[2] | ((uint32_t)(uint16_t)m[3] << 16);
    cpu->gte_ctrl[2] = (uint16_t)m[4] | ((uint32_t)(uint16_t)m[5] << 16);
    cpu->gte_ctrl[3] = (uint16_t)m[6] | ((uint32_t)(uint16_t)m[7] << 16);
    cpu->gte_ctrl[4] = (uint32_t)(int32_t)m[8];
    cpu->gte_ctrl[5] = (uint32_t)tr[0]; cpu->gte_ctrl[6] = (uint32_t)tr[1]; cpu->gte_ctrl[7] = (uint32_t)tr[2];
    s_pgxp_live = c204_pgxp_on();
    for (int i = 0; i < s_pose.nverts; i += 3) {
        for (int k = 0; k < 3; k++) {
            int j = i + k < s_pose.nverts ? i + k : i;
            cpu->gte_data[2 * k] = (uint16_t)s_pose.v[j][0] | ((uint32_t)(uint16_t)s_pose.v[j][1] << 16);
            cpu->gte_data[2 * k + 1] = (uint32_t)(int32_t)(int16_t)s_pose.v[j][2];
        }
        cpu->gte_ts_done = 0;
        gte_execute(cpu, 0x4A280030u);                  /* RTPT */
        for (int k = 0; k < 3 && i + k < s_pose.nverts; k++) {
            uint32_t sxy = cpu->gte_data[12 + k];
            s_sx[i + k] = (int16_t)(sxy & 0xFFFFu); s_sy[i + k] = (int16_t)(sxy >> 16);
            s_sz[i + k] = (int32_t)(cpu->gte_data[17 + k] & 0xFFFFu);
            s_pok[i + k] = 0;
            if (s_pgxp_live) {                          /* (s) the GTE's precise shadow of this projection */
                uint32_t pk = 0; int32_t x16 = 0, y16 = 0; uint16_t z = 0; uint8_t ok = 0;
                pgxp_test_get_gte_sxy((uint32_t)k, &pk, &x16, &y16, &z, &ok);
                if (ok && pk == sxy) { s_px16[i + k] = x16; s_py16[i + k] = y16; s_pz[i + k] = z; s_pok[i + k] = 1; }
            }
        }
    }
    memcpy(cpu->gte_data, gd, sizeof gd); memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ts_done = ts;
    tex_keep();
    /* emit (Driver 2 order: bones 1..21, part polygons in model order) */
    uint32_t db = rd(DRAW_DB), ptr = rd(db), ot = rd(db + 4u), start = rd(db + 8u);
    uint32_t phys = start & 0x1FFFFFFFu, size = (phys == 0xD8600u || phys == 0xF6600u) ? 0x1E000u : 0x50000u;
    uint32_t limit = start + size - PRIM_RESERVE;
    uint32_t colour = rd(MODEL_COLOUR) & 0xFFFFFFu;
    colour = c680t_lift(colour);                         /* C680_TANNER (#239): the player's Tanner a little lighter at night */
    uint16_t clutw[2] = { (uint16_t)((CLUT_VY << 6) | (CLUT_VX >> 4)), (uint16_t)(((CLUT_VY + 1) << 6) | (CLUT_VX >> 4)) };
    int textured = s_tex_state == 1;
    uint32_t r0 = colour & 0xFFu, g0 = (colour >> 8) & 0xFFu, b0 = (colour >> 16) & 0xFFu;
    int drawn = 0, shadow = -2;
    if (shadow_on()) shadow = sh_draw(cpu, t, m, &ptr, limit, ot);  /* (t) Driver 2's TannerShadow (own OT slot) */
    for (int bone = 1; !eyes && bone < C204T_BONES - 1; bone++) {
        if (s_pose.part[bone] < 0) continue;
        const C204TModel* mo = &tp->part[s_pose.part[bone]];
        int base = s_pose.first[bone];
        for (int k = 0; k < mo->npolys; k++) {
            const unsigned char* q = mo->polys + C204T_POLY_SIZE * (unsigned)k;
            int quad = (q[0] & 31) == 21;
            int vi[4] = { base + q[4], base + q[5], base + (quad ? q[7] : q[6]), base + q[6] };   /* prim order */
            int n = quad ? 4 : 3, bad = 0, zs = 0;
            for (int j = 0; j < n; j++) {
                int v = vi[j];
                if (v >= s_pose.nverts || s_sz[v] < 16 || s_sx[v] < -1000 || s_sx[v] > 1300 || s_sy[v] < -500 || s_sy[v] > 740) bad = 1;
                else zs += s_sz[v] >> 3;
            }
            if (bad) continue;
            int64_t nc = (int64_t)s_sx[vi[0]] * s_sy[vi[1]] + (int64_t)s_sx[vi[1]] * s_sy[vi[2]] + (int64_t)s_sx[vi[2]] * s_sy[vi[0]]
                       - (int64_t)s_sx[vi[0]] * s_sy[vi[2]] - (int64_t)s_sx[vi[1]] * s_sy[vi[0]] - (int64_t)s_sx[vi[2]] * s_sy[vi[1]];
            if (chi_c642_mirr()) nc = -nc;                  /* #215 C642: MIRROR flips the screen winding */
            if (nc <= 0) continue;
            int oz = zs / n;
            if (oz <= 0 || oz >= OT_ENTRIES) continue;
            uint32_t words = quad ? 10u : 8u;               /* POLY_FT4 / POLY_FT3 incl. the tag */
            if (ptr + 4u * words > limit) goto out;
            int slot = q[2] >= 2 && q[2] <= 4 ? q[2] : q[2] ? 1 : 0, bk = s_spot.half ? 0 : slot;   /* (C378: 2..4 Jericho's) */
            if (slot >= 2) {                                     /* C378: Jericho's textures in the strip (placed by jeri_place) */
                BandV pv[4];
                for (int j = 0; j < n; j++) {
                    int vtx = base + q[4 + j];
                    pv[j].precise = s_pgxp_live && s_pok[vtx];
                    pv[j].x = pv[j].precise ? s_px16[vtx] / 65536.0f : s_sx[vtx];
                    pv[j].y = pv[j].precise ? s_py16[vtx] / 65536.0f : s_sy[vtx];
                    pv[j].z = pv[j].precise ? (float)s_pz[vtx] : (float)s_sz[vtx];
                    pv[j].u = (float)q[8 + 2 * j]; pv[j].v = (float)q[9 + 2 * j];
                }
                int r = emit_banded(&ptr, limit, ot + 4u * (uint32_t)oz, colour,
                                    (uint16_t)(((CLUT_VY + slot - 2) << 6) | (JERI_CLUT_X >> 4)), slot, pv, n);
                if (r < 0) goto out;
                drawn += r;
                continue;
            }
            if (textured && s_spot.x[slot] == TEX_STRIP) {       /* (k) full-size texture in the strip: clipped per band */
                BandV pv[4];
                for (int j = 0; j < n; j++) {                     /* cyclic = model order (prim order is 0, 1, 3, 2) */
                    int vtx = base + q[4 + j];
                    pv[j].precise = s_pgxp_live && s_pok[vtx];
                    pv[j].x = pv[j].precise ? s_px16[vtx] / 65536.0f : s_sx[vtx];
                    pv[j].y = pv[j].precise ? s_py16[vtx] / 65536.0f : s_sy[vtx];
                    pv[j].z = pv[j].precise ? (float)s_pz[vtx] : (float)s_sz[vtx];
                    pv[j].u = (float)(q[8 + 2 * j] - 64 * slot); pv[j].v = (float)q[9 + 2 * j];
                }
                int r = c677_on() ? c677_emit(&ptr, limit, ot + 4u * (uint32_t)oz, colour, clutw[slot], slot, pv, n)
                                  : emit_banded(&ptr, limit, ot + 4u * (uint32_t)oz, colour, clutw[slot], slot, pv, n);
                if (r < 0) goto out;
                drawn += r;
                continue;
            }
            uint16_t tpage = (uint16_t)(((s_spot.y[bk] >> 8) & 1) << 4 | (s_spot.x[bk] >> 6));
            int u0 = (s_spot.x[bk] & 63) * 4 + (s_spot.half ? 32 * slot : 0), v0 = s_spot.y[bk] & 255;
            uint16_t uv[4];
            int su = 0, sv = 0;
            for (int j = 0; j < 4; j++) {
                int src = j < 2 ? j : (quad ? (j == 2 ? 3 : 2) : 2);   /* prim uv order: uv0, uv1, uv3, uv2 */
                int u = q[8 + 2 * src] - 64 * slot, v = q[9 + 2 * src];
                if (j < n) { su += u; sv += v; }
                uv[j] = (uint16_t)((u0 + (s_spot.half ? u / 2 : u)) | ((v0 + v) << 8));
            }
            uint32_t xy[4];
            for (int j = 0; j < n; j++) xy[j] = (uint16_t)s_sx[vi[j]] | ((uint32_t)(uint16_t)s_sy[vi[j]] << 16);
            if (textured) {
                wr(ptr + 4u, colour | (quad ? 0x2C000000u : 0x24000000u));
                wr(ptr + 8u, xy[0]); wr(ptr + 12u, uv[0] | ((uint32_t)clutw[slot] << 16));
                wr(ptr + 16u, xy[1]); wr(ptr + 20u, uv[1] | ((uint32_t)tpage << 16));
                wr(ptr + 24u, xy[2]); wr(ptr + 28u, uv[2]);
                if (quad) { wr(ptr + 32u, xy[3]); wr(ptr + 36u, uv[3]); }
                if (s_pgxp_live)
                    for (int j = 0; j < n; j++)
                        if (s_pok[vi[j]]) pgxp_tag(ptr + 8u + 8u * (uint32_t)j, xy[j], s_px16[vi[j]], s_py16[vi[j]], s_pz[vi[j]]);
            } else {                                    /* flat fallback: the texel at the polygon's UV centre x intensity */
                uint32_t f = s_flat[slot][(sv / n) & 63][(su / n) & 63];
                uint32_t rr = ((f & 0xFFu) * r0) >> 7, gg = (((f >> 8) & 0xFFu) * g0) >> 7, bb = (((f >> 16) & 0xFFu) * b0) >> 7;
                if (rr > 255u) rr = 255u;
                if (gg > 255u) gg = 255u;
                if (bb > 255u) bb = 255u;
                words = quad ? 6u : 5u;                 /* POLY_F4 / POLY_F3 */
                wr(ptr + 4u, rr | (gg << 8) | (bb << 16) | (quad ? 0x28000000u : 0x20000000u));
                wr(ptr + 8u, xy[0]); wr(ptr + 12u, xy[1]); wr(ptr + 16u, xy[2]);
                if (quad) wr(ptr + 20u, xy[3]);
                if (s_pgxp_live)
                    for (int j = 0; j < n; j++)
                        if (s_pok[vi[j]]) pgxp_tag(ptr + 8u + 4u * (uint32_t)j, xy[j], s_px16[vi[j]], s_py16[vi[j]], s_pz[vi[j]]);
            }
            uint32_t ots = ot + 4u * (uint32_t)oz, link = rd(ots);
            wr(ptr, ((words - 1u) << 24) | (link & 0xFFFFFFu));
            wr(ots, (link & 0xFF000000u) | (ptr & 0xFFFFFFu));
            ptr += 4u * words;
            drawn++;
        }
    }
out:
    wr(db, ptr);
    if (s_pgxp_live || (shadow >= 0 && c204_pgxp_on())) pgxp_test_seed_gte_sxy(0, 0, 0, 0, 0, 0);   /* (s) no seeded shadow left for the guest */
    {   /* C716 test aid (#263, CHI_C716_LOG=1): one line per draw = pose / projection / texture state (wobble hunt) */
        static int lv = -1;
        if (lv < 0) { const char* e = getenv("CHI_C716_LOG"); lv = e && *e == '1'; }
        if (lv) {
            uint32_t hv = 2166136261u, hs = 2166136261u;
            for (int i = 0; i < s_pose.nverts; i++) {
                hv = (hv ^ (uint32_t)s_pose.v[i][0]) * 16777619u; hv = (hv ^ (uint32_t)s_pose.v[i][1]) * 16777619u; hv = (hv ^ (uint32_t)s_pose.v[i][2]) * 16777619u;
                hs = (hs ^ (uint16_t)s_sx[i]) * 16777619u; hs = (hs ^ (uint16_t)s_sy[i]) * 16777619u;
            }
            fprintf(stdout, "driver.personal: C716 f%u draw motion %d frame %d dir %d nv %d pose %08x scr %08x drawn %d tex %d spot %d,%d half %d m %d %d %d tr %d %d %d ofs %08x %08x h %08x\n",
                    (unsigned)rd(FRAME_CTR), tanner_motion(t), t->frame, t->dir, s_pose.nverts, (unsigned)hv, (unsigned)hs, drawn,
                    s_tex_state, s_spot.x[0], s_spot.y[0], s_spot.half, m[0], m[4], m[8], (int)tr[0], (int)tr[1], (int)tr[2],
                    (unsigned)gc[24], (unsigned)gc[25], (unsigned)gc[26]);
        }
    }
    if (logging() && (rd(FRAME_CTR) & 63u) == 0u)
        fprintf(stdout, "driver.personal: C204 f%u Tanner drawn: %d polygons, motion %d frame %d, depth %d (action %d state %d dir %d) pgxp %d shadow %d (bands %d sprites %d slot %d night %d)\n",
                (unsigned)rd(FRAME_CTR), drawn, tanner_motion(t), t->frame, (int)tr[2], t->action, t->state, t->dir, s_pgxp_tags,
                shadow, s_sh_bands, s_sh_sprites, s_sh_slot, s_sh_night);
    if (logging() && c677_on() && (rd(FRAME_CTR) & 63u) == 0u)
        fprintf(stdout, "driver.personal: C677 f%u Tanner strip triangles %d, cut %d, colour 0x%06X\n", (unsigned)rd(FRAME_CTR),
                s_c677_tris, s_c677_cut, (unsigned)colour);
    s_c677_tris = s_c677_cut = 0;
    s_pgxp_tags = 0;
}

/* ---- hooks (called from driver_chicago.c) --------------------------------------------------------------------- */
/* ---- (f) Driver 2's Tanner sounds (Infrastructure #30): VOICES2 bank 66 from the TPK (SNDT: s0 / s1 footsteps, s2 door
 * open, s3 door close, s4 engine start, s5 'Hey!'), uploaded once per level into a free SPU window (highest all-zero window
 * below the reverb work area, outside the C175 thunder reserve at bank 4 + 0x21800), played on voice 4 (Driver 1's
 * second-player horn voice; on foot there is no horn) with Driver 1's own 3D volume rule (FUN_8004E67C: distance from the
 * listener 0x800BDCD8, fade 0x914000 / (d + 1300) with the 9000..13096 cut-off, LA's slot 0x578000 / (d + 1300); then
 * FUN_8004E5E4's v + v/128 + v/8 + v/2 x master 0x80096C7C >> 14) and Driver 2's source volumes / pitches (gamesnd.c,
 * pedest.c). CHI_C204_SND=1 on (default on since C262, =0 off). Host-only (M8: the bank as a CD file + a guest player). */
extern uint8_t* spu_get_ram_ptr(void);
extern void spu_write(uint32_t addr, uint32_t value);
extern uint32_t spu_read(uint32_t addr);
#define SND_BANK_BASE 0x800BD484u      /* SPU base of Driver 1 bank b at + 4 b */
#define SND_MASTER    0x80096C7Cu
#define SND_LISTENER  0x800BDCD8u
#define SND_VOICE     4u
static uint32_t s_snd_at;              /* SPU address of the uploaded bank, 0 = none this level */
static int s_snd_state;                /* 0 not tried this level, 1 placed, -1 no room / no TPK */
static int snd_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_SND"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
static int snd_count(void) { return s_tpk.snd && s_tpk.snd_size >= 4u ? (int)(s_tpk.snd[0] | s_tpk.snd[1] << 8) : 0; }
static uint32_t snd_hdr(void) { return 4u + 16u * (uint32_t)snd_count(); }
static uint32_t snd_word(int i, int k) { const unsigned char* p = s_tpk.snd + 4u + 16u * (uint32_t)i + 4u * (uint32_t)k; return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int sndch_on(void);
/* C582 (Infrastructure #193): Tanner's bank in the fixed slot under the reverb base (snd_place); CHI_C582=1 on, default OFF */
static int c582_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C582"); v = e && *e == '1'; } return v; }
static int s_c582_again;               /* C582: re-placements after a mid-level overwrite (per level, max 2) */
static void snd_place(void) {
    if (s_snd_state) return;
    s_snd_state = -1;
    uint8_t* spu = spu_get_ram_ptr();
    int n = snd_count();
    if (!spu || !tanner_3d() || n < 6 || n > 16) return;
    uint32_t data = s_tpk.snd_size - snd_hdr(), need = (data + 15u) & ~15u;
    uint32_t top = (spu_read(0x1F801DA2u) & 0xFFFFu) * 8u;
    if (top < 0x10000u || top > 0x80000u) top = 0x80000u;
    uint32_t b4 = rd(SND_BANK_BASE + 16u), r_lo = 0, r_hi = 0;
    if (b4 && b4 + 0x21800u <= 0x80000u) { r_hi = b4 + 0x21800u; r_lo = r_hi - 0x2000u; }   /* C175 thunder (rain) */
    /* (q) Infrastructure #43 (with CHI_C204_SNDCH): the bank of the previous placement still sits there after a restart /
     * replay / a level of the same city (the level load does not clear that window): reuse it. Before, each new placement
     * searched below the old copy (an all-zero window only), one bank lower each time: after a few restarts in a Driver 1
     * city (51 KB window, 12 KB per copy) no window was left and Tanner had no sounds for that level. */
    static uint32_t s_last_at;
    if (sndch_on() && s_last_at && s_last_at + data <= top && memcmp(spu + s_last_at, s_tpk.snd + snd_hdr(), data) == 0) {
        s_snd_at = s_last_at; s_snd_state = 1;
        if (logging()) fprintf(stdout, "driver.personal: C204 Tanner sounds still at SPU 0x%05X (reused)\n", (unsigned)s_last_at);
        return;
    }
    {   /* C582 test aid (CHI_C582_TEST=1, runner devtest/infra193/c58x.py; never in a probe): the probe-55 session's SPU state =
         * stale bytes in the game-free window (a larger reverb's echo data) and in every 4 KB zero run of the freed mission
         * block (earlier levels' engines / rumble), before Tanner's bank is placed */
        const char* e = getenv("CHI_C582_TEST");
        if (e && *e == '1' && b4 && b4 + 0x21800u < top) {
            for (uint32_t i = b4 + 0x21800u; i < top; i++) spu[i] = (uint8_t)(0x11u + (i & 0x3Fu));
            for (uint32_t i = 0x11000u; i + 256u <= b4 + 0x21800u; i += 256u) {   /* (+ the music block's free tail) */
                uint32_t k = 0;
                while (k < 256u && !spu[i + k]) k++;
                if (k == 256u) for (k = 0; k < 256u; k++) spu[i + k] = (uint8_t)(0x22u + (k & 0x3Fu));
            }
            fprintf(stdout, "driver.personal: C582 test aid: stale bytes in SPU 0x%05X..0x%05X + zero runs of the mission block\n",
                    (unsigned)(b4 + 0x21800u), (unsigned)top);
        }
    }
    uint32_t at = (top - need) & ~15u;
    /* C582 (Infrastructure #193 20.11., user probe 55: 'walking sound gone'; CHI_C582, runtime getenv, default OFF): the window
     * below the reverb base is game-free SPU RAM (Driver 1's InitSound ends the mission bank at bank 4 + 0x21800 = 0x73C10;
     * the reverb work area starts at 0x1F801DA2 x 8), but Driver 1 never clears it: a level with a larger reverb (the
     * Interview / Undercover mission 0xAE: base 0x75220) leaves its echo data over 0x75220..0x7B7C0, and every later level found
     * no all-zero window ('no free SPU window', probe-55 log: Las Vegas / Rio after Interview rows) = no footsteps / 'Hey!' /
     * doors. The slot right under the CURRENT reverb base and above the mission bank is nobody's: take it whatever stale bytes
     * it holds (Driver 2 keeps SOUND_BANK_TANNER resident in its own fixed place, gamesnd.c LoadBankFromLump). */
    if (c582_on() && b4 && at >= b4 + 0x21800u && at + need <= top) {
        uint32_t nz = 0;
        for (uint32_t i = 0; i < need; i++) nz += spu[at + i] != 0;
        memcpy(spu + at, s_tpk.snd + snd_hdr(), data);
        s_snd_at = at; s_snd_state = 1; s_last_at = at;
        fprintf(stdout, "driver.personal: C204 Tanner sounds at SPU 0x%05X (%u B, below 0x%05X; C582 fixed slot, %u stale bytes replaced)\n",
                (unsigned)at, (unsigned)data, (unsigned)top, (unsigned)nz);
        return;
    }
    while (at >= 0x11000u) {
        if (r_hi && at < r_hi && at + need > r_lo) {                 /* skip the thunder reserve */
            if (r_lo < need + 0x11000u) break;
            at = (r_lo - need) & ~15u;
            continue;
        }
        uint32_t k = need;
        while (k > 0u && !spu[at + k - 1u]) k--;                      /* highest non-zero byte in the window */
        if (k == 0u) {
            memcpy(spu + at, s_tpk.snd + snd_hdr(), data);
            s_snd_at = at; s_snd_state = 1; s_last_at = at;
            fprintf(stdout, "driver.personal: C204 Tanner sounds at SPU 0x%05X (%u B, below 0x%05X)\n", (unsigned)at, (unsigned)data, (unsigned)top);
            return;
        }
        if (at + k - 1u < need + 0x11000u) break;
        at = (at + k - 1u - need) & ~15u;                            /* the window ends below that byte */
    }
    fprintf(stdout, "driver.personal: C204 Tanner sounds: no free SPU window of %u B (no Tanner sounds this level)\n", (unsigned)need);
}
/* (q) Infrastructure #43, CHI_C204_SNDCH=1 (runtime getenv, default on since C262, =0 off): Tanner's sounds all went to voice 4, which is also
 * where the civilians' horns (driver_chicago.c sx_horn_play, incl. the horns at Tanner), Driver 1's free-channel one-shots
 * (FUN_8004E4B0 takes channel 4 whenever its bookkeeping says free: Tanner's sounds never set it) and, in player cop mode,
 * the siren volume (FUN_8004CF50 every frame) land: each of them cut or muted a footstep / 'Hey!' / door sound, and 'Hey!'
 * + door open in one frame cut each other. Driver 2 plays each Tanner sound with Start3DSoundVolPitch(-1, ..) =
 * GetFreeChannel. Here: Driver 1's own allocator rule (FUN_8004E4B0: a channel is free when +0x41 and its time +0x42 are
 * 0; none free -> the non-looping one with the least time left is keyed off and taken) over the one-shot channels 10..15
 * (0..9 = player engine / idle, skid, horn, sirens, AI engines, speech), and the channel's bookkeeping set like
 * FUN_8004D968 (+0x40 loop 0, +0x42 time = size x 2 / per-frame rate, +0x1C start) so Driver 1 does not take it while it
 * plays. Host-only (M8: the same in a guest player). */
static int sndch_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_SNDCH"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
#define SND_CH0       0x800BD498u      /* Driver 1 channel structs, 0x84 each: +0 voice mask, +0x1C addr, +0x40 loop, +0x41, +0x42 time */
static int snd_channel(uint32_t addr, uint32_t len) {
    int best = -1; uint32_t bt = 0;
    for (int c = 10; c < 16; c++) {
        uint32_t ch = SND_CH0 + 0x84u * (uint32_t)c;
        uint32_t tm = (uint16_t)rdh(ch + 0x42u);
        if (rdb(ch + 0x41u)) continue;
        if (!tm) { best = c; break; }
        if (!rdb(ch + 0x40u) && (best < 0 || tm < bt)) { best = c; bt = tm; }
    }
    if (best < 0) return -1;
    uint32_t ch = SND_CH0 + 0x84u * (uint32_t)best, mask = rd(ch) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v >= 16u) return -1;
    spu_write(0x1F801D8Cu, 1u << v);                         /* key off (Driver 1's SpuSetKey(0) on a stolen channel) */
    /* C226a (Infrastructure #57 07.11., user probe 43: 'a car honks and the walking sound stops'): Driver 1's per-frame sound
     * update FUN_8004CA5C re-applies the 3D volume / pitch (FUN_8004DDA8) of every channel 0..15 with loop 0, time != 0
     * and a tracking position pointer (+0x5C). A Driver 1 AI horn is such a tracked one-shot (at its car); the channel kept
     * its pointer / volume / pitch afterwards, and the next Tanner sound there (time set by us) was re-volumed every frame
     * from the horn car's position and the horn's volume: footsteps / 'Hey!' muted or wrong after a honk. Driver 1's own
     * claim FUN_8004D4D4 clears them; Driver 2 Start3DSoundVolPitch(-1) plays a fixed-position sound (no tracking). */
    if (c226a_on()) wr(ch + 0x5Cu, 0);                      /* no tracking: the update loop leaves the voice alone */
    wrb(ch + 0x40u, 0);
    wrh(ch + 0x42u, (uint16_t)(len > 0xFFFFu ? 0xFFFFu : (len ? len : 1u)));
    wr(ch + 0x1Cu, addr);
    return (int)v;
}
/* Driver 2 Start3DSoundVolPitch(-1, SOUND_BANK_TANNER, s, x, y, z, vol, pitch): y up */
static void snd_play(int s, int32_t x, int32_t y, int32_t z, int32_t vol, uint32_t pitch) {
    if (!snd_on()) return;
    snd_place();
    if (s_snd_state != 1 || s < 0 || s >= snd_count()) return;
    uint8_t* spu = spu_get_ram_ptr();
    uint32_t a = s_snd_at + snd_word(s, 0), rate = snd_word(s, 3);
    if (spu && c582_on() && s_c582_again < 2 && memcmp(spu + a, s_tpk.snd + snd_hdr() + snd_word(s, 0), 16) != 0) {
        s_c582_again++; s_snd_state = 0;                 /* C582: put the bank back into its slot (the slot is nobody's) */
        fprintf(stdout, "driver.personal: C582 f%u Tanner sound bank at SPU 0x%05X overwritten: placed again\n",
                (unsigned)rd(FRAME_CTR), (unsigned)s_snd_at);
        snd_place();
        if (s_snd_state != 1) return;
        a = s_snd_at + snd_word(s, 0);
    }
    if (!spu || memcmp(spu + a, s_tpk.snd + snd_hdr() + snd_word(s, 0), 16) != 0) {   /* overwritten */
        s_snd_state = -1;
        fprintf(stdout, "driver.personal: C204 f%u Tanner sound bank at SPU 0x%05X overwritten: Tanner's sounds off for this level\n",
                (unsigned)rd(FRAME_CTR), (unsigned)s_snd_at);
        return;
    }
    int64_t dx = x - rds(SND_LISTENER), dy = -y + rds(SND_LISTENER + 4u), dz = z - rds(SND_LISTENER + 8u);
    int32_t d = (int32_t)sqrt((double)(dx * dx + dy * dy + dz * dz)), f;
    if (d < 0x400) d = 0x400;
    if (rd(CITY) == 2u) f = 0x578000 / (d + 0x514);
    else {
        int32_t c = d - 9000;
        if (c < 0) c = 0; else if (c > 0x1000) c = 0x1000;
        f = 0x914000 / (d + 0x514);
        if (c) f = (f * (0x1000 - c)) >> 12;
    }
    int32_t v = (f * (10000 + vol)) >> 12;
    if (v < 0) v = 0; else if (v > 10000) v = 10000;
    uint32_t out = (uint32_t)(((v + (v >> 7) + (v >> 3) + (v >> 1)) * rds(SND_MASTER)) >> 14);
    if (out > 0x3FFFu) out = 0x3FFFu;
    uint32_t p = rate * (pitch & 0xFFFFu) / 44100u;
    if (p > 0x3FFFu) p = 0x3FFFu;
    uint32_t voice = SND_VOICE;
    if (sndch_on()) {                                    /* (q) Driver 2 GetFreeChannel: a free channel of its own */
        uint32_t per = (rate * (pitch & 0xFFFFu) >> 12) / 60u;
        int v = snd_channel(a, per ? snd_word(s, 1) * 2u / per : 60u);
        if (v < 0) return;
        voice = (uint32_t)v;
        if (logging()) fprintf(stdout, "driver.personal: C204 snd f%u s%d voice %u\n", (unsigned)rd(FRAME_CTR), s,
                               (unsigned)voice);   /* the voice follows vblank-timed bookkeeping: not a C204 f line */
    }
    uint32_t vr = 0x1F801C00u + 16u * voice;
    spu_write(vr + 0u, out); spu_write(vr + 2u, out);
    spu_write(vr + 4u, p);
    spu_write(vr + 6u, (a >> 3) & 0xFFFFu);
    spu_write(vr + 8u, 0x00FFu); spu_write(vr + 10u, 0x0000u);
    spu_write(0x1F801D88u, 1u << voice);
}

/* ---- the on-foot gate (user 06.11.: "the player can not get out of the car during Driver 1 missions and any minigames
 * (Survival, Pursuit ...); for Driver 2 missions in the future that needs to be possible") ------------------------------
 * The ONE place that decides whether Tanner may get out (and so get into another car): Driver 1's mission number
 * 0x80096808 must be in an allowed range. Default = Take a Ride only: 0x78 / 0x79 Miami (day / night), 0x7A / 0x7B
 * San Francisco, 0x7C Los Angeles, 0x7D / 0x7E New York; the Driver 2 cities (CITY 3, page-2 rows), Newtown and Desert
 * run LA's 0x7C. Refused (not in a range): Undercover missions (the first one = the Interview car park 0xAE, also the
 * extras' Interview row), Driving Games (Getaway 0x46.., Checkpoint 0x50.., Trail Blazer 0x5A.., Survival 0x64..0x67,
 * also in the Driver 2 cities = LA's 0x66, Pursuit 0x6E.., Dirt Track), Training, Car Chase. Replays / Film Director
 * re-run the recorded mission, so they follow the same gate.
 * Future Driver 2 missions: add their mission numbers (or a range) to k_onfoot_missions; nothing else changes. */
static const uint8_t k_onfoot_missions[][2] = {
    { 0x78, 0x7E },                    /* Take a Ride, all 8 cities + Newtown / Desert */
};
static int onfoot_allowed(void) {
    uint32_t m = rd(MISSION_NO);
    for (size_t i = 0; i < sizeof k_onfoot_missions / sizeof k_onfoot_missions[0]; i++)
        if (m >= k_onfoot_missions[i][0] && m <= k_onfoot_missions[i][1]) return 1;
    return 0;
}
static void rcs_load(void) {
    if (s_rcs_ok) return;
    for (uint32_t k = 0; k < 4096u * 2u; k += 2u) {
        uint32_t w = rd(RCOSSIN + 2u * k);
        s_rcs[k] = (int16_t)(w & 0xFFFFu); s_rcs[k + 1] = (int16_t)(w >> 16);
    }
    s_rcs_ok = s_rcs[1024 * 2] == 4096;
    if (!s_rcs_ok) { s_bad = 1; fprintf(stdout, "driver.personal: C204 rcossin table not found, on foot off\n"); }
}

/* mission parse (every game / replay start): Tanner state back to 'in the car', code words as the option wants */
void c204_mission_start(void) {
    /* C419 (Infrastructure #142, load / unload audit): C273T's taken-car group swap and its variant cache are per level. A swap
     * still pending at a quit (s_t_swapped) was 'restored' into the NEXT level's rebuilt group struct (old polygon pointers =
     * crash risk), and the variant cache (s_t_key = group words + model + paint) could match a new level's model at the same
     * buffer addresses (the C42M buffer s_pbuf is reused by every D2 city) and draw the previous level's normals / CLUT
     * variant. Driver 2 builds its car models per level (LoadCarModels). Here: both dropped at every parse, before the
     * enabled check (no guest write: the level init rebuilt the structs). CHI_C419 (runtime, default OFF until tested). */
    {   static int c419 = -1;
        if (c419 < 0) { const char* e = getenv("CHI_C419"); c419 = e && *e == '1'; }
        if (c419) { s_t_swapped = 0; s_t_m = -1; s_t_hdr = 0; memset(s_t_key, 0, sizeof s_t_key); }
    }
    c683_mission_start();                               /* C683 (#237): phase word back to 0 (only written with CHI_C683=1) */
    c886_hud_reset();                                   /* C886 r3: Driver 1's level init sets its felony bar again */
    if (!c204_enabled()) return;
    rcs_load();
    tpk_load();                                         /* 1c: Driver 2's Tanner (once) */
    s_tex_state = 0; s_spot_key = -99;                  /* 1c: place the texture again in this level */
    s_snd_state = 0; s_snd_at = 0;                      /* (f): Tanner's sounds placed again in this level */
    s_c582_again = 0;
    sh_level_start();                                   /* (t): the shadow's band area / CARSHAD looked up again */
    Block b;
    blk_load(&b);
    if (b.flags & F_PARKED) zero_guest(REC_OF(PARK_REC), 0x50u);
    s735_cop = 0;                                       /* C735: the level init sets the player-cop flag again (FUN_8002360C) */
    if (b.flags & F_TAKEN) {                             /* 1b: a restart / replay while driving a taken car */
        for (uint32_t i = 0; i < 65u; i++) wr(PANEL_PL + 4u * i, b.own_panel[i]);
        if (chi_c216_on() && !taken_sound_live(&b)) b.sfx_ok = 0;   /* C216: another map: its own table stays */
        own_sound(&b);
    }
    if (s_c292 == 1) {                                  /* C292: a restart inside the get-out animation of a taken car */
        uint32_t eng = 0, horn = 0;                     /* (only while slot 27 still holds that car's horn: same map) */
        if (!chi_c204_model_sfx(b.take_m, &eng, &horn) || rd(SFX_TAB0 + 16u * 27u) != rd(SFX_TAB0 + 16u * horn)) s_c292 = 0;
    }
    c292_end(&b);
    s_pal_live = 0;
    memset(&b, 0, sizeof b);
    if (s_blk) blk_store(&b);
    code_on_foot(0);
    code_taken(-1);
    code_sound(0);
    code_masks(1);
    code_lock(0);                                       /* (h) no left car in a new level */
    { const char* e = getenv("CHI_C204_PEDLOG"); if (e && *e == '1') fprintf(stdout, "driver.personal: PEDLOG level start pedflag %u fresh %u used %d\n", (unsigned)rd(0x800970D0u), (unsigned)rdb(0x800967BCu), (int)rds(PED_USED)); }
    if (logging()) fprintf(stdout, "driver.personal: C204 level start (mission %02x, city %u)\n", (unsigned)rd(MISSION_NO), (unsigned)rd(CITY));
}

/* ---- (g)/(i) traffic and Tanner (Infrastructure #37; CHI_C204_TRAFFIC=1, default off) ------------------------------
 * Driver 2 civ_ai.c SetUpCivCollFlags: every civilian car's look-ahead box (its colBox, length + extraLength + 93 ahead,
 * extraLength = |FIXEDH(wheel_speed)| x 13, x 4 when steering hard) tested against Tanner's 60 x 60 box (|dy| < 500): a hit
 * = the car brakes for him (brakeLength), carPauseCnt = CAR_PAUSE_START (100) and, while the car is not stopped, a horn
 * (horn to Tanner, max 2 at a time, again after the horn + 0..29 frames). CivControl: once nothing is ahead any more, a car
 * with carPauseCnt > 0 keeps braking while |FIXEDH(wheel_speed)| < 3 and counts it down (= it waits ~3 s for Tanner to get
 * in). Driver 2-driven cars in the Driver 2 cities (C129) run that code itself (c129_tanner); here the same rule for Driver
 * 1-driven traffic: the AI's controls are overridden at GlobalTimeStep's entry (thrust 0 + handbrake = Driver 2's brake),
 * the horn request goes to driver_chicago.c's horn step (chi_c204_horn_state). Pause counters / horn frames live in the
 * guest block (replays re-run them). Host-only (M8: the same loop in guest code). */
static int traffic_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_TRAFFIC"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
#define CAR_PAUSE_START 100
#define LOOK_EXTRA      123            /* 93 x 1.32 */
static int own_box_live(const Block* b, int32_t* hx, int32_t* hz, int32_t* reach);
static int leftcar_on(void);
static int left_valid(const Block* b, int k);
/* C226c (Infrastructure #57 07.11., user probe 43: 'the car I got out of doesn't make other cars notice it - they drive into
 * it'): Driver 2 civ_ai.c SetUpCivCollFlags tests every car in car_data against a civ car's look-ahead box (colBox.vz +
 * |FIXEDH(ws)| x 13 (x 4 when steering > 60) + 93 long), the empty player car included (CONTROL_TYPE_CIV_AI after
 * ChangeCarPlayerToPed), and CivAccel brakes by brakeLength; no horn and no carPauseCnt for a car (those are Tanner's).
 * Driver 1's own traffic AI ignores parked records (state 1), which is what the own car (record 23) and a left taken car
 * are. Here, for the Driver 1-driven civilians (every car in the Driver 1 cities; C129 drives the Driver 2 cities' traffic
 * and sees the left cars itself: PARKMIRROR / mirrored records): an empty car (block empty[]) inside that box -> thrust 0 +
 * handbrake for that frame (the Tanner rule's brake). */
static int empty_in_box(const Block* b, const C204Box2* look, int self, int32_t cy) {
    for (int k = 1; k <= PARK_CAR; k++) {
        if (k == self || !b->empty[k] || !left_valid(b, k)) continue;
        uint32_t a = CAR_OF(k);
        int32_t dy = rds(a + 0x1Cu) - cy;
        if ((dy < 0 ? -dy : dy) >= CAR_DY) continue;
        int32_t hw, hl, reach;
        if (!(k == PARK_CAR && own_box_live(b, &hw, &hl, &reach)) && !chi_c210_car_box(k, &hw, &hl))
            model_box(rdb(a + 2u) & 7u, &hw, &hl);
        if (k == PARK_CAR && hw <= 0) { hw = CAR_HALF_W; hl = CAR_HALF_L; }
        C204Box2 bx[2];
        bx[0] = *look;
        bx[1].x = rds(a + 0x18u); bx[1].z = rds(a + 0x20u); bx[1].theta = rds(a + 0xF8u) & 4095;
        bx[1].len[0] = hl; bx[1].len[1] = hw; bx[1].tanner = 0;
        int32_t dmax = ((bx[0].len[0] + hl) * 3) / 2;
        if (bx[0].x - bx[1].x >= dmax || bx[1].x - bx[0].x >= dmax || bx[0].z - bx[1].z >= dmax || bx[1].z - bx[0].z >= dmax) continue;
        if (c204_bcollided2d(bx, s_rcs, 0)) return k;
    }
    return 0;
}
static int foot_traffic(Block* b) {
    int dirty = 0, foot = traffic_on() && (b->flags & F_FOOT) && b->t.on_foot;
    int empties = 0;
    if (c226c_on() && leftcar_on())
        for (int k = 1; k <= PARK_CAR; k++) if (b->empty[k]) { empties = 1; break; }
    uint32_t fc = rd(FRAME_CTR);
    for (int i = 0; i < N_TRAFFIC; i++) {
        uint32_t r = REC_OF(i), a = CAR_OF(i + 1);
        uint8_t st = rdb(r + 1u), m = rdb(r + 0x10u) & 7u;
        if ((st != 2 && st != 3) || rdb(r) != i || m < 2 || m > 5 || rdb(r + 5u)) {    /* Driver 1-driven civilian traffic */
            if (b->pause[i]) { b->pause[i] = 0; dirty = 1; }
            continue;
        }
        int32_t ws = rds(a + 0x104u) * 100 / SCALE, fx = (ws + 2048) >> 12;
        int hit = 0, car_hit = 0;
        if (empties) {                                         /* C226c: Driver 2's box against the empty cars */
            int32_t hw, hl;
            if (!chi_c210_car_box(i + 1, &hw, &hl)) model_box(m, &hw, &hl);
            int32_t extra = (fx < 0 ? -fx : fx) * ((rds(a + 0xF4u) < 61 && rds(a + 0xF4u) > -61) ? 13 : 4) * SCALE / 100;
            int32_t h = rds(a + 0xF8u) & 4095, fwd = extra + LOOK_EXTRA;
            C204Box2 lk;
            lk.x = rds(a + 0x18u) + ((s_rcs[h * 2] * fwd) >> 12);
            lk.z = rds(a + 0x20u) + ((s_rcs[h * 2 + 1] * fwd) >> 12);
            lk.theta = h; lk.len[0] = hl + fwd; lk.len[1] = hw; lk.tanner = 0;
            car_hit = empty_in_box(b, &lk, i + 1, rds(a + 0x1Cu));
            if (car_hit && logging() && (fc & 15u) == 0u)
                fprintf(stdout, "driver.personal: C204 f%u traffic car %d brakes for the empty car %d (speed %d)\n", (unsigned)fc, i + 1, car_hit, (int)fx);
        }
        if (foot) {
            int32_t cy = rds(a + 0x1Cu);
            int32_t hw, hl;
            if (!chi_c210_car_box(i + 1, &hw, &hl)) model_box(m, &hw, &hl);
            int32_t extra = (fx < 0 ? -fx : fx) * ((rds(a + 0xF4u) < 61 && rds(a + 0xF4u) > -61) ? 13 : 4) * SCALE / 100;
            int32_t h = rds(a + 0xF8u) & 4095, fwd = extra + LOOK_EXTRA;
            C204Box2 bx[2];
            bx[0].x = rds(a + 0x18u) + ((s_rcs[h * 2] * fwd) >> 12);
            bx[0].z = rds(a + 0x20u) + ((s_rcs[h * 2 + 1] * fwd) >> 12);
            bx[0].theta = h; bx[0].len[0] = hl + fwd; bx[0].len[1] = hw; bx[0].tanner = 0;
            bx[1].x = b->t.x; bx[1].z = b->t.z; bx[1].theta = b->t.dir & 4095;
            bx[1].len[0] = bx[1].len[1] = C210K(TANNER_CAR_HALF); bx[1].tanner = 1;
            int32_t dy = cy - b->t.y;
            if ((dy < 0 ? -dy : dy) < CAR_DY && (bx[0].x - bx[1].x < 6000 && bx[1].x - bx[0].x < 6000) &&
                (bx[0].z - bx[1].z < 6000 && bx[1].z - bx[0].z < 6000) && c204_bcollided2d(bx, s_rcs, 0))
                hit = 1;
        }
        if (logging() && hit && !b->pause[i])
            fprintf(stdout, "driver.personal: C204 f%u traffic car %d brakes for Tanner (speed %d)\n", (unsigned)fc, i + 1, (int)fx);
        if (logging() && !hit && b->pause[i] == 1 && fx < 3 && fx > -3)
            fprintf(stdout, "driver.personal: C204 f%u traffic car %d drives on after the pause\n", (unsigned)fc, i + 1);
        if (hit) {
            if (b->pause[i] != CAR_PAUSE_START) { b->pause[i] = CAR_PAUSE_START; dirty = 1; }
            if (fx > 2 || fx < -2) { b->horn_f[i] = fc | 1u; dirty = 1; }       /* still driving: horn to Tanner */
        } else if (b->pause[i] > 0 && fx < 3 && fx > -3) {
            b->pause[i]--; dirty = 1;
        }
        if (hit || b->pause[i] > 0 || car_hit) {               /* Driver 2: brake for him / wait for him / an empty car */
            wr(a + 0xF0u, 0); wr(a + 0xFCu, 1);
        }
    }
    return dirty;
}
/* driver_chicago.c horn step: 1 = Driver 2 wants car c's horn (blocked by Tanner in the last 8 game frames), 0 = not */
int chi_c204_horn_state(int c) {
    if (!s_blk || !c204_enabled() || !traffic_on() || c < 1 || c > N_TRAFFIC || rd(s_blk) != C204_MAGIC) return 0;
    uint32_t f = rd(s_blk + (uint32_t)offsetof(Block, horn_f) + 4u * (uint32_t)(c - 1));
    return f && rd(FRAME_CTR) - (f & ~1u) < 8u;
}
/* driver_chicago.c C129: Tanner on foot (position in Driver 1 units, car y) for Driver 2's Tanner collider */
int chi_c204_tanner_traffic(int32_t* x, int32_t* y, int32_t* z, int32_t* dir) {
    if (!s_blk || !c204_enabled() || !traffic_on() || rd(s_blk) != C204_MAGIC) return 0;
    Block b;
    blk_load(&b);
    if (!(b.flags & F_FOOT) || !b.t.on_foot) return 0;
    *x = b.t.x; *y = b.t.y; *z = b.t.z; *dir = b.t.dir & 4095;
    return 1;
}

/* ---- (h) the car Tanner leaves (Infrastructure #41; CHI_C204_LEFTCAR=1, runtime getenv, default on since C262, =0 off) -----------------
 * Driver 2 players.c ChangeCarPlayerToPed: controlType CIV_AI, wheel_angle 0, thrustState CIV_AI_THRUST_STOP, ctrlState
 * CIV_AI_CTRL_EMPTY. The car stays a full car: in the physics and in the car-car collisions (traffic, cops, the player's
 * next car; Tanner's collider already tests it), CivControl -> CivAccel returns 0 for THRUST_STOP (no thrust, no brake),
 * the steering stays at 0, and wheelforces.c GetFrictionScalesDriver1 locks all four wheels of a THRUST_STOP car: it rolls
 * out, skids to rest on its locked wheels and does not creep away on a slope. Here, every game frame at GlobalTimeStep's
 * entry (after Driver 1's dispatcher, before StepCars): each flagged car (own car = car 24 / record 23; a left taken car
 * = its traffic record, state 1, road -1) is put into the active car list if Driver 1 did not (record 23 is
 * never dispatched; a parked record drops out after 20 still frames), as an AI car (+3 = 0) with thrust / steer /
 * handbrake / wheelspin 0 (Driver 1's speed controller ran on a parked record: overridden), and the lock words make all
 * four wheels lock. A flag is cleared when its car is taken again, pinged out or its record reused. Replays / rewinds:
 * flags in the guest block. Host-only binding (M8: the same loop as guest code; the lock words are exe words). */
static int leftcar_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_LEFTCAR"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
/* ---- C221 (Infrastructure #53 07.11.; CHI_C204_LEFTBOX, runtime getenv, only within CHI_C204_LEFTCAR) ------------------
 * The car Tanner leaves keeps its car-car box. Driver 2 handling.c initOBox: every car's oBox = car_cosmetics[model].colBox
 * (x 14/16 for a pursuer), whoever drives it; players.c ChangeCarPlayerToPed leaves the car in its car_data slot. Driver 1's
 * box choice (exe BOXCAVE c42m + CBOX c150) gives PBX / PBZ (+ CBXT[0].cz) to the car POINTER car 0 only; a model-0 car in
 * another slot reads CBXT[0]'s half sizes, which are 0 -> Driver 1's 186 x 520. So parking the own car in car 24 grew its box
 * at once (Havana's Mini 124 x 277 -> 186 x 520: +62 a side, +243 front / back) and a car standing next to / behind it (the
 * Driver 2-driven special at Havana's start waits alongside, gap 11) was suddenly 51 deep inside it -> Driver 1's push-out
 * threw the left car 400-3000 away. Fix: while the own car stands empty in car 24 (in the physics = LEFTCAR), CBXT[0]'s half
 * sizes = the own car's PBX / PBZ as stashed at the exit (only model-0 cars outside slot 0 read them: car 0 takes BOXCAVE's
 * PBX / PBZ, AI models are 1-5), car 24's broad-phase reach (+0x16) = the own car's. Written here at GlobalTimeStep's entry
 * (left_cars_step, before the pairs, replay-exact) and by driver_chicago.c cbx_vblank / the reach loop through
 * chi_c204_left_own_box (same value from the same guest words, so the vblank writers never undo it). Left taken cars keep
 * their model's CBXT / SPBX box anyway. Not covered: CBXT[0].cz while Tanner drives a taken car (car 24 then takes the taken
 * model's centre offset, <= 40). Host-only (M8: the same two stores in the guest exit routine / timestep hook). */
static int leftbox_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_LEFTBOX"); v = !(e && *e == '0'); }   /* default on (tested 07.11.) */
    return v;
}
static int own_box_live(const Block* b, int32_t* hx, int32_t* hz, int32_t* reach) {
    if (!leftcar_on() || !leftbox_on() || b->magic != C204_MAGIC || !(b->flags & F_PARKED) || !b->empty[PARK_CAR]) return 0;
    if (rdb(REC_OF(PARK_REC) + 1u) != 1 || b->own_bx <= 0 || b->own_bz <= 0 || b->own_bx > 0x7FFF || b->own_bz > 0x7FFF) return 0;
    *hx = b->own_bx; *hz = b->own_bz; *reach = b->own_reach;
    return 1;
}
static void own_box_step(const Block* b) {
    if (!leftcar_on() || !leftbox_on()) return;          /* switch off: CBXT / +0x16 untouched (#41 / #52's car) */
    int32_t hx, hz, re;
    uint32_t v = 0;
    if (own_box_live(b, &hx, &hz, &re)) {
        v = (uint32_t)hx | (uint32_t)hz << 16;
        if (rdh(CAR_OF(PARK_CAR) + 0x16u) != (int16_t)re) wrh(CAR_OF(PARK_CAR) + 0x16u, (uint16_t)(int16_t)re);
    }
    if (rd(CBXT_TAB) != v) wr(CBXT_TAB, v);              /* entry 0 half x | half z << 16 (cbx_vblank: 0 when not live) */
}
/* driver_chicago.c cbx_vblank / C40 reach loop / C129 c3_box: 1 = car 24 is the empty own car, its box half sizes + reach */
int chi_c204_left_own_box(int32_t* hx, int32_t* hz, int32_t* reach) {
    if (!s_blk || !c204_enabled() || !leftcar_on() || !leftbox_on() || rd(s_blk) != C204_MAGIC) return 0;
    Block b;                                             /* the fields own_box_live reads, straight from the guest block */
    memset(&b, 0, sizeof b);
    b.magic = C204_MAGIC;
    b.flags = rd(s_blk + (uint32_t)offsetof(Block, flags));
    b.empty[PARK_CAR] = rdb(s_blk + (uint32_t)offsetof(Block, empty) + PARK_CAR);
    b.own_bx = rds(s_blk + (uint32_t)offsetof(Block, own_bx));
    b.own_bz = rds(s_blk + (uint32_t)offsetof(Block, own_bz));
    b.own_reach = rds(s_blk + (uint32_t)offsetof(Block, own_reach));
    return own_box_live(&b, hx, hz, reach);
}
static int left_valid(const Block* b, int k) {
    if (k == PARK_CAR) return (b->flags & F_PARKED) && rdb(REC_OF(PARK_REC) + 1u) == 1;
    if (k < 1 || k > N_TRAFFIC) return 0;
    uint32_t r = REC_OF(k - 1);
    return rdb(r + 1u) == 1 && rdb(r) + 1 == k && rd(r + 0x28u) == 0xFFFFFFFFu;   /* +0xB counts down: no token */
}
/* C507 (Infrastructure #175, CHI_C507=1 in driver_chicago.c, runtime, default OFF; user probe 54: 'parked cars spawned on hills
 * roll down'): Driver 2 wheelforces.c GetFrictionScalesDriver1 locks all four wheels of every civ car in thrustState STOP
 * (parked / stopping at a node / empty; not DIED_WITH_MUSIC), AddWheelForcesDriver1 then takes the flat ground normal for a slow
 * locked wheel and GlobalTimeStep's rest rule zeroes it: a parked car stays put on a hill until a hit moves it. Our Driver 2
 * cars (C129, record state 10) got Driver 1's free-rolling wheels (thrust 0, no brake). The C129 control pass marks such a car
 * (chi_c507_mark); here its empty[] byte becomes C220's 2 = the same lock words / flat normal / rest words as a car Tanner
 * left (Driver 2's rule exactly), cleared again the frame after it drives off. Host-only binding (M8: same as C220). */
static int c507_car(int k) {                     /* a traffic car whose record is its own and Driver 2-driven (state 10) */
    if (k < 1 || k > N_TRAFFIC) return 0;
    uint32_t r = REC_OF(k - 1);
    return rdb(r) + 1 == k && rdb(r + 1u) == 10u;
}
void chi_c507_begin(void) { }
/* called by the C129 control pass (GlobalTimeStep entry, after left_cars_step, before the physics) for every driven car: its
 * empty[] byte = 2 while parked, 0 once it drives; all state lives in guest memory (replay / rewind exact). left_cars_step
 * keeps such a byte (state 10 + 2 = C507's) and the lock words on; this pass switches them on for a first one. */
void chi_c507_mark(int car, int on) {
    if (!lefthold_on() || !c507_car(car)) return;
    if (!s_blk && on) {   /* the block exists from the first parked car on, live and in its replay alike (blk_store: only with flags) */
        Block z; memset(&z, 0, sizeof z);
        s_blk = psx_mod_alloc_guest_memory((uint32_t)((sizeof z + 15u) & ~15u), 16u);
        if (!s_blk) return;
        if (logging()) fprintf(stdout, "driver.personal: C204 block at %08x (%u B)\n", (unsigned)s_blk, (unsigned)sizeof z);   /* #181: as blk_store (runner helpers read it) */
        blk_store(&z);
    }
    if (!s_blk || rd(s_blk) != C204_MAGIC) return;
    uint32_t a = s_blk + (uint32_t)offsetof(Block, empty) + (uint32_t)car;
    uint8_t want = on ? 2u : 0u, cur = rdb(a);
    if (cur == want || (!on && cur != 2u)) return;
    wrb(a, want);
    if (on && !s_left_any) code_lock(1);
    { static int l7 = -1; if (l7 < 0) { const char* e = getenv("CHI_C507_LOG"); l7 = e && *e == '1'; }
      if (l7) fprintf(stdout, "driver.personal: C507M f%u car %d -> %u lock %d pos %d %d ws %d" "%c", (unsigned)rd(FRAME_CTR), car, (unsigned)want, s_left_any,
                      (int)rds(CAR_OF(car) + 0x18u), (int)rds(CAR_OF(car) + 0x20u), (int)rds(CAR_OF(car) + 0x104u), 10); }
}
/* C595 (Infrastructure #199 21.11., user probe 56 F4: 'a car Tanner got out of loses wall / object collision, car-car still
 * works'; CHI_C595=1 runtime, default OFF). Driver 2 objcoll.c DoScenaryCollisions runs CheckScenaryCollisions for every car with
 * a control type, the empty CIV_AI car included (players.c ChangeCarPlayerToPed). Driver 1 runs it for car 0, for car 23 in
 * its two-car modes (FUN_8004C15C) and in FUN_80014F28 for AI records 0..21 only when record +1 != 0 and (+2 == 1 or a cop +5).
 * The own car Tanner leaves sits in car 24 / record 23 = outside that loop, so it never touched a wall again; a left taken
 * car (records 0..21, zeroed by leave_taken) had +2 = 0 until something rammed it. Fix: every left car's record +2 = 1 = Driver
 * 1's own rule for its empty mission cars (FUN_8001AF2C: state 7 + '+2 = 1') and for a parked car once hit (FUN_80013B80), and
 * while the own car stands empty the loop bound 0x16 -> 0x18 (slti at 0x80014F98: records 22 / 23 too) - only while record 22
 * would not qualify itself (a live record 22 with +2 / cop = Driver 1's car 23, which FUN_8004C15C may already test). Beyond
 * Driver 2 (flagged): Driver 2 skips an empty CIV_AI car until totalDamage != 0 (a push damages it there first); ours tests it
 * from the exit on, as Driver 1's empty cars. Host-only binding (M8: the same byte store + bound switch in the guest exit
 * routine / timestep hook). */
#define W_SCENLOOP       0x80014F98u
#define W_SCENLOOP_ORIG  0x2A420016u          /* slti v0, s2, 0x16 */
#define W_SCENLOOP_24    0x2A420018u          /* slti v0, s2, 0x18 */
static int c595_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C595"); v = e && *e == '1'; }
    return v;
}
static void c595_loop(int on) {
    static int bad;
    if (!c595_on() || bad) return;
    uint32_t want = on ? W_SCENLOOP_24 : W_SCENLOOP_ORIG, alt = on ? W_SCENLOOP_ORIG : W_SCENLOOP_24, w = rd(W_SCENLOOP);
    if (w == want) return;
    if (w != alt) { bad = 1; fprintf(stdout, "driver.personal: C595 code word %08x is %08x, scenery loop left alone\n", (unsigned)W_SCENLOOP, (unsigned)w); return; }
    psx_mod_write_code_word(W_SCENLOOP, want);
    if (logging()) fprintf(stdout, "driver.personal: C595 f%u scenery loop -> %d records\n", (unsigned)rd(FRAME_CTR), on ? 24 : 22);
}
static void c595_left(int k) {                   /* a live left car: its record takes Driver 1's scenery test */
    if (!c595_on()) return;
    uint32_t r = k == PARK_CAR ? REC_OF(PARK_REC) : REC_OF(k - 1);
    if (rdb(r + 2u) != 1u) {
        wrb(r + 2u, 1u);
        if (logging()) fprintf(stdout, "driver.personal: C595 f%u left car %d: scenery collisions on (record +2 = 1)\n", (unsigned)rd(FRAME_CTR), k);
    }
}
static void left_cars_step(void) {
    if (!c204_enabled() || !s_blk || rd(s_blk) != C204_MAGIC) { if (s_blk) code_lock(0); c595_loop(0); return; }
    Block b;
    blk_load(&b);
    int any = 0, dirty = 0, own_live = 0;
    for (int k = 1; k <= PARK_CAR; k++) {
        if (b.empty[k] == 2u && c507_car(k) && !left_valid(&b, k)) {   /* C507: a parked Driver 2 car (the C129 pass owns it) */
            any = 1;
            static int l7 = -1; if (l7 < 0) { const char* e = getenv("CHI_C507_LOG"); l7 = e && *e == '1'; }
            if (l7 && (rd(FRAME_CTR) % 150u) == 0u) {
                uint32_t a = CAR_OF(k);
                fprintf(stdout, "driver.personal: C507 f%u hold car %d pos %d %d %d m11 %d locked %d%d%d%d\n", (unsigned)rd(FRAME_CTR), k,
                        (int)rds(a + 0x18u), (int)rds(a + 0x1Cu), (int)rds(a + 0x20u), (int)(int16_t)rdh(a + 0x0Cu),
                        rdb(a + 0x79u), rdb(a + 0x7Du), rdb(a + 0x81u), rdb(a + 0x85u));
            }
            continue;
        }
        if (!b.empty[k]) continue;
        if (!left_valid(&b, k)) {
            if (logging() && k <= N_TRAFFIC) {
                uint32_t r = REC_OF(k - 1);
                fprintf(stdout, "driver.personal: C204 f%u empty car %d gone: record state %d id %d +B %02x road %08x model %d\n",
                        (unsigned)rd(FRAME_CTR), k, rdb(r + 1u), rdb(r), rdb(r + 0xBu), (unsigned)rd(r + 0x28u), rdb(r + 0x10u));
            }
            b.empty[k] = 0; dirty = 1; continue;
        }
        any = 1;
        c595_left(k);                                    /* C595: Driver 1's scenery test for the empty car */
        if (k == PARK_CAR) own_live = 1;
        {   /* C220: 2 = Driver 2's flat ground normal for its slow locked wheels (code_flat) */
            uint8_t want = lefthold_on() ? 2u : 1u;
            if (b.empty[k] != want) { b.empty[k] = want; dirty = 1; }
        }
        /* the list holds PHYSICAL car pointers (Driver 1 adds 0x0009B0A4 + ...: NOTES C42E): compare / add that form, else a
         * dispatched record (a left taken car) is stepped twice per frame */
        uint32_t a = CAR_OF(k), n = rd(ACTIVE_N), in = 0;
        for (uint32_t i = 0; i < n && i < 26u; i++) if ((rd(ACTIVE_LIST + 4u * i) & 0x1FFFFFFFu) == (a & 0x1FFFFFFFu)) { in = 1; break; }
        if (!in && n < 26u) { wr(ACTIVE_LIST + 4u * n, a & 0x1FFFFFFFu); wr(ACTIVE_N, n + 1u); }
        wrb(a + 3u, 0);                                  /* CONTROL_TYPE_CIV_AI */
        wr(a + 0xF0u, 0); wr(a + 0xF4u, 0);              /* CivAccel 0 for THRUST_STOP, wheel_angle 0 */
        wr(a + 0xFCu, 0); wr(a + 0x100u, 0);             /* no handbrake / wheelspin: the locked wheels hold it */
        if (logging() && (rd(FRAME_CTR) & 15u) == 0u)
            fprintf(stdout, "driver.personal: C204 f%u empty car %d id %d pos %d %d %d ws %d speed %d locked %d%d%d%d list %u/%u w12c %d\n",
                    (unsigned)rd(FRAME_CTR), k, (int)rdb(a), (int)rds(a + 0x18u), (int)rds(a + 0x1Cu), (int)rds(a + 0x20u),
                    (int)rds(a + 0x104u), (int)rds(a + 0x108u), rdb(a + 0x79u), rdb(a + 0x7Du), rdb(a + 0x81u), rdb(a + 0x85u),
                    (unsigned)in, (unsigned)rd(ACTIVE_N), (int)rdh(a + 0x12Cu));
    }
    if (dirty) blk_store(&b);
    code_lock(any);
    {   /* C595 test aid (devtest only, never in a probe): CHI_C595_SHOVE=<file> 'car vx vz frames' = that car's linear velocity
         * (+0x40 / +0x48) set at this timestep entry for `frames` game frames (the runner's byte pokes were not atomic: a sign
         * change passed 0x00FFxxxx-type values = 4000-unit jumps) */
        static int sh = -1; static const char* sf; static int32_t scar, svx, svz, sn;
        if (sh < 0) { sf = getenv("CHI_C595_SHOVE"); sh = sf && *sf ? 1 : 0; }
        if (sh) {
            FILE* f = fopen(sf, "r");
            if (f) { int c_, n_; long x_, z_; if (fscanf(f, "%d %ld %ld %d", &c_, &x_, &z_, &n_) == 4) { scar = c_; svx = (int32_t)x_; svz = (int32_t)z_; sn = n_; } fclose(f); remove(sf); }
            if (sn > 0 && scar >= 0 && scar < 26) { wr(CAR_OF(scar) + 0x40u, (uint32_t)svx); wr(CAR_OF(scar) + 0x48u, (uint32_t)svz); sn--; }
        }
    }
    {   /* C595: records 22 / 23 join FUN_80014F28's loop while the own car stands empty (record 22 only if it would not qualify) */
        uint32_t r22 = REC_OF(22);
        int q22 = rdb(r22 + 1u) != 0u && (rdb(r22 + 2u) == 1u || rdb(r22 + 5u) != 0u);
        c595_loop(own_live && !q22);
    }
    own_box_step(&b);                                    /* C221: before this timestep's car-car pairs */
}
static void left_mark(Block* b, int k, int on) {
    if (k > 0 && k < 32) b->empty[k] = (uint8_t)(on && leftcar_on());
}

/* GlobalTimeStep entry (after the AI dispatcher): the parked car joins the physics */
/* C886 (#369) test aid CHI_C886_KICK=<file> (devtest only, never in a probe; like CHI_C595_SHOVE): 'vy wx wy wz frames' = car 0's
 * linear y velocity (+0x44) and angular velocity (+0x4C / +0x50 / +0x54) set at this timestep entry for `frames` game frames while
 * car 0 is the player's car (a jump / a roll for the LEAVE CAR proof runs; the runner's byte pokes are not atomic) */
static void c886_kick(void) {
    static int on = -1; static const char* f; static int32_t v[4], n;
    if (on < 0) { f = getenv("CHI_C886_KICK"); on = f && *f ? 1 : 0; }
    if (!on) return;
    FILE* fp = fopen(f, "r");
    if (fp) {
        long a, b, c, d; int m;
        if (fscanf(fp, "%ld %ld %ld %ld %d", &a, &b, &c, &d, &m) == 5) { v[0] = (int32_t)a; v[1] = (int32_t)b; v[2] = (int32_t)c; v[3] = (int32_t)d; n = m; }
        fclose(fp); remove(f);
    }
    if (n > 0 && rdb(CAR0 + 3u) == 1u) {
        wr(CAR0 + 0x44u, (uint32_t)v[0]); wr(CAR0 + 0x4Cu, (uint32_t)v[1]); wr(CAR0 + 0x50u, (uint32_t)v[2]); wr(CAR0 + 0x54u, (uint32_t)v[3]);
        n--;
    }
}
void c204_timestep(void) {
    c683_timestep();                                      /* C683 (#237): Driver 2's wrecked-car pad lock (CHI_C683=1) */
    c886_kick();                                          /* C886 (#369) test aid (CHI_C886_KICK only) */
    if ((traffic_on() || (c226c_on() && leftcar_on())) && c204_enabled() && s_blk && s_rcs_ok && !s_bad) {   /* (g)/(i), C226c */
        Block b;
        blk_load(&b);
        if (b.magic == C204_MAGIC && foot_traffic(&b)) blk_store(&b);
    }
    /* 1a: the parked car stays OUT of the physics (a still, drawn car). In the physics (as AI, +3 = 0, or player-type,
     * +3 = 1) it started to creep away ~105 frames after parking on Chicago's sloped start street (cause open, stage 2,
     * together with traffic / Tanner collisions against it). CHI_C204_PARKPHYS=1 = in the physics (test). */
    if (leftcar_on()) { left_cars_step(); return; }       /* (h): Driver 2's empty car (own car + left taken cars) */
    static int phys = -1;
    if (phys < 0) { const char* e = getenv("CHI_C204_PARKPHYS"); phys = e && *e == '1'; }
    if (!phys || !c204_enabled() || !s_blk) return;
    Block b;
    blk_load(&b);
    if (!(b.flags & F_PARKED) || rdb(REC_OF(PARK_REC) + 1u) != 1) return;
    uint32_t n = rd(ACTIVE_N);
    if (n >= 26u) return;
    for (uint32_t k = 0; k < n; k++) if (rd(ACTIVE_LIST + 4u * k) == CAR_OF(PARK_CAR)) return;
    /* stepped like the player's car standing still (+3 = 1: StepOneCar's player branch holds a car at rest on a slope;
     * as an AI car (+3 = 0) without the AI speed controller it crept down Chicago's sloped start street) */
    wrb(CAR_OF(PARK_CAR) + 3u, 1);
    wr(CAR_OF(PARK_CAR) + 0xF0u, 0); wr(CAR_OF(PARK_CAR) + 0xF4u, 0); wr(CAR_OF(PARK_CAR) + 0xFCu, 1);
    wr(ACTIVE_LIST + 4u * n, CAR_OF(PARK_CAR));
    wr(ACTIVE_N, n + 1u);
}

/* (e) Driver 2 DoPlayerSounds: car_sound_timer counts down; at 4 the engine-start sound (Tanner bank s4, (f)), at 0
 * the engine plays again (car_is_sounding 0). Returns 1 when the block changed. */
static int snd_tick(Block* b) {
    if (b->snd_timer <= 0) return 0;
    if (--b->snd_timer == 4)                              /* Driver 2: engine start, Tanner bank s4, -2500, pitch 3072 */
        snd_play(4, rds(CAR0 + 0x18u), rds(CAR0 + 0x1Cu), rds(CAR0 + 0x20u), -2500, 3072u);
    if (b->snd_timer == 0) b->snd = 0;
    return 1;
}
/* (d) Driver 2 SetupGetOutCar / SetupGetInCar: camera view 5, fixed beside the car (400 sideways, 800 behind, 200 up,
 * x 1.32), turning to follow Tanner (= car 0); Driver 1's fixed camera mode 5 = Driver 2's PlaceCameraAtLocation */
#define REPLAY_FLAG   0x80096899u      /* byte: a replay plays (Driver 2 NoPlayerControl: no view-5 camera) */
static void door_cam_start(Block* b, const C204Car* car, int side) {
    if (!door_cam_on() || rdb(REPLAY_FLAG)) return;
    C204Env e;
    env_init(&e);
    int32_t cx, cy, cz;
    c204_door_camera(&e, car, side, &cx, &cy, &cz);
    if (!b->door) b->door_track = rdb(CAM_TRACK);
    b->door = 1; b->door_x = cx; b->door_y = -cy; b->door_z = cz;
}
static void door_cam_apply(const Block* b) {
    if (!b->door) return;
    wrb(CAM_MODE, 5);
    wr(CAM_TARGET, 0);
    wrb(CAM_TRACK, 1);
    wr(CAM_POSW, (uint32_t)b->door_x); wr(CAM_POSW + 4u, (uint32_t)b->door_y); wr(CAM_POSW + 8u, (uint32_t)b->door_z);
}
/* Driver 2 ChangeCarPlayerToPed / ChangePedPlayerToCar: cameraView = view, cameraAngle = car direction + 1536 */
static void door_cam_end(Block* b, int view, int car_dir, int entering) {
    int live = !rdb(REPLAY_FLAG);
    if (b->door) wrb(CAM_TRACK, (uint8_t)b->door_track);
    if (entering || b->door) wrb(CAM_MODE, (uint8_t)view);
    b->door = 0;
    if (live && door_cam_on()) wr(CAM_YAW, (uint32_t)((car_dir + 1536) & 4095));
}

/* ---- (n)/(r) the car's lights and controls when Tanner gets out (Infrastructure #43; CHI_C204_EXIT=1, runtime getenv,
 * default on since C262, =0 off). Driver 2 (pedest.c PedGetOutCar -> players.c ChangeCarPlayerToPed at the END of the get-out animation,
 * frame1 > 14): the car stays the player's car with its lights / siren while Tanner climbs out, then becomes an empty
 * civilian car (cars.c: no AddNightLights / siren for CIV_AI + THRUST_STOP + CTRL_EMPTY), horn.on = 0 for a car with a
 * siren, the skid + wheel-noise channels stopped. Driver 1 draws the player-car effects from car 0, which is Tanner's body
 * on foot: the police light bar (FUN_80046000(0) in the frame draw, while 0x80096840 && 0x80097080), the siren voice
 * (channel 4 at volume 1000, FUN_8004CF50), the skid sound / tyre smoke (FUN_8002054C(0): car 0's wheel bytes +0x78.. and
 * handbrake +0xFC kept from the last ProcessCarPad, which no longer runs) - all followed him.
 * Here: during the get-out animation car 0 keeps the left car's pose (its light bar / smoke stay on the car, Driver 2's
 * timing); when it ends: the siren / horn word 0 (horn.on = 0), the player-cop flag 0x80096840 saved and 0 while he is out
 * of the own car (no light bar / siren on Tanner or on a taken civilian car; back with the own car), the siren voice
 * silenced, and car 0's wheel / handbrake state cleared on every on-foot frame (the skid voice and smoke stop). The left
 * car itself: parked (lights off, Driver 1's parked rule) or, with CHI_C204_LEFTCAR, Driver 2's empty car with handbrake 0.
 * Host-only binding (M8: the same writes from a guest routine). */
static int exit_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_EXIT"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
#define SIREN_W       0x80097080u      /* R1 siren toggle (player cop mode) / horn held */
#define COP_FLAG      0x80096840u      /* Driver 1's player-cop flag (C157b: from COPF at the level start) */
static void c714_drawmat(void) {      /* C714: DrawCar 0x8003A698's draw matrix of car 0 (rows 0 / 2 negated; the unscaled one it leaves behind) */
    static const uint32_t x[5] = { 0xFFFFFFFFu, 0x0000FFFFu, 0u, 0xFFFFFFFFu, 0x0000FFFFu };
    for (uint32_t k = 0; k < 5u; k++) wr(0x800AF6A0u + 4u * k, rd(CAR0 + 4u + 4u * k) ^ x[k]);
}
static void body_write(const Block* b) {
    write_body(&b->t);
    if (c714_on() && !s_c714_bad && (b->flags & F_FOOT) && b->t.state != C204_ST_GETOUT && b->t.state != C204_ST_GETIN &&
        rdb(0x80096899u) == 0u)
        c714_drawmat();                                    /* C714: first-person on foot looks along Tanner's heading */
    if (!exit_on() || b->t.state != C204_ST_GETOUT || b->left_car < 1 || b->left_car > PARK_CAR) return;
    uint32_t l = CAR_OF(b->left_car);                      /* the get-out animation: car 0 = the car (Driver 2's timing) */
    copy_guest(CAR0 + 4u, l + 4u, 0x3Cu);                    /* matrix, position, orientation */
    copy_guest(CAR0 + 0xC8u, l + 0xC8u, 12u);
    wr(CAR0 + 0xF8u, rd(l + 0xF8u));
}
static void voice_volume_off(uint32_t ch) {
    uint32_t mask = rd(SND_CH0 + 0x84u * ch) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v < 24u) { spu_write(0x1F801C00u + 16u * v, 0); spu_write(0x1F801C02u + 16u * v, 0); }
}
/* C735 (Infrastructure #276, user probe 67 29.11. snapshot 145731: 'i stole a parked police car ... besides the honk. instead,
 * the police car siren should play'). Driver 2 (REDRIVER2 gamesnd.c CarHasSiren: residentCarModels[model] == 0 = the police
 * model -> the level's cop siren, SOUND_BANK_VOICES sample 0, on the player's third channel; handling.c: for a siren car the horn
 * button TOGGLES horn.on (lastPad edge, ^= 8) instead of holding the horn; UpdatePlayerSounds keys the siren while horn.on).
 * Driver 1 has the same rule for its player police car (FUN_8001FF24 toggles 0x80097080 ^= 8 on the horn edge when the
 * player-cop flag 0x80096840 is set; FUN_8004CF50 holds channel 4 on bank-0 entry 4 = the siren at 1000 / -10000; FUN_800230B0
 * plays no horn then). A taken car never got that flag (exit_fx_back gives it back to the OWN car only) -> the stolen police
 * car honked. CHI_C735=1 (runtime, default OFF): in a Driver 2 city a taken police-model car (C699's parked police car,
 * model 1) gets the player-cop flag while Tanner drives it (siren off at the start, channel 4 keyed on the siren loop as C204
 * (n) does for the own car); when he gets out (exit_fx_done) the flag goes back to 0 without being saved as the own car's.
 * Entry 4 = the city's Driver 2 siren (C137). Driver 1 cities: no police car can be taken there (C682 / C699 are Driver 2
 * cities only; Driver 1 itself has no on-foot) -> unchanged. Host-only binding (M8: the same two guest word writes + the
 * channel-4 key-on from a guest routine). */
static int c735_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C735"); v = e && *e == '1'; } return v; }
static int s735_cop;                                          /* 1 = the flag belongs to the taken police car (host state) */
int chi_c851_spc_siren(int m);                                /* C851 (#361, driver_chicago.c): a taken siren special (model 5) */
static void c735_take(const Block* b) {
    if (!c735_on() || chi_c204_d2_city() < 0 || (b->take_m != 1 && !chi_c851_spc_siren(b->take_m)) || rd(COP_FLAG)) return;
    wr(SIREN_W, 0);
    wr(COP_FLAG, 1u);
    wr(SND_CH0 + 0x84u * 4u + 0x1Cu, 0);                      /* channel 4 re-keyed on the siren loop (bank-0 entry 4) */
    chi_c204_sx_restart(4u, 4u);
    s735_cop = 1;
    if (logging()) fprintf(stdout, "driver.personal: C735 f%u taken police car: player-cop flag 1 (horn button = siren, Driver 2 CarHasSiren)\n",
                           (unsigned)rd(FRAME_CTR));
}
static void c735_leave(void) {
    if (!s735_cop) return;
    s735_cop = 0;
    wr(SIREN_W, 0);
    wr(COP_FLAG, 0);
    voice_volume_off(4u);
    if (logging()) fprintf(stdout, "driver.personal: C735 f%u out of the taken police car: player-cop flag 0\n", (unsigned)rd(FRAME_CTR));
}
static void exit_fx_done(Block* b) {                        /* Driver 2 ChangeCarPlayerToPed (end of the animation) */
    c735_leave();                                            /* C735: the taken police car's flag is not the own car's */
    if (!exit_on()) return;
    wr(SIREN_W, 0);
    uint32_t f = rd(COP_FLAG);
    if (f) {
        b->cop_flag = (int32_t)f;
        wr(COP_FLAG, 0);
        voice_volume_off(4u);                                /* the siren voice (FUN_8004CF50 already ran with it on) */
    }
    if (logging()) fprintf(stdout, "driver.personal: C204 f%u lights off: siren / horn word 0, player-cop flag %u saved\n",
                           (unsigned)rd(FRAME_CTR), (unsigned)f);
}
static void exit_fx_foot(const Block* b) {                  /* every on-foot frame after the animation */
    if (!exit_on() || b->t.state == C204_ST_GETOUT) return;
    if (rd(SIREN_W)) wr(SIREN_W, 0);
    for (uint32_t k = 0x78u; k < 0x88u; k += 4u) wr(CAR0 + k, 0);   /* wheel contact / lock / skid bytes */
    wr(CAR0 + 0xFCu, 0); wr(CAR0 + 0x100u, 0); wr(CAR0 + 0x10Cu, 0); wr(CAR0 + 0x110u, 0);
}
static void exit_fx_back(Block* b) {                         /* back in the own car (Driver 2: siren off, horn.on 0) */
    if (!exit_on() || !b->cop_flag) return;
    wr(SIREN_W, 0);
    wr(COP_FLAG, (uint32_t)b->cop_flag);
    wr(SND_CH0 + 0x84u * 4u + 0x1Cu, 0);                    /* re-key channel 4 on the siren loop (a horn / one-shot may */
    chi_c204_sx_restart(4u, 4u);                             /* have taken the voice meanwhile); FUN_8004CF50 keeps it silent */
    if (logging()) fprintf(stdout, "driver.personal: C204 f%u own police car again: player-cop flag %d back, siren off\n",
                           (unsigned)rd(FRAME_CTR), (int)b->cop_flag);
    b->cop_flag = 0;
}

/* ---- (o) cop sight after a felony reset (Infrastructure #43; CHI_C204_COPS=1, runtime getenv, default on since C262, =0 off) ------------
 * Driver 2 cop_ai.c UpdateCopSightData (every ControlCopDetection): felony > 658 -> the wide sight (surround 5440, front
 * 16320, angle 1024), else the normal one (2720 / 7820 / 512). Driver 1's FUN_800635C0 has only the first half (8000 /
 * 25000 / 0x400 when felony > 0x292); the normal values (4000 / 12500 / 0x200) are only set at the level start
 * (FUN_80063C60). Driver 1's felony never falls from above 0x292 by itself, but C204 resets it (on foot 0, a fresh car its
 * own rating): the cops kept the wide sight, and the map kept drawing their big 'searching' cones (FUN_8005474C draws each
 * cop's cone from these words). Here the else branch, with Driver 1's own normal values, once per game frame. Identical to
 * Driver 1 whenever no C204 reset happened. Host-only (M8: three halfword stores in the guest). */
static int cops_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C204_COPS"); v = !(e && *e == '0'); }   /* default on (C262, probe 45) */
    return v;
}
#define COP_SIGHT     0x80097758u      /* halfwords: surround distance, front distance, front angle */
static void cops_sight(void) {
    if (!cops_on() || rds(FELONY) > 0x292) return;
    if ((uint16_t)rdh(COP_SIGHT) == 4000u && (uint16_t)rdh(COP_SIGHT + 2u) == 12500u && (uint16_t)rdh(COP_SIGHT + 4u) == 0x200u) return;
    wrh(COP_SIGHT, 4000u); wrh(COP_SIGHT + 2u, 12500u); wrh(COP_SIGHT + 4u, 0x200u);
    if (logging()) fprintf(stdout, "driver.personal: C204 f%u cop sight back to normal (felony %d)\n", (unsigned)rd(FRAME_CTR), (int)rds(FELONY));
}

/* ---- C681 car theft seen by the cops (Infrastructure #237 26.11.; CHI_C681=1, runtime getenv, default OFF) -------------------
 * User rule (probe 61): taking a car in front of a police car, in its view, raises the felony meter. Driver 2 itself
 * (players.c ChangePedPlayerToCar) notes a felony on entering only for the POLICE model (NoteFelony(&felonyData, 11, 4096),
 * value 4096, the one type that skips the sight test); a civilian car taken in front of a cop gives no felony in Driver 2 =
 * the user's rule goes beyond Driver 2. It is built from Driver 2's own parts: the sight = cop_ai.c ControlCopDetection's
 * CopsCanSeePlayer (Driver 1's FUN_800635C0 is that function: word 0x80097704; surround distance or front distance +
 * front angle from the cop's heading, PVS cell visible; Driver 1's normal sight 4000 / 12500 / 0x200 = Driver 2's 2720 / 7820
 * / 512 in Driver 1 units, since Tanner's felony is 0 on foot), the amount = felony.c NoteFelony's rule with the value pair of
 * Driver 2's collision felonies (placid 659 while felony <= 658, else angry 659 x pursuitFelonyScale >> 12; Driver 1's
 * NoteFelony FUN_800650E4 has the same rule, scale word 0x8009894C = felony data 0x800988C8 + 0x84), capped 4096, only
 * while the game has cops (0x80096770, Driver 1's NoteFelony gate). 659 > 658 = a calm player gets a pursuit at once, as
 * any felony a cop sees in Driver 2. Host-only binding (M8: a guest read of two words + one store at the entry). */
static int c681_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C681"); v = e && *e == '1'; } return v; }
#define COPS_ON_W     0x80096770u      /* Driver 1: cops in this game (NoteFelony gate) */
#define COPS_SEE_W    0x80097704u      /* Driver 1 = Driver 2 CopsCanSeePlayer */
#define FEL_SCALE_W   0x8009894Cu      /* felony data 0x800988C8 + 0x84 = pursuitFelonyScale */
static void c681_theft(int k) {
    if (!c681_on()) return;
    int32_t f0 = rds(FELONY), see = rds(COPS_SEE_W), cops = rds(COPS_ON_W);
    if (cops && see) {
        int32_t add = f0 <= 658 ? 659 : (int32_t)(((int64_t)659 * rds(FEL_SCALE_W)) >> 12);
        int32_t f = f0 + add;
        if (f > 4096) f = 4096;
        wr(FELONY, (uint32_t)f);
    }
    fprintf(stdout, "driver.personal: C681 f%u car %d taken: cops %d see %d felony %d -> %d\n", (unsigned)rd(FRAME_CTR), k,
            (int)cops, (int)see, (int)f0, (int)rds(FELONY));
}

/* ---- C683 a wrecked car without a chase is no game over (Infrastructure #237 26.11.; CHI_C683=1, runtime, default OFF) -------
 * Driver 2 (mission.c HandleGameOver): a car player dies from car damage >= MaxPlayerDamage (or 180 frames upside down)
 * ONLY while ai.c TannerStuckInCar(0) (a pursuit felony > 658 with player_position_known > 0, rear wheels in water, upside
 * down m11 <= 99, lockAllTheDoors) or a bomb countdown; otherwise nothing ends: handling.c ProcessCarPad locks the wrecked
 * car (handbrake, brake above wheel speed 36864, steering 0) AFTER its LEAVECAR test, so Tanner gets out and takes another
 * car (TannerCanEnterCar never asks the damage: a wrecked car can be entered again). That holds in Take a Drive too.
 * Driver 1 ends every wreck: its mission engine FUN_8006A934 (block 0x800C6F04, flag +0x11C bit 4) sets +0x104 = 0xFF0,
 * +0x10C = 2 when car 0's damage reaches 0x80096E7C, prints 'You`ve wrecked your car!' (HUD FUN_8006B4AC) while 0xFF0,
 * locks the pad (0x80096878 = 1: pad 0x80 above speed 0x9000, else 0x10, steer 0 = Driver 2's lock) and counts +0x110 60 ->
 * 0 -> 0x8009709C = 1 (game over).
 * Here (only where Tanner may get out = the C204 gate onfoot_allowed(): Take a Ride in all cities; not in a Driver 2 story
 * mission, those keep C613D2 / their own rules; Driver 1 missions, Driving Games, Training, Car Chase untouched):
 *  - stuck at the wreck (Driver 2's TannerStuckInCar(0)): Driver 1 exactly as before (game over after its 60 frames);
 *  - not stuck: Driver 1's message + lock stay, its countdown starts at C683_MSG instead of 60 (user rule beyond Driver 2:
 *    'the wrecked message stays a few seconds'; Driver 2 shows no message and lets him out at once); at its last frame the
 *    wreck state is undone (+0x104 / +0x10C / 0x800976F8 / 0x800975EC back, countdown 0, lock 0) and the car's damage word
 *    held at max - 1 (Driver 1 never re-enters its end; the bar stays full), phase 2 = Driver 2's wrecked car: the pad lock
 *    (thrust 0, wheel 0, handbrake at the GlobalTimeStep entry, after the pad was recorded, so UP + TRIANGLE still reach
 *    C204's exit = Driver 2's order), Tanner may get out (C204's own exit rules), the car stays enterable (entering a car at
 *    max - 1 = phase 2 at once, no new message);
 *  - a chase (or another stuck rule) starting while he sits in a wrecked car: damage back to max -> Driver 1's own end.
 * Phase word in guest memory (rewind / replay consistent); allocated only with the switch on. Host-only binding (M8: the
 * same word writes from guest code in the mission engine's wreck branch). */
static int c683_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C683"); v = e && *e == '1'; } return v; }
int chi_u2_running(void);                                  /* u2_c613.c: a Driver 2 story mission runs */
#define MB_STATE      0x800C7008u      /* mission block 0x800C6F04 + 0x104 (0xFF0 = the player's car wrecked) */
#define MB_RESULT     0x800C7010u      /* + 0x10C (2 on a wreck) */
#define MB_COUNT      0x800C7014u      /* + 0x110 (60 -> 0 = the game's end) */
#define C683_MSG      90u              /* game frames of the wrecked message (Driver 1's own end: 60) */
/* guest block (32 B, allocated with the switch on only; rewind / replay consistent): +0 phase (0 none, 1 message,
 * 2 wrecked car with Driver 2's rules, 3 dying = Driver 1's end, never undone like Driver 2's lp->dying), then the words of
 * the last in-car frame before the wreck: +4 block +0x104, +8 +0x10C, +12 0x800976F8, +16 0x800975EC, +20
 * player_position_known 0x8009770C, +24 felony. Driver 1's wreck branch zeroes the cop-control flag 0x800976F8 in the
 * wreck frame, and FUN_80064A64 then clears player_position_known / CopsCanSeePlayer: the stuck test of the wreck frame and
 * of the message phase uses the pre-wreck words (Driver 2 tests TannerStuckInCar in the same frame as the damage). */
static uint32_t s_c683_w;
#define C683_PH       (s_c683_w)
#define C683_PRE(i)   (s_c683_w + 4u + 4u * (uint32_t)(i))
#define MB_FLAGS      0x800C7020u      /* block + 0x11C: bit 4 = a wreck ends the mission (script opcode 0x37 sets, 0x38 clears) */
/* r3 (Strategy 27.11.: the wreck burns on as in Driver 2): phase 2 leaves the damage word at max (Driver 1's FUN_8003A698 =
 * Driver 2 cars.c: flames FUN_80046C58 = AddFlamingEngine only while damage >= player_max_damage, smoke by the zone damage)
 * and clears bit 4 of the mission flags instead (Driver 1's own opcode 0x38 does the same), so FUN_8006A934 never enters its
 * wreck end; PRE(6) keeps the script's bit, put back for a healthy car, a stuck wrecked car (-> Driver 1's end) and at the
 * mission parse (the level's script sets it again anyway). */
static int c683_active(void) { return c683_on() && onfoot_allowed() && !chi_u2_running(); }
static uint32_t c683_word(void) {
    if (!s_c683_w) {
        s_c683_w = psx_mod_alloc_guest_memory(32u, 16u);
        if (s_c683_w) { for (uint32_t k = 0; k < 32u; k += 4u) wr(s_c683_w + k, 0u); wr(C683_PRE(0), 2u); }
    }
    return s_c683_w;
}
/* C886 LEAVE CAR (Infrastructure #369, 15.12.; user 15.12.: 'create a new cheat called LEAVE CAR - it lets you get out of the car
 * at ANY time, doesnt matter if the player is speeding, jumping, getting chased, or upside down etc - basically AT ANY TIME and the
 * player gets out. the chases dont need to stop'). Runtime CHI_C886 (default OFF, =1 on): the cheat-menu row (driver_chicago.c,
 * after the last row) and this rule exist only with it; off = nothing read or written. Cheat word = SPD2 0x800933CC bit 0x10000
 * (RAM: replays / rewind follow it like the other SPD2 cheats; never during the attract demo). Test aid CHI_C886_FORCE=1 = on
 * without the menu.
 * Driver 2's exit (REDRIVER2): handling.c:1121-1131 ProcessCarPad: UP + TRIANGLE -> unless ai.c:50-90 TannerStuckInCar(1) ->
 * pedest.c:2777 ActivatePlayerPedestrian: wbody = colBox.vx + 90, the door side, else the other side (QuickBuildingCollision-
 * Check / TannerCarCollisionCheck), pedest.c:2902 y = -130 - MapHeight = on the ground at that spot; PedGetOutCar; players.c:93
 * ChangeCarPlayerToPed: the car -> CIV_AI, wheel_angle 0, THRUST_STOP, CTRL_EMPTY (= C204's c204_begin_exit / park_car /
 * leave_taken / left_cars_step, unchanged).
 * BEYOND DRIVER 2 (the user's rule; Driver 2 needs a stop): TannerStuckInCar is not asked (felony > 658 with the position known,
 * |wheel speed| > 2, m11 <= 99 = on its side / roof, rear wheels in water); only lockAllTheDoors (a Driver 2 mission script) and
 * the on-foot gate (onfoot_allowed: where on foot exists) stay. Also: the Q105 refusal on foot (C248) is off, and a car wrecked
 * in a chase (C683 'stuck') lets him out instead of Driver 1's wreck end.
 * The car keeps its motion: park_car / leave_taken copy the whole car incl. its velocities, then Driver 2's empty car (no thrust,
 * all four wheels locked) skids, flies or tumbles out under Driver 1's physics. Tanner: on the ground (env_ground = MapHeight) at
 * Driver 2's door spot or its other side, tested at his own height; when both are blocked, off the map / void, or their ground is
 * far above the car, more spots around the car are tried (both sides x 2, behind, in front, the four corners, both sides x 3), dry
 * ground first (then Driver 2's water rules: C770 drowning unless NO DROWNING); none -> no exit this frame (the next frame tries
 * again while UP + TRIANGLE is held). A moving, flying or overturned car: no get-out animation (Tanner stands at once = the end of
 * PedGetOutCar), else Driver 2's animation. Felony: Driver 2's (it stays with the car, 0 on foot); Driver 1's pursuit records stay
 * and chase car 0 = Tanner. Host-only binding (M8: the same tests in guest code next to the C204 exit). */
static int c886_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C886"); v = e && *e == '1'; } return v; }
#define C886_SPD2     0x800933CCu
#define C886_BIT      0x10000u
#define C886_EXIT_END 14               /* tanner.c EXIT_FRAMES: PedGetOutCar's last frame */
#define C886_AIR      300              /* car centre this far over its ground (Driver 1 units) = in the air */
#define C886_ABOVE    600              /* a spot whose ground is this far above the car's centre is not below it */
static int c886_now(void) {
    if (!c886_on() || rd(0x80096844u) == 1u) return 0;   /* the attract demo: no cheat */
    static int force = -1;
    if (force < 0) { const char* e = getenv("CHI_C886_FORCE"); force = e && *e == '1'; }
    return force || (rd(C886_SPD2) & C886_BIT) != 0u;
}
/* a car Tanner left: its wheels are locked (wheel speed 0) while it still slides or flies -> moving = body speed >= 3 << 12 (Driver 2's
 * TannerCanEnterCar limit |FIXEDH(wheel_speed)| < 3, linear velocity in the same units) or its centre > C886_AIR over its ground */
static int c886_moving(int k, const C204Car* c) {
    uint32_t a = CAR_OF(k);
    int64_t vx = rds(a + 0x40u), vy = rds(a + 0x44u), vz = rds(a + 0x48u);
    int32_t g = env_ground(NULL, c->x, c->y, c->z);
    return vx * vx + vy * vy + vz * vz >= (int64_t)(3 << 12) * (3 << 12) || g == (int32_t)0x80000000 || c->y - g > C886_AIR;
}
/* Tanner out of car 0 (s_cars[0] filled): 1 = placed (t set up for PedGetOutCar, *inst = no animation), 0 = no free spot */
static int c886_exit(C204Tanner* t, const C204Env* e, int* inst) {
    static const int8_t k[12][2] = { { 1, 0 }, { -1, 0 }, { 2, 0 }, { -2, 0 }, { 0, -1 }, { 0, 1 },
                                     { 1, -1 }, { -1, -1 }, { 1, 1 }, { -1, 1 }, { 3, 0 }, { -3, 0 } };   /* (side, length) units */
    const C204Car* c = &s_cars[0];
    C204Env e2 = *e;
    e2.exit_blocked = NULL;
    c204_begin_exit(t, &e2, 0);                          /* Driver 2's fresh ped + SetupGetOutCar (the spot is chosen below) */
    int32_t pel = 130 * SCALE / 100, w = c->half_w + 90 * SCALE / 100, l = c->half_l + 90 * SCALE / 100;
    int d = c->dir & 4095;
    int32_t sn = s_rcs[d * 2], cs = s_rcs[d * 2 + 1];
    int32_t g0 = env_ground(NULL, c->x, c->y, c->z), above = g0 == (int32_t)0x80000000 ? 99999 : c->y - g0;
    int32_t ws = (c->wheel_speed + 2048) >> 12;
    *inst = ws > 2 || ws < -2 || c->m11 <= 99 || above > C886_AIR;
    for (int pass = 0; pass < 3; pass++)                  /* 0: dry at the car's own ground level, 1: dry, 2: water too */
        for (int i = 0; i < 12; i++) {
            int64_t s = (int64_t)k[i][0] * w, f = (int64_t)k[i][1] * l;
            int32_t px = c->x + (int32_t)((-s * cs + f * sn) >> 12), pz = c->z + (int32_t)((s * sn + f * cs) >> 12);
            int32_t g = env_ground(NULL, px, c->y, pz);
            if (g == (int32_t)0x80000000 || env_blocked(NULL, px, c->y, pz) || g > c->y + C886_ABOVE) continue;
            if (pass < 2 && env_deep(NULL, px, g + pel, pz)) continue;
            if (!pass && g0 != (int32_t)0x80000000 && (g - g0 > 400 || g0 - g > 400)) continue;
            if (env_exit_blocked(NULL, px, g + pel, pz, (int16_t)d)) continue;
            t->x = px; t->z = pz; t->y = g + pel;
            t->exit_side = (c204_s16)(k[i][0] < 0);
            t->dir = (c204_s16)((int64_t)cs * (c->x - px) - (int64_t)sn * (c->z - pz) + 0x800 > -1 ? d - 1024 : d + 1024);   /* SetupGetOutCar */
            if (*inst) t->frame = C886_EXIT_END;
            if (logging())
                fprintf(stdout, "driver.personal: C886 f%u LEAVE CAR: spot %d (side %d, length %d)%s at %d %d %d, car at %d %d %d speed %d m11 %d "
                                "above ground %d vy %d -> %s\n", (unsigned)rd(FRAME_CTR), i, k[i][0], k[i][1], pass == 2 ? " (water)" : pass ? " (other level)" : "",
                        (int)px, (int)t->y, (int)pz, (int)c->x, (int)c->y, (int)c->z, (int)ws, (int)c->m11, (int)above,
                        (int)rds(CAR0 + 0x44u), *inst ? "out at once" : "Driver 2's get-out animation");
            return 1;
        }
    if (logging())
        fprintf(stdout, "driver.personal: C886 f%u LEAVE CAR: no free spot around the car at %d %d %d (above ground %d), tries again\n",
                (unsigned)rd(FRAME_CTR), (int)c->x, (int)c->y, (int)c->z, (int)above);
    return 0;
}
/* C886 r3 (#369, user 16.12.: 'lets not have a felony bar meter for tanner on foot'): CHI_C886_HUD (runtime, default OFF, independent of
 * CHI_C886: every on-foot spell, LEAVE CAR or the normal exit, Driver 1 and Driver 2 cities). Driver 1's felony bar = the PERCENTAGE_BAR
 * 0x800BE998 (FUN_800542CC; bar + its 'Felony' label), +0x18 active: 0 on every frame Tanner is on foot (as C386 does for Driver 2's
 * tail missions); in a car the level's own value is remembered every frame and written back on the first frame in a car again (also
 * after a rewind into an on-foot state: the remembered in-car value of this level). The Damage bar is untouched.
 * BEYOND DRIVER 2: Driver 2 keeps both bars on foot (overlay.c:717-726 DisplayOverlays draws FelonyBar / PlayerDamageBar whatever the
 * player type; main.c:2130-2135 FelonyBar.position = the pedestrian felony, main.c:2196-2198 PlayerDamageBar.position = 0 for a
 * non-car player = an empty Damage bar). Host-only binding (M8: one guest store in the same frame hook). */
static int c886_hud_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C886_HUD"); v = e && *e == '1'; } return v; }
#define C886_FELBAR 0x800BE998u
static int s_c886_hid = 0;                 /* 1 = we hid it (on foot) */
static int64_t s_c886_save = -1;           /* the level's in-car +0x18 (-1 = not seen yet this level) */
static void c886_hud_reset(void) { s_c886_hid = 0; s_c886_save = -1; }
static void c886_hud(int on_foot) {
    if (!c886_hud_on()) return;
    uint32_t a = rd(C886_FELBAR + 0x18u);
    if (on_foot) {
        if (s_c886_save < 0) s_c886_save = a;                  /* a level that starts on foot: Driver 1's init value */
        if (a) wr(C886_FELBAR + 0x18u, 0u);
        if (!s_c886_hid && logging()) fprintf(stdout, "driver.personal: C886 f%u felony bar hidden on foot (was %u)\n", (unsigned)rd(FRAME_CTR), (unsigned)a);
        s_c886_hid = 1;
    } else if (s_c886_hid) {
        uint32_t v = s_c886_save < 0 ? 1u : (uint32_t)s_c886_save;
        if (a != v) wr(C886_FELBAR + 0x18u, v);
        if (logging()) fprintf(stdout, "driver.personal: C886 f%u in a car: felony bar back (%u)\n", (unsigned)rd(FRAME_CTR), (unsigned)v);
        s_c886_hid = 0;
    } else {
        s_c886_save = a;                                       /* in a car, not hidden by us: the level's own value */
    }
}
static int c683_may_leave(void) { return s_c683_w && c683_active() && rd(C683_PH) == 2u; }
static int c683_stuck_with(int32_t felony, int32_t known) {   /* Driver 2 ai.c TannerStuckInCar(0, player) for car 0 */
    if (c886_now()) return s_u2_doors;                  /* C886 (#369) LEAVE CAR: only a mission's locked doors keep him in */
    return c204_stuck_in_car(0, felony, known >= 1, sea_at(rds(CAR0 + 0x18u), rds(CAR0 + 0x20u)), 0, rdh(CAR0 + 0xCu), s_u2_doors);
}
static int c683_stuck(void) { return c683_stuck_with(rds(FELONY), rds(PURSUIT)); }
static int c683_stuck_pre(void) { return c683_stuck_with(rds(C683_PRE(5)), rds(C683_PRE(4))); }
static void c683_flag_off(void) {      /* the wreck no longer ends this mission (keeps the script's bit in PRE(6)) */
    uint32_t f = rd(MB_FLAGS);
    if (f & 4u) { wr(C683_PRE(6), 1u); wr(MB_FLAGS, f & ~4u); }
}
static void c683_flag_back(void) {
    if (rd(C683_PRE(6))) { wr(MB_FLAGS, rd(MB_FLAGS) | 4u); wr(C683_PRE(6), 0u); }
}
static void c683_undo(void) {
    wr(MB_STATE, rd(C683_PRE(0))); wr(MB_RESULT, rd(C683_PRE(1))); wr(0x800976F8u, rd(C683_PRE(2))); wr(0x800975ECu, rd(C683_PRE(3)));
    wr(MB_COUNT, 0u); wr(MISSION_OVER, 0u);
}
static void c683_mission_start(void) {
    if (s_c683_w) { for (uint32_t k = 0; k < 32u; k += 4u) wr(s_c683_w + k, 0u); wr(C683_PRE(0), 2u); }
}
static void c683_entered(void) {       /* C204 got into a car: a wrecked one (word >= max - 1) = phase 2 at once */
    if (!c683_active() || !c683_word()) return;
    uint32_t mx = (uint16_t)psx_mod_read_half(MAX_DAMAGE), d = (uint16_t)psx_mod_read_half(CAR0 + 0x17Cu);
    uint32_t ph = mx > 1u && d >= mx - 1u ? 2u : 0u;
    if (ph == 2u) c683_flag_off(); else c683_flag_back();
    wr(C683_PH, ph);
    if (ph) fprintf(stdout, "driver.personal: C683 f%u got into a wrecked car (damage %u / %u)\n", (unsigned)rd(FRAME_CTR), (unsigned)d, (unsigned)mx);
}
static void c683_frame(void) {         /* every in-car frame, before C204's exit test */
    if (!c683_active() || !c683_word()) return;
    uint32_t ph = rd(C683_PH), st = rd(MB_STATE), fc = rd(FRAME_CTR);
    if (st != 0xFF0u && st != 0x7FFFu) {
        wr(C683_PRE(0), st); wr(C683_PRE(1), rd(MB_RESULT)); wr(C683_PRE(2), rd(0x800976F8u)); wr(C683_PRE(3), rd(0x800975ECu));
        wr(C683_PRE(4), rd(PURSUIT)); wr(C683_PRE(5), rd(FELONY));
    }
    uint32_t mx = (uint16_t)psx_mod_read_half(MAX_DAMAGE), d = (uint16_t)psx_mod_read_half(CAR0 + 0x17Cu);
    if (mx < 2u) return;
    if (ph == 3u) return;                                 /* Driver 2 'dying': never undone (mission.c lp->dying++) */
    if (d < mx - 1u || (d == mx - 1u && ph == 0u)) {      /* a car that is not wrecked */
        if (ph) { wr(C683_PH, 0u); c683_flag_back(); }
        return;
    }
    if (ph == 0u) {
        if (st == 0xFF0u && rd(MB_COUNT) == 60u) {        /* the wreck's first frame (Driver 1 just set its countdown) */
            int stuck = c683_stuck_pre();
            fprintf(stdout, "driver.personal: C683 f%u wrecked: stuck %d (felony %d known %d before the wreck, m11 %d) -> %s\n", (unsigned)fc, stuck,
                    (int)rds(C683_PRE(5)), (int)rds(C683_PRE(4)), (int)rdh(CAR0 + 0xCu), stuck ? "Driver 1's game over" : "message, then Tanner may get out");
            if (stuck) { wr(C683_PH, 3u); return; }
            wr(MB_COUNT, C683_MSG);
            wr(C683_PH, 1u);
        }
        return;
    }
    if (ph == 1u) {                                       /* Driver 1's cops are off while 0xFF0: the pre-wreck words */
        if (st == 0xFF0u && rds(MB_COUNT) > 1) return;     /* the message runs */
        if (st == 0xFF0u && c683_stuck_pre()) { wr(C683_PH, 3u); return; }
        c683_flag_off();
        if (st == 0xFF0u) c683_undo();
        wr(C683_PH, 2u);
        fprintf(stdout, "driver.personal: C683 f%u message over: wreck end undone (state %x), the wreck burns on, Tanner may get out\n", (unsigned)fc, (unsigned)rd(C683_PRE(0)));
        return;
    }
    if (st != 0xFF0u && c683_stuck()) {                   /* phase 2 + a chase / water / upside down: Driver 1's own end */
        psx_mod_write_half(CAR0 + 0x17Cu, (uint16_t)mx);
        c683_flag_back();
        wr(C683_PH, 3u);
        fprintf(stdout, "driver.personal: C683 f%u wrecked car and stuck (felony %d known %d m11 %d): Driver 1's game over\n",
                (unsigned)fc, (int)rds(FELONY), (int)rds(PURSUIT), (int)rdh(CAR0 + 0xCu));
        return;
    }
    if (st == 0xFF0u && c683_stuck_pre()) { wr(C683_PH, 3u); return; }   /* (the flag was put back elsewhere) */
    c683_flag_off();
    if (st == 0xFF0u) c683_undo();
}
static void c683_timestep(void) {      /* GlobalTimeStep entry: Driver 2's wrecked-car pad lock (phase 2, in the car) */
    if (!s_c683_w || !c683_active() || rd(C683_PH) != 2u) return;
    Block b;
    blk_load(&b);
    if (b.magic == C204_MAGIC && (b.flags & F_FOOT)) return;
    if (c683_stuck()) return;
    wr(CAR0 + 0xF0u, 0u); wr(CAR0 + 0xF4u, 0u); wr(CAR0 + 0xFCu, 1u);
}

/* ---- C246 chase music (Infrastructure #63 08.11.; CHI_C246, runtime getenv) ------------------------------------------
 * User 08.11.: the chase music keeps playing after a chase ends (Driver 1, as now); it stops ONLY when Tanner gets out of
 * the car while it plays -> back to the normal music; the next police chase in a car starts it again; getting into a car
 * that already has a felony meter keeps the normal music. Otherwise Driver 2's system (gamesnd.c FunkUpDaBGMTunez:
 * copmusic 0 -> Song_SetPos = 0, 1 -> xm_coptrackpos[song]; cop_ai.c: started when the cops pursue = player_position_known
 * > 0 and felony > FELONY_PURSUIT_MIN_VALUE). Driver 1: copmusic 0x80096C70 (only 3 users: FUN_8004CF50 starts the chase
 * cue once felony >= 0x293 when it is 0, sets 1; InitMusic clears it), cue table (C120) from the code words 0x8004CF84 / 88,
 * song 0x80097298, XM handle 0x80096C88, set position = FUN_80073020 (replayed below word for word).
 * Getting out: chase music on -> song position 0 (the normal music); copmusic = 2 (held: Driver 1's felony start skips a
 * non-zero value) on every exit, so a car with a felony meter does not start it. In a car: once the cops are not pursuing
 * (armed), the next pursuit (0x8009770C > 0 and felony >= 0x293) starts the chase cue (copmusic 1 = Driver 1 again). A
 * level start (InitMusic: copmusic 0) drops the hold. State in the C204 block (guest memory). Host-only (M8: the same
 * stores from guest code). */
#define COPMUSIC      0x80096C70u
#define SONG_NO       0x80097298u
#define XM_HANDLE     0x80096C88u
static int c246_on(void) { static int v = -1; return sw_def("CHI_C246", &v); }
static void xm_set_pos(uint32_t pos) {                       /* FUN_80073020(handle, pos) */
    uint32_t h = rd(XM_HANDLE);
    if (h >= 16u || rdh(0x8008D218u + 2u * h) == -1) return;
    uint32_t a0w = rd(0x800C7888u + 4u * h), a0 = (a0w & 0x1FFFFFu) | 0x80000000u;   /* stored as KUSEG or KSEG0 */
    if (!a0w || (a0w & 0x7FE00000u)) return;
    uint32_t a2w = rd(0x800C7970u + 4u * rd(a0 + 4u)), a2 = (a2w & 0x1FFFFFu) | 0x80000000u;
    if (!a2w || (a2w & 0x7FE00000u)) return;
    wr(0x80097810u, a0w); wr(0x80097828u, a2w);
    if (pos >= (uint16_t)rdh(a2 + 2u)) return;
    uint32_t n = (uint16_t)rdh(a2 + 0x12u);
    for (uint32_t c = 0; c < n && c < 32u; c++) {
        uint32_t v = a0 + 0x58u + 0x78u * c;
        wr(0x8009781Cu, a0w + 0x58u + 0x78u * c); wrb(v + 0x40u, 0); wrb(v + 0x60u, 0x40u);
    }
    wr(0x80097844u, 0);
    wrh(a0 + 0x18u, 1u); wrh(a0 + 0x12u, 0); wrh(a0 + 0x1Cu, (uint16_t)pos); wrh(a0 + 0x10u, (uint16_t)rdh(a0 + 0x20u));
}
static uint32_t chase_cue(void) {
    uint32_t hi = rd(0x8004CF84u), lo = rd(0x8004CF88u);
    if ((hi >> 16) != 0x3C02u || (lo >> 16) != 0x2442u) return 0xFFFFFFFFu;     /* lui v0 / addiu v0: the cue table */
    uint32_t tab = ((hi & 0xFFFFu) << 16) + (uint32_t)(int32_t)(int16_t)(lo & 0xFFFFu);
    return (uint16_t)rdh(tab + 4u * rd(SONG_NO));
}
/* C319 (#102): the same two for the Driver 2 mission music (driver_chicago.c u2_music.c) */
void chi_c246_xm_set_pos(uint32_t pos) { xm_set_pos(pos); }
uint32_t chi_c246_chase_cue(void) { return chase_cue(); }
int chi_u2_music_hold(void);                 /* C385 (#126): u2_music.c, 1 = a Driver 2 mission owns the music state */
static void c246_exit(Block* b) {
    if (!c246_on()) return;
    if (chi_u2_music_hold()) {                               /* C385: Driver 2 has no exit rule (only cop_ai.c FunkUpDaBGMTunez) */
        if (logging()) fprintf(stdout, "driver.personal: C385 f%u got out in a Driver 2 mission: music state kept (copmusic %u)\n",
                               (unsigned)rd(FRAME_CTR), (unsigned)rd(COPMUSIC));
        return;
    }
    uint32_t cm = rd(COPMUSIC);
    if (cm == 1u) xm_set_pos(0);                             /* Driver 2 FunkUpDaBGMTunez(0) */
    wr(COPMUSIC, 2u);
    b->mus = 1;
    if (logging()) fprintf(stdout, "driver.personal: C246 f%u got out: %s, chase music held\n", (unsigned)rd(FRAME_CTR),
                           cm == 1u ? "chase music -> normal music" : "normal music stays");
}
static int c246_frame(Block* b, int in_car) {
    if (!b->mus) {                                           /* the block is cleared when Tanner gets back into his own car */
        if (!c246_on() || rd(COPMUSIC) != 2u) return 0;
        b->mus = 1;
    }
    if (!c246_on() || rd(COPMUSIC) != 2u) { b->mus = 0; return 1; }   /* level start / restart: Driver 1 again */
    if (!in_car) { if (b->mus != 1) { b->mus = 1; return 1; } return 0; }
    /* Q105 (user 08.11.): a car cannot be entered during a chase (C248 rule below); when Tanner still ends up in a car while
     * one runs (a scenario / future mission), the chase music starts at once. A car with a felony meter but no pursuit keeps
     * the normal music (the cops have to find him first). */
    int chase = rds(PURSUIT) > 0 && rds(FELONY) >= 0x293;
    if (b->mus == 1 && !chase) {
        b->mus = 2;
        if (logging()) fprintf(stdout, "driver.personal: C246 f%u in a car, no pursuit: the next pursuit starts the chase music\n",
                               (unsigned)rd(FRAME_CTR));
        return 1;
    }
    if (!chase) return 0;
    uint32_t cue = chase_cue();
    if (cue != 0xFFFFFFFFu) xm_set_pos(cue);                 /* Driver 2 FunkUpDaBGMTunez(1) */
    wr(COPMUSIC, 1u);
    b->mus = 0;
    if (logging()) fprintf(stdout, "driver.personal: C246 f%u new pursuit: chase music (cue %u)\n", (unsigned)rd(FRAME_CTR), (unsigned)cue);
    return 1;
}

/* post-physics (after the ped control, before the frame is drawn): one Tanner game frame */
/* C347 test aid (Infrastructure #113; CHI_C347_TEST=<file>, test copies only, unset = off): the runner writes "x z" into
 * the file; the next frame lists the long scenery boxes (one side >= 600, height >= 300) whose face lies within 4000 of
 * (x, z) into the log ('C347 wall box ..': centre, height, theta, half sizes xs / zs, face distance) and deletes the
 * file. The runner poses the car parallel to such a box (c347_exit WALLS=1). Host-only test code. */
typedef struct C347W { int32_t x, z; int n; } C347W;
static int c347_wall_fn(const SBox* b, void* u) {
    C347W* w = (C347W*)u;
    int32_t lo = b->xs < b->zs ? b->xs : b->zs, hi = b->xs < b->zs ? b->zs : b->xs;
    if (w->n >= 64) return 0;
    double th = b->theta * 6.283185307179586 / 4096.0, dx = (double)(w->x - b->x), dz = (double)(w->z - b->z);
    double a0 = dx * sin(th) + dz * cos(th), a1 = dx * cos(th) - dz * sin(th);   /* along axis 0 (xs) / axis 1 (zs) */
    double o0 = fabs(a0) - b->xs, o1 = fabs(a1) - b->zs;
    double face = o0 > 0 && o1 > 0 ? sqrt(o0 * o0 + o1 * o1) : (o0 > o1 ? o0 : o1);
    if (face > 2500.0 || face < 0) return 0;
    (void)lo; (void)hi;
    fprintf(stdout, "driver.personal: C347 wall box %d %d %d theta %d xs %d zs %d h %d face %d\n", (int)b->x, (int)b->y, (int)b->z,
            (int)(b->theta & 4095), (int)b->xs, (int)b->zs, (int)b->h, (int)face);
    w->n++;
    return 0;
}
int chi_c204_test_tanner_at(int32_t x, int32_t z, int32_t look);
/* C530 (#183): Driver 2's Tanner action (driver_chicago.c chicago/c528/c528_secret.c): 1 = this frame he stands in a
 * Tanner-action point (mission.c gTannerActionNeeded) with CHI_C530 on, 0 otherwise (the old rule) */
extern int chi_c530_action_needed(void);
extern int chi_c590_sit_on(void);                    /* C590 (#195, chicago/c590/c590_dormant.c): Tanner sits on Driver 2's seats */
extern int chi_c590_seat(void* user, int x, int z, int* sx, int* sz, short* rot);
extern int chi_c528_stop_pads(void);   /* C528 (#183): 1 while a secret-area camera event holds the pads (gStopPadReads) */
/* C530: TannerActionHappening (pedest.c) for the mission / Take a Ride logic: 1 = the press animation is at frame 14 now;
 * *x / *z = Tanner's position (on foot, D1 units); -1 = not on foot */
int chi_c204_action_state(int32_t* x, int32_t* z) {
    if (!c204_enabled() || !s_blk) return -1;
    Block b;
    blk_load(&b);
    if (b.magic != C204_MAGIC || !(b.flags & F_FOOT) || !b.t.on_foot) return -1;
    if (x) *x = b.t.x;
    if (z) *z = b.t.z;
    return c204_action_happening(&b.t);
}
static uint32_t s_c384_t0;                       /* C384 aid: the frame Tanner was set (CHI_C384_PADS base) */
static void c347_test_tick(void) {
    static int on = -1; static char path[512];
    if (on < 0) { const char* e = getenv("CHI_C347_TEST"); on = e && *e; if (on) snprintf(path, sizeof path, "%s", e); }
    if (!on) return;
    static long hk, hx, hz, hd, hn;                      /* 'car k x z dir frames': hold traffic car k there, parked */
    if (hn > 0 && hk > 0 && hk <= N_TRAFFIC) {
        wrb(REC_OF((int)hk - 1) + 1u, 1u);
        place_car((int)hk, (int32_t)hx, rds(CAR0 + 0x1Cu), (int32_t)hz, rds(CAR0 + 0xCCu), (int32_t)hd);
        hn--;
    }
    FILE* f = fopen(path, "r");
    if (!f) return;
    char cmd[16] = { 0 };
    long x = 0, z = 0;
    int ok = fscanf(f, "%15s", cmd) == 1;
    if (ok && strcmp(cmd, "tanner") == 0) {             /* C384 aid: 'tanner x z look' = Tanner set on foot there */
        long tx = 0, tz = 0, tl = 0, ty = 0x7FFFFFFF;
        ok = fscanf(f, "%ld %ld %ld", &tx, &tz, &tl) == 3;
        if (ok && fscanf(f, "%ld", &ty) != 1) ty = 0x7FFFFFFF;   /* #183: optional 4th = his pelvis y (another level) */
        fclose(f); remove(path);
        if (ok && ty != 0x7FFFFFFF && s_blk) { Block b; blk_load(&b); if (b.magic == C204_MAGIC && (b.flags & F_FOOT)) { b.t.y = (int32_t)ty; blk_store(&b); } }
        int done = ok && chi_c204_test_tanner_at((int32_t)tx, (int32_t)tz, (int32_t)tl);
        if (done) s_c384_t0 = rd(FRAME_CTR);
        fprintf(stdout, "driver.personal: C384 Tanner set at %ld %ld look %ld (%s)\n", tx, tz, tl, done ? "ok" : "not on foot");
        return;
    }
    if (ok && strcmp(cmd, "car") == 0) {
        ok = fscanf(f, "%ld %ld %ld %ld %ld", &hk, &hx, &hz, &hd, &hn) == 5;
        fclose(f); remove(path);
        fprintf(stdout, "driver.personal: C347 holding car %ld at %ld %ld dir %ld for %ld frames (%s)\n", hk, hx, hz, hd, hn, ok ? "ok" : "bad");
        if (!ok) hn = 0;
        return;
    }
    ok = ok && sscanf(cmd, "%ld", &x) == 1 && fscanf(f, "%ld", &z) == 1;
    fclose(f);
    remove(path);
    if (!ok) return;
    C347W w = { (int32_t)x, (int32_t)z, 0 };
    scenery_boxes((int32_t)x, (int32_t)z, 4000, c347_wall_fn, &w);
    fprintf(stdout, "driver.personal: C347 wall boxes listed: %d near %ld %ld\n", w.n, x, z);
}
void c204_post_physics(void) {
    if ((leftcar_on() && s_blk) || s_c222_live || s_rest_tab)   /* C220 / C222: the rest words, between two GlobalTimeSteps */
        code_rest((leftcar_on() && s_blk && c204_enabled() && s_left_any && lefthold_on()) || s_c222_live);
    if (!c204_enabled()) { c803_words(0); return; }
    rcs_load();
    if (s_bad) { c803_words(0); return; }
    c347_test_tick();                                     /* C347 test aid (CHI_C347_TEST, test copies only) */
    cops_sight();                                         /* (o) Driver 2 UpdateCopSightData */
    Block b;
    blk_load(&b);
    if (b.magic == C204_MAGIC && (b.flags & F_PARKED)) own_dent(1);   /* C226b: the parked own car's damage = a player car's */
    c803_words(b.magic == C204_MAGIC && (b.flags & F_PARKED) && rdb(REC_OF(PARK_REC) + 1u) == 1u &&
               rdb(REC_OF(PARK_REC) + 0x10u) == 0u);  /* C803: car 24 drawn with its own damage bytes */
    {   /* C384 test aid (CHI_C384_LOG=1, test copies only): the on-foot camera every frame (runner c384_stairs) */
        static int cl = -1;
        if (cl < 0) { const char* ev = getenv("CHI_C384_LOG"); cl = ev && *ev == '1'; }
        if (cl && b.magic == C204_MAGIC && (b.flags & F_FOOT))
            fprintf(stdout, "driver.personal: C384 f%u T %d %d %d %d C %d %d %d yaw %d dist %d h %d\n", (unsigned)rd(FRAME_CTR),
                    (int)b.t.x, (int)b.t.y, (int)b.t.z, (int)b.t.dir, (int)rds(CAM_POSW), (int)rds(CAM_POSW + 4u), (int)rds(CAM_POSW + 8u),
                    (int)(rd(CAM_YAW) & 4095u), (int)rds(CAM_CURD), (int)rds(CAM_HEIGHT));
    }
    c384_frame(b.magic == C204_MAGIC && (b.flags & F_FOOT) && b.t.state != C204_ST_GETIN && b.t.state != C204_ST_GETOUT);
    c886_hud(b.magic == C204_MAGIC && (b.flags & F_FOOT) != 0);   /* C886 r3 (CHI_C886_HUD): no felony bar on foot */
    C204Env e;
    env_init(&e);
    uint32_t pad = rd(PAD_REC) & 0xFFFFu;
    {   /* C384 test aid (CHI_C384_PADS="frame:hexmask;..", frames after the aid set Tanner; test copies only): scripted pad */
        static int pn = -1, pf[64]; static unsigned pm[64];
        if (pn < 0) { pn = 0; const char* ev = getenv("CHI_C384_PADS"); while (ev && *ev && pn < 64 && sscanf(ev, "%d:%x", &pf[pn], &pm[pn]) == 2) { pn++; ev = strchr(ev, ';'); if (ev) ev++; } }
        if (pn && s_c384_t0 && (b.flags & F_FOOT)) {
            int rel = (int)(rd(FRAME_CTR) - s_c384_t0); unsigned m = 0; int hv = 0;
            for (int k = 0; k < pn; k++) if (rel >= pf[k]) { m = pm[k]; hv = 1; }
            if (hv) pad = m & 0xFFFFu;
        }
    }
    int cut_pose = s_cut_pose_fc && rd(FRAME_CTR) - s_cut_pose_fc <= 1u;
    if (cut_pose) pad = 0;                              /* C378: a cutscene stream drives Tanner (D2 gStopPadReads) */
    {   /* #407 (CHI_C561T=1, default OFF): while the pads are locked (gStopPadReads = 0x80096878) Driver 1's FUN_800230B0 puts its
         * car lock pad into PAD_REC: 0x10 handbrake / 0x80 brake - on foot that is TRIANGLE = 'get in'. With another car picked on
         * the mission's car list (C561R: it stands parked where Tanner starts) he got in by himself at frame 2 of the intro (M7).
         * Driver 2 main.c:1107: the ped's pad is 0 while gStopPadReads is set (0x10 / 0x80 = main.c:1002, cars only). */
        static int s407 = -1;
        if (s407 < 0) { const char* ev7 = getenv("CHI_C561T"); s407 = ev7 && *ev7 == '1'; }
        if (s407 && rd(0x80096878u) != 0u) pad = 0;
    }
    if (chi_c528_stop_pads()) pad = 0;                  /* C528 (#183): a secret-area camera event (event.c SetSpecialCamera: gStopPadReads) */
    int steer = (int8_t)rdb(STEER_REC), analog = rdb(ANALOG_REC) != 0;
    uint32_t fc = rd(FRAME_CTR);
    {   /* test aid CHI_C204_PEDLOG=1 (#83, c282_take ped slot live 9 / replay 10): Driver 1's ped pool state every 25 frames
         * (used count, free list, live slots' positions, the shuffled random table 0x800BDD40, spawn index 0x800976B8) */
        static int pl = -1;
        if (pl < 0) { const char* e = getenv("CHI_C204_PEDLOG"); pl = e && *e == '1'; }
        static uint32_t f0n; if (fc == 0u) f0n++;
        if (pl && (fc % 25u == 0u || fc < 3u)) {
            uint32_t h = 2166136261u, hp = 2166136261u;
            for (uint32_t i = 0; i < 256u; i++) h = (h ^ rdb(0x800BDD40u + i)) * 16777619u;
            for (uint32_t i = 0; i < 20u; i++) {
                uint32_t p = PEDS + PED_SZ * i;
                if (rd(p + 0x3Cu) & 0x10u) { hp = (hp ^ i) * 16777619u; hp = (hp ^ rd(p)) * 16777619u; hp = (hp ^ rd(p + 8u)) * 16777619u; }
            }
            uint32_t fl = 0;
            for (uint32_t i = 0; i < 20u; i++) fl = (fl * 31u) + rd(PED_FREE + 4u * i);
            fprintf(stdout, "driver.personal: C204 f%u PEDLOG used %d free %08x peds %08x rnd %08x spawn %d list %08x on %d f0calls %u pedflag %u fresh %u\n", (unsigned)fc,
                    (int)rds(PED_USED), (unsigned)fl, (unsigned)hp, (unsigned)h, (int)rds(0x800976B8u), (unsigned)rd(0x800976CCu), (int)rdb(0x800976C8u), (unsigned)f0n, (unsigned)rd(0x800970D0u), (unsigned)rdb(0x800967BCu));
        }
    }
    if (!(b.flags & F_FOOT)) {
        code_on_foot(0);
        code_taken(taken_m(&b));                          /* 1b: car 0 = the taken model while driving it */
        int dirty = snd_tick(&b);                         /* (e) engine restart after getting in */
        if (c246_frame(&b, 1)) dirty = 1;                 /* C246: chase music after getting back in */
        if (b.flags & F_CIV) { civ_step(&b); dirty = 1; } /* 1b: the pulled-out driver walks on */
        if (carfel_on() && carfel_scan(&b)) dirty = 1;    /* (m) police flags / freed slots */
        if ((b.flags & F_TAKEN) && (b.flags & F_PARKED)) {   /* 1b: the own car is pinged out like any empty civ car */
            int64_t dx = rds(CAR_OF(PARK_CAR) + 0x18u) - rds(CAR0 + 0x18u), dz = rds(CAR_OF(PARK_CAR) + 0x20u) - rds(CAR0 + 0x20u);
            if (rdb(REC_OF(PARK_REC) + 1u) != 1 || dx * dx + dz * dz > (int64_t)PING_OUT * PING_OUT) {
                if (rdb(REC_OF(PARK_REC) + 1u) == 1) zero_guest(REC_OF(PARK_REC), 0x50u);
                b.flags &= ~F_PARKED; dirty = 1;
                if (logging()) fprintf(stdout, "driver.personal: C204 f%u own car pinged out\n", (unsigned)fc);
            }
        }
        if ((s_blk || carfel_on()) && dirty) blk_store(&b);
        code_sound(b.snd);
        c683_frame();                                     /* C683 (#237): wreck without a chase (CHI_C683=1) */
        if ((pad & C204_PAD_LEAVECAR) != C204_PAD_LEAVECAR) return;
        int done = rd(EXIT_CODE) != 0 || rd(MISSION_OVER) != 0
                   || (psx_mod_read_half(CAR0 + 0x17Cu) >= psx_mod_read_half(MAX_DAMAGE) && !chi_u2_c613d2() && !c683_may_leave());   /* C613D2 (#198) / C683 (#237): D2 lets him out */
        if (done || rdb(CAR0 + 3u) != 1) return;
        int32_t x = rds(CAR0 + 0x18u), z = rds(CAR0 + 0x20u);
        int stuck = c204_stuck_in_car(1, rds(FELONY), rds(PURSUIT) >= 1, sea_at(x, z), rds(CAR0 + 0x104u) * 100 / SCALE,
                                      rdh(CAR0 + 0xCu), !onfoot_allowed() || s_u2_doors);
        if (logging()) fprintf(stdout, "driver.personal: C204 f%u exit request: stuck %d (felony %d pursuit %d speed %d m11 %d ride %d)\n",
                               (unsigned)fc, stuck, (int)rds(FELONY), (int)rds(PURSUIT), (int)rds(CAR0 + 0x104u), (int)rdh(CAR0 + 0xCu), onfoot_allowed());
        int c886 = c886_now(), c886_inst = 0;            /* C886 (#369) LEAVE CAR: out at ANY time (user rule, beyond Driver 2) */
        if (stuck && c886) {
            int st2 = !onfoot_allowed() || s_u2_doors;
            if (logging()) fprintf(stdout, "driver.personal: C886 f%u LEAVE CAR: TannerStuckInCar ignored%s\n", (unsigned)fc,
                                   st2 ? ", but no on foot here / doors locked by the mission" : "");
            stuck = st2;
        }
        if (stuck) return;
        cars_for_foot(&b);                               /* (d) the exit point is tested against the other cars too */
        fill_car(&s_cars[0], 0, C204_CAR_OTHER, 0);
        s_coll_car0 = 1; s_coll_parked = c347_on() && (b.flags & F_PARKED) != 0;   /* C347 (1): the own empty car counts */
        s_c347_n = 0; s_c347_why[0] = s_c347_why[1] = -1;
        int c347_ok = c886 ? c886_exit(&b.t, &e, &c886_inst) : c204_begin_exit(&b.t, &e, 0);   /* C886: its own spot search */
        if (logging()) fprintf(stdout, "driver.personal: C347 f%u exit sides: door side %s, other side %s -> %s\n", (unsigned)fc,
                               s_c347_why[0] == 1 ? "wall" : s_c347_why[0] == 2 ? "car" : s_c347_why[0] == 0 ? "free" : "-",
                               s_c347_why[1] == 1 ? "wall" : s_c347_why[1] == 2 ? "car" : s_c347_why[1] == 0 ? "free" : "-",
                               !c347_ok ? "no exit (Driver 2: both blocked)" : b.t.exit_side ? "other side" : "door side");
        if (logging() && (s_c347_diag[0] | s_c347_diag[1]))
            fprintf(stdout, "driver.personal: C347 f%u diagnosis: door side %d, other side %d (1 = a box beyond its model's sphere, 2 = a box at "
                            "another height)\n", (unsigned)fc, s_c347_diag[0], s_c347_n > 1 ? s_c347_diag[1] : -1);
        if (!c347_ok) return;
        if (b.flags & F_TAKEN) {                         /* 1b: a taken car stays as an empty parked civilian car */
            if (!leave_taken(&b)) {
                if (logging()) fprintf(stdout, "driver.personal: C204 no traffic record for the left car, no exit\n");
                return;
            }
            b.flags = (b.flags & (F_PARKED | F_CIV)) | F_FOOT;
        } else {
            if (rdb(REC_OF(PARK_REC) + 1u) != 0) {       /* record 23 busy (a cop-mode mission car): no exit in 1a */
                if (logging()) fprintf(stdout, "driver.personal: C204 record 23 busy, no exit\n");
                return;
            }
            park_car();
            b.own_bx = rds(0x80093384u); b.own_bz = rds(0x80093388u);   /* C221: PBX / PBZ = car 0's (the own car's) box */
            b.own_reach = rdh(CAR_OF(PARK_CAR) + 0x16u);                 /* its broad-phase reach (copied from car 0) */
            b.flags = F_FOOT | F_PARKED | (b.flags & F_CIV);
            b.left_car = PARK_CAR;
            left_mark(&b, PARK_CAR, 1);                  /* (h) Driver 2: CIV_AI + THRUST_STOP + CTRL_EMPTY */
            b.felony = rds(FELONY);                      /* Driver 2: felony belongs to the car; on foot it is 0 */
            if (carfel_on()) b.car_fel[PARK_CAR] = (int16_t)b.felony;
        }
        code_taken(-1);
        b.ped = tanner_3d() ? -1 : ped_alloc(&b.t);       /* 1c: the 3D Tanner needs no stand-in ped */
        if (b.ped >= 0) b.flags |= F_PED;
        wr(FELONY, 0);
        b.cam_h = rds(CAM_HEIGHT); b.cam_d = rds(CAM_MAXD); b.cam_cur = rds(CAM_CURD); b.cam_mode = rdb(CAM_MODE);
        wrb(CAM_MODE, 0);
        door_cam_start(&b, &s_cars[0], b.t.exit_side);      /* (d) Driver 2 view 5 while getting out */
        door_cam_apply(&b);
        c246_exit(&b);                                     /* C246: chase music stops when Tanner gets out */
        b.snd = 1; b.snd_timer = 0;                        /* (e) Driver 2 MakeTheCarShutUp: the idle stops at once */
        snd_play(2, b.t.x, b.t.y, b.t.z, 0, 4096u);         /* (f) Driver 2: door open (s2) at the player */
        code_sound(b.snd);
        code_on_foot(1);
        body_write(&b);                                 /* (n) the get-out animation: car 0 = the car */
        ped_write(b.ped, &b.t);
        blk_store(&b);
        if (logging()) fprintf(stdout, "driver.personal: C204 f%u getting out at %d %d %d side %d, ped slot %d, left car %d\n",
                               (unsigned)fc, (int)b.t.x, (int)b.t.y, (int)b.t.z, (int)b.t.exit_side, (int)b.ped, (int)b.left_car);
        return;
    }
    /* on foot */
    code_on_foot(1);
    if ((b.flags & F_PARKED) && rdb(REC_OF(PARK_REC) + 1u) == 1) {
        int64_t dx = rds(CAR_OF(PARK_CAR) + 0x18u) - b.t.x, dz = rds(CAR_OF(PARK_CAR) + 0x20u) - b.t.z;
        if (dx * dx + dz * dz > (int64_t)PING_OUT * PING_OUT) {
            zero_guest(REC_OF(PARK_REC), 0x50u);         /* Driver 2 pings the empty car out */
            b.flags &= ~F_PARKED;
            if (logging()) fprintf(stdout, "driver.personal: C204 f%u parked car pinged out\n", (unsigned)fc);
        }
    } else if (b.flags & F_PARKED) {
        b.flags &= ~F_PARKED;
    }
    c246_frame(&b, 0);                                  /* C246: on foot = not armed */
    wr(FELONY, 0);                                      /* Driver 2 NoteFelony: no felony for a pedestrian */
    if (carfel_on()) {                                  /* (m) Driver 2: damage bar 0 on foot; police flags */
        wrh(CAR0 + 0x17Cu, 0);
        carfel_scan(&b);
    }
    cars_for_foot(&b);
    s_coll_car0 = 0; s_coll_parked = (b.flags & F_PARKED) != 0;
    code_taken(-1);
    civ_step(&b);                                       /* 1b: the pulled-out driver walks off */
    test_aid(&b, pad);
    if (test_bring()) cars_for_foot(&b);
    if (c245_test_aid(&b)) cars_for_foot(&b);
    {   /* (j) one log line per TRIANGLE press on foot (also in a probe's log): the nearest car and why it was (not) taken */
        static int prev_tri;
        int tri = (pad & C204_PAD_ACTION) != 0;
        if (tri && !prev_tri && b.t.state != C204_ST_GETIN && b.t.state != C204_ST_GETOUT) {
            int bi = -1; int64_t bd = -1;
            for (int i = 0; i < 26; i++) {
                const C204Car* c = &s_cars[i];
                if (c->kind == C204_CAR_NONE || (c->y - b.t.y < 0 ? b.t.y - c->y : c->y - b.t.y) >= 800 * SCALE / 100) continue;
                int64_t dx = b.t.x - c->x, dz = b.t.z - c->z;
                if ((dx < 0 ? -dx : dx) >= 4096 * SCALE / 100 || (dz < 0 ? -dz : dz) >= 4096 * SCALE / 100) continue;
                if (bd < 0 || dx * dx + dz * dz < bd) { bd = dx * dx + dz * dz; bi = i; }
            }
            if (bi < 0) fprintf(stdout, "driver.personal: C204 f%u TRIANGLE: no car near\n", (unsigned)fc);
            else {
                const C204Car* c = &s_cars[bi];
                fprintf(stdout, "driver.personal: C204 f%u TRIANGLE: nearest car %d kind %d dist %d range %d (half w %d) speed %d m11 %d special %d\n",
                        (unsigned)fc, bi, c->kind, (int)sqrt((double)bd), (c->mini ? 5 : 2) * c->half_w, c->half_w, (int)((c->wheel_speed + 2048) >> 12),
                        c->m11, c->special);
                if (c245_on()) {                     /* C245: Tanner in the car's frame vs its door window */
                    int32_t rx = b.t.x - c->x, rz = b.t.z - c->z, h = c->dir & 4095;
                    int32_t dx = (int32_t)(((int64_t)rx * s_rcs[h * 2 + 1] - (int64_t)rz * s_rcs[h * 2]) >> 12);
                    int32_t dz = (int32_t)(((int64_t)rx * s_rcs[h * 2] + (int64_t)rz * s_rcs[h * 2 + 1]) >> 12);
                    int32_t f = c->door_f, bk = c->door_b;
                    if (!f && !bk) { f = c->half_l - 200 * SCALE / 100; bk = c->half_l - 480 * SCALE / 100; }
                    fprintf(stdout, "driver.personal: C245 f%u car %d box %d x %d door %d..%d%s: Tanner dx %d dz %d\n", (unsigned)fc, bi,
                            c->half_w, c->half_l, bk, f, c->door_f || c->door_b ? " (measured)" : " (Driver 2)", dx, dz);
                }
            }
        }
        prev_tri = tri;
    }
    c474_diag(&b, fc, 0);
    if (c248_on() && !c877_on() && !c886_now() && (pad & C204_PAD_ACTION) && b.t.state != C204_ST_GETIN && b.t.state != C204_ST_GETOUT && chase_on_tanner(&b)) {
        static uint32_t refused_f;                       /* Q105: no car while the cops chase him (user rule beyond Driver 2) */
        if (logging() && fc != refused_f + 1u) {
            fprintf(stdout, "driver.personal: C248 f%u TRIANGLE refused: a pursuit is on (position known %d)\n", (unsigned)fc, (int)rds(PURSUIT));
            c474_diag(&b, fc, 1);
        }
        refused_f = fc;
        pad &= ~(uint32_t)C204_PAD_ACTION;
    }
    /* C405 (Infrastructure #134, 13.11.; CHI_C405, runtime, default ON since #134 tested 13.11.; =0 off): while a played cutscene's stream
     * drives the on-foot player (C378 chi_c204_u2_cut_pose: the REDRIVER2-recorded position / dir / action / frame1 of that
     * cutscene frame, written at the ped drawer 0x8005DB30 AFTER this plugin's drawer on the same hook), the game step ran
     * c204_step with pad 0 = PedDoNothing (tanner.c st_none: frame = 0 every frame, SetupDoNowt -> BACK), so the next draw
     * always showed the standing pose sliding along the recorded path (probe 50, user 13.11.: 'Tanner runs in the intro, no arm
     * or leg movement'). Driver 2 animates that ped from the stream itself (pedest.c on the cutscene's pad records = the recording);
     * the recorded pose is the frame's result, so no own step on top of it. */
    static int c405 = -1;
    if (c405 < 0) { const char* ev5 = getenv("CHI_C405"); c405 = !(ev5 && *ev5 == '0'); }   /* default ON since #134 tested 13.11. (=0 off) */
    e.action_needed = chi_c530_action_needed();         /* C530 (#183): a Tanner-action point (switch / booth): TRIANGLE presses */
    {   static int c635 = -1;                           /* C635 (#404): the press clears the idle fidget's 'backwards' (CHI_C635, default off) */
        if (c635 < 0) { const char* e6 = getenv("CHI_C635"); c635 = e6 && *e6 == '1'; }
        e.press_fix = c635; }
    e.seat = chi_c590_sit_on() ? chi_c590_seat : NULL;  /* C590 (#195): FindTannerASeat (CHI_C590_SIT, default off) */
    uint32_t ev = (c405 && cut_pose) ? 0u : c204_step(&b.t, &e, pad, steer, analog);
    if (ev & C204_EV_EXIT_DONE) {
        wr(CAM_HEIGHT, (uint32_t)CAM_FOOT_H);
        wr(CAM_MAXD, (uint32_t)CAM_FOOT_D);
        if (rds(CAM_CURD) > CAM_FOOT_D) wr(CAM_CURD, (uint32_t)CAM_FOOT_D);
        door_cam_end(&b, 0, b.t.car_dir, 0);                 /* Driver 2: view 0, angle = car direction + 1536 */
        b.snd = 2;                                       /* Driver 2: no player car = engine channels at -10000 */
        exit_fx_done(&b);                                /* (n) lights / siren off after the animation */
    }
    if (ev & C204_EV_ENTER_START) {
        door_cam_start(&b, &s_cars[b.t.enter_car], b.t.exit_side);
        if ((ev & C204_EV_HEY) && take_on()) civ_start(&b);   /* 1b: Driver 2 CreatePedAtLocation(.., CIVWALK) */
        if (logging()) fprintf(stdout, "driver.personal: C204 f%u getting into car %d (model %d, record state %d)%s\n", (unsigned)fc,
                               b.t.enter_car, (int)rdb(CAR_OF(b.t.enter_car) + 2u),
                               b.t.enter_car >= 1 && b.t.enter_car <= 24 ? (int)rdb(REC_OF(b.t.enter_car - 1) + 1u) : -1,
                               (ev & C204_EV_HEY) ? ", Hey!" : "");
        if (logging() && b.t.enter_car >= 1 && b.t.enter_car <= N_TRAFFIC) {   /* C599 test line: the C129 core state of that car */
            int ctrl = -1, thr = -1, rd_ = 0, ln = 0, ms = 0, civ = c129_state(b.t.enter_car, &ctrl, &thr, &rd_, &ln, &ms);
            fprintf(stdout, "driver.personal: C599 f%u car %d civ %d thrust %d ctrl %d -> %s\n", (unsigned)fc, b.t.enter_car, civ, thr, ctrl,
                    (ev & C204_EV_HEY) ? "driver pulled out" : "no driver");
        }
    }
    /* (f) Driver 2's Tanner sounds: footsteps s0 / s1 (-5000), door open s2 at Tanner, door close s3 at the car, 'Hey!' s5 */
    if (ev & C204_EV_STEP0) snd_play(0, b.t.x, b.t.y, b.t.z, -5000, 4096u);
    if (ev & C204_EV_STEP1) snd_play(1, b.t.x, b.t.y, b.t.z, -5000, 4096u);
    if (ev & C204_EV_DOOR_OPEN) snd_play(2, b.t.x, b.t.y, b.t.z, 0, 4096u);
    if (ev & C204_EV_HEY) snd_play(5, b.t.x, b.t.y, b.t.z, 0, 4096u);
    if ((ev & C204_EV_DOOR_CLOSE) && b.t.car >= 0 && b.t.car < 26) {
        uint32_t ca = CAR_OF((ev & C204_EV_EXIT_DONE) ? (b.left_car > 0 && b.left_car < 26 ? b.left_car : PARK_CAR) : b.t.car);
        snd_play(3, rds(ca + 0x18u), rds(ca + 0x1Cu), rds(ca + 0x20u), 0, 4096u);
    }
    code_sound(b.snd);
    if (ev & C204_EV_ENTER_DONE) {
        if (b.t.enter_car == PARK_CAR && (b.flags & F_PARKED)) {
            int car_dir = b.t.car_dir;
            unpark_car();
            ped_free(b.ped);
            wr(CAM_HEIGHT, (uint32_t)b.cam_h); wr(CAM_MAXD, (uint32_t)b.cam_d); wr(CAM_CURD, (uint32_t)b.cam_cur);
            door_cam_end(&b, b.cam_mode, car_dir, 1);          /* Driver 2: lastCarCameraView, angle = car dir + 1536 */
            wr(FELONY, (uint32_t)b.felony);              /* back in the own car: its felony again */
            exit_fx_back(&b);                            /* (n) the own police car's flag back, siren off */
            c683_entered();                              /* C683 (#237): a wrecked own car = Driver 2's wrecked car */
            if (s_c292) c292_end(&b);                    /* C292: the own car's horn entry (still pending) */
            Block keep = b;
            memset(&b, 0, sizeof b);
            if (keep.flags & F_CIV) {                    /* 1b: the pulled-out driver keeps walking */
                b.flags = F_CIV; b.civ_ped = keep.civ_ped; b.civ_t = keep.civ_t; b.civ_x = keep.civ_x; b.civ_z = keep.civ_z;
                b.civ_dir = keep.civ_dir; b.t.y = keep.t.y;
            }
            b.test_n = keep.test_n;
            b.mus = keep.mus;                            /* C246 */
            memcpy(b.empty, keep.empty, sizeof b.empty);  /* (h) other left cars stay empty cars */
            b.empty[PARK_CAR] = 0;
            /* (e) Driver 2 ChangePedPlayerToCar: a parked / empty car (the own car always is) starts after a slight
             * pause (RequestSlightPauseBeforeCarSoundStarts: 10 frames silent, start sound at 4); a moving one at once */
            b.snd = 2; b.snd_timer = 10;
            code_on_foot(0);
            code_sound(b.snd);
            blk_store(&b);
            if (logging()) fprintf(stdout, "driver.personal: C204 f%u back in the car\n", (unsigned)fc);
            return;
        }
        if (take_on() && onfoot_allowed() && b.t.enter_car >= 1 && b.t.enter_car <= N_TRAFFIC) {   /* 1b: a traffic / abandoned car */
            int k = b.t.enter_car, car_dir = b.t.car_dir, parked = rdb(REC_OF(k - 1) + 1u) == 1;
            if (take_car(&b, k)) {
                ped_free(b.ped);
                b.ped = -1;
                b.flags &= ~(F_FOOT | F_PED);
                wr(CAM_HEIGHT, (uint32_t)b.cam_h); wr(CAM_MAXD, (uint32_t)b.cam_d); wr(CAM_CURD, (uint32_t)b.cam_cur);
                door_cam_end(&b, b.cam_mode, car_dir, 1);      /* Driver 2: lastCarCameraView, angle = car dir + 1536 */
                wr(FELONY, carfel_on() ? (uint32_t)b.take_fel : 0u);   /* Driver 2: the car's own felony rating (a civilian's: 0) */
                c681_theft(k);                                 /* C681 (#237): a theft the cops see (CHI_C681=1) */
                c683_entered();                                /* C683 (#237) */
                b.snd = parked ? 2 : 0;                        /* parked / empty: slight pause; a car with a driver: at once */
                b.snd_timer = parked ? 10 : 0;
                code_on_foot(0);
                code_taken(b.take_m);
                code_sound(b.snd);
                c735_take(&b);                                 /* C735: a taken police car = the siren on the horn button */
                blk_store(&b);
                u2_c204_took(k);                              /* C268 U1: a mission target car follows the player */
                if (logging()) fprintf(stdout, "driver.personal: C204 f%u took car %d (model %d, palette %d, %s)\n", (unsigned)fc, k,
                                       b.take_m, b.take_pal, parked ? "parked" : "had a driver");
                return;
            }
            b.t.on_foot = 1; b.t.state = C204_ST_NONE;          /* the car is gone: Tanner stays on foot */
            if (logging()) fprintf(stdout, "driver.personal: C204 f%u car %d gone before Tanner got in\n", (unsigned)fc, k);
        }
    }
    c770_frame(&b, ev, fc);                             /* C770: 'You have drowned.' + the end (switch off: exit at dying 41) */
    door_cam_apply(&b);
    body_write(&b);                                     /* (n) during the get-out animation car 0 = the car */
    exit_fx_foot(&b);                                   /* (n)/(r) no siren / skid / handbrake state on Tanner */
    if (s_c292 == 1 && b.t.state != C204_ST_GETOUT && !(rd(0x8009705Cu) & 0x08u) && !rd(SIREN_W))   /* (2: until a car is entered) */
        c292_end(&b);                                   /* C292: on foot, R1 let go: the own car's horn entry back */
    ped_write(b.ped, &b.t);
    blk_store(&b);
    if (logging() && (ev || (fc & 15u) == 0u))
        fprintf(stdout, "driver.personal: C204 f%u pad %04x pos %d %d %d dir %d action %d state %d frame %d stop %d ev %03x\n",
                (unsigned)fc, (unsigned)pad, (int)b.t.x, (int)b.t.y, (int)b.t.z, (int)b.t.dir, b.t.action, b.t.state,
                b.t.frame, b.t.stop, (unsigned)ev);
    if (logging() && (fc & 15u) == 0u)
        fprintf(stdout, "driver.personal: C204 coll f%u boxes %d hits %d cam %d rej %d %d %d %d %d %d %x %d\n", (unsigned)fc, s_dbg_boxes, s_dbg_hits, (int)rds(CAM_CURD),
                s_dbg_rej[0], s_dbg_rej[1], s_dbg_rej[2], s_dbg_rej[3], s_dbg_rej[4], s_dbg_rej[5], (unsigned)s_dbg_rej[6], s_dbg_rej[7]);
    if (logging() && (fc & 15u) == 0u && b.left_car >= 1 && b.left_car <= N_TRAFFIC)   /* 1b: the car Tanner left */
        fprintf(stdout, "driver.personal: C204 f%u left car %d: record state %d id %d model %d pos %d %d\n", (unsigned)fc, b.left_car,
                (int)rdb(REC_OF(b.left_car - 1) + 1u), (int)rdb(REC_OF(b.left_car - 1)), (int)rdb(REC_OF(b.left_car - 1) + 0x10u),
                (int)rds(CAR_OF(b.left_car) + 0x18u), (int)rds(CAR_OF(b.left_car) + 0x20u));
    if (logging() && (b.flags & F_PARKED)) {             /* test aid: the nearest other car to the parked one */
        int64_t best = -1; int bi = -1;
        for (int i = 1; i < 24; i++) {
            if (!rdb(REC_OF(i - 1) + 1u)) continue;
            int64_t dx = rds(CAR_OF(i) + 0x18u) - rds(CAR_OF(PARK_CAR) + 0x18u), dz = rds(CAR_OF(i) + 0x20u) - rds(CAR_OF(PARK_CAR) + 0x20u);
            if (best < 0 || dx * dx + dz * dz < best) { best = dx * dx + dz * dz; bi = i; }
        }
        if (best >= 0 && best < 900LL * 900LL)
            fprintf(stdout, "driver.personal: C204 f%u car %d within %d of the parked car\n", (unsigned)fc, bi, (int)sqrt((double)best));
    }
    if (logging() && ((fc & 15u) == 0u || (fc > 770u && fc < 810u)) && (b.flags & F_PARKED))
        fprintf(stdout, "driver.personal: C204 f%u car24 pos %d %d %d vel %d %d %d thrust %d steer %d hb %d speed %d st %d\n", (unsigned)fc,
                (int)rds(CAR_OF(PARK_CAR) + 0x18u), (int)rds(CAR_OF(PARK_CAR) + 0x1Cu), (int)rds(CAR_OF(PARK_CAR) + 0x20u),
                (int)rds(CAR_OF(PARK_CAR) + 0x40u), (int)rds(CAR_OF(PARK_CAR) + 0x44u), (int)rds(CAR_OF(PARK_CAR) + 0x48u),
                (int)rds(CAR_OF(PARK_CAR) + 0xF0u), (int)rds(CAR_OF(PARK_CAR) + 0xF4u), (int)rds(CAR_OF(PARK_CAR) + 0xFCu),
                (int)rds(CAR_OF(PARK_CAR) + 0x104u), (int)rdb(REC_OF(PARK_REC) + 1u));   /* #338: 4 arguments the format never printed dropped */
}

/* C268 U1 (Infrastructure #75): Driver 2 story missions (chicago/u2/u2_plugin.c, CHI_U2=1).
 * chi_c204_u2_foot: 1 = Tanner is on foot. chi_c204_start_on_foot: Driver 2's on-foot mission start (mission.c LoadMission
 * 'type & 2' -> PlayerStartInfo type 2 = a pedestrian player, no player car): Tanner stands at car 0's place facing its
 * heading, car 0 is his body from that frame (no parked own car, no get-out animation). Returns 1 when Tanner is on foot.
 * u2_c204_took / u2_c204_left (driver_chicago.c): the mission's target cars follow the player. */
/* #77 (C268): Driver 2's SetDoorsLocked (mission.c lockAllTheDoors, read by ai.c TannerStuckInCar): while a D2 mission
 * locks the doors the player cannot get out of his car. Set every mission frame by u2_plugin.c from the core's state
 * (0 outside a D2 mission = unchanged C204) */
int chi_c204_u2_doors(int v) { s_u2_doors = v != 0; return s_u2_doors; }
int chi_c204_u2_foot(void) {
    if (!c204_enabled() || !s_blk || rd(s_blk) != C204_MAGIC) return 0;
    return (rd(s_blk + (uint32_t)offsetof(Block, flags)) & F_FOOT) != 0;
}
/* C378 (Infrastructure #121, called only by chicago/u2/u2_c378.c while a played Driver 2 cutscene's Tanner stream runs, CHI_C378):
 * the on-foot player Tanner takes the REDRIVER2-recorded pose of that cutscene frame (pedest.c: position x / z (Driver 1 units),
 * dir.vy, the action = motion lump, frame1); height from C204's own ground. 1 = applied */
int chi_c204_u2_cut_pose(int32_t x, int32_t z, int32_t dir, int action, int frame) {
    if (!c204_enabled() || !s_blk) return 0;
    s_cut_pose_fc = rd(FRAME_CTR);
    Block b;
    blk_load(&b);
    if (b.magic != C204_MAGIC || !(b.flags & F_FOOT) || !b.t.on_foot || b.t.state == C204_ST_GETIN || b.t.state == C204_ST_GETOUT) return 0;
    int32_t g = env_ground(NULL, x, b.t.y, z);
    int prev_f = b.t.frame;
    b.t.x = x; b.t.z = z;
    if (g != (int32_t)0x80000000) b.t.y = g + 130 * SCALE / 100;
    b.t.dir = (int16_t)(dir & 4095); b.t.action = (uint8_t)action; b.t.frame = (uint8_t)frame;
    b.t.state = C204_ST_NONE; b.t.speed = 0;
    body_write(&b);
    ped_write(b.ped, &b.t);
    blk_store(&b);
    /* C582 (Infrastructure #193, CHI_C582=1, default OFF): Tanner walking in a played cutscene (the on-foot player stream, e.g.
     * M1's intro, probe-55 snapshot 232709) had no footsteps: the pose comes from the recording, C204's own walk step (tanner.c,
     * footstep events) never runs. Driver 2 pedest.c AnimatePed runs for that stream ped like for the player: TANNER_MODEL,
     * type < PED_ACTION_BACK (walk / run), frame1 3 -> Tanner bank s0, frame1 11 -> s1, -5000, pitch 0x1000, not on silent
     * ground (the same rule as C204's own steps). Once per recorded frame change. */
    if (c582_on() && action >= 0 && action < 2 && frame != prev_f && (frame == 3 || frame == 11) && !env_silent(NULL, x, b.t.y, z))
        snd_play(frame == 3 ? 0 : 1, b.t.x, b.t.y, b.t.z, -5000, 4096u);
    return 1;
}
/* C378: the ground height (Driver 1 units, y up) C204 stands Tanner on at (x, z); 0x80000000 = none */
int32_t chi_c204_ground(int32_t x, int32_t y, int32_t z) { return env_ground(NULL, x, y, z); }
/* C268 U1 test aid (u2 CHI_U2_TEST=1 only; runner u2_mission logic tier): Tanner stands at (x, z) looking along `look` */
int chi_c204_test_tanner_at(int32_t x, int32_t z, int32_t look) {
    if (!c204_enabled() || !s_blk) return 0;
    Block b;
    blk_load(&b);
    if (b.magic != C204_MAGIC || !(b.flags & F_FOOT) || b.t.state == C204_ST_GETIN || b.t.state == C204_ST_GETOUT) return 0;
    b.t.x = x; b.t.z = z; b.t.dir = (int16_t)((look + 2048) & 4095);
    b.t.state = C204_ST_NONE; b.t.speed = 0;
    body_write(&b);
    ped_write(b.ped, &b.t);
    blk_store(&b);
    return 1;
}
/* C268 #89 (chicago/u2/u2_events2.c): Driver 2's StepEvents carries Tanner standing on a moving ferry / boat (event.c:
 * carsOnBoat bit TANNER_COLLIDER_CARID -> pos += the boat's step, SetTannerPosition). Returns 1 (on foot, not getting in /
 * out) with his position after adding dx / dz (D1 units); 0 = nothing done. Only called during a D2 mission's boat ride. */
int chi_c204_u2_carry(int32_t dx, int32_t dz, int32_t* x, int32_t* z) {
    if (!c204_enabled() || !s_blk) return 0;
    Block b;
    blk_load(&b);
    if (b.magic != C204_MAGIC || !(b.flags & F_FOOT) || b.t.state == C204_ST_GETIN || b.t.state == C204_ST_GETOUT) return 0;
    if (dx || dz) {
        b.t.x += dx; b.t.z += dz;
        body_write(&b);
        ped_write(b.ped, &b.t);
        blk_store(&b);
    }
    *x = b.t.x; *z = b.t.z;
    return 1;
}
/* C561 r2 (Infrastructure #198, user probe 56 F22; additive, called only by chicago/u2 under CHI_C561R=1): a Driver 2 on-foot
 * mission start with a car picked in Select Mission parks car 0 (= the picked pack car) as the own car in car 24 (park_car, as
 * getting out) during the next chi_c204_start_on_foot; Tanner then walks to it like Driver 2's player to the mission's car. */
static int s_c561r_park;
void chi_c204_u2_park_request(void) { s_c561r_park = 1; }
int chi_c204_u2_own_parked(void) {                       /* 1 = the own car stands parked in car 24 (record 23 parked) */
    if (!s_blk || !c204_enabled() || rd(s_blk) != C204_MAGIC) return 0;
    return (rd(s_blk + (uint32_t)offsetof(Block, flags)) & F_PARKED) && rdb(REC_OF(PARK_REC) + 1u) == 1;
}
int chi_c204_start_on_foot(void) {
    if (!c204_enabled()) return 0;
    rcs_load();
    if (s_bad) return 0;
    Block b;
    blk_load(&b);
    if (b.magic == C204_MAGIC && (b.flags & F_FOOT)) return 1;
    if (rdb(CAR0 + 3u) != 1) return 0;
    memset(&b.t, 0, sizeof b.t);
    int32_t x = rds(CAR0 + 0x18u), y = rds(CAR0 + 0x1Cu), z = rds(CAR0 + 0x20u), d = rds(CAR0 + 0xF8u) & 4095;
    int32_t g = env_ground(NULL, x, y, z);
    b.t.on_foot = 1;
    b.t.x = x; b.t.z = z;
    b.t.y = (g == (int32_t)0x80000000 ? y : g) + 130 * SCALE / 100;
    b.t.dir = (int16_t)((d + 2048) & 4095);            /* he looks along dir - 2048 = the start rotation */
    b.t.car = -1; b.t.enter_car = -1; b.t.car_dir = (int16_t)d;
    b.t.state = C204_ST_NONE; b.t.action = C204_WALK;
    b.flags = F_FOOT | (b.flags & F_CIV);
    b.left_car = 0;
    if (s_c561r_park && rdb(REC_OF(PARK_REC) + 1u) == 0) {   /* C561 r2 (#198, chi_c204_u2_park_request; CHI_C561R only): the */
        park_car();                                      /* picked car waits parked as the own car (the u2 binding moves it */
        b.own_bx = rds(0x80093384u); b.own_bz = rds(0x80093388u);   /* to the mission car's spot); entering = the own-car path */
        b.own_reach = rdh(CAR_OF(PARK_CAR) + 0x16u);
        b.flags |= F_PARKED;
        b.left_car = PARK_CAR;
        left_mark(&b, PARK_CAR, 1);
    }
    s_c561r_park = 0;
    b.ped = tanner_3d() ? -1 : ped_alloc(&b.t);
    if (b.ped >= 0) b.flags |= F_PED;
    b.felony = 0;
    wr(FELONY, 0);
    b.cam_h = rds(CAM_HEIGHT); b.cam_d = rds(CAM_MAXD); b.cam_cur = rds(CAM_CURD); b.cam_mode = rdb(CAM_MODE);
    wrb(CAM_MODE, 0);
    b.snd = 2;                                           /* (e) no player engine while on foot */
    code_on_foot(1);
    code_sound(b.snd);
    body_write(&b);
    ped_write(b.ped, &b.t);
    blk_store(&b);
    if (logging()) fprintf(stdout, "driver.personal: C204 f%u U2 on-foot start at %d %d %d dir %d\n", (unsigned)rd(FRAME_CTR),
                           (int)x, (int)b.t.y, (int)z, (int)b.t.dir);
    return 1;
}

/* C401 (Infrastructure #131; called by chicago/u2/u2_plugin.c while CHI_C401_CAM is on, default ON): Driver 2's on-foot camera for an on-foot
 * mission start. Driver 2 (camera.c PlaceCameraFollowCar): a pedestrian player has cameraCarId -1 (cutscene.c ReleaseInGameCutscene
 * / players.c), so maxCameraDist stays 850 and carheight -220 - the values C204 already uses after getting out of a car
 * (C204_EV_EXIT_DONE: CAM_FOOT_D / CAM_FOOT_H). chi_c204_start_on_foot kept the car's camera (Driver 1: 1600 / 300): Tanner stood
 * twice as far ahead as in Driver 2 (M7 after the intro: 1600 vs D2 850 x 1.32). The car's values stay saved in the block (b.cam_*)
 * for the first car he takes. 1 = set (Tanner on foot). */
int chi_c204_u2_foot_cam(void) {
    if (!c204_enabled() || !s_blk) return 0;
    Block b;
    blk_load(&b);
    if (b.magic != C204_MAGIC || !(b.flags & F_FOOT) || b.t.state == C204_ST_GETIN || b.t.state == C204_ST_GETOUT) return 0;
    wr(CAM_HEIGHT, (uint32_t)CAM_FOOT_H);
    wr(CAM_MAXD, (uint32_t)CAM_FOOT_D);
    if (rds(CAM_CURD) > CAM_FOOT_D) wr(CAM_CURD, (uint32_t)CAM_FOOT_D);
    if (logging()) fprintf(stdout, "driver.personal: C401 f%u on-foot start camera: distance %d height %d (Driver 2 850 / 220)\n", (unsigned)rd(FRAME_CTR),
                           (int)CAM_FOOT_D, (int)CAM_FOOT_H);
    return 1;
}

/* C354 (Infrastructure #115; called by chicago/u2/u2_plugin.c only with CHI_C354=1): Driver 2's InitPlayer car of a D2 mission
 * that starts in a car (MS_MISSION playerCarModel / playerCarColour, mission.c LoadMission -> PlayerStartInfo[0]): car 0
 * becomes resident model m (1..5) with Driver 1 palette byte pal, exactly as a car Tanner took (1b): DrawCar / DentCar /
 * cosmetics / handling rows of model m (k_take), its civilian paint (palette word around car 0's DrawCar, C273T variant),
 * its engine / horn; getting out leaves it as an empty parked civilian car of that model / paint (Driver 2: the player's
 * car stays). The caller writes car 0's clean dent vertices of model m first. 1 = done, 0 = not possible (taking off, on
 * foot, already a taken car). */
int chi_c204_u2_start_car(int m, int pal) {
    if (!c204_enabled() || !take_on() || s_take_bad || m < 1 || m > 5) return 0;
    rcs_load();
    if (s_bad) return 0;
    Block b;
    blk_load(&b);
    if (b.flags & (F_FOOT | F_TAKEN)) return 0;
    for (uint32_t i = 0; i < 65u; i++) b.own_panel[i] = rd(PANEL_PL + 4u * i);
    for (uint32_t i = 0; i < 65u; i++) wr(PANEL_PL + 4u * i, 0);
    wrb(CAR0 + 2u, (uint8_t)m);
    b.take_m = m; b.take_pal = pal & 0xFF;
    b.flags |= F_TAKEN;
    take_sound(&b, m);
    code_taken(m);
    blk_store(&b);
    if (logging()) fprintf(stdout, "driver.personal: C204 f%u U2 start car: model %d, palette %d (C354)\n", (unsigned)rd(FRAME_CTR), m, pal);
    return 1;
}

PSX_MOD_CONSTRUCTOR(c204_register) {
    psx_mod_register_activation_plugin("driver.on-foot", on_foot_activate);
    psx_mod_register_function_entry_plugin("driver.on-foot", PED_DRAW_FN, c204_draw_entry);   /* 1c: Tanner's drawer */
    psx_mod_register_function_entry_plugin("driver.on-foot", 0x8003A698u, c204_drawcar_entry);   /* 1b: DrawCar */
    psx_mod_register_function_entry_plugin("driver.on-foot", 0x8003B208u, c204_wheels_entry);    /* 1b: DrawCarWheels */
    psx_mod_register_function_entry_plugin("driver.on-foot", 0x8002E230u, c204_lowmodel_entry);  /* 1b: low model draw */
    psx_mod_register_function_entry_plugin("driver.on-foot", 0x8003CFE8u, c384_cam_entry);       /* C384: follow camera */
}
/* C907 (#408, CHI_C907): a slot fitted into this session brought a block this session had not taken: its owner uses it from now on
 * (id 1 the C204 block, 2 the rest table, 3 the own car's dent bytes, 4 the drowning text) */
void chi_c907_c204(uint32_t a, uint32_t size, uint32_t id) {
    (void)size;
    if (id == 1u && !s_blk) s_blk = a;
    else if (id == 2u && !s_rest_tab) s_rest_tab = a;
    else if (id == 3u && !s_c803) s_c803 = a;
    else if (id == 4u && !s_c770_txt) s_c770_txt = a;
    else if (id == 5u && !s_c683_w) s_c683_w = a;
}
/* whose 32 byte block this is: 1 = C222's rest table, 2 = C683's words, 3 = the drowning message, 0 = not one of them */
uint32_t chi_c907_c204_id(uint32_t a) { return !a ? 0u : a == s_rest_tab ? 1u : a == s_c683_w ? 2u : a == s_c770_txt ? 3u : 0u; }
uint32_t chi_c907_c204_blk(void) { return s_blk; }
/* after every load: the loaded code words of the rest loop name the table they read (a slot brings its own; its owner is not known
 * while those words are off) */
void chi_c907_c204_loaded(void) {
    uint32_t hi = rd(W_REST + 4u * 15u), lo = rd(W_REST + 4u * 39u);
    if ((hi >> 16) != 0x3C04u || (lo >> 16) != 0x9084u) return;
    uint32_t a = (hi << 16) + (uint32_t)(int32_t)(int16_t)lo;
    if (a == s_rest_tab || (a >> 24) != 0x9Fu) return;
    if (s_rest_tab) fprintf(stdout, "driver.personal: C907 rest table %08x -> %08x (the loaded state's)\n", (unsigned)s_rest_tab, (unsigned)a);
    s_rest_tab = a;
}
