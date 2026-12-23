/* driver_gameplay.c — "unlock-all" for Driver (USA v1.1,
 * SLUS-00842). Addresses come from the retail executable; the game addresses
 * them through KUSEG (lui 0x0009 / $gp = 0x00096770).
 *
 * unlock-all mirrors what the game itself does when the Undercover story is
 * finished (frontend code at 0x80024E7C): every entry of the cheat-code table
 * gets -2 in its first slot, which is the game's own "cheat unlocked" marker.
 * The Undercover script raises the unlocked-city count with max(cities, n)
 * (0x8006EC04); we raise it to all four. Mission progress (0x800967F8) is not
 * touched, so Undercover saves keep their real position.
 *
 * skip-intro is declarative (main_exe patches in the package manifest). */

#include "driver_personal.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include "chicago/c895/c895_env.h"   /* C895 (#392): getenv through a table (CHI_C895_ENV=1, default off) */

#include "mod_plugins.h"
#include "cpu_state.h"

/* ---- unlock-all -------------------------------------------------------- */

#define CHEAT_TABLE      0x0008671Cu  /* 13 L/R-button steps + terminator each */
#define CHEAT_STRIDE     0x38u
#define CHEAT_COUNT      0x000967D8u  /* $gp+0x68, 8 on retail */
#define CHEAT_MAX        8u
#define CHEAT_UNLOCKED   0xFFFFFFFEu  /* -2 */
#define CITIES_UNLOCKED  0x000967E0u  /* $gp+0x70, 2 on a new game */
#define CITIES_ALL       4u

static uint32_t s_ua_calls;      /* C288 (#86): driver_chicago.c's 'Select Mission' needs Unlock All on */
uint32_t dp_unlock_all_calls(void) { return s_ua_calls; }
static void unlock_all_vblank(void) {
    s_ua_calls++;
    if (!psx_mod_game_started())
        return;
    uint32_t n = psx_mod_read_word(CHEAT_COUNT);
    if (n > CHEAT_MAX)
        n = CHEAT_MAX;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t slot = CHEAT_TABLE + i * CHEAT_STRIDE;
        uint32_t v = psx_mod_read_word(slot);           /* -3 = a row the Cheats screen pages hide (driver.chicago) */
        if (v != CHEAT_UNLOCKED && v != 0xFFFFFFFDu)
            psx_mod_write_word(slot, CHEAT_UNLOCKED);
    }
    if ((int32_t)psx_mod_read_word(CITIES_UNLOCKED) < (int32_t)CITIES_ALL)
        psx_mod_write_word(CITIES_UNLOCKED, CITIES_ALL);
}

/* ---- uncap-gpu (C92) ---------------------------------------------------- */
/* "Uncap GPU usage": the emulated CPU runs at cpu_percent % (option, default 200) of the PS1's speed, so Driver's own
 * 30 FPS limiter holds where heavy scenes (Chicago downtown) needed 3 vblanks per frame. Vblank, timers, CD and SPU
 * stay real-time, the GPU output per frame is unchanged. Off = exact PS1 timing (the Milestone 8 reference). */
static int s_xd_pct;                     /* overclock wanted by Extra draw distance (200..400); Uncap: s_ua_pct (Q86) */
/* C100 (cheats 5: main menu under 100 % EMU at a 60 FPS cap, slow loading screens): only the in-level main loop has the
 * frame-wait skip; the frontend, loading screens, FMVs and the pause menu spin in their own waits, which an overclocked
 * CPU made 2-4x as expensive on the host. The overclock is now on only while the game's frame counter 0x800970D8
 * advances (driving / replays), 100 % (exact timing) elsewhere. */
static int s_oc_cur = 100;
#define OC_MAX 1000                   /* C178b (user 01.11.): Uncap CPU speed up to 1000 % (runtime clamp the same) */
static int s_oc_cap = OC_MAX;         /* C115 host guard ceiling (overclock_guard) */
/* C111 (user 26.10.): Extra draw distance raises the CPU speed only as far as its frames need: s_xd_pct moves between
 * 200 and 400 % from the frame-wait hook's verdicts (uncap_wait_entry: a frame that reaches its VSync wait before
 * 2 vblanks have passed had slack; one that arrives later missed its 30 FPS budget). Late frames in a 30-frame window:
 * +50 %; 120 frames in a row with slack: -25 %. */
static uint32_t s_xd_late, s_xd_frames, s_xd_slack_run;
/* Q86 A (user 03.11., C195): "Uncap CPU" is a plain on / off. On = the CPU speed follows the game's own need for 30 FPS
 * with the same frame verdicts as Extra draw (uncap_wait_entry): a 30-frame window with a late frame +50 %, 120 frames in a
 * row with slack -1/8 of the speed (25 steps, at least 25), 100..1000 %, never above the C189 per-machine ceiling. Off =
 * 100 %. Old Mods states: an enabled feature with the removed option cpu_percent = 100 counts as off, > 100 as on.
 * Test aid CHI_UNCAP_FIXED=N: a fixed N % (the old option). */
static int s_uncap_on, s_ua_pct = 100, s_uncap_fixed;
static uint32_t s_ua_late, s_ua_frames, s_ua_slack;
static int s_c647_floor;                 /* C647 (#211): learned speed floor (uncap_adapt), 0 = none */
static int s_c647_on = -1, s_c647_pre;   /* C647: the effective speed before its last decrease ... */
static uint32_t s_c647_since = 0xFFFFFFFFu;   /* ... and game frames since that decrease */
static int c202_on(void);
static void uncap_adapt(int late, uint32_t nvb) {
    if (!s_uncap_on || s_uncap_fixed) return;
    s_ua_frames++;
    if (late) { s_ua_late++; s_ua_slack = 0; } else s_ua_slack++;
    /* C202: a late frame that took nvb vblanks needs about (nvb + 1) / 2 x the speed to fit 2 vblanks again: jump
     * there at once (at least +50), then 8 frames to let it act. A dense scene / Nightmare's chasers no longer cost
     * several seconds at 15-20 FPS while the speed climbs +50 per 30 frames. */
    static uint32_t cool;
    if (cool) cool--;
    else if (late && nvb >= 2u && s_ua_pct < OC_MAX && c202_on()) {
        int want = s_ua_pct * (int)(nvb + 1u) / 2;
        want = (want + 24) / 25 * 25;
        if (want < s_ua_pct + 50) want = s_ua_pct + 50;
        s_ua_pct = want > OC_MAX ? OC_MAX : want;
        s_ua_frames = s_ua_late = 0; cool = 8u;
    }
    if (s_ua_frames >= 30u) {
        if (s_ua_late && s_ua_pct < s_oc_cap) s_ua_pct = s_ua_pct + 50 > OC_MAX ? OC_MAX : s_ua_pct + 50;
        s_ua_frames = s_ua_late = 0;
    }
    if (s_c647_on < 0) { const char* e = getenv("CHI_C647_UA"); s_c647_on = e && *e == '1'; }
    if (s_ua_slack >= 120u && s_ua_pct > 100) {
        int st = s_ua_pct / 8 / 25 * 25; if (st < 25) st = 25;
        s_ua_pct = s_ua_pct - st < 100 ? 100 : s_ua_pct - st; s_ua_slack = 0;
        if (s_c647_on > 0 && s_c647_floor && s_ua_pct < s_c647_floor) s_ua_pct = s_c647_floor;   /* C647 (see c647_learn) */
    }
    static int log = -1, last;                            /* test aid CHI_UA_LOG=1: one line per change (C195 runner) */
    if (log < 0) log = getenv("CHI_UA_LOG") != NULL;
    if (log && s_ua_pct != last) { last = s_ua_pct; fprintf(stdout, "driver.personal: C195 Uncap CPU %d %%\n", s_ua_pct); fflush(stdout); }
}
/* C647 (Infrastructure #211, user probe 58: 'the game stutters a lot again'): Uncap (uncap_adapt) and Extra draw (xd_adapt)
 * lower the speed after 120 frames of slack (every ~4 s); where a scene needs more than the lowered speed each step costs
 * a burst of 3-vblank frames (20 FPS hitches) before the late-frame rules climb again = a saw-tooth of hitches.
 * CHI_C647_UA=1 (default OFF): a late frame within 300 game frames after the effective speed went down makes the speed
 * before that decrease a floor for the next 1800 game frames (60 s); both step-downs and the applied speed respect it;
 * a new level / restart (frame counter back) clears it. Slack costs no host time (the frame-wait skip). Host-only (M8). */
static void c647_learn(int late) {
    static uint32_t floor_left, last_fc;
    if (s_c647_on < 0) { const char* e = getenv("CHI_C647_UA"); s_c647_on = e && *e == '1'; }
    if (s_c647_on <= 0) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc < last_fc) { s_c647_floor = 0; floor_left = 0; s_c647_since = 0xFFFFFFFFu; }   /* new level / restart */
    last_fc = fc;
    if (s_c647_since != 0xFFFFFFFFu) s_c647_since++;
    if (late && s_c647_since <= 300u && s_c647_pre > s_c647_floor) {
        s_c647_floor = s_c647_pre; floor_left = 1800u;
        fprintf(stdout, "driver.personal: C647 speed floor %d %% (late frame %u frames after a decrease)\n",
                s_c647_floor, (unsigned)s_c647_since);
        fflush(stdout);
    }
    if (floor_left && !--floor_left) s_c647_floor = 0;
}
static void xd_adapt(int late) {
    if (!s_xd_pct) return;
    s_xd_frames++;
    if (late) { s_xd_late++; s_xd_slack_run = 0; } else s_xd_slack_run++;
    if (s_xd_frames >= 30u) {
        if (s_xd_late && s_xd_pct < s_oc_cap) s_xd_pct = s_xd_pct + 50 > 400 ? 400 : s_xd_pct + 50;
        s_xd_frames = s_xd_late = 0;
    }
    if (s_xd_slack_run >= 120u && s_xd_pct > 200) {
        s_xd_pct -= 25; s_xd_slack_run = 0;
        if (s_c647_on > 0 && s_c647_floor && s_xd_pct < s_c647_floor) s_xd_pct = s_c647_floor > 400 ? 400 : s_c647_floor;   /* C647 */
    }
}
/* C115 (cheats 9 user: Chicago music much slower after Hell -> a Driver 1 map -> exit -> Chicago): (1) the adaptive
 * Extra-draw speed carried the last level's 400 % into the next one; it starts again at 200 % when the game's frame
 * counter goes back (a new level, a restart, a rewind). (2) Host guard: whatever Uncap / Extra draw want, an overclock
 * the host cannot run in real time slows the whole emulation (music, engine sounds, timers). When the overlay's
 * emulation speed (driver_personal.c, once a second) reads below 97 % while overclocked, the ceiling drops 50 points
 * (down to 100 = exact PS1 speed); 10 s at >= 99 % raise it 25 again (up to 400). */
extern uint32_t driver_personal_emu_pct(uint32_t* updates);
/* C202 (Infrastructure #23 05.11., user: Nightmare 15 FPS on a 20-core desktop): the desktop's ceiling file held ok=150
 * fail=175 for Beetle while the emulation thread was 35 % busy at 150 % (Nightmare needs ~300 %). The C189 miss rule
 * (3-s emulation average < 97 % while overclocked) also fires on one-off host hitches. Now a miss needs the pacer to have
 * been (nearly) without idle time in those 3 s (< C202_HITCH_IDLE %), and with >= C202_FAST_IDLE % idle the ceiling
 * climbs every second instead of every 5 / 15 s. Uncap's own speed jumps to what a late frame needs (uncap_adapt).
 * CHI_C202=0: the C201 rules. Host-only (M8 list). */
#define C202_HITCH_IDLE 10
#define C202_FAST_IDLE 30
extern void host_c202_pace(uint64_t* pace_us, uint64_t* wall_us);
static int s_c202_idle1 = -1, s_c202_idle3 = -1;
static int c202_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C202"); v = !(e && e[0] == '0'); }
    return v;
}
/* C202b (Infrastructure #24 05.11., user probe 35: New York 15-20 FPS, Beetle and ours 4x, Uncap on, CPU low; the
 * file after the session: Beetle ok=125 fail=150, ours ok=150 fail=175). Runner repro with a copy of that file: New
 * York Nightmare 14.1 FPS with the pacer idle 67 % of the time; the ceiling stayed at 125 % all session because
 * (1) a climb needed 'ceiling + 25 < failing speed', so a failing speed one step above the ceiling blocked every climb
 * until it aged out after 60 in-level seconds (doubling per repeat, up to 600 s), and the file carried it into each
 * launch; (2) the misses that wrote those failing speeds: a thread that is BLOCKED (window drag / modal loop, focus
 * change, a long GPU or driver wait) leaves the pacer without idle time exactly like a thread short of CPU, and the
 * pacer runs the frames after a stall unpaced (catch-up), so a long stall read as 'no idle' = a CPU miss.
 * Now: (1) with >= C202_FAST_IDLE % idle in the last 1 s and 3 s the ceiling climbs past a failing speed (and lets it
 * go); (2) a CPU miss also needs all three seconds short (< 98 %; a stall leaves at least one full-speed second) and the
 * emulation thread busy >= C202B_BUSY % of the 3 s (host_c202_busy; a blocked thread burns no CPU).
 * CHI_C202B=0: the C202 rules. Host-only (M8 list). */
#define C202B_BUSY 25
extern uint64_t host_c202_busy(void);
static int s_c202_busy3 = -1;
static int c202b_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C202B"); v = !(e && e[0] == '0'); }
    return v && c202_on();
}
/* C209 (Infrastructure #31 06.11., user probe 39: "Extra draw distance + Vulkan + Uncap: only 20 FPS in dense parts of
 * every map"). Measured on the desktop: dense Extra-draw views need ~150-250 % (windowed) and the host holds 30 FPS there
 * at ~40-50 % emulation-thread load, but the user's memory file held Beetle ok=175 (after a miss), i.e. ~20 FPS until the
 * ceiling climbs, and the climb was slow: (1) every second without a game frame for 8 vblanks (an area load / CD wait
 * while driving, frequent in the D2 cities, longer with Extra draw) counted as a menu second and restarted the 8-s
 * no-verdict warm-up, so the ceiling could not climb for 8 s after each load (nor in the first 8 s of a level); (2) it
 * climbed +25 % per second; (3) a miss below 90 % emulation halved the speed (350 -> 175 %) and stored that.
 * Now: climbs with plenty of host idle (C202_FAST_IDLE in the last 1 s and 3 s) also run during the warm-up (misses still
 * wait for it); a climb jumps toward the speed the measured thread load allows (speed x 85 / busy %, +25..+200 per
 * second) instead of +25; a miss cuts to the speed the host just sustained (speed x (emulation - 3) %) instead of half.
 * Diagnostics: the guard's decisions go to uncap_log.txt next to the memory file (previous session: uncap_log_prev.txt),
 * also without developer tools. CHI_C209=0: the C202b rules. Host-only (M8 list). */
static int c209_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C209"); v = !(e && e[0] == '0'); }
    return v;
}
static void c209_log(const char* fmt, ...) {
    static FILE* f; static int tried; static unsigned n;
    if (!tried) {
        tried = 1;
        remove("uncap_log_prev.txt");
        rename("uncap_log.txt", "uncap_log_prev.txt");
        f = fopen("uncap_log.txt", "w");
    }
    if (!f || n >= 400u) return;                         /* bounded: one line per decision, not per second */
    n++;
    time_t t = time(NULL); struct tm* lt = localtime(&t);
    if (lt) fprintf(f, "%02d:%02d:%02d ", lt->tm_hour, lt->tm_min, lt->tm_sec);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f); fflush(f);
}
/* C310 (Infrastructure #124 12.11., user laptop S0 run on battery: "the game sometimes speeds up or slows down").
 * Measured (6 rows, per CPU ceiling): the emulation thread's host time per GAME frame does not fall with a lower ceiling
 * (Chicago 31.5 ms at 200 % vs 34.8 ms at 100 %, Miami 28.7 vs 36.8 ms), but 30-87 % of the frames then need 3 vblanks
 * (20 FPS = 67 % game speed): the C189 / C209 miss rule cut 200 -> 100 % on a short host and the game ran at 66-77 % for
 * up to a minute, then climbed back (= the C119 lab finding, lost again with C189). CHI_C310_OC=1 (default OFF):
 * (1) a miss (emulation < 97 %) while fewer than C310_LATE_UP % of the last 3 s' frames were late cuts nothing (a lower
 * speed only makes more frames late; the old cut stays only when too few frames ran to tell); (2) late frames
 * >= C310_LATE_UP % at the binding ceiling raise it 25 points per second also below full emulation speed, past a
 * failing speed; on-time seconds while short store the speed as the setup's start speed. Test aid CHI_C310_SLOW=<pct> (110..400): the emulation
 * thread spins (pct - 100) % of its own CPU cycles every vblank = a host that is pct / 100 times slower (laptop sim).
 * Host-only (M8 list: a PS1 has no overclock). */
#define C310_LATE_UP 10
static int s_c310_late3 = -1;                            /* late share (%) of the game frames in the last 3 s */
static uint32_t s_c310_fc, s_c310_lc;                    /* game frames / late frames (>= 3 vblanks) this second */
static int s_c310_f3 = -1;                               /* C871B=2: game frames in the last 3 s */
static int c310_oc_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C310_OC"); v = e && e[0] == '1'; }
    return v;
}
/* C871B (Infrastructure #357, 13.12., user decision C871 'keep speed, drop frames'; CHI_C871B=1, default OFF): with CHI_C310_OC
 * the guard kept an Uncap ceiling the host could not run (user probe 78, Rio Survival + NIGHTMARE pile: CPU 825 %, emulation
 * 59-70 % for 15+ s, 'ceiling kept'): game time, sound and timers then ran at 60-70 % speed. Now (1) a 3-s emulation average
 * below C871B_EMU % is a miss even with frames on time (the C189 / C209 cut to the speed the host sustained, back-off as before)
 * and such seconds no longer store the speed as 'held'; (2) C310's late-frame climb needs full emulation speed (3-s average
 * >= 97 %) and stops one step below a failing speed during its back-off. Hitches (C202 / C202b) are unchanged. Frames get
 * late instead (the FPS dips, as on a PS1); Driver 1's game time is per game frame, so the game timer follows the FPS (as on
 * a PS1) while sound stays real-time. Host-only (M8 list: no overclock on a PS1). */
#define C871B_EMU 95
static int c871b_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C871B"); v = e && e[0] == '1'; }
    return v;
}
/* C871B=2 (Infrastructure #360, 15.12., Strategy: the laptop's S0j rows with C871B=1 ran 20-21 fps where probe 78 ran 27-29): on this
 * laptop a vblank costs ~8-13 ms of host work on its own, so a higher ceiling (2 vblanks per game frame instead of 3-4) gives MORE game
 * frames per second even when the emulation % (vblanks per second) drops to 80-95 %; Driver 1's game time runs per game frame, so the
 * game itself is faster there. Rule (1) / (2) of C871B=1 judged such climbs by the emulation % and cut them. Now: probe 78's rules
 * (C871B off) + an emulation floor (80 %, CHI_C871B_FLOOR) + every C310 climb checked by its effect: after 3 measured seconds at the
 * new ceiling (1 when it ran at >= 97 % emulation: the next climb may follow at once) it goes back one step, and that speed counts as failing (C189 back-off; C310
 * climbs stop one step below it meanwhile), when the emulation fell below the floor or fewer game frames ran than in the 3 s before
 * the climb by more than CHI_C871B_DROP % (test knob, default off: in the laptop traces the chase scene changes the frame cost by 30-40 % within seconds, so a 3-s frame count reverted good climbs); a 'ceiling kept' (frames on time) below the floor is a miss, cut toward the floor (cur x a3 / floor).
 * The runaway (probe 78: 1000 % at 60-70 % emulation) stops at the floor; above it the laptop climbs as in probe 78. */
static int c871e_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C871B"); v = e && e[0] == '2'; }
    return v;
}
static int c871e_floor(void) {                           /* emulation % below which sound / vblank timing count as too slow */
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C871B_FLOOR"); v = e ? atoi(e) : 80; if (v < 50 || v > 97) v = 80; }
    return v;
}
static int c871e_drop(void) {                            /* a climb whose 3 s ran this % fewer game frames goes back */
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C871B_DROP"); v = e ? atoi(e) : 100; if (v < 0 || v > 100) v = 100; }
    return v;
}
static int s_c871e_pend, s_c871e_from, s_c871e_g0;       /* a climb waiting for its verdict: ceiling before, frames before */
static int s_c871e_fast;                                 /* the last climb kept full emulation speed: the next may follow at once */
/* C447 (2): repeated hitches -> C310 keep / climb (see overclock_guard), default OFF */
static int c447_hitch_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C447_HITCH"); v = e && e[0] == '1'; }
    return v;
}
static void c310_second(void) {                          /* once per guard second: 3-s late share */
    static uint32_t f[3], l[3], n;
    f[n % 3u] = s_c310_fc; l[n % 3u] = s_c310_lc; n++; s_c310_fc = s_c310_lc = 0;
    uint32_t sf = f[0] + f[1] + f[2], sl = l[0] + l[1] + l[2];
    s_c310_late3 = n >= 3u && sf >= 20u ? (int)(sl * 100u / sf) : -1;
    s_c310_f3 = n >= 3u ? (int)sf : -1;
}
#ifdef _WIN32
__declspec(dllimport) int __stdcall QueryThreadCycleTime(void* thread, unsigned long long* cycles);
__declspec(dllimport) void* __stdcall GetCurrentThread(void);
#endif
static void c310_slow_vblank(void) {                      /* test aid CHI_C310_SLOW (laptop sim) */
#ifdef _WIN32
    static int pct = -1; static unsigned long long last;
    if (pct < 0) { const char* e = getenv("CHI_C310_SLOW"); pct = e ? atoi(e) : 0; if (pct < 110 || pct > 400) pct = 0; }
    if (!pct) return;
    unsigned long long now = 0;
    QueryThreadCycleTime(GetCurrentThread(), &now);
    if (last && now > last) {
        unsigned long long until = now + (now - last) * (unsigned long long)(pct - 100) / 100u, c = now;
        while (c < until) QueryThreadCycleTime(GetCurrentThread(), &c);
        now = c;
    }
    last = now;
#endif
}
/* C119 (probe havana 1, laptop: the guard walked 300 -> 100 % and then flapped 100 <-> 125 %). Lab finding: with the
 * frame-wait skip a lower CPU speed only saves host time once the guest drops from 30 to 20 FPS (3 vblanks per frame),
 * so one 50-point step usually changes nothing; on a host that is short anyway the old rule gave away 30 FPS for a few
 * points of speed. Rule now: (a) only seconds spent in a level count (menus / loading / pause run at 100 % and always
 * read full speed, which used to re-raise the ceiling); (b) emulation < 97 % while overclocked = probe: 3 in-level
 * seconds at 100 %; full speed there = the overclock was the cause, the ceiling stays at 100 and climbs again in 25 %
 * steps; still short at 100 % = the host is short anyway: the ceiling goes back unless 100 % gained >= CHI_OC_GAIN
 * points (default 10; speed then wins over FPS); after keeping the overclock the guard holds 60 s; (c) each kept cut
 * doubles the full-speed seconds needed before the next raise (10 .. 320 s), so a borderline host settles instead of
 * flapping; (d) a host short even at 100 % is logged once; (e) no verdicts in the first 8 in-level seconds (level start
 * / after a pause: spooling reads low; the user log cut 300 -> 150 % within seconds of the level start).
 * CHI_OC_GUARD=1 = the C115 rule. */
static int s_guard_v1 = -1, s_guard_gain = 10;
/* C189 (user 02.11., laptop: "the first minute or two after a start lag"; the laptop's Uncap was 1000 %): the C178 guard
 * began EVERY launch at the configured speed and walked down 1000 -> 825 -> 650 -> ... -> 125 % over ~95 s of play at
 * 73-95 % emulation speed (laptop simulation, runner c189_coldstart). Now:
 * (1) the speed this machine sustains is remembered across launches in a small host file next to the settings,
 *     oc_host_<COMPUTERNAME>.txt (C632: oc_host_<hash>.txt; one file per machine: one OneDrive folder on two PCs), with the failing
 *     speed and its back-off; a launch starts at the remembered speed, never above it;
 * (2) a machine without a file starts at 100 % (exact PS1 speed, no lag) and explores upwards +25 per 5 full-speed
 *     in-level seconds until its first miss (afterwards +25 per 15 s as in C178, not onto a recently failing speed);
 * (3) a far miss (3-s average < 90 %) halves the speed (not below the last speed that held, 25 steps), a near miss -25;
 * (4) a speed counts as held after 60 in-level seconds at it without a miss; the file is written when the held speed or
 *     the failing speed changes (a few times per session at most).
 * The guest never runs below 100 % (exact PS1 timing). Host-only (no overclock on a PS1). CHI_C189=0: the C178 rule. */
static int s_c189 = -1;
static int s_c189_ok, s_c189_fail, s_c189_held = 100;
static uint32_t s_c189_fail_s = 60u, s_c189_explore = 1u;
static char s_c189_path[128];
static int s_c189_ro;                                   /* C447 (5): file is C201 v2 but CHI_C201_OC=0 -> never rewritten */
/* C201 (Infrastructure #22 04.11., laptop: oc_host ok=100 kept Uncap CPU at PS1 speed for good although the laptop got
 * faster since (GPU choice, power-throttling opt-out)): the remembered speed is now kept PER HOST SETUP. The runtime
 * publishes PSX_HOST_SIG (renderer, GPU, AC / battery, Windows power mode, exe; host_c201.c); the file holds one line
 * per setup (hw = hash of renderer + GPU + power, exe = hash of the exe stamp), at most 8, the current one first:
 *   c201 v2
 *   hw=<8 hex> exe=<8 hex> ok=<held %> fail=<failing %> wait=<back-off s> explore=<0|1> # <the setup in words>
 * A setup seen for the first time starts at 100 % and explores (+25 per 5 full-speed in-level seconds, as a new
 * machine in C189; the speed of an old v1 file is the start value of the first setup, exploring). A new exe for a known
 * setup keeps its speed and explores again (fail memory cleared). Settled: +25 per 15 s at >= 98 % (was 99); after
 * 300 in-level seconds without a miss the setup explores again (periodic upward probe) and the back-off halves.
 * Never below 100 %, the start speed is always one that held (no slow start). CHI_C201_OC=0: the C189 file / rule. */
static int s_c201 = -1;
static uint32_t s_c201_hw, s_c201_exe;
static char s_c201_desc[160];
static char s_c201_rest[8][200];                        /* the lines of the other setups, written back unchanged */
static int s_c201_nrest;
static uint32_t c201_fnv(const char* a, const char* b) {
    uint32_t h = 2166136261u;
    for (const char* p = a; p && p < b && *p; p++) { h ^= (uint8_t)*p; h *= 16777619u; }
    return h;
}
/* C461 (Infrastructure #164, latent-bug audit; runtime, default OFF until tested): c189_save rewrote oc_host_<PC>.txt in place
 * ("w" truncates) about every 30 stats updates; a crash / kill / power loss inside that write left the file empty -> the
 * machine's learnt CPU speed and every other setup line lost (back to 100 % + exploring). CHI_C461=1: written to <file>.tmp,
 * then swapped in (remove + rename); c189_init reads the .tmp when the main file is missing (a cut between the two). */
static int c461_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C461"); v = e && *e == '1'; } return v; }
int c872_on(void);                                       /* C872 (#360): chicago/c872/c872_hostio.c, CHI_C872 */
int c872_write_async(const char* path, const char* data, size_t n);
int c872_take_tmp(const char* path, char* tmp, size_t tn, int (*valid)(const char* text));   /* C881 */
int c872_remove_after(const char* path, const char* old);
static int c881_oc_valid(const char* t) {                 /* C881: a whole oc_host text (v2 or v1), ending in a newline */
    size_t n = strlen(t);
    return n && t[n - 1] == '\n' && ((!strncmp(t, "c201 v2", 7) && strstr(t, "\nhw=")) || !strncmp(t, "ok=", 3));
}
static void c189_save(void) {
    if (!s_c189_path[0] || s_c189_ro) return;
    if (c872_on()) {                                      /* C872: the rewrite goes to the background writer (OneDrive) */
        static char buf[8192]; int n = 0, m;
        if (s_c201 > 0) {
            n = snprintf(buf, sizeof(buf), "c201 v2\nhw=%08x exe=%08x ok=%d fail=%d wait=%u explore=%u # %s\n", (unsigned)s_c201_hw,
                         (unsigned)s_c201_exe, s_c189_ok, s_c189_fail, (unsigned)s_c189_fail_s, (unsigned)s_c189_explore, s_c201_desc);
            for (int i = 0; i < s_c201_nrest && n > 0 && n < (int)sizeof(buf); i++)
                if ((m = snprintf(buf + n, sizeof(buf) - (size_t)n, "%s\n", s_c201_rest[i])) > 0) n += m;
        } else
            n = snprintf(buf, sizeof(buf), "ok=%d fail=%d wait=%u explore=%u\n", s_c189_ok, s_c189_fail, (unsigned)s_c189_fail_s,
                         (unsigned)s_c189_explore);
        if (n > 0 && n < (int)sizeof(buf) && c872_write_async(s_c189_path, buf, (size_t)n)) return;
    }
    char tmp[sizeof(s_c189_path) + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", s_c189_path);
    FILE* f = fopen(c461_on() ? tmp : s_c189_path, "w");
    if (!f) return;
    if (s_c201 > 0) {
        fprintf(f, "c201 v2\n");
        fprintf(f, "hw=%08x exe=%08x ok=%d fail=%d wait=%u explore=%u # %s\n", (unsigned)s_c201_hw, (unsigned)s_c201_exe,
                s_c189_ok, s_c189_fail, (unsigned)s_c189_fail_s, (unsigned)s_c189_explore, s_c201_desc);
        for (int i = 0; i < s_c201_nrest; i++) fprintf(f, "%s\n", s_c201_rest[i]);
    } else
        fprintf(f, "ok=%d fail=%d wait=%u explore=%u\n", s_c189_ok, s_c189_fail, (unsigned)s_c189_fail_s, (unsigned)s_c189_explore);
    int bad = ferror(f) != 0;
    if (fclose(f) != 0) bad = 1;
    if (c461_on()) {
        if (bad) { remove(tmp); return; }                 /* (the old file stays) */
        remove(s_c189_path);
        if (rename(tmp, s_c189_path) != 0) fprintf(stdout, "driver.personal: C461 %s not swapped in (kept as .tmp)\n", s_c189_path);
    }
}
/* C632 (Infrastructure #203, user privacy request 22.11.; runtime): the per-machine Uncap memory was named after the PC
 * (oc_host_<the PC name>.txt). Now oc_host_<8 lowercase hex>.txt, hex = FNV-1a 32-bit of the same (sanitised) name
 * string, "host" when there is none; still one file per machine (one OneDrive folder on two PCs). The .tmp companion
 * (C461) follows the main name. Migration on init: when neither the hashed file nor its .tmp exists but the old
 * PC-named file (or its .tmp) does, it is renamed once (one stdout line, no PC name in it); a failed rename reads the
 * old file instead and removes it only after the hashed file was written. Default ON since #203's test (privacy fix,
 * Strategy pre-approved); CHI_C632=0: the PC-named file exactly as before.
 * Host-only (no overclock on a PS1; nothing for M8). */
static char s_c632_old[128];                            /* old file to read when its rename failed */
static char s_c881_old[128];                            /* C881: PC-named file beside the new one: removed after its next write */
static int c632_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C632"); v = !(e && *e == '0'); } return v; }
static int c632_exists(const char* p) { FILE* f = fopen(p, "rb"); if (!f) return 0; fclose(f); return 1; }
static void c632_path(const char* nm) {
    uint32_t h = c201_fnv(nm, nm + strlen(nm));
    snprintf(s_c189_path, sizeof(s_c189_path), "oc_host_%08x.txt", (unsigned)h);
    char old[sizeof(s_c189_path)], oldtmp[sizeof(s_c189_path) + 8], newtmp[sizeof(s_c189_path) + 8];
    snprintf(old, sizeof(old), "oc_host_%s.txt", nm);
    snprintf(oldtmp, sizeof(oldtmp), "%s.tmp", old);
    snprintf(newtmp, sizeof(newtmp), "%s.tmp", s_c189_path);
    if (strcmp(old, s_c189_path) == 0) return;
    int had = c632_exists(old), hadtmp = c632_exists(oldtmp), moved = 0;
    if (c872_on() && (had || hadtmp)) snprintf(s_c881_old, sizeof(s_c881_old), "%s", old);   /* C881 (also one an earlier session left) */
    if (c632_exists(s_c189_path) || c632_exists(newtmp)) return;
    if (!had && !hadtmp) return;
    if (had) {
        if (rename(old, s_c189_path) == 0) moved++;
        else snprintf(s_c632_old, sizeof(s_c632_old), "%s", old);
    }
    if (hadtmp && !s_c632_old[0]) {                     /* (main rename failed: keep the pair together, read the main) */
        if (rename(oldtmp, newtmp) == 0) moved++;
        else if (!had) snprintf(s_c632_old, sizeof(s_c632_old), "%s", oldtmp);
    }
    fprintf(stdout, "driver.personal: C632 old PC-named Uncap file -> %s (%d of %d renamed%s)\n", s_c189_path, moved,
            had + hadtmp, s_c632_old[0] ? "; rename failed, read once from the old file" : "");
}
static void c189_init(void) {
    const char* e = getenv("CHI_C189");
    s_c189 = !(e && e[0] == '0');
    if (!s_c189) return;
    e = getenv("CHI_C201_OC");
    s_c201 = !(e && e[0] == '0');
    const char* m = getenv("CHI_C189_HOST");            /* test aid: another machine name */
    if (!m || !*m) m = getenv("COMPUTERNAME");
    if (!m || !*m) m = getenv("HOSTNAME");
    char name[48]; int n = 0;
    for (const char* p = m ? m : "host"; *p && n < 47; p++)
        name[n++] = ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-') ? *p : '_';
    name[n] = 0;
    if (c632_on()) c632_path(n ? name : "host");          /* C632: oc_host_<hash>.txt, old PC-named file migrated */
    else snprintf(s_c189_path, sizeof(s_c189_path), "oc_host_%s.txt", n ? name : "host");
    char ctmp[sizeof(s_c189_path) + 8];                   /* C881: a newer text whose swap never got through */
    FILE* f = fopen(c872_take_tmp(s_c189_path, ctmp, sizeof(ctmp), c881_oc_valid) ? ctmp : s_c189_path, "r");
    if (!f && c461_on()) {                                /* C461: a save cut between remove and rename */
        char tmp[sizeof(s_c189_path) + 8];
        snprintf(tmp, sizeof(tmp), "%s.tmp", s_c189_path);
        f = fopen(tmp, "r");
    }
    if (!f && s_c632_old[0]) f = fopen(s_c632_old, "r");  /* C632: rename failed -> read the old file this once */
    int ok = 0, fail = 0; unsigned wait = 60u, explore = 1u;
    const char* how = f ? "settled" : "new machine";
    if (s_c201 > 0) {
        const char* sig = getenv("PSX_HOST_SIG");       /* r=..;gpu=..;ac=..;pm=..;exe=.. (host_c201.c) */
        if (!sig) sig = "r=?;gpu=?;ac=?;pm=?;exe=?";
        const char* ex = strstr(sig, ";exe=");
        s_c201_hw = c201_fnv(sig, ex ? ex : sig + strlen(sig));
        s_c201_exe = ex ? c201_fnv(ex, ex + strlen(ex)) : 0u;
        snprintf(s_c201_desc, sizeof(s_c201_desc), "%.*s", ex ? (int)(ex - sig) : (int)strlen(sig), sig);
        for (char* d = s_c201_desc; *d; d++) if (*d == '\n' || *d == '\r') *d = ' ';
        int found = 0, v1 = 0; unsigned hw, exe;
        char line[256];
        while (f && fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            int o, fa; unsigned w, x;
            if (sscanf(line, "hw=%x exe=%x ok=%d fail=%d wait=%u explore=%u", &hw, &exe, &o, &fa, &w, &x) == 6) {
                if (hw == s_c201_hw && !found) {
                    found = 1; ok = o; fail = fa; wait = w; explore = x;
                    if (exe != s_c201_exe) { fail = 0; explore = 1u; how = "new exe: exploring from the held speed"; }
                    else how = explore ? "exploring" : "settled";
                } else if (s_c201_nrest < 7) snprintf(s_c201_rest[s_c201_nrest++], sizeof(s_c201_rest[0]), "%s", line);
            } else if (!v1 && sscanf(line, "ok=%d fail=%d wait=%u explore=%u", &o, &fa, &w, &x) >= 1) {
                v1 = o;                                    /* C189 v1 file: its speed starts the first setup */
            }
        }
        if (f) fclose(f);
        f = NULL;
        if (!found) {
            ok = v1 >= 100 ? v1 : 100; fail = 0; wait = 60u; explore = 1u;
            how = v1 ? "new setup: exploring from the v1 speed" : "new setup: exploring from 100 %";
        }
    } else if (f) {
        /* C447 (5): a C201 v2 file (written with CHI_C201_OC on, the default) is read for its first (= most recent) setup
         * line and never rewritten here: the v1 save would wipe every per-setup line */
        char line[256];
        if (fgets(line, sizeof(line), f) && strncmp(line, "c201 v2", 7) == 0) {
            s_c189_ro = 1; ok = 0;
            while (fgets(line, sizeof(line), f)) {
                unsigned hw, exe;
                if (sscanf(line, "hw=%x exe=%x ok=%d fail=%d wait=%u explore=%u", &hw, &exe, &ok, &fail, &wait, &explore) == 6) break;
                ok = 0;
            }
            how = "C201 v2 file, read only (CHI_C201_OC=0)";
        } else {
            rewind(f);
            if (fscanf(f, "ok=%d fail=%d wait=%u explore=%u", &ok, &fail, &wait, &explore) < 1) ok = 0;
            how = explore ? "exploring" : "settled";
        }
        fclose(f);
    }
    if (ok >= 100 && ok <= OC_MAX) {
        s_c189_ok = ok;
        s_c189_fail = fail > ok && fail <= OC_MAX ? fail : 0;
        s_c189_fail_s = wait < 60u ? 60u : wait > 600u ? 600u : wait;
        s_c189_explore = explore ? 1u : 0u;
    } else {
        s_c189_ok = 100;                                  /* a new machine: exact speed first, then explore upwards */
        s_c189_explore = 1u;
    }
    s_c189_held = s_c189_ok;
    s_oc_cap = s_c189_ok;
    fprintf(stdout, "driver.personal: C189 %s: start at CPU %d %% (failing %d %%, back-off %u s, %s)%s%s\n", s_c189_path,
            s_c189_ok, s_c189_fail, (unsigned)s_c189_fail_s, how, s_c201 > 0 ? "; C201 setup " : "", s_c201 > 0 ? s_c201_desc : "");
    if (c209_on())
        c209_log("start at CPU %d %% (failing %d %%, back-off %u s, %s); setup %s; Uncap %s, Extra draw %s", s_c189_ok,
                 s_c189_fail, (unsigned)s_c189_fail_s, how, s_c201 > 0 ? s_c201_desc : "-", s_uncap_on ? "on" : "off",
                 s_xd_pct ? "on" : "off");
    /* C881: with the background writer the new file does not exist yet here: the writer removes the old one after the write */
    if (s_c881_old[0] && !s_c189_ro) {
        char ot[sizeof(s_c881_old) + 8];
        snprintf(ot, sizeof(ot), "%s.tmp", s_c881_old);
        if ((c632_exists(s_c881_old) || c632_exists(ot)) && c872_remove_after(s_c189_path, s_c881_old)) s_c632_old[0] = 0;
    }
    if (s_c201 > 0) c189_save();                         /* the setup line exists from the start */
    if (s_c632_old[0] && c632_exists(s_c189_path)) {     /* C632: the new file is in place -> the old one may go */
        int rm = remove(s_c632_old) == 0;
        fprintf(stdout, "driver.personal: C632 old PC-named Uncap file %s (its content now in %s)\n",
                rm ? "removed" : "could not be removed (kept)", s_c189_path);
        s_c632_old[0] = 0;
    }
}
/* C310's two verdicts with C871B's limits, in one place (C881): C447's hitch rule asks them before it lifts a hitch, so a
 * repeated hitch can never fall through to the miss cut. */
static int c310_climbs(int a3, int measured) {            /* (2) late frames at the ceiling that runs: raise it */
    /* C871B (2); measured = a3 is a real 3-s average: every climb (and cut / hitch) restarts it and it reads 100 until 3 new
     * seconds are in, so without this the next climbs came every second whatever the host did (unit: 70 % emulation, 30 %
     * late frames: 300 -> 1000 %) */
    return c310_oc_on() && s_c310_late3 >= C310_LATE_UP && s_oc_cap < OC_MAX && s_oc_cur >= s_oc_cap &&
           !(c871b_on() && (!measured || a3 < 97 || (s_c189_fail && s_oc_cap + 25 >= s_c189_fail))) &&
           !(c871e_on() && ((!measured && !s_c871e_fast) || s_c871e_pend || s_c310_f3 < 0 || (s_c189_fail && s_oc_cap + 25 >= s_c189_fail)));
}
static int c310_keeps(int a3) {                           /* (1) short host, frames on time: keep it */
    return c310_oc_on() && a3 < 97 && s_oc_cur > 100 && s_c310_late3 >= 0 && s_c310_late3 < C310_LATE_UP &&
           !(c871b_on() && a3 < C871B_EMU) &&                                                 /* C871B (1) */
           !(c871e_on() && a3 < c871e_floor());                                               /* C871B=2: floor */
}
static void overclock_guard(int menu) {
    static uint32_t last_upd, good, menu_seen, hold, probe, vn, need = 10u, short_logged, warm;
    static int prev_cur, prev_emu, vsum, r[3];
    static uint32_t nr;
    uint32_t upd, emu = driver_personal_emu_pct(&upd);
    if (s_guard_v1 < 0) {
        const char* e = getenv("CHI_OC_GUARD"); s_guard_v1 = e && e[0] == '1';
        e = getenv("CHI_OC_GAIN"); if (e) s_guard_gain = atoi(e);
    }
    if (menu) menu_seen = 1;
    if (upd == last_upd || !emu) return;
    last_upd = upd;
    c310_second();                                        /* C310: late-frame share of the last 3 s */
    if (c202_on()) {                                      /* C202: pacer idle share of the last 1 / 3 seconds */
        static uint64_t pw[4][3]; static uint32_t pn;
        uint64_t pu, wu; host_c202_pace(&pu, &wu);
        pw[pn % 4u][0] = pu; pw[pn % 4u][1] = wu; pw[pn % 4u][2] = host_c202_busy(); pn++;
        s_c202_idle1 = s_c202_idle3 = s_c202_busy3 = -1;
        if (pn >= 2u) {
            uint64_t* a = pw[(pn - 2u) % 4u]; uint64_t* b = pw[(pn - 1u) % 4u];
            if (b[1] > a[1]) s_c202_idle1 = (int)((b[0] - a[0]) * 100u / (b[1] - a[1]));
        }
        if (pn >= 4u) {
            uint64_t* a = pw[(pn - 4u) % 4u]; uint64_t* b = pw[(pn - 1u) % 4u];
            if (b[1] > a[1]) s_c202_idle3 = (int)((b[0] - a[0]) * 100u / (b[1] - a[1]));
            if (b[1] > a[1] && b[2]) s_c202_busy3 = (int)((b[2] - a[2]) * 100u / (b[1] - a[1]));   /* C202b */
        }
    }
    if (s_guard_v1) {                                     /* C115 rule */
        if (emu < 97u && s_oc_cur > 100) {
            int c = s_oc_cur - 50; s_oc_cap = c < 100 ? 100 : c; good = 0;
            fprintf(stdout, "driver.personal: emulation %u %% at CPU %d %%: CPU ceiling now %d %%\n", (unsigned)emu, s_oc_cur, s_oc_cap);
        } else if (emu >= 99u && s_oc_cap < OC_MAX && ++good >= 10u) {
            s_oc_cap = s_oc_cap + 25 > OC_MAX ? OC_MAX : s_oc_cap + 25; good = 0;
        }
        return;
    }
    if (menu_seen) { menu_seen = 0; warm = 0; nr = 0; return; }   /* (a) a second with menu / loading / pause: no verdict */
    int warming = 0;                                      /* C209: climbs with plenty of idle also during the warm-up */
    if (warm < 8u) {                                      /* (e) first 8 s in a level: spooling, no verdict */
        warm++;
        if (!c209_on() || s_c189 <= 0) return;
        warming = 1;
    }
    if (s_c189 > 0) {                                     /* C189 (see c189_init) */
        static uint32_t fail_age, up_run, since_save, dirty;
        if (!warming) { r[nr % 3u] = (int)emu; nr++; }
        int a3 = nr >= 3u ? (r[0] + r[1] + r[2]) / 3 : 100;
        /* C202: the pacer's idle share of the same 3 s (and of the last second). A host that is short of time never
         * idles; a one-off hitch (shader build, window move, focus change, a CD burst) leaves idle time: no miss. */
        int idle3 = (nr >= 3u || warming) ? s_c202_idle3 : -1, idle1 = s_c202_idle1;   /* sampled every second above */
        since_save++;
        if (s_c189_fail && ++fail_age >= s_c189_fail_s) { s_c189_fail = 0; fail_age = 0; dirty = 1; }
        if (dirty && since_save >= 30u) { c189_save(); dirty = 0; since_save = 0; }
        if (hold) { hold--; return; }
        /* C202b: a CPU miss needs every one of the 3 seconds short and a thread that burned CPU (not blocked) */
        int max3 = nr >= 3u ? (r[0] > r[1] ? r[0] : r[1]) : 100;
        if (nr >= 3u && r[2] > max3) max3 = r[2];
        int busy3 = nr >= 3u ? s_c202_busy3 : -1;
        int stall = c202b_on() && (max3 >= 98 || (busy3 >= 0 && busy3 < C202B_BUSY));
        int hitch = !warming && a3 < 97 && s_oc_cur > 100 && (idle3 >= C202_HITCH_IDLE || stall);
        static uint32_t hitch_run;                        /* C209: 3 'hitches' in a row (>= 9 s short) = a shortage */
        if (c447_hitch_on()) {
            /* C447 (2), CHI_C447_HITCH=1 (default OFF): the C209 rule above never fired (a hitch sets nr = 0, the next 2 s read
             * a3 = 100 = no hitch and reset the run). Now only a verdict second (3 s sampled) resets it, and 3 in a row are
             * handed to the C310 rules only (CHI_C310_OC on, late share known, and the C310 branch that takes it is keep or
             * climb), never to the miss cut: a repeated hitch can hold or raise the ceiling, never lower it. */
            if (!hitch) { if (nr >= 3u && !warming) hitch_run = 0; }
            else if (++hitch_run >= 3u) {
                hitch_run = 0;
                int climb = c310_climbs(a3, c871e_on() ? nr >= 3u : 1);   /* C881: with C871B's limits (else: the miss cut) */
                if (climb || c310_keeps(a3)) {
                    hitch = 0;
                    c209_log("3 hitch verdicts in a row (emulation %d %%, thread busy %d %%, %d %% late): C310 %s (C447)", a3,
                             busy3, s_c310_late3, climb ? "climb" : "keep");
                } else
                    c209_log("3 hitch verdicts in a row (emulation %d %%, thread busy %d %%): stays a hitch (C447: no C310 verdict)",
                             a3, busy3);
            }
        } else
        if (!hitch) hitch_run = 0;
        else if (c209_on() && ++hitch_run >= 3u) {
            hitch = 0; hitch_run = 0;
            c209_log("3 hitch verdicts in a row (emulation %d %%, thread busy %d %%): counted as a miss", a3, busy3);
        }
        int c871e_back = 0;
        if (c871e_on() && s_c871e_pend && !hitch && !warming &&
            (nr >= 3u || (nr == 1u && r[0] >= 97))) {   /* C871B=2: the last climb's verdict (1 s when at full speed) */
            int g = s_c310_f3, up = s_oc_cap;
            s_c871e_pend = 0; s_c871e_fast = nr < 3u;
            if (nr >= 3u && a3 < 97 && (a3 < c871e_floor() || g < 0 || g * 100 < s_c871e_g0 * (100 - c871e_drop())) && s_oc_cur >= s_oc_cap) {
                if (s_c189_fail == up) s_c189_fail_s = s_c189_fail_s * 2u > 600u ? 600u : s_c189_fail_s * 2u;
                s_c189_fail = up; fail_age = 0;
                s_oc_cap = s_c871e_from; nr = 0; up_run = 0; dirty = 1; c871e_back = 1; s_c871e_fast = 0;
                fprintf(stdout, "driver.personal: CPU %d %% ran %d game frames in 3 s (emulation %d %%), %d at %d %%: back to %d %% (C871B effect, retry after %u s)\n",
                        up, g, a3, s_c871e_g0, s_c871e_from, s_oc_cap, (unsigned)s_c189_fail_s);
                c209_log("C871B effect: CPU %d %%: %d game frames in 3 s (emulation %d %%) vs %d at %d %%: back to %d %%", up, g, a3,
                         s_c871e_g0, s_c871e_from, s_oc_cap);
            } else
                c209_log("C871B effect: CPU %d %% kept (%d game frames in 3 s vs %d, emulation %d %%)", up, g, s_c871e_g0, nr >= 3u ? a3 : 97);
        }
        if (hitch) {
            static uint32_t hitch_logged;
            if (hitch_logged < 20u) {
                hitch_logged++;
                fprintf(stdout, "driver.personal: emulation %d %% at CPU %d %% with %d %% host idle, best second %d %%, thread busy %d %%: a hitch, no CPU verdict (C202)\n",
                        a3, s_oc_cur, idle3, max3, busy3);
                if (c209_on()) c209_log("hitch: emulation %d %% at CPU %d %%, host idle %d %%, best second %d %%, thread busy %d %%",
                                        a3, s_oc_cur, idle3, max3, busy3);
            }
            nr = 0; up_run = 0;
        } else if (c871e_on() && (s_c871e_pend || c871e_back)) {
            up_run = 0;                                   /* C871B=2: a climb waits for its verdict / just went back */
        } else if (!warming && c310_climbs(a3, nr >= 3u)) {
            /* C310 (2): frames late at the ceiling that runs = the guest needs more speed, whatever the vblank rate */
            if (c871e_on()) { s_c871e_pend = 1; s_c871e_from = s_oc_cap; s_c871e_g0 = s_c310_f3; s_c871e_fast = 0; }
            if (s_c189_fail && s_c189_fail <= s_oc_cap + 25) { s_c189_fail = 0; fail_age = 0; }
            s_oc_cap = s_oc_cap + 25 > OC_MAX ? OC_MAX : s_oc_cap + 25;
            nr = 0; up_run = 0; dirty = 1;
            static uint32_t up_logged;
            if (up_logged < 20u) {
                up_logged++;
                fprintf(stdout, "driver.personal: %d %% late frames at CPU %d %% (emulation %d %%): CPU ceiling %d %% (C310)\n",
                        s_c310_late3, s_oc_cur, a3, s_oc_cap);
                c209_log("C310 climb: %d %% late frames at CPU %d %% (emulation %d %%): ceiling %d %%", s_c310_late3, s_oc_cur, a3, s_oc_cap);
            }
        } else if (!warming && c310_keeps(a3)) {
            /* C310 (1): the host is short but the frames are on time: a lower ceiling would only make them late */
            static uint32_t keep_logged;
            if (keep_logged < 20u) {
                keep_logged++;
                fprintf(stdout, "driver.personal: emulation %d %% at CPU %d %% with %d %% late frames (thread busy %d %%): ceiling kept (C310)\n",
                        a3, s_oc_cur, s_c310_late3, busy3);
                c209_log("C310 keep: emulation %d %% at CPU %d %%, %d %% late frames, thread busy %d %%: ceiling kept", a3, s_oc_cur, s_c310_late3, busy3);
            }
            if (!c871b_on()) {                                    /* C871B (1): a short host stores no 'held' speed */
                if (s_oc_cur > s_c189_held) s_c189_held = s_oc_cur;   /* frames on time here: the next session starts here */
                if (s_c189_held > s_c189_ok) { s_c189_ok = s_c189_held; dirty = 1; }
            }
            nr = 0; up_run = 0;
        } else if (!warming && c871e_on() && a3 >= c871e_floor() && a3 < 97 && s_c310_late3 >= C310_LATE_UP) {
            up_run = 0;                                   /* C871B=2: late frames, no climb allowed now, above the floor: hold */
        } else if (!warming && c871b_on() && a3 >= C871B_EMU && a3 < 97 && s_oc_cur > 100) {
            /* C881: 95-96 % with late frames is no miss under C871B (only < 95 % cuts) and no reason to climb: hold */
            static uint32_t hold_logged;
            if (hold_logged < 20u) {
                hold_logged++;
                c209_log("C871B hold: emulation %d %% at CPU %d %%, %d %% late frames: ceiling %d %% kept", a3, s_oc_cur,
                         s_c310_late3, s_oc_cap);
            }
            up_run = 0;
        } else if (!warming && a3 < 97 && s_oc_cur > 100) {
            if (s_c189_fail == s_oc_cur) s_c189_fail_s = s_c189_fail_s * 2u > 600u ? 600u : s_c189_fail_s * 2u;
            s_c189_fail = s_oc_cur; fail_age = 0;
            int to = a3 < 90 ? s_oc_cur / 2 / 25 * 25 : s_oc_cur - 25;
            if (c209_on()) {                              /* C209: the speed the host just sustained, not half */
                to = s_oc_cur * (a3 - 3) / 100 / 25 * 25;
                if (to > s_oc_cur - 25) to = s_oc_cur - 25;
            }
            if (c871e_on()) {                             /* C871B=2: toward the floor (emulation ~ 1 / speed when short) */
                to = s_oc_cur * a3 / c871e_floor() / 25 * 25;
                if (to > s_oc_cur - 25) to = s_oc_cur - 25;
            }
            if (s_c189_held < s_oc_cur && to < s_c189_held) to = s_c189_held;   /* the last speed that held */
            if (to < 100) to = 100;
            if (s_c189_held > to) s_c189_held = to;
            if (s_c189_ok > to) s_c189_ok = to;
            s_oc_cap = to; hold = 3u; nr = 0; up_run = 0; s_c189_explore = 0;
            c189_save(); dirty = 0; since_save = 0;
            fprintf(stdout, "driver.personal: emulation %d %% at CPU %d %% (host idle %d %%, thread busy %d %%): CPU ceiling %d %% (C189, retry after %u s)\n",
                    a3, s_c189_fail, idle3, busy3, s_oc_cap, (unsigned)s_c189_fail_s);
            if (c209_on()) c209_log("MISS: emulation %d %% (seconds %d %d %d) at CPU %d %%, host idle %d %%, thread busy %d %%: ceiling %d %%",
                                    a3, r[0], r[1], r[2], s_c189_fail, idle3, busy3, s_oc_cap);
        } else if (emu >= (s_c201 > 0 ? 98u : 99u) && s_oc_cap < OC_MAX && s_oc_cur >= s_oc_cap) {   /* only while the ceiling is what runs */
            /* C202: with plenty of host idle time the ceiling climbs every second (the speed it would need is far off) */
            int fast = idle1 >= C202_FAST_IDLE && idle3 >= C202_FAST_IDLE;
            uint32_t need_s = fast ? 1u : s_c189_explore ? 5u : 15u;
            if (warming && !fast) { up_run = 0; need_s = 0xFFFFFFFFu; }   /* C209: in the warm-up only with plenty of idle */
            if (++up_run >= need_s && s_c189_fail && s_oc_cap + 25 >= s_c189_fail && fast && c202b_on()) {
                /* C202b: plenty of idle one step below a failing speed: that verdict was not about CPU time */
                fprintf(stdout, "driver.personal: %d %% host idle at CPU %d %%: failing speed %d %% let go (C202b)\n",
                        idle3, s_oc_cur, s_c189_fail);
                if (c209_on()) c209_log("let go: failing speed %d %% (host idle %d %% at CPU %d %%)", s_c189_fail, idle3, s_oc_cur);
                s_c189_fail = 0; fail_age = 0; dirty = 1;
            }
            if (up_run >= need_s && (!s_c189_fail || s_oc_cap + 25 < s_c189_fail)) {
                if (s_oc_cap > s_c189_held) s_c189_held = s_oc_cap;          /* it just ran its full-speed seconds */
                if (s_c189_held > s_c189_ok) { s_c189_ok = s_c189_held; dirty = 1; }
                int step = 25;
                if (c209_on() && fast && s_c202_busy3 > 0) {
                    /* C209: jump toward the speed this thread load allows (the ceiling binds = frames late: load ~ speed) */
                    step = s_oc_cur * 85 / s_c202_busy3 / 25 * 25 - s_oc_cap;
                    if (step > 200) step = 200;
                    if (s_c189_fail && s_oc_cap + step >= s_c189_fail) step = (s_c189_fail - 25 - s_oc_cap) / 25 * 25;
                    if (step < 25) step = 25;
                }
                s_oc_cap = s_oc_cap + step > OC_MAX ? OC_MAX : s_oc_cap + step; up_run = 0;
                fprintf(stdout, "driver.personal: full speed at CPU %d %%: CPU ceiling %d %% (C189)\n", s_oc_cur, s_oc_cap);
                if (c209_on() && (step > 25 || warming))
                    c209_log("climb: CPU %d %% at thread busy %d %%, host idle %d %%%s: ceiling %d %%", s_oc_cur,
                             s_c202_busy3, idle1, warming ? " (warm-up)" : "", s_oc_cap);
            }
        } else if (emu < (s_c201 > 0 ? 98u : 99u)) up_run = 0;
        if (s_c201 > 0) {                                 /* C201: periodic upward probe after 300 miss-free in-level s */
            static uint32_t calm;
            if (a3 < 97 && s_oc_cur > 100) calm = 0;
            else if (++calm >= 300u) {
                calm = 0;
                if (!s_c189_explore) { s_c189_explore = 1u; dirty = 1; }
                if (s_c189_fail_s > 60u) { s_c189_fail_s /= 2u; if (s_c189_fail_s < 60u) s_c189_fail_s = 60u; dirty = 1; }
            }
        }
        if (emu < 97u && s_oc_cur <= 100 && !short_logged) {
            short_logged = 1;
            fprintf(stdout, "driver.personal: emulation %u %% at CPU 100 %% (no overclock): the host is short of full speed\n", (unsigned)emu);
        }
        return;
    }
    if (s_guard_v1 == 0 && !getenv("CHI_OC_GUARD_C119")) {
        /* C178 (user 01.11.: Uncap at 300 % was cut to 100 % and raised again only after up to 320 s = PS1 speed most of
         * the time): keep the HIGHEST speed the host sustains. A 3-second average below 97 % while overclocked steps the
         * ceiling down 25 points (not to 100) and remembers that speed as failing; 15 in-level seconds at >= 99 % step it
         * up 25 points, but not onto a speed that failed within the last `fail_s` seconds (60 s, doubling per repeat failure
         * up to 600 s). The ceiling never goes below 100. CHI_OC_GUARD_C119=1: the C119 rule below. */
        static int fail_pct; static uint32_t fail_age, fail_s = 60u, up_run;
        r[nr % 3u] = (int)emu; nr++;
        int a3 = nr >= 3u ? (r[0] + r[1] + r[2]) / 3 : 100;
        if (fail_pct) { if (++fail_age >= fail_s) { fail_pct = 0; fail_age = 0; } }
        if (hold) { hold--; return; }
        if (a3 < 97 && s_oc_cur > 100) {
            if (fail_pct == s_oc_cur) fail_s = fail_s * 2u > 600u ? 600u : fail_s * 2u;
            fail_pct = s_oc_cur; fail_age = 0;
            /* C178b: up to 1000 %: a far miss jumps straight to the speed the host held (cur x emu %, 25 steps) */
            int to = (s_oc_cur * a3 / 100) / 25 * 25;
            if (to > s_oc_cur - 25) to = s_oc_cur - 25;
            s_oc_cap = to < 100 ? 100 : to;
            hold = 3u; nr = 0; up_run = 0;
            fprintf(stdout, "driver.personal: emulation %d %% at CPU %d %%: CPU ceiling %d %%\n", a3, fail_pct, s_oc_cap);
        } else if (emu >= 99u && s_oc_cap < OC_MAX) {
            if (++up_run >= 15u && (!fail_pct || s_oc_cap + 25 < fail_pct)) {
                s_oc_cap += 25; up_run = 0;
                fprintf(stdout, "driver.personal: full speed at CPU %d %%: CPU ceiling %d %%\n", s_oc_cur, s_oc_cap);
            }
        } else up_run = 0;
        if (emu < 97u && s_oc_cur <= 100 && !short_logged) {
            short_logged = 1;
            fprintf(stdout, "driver.personal: emulation %u %% at CPU 100 %% (no overclock): the host is short of full speed\n", (unsigned)emu);
        }
        return;
    }
    if (!probe) { r[nr % 3u] = (int)emu; nr++; }          /* last 3 in-level seconds at this speed */
    int avg3 = nr >= 3u ? (r[0] + r[1] + r[2]) / 3 : 100;
    if (hold) hold--;
    if (probe) {                                          /* (b) 3 s at 100 % */
        vsum += (int)emu;
        if (++vn < 3u) return;
        probe = 0;
        int avg = vsum / 3;
        if (avg >= 97 || avg - prev_emu >= s_guard_gain) {
            need = need * 2u > 320u ? 320u : need * 2u;   /* (c) */
            fprintf(stdout, "driver.personal: emulation %d %% at CPU 100 %% (%d %% at %d %%): CPU ceiling 100 %%, raise after %u s at full speed\n",
                    avg, prev_emu, prev_cur, (unsigned)need);
        } else {
            s_oc_cap = prev_cur; hold = 60u; nr = 0;
            fprintf(stdout, "driver.personal: emulation %d %% at CPU 100 %% (%d %% at %d %%): host short anyway, CPU ceiling back to %d %%\n",
                    avg, prev_emu, prev_cur, s_oc_cap);
        }
        good = 0;
        return;
    }
    if (emu < 97u) {
        good = 0;
        if (s_oc_cur > 100 && !hold && avg3 < 97) {      /* 3-second average, not one dip */
            prev_cur = s_oc_cur; prev_emu = avg3; vsum = 0; vn = 0; probe = 1; s_oc_cap = 100; nr = 0;
            fprintf(stdout, "driver.personal: emulation %d %% at CPU %d %%: probing 100 %%\n", avg3, s_oc_cur);
        } else if (s_oc_cur <= 100 && !short_logged) {   /* (d) */
            short_logged = 1;
            fprintf(stdout, "driver.personal: emulation %u %% at CPU 100 %% (no overclock): the host is short of full speed\n", (unsigned)emu);
        }
    } else if (emu >= 99u && s_oc_cap < OC_MAX && ++good >= need) {
        s_oc_cap = s_oc_cap + 25 > OC_MAX ? OC_MAX : s_oc_cap + 25; good = 0;
    }
}
/* C214 (Infrastructure #46 07.11., user probe 42: "in the pause screen (or when a gameover happens), the FPS is really
 * low"). Driver 1's in-level menus (pause FUN_8006C964, game over / restart / quit FUN_80024F1C) draw each menu frame
 * through FUN_80025C04: the whole frozen world (FUN_80025748, the same draw as a game frame) + the menu, then VSync(0)
 * (returns to 0x80025C38). No game frame runs there, so C100 dropped the CPU to 100 % after 8 vblanks: with Extra draw
 * the world draw then took 2-3+ vblanks (Chicago start: game over 20 FPS; classic 30). Now the speed the level ran at
 * stays on while menu frames come (none for 8 vblanks: 100 % as before), and the VSync(0) wait itself runs at 100 %
 * (the spin costs what it cost before C214; the next vblank restores the speed for the next menu frame). A menu frame
 * that would come after 1 vblank (cheap view, high speed) is held to 2 vblanks: the PS1's rate there (30 FPS), and the
 * menus' per-frame fades / blinks keep their timing. Pause frames run no game logic: replays / rewind unchanged.
 * Default ON since 07.11. (runner c214_pause Chicago / New York, Extra draw: pause 12 -> 30 FPS, game over 12 -> 30);
 * CHI_C214=0 = off. Host-only (M8 list: no overclock on a PS1). */
static uint32_t s_oc_vb, s_c214_vb, s_c214_ret;           /* overclock_apply's vblank count; last menu frame; VSync count it returned at */
static uint32_t s_c214_n[3];                              /* test aid: menu frames held / skip refused / plain */
static int c214_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C214"); v = !(e && *e == '0'); }
    return v;
}
static void c214_menu_vsync(void) {                       /* VSync(0) entry from FUN_80025C04 (ra 0x80025C38) */
    uint32_t now = psx_mod_read_word(0x80095250u);
    int fast = s_c214_vb && s_oc_vb - s_c214_vb <= 8u && now == s_c214_ret;   /* drawn in the vblank it started in */
    s_c214_vb = s_oc_vb ? s_oc_vb : 1u;
    s_c214_ret = now + 1u;                                /* VSync(0) waits for the next vblank */
    if (s_oc_cur <= 100) return;
    if (fast) {                                           /* the vblank comes first: VSync(0) waits for the one after */
        if (psx_mod_skip_to_next_vblank()) { s_c214_ret = now + 2u; s_c214_n[0]++; } else s_c214_n[1]++;
    } else s_c214_n[2]++;
    s_oc_cur = 100; psx_mod_set_cpu_overclock(100u);     /* the wait at PS1 speed; overclock_apply restores it */
    static int lg = -1; static uint32_t lt;
    if (lg < 0) lg = getenv("CHI_UA_LOG") != NULL;
    if (lg && now - lt >= 600u) { lt = now; fprintf(stdout, "driver.personal: C214 menu frames held %u / refused %u / plain %u\n",
                                                   (unsigned)s_c214_n[0], (unsigned)s_c214_n[1], (unsigned)s_c214_n[2]); fflush(stdout); }
}
static void overclock_apply(void) {
    if (s_ua_pct > s_oc_cap) s_ua_pct = s_oc_cap < 100 ? 100 : s_oc_cap;   /* Q86: the guard's ceiling bounds the adaptive speed */
    int ua = !s_uncap_on ? 0 : s_uncap_fixed ? s_uncap_fixed : s_ua_pct;
    int pct = ua > s_xd_pct ? ua : s_xd_pct;
    if (s_c647_floor > pct) pct = s_c647_floor;            /* C647: the learned floor covers Extra draw's own step-down too */
    if (s_c647_on > 0) {                                  /* C647: remember the speed before each decrease (Uncap or Extra draw) */
        static int last_eff;
        if (pct < last_eff) { s_c647_pre = last_eff; s_c647_since = 0; }
        last_eff = pct;
    }
    static uint32_t last_fc, last_move;
    uint32_t vb = ++s_oc_vb;
    if (s_c189 < 0) c189_init();
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    /* C195 test aid CHI_OC_SWEEP="100,200,300,500,1000" (+ CHI_OC_SWEEP_S, default 20): in-level vblanks cycle through
     * these CPU speeds, no guard; one log line per change */
    static int sweep_n = -1, sweep[12], sweep_last; static uint32_t sweep_s = 20u, sweep_vb;
    if (sweep_n < 0) {
        const char* e = getenv("CHI_OC_SWEEP"); sweep_n = 0;
        while (e && *e && sweep_n < 12) { sweep[sweep_n++] = atoi(e); while (*e && *e != ',') e++; if (*e) e++; }
        e = getenv("CHI_OC_SWEEP_S"); if (e) sweep_s = (uint32_t)atoi(e);
    }
    if (sweep_n > 0) {
        if (fc != last_fc) { last_fc = fc; last_move = vb; }
        int sp = 100;
        if (vb - last_move <= 8u) {
            int k = (int)((sweep_vb / (sweep_s * 60u)) % (uint32_t)sweep_n); sp = sweep[k]; sweep_vb++;
            if (k + 1 != sweep_last) { sweep_last = k + 1; fprintf(stdout, "driver.personal: C195 sweep: CPU %d %%\n", sp); fflush(stdout); }
        }
        if (sp < 100) sp = 100;
        if (sp > OC_MAX) sp = OC_MAX;
        if (sp != s_oc_cur) { s_oc_cur = sp; psx_mod_set_cpu_overclock((uint32_t)sp); }
        return;
    }
    if (fc < last_fc && s_xd_pct) {                       /* C115 (1): a new level starts at 200 % again */
        if (s_xd_pct != 200) fprintf(stdout, "driver.personal: new level: Extra draw CPU %d -> 200 %%\n", s_xd_pct);
        s_xd_pct = 200; s_xd_frames = s_xd_late = s_xd_slack_run = 0;
    }
    if (fc != last_fc && fc - last_fc < 8u && vb - last_move <= 8u) {   /* C310: game frames + late ones (>= 3 vblanks) */
        s_c310_fc++;
        if (vb - last_move >= 3u) s_c310_lc++;
    }
    if (fc != last_fc) { last_fc = fc; last_move = vb; }
    c310_slow_vblank();                                   /* C310 test aid (CHI_C310_SLOW), nothing without it */
    overclock_guard(vb - last_move > 8u);
    if (pct > s_oc_cap) pct = s_oc_cap;
    int menu_live = c214_on() && s_c214_vb && vb - s_c214_vb <= 8u;   /* C214: in-level menu frames keep the speed */
    if (vb - last_move > 8u && !menu_live) pct = 100;     /* no game frame for 8 vblanks: menu / loading / pause / FMV */
    if (pct < 100) pct = 100;
    if (pct != s_oc_cur) { s_oc_cur = pct; psx_mod_set_cpu_overclock((uint32_t)pct); }
}
static void uncap_gpu_activate(void) {
    char v[16];
    s_uncap_on = 1;
    if (psx_mod_option_value(DP_PACKAGE_ID, "uncap-gpu", "cpu_percent", v, sizeof(v)) && atoi(v) <= 100)
        s_uncap_on = 0;                                   /* Q86 migration: the old option at 100 % = no overclock */
    const char* e = getenv("CHI_UNCAP_FIXED");
    if (e) { int f = atoi(e); s_uncap_fixed = f < 100 ? 100 : f > OC_MAX ? OC_MAX : f; }
    fprintf(stdout, "driver.personal: Uncap CPU %s\n", !s_uncap_on ? "off (old setting 100 %)" : s_uncap_fixed ? "fixed (test aid)" : "on (adaptive)");
}
static void uncap_gpu_vblank(void) { overclock_apply(); }
/* Extra draw distance (C94) needs ~2x guest CPU in dense views (NY start 19.8 FPS at 200 %, 30 at 400 %): while it is on
 * the CPU runs at 400 % (Uncap is implied; the frame-wait skip below keeps light frames as cheap as before). */
static void extra_draw_activate(void) {
    s_xd_pct = 200;                                       /* C111: adaptive 200..400 % (xd_adapt) */
}

/* Frame-wait skip (C92, user 67): Driver's main loop (FUN_8002360C, 0x80024254) polls VSync(-1) until two vblanks
 * have passed since the last frame (0x80096924). With the overclock on that spin costs twice the host time per
 * vblank; when VSync(-1) is called from there and the frame still has to wait, guest time jumps to the next vblank
 * (the guest would only have spun until then). Off = exact timing (the runtime does nothing without the overclock). */
static void uncap_wait_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (cpu->gpr[31] == 0x80025C38u && cpu->gpr[4] == 0u && c214_on()) { c214_menu_vsync(); return; }   /* C214 */
    if (cpu->gpr[4] != 0xFFFFFFFFu || cpu->gpr[31] != 0x8002425Cu) return;
    static uint32_t last_frame_vb;                       /* C111: one verdict per game frame (the wait loops) */
    uint32_t start = psx_mod_read_word(0x80096924u);
    int late = psx_mod_read_word(0x80095250u) - start >= 2u;
    if (start != last_frame_vb) {
        last_frame_vb = start; xd_adapt(late); uncap_adapt(late, psx_mod_read_word(0x80095250u) - start);
        c647_learn(late);                                /* C647 (#211): speed floor after a decrease that went late */
        static int c211 = -1;                            /* C211 test aid: the BIOS rand() seed (RAM 0x9010) at each frame end */
        if (c211 < 0) { const char* e = getenv("CHI_C211_LOG"); c211 = e && *e == '1'; }
        if (c211) fprintf(stdout, "driver.personal: C211 f%u seed %08x vb %u\n", (unsigned)psx_mod_read_word(0x800970D8u),
                          (unsigned)psx_mod_read_word(0x80009010u), (unsigned)(psx_mod_read_word(0x80095250u) - start));
    }
    if (late) return;
    psx_mod_skip_to_next_vblank();
}

/* ---- extra-draw (C94) ---------------------------------------------------- */
/* "Extra draw distance": the map is drawn 1.5x further (cell window 19 -> 27, radius 9 -> 13), ground-tile bands
 * 7000 / 9000 -> 10500 / 13500, cars keep their full model 1.5x further. The exe (exe_patches c94) reads its window,
 * PVS buffer, object list, tile bands and primitive-buffer limits from zero-block words (image data = Driver 1); this
 * plugin writes the 1.5x set every vblank (the exe image is loaded after a launch-time activation would run), with
 * the 27 x 27 PVS buffer (ring = 1: no PVS data beyond radius 9), a 4096-entry object list and two 320 KB primitive
 * buffers in host memory (GPU-DMA addressable). Host-only (M8 list): the PS1 has neither the RAM nor the GPU time. */
#define XW_ADDR(o) (0x80093380u + (o))
/* C96: two 0x50000 primitive buffers in the GPU-DMA aperture (KUSEG form like 0x000D8600: Driver ORs len << 24 into the
 * pointer), shared by Extra draw distance and Nightmare (driver_chicago.c). Host-only (M8 list). */
int dp_big_prim_buffers(uint32_t* pb0, uint32_t* pb1) {
    static uint32_t b0, b1;
    static int tried;
    if (!tried) {
        tried = 1;
        b0 = psx_mod_alloc_gpu_dma_memory(0x50000u, 16u) & 0x00FFFFFFu;
        b1 = psx_mod_alloc_gpu_dma_memory(0x50000u, 16u) & 0x00FFFFFFu;
        if (!b0 || !b1) b0 = b1 = 0;
    }
    if (pb0) *pb0 = b0;
    if (pb1) *pb1 = b1;
    return b0 && b1;
}
/* the buffers the level really draws into (set only at level setup 0x800515BC from XPB0 / XPB1): the limit words must
 * match them, never the requested ones (a level set up with Driver 1's buffers keeps them until the next setup) */
int dp_big_prim_buffers_active(void) {
    return (psx_mod_read_word(0x800BDFACu) & 0x00FFFFFFu) >= 0x00F00000u &&
           (psx_mod_read_word(0x800BE02Cu) & 0x00FFFFFFu) >= 0x00F00000u;
}
/* C212 (Infrastructure #34, 06.11.): with Extra draw distance the D2 cities' area switches froze the game for 1-2 s.
 * Driver 1's spool-sync wait (FUN_800334B4, its loop VSync(0) at 0x800335A4, return 0x800335AC) holds the game until
 * the whole spool queue is read when an area load runs and the car is within 6 cells of the edge the switch entry
 * points at (FUN_80032F98). In the D2 cities many street crossings start the switch right at a region edge (cell 0:
 * the loaded area's entries end there), so the car waits for the whole load: ~200 sectors = 1.2-1.4 s at the
 * authentic 2x (c212_area Chicago xd: 72 + 81 frozen vblanks). While the game sits in that wait (it draws nothing
 * new and runs no game frame) the CD runs in the runtime's bounded 'instant' mode (>= 64 sectors per vblank, the
 * reader still paced by the guest's acks), and the configured speed returns as soon as the queue is empty (busy flag
 * 0x800972D4). Only with Extra draw on (its levels are host-only; M8: the PS1 reference is Extra draw off). Game
 * frames are unchanged (none run in the wait), so replays should stay exact - BUT c190 diverged in 2 of 3 Chicago runs with it (frame 441/445, an AI car; 4/4 exact
 * without) -> default OFF at first; default ON since Infrastructure #40 (07.11., r2 restore at the first VSync after the
 * wait; inert where the C211 lock runs), CHI_C212=0 = off. */
#include "cdrom.h"
static int s_c212_boost, s_c212_rate, s_c212_n, s_c212_xd;   /* s_c212_xd: Extra draw's vblank runs (entry hooks fire always) */
static int c212_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C212"); on = !(e && *e == '0'); }   /* default ON since #40 (r2; inert where the C211 lock runs) */
    return on;
}
static void c212_vblank(void);
static int c211_lock_vsync(struct CPUState* cpu);
static void c212_wait_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (c211_lock_vsync(cpu)) return;                     /* C211 lock: it owns the CD speed and the spool-sync wait */
    if (s_c212_boost && cpu->gpr[31] != 0x800335ACu) { c212_vblank(); return; }   /* r2: restore at the first VSync
                                                             * after the wait (the frame wait), before the next spool */
    if (s_c212_boost || cpu->gpr[31] != 0x800335ACu || !s_c212_xd || !c212_on()) return;
    if (!psx_mod_read_word(0x800972D4u)) return;          /* spool idle: the loop ends now */
    s_c212_rate = cdrom_get_instant_rate();
    cdrom_set_instant_rate(s_c212_rate > 64 ? s_c212_rate : 64);
    cdrom_set_speed(0);
    s_c212_boost = 1;
    if (s_c212_n++ < 40)
        fprintf(stdout, "driver.personal: C212 spool-sync wait at vb %u: CD instant (area %d, sectors left %u)\n",
                (unsigned)psx_mod_read_word(0x80095250u), (int)psx_mod_read_word(0x800972C0u),
                (unsigned)psx_mod_read_word(0x800971F8u));
}
static int s_lk;                                         /* C211 lock engaged (see below) */
static void c212_vblank(void) {
    s_c212_xd = 1;
    if (s_lk) { s_c212_boost = 0; return; }               /* C211 lock engaged: the CD stays instant + locked */
    if (!s_c212_boost || psx_mod_read_word(0x800972D4u)) return;
    cdrom_set_instant_rate(s_c212_rate);
    cdrom_notify_game_started();                          /* = the configured game speed (cd-speed option or 1) */
    s_c212_boost = 0;
    if (s_c212_n <= 40)
        fprintf(stdout, "driver.personal: C212 spool idle at vb %u: CD speed restored\n", (unsigned)psx_mod_read_word(0x80095250u));
}

/* C211 (Infrastructure #34, 06.11.): replays diverged now and then (c190_replay ~1 in 6 runs, an AI car from frame
 * ~400-900). The guest BIOS rand() seed (RAM 0x9010) is shared by the game step and by the camera / drawing effects
 * (FUN_8002054C camera, FUN_800426B4 drawn-object effects ...): the replay's camera is not the player's, so those
 * consumers draw a different number of values and every later game-step read is shifted (first split frame 86 in
 * every run). Saving the seed after the physics step and putting it back at the next one (first try) was not enough:
 * the step's own debris / spark effects (Setup_Debris from GlobalTimeStep) also depend on what the drawing effects
 * left in their pools, so the step's seed still split (frame 954 in a c190 run). Now the seed is set at every
 * GlobalTimeStep entry (0x8001BAC0) from the frame counter and a base taken when the counter restarts (level start,
 * replay start, rewind back: the seed there is the same in play and replay), so a game step's draws never depend on
 * earlier frames. The base lives in guest memory (save states / rewind carry it). D2 cities only (CHICAGO_FLAG
 * 0x8009788C; Driver 1's cities keep their original rand stream). Default ON since Infrastructure #40 (07.11., c190 exact),
 * CHI_C211=0 = off. */
static uint32_t s_c211_mem;
uint32_t chi_c211_mem(void) { return s_c211_mem; }       /* C649 (#212, additive): C211's guest block (base, mark, magic) for C309's demo seed */
static int c211_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C211"); on = !(e && *e == '0'); }   /* default ON since #40 (c190 exact; =0 off) */
    return on && psx_mod_read_word(0x8009788Cu) == 1u;
}
static void c211_spool_log(void) {   /* C211 #36 test aid CHI_C211_SLOG=1: spool progress + region-slot data per game step */
    static int sl = -1;
    if (sl < 0) { const char* e = getenv("CHI_C211_SLOG"); sl = e && *e == '1'; }
    static int cd = -2, c0, c1;                           /* CHI_C211_CDUMP=f0:f1: every car struct + AI record per step */
    if (cd == -2) { const char* e = getenv("CHI_C211_CDUMP"); cd = e && sscanf(e, "%d:%d", &c0, &c1) == 2 ? 1 : -1; }
    uint32_t fc0 = psx_mod_read_word(0x800970D8u);
    if (cd == 1 && (int)fc0 >= c0 && (int)fc0 <= c1) {
        char b[1400];
        for (uint32_t c = 0; c < 20u; c++) {
            int k = snprintf(b, sizeof b, "driver.personal: C211C f%u c%u", (unsigned)fc0, (unsigned)c);
            for (uint32_t o = 0; o < 0x18Cu; o += 4u) k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)psx_mod_read_word(0x8009B0A4u + c * 0x18Cu + o));
            fprintf(stdout, "%s\n", b);
        }
        for (uint32_t r = 0; r < 12u; r++) {
            int k = snprintf(b, sizeof b, "driver.personal: C211C f%u r%u", (unsigned)fc0, (unsigned)r);
            for (uint32_t o = 0; o < 0x50u; o += 4u) k += snprintf(b + k, sizeof b - (size_t)k, " %x", (unsigned)psx_mod_read_word(0x80098950u + r * 0x50u + o));
            fprintf(stdout, "%s\n", b);
        }
    }
    if (!sl) return;
    {   /* CHI_C211_BDUMP=file: per step the frame counter, every car struct (20 x 0x18C) and AI record (24 x 0x50), raw */
        static FILE* bf; static int bo = -1;
        if (bo < 0) { const char* e = getenv("CHI_C211_BDUMP"); bo = 0; if (e && *e) { bf = fopen(e, "wb"); bo = bf != NULL; } }
        if (bo) {
            uint32_t w[1 + 20 * 99 + 24 * 20], n = 0;
            w[n++] = fc0;
            for (uint32_t o = 0; o < 20u * 0x18Cu; o += 4u) w[n++] = psx_mod_read_word(0x8009B0A4u + o);
            for (uint32_t o = 0; o < 24u * 0x50u; o += 4u) w[n++] = psx_mod_read_word(0x80098950u + o);
            fwrite(w, 4, n, bf); fflush(bf);
        }
    }
    uint32_t h = 2166136261u;                           /* road map slots (roadm + roadh) of the 4 barrels */
    for (uint32_t b = 0; b < 4u; b++) {
        uint32_t p = psx_mod_read_word(0x800AA7E8u + b * 4u);
        static int shown;
        if (!shown) { shown = b == 3u; fprintf(stdout, "driver.personal: C211S slot %u roadm %08x\n", (unsigned)b, (unsigned)p); }
        if (!p || (p & 0x0F000000u)) continue;
        p = 0x80000000u | (p & 0x1FFFFFu);
        for (uint32_t o = 0; o < 0x2000u; o += 4u) { h ^= psx_mod_read_word(p + o); h *= 16777619u; }
    }
    fprintf(stdout, "driver.personal: C211S f%u vb %u sa %u sl %u ia %u wr %u lr %d %d %d %d af %u ar %d rg %d h %08x\n",
            (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)psx_mod_read_word(0x80095250u),
            (unsigned)psx_mod_read_word(0x800972D4u), (unsigned)psx_mod_read_word(0x800971F8u),
            (unsigned)psx_mod_read_word(0x800969ECu), (unsigned)psx_mod_read_word(0x800972B0u),
            (int)(int16_t)psx_mod_read_half(0x8009728Cu), (int)(int16_t)psx_mod_read_half(0x8009728Eu),
            (int)(int16_t)psx_mod_read_half(0x80097290u), (int)(int16_t)psx_mod_read_half(0x80097292u),
            (unsigned)psx_mod_read_word(0x800969E8u), (int)psx_mod_read_word(0x800972C0u),
            (int)psx_mod_read_word(0x8009732Cu), (unsigned)h);
    {   /* the spawn table (SPAWN 0x800932B8, PALT 0x800932EC) and the special's clean model pointer (C200 / C208 inputs) */
        char b[160]; int k = snprintf(b, sizeof b, "driver.personal: C211T f%u sp ", (unsigned)fc0);
        for (uint32_t i = 0; i < 16u; i++) k += snprintf(b + k, sizeof b - (size_t)k, "%x", (unsigned)psx_mod_read_byte(0x800932B8u + i) & 15u);
        k += snprintf(b + k, sizeof b - (size_t)k, " pa ");
        for (uint32_t i = 0; i < 16u; i++) k += snprintf(b + k, sizeof b - (size_t)k, "%x", (unsigned)psx_mod_read_byte(0x800932ECu + i) & 15u);
        uint32_t rt = 2166136261u;                       /* Driver 1's spawn random table 0x800BDD40 (256 B, FUN_8004FF4C) */
        for (uint32_t o = 0; o < 256u; o += 4u) { rt ^= psx_mod_read_word(0x800BDD40u + o); rt *= 16777619u; }
        snprintf(b + k, sizeof b - (size_t)k, " c5 %08x sd %08x rt %08x", (unsigned)psx_mod_read_word(0x800A1AC4u),
                 (unsigned)psx_mod_read_word(0x80009010u), (unsigned)rt);  /* sd: rand seed before C211's per-step seed */
        fprintf(stdout, "%s\n", b);
    }
}
/* C211 lock (Infrastructure #36, 06.11.; default ON since Infrastructure #40 07.11., CHI_C211_LOCK=0 = off): the remaining replay divergence
 * was load timing. Driver 1 streams regions / areas in the background (spool queue, read in the CD interrupt: road map,
 * cell data and models land whenever a sector arrives). How far a load had got at a given game frame depended on the
 * vblanks the earlier frames took (Uncap's adaptive CPU, host speed, the replay camera drawing other things), so an AI
 * car near a loading region met its new data on a different frame live and in the replay (c190 per-frame spool log
 * CHI_C211_SLOG: progress differs on most load frames in every run; a car split on the frame the road map differed).
 * With the lock (runtime cdrom_lock_*), the disc stands still except in one window per game step at GlobalTimeStep
 * entry (0x8001BAC0): there the runtime delivers exactly K sectors (CHI_C211_K, default 8 x the cd-speed setting = an
 * authentic 2x drive at 19 FPS, the slow Extra-draw views) and runs their interrupts on the spot, then holds again. An
 * area switch while the spool still reads (LoadInAreaTSets 0x80033B10 entry, spoolactive) first finishes the pending
 * reads in one unlimited window: Driver 1 queues an area only behind an idle spool in practice (its texture-page entries
 * take their slot from the queue-time counter 0x800972B4), and an area queued behind slow region reads came in broken
 * (C30 '208 / 0 of 299 released' instead of 154, then a renderer / vblank-ISR hang in 4 c190 runs). Driver 1's spool-sync wait
 * (the game stops until the area is in, no game frame runs) gets an unlimited window (= C212's instant CD); the pause
 * menu keeps the hold (a load paused live is paused in the replay too). Anywhere else (loading, menus, the busy spool
 * waits 0x80033AF8 of restart / quit / replay save) the lock's lease lapses after 20 vblanks without a renewal and the
 * drive runs normally. D2 cities only (CHICAGO_FLAG); Driver 1's cities unchanged. Host-only (M8): a real drive cannot
 * stop between sectors; a PS1 version would stage spool data and commit it at a fixed frame. */
extern int psx_cd_lock_pump(struct CPUState* cpu, uint32_t resume_pc, int credit, uint32_t max_cycles);
#define C211_LEASE (20u * 564480u)
static void c260_step(struct CPUState* cpu);              /* C260, below */
static void c374_spool_guard(struct CPUState* cpu);       /* #119 C374, below */
static int s_lk_k = -1, s_lk_n, s_lk_bad;
static uint64_t s_lk_steps, s_lk_cyc;
static int c211_lock_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C211_LOCK"); on = !(e && *e == '0'); }   /* default ON since #40 (c190 exact; =0 off) */
    /* D2 cities; #40: also Driver 1's cities while Uncap or Extra draw runs (c190 Miami diverged on a region load 1 in 6
     * without it: frames take other vblank counts live / replay there too). Classic Driver 1 (both off) untouched (C61). */
    return on && (psx_mod_read_word(0x8009788Cu) == 1u || s_uncap_on || s_c212_xd);
}
static void c260_runtime(int on);                         /* C260, below */
static int c260_log_on(void);
static int c260_k(void);
static void c211_lock_step(struct CPUState* cpu) {
    if (!c211_lock_on()) {
        if (s_lk) { cdrom_lock_set(0); s_lk = 0; fprintf(stdout, "driver.personal: C211 lock off (not a D2 city)\n"); }
        c260_runtime(0);
        return;
    }
    c260_runtime(1);
    if (!s_lk) {
        if (s_lk_k < 0) {
            const char* e = getenv("CHI_C211_K");
            int sp = cdrom_get_game_speed();
            s_lk_k = e && atoi(e) > 0 ? atoi(e) : sp <= 0 ? 64 : 8 * sp;
        }
        cdrom_lock_set(1);
        s_lk = 1;
        fprintf(stdout, "driver.personal: C211 lock on at frame %u: %d sectors per game step\n",
                (unsigned)psx_mod_read_word(0x800970D8u), s_lk_k);
    }
    if (!cdrom_lock_active() && s_lk_steps)
        fprintf(stdout, "driver.personal: C211 lock renewed at frame %u (%llu steps, %llu sectors, %llu cycles pumped, %d refused)\n",
                (unsigned)psx_mod_read_word(0x800970D8u), (unsigned long long)s_lk_steps,
                (unsigned long long)cdrom_lock_sectors(), (unsigned long long)s_lk_cyc, s_lk_bad);
    cdrom_lock_lease(C211_LEASE);
    int r = psx_cd_lock_pump(cpu, 0x8001BAC0u, c260_k() > 0 ? c260_k() : s_lk_k, 2u * 564480u);
    s_lk_steps++;
    if (r < 0) { if (s_lk_bad++ < 20) fprintf(stdout, "driver.personal: C211 lock window refused (%d) at frame %u\n", r, (unsigned)psx_mod_read_word(0x800970D8u)); }
    else s_lk_cyc += (uint64_t)r;
    if (r > 300000 && c260_log_on())                     /* C260 test aid: a step window that took long */
        fprintf(stdout, "driver.personal: C260 window f%u cycles %d sectors left %u spool %u\n", (unsigned)psx_mod_read_word(0x800970D8u),
                r, (unsigned)psx_mod_read_word(0x800971F8u), (unsigned)psx_mod_read_word(0x800972D4u));
    c260_step(cpu);
    c374_spool_guard(cpu);
}
/* C260 (Infrastructure #68, 08.11.): seamless driving in the D2 cities. Driver 1 stops the game in its spool-sync wait
 * (FUN_800334B4 at the top of the main loop: VSync loop + the cycling loading icon) when FUN_80032F98 says the car is
 * within 9 cells of a region edge whose neighbour region is still loading, or within 6 cells of the edge the firing
 * area-switch entry points at while the area loads. Our converted layouts start many switches ON a region edge (the
 * car enters the region already inside the 6-cell guard: amap.py counts 64-219 such street cells per city), so the
 * whole area (~200 sectors) is waited for. With CHI_C260=1, at GlobalTimeStep (after this step's lock window) the
 * plugin evaluates FUN_80032F98 on the current RAM (the next loop top tests exactly these words; only the spool can
 * change them in between) and, when the wait is due, reads the pending spool in one dense window right there (lock
 * off, 'instant' CD at CHI_C260_RATE sectors per vblank, default 512, still paced by the guest's acks / C230 holds):
 * the wait never starts, no loading icon, no frozen frame; the cost is the guest's own sector handling. The C211
 * LoadInAreaTSets pre-read and a spool-sync wait that still happens (fallback) use the same dense read. Decisions read
 * only game state (cells, spool queue) at a fixed guest point, so replays stay exact. D2 cities only. Host-only (M8):
 * a real drive delivers ~150 sectors/s; the PS1 path is a layout without edge switches on streets (NOTES C260). */
static int c260_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C260"); on = !(e && *e == '0'); }   /* default ON since runtime window #68 (=0 off) */
    return on;
}
static int c260_log_on(void) {                           /* test aid: waits, drains, long frames (CHI_C260_LOG=1) */
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C260_LOG"); on = e && *e == '1'; }
    return on;
}
static int c260_rate(void) {
    static int r = 0;
    if (!r) { const char* e = getenv("CHI_C260_RATE"); r = e && atoi(e) > 0 ? atoi(e) : 512; }
    return r;
}
static void c260_pos(int32_t* x, int32_t* z) {
    uint32_t i = psx_mod_read_word(0x80096884u);
    if (i > 23u) i = 0;
    *x = (int32_t)psx_mod_read_word(0x8009B16Cu + 0x18Cu * i);
    *z = (int32_t)psx_mod_read_word(0x8009B174u + 0x18Cu * i);
}
/* = FUN_80032F98 on the current RAM: > 0 = the spool-sync wait would hold the game; *why |= 1 region, 2 area */
static int c260_wait_due(int* why) {
    int32_t cx = (int32_t)psx_mod_read_word(0x80097320u), cz = (int32_t)psx_mod_read_word(0x8009731Cu);
    int32_t rs = (int32_t)psx_mod_read_word(0x8009733Cu), rx = (int32_t)psx_mod_read_word(0x8009730Cu);
    int32_t rz = (int32_t)psx_mod_read_word(0x80097314u), across = (int32_t)psx_mod_read_word(0x80096A24u);
    int32_t cur = (int32_t)psx_mod_read_word(0x8009732Cu);
    *why = 0;
    if (rs <= 0) return 0;
    int32_t ra = across / rs;
    int dx[3], dz[3], n = 0, xs = 0, zs = 0;
    if (cx < 9) { if (rx != 0) { xs = 1; dx[n] = -1; dz[n] = 0; n++; } }
    else if (cx > rs - 9 && rx < ra) { xs = 2; dx[n] = 1; dz[n] = 0; n++; }
    if (cz < 9) { if (rz != 0) { zs = 1; dx[n] = 0; dz[n] = -1; n++; } }
    else if (cz > rs - 9 && rz != 0) { zs = 2; dx[n] = 0; dz[n] = 1; n++; }
    if (n == 2) { dx[2] = xs == 1 ? -1 : 1; dz[2] = zs == 1 ? -1 : 1; n = 3; }
    uint32_t offs = psx_mod_read_word(0x800972ACu);
    int c = 0;
    for (int i = 0; i < n; i++) {
        int32_t reg = cur + dx[i] + dz[i] * ra;
        uint32_t slot = (uint32_t)((rx + dx[i]) & 1) + (uint32_t)((rz + dz[i]) & 1) * 2u;
        int16_t lr = (int16_t)psx_mod_read_half(0x8009728Cu + 2u * slot);
        if (lr != -1 && reg >= 0 && psx_mod_read_half(offs + 2u * (uint32_t)reg) != 0xFFFFu && lr == reg) c++;
    }
    if (c) *why |= 1;
    if (psx_mod_read_word(0x800969E8u)) {
        int32_t d = (int32_t)psx_mod_read_word(0x80097230u), city = (int32_t)psx_mod_read_word(0x80096834u);
        int a = 0;
        if (d == 1) a = cx > 24;
        else if (d == 0) a = cz > 24;
        else if (d == 2) a = (city == 1 && cur == 0xDF && cx < 10) ? 0 : cz < 6;
        else if (d == 3) a = (city == 5 && cur == 0x48) ? cx < 5 : cx < 6;
        if (a) { c++; *why |= 2; }
    }
    return c;
}
static uint64_t s_c260_drains, s_c260_cyc;
/* read the whole pending spool now, densely (see above); resume_pc = the hooked function entry */
static int c260_drain(struct CPUState* cpu, uint32_t resume_pc, const char* what, int why) {
    uint32_t sl0 = psx_mod_read_word(0x800971F8u), alf = psx_mod_read_word(0x800969E8u);
    uint32_t qr = psx_mod_read_word(0x800969ECu), qw = psx_mod_read_word(0x800972B0u), qn = 0;
    if (qr < qw && qw <= 64u)                            /* queued entries + their sectors (log only) */
        for (uint32_t i = qr; i < qw; i++) sl0 += psx_mod_read_half(0x800A7BA6u + 16u * i), qn++;
    int rate = cdrom_get_instant_rate();
    uint64_t ts0 = cdrom_timing_total();
#ifdef CDROM_HAS_C260
    /* dense lock window (CHI_C260_RATE cadence, short data-ready latency, capped Pause): the lock stays active, so a
     * CdlPause that Driver 1's reader issues at the end of the queue gets the cap too (with the lock off it took the full
     * head-settle time and the next frame's StartSpooling CdSync waited 7 vblanks for it) */
    (void)rate;
#else
    cdrom_set_instant_rate(c260_rate());
    cdrom_set_speed(0);
    cdrom_lock_set(0);
#endif
    int r = 0, k = 0;
    uint64_t cyc = 0;
    for (; k < 512 && psx_mod_read_word(0x800972D4u); k++) {   /* 1/32-vblank chunks until the queue is empty (the drive
                                                          * may keep reading ahead after the last entry) */
        cdrom_lock_lease(C211_LEASE);
        r = psx_cd_lock_pump(cpu, resume_pc, -1, 564480u / 32u);
        if (r < 0) break;
        cyc += (uint64_t)r;
    }
#ifndef CDROM_HAS_C260
    cdrom_lock_set(1);
    cdrom_set_instant_rate(rate);
    cdrom_notify_game_started();
#endif
    cdrom_lock_lease(C211_LEASE);
    s_c260_drains++; s_c260_cyc += cyc;
    if (c260_log_on()) {                                 /* test aid: where the drain's time goes (runtime CD timing ring) */
        uint64_t ts1 = cdrom_timing_total(), lat = 0, gap = 0, big = 0, n = 0, prev = 0;
        for (uint64_t q = ts0; q < ts1; q++) {
            CdTimingPub t;
            if (!cdrom_timing_record(q, &t)) continue;
            if (t.intc_cycle > t.irq_arm_cycle && t.irq_arm_cycle) lat += t.intc_cycle - t.irq_arm_cycle;
            if (prev && t.buffer_cycle > prev) { uint64_t g = t.buffer_cycle - prev; if (g > 40000u) big += g; else gap += g; }
            prev = t.buffer_cycle; n++;
        }
        if (n) fprintf(stdout, "driver.personal: C260 timing %llu sectors: arm->intc %llu, sector->sector %llu (+ %llu in gaps > 40k)\n",
                       (unsigned long long)n, (unsigned long long)(lat / n), (unsigned long long)(gap / n), (unsigned long long)big);
    }
    int busy = psx_mod_read_word(0x800972D4u) != 0;
    if (c260_log_on() || (busy && s_lk_bad++ < 20)) {
        int32_t x, z; c260_pos(&x, &z);
        fprintf(stdout, "driver.personal: C260 drain %s f%u vb %u why %d alf %u sectors %u entries %u cycles %llu chunks %d%s reg %d cell %d,%d dir %d xz %d %d\n",
                what, (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)psx_mod_read_word(0x80095250u), why, (unsigned)alf,
                (unsigned)sl0, (unsigned)qn, (unsigned long long)cyc, k, busy ? " STILL BUSY" : r < 0 ? " refused" : "",
                (int)psx_mod_read_word(0x8009732Cu), (int)psx_mod_read_word(0x80097320u), (int)psx_mod_read_word(0x8009731Cu),
                (int)psx_mod_read_word(0x80097230u), (int)x, (int)z);
    }
    return !busy;
}
/* test aid (CHI_C260_LOG=1): per game step, frames that took >= 4 vblanks; every 600 steps a summary */
static void c260_step_log(void) {
    static uint32_t pvb, pfc, n, gaps, maxgap;
    uint32_t vb = psx_mod_read_word(0x80095250u), fc = psx_mod_read_word(0x800970D8u);
    if (fc == pfc + 1u && pvb) {
        uint32_t g = vb - pvb;
        n++;
        if (g > maxgap) maxgap = g;
        if (g >= 4u) {
            gaps++;
            int32_t x, z; c260_pos(&x, &z);
            fprintf(stdout, "driver.personal: C260 gap f%u vb %u gap %u spool %u left %u alf %u area %d reg %d cell %d,%d xz %d %d\n",
                    (unsigned)fc, (unsigned)vb, (unsigned)g, (unsigned)psx_mod_read_word(0x800972D4u),
                    (unsigned)psx_mod_read_word(0x800971F8u), (unsigned)psx_mod_read_word(0x800969E8u),
                    (int)psx_mod_read_word(0x800972C0u), (int)psx_mod_read_word(0x8009732Cu),
                    (int)psx_mod_read_word(0x80097320u), (int)psx_mod_read_word(0x8009731Cu), (int)x, (int)z);
        }
        if (n % 600u == 0u)
            fprintf(stdout, "driver.personal: C260 summary f%u steps %u gaps>=4 %u max %u drains %llu cycles %llu\n",
                    (unsigned)fc, (unsigned)n, (unsigned)gaps, (unsigned)maxgap, (unsigned long long)s_c260_drains,
                    (unsigned long long)s_c260_cyc);
    }
    pvb = vb; pfc = fc;
}
static int c260_d2(void) { return psx_mod_read_word(0x8009788Cu) == 1u; }
/* C260 with a runtime that has the dense-read knobs (cdrom.h CDROM_HAS_C260, runtime window #68): in the D2 cities the
 * lock's windows run at CHI_C260_RATE sectors per vblank and an accelerated data-ready INT is presented after
 * CHI_C260_PRESENT cycles (default 400; runtime default 5000 = ~5000 of the ~7500 cycles each sector cost in a lock
 * window or a drain), and each game step's window takes CHI_C260_K sectors (default 24 x cd-speed; C211 = 8 x): about
 * the same guest time per step as before, three times the sectors, so area / region loads finish in the background. */
static int c260_present(void) {
    static int r = -1;
    if (r < 0) { const char* e = getenv("CHI_C260_PRESENT"); r = e && *e && atoi(e) >= 0 ? atoi(e) : 400; }
    return r;
}
/* a Pause (CdlPause) issued while the drive still reads ahead waits for Beetle's head-settle time (1.1 M + lba-dependent
 * cycles = 2-5 vblanks at the D2 cities' LBAs); Driver 1's area switch / StartSpooling wait for it with CdSync, so every
 * area switch froze 2-7 vblanks and the next lock windows idled up to 2 vblanks each until it completed. Under the lock
 * (fictional cadence) the cap CHI_C260_PAUSE (default 30000 cycles) applies; authentic reads keep Beetle's time. */
static int c260_pause(void) {
    static int r = -1;
    if (r < 0) { const char* e = getenv("CHI_C260_PAUSE"); r = e && *e && atoi(e) >= 0 ? atoi(e) : 30000; }
    return r;
}
static int s_c260_rt;
static void c260_runtime(int on) {
    int want = on && c260_on() && c260_d2();
    if (want == s_c260_rt) return;
    s_c260_rt = want;
#ifdef CDROM_HAS_C260
    cdrom_lock_set_rate(want ? c260_rate() : 0);
    cdrom_set_data_present_delay(want ? c260_present() : 0);
    cdrom_set_lock_pause_cap(want ? c260_pause() : 0);
#endif
    fprintf(stdout, "driver.personal: C260 dense reads %s\n", want ? "on" : "off");
}
static int c260_k(void) {                                /* 0 = C211's K */
#ifdef CDROM_HAS_C260
    static int k = -1;
    if (!s_c260_rt) return 0;
    if (k < 0) {
        const char* e = getenv("CHI_C260_K");
        int sp = cdrom_get_game_speed();
        k = e && atoi(e) > 0 ? atoi(e) : sp <= 0 ? 64 : 24 * sp;
    }
    return k;
#else
    return 0;
#endif
}
static int s_c260_prof;
static void c260_step(struct CPUState* cpu) {            /* GlobalTimeStep, after the C211 window */
    if (s_c260_prof) {                                   /* test aid: the runtime's Pause counters since the switch */
        static char js[4096]; cdrom_timing_stats_json(js, (int)sizeof js);
        const char* q = strstr(js, "\"pause_count\"");
        fprintf(stdout, "driver.personal: C260 prof pause %.60s lock %d\n", q ? q : "-", cdrom_lock_active());
    }
    if (s_c260_prof) { fprintf(stdout, "driver.personal: C260 prof step vb %u\n", (unsigned)psx_mod_read_word(0x80095250u)); s_c260_prof = 0; }
    if (c260_log_on()) c260_step_log();
    if (!c260_on() || !c260_d2() || !psx_mod_read_word(0x800972D4u)) return;
    int why = 0;
    if (c260_wait_due(&why)) c260_drain(cpu, 0x8001BAC0u, "step", why);
}
/* #119 C374 (crash class, 11.11.): Driver 1's spool queue (0x800A7BA4, 16-byte entries) is NOT circular: its indices
 * (read gp+0x27C / gp+0x280, write gp+0xB40 = 0x800972B0) only go back to 0 when the queue runs EMPTY (0x80034ACC /
 * 0x80034E98 / ...). It has room for 48 entries: entry 48 is the region table 0x800A7EA4 (0x14 per region, LoadRegionData
 * writes both). Driver 1 empties it often (its spool-sync wait holds the game until the reads finish); with the C211 lock
 * (K sectors per game step) + C260 (no wait) the reads can trail the requests for long, and a burst of region loads (M9's
 * end cutscene moving the player / camera: write 34 -> 60 -> 66, runner c351_end) ran the queue into the region table.
 * The reader then took a region-table row as an entry (sectors 0): its countdown went negative and it never stopped: about
 * 1000 sectors went to dest + 0x800 * n, through the plugin's mod memory (0x9F007BE0..) and, past its top 0x9F200000, around
 * into main RAM 0x0..: the kernel's A0 / B0 / C0 stubs, PCB and A0 table were overwritten (CD DMA ch3 from CdGetSector
 * 0x8008160C, write guard on 0xB0) -> trap()'s ReturnFromException ran garbage -> the handler was abandoned with trap's
 * registers (sp on intr.c's stack: C376) -> FAIL-FAST 0x8001BAC0 (C374). Fix: when the queue holds >= CHI_C374_SPOOLQ
 * entries (default 24 = 4 regions) at GlobalTimeStep (after the step's lock window, the same fixed guest point as C260's
 * drain, decided from guest state only = replay-exact), read the pending spool now (C260's dense drain): the queue empties
 * and its indices restart at 0 long before 48. CHI_C374_SPOOL default ON since #119's window (=0 off). Host-only (M8):
 * a PS1 version is an exe patch in LoadRegionData (wait for the spool when spool_write > 24, as Driver 1's own sync does). */
static int c374_spool_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C374_SPOOL"); on = !(e && *e == '0'); }
    return on;
}
/* #119 C376 guard (CHI_C376_GUARD, default ON since #119's window, =0 off; log only): the exe caves in the lower part of intr.c's interrupt stack (R4: C277 /
 * C283 0x80093BC8..0x80093E00, C268X 0x80093E44..0x80093EC4; NOTES '#95 C306') must never change in play. Every 64 game
 * steps their words are hashed against the copy taken at the first step of a level; a change logs the first word that
 * differs (a stack frame or a stray write reached the caves). Measured IRQ-stack bottom: 0x8009417C (NOTES '#119'). */
static int c376_guard_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C376_GUARD"); on = !(e && *e == '0'); }
    return on;
}
static void c376_r4_guard(void) {
    /* #167 C465: + C386's MASS cave 0x80093EC4..0x80093EEC (10 words, exe c386_apply; IMW 0x80093EFC is the plugin's live word) */
    static const uint32_t r[3][2] = { { 0x80093BC8u, 0x80093E00u }, { 0x80093E44u, 0x80093EC4u }, { 0x80093EC4u, 0x80093EECu } };
    static uint32_t s_copy[(0x80093E00u - 0x80093BC8u + 0x80093EC4u - 0x80093E44u + 0x80093EECu - 0x80093EC4u) / 4u];
    static uint32_t s_have_fc = 0xFFFFFFFFu, s_logged;
    if (!c376_guard_on()) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc < s_have_fc || s_have_fc == 0xFFFFFFFFu) {            /* a new level (frame counter restarted): take the copy */
        uint32_t k = 0;
        for (int i = 0; i < 3; i++) for (uint32_t a = r[i][0]; a < r[i][1]; a += 4u) s_copy[k++] = psx_mod_read_word(a);
        s_have_fc = fc;
        return;
    }
    s_have_fc = fc;
    if ((fc & 63u) != 0u || s_logged >= 8u) return;
    uint32_t k = 0;
    for (int i = 0; i < 3; i++) for (uint32_t a = r[i][0]; a < r[i][1]; a += 4u, k++) {
        uint32_t w = psx_mod_read_word(a);
        if (w != s_copy[k]) {
            fprintf(stdout, "driver.personal: C376 R4 cave word %08X changed %08X -> %08X at frame %u (stack / stray write)\n",
                    (unsigned)a, (unsigned)s_copy[k], (unsigned)w, (unsigned)fc);
            s_copy[k] = w; s_logged++;
            return;
        }
    }
}
static void c374_spool_guard(struct CPUState* cpu) {
    c376_r4_guard();
    if (!c374_spool_on()) return;
    static int lim = 0;
    if (!lim) { const char* e = getenv("CHI_C374_SPOOLQ"); lim = e && atoi(e) > 0 && atoi(e) < 48 ? atoi(e) : 24; }
    uint32_t qw = psx_mod_read_word(0x800972B0u), qr = psx_mod_read_word(0x800969ECu);
    static uint32_t s_max = 0;
    if (qw > s_max && qw < 1000u) {
        s_max = qw;
        if (qw >= 40u)
            fprintf(stdout, "driver.personal: C374 spool queue reached %u entries (read %u) at frame %u\n", (unsigned)qw,
                    (unsigned)qr, (unsigned)psx_mod_read_word(0x800970D8u));
    }
    if (qw < (uint32_t)lim || !psx_mod_read_word(0x800972D4u)) return;
    int ok = c260_drain(cpu, 0x8001BAC0u, "queue", 4);
    static int s_n = 0;
    if (s_n++ < 20)
        fprintf(stdout, "driver.personal: C374 spool queue %u (read %u) at frame %u -> drained%s, now %u\n", (unsigned)qw,
                (unsigned)qr, (unsigned)psx_mod_read_word(0x800970D8u), ok ? "" : " (STILL BUSY)",
                (unsigned)psx_mod_read_word(0x800972B0u));
}

/* C260 test aid: one line per spool-sync wait (the loop's first VSync) */
static void c260_wait_log(void) {
    static uint32_t pf = 0xFFFFFFFFu;
    uint32_t f = psx_mod_read_word(0x800970D8u);
    if (f != pf) {
        int why = 0; int32_t x, z; c260_pos(&x, &z);
        c260_wait_due(&why);
        fprintf(stdout, "driver.personal: C260 WAIT f%u vb %u why %d spool %u left %u alf %u area %d reg %d cell %d,%d dir %d xz %d %d\n",
                (unsigned)f, (unsigned)psx_mod_read_word(0x80095250u), why, (unsigned)psx_mod_read_word(0x800972D4u),
                (unsigned)psx_mod_read_word(0x800971F8u), (unsigned)psx_mod_read_word(0x800969E8u),
                (int)psx_mod_read_word(0x800972C0u), (int)psx_mod_read_word(0x8009732Cu),
                (int)psx_mod_read_word(0x80097320u), (int)psx_mod_read_word(0x8009731Cu),
                (int)psx_mod_read_word(0x80097230u), (int)x, (int)z);
    }
    pf = f;
}
static int s_c260_prof;                                   /* C260 test aid: VSync callers in an area-switch frame */
static void c211_lock_area_entry(struct CPUState* cpu, uint32_t address) {   /* LoadInAreaTSets: spool idle first */
    (void)address;
    if (c260_log_on()) { s_c260_prof = 1; fprintf(stdout, "driver.personal: C260 prof switch f%u vb %u spool %u lock %d\n", (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)psx_mod_read_word(0x80095250u), (unsigned)psx_mod_read_word(0x800972D4u), cdrom_lock_active()); }
    if (!s_lk || !cdrom_lock_active() || !psx_mod_read_word(0x800972D4u)) return;
    if (c260_on() && c260_d2()) { c260_drain(cpu, 0x80033B10u, "area-switch", 0); return; }   /* C260: dense */
    uint32_t sl0 = psx_mod_read_word(0x800971F8u);
    int r = psx_cd_lock_pump(cpu, 0x80033B10u, -1, 8u * 564480u);
    /* #40: the window can end between two queue entries (drive idle, spool still busy; seen once with CHI_C211_K=2): pump
     * again until the queue is empty (bounded) */
    for (int k = 0; k < 16 && r >= 0 && psx_mod_read_word(0x800972D4u); k++) r = psx_cd_lock_pump(cpu, 0x80033B10u, -1, 8u * 564480u);
    if (psx_mod_read_word(0x800972D4u)) {                /* spool still busy: should not happen (log it) */
        if (s_lk_bad++ < 20) fprintf(stdout, "driver.personal: C211 lock area switch: spool still busy after the window (%d)\n", r);
    } else if (s_lk_n++ < 40)
        fprintf(stdout, "driver.personal: C211 lock area switch at frame %u: pending spool finished first (%u sectors left)\n",
                (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)sl0);
}
/* VSync entry: Driver 1's spool-sync wait = unlimited window; the pause menu renews the hold; any other VSync closes
 * an unlimited window */
static int c211_lock_vsync(struct CPUState* cpu) {
    if (!s_lk) return 0;
    uint32_t ra = cpu->gpr[31];
    if (ra == 0x800335ACu) {
        if (c260_log_on()) c260_wait_log();
        if (c260_on() && c260_d2() && psx_mod_read_word(0x800972D4u)) {   /* C260 fallback: read it all now, densely */
            c260_drain(cpu, 0x80079B00u, "wait", 0);
            cdrom_lock_lease(C211_LEASE);
            return 1;
        }
        if (psx_mod_read_word(0x800972D4u)) cdrom_lock_credit_set(-1);
        cdrom_lock_lease(C211_LEASE);
        if (s_lk_n++ < 40)
            fprintf(stdout, "driver.personal: C211 lock spool-sync wait at frame %u vb %u (sectors left %u)\n",
                    (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)psx_mod_read_word(0x80095250u),
                    (unsigned)psx_mod_read_word(0x800971F8u));
        return 1;
    }
    if (cdrom_lock_credit_get() < 0) cdrom_lock_credit_set(0);
    /* #40: the pause menu (FUN_8006C964) and Driver 1's other in-level menus draw their frames through FUN_80025C04 (no game
     * step; its VSync(0) returns to 0x80025C38): that VSync renews the hold, so a load pending at the pause stays where it
     * was however long the pause lasts (the replay has no pause). Busy spool waits (StartSpooling while paused, restart /
     * quit 0x80033AF8) call no VSync: the lease lapses there after 20 vblanks and the drive runs as before; Driver 1's
     * spool-sync wait keeps its unlimited window (above). */
    if (ra == 0x80025C38u && cdrom_lock_active()) {
        cdrom_lock_lease(C211_LEASE);
        static uint32_t pf = 0xFFFFFFFFu; static int pn;
        uint32_t f = psx_mod_read_word(0x800970D8u);
        if (f != pf && pn++ < 40) { pf = f; fprintf(stdout, "driver.personal: C211 lock held in the pause at frame %u (VSync %08x, spool %u)\n",
                                                   (unsigned)f, (unsigned)ra, (unsigned)psx_mod_read_word(0x800972D4u)); }
        static uint32_t hb;                              /* test aid (CHI_C211_SLOG=1): the menu still draws frames */
        static int sl = -1;
        if (sl < 0) { const char* e = getenv("CHI_C211_SLOG"); sl = e && *e == '1'; }
        if (sl && ++hb % 300u == 0u) fprintf(stdout, "driver.personal: C211 lock menu frames %u at frame %u\n", (unsigned)hb, (unsigned)f);
    }
    static uint32_t seen[16]; static int ns;             /* test aid: VSync callers while the lock holds (pause menu?) */
    if (cdrom_lock_active() && ra != 0x8002425Cu && ns < 16) {
        int k = 0; while (k < ns && seen[k] != ra) k++;
        if (k == ns) { seen[ns++] = ra; fprintf(stdout, "driver.personal: C211 lock VSync caller %08x at frame %u\n", (unsigned)ra, (unsigned)psx_mod_read_word(0x800970D8u)); }
    }
    return 1;
}

/* C260: Driver 1's spool-sync wait and the pause menu's VSync reach c211_lock_vsync only through the extra-draw hook;
 * with Extra draw off (Uncap only / classic settings in a D2 city) the lock's lease lapsed in the wait (20 vblanks,
 * then the authentic drive) and the pause hold never ran. With CHI_C260=1 this hook gives them the same handling. */
static void c260_vsync_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (s_c260_prof && c260_log_on() && s_c260_prof++ < 40)
        fprintf(stdout, "driver.personal: C260 prof vsync ra %08x vb %u cmd %02x resp %02x lock %d credit %d reading %d quiet %d\n", (unsigned)cpu->gpr[31], (unsigned)psx_mod_read_word(0x80095250u), (unsigned)psx_mod_read_byte(0x800952C5u), (unsigned)psx_mod_read_byte(0x80095584u), cdrom_lock_active(), cdrom_lock_credit_get(), cdrom_lock_reading(), cdrom_lock_quiet());
    if (s_c212_xd || !s_lk) return;                      /* the extra-draw hook handles it */
    if (cpu->gpr[31] == 0x800335ACu && c260_log_on()) c260_wait_log();
    if (c260_on() && c260_d2()) c211_lock_vsync(cpu);
}

/* C211 test aid CHI_C211_SLOG=1: every spawn-picker call (FUN_80016B24) and spawn finish (FUN_8001B720 from the spawn,
 * ra 0x80015FAC): frame, args, the spawn table, the new car's record */
static void c211_spawn_log_entry(struct CPUState* cpu, uint32_t address) {
    static int sl = -1;
    if (sl < 0) { const char* e = getenv("CHI_C211_SLOG"); sl = e && *e == '1'; }
    if (!sl) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (address == 0x80016B24u) {
        char b[200]; int k = snprintf(b, sizeof b, "driver.personal: C211P f%u ra %08x a %x %x %x %x sp ", (unsigned)fc,
                                      (unsigned)cpu->gpr[31], (unsigned)cpu->gpr[4], (unsigned)cpu->gpr[5], (unsigned)cpu->gpr[6], (unsigned)cpu->gpr[7]);
        for (uint32_t i = 0; i < 16u; i++) k += snprintf(b + k, sizeof b - (size_t)k, "%x", (unsigned)psx_mod_read_byte(0x800932B8u + i) & 15u);
        fprintf(stdout, "%s\n", b);
    } else if (cpu->gpr[31] == 0x80015FACu) {
        uint32_t car = cpu->gpr[4], id = psx_mod_read_byte(car);
        uint32_t rec = id >= 1u && id <= 24u ? 0x80098950u + 0x50u * (id - 1u) : 0u;
        fprintf(stdout, "driver.personal: C211N f%u car %u rec %08x %08x pos %d %d %d\n", (unsigned)fc, (unsigned)id,
                rec ? (unsigned)psx_mod_read_word(rec) : 0u, rec ? (unsigned)psx_mod_read_word(rec + 0x10u) : 0u,
                (int)psx_mod_read_word(car + 0x18u), (int)psx_mod_read_word(car + 0x1Cu), (int)psx_mod_read_word(car + 0x20u));
    }
}
static void c211_step_entry(struct CPUState* cpu, uint32_t address) {   /* GlobalTimeStep: this frame's seed */
    (void)address;
    if (s_lk || c211_lock_on()) c211_lock_step(cpu);
    c211_spool_log();
    if (!c211_on()) return;
    if (!s_c211_mem) s_c211_mem = psx_mod_alloc_guest_memory(16u, 16u);
    if (!s_c211_mem) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u), mark = psx_mod_read_word(s_c211_mem + 4u);
    int restart = psx_mod_read_word(s_c211_mem + 8u) != 0x31313243u || fc < mark;
    if (restart) psx_mod_write_word(s_c211_mem, psx_mod_read_word(0x80009010u));   /* base */
    psx_mod_write_word(s_c211_mem + 4u, fc);
    psx_mod_write_word(s_c211_mem + 8u, 0x31313243u);     /* "C211" */
    uint32_t x = psx_mod_read_word(s_c211_mem) ^ (fc * 0x9E3779B9u);
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15;         /* mix, then Driver 1's LCG takes over within the step */
    psx_mod_write_word(0x80009010u, x);
    static int lg = -1;                                   /* test aid: the step's seed per frame (CHI_C211_LOG=1) */
    if (lg < 0) { const char* e = getenv("CHI_C211_LOG"); lg = e && *e == '1'; }
    if (lg) fprintf(stdout, "driver.personal: C211A f%u seed %08x%s\n", (unsigned)fc, (unsigned)x, restart ? " restart" : "");
}

static uint32_t s_xd_pvs, s_xd_list, s_xd_pb0, s_xd_pb1;
/* C217 test aid CHI_C217_LOG=1: per game frame, the objects of Extra draw's object list (drawn by world_renderer this
 * frame = cell stamp 0x8009707C) whose offset from the camera (0x8008A8F0) leaves the GTE's 16-bit range on a world axis
 * (|dx| or |dz| > 32767: Driver 1 loads it into IR1..3 and the value wraps by 65536) or whose camera depth passes 32767
 * (lcir's IR3 saturates); the wrapped ones landing near the camera plane (wrapped depth -3000..6000) counted apart.
 * One line per 60 game frames. */
static void c217_log_frame(void) {
    static int lg = -1;
    if (lg < 0) { const char* e = getenv("CHI_C217_LOG"); lg = e && *e == '1'; }
    if (!lg || !s_xd_list || s_xd_list == 0xFFFFFFFFu) return;
    static uint32_t last_fc, nf, n, nw, nnear, nsat, maxd;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == last_fc) return;
    last_fc = fc;
    uint8_t st = psx_mod_read_byte(0x8009707Cu);
    int32_t cx = (int32_t)psx_mod_read_word(0x8008A8F0u), cy = (int32_t)psx_mod_read_word(0x8008A8F4u),
            cz = (int32_t)psx_mod_read_word(0x8008A8F8u);
    int32_t m[9];
    for (int i = 0; i < 9; i++) m[i] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * (uint32_t)i);
    nf++;
    static uint32_t mem;                                   /* live words for the runner: "C217", frame, near, wrapped */
    if (!mem) { mem = psx_mod_alloc_guest_memory(16u, 16u); fprintf(stdout, "driver.personal: C217 live words at 0x%08X\n", (unsigned)mem); }
    uint32_t n0 = nw, nn0 = nnear;
    for (uint32_t i = 0; i < 4096u; i++) {
        uint32_t p = psx_mod_read_word(s_xd_list + 4u * i);
        if (!p) break;
        p = 0x80000000u | (p & 0x1FFFFFu);
        if (psx_mod_read_byte(p + 12u) != st) break;      /* past this frame's entries */
        int32_t dx = (int32_t)psx_mod_read_word(p) - cx, dy = (int32_t)psx_mod_read_word(p + 4u) - cy,
                dz = (int32_t)psx_mod_read_word(p + 8u) - cz;
        n++;
        int32_t z = (m[6] * dx + m[7] * dy + m[8] * dz) >> 12;
        if (z > 32767) nsat++;
        uint32_t ad = (uint32_t)(dx < 0 ? -dx : dx) > (uint32_t)(dz < 0 ? -dz : dz) ? (uint32_t)(dx < 0 ? -dx : dx) : (uint32_t)(dz < 0 ? -dz : dz);
        if (ad > maxd) maxd = ad;
        if (dx > 32767 || dx < -32768 || dz > 32767 || dz < -32768) {
            nw++;
            int32_t wx = (int16_t)dx, wy = (int16_t)dy, wz = (int16_t)dz;
            int32_t zw = (m[6] * wx + m[7] * wy + m[8] * wz) >> 12;
            if (zw > -3000 && zw < 6000) nnear++;
        }
    }
    if (mem) { psx_mod_write_word(mem, 0x37313243u); psx_mod_write_word(mem + 4u, fc);
               psx_mod_write_word(mem + 8u, nnear - nn0); psx_mod_write_word(mem + 12u, nw - n0); }
    if (nf >= 60u) {
        fprintf(stdout, "driver.personal: C217 %u frames: %u objects, %u wrapped (%u land near the camera plane), %u deeper than 32767, max axis offset %u\n",
                (unsigned)nf, (unsigned)n, (unsigned)nw, (unsigned)nnear, (unsigned)nsat, (unsigned)maxd);
        fflush(stdout);
        nf = n = nw = nnear = nsat = maxd = 0;
    }
}
/* C217 (Infrastructure #46 07.11., user probe 42: "with the far distance mod sprites pop into the picture ... in front of
 * the camera"). Driver 1 positions each map object by loading its offset from the camera into the GTE's 16-bit IR1..3;
 * past +-32767 on a world axis the value wraps by 65536. Driver 1's 19 x 19 window (|offset| <= 30000) never got there,
 * Extra draw's 27 x 27 does: ~40 % of the objects drawn per frame in a New York drive were wrapped, most behind the camera
 * (not seen), some at the camera plane (pieces of buildings / trees in front of the car for a frame). exe c217_patches:
 * cull_objects rejects an object whose x / z offset leaves -32768..32767 while the zero-block mask XWRAP 0x800939C0 is
 * set; this plugin sets it while Extra draw owns the window words (0 = Driver 1's result). Driver 2 keeps its map
 * vectors in 16 bits the same way (DrawMapPSX). Default ON since 07.11. (NY / Chicago drives: 0 wrapped objects, start view
 * unchanged, c190 Chicago replay exact); CHI_C217=0 = off. Test aid CHI_C217_CODE=1:
 * the patched cull_objects words written into RAM at the level start (runs interpreted) for an exe without them. */
#define C217_XWRAP 0x800939C0u
static int c217_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C217"); v = !(e && *e == '0'); }
    return v;
}
static void c217_vblank(int xd) {
    uint32_t want = xd && c217_on() ? 0xFFFFFFFFu : 0u;
    if (psx_mod_read_word(C217_XWRAP) != want) psx_mod_write_word(C217_XWRAP, want);
    static int code = -1;
    if (code < 0) { const char* e = getenv("CHI_C217_CODE"); code = e && *e == '1'; }
    if (code != 1 || !psx_mod_game_started()) return;
    static const uint32_t w[38] = {
        0x8C880000u, 0x8C890004u, 0x8C8A0008u, 0x484BA800u, 0x484CB000u, 0x484DB800u, 0x010B5822u, 0x012C6022u, 0x014D6822u,
        0x000B2043u, 0x000C3043u, 0x000D3843u, 0x48844800u, 0x48865000u, 0x48875800u, 0x3C18000Au, 0x4A4BE012u, 0x8F185E30u,
        0x8F99D250u, 0x248E4000u, 0x24EF4000u, 0x01CF7025u, 0x000E73C2u, 0x01D97024u, 0x00052843u, 0x03052823u, 0x4804C800u,
        0x4806D000u, 0x0085102Au, 0x00C5082Au, 0x00411025u, 0x4804D800u, 0x004E1025u, 0x0085082Au, 0x00411025u, 0x0002102Bu,
        0x03E00008u, 0x00021023u };
    if (psx_mod_read_word(0x8002C5F0u + 4u * 18u) == w[18]) return;   /* already there (exe or an earlier write) */
    if (psx_mod_read_word(0x8002C5F0u) != w[0] || psx_mod_read_word(0x8002C680u) != 0x03E00008u) return;
    for (uint32_t i = 0; i < 38u; i++) psx_mod_write_code_word(0x8002C5F0u + 4u * i, w[i]);
    fprintf(stdout, "driver.personal: C217 test aid: cull_objects words written into RAM (interpreted)\n");
}
/* C679 DEPTH (Infrastructure #235, 26.11., user probe 61: 'with Extra draw some things appear too early / too late, stretch, or
 * move with the camera'): every object that cull_objects 0x8002C5F0 lets through is drawn from the SATURATED GTE IR (world_renderer
 * 16-bit path, glows / flares FUN_8002C564, specials, car / ped drawers; C217's 'left' note). Extra draw's 27 x 27 window puts
 * objects at camera depth 32767..46000 on diagonals while each axis offset stays inside C217's 16-bit cut: such an object is drawn
 * at depth 32767 = nearer / bigger than it is and sliding with the view (Chicago path k00: a grey block floating over the park).
 * Only plain buildings with FARW (C283 / C546, entered at +4, not through this entry) and trees (C610) were handled. CHI_C679_DEPTH=1
 * (runtime, default OFF; only while Extra draw owns the window = XWRAP set): an object whose centre lies deeper than CHI_C679_ZCUT
 * (32000) gets radius a1 = -0x7FFFFFF0 at the cull_objects entry = its frustum test fails, Driver 1's own 'culled' (-1). It appears
 * when its true depth fits, the C610 rule for every class. Driver 1 / Extra draw off: nothing. Host-only (M8: a depth term in the
 * same cull_objects rewrite as C217, ~6 words). */
/* #264 (28.11., user probe 62: far trees / structures slide with the camera): CHI_C679_DEPTH=2 = the same cut by the HORIZONTAL
 * distance from the camera (dx^2 + dz^2 > CHI_C679_ZCUT^2) instead of the view depth: a non-building object appears / disappears
 * whole at one stable distance whatever the view direction (inside 32000 its depth <= 32000 and any on-screen part stays inside
 * the GTE's 16-bit IR: no saturation). '1' = #235's depth rule. Host-only (M8: ~10 words in C217's cull_objects rewrite). */
static int c679_depth_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C679_DEPTH"); v = e && (*e == '1' || *e == '2') ? *e - '0' : 0; } return v; }
static uint32_t s_c679_cut;
/* C678 r2 (Infrastructure #235, Strategy Q1 26.11.): another car the chase camera sits in / on (user 200010: the police car under
 * the camera) is cut by the near plane into dark wedges that expose the glows / pools behind it. With CHI_C678=1 DrawCar's own
 * cull call (0x8003A9D8, ra 0x8003A9E0; a0 = the car's x, -y, z) fails for a car other than car 0 when the camera lies inside
 * its box in car space (|x| < CHI_C678_BX 450, |z| < _BZ 800, from _BYD 300 below to _BYU 1100 above its centre; draw matrix
 * 0x800AF6A0 + 32 x car): DrawCar then returns before body, lights, pools (Driver 1's own culled path, as off screen).
 * Host-only (M8: the same box test before DrawCar's cull call, ~25 words). */
/* C712 (Infrastructure #262 28.11., user probe 62: no cars at all, traffic + the parked own car): r2 above read the draw matrix
 * 0x800AF6A0 + 32 x car, but DrawCar FUN_8003A698 writes it only AFTER this cull call passes. On a fresh level it is zero ->
 * local 0 0 0 = 'camera inside' -> culled -> never written -> every car but car 0 hidden for good (#235's gates had cars
 * drawn before the hide was on). CHI_C712=1 (runtime, default OFF): the box test uses the matrix DrawCar is about to write,
 * built from the car record (+4..+0x14: ~w0, w1 ^ 0xFFFF, w2, ~w3, w4 ^ 0xFFFF; MINIS >> 2); an all-zero orientation never
 * hides. Runner check: c712_cars (fresh zeroed table, in the car + on foot). */
/* C720 (Infrastructure #270 28.11., user probe 64 snapshot 223138: 'cars really close to the camera that I pass are not
 * drawn, there's supposed to be a car next to me'): C678's box (450 x 800 half, 1100 above the origin) is ~2.4 x a car's
 * width, 1.5 x its length and reaches 1100 up, so a car BESIDE / just in front of the chase camera counted as 'camera
 * inside' (user RAM: cop car 6, 915 from the camera, camera at car-space x -171 / 302 above / z 642 = 120 past its
 * bumper, outside the body -> hidden). CHI_C720=1 (runtime, default OFF; within CHI_C678=1) = Driver 2's own rule
 * (REDRIVER2 cars.c DrawCar: return when the camera lies inside the car's oBox; handling.c initOBox: oBox = the model's
 * colBox half sizes centred on the body): the camera is inside only when |x| < half width, |z - cz| < half length and
 * it is between the road and the roof in the car's own frame (record matrix, as C712; never the stale draw matrix). Sizes =
 * the box words the engine already uses for the car (car-car box: CBXT[model] {hx, hz, cz} models 1-4, the special SPBX /
 * SPBZ / SPBO, a car Tanner left CBXT[0] / PBX / PBZ; zero = Driver 1's 186 x 520); road = the model's rest height (COS
 * row + 66, the C232 rule), roof = max(rest height, CHI_C720_TOP 200) above the origin (car meshes: Driver 1 roofs 89-190,
 * Driver 2 cars 112-195, buses 230-270 with rest heights >= 330); MINIS: the words are already / 4 (C252), the rest / 4.
 * CHI_C720_M = margin added to every half size (default 0 = Driver 2 exact). The light fade of C678 (driver_chicago.c)
 * is unchanged. Host-only (M8: the same ~35-word box test before DrawCar's cull call, words already in the zero block). */
static int c720_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C720"); v = e && *e == '1'; } return v; }
static void c720_box(uint32_t cb, int minis, int32_t* hx, int32_t* hy, int32_t* hz, int32_t* cz) {
    uint32_t m = psx_mod_read_byte(cb + 2u) & 7u;
    int32_t w = 0, l = 0, c = 0;
    if (m >= 1u && m <= 4u) {
        w = (int16_t)psx_mod_read_half(0x80093770u + 8u * m); l = (int16_t)psx_mod_read_half(0x80093772u + 8u * m);
        c = (int16_t)psx_mod_read_half(0x80093774u + 8u * m);
    } else if (m == 5u) {
        w = (int32_t)psx_mod_read_word(0x800933ACu); l = (int32_t)(psx_mod_read_word(0x800933B0u) & 0xFFFFu);
        c = -(int32_t)psx_mod_read_word(0x800933B4u); if (minis) c /= 4;
    } else if (m == 0u) {
        w = (int16_t)psx_mod_read_half(0x80093770u); l = (int16_t)psx_mod_read_half(0x80093772u);
        c = (int16_t)psx_mod_read_half(0x80093774u);
        if (w <= 0) { w = (int32_t)psx_mod_read_word(0x80093384u); l = (int32_t)psx_mod_read_word(0x80093388u); }
    }
    int32_t lo = minis ? 4 : 40, hi = minis ? 400 : 1600;
    *hx = w > lo && w < hi ? w : (minis ? 186 / 4 : 186);
    *hz = l > lo && l < 2 * hi ? l : (minis ? 520 / 4 : 520);
    *cz = c > -hi / 2 && c < hi / 2 ? c : 0;
    int32_t r = (int16_t)psx_mod_read_half(0x800A0E20u + 100u * m + 66u);
    if (r < 0) r = -r;
    if (r < 90 || r > 800) r = r > 800 ? 800 : 90;
    *hy = minis ? r / 4 : r;
}
static int c712_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C712"); v = e && *e == '1'; } return v; }
static int c678_hide_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C678"); v = e && *e == '1'; } return v; }
static uint32_t s_c678_hidden;
static int c678_envi(const char* n, int d) { const char* e = getenv(n); return e && *e ? atoi(e) : d; }
static void c678_hide(struct CPUState* cpu) {
    uint32_t o = cpu->gpr[4];
    if (o < 0x80000000u || o >= 0x80200000u) return;
    int32_t ox = (int32_t)psx_mod_read_word(o), oz = (int32_t)psx_mod_read_word(o + 8u);
    for (uint32_t k = 1u; k < 25u; k++) {
        uint32_t cb = 0x8009B0A4u + 0x18Cu * k;
        if ((int32_t)psx_mod_read_word(cb + 0xC8u) != ox || (int32_t)psx_mod_read_word(cb + 0xD0u) != oz) continue;
        static int bx = -1, bz, byd, byu;
        if (bx < 0) { bx = c678_envi("CHI_C678_BX", 450); bz = c678_envi("CHI_C678_BZ", 800); byd = c678_envi("CHI_C678_BYD", 300); byu = c678_envi("CHI_C678_BYU", 1100); }
        int64_t v[3], l[3];
        for (uint32_t i = 0; i < 3u; i++) v[i] = (int64_t)(int32_t)psx_mod_read_word(0x8008A8F0u + 4u * i) - (int32_t)psx_mod_read_word(o + 4u * i);
        int16_t mm[9];
        if (c720_on()) {                 /* C720: Driver 2's oBox rule with the car's real box, record matrix unscaled */
            uint32_t w[5];
            for (uint32_t i = 0; i < 5u; i++) w[i] = psx_mod_read_word(cb + 4u + 4u * i);
            w[0] = ~w[0]; w[1] ^= 0xFFFFu; w[3] = ~w[3]; w[4] ^= 0xFFFFu;
            int nz = 0;
            for (uint32_t i = 0; i < 9u; i++) { mm[i] = (int16_t)(w[i >> 1] >> (16u * (i & 1u))); nz |= mm[i]; }
            if (!nz) return;             /* no orientation (unused slot): never hide */
            int minis = psx_mod_read_word(0x8009D8E0u) != 0u;
            int32_t hx, hy, hz, cz;
            c720_box(cb, minis, &hx, &hy, &hz, &cz);
            static int mg = -1000000, top;
            if (mg == -1000000) { mg = c678_envi("CHI_C720_M", 0); top = c678_envi("CHI_C720_TOP", 200); }
            int32_t hyt = hy > (minis ? top / 4 : top) ? hy : (minis ? top / 4 : top);   /* roof (y up = negative) */
            hx += mg; hy += mg; hz += mg; hyt += mg;
            for (uint32_t j = 0; j < 3u; j++) {
                int64_t a = 0;
                for (uint32_t i = 0; i < 3u; i++) a += (int64_t)mm[3u * i + j] * v[i];
                l[j] = a >> 12;      /* real world units in the car's frame (the matrix is a pure rotation here) */
            }
            if (l[0] > -hx && l[0] < hx && l[2] - cz > -hz && l[2] - cz < hz && l[1] > -hyt && l[1] < hy) {
                cpu->gpr[5] = (uint32_t)-0x7FFFFFF0;
                uint32_t c720_n = ++s_c678_hidden;
                if ((c720_n & (c720_n - 1u)) == 0u)
                    fprintf(stdout, "driver.personal: C720 car %u hidden (camera inside its body: local %d %d %d, box x %d y -%d..%d z %d cz %d): %u\n",
                            (unsigned)k, (int)l[0], (int)l[1], (int)l[2], (int)hx, (int)hyt, (int)hy, (int)hz, (int)cz, s_c678_hidden);
            }
            return;
        }
        if (c712_on()) {                 /* C712: DrawCar's own matrix, built from the car record as DrawCar does */
            uint32_t w[5];
            for (uint32_t i = 0; i < 5u; i++) w[i] = psx_mod_read_word(cb + 4u + 4u * i);
            w[0] = ~w[0]; w[1] ^= 0xFFFFu; w[3] = ~w[3]; w[4] ^= 0xFFFFu;
            int nz = 0;
            for (uint32_t i = 0; i < 9u; i++) { mm[i] = (int16_t)(w[i >> 1] >> (16u * (i & 1u))); nz |= mm[i]; }
            if (!nz) return;             /* no orientation (unused slot): never hide */
            if (psx_mod_read_word(0x8009D8E0u) != 0u)
                for (uint32_t i = 0; i < 9u; i++) mm[i] = (int16_t)(mm[i] >> 2);   /* MINIS, as DrawCar shifts it */
        } else {
            uint32_t mb = 0x800AF6A0u + 32u * k;
            for (uint32_t i = 0; i < 9u; i++) mm[i] = (int16_t)psx_mod_read_half(mb + 2u * i);
        }
        for (uint32_t j = 0; j < 3u; j++) {
            int64_t a = 0;
            for (uint32_t i = 0; i < 3u; i++) a += (int64_t)mm[3u * i + j] * v[i];
            l[j] = a >> 12;
        }
        if (l[0] > -bx && l[0] < bx && l[2] > -bz && l[2] < bz && l[1] > -byu && l[1] < byd) {
            cpu->gpr[5] = (uint32_t)-0x7FFFFFF0;
            uint32_t c678_n = ++s_c678_hidden;          /* #247: was '++s & (s - 1)' in one expression (unsequenced) */
            if ((c678_n & (c678_n - 1u)) == 0u)
                fprintf(stdout, "driver.personal: C678 car %u hidden (camera inside: local %d %d %d): %u\n", (unsigned)k, (int)l[0], (int)l[1], (int)l[2], s_c678_hidden);
        }
        return;
    }
}
static void c679_cull_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (cpu->gpr[31] == 0x8003A9E0u && c678_hide_on()) c678_hide(cpu);
    if (!c679_depth_on() || psx_mod_read_word(C217_XWRAP) != 0xFFFFFFFFu) return;

    uint32_t o = cpu->gpr[4];
    if (o < 0x80000000u || o >= 0x80200000u) return;
    static int32_t zcut = -1;
    if (zcut < 0) { const char* e = getenv("CHI_C679_ZCUT"); zcut = e && *e ? atoi(e) : 32000; }
    if (c679_depth_on() == 2) {          /* #264: horizontal distance (stable whatever the view direction) */
        int64_t dx = (int64_t)(int32_t)psx_mod_read_word(o) - (int32_t)psx_mod_read_word(0x8008A8F0u);
        int64_t dz = (int64_t)(int32_t)psx_mod_read_word(o + 8u) - (int32_t)psx_mod_read_word(0x8008A8F8u);
        if (dx * dx + dz * dz <= (int64_t)zcut * zcut) return;
    } else {
        int64_t z = 0;
        for (uint32_t i = 0; i < 3u; i++)
            z += (int64_t)(int16_t)psx_mod_read_half(0x800BBE84u + 12u + 2u * i) *
                 ((int32_t)psx_mod_read_word(o + 4u * i) - (int32_t)psx_mod_read_word(0x8008A8F0u + 4u * i));
        if ((z >> 12) <= zcut) return;
    }
    cpu->gpr[5] = (uint32_t)-0x7FFFFFF0;
    s_c679_cut++;
}
static void c679_log_vblank(void) {
    static uint32_t last, vb;
    if (++vb % 600u == 0u && s_c679_cut != last) {
        fprintf(stdout, "driver.personal: C679 depth cut: %u objects past the 16-bit depth so far\n", s_c679_cut);
        last = s_c679_cut;
    }
}
/* C610 (Infrastructure #200, user probe 56 F23: 'with the far-distance draw on, trees / hills / objects appear already spawned but
 * stretch with the view until they reach their normal distance'): draw_trees 0x8002C6DC rotates a sprite object's camera offset
 * with MVMVA and loads the SATURATED IR1..3 into TR (0x8002C700..0x8002C734). Extra draw's 27 x 27 window lets objects reach a
 * camera depth past 32767 (diagonal offsets inside C217's 16-bit axis cut): IR3 sticks at 32767, so such a tree is drawn at
 * depth 32767 with its true lateral offset = too close / too big and sliding with the view until its real depth drops under
 * 32767 (the 'stretch'). Driver 1's 19 x 19 window never got there. CHI_C610=1 (runtime, default OFF): while Extra draw owns the
 * window in a Driver 2 city (FARW 0x800939E8 = 1), draw_trees' near test (0x8002C714..20: z - 100 > 0) becomes 101 <= z <= 32766
 * (addiu at, t4, -101 / sltiu at, at, 32666 / bne at, zero / nop): a saturated tree is not drawn until its real depth fits,
 * then exactly as before. Driver 1's words otherwise (code words, psx_mod_write_code_word). Buildings / hills take C283's exact
 * FAR path (exe CHI_C546_EXE). Host-only switch of 4 code words (M8 list: the same 4 words as an exe group later). */
static void c610_vblank(int xd) {
    static int on = -1, d1c = -1;
    if (on < 0) { const char* e = getenv("CHI_C610"); on = e && *e == '1'; }
    if (d1c < 0) { const char* e = getenv("CHI_C610_D1"); d1c = e && *e == '1'; }   /* #200 r2 (Strategy Q1): Driver 1 cities too */
    if (!on && !d1c) return;
    static const uint32_t d1[4] = { 0x24010064u, 0x01810822u, 0x1C200004u, 0x00000000u };   /* Driver 1 */
    static const uint32_t nw[4] = { 0x2581FF9Bu, 0x2C217F9Au, 0x14200004u, 0x00000000u };   /* C610 range test */
    /* Driver 2 city = FARW 1 (CHI_C610); CHI_C610_D1=1: any city while Extra draw (our Pro feature) owns the window - classic /
     * Extra draw off keep Driver 1's words byte for byte */
    int d2c = psx_mod_read_word(0x800939E8u) == 1u;
    int want = xd && ((on && d2c) || (d1c && !d2c));
    const uint32_t* from = want ? d1 : nw; const uint32_t* to = want ? nw : d1;
    if (psx_mod_read_word(0x8002C714u) != from[0] || psx_mod_read_word(0x8002C71Cu) != from[2]) return;   /* already / not ours */
    if (psx_mod_read_word(0x8002C718u) != from[1]) return;
    for (uint32_t i = 0; i < 3u; i++) psx_mod_write_code_word(0x8002C714u + 4u * i, to[i]);
    fprintf(stdout, "driver.personal: C610 draw_trees depth test %s\n", want ? (d2c ? "on (Extra draw, Driver 2 city)" : "on (Extra draw, Driver 1 city)") : "off (Driver 1 words)");
}
/* C887 (Infrastructure #360, 16.12., user probe 80 SF Survival 191956 / 192001: 'empty gaps in between the street, basically
 * not being connected for what is considered far distance (in the mod) and its normal distance render'): with Extra draw the
 * ground and road TILES stopped at a camera axis offset of 32767 (C217's 16-bit cut: Driver 1's tile transform 0x8002680C /
 * 0x80026794 loads the object - camera offset into the GTE's 16-bit IR and reads the SATURATED IR back as the translation)
 * while plain buildings / hills / hedges take C283 / C546's halved-offset FAR path out to the window edge (39-42k): from a
 * raised view the street ended in a straight line ~33k ahead with sky dome between it and the far objects. CHI_C887=1 (runtime,
 * default OFF; only while Extra draw owns the window = XWRAP set and FARW = 1): (1) C283W's mask (0x80093D38 ori) no longer
 * keeps tiles (0x400 / 0x80) on C217's axis cut; (2) both tile setups share one rewritten body: |x| + |z| >= 0x7000 -> offset
 * halved into IR, MVMVA, translation = unsaturated MAC1..3 x 2 (exact to one unit, C546's rule); nearer tiles bit for bit as
 * Driver 1 (MAC == IR, shift 0). Words generated by devtest/infra373/c887/gen_words.py. Extra draw off / switch off = Driver 1's
 * words. Host-only switch of 55 code words (M8: the same words as an exe group). */
/* generated by devtest/infra373/c887/gen_words.py */
static const uint32_t c887_d1[54] = {
    0x8C880000u, 0x8C890004u, 0x8C8A0008u, 0x484BA800u, 0x484CB000u, 0x484DB800u, 0x010B4022u, 0x012C4822u, 0x014D5022u,
    0x48884800u, 0x48895000u, 0x488A5800u, 0x8CA80000u, 0x8CA90004u, 0x4A4DE012u, 0x8CAA0008u, 0x48C80000u, 0x8CAB000Cu,
    0x48C90800u, 0x8CAC0010u, 0x48CA1000u, 0x48CB1800u, 0x48CC2000u, 0x48084800u, 0x48095000u, 0x48025800u, 0x48C82800u,
    0x48C93000u, 0x03E00008u, 0x48C23800u, 0x8C880000u, 0x8C890004u, 0x8C8A0008u, 0x484BA800u, 0x484CB000u, 0x484DB800u,
    0x010B4022u, 0x012C4822u, 0x014D5022u, 0x48884800u, 0x48895000u, 0x488A5800u, 0x00000000u, 0x00000000u, 0x4A4DE012u,
    0x00000000u, 0x00000000u, 0x48084800u, 0x48095000u, 0x48025800u, 0x48C82800u, 0x48C93000u, 0x03E00008u, 0x48C23800u };
static const uint32_t c887_far[54] = {
    0x8CAB0000u, 0x8CAC0004u, 0x8CAD0008u, 0x8CAE000Cu, 0x8CAF0010u, 0x48CB0000u, 0x48CC0800u, 0x48CD1000u, 0x48CE1800u,
    0x48CF2000u, 0x8C880000u, 0x8C890004u, 0x8C8A0008u, 0x484BA800u, 0x484CB000u, 0x484DB800u, 0x010B4023u, 0x012C4823u,
    0x014D5023u, 0x000877C3u, 0x010E7826u, 0x01EE7823u, 0x000A77C3u, 0x014EC026u, 0x030EC023u, 0x01F87821u, 0x2DEE7000u,
    0x39CE0001u, 0x08009A05u, 0x01C84007u, 0x080099EFu, 0x00000000u, 0x01C94807u, 0x01CA5007u, 0x48884800u, 0x48895000u,
    0x488A5800u, 0x4A4DE012u, 0x4808C800u, 0x4809D000u, 0x4802D800u, 0x01C84004u, 0x01C94804u, 0x01C21004u, 0x48C82800u,
    0x48C93000u, 0x03E00008u, 0x48C23800u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u };
static int c887_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C887"); v = e && *e == '1'; } return v; }
static void c887_vblank(int xd) {
    if (!c887_on()) return;
    const uint32_t MASKW = 0x80093D38u, MASK_D1 = 0x3718448Cu, MASK_T = 0x3718400Cu;   /* ori t8, t8, 0x448C / tiles exempt */
    int want = xd && psx_mod_read_word(C217_XWRAP) == 0xFFFFFFFFu && psx_mod_read_word(0x800939E8u) == 1u;
    const uint32_t* from = want ? c887_d1 : c887_far; const uint32_t* to = want ? c887_far : c887_d1;
    int body = 1;
    for (uint32_t k = 0; k < 54u; k++) if (psx_mod_read_word(0x80026794u + 4u * k) != from[k]) { body = 0; break; }
    if (body) for (uint32_t k = 0; k < 54u; k++) psx_mod_write_code_word(0x80026794u + 4u * k, to[k]);
    uint32_t mw = psx_mod_read_word(MASKW), mto = want ? MASK_T : MASK_D1;
    int mask = mw == (want ? MASK_D1 : MASK_T);
    if (mask) psx_mod_write_code_word(MASKW, mto);
    if (body || mask) fprintf(stdout, "driver.personal: C887 far tiles %s (body %d, mask %d)\n", want ? "on" : "off (Driver 1 words)", body, mask);
}
static void extra_draw_vblank(void) {
    c217_log_frame();
    c212_vblank();
    if (!s_uncap_on) overclock_apply();                   /* Uncap's own vblank does it when that feature is on */
    if (!s_xd_pvs) {
        s_xd_pvs = psx_mod_alloc_guest_memory(27u * 27u + 3u, 16u);
        s_xd_list = psx_mod_alloc_guest_memory(4096u * 4u, 16u);
        dp_big_prim_buffers(&s_xd_pb0, &s_xd_pb1);
        if (!s_xd_pvs || !s_xd_list || !s_xd_pb0 || !s_xd_pb1) { s_xd_pvs = 0xFFFFFFFFu; return; }
        for (uint32_t i = 0; i < 27u * 27u; i++) psx_mod_write_byte(s_xd_pvs + i, 1u);
    }
    if (s_xd_pvs == 0xFFFFFFFFu) return;                  /* no memory: Driver 1 values stay */
    static const uint32_t off[15] = { 0x70, 0x74, 0x78, 0x7C, 0x80, 0x84, 0x88, 0x8C, 0x90, 0x94, 0x98, 0x9C, 0xA0, 0xA4, 0xA8 };
    int big = dp_big_prim_buffers_active();               /* limits follow the buffers in use (C96) */
    uint32_t val[15] = { s_xd_pvs, 27u, 27u, 6u, 26u, 13u, 1u, s_xd_list, 10500u, 13500u,
                         big ? 0x50000u - 0x7800u : 0x16800u, big ? 0x28800u : 0x12000u, s_xd_pb0, s_xd_pb1,
                         big ? (uint32_t)-0x50000 : (uint32_t)-0x1E000 };   /* ... XPB0 XPB1 XPBN */
    static int parts = -1;                               /* test aid CHI_XD_PARTS: 1 window, 2 list, 4 tile bands, 8 buffers, 16 car LOD, 32 limits */
    if (parts < 0) { const char* e = getenv("CHI_XD_PARTS"); parts = e ? atoi(e) : 63; }
    static const uint32_t d1[15] = { 0x000A80C4u, 19u, 19u, 4u, 18u, 9u, 1u, 0x000A76ACu, 7000u, 9000u,
                                     0x16800u, 0x12000u, 0x000D8600u, 0x000F6600u, (uint32_t)-0x1E000 };   /* XDD stays 1: owner flag */
    static const int part_of[15] = { 1, 1, 1, 1, 1, 1, 0, 2, 4, 4, 32, 32, 8, 8, 0 };
    for (int i = 0; i < 15; i++) if (part_of[i] && !(parts & part_of[i])) val[i] = d1[i];
    if (!(parts & 1)) val[6] = 1u;
    /* C290 (#85): in a Driver 2 city (0x8009788C = 1) the far ground band reaches CHI_C290_FAR (default 20000) instead of
     * 13500, so the ground below Driver 2's raised roads draws (driver_chicago.c c94_defaults_vblank, same switch CHI_C290=1,
     * default OFF until tested). */
    static int c290 = -1, c290_far = 20000;
    if (c290 < 0) {
        const char* e = getenv("CHI_C290"); c290 = e && *e == '1';
        const char* f = getenv("CHI_C290_FAR"); if (f && *f) c290_far = atoi(f);
    }
    if (c290 && (parts & 4) && psx_mod_read_word(0x8009788Cu) == 1u && (uint32_t)c290_far > val[9]) val[9] = (uint32_t)c290_far;
    /* C300 (#96, user probe 45 Las Vegas: "gaps in the distance where holes show up"): the ground tiles took their far LOD /
     * stopped at XTB2 13500 while the buildings reach the window (13 x 3000 = 39000); C257 COST gave the Driver 2 cities that
     * full reach, so a band of sky dome showed between the far street and the far buildings. In a Driver 2 city the far band
     * follows the window radius (XR x 3000). CHI_C300_FAR=0 off (default ON since #96's window 10.11.). PS1-native (a RAM word). */
    static int c300_far = -1;
    if (c300_far < 0) { const char* e = getenv("CHI_C300_FAR"); c300_far = !(e && *e == '0'); }   /* default ON since #96's window */
    if (c300_far && (parts & 4) && (parts & 1) && psx_mod_read_word(0x8009788Cu) == 1u && val[5] * 3000u > val[9]) val[9] = val[5] * 3000u;
    /* C342 (Infrastructure #110 11.11., user probe 48 Miami 155249: "a hole in the distance ... make sure there are no holes
     * rendering in while driving around"): C300_FAR's rule in the Driver 1 cities too. There the ground stopped at 13500 while
     * the buildings reach the window (39000): at the end of a long street the sky dome's lower band showed under the far buildings
     * (#96's audit counted magenta only, the dome is not magenta; runner c342_holes measures it with the dome off). Extra draw only
     * (Extra draw off = Driver 1's own 9000 / 19 x 19, classic untouched). CHI_C342=0 off (default ON since #110's window). PS1-native (a RAM word). */
    static int c342 = -1;
    if (c342 < 0) { const char* e = getenv("CHI_C342"); c342 = !(e && *e == '0'); }   /* default ON since #110's window 11.11. */
    if (c342 && (parts & 4) && (parts & 1) && psx_mod_read_word(0x8009788Cu) != 1u && val[5] * 3000u > val[9]) val[9] = val[5] * 3000u;
    /* C657 LOD (Infrastructure #221 r3, 26.11.): Driver 2's tile LOD distances in a Driver 2 city (see driver_chicago.c c94_defaults_vblank,
     * CHI_C657_LOD=1, default OFF): XTB1 = 4000 x 1.32 (high-detail swap + 2 x 2 split), XTB2 = 7000 x 1.32 (Low2Lower LOD beyond). */
    {   static int lod = -1;
        if (lod < 0) { const char* e = getenv("CHI_C657_LOD"); lod = e && *e == '1'; }
        if (lod && (parts & 4) && psx_mod_read_word(0x8009788Cu) == 1u) { val[8] = 5280u; val[9] = 9240u; } }
    for (int i = 0; i < 15; i++)
        if (psx_mod_read_word(XW_ADDR(off[i])) != val[i]) psx_mod_write_word(XW_ADDR(off[i]), val[i]);
    c217_vblank((parts & 1) != 0);                       /* C217: the 16-bit range test while the 27 x 27 window is on */
    c610_vblank((parts & 1) != 0);                       /* C610 (#200): no saturated-depth trees with Extra draw */
    c887_vblank((parts & 1) != 0);                       /* C887 (#360): far tiles past the 16-bit axis */
    /* C300 (Infrastructure #96, user probe 45 Las Vegas: "cars weirdly render in ... when driving closer"): Driver 1's car
     * draw list drops cars beyond Manhattan 27000 from the camera (and, exe c300, its visibility test now reads the window
     * words): with the 27 x 27 window the limit is 44000 (XCAR 0x800939C8 = limit ^ 27000, 0 = Driver 1): together with
     * C217's 16-bit axis cut (32767) cars draw out to 31-33k all round (Driver 1's own: 19-27k; the street reaches 39-42k),
     * and every C300 ping-in car (ring >= ~36500 D1, lane point up to ~1800 nearer: >= ~34700, driver_chicago.c C300_MULT)
     * stays undrawn on arrival (axis > 32767 below 19 deg off an axis, Manhattan > 44000 above). Driver 2 cities only:
     * Driver 1's own spawns land at ~28-31k (audit: Miami day 3 in-cone spawns at 28-31k in 60 s), so Driver 1 cities keep
     * the 27000 list limit (XCAR 0) and their cars appear where Driver 1's own range puts them.
     * CHI_C300=0 off (default ON since #96's window 10.11.). PS1-native (exe + one RAM word). */
    {
        static int c300 = -1;
        if (c300 < 0) { const char* e = getenv("CHI_C300"); c300 = !(e && *e == '0'); }   /* default ON since #96's window */
        /* C303 (#96, Strategy 10.11.): the Driver 1 cities too: Driver 1's spawn ring (exe c303: XRING 0x800939CC = radius ^ 19,
         * the ring table is built at the level start, so the word is set whenever Extra draw owns the window; Driver 2 cities
         * ignore that ring: C129 feeds the PingIn point) at 25 cells (37.1-39k) and the same 44000 car limit there.
         * CHI_C303=0 off (default ON since #96's C303 window 10.11.). PS1-native (exe + RAM words). */
        static int c303 = -1;
        if (c303 < 0) { const char* e = getenv("CHI_C303"); c303 = !(e && *e == '0'); }   /* default ON since #96's C303 window */
        int xd = (parts & 1) && val[5] > 9u, d2c = psx_mod_read_word(0x8009788Cu) == 1u;
        uint32_t xcar = xd && (d2c ? c300 : c303) ? 44000u ^ 27000u : 0u;
        uint32_t xring = xd && c303 ? 25u ^ 19u : 0u;
        /* C359 (Infrastructure #116): Driver 1's attract demos replay only the player's pads; their traffic is Driver 1's own
         * spawn ring + RNG. The Extra draw ring (radius 25) spawned other cars on other frames -> the recorded player drove
         * into a different traffic picture. While an attract demo loads / runs (demo word 0x80096844) the ring stays Driver 1's
         * (the table is built at the level start). CHI_C359_RING=1 (default OFF until its window). */
        static int c359r = -1;
        if (c359r < 0) { const char* e = getenv("CHI_C359_RING"); c359r = !(e && *e == '0'); }   /* default ON since #116's window */
        if (c359r && psx_mod_read_word(0x80096844u) != 0u) xring = 0u;
        /* C579 (#370): Driver 1's Pursuit (type 0x14) plays the chase's recorded ping-ins: cell numbers of Driver 1's own ring, so the
         * wide ring put other cars than the recorded ones in the target's way. CHI_C579=1 (default OFF). PS1-native (exe + RAM word). */
        static int c579r = -1;
        if (c579r < 0) { const char* e = getenv("CHI_C579"); c579r = e && *e == '1'; }
        if (c579r && psx_mod_read_word(0x800967F4u) == 0x14u) xring = 0u;
        if (psx_mod_read_word(0x800939C8u) != xcar) psx_mod_write_word(0x800939C8u, xcar);
        if (psx_mod_read_word(0x800939CCu) != xring) psx_mod_write_word(0x800939CCu, xring);
    }
    /* car LOD: the camera setup writes 0x80096A48 (10000 + zoom); scale each new value by 1.5 */
    static uint32_t last;
    uint32_t v = psx_mod_read_word(0x80096A48u);
    /* not with Nightmare on (user R60: its crowd of near cars must keep full models; the extra far full models cost the
     * primitive budget first) */
    if ((parts & 16) && psx_mod_game_started() && !psx_mod_read_word(0x800933C8u) && !psx_mod_read_word(0x8009342Cu) && v != last && v >= 1000u && v <= 100000u) {
        last = v * 3u / 2u;
        psx_mod_write_word(0x80096A48u, last);
    }
}

/* ---- Full-quality city textures (C334, Infrastructure #106, user 11.11.) -------------------------------------------
 * PC only (M8 host-only list): the Driver 2 cities' textures that had to be shrunk to fit the PS1's VRAM are drawn at
 * their full Driver 2 size by the Vulkan renderer (runtime gpu_hires.c + geo_tex.frag). The tables (<lev>.hrt.bin ->
 * package assets/<city dir>hires_<variant>.hrt) are built from the player's discs at package time and never shipped.
 * Chosen before the game starts (activation); without tables or with another renderer nothing changes. */
extern void gpu_hires_enable(void);
extern int  gpu_hires_load(const char* path);
extern void chi_c590_maxq_on(void);   /* C590 D5 (#198 r3, user rule B): the same option = Driver 2's full city ambience (u2_c590amb.c) */
static void hires_tex_activate(void) {
    chi_c590_maxq_on();                   /* Mods 'Max Quality (PC only)' = C334 textures + C590 D5 full ambience (CHI_C590_AMB on) */
    static const char* dirs[] = { "", "havana/", "vegas/", "rio/" };
    static const char* names[] = { "hires_day.hrt", "hires_night.hrt", "hires_xd_day.hrt", "hires_xd_night.hrt" };
    static int done;
    if (done++) return;
    int files = 0, n = 0;
    gpu_hires_enable();
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            char p[192];
            snprintf(p, sizeof p, "mods/packages/driver.chicago/0.1.0/assets/%s%s", dirs[i], names[j]);
            int k = gpu_hires_load(p);
            if (k > 0) { files++; n += k; }
        }
    fprintf(stdout, "driver.personal: full-quality city textures %s (%d tables, %d textures)\n",
            files ? "on" : "on, but the package has no tables", files, n);
}

/* ---- Edge smoothing (C598, Infrastructure #200, user probe 56 F7) -------------------------------------------------
 * PC only (M8 host-only list): two Mods options for our Vulkan renderer, chosen before the game starts. The runtime
 * does the work (gpu_vk_renderer.c: FXAA pass / supersampling resolve at present; main.cpp: the doubled scale). */
extern void vk_renderer_c598_request(int mode);
extern int  vk_renderer_c598_mode(void);
static void smooth_edges_activate(void) { vk_renderer_c598_request(vk_renderer_c598_mode() | 1); }
static void supersample_edges_activate(void) { vk_renderer_c598_request(vk_renderer_c598_mode() | 2); }

PSX_MOD_CONSTRUCTOR(driver_gameplay_register) {
    psx_mod_register_activation_plugin("driver.hires-tex", hires_tex_activate);   /* C334 */
    psx_mod_register_activation_plugin("driver.smooth-edges", smooth_edges_activate);             /* C598 (#200) */
    psx_mod_register_activation_plugin("driver.supersample-edges", supersample_edges_activate);   /* C598 (#200) */
    {   /* C230 (Infrastructure #58, 07.11.): runtime hold for fast CD cadences (C211 lock windows, instant / divided speed):
         * no sector lands while the guest still handles the previous one (CD DMA, exception handler, CD / DMA IRQ
         * pending). Without it a read-ahead sector became the next region's first sector (region data one sector late,
         * NY crash in the PVS decoder). Authentic-speed reads never take the hold (classic Driver 1 unchanged). */
        const char* e = getenv("CHI_C230");
        cdrom_set_isr_hold(!(e && *e == '0'));            /* default ON since #58 (NY / Havana repros, c190 exact); =0 off */
    }
    psx_mod_register_vblank_plugin("driver.extra-draw", extra_draw_vblank);
    psx_mod_register_function_entry_plugin("driver.c679", 0x8002C5F0u, c679_cull_entry);       /* C679 DEPTH (#235) */
    psx_mod_register_vblank_plugin("driver.c679", c679_log_vblank);
    psx_mod_register_activation_plugin("driver.extra-draw", extra_draw_activate);
    psx_mod_register_function_entry_plugin("driver.extra-draw", 0x80079B00u, c212_wait_entry);   /* C212 */
    psx_mod_register_function_entry_plugin("driver.c211", 0x8001BAC0u, c211_step_entry);         /* C211 */
    psx_mod_register_function_entry_plugin("driver.c211", 0x80033B10u, c211_lock_area_entry);    /* C211 lock */
    psx_mod_register_function_entry_plugin("driver.c211", 0x80079B00u, c260_vsync_entry);        /* C260 (no Extra draw) */
    psx_mod_register_function_entry_plugin("driver.c211", 0x80016B24u, c211_spawn_log_entry);    /* C211 test aid */
    psx_mod_register_function_entry_plugin("driver.c211", 0x8001B720u, c211_spawn_log_entry);    /* C211 test aid */
    psx_mod_register_function_entry_plugin("driver.uncap-gpu", 0x80079B00u, uncap_wait_entry);
    psx_mod_register_vblank_plugin("driver.unlock-all", unlock_all_vblank);
    psx_mod_register_activation_plugin("driver.uncap-gpu", uncap_gpu_activate);
    psx_mod_register_vblank_plugin("driver.uncap-gpu", uncap_gpu_vblank);
}
#include "chicago/c679/c679_xd.c"   /* C679 (#247): Extra draw trees to the building edge + lamp glow list nearest-first (CHI_C679 + exe CHI_C679_EXE, default off) */
#include "chicago/c579/c579_pursuit.c"   /* C579 (#370): Driver 1 Pursuit trace (CHI_C579_LOGF, default off) */
