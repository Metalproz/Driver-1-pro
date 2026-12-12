/* C617 / C614 (Infrastructure #198 round 2, user probe 56 F31 / F28): Driver 2's mission sounds of the bomb missions, from
 * REDRIVER2 mc_snd.c DoMissionSound (GameLevel 2). #included by u2_plugin.c after u2_c396.c (its bank asset u2_speech.bin =
 * VOICES2 mission lumps, GetMissionSound = c396_sample, the SPU upload spot and channel rule).
 *  - C617 (CHI_C617=1), M23 'Car bomb': holdall = the first car target's slot; while the player drives it (our target follows the
 *    player's car: slot 0) and Mission.timer[0].count is a whole second (count == count / 3000 * 3000, != 0): StartSound(
 *    GetMissionSound(20), volume -1500, pitch 4096 - count / 750) at the car = the countdown beep, rising as the time runs out.
 *  - C614 (CHI_C614=1), M30 'Destroy the yard' (C4): TriggerEvent(1..3) (a detonator planted, event.c: SetMSoundVar(i)) ->
 *    Start3DSoundVolPitch(GetMissionSound(34) = the plant sound, Q[i - 1], -1000, 4096), then every planted bomb i ticks
 *    (GetMissionSound(20)) when (count / 3000) * 3000 == count - (300 + 500 i), pitch 4096 - count / 750, volume -1500, at Q[i];
 *    the detonation (event.c DetonatorTimer, all 3 planted): SetSpecialCamera(SPECIAL_CAMERA_SET) = VegasCameraHack[3..5]
 *    (-11285, 1559, 843824; 'hackCamera += 3' for M30) and events.cameraEvent = 1 (gStopPadReads) while the explosions run =
 *    the cutscene the user missed; Driver 1's fixed camera there (mode 5, tracking off) for the timeline's 200 frames.
 *  - C795 (CHI_C795=1, sub-switch of CHI_C617; Infrastructure #312, user probe 70 snap 20261203-235633), M35 'Boat jump' (Rio,
 *    the ship's detonators): mc_snd.c case 35 = case 30's sound code with its own Q (201520 / 201392 / 199376, -177, 385248 /
 *    389200 / 389200): TriggerEvent(1..3) -> plant sound GetMissionSound(34) (M35 lump 61 sample 0) at Q[i - 1], -1000, 4096,
 *    then per planted bomb GetMissionSound(20) (sample 4) on the same 300 + 500 i offsets, -1500, 4096 - count / 750. Q is
 *    fixed as in Driver 2 (the ship sails away from it at 6 a frame; Driver 2's sound stays there too). No detonation camera
 *    here (Rio's DetonatorTimer branch is #89's U2E2 event code).
 * Volume: Driver 2's -1500 / -1000 (1/100 dB) = 0.18 / 0.32 of full, the 3D ones x distance fade (0 at 16000 D2). One sample at a
 * time on one of Driver 1's one-shot channels 10..15 (locked while it plays), uploaded where C396 puts speech; a beep never
 * starts over running speech. PS1 (M8): Driver 2's own bank in SPU RAM + guest calls; host-only here. */
static int c617_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C617"); v = e && *e == '1'; } return v; }
static int c614_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C614"); v = e && *e == '1'; } return v; }
static int c795_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C795"); v = e && *e == '1'; } return v; }   /* C795 (#312), with CHI_C617 */
static int s6s_ch = -1; static uint32_t s6s_voice, s6s_at, s6s_start, s6s_len, s6s_adsr;
static void c6s_stop(void) {
    if (s6s_ch < 0) return;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)s6s_ch;
    if (psx_mod_read_word(ch + 0x1Cu) == s6s_at) {
        if (s6s_voice < 16u) spu_write(0x1F801D8Cu, 1u << s6s_voice);
        spu_write(0x1F801C08u + 16u * s6s_voice, s6s_adsr);
        psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 0);
    }
    s6s_ch = -1;
}
/* one Driver 2 mission sample: phrase -> GetMissionSound, vol = Driver 2 1/100 dB (-1500), pitch x 4096, at D2 (x, z) or (dist 0) */
static void c6s_play(int phrase, int vol, int pitch, int has_pos, int32_t x2, int32_t z2, const char* what) {
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    c6s_stop();                                           /* the previous one: unlocked (and keyed off if still ours) */
    if (s396_ch >= 0 || !c396_asset() || !s_bank4_skip || !s_sx_reg[1][1]) return;
    int rnd = (int)(((uint32_t)s_u2.frame * 1103515245u + 12345u) >> 16) % 5;
    int smp = c396_sample(s_u2.mission, phrase, rnd);
    const C396Bank* b = c396_find(c396_lump(s_u2.mission));
    if (!b || smp < 0 || smp >= b->n) return;
    double amp = pow(10.0, vol / 2000.0);
    if (has_pos) {
        double d = hypot((double)x2 - u2_to_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x18u), 0), (double)z2 - u2_to_d2((int32_t)psx_mod_read_word(U2_CAR0 + 0x20u), 1));
        amp *= d >= 16000.0 ? 0.0 : 1.0 - d / 16000.0;
    }
    if (amp <= 0.01) return;
    uint8_t* spu = spu_get_ram_ptr();
    uint32_t hi = s_sx_pmis ? s_sx_pmis : s_sx_reg[1][1], len = (b->size[smp] + 15u) & ~15u;
    if (!spu || hi < s_sx_reg[1][0] + len || hi > 0x80000u) return;
    uint32_t at = (hi - len) & ~15u;
    int c = -1; uint32_t bt = 0;
    for (int k = 10; k < 16; k++) {
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)k, tm = psx_mod_read_half(ch + 0x42u);
        if (psx_mod_read_byte(ch + 0x41u)) continue;
        if (!tm) { c = k; break; }
        if (!psx_mod_read_byte(ch + 0x40u) && (c < 0 || tm < bt)) { c = k; bt = tm; }
    }
    if (c < 0) return;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)c, mask = psx_mod_read_word(ch) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v >= 16u) return;
    memcpy(spu + at, b->data[smp], b->size[smp]);
    spu_write(0x1F801D8Cu, 1u << v);
    psx_mod_write_word(ch + 0x5Cu, 0); psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 1u);
    psx_mod_write_half(ch + 0x42u, 0); psx_mod_write_word(ch + 0x1Cu, at); psx_mod_write_word(ch + 0x44u, b->rate[smp]);
    uint32_t pt = (uint32_t)((uint64_t)b->rate[smp] * 4096u / 44100u * (uint32_t)(pitch > 256 ? pitch : 256) / 4096u);
    if (pt > 0x3FFFu) pt = 0x3FFFu;
    uint32_t va = (uint32_t)(0x3FFF * amp);
    s6s_adsr = spu_read(0x1F801C08u + 16u * v);
    spu_write(0x1F801C00u + 16u * v, va); spu_write(0x1F801C02u + 16u * v, va);
    spu_write(0x1F801C04u + 16u * v, pt);
    spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
    spu_write(0x1F801C08u + 16u * v, 0x00FFu); spu_write(0x1F801C0Au + 16u * v, 0x0000u);
    spu_write(0x1F801D88u, 1u << v);
    s6s_ch = c; s6s_voice = v; s6s_at = at; s6s_start = fc;
    s6s_len = (uint32_t)((uint64_t)b->size[smp] / 16u * 28u * 60u * 4096u / ((b->rate[smp] ? b->rate[smp] : 11025u) * (uint64_t)(pitch > 256 ? pitch : 256))) + 4u;
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C617 f%d %s: mission lump %d sample %d vol %d (x%.2f) pitch %d on channel %d voice %u SPU 0x%05X\n",
                          (int)s_u2.frame, what, b->lump, smp, vol, amp, pitch, c, (unsigned)v, (unsigned)at);
}
static const int32_t c614_q[3][3] = { { -12283, -275, 841243 }, { -13482, -250, 841184 }, { -14380, -276, 840579 } };   /* mc_snd.c case 30 Q */
static int32_t s617_prevc = -1; static int s617_holdall = -2, s614_planted, s614_cam;
static int32_t s614_save[8];
static const int32_t c795_q[3][3] = { { 201520, -177, 385248 }, { 201392, -177, 389200 }, { 199376, -177, 389200 } };   /* mc_snd.c case 35 Q */
static int s795_planted;
static void c617_frame(void) {                             /* u2_frame_entry, after the core's frame */
    if (s6s_ch >= 0 && psx_mod_read_word(0x800970D8u) - s6s_start > s6s_len) c6s_stop();   /* played out: the channel back to Driver 1 */
    if (!u2_on() || !s_u2_run || s_u2.magic != U2_MAGIC) { s617_prevc = -1; s617_holdall = -2; s614_planted = 0; s614_cam = 0; s795_planted = 0; return; }
    int32_t cnt = s_u2.timer[0].count, tu = s_u2.tunit > 0 ? s_u2.tunit : 3000;
    int32_t c3 = (int32_t)((int64_t)cnt * 3000 / tu), p3 = s617_prevc;   /* (Driver 2 units: 3000 a second) */
    s617_prevc = c3;
    if (c617_on() && s_u2.mission == 23) {
        if (s617_holdall == -2) {                            /* holdall = the first car target */
            s617_holdall = -1;
            for (int i = 0; i < U2_MAX_TARGETS; i++) if (u2_tgt(&s_u2, i)[T_TYPE] == TGT_CAR) { s617_holdall = i; break; }
        }
        if (s617_holdall >= 0 && !chi_c204_u2_foot() && u2_tgt(&s_u2, s617_holdall)[T_D6] == 0 && c3 > 0 && p3 > 0 && c3 / 3000 != p3 / 3000)
            c6s_play(20, -1500, 4096 - c3 / 750, 0, 0, 0, "car bomb countdown beep");
    }
    if (c614_on() && s_u2.mission == 30) {
        while (s614_planted < s_u2.det_count && s614_planted < 3) {   /* TriggerEvent(i) -> SetMSoundVar(i): the plant sound */
            const int32_t* q = c614_q[s614_planted];
            c6s_play(34, -1000, 4096, 1, q[0], q[2], "C4 planted");
            s614_planted++;
        }
        for (int i = 0; i < s614_planted && c3 > 0 && p3 > 0; i++) {   /* the ticks of the planted bombs */
            int32_t off = 300 + 500 * i;
            if ((c3 - off) / 3000 != (p3 - off) / 3000) c6s_play(20, -1500, 4096 - c3 / 750, 1, c614_q[i][0], c614_q[i][2], "C4 tick");
        }
        /* DetonatorTimer (all 3): SetSpecialCamera(SET) at VegasCameraHack[3..5], cameraEvent 1 (pads off) for the timeline */
        int det = s_u2.det_t > 0 && s_u2.det_n >= 3;
        if (det && !s614_cam) {
            s614_cam = 1;
            s614_save[0] = psx_mod_read_byte(KP_MODE); s614_save[1] = psx_mod_read_byte(KP_TRACK);
            s614_save[2] = (int16_t)psx_mod_read_half(KP_ANG + 2u); s614_save[3] = (int32_t)psx_mod_read_word(U2_OVERW);
            fprintf(stdout, "driver.chicago: U2 C614 f%d detonation: SetSpecialCamera(SET) at VegasCameraHack[3], pads off\n", (int)s_u2.frame);
        }
        if (s614_cam == 1 && det) {
            u2kp_code(1);
            psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
            psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(-11285, 0)); psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(843824, 1));
            psx_mod_write_half(KP_ANG + 2u, (uint16_t)(1559 & 4095));
            psx_mod_write_word(U2_OVERW, 1u);
        } else if (s614_cam == 1 && !det) {                 /* the timeline's end: Driver 1's camera back (the mission completes) */
            s614_cam = 2;
            psx_mod_write_byte(KP_MODE, (uint8_t)s614_save[0]); psx_mod_write_byte(KP_TRACK, (uint8_t)s614_save[1]);
            psx_mod_write_half(KP_ANG + 2u, (uint16_t)s614_save[2]); u2kp_code(0);
            if (!s_u2.over) psx_mod_write_word(U2_OVERW, (uint32_t)s614_save[3]);
        }
    }
    if (c617_on() && c795_on() && s_u2.mission == 35) {     /* C795 (#312): mc_snd.c case 35, the ship's detonators */
        if (s795_planted > s_u2.det_count) s795_planted = s_u2.det_count < 0 ? 0 : s_u2.det_count;   /* restart / rewind */
        int now = 0;
        while (s795_planted < s_u2.det_count && s795_planted < 3) {   /* TriggerEvent(i) -> SetMSoundVar(i): the plant sound */
            const int32_t* q = c795_q[s795_planted];
            c6s_play(34, -1000, 4096, 1, q[0], q[2], "ship bomb planted");
            s795_planted++; now = 1;
        }
        for (int i = 0; !now && i < s795_planted && c3 > 0 && p3 > 0; i++) {   /* the ticks (D2: 'else if', none in a plant frame) */
            int32_t off = 300 + 500 * i;
            if ((c3 - off) / 3000 != (p3 - off) / 3000) c6s_play(20, -1500, 4096 - c3 / 750, 1, c795_q[i][0], c795_q[i][2], "ship bomb tick");
        }
    }
}
