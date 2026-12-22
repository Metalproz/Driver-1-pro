/* C875 (Infrastructure #368, user 13.12.): Driver 2's music traffic car. #included at the end of u2_c590amb.c (uses its ambience
 * asset s590_bank, c590amb_room, C312's c312_mix); c875_vblank() runs at the top of c590amb_vblank. CHI_C875=1 (runtime, default OFF);
 * the sample comes from assets/u2_ambience.bin (package built with CHI_C590_AMB=1, as every probe since 57).
 *
 * Driver 2 (REDRIVER2 gamesnd.c DoDopplerSFX 985-1183 = USA v1.1 SLUS_011.61 from 0x8004E7C4):
 *  - noisy cars (1003-1031): within +-16384 (x and z) of the camera: CIV_AI not parked / empty (ctrlState 5 / 7) at distance
 *    + 0x6000, PURSUER / LEAD / unsilenced CUTSCENE at their distance; sorted nearest first (1035-1046).
 *  - flags (1051-1098, exe 0x8004EA64..0x8004EC2C): walk the sorted list while fewer than 2 are flagged: a pursuer with a siren,
 *    or 'play car music' (1081-1089): gCurrentMissionNumber != 7 (Caine's Compound vans), controlType CIV_AI, model < 3 (the
 *    exe: sltiu 3 at 0x8004EB80 = resident civilian models 0..2, cop = 3, special = 4; REDRIVER2's extra 'model > 0' is not in
 *    the exe) and car_data slot 1 (indexlist[i] == 1). Civilians are created in the lowest free slot (civ_ai.c PingInCivCar
 *    2010-2022, CreateStationaryCivCar 1808-1820, reservedSlots), slot 0 = the player: ONE car at a time can be the music car =
 *    whichever car was created into slot 1 after the last one left it. That is the whole rarity rule (no dice).
 *  - start (1122-1164; exe loop bound 0x8004EE00 = min(noisy, 2)): only while the car is one of the 2 nearest noisy cars, on
 *    one of the 2 siren_noise slots shared with the cop sirens: Start3DTrackingSound(-1, SOUND_BANK_ENVIRONMENT 4, sample 5,
 *    where, linearVelocity) + LockChannel; bank 4 = VOICES2 lump 21 + GameLevel x 2 + night (LoadLevelSFX 386-397), sample 5 =
 *    each city's own looped radio tune (Chicago 10,864 B, Havana 15,008, Las Vegas 9,232 at 11,025 Hz; Rio 10,336 B at 5,000 Hz).
 *  - every frame (1166-1183): SetChannelPosition3(where, velocity, volume -3000, pitch 4096 + 4 x slot, proximity 0) = distance
 *    fade 0xBD0000 / (d + 2000) (16000..20096 fade-out), stereo pan, Doppler from car minus camera velocity (= c312_mix).
 *  - stop (1100-1120): when the car is no longer flagged: out of the box, parked / emptied, taken, slot freed, two sirens nearer.
 *    A car wrecked hard keeps it (civ_ai.c 2489-2496 CIV_AI_CTRL_DIED_WITH_MUSIC: 'it's the only one with the music').
 *    Paused (sound.c PauseSFX): Driver 2 pauses every channel; ours: the voice off while Driver 1's pause menu / frontend is up, the
 *    designate kept, and the same car on again after it while still flagged.
 * Ours (Driver 1 keeps its own traffic pool: records 0x80098950 + 0x50 i, car 0x8009B0A4 + 0x18C (i + 1), a LIFO free list
 * FUN_80017A64, so 'slot 1' is emulated): the designate = the record created first after the previous designate's record was
 * freed (state byte +1 = 0); at a level start the lowest occupied record. Eligible = models 2..4 (= Driver 2's resident 0..2;
 * Driver 1 model 1 = the cops, 5 = special), state not parked (1) / empty (7), not a pursuit (state 4 / siren channel +0x12E);
 * pursuers count at their distance, sirens = Driver 1 model 1 with +0x12E == 1; units / 1.32. Channel: an idle Driver 1 effect
 * channel 10..15 (never 4 = player siren / C851, 5 / 6 = cop sirens, 9 = cop radio C850 / C858, the engine channels), started only
 * while 3 of them are idle (C590's rule B) and kept while 1 other is (one always left to Driver 1's one-shots), locked like C590; the sample at the top of C590's free
 * middle (C875_RES reserved there by c590amb_room only while CHI_C875=1). Driver 1 cities: nothing.
 * PS1 (M8): designate / flags / mix = guest-portable integer code; the sample upload = SPU DMA from the level's sound lump (host-only
 * here, NOTES host-only list). */
static int c875_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C875"); v = e && *e == '1'; } return v; }
static int s875_city = -1, s875_night = -1, s875_desig = -1, s875_init, s875_ch = -1, s875_play = -1, s875_n, s875_resume = -1;
static uint8_t s875_prev[22];
static uint32_t s875_fc = 0xFFFFFFFFu, s875_at, s875_voice, s875_adsr, s875_rate, s875_on_fc;
static const AmbBank* s875_b;
static void c875_stop(const char* why) {
    if (s875_ch >= 0) {
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)s875_ch;
        if (psx_mod_read_word(ch + 0x1Cu) == s875_at) {
            uint32_t v = s875_voice;
            if (v < 16u) spu_write(0x1F801D8Cu, 1u << v); else spu_write(0x1F801D8Eu, 1u << (v - 16u));
            spu_write(0x1F801C08u + 16u * v, s875_adsr);
            psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 0);
        }
        fprintf(stdout, "driver.chicago: C875 f%u music car rec %d off (%s, %u frames)\n", (unsigned)psx_mod_read_word(0x800970D8u), s875_play, why,
                (unsigned)(psx_mod_read_word(0x800970D8u) - s875_on_fc));
    }
    s875_ch = -1; s875_play = -1;
}
static void c875_reset(const char* why) {
    c875_stop(why);
    s875_desig = -1; s875_init = 0; s875_city = -1; s875_night = -1; s875_b = NULL; s875_resume = -1;
}
/* the sample at the top of C590's free middle (copied again if anything overwrote it) */
static uint32_t c875_place(void) {
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu || !s875_b || s875_b->n < 6 || s875_b->size[5] < 64u || s875_b->size[5] > C875_RES || !s875_top) return 0;
    uint32_t at = s875_top - C875_RES, n = s875_b->size[5];
    if (memcmp(spu + at, s875_b->data[5], 16) != 0 || memcmp(spu + at + n - 16u, s875_b->data[5] + n - 16u, 16) != 0) {
        memcpy(spu + at, s875_b->data[5], n);
        fprintf(stdout, "driver.chicago: C875 music lump %d sample 5 (%u B, %u Hz) at SPU 0x%05X (C590 middle 0x%05X..0x%05X)\n", s875_b->lump,
                (unsigned)n, (unsigned)s875_b->rate[5], (unsigned)at, (unsigned)s590_lo, (unsigned)s875_top);
    }
    return at;
}
static void c875_vblank(void) {
    if (!c875_on()) return;
    int city = chicago_active() && s_d2sf && s_d2sf_scale > 0 ? s_assets_city : -1;
    if (city < 0 || !c590amb_asset()) { if (s875_city >= 0) c875_reset("no Driver 2 city"); return; }
    if (!s_sx_live || psx_mod_read_word(IN_FRONTEND) != 0u) {   /* pause menu / frontend over the level: voice off, designate kept */
        if (s875_play >= 0) { s875_resume = s875_play; c875_stop("paused / menu"); }
        return;
    }
    int night = s_chi_night ? 1 : 0;
    if (city != s875_city || night != s875_night) {
        c875_reset("level change");
        s875_city = city; s875_night = night;
        for (int i = 0; i < s590_nbank; i++) if (s590_bank[i].lump == 21 + city * 2 + night) s875_b = &s590_bank[i];
        fprintf(stdout, "driver.chicago: C875 city %d %s: music car = Driver 2's slot-1 civilian, bank lump %d sample 5 %s\n", city, night ? "night" : "day",
                21 + city * 2 + night, s875_b && s875_b->n >= 6 ? "ok" : "MISSING");
    }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s875_fc) return;                           /* once per game frame (a paused game: untouched) */
    s875_fc = fc;
    /* the designate: Driver 2's 'slot 1' = the car created first after the last one left */
    uint8_t st[22];
    for (int i = 0; i < 22; i++) st[i] = psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)i + 1u);
    if (s875_desig >= 0 && st[s875_desig] == 0) {
        if (u2_log()) fprintf(stdout, "driver.chicago: C875 f%u designate rec %d freed\n", (unsigned)fc, s875_desig);
        s875_desig = -1; s875_resume = -1;
    }
    if (s875_desig < 0)
        for (int i = 0; i < 22; i++)
            if (st[i] && (!s875_init || !s875_prev[i])) {
                s875_desig = i; s875_n++;
                if (u2_log()) fprintf(stdout, "driver.chicago: C875 f%u designate rec %d (model %u state %u)%s\n", (unsigned)fc, i,
                                      (unsigned)(psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)i + 0x10u) & 7u), (unsigned)st[i], s875_init ? "" : " level start");
                break;
            }
    memcpy(s875_prev, st, sizeof st); s875_init = 1;
    /* DoDopplerSFX: noisy cars in the +-16384 box, sorted (civilians + 0x6000) */
    int32_t lx = fr32(0x800BDCD8u), lz = fr32(0x800BDCE0u);
    int idx[22], n = 0; uint32_t dist[22]; uint8_t siren[22];
    for (int i = 0; i < 22; i++) {
        if (!st[i]) continue;
        uint32_t car = 0x8009B0A4u + 0x18Cu * (uint32_t)(i + 1), model = psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)i + 0x10u) & 7u;
        int64_t dx = ((int64_t)fr32(car + 0x18u) - lx) * 100 / 132, dz = ((int64_t)fr32(car + 0x20u) - lz) * 100 / 132;
        if (dx <= -16384 || dx >= 16384 || dz <= -16384 || dz >= 16384) continue;
        int sir = model == 1u && psx_mod_read_byte(car + 0x12Eu) == 1u, purs = sir || st[i] == 4u;
        if (!purs && (st[i] == 1u || st[i] == 7u)) continue;                     /* parked / empty */
        uint32_t d = (uint32_t)c312_isqrt(dx * dx + dz * dz) + (purs ? 0u : 0x6000u);
        int k = n++;
        while (k > 0 && dist[k - 1] > d) { idx[k] = idx[k - 1]; dist[k] = dist[k - 1]; siren[k] = siren[k - 1]; k--; }
        idx[k] = i; dist[k] = d; siren[k] = (uint8_t)(sir ? 1 : purs ? 2 : 0);
    }
    int mission7 = u2_on() && s_u2_run && s_u2.magic == U2_MAGIC && s_u2.mission == 7;
    int flagged = 0, pos = -1, sirens = 0;
    for (int k = 0; k < n && sirens < 2; k++) {
        int i = idx[k];
        if (siren[k] == 1) { sirens++; continue; }
        if (i != s875_desig || siren[k] || mission7) continue;
        uint32_t model = psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)i + 0x10u) & 7u;
        if (model < 2u || model > 4u) continue;
        flagged = 1; pos = k; sirens++;
    }
    if (s875_play >= 0 && (!flagged || s875_play != s875_desig)) c875_stop(!flagged ? "not flagged (left the box / parked / sirens nearer)" : "designate changed");
    if (s875_play >= 0) {                                /* Driver 1 took the channel back: free */
        uint32_t a = 0x800BD498u + 0x84u * (uint32_t)s875_ch;
        if (psx_mod_read_word(a + 0x1Cu) != s875_at || !psx_mod_read_byte(a + 0x41u)) { s875_ch = -1; c875_stop("channel reset by Driver 1"); }
        else if (c590amb_idle() < 1) c875_stop("effect channels busy");
    }
    if (!flagged) s875_resume = -1;
    if (s875_play < 0 && flagged && (pos < 2 || s875_resume == s875_desig) && c590amb_room() && c590amb_idle() >= 3) {   /* (after a pause: on again) */
        uint32_t at = c875_place();
        int c = -1;
        for (int ch = 10; at && ch < 16; ch++) {
            uint32_t a = 0x800BD498u + 0x84u * (uint32_t)ch;
            if (!psx_mod_read_byte(a + 0x41u) && !psx_mod_read_half(a + 0x42u)) { c = ch; break; }
        }
        if (c >= 0) {
            uint32_t a = 0x800BD498u + 0x84u * (uint32_t)c, mask = psx_mod_read_word(a) & 0xFFFFFFu, v = 0;
            while (v < 24u && !(mask & (1u << v))) v++;
            if (v < 16u) {
                spu_write(0x1F801D8Cu, 1u << v);
                psx_mod_write_word(a + 0x5Cu, 0); psx_mod_write_byte(a + 0x40u, 1u); psx_mod_write_byte(a + 0x41u, 1u);
                psx_mod_write_half(a + 0x42u, 0); psx_mod_write_word(a + 0x1Cu, at); psx_mod_write_word(a + 0x44u, s875_b->rate[5]);
                s875_adsr = spu_read(0x1F801C08u + 16u * v);
                spu_write(0x1F801C00u + 16u * v, 0); spu_write(0x1F801C02u + 16u * v, 0);
                spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
                spu_write(0x1F801C08u + 16u * v, 0x00FFu); spu_write(0x1F801C0Au + 16u * v, 0x0000u);
                spu_write(0x1F801D88u, 1u << v);
                s875_ch = c; s875_voice = v; s875_at = at; s875_rate = s875_b->rate[5]; s875_play = s875_desig; s875_on_fc = fc; s875_resume = -1;
                uint32_t car = 0x8009B0A4u + 0x18Cu * (uint32_t)(s875_play + 1);
                fprintf(stdout, "driver.chicago: C875 f%u music car rec %d on (model %u state %u, %d of %d noisy, d %u): channel %d voice %u SPU 0x%05X %u Hz, D1 pos (%d, %d)\n",
                        (unsigned)fc, s875_play, (unsigned)(psx_mod_read_byte(0x80098950u + 0x50u * (uint32_t)s875_play + 0x10u) & 7u), (unsigned)st[s875_play],
                        pos + 1, n, (unsigned)dist[pos], c, (unsigned)v, (unsigned)at, (unsigned)s875_rate, (int)fr32(car + 0x18u), (int)fr32(car + 0x20u));
            }
        }
    }
    if (s875_play >= 0) {                                /* SetChannelPosition3(volume -3000, pitch 4096, proximity 0) */
        uint32_t vl, vr, p;
        c312_mix(0x8009B0A4u + 0x18Cu * (uint32_t)(s875_play + 1), s875_rate, -3000, &vl, &vr, &p);
        spu_write(0x1F801C00u + 16u * s875_voice, vl); spu_write(0x1F801C02u + 16u * s875_voice, vr);
        spu_write(0x1F801C04u + 16u * s875_voice, p);
        static int solo = -1;                            /* test aid CHI_C875_SOLO=1 (runner only, never in a probe): every other voice keyed off
                                                          * while the music car plays = a clean WAV of the music alone */
        if (solo < 0) { const char* e = getenv("CHI_C875_SOLO"); solo = e && *e == '1'; }
        if (solo) { uint32_t m = 0xFFFFFFu & ~(1u << s875_voice); spu_write(0x1F801D8Cu, m & 0xFFFFu); spu_write(0x1F801D8Eu, m >> 16); }
        static uint32_t lg;
        if (u2_log() && (lg++ % 30u) == 0u)
            fprintf(stdout, "driver.chicago: C875 f%u rec %d vol %u/%u pitch 0x%04X (base 0x%04X)\n", (unsigned)fc, s875_play, (unsigned)vl, (unsigned)vr,
                    (unsigned)p, (unsigned)(s875_rate * 4096u / 44100u));
    }
}
