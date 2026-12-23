/* driver_chicago_06_cheats_variants_weather.c: part 6 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - cheat files (C569, C627, C684, C691, C861, C876, C642, C695) and the Cheats screen pages (C88, C252, C641, C662)
 *   - level table entry of the chosen city, day / night variants, the mission parse of a variant
 *   - weather per map (C174, C689), Pro Miami decks (C342, C343)
 ==== C897 end of the part header ==== */
#include "chicago/c569/c569_cheats.c"   /* C569-C574 (#191): CHAOS, FEATHER / INF MASS pair, HIGH GRAVITY, HANDLING, DENSE TRAFFIC, LOW POLY player (default off) */
#include "chicago/c627/c627_cheats.c"   /* C627-C631 (#204): GIANT, ALL BUSES row, GHOST, HORN JUMP, FREEZE TIMER (default off) */
#include "chicago/c684/c684_cam.c"      /* C684 / C685 (#238): per-car camera on every car change, WIDE VIEW cheat (default off) */
#include "chicago/c684/c691_gta.c"      /* C691 (#238): GTA VIEW cheat, top-down camera + 360-degree culling (default off) */
#include "chicago/c861/c861_nodrown.c"  /* C861 (#370): NO DROWNING cheat, water carries the player (CHI_C861, default off) */
#include "chicago/c876/c876_faults.c"   /* C876 (#371): RETURN TO FAULTS cheat, L1 drops the ground of the car's region (CHI_C876, default off) */
#include "chicago/c884/c884_sky.c"      /* C884 (#371): per-frame sky log (CHI_C884_LOG, test aid, default off); the fall fix = CHI_C884F in c876 */
#include "chicago/c642/c642_mirror.c"   /* C642 (#215): MIRROR (Driver 1's dormant flag 0x8009D8F0 + cull / input / map words; CHI_C642, default off) */
/* C88 (24.10., layout 2 after the user's probe review): Cheats screen pages (FRONTEND screen id 0x801CDE5C == 6).
 * Driver 1's screen: row k (0..count-1, count 0x800967D8 = 8) is drawn when its unlock entry 0x8008671C + 0x38 k starts
 * with -2, name from the pointer table 0x801CEA40, On/Off from 0x8009681C (row 1) / 0x80096820 (row 2) / 0x8009D8DC +
 * 4 (k - 3) (row 0 none); cross runs the jump table 0x801C0728 (rows 1-5, 7 toggle their word, row 0 = credits, row 6 =
 * no-op 0x801C74D4). Driver 1's unused row 6 ("NULL") stays hidden.
 *  Page 1: CREDITS, INVINCIBILITY, IMMUNITY, REAR WHEEL, MINIS, STILTS, ANTIPODEAN (row 6, shown / toggled through row 6's
 *          word as a proxy), PAGE 2 (row 7).
 *  Page 3 (C170 / C171, Infrastructure #7): LOW POLY (0x800937D4), NOCLIP (0x800937D8), PAGE 1; page 2's last row = PAGE 3.
 *  Page 2: rows 1.. = LOW GRAVITY, INFINITE MASS, SUPER SPEED, NIGHTMARE, FEATHER, HELL (C99; CHI_C88_NIGHTMARE=0 hides both), then PAGE 3; row 0 and
 *          the rest hidden (count = last row + 1). Room for 2 more cheats (rows up to 6, the page row 7).
 * Every cheat row shows / toggles its row's Driver 1 word as a proxy: the true values live in tv[] while the screen is
 * up (synced back every vblank, written to the real words when the screen is left). Page rows: jump -> the no-op, the
 * plugin turns the page on cross. Hidden rows: unlock word -3 (driver.personal's unlock-all leaves -3 alone). Page rows
 * have no On/Off: a FRONTEND draw patch (0x801C765C..88, written here on screen entry, checked word by word) skips the
 * On/Off when the row's unlock entry +4 (first code step, unused once unlocked) is negative; cheat rows get a positive
 * value there (row 6, Driver 1's NULL row, has -1). Triangle leaves the screen as in Driver 1 (tables restored). Host-only (M8: the draw patch in the package's
 * FRONTEND patches, labels in the overlay's tail, the table writes from guest code). CHI_C88_MENU=0: off. */
static int nightmare_enabled(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C88_NIGHTMARE"); v = !(e && *e == '0'); }
    return v;
}
#define CH_SCREEN 0x801CDE5Cu
#define CH_UNLOCK 0x8008671Cu
#define CH_NAMES  0x801CEA40u
#define CH_CURSOR 0x801D2E48u
#define CH_COUNT  0x801D2E50u
#define CH_JUMP   0x801C0728u   /* cross jump table (FRONTEND data, KUSEG targets) */
#define CH_ROWS   0x800967D8u   /* number of cheat rows (8) */
#define CH_NOOP   0x001C74D4u
#define CH_HIDDEN 0xFFFFFFFDu
enum { C_NONE = -1, C_INV, C_IMM, C_REAR, C_MINIS, C_STILTS, C_LOWG, C_ANTI, C_INFM, C_SPD2, C_NGHT, C_FTHR, C_HELL,
       C_LOWP, C_NOCL, C_PING, C_PPU, C_SPDU, C_TANK, C_ONEH,
       C_HIGHG, C_HAND, C_CHAOS, C_DENSE,                            /* C571 / C572 / C569 / C573 (#191): SPD2 bits 2-5 */
       C_GIANT, C_BUSES, C_GHOST, C_HJUMP, C_FREEZE,                 /* C627-C631 (#204): SPD2 bits 6-10 */
       C_SHJUMP,                                                     /* C639 (#207): SPD2 0x800 */
       C_MIRR,                                                       /* C642 (#215): Driver 1's mirror flag 0x8009D8F0 */
       C_MEGA,                                                       /* #225 C662 MEGA HORN JUMP: SPD2 0x200 | 0x800 together */
       C_WIDE,                                                       /* #238 C685 WIDE VIEW: SPD2 0x1000 (camera only) */
       C_GTA,                                                        /* #238 C691 GTA VIEW: SPD2 0x2000 (camera only) */
       C_NODR,                                                       /* C861 (#370) NO DROWNING: SPD2 0x4000 */
       C_FAULT,                                                      /* C876 (#371) RETURN TO FAULTS: SPD2 0x8000 */
       C_LEAVE, C_N,                                                 /* C886 (#369) LEAVE CAR: SPD2 0x10000 */
       C_ORIG = 99, C_PAGE = 100 };
static const uint32_t c_real[C_N] = { 0x8009681Cu, 0x80096820u, 0x8009D8DCu, 0x8009D8E0u, 0x8009D8E4u, 0x8009D8E8u,
                                      0x8009D8ECu, 0x800933C4u, 0x800933CCu, 0x800933C8u, 0x800933C4u, 0x8009342Cu,
                                      0x800937D4u, 0x800937D8u, 0x800937F8u,      /* C170 LOW POLY / C171 NOCLIP (exe c170 words),
                                                                                   * C180 PING PONG (PPM, exe c180) */
                                      0x800937F8u, 0x800933CCu,                   /* C252 PING PONG ULTRA (PPM 0x30), ULTRA SPEED (SPD2 2) */
                                      0x80093990u, 0x80093990u,                   /* C286 TANK (DMGX 1), ONE HIT (DMGX 2), exe c286 */
                                      0x800933CCu, 0x800933CCu, 0x800933CCu, 0x800933CCu,     /* #191: SPD2 0x04 / 0x08 / 0x10 / 0x20 */
                                      0x800933CCu, 0x800933CCu, 0x800933CCu, 0x800933CCu, 0x800933CCu,   /* #204: SPD2 0x40..0x400 */
                                      0x800933CCu,                                /* #207 C639: SPD2 0x800 */
                                      0x8009D8F0u,                                /* #215 C642 MIRROR: Driver 1's own flag */
                                      0x800933CCu,                                /* #225 C662 MEGA HORN JUMP: SPD2 0xA00 */
                                      0x800933CCu,                                /* #238 C685 WIDE VIEW: SPD2 0x1000 */
                                      0x800933CCu,                                /* #238 C691 GTA VIEW: SPD2 0x2000 */
                                      0x800933CCu,                                /* C861 (#370) NO DROWNING: SPD2 0x4000 */
                                      0x800933CCu,                                /* C876 (#371) RETURN TO FAULTS: SPD2 0x8000 */
                                      0x800933CCu };                              /* C886 (#369) LEAVE CAR: SPD2 0x10000 */
/* C886 (#369) LEAVE CAR (user 15.12.): the row exists only with CHI_C886=1 (runtime, default OFF); the rule itself is in
 * chicago/c204/c204_plugin.c (block 'C886'). No either-or partner. */
static int c886_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C886"); v = e && *e == '1'; } return v; }
#define C886_BIT 0x10000u
/* C286 (Infrastructure #84 09.11., user probe 45): TANK = the player car's damage capacity x 5, ONE HIT = its capacity - 99 %,
 * either-or like NIGHTMARE / HELL; page 3 under PING PONG ULTRA. Word DMGX 0x80093990 (zero block, gp-0x2DE0): bit 0 TANK,
 * bit 1 ONE HIT; exe c286 scales the player's damage in Driver 1's damage routine 0x8003FAE8 (/ 5, x 100; the HUD bar, the
 * wreck and the dents follow), C190 table rows (replay header bits 19 / 20). Runtime CHI_C286 (default ON since #84 10.11., =0 off). */
static int c286_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C286"); v = !(e && *e == '0'); }   /* default ON since #84 10.11. */
    return v;
}
/* C252 (Infrastructure #64, user 08.11.): PING PONG ULTRA (page 3, under PING PONG) = PPM 0x30: exe c252's FLCV3 doubles the
 * horizontal sling incl. its floor / cap (2 x PING PONG), the plugin's post-physics caps x 2. ULTRA SPEED (page 2, under
 * SUPER SPEED) = SPD2 2: thrust x 4 (2 x SUPER SPEED; drag is linear). Exclusive pairs (one on turns the other off, in tv[]
 * = the words written on leaving): PING PONG / ULTRA, SUPER / ULTRA SPEED, NIGHTMARE / HELL (user 08.11.). Page 2 = LOW GRAVITY,
 * INFINITE MASS, SUPER SPEED, ULTRA SPEED, FEATHER, NIGHTMARE, HELL, PAGE 3 (rows 0-7: row 0 is a plugin-toggled row like 6).
 * On / Off of every row >= 3 and row 0 now comes from the unlock entry +4 (plugin: 1 On, 0 Off, -1 none), so row 0 can carry
 * a cheat (Driver 1 reads row 0 / 3's word through the same pointer). Runtime, default on; CHI_C252=0: the old layout (no ULTRA rows). */
static int c252_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C252"); v = !(e && *e == '0'); }   /* default ON (tested 08.11., runner c252_cheats) */
    return v;
}
static uint32_t c180_val(void);
static void c180_vblank(void);
/* the INFM word carries two cheats (exe c88 car-car block / replay bits): 0x20 INFINITE MASS, 0x100 FEATHER; C252: PPM
 * 0x10 PING PONG / 0x30 PING PONG ULTRA, SPD2 bit 0 SUPER / bit 1 ULTRA SPEED */
static uint32_t ch_get(int c) {
    uint32_t w = psx_mod_read_word(c_real[c]);
    switch (c) {
    case C_INFM: return (w & 0x20u) != 0u;
    case C_FTHR: return (w & 0x100u) != 0u;
    case C_PING: return w != 0u && !(w & 0x20u);
    case C_PPU:  return (w & 0x20u) != 0u;
    case C_SPD2: w &= 3u; return (w & 1u) != 0u || (w != 0u && !(w & 2u));   /* #191: SPD2 bits 2-5 = the new cheats */
    case C_SPDU: return (w & 2u) != 0u;
    case C_TANK: return (w & 1u) != 0u;
    case C_ONEH: return (w & 2u) != 0u;
    case C_HIGHG: return (w & C5_HIGHG) != 0u;
    case C_HAND:  return (w & C5_HAND) != 0u;
    case C_CHAOS: return (w & C5_CHAOS) != 0u;
    case C_DENSE: return (w & C5_DENSE) != 0u;
    case C_GIANT: return (w & C6_GIANT) != 0u;      /* #204 C627-C631 */
    case C_BUSES: return (w & C6_BUSES) != 0u;
    case C_GHOST: return (w & C6_GHOST) != 0u;
    case C_HJUMP: return (w & C6_HJUMP) != 0u && !(c662_mega_on() && (w & C6_SHJUMP));   /* #225: both bits = MEGA */
    case C_FREEZE: return (w & C6_FREEZE) != 0u;
    case C_SHJUMP: return (w & C6_SHJUMP) != 0u && !(c662_mega_on() && (w & C6_HJUMP));   /* #207 C639; #225 */
    case C_MEGA: return c662_mega_on() && (w & (C6_HJUMP | C6_SHJUMP)) == (C6_HJUMP | C6_SHJUMP);   /* #225 C662 */
    case C_WIDE: return c685_on() && (w & C6_WIDE) != 0u;            /* #238 C685 */
    case C_GTA:  return c691_on() && (w & C6_GTA) != 0u;             /* #238 C691 */
    case C_NODR: return c861_on() && (w & C861_BIT) != 0u;           /* C861 (#370) */
    case C_FAULT: return c876_on() && (w & C876_BIT) != 0u;          /* C876 (#371) */
    case C_LEAVE: return c886_on() && (w & C886_BIT) != 0u;          /* C886 (#369) */
    default:     return w != 0u;
    }
}
static void ch_put_all(const uint32_t* tv) {
    for (int c = 0; c < C_N; c++)
        if (c != C_INFM && c != C_FTHR && c != C_PING && c != C_PPU && c != C_SPD2 && c != C_SPDU && c != C_TANK && c != C_ONEH
            && c != C_HIGHG && c != C_HAND && c != C_CHAOS && c != C_DENSE
            && c != C_GIANT && c != C_BUSES && c != C_GHOST && c != C_HJUMP && c != C_FREEZE   /* #204 */
            && c != C_SHJUMP && c != C_MEGA && c != C_WIDE && c != C_GTA && c != C_NODR && c != C_FAULT && c != C_LEAVE)   /* #207; #225; #238; C861; C876; C886 */
            psx_mod_write_word(c_real[c], tv[c]);
    if (c286_on() || psx_mod_read_word(0x80093990u))                 /* C286: DMGX (only the menu writes it) */
        psx_mod_write_word(0x80093990u, (tv[C_TANK] ? 1u : 0u) | (tv[C_ONEH] ? 2u : 0u));
    psx_mod_write_word(0x800933C4u, (tv[C_INFM] ? 0x20u : 0u) | (tv[C_FTHR] ? 0x100u : 0u));
    psx_mod_write_word(0x800937F8u, tv[C_PPU] ? 0x30u : tv[C_PING] ? c180_val() : 0u);
    psx_mod_write_word(0x800933CCu, (tv[C_SPDU] ? 2u : tv[C_SPD2] ? 1u : 0u)
                                    | ((tv[C_HIGHG] ? C5_HIGHG : 0u) | (tv[C_HAND] ? C5_HAND : 0u) | (tv[C_CHAOS] ? C5_CHAOS : 0u)
                                       | (tv[C_DENSE] ? C5_DENSE : 0u)) & c5_mask()   /* #191: rows only with their switch */
                                    | ((tv[C_GIANT] ? C6_GIANT : 0u) | (tv[C_BUSES] ? C6_BUSES : 0u) | (tv[C_GHOST] ? C6_GHOST : 0u)
                                       | (tv[C_HJUMP] ? C6_HJUMP : 0u) | (tv[C_FREEZE] ? C6_FREEZE : 0u)
                                       | (tv[C_SHJUMP] ? C6_SHJUMP : 0u)
                                       | (tv[C_MEGA] && c662_mega_on() ? C6_HJUMP | C6_SHJUMP : 0u)) & c6_mask()   /* #204; #207 C639; #225 MEGA */
                                    | (tv[C_WIDE] && c685_on() ? C6_WIDE : 0u)                       /* #238 C685 WIDE VIEW */
                                    | (tv[C_GTA] && c691_on() ? C6_GTA : 0u)                         /* #238 C691 GTA VIEW */
                                    | (tv[C_NODR] && c861_on() ? C861_BIT : 0u)                      /* C861 (#370) NO DROWNING */
                                    | (tv[C_FAULT] && c876_on() ? C876_BIT : 0u)                     /* C876 (#371) RETURN TO FAULTS */
                                    | (tv[C_LEAVE] && c886_on() ? C886_BIT : 0u));                   /* C886 (#369) LEAVE CAR */
}
/* C252 exclusive pairs: the cheat that just went on wins (prev = last vblank's values); returns a mask of cheats changed
 * (C881: 64 bits, C_GTA and later are cheats 32+) */
static uint64_t ch_exclusive(uint32_t* tv, const uint32_t* prev) {
    /* user 08.11. (Q107 + correction): either-or = PING PONG / ULTRA, SUPER / ULTRA SPEED, NIGHTMARE / HELL; NIGHTMARE or HELL
     * with ULTRA SPEED is allowed */
    static const int pr[11][2] = { { C_PING, C_PPU }, { C_SPD2, C_SPDU }, { C_NGHT, C_HELL }, { C_TANK, C_ONEH },   /* C286 */
                                  { C_INFM, C_FTHR }, { C_LOWG, C_HIGHG },     /* #191: C570 (user 20.11.), C571 */
                                  { C_MINIS, C_GIANT },                        /* #204 C627 (user 22.11.) */
                                  { C_HJUMP, C_SHJUMP },                       /* #207 C639 (user 23.11.) */
                                  { C_HJUMP, C_MEGA }, { C_SHJUMP, C_MEGA },   /* #225 C662: one either-or group of 3 (pairwise: only
                                                                                * one of them is on before a toggle, the new one wins) */
                                  { C_WIDE, C_GTA } };                         /* #238 C691: WIDE VIEW | GTA VIEW */
    uint64_t ch = 0;
    if (!c252_on()) return 0;
    for (int i = 0; i < 11; i++) {
        if ((i == 10 && !(c685_on() && c691_on())) || (i == 4 && !c570_on()) || (i == 5 && !c571_on()) || (i == 6 && !c627_on()) || (i == 7 && !(c630_on() && c639_on()))
            || (i >= 8 && !c662_mega_on())) continue;
        int a = pr[i][0], b = pr[i][1];
        if (!tv[a] || !tv[b]) continue;
        int drop = !prev[b] ? a : b;                     /* b just turned on -> a off, else (a new / both old) b off */
        tv[drop] = 0; ch |= 1ull << drop;
    }
    return ch;
}
/* C265 (Infrastructure #64 08.11.; runner c265_menu): Driver 1's attract demo starts after ~12 s without input on the main menu;
 * its start (game-start dispatcher 0x80024CF8.., ra 0x800247B4) sets the demo word 0x80096844 = 1 and zeroes every cheat word
 * (Driver 1's own at 0x80024D10.. and ours through C190DM) so the demo plays clean, and Driver 1 never puts them back: a
 * player who chose cheats and idled on the menu lost them (also in classic Driver 1 for its own cheats). Now the cheat words
 * the player chose are remembered while the frontend runs without a demo (a value is taken only when it reads the same on two
 * vblanks with 0x80096844 = 0, so the reset's own instructions never count) and written back on the vblank the demo ends
 * (0x80096844 1 -> 0). The demo itself still runs without cheats. No cheat chosen = nothing written (C61). Runtime CHI_C265,
 * default on (=0 off). Host-only (M8: a guest backup of the 14 words in the demo-start / demo-end paths). */
static const uint32_t s_c265_w[15] = { 0x8009681Cu, 0x80096820u, 0x8009D8DCu, 0x8009D8E0u, 0x8009D8E4u, 0x8009D8E8u, 0x8009D8ECu,
                                       0x800933C4u, 0x800933C8u, 0x800933CCu, 0x8009342Cu, 0x800937D4u, 0x800937D8u, 0x800937F8u,
                                       0x80093990u };                                     /* + C286 DMGX (TANK / ONE HIT) */
static uint32_t s_c265_saved[15];
static int s_c265_have, s_c265_cheats_up;
/* the Cheats screen was left: its true values are the chosen cheats (a demo may start before two stable reads) */
static void c265_from_words(void) {
    for (int i = 0; i < 15; i++) s_c265_saved[i] = psx_mod_read_word(s_c265_w[i]);
    s_c265_have = 1;
}
static void c265_vblank(void) {
    static const uint32_t cw[15] = { 0x8009681Cu, 0x80096820u, 0x8009D8DCu, 0x8009D8E0u, 0x8009D8E4u, 0x8009D8E8u, 0x8009D8ECu,
                                     0x800933C4u, 0x800933C8u, 0x800933CCu, 0x8009342Cu, 0x800937D4u, 0x800937D8u, 0x800937F8u,
                                     0x80093990u };                                       /* + C286 DMGX */
    static int en = -1, last_demo = 0;
    static uint32_t prev[15];
    uint32_t* saved = s_c265_saved;
    if (en < 0) { const char* e = getenv("CHI_C265"); en = !(e && *e == '0'); }
    if (!en || psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;   /* exe + mod plan in RAM */
    int demo = psx_mod_read_word(0x80096844u) == 1u;
    uint32_t now[15];
    for (int i = 0; i < 15; i++) now[i] = psx_mod_read_word(cw[i]);
    if (!demo && last_demo && s_c265_have) {                  /* the demo just ended: the chosen cheats back */
        int any = 0;
        for (int i = 0; i < 15; i++) any |= saved[i] != 0u;
        if (any) {
            for (int i = 0; i < 15; i++) if (now[i] != saved[i]) psx_mod_write_word(cw[i], saved[i]);
            fprintf(stdout, "driver.chicago: C265 cheats restored after the attract demo\n");
            for (int i = 0; i < 15; i++) now[i] = saved[i];
        }
    } else if (!demo && psx_mod_read_word(MENU_MARK) == 0x0172001Au && !s_c265_cheats_up) {
        /* frontend, no demo, not the Cheats screen (its rows use Driver 1's words as proxies): remember stable values */
        if (!memcmp(now, prev, sizeof now)) { memcpy(saved, now, sizeof s_c265_saved); s_c265_have = 1; }
    }
    memcpy(prev, now, sizeof prev);
    last_demo = demo;
}
#include "chicago/c695/c695_keep.c"    /* C695 (#245): cheats kept into every mission start, off in attract demos, selection back after (CHI_C695, default off) */
static uint32_t ch_row_word(uint32_t k) { return k == 1u ? 0x8009681Cu : k == 2u ? 0x80096820u : 0x8009D8DCu + 4u * (k - 3u); }
static const uint32_t ch_draw_old[12] = { 0x1200000Fu, 0x02202821u, 0x00003021u, 0x00C03821u, 0x0C039BC5u, 0xAFA00010u,
                                          0x8E820000u, 0x00000000u, 0x14560004u, 0x3C04001Cu, 0x08071DA5u, 0x26A4079Cu };
/* lw v0,4(s2) / move a1,s1 / beqz s0,769C / move a2,zero / bltz v0,769C / move a3,zero / jal 0x800E6F14 /
 * sw zero,0x10(sp) / lw v0,0(s4) / nop / beq v0,s6,7694 (On) / addiu a0,s5,0x79C   (768C / 7690 = Off, unchanged) */
static const uint32_t ch_draw_new[12] = { 0x8E420004u, 0x02202821u, 0x1200000Du, 0x00003021u, 0x0440000Bu, 0x00003821u,
                                          0x0C039BC5u, 0xAFA00010u, 0x8E820000u, 0x00000000u, 0x10560003u, 0x26A4079Cu };
/* C252: lw v0,4(s2) / move a1,s1 / bltz v0,769C / move a2,zero / move a3,zero / jal 0x800E6F14 / sw zero,0x10(sp) /
 * lw v0,4(s2) / nop / beq v0,s6,7694 (On) / addiu a0,s5,0x79C / nop: On / Off = the unlock entry +4 (1 / 0), < 0 = none,
 * any row (row 0 too; CREDITS gets -1) */
static const uint32_t ch_draw_252[12] = { 0x8E420004u, 0x02202821u, 0x0440000Du, 0x00003021u, 0x00003821u, 0x0C039BC5u,
                                          0xAFA00010u, 0x8E420004u, 0x00000000u, 0x10560004u, 0x26A4079Cu, 0x00000000u };
static int ch_toggled_by_plugin(uint32_t k) { return k == 0u || k == 6u; }   /* rows whose jump is the no-op */
/* C876 (#371, probe 80 sheet: 'RETURN TO FAULTS' ran into its OFF): Driver 1's value column stays at x 380 (0x17C); only the
 * row that shows RETURN TO FAULTS draws its On / Off 32 further right (same font, same row). With CHI_C876 the C252 block
 * 0x801C765C..88 becomes: lw t1,4(s2) / xori v1,s0,ROW / bltz t1,769C / move a1,s1 / bnez v1,+2 / move a2,zero /
 * addiu a0,a0,32 / move a3,zero / jal 0x800E6F14 / sw zero,0x10(sp) / beq t1,s6,7694 (On) / addiu a0,s5,0x79C: the value
 * stays in t1 across the position call (0x800E6F14 touches only t0 / v0 / v1), which frees the words. ROW = the plugin's row
 * (0xFFFF = none). Row 1's own path: its x word 0x801C75F0 0x17C -> 0x19C; row 2's branch 0x801C7624 goes to the shared block
 * (its On / Off then from the unlock entry +4 like every C252 row). Off / leaving the screen: Driver 1's words. Guest code only
 * (PS1-native; M8: the row number from guest code). */
static const uint32_t ch_draw_876[12] = { 0x8E490004u, 0x3A03FFFFu, 0x0520000Du, 0x02202821u, 0x14600002u, 0x00003021u,
                                          0x24840020u, 0x00003821u, 0x0C039BC5u, 0xAFA00010u, 0x11360003u, 0x26A4079Cu };
static void c876_menu_x(int row) {
    if (psx_mod_read_word(0x801C765Cu) != ch_draw_876[0]) return;      /* not our block (C876 off / another overlay) */
    uint32_t x = 0x3A030000u | (row == 0 || row >= 2 ? (uint32_t)row & 0xFFFFu : 0xFFFFu);
    if ((psx_mod_read_word(0x801C7660u) & 0xFFFF0000u) == 0x3A030000u && psx_mod_read_word(0x801C7660u) != x)
        psx_mod_write_code_word(0x801C7660u, x);
    uint32_t w1 = psx_mod_read_word(0x801C75F0u), n1 = row == 1 ? 0x2404019Cu : 0x2404017Cu;
    if ((w1 == 0x2404017Cu || w1 == 0x2404019Cu) && w1 != n1) psx_mod_write_code_word(0x801C75F0u, n1);
    uint32_t w2 = psx_mod_read_word(0x801C7624u), n2 = row == 2 ? 0x1000000Du : 0x1602000Du;
    if ((w2 == 0x1602000Du || w2 == 0x1000000Du) && w2 != n2) psx_mod_write_code_word(0x801C7624u, n2);
}
/* C886 (#369, Strategy review of p662_6: 'PAGE 1   OFF'): with LEAVE CAR a short last page (probe-80 switches: page 6 = LEAVE CAR +
 * PAGE 1) puts the page selector on row 2, and Driver 1's row-2 path always draws its own On / Off. While row 2 is the PAGE row its
 * branch 0x801C7624 (bne -> the shared block 0x801C765C) becomes 'b' to the shared C252 / C876 block, which draws no value for a row
 * whose unlock entry +4 is negative (the PAGE rows' -1) - the same word C876 uses for its row 2. On every other page / when the screen
 * is left: Driver 1's word back, unless C876's block is active (c876_menu_x owns the word then; called first). Only with CHI_C886.
 * Guest code word only (PS1-native). */
static void c886_menu_row2(int page_row2) {
    if (!c886_on()) return;
    uint32_t w2 = psx_mod_read_word(0x801C7624u), n2 = w2;
    if (w2 != 0x1602000Du && w2 != 0x1000000Du) return;              /* not Driver 1's / our word: hands off */
    if (page_row2) n2 = 0x1000000Du;
    else if (psx_mod_read_word(0x801C765Cu) != ch_draw_876[0]) n2 = 0x1602000Du;   /* C876 block not active: Driver 1's word */
    if (n2 != w2) psx_mod_write_code_word(0x801C7624u, n2);
}
/* #191 (C569-C573): the cheat pages after page 1 as one list in the old order, the new rows next to their kin (FEATHER under
 * INFINITE MASS (C570), HIGH GRAVITY under LOW GRAVITY (C571), HANDLING after ULTRA SPEED, CHAOS after PING PONG ULTRA, DENSE
 * TRAFFIC last), cut into pages of at most 7 cheats + the page row; an either-or pair never splits over two pages. All on:
 * page 2 LOW GRAVITY, HIGH GRAVITY, INFINITE MASS, FEATHER, SUPER SPEED, ULTRA SPEED, HANDLING; page 3 NIGHTMARE, HELL, LOW
 * POLY, NOCLIP, PING PONG, PING PONG ULTRA, CHAOS; page 4 TANK, ONE HIT, DENSE TRAFFIC. lay (8 rows) gets page 'want' (1..);
 * returns the number of cheat pages. */
static int c5_pages(int* lay, int want, int nm, int c286) {
    int g[32][2], ng = 0;                                 /* groups of 1 or 2 cheats (-1 = none) */
#define C5G(a, b) do { g[ng][0] = (a); g[ng][1] = (b); ng++; } while (0)
    if (c571_on()) C5G(C_LOWG, C_HIGHG); else C5G(C_LOWG, -1);
    if (c630_on() && c639_on()) C5G(C_HJUMP, C_SHJUMP);  /* #207 C639 SUPER HORN JUMP: either-or with HORN JUMP */
    else if (c630_on()) C5G(C_HJUMP, -1);                /* #204 C630 HORN JUMP: next to the gravity pair */
    else if (c639_on()) C5G(C_SHJUMP, -1);
    if (c570_on()) C5G(C_INFM, C_FTHR); else C5G(C_INFM, -1);
    C5G(C_SPD2, C_SPDU);
    if (!c570_on()) C5G(C_FTHR, -1);
    if (c572_on()) C5G(C_HAND, -1);
    if (nm) C5G(C_NGHT, C_HELL);
    C5G(C_LOWP, -1);
    if (c627_on()) C5G(C_GIANT, -1);                     /* #204 C627 GIANT: after LOW POLY (its MINIS partner is on page 1) */
    C5G(C_NOCL, -1);
    if (c629_on()) C5G(C_GHOST, -1);                     /* #204 C629 GHOST: after NOCLIP (cars instead of the world) */
    C5G(C_PING, C_PPU);
    if (c569_on()) C5G(C_CHAOS, -1);
    if (c286) C5G(C_TANK, C_ONEH);
    if (c573_on()) C5G(C_DENSE, -1);
    if (c628_on()) C5G(C_BUSES, -1);                     /* #204 C628 ALL BUSES (#205's cheat): after DENSE TRAFFIC */
    if (c631_on()) C5G(C_FREEZE, -1);                    /* #204 C631 FREEZE TIMER: last */
    if (c642_on()) C5G(C_MIRR, -1);                      /* #215 C642 MIRROR (old layouts: after the rest; C641 puts it by ANTIPODEAN) */
#undef C5G
    int pg = 1, cnt = 0, list[8], n = 0;
    for (int i = 0; i < ng; i++) {
        int sz = g[i][1] >= 0 ? 2 : 1;
        if (cnt + sz > 7) { pg++; cnt = 0; }
        if (pg == want) { list[n++] = g[i][0]; if (sz == 2) list[n++] = g[i][1]; }
        cnt += sz;
    }
    if (lay) {
        list[n++] = C_PAGE;
        int k0 = n > 7 ? 0 : 1;                           /* 8 rows: row 0 too */
        for (int i = 0; i < n && k0 + i < 8; i++) lay[k0 + i] = list[i];
    }
    return pg;
}
/* C641 (#207, user probe-58 feedback 23.11., CHI_C641 + C252): page 1 = CREDITS only, every cheat on pages 2-5 grouped by kind
 * (no PAGE rows: LEFT / RIGHT on the d-pad turn the pages, wrapping: page 2 LEFT -> 1, RIGHT -> 3; page 1 LEFT -> 5). Either-or
 * pairs stay together on one page (and real exclusions in the words, ch_exclusive). A row exists only with its switch, as before:
 *   page 2 (damage / difficulty): INVINCIBILITY, IMMUNITY, TANK, ONE HIT, NIGHTMARE, HELL, FREEZE TIMER
 *   page 3 (the car):             MINIS, GIANT, STILTS, REAR WHEEL, LOW POLY, INFINITE MASS, FEATHER, GHOST
 *   page 4 (physics):             LOW GRAVITY, HIGH GRAVITY, HORN JUMP, SUPER HORN JUMP, SUPER SPEED, ULTRA SPEED, HANDLING, NOCLIP
 *   page 5 (the world):           ANTIPODEAN, PING PONG, PING PONG ULTRA, CHAOS, DENSE TRAFFIC, ALL BUSES
 * Every row keeps its own word / bit (Driver 1's page-1 cheats too: their labels from Driver 1's own name table). 8 rows: rows
 * 0-7, fewer: rows 1.. (row 0 hidden). lay (8 rows) gets page 'want' (0 = page 1); returns the number of pages (5). */
static int c641_pages(int* lay, int want, int nm, int c286) {
    int list[5][8], n[5] = { 0, 0, 0, 0, 0 };
    /* C881: a page shows 8 rows; a 9th cheat goes to the first of pages 2-5 with a free row (all on: RETURN TO FAULTS on page
     * 2 after FREEZE TIMER) */
#define C641A(p, c) do { int q_ = (p); if (n[q_] >= 8) for (q_ = 1; q_ < 5 && n[q_] >= 8; q_++) { } \
                         if (q_ < 5) list[q_][n[q_]++] = (c); } while (0)
    C641A(0, C_ORIG);
    C641A(1, C_INV); C641A(1, C_IMM);
    if (c286) { C641A(1, C_TANK); C641A(1, C_ONEH); }
    if (nm) { C641A(1, C_NGHT); C641A(1, C_HELL); }
    if (c631_on()) C641A(1, C_FREEZE);
    C641A(2, C_MINIS); if (c627_on()) C641A(2, C_GIANT);
    C641A(2, C_STILTS); C641A(2, C_REAR); C641A(2, C_LOWP); C641A(2, C_INFM); C641A(2, C_FTHR);
    if (c629_on()) C641A(2, C_GHOST);
    C641A(3, C_LOWG); if (c571_on()) C641A(3, C_HIGHG);
    if (c630_on()) C641A(3, C_HJUMP);
    if (c639_on()) C641A(3, C_SHJUMP);
    C641A(3, C_SPD2); C641A(3, C_SPDU);
    if (c572_on()) C641A(3, C_HAND);
    C641A(3, C_NOCL);
    C641A(4, C_ANTI);
    if (c642_on()) C641A(4, C_MIRR);                    /* #215 C642 MIRROR: next to ANTIPODEAN (no either-or) */
    C641A(4, C_PING); C641A(4, C_PPU);
    if (c569_on()) C641A(4, C_CHAOS);
    if (c573_on()) C641A(4, C_DENSE);
    if (c628_on()) C641A(4, C_BUSES);
    if (c861_on()) C641A(4, C_NODR);                    /* C861 (#370) NO DROWNING (C641 layout: the world page) */
    if (c876_on()) C641A(4, C_FAULT);                   /* C876 (#371) RETURN TO FAULTS (C641 layout: the world page) */
    if (c886_on()) C641A(4, C_LEAVE);                   /* C886 (#369) LEAVE CAR (C641 layout: last, next free row) */
#undef C641A
    if (lay && want >= 0 && want < 5) {
        int k0 = n[want] >= 8 || want == 0 ? 0 : 1;      /* page 1: CREDITS on row 0, as Driver 1 */
        for (int i = 0; i < n[want] && k0 + i < 8; i++) lay[k0 + i] = list[want][i];
    }
    return 5;
}
/* C662 (#225, user probe-60 feedback 25.11., CHI_C662 + C252; supersedes C641's layout when on): page 1 = CREDITS (row 0, Driver
 * 1's own) with cheats directly under it; every page ends with the 'PAGE n' selector row (cross = the next page, its label names
 * it, the last page's says PAGE 1: the #191 rows, restored); LEFT / RIGHT on the d-pad still turn the pages (wrapping). Driver 1's
 * screen has 8 rows (its name / jump / unlock tables), so a page holds 7 cheats + the selector, page 1 6 + CREDITS + the selector.
 * Groups (units) in kind order, packed greedily (a unit never splits over two pages; either-or groups and 'next to' pairs are one
 * unit): damage / difficulty (INVINCIBILITY, IMMUNITY, TANK | ONE HIT, NIGHTMARE | HELL), the car (MINIS | GIANT, STILTS, REAR
 * WHEEL, LOW POLY, INFINITE MASS | FEATHER), physics (LOW | HIGH GRAVITY, HORN | SUPER | MEGA HORN JUMP, SUPER | ULTRA SPEED,
 * HANDLING, NOCLIP + GHOST), the world (ANTIPODEAN + MIRROR, PING PONG | ULTRA), traffic / missions (CHAOS, DENSE TRAFFIC, ALL
 * BUSES, FREEZE TIMER). Probe-60 switches + MEGA (30 cheats): page 1 CREDITS INV IMM TANK ONEH NGHT HELL / page 2 MINIS GIANT
 * STILTS REAR LOWP INFM FTHR / page 3 LOWG HIGHG HJ SHJ MEGA SPD SPDU / page 4 HAND NOCL GHOST ANTI MIRR PING PPU / page 5 CHAOS
 * BUSES FREEZE. Every row keeps its own word / bit and label (as C641). Returns the number of pages; lay (8 rows) gets page
 * 'want' (0 = page 1): 8 rows from row 0, fewer from row 1 (page 1: CREDITS on row 0). */
static int c662_pages(int* lay, int want, int nm, int c286) {
    int u[30][3], un = 0;                                 /* units of 1..3 cheats (-1 = none); C861: 24 -> 26; C876: 28; C886: 30 */
#define C662U(a, b, c) do { u[un][0] = (a); u[un][1] = (b); u[un][2] = (c); un++; } while (0)
    C662U(C_INV, -1, -1); C662U(C_IMM, -1, -1);
    if (c286) C662U(C_TANK, C_ONEH, -1);
    if (nm) C662U(C_NGHT, C_HELL, -1);
    C662U(C_MINIS, c627_on() ? C_GIANT : -1, -1);
    C662U(C_STILTS, -1, -1); C662U(C_REAR, -1, -1); C662U(C_LOWP, -1, -1);
    if (c570_on()) C662U(C_INFM, C_FTHR, -1); else { C662U(C_INFM, -1, -1); C662U(C_FTHR, -1, -1); }
    C662U(C_LOWG, c571_on() ? C_HIGHG : -1, -1);
    {   int j[3] = { -1, -1, -1 }, nj = 0;
        if (c630_on()) j[nj++] = C_HJUMP;
        if (c639_on()) j[nj++] = C_SHJUMP;
        if (c662_mega_on()) j[nj++] = C_MEGA;
        if (nj) C662U(j[0], j[1], j[2]); }
    C662U(C_SPD2, C_SPDU, -1);
    if (c572_on()) C662U(C_HAND, -1, -1);
    C662U(C_NOCL, c629_on() ? C_GHOST : -1, -1);          /* GHOST right next to NOCLIP (user 25.11.) */
    if (c861_on()) C662U(C_NODR, -1, -1);                 /* C861 (#370) NO DROWNING: right after NOCLIP / GHOST (probe-77b switches:
                                                           * page 4 HAND NOCL GHOST NODR ANTI MIRR, PING PONG | ULTRA open page 5) */
    if (c876_on()) C662U(C_FAULT, -1, -1);                /* C876 (#371) RETURN TO FAULTS: right after NO DROWNING (world group) */
    C662U(C_ANTI,c642_on() ? C_MIRR : -1, -1);           /* MIRROR next to ANTIPODEAN (#215) */
    C662U(C_PING, C_PPU, -1);
    if (c685_on() || c691_on())                           /* #238 C691 GTA VIEW: one either-or unit with WIDE VIEW */
        C662U(c685_on() ? C_WIDE : C_GTA, c685_on() && c691_on() ? C_GTA : -1, -1);   /* #238 C685 WIDE VIEW: after the world / view group (page 4 is
                                                           * full: page 5 row 1, no other row moves) */
    if (c569_on()) C662U(C_CHAOS, -1, -1);
    if (c573_on()) C662U(C_DENSE, -1, -1);
    if (c628_on()) C662U(C_BUSES, -1, -1);
    if (c631_on()) C662U(C_FREEZE, -1, -1);
    if (c886_on()) C662U(C_LEAVE, -1, -1);                /* C886 (#369) LEAVE CAR: last = the next free row (no other row moves) */
#undef C662U
    int pg = 0, cnt = 0, list[8], n = 0;
    for (int i = 0; i < un; i++) {
        int sz = 1 + (u[i][1] >= 0) + (u[i][2] >= 0), cap = pg == 0 ? 6 : 7;
        if (cnt + sz > cap) { pg++; cnt = 0; }
        if (pg == want) for (int q = 0; q < 3; q++) if (u[i][q] >= 0) list[n++] = u[i][q];
        cnt += sz;
    }
    if (lay && want >= 0 && want <= pg) {
        int k = 0, k0;
        if (want == 0) lay[k++] = C_ORIG;
        k0 = want == 0 || n >= 7 ? k : 1;
        for (int i = 0; i < n && k0 + i < 7; i++) lay[k0 + i] = list[i];
        lay[k0 + n < 7 ? k0 + n : 7] = C_PAGE;
    }
    return pg + 1;
}
static void cheats_vblank(void) {
    static int on = -1, page, inited, rows[8];
    static uint32_t blk, saved_names[8], saved_jump[8], saved_step[8], saved_count, pad_prev, tv[C_N], prev[C_N];
    static uint32_t str_lg, str_im, str_nm, str_ss, str_p1, str_p2, str_ft, str_hl, str_lp, str_nc, str_p3, str_pp, str_us, str_pu,
                    str_tk, str_oh;
    static uint32_t blk5, str_hg, str_hd, str_ch, str_dt, str_p4;   /* #191: HIGH GRAVITY, HANDLING, CHAOS, DENSE TRAFFIC, PAGE 4 */
    static uint32_t blk6, str_gi, str_bu, str_gh, str_hj, str_fr, str_p5;   /* #204: GIANT, ALL BUSES, GHOST, HORN JUMP, FREEZE TIMER, PAGE 5 */
    static uint32_t str_sh;                                             /* #207: SUPER HORN JUMP (own 16-byte guest block) */
    static uint32_t str_mi;                                             /* #215 C642: MIRROR (own 8-byte guest block) */
    static uint32_t blk662, str_mg, str_pg[8];                          /* #225 C662: MEGA HORN JUMP + PAGE 1..8 (80-byte block) */
    static uint32_t str_wv, str_gt;                                     /* #238 C685: WIDE VIEW (own 12-byte guest block); C691 GTA VIEW */
    static uint32_t str_nd;                                             /* C861 (#370): NO DROWNING (own 12-byte guest block) */
    static uint32_t str_rf;                                             /* C876 (#371): RETURN TO FAULTS (own 20-byte guest block) */
    static uint32_t str_lc;                                             /* C886 (#369): LEAVE CAR (own 12-byte guest block) */
    static int sel_turn;                                               /* #225 C662: the last page turn came from the selector row */
    if (on < 0) { const char* e = getenv("CHI_C88_MENU"); on = !(e && *e == '0'); }
    if (!on) return;
    const int c252 = c252_on();
    const int c5 = c252 && (c5_menu() || c6_menu());     /* #191: the C569-C573 layout (pages 2-4, pairs kept on one page); #204: + C627-C631 */
    const int c641 = c252 && c641_on();                  /* #207 C641: page 1 = CREDITS, cheats on pages 2-5, LEFT / RIGHT */
    const int c662 = c252 && c662_on();                  /* #225 C662: page 1 = CREDITS + cheats, full pages, PAGE n selector + LEFT / RIGHT */
    const int npages = c662 ? c662_pages(NULL, 0, nightmare_enabled(), c286_on())
                       : c641 ? c641_pages(NULL, 0, nightmare_enabled(), c286_on())
                       : c5 ? 1 + c5_pages(NULL, 0, nightmare_enabled(), c286_on()) : 3;
    /* C105 (user: 'Antipodean switches itself on'): screen id 6 (0x801CDE5C) is any row-list screen, also Take a Ride's
     * city list, where the plugin then re-laid the Cheats rows and moved values between proxy words (Hell -> LOW
     * GRAVITY's word, shown as ANTIPODEAN On). The Cheats screen is the one whose current menu definition pointer
     * 0x801CDC8C is 0x001C0020 (runner screen_sig: city list 0x1C0038, others 0x1C000C / 0x1C0028). */
    int screen = psx_mod_read_word(MENU_MARK) == 0x0172001Au && psx_mod_read_word(CH_SCREEN) == 6u
                 && psx_mod_read_word(0x801CDC8Cu) == 0x001C0020u;
    if (!inited && !screen) return;
    static int lg = -1;
    if (lg < 0) { const char* e = getenv("CHI_C252_LOG"); lg = e && *e == '1'; }
    if (inited) {                                        /* sync: row proxies -> true values */
        for (uint32_t k = 1; k < 8u; k++)
            if (rows[k] >= 0 && rows[k] < C_N && !(c252 && ch_toggled_by_plugin(k))) {
                uint32_t v = psx_mod_read_word(ch_row_word(k)) ? 1u : 0u;
                if (lg && v != tv[rows[k]])
                    fprintf(stdout, "driver.chicago: C252 row %u cheat %d %u -> %u (screen %d, vb %u)\n", (unsigned)k, rows[k],
                            (unsigned)tv[rows[k]], (unsigned)v, screen, (unsigned)psx_mod_read_word(0x80095250u));
                tv[rows[k]] = v;
            }
    }
    if (lg && inited != screen)
        fprintf(stdout, "driver.chicago: C252 screen %d (vb %u) mark %08X id %u def %08X\n", screen, (unsigned)psx_mod_read_word(0x80095250u),
                (unsigned)psx_mod_read_word(MENU_MARK), (unsigned)psx_mod_read_word(CH_SCREEN), (unsigned)psx_mod_read_word(0x801CDC8Cu));
    if (!screen) {                                       /* left the screen: Driver 1's tables + the true values back */
        for (uint32_t k = 0; k < 8u; k++) {
            psx_mod_write_word(CH_NAMES + 4u * k, saved_names[k]); psx_mod_write_word(CH_JUMP + 4u * k, saved_jump[k]);
            psx_mod_write_word(CH_UNLOCK + 0x38u * k + 4u, saved_step[k]);
            if (psx_mod_read_word(CH_UNLOCK + 0x38u * k) == CH_HIDDEN) psx_mod_write_word(CH_UNLOCK + 0x38u * k, 0xFFFFFFFEu);
        }
        psx_mod_write_word(CH_ROWS, saved_count);
        uint64_t dropped = ch_exclusive(tv, prev);
        ch_put_all(tv);
        c265_from_words(); s_c265_cheats_up = 0;
        c695_commit();                                   /* #245 C695: the selection (CHI_C695) */
        if (lg) {   /* test aid (runner c252_cheats reads it): every cheat word right after the true values are written */
            static const uint32_t cw[15] = { 0x8009681Cu, 0x80096820u, 0x8009D8DCu, 0x8009D8E0u, 0x8009D8E4u, 0x8009D8E8u, 0x8009D8ECu,
                                             0x800933C4u, 0x800933C8u, 0x800933CCu, 0x8009342Cu, 0x800937D4u, 0x800937D8u, 0x800937F8u,
                                             0x80093990u };                         /* + C286 DMGX (15th word) */
            char b[220]; int n = 0;
            for (int i = 0; i < 15; i++) n += snprintf(b + n, sizeof b - (size_t)n, " %X", (unsigned)psx_mod_read_word(cw[i]));
            if (c642_on()) n += snprintf(b + n, sizeof b - (size_t)n, " %X", (unsigned)psx_mod_read_word(C642_MIRR));   /* #215: 16th = MIRROR */
            fprintf(stdout, "driver.chicago: C252 left: dropped %llX words%s\n", (unsigned long long)dropped, b);
        }
        c876_menu_x(-1);                                 /* C876: Driver 1's value x words back */
        c886_menu_row2(0);                               /* C886: Driver 1's row-2 branch back */
        inited = 0; page = 0;
        return;
    }
    if (!blk) {                                          /* labels (the menu font has letters / digits only) */
        static const char* s[16] = { "LOW GRAVITY", "INFINITE MASS", "NIGHTMARE", "SUPER SPEED", "PAGE 1", "PAGE 2", "FEATHER", "HELL",
                                     "LOW POLY", "NOCLIP", "PAGE 3", "PING PONG", "ULTRA SPEED", "PING PONG ULTRA", "TANK", "ONE HIT" };
        uint32_t* dst[16] = { &str_lg, &str_im, &str_nm, &str_ss, &str_p1, &str_p2, &str_ft, &str_hl, &str_lp, &str_nc, &str_p3, &str_pp,
                              &str_us, &str_pu, &str_tk, &str_oh };   /* C286: + TANK, ONE HIT (176 of the 192 bytes) */
        blk = psx_mod_alloc_guest_memory(192u, 16u);
        if (!blk) return;
        uint32_t a = blk;
        for (int i = 0; i < 16; i++) {
            size_t n = strlen(s[i]) + 1; *dst[i] = a;
            for (size_t k = 0; k < n; k += 4) {
                uint32_t w = 0;
                for (size_t b = 0; b < 4 && k + b < n; b++) w |= (uint32_t)(uint8_t)s[i][k + b] << (8 * b);
                psx_mod_write_word(a + (uint32_t)k, w);
            }
            a += (uint32_t)((n + 3) & ~(size_t)3);
        }
    }
    if (c5 && !blk5) {                                   /* #191: the new labels (60 of 64 bytes) */
        static const char* s[5] = { "HIGH GRAVITY", "HANDLING", "CHAOS", "DENSE TRAFFIC", "PAGE 4" };
        uint32_t* dst[5] = { &str_hg, &str_hd, &str_ch, &str_dt, &str_p4 };
        blk5 = psx_mod_alloc_guest_memory(64u, 16u);
        if (!blk5) return;
        uint32_t a = blk5;
        for (int i = 0; i < 5; i++) {
            size_t n = strlen(s[i]) + 1; *dst[i] = a;
            for (size_t k = 0; k < n; k += 4) {
                uint32_t w = 0;
                for (size_t b = 0; b < 4 && k + b < n; b++) w |= (uint32_t)(uint8_t)s[i][k + b] << (8 * b);
                psx_mod_write_word(a + (uint32_t)k, w);
            }
            a += (uint32_t)((n + 3) & ~(size_t)3);
        }
    }
    if (c5 && c6_menu() && !blk6) {                      /* #204: the round-3 labels (64 of 64 bytes) */
        static const char* s[6] = { "GIANT", "ALL BUSES", "GHOST", "HORN JUMP", "FREEZE TIMER", "PAGE 5" };
        uint32_t* dst[6] = { &str_gi, &str_bu, &str_gh, &str_hj, &str_fr, &str_p5 };
        blk6 = psx_mod_alloc_guest_memory(64u, 16u);
        if (!blk6) return;
        uint32_t a = blk6;
        for (int i = 0; i < 6; i++) {
            size_t n = strlen(s[i]) + 1; *dst[i] = a;
            for (size_t k = 0; k < n; k += 4) {
                uint32_t w = 0;
                for (size_t b = 0; b < 4 && k + b < n; b++) w |= (uint32_t)(uint8_t)s[i][k + b] << (8 * b);
                psx_mod_write_word(a + (uint32_t)k, w);
            }
            a += (uint32_t)((n + 3) & ~(size_t)3);
        }
    }
    if (c639_on() && !str_sh) {                          /* #207 C639: 'SUPER HORN JUMP' (16 bytes, Driver 1 menu font) */
        static const char t[16] = "SUPER HORN JUMP";
        uint32_t a = psx_mod_alloc_guest_memory(16u, 16u);
        if (!a) return;
        for (uint32_t k = 0; k < 16u; k += 4u)
            psx_mod_write_word(a + k, (uint32_t)(uint8_t)t[k] | (uint32_t)(uint8_t)t[k + 1] << 8 | (uint32_t)(uint8_t)t[k + 2] << 16
                                          | (uint32_t)(uint8_t)t[k + 3] << 24);
        str_sh = a;
    }
    if (c662 && !blk662) {                               /* #225 C662: 'MEGA HORN JUMP' (16 bytes) + 'PAGE 1'..'PAGE 8' (8 each) */
        blk662 = psx_mod_alloc_guest_memory(80u, 16u);
        if (!blk662) return;
        char b[80]; memset(b, 0, sizeof b);
        memcpy(b, "MEGA HORN JUMP", 14);
        for (int i = 0; i < 8; i++) { memcpy(b + 16 + 8 * i, "PAGE ", 5); b[16 + 8 * i + 5] = (char)('1' + i); str_pg[i] = blk662 + 16u + 8u * (uint32_t)i; }
        for (uint32_t k = 0; k < 80u; k += 4u)
            psx_mod_write_word(blk662 + k, (uint32_t)(uint8_t)b[k] | (uint32_t)(uint8_t)b[k + 1] << 8 | (uint32_t)(uint8_t)b[k + 2] << 16
                                               | (uint32_t)(uint8_t)b[k + 3] << 24);
        str_mg = blk662;
    }
    if (c642_on() && !str_mi) {                          /* #215 C642: 'MIRROR' (8 bytes, Driver 1 menu font) */
        uint32_t a = psx_mod_alloc_guest_memory(8u, 16u);
        if (!a) return;
        psx_mod_write_word(a, 0x5252494Du); psx_mod_write_word(a + 4u, 0x0000524Fu);   /* 'MIRR' 'OR  ' */
        str_mi = a;
    }
    if (c685_on() && !str_wv) {                          /* #238 C685: 'WIDE VIEW' (12 bytes, Driver 1 menu font) */
        uint32_t a = psx_mod_alloc_guest_memory(12u, 16u);
        if (!a) return;
        psx_mod_write_word(a, 0x45444957u); psx_mod_write_word(a + 4u, 0x45495620u); psx_mod_write_word(a + 8u, 0x00000057u);   /* 'WIDE' ' VIE' 'W' */
        str_wv = a;
    }
    if (c691_on() && !str_gt) {                          /* #238 C691: 'GTA VIEW' (12 bytes) */
        uint32_t a = psx_mod_alloc_guest_memory(12u, 16u);
        if (!a) return;
        psx_mod_write_word(a, 0x20415447u); psx_mod_write_word(a + 4u, 0x57454956u); psx_mod_write_word(a + 8u, 0u);   /* 'GTA ' 'VIEW' */
        str_gt = a;
    }
    if (c861_on() && !str_nd) {                          /* C861 (#370): 'NO DROWNING' (12 bytes, Driver 1 menu font) */
        uint32_t a = psx_mod_alloc_guest_memory(12u, 16u);
        if (!a) return;
        psx_mod_write_word(a, 0x44204F4Eu); psx_mod_write_word(a + 4u, 0x4E574F52u); psx_mod_write_word(a + 8u, 0x00474E49u);   /* 'NO D' 'ROWN' 'ING' */
        str_nd = a;
    }
    if (c876_on() && !str_rf) {                          /* C876 (#371): 'RETURN TO FAULTS' (20 bytes, Driver 1 menu font) */
        uint32_t a = psx_mod_alloc_guest_memory(20u, 16u);
        if (!a) return;
        psx_mod_write_word(a, 0x55544552u); psx_mod_write_word(a + 4u, 0x54204E52u); psx_mod_write_word(a + 8u, 0x4146204Fu);   /* 'RETU' 'RN T' 'O FA' */
        psx_mod_write_word(a + 12u, 0x53544C55u); psx_mod_write_word(a + 16u, 0u);                                             /* 'ULTS' */
        str_rf = a;
    }
    if (c886_on() && !str_lc) {                          /* C886 (#369): 'LEAVE CAR' (12 bytes, Driver 1 menu font) */
        uint32_t a = psx_mod_alloc_guest_memory(12u, 16u);
        if (!a) return;
        psx_mod_write_word(a, 0x5641454Cu); psx_mod_write_word(a + 4u, 0x41432045u); psx_mod_write_word(a + 8u, 0x00000052u);   /* 'LEAV' 'E CA' 'R' */
        str_lc = a;
    }
    uint32_t pad = psx_mod_read_word(PAD_PRESS) & 0xFFFFu, press = pad & ~pad_prev;
    pad_prev = pad;
    int want = page;
    if (!inited) {
        int ok = 1;                                      /* the draw patch (overlay code, checked word by word) */
        const uint32_t* draw = c252 ? (c876_on() ? ch_draw_876 : ch_draw_252) : ch_draw_new;   /* C876: per-row value x */
        for (int i = 0; i < 12; i++) {
            uint32_t w = psx_mod_read_word(0x801C765Cu + 4u * (uint32_t)i);
            if (w != ch_draw_old[i] && w != ch_draw_new[i] && w != ch_draw_252[i] && w != ch_draw_876[i]
                && !(i == 1 && (w & 0xFFFF0000u) == 0x3A030000u)) ok = 0;
        }
        if (!ok) { on = 0; return; }                     /* unexpected overlay: leave Driver 1's screen alone */
        for (int i = 0; i < 12; i++) psx_mod_write_code_word(0x801C765Cu + 4u * (uint32_t)i, draw[i]);
        {   /* #225 C662 (Strategy 25.11.: the 8th row, the PAGE selector, was cut at the screen bottom): Driver 1's cheat list
             * (FRONTEND 0x801C753C) starts at y 150 (0x96) and steps 36 (0x801C769C 'addiu s1, s1, 0x24') per drawn row -> row 8 at
             * y 402. With C662 the step is CHI_C662_STEP (default 32): row 8 at y 374, the whole list inside the frame. Same font,
             * same top (logo kept); Driver 1's word back when the layout is off. */
            static int step = -1;
            if (step < 0) { step = c5_env("CHI_C662_STEP", 32); if (step < 24) step = 24; if (step > 36) step = 36; }
            uint32_t w = psx_mod_read_word(0x801C769Cu), want = c662 ? 0x26310000u | (uint32_t)step : 0x26310024u;
            if ((w & 0xFFFF0000u) == 0x26310000u && (w & 0xFFFFu) >= 24u && (w & 0xFFFFu) <= 36u && w != want)
                psx_mod_write_code_word(0x801C769Cu, want);
        }
        for (uint32_t k = 0; k < 8u; k++) {
            saved_names[k] = psx_mod_read_word(CH_NAMES + 4u * k); saved_jump[k] = psx_mod_read_word(CH_JUMP + 4u * k);
            saved_step[k] = psx_mod_read_word(CH_UNLOCK + 0x38u * k + 4u);
        }
        saved_count = psx_mod_read_word(CH_ROWS);
        for (int c = 0; c < C_N; c++) tv[c] = ch_get(c);
        if (c252 && tv[C_SPDU]) tv[C_SPD2] = 0;          /* words from elsewhere (an old save / replay): one of each pair */
        if (c252 && tv[C_HELL]) tv[C_NGHT] = 0;
        if (c252 && tv[C_PPU]) tv[C_PING] = 0;
        if (c252 && tv[C_ONEH]) tv[C_TANK] = 0;              /* C286 */
        if (c252 && c570_on() && tv[C_FTHR]) tv[C_INFM] = 0;   /* #191 C570 */
        if (c252 && c571_on() && tv[C_HIGHG]) tv[C_LOWG] = 0;  /* #191 C571 */
        if (c252 && c627_on() && tv[C_GIANT]) tv[C_MINIS] = 0; /* #204 C627 */
        if (c252 && c630_on() && c639_on() && tv[C_SHJUMP]) tv[C_HJUMP] = 0;   /* #207 C639 */
        if (c252 && c685_on() && c691_on() && tv[C_GTA]) tv[C_WIDE] = 0;      /* #238 C691 */
        memcpy(prev, tv, sizeof prev);
        inited = 1; page = -1; want = 0; press = 0;
        s_c265_cheats_up = 1;
    }
    uint32_t cur = psx_mod_read_word(CH_CURSOR);
    int at = cur < 8u ? rows[cur] : C_NONE;
    if (page >= 0 && (c641 || c662) && (press & (0x8000u | 0x2000u))) /* #207 C641: d-pad RIGHT (0x2000) next page, LEFT (0x8000) back, wrapping */
        want = (press & 0x2000u) ? (page + 1) % npages : (page + npages - 1) % npages;
    else if (page >= 0 && (press & 0x40u)) {
        if (at == C_PAGE) { want = (page + 1) % npages; sel_turn = 1; }   /* C170 / C171: page 3 (LOW POLY, NOCLIP); #191: page 4 */
        else if ((cur == 6u || (c252 && cur == 0u)) && at >= 0 && at < C_N) {   /* rows 6 / 0: jump = no-op, toggle here */
            tv[at] = !tv[at];
            if (cur == 6u) psx_mod_write_word(ch_row_word(6u), tv[at]);
        }
    }
    if (page >= 0 && c252) {                         /* C252: exclusive pairs, then every row's On / Off (+4) and proxy */
        uint64_t ch = ch_exclusive(tv, prev);
        for (uint32_t k = 0; k < 8u; k++) {
            if (rows[k] < 0 || rows[k] >= C_N) continue;
            uint32_t v = tv[rows[k]] ? 1u : 0u;
            if (psx_mod_read_word(CH_UNLOCK + 0x38u * k + 4u) != v) psx_mod_write_word(CH_UNLOCK + 0x38u * k + 4u, v);
            if (k != 0u && ((ch >> rows[k]) & 1u)) psx_mod_write_word(ch_row_word(k), v);
        }
        memcpy(prev, tv, sizeof prev);
    }
    if (want != page) {
        int lay[8];
        for (int k = 0; k < 8; k++) lay[k] = C_NONE;
        if (c662) {
            c662_pages(lay, want, nightmare_enabled(), c286_on());       /* #225 C662 */
        } else if (c641) {
            c641_pages(lay, want, nightmare_enabled(), c286_on());       /* #207 C641 */
        } else if (want == 0) {
            lay[0] = C_ORIG; lay[1] = C_INV; lay[2] = C_IMM; lay[3] = C_REAR; lay[4] = C_MINIS; lay[5] = C_STILTS;
            lay[6] = C_ANTI; lay[7] = C_PAGE;
        } else if (c5) {
            c5_pages(lay, want, nightmare_enabled(), c286_on());         /* #191: pages 2-4 */
        } else if (want == 2) {
            int k = 1;
            lay[k++] = C_LOWP; lay[k++] = C_NOCL; lay[k++] = C_PING;     /* C180 PING PONG */
            if (c252) lay[k++] = C_PPU;                                    /* C252 PING PONG ULTRA */
            if (c252 && c286_on()) { lay[k++] = C_TANK; lay[k++] = C_ONEH; }   /* C286: rows 5 / 6, PAGE 1 = row 7 */
            lay[k] = C_PAGE;
        } else {
            int list[8], n = 0;
            list[n++] = C_LOWG; list[n++] = C_INFM; list[n++] = C_SPD2;
            if (c252) {                                                    /* C252: ULTRA SPEED under SUPER SPEED, */
                list[n++] = C_SPDU;                                        /* FEATHER before NIGHTMARE */
                list[n++] = C_FTHR;
                if (nightmare_enabled()) list[n++] = C_NGHT;
            } else {
                if (nightmare_enabled()) list[n++] = C_NGHT;
                list[n++] = C_FTHR;
            }
            if (nightmare_enabled()) list[n++] = C_HELL;
            list[n++] = C_PAGE;
            int k0 = n > 7 ? 0 : 1;                                        /* 8 rows: row 0 too (C252 only) */
            for (int i = 0; i < n && k0 + i < 8; i++) lay[k0 + i] = list[i];
        }
        int last = 0, page_row = 7, first = -1;
        for (uint32_t k = 0; k < 8u; k++) {
            uint32_t un = CH_UNLOCK + 0x38u * k, nm = saved_names[k];
            rows[k] = lay[k];
            psx_mod_write_word(CH_JUMP + 4u * k, saved_jump[k]);
            psx_mod_write_word(un + 4u, saved_step[k]);
            if (lay[k] == C_NONE) { psx_mod_write_word(un, CH_HIDDEN); psx_mod_write_word(CH_NAMES + 4u * k, nm); continue; }
            psx_mod_write_word(un, 0xFFFFFFFEu); last = (int)k;
            if (first < 0) first = (int)k;
            if (lay[k] == C_PAGE) {
                page_row = (int)k; nm = want == 2 ? str_p1 : want == 1 ? str_p3 : str_p2;
                if (c5) nm = want == npages - 1 ? str_p1 : want == 0 ? str_p2 : want == 1 ? str_p3 : want == 2 ? str_p4 : str_p5;   /* #191; #204 PAGE 5 */
                if (c662) nm = str_pg[((want + 1) % npages) & 7];                                   /* #225 C662: the page it leads to */
                psx_mod_write_word(CH_JUMP + 4u * k, CH_NOOP);
                psx_mod_write_word(un + 4u, 0xFFFFFFFFu);                /* no On/Off (draw patch) */
            } else if (lay[k] == C_ORIG) {
                if (c252) psx_mod_write_word(un + 4u, 0xFFFFFFFFu);      /* CREDITS: no On/Off (the C252 draw has no row-0 rule) */
            } else if (lay[k] >= 0 && lay[k] < C_N) {
                if (lay[k] == C_LOWG) nm = str_lg; else if (lay[k] == C_INFM) nm = str_im;
                else if (lay[k] == C_SPD2) nm = str_ss; else if (lay[k] == C_NGHT) nm = str_nm;
                else if (lay[k] == C_FTHR) nm = str_ft; else if (lay[k] == C_HELL) nm = str_hl;
                else if (lay[k] == C_LOWP) nm = str_lp; else if (lay[k] == C_NOCL) nm = str_nc;
                else if (lay[k] == C_PING) nm = str_pp; else if (lay[k] == C_SPDU) nm = str_us;
                else if (lay[k] == C_PPU) nm = str_pu;
                else if (lay[k] == C_TANK) nm = str_tk; else if (lay[k] == C_ONEH) nm = str_oh;
                else if (lay[k] == C_HIGHG) nm = str_hg; else if (lay[k] == C_HAND) nm = str_hd;     /* #191 */
                else if (lay[k] == C_CHAOS) nm = str_ch; else if (lay[k] == C_DENSE) nm = str_dt;
                else if (lay[k] == C_GIANT) nm = str_gi; else if (lay[k] == C_BUSES) nm = str_bu;    /* #204 */
                else if (lay[k] == C_GHOST) nm = str_gh; else if (lay[k] == C_HJUMP) nm = str_hj;
                else if (lay[k] == C_FREEZE) nm = str_fr;
                else if (lay[k] == C_SHJUMP) nm = str_sh;                                          /* #207 C639 */
                else if (lay[k] == C_MIRR) nm = str_mi;                                            /* #215 C642 */
                else if (lay[k] == C_MEGA) nm = str_mg;                                            /* #225 C662 */
                else if (lay[k] == C_WIDE) nm = str_wv;                                            /* #238 C685 */
                else if (lay[k] == C_GTA) nm = str_gt;                                             /* #238 C691 */
                else if (lay[k] == C_NODR) nm = str_nd;                                            /* C861 (#370) */
                else if (lay[k] == C_FAULT) nm = str_rf;                                           /* C876 (#371) */
                else if (lay[k] == C_LEAVE) nm = str_lc;                                           /* C886 (#369) */
                else if (lay[k] == C_ANTI) nm = saved_names[7];
                else if (lay[k] >= C_INV && lay[k] <= C_STILTS) nm = saved_names[lay[k] + 1];   /* #207 C641: Driver 1's own label
                                                                                                 * (row 1-5 = INVINCIBILITY..STILTS) */
                if (k != 0u) psx_mod_write_word(ch_row_word(k), tv[lay[k]]);
                if (c252) psx_mod_write_word(un + 4u, tv[lay[k]] ? 1u : 0u);              /* C252: the On / Off source */
                else if ((int32_t)saved_step[k] < 0) psx_mod_write_word(un + 4u, 0u);  /* row 6 (NULL) has -1 there: On/Off back */
                if (ch_toggled_by_plugin(k)) psx_mod_write_word(CH_JUMP + 4u * k, CH_NOOP);
            }
            psx_mod_write_word(CH_NAMES + 4u * k, nm);
        }
        if (rows[0] != C_ORIG) psx_mod_write_word(CH_JUMP, CH_NOOP);
        psx_mod_write_word(CH_ROWS, (uint32_t)last + 1u);
        uint32_t n = 0;
        for (int k = 0; k <= last; k++) n += rows[k] != C_NONE;
        psx_mod_write_word(CH_COUNT, n);
        if (page >= 0 && c662)                           /* #225 C662: selector turn -> cursor stays on the selector, LEFT / RIGHT -> first row */
            psx_mod_write_word(CH_CURSOR, sel_turn ? (uint32_t)page_row : (uint32_t)(first < 0 ? 1 : first));
        else if (page >= 0) psx_mod_write_word(CH_CURSOR, (want || c641) ? (uint32_t)(first < 0 ? 1 : first) : (uint32_t)page_row);   /* #207 C641: no PAGE row */
        page = want; sel_turn = 0;
        {   int rf = -1;                                 /* C876 (#371): the RETURN TO FAULTS row's value x */
            for (int k = 0; k < 8; k++) if (rows[k] == C_FAULT) rf = k;
            c876_menu_x(rf); }
        c886_menu_row2(rows[2] == C_PAGE);               /* C886 (#369): a PAGE row on row 2 draws no value */
    }
}

/* C667 (Infrastructure #227 25.11., user probe 60: 'no traffic at LA's airport'; beyond the original): Driver 1's LA has no
 * traffic roads there (airport block without road ids, spur 243 a dead end, junction 153's exits all flagged off). assets/
 * c667_la.bin ('C667', 1, 8 entry words of la_c667_night.lev, 8 of la_c667_day.lev; build_package CHI_C667_LEV=1,
 * c667_la_airport.py: 7 roads / 7 junctions in Driver 1's own formats). CHI_C667=1 (default OFF): in LA's non-classic Take a
 * Ride / Driving Games (d1_running() == 2) level table entry 3 -> those levels (LA night / rain -> night, LA day / dawn / dusk
 * -> day), written before the level load like C63 / C277. Classic, missions, packages without the asset: untouched.
 * PS1-native: level data only (M8: the entry choice belongs in the level load; the plugin only picks it). */
static int s_c667_have = -1;
static uint32_t s_c667_entry[2][8];                       /* [0] night, [1] day */
static int c667_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C667"); on = e && *e == '1'; }
    return on;
}
static void c667_load(void) {
    s_c667_have = 0;
    FILE* f = fopen(apath("c667_la.bin"), "rb");
    if (!f) return;
    uint32_t h[18];
    if (fread(h, 4, 18, f) == 18u && h[0] == 0x37363643u && h[1] == 1u) {
        memcpy(s_c667_entry[0], h + 2, sizeof s_c667_entry[0]);
        memcpy(s_c667_entry[1], h + 10, sizeof s_c667_entry[1]);
        s_c667_have = 1;
        fprintf(stdout, "driver.chicago: C667 LA airport traffic levels: night %08x day %08x\n", (unsigned)h[2], (unsigned)h[10]);
    }
    fclose(f);
}
static int c667_known(uint32_t e0) {                       /* one of the C667 entries (not LA's own) */
    if (s_c667_have < 0) c667_load();
    return s_c667_have > 0 && e0 != 0u && (e0 == s_c667_entry[0][0] || e0 == s_c667_entry[1][0]);
}

static int level_entry_apply(void) {   /* 0: LA's own entry not known yet */
    uint32_t cur[8];
    for (int i = 0; i < 8; i++) cur[i] = psx_mod_read_word(LEVEL_LOC_TABLE + 96u + 4u * i);
    if (!s_la_saved) {                                     /* after the boot scan: LA's own entry */
        if (c667_on() && c667_known(cur[0])) return 0;
        if (cur[0] == 0 || cur[0] == s_chi_entry[0] || (s_have_laday && cur[0] == s_laday_entry[0])
            || (s_have_night && cur[0] == s_night_entry[0])
            || (s_have_xd && (cur[0] == s_xd_entry[0][0] || cur[0] == s_xd_entry[1][0]))) return 0;
        for (int i = 0; i < 8; i++) s_la_entry[i] = cur[i];
        s_la_saved = 1;
    }
    uint32_t other[8];
    const uint32_t* want = s_la_entry;
    if (d2_virtual(s_virtual)) {
        want = s_chi_night && s_have_night ? s_night_entry : s_chi_entry;
        /* C101: 'Extra draw distance' on (driver.personal owns the C94 words: XDD 0x80093408 = 1) -> its level pair */
        if (s_have_xd && psx_mod_read_word(0x80093408u) == 1u) want = s_xd_entry[s_chi_night && s_have_night ? 1 : 0];
    }
    else if (la_day_active())
        want = s_laday_entry;                              /* C63: LA's day level */
    else if (s_virtual != V_LA && !is_extra(s_virtual)) {   /* another level file: its boot-time entry */
        for (int i = 0; i < 8; i++) other[i] = psx_mod_read_word(LEVEL_LOC_TABLE + 32u * (uint32_t)s_virtual + 4u * i);
        want = other;
    }
    if ((want == s_la_entry || want == s_laday_entry) && c667_on() && c667_known(s_c667_entry[want == s_laday_entry][0])
        && d1_running() == 2)
        want = s_c667_entry[want == s_laday_entry];        /* C667: LA with the airport traffic roads */
    if (cur[0] != want[0] && !psx_mod_read_word(AREA_LOADING_FLAG))
        for (int i = 0; i < 8; i++) psx_mod_write_word(LEVEL_LOC_TABLE + 96u + 4u * i, want[i]);
    {   /* C101: the level table's entry 3 is one of the extra-draw levels (its PVS is 27 x 27) */
        uint32_t e0 = psx_mod_read_word(LEVEL_LOC_TABLE + 96u);
        s_lvl_xd = s_have_xd && (e0 == s_xd_entry[0][0] || e0 == s_xd_entry[1][0]);
    }
    return 1;
}

/* M3 fixes (27.10., Strategy go; each separately revertible: CHI_VARIANT_REPLAY=0 / CHI_VARIANT_STATE=0 / CHI_VARIANT_LA=0).
 * Which level runs in CITY 3 is the plugin's host-side choice (LA, LA day, Chicago day / night, Havana day / night);
 * guest RAM did not record it. Variant codes: 0 LA (night, original), 1 Chicago day, 2 Chicago night, 3 Havana day,
 * 4 Havana night, 5 LA day.
 * (1) replays: bits 12-15 of the replay header word 0x80097644 (MCARD's packer keeps them; Driver 1 and the C88 / C106
 *     packers use bits 0-9) carry the variant of the game being recorded; a replay start (0x80096899 set) restores it at
 *     the mission parse, before the level loads. Quick Replay keeps the session's choice anyway.
 * (2) save states / rewind: the variant is mirrored into the zero-block word VARIANT_WORD (0x80093620, magic 0x56 in the
 *     top byte); restore_vblank re-applies it (asset set, level entry).
 * (3) the selector's choice holds for Take a Ride (mission 0x7C, the only menu with the page-2 city selector); any other
 *     mission starting in CITY 3 (LA's Undercover missions, Driving Games: their own D1 city list) runs LA, so no record
 *     is ever written under LA's key from a Chicago / Havana run (Take a Ride keeps no records). */
#define VARIANT_WORD   0x80093620u
#define REPLAY_HDR     0x80097644u
#define REPLAY_FLAG    0x80096899u
static int variant_switch(const char* name) {
    const char* e = getenv(name);
    return !(e && *e == '0');
}
/* variant codes: 0 LA, 5 LA day; D2 city id c: s_d2c[c].variant (+1 night) = Chicago 1/2, Havana 3/4, Las Vegas 6/7,
 * Rio 8/9 (4 bits in the replay header, 10..15 free) */
static uint32_t cur_variant(void) {
    int id = d2_id_of(s_virtual);
    if (id >= D2C_MP0) return M353_VCODE;                 /* #353: an MP set (the tape carries which) */
    if (id >= 0) return s_d2c[id].variant + (s_chi_night ? 1u : 0u);
    if (s_virtual == V_LA && s_have_laday && s_la_day) return 5u;
    return 0u;
}
static void apply_variant(uint32_t v, const char* why) {
    if ((v & 0xFu) == M353_VCODE) { if (v >> 4) m353_apply(v >> 4, why); return; }   /* #353: ext in bits 4.. (0 = unknown) */
    v &= 0xFu;
    if (v > 9u || v == cur_variant()) return;
    int id = -1;
    for (int c = 0; c < D2C_N; c++) if (v == s_d2c[c].variant || v == s_d2c[c].variant + 1u) id = c;
    if (id > 0 && !s_have_city[id]) return;                 /* a replay of a city this package does not carry */
    select_virtual(id >= 0 ? s_d2_virt[id] : V_LA);
    s_chi_night = id >= 0 && v == s_d2c[id].variant + 1u;
    s_la_day = v == 5u;
    fprintf(stdout, "driver.chicago: level variant %u (%s)\n", (unsigned)v, why);
    level_entry_apply();
}
/* C204 (t) Infrastructure #48: Driver 2's gTimeOfDay == TIME_NIGHT for Tanner's shadow (moon + brightness 12): the Driver 2
 * slot's night variant (its NIGHT_FLAG is cleared on purpose, R15), else Driver 1's night flag without dawn (0x800977A8:
 * C174 dawn runs with the night flag; Driver 2's dawn = the sun). Read-only. */
int chi_c204_night(void) {
    if (chicago_active()) return s_chi_night;
    return psx_mod_read_word(0x80096850u) == 1u && psx_mod_read_word(0x800977A8u) == 0u;
}
/* every vblank: the running game's variant into the header bits (not while a replay plays) and the mirror word */
static void variant_vblank(void) {
    if (!s_slot_enabled || psx_mod_read_word(CITY_WORD) != 3u || !psx_mod_game_started()) return;
    uint32_t v = cur_variant();
    if (variant_switch("CHI_VARIANT_REPLAY") && !psx_mod_read_byte(REPLAY_FLAG) && !c701_hdr_own()) {   /* C701: its nibble */
        uint32_t h = psx_mod_read_word(REPLAY_HDR), want = (h & ~0xF000u) | (v << 12);
        if (h != want) psx_mod_write_word(REPLAY_HDR, want);
    }
    if (v == M353_VCODE && !psx_mod_read_byte(REPLAY_FLAG)) m353_tape_write();   /* #353: which MP set, into the tape */
    if (variant_switch("CHI_VARIANT_STATE")) {
        uint32_t w = 0x56000000u | v | (v == M353_VCODE ? m353_ext() << 4 : 0u);
        if (psx_mod_read_word(VARIANT_WORD) != w) psx_mod_write_word(VARIANT_WORD, w);
    }
}
/* the mission parse at a game / replay start (s0 = the mission number): (1) a replay's variant, (3) LA outside Take a Ride */
static void variant_parse(uint32_t mission) {
    if (!s_slot_enabled || mission != psx_mod_read_word(MISSION_NUMBER)) return;   /* in-game script parses: s0 differs */
    if (psx_mod_read_byte(REPLAY_FLAG)) {
        if (variant_switch("CHI_VARIANT_REPLAY") && (mission == 0x7Cu || dg_mission(mission)))   /* C181: + Driving Games */
        {
            uint32_t v = (psx_mod_read_word(REPLAY_HDR) >> 12) & 0xFu;
            apply_variant(v == M353_VCODE ? v | m353_tape_read() << 4 : v, "replay header");   /* #353: + the tape's MP set */
        }
        return;
    }
    if (psx_mod_read_word(CITY_WORD) == 3u && (mission == 0x78u || mission == 0x79u || mission == 0x7Du))
        return;                                           /* a D2 / LA row's Day/Night confirm, remapped to 0x7C */
    if (variant_switch("CHI_VARIANT_LA") && mission != 0x7Cu && cur_variant() != 0u && !is_extra(s_virtual)
        && !(dg_mission(mission) && s_virtual == V_LA && s_la_day_sel)   /* C181: Driving Games' LA by day */
        && !(surv_mission(mission) && d2_virtual(s_virtual) && s_surv_sel))   /* C181 stage 3: a D2 city's Survival */
        apply_variant(0u, "not Take a Ride: Los Angeles");
}

/* ---- C174 weather per map (Infrastructure #7 01.11.; ROADMAP C174, NOTES 'C174 rain research') ---------------------------
 * The paged Take a Ride's Day / Night screen lists the weathers the map offers (the package's sky map assets/sky_map.bin,
 * build_package: one row per map / weather with its SKY.BIN number + a fill colour per sky): Driver 1 Miami / San Francisco /
 * Los Angeles / New York Day, Night, Rain, Dawn, Dusk, Snow; Driver 2 cities Day, Night, Rain (+ Dawn, Dusk with their
 * skies). Rain = the night level (the confirm word 0x801D2DBC = 1), Dawn / Dusk / Snow = the day level. Effects are Driver
 * 1's own (as its missions set them; the parse hook writes them before the level init reads them): rain 0x80096AA8 = 0x80,
 * snow 0x80096AA9 = 0x80, dawn 0x800977A8 = 1 + night flag, dusk 0x800977A4 = 1. The sky number goes through SKYO (exe c174
 * cave in LoadSky), the dome fill colours through the moved table FILP. Music (Q78 / Q79): another city's whole song.
 * Only while the paged Take a Ride's screen chose it in this frontend visit and the parsed mission is a Take a Ride level
 * start (0x78..0x7E) of the same map: classic modes / menus untouched (C61). Host-only: the menu rows, the state, the sky
 * map file (M8: a FRONTEND stub writes a weather byte; a guest copy of the map rows + fill table from the CD). */
enum { WX_DAY = 0, WX_NIGHT, WX_RAIN, WX_DAWN, WX_DUSK, WX_SNOW, WX_N };
#define C174_SKYO 0x800937E4u
#define C174_FILP 0x800937E8u
static int s_wx = -1, s_wx_map = -1;                        /* the highlighted weather of this frontend visit, its map */
static int s_wx_rows[WX_N], s_wx_n;                         /* the Day / Night screen's rows (weathers) */
static uint8_t s_skm_sky[9][WX_N];                          /* sky map: [map][weather] -> sky + 1 (0 = not offered) */
static uint8_t s_skm_alt[9][WX_N];                          /* C706 (#254): row byte 3 = the retail sky + 1 when the row is a beta
                                                             * sky (Q81 Miami night rain): taken while Mods beta skies is off */
static uint32_t s_skm_fill_blk; static int s_skm_state;     /* guest fill table (FILP); 0 unread, 1 loaded, -1 none */
/* C689 (Infrastructure #242 26.11., user: 'add the option to select SNOW weather in Driver 2 maps'; ROADMAP C689): CHI_C689=1
 * (default OFF) adds Snow to the weather rows of Chicago, Havana, Las Vegas and Rio (Take a Ride + their Survival, the same
 * screen). BEYOND Driver 2: Driver 2 has no snow at all (gWeather is only dry / rain; no Driver 2 mission or menu has snow).
 * Everything else is Driver 1's own snow, set by the existing C174 path (wx_apply: 0x80096AA9 = 0x80 = what Driver 1's script
 * opcode 0x42 does in The President's Run): flakes FUN_80049914, wetness 7000 -> -22 % grip, skid sound muted, no lightning /
 * splashes (rain only), day brightness 0x80 and an undarkened sky (FUN_8002360C / FUN_8004F200 darken for rain only), replay
 * header bit 1 (FUN_8001AE7C) and Driver 1's replay restore. Level = the DAY level (no new variant, no RAM / VRAM change);
 * music = the city's own day song (Q79 rule, wx_song). Sky = the city's Driver 2 RAIN image (SKYn.RAW segment 2: the daytime
 * overcast that Driver 2 shows for rain by day; already in the package's SKY.BIN, unused since Take a Ride rain runs at night)
 * = the sky block's day + 2, the same image LoadSky's rain / snow immediate already names in a Driver 2 city (sky_vblank: base
 * + 2), and how Driver 1 does snow (its cities' snow = their overcast rain sky). Guard: the block must be day, night, rain
 * (the map's rain row = day + 1, the night image, Driver 2's rule) and day + 2 must exist; a map that already lists Snow keeps
 * its row. PS1-native: the same engine bytes; host-only = the menu row (as every C174 row, M8 note there). */
static int c689_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C689"); v = e && *e == '1'; } return v; }
static uint32_t s_c689_nsky;                                /* skies in the package's fill table (c689_sky_vblank) */
static void c689_snow_rows(uint32_t nsky) {
    if (!c689_on()) return;
    s_c689_nsky = nsky;
    for (int m = 5; m <= 8; m++) {
        int day = s_skm_sky[m][WX_DAY] - 1, rain = s_skm_sky[m][WX_RAIN] - 1;
        if (day < 0 || s_skm_sky[m][WX_SNOW] || rain != day + 1 || (uint32_t)(day + 2) >= nsky) continue;
        s_skm_sky[m][WX_SNOW] = (uint8_t)(day + 3);       /* sky + 1 */
        fprintf(stdout, "driver.chicago: C689 snow row for map %d: sky %d (the Driver 2 rain image)\n", m, day + 2);
    }
}
static void skm_load(void) {
    if (s_skm_state) return;
    s_skm_state = -1;
    FILE* f = fopen(ASSET_ROOT "sky_map.bin", "rb");
    if (!f) return;
    uint32_t h[3] = { 0, 0, 0 };
    if (fread(h, 4, 3, f) == 3u && h[0] == 0x314D4B53u && h[1] > 0u && h[1] <= 128u && h[2] <= 128u) {   /* "SKM1" */
        uint8_t fills[512], rows[512];
        if (fread(fills, 4, h[1], f) == h[1] && fread(rows, 4, h[2], f) == h[2]) {
            for (uint32_t i = 0; i < h[2]; i++)
                if (rows[4 * i] < 9u && rows[4 * i + 1] < (uint8_t)WX_N) {
                    s_skm_sky[rows[4 * i]][rows[4 * i + 1]] = (uint8_t)(rows[4 * i + 2] + 1u);
                    s_skm_alt[rows[4 * i]][rows[4 * i + 1]] = rows[4 * i + 3];   /* C706: 0 in every package without CHI_C706 */
                }
            c689_snow_rows(h[1]);                        /* C689 (#242, CHI_C689=1): Snow for the Driver 2 cities */
            s_skm_fill_blk = psx_mod_alloc_guest_memory(4u * h[1], 16u);
            if (s_skm_fill_blk) {
                for (uint32_t i = 0; i < h[1]; i++) psx_mod_write_word(s_skm_fill_blk + 4u * i, (uint32_t)fills[4 * i] | (uint32_t)fills[4 * i + 1] << 8 | (uint32_t)fills[4 * i + 2] << 16);
                s_skm_state = 1;
            }
            fprintf(stdout, "driver.chicago: C174 sky map: %u skies, %u map / weather rows\n", (unsigned)h[1], (unsigned)h[2]);
        }
    }
    fclose(f);
}
/* the map of the Take a Ride row under the city list cursor: 0 Miami, 1 SF, 2 LA, 4 NY, 5.. Driver 2 cities; -1 none */
static int wx_map_of_row(void) {
    if (race_game()) return race_map();                  /* C181: the race list's map */
    int n; const MenuRow* rows = page_rows(&n);
    uint32_t cur = psx_mod_read_word(MENU_CURSOR);
    if (cur >= (uint32_t)n || rows[cur].kind != R_CITY) return -1;
    const MenuRow* r = &rows[cur];
    if (r->virt == V_LA) return 2;
    if (r->virt == V_NEWTOWN) return 9;                  /* C177: Newtown (no weather, Day only) */
    if (r->virt == V_IVIEW) return WXM_IVIEW;            /* C194: Interview (Day only) */
    if (r->virt == V_TRAIN && c213b_on()) return WXM_DESERT;   /* C213B (k): Desert (Day only, the car groups follow) */
    if (r->virt < 0) return r->city == 0 ? 0 : r->city == 1 ? 1 : r->city == 5 ? 4 : -1;
    int id = d2_id_of(r->virt);
    return id >= 0 ? 5 + d2_parent(id) : -1;            /* #353: an MP set = its city's weather / cars / songs */
}
/* C177: the Driver 1 car group (CAR_CITY_ORDER d1: Miami 0, SF 1, LA 2, NY 3) of the highlighted map, -1 for others */
static int cm_d1_city(void) {
    int m = wx_map_of_row();
    return m == 0 ? 0 : m == 1 ? 1 : m == 2 ? 2 : m == 4 ? 3 : m == 9 ? 4 : m == WXM_IVIEW ? 5 : m == WXM_DESERT ? 6 : -1;   /* C181: Desert 6; C194: Interview 5 */
}
/* C177: the Driver 1 Take a Ride map running now (same numbering), -1 for anything else (classic modes, D2 cities) */
static int d1_running(void) {
    if (!s_slot_enabled || s_classic) return -1;
    uint32_t m = psx_mod_read_word(MISSION_NUMBER), c = psx_mod_read_word(CITY_WORD);
    if (c634_on() && s_c311_pending) c = s_c311_city;   /* C634 (#230): C311 lends city_index 1 for the deck shadow (DrawCar ..
                                                          * DrawCarWheels); a vblank inside that window saw 'not Miami' */
    if ((m < 0x78u || m > 0x7Eu) && !dg_mission(m) && !(m == 0xAEu && c == 2u) && !c561_d1_running(m)) return -1;   /* C181: + Driving
                                                          * Games; C194: Interview; C561: a Select Mission Driver 1 mission */
    if (c561_d1_running(m) && c561r_map() >= 0) return c561r_map();   /* C561 r2 (#198, CHI_C561R): the mission's own map (the level
                                                          * load still sees LA's CITY 3 from the Select Mission confirm) */
    if (c == 3u) return s_virtual == V_LA ? 2 : -1;
    if (c == 7u) return s_virtual == V_NEWTOWN ? 4 : -1;   /* Newtown: LA's Take a Ride with CITY 7 */
    if (c == 2u) return s_virtual == V_IVIEW && s_iv_sel ? 5 : -1;   /* C194: the selector's Interview (its own mission 0xAE) */
    if (c == 6u) return race_mission(m) || (c213b_on() && s_virtual == V_TRAIN) ? 6 : -1;   /* C181: Dirt Track in the Desert
                                                          * (car set 6); C213B (k): the selector's Desert (LA's 0x7C, CITY 6) */
    return c == 0u ? 0 : c == 1u ? 1 : c == 5u ? 3 : -1;
}
/* C277 (Infrastructure #88, 10.11., user probe 45 review: Miami's overpasses drivable on top; Pro only, no new ramps):
 * assets/c277_miami.bin ('C277', 1, 8 level-table entry words of the Pro Miami level (c277_decks.py: deck lids -> road tops,
 * inward parapets, parapet boxes; overlay past the disc end), n, n x 14 int32 deck quads {minx, maxx, minz, maxz, x0, z0 ..
 * x3, z3, ytop, 0}). In Pro Take a Ride Miami (d1_running() == 0, missions 0x78 / 0x79): level table entry 0 -> that level
 * (written before the level load, like C63's LA day; Miami's boot entry back otherwise), and exe c277's gate DECK 0x800939EC
 * -> a guest copy of the quads {n, n x 64 B: minx, maxx, minz, maxz, ylim = top - 450, top (y UP: the level's ytop is y down), 
 * x0 z0 .. x3 z3, x0 z0} while that level runs: MapHeight / FindSurfaceD2 answer the deck top for a point inside a quad and
 * at most 450 below the top (cars under the deck keep the street). Classic modes / Undercover / Driving Games / packages without the asset: DECK 0, entry 0
 * Miami's own (C61). Default ON since #88 (runner c277_decks 9/9, c190 Miami exact); CHI_C277=0 off. PS1-native: exe + level + RAM word (M8: the table and the
 * entry belong in the level load; the plugin only copies them). */
static int s_c277_have = -1, s_c277_saved;
static uint32_t s_c277_entry[8], s_c277_mia[8], s_c277_tab;
/* C343 (Infrastructure #110 11.11., user probe 48 155503: the ramp from the water up to the deck must be drivable): asset version 2
 * carries sloped ramp quads (record word 13 = K = slope x 2^32 / |edge 3|, edge 3 = the quad's low edge, word 12 = -(height there)).
 * Exe c277 v3 (CHI_C277_V3, cave word 14 = DQ's srl t3, t3, 16) walks a v3 table: {n | nramp << 16, n x 72 B: minx, maxx, minz, maxz,
 * K, top, x0 z0 .. x3 z3, x0 z0, nx | nz << 16, ny}, ramps first (queried below y 1000 too), height = top + hi32(cross3 x K), the
 * normal for FindSurfaceD2. An older exe (v2: 64 B, ylim) gets the flat quads only. Ramp list kept host-side for C311's shadow /
 * light pool (s_c343_*). */
#define C343_MAXR 64
static int s_c343_nr;
static int32_t s_c343_q[C343_MAXR][14];
static int c343_exe_v3(void) { return psx_mod_read_word(0x80093BC8u + 4u * 14u) == 0x000B5C02u; }   /* exe_patches C277_V3_MARK */
static int c343_ramp_height(int32_t x, int32_t z, int32_t* h) {   /* the player on a ramp quad (host copy of the exe's test) */
    for (int i = 0; i < s_c343_nr; i++) {
        const int32_t* q = s_c343_q[i];
        if (x < q[0] || x > q[1] || z < q[2] || z > q[3]) continue;
        int64_t cr = 0; int in = 1;
        for (int k = 0; k < 4 && in; k++) {
            int32_t x0 = q[4 + 2 * k], z0 = q[5 + 2 * k], x1 = q[4 + 2 * ((k + 1) & 3)], z1 = q[5 + 2 * ((k + 1) & 3)];
            cr = (int64_t)(x1 - x0) * (z - z0) - (int64_t)(z1 - z0) * (x - x0);
            if (cr < 0) in = 0;
        }
        if (!in) continue;
        *h = -q[12] + (int32_t)((cr * (int64_t)q[13]) >> 32);
        return 1;
    }
    return 0;
}
static void c277_load(void) {
    s_c277_have = 0;
    FILE* f = fopen(apath("c277_miami.bin"), "rb");
    if (!f) return;
    uint32_t h[11];
    if (fread(h, 4, 11, f) == 11u && h[0] == 0x37373243u && (h[1] == 1u || h[1] == 2u) && h[10] > 0u && h[10] <= 1024u && h[2] != 0u) {
        uint32_t n = h[10];
        int32_t* r = (int32_t*)malloc(56u * n);
        if (r && fread(r, 56, n, f) == n) {
            int v3 = c343_exe_v3();
            uint32_t nr = 0, nt = 0;
            for (uint32_t i = 0; i < n; i++) if (h[1] == 2u && r[14u * i + 13u]) nr++;
            nt = v3 ? n : n - nr;                              /* an older exe: the flat quads only */
            uint32_t stride = v3 ? 72u : 64u;
            uint32_t g = psx_mod_alloc_guest_memory(4u + stride * nt, 16u);
            if (g) {
                psx_mod_write_word(g, v3 ? (nt | (nr << 16)) : nt);
                uint32_t j = 0;
                s_c343_nr = 0;
                for (int pass = 0; pass < 2; pass++)          /* ramps first (exe v3 walks only them below y 1000) */
                    for (uint32_t i = 0; i < n; i++) {
                        const int32_t* q = r + 14u * i;
                        int32_t K = h[1] == 2u ? q[13] : 0;
                        if ((pass == 0) != (K != 0) || (K && !v3)) continue;
                        uint32_t o = g + 4u + stride * j++;
                        int32_t w[18] = { q[0], q[1], q[2], q[3], v3 ? K : -q[12] - 450, -q[12], q[4], q[5], q[6], q[7], q[8], q[9],
                                          q[10], q[11], q[4], q[5], 0, 4096 };
                        if (K) {                               /* normal (y up) = (-s ux, 1, -s uz) / |..|, u = uphill (c0 -> c1) */
                            double e3 = hypot((double)q[4] - q[10], (double)q[5] - q[11]), s = (double)K * e3 / 4294967296.0;
                            double ux = q[6] - q[4], uz = q[7] - q[5], ul = hypot(ux, uz), nl = sqrt(1.0 + s * s);
                            int32_t nx = (int32_t)lround(-s * ux / ul / nl * 4096.0), nz = (int32_t)lround(-s * uz / ul / nl * 4096.0);
                            w[16] = (int32_t)(((uint32_t)nx & 0xFFFFu) | ((uint32_t)nz << 16));
                            w[17] = (int32_t)lround(4096.0 / nl);
                            if (s_c343_nr < C343_MAXR) memcpy(s_c343_q[s_c343_nr++], q, sizeof s_c343_q[0]);
                        }
                        for (uint32_t k = 0; k < stride / 4u; k++) psx_mod_write_word(o + 4u * k, (uint32_t)w[k]);
                    }
                memcpy(s_c277_entry, h + 2, sizeof s_c277_entry);
                s_c277_tab = g;
                s_c277_have = 1;
                fprintf(stdout, "driver.chicago: C277 Miami decks: %u quads (%u ramp quads%s), table v%d, level entry %08x\n", (unsigned)nt,
                        (unsigned)(v3 ? nr : 0u), (!v3 && nr) ? " skipped: exe without c277 v3" : "", v3 ? 3 : 2, (unsigned)h[2]);
            }
        }
        free(r);
    }
    fclose(f);
}
/* C342 (Infrastructure #110 11.11.) test aid, inert without the env: while the file CHI_C342_NOSKYFILE names exists, DrawSkyDome
 * (0x80050024) returns at once (jr ra / nop), so with a magenta frame clear (runner c342_holes) every pixel nothing but the dome
 * drew shows up: holes = such pixels whose view ray meets the ground inside the draw range. Driver 1's two words come back
 * when the file is gone. */
static void c342_nosky_vblank(void) {
    static const char* fn = (const char*)1;
    static uint32_t w0, w1;
    if (fn == (const char*)1) fn = getenv("CHI_C342_NOSKYFILE");
    if (!fn || !*fn) return;
    FILE* f = fopen(fn, "rb");
    int want = f != NULL;
    if (f) fclose(f);
    uint32_t a = psx_mod_read_word(0x80050024u), b = psx_mod_read_word(0x80050028u);
    if (!w0) {
        if (a != 0x27BDFFC0u || b != 0xAFB00030u) return;   /* not Driver 1's DrawSkyDome words: hands off */
        w0 = a; w1 = b;
    }
    uint32_t wa = want ? 0x03E00008u : w0, wb = want ? 0u : w1;
    if (a != wa) psx_mod_write_code_word(0x80050024u, wa);
    if (b != wb) psx_mod_write_code_word(0x80050028u, wb);
}
static void c277_vblank(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C277"); on = !(e && *e == '0'); }   /* default ON since #88's test (inert without the asset) */
    if (!on || !s_slot_enabled || !psx_mod_game_started()) return;
    /* C634 (#230, CHI_C634=1): while C311 has city_index lent to 1 for the player's deck shadow (DrawCar entry .. DrawCarWheels,
     * render), a vblank landing in that window read 'city 1' -> want 0 -> level entry 0 rewritten to Miami's and DECK 0 until the
     * next vblank; a game step in between lost the decks (the car on a deck dropped: #219's Miami c190 split f2882, live and replay
     * at other frames = render-timing dependent). Such a vblank now leaves both words as they are. */
    if (c634_on() && s_c311_pending) return;
    if (s_c277_have < 0) c277_load();
    if (!s_c277_have) return;
    uint32_t cur0 = psx_mod_read_word(LEVEL_LOC_TABLE);
    if (!s_c277_saved) {                                   /* Miami's own entry (after the boot scan) */
        if (cur0 == 0u || cur0 == s_c277_entry[0]) return;
        for (int i = 0; i < 8; i++) s_c277_mia[i] = psx_mod_read_word(LEVEL_LOC_TABLE + 4u * (uint32_t)i);
        s_c277_saved = 1;
    }
    uint32_t m = psx_mod_read_word(MISSION_NUMBER);
    int want = d1_running() == 0 && (m == 0x78u || m == 0x79u);
    const uint32_t* e = want ? s_c277_entry : s_c277_mia;
    if (cur0 != e[0] && !psx_mod_read_word(AREA_LOADING_FLAG)) {
        for (int i = 0; i < 8; i++) psx_mod_write_word(LEVEL_LOC_TABLE + 4u * (uint32_t)i, e[i]);
        fprintf(stdout, "driver.chicago: C277 level entry 0 -> %s\n", want ? "Pro Miami (decks)" : "Miami");
    }
    uint32_t dv = want && psx_mod_read_word(LEVEL_LOC_TABLE) == s_c277_entry[0] && psx_mod_read_word(CITY_WORD) == 0u ? s_c277_tab : 0u;
    if (psx_mod_read_word(0x800939ECu) != dv) psx_mod_write_word(0x800939ECu, dv);
}
/* C177: a pack picked for this Driver 1 Take a Ride level is the player's car (choice 0) and the level runs */
static int d1pack_now(void) {
    return s_pick_d1 >= 0 && pack_active() && psx_mod_read_word(0x8009683Cu) == 0u && psx_mod_game_started();
}
static int pack_game(void) { uint32_t n; const uint8_t* c = pack_chunk("INFO", &n); return c && n >= 4u ? (int)le32(c) : 0; }
/* C210 audit (Infrastructure #33 06.11.): a C210 twin (a Driver 2 car x 1.11) drives in a Driver 1 map. The Driver 2 maps take
 * every size from the city tables the twin's rows replace (pack_apply_assets); in the Driver 1 maps some writers kept
 * Driver 1's fixed values for any pack: glow sizes (LSZ), the ground light pool (C148 beam), the tyre-track wheel row (SKC)
 * and the box centre offset (CBXT[0].cz). With this true they follow the twin like in a Driver 2 city. Never true without a
 * twin (classic Driver 1, Driver 1 packs, CHI_C210 off: unchanged, C61). */
static int c210_d1_twin(void) { return s_pack_c210 && d1pack_now() && !chi_c204_player_model(); }   /* not while C204 1b drives a taken car */
/* C177: the pack's own rows in a Driver 1 city, every vblank while d1pack_now() (Driver 1 rebuilds them at each level load):
 * the runtime cosmetics row of the player (COS entry 0 = 0x800A0E20, 100 B: lights, wheel points, smoke, THRS tail). The
 * damage zone rows / collision box words and wheels / twist / camera / shadow are switched in their own writers. */
static void d1pack_cos_vblank(void) {
    if (!d1pack_now()) return;
    uint32_t n; const uint8_t* c = pack_chunk("COSR", &n);
    if (!c || n != 100u) return;
    c = c513_cosr(c);                                    /* C513 (#174, default off) */
    for (uint32_t i = 0; i < 25u; i++) {
        uint32_t w = (uint32_t)le32(c + 4u * i);
        if (psx_mod_read_word(0x800A0E20u + 4u * i) != w) psx_mod_write_word(0x800A0E20u + 4u * i, w);
    }
}
/* the weather rows of a map (Day / Night first, as Driver 1's screen); Day / Night only without a sky map */
static void wx_rows_build(int map) {
    s_wx_n = 0;
    s_wx_rows[s_wx_n++] = WX_DAY;
    if (map == 9 || map == WXM_IVIEW) return;            /* C177: Newtown (C194: + Interview): Day only (the car list follows) */
    if (map == WXM_DESERT) {                             /* C181: Dirt Track: Day only (Q85 = B) */
        return;
    }
    s_wx_rows[s_wx_n++] = WX_NIGHT;
    if (map < 0 || s_skm_state != 1) return;
    for (int w = WX_RAIN; w < WX_N; w++) {
        int m = map == 2 && w != WX_RAIN && s_have_laday ? 3 : map;   /* LA: rain on the night level, the rest by day */
        if (map == 2 && w != WX_RAIN && !s_have_laday) continue;
        if (s_skm_sky[m][w]) s_wx_rows[s_wx_n++] = w;
    }
}
static int wx_is_night(int w) { return w == WX_NIGHT || w == WX_RAIN; }
static const char* wx_name(int w) {
    static const char* n[WX_N] = { "Day", "Night", "Rain", "Dawn", "Dusk", "Snow" };
    return w >= 0 && w < WX_N ? n[w] : "?";
}

