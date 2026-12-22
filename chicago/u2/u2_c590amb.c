/* C590 D5 (Infrastructure #198 round 3; user decision 21.11. 'D5 ambience = B', Strategy 22.11.): Driver 2's city ambience zones.
 * #included by driver_chicago.c after chicago/c590/c590_dormant.c (uses C383's SPU helpers / layout, s528_len, s587_len, c505_on);
 * c590amb_vblank() runs next to c383_vblank. CHI_C590_AMB=1 (runtime, default OFF) + package asset assets/u2_ambience.bin
 * (build_package ambience_asset, CHI_C590_AMB=1 there).
 *
 * Driver 2 (REDRIVER2): envsound.c AddEnvSounds(GameLevel, time) adds the city's zones (type 1 = box, 3 = point, 4 = one-sided
 * line; sample of SOUND_BANK_ENVIRONMENT = VOICES2 lump 21 + GameLevel x 2 + night; vol); gamesnd.c DoSounds every frame:
 * IdentifyZone (in table order, up to 4 zones whose box +- min((vol + 7500) x 4, 22000) holds the camera; vol <= -7500 = off;
 * a zone already playing keeps its slot), CalcEffPos / CalcEffPos2 (box: the camera clamped into it; point: the point; y = the
 * camera's), UpdateEnvSnd (Start3DSoundVolPitch + LockChannel on a new zone, StopChannel + UnlockChannel when it leaves,
 * SetChannelPosition3(vol - 2500, camera velocity if flags 0x10, proximity flags 0x20 = every type but 3) every frame).
 * Ours = the user's rule B:
 *  - PS1 path (CHI_C590_AMB=1): at most ONE zone (the first of IdentifyZone's list / the one playing), started only while at
 *    least 3 of Driver 1's effect channels 10..15 are idle (unlocked, not playing) and kept while 2 others are; its sample is
 *    uploaded into the mission block's free middle (above C383's spot, below the top users C396 / C617 / C528 / C587).
 *  - PC only, Mods 'Max Quality (PC only)' (driver_gameplay.c activation -> chi_c590_maxq_on; test aid CHI_C590_MAXQ=1): Driver 2's
 *    full set = up to 4 zones at once, every sample of the city's zones resident; a zone starts while 2 effect channels are idle
 *    and keeps one free.
 *  - Data: AddEnvSounds' lines as REDRIVER2 gives them; lines whose coordinates are decompiler leftovers (an upper half only,
 *    |v| >= 1,000,000: Havana night 2, Rio 1) are left out; the one type-4 line (Rio) is treated as its box; Havana's two church
 *    points are C505's (left out while CHI_C505 plays them).
 * PS1 (M8): zone test + one locked channel = guest-portable integer code; the sample upload = SPU DMA from the level's sound lump
 * (host-only here, NOTES host-only list). */
static int c590amb_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C590_AMB"); v = e && *e == '1'; } return v; }
static int s590_maxq_mods;
void chi_c590_maxq_on(void) { s590_maxq_mods = 1; }        /* driver_gameplay.c: Mods 'Max Quality (PC only)' chosen */
static int c590amb_full(void) {
    static int v = -1; if (v < 0) { const char* e = getenv("CHI_C590_MAXQ"); v = e && *e == '1'; }   /* (test aid = the Mods option) */
    return v || s590_maxq_mods;
}
/* C875 (#368): Driver 2's music traffic car (u2_c875.c, #included at the end; CHI_C875 runtime, default OFF) */
#define C875_RES 0x3B00u                                 /* the largest sample 5 of lumps 21..28 (Havana 15,008 B), 16-aligned */
static uint32_t s875_top;                                /* the free middle's top; C875's sample sits in the C875_RES below it */
static int c875_on(void);
static void c875_vblank(void);
typedef struct { int8_t type, flags, sample; int16_t vol; int32_t x1, z1, x2, z2; } AmbZone;
/* envsound.c AddEnvSounds; [city][night] */
static const AmbZone k590_chi_day[] = {
    { 1, 0x00, 2, 0, -225275, 674800, -207350, 657910 }, { 1, 0x00, 2, 0, 73730, -359430, 88070, -387080 },
    { 1, 0x10, 3, 0, 177700, 77500, 222200, 61700 },
    { 1, 0x10, 0, -5000, 36250, -167050, 70250, -275700 }, { 1, 0x10, 0, -5000, 36250, -157500, 70250, -126900 },
    { 1, 0x10, 0, -5000, 36250, -79500, 70250, -113500 } };
static const AmbZone k590_chi_night[] = {
    { 1, 0x10, 0, -5000, 36250, -167050, 70250, -275700 }, { 1, 0x10, 0, -5000, 36250, -157500, 70250, -126900 },
    { 1, 0x10, 0, -5000, 36250, -79500, 70250, -113500 } };
static const AmbZone k590_hav_day[] = {
    { 3, 0x00, 2, 2000, -232360, -266390, -232360, -266390 }, { 3, 0x00, 2, 2000, 252200, -119500, 252200, -119500 },
    { 1, 0x00, 4, -3500, 324150, -363950, 339500, -323200 }, { 1, 0x00, 4, -3500, 339500, -326600, 354100, -332600 } };
static const AmbZone k590_hav_night[] = {
    { 1, 0x00, 4, -3500, 324150, -363950, 339500, -323200 }, { 1, 0x00, 4, -3500, 339500, -326600, 354100, -332600 },
    { 1, 0x10, 3, -4500, -113900, -181000, -82500, -2424832 }, { 1, 0x10, 3, -4500, -100700, -258250, -89500, -292600 },
    { 1, 0x10, 3, -4500, -186100, -321800, -89500, -292600 }, { 1, 0x10, 3, -4500, -282100, -302500, -191100, -321800 },
    { 1, 0x10, 3, -4500, -273000, -301500, -294000, -247500 }, { 1, 0x10, 3, -4500, -3145728, -208600, -282500, -246500 },
    { 1, 0x10, 3, -4500, -142500, -128100, -90300, -163500 }, { 1, 0x10, 3, -4500, -272700, -114500, -157500, -151900 },
    { 1, 0x10, 3, -4500, -154200, -126300, -134700, -65950 } };
static const AmbZone k590_veg[] = {
    { 1, 0x10, 1, -6000, 177100, 918100, 207600, 874100 }, { 1, 0x10, 1, -6000, 17000, 785500, -598016, 985750 } };
static const AmbZone k590_rio[] = {
    { 1, 0x10, 3, -5000, -330600, 156700, -199100, 73750 }, { 1, 0x10, 3, -5000, -84500, 406700, 256500, 378400 },
    { 1, 0x10, 3, -5000, -226200, -520600, 32300, -533400 }, { 1, 0x10, 3, -5000, 37250, -402500, 561152, -533400 },
    { 4, 0x18, 3, -5000, 38000, -397500, 165000, -305000 }, { 1, 0x10, 3, -5000, 162300, -1245184, 265250, -192500 },
    { 3, 0, 0, -1000, 176400, -196000, 0, 0 }, { 3, 0, 0, -1000, 162500, -195400, 0, 0 }, { 3, 0, 0, -1000, -479232, -370100, 0, 0 },
    { 3, 0, 0, -1000, -602112, -370700, 0, 0 }, { 3, 0, 0, -1000, -110800, -371700, 0, 0 }, { 3, 0, 0, -1000, -124300, -385000, 0, 0 },
    { 3, 0, 0, -1000, -143900, -385000, 0, 0 }, { 3, 0, 0, -1000, -163600, -383700, 0, 0 }, { 3, 0, 0, -1000, -187100, -384100, 0, 0 },
    { 3, 0, 0, -1000, -192600, -381300, 0, 0 }, { 3, 0, 0, -1000, -199000, -364700, 0, 0 }, { 3, 0, 0, -1000, -210700, -363500, 0, 0 },
    { 3, 0, 0, -1000, -212700, -313800, 0, 0 }, { 3, 0, 0, -1000, -211800, -266500, 0, 0 }, { 3, 0, 0, -1000, -117450, -279600, 0, 0 },
    { 3, 0, 0, -1000, -130100, -300200, 0, 0 }, { 3, 0, 0, -1000, -141300, -329500, 0, 0 }, { 3, 0, 0, -1000, -109850, -331800, 0, 0 },
    { 3, 0, 0, -1000, -87350, -332450, 0, 0 }, { 3, 0, 0, -1000, -76150, -336150, 0, 0 } };
static const AmbZone* c590amb_table(int city, int night, int* n) {
    switch (city) {
    case D2C_CHICAGO: if (night) { *n = 3; return k590_chi_night; } *n = 6; return k590_chi_day;
    case D2C_HAVANA: if (night) { *n = 11; return k590_hav_night; } *n = 4; return k590_hav_day;
    case D2C_VEGAS: *n = 2; return k590_veg;
    case D2C_RIO: *n = (int)(sizeof k590_rio / sizeof k590_rio[0]); return k590_rio;
    default: *n = 0; return NULL;
    }
}
static int c590amb_skip(const AmbZone* z, int city) {
    if (z->type == 3 && city == D2C_HAVANA && z->sample == 2 && c505_on()) return 1;   /* C505 plays the church */
    int32_t v[4] = { z->x1, z->z1, z->x2, z->z2 };
    for (int i = 0; i < (z->type == 3 ? 2 : 4); i++) if (v[i] >= 1000000 || v[i] <= -1000000) return 1;   /* decompiler leftovers */
    return 0;
}
/* the asset (u2_speech.bin's layout, magic "U2AM") */
typedef struct { int lump, n; uint32_t rate[8], size[8]; const uint8_t* data[8]; } AmbBank;
static AmbBank s590_bank[8]; static int s590_nbank, s590_state; static uint8_t* s590_buf;
static int c590amb_asset(void) {
    if (s590_state) return s590_state == 1;
    s590_state = -1;
    FILE* f = fopen(ASSET_ROOT "u2_ambience.bin", "rb");
    if (!f) { fprintf(stdout, "driver.chicago: C590 D5 no u2_ambience.bin (package built without CHI_C590_AMB=1)\n"); return 0; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    s590_buf = n > 8 && n < (4 << 20) ? (uint8_t*)malloc((size_t)n) : NULL;
    if (s590_buf && fread(s590_buf, 1, (size_t)n, f) == (size_t)n && le32(s590_buf) == 0x4D413255u) {
        uint32_t cnt = le32(s590_buf + 4), p = 8;
        for (uint32_t k = 0; k < cnt && k < 8u && p + 8u <= (uint32_t)n; k++) {
            AmbBank* b = &s590_bank[s590_nbank];
            b->lump = (int)le32(s590_buf + p); b->n = (int)le32(s590_buf + p + 4); p += 8;
            int ok = b->n > 0 && b->n <= 8;
            for (int i = 0; ok && i < b->n; i++) {
                if (p + 12u > (uint32_t)n) { ok = 0; break; }
                b->rate[i] = le32(s590_buf + p); b->size[i] = le32(s590_buf + p + 4); p += 12;
                if (p + b->size[i] > (uint32_t)n || b->size[i] > 0x8000u) { ok = 0; break; }
                b->data[i] = s590_buf + p; p += b->size[i];
            }
            if (!ok) break;
            s590_nbank++;
        }
        s590_state = s590_nbank > 0 ? 1 : -1;
    }
    fclose(f);
    fprintf(stdout, "driver.chicago: C590 D5 ambience asset %s (%d banks)\n", s590_state == 1 ? "loaded" : "bad", s590_nbank);
    return s590_state == 1;
}
#define C590_SLOTS 4
static int s590_city = -1, s590_night = -1, s590_full = -1, s590_nz;
static const AmbZone* s590_z;
static const AmbBank* s590_b;
static int s590_this[C590_SLOTS] = { -1, -1, -1, -1 }, s590_ch[C590_SLOTS] = { -1, -1, -1, -1 };
static uint32_t s590_voice[C590_SLOTS], s590_adsr[C590_SLOTS], s590_chat[C590_SLOTS];
static uint32_t s590_at[8], s590_fc = 0xFFFFFFFFu, s590_lo, s590_hi;   /* SPU address per bank sample (0 = not resident) */
static void c590amb_stop(int i, const char* why) {
    if (s590_ch[i] < 0) { s590_this[i] = -1; return; }
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)s590_ch[i];
    if (psx_mod_read_word(ch + 0x1Cu) == s590_chat[i]) {
        uint32_t v = s590_voice[i];
        if (v < 16u) spu_write(0x1F801D8Cu, 1u << v); else spu_write(0x1F801D8Eu, 1u << (v - 16u));
        spu_write(0x1F801C08u + 16u * v, s590_adsr[i]);
        psx_mod_write_byte(ch + 0x40u, 0); psx_mod_write_byte(ch + 0x41u, 0);
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: C590 D5 f%u zone %d off (slot %d channel %d, %s)\n", (unsigned)psx_mod_read_word(0x800970D8u),
                          s590_this[i], i, s590_ch[i], why);
    s590_ch[i] = -1; s590_this[i] = -1;
}
static void c590amb_reset(const char* why) {
    for (int i = 0; i < C590_SLOTS; i++) c590amb_stop(i, why);
    for (int k = 0; k < 8; k++) s590_at[k] = 0;
    s590_city = -1; s590_night = -1; s590_full = -1;
}
/* Driver 1's effect channels 10..15 that are idle (not locked, nothing playing), ours not counted */
static int c590amb_idle(void) {
    int n = 0;
    for (int k = 10; k < 16; k++) {
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)k;
        if (!psx_mod_read_byte(ch + 0x41u) && !psx_mod_read_half(ch + 0x42u)) n++;
    }
    return n;
}
/* the free middle of the mission block: above C383's spot (bottom), below the top users (C396 / C617 speech, C528, C587) */
static int c590amb_room(void) {
    if (!s_bank4_skip || !s_sx_reg[1][1] || s_sx_reg[1][1] <= s_sx_reg[1][0]) return 0;
    uint32_t resv = 0, c383max = 0, top = 0x3000u;
    for (uint32_t sp = 0; s_sx_map && sp < 16u; sp++) {
        int b = (int)s_sx_map[12u + sp], e1 = b ? sx_find(b, 0) : -1, i1 = b ? sx_find(b, 1) : -1;
        uint32_t need = e1 >= 0 && i1 >= 0 ? ((((uint32_t)s_sx[e1].size + 15u) & ~15u) + (uint32_t)s_sx[i1].size + 15u) & ~15u : 0u;
        if (need > resv) resv = need;
    }
    for (int k = 0; k < 5; k++) if (s383_len[k] > c383max) c383max = s383_len[k];
    if (s528_len > top) top = s528_len;
    if (s587_len[0] + s587_len[1] > top) top = s587_len[0] + s587_len[1];
    if (s587_len[2] > top) top = s587_len[2];
    uint32_t hi = s_sx_pmis ? s_sx_pmis : s_sx_reg[1][1];
    s590_lo = (s_sx_reg[1][0] + resv + c383max + 32u + 15u) & ~15u;
    s590_hi = hi > top + 64u ? (hi - top - 32u) & ~15u : 0u;
    s875_top = 0;
    if (c875_on() && s590_hi > s590_lo + C875_RES + 0x1000u) { s875_top = s590_hi; s590_hi -= C875_RES + 16u; }   /* C875 (#368) */
    return s590_hi > s590_lo + 0x1000u;
}
/* sample s resident? full: every sample of the city's zones packed once; PS1 path: only the one in use at the bottom */
static uint32_t c590amb_place(int s, int full) {
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu || !s590_b || s < 0 || s >= s590_b->n || s590_b->size[s] < 64u) return 0;
    if (s590_at[s] && memcmp(spu + s590_at[s], s590_b->data[s], 16) == 0
        && memcmp(spu + s590_at[s] + s590_b->size[s] - 16u, s590_b->data[s] + s590_b->size[s] - 16u, 16) == 0) return s590_at[s];
    uint32_t at = s590_lo;
    if (full) {                                          /* after the resident ones */
        for (int k = 0; k < s590_b->n; k++) if (k != s && s590_at[k]) { uint32_t e = (s590_at[k] + s590_b->size[k] + 15u) & ~15u; if (e > at) at = e; }
    } else {
        for (int k = 0; k < 8; k++) s590_at[k] = 0;      /* one at a time */
    }
    if (at + s590_b->size[s] > s590_hi) {
        static int told; if (told++ < 4) fprintf(stdout, "driver.chicago: C590 D5 no SPU room for sample %d (%u B; free 0x%05X..0x%05X)\n", s,
                                                 (unsigned)s590_b->size[s], (unsigned)s590_lo, (unsigned)s590_hi);
        return 0;
    }
    memcpy(spu + at, s590_b->data[s], s590_b->size[s]);
    s590_at[s] = at;
    fprintf(stdout, "driver.chicago: C590 D5 ambience lump %d sample %d (%u B, %u Hz) at SPU 0x%05X (free 0x%05X..0x%05X)\n", s590_b->lump, s,
            (unsigned)s590_b->size[s], (unsigned)s590_b->rate[s], (unsigned)at, (unsigned)s590_lo, (unsigned)s590_hi);
    return at;
}
/* SetChannelPosition3 = C383's mix (CalculateVolume, stereo damp, proximity, Doppler) with the zone's volume */
static void c590amb_mix(int32_t sx, int32_t sz, uint32_t rate, int32_t srcvol, int prox, int vel, uint32_t* vl, uint32_t* vr, uint32_t* pitch) {
    const uint32_t LIS = 0x800BDCD8u, MAT = 0x800BBE84u;
    int64_t dx = (int64_t)sx - fr32(LIS), dz = (int64_t)sz - fr32(LIS + 8u);
    int32_t dist = c312_isqrt(dx * dx + dz * dz) * 100 / 132;
    int32_t d = dist < 1024 ? 1024 : dist;
    int32_t fade = 0xBD0000 / (d + 2000), far = d - 16000;
    if (far > 4096) far = 4096;
    if (far > 0) fade = fade * (4096 - far) >> 12;
    int32_t vol = fade * (10000 + srcvol) / 4096;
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
        if (prox && dist < 12000) damp = damp * dist / 12000;
        if (ang > 0) l = v - damp > 0 ? v - damp : 0;
        else if (ang < 0) r = v - damp > 0 ? v - damp : 0;
    }
    int64_t cvx = vel && !chi_c204_u2_foot() ? fr32(0x8009B0A4u + 0x40u) : 0, cvz = vel && !chi_c204_u2_foot() ? fr32(0x8009B0A4u + 0x48u) : 0;
    int64_t ex = dx * 100 / 132 + ((0 - cvx) >> 12) * 100 / 132, ez = dz * 100 / 132 + ((0 - cvz) >> 12) * 100 / 132;
    int32_t sep = c312_isqrt(ex * ex + ez * ez);
    int32_t ds = (sep - dist) * -3 + 4096;
    if (ds < 0) ds = 0;
    uint32_t p = (uint32_t)((uint64_t)rate * (uint32_t)ds / 44100u);
    *vl = (uint32_t)l; *vr = (uint32_t)r; *pitch = p > 0x3FFFu ? 0x3FFFu : p;
}
/* test aid CHI_C590AMB_CAM="x,z" (Driver 2 units; runner only, never in a probe): Driver 1's fixed camera (mode 5, as C590_CAM)
 * held 900 above that point = the listener the zones are tested against */
static void c590amb_test_cam(void) {
    static int on = -1; static int32_t q[2];
    if (on < 0) { const char* e = getenv("CHI_C590AMB_CAM"); on = e && sscanf(e, "%d,%d", &q[0], &q[1]) == 2; }
    if (!on || !chicago_active() || psx_mod_read_word(IN_FRONTEND) != 0u) return;
    u2kp_code(1);
    psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
    psx_mod_write_word(KP_POS, (uint32_t)u2_to_d1(q[0], 0)); psx_mod_write_word(KP_POS + 4u, (uint32_t)-900); psx_mod_write_word(KP_POS + 8u, (uint32_t)u2_to_d1(q[1], 1));
    psx_mod_write_half(KP_ANG, 100); psx_mod_write_half(KP_ANG + 4u, 0);
}
static void c590amb_vblank(void) {
    c875_vblank();                                       /* C875 (#368): Driver 2's music traffic car (CHI_C875) */
    if (!c590amb_on()) return;
    c590amb_test_cam();
    int city = chicago_active() && s_d2sf && s_d2sf_scale > 0 && s_sx_live ? s_assets_city : -1;
    if (city < 0 || psx_mod_read_word(IN_FRONTEND) != 0u || !c590amb_asset()) { if (s590_city >= 0) c590amb_reset("no Driver 2 city"); return; }
    int night = s_chi_night ? 1 : 0, full = c590amb_full();
    if (city != s590_city || night != s590_night || full != s590_full) {
        c590amb_reset("level change");
        s590_city = city; s590_night = night; s590_full = full;
        s590_z = c590amb_table(city, night, &s590_nz);
        s590_b = NULL;
        for (int i = 0; i < s590_nbank; i++) if (s590_bank[i].lump == 21 + city * 2 + night) s590_b = &s590_bank[i];
        fprintf(stdout, "driver.chicago: C590 D5 city %d %s: %d zones (envsound.c AddEnvSounds), bank lump %d, %s\n", city, night ? "night" : "day",
                s590_nz, 21 + city * 2 + night, full ? "Max Quality (PC): Driver 2's 4 zones" : "PS1 path: 1 zone while 3 effect channels are idle");
    }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == s590_fc) return;                           /* once per game frame */
    s590_fc = fc;
    if (!s590_z || !s590_b || !c590amb_room()) return;
    double sc = (double)s_d2sf_scale / 65536.0;
    int32_t cx = (int32_t)lround((fr32(0x800BDCD8u) - s_d2sf_offx) / sc), cz = (int32_t)lround((fr32(0x800BDCE0u) - s_d2sf_offz) / sc);
    /* IdentifyZone: up to 4 candidates in table order */
    int tmp[C590_SLOTS] = { -1, -1, -1, -1 }, nt = 0;
    for (int i = 0; i < s590_nz && nt < C590_SLOTS; i++) {
        const AmbZone* z = &s590_z[i];
        if (z->vol <= -7500 || c590amb_skip(z, city)) continue;
        int32_t r = (z->vol + 7500) * 4; if (r > 22000) r = 22000; if (r < 0) r = 0;
        int32_t x2 = z->type == 3 ? z->x1 : z->x2, z2 = z->type == 3 ? z->z1 : z->z2;
        int32_t mnx = z->x1 < x2 ? z->x1 : x2, mxx = z->x1 < x2 ? x2 : z->x1, mnz = z->z1 < z2 ? z->z1 : z2, mxz = z->z1 < z2 ? z2 : z->z1;
        if (mnx - r < cx && mxx + r > cx && mnz - r < cz && mxz + r > cz) tmp[nt++] = i;
    }
    int maxslots = full ? C590_SLOTS : 1;
    for (int i = 0; i < C590_SLOTS; i++) {               /* the zones left: off */
        if (s590_this[i] < 0) continue;
        int keep = i < maxslots;
        if (keep) { keep = 0; for (int k = 0; k < nt; k++) if (tmp[k] == s590_this[i]) keep = 1; }
        if (!keep) c590amb_stop(i, "left the zone");
        else if (c590amb_idle() < (full ? 1 : 2)) c590amb_stop(i, "effect channels busy");
    }
    for (int k = 0; k < nt; k++) {                       /* new zones into free slots */
        int have = 0;
        for (int i = 0; i < C590_SLOTS; i++) if (s590_this[i] == tmp[k]) have = 1;
        if (have) continue;
        int slot = -1;
        for (int i = 0; i < maxslots; i++) if (s590_this[i] < 0) { slot = i; break; }
        if (slot < 0) break;
        if (c590amb_idle() < (full ? 2 : 3)) break;     /* rule B: 3 idle effect channels (PS1), 2 (PC) */
        const AmbZone* z = &s590_z[tmp[k]];
        uint32_t at = c590amb_place(z->sample, full);
        if (!at) continue;
        int c = -1;
        for (int ch = 10; ch < 16; ch++) {
            uint32_t a = 0x800BD498u + 0x84u * (uint32_t)ch;
            if (!psx_mod_read_byte(a + 0x41u) && !psx_mod_read_half(a + 0x42u)) { c = ch; break; }
        }
        if (c < 0) break;
        uint32_t a = 0x800BD498u + 0x84u * (uint32_t)c, mask = psx_mod_read_word(a) & 0xFFFFFFu, v = 0;
        while (v < 24u && !(mask & (1u << v))) v++;
        if (v >= 16u) continue;
        spu_write(0x1F801D8Cu, 1u << v);
        psx_mod_write_word(a + 0x5Cu, 0); psx_mod_write_byte(a + 0x40u, 1u); psx_mod_write_byte(a + 0x41u, 1u);
        psx_mod_write_half(a + 0x42u, 0); psx_mod_write_word(a + 0x1Cu, at); psx_mod_write_word(a + 0x44u, s590_b->rate[z->sample]);
        s590_adsr[slot] = spu_read(0x1F801C08u + 16u * v);
        spu_write(0x1F801C00u + 16u * v, 0); spu_write(0x1F801C02u + 16u * v, 0);
        spu_write(0x1F801C06u + 16u * v, (at >> 3) & 0xFFFFu);
        spu_write(0x1F801C08u + 16u * v, 0x00FFu); spu_write(0x1F801C0Au + 16u * v, 0x0000u);
        spu_write(0x1F801D88u, 1u << v);
        s590_this[slot] = tmp[k]; s590_ch[slot] = c; s590_voice[slot] = v; s590_chat[slot] = at;
        fprintf(stdout, "driver.chicago: C590 D5 f%u zone %d on (type %d sample %d vol %d): slot %d channel %d voice %u SPU 0x%05X, camera D2 (%d, %d), %d idle effect channels\n",
                (unsigned)fc, tmp[k], z->type, z->sample, z->vol, slot, c, (unsigned)v, (unsigned)at, (int)cx, (int)cz, c590amb_idle());
    }
    for (int i = 0; i < C590_SLOTS; i++) {               /* CalcEffPos + SetChannelPosition3 */
        if (s590_this[i] < 0) continue;
        uint32_t a = 0x800BD498u + 0x84u * (uint32_t)s590_ch[i];
        if (psx_mod_read_word(a + 0x1Cu) != s590_chat[i] || !psx_mod_read_byte(a + 0x41u)) { s590_ch[i] = -1; s590_this[i] = -1; continue; }   /* Driver 1 reset it */
        const AmbZone* z = &s590_z[s590_this[i]];
        int32_t ex, ez;
        if (z->type == 3) { ex = z->x1; ez = z->z1; }
        else {
            int32_t mnx = z->x1 < z->x2 ? z->x1 : z->x2, mxx = z->x1 < z->x2 ? z->x2 : z->x1, mnz = z->z1 < z->z2 ? z->z1 : z->z2, mxz = z->z1 < z->z2 ? z->z2 : z->z1;
            ex = cx < mnx ? mnx : cx > mxx ? mxx : cx; ez = cz < mnz ? mnz : cz > mxz ? mxz : cz;
        }
        int32_t tx = (int32_t)lround(ex * sc) + s_d2sf_offx, tz = (int32_t)lround(ez * sc) + s_d2sf_offz;
        uint32_t vl, vr, p;
        c590amb_mix(tx, tz, s590_b->rate[z->sample], z->vol - 2500, z->type != 3, (z->flags & 0x10) != 0, &vl, &vr, &p);
        spu_write(0x1F801C00u + 16u * s590_voice[i], vl); spu_write(0x1F801C02u + 16u * s590_voice[i], vr);
        spu_write(0x1F801C04u + 16u * s590_voice[i], p);
        static uint32_t lg;
        if (u2_log() && (lg++ % 120u) == 0u)
            fprintf(stdout, "driver.chicago: C590 D5 f%u slot %d zone %d vol %u/%u pitch 0x%04X\n", (unsigned)fc, i, s590_this[i], (unsigned)vl, (unsigned)vr, (unsigned)p);
    }
}

#include "u2_c875.c"                                  /* C875 (#368): Driver 2's music traffic car (CHI_C875, default OFF) */
