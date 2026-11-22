/* C396 (Infrastructure #125, 13.11.; Strategy: 'D2's mission speech for every mission that uses MissionSay'): Driver 2's MissionSay
 * (CHI_C396, runtime, default ON inside CHI_U2 since #125's window 13.11.; package asset assets/u2_speech.bin = build_package.py
 * u2_speech_asset from the user's Driver 2 disc, never shipped). #included by u2_plugin.c (uses s_u2, u2_log, the SFX v2 SPU
 * layout s_sx_reg / s_sx_pmis / s_bank4_skip, spu_write / spu_read / spu_get_ram_ptr of driver_chicago.c).
 *
 * Driver 2 (REDRIVER2):
 *  - mission.c MRProcessTarget: a chase target says chasing.gettingFarMessage once the player falls beyond TAIL_GETTINGFAR, a tail
 *    target says closeMessages >> 24 below TAIL_GETTINGCLOSE / farMessages >> 24 beyond TAIL_GETTINGFAR (lastsay: once until the
 *    distance comes back); mc_snd.c DoCutsceneSound: M18 cutscene 0 timer 1 MissionSay(15), M27 cutscene 0 timer 510 MissionSay(23).
 *    (u2_core.c gives U2_NOTE_SAY for the mission.c ones.)
 *  - gamesnd.c MissionSay(phrase) = PlaySpeech(&gSpeechQueue, GetMissionSound(phrase) + 100); mc_snd.c GetMissionSound: the
 *    mission's entries of id_map[] from missionstarts[mission] (two entries with the same phrase: Random2(5) % 2 picks) ->
 *    out + phrase_top; ControlSpeech plays the queue one at a time on a free locked channel (DoSpeech: StartSound(chan,
 *    SOUND_BANK_MISSION, sample, 0, 4096) = full volume, the sample's own rate).
 *  - gamesnd.c LoadLevelSFX: SOUND_BANK_MISSION = Jones (VOICES2 lump 20, phrase_top 7: M2 / M3 / M4 / M9 / M10 / M27) or Jericho
 *    (lump 19, phrase_top 3: M20 / M21 / M25 / M39) first, then the mission's own lump (45..65 by mission), so a MissionSay
 *    sample = the mission lump's sample `out`.
 * Ours: the queue in the plugin (host), each sample uploaded on demand into the top of the mission block's free middle (C137 step 2:
 * no bank 4 in a Driver 2 mission; C383's rumble uses the bottom), played on one of Driver 1's one-shot channels 10..15 taken by
 * Driver 1's allocator rule and locked while it plays (C383's way), centre / full volume, pitch = rate x 4096 / 44100. Host-only (M8:
 * the PS1 path = Driver 2's own bank load into SPU RAM at the level start + a guest queue). */
static int c396_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C396"); v = !(e && *e == '0'); } return v; }   /* default ON inside CHI_U2 since #125's window 13.11. (=0 off) */
static const uint8_t k_c396_starts[42] = {   /* mc_snd.c missionstarts */
    0xFF, 0xFF, 0, 2, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 6, 8, 0xFF, 9, 0xFF, 12, 13, 0xFF, 14, 0xFF, 19,
    20, 0xFF, 21, 24, 26, 0xFF, 28, 0xFF, 30, 33, 0xFF, 37, 39, 0xFF, 41, 0xFF, 0xFF, 0xFF, 46, 48, 49 };
static const uint8_t k_c396_idmap[49][2] = {  /* mc_snd.c id_map {in, out} */
    {0, 0}, {0, 1}, {2, 0}, {3, 1}, {4, 0}, {5, 1}, {4, 0}, {5, 1}, {11, 0}, {12, 0}, {12, 1}, {11, 2}, {14, 0}, {14, 0}, {15, 0},
    {16, 1}, {16, 2}, {18, 3}, {18, 4}, {11, 0}, {11, 0}, {20, 0}, {12, 1}, {13, 2}, {21, 0}, {31, 1}, {31, 0}, {11, 1}, {23, 0},
    {24, 1}, {26, 0}, {27, 1}, {28, 2}, {34, 0}, {29, 1}, {29, 2}, {20, 3}, {31, 0}, {11, 1}, {31, 0}, {33, 1}, {34, 0}, {36, 1},
    {29, 2}, {29, 3}, {20, 4}, {37, 0}, {38, 1}, {39, 0} };
/* gamesnd.c LoadLevelSFX: the mission's own bank lump (0 = none) */
static int c396_lump(int m) {
    switch (m) {
    case 2: return 45; case 3: return 46; case 4: return 47; case 10: return 48; case 13: return 50; case 15: case 16: return 51;
    case 18: return 52; case 22: return 53; case 23: return 54; case 24: return 55; case 27: return 56; case 29: return 57;
    case 30: return 58; case 25: case 32: return 59; case 33: return 60; case 35: return 61; case 39: return 62; case 40: return 63;
    case 11: case 20: case 21: return 49;
    default: return 0;
    }
}
/* GetMissionSound(phrase) -> the mission lump's sample (-1 none); rnd = Random2(5) */
static int c396_sample(int m, int phrase, int rnd) {
    if (m < 0 || m > 40) return -1;
    int start = k_c396_starts[m];
    if (start == 0xFF) return -1;
    int c = 1, end;
    do { end = k_c396_starts[m + c]; c++; } while (end == 0xFF && m + c < 42);
    while (start < end && start < 49) {
        int nx = start + 1;
        if (k_c396_idmap[start][0] == phrase) {
            if (nx == end || nx >= 49) return k_c396_idmap[start][1];
            if (k_c396_idmap[nx][0] == phrase) return k_c396_idmap[start + ((rnd % 2) & 0xFF)][1];
            return k_c396_idmap[start][1];
        }
        start = nx;
    }
    return -1;
}
/* the asset: "U2SP", u32 count, per lump {u32 lump, u32 samples, per sample {u32 rate, u32 size, u32 loop} + data} */
#define C396_MAGIC 0x50533255u
typedef struct { int lump, n; uint32_t rate[8], size[8]; const uint8_t* data[8]; } C396Bank;
static C396Bank s396_bank[32]; static int s396_nbank, s396_state; static uint8_t* s396_buf;
static int c396_asset(void) {
    if (s396_state) return s396_state == 1;
    s396_state = -1;
    FILE* f = fopen(ASSET_ROOT "u2_speech.bin", "rb");
    if (!f) { fprintf(stdout, "driver.chicago: C396 no u2_speech.bin (package built without the Driver 2 speech)\n"); return 0; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    s396_buf = n > 8 && n < (8 << 20) ? (uint8_t*)malloc((size_t)n) : NULL;
    if (s396_buf && fread(s396_buf, 1, (size_t)n, f) == (size_t)n && le32(s396_buf) == C396_MAGIC) {
        uint32_t cnt = le32(s396_buf + 4), p = 8;
        for (uint32_t k = 0; k < cnt && k < 32u && p + 8u <= (uint32_t)n; k++) {
            C396Bank* b = &s396_bank[s396_nbank];
            b->lump = (int)le32(s396_buf + p); b->n = (int)le32(s396_buf + p + 4); p += 8;
            int ok = b->n > 0 && b->n <= 8;
            for (int i = 0; ok && i < b->n; i++) {
                if (p + 12u > (uint32_t)n) { ok = 0; break; }
                b->rate[i] = le32(s396_buf + p); b->size[i] = le32(s396_buf + p + 4); p += 12;
                if (p + b->size[i] > (uint32_t)n || b->size[i] > 0x10000u) { ok = 0; break; }
                b->data[i] = s396_buf + p; p += b->size[i];
            }
            if (!ok) break;
            s396_nbank++;
        }
        s396_state = s396_nbank > 0 ? 1 : -1;
    }
    fclose(f);
    fprintf(stdout, "driver.chicago: C396 speech asset %s (%d banks)\n", s396_state == 1 ? "loaded" : "bad", s396_nbank);
    return s396_state == 1;
}
static const C396Bank* c396_find(int lump) {
    for (int i = 0; i < s396_nbank; i++) if (s396_bank[i].lump == lump) return &s396_bank[i];
    return NULL;
}
/* gSpeechQueue (PlaySpeech: up to 7, newest last played first as Driver 2's slot order) */
static int s396_q[8], s396_qn, s396_ch = -1; static uint32_t s396_voice, s396_at, s396_start, s396_len_frames, s396_adsr;
/* MissionSay (U2_NOTE_SAY, mc_snd.c cutscene calls) */
static void c396_say(int phrase) {
    if (!c396_on() || !s_u2_run || s_u2.magic != U2_MAGIC) return;
    int rnd = (int)(((uint32_t)s_u2.frame * 1103515245u + 12345u) >> 16) % 5;   /* (Random2(5): frame-deterministic) */
    int smp = c396_sample(s_u2.mission, phrase, rnd);
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C396 f%d MissionSay(%d) -> mission bank lump %d sample %d\n", (int)s_u2.frame, phrase,
                          c396_lump(s_u2.mission), smp);
    if (smp < 0 || s396_qn >= 7) return;
    for (int i = s396_qn; i > 0; i--) s396_q[i] = s396_q[i - 1];
    s396_q[0] = smp; s396_qn++;
}
static void c396_stop(void) {
    if (s396_ch < 0) return;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)s396_ch;
    if (psx_mod_read_word(ch + 0x1Cu) == s396_at) {
        if (s396_voice < 16u) spu_write(0x1F801D8Cu, 1u << s396_voice); else spu_write(0x1F801D8Eu, 1u << (s396_voice - 16u));
        spu_write(0x1F801C08u + 16u * s396_voice, s396_adsr);
        psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 0);
    }
    s396_ch = -1;
}
/* ControlSpeech, every vblank (u2_mainmenu_vblank) */
static void c396_vblank(void) {
    if (!c396_on()) return;
    if (!u2_on() || !s_u2_run || s_u2.magic != U2_MAGIC) { s396_qn = 0; c396_stop(); return; }
    {   /* mc_snd.c DoCutsceneSound: M18 cutscene 0 timer 1 MissionSay(15), M27 cutscene 0 timer 510 MissionSay(23) */
        static int lastf = -1;
        if (s_u2.kp_state == 2 && s_u2.kp_sub == 0 && s_u2.kp_frame != lastf) {
            if ((s_u2.mission == 18 && s_u2.kp_frame == 1) || (s_u2.mission == 27 && s_u2.kp_frame == 510)) c396_say(s_u2.mission == 18 ? 15 : 23);
            lastf = s_u2.kp_frame;
        }
    }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (s396_ch >= 0) {                                   /* playing: done when its time is up or Driver 1 took the channel */
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)s396_ch;
        if (fc - s396_start > s396_len_frames || psx_mod_read_word(ch + 0x1Cu) != s396_at) c396_stop();
        else return;
    }
    if (s396_qn <= 0 || !c396_asset() || !s_bank4_skip || !s_sx_reg[1][1]) return;
    const C396Bank* b = c396_find(c396_lump(s_u2.mission));
    int smp = s396_q[--s396_qn];
    if (!b || smp < 0 || smp >= b->n) return;
    uint8_t* spu = spu_get_ram_ptr();
    uint32_t hi = s_sx_pmis ? s_sx_pmis : s_sx_reg[1][1], len = (b->size[smp] + 15u) & ~15u;
    if (!spu || hi < s_sx_reg[1][0] + len || hi > 0x80000u) return;
    uint32_t at = (hi - len) & ~15u;
    int c = -1; uint32_t bt = 0;
    for (int k = 10; k < 16; k++) {                       /* GetFreeChannel among Driver 1's one-shot channels + LockChannel */
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)k, tm = psx_mod_read_half(ch + 0x42u);
        if (psx_mod_read_byte(ch + 0x41u)) continue;
        if (!tm) { c = k; break; }
        if (!psx_mod_read_byte(ch + 0x40u) && (c < 0 || tm < bt)) { c = k; bt = tm; }
    }
    if (c < 0) { s396_qn++; return; }                    /* (try again next vblank) */
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)c, mask = psx_mod_read_word(ch) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v >= 16u) return;
    memcpy(spu + at, b->data[smp], b->size[smp]);
    spu_write(0x1F801D8Cu, 1u << v);
    psx_mod_write_word(ch + 0x5Cu, 0);
    psx_mod_write_byte(ch + 0x40u, 0);
    psx_mod_write_byte(ch + 0x41u, 1u);
    psx_mod_write_half(ch + 0x42u, 0);
    psx_mod_write_word(ch + 0x1Cu, at);
    psx_mod_write_word(ch + 0x44u, b->rate[smp]);
    uint32_t pitch = b->rate[smp] * 4096u / 44100u;
    s396_adsr = spu_read(0x1F801C08u + 16u * v);
    spu_write(0x1F801C00u + 16u * v, 0x3000u); spu_write(0x1F801C02u + 16u * v, 0x3000u);   /* (centre, full speech volume) */
    spu_write(0x1F801C04u + 16u * v, pitch);
    spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
    spu_write(0x1F801C08u + 16u * v, 0x00FFu); spu_write(0x1F801C0Au + 16u * v, 0x0000u);
    spu_write(0x1F801D88u, 1u << v);
    s396_ch = c; s396_voice = v; s396_at = at; s396_start = fc;
    s396_len_frames = (uint32_t)((uint64_t)b->size[smp] / 16u * 28u * 60u / (b->rate[smp] ? b->rate[smp] : 11025u)) + 4u;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C396 f%u speech: lump %d sample %d (%u B, %u Hz) on channel %d voice %u at SPU 0x%05X\n",
                          (unsigned)fc, b->lump, smp, (unsigned)b->size[smp], (unsigned)b->rate[smp], c, (unsigned)v, (unsigned)at);
}
