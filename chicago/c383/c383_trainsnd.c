/* C383 (Infrastructure #126, 12.11., user batch 12.11. probe 48: 'during mission 3, the train sounds are also missing'; #121's
 * C382 M2 end uses the same sound): Driver 2's El-train rumble in Chicago. #included by driver_chicago.c after the U2 / C240
 * code (uses s240_*, the SFX v2 SPU layout s_sx_reg / s_bank4_skip, c312_isqrt). CHI_C383_SND (runtime getenv, default ON
 * since #126's window 12.11.; =0 off). Package asset assets/el_rumble.bin (build_package.py el_rumble_asset; none = no sound).
 *
 * Driver 2 (REDRIVER2): mc_snd.c InitializeMissionSound, GameLevel 0 (Chicago, every game: free roam and missions):
 *   es_mobile[0] = AddEnvSnd(3, 0, SOUND_BANK_ENVIRONMENT, 4, -10000, 0, 0, 0, 0) - a type-3 (movable point) environment
 *   sound, sample 4 of the city's environment bank = gamesnd.c LoadBankFromLump(SOUND_BANK_ENVIRONMENT, SBK_CITY_EFFECTS_START
 *   (21) + city_night_fx) = VOICES2.BLK lump 21 by day / dawn / dusk, 22 at night (7,808 / 18,880 B, 11025 Hz, looped).
 *   event.c DrawEvents (camera 0): the nearest train event (ev->flags & 2) of the visibility lists (sorted x / z lists:
 *   within EVENT_DRAW_DISTANCE 16000 of the camera, Manhattan distance to camera_position) -> SetEnvSndVol(es_mobile, 2000) +
 *   SetEnvSndPos(train x, z); no train -> SetEnvSndVol(-10000).
 *   gamesnd.c DoSounds -> IdentifyZone (a sound with vol > -7500 is active while the camera is within (vol + 7500) x 4,
 *   max 22000, of it), CalcEffPos2 (type 3: effective position = the train's x / z at the camera's height), UpdateEnvSnd
 *   (Start3DSoundVolPitch(-1, bank, sample, pos, 0, 4096) on a free channel + LockChannel when it starts; StopChannel +
 *   UnlockChannel when it leaves the zone; every frame SetChannelPosition3(chan, pos, NULL, vol - 2500 = -500, 4096, 0) =
 *   sound.c CalculateVolume (0xBD0000 / (d + 2000), fade 16000..20096, x (10000 - 500) / 4096) + the stereo damp + Doppler
 *   against the camera's velocity + SetChannelPitch).
 * Driver 1 has no train sound (C240: 'not wired'). Ours: the sample in the mission block's free middle (C137 step 2: no bank
 * 4 in a Driver 2 Take a Ride / U2 mission: between the special's reserve and the Q83 player engine / C175 thunder at the
 * top), one of Driver 1's one-shot channels 10..15 taken by Driver 1's allocator rule (FUN_8004E4B0) and locked (+0x41 =
 * FUN_8004E1DC LockChannel; +0x5C 0 = no Driver 1 tracking) while a train is near, released (key off + FUN_8004D4D4's lock 0)
 * when none is; volume / pan / pitch per game frame as C312's horns (c312_mix's math, source velocity 0 as Driver 2's
 * dummy). Trains = C240's simulation (s240_ev: the 6 El trains + the mission train), in Driver 2 units. Visibility: the
 * camera's +-16000 box (Driver 2's visibility lists = EVENT_DRAW_DISTANCE on the PS1; no PVS test in Driver 2 either, C395). Host-only (M8: a guest env-sound step + the VAG in the level's sound lump). */
static int c383_snd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C383_SND"); v = !(e && *e == '0'); }   /* default ON since #126's window (=0 off) */ return v; }
#define C383_MAGIC 0x31524C45u                           /* "ELR1" */
/* samples: 0 / 1 = Chicago day / night (VOICES2 21 / 22 s4), C395: 2 = SBK_ID_FERRY (51) s0, 3 = SBK_ID_MISSION_22 (53) s0 */
static uint8_t* s383_smp[5]; static uint32_t s383_len[5], s383_rate[5]; static int s383_state, s383_nsmp;   /* [4] = C505 */
static uint32_t s383_at, s383_which;                    /* SPU address of the uploaded sample (0 = none), sample index */
static int s383_ch = -1; static uint32_t s383_voice, s383_fc = 0xFFFFFFFFu, s383_keys, s383_adsr;
/* C505 (Infrastructure #175, user probe 54: 'Havana: the church should play its sound near it'): Driver 2's fixed environment
 * sounds, envsound.c AddEnvSounds(GameLevel 1 = Havana, day): AddEnvSnd(3, 0, SOUND_BANK_ENVIRONMENT, 2, 2000, -232360, -266390, ..)
 * (the church by Havana's south-west square) and the same sample at (252200, -119500): type 3 = a still point, vol 2000 ->
 * gamesnd.c IdentifyZone plays it while the camera is within min((2000 + 7500) x 4, 22000) = 22000 of it on x and z,
 * UpdateEnvSnd = Start3DSoundVolPitch + LockChannel, SetChannelPosition3(vol - 2500 = -500, no velocity, flags 0 = no
 * proximity) every frame - c383_mix's math (es_mobile has the same volume). Sample 2 of the city's environment bank
 * (LoadLevelSFX: VOICES2 lump 21 + city x 2 + night = 23 by day, 14,560 B, 11025 Hz, looped). Driver 2 has NO church at night
 * (AddEnvSounds' night case skips both lines and lump 24's sample 2 is empty). Package asset assets/c505_env.bin
 * (build_package.py c505_env_asset, CHI_C505=1 there); runtime CHI_C505=1 (default OFF). Time rule (user decision 19.11.,
 * replaces CHI_C505_NIGHT): it plays by day, at dawn (BEYOND Driver 2) and in snow at any time (BEYOND Driver 2; no Havana
 * snow exists in the game: the Take a Ride weather rows of the Driver 2 cities are Day / Night / Rain / Dawn / Dusk, Driver 2's
 * missions have none, no cheat / Mods weather writes it), never at night or dusk; rain only on the day level. Read from guest
 * words: Driver 1's snow byte 0x80096AA9, dusk word 0x800977A4 (C174 / Driver 1 missions write them; dawn = the day level
 * + 0x800977A8), night = the night level (s_chi_night; Take a Ride rain runs on it). Shares C383's one locked channel (the nearest source; the Havana lift sound of
 * M15 / M16 is 260000 away). Host-only (M8: a guest env-sound step + the VAG in the level's sound lump). */
static int c505_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C505"); v = e && *e == '1'; } return v; }
static int c505_time(void) {                     /* 1 = the church may sound now (see the time rule above) */
    if (psx_mod_read_byte(0x80096AA9u)) return 1;                   /* snow, any time */
    return !s_chi_night && psx_mod_read_word(0x800977A4u) == 0u;     /* day / dawn, not dusk, not the night level */
}
static void c505_asset(void) {
    if (!c505_on() || s383_smp[4]) return;
    FILE* f = fopen(ASSET_ROOT "c505_env.bin", "rb");
    uint32_t h[4];
    if (f && fread(h, 4, 4, f) == 4u && h[0] == 0x31453543u && h[1] == 1u && h[3] > 0u && h[3] < 0x8000u) {   /* "C5E1" */
        uint8_t* b = (uint8_t*)malloc(h[3]);
        if (b && fread(b, 1, h[3], f) == h[3]) { s383_smp[4] = b; s383_rate[4] = h[2]; s383_len[4] = h[3]; }
        else free(b);
    }
    if (f) fclose(f);
    fprintf(stdout, "driver.chicago: C505 Havana church sound %s (%u B, %u Hz)\n", s383_smp[4] ? "loaded" : "missing",
            (unsigned)s383_len[4], (unsigned)s383_rate[4]);
}
static int c383_asset(void) {
    if (!s383_state) {
        s383_state = -1;
        FILE* f = fopen(ASSET_ROOT "el_rumble.bin", "rb");
        uint32_t h[2];
        if (f && fread(h, 4, 2, f) == 2u && h[0] == C383_MAGIC && h[1] >= 2u && h[1] <= 4u) {
            int ok = 1;
            for (int k = 0; k < (int)h[1] && ok; k++) {
                uint32_t r[2];
                ok = fread(r, 4, 2, f) == 2u && r[1] > 0u && r[1] < 0x8000u && (s383_smp[k] = (uint8_t*)malloc(r[1])) != NULL
                     && fread(s383_smp[k], 1, r[1], f) == r[1];
                if (ok) { s383_rate[k] = r[0]; s383_len[k] = r[1]; s383_nsmp = k + 1; }
            }
            if (s383_nsmp >= 2) s383_state = 1;
        }
        if (f) fclose(f);
        c505_asset();
        fprintf(stdout, "driver.chicago: C383 El rumble asset %s (%d samples: day %u B, night %u B, ferry %u B, Vegas train %u B)\n",
                s383_state == 1 ? "loaded" : "missing", s383_nsmp, (unsigned)s383_len[0], (unsigned)s383_len[1], (unsigned)s383_len[2],
                (unsigned)s383_len[3]);
    }
    return s383_state == 1;
}
static void c383_release(const char* why) {
    if (s383_ch < 0) return;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)s383_ch;
    if (psx_mod_read_word(ch + 0x1Cu) == s383_at) {      /* still ours: StopChannel + UnlockChannel */
        if (s383_voice < 16u) spu_write(0x1F801D8Cu, 1u << s383_voice); else spu_write(0x1F801D8Eu, 1u << (s383_voice - 16u));
        spu_write(0x1F801C08u + 16u * s383_voice, s383_adsr);
        psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 0);
    }
    fprintf(stdout, "driver.chicago: C383 f%u El rumble off (channel %d, %s)\n", (unsigned)psx_mod_read_word(0x800970D8u), s383_ch, why);
    s383_ch = -1;
}
/* the sample in SPU RAM (the mission block's free middle); 0 = no room */
static uint32_t c383_place(uint8_t* spu, uint32_t which) {
    if (!s_bank4_skip || !s_sx_reg[1][1] || s_sx_reg[1][1] <= s_sx_reg[1][0]) return 0;
    uint32_t resv = 0;                                   /* sfx_v2_vblank step 3: the largest special engine / idle of the set */
    for (uint32_t sp = 0; s_sx_map && sp < 16u; sp++) {
        int b = (int)s_sx_map[12u + sp], e1 = b ? sx_find(b, 0) : -1, i1 = b ? sx_find(b, 1) : -1;
        uint32_t need = e1 >= 0 && i1 >= 0 ? ((((uint32_t)s_sx[e1].size + 15u) & ~15u) + (uint32_t)s_sx[i1].size + 15u) & ~15u : 0u;
        if (need > resv) resv = need;
    }
    uint32_t at = (s_sx_reg[1][0] + resv + 15u) & ~15u, hi = s_sx_pmis ? s_sx_pmis : s_sx_reg[1][1];
    if (at + s383_len[which] > hi || at + s383_len[which] > 0x80000u) return 0;
    if (s383_at == at && s383_which == which && memcmp(spu + at, s383_smp[which], 16) == 0) return at;   /* already there */
    memcpy(spu + at, s383_smp[which], s383_len[which]);
    fprintf(stdout, "driver.chicago: C383 El rumble (sample %u, %u B, %u Hz) at SPU 0x%05X (mission block 0x%05X..0x%05X, special reserve %u B)\n",
            (unsigned)which, (unsigned)s383_len[which], (unsigned)s383_rate[which], (unsigned)at, (unsigned)s_sx_reg[1][0],
            (unsigned)hi, (unsigned)resv);
    s383_which = which;
    return at;
}
/* CalculateVolume + UpdateVolumeAttributesS + ComputeDoppler for a still source at D1 (x, z) at the listener's height
 * (CalcEffPos2: eff_pos.vy = -cam_pos.vy), srcvolume -500 (vol 2000 - 2500); c312_mix's form */
static void c383_mix(int32_t sx, int32_t sz, uint32_t rate, int prox, uint32_t* vl, uint32_t* vr, uint32_t* pitch) {
    const uint32_t LIS = 0x800BDCD8u, MAT = 0x800BBE84u;
    int64_t dx = (int64_t)sx - fr32(LIS), dz = (int64_t)sz - fr32(LIS + 8u);
    int32_t dist = c312_isqrt(dx * dx + dz * dz) * 100 / 132;                   /* Driver 2 units */
    int32_t d = dist < 1024 ? 1024 : dist;
    int32_t fade = 0xBD0000 / (d + 2000), far = d - 16000;
    if (far > 4096) far = 4096;
    if (far > 0) fade = fade * (4096 - far) >> 12;
    int32_t vol = fade * (10000 - 500) / 4096;
    if (vol < 0) vol = 0;
    int32_t master = (int16_t)psx_mod_read_half(0x80096C7Cu);
    int32_t v = (vol + vol / 2 + vol / 8 + vol / 128) * master / 16384;
    if (v < 0) v = 0; if (v > 0x3FFF) v = 0x3FFF;
    int32_t l = v, r = v;
    int32_t m00 = fr16(MAT), m02 = fr16(MAT + 4u), m20 = fr16(MAT + 12u), m22 = fr16(MAT + 16u);
    double side = (double)m00 * (double)dx + (double)m02 * (double)dz, fwd = (double)m20 * (double)dx + (double)m22 * (double)dz;
    double n0 = sqrt((double)m00 * m00 + (double)m02 * m02), n2 = sqrt((double)m20 * m20 + (double)m22 * m22);
    if (v && (dx | dz) && n0 > 0 && n2 > 0) {
        side /= n0; fwd /= n2;
        int32_t ang = (int32_t)(atan2(side, fabs(fwd)) * 2048.0 / 3.14159265358979);
        int32_t damp = (v * 9 / 10) * (ang < 0 ? -ang : ang) / 1024;
        if (prox && dist < 12000) damp = damp * dist / 12000;   /* UpdateVolumeAttributesS proximity (flags 0x20) */
        if (ang > 0) l = v - damp > 0 ? v - damp : 0;
        else if (ang < 0) r = v - damp > 0 ? v - damp : 0;
    }
    int onfoot = chi_c204_u2_foot();                     /* the camera moves with the player's car in a car view */
    int64_t cvx = onfoot ? 0 : fr32(0x8009B0A4u + 0x40u), cvz = onfoot ? 0 : fr32(0x8009B0A4u + 0x48u);
    int64_t ex = dx * 100 / 132 + ((0 - cvx) >> 12) * 100 / 132, ez = dz * 100 / 132 + ((0 - cvz) >> 12) * 100 / 132;
    int32_t sep = c312_isqrt(ex * ex + ez * ez);
    int32_t ds = (sep - dist) * -3 + 4096;
    if (ds < 0) ds = 0;
    uint32_t p = (uint32_t)((uint64_t)rate * (uint32_t)ds / 44100u);
    *vl = (uint32_t)l; *vr = (uint32_t)r; *pitch = p > 0x3FFFu ? 0x3FFFu : p;
}
/* C395 (#126, 13.11.): Driver 2's es_mobile in the other cities (mc_snd.c InitializeMissionSound): Las Vegas M22 =
 * AddEnvSnd(3, 0, SOUND_BANK_MISSION, 0, ..) = SBK_ID_MISSION_22 (VOICES2 53) sample 0; Havana M15 / M16 = AddEnvSnd(3, 0x20,
 * SOUND_BANK_MISSION, GetMissionSound(14) = 0, ..) = SBK_ID_FERRY (51) sample 0, proximity flag 0x20; Rio M35 = SBK_ID_MISSION_35
 * (61) sample GetMissionSound(36) = 1. DrawEvents positions es_mobile only in its camera-0 pass at events with flags & 2 and
 * (flags & 1) == 0, chosen from the sorted visibility lists (VisibilityLists / GetVisValue: NOT a PVS test - an event is in
 * them while its x and z (+- its radius) lie within +-EVENT_DRAW_DISTANCE = 16000 on the PS1 of the camera). The Havana
 * ferry and Rio's boat have flags 0x8853 (bit 0 = drawn in the event-camera pass DrawEvents(1)): never es_mobile's source,
 * so Driver 2 keeps M35 silent (vol -10000) and plays M15 / M16's ferry sample at the only other flags-2 Havana event, the
 * LIFT (event[1], flags 0x4212, radius 0, (-455167, -125439)) when the camera is near it (CHI_C395_LIFT, default ON since
 * #126's window: Strategy 13.11., D2 does it). Las Vegas: carriages 0 / 1 parked at (-68855, 975520 / 792317) (VegasParkedTrains, radius 4096, in the
 * lists) until TriggerEvent(0) starts the train (all 9 carriages added, VegasTrainData): U2State vt_on / vt_z[k], x -68855.
 * CHI_C395 (runtime getenv, default ON since #126's window 13.11.; =0 off). */
static int c395_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C395"); v = !(e && *e == '0'); } return v; }   /* default ON since #126's window 13.11. (=0 off) */
static int c395_lift(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C395_LIFT"); v = !(e && *e == '0'); } return v; }   /* default ON (Strategy 13.11.: D2 does it; =0 off) */
typedef struct { int32_t x, z, r, s, p; } C383Src;            /* s / p: C505 own sample / proximity (-1 = the call's) */
static int c383_sources_rest(C383Src* o, int max, uint32_t* smp, int* prox);
/* this frame's es_mobile candidates (Driver 2 units); returns the count, *smp = sample, *prox = the 0x20 proximity flag */
static int c383_sources(C383Src* o, int max, uint32_t* smp, int* prox) {
    int n = 0, city = chicago_active() && s_d2sf && s_d2sf_scale > 0 ? s_assets_city : -1;
    *prox = 0;
    for (int k = 0; k < max; k++) { o[k].s = -1; o[k].p = -1; }
    if (city == D2C_HAVANA && c505_on() && s383_smp[4] && c505_time() && max >= 2) {   /* C505: the church */
        static const int32_t ch[2][2] = { { -232360, -266390 }, { 252200, -119500 } };
        for (int k = 0; k < 2; k++) { o[n].x = ch[k][0]; o[n].z = ch[k][1]; o[n].r = 6000; o[n].s = 4; o[n].p = 0; n++; }
        return n + c383_sources_rest(o + n, max - n, smp, prox);   /* + es_mobile's sources after them */
    }
    return c383_sources_rest(o, max, smp, prox);
}
static int c383_sources_rest(C383Src* o, int max, uint32_t* smp, int* prox) {
    int n = 0, city = chicago_active() && s_d2sf && s_d2sf_scale > 0 ? s_assets_city : -1;
    if (city == D2C_CHICAGO && c240_city() == D2C_CHICAGO && s240_visible && s240_nev > 0 && s240_cam >= 0) {   /* GameLevel 0 */
        *smp = s_chi_night ? 1u : 0u;
        for (int k = 0; k < s240_nev && n < max; k++) { o[n].x = s240_ev[k].x; o[n].z = s240_ev[k].z; o[n].r = 0; n++; }
        return n;
    }
    if (!c395_on() || s_u2.magic != U2_MAGIC || !s_u2.active || !s_u2_run) return 0;
    if (city == D2C_VEGAS && s_u2.mission == 22 && s383_nsmp > 3) {
        *smp = 3u;
        if (s_u2.vt_on) for (int k = 0; k < 9 && n < max; k++) { o[n].x = -68855; o[n].z = s_u2.vt_z[k]; o[n].r = 4096; n++; }
        else { o[0].x = -68855; o[0].z = 975520; o[0].r = 4096; o[1].x = -68855; o[1].z = 792317; o[1].r = 4096; n = 2; }
        return n;
    }
    if (city == D2C_HAVANA && (s_u2.mission == 15 || s_u2.mission == 16) && c395_lift() && s383_nsmp > 2) {
        *smp = 2u; *prox = 1;
        o[0].x = -455167; o[0].z = -125439; o[0].r = 0;
        return 1;
    }
    return 0;                                            /* Rio M35 and everything else: es_mobile silent (Driver 2) */
}
static void c383_vblank(void) {
    if (!c383_snd_on()) return;
    C383Src src[32]; uint32_t which = 0; int prox = 0;
    int nsrc = s_sx_live && c383_asset() ? c383_sources(src, 32, &which, &prox) : 0;
    if (nsrc <= 0) { c383_release("no level / trains"); return; }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s383_fc) return;                           /* once per game frame (a paused game: untouched) */
    s383_fc = fc;
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu) return;
    /* DrawEvents: the nearest flags-2 event of the visibility lists (|x|, |z| <= 16000 + radius; Manhattan) */
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t cx = (int32_t)lround((fr32(0x800BDCD8u) - s_d2sf_offx) / sc), cz = (int32_t)lround((fr32(0x800BDCE0u) - s_d2sf_offz) / sc);
    int best = -1; int32_t bd = 0;
    for (int k = 0; k < nsrc; k++) {
        int32_t ax = abs(src[k].x - cx), az = abs(src[k].z - cz);
        if (ax > 16000 + src[k].r || az > 16000 + src[k].r) continue;
        if (best < 0 || ax + az < bd) { best = k; bd = ax + az; }
    }
    if (best < 0) { c383_release("no train near"); return; }   /* SetEnvSndVol(-10000): IdentifyZone drops it */
    if (src[best].s >= 0) { which = (uint32_t)src[best].s; prox = src[best].p > 0; }   /* C505: a source with its own sample */
    if (s383_ch >= 0 && which != s383_which) c383_release("sample change");   /* C505: another sample at the same SPU spot */
    uint32_t at = c383_place(spu, which);
    if (!at) { c383_release("no SPU room"); return; }
    if (s383_ch >= 0 && (at != s383_at || psx_mod_read_word(0x800BD498u + 0x84u * (uint32_t)s383_ch + 0x1Cu) != s383_at
                         || !psx_mod_read_byte(0x800BD498u + 0x84u * (uint32_t)s383_ch + 0x41u))) {
        s383_ch = -1;                                    /* Driver 1 reset the channel (level change) or the sample moved */
    }
    s383_at = at;
    int32_t tx = (int32_t)lround(src[best].x * sc) + s_d2sf_offx, tz = (int32_t)lround(src[best].z * sc) + s_d2sf_offz;
    uint32_t rate = s383_rate[which], vl, vr, p;
    c383_mix(tx, tz, rate, prox, &vl, &vr, &p);
    if (s383_ch < 0) {                                   /* Start3DSoundVolPitch on a free channel + LockChannel */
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
        spu_write(0x1F801D8Cu, 1u << v);
        psx_mod_write_word(ch + 0x5Cu, 0);
        psx_mod_write_byte(ch + 0x40u, 1u);              /* a looping sound */
        psx_mod_write_byte(ch + 0x41u, 1u);              /* LockChannel (FUN_8004E1DC) */
        psx_mod_write_half(ch + 0x42u, 0);
        psx_mod_write_word(ch + 0x1Cu, at);
        psx_mod_write_word(ch + 0x44u, rate);
        s383_adsr = spu_read(0x1F801C08u + 16u * v);
        spu_write(0x1F801C00u + 16u * v, vl);
        spu_write(0x1F801C02u + 16u * v, vr);
        spu_write(0x1F801C04u + 16u * v, p);
        spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
        spu_write(0x1F801C08u + 16u * v, 0x00FFu);       /* sx_horn_play's envelope: fast attack, sustain max */
        spu_write(0x1F801C0Au + 16u * v, 0x0000u);
        spu_write(0x1F801D88u, 1u << v);
        s383_ch = c; s383_voice = v; s383_keys++;
        fprintf(stdout, "driver.chicago: C383 f%u El rumble on: channel %d voice %u, train %d at D2 (%d, %d), camera D2 (%d, %d), vol %u/%u pitch 0x%04X\n",
                (unsigned)fc, c, (unsigned)v, best, (int)src[best].x, (int)src[best].z, (int)cx, (int)cz,
                (unsigned)vl, (unsigned)vr, (unsigned)p);
        return;
    }
    spu_write(0x1F801C00u + 16u * s383_voice, vl);      /* SetChannelPosition3 */
    spu_write(0x1F801C02u + 16u * s383_voice, vr);
    spu_write(0x1F801C04u + 16u * s383_voice, p);
    {   static uint32_t lg;                              /* test aid: one line per ~2 s while it plays */
        if (u2_log() && (lg++ % 60u) == 0u)
            fprintf(stdout, "driver.chicago: C383 f%u El rumble train %d d2 dist %d vol %u/%u pitch 0x%04X\n", (unsigned)fc, best, (int)bd,
                    (unsigned)vl, (unsigned)vr, (unsigned)p);
    }
}
