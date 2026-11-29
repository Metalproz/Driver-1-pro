/* C692 / C693 (Infrastructure #243, 26.11.). Included by driver_chicago.c after C664 (uses the R36 helpers, pack_*, d1pack_now).
 *
 * C692 (user 26.11.: 'a Driver 2 car revs and changes gear exactly like a Driver 1 car; it must shift the way Driver 2 does').
 * Both games run the same ControlCarRevs / GetEngineRevs algorithm (D1 0x8004C72C / 0x8004C610, REDRIVER2 gamesnd.c ControlCarRevs /
 * GetEngineRevs): 4 gears, gear = f(wheel_speed >> 11, throttle), revs = ws x ratio, revs move at most -1440 / +1600 per frame
 * (a bigger drop = a gear change, changingGear -> thrust 1 for the player, D2 handling.c / D1 pad handler 0x80020430).
 * The tables differ: Driver 1 0x8008A9B4 {lowidl, low, hi, ratio_ac, ratio_id} = (0,0,245,96,90) (130,200,390,60,57)
 * (130,350,540,40,38) (130,490,9999,32,30); Driver 2 geard[0] = (0,0,163,144,135) (86,133,260,90,85) (186,233,360,60,57)
 * (286,326,9999,48,45). Driver 1's shift speeds are Driver 2's x 1.5 (same rev band per gear), but a Driver 2 car in our port
 * runs at Driver 2's speed x 1.32 (the map scale), so with Driver 1's table it shifts at 1.14 x Driver 2's speed and never
 * reaches gear 4 (top speed ~8050 D1/s; gear 4 needs ws >> 11 > 540); Driver 1's lowidl 130 also keeps a coasting car in a
 * high gear, Driver 2 drops through the gears. Pitch: Driver 1 engine arg = revs / 4 - (+0x182 >> 7) + 1000 (FUN_0004CF50),
 * idle fixed 0x1000; Driver 2 engine revs / 4 + revsvol / 64 + 1500, idle revs / 4 + 4096 (gamesnd.c player car sounds).
 * Fix (CHI_C692=1, runtime, default OFF), SOUND ONLY: the player's car physics keep Driver 1's table (gear byte +0x184, revs
 * +0x180, changingGear +0x185 untouched: the Driver 2 handling we ported never included the gear table). A shadow copy of
 * Driver 2's ControlCarRevs / GetEngineRevs (player type 0) runs once per game frame on the player car's own inputs (wheel_speed
 * +0x104 / 1.32 = Driver 2 units, thrust +0xF0, wheelspin +0x100, wheels 1 / 3 contact +0x7C / +0x84) incl. revsvol / idlevol,
 * and channel 0 (engine) / 1 (idle) are pitched from ITS revs with Driver 2's formulas (through the channel's rate word +0x44
 * and the voice pitch register, like C83 / C664). Applies while the player's own engine is a Driver 2 car's: Driver 2 maps
 * (slot 1 = the Driver 2 player engine, not a Driver 1 pack, C242's rule; a taken Driver 2 car included) and Driver 1 maps with a
 * Driver 2 pack (C177: slot 29 / 30). Driver 1 cars keep Driver 1's model. Replaces C83's linear map while on.
 * M8: host-only now (PS1 path: the Driver 2 table + 30 words of shadow state in the sound update FUN_0004CF50, guest RAM).
 *
 * C693 (user 26.11.: 'the yellow beta Buick's engine is a choppy repeating noise'). The Euro Demo 43 engine (SOUND.SBK s1) is a
 * 0.335 s noise loop (2,112 B @ 11025, 3,696 samples, loop flags 6 .. 3 correct, seam step inside the waveform's own range). The
 * demo plays it on ONE channel at arg = revs / 4 (demo 0x800404C4: revs 4000 + .. at a standstill = 0.24 x; no idle loop,
 * no +1000 offset). Our pack gives the same sample as the idle loop (SNDB kind 1) and Driver 1 plays the idle channel at the
 * sample's OWN rate (0x1000 = 1.0 x): at idle / coasting the 0.335 s noise loop repeats ~3 times a second at a mid-rev pitch =
 * the choppy repeat. Fix (CHI_C693=1, runtime, default OFF): while the demo Buick is the player's car, channel 1 (idle) plays at
 * the demo's own standstill pitch (rate x 1000 / 4096 = the demo's revs 4000 / 4), so idle and the engine channel's low end meet.
 * M8: the idle entry's rate word in the pack's SNDB (package time) would do the same on a PS1. */
static int c692_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C692"); v = e && *e == '1'; } return v; }
static int c693_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C693"); v = e && *e == '1'; } return v; }
static int c692_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C692_LOG"); v = e && *e == '1'; } return v; }
typedef struct { int lowidl_ws, low_ws, hi_ws, ratio_ac, ratio_id; } c692_gear;
static const c692_gear k_c692_geard[4] = {                /* REDRIVER2 gamesnd.c geard[0] (the player / non-civilian row) */
    { 0, 0, 163, 144, 135 }, { 86, 133, 260, 90, 85 }, { 186, 233, 360, 60, 57 }, { 286, 326, 9999, 48, 45 } };
static struct { uint32_t car, fc; int gear, revsvol, idlevol, live; int16_t revs; } s692;
/* REDRIVER2 GetEngineRevs (type 0); ws in Driver 2 units */
static int c692_engine_revs(int32_t ws, int32_t acc) {
    int gear = s692.gear, last;
    if (ws > 0) {
        ws >>= 11;
        if (gear > 3) gear = 3;
        const c692_gear* gd = &k_c692_geard[gear];
        for (;;) {
            int lws = acc < 1 ? gd->lowidl_ws : gd->low_ws;
            last = gear;
            if (ws < lws) { gd--; last = gear - 1; }
            if (gd->hi_ws < ws) { gd++; last++; }
            if (gear == last) break;
            gear = last;
        }
        s692.gear = last;
    } else {
        ws = -ws / 2048;
        last = 0;
        s692.gear = 0;
    }
    return (int)(uint16_t)(ws * (acc != 0 ? k_c692_geard[last].ratio_ac : k_c692_geard[last].ratio_id));
}
/* REDRIVER2 ControlCarRevs for the player (revs + revsvol / idlevol), inputs from the Driver 1 car struct */
static void c692_step(uint32_t car) {
    int32_t acc = fr32(car + 0xF0u), ws = fr32(car + 0x104u);
    int spin = fr32(car + 0x100u) != 0;
    int w1 = psx_mod_read_byte(car + 0x7Cu), w3 = psx_mod_read_byte(car + 0x84u);
    int32_t ws2 = (int32_t)((int64_t)ws * 100 / 132);        /* Driver 1 units -> Driver 2's (the map / car scale 1.32) */
    int16_t oldRevs = s692.revs, newRevs, desired;
    if (!spin && (w1 || w3 || acc == 0)) desired = (int16_t)c692_engine_revs(ws2, acc);
    else {
        desired = 20160;
        if (!w1 && !w3) { desired = 30719; spin = 1; }
        if (oldRevs < 8000) oldRevs = 8000;
        s692.gear = 0;
    }
    newRevs = desired;
    if (1440 < (int16_t)(oldRevs - newRevs)) { acc = 0; newRevs = (int16_t)(oldRevs - 1440); }   /* maxrevdrop: changingGear */
    if (1600 < (int16_t)(newRevs - oldRevs)) newRevs = (int16_t)(oldRevs + 1600);               /* maxrevrise */
    s692.revs = newRevs;
    { int g; int16_t r; if (c718_follow(car, &g, &r)) { s692.gear = g; s692.revs = r; } }   /* C718 (#266): heard shift = felt shift */
    if (acc == 0 && newRevs < 7001) {
        s692.idlevol += 200; s692.revsvol -= 200;
        if (s692.idlevol > -6000) s692.idlevol = -6000;
        if (s692.revsvol < -10000) s692.revsvol = -10000;
    } else {
        int revsmax = acc != 0 ? -5500 : -6750;
        s692.idlevol += spin ? -256 : -64;
        s692.revsvol += spin ? 700 : 175;
        if (s692.idlevol < -10000) s692.idlevol = -10000;
        if (s692.revsvol > revsmax) s692.revsvol = revsmax;
    }
}
/* channel ch to `want` (Driver 2's pitch arg, 4096 = the sample's own rate): rate word + the voice's pitch register now */
static void c692_pitch_ch(uint32_t ch, uint32_t base, int32_t want) {
    uint32_t b = 0x800BD498u + 0x84u * ch;
    int32_t arg = (int16_t)psx_mod_read_half(b + 0x50u);
    if (arg <= 0x80 || !base || want <= 0) return;
    uint32_t rate = (uint32_t)((uint64_t)base * (uint32_t)want / (uint32_t)arg);
    if (psx_mod_read_word(b + 0x44u) != rate) psx_mod_write_word(b + 0x44u, rate);
    uint32_t vmask = psx_mod_read_word(b) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(vmask & (1u << v))) v++;
    uint32_t sc = psx_mod_read_half(b + 0x52u);
    if (v < 24u && sc) {                                      /* FUN_0004DACC's formula with the new rate */
        uint32_t pm = (sc * (uint32_t)arg) >> 12, pitch = (uint32_t)((uint64_t)rate * pm / 44100u);
        if (pitch > 0x3FFFu) pitch = 0x3FFFu;
        if (psx_mod_read_half(b + 0x14u) != pitch) {
            spu_write(0x1F801C04u + 16u * v, pitch);
            psx_mod_write_half(b + 0x14u, (uint16_t)pitch);
        }
    }
}
/* the shadow model once per game frame + both channels; eslot / islot = the player's engine / idle table slots */
static int c692_run(uint32_t eslot, uint32_t islot) {
    uint32_t c0 = 0x800BD498u, c1 = c0 + 0x84u;
    uint32_t es = psx_mod_read_word(SFX_TAB + 16u * eslot), eb = psx_mod_read_word(SFX_TAB + 16u * eslot + 12u);
    uint32_t is = psx_mod_read_word(SFX_TAB + 16u * islot), ib = psx_mod_read_word(SFX_TAB + 16u * islot + 12u);
    if (!es || !eb || psx_mod_read_word(c0 + 0x1Cu) != es) { s692.live = 0; return 0; }
    uint32_t idx = psx_mod_read_word(0x80096888u);          /* the car whose revs feed channel 0 (FUN_0004CF50) */
    if (idx >= 25u) { s692.live = 0; return 0; }
    uint32_t car = 0x8009B0A4u + 0x18Cu * idx, fc = psx_mod_read_word(0x800970D8u);
    if (!s692.live || car != s692.car || fc < s692.fc || fc - s692.fc > 60u) {   /* new car / restart / replay / rewind / load */
        s692.car = car; s692.fc = fc; s692.gear = 0; s692.revs = (int16_t)psx_mod_read_half(car + 0x180u);
        s692.revsvol = -10000; s692.idlevol = -8000; s692.live = 1;
        if (c692_log()) fprintf(stdout, "driver.chicago: C692 shadow reset car %u f%u revs %d\n", (unsigned)idx, (unsigned)fc, s692.revs);
    }
    if (fc != s692.fc) {
        uint32_t n = fc - s692.fc;
        for (uint32_t k = 0; k < n && k < 4u; k++) c692_step(car);
        s692.fc = fc;
        if (c692_log())
            fprintf(stdout, "driver.chicago: C692 f%u ws %d thr %d spin %d d1 gear %u revs %d | d2 gear %d revs %d rv %d arg %d\n",
                    (unsigned)fc, (int)(fr32(car + 0x104u) >> 11), (int)fr32(car + 0xF0u), fr32(car + 0x100u) != 0,
                    (unsigned)psx_mod_read_byte(car + 0x184u), (int)(int16_t)psx_mod_read_half(car + 0x180u), s692.gear, s692.revs,
                    s692.revsvol, s692.revs / 4 + s692.revsvol / 64 + 1500);
    }
    c692_pitch_ch(0u, eb, s692.revs / 4 + s692.revsvol / 64 + 1500);
    if (is && ib && psx_mod_read_word(c1 + 0x1Cu) == is) c692_pitch_ch(1u, ib, s692.revs / 4 + 4096);
    return 1;
}
/* Driver 2 maps (sfx_v2_vblank step 7): 1 = channel 0 handled (C83's map skipped) */
static int c692_d2map(int d1car) {
    if (!c692_on() || d1car) return 0;
    return c692_run(1u, 2u);
}
/* C693: the demo Buick's idle channel at the demo's standstill pitch (islot = its idle slot) */
static void c693_idle(uint32_t islot) {
    if (!c693_on() || !pack_active() || pack_game() != 1 || !pack_own_sound_d1() || chi_c204_player_model() != 0) return;
    uint32_t c1 = 0x800BD498u + 0x84u, is = psx_mod_read_word(SFX_TAB + 16u * islot), ib = psx_mod_read_word(SFX_TAB + 16u * islot + 12u);
    if (!is || !ib || psx_mod_read_word(c1 + 0x1Cu) != is) return;
    c692_pitch_ch(1u, ib, 1000);                             /* demo 0x800404C4: arg = revs / 4, revs 4000 at a standstill */
}
/* Driver 1 maps, every vblank (sfx_vblank): a Driver 2 pack's own engine (C177 slots 29 / 30) / the demo Buick's idle */
static void c692_d1map(void) {
    if (chicago_active()) return;                            /* Driver 2 maps: sfx_v2_vblank step 7 owns the shadow */
    if (!(c692_on() || c693_on()) || !d1pack_now() || !(s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX)) {
        s692.live = 0; return;
    }
    if (c692_on() && pack_game() == 2 && chi_c204_player_model() == 0) { c692_run(29u, 30u); return; }
    c693_idle(30u);
}
