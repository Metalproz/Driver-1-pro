/* C669 (Infrastructure #224, 26.11., Strategy go after C664: 'the crash sound follows Driver 2's rule, for all cars'). Included by
 * driver_chicago.c right before sfx_vblank (uses C581_CH2 / s581_hold / SFX_TAB).
 * Driver 1: every car-car impact > 0x3555 of ANY pair (GlobalTimeStep 0x8001C960) and the player's wall hits > 30000 (StepOneCar
 * 0x8001DCB8) restart bank 0 s0 on channel 2 (FUN_8004D7E4, fixed pitch arg 0x1000): in a NIGHTMARE pile-up the sample is
 * re-keyed 40-110 x per second (c664_snd: Havana / Rio / Chicago / Miami, the same with the cheat off) = a buzz of the
 * sample's first milliseconds. Driver 2 (REDRIVER2 gamesnd.c CollisionSound): one collision sound, then crash_timer = 2,
 * decremented once per game frame in DoPlayerSounds -> the next one 2 game frames later at the earliest; pitch impact % 1024 +
 * 3584 (0.875 .. 1.125 x).
 * Fix CHI_C669=1 (runtime, default OFF; every map, every car): a channel-2 key-on of the crash sample (SPU KEYON event of channel
 * 2's voice) in game frame f -> channel 2's voice-mask word is 0 until frame f + 2 (Driver 1's re-keys then set no voice, the
 * playing crash runs on; the same mask trick as C581's wreck hold), then back; the started voice gets a Driver 2 pitch in
 * 3584 .. 4607 (impact % 1024 is not visible here: a hash of the frame and the voice's event sequence instead, the same spread)
 * written to the channel's arg (+0x50, so Driver 1's per-frame 3D update keeps it) and the voice's pitch register. A frame counter
 * that stops (pause / level end) or C581's hold gives the mask back at once. Volume unchanged (Driver 1's 3D curve).
 * Test aid CHI_C669_LOG=1. Host-only (M8: PS1 path = a 2-frame timer + pitch word in FUN_8004D7E4's channel-2 path, ~8 words). */
#include "spu.h"
static int c669_log_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C669_LOG"); v = e && *e == '1'; } return v; }
static int c669_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C669"); v = e && *e == '1'; } return v; }
static uint32_t s669_mask, s669_until, s669_lastfc, s669_stall, s669_n, s669_blk;
static uint64_t s669_seq;
static int s669_v = -1;
static void c669_release(void) {
    if (s669_mask) { if (!psx_mod_read_word(C581_CH2)) psx_mod_write_word(C581_CH2, s669_mask); s669_mask = 0; }
}
/* test aid (CHI_C669_LOG=1, also with C669 off = the Driver 1 baseline): game frames in which channel 2 was keyed, and how many of
 * them came only 1 game frame after the previous keyed frame (Driver 2's crash_timer never allows that) */
static void c669_stats(void) {
    if (!c669_log_on() || !psx_mod_game_started()) return;
    static uint64_t seq; static uint32_t lastkf = 0xFFFFFFFFu, nk, nadj, lastp, nfr, lfc;
    static SpuEvent e2[64];
    uint32_t fc = psx_mod_read_word(0x800970D8u), m = s669_mask ? s669_mask : (psx_mod_read_word(C581_CH2) & 0xFFFFFFu), v = 0;
    while (v < 24u && !(m & (1u << v))) v++;
    uint64_t tot = spu_event_total();
    if (seq > tot) seq = tot;
    uint32_t want = tot - seq > 64u ? 64u : (uint32_t)(tot - seq), n = want ? spu_event_get(e2, want) : 0u, s0 = psx_mod_read_word(SFX_TAB);
    int k = 0;
    for (uint32_t i = 0; i < n; i++) if (e2[i].seq >= seq && e2[i].kind == SPU_EV_KEYON && e2[i].voice == v && e2[i].addr == s0) k = 1;
    seq = tot;
    if (fc != lfc) { nfr++; lfc = fc; }
    if (!k && n == 0u) return;
    if (k && fc != lastkf) { if (fc - lastkf == 1u) nadj++; nk++; lastkf = fc; }
    if (nfr - lastp >= 600u) { lastp = nfr; fprintf(stdout, "driver.chicago: C669S frames %u keyed-frames %u next-frame re-keys %u (C669 %s)\n", (unsigned)nfr, (unsigned)nk, (unsigned)nadj, c669_on() ? "on" : "off"); }
}
static void c669_step(void);
static void c669_vblank(void) {
    c669_stats();
    {   uint32_t fc = psx_mod_read_word(0x800970D8u);    /* vblanks without a new game frame (pause / level end): mask back */
        s669_stall = fc == s669_lastfc ? s669_stall + 1u : 0u;
        s669_lastfc = fc; }
    c669_step();
}
/* also from the car-car SAT entry hook (boxsat_entry, FUN_80067838: every box pair inside GlobalTimeStep, before that pair's
 * response keys the crash): a key-on of an earlier pair in this frame masks channel 2 at once (Driver 2: one per frame), and two
 * game frames that ran between two vblanks are still told apart */
static void c688_crash_step(void);                     /* C688 (#241, chicago/c688/c688_crash.c; inert without CHI_C688_CRASH) */
static int s669_in_sat;                                /* C723 (#272): c688_crash_step called from the SAT hook (not a vblank) */
void chi_c669_sat(void) { c669_stats(); if (c669_on()) c669_step(); s669_in_sat = 1; c688_crash_step(); s669_in_sat = 0; }
static void c669_step(void) {
    if (!c669_on()) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (!psx_mod_game_started()) { c669_release(); return; }
    if (s581_hold || s669_stall > 4u) { c669_release(); }
    uint32_t m = s669_mask ? s669_mask : (psx_mod_read_word(C581_CH2) & 0xFFFFFFu);
    int v = -1;
    for (int i = 0; i < 24 && m; i++) if (m & (1u << i)) { v = i; break; }
    if (v >= 0) s669_v = v;
    uint32_t s0 = psx_mod_read_word(SFX_TAB);
    /* new KEYON events of channel 2's voice since the last vblank */
    static SpuEvent ev[64];
    uint64_t tot = spu_event_total();
    if (s669_seq > tot) s669_seq = tot;                  /* (event ring reset) */
    uint32_t want = tot - s669_seq > 64u ? 64u : (uint32_t)(tot - s669_seq);
    uint32_t n = want ? spu_event_get(ev, want) : 0u;
    int keyed = 0; uint64_t kseq = 0;
    for (uint32_t i = 0; i < n; i++)
        if (ev[i].seq >= s669_seq && ev[i].kind == SPU_EV_KEYON && (int)ev[i].voice == s669_v && s0 && ev[i].addr == s0) { keyed = 1; kseq = ev[i].seq; }
    s669_seq = tot;
    if (keyed && !s581_hold && s669_v >= 0 && s669_stall <= 4u) {
        if (!s669_mask) {                                /* a fresh collision sound: Driver 2's pitch, then the 2-frame timer */
            uint32_t h = (fc * 2654435761u) ^ (uint32_t)(kseq * 40503u);
            uint32_t arg = c731_pitch(3584u + ((h >> 7) & 1023u));   /* C731 (#275): walls / objects = Driver 1's 0x1000 */
            uint32_t rate = psx_mod_read_word(C581_CH2 + 0x44u), sc = psx_mod_read_half(C581_CH2 + 0x52u);
            psx_mod_write_half(C581_CH2 + 0x50u, (uint16_t)arg);
            if (rate && sc) {
                uint32_t p = (uint32_t)((uint64_t)rate * ((sc * arg) >> 12) / 44100u);
                if (p > 0x3FFFu) p = 0x3FFFu;
                spu_write(0x1F801C04u + 16u * (uint32_t)s669_v, p);
                psx_mod_write_half(C581_CH2 + 0x14u, (uint16_t)p);
            }
            s669_mask = psx_mod_read_word(C581_CH2);
            if (s669_mask) psx_mod_write_word(C581_CH2, 0u);
            s669_until = fc + 2u;
            s669_n++;
            if (c669_log_on()) fprintf(stdout, "driver.chicago: C669 f%u crash keyed (pitch arg %u), next allowed f%u [%u keyed, %u blocked]\n",
                                       (unsigned)fc, (unsigned)arg, (unsigned)s669_until, (unsigned)s669_n, (unsigned)s669_blk);
        } else s669_blk++;                               /* (a key-on that slipped in before the mask: same frame) */
    }
    if (s669_mask && (int32_t)(fc - s669_until) >= 0) c669_release();
}
