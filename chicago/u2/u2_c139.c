/* C139 (Infrastructure #198 round 3, user probe 56 F24, Strategy 22.11.: 'Driver 2 cop speech per city on Driver 1's own police
 * radio channel, no extra voice'). #included by u2_plugin.c after u2_c617.c; called every vblank from u2_mainmenu_vblank.
 * CHI_C139=1 (runtime, default OFF) + package asset assets/u2_copspeech.bin (build_package cop_speech_asset, CHI_C139=1 there).
 *
 * Driver 2 (REDRIVER2):
 *  - gamesnd.c LoadLevelSFX(missionNum): cop_bank = missionNum % 4 + 1; SOUND_BANK_VOICES = two VOICES2 lumps from
 *    SBK_COP_PHRASES_START 29: (GameLevel & 2) ? 29 + (lvl & 1) * 10 [+ cop_bank] : 29 + (lvl & 3) * 5 [+ cop_bank] = Chicago /
 *    Las Vegas 29 + 30..33, Havana 34 + 35..38, Rio 39 + 40..43 (first lump: 6 samples = directions 1..4 + phrase 5; second:
 *    11 samples = phrases 6..16); none in missions 1-4, 6, 7, 9-11, 13, 14, 18-20, 22, 26, 28, 31, 33, 34, 38, 40.
 *    Take a Drive (glaunch.c): missionNum = 50 + GameLevel * 2 + gWantNight.
 *  - CopSay(phrase, direction): PlaySpeech(phrase) (+ PlaySpeech(direction + 1) for phrase 10 with cop_bank 2 / 3, phrase 15 with
 *    cop_bank 1 / 4); DoSpeech: StartSound(chan, SOUND_BANK_VOICES, phrase, -1500, 4096).
 *  - Callers: felony.c NoteFelony type 3 -> CopSay(5), type 4 -> CopSay(7 + rnd & 1); cop_ai.c ControlCopDetection: the player
 *    lost (OutOfSightCount 256, first_offence 0) -> CopSay(12); position known again -> CopSay(10 + rnd % 2, heading);
 *    ControlCops: the pursuit starts (felony > 658 with the position known, first_offence) -> CopSay(9); the target's heading
 *    changes in a pursuit (TimeSinceLastSpeech > 720) -> CopSay(15 + phrase, heading) or CopSay(6) (damage > 3/4).
 * Driver 1: police radio = bank 3 (VOICES lump 1, SPU block 0x10000) played by its speech queue 0x800BC9BC (count, 7 ids at
 *    +4) -> FUN_8004CF50 -> FUN_8004D6B0(9, bank 3, id, ...) on channel 9; its triggers = the same rules (Driver 2's code came from
 *    Driver 1): FUN_800650E4 felony type 4 -> id 7, type 3 -> id 10; FUN_800635C0 the player lost (0x80097744 == 0x100, felony
 *    > 0x292) -> id 8. TimeSinceLastSpeech = 0x800974C0, player_position_known = 0x8009770C, felony 0x80097708.
 * Ours (C139 on, a Driver 2 city): Driver 1's bank-3 SPU block gets the city's Driver 2 phrases instead of its radio (the block's
 *    first 0xC800 B saved and put back when the city is left): ids 7 / 8 / 10 point at Driver 2's CopSay(7 | 8) / (12) / (5)
 *    (re-picked after each play, Random2 as Driver 2); Driver 2's own extra triggers (pursuit start 9, position regained 10 / 11 +
 *    heading, heading changes 15 / 16 + heading, 6) are pushed into Driver 1's queue as ids 20..23 (two phrase + two direction
 *    slots). Every other bank-3 id plays nothing (rate 0, as C540). So the phrases use Driver 1's channel 9 and its queue rules:
 *    no extra SPU voice. PS1 (M8): the per-city phrase banks would be the level's bank-3 lump on the D2 disc data; the slot
 *    uploads are SPU DMA from main RAM -> host-only here (NOTES host-only list). */
static int c139_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C139"); v = e && *e == '1'; } return v; }
#define C139_MAGIC 0x53433255u                     /* "U2CS" */
#define C139_BANK3 0x800BD074u                      /* Driver 1's bank-3 sample table: 32 x {addr, size, loop, rate} */
#define C139_Q     0x800BC9BCu                      /* Driver 1's speech queue: count, then 7 ids */
#define C139_CH9   (0x800BD498u + 0x84u * 9u)       /* channel 9 (police radio) */
#define C139_SPAN  0xC800u
/* C643 / C644 (Infrastructure #209, user probe-58 feedback 23.11.: 'Driver 2 police audio = a very high-pitched, fast noise' and
 * 'some police voice lines are still Driver 1's, e.g. when Tanner escapes the cops'). Cause (user log driver-20261123-185608:
 * channel 9 started at SPU 0x4DF30 / 0x44680 / 0x43E70 / 0x45120 / 0x45E40 = Driver 1's bank-3 entries 8 / 2 / 1 / 3 / 4): C139 took
 * the bank-3 table + block when IN_FRONTEND fell to 0, which can be BEFORE Driver 1's level sound load FUN_8004C29C (bank 0, then
 * bank 3 = VOICES lump 1 via FUN_8004E214: table memcpy + SpuWrite + base fix-up) - the log's 'C139 state f0' line, the frame
 * counter not yet running. The load then put Driver 1's 11 radio entries back at 11025 Hz while C139 believed it owned them:
 * Driver 1's 'lost him' (id 8, 0x4DF30) and other lines played as Driver 1's (C644), and every later C139 slot upload wrote Driver
 * 2 phrase data under Driver 1 entries 0-4 / 6 / 7, which then played from the middle of a 5000 / 6000 Hz phrase at 11025 Hz =
 * 1.8-2.2x too fast and high (C643). (The runner's Take a Ride path takes the block after the load, so #198's tests passed.)
 * CHI_C643 (runtime, default OFF): C139 takes the block only while the level runs (game frame counter >= 2 and ticking) and
 *   checks the table every vblank: one of its own entries moved = Driver 1 reloaded bank 3 -> taken again from the fresh load;
 *   any other entry with a rate is muted again (Driver 1's radio never plays in a Driver 2 city).
 * CHI_C644 (runtime, default OFF, needs C139): nothing of Driver 1's radio stays in SPU memory: the whole bank-3 block (Driver 1's
 *   64,964 B) is saved and filled with silent end blocks, every other table entry is cleared (address / size / rate 0), and the
 *   seven slots get room for every Driver 2 phrase (<= 10,976 B) and direction word (<= 4,976 B; the old 0x900 direction slots
 *   dropped Chicago's direction 2 / every city's direction 4). Driver 1 cities: untouched (C139 is off there). */
static int c643_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C643"); v = e && *e == '1'; } return v; }
static int c644_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C644"); v = e && *e == '1'; } return v; }
#define C644_SPAN  0x10000u                         /* Driver 1's bank-3 block (InitSound); its radio data = 0xFDC4 B */
typedef struct { int lump, n; uint32_t rate[12], size[12]; const uint8_t* data[12]; } C139Bank;
static C139Bank s139_bank[16]; static int s139_nbank, s139_state; static uint8_t* s139_buf;
static int c139_asset(void) {
    if (s139_state) return s139_state == 1;
    s139_state = -1;
    FILE* f = fopen(ASSET_ROOT "u2_copspeech.bin", "rb");
    if (!f) { fprintf(stdout, "driver.chicago: C139 no u2_copspeech.bin (package built without CHI_C139=1)\n"); return 0; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    s139_buf = n > 8 && n < (8 << 20) ? (uint8_t*)malloc((size_t)n) : NULL;
    if (s139_buf && fread(s139_buf, 1, (size_t)n, f) == (size_t)n && le32(s139_buf) == C139_MAGIC) {
        uint32_t cnt = le32(s139_buf + 4), p = 8;
        for (uint32_t k = 0; k < cnt && k < 16u && p + 8u <= (uint32_t)n; k++) {
            C139Bank* b = &s139_bank[s139_nbank];
            b->lump = (int)le32(s139_buf + p); b->n = (int)le32(s139_buf + p + 4); p += 8;
            int ok = b->n > 0 && b->n <= 12;
            for (int i = 0; ok && i < b->n; i++) {
                if (p + 12u > (uint32_t)n) { ok = 0; break; }
                b->rate[i] = le32(s139_buf + p); b->size[i] = le32(s139_buf + p + 4); p += 12;
                if (p + b->size[i] > (uint32_t)n || b->size[i] > 0x4000u) { ok = 0; break; }
                b->data[i] = s139_buf + p; p += b->size[i];
            }
            if (!ok) break;
            s139_nbank++;
        }
        s139_state = s139_nbank > 0 ? 1 : -1;
    }
    fclose(f);
    fprintf(stdout, "driver.chicago: C139 cop speech asset %s (%d banks)\n", s139_state == 1 ? "loaded" : "bad", s139_nbank);
    return s139_state == 1;
}
static const C139Bank* c139_find(int lump) {
    for (int i = 0; i < s139_nbank; i++) if (s139_bank[i].lump == lump) return &s139_bank[i];
    return NULL;
}
/* slots in the bank-3 block: {offset, room}; ids 7 / 8 / 10 = Driver 1's triggers, 20 / 21 phrases + 22 / 23 directions */
static const uint32_t k139_off[7] = { 0x0000u, 0x2C00u, 0x4C00u, 0x6C00u, 0x9100u, 0xB600u, 0xBF00u };
static const uint32_t k139_room[7] = { 0x2C00u, 0x2000u, 0x2000u, 0x2500u, 0x2500u, 0x0900u, 0x0900u };
static const int k139_id[7] = { 7, 8, 10, 20, 21, 22, 23 };
/* C644 layout: room = the largest Driver 2 sample of the slot's role over all 12 cop banks (VOICES2 29..43): id 7 = phrase 7 / 8
 * (10,976 B), id 8 = phrase 12 (7,728), id 10 = phrase 5 (7,472), ids 20 / 21 = phrases 6 / 9 / 10 / 11 / 15 / 16 (9,312), ids 22 / 23 =
 * directions 1-4 (4,976), then the loudhailer slot (phrases 13 / 14: 7,728) = 0xF410 B (Driver 1's radio: 0xFDC4 B) */
static const uint32_t k644_off[7] = { 0x0000u, 0x2AE0u, 0x4910u, 0x6640u, 0x8AA0u, 0xAF00u, 0xC270u };
static const uint32_t k644_room[7] = { 0x2AE0u, 0x1E30u, 0x1D30u, 0x2460u, 0x2460u, 0x1370u, 0x1370u };
#define C644_HAIL_OFF  0xD5E0u
#define C644_HAIL_ROOM 0x1E30u
#define C644_NEED      0xF410u
static int s644_lay;                                 /* the layout of the current take: 1 = C644's */
static uint32_t s139_span = C139_SPAN;
/* C850 (Infrastructure #362 COPVOICE, user probe 77 10.12.: 'when escaping the police it plays "stop your vehicle", it needs to say
 * we lost him; same when the police finds the player again'). Cause: Driver 2's SOUND_BANK_VOICES starts with the cop SIREN lump
 * (REDRIVER2 gamesnd.c:355-360 LoadLevelSFX loads SBK_COP_SIREN_START 69.. = 1 sample BEFORE the two phrase lumps; sound.c:1026-1046
 * LoadSoundBankDynamic appends per bank; gamesnd.c:194 CarHasSiren = VOICES sample 0), so CopSay / DoSpeech index p (gamesnd.c:
 * 806-812 StartSound(VOICES, p)) = directions lump sample p - 1 (p 1..6: directions 1..4 = GetPlayerDirectionOfTravel + 1, phrase
 * 5, phrase 6) and phrase lump sample p - 7 (p 7..17). C139 indexed the lumps from 0 = every Driver 2 phrase played the NEXT index:
 * lost CopSay(12) (cop_ai.c:896) played 13 = the loudhailer 'stop your vehicle' line; re-acquired CopSay(10 | 11) (cop_ai.c:938 /
 * :957) played 11 | 12; direction words one off (direction 4 = phrase 5's callout); the loudhailer (gamesnd.c:1383) 14 | 15;
 * heading CopSay(17) (cop_ai.c:1158, rnd % 3 = 2) played nothing. CHI_C850=1 (runtime, default OFF, needs CHI_C139; Driver 2
 * cities only - Driver 1 cities never reach C139): Driver 2's index (p - 1 into the lumps) + a slot layout whose rooms fit the
 * phrases each slot now carries (largest over all 12 cop banks: id 7 = 7 / 8 9,312 B, id 8 = 12 4,192, id 10 = 5 4,976, ids 20 / 21
 * = 6 / 9 / 10 / 11 / 15 / 16 / 17 10,976, ids 22 / 23 = directions 2,352; ends at 0xB050, the loudhailer slot 0xD5E0 unchanged).
 * Host-only like C139 (M8: the PS1 path = the same index rule in the bank-3 upload). */
static int c850_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C850"); v = e && *e == '1'; } return v; }
/* C858 (Infrastructure #368 COPRADIO, user 12.12.: 'the "we lost him" similar audios in rio are still wrong ... look at how driver 2
 * uses what audio files for what scenarios/events'). Audit of every cop-radio event against the REAL Driver 2 exe (USA v1.1
 * SLUS_011.61 disassembled: CopSay 0x800521C4, DoSpeech 0x8005262C, NoteFelony speech block 0x8004C650-0x8004C838 + jump table
 * 0x80010A28, ControlCops 0x8002DAA4-0x8002DC0C, ControlCopDetection 0x8002EFDC / 0x8002F0C0-0x8002F220, GetCarDirectionOfTravel
 * 0x8004D464). The sample per event (C850's VOICES index) is right in all 4 cities incl. Rio; three selection rules differ where
 * REDRIVER2's C source has operator-precedence slips (felony.c:200 / :208) or a dropped detail:
 *  - hit a car (felony type 4): Driver 2 speaks only when (rnd % 3) == 0 (andi 0xff + bnez), REDRIVER2 / C736 2 of 3 -> 1 of 3;
 *  - speeding / wrong way / no lights / reckless driving (types 2 / 8 / 9 / 10 -> the switch default, table 0x80010A28): Driver 2
 *    speaks when (rnd % 17) == 0: phrase = rnd & 3 (car damage > 3/4 MaxPlayerDamage) or rnd % 3, if last_cop_phrase differs and
 *    TimeSinceLastSpeech > 0: CopSay(phrase + 15, direction) / CopSay(6) (REDRIVER2's '(rnd % 17) & 0xFF == 0' = never; this
 *    event never played in ours). Driver 1 raises the same felony types (FUN_8001A9BC: 2 / 3 / 8 / 9 / 10 into FUN_800650E4)
 *    without a radio id, so a note is read from its FELONY_DATA 0x800988C8: reoccurrence delay rising from 0 (types with a
 *    reoccurrence delay) or occurrence >= maximum while the cops see the player (delay 0 = noted every such frame);
 *  - direction words: GetCarDirectionOfTravel adds 2 (opposite) while the car's wheel speed is negative (reversing; Driver 1 car
 *    +0x104 = hd.wheel_speed), ours never did.
 * Test aid CHI_C858_ALWAYS=1 (runner only, never in a probe): the 1-in-17 dice of the felony callout always pass.
 * Host-only like C139 / C736 (M8: integer rules over guest RAM, guest-portable). */
static int c858_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C858"); v = e && *e == '1'; } return v; }
static int c858_always(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C858_ALWAYS"); v = e && *e == '1'; } return v; }
static const uint32_t k850_off[7] = { 0x0000u, 0x2460u, 0x34C0u, 0x4830u, 0x7310u, 0x9DF0u, 0xA720u };
static const uint32_t k850_room[7] = { 0x2460u, 0x1060u, 0x1370u, 0x2AE0u, 0x2AE0u, 0x0930u, 0x0930u };
#define K139_OFF(k)  (s644_lay ? (c850_on() ? k850_off[k] : k644_off[k]) : k139_off[k])
#define K139_ROOM(k) (s644_lay ? (c850_on() ? k850_room[k] : k644_room[k]) : k139_room[k])
static int s139_active, s139_city = -1, s139_mission = -1, s139_copbank, s139_l1, s139_l2, s139_talk;
static uint32_t s139_base, s139_tab[32][4], s139_lastfc;
static uint8_t* s139_save;
static int s139_phr[7], s139_play[7], s139_pair;
static int s139_first, s139_ppk, s139_lasthead = -1, s139_lastphr = -1;
static uint32_t s139_rng = 0x139u;
static uint32_t s736_rate[7];                        /* C736 (#276): the rate word of each loaded slot */
static int c139_rand(void) { s139_rng = s139_rng * 1103515245u + 12345u; return (int)((s139_rng >> 16) & 0x7FFF); }
/* combined Driver 2 VOICES bank index -> (bank, sample) */
static int c139_sample(int phrase, const C139Bank** bo) {
    const C139Bank* b1 = c139_find(s139_l1); const C139Bank* b2 = c139_find(s139_l2);
    if (!b1 || !b2 || phrase <= 0) return -1;
    if (c850_on()) phrase--;                         /* C850: VOICES index 0 = the siren lump's sample (see K139_OFF) */
    if (phrase < b1->n) { *bo = b1; return phrase; }
    if (phrase - b1->n < b2->n) { *bo = b2; return phrase - b1->n; }
    return -1;                                       /* (Driver 2's CopSay(17): beyond the bank = nothing) */
}
/* one phrase into slot k (id k139_id[k]); 0 = no such sample */
static int c139_load(int k, int phrase) {
    const C139Bank* b = NULL; int s = c139_sample(phrase, &b);
    uint8_t* spu = spu_get_ram_ptr();
    if (s < 0 || !spu || b->size[s] > K139_ROOM(k)) return 0;
    uint32_t at = s139_base + K139_OFF(k), id = (uint32_t)k139_id[k];
    memcpy(spu + at, b->data[s], b->size[s]);
    psx_mod_write_word(C139_BANK3 + 16u * id, at); psx_mod_write_word(C139_BANK3 + 16u * id + 4u, b->size[s]);
    psx_mod_write_word(C139_BANK3 + 16u * id + 8u, 0u); psx_mod_write_word(C139_BANK3 + 16u * id + 12u, b->rate[s]);
    s139_phr[k] = phrase;
    s736_rate[k] = b->rate[s];                       /* C736: the slot's own rate (the gate puts it back) */
    return 1;
}
/* Driver 1's trigger ids -> Driver 2's phrase (felony.c / cop_ai.c), Random2 per pick */
static int c139_pick(int id) { return id == 7 ? 7 + (c139_rand() & 1) : id == 8 ? 12 : 5; }
static int c139_queued(int id) {
    int n = (int)psx_mod_read_word(C139_Q);
    for (int i = 0; i < n && i < 7; i++) if ((int)psx_mod_read_word(C139_Q + 4u + 4u * (uint32_t)i) == id) return 1;
    return 0;
}
static int c139_push(int id) {                       /* Driver 1's FUN_8004C96C (PlaySpeech): newest at +4, max 7 */
    int n = (int)psx_mod_read_word(C139_Q);
    if (n < 0 || n >= 7) return 0;
    for (int i = n - 1; i >= 0; i--) psx_mod_write_word(C139_Q + 8u + 4u * (uint32_t)i, psx_mod_read_word(C139_Q + 4u + 4u * (uint32_t)i));
    psx_mod_write_word(C139_Q + 4u, (uint32_t)id); psx_mod_write_word(C139_Q, (uint32_t)(n + 1));
    return 1;
}
/* CopSay(phrase, direction) into a free phrase / direction slot pair */
static void c139_copsay(int phrase, int dir, const char* why) {
    if (!s139_talk) return;
    int p = s139_pair, kp = 3 + p, kd = 5 + p;
    uint32_t cur = psx_mod_read_half(C139_CH9 + 0x42u) ? psx_mod_read_word(C139_CH9 + 0x1Cu) : 0u;
    if (c139_queued(k139_id[kp]) || c139_queued(k139_id[kd]) || cur == s139_base + K139_OFF(kp) || cur == s139_base + K139_OFF(kd)) {
        if (u2_log()) fprintf(stdout, "driver.chicago: C139 CopSay(%d) dropped (%s): both slots busy\n", phrase, why);
        return;
    }
    int withdir = (phrase == 10 && (s139_copbank == 2 || s139_copbank == 3)) || (phrase == 15 && (s139_copbank == 1 || s139_copbank == 4));
    if (!c139_load(kp, phrase)) { if (u2_log()) fprintf(stdout, "driver.chicago: C139 CopSay(%d) %s: no sample (Driver 2: nothing)\n", phrase, why); return; }
    if (!c139_push(k139_id[kp])) return;
    if (withdir && c139_load(kd, (dir & 3) + 1)) c139_push(k139_id[kd]);
    s139_pair ^= 1;
    if (u2_log()) fprintf(stdout, "driver.chicago: C139 f%u CopSay(%d, %d) %s: lumps %d / %d (cop_bank %d)%s -> Driver 1 radio ids %d%s\n",
                          (unsigned)psx_mod_read_word(0x800970D8u), phrase, dir, why, s139_l1, s139_l2, s139_copbank,
                          withdir ? " + direction" : "", k139_id[kp], withdir ? " + direction id" : "");
}
/* C644 loudhailer (CHI_C644_HAIL, runtime, default OFF, needs CHI_C139 + CHI_C644; Infrastructure #209 audit of every police voice
 * trigger): Driver 2's only cop voice that is NOT on the radio = gamesnd.c DoPoliceLoudhailer, called from DoDopplerSFX while
 * CopsCanSeePlayer and felony > FELONY_PURSUIT_MIN_VALUE (658): rnd = Random2(78), loudhail_time counts up to 275 (+1); the nearest
 * noisy car within 16384 of the camera that is a pursuer (not dying) says phrase 13 + rnd % 2 when loudhail_time > 275 and
 * rnd % 31 == 0, as Start3DTrackingSound(-1, SOUND_BANK_VOICES, ...) = a free channel at the car, volume 0, pitch 4096 + Doppler,
 * moved with the car (SetChannelPosition3 every frame, proximity 0); then loudhail_time = 0. Ours: the phrase in C644's hail slot
 * of the bank-3 block, one idle Driver 1 effect channel 10..15 locked for its length (as C590 D5), the volume / pan / Doppler
 * of C590's SetChannelPosition3 port (c590amb_mix) from the cop car (pursuer = Driver 1 cop model 1 with its siren on, car
 * +0x12E == 1; dying = AI record +0xD). Driver 1 has no loudhailer: nothing of Driver 1's is replaced. PS1 (M8): the trigger
 * and mix are integer guest-portable; the sample upload is part of C139's host-only bank-3 uploads (NOTES host-only list). */
static int c644h_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C644_HAIL"); v = e && *e == '1'; } return v; }
static void c590amb_mix(int32_t sx, int32_t sz, uint32_t rate, int32_t srcvol, int prox, int vel, uint32_t* vl, uint32_t* vr, uint32_t* pitch);
static int s644h_ch = -1, s644h_car, s644h_phr, s644h_time, s644h_vb;
static uint32_t s644h_voice, s644h_adsr, s644h_at, s644h_rate, s644h_end;
static void c644h_stop(const char* why) {
    if (s644h_ch < 0) return;
    uint32_t a = 0x800BD498u + 0x84u * (uint32_t)s644h_ch;
    if (psx_mod_read_word(a + 0x1Cu) == s644h_at) {      /* still ours: key off, Driver 1's envelope back, channel unlocked */
        uint32_t v = s644h_voice;
        if (v < 16u) spu_write(0x1F801D8Cu, 1u << v); else spu_write(0x1F801D8Eu, 1u << (v - 16u));
        spu_write(0x1F801C08u + 16u * v, s644h_adsr);
        psx_mod_write_byte(a + 0x40u, 0); psx_mod_write_byte(a + 0x41u, 0);
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: C644 f%u loudhailer off (channel %d, %s)\n", (unsigned)psx_mod_read_word(0x800970D8u), s644h_ch, why);
    s644h_ch = -1;
}
static void c644h_mix(void) {                         /* SetChannelPosition3 from the cop car, every vblank while it speaks */
    if (s644h_ch < 0) return;
    uint32_t a = 0x800BD498u + 0x84u * (uint32_t)s644h_ch, fc = psx_mod_read_word(0x800970D8u);
    if (psx_mod_read_word(a + 0x1Cu) != s644h_at || !psx_mod_read_byte(a + 0x41u)) { s644h_ch = -1; return; }   /* Driver 1 reset it */
    uint32_t endx = s644h_voice < 16u ? (spu_read(0x1F801D9Cu) >> s644h_voice) & 1u : 0u;
    if ((endx && ++s644h_vb > 3) || fc >= s644h_end || fc + 900u < s644h_end) { c644h_stop(endx ? "phrase done" : "time"); return; }
    uint32_t car = U2_CAR(s644h_car), vl, vr, p;
    int32_t cx = (int32_t)psx_mod_read_word(car + 0x18u), cz = (int32_t)psx_mod_read_word(car + 0x20u);
    if (!(cx | cz)) return;
    c590amb_mix(cx, cz, s644h_rate, 0, 0, 1, &vl, &vr, &p);
    spu_write(0x1F801C00u + 16u * s644h_voice, vl); spu_write(0x1F801C02u + 16u * s644h_voice, vr);
    spu_write(0x1F801C04u + 16u * s644h_voice, p);
}
static void c644h_frame(int32_t fel, int32_t ppk) {   /* DoPoliceLoudhailer, once per game frame */
    if (!c644h_on() || !s644_lay) return;
    int rnd = c139_rand() % 78;
    if (s644h_time <= 275) s644h_time++;
    if (ppk <= 0 || fel <= 658 || s644h_ch >= 0) return;   /* CopsCanSeePlayer (player_position_known), felony */
    if (c650_quiet()) return;                          /* C650 (#216): police buses never use the loudhailer (CHI_C650, default off) */
    static int every = -2;                             /* test aid CHI_C644_HAIL_EVERY=N (runner only): every N frames, no dice */
    if (every == -2) { const char* e = getenv("CHI_C644_HAIL_EVERY"); every = e && *e ? atoi(e) : -1; }
    if (every > 0 ? s644h_time < every : !(s644h_time > 275 && rnd == (rnd / 31) * 31)) return;
    int32_t lx = (int32_t)psx_mod_read_word(0x800BDCD8u), lz = (int32_t)psx_mod_read_word(0x800BDCD8u + 8u);
    int64_t lim = (int64_t)16384 * (s_d2sf_scale > 0 ? s_d2sf_scale : 65536) >> 16, best = -1;
    int bc = -1;
    for (int i = 1; i < U2_NTRAFFIC + 1; i++) {        /* the nearest pursuer within 16384 (Driver 2 units) of the camera */
        uint32_t car = U2_CAR(i), rec = U2_REC(i - 1);
        int32_t cx = (int32_t)psx_mod_read_word(car + 0x18u), cz = (int32_t)psx_mod_read_word(car + 0x20u);
        if (!(cx | cz) || (psx_mod_read_byte(rec + 0x10u) & 7u) != 1u || psx_mod_read_byte(car + 0x12Eu) != 1u || psx_mod_read_byte(rec + 0xDu)) continue;
        int64_t dx = (int64_t)cx - lx, dz = (int64_t)cz - lz;
        if (dx < -lim || dx > lim || dz < -lim || dz > lim) continue;
        int64_t d = dx * dx + dz * dz;
        if (best < 0 || d < best) { best = d; bc = i; }
    }
    if (bc < 0) return;
    const C139Bank* b = NULL; int phrase = 13 + rnd % 2, s = c139_sample(phrase, &b);
    uint8_t* spu = spu_get_ram_ptr();
    if (s < 0 || !spu || b->size[s] > C644_HAIL_ROOM || b->size[s] < 32u) return;
    int c = -1;
    for (int ch = 10; ch < 16; ch++) {                 /* GetFreeChannel: an idle Driver 1 effect channel */
        uint32_t a = 0x800BD498u + 0x84u * (uint32_t)ch;
        if (!psx_mod_read_byte(a + 0x41u) && !psx_mod_read_half(a + 0x42u)) { c = ch; break; }
    }
    if (c < 0) return;
    uint32_t a = 0x800BD498u + 0x84u * (uint32_t)c, mask = psx_mod_read_word(a) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v >= 16u) return;
    uint32_t at = s139_base + C644_HAIL_OFF, fc = psx_mod_read_word(0x800970D8u);
    memcpy(spu + at, b->data[s], b->size[s]);
    spu_write(0x1F801D8Cu, 1u << v);
    psx_mod_write_word(a + 0x5Cu, 0); psx_mod_write_byte(a + 0x40u, 0u); psx_mod_write_byte(a + 0x41u, 1u);
    psx_mod_write_half(a + 0x42u, 0); psx_mod_write_word(a + 0x1Cu, at); psx_mod_write_word(a + 0x44u, b->rate[s]);
    s644h_adsr = spu_read(0x1F801C08u + 16u * v);
    spu_write(0x1F801C00u + 16u * v, 0); spu_write(0x1F801C02u + 16u * v, 0);
    spu_write(0x1F801C04u + 16u * v, (b->rate[s] * 4096u / 44100u) & 0x3FFFu);
    spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
    spu_write(0x1F801C08u + 16u * v, 0x00FFu); spu_write(0x1F801C0Au + 16u * v, 0x0000u);
    spu_write(0x1F801D88u, 1u << v);
    s644h_ch = c; s644h_voice = v; s644h_at = at; s644h_rate = b->rate[s]; s644h_car = bc; s644h_phr = phrase;
    s644h_end = fc + (uint32_t)((uint64_t)b->size[s] / 16u * 28u * 60u / b->rate[s]) + 30u;  /* fallback (the voice's ENDX ends it) */
    s644h_vb = 0;
    s644h_time = 0;
    c644h_mix();
    if (u2_log()) fprintf(stdout, "driver.chicago: C644 f%u loudhailer: car %d says Driver 2 phrase %d (%u B, %u Hz) on channel %d voice %u SPU 0x%05X\n",
                          (unsigned)fc, bc, phrase, (unsigned)b->size[s], (unsigned)b->rate[s], c, (unsigned)v, (unsigned)at);
}
/* C736 (Infrastructure #276, user probe 67 29.11.: 'the police voicelines while being chased or when a chase ends etc ... need to
 * be reevaluated ... for all driver 2 cities only. check how driver 2 does it for every event'). Audit (REDRIVER2 gamesnd.c CopSay /
 * ControlSpeech, cop_ai.c ControlCops / ControlCopDetection, felony.c NoteFelony) against C139 / C644, every event:
 *  - felony callouts: felony.c NoteFelony speaks only 'if (first_offence == 0 && numActiveCops)': type 3 (red light) CopSay(5)
 *    when (rnd & 3) == 0, type 4 (hit a car) CopSay(7 + (rnd & 1)) unless '(rnd % 3) & 0xff != 0' (as REDRIVER2 compiles it:
 *    (rnd % 3) & 1 -> 2 of 3), other types nothing (the default branch is dead as written, #209). Driver 1's FUN_800650E4 pushes
 *    id 10 (type 3) / id 7 (type 4) on EVERY noted felony, before any pursuit and with no cop chasing -> ours called out every red
 *    light / scrape a patrol car saw (the main difference). Fix: the gate + dice are rolled every game frame and slots 7 / 10
 *    keep their rate only while Driver 2 would speak (rate 0 = Driver 1 plays nothing, as C540).
 *  - lost (cop_ai.c OutOfSightCount 256): CopSay(12) when first_offence == 0; Driver 1 (id 8) only with felony > 658 -> slot 8 is
 *    gated by first_offence, and the case felony <= 658 is said here.
 *  - position known again (player_position_known == 1, first_offence 0): CopSay(10 | 11, heading), said_picked_up = 1 (as before).
 *  - 'picked up' (was missing): CopsCanSeePlayer again after a short loss (< 256 frames), first_offence 0, said_picked_up 0:
 *    Random2(2) % 5 == 0 and the heading differs -> CopSay(10 | 11, heading); said_picked_up 1 until the cops lose sight.
 *  - heading phrases in a pursuit (ControlCops): only with CopsCanSeePlayer, numActiveCops != 0, felony > 658,
 *    TimeSinceLastSpeech > 720 and the target's hd.speed (Driver 1 car +0x108) > 20; LastHeading moves only inside that block
 *    (ours moved it every frame: a turn taken while TimeSinceLastSpeech <= 720 was never said; no sight / cop / speed gates).
 *    TimeSinceLastSpeech here = frames since the last AUDIBLE phrase (Driver 1's 0x800974C0 is also reset by its silent radio
 *    chatter ids, which Driver 2 does not have).
 *  - pursuit start CopSay(9) once per level (first_offence), loudhailer (C644), no speech for roadblocks / wrecked cops / arrest
 *    (Driver 2 has none): unchanged.
 * CHI_C736=1 (runtime, default OFF, inside CHI_C139; Driver 2 cities only). Host-only like C139 (M8: the gate = bank-3 rate words,
 * guest data). Log (CHI_U2_LOG): 'C736' lines (every CopSay, sight changes, gate changes). */
static int c736_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C736"); v = e && *e == '1'; } return v; }
static int s736_say7, s736_say10, s736_say8, s736_lasthead = -1, s736_picked, s736_seen;
static uint32_t s736_tsls, s736_oos;
static int c736_active_cops(void) {                  /* numActiveCops: AI records in pursuit (state 4), not dying (+0xD) */
    int n = 0;
    for (int k = 0; k < 23; k++) {
        uint32_t r = 0x80098950u + 0x50u * (uint32_t)k;
        if (psx_mod_read_byte(r + 1u) == 4u && psx_mod_read_byte(r + 0xDu) == 0u) n++;
    }
    return n;
}
static void c736_gate(void) {                        /* every vblank: slots 7 / 8 / 10 speak only while Driver 2 would */
    if (!c736_on() || !s139_active || !s139_talk) return;
    const int want[3] = { s736_say7, s736_say8, s736_say10 };
    for (int k = 0; k < 3; k++) {
        if (!s139_phr[k] || !s736_rate[k]) continue;
        uint32_t a = C139_BANK3 + 16u * (uint32_t)k139_id[k] + 12u, r = want[k] ? s736_rate[k] : 0u;
        if (psx_mod_read_word(a) != r) psx_mod_write_word(a, r);
    }
}
static void c736_copsay(int phrase, int dir, const char* why) {
    if (u2_log()) fprintf(stdout, "driver.chicago: C736 f%u CopSay(%d, %d) %s\n", (unsigned)psx_mod_read_word(0x800970D8u), phrase, dir, why);
    c139_copsay(phrase, dir, why);
}
#define C858_FEL 0x800988C8u                       /* Driver 1's FELONY_DATA: occurrence {cur, max} x 11, reoccurrence at +0x2C */
static int16_t s858_reocc[11]; static int s858_init;
static void c858_felony(int seen, int ncops, int head) {   /* Driver 2 NoteFelony's switch default (0x8004C738), once per game frame */
    static const uint8_t types[4] = { 2, 8, 9, 10 };
    int copson = psx_mod_read_word(0x80096770u) != 0u;
    for (int i = 0; i < 4; i++) {
        uint32_t t = types[i];
        int16_t oc = (int16_t)psx_mod_read_half(C858_FEL + 4u * t), om = (int16_t)psx_mod_read_half(C858_FEL + 4u * t + 2u);
        int16_t rc = (int16_t)psx_mod_read_half(C858_FEL + 0x2Cu + 4u * t), rm = (int16_t)psx_mod_read_half(C858_FEL + 0x2Eu + 4u * t);
        int noted = rm > 0 ? (s858_init && rc > s858_reocc[t]) : (copson && seen && oc >= om && rc == 0);
        s858_reocc[t] = rc;
        if (!noted || s139_first || !ncops) continue;   /* 'first_offence == 0 && numActiveCops' */
        int rnd = c139_rand() & 0xFF;                   /* Random2(1) as a char */
        if (rnd % 17 != 0 && !c858_always()) continue;
        uint32_t mx = psx_mod_read_half(U2_MAXDMG), dmg = psx_mod_read_half(U2_CAR0 + 0x17Cu);
        int phrase = mx && dmg * 4u > mx * 3u ? (rnd & 3) : rnd % 3;
        if (u2_log()) fprintf(stdout, "driver.chicago: C858 f%u felony type %u noted, dice passed: phrase %d (last %d, tsls %u)\n",
                              (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)t, phrase, s139_lastphr, (unsigned)s736_tsls);
        if (s139_lastphr != phrase && s736_tsls > 0u) {
            c736_copsay(phrase < 3 ? phrase + 15 : 6, head, t == 2 ? "felony speeding" : t == 8 ? "felony wrong way" : t == 9 ? "felony no lights" : "felony reckless");
            s139_lastphr = phrase;
        }
    }
    s858_init = 1;
}
/* C836 (#351, runtime CHI_C836, default OFF): a queued phrase that will be heard (a Driver 2 phrase slot with its rate set, or a
 * bank-4 mission line >= 100) counts as started for TimeSinceLastSpeech, as Driver 2's ControlSpeech starts it in the same frame. */
static int c836_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C836"); v = e && *e == '1'; } return v; }
static int c836_queued_audible(int qn) {
    for (int k = 0; k < qn && k < 7; k++) {
        uint32_t id = psx_mod_read_word(C139_Q + 4u + 4u * (uint32_t)k);
        if (id >= 100u) return 1;
        if (id < 32u && psx_mod_read_word(C139_BANK3 + 16u * id + 12u) != 0u) return 1;
    }
    return 0;
}
static void c736_frame(int32_t fel, int32_t ppk, int head) {   /* once per game frame, in Driver 2's order (ControlCops) */
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int seen = psx_mod_read_word(0x80097704u) != 0u;           /* CopsCanSeePlayer (Driver 1 FUN_800635C0) */
    int ncops = c736_active_cops();
    int playing = psx_mod_read_half(C139_CH9 + 0x42u) != 0u, qn = (int)psx_mod_read_word(C139_Q);
    {   /* TimeSinceLastSpeech: ControlSpeech counts while the queue is empty, 0 at each phrase start (audible ones here) */
        static uint32_t lastcur;
        uint32_t cur = playing ? psx_mod_read_word(C139_CH9 + 0x1Cu) : 0u;
        int ours = 0;
        for (int k = 0; k < 7; k++) if (cur && cur == s139_base + K139_OFF(k) && s139_phr[k]) ours = 1;
        if (ours && cur != lastcur) s736_tsls = 0;
        else if (qn < 1) s736_tsls++;
        else if (c836_on() && !playing && c836_queued_audible(qn)) s736_tsls = 0;   /* C836: Driver 2 starts a queued phrase in the
                                                     * same StepSim (ControlCops -> SoundTasks -> ControlSpeech -> DoSpeech:
                                                     * TimeSinceLastSpeech = 0); Driver 1 keys it a frame or two later, so without
                                                     * this the next frame's heading gate saw the old count (pursuit start CopSay(9)
                                                     * + a heading phrase one frame later, #351 Havana f1720 / f1721) */
        lastcur = ours ? cur : 0u;
    }
    /* ControlCops: the heading phrases (LastHeading moves only inside the block) */
    int heading = s736_lasthead;
    if (!s139_first && seen && ncops) {
        if (fel > 658 && s736_tsls > 720u && (int32_t)psx_mod_read_word(U2_CAR0 + 0x108u) > 20) {
            heading = head;
            if (heading != s736_lasthead) {
                uint32_t mx = psx_mod_read_half(U2_MAXDMG), dmg = psx_mod_read_half(U2_CAR0 + 0x17Cu);
                int rnd = c139_rand() & 0xFF;
                int phrase = mx && dmg * 4u > mx * 3u ? rnd % 4 : rnd % 3;
                if (s139_lastphr != phrase) {
                    c736_copsay(phrase < 3 ? phrase + 15 : 6, heading, "heading changed");
                    s139_lastphr = phrase;
                }
            }
        }
    }
    s736_lasthead = heading;
    /* ControlCopDetection: lost / position known again / picked up */
    uint32_t oos = psx_mod_read_word(0x80097744u);              /* OutOfSightCount */
    if (oos == 0x101u && s736_oos != 0x101u && !s139_first && fel <= 658)   /* Driver 1 says id 8 itself above 658 */
        c736_copsay(12, 0, "lost (felony <= 658)");
    if (oos == 0x101u && s736_oos != 0x101u && u2_log())
        fprintf(stdout, "driver.chicago: C736 f%u lost (OutOfSightCount 256, felony %d, first %d)\n", (unsigned)fc, (int)fel, s139_first);
    s736_oos = oos;
    if (ppk == 1 && s139_ppk <= 0 && !s139_first) {
        c736_copsay(10 + (c139_rand() % 2), head, "position known again");
        s736_picked = 1; s736_lasthead = head;
    }
    if (!seen) s736_picked = 0;
    else if (!s139_first && !s736_picked) {
        int rnd = c139_rand() & 0xFFFF;
        if (rnd % 5 == 0 && head != s736_lasthead) c736_copsay(rnd % 2 + 10, head, "picked up");
        s736_picked = 1; s736_lasthead = head;
    }
    /* the pursuit starts (felony > 658 with the position known): CopSay(9) once (first_offence) */
    if (ppk > 0 && fel > 658 && s139_first) {
        c736_copsay(9, 0, "pursuit starts");
        s139_first = 0; s736_picked = 1;
    }
    /* NoteFelony's speech gate for Driver 1's own callouts this frame (the dice of Driver 2's Random2(1)) */
    int gate = !s139_first && ncops > 0, rnd = c139_rand() & 0xFF;
    int n7 = gate && (c858_on() ? (rnd % 3) == 0 : ((rnd % 3) & 1) == 0), n10 = gate && (rnd & 3) == 0, n8 = !s139_first;
    if (c858_on()) c858_felony(seen, ncops, head);   /* C858: Driver 2's callout on speeding / wrong way / no lights / reckless */
    if (u2_log() && (gate != (s736_say8 && ncops > 0)) && (fc % 60u) == 0u)
        fprintf(stdout, "driver.chicago: C736 f%u gate: first %d cops %d seen %d felony %d known %d tsls %u\n", (unsigned)fc,
                s139_first, ncops, seen, (int)fel, (int)ppk, (unsigned)s736_tsls);
    s736_say7 = n7; s736_say10 = n10; s736_say8 = n8;
    if (u2_log() && seen != s736_seen)
        fprintf(stdout, "driver.chicago: C736 f%u cops %s (felony %d, known %d, cops %d)\n", (unsigned)fc, seen ? "see the player" : "lost sight",
                (int)fel, (int)ppk, ncops);
    s736_seen = seen;
    c736_gate();
    c644h_frame(fel, ppk);                             /* C644: Driver 2's DoPoliceLoudhailer (CHI_C644_HAIL) */
    s139_ppk = ppk; s139_lasthead = head;
}
static void c139_leave(void) {                       /* Driver 1's bank-3 block + table back */
    c644h_stop("level left");
    if (!s139_active) return;
    uint8_t* spu = spu_get_ram_ptr();
    if (spu && s139_save) memcpy(spu + s139_base, s139_save, s139_span);
    for (uint32_t i = 0; i < 32u; i++) for (uint32_t w = 0; w < 4u; w++) psx_mod_write_word(C139_BANK3 + 16u * i + 4u * w, s139_tab[i][w]);
    s139_active = 0; s139_city = -1; s139_mission = -1;
    fprintf(stdout, "driver.chicago: C139 Driver 1's police radio restored\n");
}
static int c139_heading(void) {                      /* felony.c GetPlayerDirectionOfTravel: (dir + 512 & 4095) >> 10 */
    int h = (int)(((psx_mod_read_word(U2_CAR0 + 0xF8u) + 512u) & 4095u) >> 10);
    if (c858_on() && (int32_t)psx_mod_read_word(U2_CAR0 + 0x104u) < 0) h = (h + 2) & 3;   /* C858: wheel speed < 0 (0x8004D480) */
    return h;
}
static void c139_vblank(void) {
    if (!c139_on()) return;
    int city = d2_city();
    if (city < 0 || psx_mod_read_word(IN_FRONTEND) != 0u || !psx_mod_game_started()) { c139_leave(); return; }
    if (!c139_asset()) return;
    int night = s_chi_night ? 1 : 0;
    int mission = (u2_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.mission > 0) ? s_u2.mission : 50 + city * 2 + night;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (s139_active && (city != s139_city || mission != s139_mission || fc + 30u < s139_lastfc)) c139_leave();   /* new level */
    s139_lastfc = fc;
    static uint32_t s643_vbfc;                         /* C643: the game frame counter seen at the last vblank */
    int ticking = fc != s643_vbfc;
    s643_vbfc = fc;
    if (s139_active && (c643_on() || s644_lay)) {      /* C643 / C644: the table is still the one C139 wrote */
        int moved = 0, muted = 0;
        for (int k = 0; k < 7; k++)
            if (s139_phr[k] && psx_mod_read_word(C139_BANK3 + 16u * (uint32_t)k139_id[k]) != s139_base + K139_OFF(k)) moved = 1;
        for (uint32_t i = 0; i < 32u && !moved; i++) {
            int ours = 0;
            for (int k = 0; k < 7; k++) if ((uint32_t)k139_id[k] == i && s139_phr[k]) ours = 1;
            if (ours) continue;
            uint32_t e = C139_BANK3 + 16u * i;
            if (s644_lay && i >= 3u && psx_mod_read_word(e) != 0u) { moved = 1; break; }   /* C644 cleared every other address: a reload
                                                         * (entries 0-2: Havana night's song samples 32-34 land there, C155) */
            if (psx_mod_read_word(e + 12u) != 0u) { psx_mod_write_word(e + 12u, 0u); muted++; }
        }
        if (moved) {                                    /* Driver 1's level sound load wrote bank 3 again: its fresh table + block are
                                                         * the originals -> no restore; taken again once the level's frames run */
            fprintf(stdout, "driver.chicago: C643 f%u Driver 1 reloaded its police radio (bank 3) after C139 took it: taken again\n", (unsigned)fc);
            c644h_stop("radio taken again");
            s139_active = 0;
            return;
        }
        if (muted) {
            static int nlog;
            if (nlog++ < 8) fprintf(stdout, "driver.chicago: C643 f%u %d Driver 1 radio rate word(s) set again by someone: muted\n", (unsigned)fc, muted);
        }
    }
    if (s139_active) c644h_mix();                      /* C644 loudhailer: volume / pan / Doppler from its cop car */
    if (!s139_active) {
        if (c643_on() && !(fc >= 2u && ticking)) return;   /* C643: only while the level runs (after Driver 1's level sound load) */
        uint32_t b = psx_mod_read_word(C139_BANK3) & ~15u;
        if (c643_on() || c644_on()) {                   /* bank 3's own SPU base (InitSound), not entry 0 (Havana night's song
                                                         * writes its samples 32-34 over entries 0-2: NOTES C155 bug 1) */
            uint32_t bb = psx_mod_read_word(0x800BD484u + 12u) & ~15u;
            if (bb >= 0x1000u && bb < 0x80000u) b = bb;
        }
        s644_lay = 0; s139_span = C139_SPAN;
        if (c644_on()) {                                /* C644: the whole block (up to bank 4's base) */
            uint32_t b4 = psx_mod_read_word(0x800BD484u + 16u) & ~15u, span = C644_SPAN;
            if (b4 > b && b4 - b < span) span = b4 - b;
            if (b + span > 0x80000u) span = b < 0x80000u ? 0x80000u - b : 0u;
            if (span >= C644_NEED) { s644_lay = 1; s139_span = span; }
            else fprintf(stdout, "driver.chicago: C644 bank-3 block only 0x%X B at SPU 0x%05X: the old C139 layout\n", (unsigned)span, (unsigned)b);
        }
        if (!b || b + s139_span > 0x80000u || !spu_get_ram_ptr()) return;
        s139_base = b; s139_city = city; s139_mission = mission;
        s139_copbank = mission % 4 + 1;
        if (city & 2) { s139_l1 = 29 + (city & 1) * 8 + (city & 1) * 2; s139_l2 = 29 + (city & 1) * 10 + s139_copbank; }
        else { s139_l1 = 29 + (city & 3) * 4 + (city & 3); s139_l2 = 29 + (city & 3) * 5 + s139_copbank; }
        static const uint8_t nobank[] = { 1, 2, 3, 4, 6, 7, 9, 10, 11, 13, 14, 18, 19, 20, 22, 26, 28, 31, 33, 34, 38, 40 };
        s139_talk = 1;
        for (unsigned i = 0; i < sizeof nobank; i++) if (mission == nobank[i]) s139_talk = 0;
        if (!s139_save) s139_save = (uint8_t*)malloc(C644_SPAN);
        if (!s139_save) return;
        memcpy(s139_save, spu_get_ram_ptr() + b, s139_span);
        for (uint32_t i = 0; i < 32u; i++) for (uint32_t w = 0; w < 4u; w++) s139_tab[i][w] = psx_mod_read_word(C139_BANK3 + 16u * i + 4u * w);
        for (uint32_t i = 0; i < 32u; i++) psx_mod_write_word(C139_BANK3 + 16u * i + 12u, 0u);   /* Driver 1's radio: nothing */
        if (s644_lay) {                                 /* C644: no Driver 1 radio byte / table entry left */
            uint8_t* spu = spu_get_ram_ptr() + b;
            for (uint32_t i = 0; i < s139_span; i += 16u) { memset(spu + i, 0, 16u); spu[i + 1] = 0x01u; }   /* silent end blocks */
            for (uint32_t i = 0; i < 32u; i++) for (uint32_t w = 0; w < 3u; w++) psx_mod_write_word(C139_BANK3 + 16u * i + 4u * w, 0u);
        }
        s139_active = 1; s139_first = 1; s139_ppk = 0; s139_lasthead = -1; s139_lastphr = -1; s139_pair = 0;
        s858_init = 0;                                  /* C858: the felony sampler takes its first sample again */
        s139_rng = 0x139u + fc;
        for (int k = 0; k < 7; k++) { s139_phr[k] = 0; s139_play[k] = 0; }
        if (s139_talk) for (int k = 0; k < 3; k++) c139_load(k, c139_pick(k139_id[k]));
        fprintf(stdout, "driver.chicago: C139 city %d mission %d: Driver 2 cop phrases lumps %d / %d (cop_bank %d) on Driver 1's radio (bank 3 at SPU 0x%05X)%s\n",
                city, mission, s139_l1, s139_l2, s139_copbank, (unsigned)b, s139_talk ? "" : " - none in this mission (LoadLevelSFX)");
        if (c643_on() || s644_lay)
            fprintf(stdout, "driver.chicago: C643 f%u radio taken while the level runs%s (block 0x%X B)\n", (unsigned)fc,
                    s644_lay ? "; C644: Driver 1's radio data cleared from SPU, its table entries cleared" : "", (unsigned)s139_span);
    }
    if (!s139_talk) return;
    uint32_t cur = psx_mod_read_word(C139_CH9 + 0x1Cu);
    for (int k = 0; k < 7; k++) {                     /* a slot played: Driver 1's trigger ids get Driver 2's next pick */
        int on = cur == s139_base + K139_OFF(k) && psx_mod_read_half(C139_CH9 + 0x42u) != 0u;   /* (+0x42: Driver 1's play time left) */
        if (on && !s139_play[k] && u2_log())
            fprintf(stdout, "driver.chicago: C139 f%u radio channel 9 plays id %d = Driver 2 phrase %d (SPU 0x%05X)\n", (unsigned)fc, k139_id[k], s139_phr[k], (unsigned)cur);
        if (!on && s139_play[k] && k < 3 && !c139_queued(k139_id[k])) c139_load(k, c139_pick(k139_id[k]));
        s139_play[k] = on;
    }
    c736_gate();                                       /* C736: slots 7 / 8 / 10 gated (a re-pick above wrote the rate back) */
    static uint32_t lastgf;
    if (fc == lastgf) return;                          /* the ported triggers: once per game frame */
    lastgf = fc;
    {   /* C643 test aid CHI_C643_RELOAD=F (runner only, never in a probe): at game frame F Driver 1's bank-3 load is replayed
         * (its table + radio data back, as FUN_8004E214 writes them) while C139 holds the block = the user's probe-58 order
         * (Driver 1's level sound load after C139's take), which the runner's fast level start does not hit by itself */
        static int rl = -2;
        if (rl == -2) { const char* e = getenv("CHI_C643_RELOAD"); rl = e && *e ? atoi(e) : -1; }
        if (rl > 0 && fc == (uint32_t)rl && s139_save && spu_get_ram_ptr()) {
            memcpy(spu_get_ram_ptr() + s139_base, s139_save, s139_span);
            for (uint32_t i = 0; i < 32u; i++) for (uint32_t w = 0; w < 4u; w++) psx_mod_write_word(C139_BANK3 + 16u * i + 4u * w, s139_tab[i][w]);
            fprintf(stdout, "driver.chicago: C643 f%u test aid: Driver 1's bank-3 load replayed (table + radio data)\n", (unsigned)fc);
        }
    }
    {   /* test aid CHI_C139_SAY="p,p,.." (runner only, never in a probe): every 150 game frames the next phrase as CopSay(p, heading)
         * (p < 0: Driver 1's own trigger id -p pushed into its queue, e.g. -10 = a type-3 felony callout) */
        static int na = -1, ai; static int ap[16];
        if (na < 0) { na = 0; const char* e = getenv("CHI_C139_SAY"); while (e && *e && na < 16) { ap[na++] = atoi(e); e = strchr(e, ','); if (e) e++; } }
        if (na > 0 && fc > 120u && (fc % 150u) == 0u) {
            int p = ap[ai++ % na];
            if (p < 0) { c139_push(-p); if (u2_log()) fprintf(stdout, "driver.chicago: C139 f%u test: Driver 1 trigger id %d queued\n", (unsigned)fc, -p); }
            else c139_copsay(p, c139_heading(), "test aid");
        }
    }
    int32_t fel = (int32_t)psx_mod_read_word(U2_FELONY), ppk = (int32_t)psx_mod_read_word(U2_PURSUIT);
    int head = c139_heading();
    int pursuit = ppk > 0 && fel > 658;
    if (c736_on()) { c736_frame(fel, ppk, head); return; }    /* C736 (#276): Driver 2's order and gates */
    if (u2_log() && (fc % 900u) == 0u)                 /* (log: the cop state the triggers read, every 30 s) */
        fprintf(stdout, "driver.chicago: C139 state f%u felony %d known %d first %d queue %u since-speech %u cops-on %u ch9 %05X/%u\n", (unsigned)fc, (int)fel, (int)ppk,
                s139_first, (unsigned)psx_mod_read_word(C139_Q), (unsigned)psx_mod_read_word(0x800974C0u), (unsigned)psx_mod_read_word(0x80096770u),
                (unsigned)psx_mod_read_word(C139_CH9 + 0x1Cu), (unsigned)psx_mod_read_half(C139_CH9 + 0x42u));
    if (pursuit && s139_first) {                       /* cop_ai.c ControlCops: the pursuit starts */
        c139_copsay(9, 0, "pursuit starts");
        s139_first = 0;
    } else if (!s139_first && ppk >= 1 && s139_ppk <= 0) {   /* ControlCopDetection: the position known again */
        c139_copsay(10 + (c139_rand() % 2), head, "position known");
        s139_lasthead = head;
    } else if (!s139_first && pursuit && head != s139_lasthead && s139_lasthead >= 0) {   /* ControlCops: the heading changed */
        uint32_t mx = psx_mod_read_half(U2_MAXDMG), dmg = psx_mod_read_half(U2_CAR0 + 0x17Cu);
        int phrase = mx && dmg * 4u > mx * 3u ? c139_rand() % 4 : c139_rand() % 3;
        if (s139_lastphr != phrase && psx_mod_read_word(0x800974C0u) > 720u) {
            c139_copsay(phrase < 3 ? phrase + 15 : 6, head, "heading changed");
            s139_lastphr = phrase;
        }
    }
    c644h_frame(fel, ppk);                             /* C644: Driver 2's DoPoliceLoudhailer (CHI_C644_HAIL) */
    s139_ppk = ppk; s139_lasthead = head;
}
