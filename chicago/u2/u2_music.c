/* C319 (Infrastructure #102, 10.11., user probe 46: 'different music plays depending on the mission and its state in driver 2.
 * implement it so the right music always plays at the right times; load the music into memory correctly per mission').
 * #included by u2_plugin.c. CHI_C319 (runtime getenv, default ON since #102's second window; =0 = the Take a Ride rule: the city's day /
 * night song or the C174 weather's song).
 *
 * Driver 2 (REDRIVER2 main.c GameInit + gamesnd.c InitMusic / FunkUpDaBGMTunez + cop_ai.c ControlCops / CopControl1):
 *  - the song (MUSIC.BIN entry) = musicType by the city and the mission number's parity: Chicago 2 / odd 6, Havana 1 / odd 5,
 *    Las Vegas 3 / odd 0, Rio 4 / odd 7. Our package's music.bin holds Driver 2's 8 songs in slots 8..15 (C155: Chicago 8 / 9
 *    = D2 2 / 6, Havana 10 / 11 = 1 / 5, Las Vegas 12 / 13 = 3 / 0, Rio 14 / 15 = 4 / 7), i.e. slot = the city's song_base +
 *    (mission & 1). Driver 1's loader (0x8004D208) loads that song's XM + bank into the music block at the level start (the
 *    music word, MUSIC_SELECT), so the mission's own song is the one in SPU RAM; no other song is loaded. Weather and time of
 *    day do not change it (Driver 2 has no such rule; the C174 Take a Ride rule played another city's song in the rain /
 *    dawn / dusk missions).
 *  - missions 2, 3, 6, 11, 13, 14, 19, 26, 28, 34, 38 start with the chase music (GameInit: FunkUpDaBGMTunez(1) =
 *    Song_SetPos = xm_coptrackpos[song], copmusic 1).
 *  - a pursuit starts it (CopControl1: player_position_known > 0 and felony > FELONY_PURSUIT_MIN_VALUE 658 ->
 *    FunkUpDaBGMTunez(1)); losing the cops ends it (ControlCopDetection: OutOfSightCount reaches 256 while first_offence is 0,
 *    i.e. after the level's first pursuit -> FunkUpDaBGMTunez(0) = Song_SetPos 0, the normal music again).
 *  - mission complete / failed: EnablePause -> PauseSound (music stops under the end screen) = Driver 1's end-of-game menu.
 *  - in-game cutscenes keep the XM running (their XA speech = mc_snd.c xa_data / RequestXA is not music; not ported here).
 * Driver 1 (copmusic 0x80096C70, FUN_8004CF50): starts the chase cue on felony >= 0x293 alone when copmusic is 0 and never
 * goes back. In a Driver 2 mission copmusic is held at 2 while no chase music plays (FUN_8004CF50 skips a non-zero value; the
 * C246 'held' value, whose in-car rule = the same D2 pursuit start), 1 while it plays. Set positions through C246's replay of
 * FUN_80073020. Guest words only (copmusic); the 'first pursuit seen' flag and the lost-edge detector are host statics reset
 * at each mission start (music only, no game state). Host-only (M8: the same few stores from the guest mission code). */
static int u2_music_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C319"); v = !(e && *e == '0'); } return v; }   /* default ON since #102's second window (=0 off) */
void chi_c246_xm_set_pos(uint32_t pos);      /* c204_plugin.c (C246: FUN_80073020 replayed) */
uint32_t chi_c246_chase_cue(void);           /* c204_plugin.c: the running song's chase position (C120 table) */
#define U2M_COPMUSIC  0x80096C70u
#define U2M_SONG      0x80097298u
#define U2M_XM        0x80096C88u
#define U2M_FELONY    0x80097708u
#define U2M_PPK       0x8009770Cu    /* player_position_known (2 seen / 1 re-spotted / -1 lost this frame / 0 lost) */
#define U2M_OOS       0x80097744u    /* OutOfSightCount */
static int s_u2m_mission = -1, s_u2m_started, s_u2m_pursued;
static int32_t s_u2m_oos_prev;
static uint32_t s_u2m_fc = 0xFFFFFFFFu;

/* the song slot of mission n (Driver 2's musicType in our music.bin), -1 = not applicable */
static int u2_music_slot(int n, int city) {
    if (n <= 0 || city < 0 || city >= D2C_N) return -1;
    return (int)s_d2c[city].song_base + (n & 1);
}
/* at a mission parse (after u2_level_start): the music word's song for the running mission, -1 = none. An in-game script parse
 * (s0 != the mission word, u2_level_start's rule) keeps the running mission's song and state. */
static int u2_music_song(uint32_t parsed, uint32_t mission_word) {
    if (parsed != mission_word && s_u2_run && s_u2m_mission == s_u2_run) {
        int32_t h[H_WORDS];
        return u2_header(s_u2_run, h) ? u2_music_slot(s_u2_run, (int)h[H_CITY]) : -1;
    }
    s_u2m_mission = -1; s_u2m_started = 0; s_u2m_pursued = 0; s_u2m_oos_prev = 0; s_u2m_fc = 0xFFFFFFFFu;
    if (!u2_music_on() || !s_u2_run || !s_have_music) return -1;
    int32_t h[H_WORDS];
    if (!u2_header(s_u2_run, h)) return -1;
    int slot = u2_music_slot(s_u2_run, (int)h[H_CITY]);
    if (slot < 0) return -1;
    s_u2m_mission = s_u2_run;
    fprintf(stdout, "driver.chicago: C319 mission %d music: song %d (Driver 2 musicType by mission%s)\n", s_u2_run, slot,
            (s_u2_run & 1) ? ", odd" : ", even");
    return slot;
}
/* C385 (Infrastructure #126, 12.11., user batch 12.11.: 'when a music change is prompted through the script or at the start,
 * even if the player gets out of the car the chase music doesn't go back to normal; it stays until the mission script changes
 * it'). Driver 2 changes copmusic only in main.c GameInit (the 11 chase-start missions), cop_ai.c CopControl1 (a pursuit:
 * FunkUpDaBGMTunez(1)) and ControlCopDetection (the cops lost him after a pursuit, first_offence == 0: FunkUpDaBGMTunez(0));
 * getting out of the car (ped.c / players.c) never touches the music. C246's free-roam rule (user 08.11.: chase music stops
 * when Tanner gets out) therefore skips its exit step while a Driver 2 mission's music (C319) runs; u2_music_frame above keeps
 * Driver 2's pursuit / lost rules on foot too. CHI_C385 (runtime getenv, default ON since #126's window 12.11.; =0 off). Host-only like
 * C319 (M8: guest mission code simply has no exit store). */
static int u2_c385_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C385"); v = !(e && *e == '0'); }   /* default ON since #126's window (=0 off) */ return v; }
int chi_u2_music_hold(void) {
    return u2_c385_on() && u2_music_on() && s_u2m_mission > 0 && s_u2m_mission == s_u2_run;
}
static int u2_music_chase_start(int n) {
    switch (n) { case 2: case 3: case 6: case 11: case 13: case 14: case 19: case 26: case 28: case 34: case 38: return 1; }
    return 0;
}
static int u2_music_xm_ready(void) {
    uint32_t h = psx_mod_read_word(U2M_XM);
    return h < 16u && (int16_t)psx_mod_read_half(0x8008D218u + 2u * h) != -1;
}
/* the running song has started playing: its row (+0x12) or order position (+0x1C) left 0 (C246's song struct) */
static int u2_music_playing(void) {
    uint32_t h = psx_mod_read_word(U2M_XM);
    if (h >= 16u) return 0;
    uint32_t a0w = psx_mod_read_word(0x800C7888u + 4u * h);
    if (!a0w || (a0w & 0x7FE00000u)) return 0;
    uint32_t a0 = (a0w & 0x1FFFFFu) | 0x80000000u;
    return psx_mod_read_half(a0 + 0x12u) != 0u || psx_mod_read_half(a0 + 0x1Cu) != 0u;
}
static void u2_music_chase(int on, const char* why) {
    uint32_t cue = on ? chi_c246_chase_cue() : 0u;
    if (on && cue == 0xFFFFFFFFu) return;
    chi_c246_xm_set_pos(cue);
    psx_mod_write_word(U2M_COPMUSIC, on ? 1u : 2u);
    if (u2_log()) fprintf(stdout, "driver.chicago: C319 f%d %s: %s (song %u, position %u)\n", (int)s_u2.frame, why,
                          on ? "chase music" : "normal music", (unsigned)psx_mod_read_word(U2M_SONG), (unsigned)cue);
}
/* one mission frame (u2_frame_entry) */
static void u2_music_frame(void) {
    if (s_u2m_mission <= 0 || s_u2m_mission != s_u2_run || !u2_music_on()) return;
    uint32_t fc = psx_mod_read_word(U2_FRAME);
    if (fc == s_u2m_fc) return;
    s_u2m_fc = fc;
    {   /* debug aid CHI_C319_LOG=1 (never in a probe): the XM's state over the first 300 mission frames */
        static int lg = -1;
        if (lg < 0) { const char* e = getenv("CHI_C319_LOG"); lg = e && *e == '1'; }
        if (lg && s_u2.frame < 300 && (s_u2.frame % 6) == 0) {
            uint32_t h = psx_mod_read_word(U2M_XM), a0w = h < 16u ? psx_mod_read_word(0x800C7888u + 4u * h) : 0u, a0 = (a0w & 0x1FFFFFu) | 0x80000000u;
            uint32_t vs = 0;
            for (uint32_t v = 16; v < 24; v++) vs += spu_read(0x1F801C00u + 16u * v) & 0x7FFFu;
            fprintf(stdout, "driver.chicago: C319 log f%d xm %u ready %d play %d cm %u pos %u row %u tick %u f18 %u voices %u\n", (int)s_u2.frame,
                    (unsigned)h, u2_music_xm_ready(), u2_music_playing(), (unsigned)psx_mod_read_word(U2M_COPMUSIC),
                    a0w ? (unsigned)psx_mod_read_half(a0 + 0x1Cu) : 0u, a0w ? (unsigned)psx_mod_read_half(a0 + 0x12u) : 0u,
                    a0w ? (unsigned)psx_mod_read_half(a0 + 0x10u) : 0u, a0w ? (unsigned)psx_mod_read_half(a0 + 0x18u) : 0u, (unsigned)vs);
        }
    }
    if (!u2_music_xm_ready()) return;
    uint32_t cm = psx_mod_read_word(U2M_COPMUSIC);
    if (!s_u2m_started) {                                    /* GameInit, after InitMusic (copmusic 0) */
        s_u2m_started = 1;
        if (u2_music_chase_start(s_u2m_mission)) u2_music_chase(1, "mission start");
        else {
            psx_mod_write_word(U2M_COPMUSIC, 2u);             /* Driver 1's felony-only start held */
            if (u2_log()) fprintf(stdout, "driver.chicago: C319 f%d mission start: normal music (song %u)\n", (int)s_u2.frame,
                                  (unsigned)psx_mod_read_word(U2M_SONG));
        }
        s_u2m_oos_prev = (int32_t)psx_mod_read_word(U2M_OOS);
        return;
    }
    if (cm == 0u) psx_mod_write_word(U2M_COPMUSIC, cm = 2u);   /* a level restart's InitMusic cleared it: held again */
    int32_t ppk = (int32_t)psx_mod_read_word(U2M_PPK), fel = (int32_t)psx_mod_read_word(U2M_FELONY);
    int32_t oos = (int32_t)psx_mod_read_word(U2M_OOS);
    if (cm == 1u && fel > 658) s_u2m_pursued = 1;            /* C246's in-car rule may have started this pursuit's cue first */
    if (ppk > 0 && fel > 658) {                              /* CopControl1: copsWereInPursuit -> FunkUpDaBGMTunez(1) */
        s_u2m_pursued = 1;                                   /* first_offence = 0 */
        if (cm != 1u) u2_music_chase(1, "pursuit");
    } else if (s_u2m_pursued && oos >= 256 && s_u2m_oos_prev < 256) {   /* ControlCopDetection: the cops lost him */
        if (cm == 1u) u2_music_chase(0, "cops lost");
    }
    s_u2m_oos_prev = oos;
}
