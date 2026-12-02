/* C688 crash part (Infrastructure #241, 27.11., user probe 61 via Strategy: 'with ALL BUSES on, the damage / crash sounds are MISSING
 * when crashing'). Included by driver_chicago.c right after chicago/c669/c669_crash.c (uses C581_CH2, s581_hold, c581_ended, SFX_TAB,
 * s669_mask).
 * Measured (devtest/infra241 c688_snd + spu_events, channel 2's crash position +0x60 / +0x64 / +0x68 vs the player, Havana / Chicago /
 * Miami): NOT the C664 bank (the crash sample bank 0 s0 0x01010..0x04720 lies below the C664 area 0x04720..0x12ED0; its SPU bytes
 * and table entry are identical with the cheat on / off; plain wall / traffic crashes play the same on / off in all 3 cities). The
 * loss comes from Driver 1's ONE crash channel: every car-car impact > 0x3555 of ANY pair (GlobalTimeStep 0x8001C960) restarts
 * channel 2 at that pair's position. With ALL BUSES + HELL the never-wrecking chaser buses jam up far from the player and grind there:
 * 10-27 crash requests / s, 83-92 % of them > 8000 units away (inaudible), so the player's own crash is restarted at a far position
 * within a few frames (cut to silence) - crash voice loud in 9-16 % of the ticks vs 50 % with HELL alone / NIGHTMARE. C669's 2-frame
 * mask makes it no better: Driver 1's blocked requests still write their (far) position into channel 2, and the next 3D update
 * moves the playing near crash there. Driver 2 (REDRIVER2 gamesnd.c CollisionSound / sound.c Start3DSoundVolPitch) plays every
 * collision on a FREE channel at its own position: a far crash never silences a near one (crash_timer only spaces new ones 2 frames).
 * Fix CHI_C688_CRASH=1 (runtime, default OFF, every map; best with CHI_C669): while an AUDIBLE crash plays on channel 2 (keyed
 * within C688C_AUD of the listener, voice not ended) the channel's voice mask stays 0 (the C669 / C581 mask trick), so Driver 1's
 * requests cannot restart it; each blocked request is judged by its position: nearer (> 1000 units) and >= 2 game frames after the
 * last crash (Driver 2's crash_timer) -> keyed here at its own position (Driver 2's -2750 volume on Driver 1's 3D curve as C581,
 * pitch 3584..4607 as C669); otherwise dropped and the playing crash's position words put back. Inaudible crashes are not held. The
 * mask returns when the voice ends / the crash is out of range, a pause / level end / C581's wreck hold releases at once.
 * Test aid: the C688C line with CHI_C688_LOG=1. M8: host-only (PS1 path: ~20 words in FUN_8004D7E4 for channel 2: compare the new
 * position's distance with the playing crash's while ENDX is clear). */
static int c688c_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C688_CRASH"); v = e && *e == '1'; } return v; }
static int c688c_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C688_LOG"); v = e && *e == '1'; } return v; }
#define C688C_AUD 8000u
static int32_t s688c_pos[3];
static uint32_t s688c_d = 0xFFFFFFFFu, s688c_keyfc, s688c_lastfc, s688c_stall, s688c_take, s688c_drop, s688c_v = 2u;
static uint64_t s688c_seq;
static int s688c_hold;
static uint32_t c688c_dist(const int32_t* p) {
    int64_t dx = (int64_t)p[0] - (int32_t)psx_mod_read_word(0x800BDCD8u), dz = (int64_t)p[2] - (int32_t)psx_mod_read_word(0x800BDCE0u);
    double d = sqrt((double)(dx * dx + dz * dz));
    return d > 4.0e9 ? 0xFFFFFFFFu : (uint32_t)d;
}
static void c688c_read(int32_t* p) { for (uint32_t i = 0; i < 3u; i++) p[i] = (int32_t)psx_mod_read_word(C581_CH2 + 0x60u + 4u * i); }
static void c688c_release(void) {
    if (!s688c_hold) return;
    s688c_hold = 0;
    if (!s669_mask && !psx_mod_read_word(C581_CH2)) psx_mod_write_word(C581_CH2, 1u << s688c_v);   /* (C669 gives its own back) */
}
/* a nearer crash request while the channel is held: start the crash sample on channel 2's voice at that position (as C581's key-on) */
static void c688c_key(uint32_t v, uint32_t d, uint32_t fc) {
    uint32_t addr = psx_mod_read_word(SFX_TAB), size = psx_mod_read_word(SFX_TAB + 4u), rate = psx_mod_read_word(SFX_TAB + 12u);
    if (!addr || !size || !rate || v >= 24u) return;
    int32_t dd = d < 0x400u ? 0x400 : (d > 0x7FFFFFu ? 0x7FFFFF : (int32_t)d), f = 0x914000 / (dd + 0x514);
    int32_t vv = (f * (10000 - 2750)) >> 12;                   /* Driver 2 CollisionSound -2750 on Driver 1's 3D curve (as C581) */
    if (vv < 0) vv = 0; else if (vv > 10000) vv = 10000;
    uint32_t out = (uint32_t)(((vv + (vv >> 7) + (vv >> 3) + (vv >> 1)) * (int32_t)psx_mod_read_word(0x80096C7Cu)) >> 14);
    if (out > 0x3FFFu) out = 0x3FFFu;
    uint32_t pitch = c731_pitch(3584u + (((fc * 2654435761u) >> 9) & 1023u)), p = rate * pitch / 44100u, per = (rate * pitch >> 12) / 60u;   /* C731 */
    if (p > 0x3FFFu) p = 0x3FFFu;
    spu_write(v < 16u ? 0x1F801D8Cu : 0x1F801D8Eu, 1u << (v & 15u));
    psx_mod_write_word(C581_CH2 + 0x1Cu, addr);
    psx_mod_write_half(C581_CH2 + 0x42u, (uint16_t)(per ? (size * 2u / per > 0xFFFFu ? 0xFFFFu : size * 2u / per) : 60u));
    psx_mod_write_half(C581_CH2 + 0x50u, (uint16_t)pitch);
    uint32_t vr = 0x1F801C00u + 16u * v;
    spu_write(vr + 0u, out); spu_write(vr + 2u, out);
    spu_write(vr + 4u, p);
    spu_write(vr + 6u, (addr >> 3) & 0xFFFFu);
    spu_write(v < 16u ? 0x1F801D88u : 0x1F801D8Au, 1u << (v & 15u));
}
/* every vblank (after c669_vblank) and at every car-car SAT pair (after c669_step) */
/* C723 (#272, CHI_C723=1, runtime, default OFF): the stall test (frame counter stopped = pause / level end) counted EVERY call, also the
 * car-car SAT pairs inside one GlobalTimeStep (chi_c669_sat): > 8 pairs in a frame (traffic near the player) = 'stall' -> the hold was
 * released in the frame of the key-on and the next Driver 1 request restarted the crash (user probe 64, Havana wall scrape: 10 of 13
 * crashes cut after 0.3 .. 1.3 s). ON: counted per vblank only, as C669's own stall. */
static int c723_688_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C723"); v = e && *e == '1'; } return v; }
static void c688_crash_step(void) {
    if (!c688c_on()) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (!(c723_688_on() && s669_in_sat)) {
        s688c_stall = fc == s688c_lastfc ? s688c_stall + 1u : 0u;
        s688c_lastfc = fc;
    }
    if (!psx_mod_game_started() || s581_hold || s688c_stall > 8u) {
        if (s688c_hold && c688c_log()) fprintf(stdout, "driver.chicago: C688C f%u released (%s)\n", (unsigned)fc,
                                               s581_hold ? "C581 hold" : s688c_stall > 8u ? "stall" : "not started");
        c688c_release(); s688c_d = 0xFFFFFFFFu; return;
    }
    uint32_t cm = psx_mod_read_word(C581_CH2) & 0xFFFFFFu;
    if (cm) { uint32_t v = 0; while (v < 24u && !(cm & (1u << v))) v++; if (v < 24u) s688c_v = v; }
    /* a key-on of the crash sample on channel 2's voice (Driver 1 / C581 / ours) = the crash now playing, at channel 2's position */
    static SpuEvent ev[64];
    uint64_t tot = spu_event_total();
    if (s688c_seq > tot) s688c_seq = tot;
    uint32_t want = tot - s688c_seq > 64u ? 64u : (uint32_t)(tot - s688c_seq), n = want ? spu_event_get(ev, want) : 0u, s0 = psx_mod_read_word(SFX_TAB);
    int keyed = 0;
    for (uint32_t i = 0; i < n; i++)
        if (ev[i].seq >= s688c_seq && ev[i].kind == SPU_EV_KEYON && ev[i].voice == s688c_v && s0 && ev[i].addr == s0) keyed = 1;
    s688c_seq = tot;
    if (keyed) {
        c688c_read(s688c_pos); s688c_d = c688c_dist(s688c_pos); s688c_keyfc = fc;
        if (c688c_log()) fprintf(stdout, "driver.chicago: C688C f%u crash key-on seen at %u units (hold %d, mask %06X)\n", (unsigned)fc,
                                 (unsigned)s688c_d, s688c_hold, (unsigned)(psx_mod_read_word(C581_CH2) & 0xFFFFFFu));
    }
    int playing = !c581_ended(s688c_v);
    if (!playing || s688c_d >= C688C_AUD) {               /* nothing audible to protect: Driver 1's / C669's rule */
        if (s688c_hold && c688c_log()) fprintf(stdout, "driver.chicago: C688C f%u released (%s, d %u)\n", (unsigned)fc,
                                               playing ? "out of range" : "voice ended", (unsigned)s688c_d);
        c688c_release();
        return;
    }
    if (!s688c_hold) s688c_hold = 1;
    if (psx_mod_read_word(C581_CH2)) psx_mod_write_word(C581_CH2, 0u);   /* (C669's release / Driver 1 wrote it back) */
    int32_t np[3];
    c688c_read(np);
    if (np[0] == s688c_pos[0] && np[1] == s688c_pos[1] && np[2] == s688c_pos[2]) return;
    uint32_t nd = c688c_dist(np);
    if (nd + 1000u < s688c_d && fc - s688c_keyfc >= 2u) {      /* a nearer crash: it gets the channel (Driver 2: its own channel) */
        c688c_key(s688c_v, nd, fc);
        for (uint32_t i = 0; i < 3u; i++) s688c_pos[i] = np[i];
        s688c_d = nd; s688c_keyfc = fc; s688c_take++;
    } else {                                                /* a farther / too-early one: dropped, the playing crash keeps its place */
        for (uint32_t i = 0; i < 3u; i++) psx_mod_write_word(C581_CH2 + 0x60u + 4u * i, (uint32_t)s688c_pos[i]);
        s688c_drop++;
    }
    if (c688c_log() && ((s688c_take + s688c_drop) & 63u) == 1u)
        fprintf(stdout, "driver.chicago: C688C f%u crash channel held at %u units: %u nearer taken, %u dropped\n", (unsigned)fc,
                (unsigned)s688c_d, (unsigned)s688c_take, (unsigned)s688c_drop);
}
