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
static int s139_active, s139_city = -1, s139_mission = -1, s139_copbank, s139_l1, s139_l2, s139_talk;
static uint32_t s139_base, s139_tab[32][4], s139_lastfc;
static uint8_t* s139_save;
static int s139_phr[7], s139_play[7], s139_pair;
static int s139_first, s139_ppk, s139_lasthead = -1, s139_lastphr = -1;
static uint32_t s139_rng = 0x139u;
static int c139_rand(void) { s139_rng = s139_rng * 1103515245u + 12345u; return (int)((s139_rng >> 16) & 0x7FFF); }
/* combined Driver 2 VOICES bank index -> (bank, sample) */
static int c139_sample(int phrase, const C139Bank** bo) {
    const C139Bank* b1 = c139_find(s139_l1); const C139Bank* b2 = c139_find(s139_l2);
    if (!b1 || !b2 || phrase <= 0) return -1;
    if (phrase < b1->n) { *bo = b1; return phrase; }
    if (phrase - b1->n < b2->n) { *bo = b2; return phrase - b1->n; }
    return -1;                                       /* (Driver 2's CopSay(17): beyond the bank = nothing) */
}
/* one phrase into slot k (id k139_id[k]); 0 = no such sample */
static int c139_load(int k, int phrase) {
    const C139Bank* b = NULL; int s = c139_sample(phrase, &b);
    uint8_t* spu = spu_get_ram_ptr();
    if (s < 0 || !spu || b->size[s] > k139_room[k]) return 0;
    uint32_t at = s139_base + k139_off[k], id = (uint32_t)k139_id[k];
    memcpy(spu + at, b->data[s], b->size[s]);
    psx_mod_write_word(C139_BANK3 + 16u * id, at); psx_mod_write_word(C139_BANK3 + 16u * id + 4u, b->size[s]);
    psx_mod_write_word(C139_BANK3 + 16u * id + 8u, 0u); psx_mod_write_word(C139_BANK3 + 16u * id + 12u, b->rate[s]);
    s139_phr[k] = phrase;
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
    if (c139_queued(k139_id[kp]) || c139_queued(k139_id[kd]) || cur == s139_base + k139_off[kp] || cur == s139_base + k139_off[kd]) {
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
static void c139_leave(void) {                       /* Driver 1's bank-3 block + table back */
    if (!s139_active) return;
    uint8_t* spu = spu_get_ram_ptr();
    if (spu && s139_save) memcpy(spu + s139_base, s139_save, C139_SPAN);
    for (uint32_t i = 0; i < 32u; i++) for (uint32_t w = 0; w < 4u; w++) psx_mod_write_word(C139_BANK3 + 16u * i + 4u * w, s139_tab[i][w]);
    s139_active = 0; s139_city = -1; s139_mission = -1;
    fprintf(stdout, "driver.chicago: C139 Driver 1's police radio restored\n");
}
static int c139_heading(void) {                      /* felony.c GetPlayerDirectionOfTravel: (dir + 512 & 4095) >> 10 */
    return (int)(((psx_mod_read_word(U2_CAR0 + 0xF8u) + 512u) & 4095u) >> 10);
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
    if (!s139_active) {
        uint32_t b = psx_mod_read_word(C139_BANK3) & ~15u;
        if (!b || b + C139_SPAN > 0x80000u || !spu_get_ram_ptr()) return;
        s139_base = b; s139_city = city; s139_mission = mission;
        s139_copbank = mission % 4 + 1;
        if (city & 2) { s139_l1 = 29 + (city & 1) * 8 + (city & 1) * 2; s139_l2 = 29 + (city & 1) * 10 + s139_copbank; }
        else { s139_l1 = 29 + (city & 3) * 4 + (city & 3); s139_l2 = 29 + (city & 3) * 5 + s139_copbank; }
        static const uint8_t nobank[] = { 1, 2, 3, 4, 6, 7, 9, 10, 11, 13, 14, 18, 19, 20, 22, 26, 28, 31, 33, 34, 38, 40 };
        s139_talk = 1;
        for (unsigned i = 0; i < sizeof nobank; i++) if (mission == nobank[i]) s139_talk = 0;
        if (!s139_save) s139_save = (uint8_t*)malloc(C139_SPAN);
        if (!s139_save) return;
        memcpy(s139_save, spu_get_ram_ptr() + b, C139_SPAN);
        for (uint32_t i = 0; i < 32u; i++) for (uint32_t w = 0; w < 4u; w++) s139_tab[i][w] = psx_mod_read_word(C139_BANK3 + 16u * i + 4u * w);
        for (uint32_t i = 0; i < 32u; i++) psx_mod_write_word(C139_BANK3 + 16u * i + 12u, 0u);   /* Driver 1's radio: nothing */
        s139_active = 1; s139_first = 1; s139_ppk = 0; s139_lasthead = -1; s139_lastphr = -1; s139_pair = 0;
        s139_rng = 0x139u + fc;
        for (int k = 0; k < 7; k++) { s139_phr[k] = 0; s139_play[k] = 0; }
        if (s139_talk) for (int k = 0; k < 3; k++) c139_load(k, c139_pick(k139_id[k]));
        fprintf(stdout, "driver.chicago: C139 city %d mission %d: Driver 2 cop phrases lumps %d / %d (cop_bank %d) on Driver 1's radio (bank 3 at SPU 0x%05X)%s\n",
                city, mission, s139_l1, s139_l2, s139_copbank, (unsigned)b, s139_talk ? "" : " - none in this mission (LoadLevelSFX)");
    }
    if (!s139_talk) return;
    uint32_t cur = psx_mod_read_word(C139_CH9 + 0x1Cu);
    for (int k = 0; k < 7; k++) {                     /* a slot played: Driver 1's trigger ids get Driver 2's next pick */
        int on = cur == s139_base + k139_off[k] && psx_mod_read_half(C139_CH9 + 0x42u) != 0u;   /* (+0x42: Driver 1's play time left) */
        if (on && !s139_play[k] && u2_log())
            fprintf(stdout, "driver.chicago: C139 f%u radio channel 9 plays id %d = Driver 2 phrase %d (SPU 0x%05X)\n", (unsigned)fc, k139_id[k], s139_phr[k], (unsigned)cur);
        if (!on && s139_play[k] && k < 3 && !c139_queued(k139_id[k])) c139_load(k, c139_pick(k139_id[k]));
        s139_play[k] = on;
    }
    static uint32_t lastgf;
    if (fc == lastgf) return;                          /* the ported triggers: once per game frame */
    lastgf = fc;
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
    s139_ppk = ppk; s139_lasthead = head;
}
